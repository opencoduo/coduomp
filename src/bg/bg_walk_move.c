#include "bg_pmove.h"

#include "compat/coduo_native_x87.h"
#include "math/q_math.h"


#include <math.h>
#include <stdint.h>


#define PM_WALK_WALLJUMP_HEIGHT_DELTA 18.0f
#define PM_WALK_WALLJUMP_NEAR_DAMP 0.65f
#define PM_WALK_WALLJUMP_AIR_DAMP 0.5f
#define PM_WALK_OVERBOUNCE 1.001f
#define PM_WALK_STAND_ACCELERATE 9.0f
#define PM_WALK_CROUCH_ACCELERATE 12.0f
#define PM_WALK_PRONE_ACCELERATE 19.0f
#define PM_WALK_SLICK_ACCELERATE 1.0f
#define PM_WALK_LAND_ACCELERATE_SCALE 0.25f

enum {
    PM_WALK_WALLJUMP_NEAR_TIME = 1800,
    PM_WALK_WALLJUMP_AIR_TIME = 1200
};

/*
 * Complete grounded movement step. The two authoritative Windows bodies are
 * instruction-identical apart from relocated globals and callees:
 *
 *   uo_cgame_mp_x86.dll  0x300091e0..0x30009652
 *   uo_game_mp_x86.dll   0x20008f90..0x20009402
 *
 * Linux game retains the same state machine at RVA 0x00024b7c. Its compiler
 * calls PM_ClipVelocity where Windows inlines it. The only behavior-relevant
 * realization differences are the wish-vector operand order, the spill of the
 * normalized wish length, the binary64 glibc-sqrt boundary, and the final dot
 * product order. Those expressions alone select a platform realization.
 */
