#include "bg_pmove.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_int32_bits.h"
#include "compat/coduo_x87_eval.h"
#include "qcommon/client_info_types.h"


#include <math.h>
#include <stdint.h>


// Source: uo_cgame_mp_x86.dll 0x3000bba0..0x3000c103
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3000bba0_3000c103.mcode
//
// PM_Footsteps — update the current pmove player's horizontal speed, locomotion
// animation, bob cycle, and footstep event. The mechanical Window_Paint label is
// rejected: the body exclusively reads pm/player-state movement
// fields and calls BG_AnimScriptAnimation, BG_UpdateConditionValue,
// PM_ShouldMakeFootsteps, and PM_FootstepEvent. The same-module PPC name bank carries
// PM_Footsteps in this exact movement cluster.
//
// ABI: no arguments; all state is reached through pm. Plain RET.
//
// The Windows game body at 0x2000b960 is instruction-identical to the cgame
// body above apart from relocations. Linux retains the same state transitions
// at RVA 0x000297e4, but its unoptimized build stores the intermediate speed,
// lerp, and bob-rate values as binary32 where Windows keeps several values live
// in x87 registers. The whole-function behavior split below preserves that
// genuine computational realization without mixing platform gates through the
// individual expressions.

enum {
    PM_FOOTSTEPS_ANIM_CATEGORY = 3,
    PM_FOOTSTEPS_ANIM_IDLE = 1,
    PM_FOOTSTEPS_ANIM_IDLE_CROUCH = 2,
    PM_FOOTSTEPS_ANIM_IDLE_PRONE = 3,
    PM_FOOTSTEPS_ANIM_STAND_A = 4,
    PM_FOOTSTEPS_ANIM_STAND_B = 5,
    PM_FOOTSTEPS_ANIM_CROUCH_A = 6,
    PM_FOOTSTEPS_ANIM_CROUCH_B = 7,
    PM_FOOTSTEPS_ANIM_PRONE_A = 8,
    PM_FOOTSTEPS_ANIM_PRONE_B = 9,
    PM_FOOTSTEPS_ANIM_STAND_C = 10,
    PM_FOOTSTEPS_ANIM_STAND_D = 11,
    PM_FOOTSTEPS_ANIM_CROUCH_C = 12,
    PM_FOOTSTEPS_ANIM_CROUCH_D = 13,
    PM_FOOTSTEPS_ANIM_AIRBORNE_UP = 16,
    PM_FOOTSTEPS_ANIM_AIRBORNE_DOWN = 17,
    PM_FOOTSTEPS_CONDITION_DIRECTION = ANIM_COND_STRAFING,
    PM_FOOTSTEPS_AIRBORNE_DELAY = 300,
    PM_FOOTSTEPS_STANCE_FLAG_MASK = 3,
    PM_FOOTSTEPS_ANIM_UNAVAILABLE = -1
};

#define PM_FOOTSTEPS_BOB_MASK ((uint32_t)0x000000ffu)
#define PM_FOOTSTEPS_SPECIAL_DISABLE_MASK ((uint32_t)0x00006000u)

/* Exact source flag names are unresolved. Their roles are proven here: bit 0x10
 * enables the delayed airborne footstep update and bit 0x40 selects the alternate
 * locomotion-command family. */
#define PM_FOOTSTEPS_FLAG_AIRBORNE_UPDATE ((uint32_t)0x00000010u)
#define PM_FOOTSTEPS_FLAG_ALT_COMMAND     ((uint32_t)0x00000040u)

/* The +0x84 mask suppresses ordinary locomotion commands for special/vehicle
 * states. It is the same machine-proven mask used by weapon-position bob code. */
