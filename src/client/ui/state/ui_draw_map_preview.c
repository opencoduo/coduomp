#include "../module/ui_functions.h"

enum {
    UI_MAP_SHADER_UNREGISTERED = -1
};

// Source: uo_ui_mp_x86.dll 0x40009d90..0x40009e59
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_40009d90_40009e59.mcode
// Exact same-module PPC symbol: UI_DrawMapPreview.
void UI_DrawMapPreview(const rectDef_t *rect, qboolean netMap)
{
    int32_t map = netMap ? ui_currentNetMap : ui_currentMap;

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (uiInfo.mapCount <= 0) {
        UI_DrawHandlePic(rect->x, rect->y, rect->w, rect->h, trap_R_RegisterShaderNoMip("menu/art/unknownmap", R_IMAGE_TRACK_UI));
        return;
    }

    if (map < 0 || map >= uiInfo.mapCount) {
        if (netMap) {
            ui_currentNetMap = 0;
            trap_Cvar_Set("ui_currentNetMap", "0");
        } else {
            ui_currentMap = 0;
            trap_Cvar_Set("ui_currentMap", "0");
        }
        map = 0;
    }
    if (ui_maps[map].imageShader == UI_MAP_SHADER_UNREGISTERED) {
        ui_maps[map].imageShader = trap_R_RegisterShaderNoMip(ui_maps[map].imageName, R_IMAGE_TRACK_UI);
    }
    if (ui_maps[map].imageShader > 0) {
        UI_DrawHandlePic(rect->x, rect->y, rect->w, rect->h, ui_maps[map].imageShader);
    } else {
        UI_DrawHandlePic(rect->x, rect->y, rect->w, rect->h, trap_R_RegisterShaderNoMip("menu/art/unknownmap", R_IMAGE_TRACK_UI));
    }
}
