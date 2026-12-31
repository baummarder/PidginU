/*
 * SIP SIMPLE native libpurple 2 protocol scaffold for PidginU.
 *
 * Placeholder only: no SIP registration, authentication, messaging, or
 * presence network implementation. This targets SIP SIMPLE instant messaging
 * (RFC 3428), not VoIP calling or RTP media.
 */

#define PURPLE_PLUGINS
#include "internal.h"
#include "account.h"
#include "connection.h"
#include "debug.h"
#include "prpl.h"
#include "status.h"
#include "version.h"

#define PROTOCOL_ID "prpl-sip-simple"

static const char *
sip_list_icon(PurpleAccount *account, PurpleBuddy *buddy)
{
    (void)account;
    (void)buddy;
    return "sip";
}

static GList *
sip_status_types(PurpleAccount *account)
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
sip_login(PurpleAccount *account)
{
    PurpleConnection *connection = purple_account_get_connection(account);
    purple_debug_info("sip-simple",
        "Login requested, but SIP SIMPLE support is not implemented.\\n");
    purple_connection_error_reason(connection,
        PURPLE_CONNECTION_ERROR_OTHER_ERROR,
        _("SIP SIMPLE is a development scaffold; registration and messaging are not implemented."));
}

static void
sip_close(PurpleConnection *connection)
{
    (void)connection;
}

static PurplePluginProtocolInfo protocol_info = {
    .options = 0,
    .icon_spec = NO_BUDDY_ICONS,
    .list_icon = sip_list_icon,
    .status_types = sip_status_types,
    .login = sip_login,
    .close = sip_close,
    .struct_size = sizeof(PurplePluginProtocolInfo)
};

static void
sip_init(PurplePlugin *plugin)
{
    (void)plugin;
}

static PurplePluginInfo plugin_info = {
    .magic = PURPLE_PLUGIN_MAGIC,
    .major_version = PURPLE_MAJOR_VERSION,
    .minor_version = PURPLE_MINOR_VERSION,
    .type = PURPLE_PLUGIN_PROTOCOL,
    .id = PROTOCOL_ID,
    .name = "SIP SIMPLE (development scaffold)",
    .version = DISPLAY_VERSION,
    .summary = N_("Native libpurple 2 protocol scaffold for SIP SIMPLE messaging."),
    .description = N_("Placeholder only. Login is disabled; this does not implement VoIP calling."),
    .author = "PidginU contributors",
    .homepage = "https://github.com/baummarder/PidginU",
    .extra_info = &protocol_info
};

PURPLE_INIT_PLUGIN(sip_simple, sip_init, plugin_info)
