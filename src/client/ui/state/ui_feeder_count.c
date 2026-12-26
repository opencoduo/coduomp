#include "../module/ui_functions.h"

#define UI_FEEDER_ZERO_LIST 0.0f
#define UI_FEEDER_ACTIVE_MAPS 1.0f
#define UI_FEEDER_SERVERS 2.0f
#define UI_FEEDER_ACTIVE_MAPS_ALT 4.0f
#define UI_FEEDER_PLAYERS 7.0f
#define UI_FEEDER_MODS 9.0f
#define UI_FEEDER_DEMOS 10.0f
#define UI_FEEDER_SERVER_STATUS 13.0f
#define UI_FEEDER_FOUND_PLAYER_SERVERS 14.0f
#define UI_FEEDER_MOVIES 15.0f

enum {
    UI_PLAYER_REFRESH_MILLISECONDS = 3000
};

// Source: uo_ui_mp_x86.dll 0x4000e9e0..0x4000eaff
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000e9e0_4000eaff.mcode
// Exact same-module PPC symbol: UI_FeederCount.
int32_t UI_FeederCount(float feeder)
{
    if (feeder == UI_FEEDER_ZERO_LIST) {
        return uiInfo.characterCount;
    }
    if (feeder == UI_FEEDER_MOVIES) {
        return uiInfo.movieCount;
    }
    if (feeder == UI_FEEDER_ACTIVE_MAPS || feeder == UI_FEEDER_ACTIVE_MAPS_ALT) {
        return UI_MapCountByGameType();
    }
    if (feeder == UI_FEEDER_SERVERS) {
        UI_UpdateDisplayServers();
        return uiInfo.serverStatus.numDisplayServers;
    }
    if (feeder == UI_FEEDER_SERVER_STATUS) {
        return ui_serverStatusInfo.numLines;
    }
    if (feeder == UI_FEEDER_FOUND_PLAYER_SERVERS) {
        return uiInfo.numFoundPlayerServers;
    }
    if (feeder == UI_FEEDER_PLAYERS) {
        if (uiInfo.uiDC.realTime > uiInfo.playerRefresh) {
            uiInfo.playerRefresh = (int32_t)((uint32_t)uiInfo.uiDC.realTime + (uint32_t)UI_PLAYER_REFRESH_MILLISECONDS);
            UI_BuildPlayerList();
        }
        return uiInfo.playerCount;
    }
    if (feeder == UI_FEEDER_MODS) {
        return uiInfo.modCount;
    }
    if (feeder == UI_FEEDER_DEMOS) {
        return uiInfo.demoCount;
    }
    return 0;
}
