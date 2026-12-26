// Source: uo_cgame_mp_x86.dll 0x300354b0..0x30035676
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_300354b0_30035676.mcode

#include "../client_recovered.h"
#include "../globals.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/*
 * CG_InterpolatePlayerState(qboolean grabAngles)
 *
 * The .mcode size-guess "G_UpdateClientInfo" is REJECTED: that is a game_mp.dll
 * (server) symbol matched only by byte size (win 0x1c6 vs 0x1c8). This function is
 * cgame code — it reads cg.snap/cg.nextSnap (0x30459160/0x30459164), the cgame
 * predicted-player globals, and the cgame usercmd traps — and its behaviour is the
 * stock Quake3/CoD CG_InterpolatePlayerState.
 *
 * It produces cg.predictedPlayerState for the current render frame:
 *
 *   1. Copies the incoming snapshot's playerState wholesale into
 *      cg.predictedPlayerState (MOVSD.REP of 0x1141 == 4417 dwords == 0x4504 bytes,
 *      the embedded playerState at cg.nextSnap + 0x0c). This is the classic
 *      `cg.predictedPlayerState = cg.nextSnap->ps;` copy.
 *
 *   2. Caches the current predicted weapon's weaponInfo_t record:
 *      cg.currentWeaponInfo = bg_weaponInfos[cg.predictedPlayerState.currentWeapon]
 *      (bg_weaponInfos base 0x30134cd8, index 0x3048329c, cache 0x30487980).
 *
 *   3. When `grabAngles` is set, fetches the most recent buffered usercmd via
 *      trap_GetCurrentCmdNumber (CG_GET_CURRENT_CMD_NUMBER 0x53) / trap_GetUserCmd
 *      (CG_GET_USER_CMD 0x54) into a local usercmd_t, then runs PM_UpdateViewAngles
 *      on cg.predictedPlayerState with that command, threading the trace/mark
 *      callback CG_TraceCapsule (0x30035390) as the `ctx` argument. This lets the
 *      view angles track the very latest input instead of the (older) snapshot's.
 *
 *   4. When the next snapshot is strictly ahead of the current one in server time,
 *      lerps the smoothly-interpolated view state between cg.snap and cg.nextSnap
 *      by the fraction
 *          t = (cg.time - cg.snap->serverTime)
 *              / (cg.nextSnap->serverTime - cg.snap->serverTime)
 *      writing bobCycle (wrap + truncating Q_rint), origin, velocity, viewangles
 *      (per-component short-way LerpAngle, only when NOT grabbing angles from the
 *      command), viewHeightCurrent, adsFraction, leanFraction, and the +0x628 ps scalar
 *      into the corresponding predicted/view globals.
 *
 * ABI: one stack argument `grabAngles` (read at [ESP+0x40] after SUB ESP,0x2c and
 * four register pushes == the first argument). Returns nothing; EBX/EBP/ESI/EDI are
 * callee-saved.
 *
 * Callees:
 *   - cgame_syscall (0x30085e9c): traps 0x53 (CG_GET_CURRENT_CMD_NUMBER) and 0x54
 *     (CG_GET_USER_CMD).
 *   - PM_UpdateViewAngles (0x3000c8e0): ps in EAX, cmd + ctx on the stack.
 *   - LerpAngle (0x3004bd00): shared short-way angle interpolation, (from,to,frac).
 *   - Q_rint (0x3006be3c == _ftol2): TRUNCATES toward zero (the FMUL result is
 *     converted with a plain (int) cast, reproduced faithfully below).
 */

