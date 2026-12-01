// Source: uo_cgame_mp_x86.dll 0x30041a30..0x30041e1c
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30041a30_30041e1c.mcode

#include "compat/crt/sqrt_compat.h"
#include "../client_recovered.h"
#include "compat/coduo_native_x87.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

/*
 * CG_CalcViewValues builds the current frame's renderer refdef and returns true
 * when either the view-origin collision trace clipped the camera or the final
 * view-projection pass reported its special mark-render result.
 *
 * The .mcode's PM_UFOMove label is rejected: PM_UFOMove is already proven at
 * 0x300098c0, while this body exclusively owns cg.refdef setup and dispatches the
 * locked, intermission, turret/vehicle, first-person, and third-person view
 * helpers. CG_CalcViewValues is the same-module PPC name whose behavior and call
 * graph match this dispatcher; no size correspondence is used.
 */

#define CG_BOB_CYCLE_DIVISOR        255.0f
#define CG_BOB_PHASE_TWO_PI           6.2831855f
#define CG_VIEW_BOB_VERTICAL_DELAY_MS 500
#define CG_VIEW_COLLISION_DOWN         8.0f
#define CG_VIEW_COLLISION_UP         200.0f

enum {
    /* playerStateFlags bit selecting the post-jump vertical-speed bob input. */
    CG_VIEW_BOB_VERTICAL_SPEED_FLAG = 0x10,
    CG_VIEW_COLLISION_MASK = 0x20,
    CG_VIEW_COLLISION_HANDLE = 32,
    CG_VIEW_TRACE_EXCLUDE_NONE = -1
};

static const vec3_t cg_viewCollisionMins = { -8.0f, -8.0f, -8.0f };
static const vec3_t cg_viewCollisionMaxs = {  8.0f,  8.0f,  8.0f };

