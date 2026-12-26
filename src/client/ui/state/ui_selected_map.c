#include "../module/ui_functions.h"
#include "../module/ui_globals.h"

// Source: uo_ui_mp_x86.dll 0x4000eb00..0x4000eb42
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000eb00_4000eb42.mcode
// Exact same-module PPC symbol: UI_SelectedMap.
const char *UI_SelectedMap(int32_t index, int32_t *actual)
{
    int32_t i, c;

    c = 0;
    *actual = 0;
    for (i = 0; i < uiInfo.mapCount; i++) {
        if (ui_maps[i].active) {
            if (c == index) {
                *actual = i;
                return ui_maps[i].displayName;
            } else {
                c++;
            }
        }
    }
    return "";
}
