/*
 * Escargot MSNP notification transport.
 *
 * The current implementation negotiates MSNP12 and reaches the Passport
 * TWN challenge. Authentication is intentionally not claimed until the
 * Passport flow has been ported and verified against Escargot.
 */
#define PURPLE_PLUGINS
#include "internal.h"

#include "account.h"
#include "accountopt.h"
#include "connection.h"
#include "debug.h"
#include "eventloop.h"
#include "proxy.h"
#include "prpl.h"
#include "status.h"
#include "version.h"

#define PROTOCOL_ID "prpl-escargot"
#define ESCARGOT_READ_SIZE 4096
#define ESCARGOT_MAX_LINE 65536

typedef enum {
    ESCARGOT_WAIT_VER,
    ESCARGOT_WAIT_CVR,
    ESCARGOT_WAIT_USR
} EscargotState;

typedef struct {
    PurpleConnection *gc;
    PurpleProxyConnectData *connect_data;
    gint fd;
    guint read_id;
    guint write_id;
    GString *input;
    GString *output;
    EscargotState state;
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

static gboolean escargot_write_cb(gpointer data, gint source,
                                  PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    gssize sent;

    (void)cond;
    if (esc->output->len == 0) {
        purple_input_remove(esc->write_id);
        esc->write_id = 0;
        return FALSE;
    }

    sent = write(source, esc->output->str, esc->output->len);
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return TRUE;
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not send an MSNP command to Escargot."));
        return FALSE;
    }
    if (sent == 0) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("The Escargot connection stopped accepting data."));
        return FALSE;
    }

    g_string_erase(esc->output, 0, sent);
    if (esc->output->len == 0) {
        purple_input_remove(esc->write_id);
        esc->write_id = 0;
        return FALSE;
    }
    return TRUE;
}

static gboolean escargot_send(EscargotConnection *esc, const gchar *command)
{
    g_string_append(esc->output, command);
    if (esc->write_id == 0)
        esc->write_id = purple_input_add(esc->fd, PURPLE_INPUT_WRITE,
                                         escargot_write_cb, esc);
    return esc->write_id != 0;
}

static gboolean escargot_process_line(EscargotConnection *esc,
                                      const gchar *line)
{
    gchar **parts = g_strsplit_set(line, " \t", -1);
    gchar *tokens[16];
    guint count = 0, i;
    gboolean ok = TRUE;

    for (i = 0; parts[i] != NULL && count < G_N_ELEMENTS(tokens); i++) {
        if (parts[i][0] != '\0')
            tokens[count++] = parts[i];
    }

    if (count == 0) {
        g_strfreev(parts);
        return TRUE;
    }

    /* Never log raw MSNP lines: authentication responses can contain tokens. */
    purple_debug_info("escargot", "Received MSNP command %s.\n", tokens[0]);

    switch (esc->state) {
    case ESCARGOT_WAIT_VER:
        if (g_strcmp0(tokens[0], "VER") != 0 || count < 3 ||
            g_strcmp0(tokens[1], "1") != 0) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Escargot returned an invalid MSNP version response."));
            return FALSE;
        }
        if (g_strcmp0(tokens[2], "MSNP12") != 0) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_AUTHENTICATION_IMPOSSIBLE,
                          _("Escargot did not accept the MSNP12 version required by this client implementation."));
            return FALSE;
        }
        esc->state = ESCARGOT_WAIT_CVR;
        ok = escargot_send(esc,
            "CVR 2 0x0409 winnt 5.1 i386 PidginU 1.0.0 MSMSGS ");
        if (ok) {
            const gchar *username = purple_account_get_username(
                purple_connection_get_account(esc->gc));
            gchar *tail = g_strdup_printf("%s\r\n", username != NULL ? username : "");
            ok = escargot_send(esc, tail);
            g_free(tail);
        }
        break;

    case ESCARGOT_WAIT_CVR:
        if (g_strcmp0(tokens[0], "CVR") != 0 || count < 2 ||
            g_strcmp0(tokens[1], "2") != 0) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Escargot returned an unexpected response to CVR."));
            return FALSE;
        }
        esc->state = ESCARGOT_WAIT_USR;
        {
            const gchar *username = purple_account_get_username(
                purple_connection_get_account(esc->gc));
            gchar *command = g_strdup_printf("USR 3 TWN I %s\r\n",
                                              username != NULL ? username : "");
            ok = escargot_send(esc, command);
            g_free(command);
        }
        break;

    case ESCARGOT_WAIT_USR:
        if (g_strcmp0(tokens[0], "USR") != 0 || count < 4 ||
            g_strcmp0(tokens[1], "3") != 0) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Escargot returned an unexpected response during Passport negotiation."));
            return FALSE;
        }
        if (g_strcmp0(tokens[2], "TWN") == 0 &&
            g_strcmp0(tokens[3], "S") == 0) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_OTHER_ERROR,
                _("Escargot reached the Passport TWN challenge. Secure Passport authentication is not implemented yet; no password was sent."));
            return FALSE;
        }
        g_strfreev(parts);
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_AUTHENTICATION_FAILED,
                      _("Escargot did not accept the initial Passport negotiation."));
        return FALSE;
    }

    g_strfreev(parts);
    if (!ok) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not queue the next MSNP command."));
        return FALSE;
    }
    return TRUE;
}

