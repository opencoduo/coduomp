#include "../module/ui_functions.h"

// Source: uo_ui_mp_x86.dll 0x40009fa0..0x4000a070
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_40009fa0_4000a070.mcode
// Exact same-module PPC symbol: UI_DrawNetMapCinematic.
void UI_DrawNetMapCinematic(const rectDef_t *rect)
{
    if (ui_currentNetMap < 0 || ui_currentNetMap > uiInfo.mapCount) {
        ui_currentNetMap = 0;
        trap_Cvar_Set("ui_currentNetMap", "0");
    }

    if (uiInfo.serverStatus.currentServerCinematic >= 0) {
        trap_CIN_RunCinematic(uiInfo.serverStatus.currentServerCinematic);
        trap_CIN_SetExtents(uiInfo.serverStatus.currentServerCinematic, (int32_t)rect->x, (int32_t)rect->y, (int32_t)rect->w, (int32_t)rect->h);
        trap_CIN_DrawCinematic(uiInfo.serverStatus.currentServerCinematic);
    } else {
        UI_DrawNetMapPreview(rect);
    }
}
