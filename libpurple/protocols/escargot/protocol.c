/*
 * Escargot MSNP notification transport.
 *
 * The implementation negotiates MSNP12, authenticates through the
 * Escargot/NINA HTTPS Passport endpoint, synchronizes the roster, and
 * implements basic one-to-one Switchboard text messaging. Build and live
 * interoperability validation are tracked separately in the project docs.
 */
#include "internal.h"

#include "account.h"
#include "accountopt.h"
#include "blist.h"
#include "connection.h"
#include "debug.h"
#include "eventloop.h"
#include "proxy.h"
#include "prpl.h"
#include "sslconn.h"
#include "util.h"
#include "status.h"
#include "server.h"
#include "version.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#define PROTOCOL_ID "prpl-escargot"
#define ESCARGOT_READ_SIZE 4096
#define ESCARGOT_MAX_LINE 65536

typedef enum {
    ESCARGOT_WAIT_VER,
    ESCARGOT_WAIT_CVR,
    ESCARGOT_WAIT_USR,
    ESCARGOT_WAIT_USR_OK,
    ESCARGOT_WAIT_SYN,
    ESCARGOT_SYNCING,
    ESCARGOT_WAIT_CHG,
    ESCARGOT_ONLINE
} EscargotState;

typedef struct {
    PurpleConnection *gc;
    PurpleProxyConnectData *connect_data;
    PurpleProxyConnectData *switchboard_connect_data;
    PurpleSslConnection *ssl;
    guint passport_write_id;
    gchar *passport_request;
    gsize passport_request_len;
    gsize passport_request_written;
    gchar *passport_host;
    gchar *notification_host;
    gint notification_port;
    guint notification_redirects;
    gchar *passport_ticket;
    GString *http_input;
    gint fd;
    guint read_id;
    guint write_id;
    GString *input;
    GString *output;
    GHashTable *groups;
    guint transaction_id;
    guint initial_status_transaction;
    guint contacts_expected;
    guint groups_expected;
    guint contacts_received;
    guint groups_received;
    gsize notification_payload_remaining;
    gint switchboard_fd;
    guint switchboard_read_id;
    guint switchboard_write_id;
    guint switchboard_transaction;
    guint pending_switchboard_transaction;
    gboolean switchboard_connected;
    gboolean switchboard_waiting_usr;
    gboolean switchboard_waiting_ans;
    gboolean switchboard_waiting_cal;
    gboolean switchboard_incoming;
    gchar *switchboard_session_id;
    gchar *switchboard_host;
    gint switchboard_port;
    gchar *switchboard_ticket;
    gchar *pending_recipient;
    gchar *pending_message;
    gchar *switchboard_peer;
    GString *switchboard_input;
    GString *switchboard_output;
    gsize switchboard_payload_remaining;
    gchar *switchboard_payload_sender;
    EscargotState state;
} EscargotConnection;

static void escargot_clear_string(gchar **value)
{
    if (value != NULL && *value != NULL) {
        g_free(*value);
        *value = NULL;
    }
}

static gboolean escargot_parse_uint64(const gchar *text, guint64 *value)
{
    const gchar *cursor;
    gchar *endptr = NULL;
    guint64 parsed;

    if (text == NULL || *text == '\0' || value == NULL)
        return FALSE;
    for (cursor = text; *cursor != '\0'; cursor++) {
        if (!g_ascii_isdigit(*cursor))
            return FALSE;
    }

    errno = 0;
    parsed = g_ascii_strtoull(text, &endptr, 10);
    if (errno == ERANGE || endptr == text || endptr == NULL || *endptr != '\0')
        return FALSE;

    *value = parsed;
    return TRUE;
}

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
        PURPLE_STATUS_AWAY, "away", _("Away"), TRUE, TRUE, FALSE));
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
static void escargot_login_cb(gpointer data, gint source, const gchar *error_message);
static void escargot_connect_notification(EscargotConnection *esc);
static void escargot_switchboard_connect(EscargotConnection *esc);
static void escargot_switchboard_write_cb(gpointer data, gint source, PurpleInputCondition cond);

static PurpleGroup *escargot_get_group(EscargotConnection *esc,
                                       const gchar *group_id)
{
    const gchar *name = g_hash_table_lookup(esc->groups, group_id);
    PurpleGroup *group;

    if (name == NULL)
        name = "Other Contacts";
    group = purple_find_group(name);
    if (group == NULL) {
        group = purple_group_new(name);
        purple_blist_add_group(group, NULL);
    }
    return group;
}

static void escargot_add_contact(EscargotConnection *esc,
                                 const gchar *username,
                                 const gchar *encoded_alias,
                                 const gchar *flags,
                                 const gchar *group_ids)
{
    PurpleAccount *account = purple_connection_get_account(esc->gc);
    PurpleBuddy *buddy;
    PurpleGroup *group;
    gchar *alias;
    gchar **ids = NULL;
    guint64 list_flags;
    const gchar *group_id = "0";

    if (!escargot_parse_uint64(flags, &list_flags) ||
        (list_flags & 1) == 0)
        return;

    alias = g_strdup(purple_url_decode(encoded_alias));
    if (group_ids != NULL && *group_ids != '\0') {
        ids = g_strsplit(group_ids, ",", -1);
        if (ids[0] != NULL && *ids[0] != '\0')
            group_id = ids[0];
    }

    group = escargot_get_group(esc, group_id);
    buddy = purple_find_buddy(account, username);
    if (buddy == NULL) {
        buddy = purple_buddy_new(account, username,
                                 alias != NULL && *alias != '\0' ? alias : NULL);
        purple_blist_add_buddy(buddy, NULL, group, NULL);
    } else {
        if (alias != NULL && *alias != '\0')
            purple_blist_alias_buddy(buddy, alias);
        if (purple_buddy_get_group(buddy) != group)
            purple_blist_add_buddy(buddy, NULL, group, NULL);
    }

    g_strfreev(ids);
    g_free(alias);
}

