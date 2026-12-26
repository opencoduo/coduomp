#include "../module/ui_functions.h"

enum {
    UI_CINEMATIC_DISABLED = -2,
    UI_PREVIEW_CINEMATIC_FLAGS = 10
};

// Source: uo_ui_mp_x86.dll 0x40009cf0..0x40009d8b
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_40009cf0_40009d8b.mcode
// Exact same-module PPC symbol: UI_DrawPreviewCinematic.
void UI_DrawPreviewCinematic(const rectDef_t *rect)
{
    if (uiInfo.previewMovie > UI_CINEMATIC_DISABLED) {
        /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
        if (uiInfo.movieIndex < 0 || uiInfo.movieIndex >= uiInfo.movieCount) {
            if (uiInfo.previewMovie >= 0) {
                trap_CIN_StopCinematic(uiInfo.previewMovie);
            }
            uiInfo.previewMovie = UI_CINEMATIC_DISABLED;
            return;
        }
        uiInfo.previewMovie = trap_CIN_PlayCinematic(va("%s.roq", uiInfo.movieList[uiInfo.movieIndex]), 0, 0, 0, 0, UI_PREVIEW_CINEMATIC_FLAGS);
        if (uiInfo.previewMovie >= 0) {
            trap_CIN_RunCinematic(uiInfo.previewMovie);
            trap_CIN_SetExtents(uiInfo.previewMovie, (int32_t)rect->x, (int32_t)rect->y, (int32_t)rect->w, (int32_t)rect->h);
            trap_CIN_DrawCinematic(uiInfo.previewMovie);
        } else {
            uiInfo.previewMovie = UI_CINEMATIC_DISABLED;
        }
    }
}
