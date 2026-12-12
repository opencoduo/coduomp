#include "bg_pmove.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_int32_bits.h"
#include "math/q_math.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#define PM_LADDER_VIEW_PITCH_OFFSET 0.25f
#define PM_LADDER_VIEW_PITCH_SCALE 2.5f
#define PM_LADDER_STRAFE_SCALE 0.2f
#define PM_LADDER_MIN_LATERAL_STEP 1.0f
#define PM_LADDER_AIR_ATTACH_UPWARD (-500.0f)
#define PM_LADDER_AIR_ATTACH_OTHER (-250.0f)
#define PM_LADDER_YAW_OFFSET 180.0f

enum {
    PM_LADDER_MOVEMENT_DIR_LIMIT = 75
};

const float pm_ladderPushOff = 128.0f;
const int32_t pm_ladderJumpTime = 300;
const float pm_ladderScale = 0.5f;
const float pm_ladderfriction = 16.0f;

/*
 * Complete ladder-contact and ladder-movement subsystem. The Windows module
 * pairs are instruction-identical apart from relocations:
 *
 *   uo_cgame_mp_x86.dll  PM_CheckLadderMove 0x3000d920..0x3000dc62
 *   uo_game_mp_x86.dll   PM_CheckLadderMove 0x2000d6d0..0x2000da12
 *   uo_cgame_mp_x86.dll  PM_LadderMove      0x3000dc70..0x3000e04f
 *   uo_game_mp_x86.dll   PM_LadderMove      0x2000da20..0x2000ddff
 *
 * Linux game retains the same state machines at RVAs 0x0002c9a6 and
 * 0x0002cebc. Its unoptimized PM_CheckLadderMove calls helpers that Windows
 * inlines. PM_LadderMove has proved compiler spill/association differences at
 * the forward, strafe, and gravity expressions; only those expressions select
 * a behavior realization below.
 */

void PM_CheckLadderMove(void)
{
    pmove_t *move = pm;
    playerState_t *ps = move->ps;

    if (ps->pmTime != 0 &&
        (ps->playerStateFlags & PMF_LADDER_TIMER_BLOCK_MASK) != 0) {
        return;
    }

    const float traceDistance = pml.walking != 0 ? 8.0f : 30.0f;
    const qboolean wasOnLadder =
        (ps->playerStateFlags & PMF_LADDER) != 0 ? qtrue : qfalse;
    const qboolean ladderWithoutGround =
        wasOnLadder != qfalse && ps->groundEntityNum == ENTITYNUM_NONE
            ? qtrue : qfalse;
    vec3_t probeDirection;

    if (ladderWithoutGround != qfalse) {
        for (int32_t lane = 0; lane < 3; ++lane) {
            uint32_t bits;

            memcpy(&bits, &ps->ladderNormal[lane], sizeof(bits));
            bits ^= UINT32_C(0x80000000);
            memcpy(&probeDirection[lane], &bits, sizeof(bits));
        }
    } else {
        probeDirection[0] = pml.forward[0];
        probeDirection[1] = pml.forward[1];
        probeDirection[2] = 0.0f;
        (void)VectorNormalize(probeDirection);
    }

    move = pm;
    ps = move->ps;
    ps->playerStateFlags &= ~(uint32_t)PMF_LADDER;

    if (ps->pmType >= PM_TYPE_DEAD) {
        ps->groundEntityNum = ENTITYNUM_NONE;
        pml.groundPlane = 0;
        pml.groundLiftFlag = 0;
        pml.walking = 0;
        return;
    }

    if (PM_GetEffectiveStance(ps) == EFFECTIVE_STANCE_PRONE) {
        return;
    }

    const int32_t sinceLastJump = coduo_int32_from_bits(
        (uint32_t)move->command.commandTime -
        (uint32_t)ps->lastJumpCommandTime);
    if (sinceLastJump < pm_ladderJumpTime) {
        return;
    }

    vec3_t probeMins;
    vec3_t probeMaxs;
    probeMins[0] = move->mins[0] + 6.0f;
    probeMins[1] = move->mins[1] + 6.0f;
    probeMins[2] = 8.0f;
    probeMaxs[0] = move->maxs[0] - 6.0f;
    probeMaxs[1] = move->maxs[1] - 6.0f;
    probeMaxs[2] = move->maxs[2];
    if (probeMaxs[2] < 8.0f) {
        probeMaxs[2] = 8.0f;
    }

    vec3_t end;
    for (int32_t lane = 0; lane < 3; ++lane) {
        end[lane] = (float)(
            (WIDE_FLOAT)probeDirection[lane] *
                (WIDE_FLOAT)traceDistance +
            (WIDE_FLOAT)move->ps->psOrigin[lane]);
    }

    trace_t trace;
    ps = move->ps;
    PM_trace(&trace, ps->psOrigin, probeMins, probeMaxs, end,
             ps->psClientNum, move->traceMask);

    move = pm;
    if (trace.fraction < 1.0f &&
        (trace.surfaceFlags & SURF_LADDER) != 0 &&
        (pml.walking == 0 || move->command.forwardmove > 0)) {
        move->ps->ladderNormal[0] = trace.normal[0];
        move->ps->ladderNormal[1] = trace.normal[1];
        move->ps->ladderNormal[2] = trace.normal[2];

        if (wasOnLadder != qfalse) {
            move->ps->playerStateFlags |= PMF_LADDER;
            return;
        }

        ps = move->ps;
        for (int32_t lane = 0; lane < 3; ++lane) {
            uint32_t bits;

            memcpy(&bits, &ps->ladderNormal[lane], sizeof(bits));
            bits ^= UINT32_C(0x80000000);
            memcpy(&probeDirection[lane], &bits, sizeof(bits));
        }

        for (int32_t lane = 0; lane < 3; ++lane) {
            end[lane] = (float)(
                (WIDE_FLOAT)probeDirection[lane] *
                    (WIDE_FLOAT)traceDistance +
                (WIDE_FLOAT)ps->psOrigin[lane]);
        }

        PM_trace(&trace, ps->psOrigin, probeMins, probeMaxs, end,
                 ps->psClientNum, move->traceMask);
        if (trace.fraction < 1.0f &&
            (trace.surfaceFlags & SURF_LADDER) != 0) {
            pm->ps->playerStateFlags |= PMF_LADDER;
            return;
        }
    }

    if (ladderWithoutGround != qfalse) {
        (void)BG_AnimScriptEvent(pm->ps, ANIM_EVENT_JUMP, qfalse, qtrue);
    }
}