static const gchar *escargot_status_id(const gchar *status)
{
    if (g_strcmp0(status, "NLN") == 0)
        return "available";
    if (g_strcmp0(status, "AWY") == 0 ||
        g_strcmp0(status, "BRB") == 0 ||
        g_strcmp0(status, "IDL") == 0 ||
        g_strcmp0(status, "BSY") == 0 ||
        g_strcmp0(status, "PHN") == 0 ||
        g_strcmp0(status, "LUN") == 0)
        return "away";
    return "offline";
}

static void escargot_update_presence(EscargotConnection *esc,
                                     const gchar *status,
                                     const gchar *username)
{
    if (username != NULL && *username != '\0')
        purple_prpl_got_user_status(
            purple_connection_get_account(esc->gc), username,
            escargot_status_id(status), NULL);
}

static void escargot_maybe_finish_sync(EscargotConnection *esc)
{
    gchar *command;

    if (esc->state != ESCARGOT_SYNCING ||
        esc->contacts_received < esc->contacts_expected ||
        esc->groups_received < esc->groups_expected)
        return;

    esc->state = ESCARGOT_WAIT_CHG;
    esc->transaction_id++;
    esc->initial_status_transaction = esc->transaction_id;
    command = g_strdup_printf("CHG %u NLN 0\r\n",
                              esc->initial_status_transaction);
    if (!escargot_send(esc, command))
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not set the initial Escargot presence."));
    g_free(command);
}
static void escargot_switchboard_fail(EscargotConnection *esc, const gchar *message)
{
    purple_debug_warning("escargot", "%s\n", message);
    if (esc->switchboard_connect_data != NULL) {
        purple_proxy_connect_cancel(esc->switchboard_connect_data);
        esc->switchboard_connect_data = NULL;
    }
    if (esc->switchboard_fd >= 0) {
        if (esc->switchboard_read_id)
            purple_input_remove(esc->switchboard_read_id);
        if (esc->switchboard_write_id)
            purple_input_remove(esc->switchboard_write_id);
        close(esc->switchboard_fd);
    }
    esc->switchboard_fd = -1;
    esc->switchboard_read_id = esc->switchboard_write_id = 0;
    esc->switchboard_connected = FALSE;
    esc->pending_switchboard_transaction = 0;
    esc->switchboard_waiting_usr = FALSE;
    esc->switchboard_waiting_ans = FALSE;
    esc->switchboard_waiting_cal = FALSE;
    esc->switchboard_incoming = FALSE;
    escargot_clear_string(&esc->switchboard_host);
    escargot_clear_string(&esc->switchboard_session_id);
    if (esc->switchboard_ticket != NULL) {
        memset(esc->switchboard_ticket, 0, strlen(esc->switchboard_ticket));
        escargot_clear_string(&esc->switchboard_ticket);
    }
    escargot_clear_string(&esc->switchboard_peer);
    escargot_clear_string(&esc->switchboard_payload_sender);
    esc->switchboard_payload_remaining = 0;
    if (esc->pending_message != NULL) {
        purple_debug_warning("escargot", "A queued message could not be delivered.\n");
        memset(esc->pending_message, 0, strlen(esc->pending_message));
    }
    escargot_clear_string(&esc->pending_message);
    escargot_clear_string(&esc->pending_recipient);
    if (esc->switchboard_input != NULL) {
        memset(esc->switchboard_input->str, 0, esc->switchboard_input->len);
        g_string_free(esc->switchboard_input, TRUE);
        esc->switchboard_input = NULL;
    }
    if (esc->switchboard_output != NULL) {
        memset(esc->switchboard_output->str, 0, esc->switchboard_output->len);
        g_string_free(esc->switchboard_output, TRUE);
        esc->switchboard_output = NULL;
    }
}

static gboolean escargot_switchboard_queue(EscargotConnection *esc,
                                            const gchar *data, gsize len)
{
    if (esc->switchboard_fd < 0 || esc->switchboard_output == NULL)
        return FALSE;
    g_string_append_len(esc->switchboard_output, data, len);
    if (esc->switchboard_write_id == 0)
        esc->switchboard_write_id = purple_input_add(
            esc->switchboard_fd, PURPLE_INPUT_WRITE,
            escargot_switchboard_write_cb, esc);
    return esc->switchboard_write_id != 0;
}

static void escargot_switchboard_write_cb(gpointer data, gint source,
                                          PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    gssize sent;
    (void)cond;

    if (esc->switchboard_output == NULL ||
        esc->switchboard_output->len == 0) {
        if (esc->switchboard_write_id != 0)
            purple_input_remove(esc->switchboard_write_id);
        esc->switchboard_write_id = 0;
        return;
    }

    sent = write(source, esc->switchboard_output->str,
                 esc->switchboard_output->len);
    if (sent < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return;
        escargot_switchboard_fail(esc, "Switchboard write failed");
        return;
    }
    if (sent == 0) {
        escargot_switchboard_fail(esc, "Switchboard stopped accepting data");
        return;
    }

    {
        gsize previous_len = esc->switchboard_output->len;
        g_string_erase(esc->switchboard_output, 0, sent);
        memset(esc->switchboard_output->str + esc->switchboard_output->len,
               0, previous_len - esc->switchboard_output->len);
    }
    if (esc->switchboard_output->len == 0) {
        purple_input_remove(esc->switchboard_write_id);
        esc->switchboard_write_id = 0;
    }
}

