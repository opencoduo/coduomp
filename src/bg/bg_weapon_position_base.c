// Source: uo_cgame_mp_x86.dll 0x30014ea0..0x3001518d
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30014ea0_3001518d.mcode
//
// BG_CalculateWeaponPosition_BasePosition_angles — derive the stance/sprint
// weapon-rotation target from horizontal speed, ease state->moveOffset toward it,
// and add the hip-fire portion of that offset to the running weapon angles.
//
// The .mcode header's VEH_InitVehicle assignment is rejected: it came from a
// cross-module size match. This function reads weaponInfo_t's sprint/stand/ducked/
// prone rotation vectors and smoothing rates. The same-module PPC bank contains
// BG_CalculateWeaponPosition_BasePosition_angles, and the isolated server
// weaponInfo_t layout explicitly identifies these fields as that routine's inputs.
//
// Original i386 ABI: state in EDX and angles as one caller-cleaned stack argument.

#include "bg_weapon_position.h"
#include "bg_bob.h"
#include "bg_bob_binding.h"
#include "bg_vehicle.h"
#include "bg_weapon.h"
#include "compat/coduo_int32_bits.h"
#include "math/q_math.h"

void BG_CalculateWeaponPosition_BasePosition_angles(
    pm_weapon_angle_state_t *state, vec3_t angles)
{
    weaponInfo_t **weaponTable = bg_weaponInfos;
    playerState_t *ps = state->ps;
    const weaponInfo_t *weapon = weaponTable[ps->currentWeapon];
    vec3_t *moveOffset = &state->moveOffset;
    const vec3_t *rotation;
    float threshold;
    /* fraction is never spilled by the binary: both the speed fraction
     * (0x30014f17 FDIVP) and the ADS fade (0x3001513e..0x30015140) stay on
     * the x87 stack through their compares and multiplies, so it is long
     * double (a float local would insert roundings the DLL does not have). */
    WIDE_FLOAT fraction;
    float target[3] = { 0.0f, 0.0f, 0.0f };
    int i;

    /* 0x30014ebb..0x30014ef2: select the speed threshold for sprint or stance. */
    if ((ps->playerStateFlags & PMF_SPRINTING) != 0) {
        threshold = weapon->sprintRotMinSpeed;
        rotation = &weapon->sprintRot;
    } else if ((ps->entityStateFlags & EF_PRONE) != 0) {
        threshold = weapon->proneRotMinSpeed;
        rotation = &weapon->proneRot;
    } else if ((ps->entityStateFlags & EF_CROUCHING) != 0) {
        threshold = weapon->duckedRotMinSpeed;
        rotation = &weapon->duckedRot;
    } else {
        threshold = weapon->standRotMinSpeed;
        rotation = &weapon->standRot;
    }

    /* 0x30014ef2..0x30015013: the target is zero unless speed is above the
     * selected minimum and the weapon is not in state 5. Otherwise normalize
     * speed across [threshold, ps->speed], clamp to [0,1], and scale the selected
     * rotation vector. ADS removes this base-position rotation linearly. */
    if (state->speed > threshold &&
        ps->weaponState != WEAPON_STATE_RELOADING) {
        fraction = ((WIDE_FLOAT)state->speed -
                    (WIDE_FLOAT)threshold) /
                   ((WIDE_FLOAT)ps->speed -
                    (WIDE_FLOAT)threshold);
        if (fraction < 0.0f) {
            fraction = 0.0f;
        } else if (fraction > 1.0f) {
            fraction = 1.0f;
        }

        target[0] = (*rotation)[0] * fraction;
        target[1] = (*rotation)[1] * fraction;
        target[2] = (*rotation)[2] * fraction;
    }

    if (ps->adsFraction != 0.0f) {
        /* 0x30015028..0x3001502e: 1-ads stays in ST0 unrounded across the
         * three FMUL/FSTP pairs -- long double, not float. */
        WIDE_FLOAT hipFraction = 1.0f - (WIDE_FLOAT)ps->adsFraction;
        target[0] *= hipFraction;
        target[1] *= hipFraction;
        target[2] *= hipFraction;
    }

    /* 0x30015050..0x30015108: ease each persistent moveOffset component toward
     * its target. Prone viewheight uses the prone rate; every other height uses
     * posRotRate. Each direction enforces a MINIMUM per-frame step of
     * +/-(0.1*frameTime) -- the FCOM at 0x300150af/0x300150db replaces delta
     * with the limit only when delta is SMALLER in magnitude -- and overshoot
     * past the target snaps to the target. */
    for (i = 0; i < 3; ++i) {
        float current = (*moveOffset)[i];
        float rate;
        WIDE_FLOAT delta;
        float limit;

        if (current == target[i]) {
            continue;
        }

        rate = ((WIDE_FLOAT)ps->viewHeightCurrent ==
                (WIDE_FLOAT)ps->proneViewHeight)
             ? weapon->posProneRotRate
             : weapon->posRotRate;
        /* delta stays on the x87 stack unrounded from the FMUL chain at
         * 0x3001507b..0x30015092 through the FADD at 0x300150c0/0x300150ec;
         * only the limit is spilled to a float slot ([ESP+0x10]). */
        delta = ((WIDE_FLOAT)target[i] - current) * rate * state->frameTime;

        /* 0x3001509e/0x300150a0: the direction branch keys on current vs
         * target (unordered joins the negative path, as `<` does here). */
        if (current < target[i]) {
            limit = state->frameTime * 0.1f;      /* 0x3007bf6c, FSTP [ESP+0x10] */
            if (delta < limit) {
                delta = limit;                   /* 0x300150ba: min step up */
            }
            WIDE_FLOAT currentWide =
                (WIDE_FLOAT)current + delta;
            current = (float)currentWide;        /* FADD [ECX]; FST [ECX] */
            if (currentWide > (WIDE_FLOAT)target[i]) {
                current = target[i];             /* 0x300150fb: overshoot snap */
            }
        } else {
            limit = state->frameTime * -0.1f;     /* 0x3007bf68 = -0.1f */
            if (delta > limit) {
                delta = limit;                   /* 0x300150e6: min step down */
            }
            WIDE_FLOAT currentWide =
                (WIDE_FLOAT)current + delta;
            current = (float)currentWide;
            if (currentWide < (WIDE_FLOAT)target[i]) {
                current = target[i];
            }
        }
        (*moveOffset)[i] = current;
    }

    /* 0x3001510e..0x30015183: full contribution at hip, fade to zero over the
     * first half of ADS, and no contribution once adsFraction reaches 0.5. */
    if (ps->adsFraction == 0.0f) {
        angles[0] += (*moveOffset)[0];
        angles[1] += (*moveOffset)[1];
        angles[2] += (*moveOffset)[2];
    } else if (ps->adsFraction < 0.5f) {
        /* 0x3001513e FADD ST0,ST0: the doubling is ads+ads (no 2.0 constant),
         * and the fade stays in ST0 unrounded across the three FMULs. */
        fraction = 1.0f - ((WIDE_FLOAT)ps->adsFraction + ps->adsFraction);
        angles[0] += (*moveOffset)[0] * fraction;
        angles[1] += (*moveOffset)[1] * fraction;
        angles[2] += (*moveOffset)[2] * fraction;
    }
}
