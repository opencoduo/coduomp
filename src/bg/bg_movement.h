#ifndef BG_MOVEMENT_H
#define BG_MOVEMENT_H

#include "compat/coduo_x87_eval.h"
#include "qcommon/player_state_types.h"

#include <stdint.h>

WIDE_FLOAT BG_GetSpeed(const playerState_t *ps, int32_t time);

#endif
