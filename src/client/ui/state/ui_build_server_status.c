#include "../module/ui_functions.h"

enum {
    UI_SERVER_STATUS_FEEDER = 13,
    UI_SERVER_STATUS_RETRY_MILLISECONDS = 500
};

// Source: uo_ui_mp_x86.dll 0x4000e8f0..0x4000e9df
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000e8f0_4000e9df.mcode
// Exact same-module PPC symbol: UI_BuildServerStatus.
void UI_BuildServerStatus(qboolean force)
{
    int32_t serverCount;

    if (uiInfo.nextFindPlayerRefresh != 0) {
        return;
    }
    if (!force) {
        if (!uiInfo.nextServerStatusRefresh || uiInfo.nextServerStatusRefresh > uiInfo.uiDC.realTime) {
            return;
        }
    } else {
        Menu_SetFeederSelection(NULL, NULL, UI_SERVER_STATUS_FEEDER, 0);
        ui_serverStatusInfo.numLines = 0;
        trap_LAN_ServerStatus(NULL, NULL, 0);
    }

    serverCount = trap_LAN_GetServerCount((int32_t)ui_netSource);
    if (serverCount != uiInfo.serverStatus.serverCount) {
        uiInfo.serverStatus.serverCount = serverCount;
        if (uiInfo.serverStatus.numDisplayServers) {
            uiInfo.serverStatus.currentServer = -1;
            UI_BuildServerDisplayList(qtrue);
        }
    }

    if (uiInfo.serverStatus.currentServer < 0 || uiInfo.serverStatus.currentServer > uiInfo.serverStatus.numDisplayServers || uiInfo.serverStatus.numDisplayServers == 0) {
        return;
    }
    if (UI_GetServerStatusInfo(uiInfo.serverStatusAddress, &ui_serverStatusInfo)) {
        uiInfo.nextServerStatusRefresh = 0;
        trap_LAN_ServerStatus(uiInfo.serverStatusAddress, NULL, 0);
        return;
    }
    uiInfo.nextServerStatusRefresh = (int32_t)((uint32_t)uiInfo.uiDC.realTime + (uint32_t)UI_SERVER_STATUS_RETRY_MILLISECONDS);
}