static gboolean escargot_switchboard_send_message(EscargotConnection *esc)
{
    gchar *plain;
    gchar *body;
    gchar *packet;
    gsize body_len;
    gsize packet_len;
    gboolean queued;

    if (!esc->switchboard_connected || esc->pending_message == NULL ||
        esc->pending_recipient == NULL)
        return FALSE;

    plain = purple_markup_strip_html(esc->pending_message);
    body = g_strdup_printf(
        "MIME-Version: 1.0\r\n"
        "Content-Type: text/plain; charset=UTF-8\r\n"
        "\r\n%s",
        plain != NULL ? plain : esc->pending_message);
    g_free(plain);
    body_len = strlen(body);
    packet = g_strdup_printf("MSG %u U %" G_GSIZE_FORMAT "\r\n%s",
        ++esc->switchboard_transaction, body_len, body);
    packet_len = strlen(packet);
    queued = escargot_switchboard_queue(esc, packet, packet_len);
    memset(packet, 0, packet_len);
    g_free(packet);
    g_free(body);

    if (queued) {
        memset(esc->pending_message, 0, strlen(esc->pending_message));
        escargot_clear_string(&esc->pending_message);
        escargot_clear_string(&esc->pending_recipient);
    }
    return queued;
}

static void escargot_switchboard_input_cb(gpointer data, gint source, PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    gchar buf[4096];
    gssize n;
    (void)cond;

    n = read(source, buf, sizeof(buf));
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
        return;
    if (n <= 0) {
        escargot_switchboard_fail(esc, "Switchboard connection closed");
        return;
    }

    g_string_append_len(esc->switchboard_input, buf, n);
    for (;;) {
        gchar *nl;
        gchar *line;
        gchar **parts;
        const gchar *fields[8];
        guint64 response_transaction;
        guint count = 0;
        guint i;

        if (esc->switchboard_payload_remaining > 0) {
            gsize take = MIN(esc->switchboard_payload_remaining,
                             esc->switchboard_input->len);
            if (take < esc->switchboard_payload_remaining)
                return;

            {
                gchar *payload = g_strndup(esc->switchboard_input->str, take);
                gchar *body_start = strstr(payload, "\r\n\r\n");
                if (body_start != NULL) {
                    gchar *body = body_start + 4;
                    gchar *content_type = g_strstr_len(
                        payload, body_start - payload, "Content-Type:");
                    gchar *message = NULL;

                    if (content_type != NULL &&
                        g_strstr_len(content_type, body_start - content_type,
                                     "text/html") != NULL)
                        message = purple_markup_strip_html(body);
                    else
                        message = g_strdup(body);

                    if (message != NULL && *message != '\0' &&
                        esc->switchboard_payload_sender != NULL) {
                        gchar *safe_message = g_markup_escape_text(message, -1);
                        serv_got_im(esc->gc, esc->switchboard_payload_sender,
                                    safe_message, 0, time(NULL));
                        memset(safe_message, 0, strlen(safe_message));
                        g_free(safe_message);
                    }
                    if (message != NULL)
                        memset(message, 0, strlen(message));
                    g_free(message);
                }
                memset(payload, 0, take);
                g_free(payload);
            }

            g_string_erase(esc->switchboard_input, 0, take);
            esc->switchboard_payload_remaining = 0;
            escargot_clear_string(&esc->switchboard_payload_sender);
            continue;
        }

        nl = memchr(esc->switchboard_input->str, '\n',
                    esc->switchboard_input->len);
        if (nl == NULL) {
            if (esc->switchboard_input->len > ESCARGOT_MAX_LINE)
                escargot_switchboard_fail(esc, "Oversized Switchboard line");
            return;
        }

        {
            gsize line_len = (gsize)(nl - esc->switchboard_input->str);
            if (line_len > ESCARGOT_MAX_LINE) {
                escargot_switchboard_fail(esc, "Oversized Switchboard line");
                return;
            }
            line = g_strndup(esc->switchboard_input->str, line_len);
            if (line_len > 0 && line[line_len - 1] == '\r')
                line[line_len - 1] = '\0';
            g_string_erase(esc->switchboard_input, 0, line_len + 1);
        }

        parts = g_strsplit_set(line, " \t", -1);
        for (i = 0; parts[i] != NULL && count < G_N_ELEMENTS(fields); i++) {
            if (*parts[i] != '\0')
                fields[count++] = parts[i];
        }

        if (esc->switchboard_waiting_ans && count >= 3 &&
            g_strcmp0(fields[0], "ANS") == 0 &&
            escargot_parse_uint64(fields[1], &response_transaction) &&
            response_transaction == esc->switchboard_transaction &&
            g_strcmp0(fields[2], "OK") == 0) {
            esc->switchboard_waiting_ans = FALSE;
            esc->switchboard_connected = TRUE;
            g_free(esc->switchboard_peer);
            esc->switchboard_peer = g_strdup(esc->pending_recipient);
            escargot_clear_string(&esc->pending_recipient);
        } else if (esc->switchboard_waiting_usr && count >= 3 &&
            g_strcmp0(fields[0], "USR") == 0 &&
            escargot_parse_uint64(fields[1], &response_transaction) &&
            response_transaction == esc->switchboard_transaction &&
            g_strcmp0(fields[2], "OK") == 0) {
            gchar *cal;
            esc->switchboard_waiting_usr = FALSE;
            esc->switchboard_waiting_cal = TRUE;
            esc->switchboard_transaction++;
            cal = g_strdup_printf("CAL %u %s\r\n",
                esc->switchboard_transaction, esc->pending_recipient);
            if (!escargot_switchboard_queue(esc, cal, strlen(cal)))
                escargot_switchboard_fail(
                    esc, "Could not invite the recipient to the Switchboard");
            g_free(cal);
        } else if (count >= 3 &&
                   g_strcmp0(fields[0], "CAL") == 0 &&
                   esc->switchboard_waiting_cal &&
                   escargot_parse_uint64(fields[1], &response_transaction) &&
                   response_transaction == esc->switchboard_transaction) {
            if (g_strcmp0(fields[2], "RINGING") != 0)
                escargot_switchboard_fail(
                    esc, "Escargot could not invite the recipient to the Switchboard");
        } else if (count >= 2 &&
                   g_strcmp0(fields[0], "JOI") == 0 &&
                   esc->switchboard_waiting_cal &&
                   g_ascii_strcasecmp(fields[1], esc->pending_recipient) == 0) {
            esc->switchboard_waiting_cal = FALSE;
            esc->switchboard_connected = TRUE;
            g_free(esc->switchboard_peer);
            esc->switchboard_peer = g_strdup(esc->pending_recipient);
            if (!escargot_switchboard_send_message(esc))
                escargot_switchboard_fail(
                    esc, "Could not queue the pending Switchboard message");
        } else if (count >= 4 && g_strcmp0(fields[0], "MSG") == 0) {
            gchar *endptr = NULL;
            gchar *length_text = g_strrstr(line, " ");
            guint64 payload_len;

            if (length_text == NULL || length_text[1] == '\0') {
                escargot_switchboard_fail(
                    esc, "Missing Switchboard message length");
                g_strfreev(parts);
                g_free(line);
                return;
            }

            payload_len = g_ascii_strtoull(length_text + 1, &endptr, 10);
            if (endptr == length_text + 1 || *endptr != '\0' ||
                payload_len > 1024 * 1024) {
                escargot_switchboard_fail(
                    esc, "Invalid Switchboard message length");
            } else {
                g_free(esc->switchboard_payload_sender);
                esc->switchboard_payload_sender = g_strdup(fields[1]);
                esc->switchboard_payload_remaining = (gsize)payload_len;
            }
        } else if (count >= 2 &&
                   g_strcmp0(fields[0], "BYE") == 0 &&
                   esc->switchboard_peer != NULL &&
                   g_ascii_strcasecmp(fields[1], esc->switchboard_peer) == 0) {
            escargot_switchboard_fail(
                esc, "The other participant left the Switchboard session");
        } else if (count > 0 &&
                   (g_strcmp0(fields[0], "OUT") == 0 ||
                    g_strcmp0(fields[0], "ERR") == 0 ||
                    g_ascii_isdigit(fields[0][0]))) {
            escargot_switchboard_fail(
                esc, "Escargot rejected or closed the Switchboard session");
        }

        g_strfreev(parts);
        g_free(line);
        if (esc->switchboard_fd < 0)
            return;
    }
}

