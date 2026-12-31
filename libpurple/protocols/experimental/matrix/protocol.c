/*
 * Matrix native libpurple protocol scaffold for PidginU.
 *
 * This file intentionally contains no network implementation. It registers
 * the protocol with libpurple and fails login clearly until the backend is
 * implemented. Keep all protocol I/O on libpurple's main event-loop thread.
 */

#define PURPLE_PLUGINS

#include "internal.h"

#include "account.h"
#include "connection.h"
#include "debug.h"
#include "prpl.h"
#include "status.h"
#include "version.h"

#define PROTOCOL_ID "prpl-matrix"

static const char *
matrix_list_icon(PurpleAccount *account, PurpleBuddy *buddy)
{
    (void)account;
    (void)buddy;
    return "matrix";
}

static GList *
matrix_status_types(PurpleAccount *account)
{
    GList *types = NULL;

    (void)account;

    types = g_list_append(types,
        purple_status_type_new_full(PURPLE_STATUS_AVAILABLE,
                                    "available", _("Available"),
                                    TRUE, TRUE, FALSE));
    types = g_list_append(types,
        purple_status_type_new_full(PURPLE_STATUS_OFFLINE,
                                    "offline", _("Offline"),
                                    TRUE, TRUE, FALSE));

    return types;
}

static void
matrix_login(PurpleAccount *account)
{
    PurpleConnection *connection = purple_account_get_connection(account);

    purple_debug_info("matrix",
                      "Login requested, but this protocol scaffold is not implemented.\n");

    purple_connection_error_reason(
        connection,
        PURPLE_CONNECTION_ERROR_OTHER_ERROR,
        _("This PidginU protocol is a development scaffold; network support is not implemented yet."));
}

static void
matrix_close(PurpleConnection *connection)
{
    (void)connection;
}

static PurplePluginProtocolInfo protocol_info = {
    .options = OPT_PROTO_NO_PASSWORD,
    .icon_spec = NO_BUDDY_ICONS,
    .list_icon = matrix_list_icon,
    .status_types = matrix_status_types,
    .login = matrix_login,
    .close = matrix_close,
    .struct_size = sizeof(PurplePluginProtocolInfo)
};

static void
matrix_init(PurplePlugin *plugin)
{
    (void)plugin;
}

static PurplePluginInfo plugin_info = {
    .magic = PURPLE_PLUGIN_MAGIC,
    .major_version = PURPLE_MAJOR_VERSION,
    .minor_version = PURPLE_MINOR_VERSION,
    .type = PURPLE_PLUGIN_PROTOCOL,
    .id = PROTOCOL_ID,
    .name = "Matrix (development scaffold)",
    .version = DISPLAY_VERSION,
    .summary = N_("Native libpurple 2 protocol scaffold for Matrix homeservers."),
    .description = N_("Development placeholder only. Login is intentionally disabled until the protocol backend is implemented."),
    .author = "PidginU contributors",
    .homepage = "https://github.com/baummarder/PidginU",
    .extra_info = &protocol_info
};

PURPLE_INIT_PLUGIN(matrix, matrix_init, plugin_info)