void PM_WalkMove(void)
{
    playerState_t *ps = pm->ps;

    if ((ps->playerStateFlags & PMF_WALLJUMP) != 0) {
        if (ps->pmTime > PM_WALK_WALLJUMP_NEAR_TIME) {
            ps->playerStateFlags &= ~(uint32_t)PMF_WALLJUMP;
            ps->jumpOriginZ = 0.0f;
            for (int32_t lane = 0; lane < 3; ++lane) {
                ps->velocity[lane] = (float)(
                    (WIDE_FLOAT)ps->velocity[lane] *
                    (WIDE_FLOAT)PM_WALK_WALLJUMP_NEAR_DAMP);
            }
        } else if (ps->pmTime == 0) {
            const qboolean nearGround =
                (WIDE_FLOAT)ps->psOrigin[2] <
                    (WIDE_FLOAT)ps->jumpOriginZ +
                        (WIDE_FLOAT)PM_WALK_WALLJUMP_HEIGHT_DELTA
                    ? qtrue : qfalse;
            const float damping = nearGround != qfalse
                                      ? PM_WALK_WALLJUMP_NEAR_DAMP
                                      : PM_WALK_WALLJUMP_AIR_DAMP;
            ps->pmTime = nearGround != qfalse
                             ? PM_WALK_WALLJUMP_NEAR_TIME
                             : PM_WALK_WALLJUMP_AIR_TIME;
            for (int32_t lane = 0; lane < 3; ++lane) {
                ps->velocity[lane] = (float)(
                    (WIDE_FLOAT)ps->velocity[lane] *
                    (WIDE_FLOAT)damping);
            }
        }
    }

    if (PM_CheckJump() != qfalse) {
        PM_AirMove();
        pm->ps->lastJumpCommandTime = pm->command.commandTime;
        return;
    }

    PM_Friction();

    const float forwardMove = (float)pm->command.forwardmove;
    const float rightMove = (float)pm->command.rightmove;
    usercmd_t command = pm->command;
    const float commandScale = PM_CmdScale_Walk(&command);

    /* MSVC inlines these two calls and folds Y/X/Z, whereas the retained
     * standalone Windows PM_ClipVelocity body folds Y/Z/X. Preserve the
     * caller's actual instruction graph rather than substituting the callee's
     * near-equivalent graph. It also reuses one normal.z*0 result across both
     * projections. */
    vec3_t *const bases[2] = {&pml.forward, &pml.right};
    const WIDE_FLOAT zeroNormalProduct =
        (WIDE_FLOAT)pml.groundTrace.normal[2] * 0.0L;
    for (int32_t basisIndex = 0; basisIndex < 2; ++basisIndex) {
        float *const basis = *bases[basisIndex];
        WIDE_FLOAT backoff =
            ((WIDE_FLOAT)pml.groundTrace.normal[1] *
                 (WIDE_FLOAT)basis[1] +
             (WIDE_FLOAT)pml.groundTrace.normal[0] *
                 (WIDE_FLOAT)basis[0]) +
            zeroNormalProduct;
        const float overbounce = backoff < 0.0L
                                     ? PM_WALK_OVERBOUNCE : 0.99900097f;
        backoff *= (WIDE_FLOAT)overbounce;
        basis[0] = (float)(
            (WIDE_FLOAT)basis[0] -
            (WIDE_FLOAT)pml.groundTrace.normal[0] * backoff);
        basis[1] = (float)(
            (WIDE_FLOAT)basis[1] -
            (WIDE_FLOAT)pml.groundTrace.normal[1] * backoff);
        basis[2] = (float)(
            -((WIDE_FLOAT)pml.groundTrace.normal[2] * backoff));
    }
    (void)VectorNormalize(pml.forward);
    (void)VectorNormalize(pml.right);

    vec3_t wishVelocity;
    for (int32_t lane = 0; lane < 3; ++lane) {
        wishVelocity[lane] = (float)(
            (WIDE_FLOAT)pml.right[lane] * (WIDE_FLOAT)rightMove +
            (WIDE_FLOAT)pml.forward[lane] * (WIDE_FLOAT)forwardMove);
    }

    vec3_t wishDirection = {
        wishVelocity[0], wishVelocity[1], wishVelocity[2]
    };

    const float wishSpeed = (float)(
        VectorNormalize(wishDirection) * (WIDE_FLOAT)commandScale);

    float acceleration;
    if ((pml.groundTrace.surfaceFlags & SURF_SLICK) != 0 ||
        (pm->ps->playerStateFlags & PMF_NO_GROUNDFRICTION) != 0) {
        acceleration = PM_WALK_SLICK_ACCELERATE;
    } else {
        switch (PM_GetEffectiveStance(pm->ps)) {
        case EFFECTIVE_STANCE_PRONE:
            acceleration = PM_WALK_PRONE_ACCELERATE;
            break;
        case EFFECTIVE_STANCE_CROUCH:
            acceleration = PM_WALK_CROUCH_ACCELERATE;
            break;
        default:
            acceleration = PM_WALK_STAND_ACCELERATE;
            break;
        }
    }

    if ((pm->ps->playerStateFlags & PMF_LAND_STUN) != 0) {
        acceleration = (float)(
            (WIDE_FLOAT)acceleration *
            (WIDE_FLOAT)PM_WALK_LAND_ACCELERATE_SCALE);
    }

    PM_Accelerate(wishDirection, wishSpeed, acceleration);

    ps = pm->ps;
    if ((pml.groundTrace.surfaceFlags & SURF_SLICK) != 0 ||
        (ps->playerStateFlags & PMF_NO_GROUNDFRICTION) != 0) {
        ps->velocity[2] = (float)(
            (WIDE_FLOAT)ps->velocity[2] -
            (WIDE_FLOAT)ps->gravity * (WIDE_FLOAT)pml.frametime);
    }

    vec3_t originalVelocity = {
        ps->velocity[0], ps->velocity[1], ps->velocity[2]
    };
    float speed;
    speed = (float)coduo_x87_sqrtl(
        ((WIDE_FLOAT)ps->velocity[0] * (WIDE_FLOAT)ps->velocity[0] +
         (WIDE_FLOAT)ps->velocity[1] * (WIDE_FLOAT)ps->velocity[1]) +
        (WIDE_FLOAT)ps->velocity[2] * (WIDE_FLOAT)ps->velocity[2]);

    /* This call is also inlined by MSVC and folds Z/Y/X. */
    WIDE_FLOAT velocityBackoff =
        ((WIDE_FLOAT)pml.groundTrace.normal[2] *
             (WIDE_FLOAT)ps->velocity[2] +
         (WIDE_FLOAT)pml.groundTrace.normal[1] *
             (WIDE_FLOAT)ps->velocity[1]) +
        (WIDE_FLOAT)pml.groundTrace.normal[0] *
            (WIDE_FLOAT)ps->velocity[0];
    const float velocityOverbounce = velocityBackoff < 0.0L
                                         ? PM_WALK_OVERBOUNCE : 0.99900097f;
    velocityBackoff *= (WIDE_FLOAT)velocityOverbounce;
    ps->velocity[0] = (float)(
        (WIDE_FLOAT)ps->velocity[0] -
        (WIDE_FLOAT)pml.groundTrace.normal[0] * velocityBackoff);
    ps->velocity[1] = (float)(
        (WIDE_FLOAT)ps->velocity[1] -
        (WIDE_FLOAT)pml.groundTrace.normal[1] * velocityBackoff);
    ps->velocity[2] = (float)(
        (WIDE_FLOAT)ps->velocity[2] -
        (WIDE_FLOAT)pml.groundTrace.normal[2] * velocityBackoff);

    const WIDE_FLOAT projection =
        ((WIDE_FLOAT)originalVelocity[2] * (WIDE_FLOAT)ps->velocity[2] +
         (WIDE_FLOAT)originalVelocity[1] * (WIDE_FLOAT)ps->velocity[1]) +
        (WIDE_FLOAT)originalVelocity[0] * (WIDE_FLOAT)ps->velocity[0];
    const qboolean preserveSpeed = projection > 0.0L ? qtrue : qfalse;

    if (preserveSpeed != qfalse) {
        (void)VectorNormalize(ps->velocity);
        for (int32_t lane = 0; lane < 3; ++lane) {
            ps->velocity[lane] = (float)(
                (WIDE_FLOAT)speed * (WIDE_FLOAT)ps->velocity[lane]);
        }
    }

    if (ps->velocity[0] != 0.0f || ps->velocity[1] != 0.0f) {
        PM_StepSlideMove(0);
    }
    PM_SetMovementDir();
}
