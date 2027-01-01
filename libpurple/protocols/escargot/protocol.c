/*
 * Escargot MSNP notification transport.
 *
 * The implementation negotiates MSNP12 and uses the Escargot/NINA HTTPS
 * Passport endpoint to obtain a TWN ticket. Post-authentication messaging
 * services are still under development.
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
#include "sslconn.h"
#include "util.h"
#include "status.h"
#include "version.h"

#include <stdio.h>

#define PROTOCOL_ID "prpl-escargot"
#define ESCARGOT_READ_SIZE 4096
#define ESCARGOT_MAX_LINE 65536

typedef enum {
    ESCARGOT_WAIT_VER,
    ESCARGOT_WAIT_CVR,
    ESCARGOT_WAIT_USR,
    ESCARGOT_WAIT_USR_OK
} EscargotState;

typedef struct {
    PurpleConnection *gc;
    PurpleProxyConnectData *connect_data;
    PurpleSslConnection *ssl;
    gchar *passport_host;
    gchar *passport_ticket;
    GString *http_input;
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

static void escargot_write_cb(gpointer data, gint source,
                               PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    gssize sent;

    (void)cond;
    if (esc->output->len == 0) {
        purple_input_remove(esc->write_id);
        esc->write_id = 0;
        return;
    }

    sent = write(source, esc->output->str, esc->output->len);
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return;
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not send an MSNP command to Escargot."));
        return;
    }
    if (sent == 0) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("The Escargot connection stopped accepting data."));
        return;
    }

    {
        gsize previous_len = esc->output->len;
        g_string_erase(esc->output, 0, sent);
        memset(esc->output->str + esc->output->len, 0,
               previous_len - esc->output->len);
    }
    if (esc->output->len == 0) {
        purple_input_remove(esc->write_id);
        esc->write_id = 0;
        return;
    }
}

static gboolean escargot_send(EscargotConnection *esc, const gchar *command)
{
    g_string_append(esc->output, command);
    if (esc->write_id == 0)
        esc->write_id = purple_input_add(esc->fd, PURPLE_INPUT_WRITE,
                                         escargot_write_cb, esc);
    return esc->write_id != 0;
}

static void escargot_start_passport(EscargotConnection *esc);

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
            "CVR 2 0x0409 winnt 5.1 i386 MSNMSGR 6.0.0602 MSMSGS ");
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
            escargot_start_passport(esc);
            g_strfreev(parts);
            return TRUE;
        }
        g_strfreev(parts);
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_AUTHENTICATION_FAILED,
                      _("Escargot did not accept the initial Passport negotiation."));
        return FALSE;

    case ESCARGOT_WAIT_USR_OK:
        if (g_strcmp0(tokens[0], "USR") == 0 && count >= 4 &&
            g_strcmp0(tokens[1], "4") == 0 &&
            g_strcmp0(tokens[2], "OK") == 0) {
            purple_debug_info("escargot",
                "Passport authentication succeeded; authenticated notification session is not implemented yet.\n");
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_OTHER_ERROR,
                _("Passport authentication succeeded, but the authenticated notification session and contact synchronization are not implemented yet."));
            return FALSE;
        }
        g_strfreev(parts);
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_AUTHENTICATION_FAILED,
                      _("Escargot rejected the Passport ticket."));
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

/*
 * NINA's Passport bridge accepts a TLS GET /login request with a
 * Passport1.4 sign-in/pwd Authorization header and returns from-PP in
 * Authentication-Info. Credentials and tickets are never logged.
 */
static void escargot_passport_fail(EscargotConnection *esc,
                                   PurpleConnectionError reason,
                                   const gchar *message)
{
    if (esc->ssl != NULL) {
        purple_ssl_close(esc->ssl);
        esc->ssl = NULL;
    }
    escargot_fail(esc, reason, message);
}

static void escargot_passport_error(PurpleSslConnection *gsc,
                                    PurpleSslErrorType error,
                                    gpointer data)
{
    EscargotConnection *esc = data;
    (void)gsc;
    esc->ssl = NULL;
    escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
        error == PURPLE_SSL_CERTIFICATE_INVALID
            ? _("The Escargot Passport server presented an invalid TLS certificate.")
            : _("Could not establish a secure TLS connection to the Escargot Passport server."));
}

static gboolean escargot_passport_parse_response(EscargotConnection *esc)
{
    gchar *headers_end = g_strstr_len(esc->http_input->str,
                                      esc->http_input->len, "\r\n\r\n");
    gchar **lines;
    guint i;
    gint status = 0;
    gchar *ticket = NULL;

    if (headers_end == NULL)
        return FALSE;

    *headers_end = '\0';
    lines = g_strsplit(esc->http_input->str, "\r\n", -1);
    if (lines[0] != NULL)
        sscanf(lines[0], "HTTP/%*u.%*u %d", &status);

    for (i = 1; lines[i] != NULL; i++) {
        const gchar *value = NULL;
        if (g_ascii_strncasecmp(lines[i], "Authentication-Info:", 20) == 0)
            value = lines[i] + 20;
        else if (g_ascii_strncasecmp(lines[i], "WWW-Authenticate:", 17) == 0)
            value = lines[i] + 17;

        if (value != NULL) {
            const gchar *field = g_strstr_len(value, -1, "from-PP=");
            if (field != NULL) {
                const gchar *start = field + strlen("from-PP=");
                const gchar *end;
                while (g_ascii_isspace(*start))
                    start++;
                if (*start == '\'') {
                    start++;
                    end = strchr(start, '\'');
                } else {
                    end = strpbrk(start, ",; \t\r\n");
                }
                if (end != NULL && end > start)
                    ticket = g_strndup(start, end - start);
            }
        }
    }
    g_strfreev(lines);

    if (status != 200 || ticket == NULL || *ticket == '\0') {
        if (ticket != NULL)
            memset(ticket, 0, strlen(ticket));
        g_free(ticket);
        escargot_passport_fail(esc,
            status == 401 ? PURPLE_CONNECTION_ERROR_AUTHENTICATION_FAILED
                          : PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            status == 401
                ? _("Escargot rejected the account credentials.")
                : _("Escargot returned an invalid Passport authentication response."));
        return TRUE;
    }

    esc->passport_ticket = ticket;
    esc->state = ESCARGOT_WAIT_USR_OK;
    {
        gchar *command = g_strdup_printf("USR 4 TWN S %s\r\n", ticket);
        gboolean queued = escargot_send(esc, command);
        memset(command, 0, strlen(command));
        g_free(command);
        if (!queued) {
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Could not send the Passport ticket to Escargot."));
            return TRUE;
        }
    }

    purple_ssl_close(esc->ssl);
    esc->ssl = NULL;
    memset(esc->http_input->str, 0, esc->http_input->len);
    g_string_free(esc->http_input, TRUE);
    esc->http_input = NULL;
    return TRUE;
}

