/*
 * Escargot MSNP notification transport bootstrap.
 *
 * This milestone deliberately stops after VER negotiation. It does not send
 * credentials and must not be presented as an authenticated login.
 */
#define PURPLE_PLUGINS
#include "internal.h"

#include "account.h"
#include "accountopt.h"
#include "connection.h"
#include "debug.h"
#include "proxy.h"
#include "prpl.h"
#include "status.h"
#include "version.h"

#define PROTOCOL_ID "prpl-escargot"
#define ESCARGOT_READ_SIZE 4096
#define ESCARGOT_MAX_LINE 65536

typedef struct {
    PurpleConnection *gc;
    gint fd;
    guint input_id;
    GString *input;
    gboolean ver_sent;
    gboolean ver_received;
} EscargotConnection;

static const char *escargot_list_icon(PurpleAccount *account, PurpleBuddy *buddy)
{
    (void)account;
    (void)buddy;
    return "escargot";
}

static GList *escargot_status_types(PurpleAccount *account)
{
    GList *types = NULL;
    (void)account;
    types = g_list_append(types, purple_status_type_new_full(
        PURPLE_STATUS_AVAILABLE, "available", _("Available"), TRUE, TRUE, FALSE));
    types = g_list_append(types, purple_status_type_new_full(
        PURPLE_STATUS_OFFLINE, "offline", _("Offline"), TRUE, TRUE, FALSE));
    return types;
}

static void escargot_fail(EscargotConnection *esc, PurpleConnectionError reason,
                          const gchar *message)
{
    if (esc != NULL && esc->gc != NULL)
        purple_connection_error_reason(esc->gc, reason, message);
}

static void escargot_process_line(EscargotConnection *esc, const gchar *line)
{
    gchar **parts;
    guint count = 0;

    if (line == NULL || *line == '\0')
        return;

    purple_debug_info("escargot", "S: %s\n", line);
    parts = g_strsplit_set(line, " ", 0);
    while (parts[count] != NULL)
        count++;

    if (!esc->ver_sent && g_strcmp0(parts[0], "VER") != 0) {
        g_strfreev(parts);
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Escargot server sent an unexpected response before VER negotiation."));
        return;
    }

    if (g_strcmp0(parts[0], "VER") == 0) {
        if (count < 3 || g_strcmp0(parts[1], "0") != 0) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Escargot returned a malformed MSNP VER response."));
            return;
        }

        esc->ver_received = TRUE;
        purple_debug_info("escargot", "Server accepted VER negotiation; selected protocol token: %s\n",
                          parts[2]);
        g_strfreev(parts);

        /*
         * Authentication and subsequent MSNP commands are intentionally not
         * attempted until the compatible Passport/Nexus flow is ported.
         */
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_OTHER_ERROR,
                      _("Escargot MSNP transport and version negotiation succeeded, but authentication is not implemented yet."));
        return;
    }

    g_strfreev(parts);
}

static void escargot_input_cb(gpointer data, gint source, PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    gchar buffer[ESCARGOT_READ_SIZE];
    ssize_t received;

    (void)cond;
    received = read(source, buffer, sizeof(buffer));
    if (received == 0) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Escargot closed the notification connection."));
        return;
    }
    if (received < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return;
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not read from the Escargot notification server."));
        return;
    }

    g_string_append_len(esc->input, buffer, received);
    if (esc->input->len > ESCARGOT_MAX_LINE) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Escargot sent an MSNP line exceeding the supported size."));
        return;
    }

    for (;;) {
        gchar *newline = memchr(esc->input->str, '\n', esc->input->len);
        gchar *line;
        gsize line_len;

        if (newline == NULL)
            break;

        line_len = newline - esc->input->str;
        line = g_strndup(esc->input->str, line_len);
        if (line_len > 0 && line[line_len - 1] == '\r')
            line[line_len - 1] = '\0';

        g_string_erase(esc->input, 0, line_len + 1);
        escargot_process_line(esc, line);
        g_free(line);

        /* A parsed VER response ends this bootstrap attempt. The error
         * path may synchronously invoke escargot_close() and free esc.
         */
        return;
    }
}