qboolean CG_CalcViewValues(void)
{
    /* 0x30041a35..0x30041a41: exactly 20 dwords (sizeof refdef_t) cleared. */
    memset(&cg.refdef, 0, sizeof(cg.refdef));

    /* Locked/cube-face rendering owns a complete special refdef and never runs
     * the normal FOV/projection path. */
    if (cg.lockedViewFace != 0) {
        CG_BuildLockedViewRefdef();
        return qfalse;
    }

    CG_CalcVrect();

    if (cg.screenReadyState != 0) {
        CG_Error(cg_cinematicCameraUnavailableMessage);
    }

    if (cg.predictedPlayerState.pmType == PM_TYPE_INTERMISSION) {
        vec3_t right;

        memcpy(cg.refdef.vieworg, cg.predictedPlayerState.psOrigin,
               sizeof(cg.refdef.vieworg));
        memcpy(cg.refdefViewAngles, cg.predictedPlayerState.viewAngles,
               sizeof(cg.refdefViewAngles));

        AngleVectors(cg.refdefViewAngles, cg.refdef.viewaxis[0], right,
                     cg.refdef.viewaxis[2]);
        /* Retail computes row 1 as 0.0f - right (FLD 0.0 / FSUB, 0x30041ae0..0x30041b0a),
         * so a +0.0 right component yields +0.0, not -0.0. */
        cg.refdef.viewaxis[1][0] = 0.0f - right[0];
        cg.refdef.viewaxis[1][1] = 0.0f - right[1];
        cg.refdef.viewaxis[1][2] = 0.0f - right[2];

        return CG_CalcViewProjection();
    }

    /* 0x30041b1d..0x30041ba6: cache the exact bob phase and the speed input used
     * by first-person/weapon bob. The bit-0x10 path suppresses it for 500 ms,
     * then uses vertical speed; the ordinary path uses horizontal magnitude. */
    {
        float bobByte = (float)(cg.predictedPlayerState.bobCycle & 255);
        cg.bobCyclePhase = (float)(
            ((long double)bobByte / (long double)CG_BOB_CYCLE_DIVISOR) *
            (long double)CG_BOB_PHASE_TWO_PI +
            (long double)CG_BOB_PHASE_TWO_PI);

        if ((cg.predictedPlayerState.playerStateFlags &
             CG_VIEW_BOB_VERTICAL_SPEED_FLAG) != 0) {
            int32_t elapsed = coduo_wrap_sub_i32(cg.time, cg.predictedPlayerState.lastJumpCommandTime);
            cg.xyspeed =
                (elapsed < CG_VIEW_BOB_VERTICAL_DELAY_MS)
                    ? 0.0f
                    : cg.predictedPlayerState.velocity[2];
        } else {
            float vx = cg.predictedPlayerState.velocity[0];
            float vy = cg.predictedPlayerState.velocity[1];
            /* 0x30041b91: _CIsqrt consumes the sum-of-squares as a raw st(0)
             * (80-bit, never rounded to float). sqrtl keeps the argument 80-bit;
             * the store to cg.xyspeed (0x30041b96 FSTP DWORD) is the only
             * rounding to float. sqrtf would round the argument first. */
            cg.xyspeed = (float)coduomp_crt_sqrtl(
                (long double)vy * (long double)vy +
                (long double)vx * (long double)vx);
        }
    }

    /* Vehicle/turret angle state is updated before the predicted angles are
     * copied into the refdef; the callee may update playerState.viewAngles. */
    CG_CalcVehicleViewValues();
    memcpy(cg.refdef.vieworg, cg.predictedPlayerState.psOrigin,
           sizeof(cg.refdef.vieworg));
    memcpy(cg.refdefViewAngles, cg.predictedPlayerState.viewAngles,
           sizeof(cg.refdefViewAngles));

    /* 0x30041bb0..0x30041c9e: decay the prediction-origin error only for a
     * strictly interior fraction. The timestamp is cleared outside (0,1). */
    if (cg_errordecay_vmCvar.value > 0.0f) {
        int32_t elapsed = coduo_wrap_sub_i32(cg.time, cg.predictedErrorTime);
        float elapsedFloat = (float)elapsed;
        float decay = (float)(
            ((long double)cg_errordecay_vmCvar.value -
             (long double)elapsedFloat) /
            (long double)cg_errordecay_vmCvar.value);

        if (decay > 0.0f && decay < 1.0f) {
            /* Each scaled error stays wide until it has been added to the
             * origin; only the resulting coordinate is rounded to float. */
            cg.refdef.vieworg[0] = (float)((long double)cg.predictedError[0] * decay + cg.refdef.vieworg[0]);
            cg.refdef.vieworg[1] = (float)((long double)cg.predictedError[1] * decay + cg.refdef.vieworg[1]);
            cg.refdef.vieworg[2] = (float)((long double)cg.predictedError[2] * decay + cg.refdef.vieworg[2]);
        } else {
            cg.predictedErrorTime = 0;
        }
    }

    CG_CalcTurretViewValues();

    /* 0x30041ca9..0x30041cdc: choose the final positional view offset. */
    if (cg.renderingThirdPerson != 0) {
        CG_OffsetThirdPersonView();
    } else if ((cg.predictedPlayerState.entityStateFlags &
                EF_IN_VEHICLE) != 0 &&
               cg.predictedPlayerState.viewLockedEntityNum != ENTITYNUM_NONE) {
        CG_CalcVehicleViewPos();
    } else {
        CG_OffsetFirstPersonView();
    }

    qboolean cameraClipped = qfalse;

    /* Noclip bypasses the vertical view-origin collision adjustment. Otherwise
     * the content probe at vieworg-8 gates an 8-unit box trace from vieworg+200
     * down to that lower point. A hit (fraction < 1) replaces vieworg with
     * trace.endpos. */
    if (cg.predictedPlayerState.pmType != PM_TYPE_NOCLIP) {
        vec3_t lowerPoint;
        lowerPoint[0] = cg.refdef.vieworg[0];
        lowerPoint[1] = cg.refdef.vieworg[1];
        lowerPoint[2] = cg.refdef.vieworg[2] - CG_VIEW_COLLISION_DOWN;

        if (CG_PointContents(lowerPoint,
                                        CG_VIEW_TRACE_EXCLUDE_NONE,
                                        CG_VIEW_COLLISION_MASK) != 0) {
            vec3_t upperPoint;
            trace_t trace;

            upperPoint[0] = cg.refdef.vieworg[0];
            upperPoint[1] = cg.refdef.vieworg[1];
            upperPoint[2] = cg.refdef.vieworg[2] + CG_VIEW_COLLISION_UP;

            /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
            CG_Trace(CG_VIEW_COLLISION_HANDLE, lowerPoint,
                     cg_viewCollisionMaxs,
                     &trace,
                     upperPoint,
                     cg_viewCollisionMins,
                     CG_VIEW_TRACE_EXCLUDE_NONE);

            if (trace.fraction < 1.0f) {
                memcpy(cg.refdef.vieworg, trace.endpos,
                       sizeof(cg.refdef.vieworg));
                cameraClipped = qtrue;
            }
        }
    }

    /* Build viewaxis from the final angles. AngleVectors returns `right`; the
     * renderer axis convention stores 0.0f - right as row 1 (FLD 0.0 / FSUB,
     * 0x30041dca..0x30041df4), so a +0.0 right component yields +0.0. */
    {
        vec3_t right;
        AngleVectors(cg.refdefViewAngles, cg.refdef.viewaxis[0], right,
                     cg.refdef.viewaxis[2]);
        cg.refdef.viewaxis[1][0] = 0.0f - right[0];
        cg.refdef.viewaxis[1][1] = 0.0f - right[1];
        cg.refdef.viewaxis[1][2] = 0.0f - right[2];
    }

    if (CG_CalcViewProjection() != qfalse || cameraClipped != qfalse) {
        return qtrue;
    }
    return qfalse;
}