static void escargot_switchboard_login_cb(gpointer data, gint source, const gchar *error_message)
{
    EscargotConnection *esc = data;
    gchar *cmd;
    esc->switchboard_connect_data = NULL;
    if (source < 0) {
        escargot_switchboard_fail(esc, error_message ? error_message : "Switchboard connect failed");
        return;
    }
    esc->switchboard_fd = source;
    esc->switchboard_input = g_string_new(NULL);
    esc->switchboard_output = g_string_new(NULL);
    esc->switchboard_read_id = purple_input_add(source, PURPLE_INPUT_READ, escargot_switchboard_input_cb, esc);
    if (esc->switchboard_read_id == 0) {
        escargot_switchboard_fail(esc, "Could not monitor the Switchboard connection");
        return;
    }
    if (esc->switchboard_incoming) {
        esc->switchboard_waiting_ans = TRUE;
        cmd = g_strdup_printf("ANS 1 %s %s %s\r\n",
            purple_account_get_username(purple_connection_get_account(esc->gc)),
            esc->switchboard_ticket ? esc->switchboard_ticket : "",
            esc->switchboard_session_id ? esc->switchboard_session_id : "");
    } else {
        esc->switchboard_waiting_usr = TRUE;
        cmd = g_strdup_printf("USR 1 %s %s\r\n",
            purple_account_get_username(purple_connection_get_account(esc->gc)),
            esc->switchboard_ticket ? esc->switchboard_ticket : "");
    }
    if (!escargot_switchboard_queue(esc, cmd, strlen(cmd)))
        escargot_switchboard_fail(esc, "Could not authenticate Switchboard session");
    if (esc->switchboard_ticket) {
        memset(esc->switchboard_ticket, 0, strlen(esc->switchboard_ticket));
        escargot_clear_string(&esc->switchboard_ticket);
    }
    memset(cmd, 0, strlen(cmd)); g_free(cmd);
}

static void escargot_switchboard_connect(EscargotConnection *esc)
{
    esc->switchboard_fd = -1;
    esc->switchboard_transaction = 1;
    esc->switchboard_connect_data = purple_proxy_connect(
        esc->gc, purple_connection_get_account(esc->gc),
        esc->switchboard_host, esc->switchboard_port,
        escargot_switchboard_login_cb, esc);
    if (esc->switchboard_connect_data == NULL)
        escargot_switchboard_fail(esc, "Unable to start Switchboard connection");
}