static void escargot_passport_input(gpointer data, PurpleSslConnection *gsc,
                                    PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    gchar buffer[4096];
    size_t received;

    (void)cond;
    received = purple_ssl_read(gsc, buffer, sizeof(buffer));
    if (received == (size_t)-1 || received == 0) {
        escargot_passport_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            _("The Escargot Passport server closed the HTTPS response unexpectedly."));
        return;
    }
    g_string_append_len(esc->http_input, buffer, received);
    if (esc->http_input->len > 65536) {
        escargot_passport_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            _("The Escargot Passport response exceeded the supported size."));
        return;
    }
    (void)escargot_passport_parse_response(esc);
}

static void escargot_passport_connected(gpointer data, PurpleSslConnection *gsc,
                                        PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    PurpleAccount *account = purple_connection_get_account(esc->gc);
    const gchar *username = purple_account_get_username(account);
    const gchar *password = purple_account_get_password(account);
    gchar *encoded_user, *encoded_password, *request;
    gsize length, offset = 0;

    (void)cond;
    esc->ssl = gsc;
    if (password == NULL || *password == '\0') {
        escargot_passport_fail(esc, PURPLE_CONNECTION_ERROR_AUTHENTICATION_FAILED,
            _("Enter the Escargot account password in the account settings."));
        return;
    }

    encoded_user = g_strdup(purple_url_encode(username));
    encoded_password = g_strdup(purple_url_encode(password));
    request = g_strdup_printf(
        "GET /login HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Authorization: Passport1.4 sign-in=%s,pwd=%s\r\n"
        "User-Agent: PidginU-Escargot/1.0\r\n"
        "Accept: */*\r\n"
        "Connection: close\r\n"
        "Cache-Control: no-cache\r\n\r\n",
        esc->passport_host, encoded_user, encoded_password);
    g_free(encoded_user);
    memset(encoded_password, 0, strlen(encoded_password));
    g_free(encoded_password);

    length = strlen(request);
    while (offset < length) {
        size_t written = purple_ssl_write(gsc, request + offset, length - offset);
        if (written == (size_t)-1 || written == 0) {
            memset(request, 0, length);
            g_free(request);
            escargot_passport_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                _("Could not send the HTTPS Passport request to Escargot."));
            return;
        }
        offset += written;
    }
    memset(request, 0, length);
    g_free(request);

    esc->http_input = g_string_new(NULL);
    purple_ssl_input_add(gsc, escargot_passport_input, esc);
}

static void escargot_start_passport(EscargotConnection *esc)
{
    PurpleAccount *account = purple_connection_get_account(esc->gc);

    if (!purple_ssl_is_supported()) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NO_SSL_SUPPORT,
            _("This PidginU build has no TLS support required for Escargot authentication."));
        return;
    }
    esc->passport_host = g_strdup(purple_account_get_string(
        account, "server", "ds.escargot.nina.chat"));
    purple_connection_update_progress(esc->gc,
        _("Authenticating with Escargot Passport over TLS"), 2, 3);
    esc->ssl = purple_ssl_connect(account, esc->passport_host, 443,
        escargot_passport_connected, escargot_passport_error, esc);
    if (esc->ssl == NULL)
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            _("Unable to start the secure Escargot Passport connection."));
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
        username == NULL || *username == '\0' ||
        strpbrk(username, " \t\r\n") != NULL ||
        strpbrk(server, "/\\\r\n :\t") != NULL) {
        purple_connection_error_reason(gc, PURPLE_CONNECTION_ERROR_INVALID_SETTINGS,
            _("Please configure a valid Escargot server, TCP port, and username without whitespace."));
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
    if (esc->read_id != 0)
        purple_input_remove(esc->read_id);
    if (esc->write_id != 0)
        purple_input_remove(esc->write_id);
    if (esc->ssl != NULL) {
        purple_ssl_close(esc->ssl);
        esc->ssl = NULL;
    }
    if (esc->fd >= 0)
        close(esc->fd);
    if (esc->input != NULL)
        g_string_free(esc->input, TRUE);
    if (esc->output != NULL) {
        memset(esc->output->str, 0, esc->output->len);
        g_string_free(esc->output, TRUE);
    }
    if (esc->http_input != NULL) {
        memset(esc->http_input->str, 0, esc->http_input->len);
        g_string_free(esc->http_input, TRUE);
    }
    if (esc->passport_ticket != NULL) {
        memset(esc->passport_ticket, 0, strlen(esc->passport_ticket));
        g_free(esc->passport_ticket);
    }
    g_free(esc->passport_host);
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
