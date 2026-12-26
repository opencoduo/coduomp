#include <stdint.h>
#include <string.h>

#include "../module/ui_functions.h"
#include "../module/ui_globals.h"
#include "client/common/client_branding.h"
#include "client/common/client_legacy_crt.h"

enum {
    UI_SERVER_INFO_SIZE = 1024,
    UI_SERVER_FEEDER = 2,
    UI_SERVER_REBUILD_FINAL = 2,
    UI_ALL_SERVERS = -1,
    UI_SERVER_LIST_RETRY_MILLISECONDS = 500
};

// Source: uo_ui_mp_x86.dll 0x4000d8e0..0x4000deca
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000d8e0_4000deca.mcode
// Exact same-module PPC symbol: UI_BuildServerDisplayList.
void UI_BuildServerDisplayList(int32_t force)
{
    char serverInfo[UI_SERVER_INFO_SIZE];
    int32_t serverCount;
    int32_t server;

    if (force == 0 &&
        uiInfo.uiDC.realTime <= uiInfo.serverStatus.nextDisplayRefresh) {
        return;
    }
    if (force == UI_SERVER_REBUILD_FINAL) {
        force = 0;
    }

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (ui_joinGameType < 0 ||
        ui_joinGameType >= uiInfo.numJoinGameTypes) {
        ui_joinGameType = 0;
        trap_Cvar_Set("ui_joinGameType", "0");
    }
    if (ui_serverFilterType < 0 ||
        ui_serverFilterType >= UI_SERVER_FILTER_COUNT) {
        ui_serverFilterType = 0;
    }

    trap_Cvar_VariableStringBuffer("cl_motdString", uiInfo.serverStatus.motd,
                                   sizeof(uiInfo.serverStatus.motd));
    if (uiInfo.serverStatus.motd[0] == '\0') {
        strcpy(uiInfo.serverStatus.motd, CODUOMP_DISPLAY_LABEL);
    }
    if ((int32_t)strlen(uiInfo.serverStatus.motd) != uiInfo.serverStatus.motdLen) {
        uiInfo.serverStatus.motdLen = (int32_t)strlen(uiInfo.serverStatus.motd);
        uiInfo.serverStatus.motdWidth = -1;
    }

    if (force != 0) {
        ui_filteredServerCount = 0;
        UI_ClearDisplayedServers();
        if (uiInfo.serverStatus.currentServer >= 0) {
            Menu_SetFeederSelection(NULL, NULL, UI_SERVER_FEEDER, 0);
        }
        trap_LAN_MarkServerDirty((int32_t)ui_netSource, UI_ALL_SERVERS,
                                 qtrue);
    }

    serverCount = trap_LAN_GetServerCount((int32_t)ui_netSource);
    if (trap_LAN_WaitServerResponse((int32_t)ui_netSource) ||
        (ui_netSource == LAN_SERVER_SOURCE_LOCAL && serverCount == 0)) {
        UI_ClearDisplayedServers();
        uiInfo.serverStatus.nextDisplayRefresh =
            uiInfo.uiDC.realTime +
            UI_SERVER_LIST_RETRY_MILLISECONDS;
        return;
    }

    for (server = 0; server < serverCount; ++server) {
        int32_t clients;
        int32_t maxClients;
        int32_t ping;
        int32_t hardware;

        if (!trap_LAN_ServerIsDirty((int32_t)ui_netSource, server)) {
            continue;
        }

        ping = trap_LAN_GetServerPing((int32_t)ui_netSource, server);
        if (ping <= 0 && ui_netSource != LAN_SERVER_SOURCE_FAVORITES) {
            continue;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: durable favorites have no live metadata until
         * queried. Keep unanswered entries visible and dirty so filters cannot
         * cancel their ping requests. Remove the previous row before processing
         * a reply so a newly filtered server does not leave a stale row behind. */
        if (ui_netSource == LAN_SERVER_SOURCE_FAVORITES) {
            UI_RemoveServerFromDisplayList(server);
            if (ping <= 0) {
                UI_BinaryServerInsertion(server);
                continue;
            }
        }

        trap_LAN_GetServerInfo((int32_t)ui_netSource, server, serverInfo,
                               sizeof(serverInfo));
        clients = coduo_crt_atoi(Info_ValueForKey(serverInfo, "clients"));
        uiInfo.serverStatus.numPlayersOnServers += clients;

        if (Q_stricmpn(Info_ValueForKey(serverInfo, "addr"), "000.000.000.000", 15) == 0) {
            trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
            continue;
        }

        if (!ui_browserShowEmpty.integer) {
            if (clients == 0) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (!ui_browserShowFull.integer) {
            maxClients = coduo_crt_atoi(Info_ValueForKey(serverInfo, "sv_maxclients"));
            if (clients == maxClients) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (!ui_browserShowPassword.integer) {
            if (coduo_crt_atoi(Info_ValueForKey(serverInfo, "pswrd"))) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (!ui_browserShowNoPassword.integer) {
            if (!coduo_crt_atoi(Info_ValueForKey(serverInfo, "pswrd"))) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_browserShowPure.integer) {
            if (!coduo_crt_atoi(Info_ValueForKey(serverInfo, "pure"))) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_browserShowDedicated.integer) {
            hardware = coduo_crt_atoi(Info_ValueForKey(serverInfo, "hw"));
            if (hardware != 1 && hardware != 2 && hardware != 3) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_browserMod.integer >= 0) {
            if (coduo_crt_atoi(Info_ValueForKey(serverInfo, "mod")) != ui_browserMod.integer) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_browserFriendlyfire.integer >= 0) {
            if (coduo_crt_atoi(Info_ValueForKey(serverInfo, "ff")) != ui_browserFriendlyfire.integer) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_browserKillcam.integer >= 0) {
            if (coduo_crt_atoi(Info_ValueForKey(serverInfo, "kc")) != ui_browserKillcam.integer) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_browserShowPunkBuster.integer >= 0) {
            if (coduo_crt_atoi(Info_ValueForKey(serverInfo, "pb")) != ui_browserShowPunkBuster.integer) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (uiInfo.joinGameTypes[ui_joinGameType].displayName[0]) {
            if (Q_stricmp(Info_ValueForKey(serverInfo, "gametype"), uiInfo.joinGameTypes[ui_joinGameType].gameType) != 0) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_serverFilterType > 0) {
            if (Q_stricmp(Info_ValueForKey(serverInfo, "game"), ui_serverFilters[ui_serverFilterType].gameName) != 0) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_browserShowJeeps.integer > 0) {
            if (coduo_crt_atoi(Info_ValueForKey(serverInfo, "jps")) != ui_browserShowJeeps.integer) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        if (ui_browserShowTanks.integer > 0) {
            if (coduo_crt_atoi(Info_ValueForKey(serverInfo, "tnk")) != ui_browserShowTanks.integer) {
                trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
                continue;
            }
        }

        UI_BinaryServerInsertion(server);
        if (ping > 0) {
            trap_LAN_MarkServerDirty((int32_t)ui_netSource, server, qfalse);
            ++ui_filteredServerCount;
        }
    }

    uiInfo.serverStatus.refreshtime = uiInfo.uiDC.realTime;
}
