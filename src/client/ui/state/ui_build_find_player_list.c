#include <string.h>

#include "../module/ui_functions.h"

enum {
    UI_FIND_PLAYER_RESULT_LIMIT = UI_MAX_FOUND_PLAYER_SERVERS - 1,
    UI_FIND_PLAYER_TEXT_SIZE = UI_FOUND_PLAYER_SERVER_TEXT_SIZE,
    UI_FIND_PLAYER_NAME_COPY_SIZE = 33,
    UI_FIND_PLAYER_NAME_LAST_BYTE = 33,
    UI_FIND_PLAYER_RETRY_MILLISECONDS = 25,
    UI_FIND_PLAYER_MINIMUM_RESEND = 50,
    UI_FIND_PLAYER_RESEND_BIAS = 10,
    UI_FIND_PLAYER_FEEDER = 14,
    UI_SERVER_INFO_SIZE = 1024
};

// Source: uo_ui_mp_x86.dll 0x4000e3e0..0x4000e8ed
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000e3e0_4000e8ed.mcode
// Exact same-module PPC symbol: UI_BuildFindPlayerList.
void UI_BuildFindPlayerList(qboolean force)
{
    int32_t i, j, resend;
    int32_t serverCount;
    uiServerStatusInfo_t info;
    char name[UI_FIND_PLAYER_NAME_COPY_SIZE + 1];
    char infoString[UI_SERVER_INFO_SIZE];

    if (!force) {
        if (!ui_findPlayerNextRefresh || ui_findPlayerNextRefresh > uiInfo.context.realTime) {
            return;
        }
    } else {
        ui_findPlayerServerIndex = 0;
        memset(ui_pendingServerStatus, 0, sizeof(ui_pendingServerStatus));
        ui_foundPlayerServerCount = 0;
        ui_foundPlayerServerIndex = 0;
        trap_Cvar_VariableStringBuffer("ui_findPlayer", ui_findPlayerName, sizeof(ui_findPlayerName));
        Q_CleanStr(ui_findPlayerName);
        if (!strlen(ui_findPlayerName)) {
            ui_findPlayerNextRefresh = 0;
            return;
        }

        resend = ui_serverStatusTimeOut.integer / 2 - UI_FIND_PLAYER_RESEND_BIAS;
        if (resend < UI_FIND_PLAYER_MINIMUM_RESEND) {
            resend = UI_FIND_PLAYER_MINIMUM_RESEND;
        }
        trap_Cvar_Set("cl_serverStatusResendTime", va("%d", resend));
        trap_LAN_ServerStatus(NULL, NULL, 0);
        ui_foundPlayerServerCount = 1;
        /* Retail deliberately reserves slot 0: results are written at [count]
         * with count starting at 1 and all readers use [index + 1]. This
         * status text therefore goes to slot 1 (0x4023983c). */
        Com_sprintf(ui_foundPlayerServerNames[1], UI_FIND_PLAYER_TEXT_SIZE, "searching %d...", ui_findPlayerServerIndex);
        ui_findPlayerCompletedCount = 0;
        ui_findPlayerRequestCount++;
    }

    serverCount = trap_LAN_GetServerCount((int32_t)ui_netSource);
    if (serverCount != ui_serverCount) {
        ui_serverCount = serverCount;
        if (ui_displayServerCount) {
            ui_currentServer = -1;
            UI_BuildServerDisplayList(qtrue);
        }
    }

    for (i = 0; i < UI_MAX_FOUND_PLAYER_SERVERS; i++) {
        if (ui_pendingServerStatus[i].active) {
            if (UI_GetServerStatusInfo(ui_pendingServerStatus[i].address, &info)) {
                ui_findPlayerCompletedCount++;
                for (j = 0; j < info.numLines; j++) {
                    if (!info.lines[j].column[2] || !info.lines[j].column[2][0]) {
                        continue;
                    }
                    strncpy(name, info.lines[j].column[3], UI_FIND_PLAYER_NAME_COPY_SIZE);
                    name[UI_FIND_PLAYER_NAME_LAST_BYTE] = '\0';
                    Q_CleanStr(name);
                    if (stristr(name, ui_findPlayerName)) {
                        if (ui_foundPlayerServerCount < UI_FIND_PLAYER_RESULT_LIMIT) {
                            strncpy(ui_foundPlayerServerAddresses[ui_foundPlayerServerCount], ui_pendingServerStatus[i].address, UI_FOUND_PLAYER_SERVER_TEXT_SIZE - 1);
                            ui_foundPlayerServerAddresses[ui_foundPlayerServerCount][UI_FOUND_PLAYER_SERVER_TEXT_SIZE - 1] = '\0';
                            strncpy(ui_foundPlayerServerNames[ui_foundPlayerServerCount], ui_pendingServerStatus[i].name, UI_FOUND_PLAYER_SERVER_TEXT_SIZE - 1);
                            ui_foundPlayerServerNames[ui_foundPlayerServerCount][UI_FOUND_PLAYER_SERVER_TEXT_SIZE - 1] = '\0';
                            ui_foundPlayerServerCount++;
                        } else {
                            ui_findPlayerServerIndex = ui_displayServerCount;
                        }
                    }
                }
                Com_sprintf(ui_foundPlayerServerNames[ui_foundPlayerServerCount], UI_FIND_PLAYER_TEXT_SIZE, "searching %d/%d...", ui_findPlayerServerIndex, ui_findPlayerCompletedCount);
                ui_pendingServerStatus[i].active = qfalse;
            }
        }

        if (!ui_pendingServerStatus[i].active || ui_pendingServerStatus[i].startTime < (int32_t)((uint32_t)uiInfo.context.realTime - (uint32_t)ui_serverStatusTimeOut.integer)) {
            if (ui_pendingServerStatus[i].active) {
                ui_findPlayerRequestCount++;
            }

            trap_LAN_ServerStatus(ui_pendingServerStatus[i].address, NULL, 0);
            ui_pendingServerStatus[i].active = qfalse;

            serverCount = trap_LAN_GetServerCount((int32_t)ui_netSource);
            if (serverCount != ui_serverCount) {
                ui_serverCount = serverCount;
                if (ui_displayServerCount) {
                    ui_currentServer = -1;
                    UI_BuildServerDisplayList(qtrue);
                }
            }
            if (ui_findPlayerServerIndex < ui_displayServerCount) {
                ui_pendingServerStatus[i].startTime = uiInfo.context.realTime;
                trap_LAN_GetServerAddressString((int32_t)ui_netSource, ui_displayServers[ui_findPlayerServerIndex], ui_pendingServerStatus[i].address, sizeof(ui_pendingServerStatus[i].address));
                trap_LAN_GetServerInfo((int32_t)ui_netSource, ui_displayServers[ui_findPlayerServerIndex], infoString, sizeof(infoString));
                strncpy(ui_pendingServerStatus[i].name, Info_ValueForKey(infoString, "hostname"), sizeof(ui_pendingServerStatus[i].name) - 1);
                ui_pendingServerStatus[i].name[sizeof(ui_pendingServerStatus[i].name) - 1] = '\0';
                ui_pendingServerStatus[i].active = qtrue;
                Com_sprintf(ui_foundPlayerServerNames[ui_foundPlayerServerCount], UI_FIND_PLAYER_TEXT_SIZE, "searching %d/%d...", ui_findPlayerServerIndex + 1, ui_findPlayerCompletedCount);
                ui_findPlayerServerIndex++;
            }
        }
    }

    for (i = 0; i < UI_MAX_FOUND_PLAYER_SERVERS; i++) {
        if (ui_pendingServerStatus[i].active) {
            break;
        }
    }

    if (i < UI_MAX_FOUND_PLAYER_SERVERS) {
        ui_findPlayerNextRefresh = (int32_t)((uint32_t)uiInfo.context.realTime + (uint32_t)UI_FIND_PLAYER_RETRY_MILLISECONDS);
    } else {
        if (!ui_foundPlayerServerCount) {
            Com_sprintf(ui_foundPlayerServerNames[0], UI_FIND_PLAYER_TEXT_SIZE, "no servers found");
        } else {
            /* Final status goes to [count] (count<<6 + 0x402397fc), one slot
             * past the last result, matching the reserved-slot-0 read scheme. */
            Com_sprintf(ui_foundPlayerServerNames[ui_foundPlayerServerCount], UI_FIND_PLAYER_TEXT_SIZE, "%d server%s found with player %s", ui_foundPlayerServerCount - 1, ui_foundPlayerServerCount == 2 ? "" : "s", ui_findPlayerName);
        }
        ui_findPlayerNextRefresh = 0;
        UI_FeederSelection(UI_FIND_PLAYER_FEEDER, ui_foundPlayerServerIndex);
    }
}
