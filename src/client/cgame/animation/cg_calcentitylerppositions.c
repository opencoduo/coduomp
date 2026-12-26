// Source: uo_cgame_mp_x86.dll 0x30021d30..0x30021e80
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30021d30_30021e80.mcode
//
// CG_CalcEntityLerpPositions (0x30021d30) — compute one client entity's
// interpolated render/"weapon" angles into its centity +0x208 lerpOrigin /
// +0x214 lerpAngles block, and mirror the derived view angles into the
// entity's per-client / per-corpse 0x4d0-stride state record.
//
// NAMING: the .mcode header assigns the SIZE-GUESS name "BG_CalculateWeaponAngles"
// (matched only on byte size 0x150). REJECTED: this is not the shared BG
// weapon-position math family (BG_CalculateWeaponPosition / _AddIdleSway /
// _AddViewKick, 0x30014.. / 0x30015..); this function reads a centity's
// currentState trajectories, evaluates them at cg.time via BG_EvaluateTrajectory,
// writes the entity's centity-level lerpOrigin block, and mover-lag-adjusts it.
// The address already had TWO divergent provisional names in the shared header —
// CG_CalcEntityLerpPositions (from the HUD-tag draw callers) and
// CG_UpdateEntityDObjRenderState (from the CG_AddPacketEntities callers). Those are
// the same function; this reconstruction consolidates them onto
// CG_CalcEntityLerpPositions. The Mac symbol of that name has the identical two
// named direct callees, BG_EvaluateTrajectory and CG_AdjustPositionForMover;
// "DObjRenderState" is disproven by the absence of DObj access. See
// client_recovered.h.
//
// ABI: one caller-cleaned int32 cdecl stack arg — the centity pointer (loaded
// MOV EBP,[ESP+8] after PUSH EBP). Plain RET. No register arguments.
//
// The centity combines the client-side interpolation state with the embedded
// network entity state at the same base address:
//   - centity-level lerpOrigin(+0x208) / lerpAngles(+0x214), which this writes;
//   - embedded currentState number(+0x0),
//                              eType(+0x4), pos(+0xc) / apos(+0x30) trajectories,
//                              vehicleEntityNum(+0x74), moverEntityNum(+0x7c),
//                              otherEntityNum(+0x94), and the two scalars
//                              leanValue(+0x6c)/leanf(+0xd8).
//
// Machine-code facts preserved:
//   - 0x30021d35: eType == ET_SOUND_BLEND(9) AND vehicleEntityNum(+0x74) != 0x3ff
//     -> copy the six dwords +0x208..+0x21c straight from
//     cg_entities[vehicleEntityNum] (proxy/attach entity) and return.
//   - 0x30021d9a: switch on currentState.pos.trType(+0xc): TR_INTERPOLATE(1), OR
//     TR_LINEAR_STOP(3) with currentState.number(+0x0) < 0x40 (below MAX_CLIENTS),
//     tail-call the sibling smoothing routine 0x30021bb0 and return.
//   - 0x30021dbd: otherwise evaluate the two trajectories at cg.time
//     (BG_EvaluateTrajectory, register ABI EAX=atTime, ECX=out, EBX=tr):
//        lerpOrigin     = eval(&currentState.pos , cg.time)
//        lerpAngles = eval(&currentState.apos, cg.time)
//   - 0x30021de5: on currentState.eType(+0x4): ET_PLAYER(1) selects
//     bgs.clientinfo[otherEntityNum(+0x94)]; ET_PLAYER_CORPSE(2) selects
//     cgs.corpseInfo[number(+0x0) - 0x40]; any other eType skips the block
//     write. Both stride-0x4d0 tables carry the shared cgLerpAngleBlock_t at +0x3e0.
//   - 0x30021e18..0x30021e4f: write the block { leanAmount=leanValue,
//     viewPitch=lerpAngles[0], viewYaw=lerpAngles[1],
//     viewRoll=lerpAngles[2], leanFraction=leanf }, THEN zero
//     lerpAngles[0] and lerpAngles[2] (NOT [1]). The five block dwords
//     are plain int/float MOV copies; modeled as float copies (the source fields are
//     angles/trajectory outputs).
//   - 0x30021e55: unless the entity IS cg.predictedPlayerEntity (0x304876c8), apply
//     CG_AdjustPositionForMover to lerpOrigin: in=out=&lerpOrigin,
//     moverNum=moverEntityNum(+0x7c), fromTime=cg.snap->serverTime(+0x8), toTime=cg.time,
//     angleDelta=NULL (ECX==0). cdecl; caller `add esp,0xc`.

#include <stddef.h>
#include <string.h>
#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

/* cg_entities[] — the DLL's centity array (stride 0x288 == sizeof centity_t),
 * base cg_entities. */