static void escargot_input_cb(gpointer data, gint source,
                              PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    gchar buffer[ESCARGOT_READ_SIZE];
    gssize received;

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
    for (;;) {
        gchar *newline = memchr(esc->input->str, '\n', esc->input->len);
        gchar *line;
        gsize line_len;

        if (newline == NULL) {
            if (esc->input->len > ESCARGOT_MAX_LINE)
                escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                              _("Escargot sent an MSNP line exceeding the supported size."));
            return;
        }

        line_len = (gsize)(newline - esc->input->str);
        if (line_len > ESCARGOT_MAX_LINE) {
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Escargot sent an MSNP line exceeding the supported size."));
            return;
        }

        line = g_strndup(esc->input->str, line_len);
        if (line_len > 0 && line[line_len - 1] == '\r')
            line[line_len - 1] = '\0';
        g_string_erase(esc->input, 0, line_len + 1);

        if (!escargot_process_line(esc, line)) {
            g_free(line);
            return;
        }
        g_free(line);
    }
}

static void escargot_login_cb(gpointer data, gint source,
                              const gchar *error_message)
{
    EscargotConnection *esc = data;
    const gchar *server_line = "VER 1 MSNP12 CVR0\r\n";

    esc->connect_data = NULL;
    if (source < 0) {
        gchar *message = g_strdup_printf(_("Unable to connect to Escargot: %s"),
            error_message != NULL ? error_message : _("unknown network error"));
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR, message);
        g_free(message);
        return;
    }

    esc->fd = source;
    esc->read_id = purple_input_add(source, PURPLE_INPUT_READ,
                                    escargot_input_cb, esc);
    esc->state = ESCARGOT_WAIT_VER;

    purple_debug_info("escargot",
        "Connected to the notification server; negotiating MSNP12.\n");
    if (!escargot_send(esc, server_line))
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not queue MSNP version negotiation."));
}

static void escargot_login(PurpleAccount *account)
{
    PurpleConnection *gc = purple_account_get_connection(account);
    EscargotConnection *esc;
    const gchar *server = purple_account_get_string(
        account, "server", "ds.escargot.nina.chat");
    gint port = purple_account_get_int(account, "port", 1863);
    const gchar *username = purple_account_get_username(account);

    if (server == NULL || *server == '\0' || port < 1 || port > 65535 ||
        username == NULL || *username == '\0') {
        purple_connection_error_reason(gc, PURPLE_CONNECTION_ERROR_INVALID_SETTINGS,
            _("Please configure a valid Escargot server, TCP port, and username."));
        return;
    }

    esc = g_new0(EscargotConnection, 1);
    esc->gc = gc;
    esc->fd = -1;
    esc->input = g_string_new(NULL);
    esc->output = g_string_new(NULL);
    gc->proto_data = esc;

    purple_connection_update_progress(gc, _("Connecting to notification server"), 1, 2);
    esc->connect_data = purple_proxy_connect(gc, account, server, port,
                                              escargot_login_cb, esc);
    if (esc->connect_data == NULL)
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            _("Unable to start the connection to the Escargot notification server."));
}

static void escargot_close(PurpleConnection *gc)
{
    EscargotConnection *esc = gc->proto_data;

    if (esc == NULL)
        return;

    if (esc->connect_data != NULL) {
        purple_proxy_connect_cancel(esc->connect_data);
        esc->connect_data = NULL;
    }
    purple_proxy_connect_cancel_with_handle(gc);

    if (esc->read_id != 0)
        purple_input_remove(esc->read_id);
    if (esc->write_id != 0)
        purple_input_remove(esc->write_id);
    if (esc->fd >= 0)
        close(esc->fd);
    if (esc->input != NULL)
        g_string_free(esc->input, TRUE);
    if (esc->output != NULL)
        g_string_free(esc->output, TRUE);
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
