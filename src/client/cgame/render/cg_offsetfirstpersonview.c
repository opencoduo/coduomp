// Source: uo_cgame_mp_x86.dll 0x3003fb60..0x3003ffb7
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3003fb60_3003ffb7.mcode

#include "../client_recovered.h"
#include "../globals.h"
#include "compat/coduo_native_x87.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

/*
 * CG_OffsetFirstPersonView — add the first-person view-height, damage-kick,
 * movement-bob, lean, and impact-event offsets to the refdef origin and angles.
 *
 * The .mcode header's PM_Weapon_FinishWeaponChange label is a size-only guess and
 * is rejected. The sole call site is the first-person arm of CG_CalcViewValues,
 * the body reads/writes cg.refdef and cg.refdefViewAngles throughout, and the
 * same-module PPC name bank identifies this view helper as
 * CG_OffsetFirstPersonView.
 */

#define CG_DEG2RAD 0.01745329238474369f

enum {
    CG_FIRST_PERSON_TRACE_HANDLE = 17,
    CG_IMPACT_KICK_RISE_MS = 150,
    CG_IMPACT_KICK_FALL_MS = 300,
    CG_IMPACT_KICK_TOTAL_MS = 450
};

static const vec3_t cg_firstPersonTraceMins = { -8.0f, -8.0f, -8.0f };
static const vec3_t cg_firstPersonTraceMaxs = {  8.0f,  8.0f,  8.0f };