static void escargot_login_cb(gpointer data, gint source, const gchar *error_message)
{
    EscargotConnection *esc = data;
    gchar *server_line;
    const gchar *server;
    gint port;
    ssize_t sent;

    if (source < 0) {
        gchar *message = g_strdup_printf(_("Unable to connect to Escargot: %s"),
                                         error_message != NULL ? error_message : _("unknown network error"));
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR, message);
        g_free(message);
        return;
    }

    esc->fd = source;
    esc->input_id = purple_input_add(source, PURPLE_INPUT_READ, escargot_input_cb, esc);
    server = purple_account_get_string(purple_connection_get_account(esc->gc),
                                       "server", "ds.escargot.nina.chat");
    port = purple_account_get_int(purple_connection_get_account(esc->gc), "port", 1863);
    purple_debug_info("escargot", "Connected to %s:%d; starting MSNP VER negotiation.\n",
                      server, port);

    /* Advertise the protocol generations documented by Escargot, newest first. */
    server_line = g_strdup("VER 1 MSNP18 MSNP17 MSNP16 MSNP15 MSNP14 MSNP13 MSNP12 MSNP11 MSNP10 MSNP9 MSNP8 MSNP7 MSNP6 MSNP5 MSNP4 MSNP3 MSNP2 CVR0\r\n");
    sent = write(source, server_line, strlen(server_line));
    g_free(server_line);

    if (sent < 0) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not send the MSNP version negotiation to Escargot."));
        return;
    }
    if ((gsize)sent != strlen("VER 1 MSNP18 MSNP17 MSNP16 MSNP15 MSNP14 MSNP13 MSNP12 MSNP11 MSNP10 MSNP9 MSNP8 MSNP7 MSNP6 MSNP5 MSNP4 MSNP3 MSNP2 CVR0\r\n")) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("The MSNP version negotiation was only partially sent."));
        return;
    }

    esc->ver_sent = TRUE;
    purple_debug_info("escargot", "C: VER 1 [supported MSNP versions]\n");
}

static void escargot_login(PurpleAccount *account)
{
    PurpleConnection *gc = purple_account_get_connection(account);
    EscargotConnection *esc;
    const gchar *server;
    gint port;

    esc = g_new0(EscargotConnection, 1);
    esc->gc = gc;
    esc->fd = -1;
    esc->input = g_string_new(NULL);
    gc->proto_data = esc;

    server = purple_account_get_string(account, "server", "ds.escargot.nina.chat");
    port = purple_account_get_int(account, "port", 1863);
    if (server == NULL || *server == '\0' || port < 1 || port > 65535) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_INVALID_SETTINGS,
                      _("Please configure a valid Escargot server and TCP port."));
        return;
    }

    purple_connection_update_progress(gc, _("Connecting to notification server"), 1, 2);
    if (purple_proxy_connect(gc, account, server, port, escargot_login_cb, esc) == NULL) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Unable to start the connection to the Escargot notification server."));
    }
}

static void escargot_close(PurpleConnection *gc)
{
    EscargotConnection *esc = gc->proto_data;

    if (esc == NULL)
        return;

    if (esc->input_id != 0)
        purple_input_remove(esc->input_id);
    if (esc->fd >= 0)
        close(esc->fd);
    if (esc->input != NULL)
        g_string_free(esc->input, TRUE);
    g_free(esc);
    gc->proto_data = NULL;
}

static void escargot_init(PurplePlugin *plugin)
{
    PurplePluginProtocolInfo *prpl = PURPLE_PLUGIN_PROTOCOL_INFO(plugin);
    PurpleAccountOption *option;

    option = purple_account_option_string_new(_("Notification server"), "server",
                                               "ds.escargot.nina.chat");
    prpl->protocol_options = g_list_append(prpl->protocol_options, option);

    option = purple_account_option_int_new(_("Server port"), "port", 1863);
    prpl->protocol_options = g_list_append(prpl->protocol_options, option);
}

static PurplePluginProtocolInfo prpl_info = {
    .options = 0,
    .icon_spec = NO_BUDDY_ICONS,
    .list_icon = escargot_list_icon,
    .status_types = escargot_status_types,
    .login = escargot_login,
    .close = escargot_close,
    .struct_size = sizeof(PurplePluginProtocolInfo)
};

static PurplePluginInfo info = {
    PURPLE_PLUGIN_MAGIC, PURPLE_MAJOR_VERSION, PURPLE_MINOR_VERSION,
    PURPLE_PLUGIN_PROTOCOL, NULL, 0, NULL, PURPLE_PRIORITY_DEFAULT,
    PROTOCOL_ID, "Escargot", DISPLAY_VERSION,
    N_("Escargot protocol"), N_("Native Escargot MSNP transport for PidginU."),
    "PidginU contributors", "https://github.com/baummarder/PidginU",
    NULL, NULL, NULL, NULL, &prpl_info, NULL, NULL, NULL,
    NULL, NULL, NULL
};

PURPLE_INIT_PLUGIN(escargot, escargot_init, info)
