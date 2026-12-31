/*
 * Signal native libpurple 2 protocol scaffold for PidginU.
 *
 * Placeholder only: no Signal authentication, cryptography, or network I/O.
 * Do not implement Signal cryptography in this file. A real implementation
 * requires a separately audited, maintained libsignal-compatible backend.
 */

#define PURPLE_PLUGINS
#include "internal.h"
#include "account.h"
#include "connection.h"
#include "debug.h"
#include "prpl.h"
#include "status.h"
#include "version.h"

#define PROTOCOL_ID "prpl-signal"

static const char *
signal_list_icon(PurpleAccount *account, PurpleBuddy *buddy)
{
    (void)account;
    (void)buddy;
    return "signal";
}

static GList *
signal_status_types(PurpleAccount *account)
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
signal_login(PurpleAccount *account)
{
    PurpleConnection *connection = purple_account_get_connection(account);
    purple_debug_info("signal",
        "Login requested, but the Signal backend is not implemented.\\n");
    purple_connection_error_reason(connection,
        PURPLE_CONNECTION_ERROR_OTHER_ERROR,
        _("Signal support is a development scaffold; no authentication or messaging backend is available."));
}

static void
signal_close(PurpleConnection *connection)
{
    (void)connection;
}

static PurplePluginProtocolInfo protocol_info = {
    .options = 0,
    .icon_spec = NO_BUDDY_ICONS,
    .list_icon = signal_list_icon,
    .status_types = signal_status_types,
    .login = signal_login,
    .close = signal_close,
    .struct_size = sizeof(PurplePluginProtocolInfo)
};

static void
signal_init(PurplePlugin *plugin)
{
    (void)plugin;
}

static PurplePluginInfo plugin_info = {
    .magic = PURPLE_PLUGIN_MAGIC,
    .major_version = PURPLE_MAJOR_VERSION,
    .minor_version = PURPLE_MINOR_VERSION,
    .type = PURPLE_PLUGIN_PROTOCOL,
    .id = PROTOCOL_ID,
    .name = "Signal (development scaffold)",
    .version = DISPLAY_VERSION,
    .summary = N_("Native libpurple 2 protocol scaffold for Signal."),
    .description = N_("Placeholder only. Login is disabled until a maintained and audited Signal backend is integrated."),
    .author = "PidginU contributors",
    .homepage = "https://github.com/baummarder/PidginU",
    .extra_info = &protocol_info
};

PURPLE_INIT_PLUGIN(signal, signal_init, plugin_info)