static int escargot_send_im(PurpleConnection *gc, const char *who, const char *message, PurpleMessageFlags flags)
{
    EscargotConnection *esc = gc->proto_data;
    gchar *cmd;
    (void)flags;
    if (!esc || esc->state != ESCARGOT_ONLINE) return -ENOTCONN;
    if (!who || !*who || !message) return -EINVAL;
    if (strlen(message) > 1024 * 1024) return -EINVAL;
    if (esc->pending_message) return -EAGAIN;
    g_free(esc->pending_recipient);
    esc->pending_recipient = g_strdup(who);
    esc->pending_message = g_strdup(message);
    if (esc->switchboard_connected && g_strcmp0(esc->switchboard_peer, who) == 0) {
        if (escargot_switchboard_send_message(esc))
            return strlen(message);
        escargot_switchboard_fail(esc, "Could not queue an outgoing Switchboard message");
        return -EIO;
    }
    if (esc->switchboard_host != NULL) {
        if (esc->switchboard_connect_data != NULL) {
            purple_proxy_connect_cancel(esc->switchboard_connect_data);
            esc->switchboard_connect_data = NULL;
        }
        if (esc->switchboard_fd >= 0) {
            if (esc->switchboard_read_id) purple_input_remove(esc->switchboard_read_id);
            if (esc->switchboard_write_id) purple_input_remove(esc->switchboard_write_id);
            close(esc->switchboard_fd);
        }
        esc->switchboard_fd = -1;
        esc->switchboard_read_id = esc->switchboard_write_id = 0;
        esc->switchboard_connected = esc->switchboard_waiting_usr = esc->switchboard_waiting_ans = esc->switchboard_waiting_cal = FALSE;
        esc->pending_switchboard_transaction = 0;
        esc->switchboard_incoming = FALSE;
        escargot_clear_string(&esc->switchboard_session_id);
        escargot_clear_string(&esc->switchboard_peer);
        escargot_clear_string(&esc->switchboard_host);
        if (esc->switchboard_ticket) {
            memset(esc->switchboard_ticket, 0, strlen(esc->switchboard_ticket));
            escargot_clear_string(&esc->switchboard_ticket);
        }
        if (esc->switchboard_input) { g_string_free(esc->switchboard_input, TRUE); esc->switchboard_input = NULL; }
        if (esc->switchboard_output) { g_string_free(esc->switchboard_output, TRUE); esc->switchboard_output = NULL; }
    }
    esc->transaction_id++;
    esc->pending_switchboard_transaction = esc->transaction_id;
    cmd = g_strdup_printf("XFR %u SB\r\n", esc->pending_switchboard_transaction);
    if (!escargot_send(esc, cmd)) {
        esc->pending_switchboard_transaction = 0;
        g_free(cmd); escargot_clear_string(&esc->pending_message);
        escargot_clear_string(&esc->pending_recipient); return -EIO;
    }
    g_free(cmd);
    return strlen(message);
}

