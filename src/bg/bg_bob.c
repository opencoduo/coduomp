#include "bg_bob.h"

#include "bg_bob_binding.h"
#include "compat/coduo_native_x87.h"


#include <stdint.h>


/*
 * Complete BG bob-wave subsystem.  The Windows cgame/game bodies are
 * instruction-identical after relocating constants and cvar globals:
 *
 *   uo_cgame_mp_x86.dll  0x30014db0, 0x30014dd0, 0x30014e50
 *   uo_game_mp_x86.dll   0x20014cf0, 0x20014d10, 0x20014d90
 *
 * Linux game retains the same state tests and waveforms at RVAs 0x00037b2d,
 * 0x00037b7c, and 0x00037c5f.  Its original source/compiler boundary stores
 * the cycle/vertical results and intermediate sine terms as binary32. Its
 * horizontal product remains live in x87; Windows returns live PC=53 values.
 * The maintained body follows Windows and retains native wide intermediates.
 */


WIDE_FLOAT BG_GetBobCycle(const playerState_t *ps)
{
    return (WIDE_FLOAT)(uint8_t)ps->bobCycle * 0.0246399436f +
           6.2831854820f;
}

WIDE_FLOAT BG_GetVerticalBobFactor(const playerState_t *ps, float phase,
                                    float amplitude, float maxAmplitude)
{
    float stanceScale;
    float clampedAmplitude;

    if (ps->viewHeightTarget == ps->proneViewHeight) {
        stanceScale = BG_BOB_AMPLITUDE_PRONE;
    } else if (ps->viewHeightTarget == ps->crouchViewHeight) {
        stanceScale = BG_BOB_AMPLITUDE_DUCKED;
    } else {
        stanceScale = BG_BOB_AMPLITUDE_STANDING;
    }

    const WIDE_FLOAT amplitudeWide =
        (WIDE_FLOAT)stanceScale * (WIDE_FLOAT)amplitude;
    clampedAmplitude = (float)amplitudeWide;
    if (amplitudeWide > (WIDE_FLOAT)maxAmplitude) {
        clampedAmplitude = maxAmplitude;
    }

    const WIDE_FLOAT harmonic =
        coduo_x87_sinl((WIDE_FLOAT)phase * 4.0f + 1.5707964f) * 0.2f;
    const WIDE_FLOAT fundamental =
        coduo_x87_sinl((WIDE_FLOAT)phase + (WIDE_FLOAT)phase);
    return (harmonic + fundamental) * clampedAmplitude * 0.75f;
}

WIDE_FLOAT BG_GetHorizontalBobFactor(const playerState_t *ps, float phase,
                                      float amplitude, float maxAmplitude)
{
    float stanceScale;

    if (ps->viewHeightTarget == ps->proneViewHeight) {
        stanceScale = BG_BOB_AMPLITUDE_PRONE;
    } else if (ps->viewHeightTarget == ps->crouchViewHeight) {
        stanceScale = BG_BOB_AMPLITUDE_DUCKED;
    } else {
        stanceScale = BG_BOB_AMPLITUDE_STANDING;
    }

    WIDE_FLOAT clampedAmplitude =
        (WIDE_FLOAT)stanceScale * (WIDE_FLOAT)amplitude;
    if (clampedAmplitude > (WIDE_FLOAT)maxAmplitude) {
        clampedAmplitude = maxAmplitude;
    }
    return coduo_x87_sinl((WIDE_FLOAT)phase) * clampedAmplitude;
}


#undef BG_BOB_AMPLITUDE_STANDING
#undef BG_BOB_AMPLITUDE_DUCKED
#undef BG_BOB_AMPLITUDE_PRONE