void CG_InterpolatePlayerState(qboolean grabAngles)
{
    float f;
    int32_t i;
    playerState_t *out;
    snapshot_t *prev;
    snapshot_t *next;

    out = &cg.predictedPlayerState;
    prev = cg.snap;      /* EBX */
    next = cg.nextSnap;  /* EBP */

    /* 1. cg.predictedPlayerState = cg.nextSnap->ps; (0x1141 dwords from next+0x0c). */
    *out = next->ps;

    /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
    cg.currentWeaponInfo = bg_weaponInfos[out->currentWeapon];

    /* 3. Optionally fold the latest usercmd's angles into the predicted state. */
    if (grabAngles) {
        usercmd_t cmd;
        int32_t cmdNum;

        cmdNum = coduo_int32_from_bits((uint32_t)trap_GetCurrentCmdNumber());
        trap_GetUserCmd(cmdNum, &cmd);
        /* ctx = CG_TraceCapsule (0x30035390), the capsule-trace callback. */
        PM_UpdateViewAngles(out, &cmd, CG_TraceCapsule);
    }

    /* 4. Interpolate only when the next snapshot is ahead in server time. */
    if (next->serverTime <= prev->serverTime) {
        return;
    }

    /* The machine forms both operands as 32-bit integer differences and FILDs them
     * (signed): numerator (cg.time - prev.serverTime), denominator (next - prev). */
    {
        int32_t sinceSnap = coduo_wrap_sub_i32(cg.time, prev->serverTime);
        int32_t snapSpan = coduo_int32_from_bits((uint32_t)next->serverTime - (uint32_t)prev->serverTime);
        f = (float)((WIDE_FLOAT)sinceSnap / (WIDE_FLOAT)snapSpan);
    }

    /* bobCycle: wrap the next value up by 256 when it is below the current one,
     * then prev + (int)((next - prev) * f). Q_rint (_ftol2) TRUNCATES toward zero. */
    i = next->ps.bobCycle;
    if (i < prev->ps.bobCycle) {
        i = coduo_int32_from_bits((uint32_t)i + 256u);
    }
    {
        int32_t bobDelta = coduo_int32_from_bits((uint32_t)i - (uint32_t)prev->ps.bobCycle);
        int32_t bobStep = coduo_fp_to_i32_extended((WIDE_FLOAT)bobDelta * (WIDE_FLOAT)f);
        out->bobCycle = coduo_int32_from_bits((uint32_t)prev->ps.bobCycle + (uint32_t)bobStep);
    }

    /* Interpolate ps.aimSpreadScale into its predicted-player-state field. */
    out->aimSpreadScale = (float)(((WIDE_FLOAT)next->ps.aimSpreadScale - (WIDE_FLOAT)prev->ps.aimSpreadScale) * (WIDE_FLOAT)f + (WIDE_FLOAT)prev->ps.aimSpreadScale);

    /* origin[3], velocity[3], and (only when not grabbing angles) viewangles[3]
     * are interpolated together in one 3-iteration loop.
     *   origin   -> cg.predictedPlayerState.psOrigin (0x304831d8 == predictedPlayerState.origin)
     *   viewangle-> interpolated-view-angle globals (0x304832ac/b0/b4, LerpAngle)
     *   velocity -> predictedPlayerState.velocity (0x304831e4) */
    for (i = 0; i < 3; i++) {
        out->psOrigin[i] = (float)(((WIDE_FLOAT)next->ps.psOrigin[i] - (WIDE_FLOAT)prev->ps.psOrigin[i]) * (WIDE_FLOAT)f + (WIDE_FLOAT)prev->ps.psOrigin[i]);

        /* 0x300355d4..0x300355ff: the view-angle call is interleaved between
         * this component's origin and velocity stores. */
        if (!grabAngles) {
            out->viewAngles[i] = LerpAngle(prev->ps.viewAngles[i], next->ps.viewAngles[i], f);
        }

        out->velocity[i] = (float)(((WIDE_FLOAT)next->ps.velocity[i] - (WIDE_FLOAT)prev->ps.velocity[i]) * (WIDE_FLOAT)f + (WIDE_FLOAT)prev->ps.velocity[i]);
    }

    /* viewHeightCurrent -> cg.predictedPlayerState.viewHeightCurrent (0x304832bc). */
    out->viewHeightCurrent = (float)(((WIDE_FLOAT)next->ps.viewHeightCurrent - (WIDE_FLOAT)prev->ps.viewHeightCurrent) * (WIDE_FLOAT)f + (WIDE_FLOAT)prev->ps.viewHeightCurrent);

    /* leanFraction -> shared interpolated global at 0x30483208. */
    out->leanFraction = (float)(((WIDE_FLOAT)next->ps.leanFraction - (WIDE_FLOAT)prev->ps.leanFraction) * (WIDE_FLOAT)f + (WIDE_FLOAT)prev->ps.leanFraction);

    /* adsFraction -> cg.predictedPlayerState.adsFraction (0x304832a4). */
    out->adsFraction = (float)(((WIDE_FLOAT)next->ps.adsFraction - (WIDE_FLOAT)prev->ps.adsFraction) * (WIDE_FLOAT)f + (WIDE_FLOAT)prev->ps.adsFraction);
}