static gboolean escargot_process_line(EscargotConnection *esc,
                                      const gchar *line)
{
    gchar **parts = g_strsplit_set(line, " \t", -1);
    gchar *tokens[16];
    guint count = 0, i;
    gboolean ok = TRUE;
    guint64 response_transaction;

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
        if (g_strcmp0(tokens[0], "XFR") == 0 && count >= 6 &&
            g_strcmp0(tokens[1], "3") == 0 &&
            g_strcmp0(tokens[2], "NS") == 0) {
            gchar **hp = g_strsplit(tokens[3], ":", 2);
            gchar *endptr = NULL;
            long port = hp[1] ? strtol(hp[1], &endptr, 10) : 0;
            if (esc->notification_redirects >= 3 ||
                !hp[0] || !*hp[0] ||
                strpbrk(hp[0], "/\\r\n \t") != NULL ||
                !hp[1] || !endptr || *endptr ||
                port < 1 || port > 65535 ||
                g_strcmp0(tokens[4], "0") != 0) {
                g_strfreev(hp);
                g_strfreev(parts);
                escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                    _("Escargot returned an invalid or repeated notification-server redirect."));
                return FALSE;
            }

            if (esc->read_id != 0) {
                purple_input_remove(esc->read_id);
                esc->read_id = 0;
            }
            if (esc->write_id != 0) {
                purple_input_remove(esc->write_id);
                esc->write_id = 0;
            }
            if (esc->fd >= 0) {
                close(esc->fd);
                esc->fd = -1;
            }
            g_string_set_size(esc->input, 0);
            memset(esc->output->str, 0, esc->output->len);
            g_string_set_size(esc->output, 0);
            g_free(esc->notification_host);
            esc->notification_host = g_strdup(hp[0]);
            esc->notification_port = (gint)port;
            esc->notification_redirects++;
            esc->state = ESCARGOT_WAIT_VER;
            g_strfreev(hp);
            purple_debug_info("escargot",
                "Following notification-server redirect (%u).\n",
                esc->notification_redirects);
            escargot_connect_notification(esc);
            g_strfreev(parts);
            return FALSE;
        }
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
        if (g_strcmp0(tokens[0], "USR") == 0 && count >= 6 &&
            g_strcmp0(tokens[1], "4") == 0 &&
            g_strcmp0(tokens[2], "OK") == 0) {
            gchar *display_name = g_strdup(purple_url_decode(tokens[4]));
            purple_connection_set_display_name(esc->gc,
                display_name != NULL && *display_name != '\0'
                    ? display_name : tokens[3]);
            g_free(display_name);
            esc->state = ESCARGOT_WAIT_SYN;
            esc->transaction_id = 5;
            purple_connection_update_progress(esc->gc,
                _("Synchronizing Escargot contacts"), 3, 4);
            if (!escargot_send(esc, "SYN 5 0 0\r\n")) {
                g_strfreev(parts);
                escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                              _("Could not request the Escargot contact list."));
                return FALSE;
            }
            g_strfreev(parts);
            return TRUE;
        }
        g_strfreev(parts);
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_AUTHENTICATION_FAILED,
                      _("Escargot rejected the Passport ticket."));
        return FALSE;

    case ESCARGOT_WAIT_SYN:
        /* SBS is an unsolicited MSNP11+ mobile-credit notice after USR OK. */
        if (g_strcmp0(tokens[0], "SBS") == 0) {
            break;
        }
        if (g_strcmp0(tokens[0], "SYN") != 0 || count < 6 ||
            g_strcmp0(tokens[1], "5") != 0) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Escargot returned an invalid contact synchronization response."));
            return FALSE;
        }
        {
            guint64 contacts_expected;
            guint64 groups_expected;
            if (!escargot_parse_uint64(tokens[4], &contacts_expected) ||
                !escargot_parse_uint64(tokens[5], &groups_expected) ||
                contacts_expected > 100000 || groups_expected > 10000) {
                g_strfreev(parts);
                escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                    _("Escargot returned invalid roster synchronization counts."));
                return FALSE;
            }
            esc->contacts_expected = (guint)contacts_expected;
            esc->groups_expected = (guint)groups_expected;
        }
        esc->contacts_received = 0;
        esc->groups_received = 0;
        esc->state = ESCARGOT_SYNCING;
        escargot_maybe_finish_sync(esc);
        break;

    case ESCARGOT_SYNCING:
    case ESCARGOT_WAIT_CHG:
    case ESCARGOT_ONLINE:
        if (g_strcmp0(tokens[0], "LSG") == 0 && count >= 3) {
            gchar *group_name = g_strdup(purple_url_decode(tokens[2]));
            g_hash_table_replace(esc->groups, g_strdup(tokens[1]),
                g_strdup(group_name != NULL && *group_name != '\0'
                    ? group_name : "Other Contacts"));
            esc->groups_received++;
            g_free(group_name);
            escargot_maybe_finish_sync(esc);
        } else if (g_strcmp0(tokens[0], "LST") == 0 && count >= 4) {
            escargot_add_contact(esc, tokens[1], tokens[2], tokens[3],
                                 count >= 5 ? tokens[4] : NULL);
            esc->contacts_received++;
            escargot_maybe_finish_sync(esc);
        } else if (g_strcmp0(tokens[0], "ILN") == 0 && count >= 5) {
            escargot_update_presence(esc, tokens[2], tokens[3]);
        } else if (g_strcmp0(tokens[0], "NLN") == 0 && count >= 3) {
            escargot_update_presence(esc, tokens[1], tokens[2]);
        } else if (g_strcmp0(tokens[0], "FLN") == 0 && count >= 2) {
            escargot_update_presence(esc, "FLN", tokens[1]);
        } else if (g_strcmp0(tokens[0], "CHG") == 0 &&
                   esc->state == ESCARGOT_WAIT_CHG && count >= 3 &&
                   escargot_parse_uint64(tokens[1], &response_transaction) &&
                   response_transaction == esc->initial_status_transaction &&
                   g_strcmp0(tokens[2], "NLN") == 0) {
            esc->state = ESCARGOT_ONLINE;
            purple_connection_update_progress(esc->gc,
                _("Connected to Escargot"), 3, 4);
            purple_connection_set_state(esc->gc, PURPLE_CONNECTED);
            purple_debug_info("escargot",
                "Authenticated MSNP12 notification session is online.\n");
        } else if (g_strcmp0(tokens[0], "QNG") == 0) {
            /* Server keepalive acknowledgement. */
        } else if (g_strcmp0(tokens[0], "PNG") == 0) {
            (void)escargot_send(esc, "QNG 60\r\n");
        } else if (g_strcmp0(tokens[0], "GTC") == 0 ||
                   g_strcmp0(tokens[0], "BLP") == 0 ||
                   g_strcmp0(tokens[0], "PRP") == 0 ||
                   g_strcmp0(tokens[0], "BPR") == 0) {
            /* Account settings are currently read-only in this PRPL. */
        } else if (g_strcmp0(tokens[0], "RNG") == 0 && count >= 7 &&
                   g_strcmp0(tokens[3], "CKI") == 0) {
            gchar **hp;
            gchar *endptr = NULL;
            long port;
            if (esc->switchboard_host != NULL ||
                esc->switchboard_fd >= 0 ||
                esc->switchboard_connect_data != NULL) {
                purple_debug_warning("escargot",
                    "Ignoring an incoming invitation while another Switchboard is active.\n");
            } else {
                hp = g_strsplit(tokens[2], ":", 2);
                port = hp[1] ? strtol(hp[1], &endptr, 10) : 0;
                if (!hp[0] || !*hp[0] ||
                    strpbrk(hp[0], "/\\r\n \t") != NULL ||
                    !hp[1] || !endptr || *endptr ||
                    port < 1 || port > 65535 ||
                    !*tokens[1] || !*tokens[4] || !*tokens[5]) {
                    purple_debug_warning("escargot",
                        "Ignoring an invalid incoming Switchboard invitation.\n");
                } else {
                    esc->switchboard_host = g_strdup(hp[0]);
                    esc->switchboard_port = (gint)port;
                    esc->switchboard_ticket = g_strdup(tokens[4]);
                    esc->switchboard_session_id = g_strdup(tokens[1]);
                    esc->pending_recipient = g_strdup(tokens[5]);
                    esc->switchboard_incoming = TRUE;
                    escargot_switchboard_connect(esc);
                }
                g_strfreev(hp);
            }
        } else if (g_strcmp0(tokens[0], "XFR") == 0 && count >= 6 &&
                   g_strcmp0(tokens[2], "SB") == 0 &&
                   escargot_parse_uint64(tokens[1], &response_transaction) &&
                   response_transaction == esc->pending_switchboard_transaction &&
                   g_strcmp0(tokens[4], "CKI") == 0 && *tokens[5] != '\0') {
            gchar **hp = g_strsplit(tokens[3], ":", 2);
            gchar *endptr = NULL;
            long port = hp[1] ? strtol(hp[1], &endptr, 10) : 0;
            if (!hp[0] || !*hp[0] ||
                strpbrk(hp[0], "/\\r\n \t") != NULL ||
                !hp[1] || !endptr || *endptr ||
                port < 1 || port > 65535) {
                g_strfreev(hp);
                g_strfreev(parts);
                escargot_switchboard_fail(esc, "Invalid Switchboard redirect");
                return FALSE;
            }
            g_free(esc->switchboard_host);
            esc->switchboard_host = g_strdup(hp[0]);
            esc->switchboard_port = (gint)port;
            g_free(esc->switchboard_ticket);
            esc->switchboard_ticket = g_strdup(tokens[5]);
            g_strfreev(hp);
            escargot_switchboard_connect(esc);
        } else if (g_strcmp0(tokens[0], "XFR") == 0 &&
                   count >= 3 && g_strcmp0(tokens[2], "SB") == 0) {
            escargot_switchboard_fail(
                esc, "Escargot returned an invalid Switchboard redirect");
        } else if (g_strcmp0(tokens[0], "CHL") == 0 && count >= 3) {
            gchar *challenge = g_strconcat(tokens[2],
                                            "Q1P7W2E4J9R8U3S5", NULL);
            gchar *digest = g_compute_checksum_for_string(
                G_CHECKSUM_MD5, challenge, -1);
            gchar *command;
            esc->transaction_id++;
            command = g_strdup_printf(
                "QRY %u msmsgs@msnmsgr.com 32\r\n%s",
                esc->transaction_id, digest);
            g_free(challenge);
            g_free(digest);
            if (!escargot_send(esc, command)) {
                g_free(command);
                g_strfreev(parts);
                escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                              _("Could not answer the Escargot server challenge."));
                return FALSE;
            }
            g_free(command);
        } else if (g_strcmp0(tokens[0], "QRY") == 0) {
            /* Acknowledgement for the client challenge response. */
        } else if (g_strcmp0(tokens[0], "OUT") == 0) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Escargot ended the notification session."));
            return FALSE;
        } else if (g_strcmp0(tokens[0], "ERR") == 0 ||
                   g_ascii_isdigit(tokens[0][0])) {
            g_strfreev(parts);
            escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                          _("Escargot returned an error during notification session setup."));
            return FALSE;
        }
        break;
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
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return;
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not read from the Escargot notification server."));
        return;
    }

    g_string_append_len(esc->input, buffer, received);
    for (;;) {
        gchar *newline;
        gchar *line;
        gsize line_len;

        /*
         * Notification-server MSG commands contain a length-prefixed
         * payload. Consume it as bytes before parsing the next command.
         */
        if (esc->notification_payload_remaining > 0) {
            if (esc->input->len < esc->notification_payload_remaining)
                return;
            memset(esc->input->str, 0,
                   esc->notification_payload_remaining);
            g_string_erase(esc->input, 0,
                           esc->notification_payload_remaining);
            esc->notification_payload_remaining = 0;
            continue;
        }

        newline = memchr(esc->input->str, '\n', esc->input->len);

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
        /*
         * NS MSG is a service/profile message, not a chat message. Its
         * final parameter is the exact payload byte length. The payload
         * can contain CRLF, so it must never enter the line parser.
         */
        {
            gchar **header_parts = g_strsplit_set(line, " \t", -1);
            guint header_count = 0, header_index;
            guint64 payload_length = 0;
            gchar *length_token = NULL;

            for (header_index = 0;
                 header_parts[header_index] != NULL;
                 header_index++) {
                if (header_parts[header_index][0] != '\0') {
                    header_count++;
                    length_token = header_parts[header_index];
                }
            }

            if (header_count == 4 &&
                g_strcmp0(header_parts[0], "MSG") == 0 &&
                escargot_parse_uint64(length_token, &payload_length) &&
                payload_length <= 1024 * 1024) {
                esc->notification_payload_remaining = (gsize)payload_length;
                g_strfreev(header_parts);
                g_free(line);
                continue;
            }
            g_strfreev(header_parts);
        }

        if (!escargot_process_line(esc, line)) {
            g_free(line);
            return;
        }
        g_free(line);
    }
}

