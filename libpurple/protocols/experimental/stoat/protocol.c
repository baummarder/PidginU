/*
 * Stoat native libpurple protocol scaffold for PidginU.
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

#define PROTOCOL_ID "prpl-stoat"

static const char *
stoat_list_icon(PurpleAccount *account, PurpleBuddy *buddy)
{
    (void)account;
    (void)buddy;
    return "stoat";
}

static GList *
stoat_status_types(PurpleAccount *account)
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
stoat_login(PurpleAccount *account)
{
    PurpleConnection *connection = purple_account_get_connection(account);

    purple_debug_info("stoat",
                      "Login requested, but this protocol scaffold is not implemented.\n");

    purple_connection_error_reason(
        connection,
        PURPLE_CONNECTION_ERROR_OTHER_ERROR,
        _("This PidginU protocol is a development scaffold; network support is not implemented yet."));
}

static void
stoat_close(PurpleConnection *connection)
{
    (void)connection;
}

static PurplePluginProtocolInfo protocol_info = {
    .options = OPT_PROTO_NO_PASSWORD,
    .icon_spec = NO_BUDDY_ICONS,
    .list_icon = stoat_list_icon,
    .status_types = stoat_status_types,
    .login = stoat_login,
    .close = stoat_close,
    .struct_size = sizeof(PurplePluginProtocolInfo)
};

static void
stoat_init(PurplePlugin *plugin)
{
    (void)plugin;
}

static PurplePluginInfo plugin_info = {
    .magic = PURPLE_PLUGIN_MAGIC,
    .major_version = PURPLE_MAJOR_VERSION,
    .minor_version = PURPLE_MINOR_VERSION,
    .type = PURPLE_PLUGIN_PROTOCOL,
    .id = PROTOCOL_ID,
    .name = "Stoat (development scaffold)",
    .version = DISPLAY_VERSION,
    .summary = N_("Native libpurple 2 protocol scaffold for Stoat (formerly Revolt)."),
    .description = N_("Development placeholder only. Login is intentionally disabled until the protocol backend is implemented."),
    .author = "PidginU contributors",
    .homepage = "https://github.com/baummarder/PidginU",
    .extra_info = &protocol_info
};

PURPLE_INIT_PLUGIN(stoat, stoat_init, plugin_info)
