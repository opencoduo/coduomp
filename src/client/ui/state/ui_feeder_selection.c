#include <string.h>

#include "../module/ui_functions.h"

#define UI_FEEDER_TEAMS 0.0f
#define UI_FEEDER_ACTIVE_MAPS 1.0f
#define UI_FEEDER_SERVERS 2.0f
#define UI_FEEDER_ACTIVE_MAPS_ALT 4.0f
#define UI_FEEDER_PLAYERS 7.0f
#define UI_FEEDER_TEAM_PLAYERS 8.0f
#define UI_FEEDER_MODS 9.0f
#define UI_FEEDER_DEMOS 10.0f
#define UI_FEEDER_SERVER_STATUS 13.0f
#define UI_FEEDER_FOUND_PLAYER_SERVERS 14.0f
#define UI_FEEDER_MOVIES 15.0f

enum {
    UI_SERVER_INFO_SIZE = 1024,
    UI_SERVER_STATUS_FEEDER = 13,
    UI_CINEMATIC_UNINITIALIZED = -1,
    UI_SERVER_ADDRESS_COPY_SIZE = 63
};

// Source: uo_ui_mp_x86.dll 0x4000f1c0..0x4000f530
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000f1c0_4000f530.mcode
// Exact same-module PPC symbol: UI_FeederSelection.
void UI_FeederSelection(float feeder, int32_t index)
{
    if (feeder == UI_FEEDER_TEAMS) {
        if (index >= 0 && index < ui_teamCount) {
            trap_Cvar_Set("team_model", ui_teams[index].selected ? "janet" : "james");
            trap_Cvar_Set("team_headmodel", va("*%s", ui_teams[index].name));
        }
    } else if (feeder == UI_FEEDER_ACTIVE_MAPS || feeder == UI_FEEDER_ACTIVE_MAPS_ALT) {
        int32_t actual, map;

        map = (feeder == UI_FEEDER_ACTIVE_MAPS_ALT) ? ui_currentNetMap : ui_currentMap;
        if (ui_maps[map].cinematic >= 0) {
            trap_CIN_StopCinematic(ui_maps[map].cinematic);
            ui_maps[map].cinematic = UI_CINEMATIC_UNINITIALIZED;
        }
        UI_SelectedMap(index, &actual);
        trap_Cvar_Set("ui_mapIndex", va("%d", index));
        // The original also refreshes the vmCvar mirror directly (store to
        // 0x401fbf6c at 0x4000f4a7), so same-frame readers see the new index.
        ui_mapIndexCvar.integer = index;

        if (feeder == UI_FEEDER_ACTIVE_MAPS_ALT) {
            ui_currentMap = actual;
            trap_Cvar_Set("ui_currentMap", va("%d", actual));
        }
        if (feeder == UI_FEEDER_ACTIVE_MAPS) {
            ui_currentMap = actual;
            trap_Cvar_Set("ui_currentMap", va("%d", actual));
        } else {
            ui_currentNetMap = actual;
            trap_Cvar_Set("ui_currentNetMap", va("%d", actual));
        }
    } else if (feeder == UI_FEEDER_SERVERS) {
        const char *mapName;

        ui_currentServer = index;
        trap_LAN_GetServerInfo((int32_t)ui_netSource, ui_displayServers[index], ui_selectedServerInfo, UI_SERVER_INFO_SIZE);
        mapName = Info_ValueForKey(ui_selectedServerInfo, "mapname");
        ui_serverMapPreviewShader = trap_R_RegisterShaderNoMip(va("levelshots/%s", mapName), R_IMAGE_TRACK_UI);
        if (ui_serverMapCinematic >= 0) {
            trap_CIN_StopCinematic(ui_serverMapCinematic);
            ui_serverMapCinematic = UI_CINEMATIC_UNINITIALIZED;
        }
    } else if (feeder == UI_FEEDER_SERVER_STATUS) {
    } else if (feeder == UI_FEEDER_FOUND_PLAYER_SERVERS) {
        ui_foundPlayerServerIndex = index;
        if (index < ui_foundPlayerServerCount - 1) {
            /* Retail reserves slot 0: found-player results are written at [count]
             * with count starting at 1, so readers use the next 64-byte slot
             * (+0x40 base 0x4023943c). */
            strncpy(ui_serverStatusAddress, ui_foundPlayerServerAddresses[index + 1], UI_SERVER_ADDRESS_COPY_SIZE);
            ui_serverStatusAddress[UI_SERVER_ADDRESS_COPY_SIZE] = '\0';
            Menu_SetFeederSelection(NULL, NULL, UI_SERVER_STATUS_FEEDER, 0);
            UI_BuildServerStatus(qtrue);
        }
    } else if (feeder == UI_FEEDER_PLAYERS) {
        ui_playerIndex = index;
    } else if (feeder == UI_FEEDER_TEAM_PLAYERS) {
        ui_teamPlayerIndex = index;
    } else if (feeder == UI_FEEDER_MODS) {
        ui_modIndex = index;
    } else if (feeder == UI_FEEDER_MOVIES) {
        ui_movieIndex = index;
        if (ui_previewMovie >= 0) {
            trap_CIN_StopCinematic(ui_previewMovie);
        }
        ui_previewMovie = UI_CINEMATIC_UNINITIALIZED;
    } else if (feeder == UI_FEEDER_DEMOS) {
        ui_demoIndex = index;
    }
}