void CG_CalcEntityLerpPositions(centity_t *cent)
{
    /* cent is used directly for its currentState/trajectory view of the same
     * physical centity. */
    centity_t *other;
    clientInfo_t *ci = NULL;

    /* 0x30021d35: ET_SOUND_BLEND proxy — copy a referenced entity's angle block.
     * vehicleEntityNum is +0x74; ENTITYNUM_NONE is 0x3ff. */
    if (cent->currentState.eType == ET_SOUND_BLEND && cent->currentState.vehicleEntityNum != ENTITYNUM_NONE) {
        /* 0x30021d45: cg_entities[vehicleEntityNum] (stride 0x288). */
        other = &cg_entities[cent->currentState.vehicleEntityNum];
        /* 0x30021d50..0x30021d92: six raw dword copies of lerpOrigin and
         * lerpAngles. The two vec3s are contiguous in centity_t. */
        memcpy(cent->lerpOrigin, other->lerpOrigin, sizeof(cent->lerpOrigin) + sizeof(cent->lerpAngles));
        return;
    }
    /* vehicleEntityNum == 0x3ff falls through to the derive path (0x30021d43 JZ). */

    /* 0x30021d9a: on the position trajectory type (+0xc), some entities use a separate
     * smoothing routine (0x30021bb0) instead of the direct trajectory evaluation.
     * 0x30021db2: ESI = entity; 0x30021db4 tail-call the sibling. */
    if (cent->currentState.pos.trType == TR_INTERPOLATE) {
        CG_InterpolateEntityPosition(cent);
        return;
    }

    if (cent->currentState.pos.trType == TR_LINEAR_STOP && cent->currentState.number < MAX_CLIENTS) {
        CG_InterpolateEntityPosition(cent);
        return;
    }

    /* 0x30021dbd..0x30021de0: evaluate the pos/apos trajectories at cg.time.
     * BG_EvaluateTrajectory register ABI: EAX=atTime(cg.time), ECX=out, EBX=tr. */
    BG_EvaluateTrajectory(&cent->currentState.pos, cg.time, cent->lerpOrigin);
    BG_EvaluateTrajectory(&cent->currentState.apos, cg.time, cent->lerpAngles);

    /* 0x30021de5: select the per-entity 0x4d0-stride state record whose shared
     * angle block (+0x3e0) receives the derived view angles. */
    if (cent->currentState.eType == ET_PLAYER) {
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        const int32_t clientNum = cent->currentState.clientNum;
        if ((uint32_t)clientNum >= (uint32_t)MAX_CLIENTS) {
            Com_Error(ERR_DROP, "\x15" "CG_CalcEntityLerpPositions: " "invalid client number %i", clientNum);
            return;
        }
        ci = &bgs.clientinfo[clientNum];
    } else if (cent->currentState.eType == ET_PLAYER_CORPSE) {
        /* 0x30021e07: cgs.corpseInfo[number - 0x40] (stride 0x4d0). */
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        uint32_t corpseIndex = (uint32_t)cent->currentState.number - (uint32_t)PLAYER_CLONE_ENTITYNUM_BASE;
        if (corpseIndex >= (uint32_t)PLAYER_CLONE_COUNT) {
            Com_Error(ERR_DROP, "\x15" "CG_CalcEntityLerpPositions: " "invalid player clone entity %i", cent->currentState.number);
            return;
        }
        ci = &cgs.corpseInfo[corpseIndex];
    }

    if (ci) {
        float leanFraction;

        /* 0x30021e18..0x30021e4f: publish the interpolated view angles into the
         * shared block, then zero lerpAngles[0] and [2] on the centity. */
        memcpy(&ci->leanAmount, &cent->currentState.leanValue, sizeof(ci->leanAmount));
        memcpy(&ci->viewPitch, &cent->lerpAngles[0], sizeof(ci->viewPitch));
        memcpy(&ci->viewYaw, &cent->lerpAngles[1], sizeof(ci->viewYaw));
        memcpy(&ci->viewRoll, &cent->lerpAngles[2], sizeof(ci->viewRoll));
        /* 0x30021e41 loads leanf before the zero stores and publishes it after. */
        memcpy(&leanFraction, &cent->currentState.leanf, sizeof(leanFraction));
        /* 0x30021e47 / 0x30021e4d: zero lerpAngles[2] then [0] (not [1]). */
        cent->lerpAngles[2] = 0.0f;
        cent->lerpAngles[0] = 0.0f;
        memcpy(&ci->leanFraction, &leanFraction, sizeof(ci->leanFraction));
    }

    /* 0x30021e55: the singleton cg.predictedPlayerEntity skips the mover-lag pass. */
    if (cent != &cg.predictedPlayerEntity) {
        /* 0x30021e5d..0x30021e73: mover-lag-correct lerpOrigin in place.
         * fromTime = cg.snap->serverTime, toTime = cg.time, angleDelta = NULL. */
        CG_AdjustPositionForMover(cent->lerpOrigin, cent->currentState.groundEntityNum, cg.snap->serverTime, cg.time, cent->lerpOrigin, NULL);
    }
}
