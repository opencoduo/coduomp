#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../module/ui_functions.h"
#include "../module/ui_globals.h"
#include "client/common/client_format_validation.h"
#include "client/common/client_legacy_crt.h"
#include "compat/crt/qsort_compat.h"

enum {
    UI_SERVER_FEEDER = 2,
    UI_FOUND_PLAYER_FEEDER = 14,
    UI_FOUND_PLAYER_RESERVED_SLOTS = 1,
    UI_LEADING_SCRIPT_COMPARE_LIMIT = 99999
};

// Source: uo_ui_mp_x86.dll 0x4000c1b0..0x4000d570
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000c1b0_4000d570.mcode
// Exact same-module PPC symbol: UI_RunMenuScript.
void UI_RunMenuScript(char **args)
{
    const char *name, *name2;
    char buff[MAX_STRING_CHARS];

    if (String_Parse(args, &name)) {
        /* A NULL command does not return: the machine (0x4000c1e8 JZ 0x4000c564)
         * skips only the leading Q_stricmpn-based compares (StartServer through
         * loadArenas) and falls into the NULL-safe Q_stricmp chain below, so it
         * ends at the "unknown UI script" Com_Printf with a NULL argument. */
        if (name && Q_stricmpn("StartServer", name, UI_LEADING_SCRIPT_COMPARE_LIMIT) == 0) {
            if (!ui_dedicated.integer) {
                if (coduo_fp_to_i32_extended((WIDE_FLOAT)trap_Cvar_VariableValue("sv_punkbuster")) &&
                    !coduo_fp_to_i32_extended((WIDE_FLOAT)trap_Cvar_VariableValue("cl_punkbuster"))) {
                    menuDef_t *menu = Menus_FindByName("startpb_popmenu");
                    if (menu) {
                        Menus_Open(menu);
                    }
                    return;
                }
            }
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (ui_netGameType < 0 || ui_netGameType >= ui_gameTypeCount || ui_currentNetMap < 0 || ui_currentNetMap >= ui_mapCount) {
                Com_Printf("WARNING: StartServer has an invalid game or map selection\n");
                return;
            }
            trap_Cvar_Set("cg_thirdPerson", "0");
            trap_Cvar_SetValue("dedicated", (float)(ui_dedicated.integer < 0 ? 0 : (ui_dedicated.integer > 2 ? 2 : ui_dedicated.integer)));
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            trap_Cvar_Set("g_gametype", ui_gameTypes[ui_netGameType].gameType);
            trap_Cmd_ExecuteText(EXEC_APPEND, va("wait ; wait ; map %s\n", ui_maps[ui_currentNetMap].mapName));
        } else if (name && Q_stricmpn("resetDefaults", name, UI_LEADING_SCRIPT_COMPARE_LIMIT) == 0) {
            trap_Cmd_ExecuteText(EXEC_NOW, "cvar_restart\n");
            trap_Cmd_ExecuteText(EXEC_NOW, "exec default_mp.cfg\n");
            trap_Cmd_ExecuteText(EXEC_NOW, "exec language.cfg\n");
            trap_Cmd_ExecuteText(EXEC_NOW, "setRecommended\n");
            ui_compat_controls_set_defaults();
            trap_Cvar_Set("com_introPlayed", "1");
            trap_Cvar_Set("com_recommendedSet", "1");
            trap_Cmd_ExecuteText(EXEC_APPEND, "vid_restart\n");
        } else if (name && Q_stricmpn("getCDKey", name, UI_LEADING_SCRIPT_COMPARE_LIMIT) == 0) {
        } else if (name && Q_stricmpn("verifyCDKey", name, UI_LEADING_SCRIPT_COMPARE_LIMIT) == 0) {
            char key[MAX_STRING_CHARS] = "";
            char checksum[MAX_STRING_CHARS] = "";

            Q_strcat(key, sizeof(key), UI_Cvar_VariableString("cdkey1"));
            Q_strcat(key, sizeof(key), UI_Cvar_VariableString("cdkey2"));
            Q_strcat(key, sizeof(key), UI_Cvar_VariableString("cdkey3"));
            Q_strcat(key, sizeof(key), UI_Cvar_VariableString("cdkey4"));
            Q_strcat(checksum, sizeof(checksum), UI_Cvar_VariableString("cdkey5"));
            if (trap_VerifyCDKey(key, checksum)) {
                trap_Cvar_Set("ui_cdkeyvalid", UI_SafeTranslateString("EXE_CDKEYVALID"));
                trap_SetCDKey(key, checksum);
            } else {
                trap_Cvar_Set("ui_cdkeyvalid", UI_SafeTranslateString("EXE_CDKEYINVALID"));
            }
        } else if (name && Q_stricmpn("loadArenas", name, UI_LEADING_SCRIPT_COMPARE_LIMIT) == 0) {
            UI_LoadArenas();
            UI_SelectCurrentGameType();
            (void)UI_MapCountByGameType();
            Menu_SetFeederSelection(NULL, "createserver_maps", 4, 0);
            UI_SelectCurrentMap();
        } else if (Q_stricmp(name, "saveControls") == 0) {
            client_ui_compat_controls_set_config();
        } else if (Q_stricmp(name, "loadControls") == 0) {
            ui_compat_controls_get_config();
        } else if (Q_stricmp(name, "clearError") == 0) {
            trap_Cvar_Set("com_errorMessage", "");
        } else if (Q_stricmp(name, "loadGameInfo") == 0) {
            UI_GetGameTypesList();
        } else if (Q_stricmp(name, "resetScores") == 0) {
        } else if (Q_stricmp(name, "RefreshServers") == 0) {
            UI_StartServerRefresh(qtrue);
            UI_BuildServerDisplayList(qtrue);
        } else if (Q_stricmp(name, "RefreshFilter") == 0) {
            UI_StartServerRefresh(qfalse);
            UI_BuildServerDisplayList(qtrue);
        } else if (Q_stricmp(name, "RunSPDemo") == 0) {
            if (uiInfo.demoAvailable) {
                /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
                if (ui_currentMap < 0 || ui_currentMap >= ui_mapCount || ui_gameType < 0 || ui_gameType >= ui_gameTypeCount) {
                    Com_Printf("WARNING: RunSPDemo has an invalid game or map selection\n");
                    return;
                }
                trap_Cmd_ExecuteText(EXEC_APPEND, va("demo %s_%s\n", ui_maps[ui_currentMap].mapName, ui_gameTypes[ui_gameType].gameType));
            }
        } else if (Q_stricmp(name, "LoadDemos") == 0) {
            UI_LoadDemos();
        } else if (Q_stricmp(name, "LoadMovies") == 0) {
            UI_LoadMovies();
        } else if (Q_stricmp(name, "LoadMods") == 0) {
            UI_LoadMods();
        } else if (Q_stricmp(name, "playMovie") == 0) {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (ui_movieIndex < 0 || ui_movieIndex >= ui_movieCount) {
                Com_Printf("WARNING: playMovie has an invalid movie selection\n");
                return;
            }
            if (ui_previewMovie >= 0) {
                trap_CIN_StopCinematic(ui_previewMovie);
            }
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            trap_Cmd_ExecuteText(EXEC_APPEND, va("cinematic %s.roq 2\n", ui_movieNames[ui_movieIndex]));
        } else if (Q_stricmp(name, "RunMod") == 0) {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (ui_modIndex < 0 || ui_modIndex >= ui_modCount) {
                Com_Printf("WARNING: RunMod has an invalid mod selection\n");
                return;
            }
            if (ui_mods[ui_modIndex].directory && ui_mods[ui_modIndex].directory[0]) {
                trap_Cvar_Set("fs_game", ui_mods[ui_modIndex].directory);
                trap_Cmd_ExecuteText(EXEC_APPEND, "vid_restart;");
            }
        } else if (Q_stricmp(name, "RunDemo") == 0) {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (ui_demoIndex < 0 || ui_demoIndex >= ui_demoCount) {
                Com_Printf("WARNING: RunDemo has an invalid demo selection\n");
                return;
            }
            trap_Cmd_ExecuteText(EXEC_APPEND, va("demo %s\n", ui_demoNames[ui_demoIndex]));
        } else if (Q_stricmp(name, "Quake3") == 0) {
            trap_Cvar_Set("fs_game", "");
            trap_Cmd_ExecuteText(EXEC_APPEND, "vid_restart;");
        } else if (Q_stricmp(name, "closeJoin") == 0) {
            if (ui_serverRefreshActive) {
                UI_StopServerRefresh();
                ui_nextDisplayRefresh = 0;
                ui_serverStatusNextRefresh = 0;
                ui_findPlayerNextRefresh = 0;
                UI_BuildServerDisplayList(qtrue);
            } else {
                Menus_CloseByName("joinserver");
                Menus_OpenByName("main");
            }
        } else if (Q_stricmp(name, "StopRefresh") == 0) {
            UI_StopServerRefresh();
            ui_nextDisplayRefresh = 0;
            ui_serverStatusNextRefresh = 0;
            ui_findPlayerNextRefresh = 0;
        } else if (Q_stricmp(name, "UpdateFilter") == 0) {
            if (ui_netSource == LAN_SERVER_SOURCE_LOCAL) {
                UI_StartServerRefresh(qtrue);
            }
            UI_BuildServerDisplayList(qtrue);
            UI_FeederSelection(2.0f, 0);
        } else if (Q_stricmp(name, "ServerStatus") == 0) {
            UI_UpdateDisplayServers();
            if (ui_currentServer >= 0 && ui_currentServer < ui_displayServerCount) {
                trap_LAN_GetServerAddressString(ui_netSource, ui_displayServers[ui_currentServer], ui_serverStatusAddress, sizeof(ui_serverStatusAddress));
                UI_BuildServerStatus(qtrue);
            }
        } else if (Q_stricmp(name, "FoundPlayerServerStatus") == 0) {
            /* The retail producer and every reader use a deliberate one-based
             * result layout: slot 0 is reserved and selection index zero reads
             * the first populated record at +0x40. */
            Q_strncpyz(ui_serverStatusAddress, ui_foundPlayerServerAddresses[ui_foundPlayerServerIndex + UI_FOUND_PLAYER_RESERVED_SLOTS], sizeof(ui_serverStatusAddress));
            UI_BuildServerStatus(qtrue);
            Menu_SetFeederSelection(NULL, NULL, UI_FOUND_PLAYER_FEEDER, 0);
        } else if (Q_stricmp(name, "FindPlayer") == 0) {
            UI_BuildFindPlayerList(qtrue);
            ui_serverStatusInfo.numLines = 0;
            Menu_SetFeederSelection(NULL, NULL, UI_FOUND_PLAYER_FEEDER, 0);
        } else if (Q_stricmp(name, "JoinServer") == 0) {
            trap_Cvar_Set("cg_thirdPerson", "0");
            UI_UpdateDisplayServers();
            if (ui_currentServer >= 0 && ui_currentServer < ui_displayServerCount) {
                int32_t index = ui_displayServers[ui_currentServer];

                if (trap_LAN_GetServerPunkBuster(ui_netSource, index) == qtrue && !coduo_fp_to_i32_extended((WIDE_FLOAT)trap_Cvar_VariableValue("cl_punkbuster"))) {
                    Menus_OpenByName("joinpb_popmenu");
                } else {
                    trap_LAN_GetServerAddressString(ui_netSource, index, buff, sizeof(buff));
                    trap_Cmd_ExecuteText(EXEC_APPEND, va("connect %s\n", buff));
                }
            }
        } else if (Q_stricmp(name, "FoundPlayerJoinServer") == 0) {
            if (ui_foundPlayerServerIndex >= 0 && ui_foundPlayerServerIndex < ui_foundPlayerServerCount) {
                /* Reads the reserved-slot-0 scheme described above. */
                trap_Cmd_ExecuteText(EXEC_APPEND, va("connect %s\n", ui_foundPlayerServerAddresses[ui_foundPlayerServerIndex + UI_FOUND_PLAYER_RESERVED_SLOTS]));
            }
        } else if (Q_stricmp(name, "Quit") == 0) {
            trap_Cmd_ExecuteText(EXEC_NOW, "quit");
        } else if (Q_stricmp(name, "Controls") == 0) {
            trap_Cvar_Set("cl_paused", "1");
            trap_Key_SetCatcher(KEYCATCH_UI);
            Menus_CloseAll();
            Menus_OpenByName("setup_menu2");
        } else if (Q_stricmp(name, "Leave") == 0) {
            trap_Cmd_ExecuteText(EXEC_APPEND, "disconnect\n");
            trap_Key_SetCatcher(KEYCATCH_UI);
            Menus_CloseAll();
            Menus_OpenByName("main");
        } else if (Q_stricmp(name, "ServerSort") == 0) {
            int32_t sortColumn;

            if (Int_Parse(args, &sortColumn)) {
                if (sortColumn == ui_serverSortKey) {
                    ui_serverSortDirection = !ui_serverSortDirection;
                }
                ui_serverSortKey = sortColumn;
                coduo_crt_qsort(ui_displayServers, (size_t)(uint32_t)ui_displayServerCount, sizeof(ui_displayServers[0]), UI_ServersQsortCompare);
            }
        } else if (Q_stricmp(name, "nextSkirmish") == 0) {
        } else if (Q_stricmp(name, "SkirmishStart") == 0) {
        } else if (Q_stricmp(name, "closeingame") == 0) {
            trap_Key_SetCatcher(trap_Key_GetCatcher() & ~KEYCATCH_UI);
            trap_Key_ClearStates();
            trap_Cvar_Set("cl_paused", "0");
            Menus_CloseAll();
        } else if (Q_stricmp(name, "voteTypeMap") == 0) {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (ui_netGameType < 0 || ui_netGameType >= ui_gameTypeCount || ui_currentNetMap < 0 || ui_currentNetMap >= ui_mapCount) {
                Com_Printf("WARNING: voteTypeMap has an invalid game or map selection\n");
                return;
            }
            trap_Cmd_ExecuteText(EXEC_APPEND, va("callvote typemap %s %s\n", ui_gameTypes[ui_netGameType].gameType, ui_maps[ui_currentNetMap].mapName));
        } else if (Q_stricmp(name, "voteMap") == 0) {
            if (ui_currentNetMap >= 0 && ui_currentNetMap < ui_mapCount) {
                trap_Cmd_ExecuteText(EXEC_APPEND, va("callvote map %s\n", ui_maps[ui_currentNetMap].mapName));
            }
        } else if (Q_stricmp(name, "voteKick") == 0) {
            if (ui_playerIndex >= 0 && ui_playerIndex < ui_playerCount) {
                trap_Cmd_ExecuteText(EXEC_APPEND, va("callvote kick \"%s\"\n", ui_playerNames[ui_playerIndex]));
            }
        } else if (Q_stricmp(name, "voteTempBan") == 0) {
            if (ui_playerIndex >= 0 && ui_playerIndex < ui_playerCount) {
                trap_Cmd_ExecuteText(EXEC_APPEND, va("callvote tempBanUser \"%s\"\n", ui_playerNames[ui_playerIndex]));
            }
        } else if (Q_stricmp(name, "voteGame") == 0) {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (ui_netGameType < 0 || ui_netGameType >= ui_gameTypeCount) {
                Com_Printf("WARNING: voteGame has an invalid game selection\n");
                return;
            }
            trap_Cmd_ExecuteText(EXEC_APPEND, va("callvote g_gametype %s\n", ui_gameTypes[ui_netGameType].gameType));
        } else if (Q_stricmp(name, "addFavorite") == 0) {
            if (ui_netSource != LAN_SERVER_SOURCE_FAVORITES) {
                char favoriteName[32];
                char favoriteAddress[32];

                favoriteName[0] = '\0';
                favoriteAddress[0] = '\0';
                UI_UpdateDisplayServers();
                if (ui_currentServer >= 0 && ui_currentServer < ui_displayServerCount) {
                    trap_LAN_GetServerInfo(ui_netSource, ui_displayServers[ui_currentServer], buff, sizeof(buff));
                    Q_strncpyz(favoriteName, Info_ValueForKey(buff, "hostname"), sizeof(favoriteName));
                    Q_strncpyz(favoriteAddress, Info_ValueForKey(buff, "addr"), sizeof(favoriteAddress));
                }
                UI_AddServerToFavoritesList(favoriteName, favoriteAddress);
            }
        } else if (Q_stricmp(name, "deleteFavorite") == 0) {
            if (ui_netSource == LAN_SERVER_SOURCE_FAVORITES && ui_currentServer >= 0 && ui_currentServer < ui_displayServerCount) {
                char favoriteAddress[32];

                UI_UpdateDisplayServers();
                /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
                if (ui_currentServer < 0 || ui_currentServer >= ui_displayServerCount) {
                    return;
                }
                trap_LAN_GetServerInfo(ui_netSource, ui_displayServers[ui_currentServer], buff, sizeof(buff));
                Q_strncpyz(favoriteAddress, Info_ValueForKey(buff, "addr"), sizeof(favoriteAddress));
                if (favoriteAddress[0]) {
                    trap_LAN_RemoveServer(LAN_SERVER_SOURCE_FAVORITES, favoriteAddress);
                }
            }
        } else if (Q_stricmp(name, "createFavorite") == 0) {
            if (ui_netSource == LAN_SERVER_SOURCE_FAVORITES) {
                char favoriteName[32];
                char favoriteAddress[32];

                Q_strncpyz(favoriteName, UI_Cvar_VariableString("ui_favoriteName"), sizeof(favoriteName));
                Q_strncpyz(favoriteAddress, UI_Cvar_VariableString("ui_favoriteAddress"), sizeof(favoriteAddress));
                UI_AddServerToFavoritesList(favoriteName, favoriteAddress);
            }
        } else if (Q_stricmp(name, "orders") == 0) {
            const char *orders;

            if (String_Parse(args, &orders)) {
                int32_t selectedPlayer = coduo_fp_to_i32_extended((WIDE_FLOAT)trap_Cvar_VariableValue("cg_selectedPlayer"));

                /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
                if (selectedPlayer < 0) {
                    Com_Printf("WARNING: orders has an invalid player selection\n");
                } else if (selectedPlayer < ui_teamPlayerCount) {
                    /* NOT_FROM_ORIGINAL_SOURCE: preserve the zero-or-one integer
                     * command contract and reject other conversions. */
                    if (!client_compat_validate_format_signature(orders, "i")) {
                        Com_Printf("WARNING: rejected invalid orders format\n");
                    } else {
                        Com_sprintf(buff, sizeof(buff), orders, ui_playerNumbers[selectedPlayer]);
                        trap_Cmd_ExecuteText(EXEC_APPEND, buff);
                        trap_Cmd_ExecuteText(EXEC_APPEND, "\n");
                    }
                } else {
                    int32_t i;

                    for (i = 0; i < ui_teamPlayerCount; i++) {
                        if (Q_stricmp(UI_Cvar_VariableString("name"), ui_teamPlayerNames[i]) == 0) {
                            continue;
                        }
                        /* NOT_FROM_ORIGINAL_SOURCE: this branch supplies one player
                         * name, so accept only the zero-or-one string contract. */
                        if (!client_compat_validate_format_signature(orders, "s")) {
                            Com_Printf("WARNING: rejected invalid orders format\n");
                            break;
                        }
                        Com_sprintf(buff, sizeof(buff), orders, ui_teamPlayerNames[i]);
                        trap_Cmd_ExecuteText(EXEC_APPEND, buff);
                        trap_Cmd_ExecuteText(EXEC_APPEND, "\n");
                    }
                }
                trap_Key_SetCatcher(trap_Key_GetCatcher() & ~KEYCATCH_UI);
                trap_Key_ClearStates();
                trap_Cvar_Set("cl_paused", "0");
                Menus_CloseAll();
            }
        } else if (Q_stricmp(name, "voiceOrdersTeam") == 0) {
            const char *orders;

            if (String_Parse(args, &orders)) {
                int32_t selectedPlayer = coduo_fp_to_i32_extended((WIDE_FLOAT)trap_Cvar_VariableValue("cg_selectedPlayer"));

                if (selectedPlayer == ui_teamPlayerCount) {
                    trap_Cmd_ExecuteText(EXEC_APPEND, orders);
                    trap_Cmd_ExecuteText(EXEC_APPEND, "\n");
                }
                trap_Key_SetCatcher(trap_Key_GetCatcher() & ~KEYCATCH_UI);
                trap_Key_ClearStates();
                trap_Cvar_Set("cl_paused", "0");
                Menus_CloseAll();
            }
        } else if (Q_stricmp(name, "voiceOrders") == 0) {
            const char *orders;

            if (String_Parse(args, &orders)) {
                int32_t selectedPlayer = coduo_fp_to_i32_extended((WIDE_FLOAT)trap_Cvar_VariableValue("cg_selectedPlayer"));

                /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
                if (selectedPlayer < 0) {
                    Com_Printf("WARNING: voiceOrders has an invalid player selection\n");
                } else if (selectedPlayer < ui_teamPlayerCount) {
                    /* NOT_FROM_ORIGINAL_SOURCE: enforce the one-client-number template
                     * contract before formatting the command. */
                    if (!client_compat_validate_format_signature(orders, "i")) {
                        Com_Printf("WARNING: rejected invalid voiceOrders format\n");
                    } else {
                        Com_sprintf(buff, sizeof(buff), orders, ui_playerNumbers[selectedPlayer]);
                        trap_Cmd_ExecuteText(EXEC_APPEND, buff);
                        trap_Cmd_ExecuteText(EXEC_APPEND, "\n");
                    }
                }
                trap_Key_SetCatcher(trap_Key_GetCatcher() & ~KEYCATCH_UI);
                trap_Key_ClearStates();
                trap_Cvar_Set("cl_paused", "0");
                Menus_CloseAll();
            }
        } else if (Q_stricmp(name, "update") == 0) {
            if (String_Parse(args, &name2)) {
                UI_Update(name2);
            }
        } else if (Q_stricmp(name, "showSpecScores") == 0) {
            if (coduo_crt_atoi(UI_Cvar_VariableString("ui_isSpectator"))) {
                trap_Cmd_ExecuteText(EXEC_APPEND, "+scores\n");
            }
        } else if (Q_stricmp(name, "setPbClStatus") == 0) {
            int32_t stat;

            if (Int_Parse(args, &stat)) {
                trap_SetPbClStatus(stat);
            }
        } else if (Q_stricmp(name, "startSingleplayer") == 0) {
            /* COMPATIBILITY_PATCH (NOT_FROM_ORIGINAL_SOURCE): this multiplayer
             * replacement has no single-player executable to launch. */
            // trap_Cmd_ExecuteText(EXEC_APPEND, "startSingleplayer\n");
        } else if (Q_stricmp(name, "getLanguage") == 0) {
            char language[8] = "";

            Q_strncpyz(language, UI_Cvar_VariableString("cl_language"), sizeof(language));
            trap_Cvar_Set("ui_language", language);
            UI_VerifyLanguage();
        } else if (Q_stricmp(name, "verifyLanguage") == 0) {
            UI_VerifyLanguage();
        } else if (Q_stricmp(name, "updateLanguage") == 0) {
            char language[8] = "";

            Q_strncpyz(language, UI_Cvar_VariableString("ui_language"), sizeof(language));
            trap_Cvar_Set("cl_language", language);
            UI_VerifyLanguage();
            trap_Cmd_ExecuteText(EXEC_APPEND, "vid_restart\n");
        } else {
            Com_Printf("unknown UI script %s\n", name);
        }
    }
}
