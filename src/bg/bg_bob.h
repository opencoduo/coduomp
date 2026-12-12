#ifndef BG_BOB_H
#define BG_BOB_H

#include "qcommon/player_state_types.h"
#include "compat/coduo_x87_eval.h"

/* Windows leaves each result live in ST0. Linux narrows the cycle and vertical
 * factor to binary32; its horizontal factor returns the final product live. */
WIDE_FLOAT BG_GetBobCycle(const playerState_t *ps);
WIDE_FLOAT BG_GetVerticalBobFactor(const playerState_t *ps, float phase,
                                    float amplitude, float maxAmplitude);
WIDE_FLOAT BG_GetHorizontalBobFactor(const playerState_t *ps, float phase,
                                      float amplitude, float maxAmplitude);

#endif
