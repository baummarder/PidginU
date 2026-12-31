#define PURPLE_PLUGINS
#include "internal.h"
#include "account.h"
#include "accountopt.h"
#include "connection.h"
#include "debug.h"
#include "prpl.h"
#include "status.h"
#include "version.h"

#define PROTOCOL_ID "prpl-signal"

static const char *signal_list_icon(PurpleAccount *account, PurpleBuddy *buddy)
{
    (void)account; (void)buddy;
    return "signal";
}

static GList *signal_status_types(PurpleAccount *account)
{
    GList *types = NULL;
    (void)account;
    types = g_list_append(types, purple_status_type_new_full(
        PURPLE_STATUS_AVAILABLE, "available", _("Available"), TRUE, TRUE, FALSE));
    types = g_list_append(types, purple_status_type_new_full(
        PURPLE_STATUS_OFFLINE, "offline", _("Offline"), TRUE, TRUE, FALSE));
    return types;
}

static void signal_login(PurpleAccount *account)
{
    PurpleConnection *gc = purple_account_get_connection(account);
    purple_debug_info("signal", "Signal backend is not configured.\n");
    purple_connection_error_reason(gc, PURPLE_CONNECTION_ERROR_OTHER_ERROR,
        _("Signal account settings are saved, but device linking and network login are not implemented yet."));
}

static void signal_close(PurpleConnection *gc) { (void)gc; }

static void signal_init(PurplePlugin *plugin)
{
    PurplePluginProtocolInfo *prpl = PURPLE_PLUGIN_PROTOCOL_INFO(plugin);
    PurpleAccountOption *option;

    option = purple_account_option_string_new(_("Device name"), "device_name", "PidginU");
    prpl->protocol_options = g_list_append(prpl->protocol_options, option);

    option = purple_account_option_bool_new(_("Link as a secondary device"), "link_device", TRUE);
    prpl->protocol_options = g_list_append(prpl->protocol_options, option);
}

static PurplePluginProtocolInfo prpl_info = {
    .options = OPT_PROTO_NO_PASSWORD,
    .icon_spec = NO_BUDDY_ICONS,
    .list_icon = signal_list_icon,
    .status_types = signal_status_types,
    .login = signal_login,
    .close = signal_close,
    .struct_size = sizeof(PurplePluginProtocolInfo)
};

static PurplePluginInfo info = {
    PURPLE_PLUGIN_MAGIC, PURPLE_MAJOR_VERSION, PURPLE_MINOR_VERSION,
    PURPLE_PLUGIN_PROTOCOL, NULL, 0, NULL, PURPLE_PRIORITY_DEFAULT,
    PROTOCOL_ID, "Signal", DISPLAY_VERSION,
    N_("Signal protocol"), N_("Signal protocol integration for PidginU."),
    "PidginU contributors", "https://github.com/baummarder/PidginU",
    NULL, NULL, NULL, NULL, &prpl_info, NULL, NULL, NULL,
    NULL, NULL, NULL
};

PURPLE_INIT_PLUGIN(signal, signal_init, info)
