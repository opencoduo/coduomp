// Source: uo_cgame_mp_x86.dll display/cinematic and HUD-selection callbacks.
// Evidence: corresponding cgame_mp/mcode/uo_cgame_mp_x86/FUN_*.mcode records.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "client/cgame/client_recovered.h"
#include "compat/crt/atof_compat.h"
#include "client/cgame/globals.h"

WIDE_FLOAT CG_Cvar_Get(const char *cvar) /* 0x3002d530 */
{
    char buff[128];

    memset(buff, 0, sizeof(buff));
    trap_Cvar_VariableStringBuffer(cvar, buff, sizeof(buff));
    /* 0x3002d56f CALL atof; authoritative Win32 returns immediately with the
     * binary64 value still in ST0.  Keep that value in the display-context
     * carrier; consumers perform their own proven binary32/binary64 stores. */
    return (WIDE_FLOAT)coduo_compat_atof(buff);
}

int32_t CG_OwnerDrawWidth(int32_t ownerDraw, int32_t font, float scale) /* 0x3002d590 */
{
    enum {
        OWNERDRAW_WIDTH_GAMETYPE = 39,
        OWNERDRAW_WIDTH_FRAGGED_BY = 50
    };
    const char *text;

    switch (ownerDraw) {
    case OWNERDRAW_WIDTH_GAMETYPE:
        return trap_R_Text_Width(CG_GameTypeString(), font, CG_FloatBits(scale), 0);
    case OWNERDRAW_WIDTH_FRAGGED_BY:
        text = cg.killerName[0] != '\0' ? va("Fragged by %s", cg.killerName) : g_str_empty;
        return trap_R_Text_Width(text, font, CG_FloatBits(scale), 0);
    }
    return 0;
}

int32_t CG_PlayCinematic(const char *name, float x, float y, float w, float h) /* 0x3002d610 */
{
    enum { CG_CINEMATIC_PLAY_FLAGS = 1 << 1 }; /* CIN_LOOP */
    int32_t hInt, wInt, yInt, xInt;

    /* Four FLD/_ftol2 pairs execute in h,w,y,x order before the trap call. */
    hInt = coduo_fp_to_i32_extended(h);
    wInt = coduo_fp_to_i32_extended(w);
    yInt = coduo_fp_to_i32_extended(y);
    xInt = coduo_fp_to_i32_extended(x);

    return trap_CIN_PlayCinematic(name, xInt, yInt, wInt, hInt, CG_CINEMATIC_PLAY_FLAGS);
}

void CG_StopCinematic(int32_t handle) /* 0x3002d650 */
{
    trap_CIN_StopCinematic(handle);
}

void CG_DrawCinematic(int32_t handle, float x, float y, float w, float h) /* 0x3002d670 */
{
    int32_t hInt, wInt, yInt, xInt;

    /* The set-extents path has the same ordered h,w,y,x conversion chain. */
    hInt = coduo_fp_to_i32_extended(h);
    wInt = coduo_fp_to_i32_extended(w);
    yInt = coduo_fp_to_i32_extended(y);
    xInt = coduo_fp_to_i32_extended(x);

    trap_CIN_SetExtents(handle, xInt, yInt, wInt, hInt);
    trap_CIN_DrawCinematic(handle);
}

void CG_RunCinematicFrame(int32_t handle) /* 0x3002d6c0 */
{
    trap_CIN_RunCinematic(handle);
}

static void cgame_compat_publish_selected_player(void)
{
    /* NOT_FROM_ORIGINAL_SOURCE: source factoring of the identical publish tail
     * in the three original selection callbacks. */
    const int32_t selected = cg_currentSelectedPlayer.integer;

    if (selected >= 0 && selected < cg_hudEmitCount)
        trap_Cvar_Set("cg_selectedPlayer", va("%d", cg_hudEmitClientTable[selected]));
}

void CG_SetSelectedPlayerName(void) /* 0x3002ea90 */
{
    cgame_compat_publish_selected_player();
}

void CG_GetSelectedPlayer(void) /* 0x3002ead0 */
{
    if (cg_currentSelectedPlayer.integer < 0 || cg_currentSelectedPlayer.integer >= cg_hudEmitCount) {
        cg_currentSelectedPlayer.integer = 0;
    }
}

void CG_SelectNextPlayer(void) /* 0x3002eaf0 */
{
    if (cg_currentSelectedPlayer.integer < 0 || cg_currentSelectedPlayer.integer >= cg_hudEmitCount) {
        cg_currentSelectedPlayer.integer = 0;
    } else {
        cg_currentSelectedPlayer.integer = coduo_int32_from_bits((uint32_t)cg_currentSelectedPlayer.integer + 1u);
    }
    CG_SetSelectedPlayerName();
}

void CG_SelectPrevPlayer(void) /* 0x3002eb40 */
{
    int32_t selected = cg_currentSelectedPlayer.integer;
    const int32_t count = cg_hudEmitCount;

    if (selected > 0 && selected < count)
        selected = coduo_int32_from_bits((uint32_t)selected - 1u);
    else
        selected = count;

    cg_currentSelectedPlayer.integer = selected;
    if (selected >= 0 && selected < count)
        trap_Cvar_Set("cg_selectedPlayer", va("%d", cg_hudEmitClientTable[selected]));
}