void PM_LadderMove(void)
{
    if (PM_CheckJump() != qfalse) {
        PM_AirMove();
        pm->ps->lastJumpCommandTime = pm->command.commandTime;
        return;
    }

    float climbScale;
    climbScale = (float)(
        ((WIDE_FLOAT)pml.forward[2] +
         (WIDE_FLOAT)PM_LADDER_VIEW_PITCH_OFFSET) *
        (WIDE_FLOAT)PM_LADDER_VIEW_PITCH_SCALE);
    if (climbScale > 1.0f) {
        climbScale = 1.0f;
    } else if (climbScale < -1.0f) {
        climbScale = -1.0f;
    }

    pml.forward[2] = 0.0f;
    (void)VectorNormalize(pml.forward);
    pml.right[2] = 0.0f;

    vec3_t horizontalRight;
    (void)VectorNormalize2(pml.right, horizontalRight);
    ProjectPointOnPlane(pml.right, horizontalRight, pm->ps->ladderNormal);

    const float commandScale = PM_CmdScale(&pm->command);
    vec3_t wishVelocity = {0.0f, 0.0f, 0.0f};

    if (pm->command.forwardmove != 0) {
        const float forwardMove = (float)pm->command.forwardmove;
        wishVelocity[2] = (float)(
            (WIDE_FLOAT)forwardMove * (WIDE_FLOAT)commandScale *
            (WIDE_FLOAT)climbScale * (WIDE_FLOAT)pm_ladderScale);
    }

    if (pm->command.rightmove != 0) {
        const float rightMove = (float)pm->command.rightmove;
        const float sideSpeed = (float)(
            (WIDE_FLOAT)rightMove * (WIDE_FLOAT)commandScale *
            (WIDE_FLOAT)PM_LADDER_STRAFE_SCALE);
        for (int32_t lane = 0; lane < 3; ++lane) {
            wishVelocity[lane] = (float)(
                (WIDE_FLOAT)sideSpeed * (WIDE_FLOAT)pml.right[lane] +
                (WIDE_FLOAT)wishVelocity[lane]);
        }
    }

    vec3_t wishDirection;
    const float wishSpeed = VectorNormalize2(wishVelocity, wishDirection);
    PM_Accelerate(wishDirection, wishSpeed, 9.0f);

    if (pm->command.forwardmove == 0) {
        playerState_t *ps = pm->ps;
        const WIDE_FLOAT gravityStep =
            (WIDE_FLOAT)(float)ps->gravity * (WIDE_FLOAT)pml.frametime;
        if (ps->velocity[2] > 0.0f) {
            ps->velocity[2] = (float)(
                (WIDE_FLOAT)ps->velocity[2] - gravityStep);
            if (ps->velocity[2] < 0.0f) {
                ps->velocity[2] = 0.0f;
            }
        } else {
            ps->velocity[2] = (float)(
                (WIDE_FLOAT)ps->velocity[2] + gravityStep);
            if (ps->velocity[2] > 0.0f) {
                ps->velocity[2] = 0.0f;
            }
        }
    }

    if (pm->command.rightmove == 0) {
        vec2_t ladderRight = {pml.right[0], pml.right[1]};
        (void)VectorNormalize2D(ladderRight);
        float sideSpeed = (float)(
            (WIDE_FLOAT)ladderRight[0] *
                (WIDE_FLOAT)pm->ps->velocity[0] +
            (WIDE_FLOAT)ladderRight[1] *
                (WIDE_FLOAT)pm->ps->velocity[1]);

        if (sideSpeed != 0.0f || isnan(sideSpeed)) {
            for (int32_t lane = 0; lane < 2; ++lane) {
                pm->ps->velocity[lane] = (float)(
                    (WIDE_FLOAT)pm->ps->velocity[lane] -
                    (WIDE_FLOAT)sideSpeed *
                        (WIDE_FLOAT)ladderRight[lane]);
            }

            float sideDrop = (float)(
                (WIDE_FLOAT)sideSpeed * (WIDE_FLOAT)pml.frametime *
                (WIDE_FLOAT)pm_ladderfriction);
            if (fabsf(sideDrop) < fabsf(sideSpeed)) {
                if (fabsf(sideDrop) < PM_LADDER_MIN_LATERAL_STEP) {
                    sideDrop = (float)PM_FloatSign(sideDrop);
                }
                sideSpeed = (float)((WIDE_FLOAT)sideSpeed -
                                    (WIDE_FLOAT)sideDrop);
                for (int32_t lane = 0; lane < 2; ++lane) {
                    pm->ps->velocity[lane] = (float)(
                        (WIDE_FLOAT)pm->ps->velocity[lane] +
                        (WIDE_FLOAT)ladderRight[lane] *
                            (WIDE_FLOAT)sideSpeed);
                }
            }
        }
    }

    if (pml.walking == 0) {
        const float normalSpeed = (float)(
            (WIDE_FLOAT)pm->ps->ladderNormal[0] *
                (WIDE_FLOAT)pm->ps->velocity[0] +
            (WIDE_FLOAT)pm->ps->ladderNormal[1] *
                (WIDE_FLOAT)pm->ps->velocity[1]);
        for (int32_t lane = 0; lane < 2; ++lane) {
            pm->ps->velocity[lane] = (float)(
                (WIDE_FLOAT)pm->ps->velocity[lane] -
                (WIDE_FLOAT)normalSpeed *
                    (WIDE_FLOAT)pm->ps->ladderNormal[lane]);
        }

        const float attachForce = wishVelocity[2] > 0.0f
                                      ? PM_LADDER_AIR_ATTACH_UPWARD
                                      : PM_LADDER_AIR_ATTACH_OTHER;
        for (int32_t lane = 0; lane < 2; ++lane) {
            pm->ps->velocity[lane] = (float)(
                (WIDE_FLOAT)pm->ps->velocity[lane] +
                (WIDE_FLOAT)pm->ps->ladderNormal[lane] *
                    (WIDE_FLOAT)attachForce);
        }
    }

    PM_StepSlideMove(qfalse);

    const float ladderYaw = (float)(
        (WIDE_FLOAT)vectoyaw(pm->ps->ladderNormal) +
        (WIDE_FLOAT)PM_LADDER_YAW_OFFSET);
    const float yawDelta = AngleDelta(ladderYaw, pm->ps->viewAngles[1]);
    int32_t movementDir =
        coduo_fp_to_i32_extended((WIDE_FLOAT)yawDelta);
    int32_t magnitude = movementDir;
    if (magnitude < 0) {
        magnitude = coduo_int32_from_bits(0u - (uint32_t)magnitude);
    }
    if (magnitude > PM_LADDER_MOVEMENT_DIR_LIMIT) {
        movementDir = movementDir > 0 ? PM_LADDER_MOVEMENT_DIR_LIMIT
                                      : -PM_LADDER_MOVEMENT_DIR_LIMIT;
    }
    pm->ps->movementDir = (int8_t)movementDir;
}