void CG_OffsetFirstPersonView(void)
{
    float *origin;
    float *angles;
    vec3_t offset = { 0.0f, 0.0f, 0.0f };
    float delta;
    float f;

    /* 0x3003fb60..0x3003fb74: the incoming snapshot's embedded pmType is the
     * early gate. The branch happens after the register saves in machine code,
     * but has no source-level side effect. */
    if (cg.nextSnap->ps.pmType == PM_TYPE_INTERMISSION) {
        return;
    }

    origin = cg.refdef.vieworg;
    angles = cg.refdefViewAngles;

    /* 0x3003fb7a..0x3003fbe4: the damage-kick time values are expressed relative
     * to the player-state tail time base. The first delta is zero when there has
     * not yet been a directional damage event. */
    {
        bg_view_angle_state_t state;

        state.ps = &cg.predictedPlayerState;
        if (cg.damageDirLatestServerTime) {
            state.viewKickStartTime = (int32_t)((uint32_t)cg.damageDirLatestServerTime - (uint32_t)cg.predictedPlayerState.deltaTime);
        } else {
            state.viewKickStartTime = 0;
        }
        state.time = coduo_wrap_sub_i32(cg.time, cg.predictedPlayerState.deltaTime);
        state.viewKickPitch = cg.v_dmg_pitch;
        state.viewKickRoll = cg.v_dmg_roll;
        state.speed = cg.xyspeed;
        BG_CalculateViewAngles(&state, offset);
    }
    angles[0] += offset[0];
    angles[1] += offset[1];
    angles[2] += offset[2];

    /* 0x3003fbf3..0x3003fc44: the in-vehicle bit substitutes a fixed 28-unit
     * view height. Any vehicle-bob flag then suppresses the remaining ordinary
     * first-person effects. */
    if (cg.predictedPlayerState.entityStateFlags & EF_IN_VEHICLE) {
        origin[2] += 28.0f;
    } else {
        origin[2] += cg.predictedPlayerState.viewHeightCurrent;
    }

    if (cg.predictedPlayerState.entityStateFlags & EF_RESTRICTED_MASK) {
        return;
    }

    /* 0x3003fc4a..0x3003fd44: while aiming a spread-class weapon, move a point
     * 19 units forward at full ADS and trace an 8-unit box from the eye to it.
     * The wrapper's +0x2e result byte gates whether its returned end position is
     * accepted. */
    if (bg_weaponInfos[cg.snap->ps.currentWeapon]->weaponClass == WEAPCLASS_LMG && cg.predictedPlayerState.adsFraction != 0.0f) {
        vec3_t proneAngles;
        vec3_t forward;
        vec3_t end;
        trace_t trace;
        float distance;

        proneAngles[0] = 0.0f;
        proneAngles[1] = cg.predictedPlayerState.proneDirection;
        proneAngles[2] = 0.0f;
        AngleVectors(proneAngles, forward, NULL, NULL);
        distance = cg.predictedPlayerState.adsFraction * 19.0f;
        /* 0x3003fcc9..0x3003fcfb keeps each multiply/add wide until the
         * endpoint component's binary32 store. */
        end[0] = (float)((WIDE_FLOAT)origin[0] + (WIDE_FLOAT)distance * forward[0]);
        end[1] = (float)((WIDE_FLOAT)origin[1] + (WIDE_FLOAT)distance * forward[1]);
        end[2] = (float)((WIDE_FLOAT)origin[2] + (WIDE_FLOAT)distance * forward[2]);
        CG_Trace(CG_FIRST_PERSON_TRACE_HANDLE, end, cg_firstPersonTraceMaxs, &trace, origin, cg_firstPersonTraceMins, cg.snap->ps.psClientNum);
        if (!trace.allsolid) {
            memcpy(origin, trace.endpos, sizeof(cg.refdef.vieworg));
        }
    }

    /* 0x3003fd4a..0x3003fec8: add vertical bob directly, then aim the horizontal
     * bob along the exact Euler-derived direction emitted by the three FSINCOS
     * pairs. */
    {
        float bob;
        float yaw;
        float pitch;
        float roll;
        float sinYaw;
        float cosYaw;
        float sinPitch;
        float cosPitch;
        float sinRoll;
        float cosRoll;
        float sinRollSinPitch;
        vec3_t right;

        /* 0x3003fd69: the raw ST0 return is rounded to a float slot BEFORE the
         * vieworg[2] add (FSTP [ESP+0x18]; FADD; FSTP). */
        delta = (float)BG_GetVerticalBobFactor(&cg.predictedPlayerState, cg.bobCyclePhase, cg.xyspeed, cg_bobMax_vmCvar.value);
        origin[2] += delta;
        bob = BG_GetHorizontalBobFactor(&cg.predictedPlayerState, cg.bobCyclePhase, cg.xyspeed, cg_bobMax_vmCvar.value);
        yaw = angles[1] * CG_DEG2RAD;
        pitch = angles[0] * CG_DEG2RAD;
        roll = angles[2] * CG_DEG2RAD;

        coduo_x87_sincosf(yaw, &sinYaw, &cosYaw);
        coduo_x87_sincosf(pitch, &sinPitch, &cosPitch);
        coduo_x87_sincosf(roll, &sinRoll, &cosRoll);
        sinRollSinPitch = sinRoll * sinPitch;

        /* 0x3003fe4e..0x3003fe7c stores the two differences only after
         * both products; sinRollSinPitch was already rounded above. */
        right[0] = (float)((WIDE_FLOAT)cosRoll * sinYaw - (WIDE_FLOAT)sinRollSinPitch * cosYaw);
        right[1] = (float)(-(WIDE_FLOAT)cosRoll * cosYaw - (WIDE_FLOAT)sinRollSinPitch * sinYaw);
        right[2] = -sinRoll * cosPitch;

        /* 0x3003fe92..0x3003fec8 rounds after each complete origin update. */
        origin[0] = (float)((WIDE_FLOAT)origin[0] + (WIDE_FLOAT)bob * right[0]);
        origin[1] = (float)((WIDE_FLOAT)origin[1] + (WIDE_FLOAT)bob * right[1]);
        origin[2] = (float)((WIDE_FLOAT)origin[2] + (WIDE_FLOAT)bob * right[2]);
    }

    /* 0x3003fe37..0x3003ff53: the local impact kick rises for 150 ms and falls
     * for 300 ms. A backwards cg.time re-baselines the stored stamp to now-450,
     * while the current evaluation deliberately keeps the original negative
     * elapsed value. */
    {
        int32_t elapsed = coduo_wrap_sub_i32(cg.time, cg.landTime);

        delta = (float)elapsed;
        if (delta < 0.0f) {
            cg.landTime = coduo_wrap_sub_i32(cg.time, CG_IMPACT_KICK_TOTAL_MS);
        }
        if (delta < (float)CG_IMPACT_KICK_RISE_MS) {
            f = delta / (float)CG_IMPACT_KICK_RISE_MS;
            cg.refdef.vieworg[2] = (float)((WIDE_FLOAT)cg.refdef.vieworg[2] + (WIDE_FLOAT)cg.landChange * f);
        } else if (delta < (float)CG_IMPACT_KICK_TOTAL_MS) {
            /* 0x3003ff25/0x3003ff2b: (delta - 150.0f) is rounded to a float
             * slot and reloaded at 0x3003ff2f before the divide (Class 1). */
            delta = delta - (float)CG_IMPACT_KICK_RISE_MS;
            /* 0x3003ff2f..0x3003ff53 retains divide/subtract precision until
             * the f store, then multiply/add precision until the Z store. */
            f = (float)(1.0L - (WIDE_FLOAT)delta / CG_IMPACT_KICK_FALL_MS);
            cg.refdef.vieworg[2] = (float)((WIDE_FLOAT)cg.refdef.vieworg[2] + (WIDE_FLOAT)cg.landChange * f);
        }
    }

    CG_StepOffset();

    AddLeanToPosition(origin, angles[1], cg.predictedPlayerState.leanFraction, 16.0f, 20.0f);

    /* 0x3003ff7f..0x3003ffad: never allow the final eye Z below origin.z+8. */
    {
        float minimumViewZ = cg.predictedPlayerState.psOrigin[2] + 8.0f;
        if (cg.refdef.vieworg[2] < minimumViewZ) {
            cg.refdef.vieworg[2] = minimumViewZ;
        }
    }
}
