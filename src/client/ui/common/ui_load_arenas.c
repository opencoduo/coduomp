#include "../module/ui_functions.h"

#include <stdio.h>
#include <string.h>

enum {
    UI_ARENA_PATH_SIZE = 128,
    UI_ARENA_FILENAME_MAX = UI_ARENA_PATH_SIZE - sizeof("mp/"),
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    UI_ARENA_FILE_LIST_SIZE = UI_MAX_ARENA_INFOS * UI_ARENA_PATH_SIZE,
    UI_ARENA_TYPE_COMPARE_LIMIT = 99999
};

/* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
static char ui_arenaFileList[UI_ARENA_FILE_LIST_SIZE];

// Source: uo_ui_mp_x86.dll 0x400081f0..0x400085a0
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_400081f0_400085a0.mcode
// Same-module PPC symbol: UI_LoadArenas.
void UI_LoadArenas(void)
{
    int32_t numdirs;
    char filename[UI_ARENA_PATH_SIZE];
    char *dirptr;
    int32_t i, n, j;
    size_t dirlen;
    const char *type;
    char *p;
    char *token;

    ui_arenaInfoCount = 0;
    uiInfo.mapCount = 0;
    numdirs = trap_FS_GetFileList("mp", ".arena", ui_arenaFileList, sizeof(ui_arenaFileList));
    dirptr = ui_arenaFileList;
    for (i = 0; i < numdirs; i++, dirptr += dirlen + 1) {
        dirlen = strlen(dirptr);
        /* NOT_FROM_ORIGINAL_SOURCE: skip an arena filename unless its complete
         * path and terminator fit; truncation could select another arena. */
        if (dirlen > sizeof(filename) - sizeof("mp/")) {
            trap_Print("WARNING: ignoring overlong .arena filename\n");
            continue;
        }
        /* ORIGINAL_SOURCE_DIFFERENCE: retail formats this as "mp/%s". The
         * precision is never reached for an accepted name because the gate
         * above proves dirlen <= UI_ARENA_FILENAME_MAX, so output is
         * unchanged. The explicit precision gives GCC the same bound and
         * eliminates its -Wformat-overflow warning. */
        Com_sprintf(filename, sizeof(filename), "mp/%.*s", UI_ARENA_FILENAME_MAX, dirptr);
        UI_LoadArenasFromFile(filename);
    }

    if (outOfMemory) {
        /* "anough" is the original retail spelling (typo) at rodata 0x40032a9c;
         * preserved byte-exact for machine-code fidelity, do not "correct". */
        trap_Print("^3WARNING: not anough memory in pool to load all arenas\n");
    }

    for (n = 0; n < ui_arenaInfoCount; n++) {
        ui_maps[uiInfo.mapCount].cinematic = -1;
        ui_maps[uiInfo.mapCount].mapName = String_Alloc(Info_ValueForKey(ui_arenaInfos[n], "map"));
        ui_maps[uiInfo.mapCount].displayName = String_Alloc(Info_ValueForKey(ui_arenaInfos[n], "longname"));
        ui_maps[uiInfo.mapCount].imageShader = -1;
        ui_maps[uiInfo.mapCount].imageName = String_Alloc(va("levelshots/%s", ui_maps[uiInfo.mapCount].mapName));
        type = Info_ValueForKey(ui_arenaInfos[n], "gametype");
        if (type && *type) {
            ui_maps[uiInfo.mapCount].typeBits = 0;
            Com_BeginParseSession(va(".arena files : %s", ui_maps[uiInfo.mapCount].mapName));
            p = (char *)type;
            while (1) {
                token = Com_Parse(&p);
                if (!token || !token[0]) {
                    break;
                }
                for (j = 0; j < uiInfo.numGameTypes; j++) {
                    if (uiInfo.gameTypes[j].gameType != NULL &&
                        !Q_stricmpn(token, uiInfo.gameTypes[j].gameType, UI_ARENA_TYPE_COMPARE_LIMIT)) {
                        ui_maps[uiInfo.mapCount].typeBits =
                            coduo_int32_from_bits((uint32_t)ui_maps[uiInfo.mapCount].typeBits | (1u << ((uint32_t)j & 31u)));
                    }
                }
            }
            Com_EndParseSession();
        } else {
            ui_maps[uiInfo.mapCount].typeBits = -1;
        }
        uiInfo.mapCount++;
        if (uiInfo.mapCount >= UI_MAX_MAPS) {
            break;
        }
    }
}