static void escargot_connect_notification(EscargotConnection *esc)
{
    esc->connect_data = purple_proxy_connect(
        esc->gc, purple_connection_get_account(esc->gc),
        esc->notification_host, esc->notification_port,
        escargot_login_cb, esc);
    if (esc->connect_data == NULL)
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            _("Unable to start the connection to the Escargot notification server."));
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
    if (esc->read_id == 0) {
        escargot_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
                      _("Could not monitor the Escargot notification connection."));
        return;
    }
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
    if (esc->passport_write_id != 0) {
        purple_input_remove(esc->passport_write_id);
        esc->passport_write_id = 0;
    }
    if (esc->passport_request != NULL) {
        memset(esc->passport_request, 0, esc->passport_request_len);
        g_free(esc->passport_request);
        esc->passport_request = NULL;
        esc->passport_request_len = esc->passport_request_written = 0;
    }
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
    if (received == (size_t)-1 &&
        (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
        return;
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

static void escargot_passport_write_cb(gpointer data, gint source,
                                         PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    size_t written;
    (void)source;
    (void)cond;

    if (esc->ssl == NULL || esc->passport_request == NULL ||
        esc->passport_write_id == 0)
        return;

    written = purple_ssl_write(esc->ssl,
        esc->passport_request + esc->passport_request_written,
        esc->passport_request_len - esc->passport_request_written);
    if (written == (size_t)-1) {
        if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
            return;
        escargot_passport_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            _("Could not send the HTTPS Passport request to Escargot."));
        return;
    }
    if (written == 0) {
        escargot_passport_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            _("The Escargot Passport connection stopped accepting data."));
        return;
    }

    esc->passport_request_written += written;
    if (esc->passport_request_written < esc->passport_request_len)
        return;

    purple_input_remove(esc->passport_write_id);
    esc->passport_write_id = 0;
    memset(esc->passport_request, 0, esc->passport_request_len);
    g_free(esc->passport_request);
    esc->passport_request = NULL;
    esc->passport_request_len = esc->passport_request_written = 0;

    esc->http_input = g_string_new(NULL);
    purple_ssl_input_add(esc->ssl, escargot_passport_input, esc);
}

