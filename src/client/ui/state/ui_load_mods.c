#include "../module/ui_functions.h"
#include "compat/crt/msvc_compat.h"

#include <string.h>

enum {
    UI_BASEGAME_BUFFER_SIZE = 64,
    UI_BASEGAME_COPY_SIZE = 63,
    UI_MOD_LIST_BUFFER_SIZE = 2048
};

// Source: uo_ui_mp_x86.dll 0x4000b720..0x4000b858
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000b720_4000b858.mcode
// Exact same-module PPC symbol: UI_LoadMods.
void UI_LoadMods(void)
{
    char basegame[UI_BASEGAME_BUFFER_SIZE];
    char dirlist[UI_MOD_LIST_BUFFER_SIZE];
    char *dirptr;
    char *descptr;
    int32_t numdirs;
    int32_t i;
    size_t dirlen;

    /* strncpy(dst, src, 0x3f) + dst[0x3f] = 0: 63 characters survive. */
    Q_strncpyz(basegame, UI_Cvar_VariableString("fs_basegame"), UI_BASEGAME_COPY_SIZE + 1);
    uiInfo.modCount = 0;
    numdirs = trap_FS_GetFileList("$modlist", "", dirlist, sizeof(dirlist));
    dirptr = dirlist;
    for (i = 0; i < numdirs; i++) {
        dirlen = strlen(dirptr) + 1;
        descptr = dirptr + dirlen;
        /* 0x4000b7bb and 0x4000b7cd: case-insensitive module CRT _stricmp
         * (0x4002ab15) against "main" (0x40033e4c) and fs_basegame. */
        if (coduo_crt_stricmp(dirptr, "main") && coduo_crt_stricmp(dirptr, basegame)) {
            uiInfo.modList[uiInfo.modCount].directory = String_Alloc(dirptr);
            uiInfo.modList[uiInfo.modCount].description = String_Alloc(descptr);
            uiInfo.modCount++;
        }
        dirptr += dirlen + strlen(descptr) + 1;
        if (uiInfo.modCount >= UI_MAX_MODS) {
            break;
        }
    }
}