#define PM_FOOTSTEPS_DISABLE_MASK EF_RESTRICTED_MASK
#define PM_FOOTSTEPS_AIRBORNE_SPEED_UNIT 95.25f
#define PM_FOOTSTEPS_AIRBORNE_RUN_BOB_SCALE 0.45f
#define PM_FOOTSTEPS_AIRBORNE_WALK_BOB_SCALE 0.35f
#define PM_FOOTSTEPS_MOVEMENT_THRESHOLD 10.0f
#define PM_FOOTSTEPS_BOB_RESET_THRESHOLD 1.0f
#define PM_FOOTSTEPS_NO_INPUT_SPEED_LIMIT 120.0f
#define PM_FOOTSTEPS_PRONE_WALK_BOB_SCALE 0.24f
#define PM_FOOTSTEPS_PRONE_RUN_BOB_SCALE 0.25f
#define PM_FOOTSTEPS_CROUCH_WALK_BOB_SCALE 0.315f
#define PM_FOOTSTEPS_CROUCH_RUN_BOB_SCALE 0.34f
#define PM_FOOTSTEPS_STAND_ALT_WALK_BOB_SCALE 0.325f
#define PM_FOOTSTEPS_STAND_ALT_RUN_BOB_SCALE 0.36f
#define PM_FOOTSTEPS_STAND_WALK_BOB_SCALE 0.305f
#define PM_FOOTSTEPS_STAND_RUN_BOB_SCALE 0.335f


