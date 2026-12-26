// Source: uo_cgame_mp_x86.dll 0x30031720..0x30031864
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30031720_30031864.mcode
//
// CG_GetValue -- numeric-value callback installed in DC slot +0x58.
// It returns HUD values used by Item_OwnerDraw_Paint color ranges.  The switch
// and all integer-to-float conversions below come directly from x87 FILD/FIDIV.

#include "client/cgame/client_recovered.h"

enum cgOwnerDrawValueId {
    CG_ODV_LOCAL_HUD_VALUE = 4,
    CG_ODV_AMMO = 5,
    CG_PLAYER_SCORE = 21, /* Exact retail uo/menudef.h name; reads score at 0x30031824. */
    CG_ODV_HUD_STAT_E0 = 27, /* id 27 reads cgs.scores2 (0x304480e0) at 0x30031856. */
    CG_ODV_HUD_STAT_DC = 28, /* id 28 reads cgs.scores1 (0x304480dc) at 0x3003184f. */
    CG_ODV_ITERATED_HUD_VALUE = 41,
    CG_ODV_CLIP = 70
};

float CG_GetValue(int32_t ownerDraw, int32_t colorRangeType)
{
    centity_t *cent;
    clientInfo_t *ci;
    playerState_t *ps;
    int32_t clientNum;
    int32_t selectedClient;
    int32_t ammoIndex;
    int32_t clipIndex;

    clientNum = cg.snap->ps.psClientNum;
    ps = &cg.snap->ps;

    switch (ownerDraw) {
    case CG_ODV_ITERATED_HUD_VALUE:
        if (cg_currentSelectedPlayer.integer < 0 || cg_currentSelectedPlayer.integer >= cg_hudEmitCount) {
            cg_currentSelectedPlayer.integer = 0;
        }
        selectedClient = cgame_compat_read_target_i32_index(cg_hudEmitClientTable, cg_currentSelectedPlayer.integer);
        ci = cgame_compat_unchecked_clientinfo(&bgs.clientinfo[0], selectedClient);
        /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
        if (ci->infoValid) {
            return (float)ci->health;
        }
        break;

    case CG_ODV_AMMO:
        cent = &cg_entities[clientNum];
        if (cent->currentState.weapon) {
            ammoIndex = bg_weaponInfos[cent->currentState.weapon]->ammoIndex;
            if (colorRangeType == COLOR_RANGE_RELATIVE) {
                return (float)((WIDE_FLOAT)ps->ammo[ammoIndex] / (WIDE_FLOAT)bg_ammoTypeMax[ammoIndex]);
            }
            return (float)ps->ammo[ammoIndex];
        }
        break;

    case CG_ODV_CLIP:
        cent = &cg_entities[clientNum];
        if (cent->currentState.weapon) {
            clipIndex = bg_weaponInfos[cent->currentState.weapon]->clipIndex;
            if (colorRangeType == COLOR_RANGE_RELATIVE) {
                return (float)((WIDE_FLOAT)ps->clips[clipIndex] / (WIDE_FLOAT)bg_ammoClipSizes[clipIndex]);
            }
            return (float)ps->clips[clipIndex];
        }
        break;

    case CG_PLAYER_SCORE:
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        if ((uint32_t)clientNum >= (uint32_t)MAX_CLIENTS) {
            Com_Error(ERR_DROP, "\x15" "CG_OwnerDrawValue: invalid client number %i", clientNum);
            return 0.0f;
        }
        if (bgs.clientinfo[clientNum].infoValid) {
            return (float)bgs.clientinfo[clientNum].score;
        }
        return 0.0f;

    case CG_ODV_LOCAL_HUD_VALUE:
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        if ((uint32_t)clientNum >= (uint32_t)MAX_CLIENTS) {
            Com_Error(ERR_DROP, "\x15" "CG_OwnerDrawValue: invalid client number %i", clientNum);
            return 0.0f;
        }
        if (!bgs.clientinfo[clientNum].infoValid) {
            return 0.0f;
        }
        return (float)bgs.clientinfo[clientNum].health;

    case CG_ODV_HUD_STAT_DC:
        return (float)cgs.scores1;

    case CG_ODV_HUD_STAT_E0:
        return (float)cgs.scores2;

    default:
        break;
    }

    return -1.0f;
}
