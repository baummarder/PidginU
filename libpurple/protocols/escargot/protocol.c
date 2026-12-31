#define PURPLE_PLUGINS
#include "internal.h"
#include "account.h"
#include "accountopt.h"
#include "connection.h"
#include "debug.h"
#include "prpl.h"
#include "status.h"
#include "version.h"

#define PROTOCOL_ID "prpl-escargot"

static const char *escargot_list_icon(PurpleAccount *account, PurpleBuddy *buddy)
{
    (void)account; (void)buddy;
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

static void escargot_login(PurpleAccount *account)
{
    PurpleConnection *gc = purple_account_get_connection(account);
    purple_debug_info("escargot", "Escargot transport is not yet implemented.\n");
    purple_connection_error_reason(gc, PURPLE_CONNECTION_ERROR_OTHER_ERROR,
        _("Escargot account settings are saved, but network login is not implemented yet."));
}

static void escargot_close(PurpleConnection *gc) { (void)gc; }

static void escargot_init(PurplePlugin *plugin)
{
    PurplePluginProtocolInfo *prpl = PURPLE_PLUGIN_PROTOCOL_INFO(plugin);
    PurpleAccountOption *option;

    option = purple_account_option_string_new(_("Server"), "server", "escargot.chat");
    prpl->protocol_options = g_list_append(prpl->protocol_options, option);

    option = purple_account_option_int_new(_("Server port"), "port", 1863);
    prpl->protocol_options = g_list_append(prpl->protocol_options, option);

    option = purple_account_option_bool_new(_("Use TLS (when supported by server)"), "use_tls", TRUE);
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
    N_("Escargot protocol"), N_("Native Escargot protocol support for PidginU."),
    "PidginU contributors", "https://github.com/baummarder/PidginU",
    NULL, NULL, NULL, NULL, &prpl_info, NULL, NULL, NULL,
    NULL, NULL, NULL
};

PURPLE_INIT_PLUGIN(escargot, escargot_init, info)