static void escargot_passport_connected(gpointer data, PurpleSslConnection *gsc,
                                        PurpleInputCondition cond)
{
    EscargotConnection *esc = data;
    PurpleAccount *account = purple_connection_get_account(esc->gc);
    const gchar *username = purple_account_get_username(account);
    const gchar *password = purple_account_get_password(account);
    gchar *encoded_user, *encoded_password, *request;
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

    esc->passport_request = request;
    esc->passport_request_len = strlen(request);
    esc->passport_request_written = 0;
    esc->passport_write_id = purple_input_add(
        gsc->fd, PURPLE_INPUT_WRITE, escargot_passport_write_cb, esc);
    if (esc->passport_write_id == 0) {
        escargot_passport_fail(esc, PURPLE_CONNECTION_ERROR_NETWORK_ERROR,
            _("Could not monitor the Escargot Passport connection."));
        return;
    }
    escargot_passport_write_cb(esc, gsc->fd, PURPLE_INPUT_WRITE);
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
    esc->notification_host = g_strdup(server);
    esc->notification_port = port;
    esc->fd = -1;
    esc->switchboard_fd = -1;
    esc->input = g_string_new(NULL);
    esc->output = g_string_new(NULL);
    esc->groups = g_hash_table_new_full(g_str_hash, g_str_equal,
                                        g_free, g_free);
    gc->proto_data = esc;

    purple_connection_update_progress(gc, _("Connecting to notification server"), 1, 2);
    escargot_connect_notification(esc);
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
    if (esc->switchboard_connect_data != NULL) {
        purple_proxy_connect_cancel(esc->switchboard_connect_data);
        esc->switchboard_connect_data = NULL;
    }
    if (esc->read_id != 0)
        purple_input_remove(esc->read_id);
    if (esc->write_id != 0)
        purple_input_remove(esc->write_id);
    if (esc->passport_write_id != 0) {
        purple_input_remove(esc->passport_write_id);
        esc->passport_write_id = 0;
    }
    if (esc->passport_request != NULL) {
        memset(esc->passport_request, 0, esc->passport_request_len);
        g_free(esc->passport_request);
        esc->passport_request = NULL;
    }
    if (esc->ssl != NULL) {
        purple_ssl_close(esc->ssl);
        esc->ssl = NULL;
    }
    if (esc->fd >= 0)
        close(esc->fd);
    if (esc->switchboard_read_id) purple_input_remove(esc->switchboard_read_id);
    if (esc->switchboard_write_id) purple_input_remove(esc->switchboard_write_id);
    if (esc->switchboard_fd >= 0) close(esc->switchboard_fd);
    g_free(esc->switchboard_host);
    if (esc->switchboard_ticket) { memset(esc->switchboard_ticket, 0, strlen(esc->switchboard_ticket)); g_free(esc->switchboard_ticket); }
    g_free(esc->pending_recipient);
    if (esc->pending_message != NULL)
        memset(esc->pending_message, 0, strlen(esc->pending_message));
    g_free(esc->pending_message);
    g_free(esc->switchboard_peer);
    g_free(esc->switchboard_session_id);
    g_free(esc->switchboard_payload_sender);
    if (esc->switchboard_input) {
        memset(esc->switchboard_input->str, 0, esc->switchboard_input->len);
        g_string_free(esc->switchboard_input, TRUE);
    }
    if (esc->switchboard_output) { memset(esc->switchboard_output->str, 0, esc->switchboard_output->len); g_string_free(esc->switchboard_output, TRUE); }
    if (esc->input != NULL)
        g_string_free(esc->input, TRUE);
    if (esc->output != NULL) {
        memset(esc->output->str, 0, esc->output->len);
        g_string_free(esc->output, TRUE);
    }
    if (esc->groups != NULL)
        g_hash_table_destroy(esc->groups);
    if (esc->http_input != NULL) {
        memset(esc->http_input->str, 0, esc->http_input->len);
        g_string_free(esc->http_input, TRUE);
    }
    if (esc->passport_ticket != NULL) {
        memset(esc->passport_ticket, 0, strlen(esc->passport_ticket));
        g_free(esc->passport_ticket);
    }
    g_free(esc->passport_host);
    g_free(esc->notification_host);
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

static void escargot_keepalive(PurpleConnection *gc)
{
    EscargotConnection *esc = gc->proto_data;
    if (esc != NULL && esc->state == ESCARGOT_ONLINE)
        (void)escargot_send(esc, "PNG\r\n");
}

static void escargot_set_status(PurpleAccount *account, PurpleStatus *status)
{
    PurpleConnection *gc = purple_account_get_connection(account);
    EscargotConnection *esc;
    const gchar *status_id;
    const gchar *msnp_status;
    gchar *command;

    if (gc == NULL || (esc = gc->proto_data) == NULL ||
        esc->state != ESCARGOT_ONLINE)
        return;

    status_id = purple_status_get_id(status);
    if (g_strcmp0(status_id, "available") == 0)
        msnp_status = "NLN";
    else if (g_strcmp0(status_id, "away") == 0)
        msnp_status = "AWY";
    else
        return;

    esc->transaction_id++;
    command = g_strdup_printf("CHG %u %s 0\r\n",
                              esc->transaction_id, msnp_status);
    (void)escargot_send(esc, command);
    g_free(command);
}

static PurplePluginProtocolInfo prpl_info = {
    .options = 0,
    .icon_spec = NO_BUDDY_ICONS,
    .list_icon = escargot_list_icon,
    .status_types = escargot_status_types,
    .login = escargot_login,
    .close = escargot_close,
    .keepalive = escargot_keepalive,
    .set_status = escargot_set_status,
    .send_im = escargot_send_im,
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
