#include "../module/ui_functions.h"

// Source: uo_ui_mp_x86.dll 0x4000d640..0x4000d68b
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000d640_4000d68b.mcode
// Exact same-module PPC symbol: UI_MapCountByGameType.
int32_t UI_MapCountByGameType(void)
{
    int32_t i, c;
    uint32_t game;

    c = 0;
    game = (uint32_t)ui_netGameType & 31u;
    for (i = 0; i < uiInfo.mapCount; i++) {
        ui_maps[i].active = qfalse;
        if (ui_maps[i].typeBits & (1u << game)) {
            c++;
            ui_maps[i].active = qtrue;
        }
    }
    return c;
}