void PM_Footsteps(void)
{
    pmove_t *move = pm;
    playerState_t *ps = move->ps;
    uint32_t flags;
    effectiveStance_t stance;
    int32_t oldBobCycle;
    int32_t animResult = PM_FOOTSTEPS_ANIM_UNAVAILABLE;
    int32_t animChanged;
    int32_t animCommand;
    int32_t direction;
    float horizontalSpeed;
    WIDE_FLOAT horizontalSpeedX87;
    /* airborneBobRate is kept in st0 across the BG_AnimScriptAnimation call
     * (0x3000bd00) and consumed by the bobCycle FMUL (0x3000bd16) without ever
     * being stored -- WIDE_FLOAT keeps the intermediate from narrowing. */
    WIDE_FLOAT airborneBobRate;
    WIDE_FLOAT movementAmountX87;
    float movementAmount;
    WIDE_FLOAT lerp;   /* PM_GetViewHeightLerp returns raw st(0); the stance
                         * blend below (FSUB/FMUL) runs on the unrounded value */
    WIDE_FLOAT stanceScale;
    /* 0x3000beb4..0x3000bfd8: the quotient and stance-specific multiplier
     * remain live on the x87 stack across both animation calls. */
    WIDE_FLOAT bobRate;

    if (ps->pmType >= PM_TYPE_DEAD) {
        return;
    }

    /* 0x3000bbbc..0x3000bbce: both m32 velocity components are squared and
     * summed in x87 extended precision; only the final FSQRT is stored m32. */
    horizontalSpeedX87 =
        (WIDE_FLOAT)ps->velocity[0] * (WIDE_FLOAT)ps->velocity[0] +
        (WIDE_FLOAT)ps->velocity[1] * (WIDE_FLOAT)ps->velocity[1];
    horizontalSpeed = (float)sqrtl(horizontalSpeedX87);
    move->horizontalSpeed = horizontalSpeed;

    if ((ps->entityStateFlags & PM_FOOTSTEPS_DISABLE_MASK) != 0) {
        if ((ps->entityStateFlags & PM_FOOTSTEPS_SPECIAL_DISABLE_MASK) != 0) {
            if (ps->viewHeightTarget == ps->proneViewHeight) {
                if (BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                      PM_FOOTSTEPS_ANIM_IDLE_PRONE,
                                      qtrue) >= 0) {
                    return;
                }
                move = pm;
                ps = move->ps;
            } else if (ps->viewHeightTarget == ps->crouchViewHeight) {
                if (BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                      PM_FOOTSTEPS_ANIM_IDLE_CROUCH,
                                      qtrue) >= 0) {
                    return;
                }
                move = pm;
                ps = move->ps;
            }
        }
        (void)BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                PM_FOOTSTEPS_ANIM_IDLE, qtrue);
        return;
    }

    if (ps->viewHeightTarget == ps->crouchViewHeight) {
        stance = EFFECTIVE_STANCE_CROUCH;
    } else if (ps->viewHeightTarget == ps->proneViewHeight) {
        stance = EFFECTIVE_STANCE_PRONE;
    } else {
        stance = EFFECTIVE_STANCE_STAND;
    }

    flags = ps->playerStateFlags;
    if (ps->groundEntityNum == ENTITYNUM_NONE &&
        ps->pmType != PM_TYPE_LINKED) {
        if ((flags & PM_FOOTSTEPS_FLAG_AIRBORNE_UPDATE) != 0) {
            if (coduo_int32_from_bits((uint32_t)move->command.commandTime -
                                     (uint32_t)ps->lastJumpCommandTime) <
                PM_FOOTSTEPS_AIRBORNE_DELAY) {
                return;
            }

            /* 0x3000bca4..0x3000bd40: airborne bob uses vertical velocity, chooses
             * an up/down locomotion command, advances bobCycle, and forces the
             * footstep-event phase check. */
            if ((flags & PMF_WALKING) == 0 && ps->leanFraction == 0.0f) {
                airborneBobRate =
                    (WIDE_FLOAT)ps->velocity[2] /
                    ((WIDE_FLOAT)ps->runSpeedScale * PM_FOOTSTEPS_AIRBORNE_SPEED_UNIT) *
                    PM_FOOTSTEPS_AIRBORNE_RUN_BOB_SCALE;
            } else {
                airborneBobRate =
                    (WIDE_FLOAT)ps->velocity[2] /
                    ((WIDE_FLOAT)ps->walkSpeedScale * PM_FOOTSTEPS_AIRBORNE_SPEED_UNIT) *
                    PM_FOOTSTEPS_AIRBORNE_WALK_BOB_SCALE;
            }
            animResult = BG_AnimScriptAnimation(
                ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                !(ps->velocity[2] >= 0.0f) ? PM_FOOTSTEPS_ANIM_AIRBORNE_DOWN
                                           : PM_FOOTSTEPS_ANIM_AIRBORNE_UP,
                qtrue);
            move = pm;
            ps = move->ps;
            oldBobCycle = ps->bobCycle;
            /* pml.msec and oldBobCycle enter via bare FILD/FIADD (0x3000bd05/0x3000bd1f)
             * -- no (float) casts. */
            ps->bobCycle = coduo_fp_to_i32_extended(pml.msec * airborneBobRate +
                                  oldBobCycle) & PM_FOOTSTEPS_BOB_MASK;
            PM_FootstepEvent(oldBobCycle, ps->bobCycle, qtrue);

            move = pm;
            ps = move->ps;
            horizontalSpeed = move->horizontalSpeed;
        }

        /* 0x3000bd4b..0x3000bd59: if the current low two movement flags already
         * encode this stance, the airborne update is complete. Otherwise the
         * function deliberately falls through to the ordinary locomotion path. */
        if ((uint32_t)stance ==
            (ps->playerStateFlags & (uint32_t)PM_FOOTSTEPS_STANCE_FLAG_MASK)) {
            return;
        }
        flags = ps->playerStateFlags;
    }

    ps = move->ps;
    horizontalSpeed = move->horizontalSpeed;
    flags = ps->playerStateFlags;

    /* 0x3000bd61..0x3000bd94 enters the idle path only for ordered speed < 10;
     * unordered input and exactly 10 both continue through locomotion. */
    if (horizontalSpeed < PM_FOOTSTEPS_MOVEMENT_THRESHOLD ||
        ps->pmType == PM_TYPE_LINKED) {
        if (horizontalSpeed < PM_FOOTSTEPS_BOB_RESET_THRESHOLD) {
            ps->bobCycle = 0;
        }

        if (ps->viewHeightTarget == ps->proneViewHeight) {
            animResult = BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                           PM_FOOTSTEPS_ANIM_IDLE_PRONE,
                                           qtrue);
            move = pm;
            ps = move->ps;
        } else if (ps->viewHeightTarget == ps->crouchViewHeight) {
            animResult = BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                           PM_FOOTSTEPS_ANIM_IDLE_CROUCH,
                                           qtrue);
            move = pm;
            ps = move->ps;
        }
        if (animResult < 0) {
            (void)BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                    PM_FOOTSTEPS_ANIM_IDLE, qtrue);
        }
        return;
    }

    /* 0x3000bd9d..0x3000be3d: derive the input-direction movement amount and
     * publish the direction as animation condition 10 when an input axis exists. */
    movementAmountX87 = (WIDE_FLOAT)ps->speed;
    direction = 0;
    if (move->command.forwardmove != 0 && move->command.rightmove != 0) {
        movementAmountX87 *=
            (((WIDE_FLOAT)ps->strafeSpeedScale - 1.0L) * 0.75L + 1.0L + 1.0L) *
            0.5L;
        if (move->command.forwardmove < 0) {
            movementAmountX87 *=
                ((WIDE_FLOAT)ps->backSpeedScale + 1.0L) * 0.5L;
        }
    } else if (move->command.forwardmove != 0) {
        if (move->command.forwardmove < 0) {
            movementAmountX87 *= (WIDE_FLOAT)ps->backSpeedScale;
        }
    } else if (move->command.rightmove != 0) {
        movementAmountX87 *=
            ((WIDE_FLOAT)ps->strafeSpeedScale - 1.0L) * 0.75L + 1.0L;
        direction = (move->command.rightmove > 0) ? 2 : 1;
    }

    if (move->command.forwardmove != 0 || move->command.rightmove != 0) {
        BG_UpdateConditionValue(ps->psClientNum,
                                PM_FOOTSTEPS_CONDITION_DIRECTION,
                                direction, qtrue);
    }

    /* The pmove pointer is retained across BG_UpdateConditionValue, but the
     * machine code reloads its player-state pointer before reading the scales. */
    ps = move->ps;
    if ((flags & PMF_WALKING) != 0) {
        movementAmountX87 *= (WIDE_FLOAT)ps->walkSpeedScale;
    } else if ((flags & PMF_SPRINTING) != 0) {
        movementAmountX87 *= (WIDE_FLOAT)ps->sprintSpeedScale;
    } else {
        movementAmountX87 *= (WIDE_FLOAT)ps->runSpeedScale;
    }
    /* 0x3000be67 is the sole m32 spill of the movement-amount chain. */
    movementAmount = (float)movementAmountX87;
    /* The two directed viewheight lerps use opposite endpoint order. A zero
     * result from both falls back to the current stance's fixed scale. */
    lerp = PM_GetViewHeightLerp(ps->crouchViewHeight, ps->proneViewHeight);
    if (lerp != 0.0f) {
        stanceScale = (1.0L - lerp) * (WIDE_FLOAT)ps->crouchSpeedScale +
                      lerp * (WIDE_FLOAT)ps->proneSpeedScale;
    } else {
        lerp = PM_GetViewHeightLerp(ps->proneViewHeight, ps->crouchViewHeight);
        if (lerp != 0.0f) {
            stanceScale = (1.0L - lerp) * (WIDE_FLOAT)ps->proneSpeedScale +
                          lerp * (WIDE_FLOAT)ps->crouchSpeedScale;
        } else if (stance == EFFECTIVE_STANCE_PRONE) {
            stanceScale = (WIDE_FLOAT)ps->proneSpeedScale;
        } else if (stance == EFFECTIVE_STANCE_CROUCH) {
            stanceScale = (WIDE_FLOAT)ps->crouchSpeedScale;
        } else {
            stanceScale = 1.0L;
        }
    }

    bobRate = (WIDE_FLOAT)horizontalSpeed /
              ((WIDE_FLOAT)movementAmount * stanceScale);
    if (stance == EFFECTIVE_STANCE_PRONE) {
        if ((flags & PMF_WALKING) != 0) {
            bobRate *= PM_FOOTSTEPS_PRONE_WALK_BOB_SCALE;
        } else {
            bobRate *= PM_FOOTSTEPS_PRONE_RUN_BOB_SCALE;
        }
        animCommand = (flags & PM_FOOTSTEPS_FLAG_ALT_COMMAND)
                          ? PM_FOOTSTEPS_ANIM_PRONE_B
                          : PM_FOOTSTEPS_ANIM_PRONE_A;
    } else if (stance == EFFECTIVE_STANCE_CROUCH) {
        if ((flags & PMF_WALKING) != 0) {
            bobRate *= PM_FOOTSTEPS_CROUCH_WALK_BOB_SCALE;
        } else {
            bobRate *= PM_FOOTSTEPS_CROUCH_RUN_BOB_SCALE;
        }
        if ((flags & PM_FOOTSTEPS_FLAG_ALT_COMMAND) != 0) {
            animCommand = (flags & PMF_WALKING)
                              ? PM_FOOTSTEPS_ANIM_CROUCH_B
                              : PM_FOOTSTEPS_ANIM_CROUCH_D;
        } else {
            animCommand = (flags & PMF_WALKING)
                              ? PM_FOOTSTEPS_ANIM_CROUCH_A
                              : PM_FOOTSTEPS_ANIM_CROUCH_C;
        }
    } else {
        if ((flags & PM_FOOTSTEPS_FLAG_ALT_COMMAND) != 0) {
            if ((flags & PMF_WALKING) != 0) {
                bobRate *= PM_FOOTSTEPS_STAND_ALT_WALK_BOB_SCALE;
                animCommand = PM_FOOTSTEPS_ANIM_STAND_B;
            } else {
                bobRate *= PM_FOOTSTEPS_STAND_ALT_RUN_BOB_SCALE;
                animCommand = PM_FOOTSTEPS_ANIM_STAND_D;
            }
        } else if ((flags & PMF_WALKING) != 0) {
            bobRate *= PM_FOOTSTEPS_STAND_WALK_BOB_SCALE;
            animCommand = PM_FOOTSTEPS_ANIM_STAND_A;
        } else {
            bobRate *= PM_FOOTSTEPS_STAND_RUN_BOB_SCALE;
            animCommand = PM_FOOTSTEPS_ANIM_STAND_C;
        }
    }

    animResult = BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                   animCommand, qtrue);
    animChanged = PM_ShouldMakeFootsteps();

    move = pm;
    ps = move->ps;
    oldBobCycle = ps->bobCycle;
    /* pml.msec and oldBobCycle enter via bare FILD/FIADD (0x3000bfd8/0x3000bff1)
     * -- no (float) casts. (bobRate itself is a register-carried cluster; see the
     * file note.) */
    ps->bobCycle = coduo_fp_to_i32_extended(pml.msec * bobRate +
                          oldBobCycle) & PM_FOOTSTEPS_BOB_MASK;

    if (move->command.forwardmove == 0 && move->command.rightmove == 0) {
        if (horizontalSpeed > PM_FOOTSTEPS_NO_INPUT_SPEED_LIMIT) {
            return;
        }
        if (ps->viewHeightTarget == ps->proneViewHeight) {
            animResult = BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                           PM_FOOTSTEPS_ANIM_IDLE_PRONE,
                                           qtrue);
            move = pm;
            ps = move->ps;
        } else if (ps->viewHeightTarget == ps->crouchViewHeight) {
            animResult = BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                           PM_FOOTSTEPS_ANIM_IDLE_CROUCH,
                                           qtrue);
            move = pm;
            ps = move->ps;
        }
        if (animResult < 0) {
            (void)BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                    PM_FOOTSTEPS_ANIM_IDLE, qtrue);
        }
        return;
    }
    if (animResult < 0) {
        (void)BG_AnimScriptAnimation(ps, PM_FOOTSTEPS_ANIM_CATEGORY,
                                PM_FOOTSTEPS_ANIM_IDLE, qtrue);
        move = pm;
        ps = move->ps;
    }

    PM_FootstepEvent(oldBobCycle, ps->bobCycle, animChanged);
}
