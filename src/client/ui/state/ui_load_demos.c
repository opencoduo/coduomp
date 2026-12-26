#include "../module/ui_functions.h"

#include <string.h>

enum {
    UI_DEMO_PROTOCOL = 3,
    UI_DEMO_EXTENSION_BUFFER_SIZE = 32,
    UI_DEMO_LIST_BUFFER_SIZE = 4096
};

// Source: uo_ui_mp_x86.dll 0x4000b950..0x4000ba8f
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000b950_4000ba8f.mcode
// Exact same-module PPC symbol: UI_LoadDemos.
void UI_LoadDemos(void)
{
    enum { UI_DEMO_SUFFIX_COMPARE_LIMIT = 99999 };
    char demolist[UI_DEMO_LIST_BUFFER_SIZE];
    char demoExt[UI_DEMO_EXTENSION_BUFFER_SIZE];
    char *demoname;
    int32_t i;
    size_t len;

    Com_sprintf(demoExt, sizeof(demoExt), "dm_%d", UI_DEMO_PROTOCOL);
    uiInfo.demoCount = trap_FS_GetFileList("demos", demoExt, demolist, sizeof(demolist));
    Com_sprintf(demoExt, sizeof(demoExt), ".dm_%d", UI_DEMO_PROTOCOL);
    if (uiInfo.demoCount) {
        if (uiInfo.demoCount > UI_MAX_DEMOS) {
            uiInfo.demoCount = UI_MAX_DEMOS;
        }
        demoname = demolist;
        for (i = 0; i < uiInfo.demoCount; i++) {
            len = strlen(demoname);
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (len >= strlen(demoExt) && !Q_stricmpn(demoExt, demoname + len - strlen(demoExt), UI_DEMO_SUFFIX_COMPARE_LIMIT)) {
                demoname[len - strlen(demoExt)] = '\0';
            }
            Q_strupr(demoname);
            uiInfo.demoList[i] = String_Alloc(demoname);
            demoname += len + 1;
        }
    }
}
