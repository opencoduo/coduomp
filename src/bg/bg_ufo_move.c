// Sources: uo_cgame_mp_x86.dll 0x300098c0..0x30009bb8,
//          uo_game_mp_x86.dll  0x20009670..0x20009968,
//          game.mp.uo.i386.so  0x000256ed..0x00025b9a

#include "compat/crt/sqrt_compat.h"
#include "bg_pmove.h"

#include "compat/coduo_native_x87.h"
#include "math/q_math.h"


#include <stdint.h>



/*
 * PM_UFOMove — pmType UO_PM_TYPE_UFO's collision-free flight step. The exact
 * spelling comes from the same-module PPC name bank; PmoveSingle dispatches this
 * address for pmType 3, matching the isolated server pmType_t bank.
 *
 * The Windows cgame and game bodies have the same instruction stream apart
 * from relocated globals and callees. Linux retains the same decisions but
 * stores the speed and every friction/wish/integration stage as binary32.
 */
void PM_UFOMove(void)
{
    pmove_t *move = pm;
    playerState_t *ps = move->ps;
    usercmd_t *cmd = &move->command;
    float speed;

    ps->viewHeightTarget = bg_viewheight_standing.integer;
    move->ps->standViewHeight = bg_viewheight_standing.integer;

    /*
     * The Windows compiler combines both button contributions into one byte
     * expression. The uint8_t operations preserve the original modulo-256
     * IMUL/ADD behavior without signed-overflow assumptions.
     */
    {
        const uint8_t wbuttons = cmd->wbuttons;
        const uint8_t buttonDelta =
            (uint8_t)((wbuttons & PM_WBUTTON_LEAN_LEFT) -
                      (wbuttons & PM_WBUTTON_LEAN_RIGHT));
        const uint8_t buttonProduct = (uint8_t)(buttonDelta * 127u);

        cmd->upmove =
            (int8_t)((uint8_t)cmd->upmove + buttonProduct);
    }

    if (cmd->forwardmove == 0 && cmd->rightmove == 0) {
        if (cmd->upmove == 0) {
            speed = 0.0f;
        } else {
            move->ps->velocity[1] = 0.0f;
            move->ps->velocity[0] = 0.0f;
            move->ps->velocity[2] = (float)cmd->upmove;
            speed = 127.0f;
        }
    } else {
        /*
         * _CIsqrt consumes the live X/Y/Z x87 sum and the caller then stores
         * its result as binary32. There is no binary64 argument boundary.
         */
        WIDE_FLOAT speedSquared =
            (WIDE_FLOAT)move->ps->velocity[0] * move->ps->velocity[0];
        speedSquared +=
            (WIDE_FLOAT)move->ps->velocity[1] * move->ps->velocity[1];
        speedSquared +=
            (WIDE_FLOAT)move->ps->velocity[2] * move->ps->velocity[2];
        speed = (float)coduomp_crt_sqrtl(speedSquared);
    }

    if (speed < 1.0f) {
        move->ps->velocity[0] = 0.0f;
        move->ps->velocity[1] = 0.0f;
        move->ps->velocity[2] = 0.0f;
    } else {
        const float control = speed < 100.0f ? 100.0f : speed;
        float drop;
        float newSpeed;
        float frictionScale;

        /*
         * Drop is stored as binary32 before the subtraction; newSpeed and its
         * quotient are also stored before the next stage consumes them.
         */
        drop = (float)(
            (WIDE_FLOAT)pml.frametime * (WIDE_FLOAT)control * 8.25L +
            0.0L);
        newSpeed =
            (float)((WIDE_FLOAT)speed - (WIDE_FLOAT)drop);
        if (newSpeed < 0.0f) {
            newSpeed = 0.0f;
        }
        frictionScale = (float)((WIDE_FLOAT)newSpeed /
                                (WIDE_FLOAT)speed);
        for (int32_t lane = 0; lane < 3; ++lane) {
            move->ps->velocity[lane] = (float)(
                (WIDE_FLOAT)frictionScale *
                (WIDE_FLOAT)move->ps->velocity[lane]);
        }
    }

    {
        const float commandScale = PM_CmdScale(cmd);
        const float forwardMove = (float)cmd->forwardmove;
        const float rightMove = (float)cmd->rightmove;
        const float upMove = (float)cmd->upmove;
        vec3_t forwardBasis;
        vec3_t wishdir;
        float wishSpeed;

        /*
         * The optimized Windows bodies inline CrossProduct({0,0,1},
         * pml.right): each multiply/subtract result is stored as binary32.
         * Retain those operations because signed zero and NaN behavior are
         * observable even though the ordinary finite result is {-right.y,
         * right.x, 0}.
         */
        const float zeroFromRightZ =
            (float)((WIDE_FLOAT)pml.right[2] * 0.0L);
        forwardBasis[0] = (float)(
            (WIDE_FLOAT)zeroFromRightZ -
            (WIDE_FLOAT)pml.right[1]);
        forwardBasis[1] = (float)(
            (WIDE_FLOAT)pml.right[0] -
            (WIDE_FLOAT)zeroFromRightZ);
        forwardBasis[2] = (float)(
            (WIDE_FLOAT)pml.right[1] * 0.0L -
            (WIDE_FLOAT)pml.right[0] * 0.0L);

        for (int32_t lane = 0; lane < 3; ++lane) {
            wishdir[lane] = (float)(
                (WIDE_FLOAT)pml.right[lane] * (WIDE_FLOAT)rightMove +
                (WIDE_FLOAT)forwardBasis[lane] *
                    (WIDE_FLOAT)forwardMove);
        }

        /*
         * The right/forward Z partial is already binary32 before the doubled
         * up-move is added.
         */
        wishdir[2] = (float)(
            ((WIDE_FLOAT)upMove + (WIDE_FLOAT)upMove) +
            (WIDE_FLOAT)wishdir[2]);

        wishSpeed = VectorNormalize(wishdir);
        wishSpeed = (float)((WIDE_FLOAT)wishSpeed *
                            (WIDE_FLOAT)commandScale);
        PM_Accelerate(wishdir, wishSpeed, 9.0f);
    }

    for (int32_t lane = 0; lane < 3; ++lane) {
        move->ps->psOrigin[lane] = (float)(
            (WIDE_FLOAT)pml.frametime *
                (WIDE_FLOAT)move->ps->velocity[lane] +
            (WIDE_FLOAT)move->ps->psOrigin[lane]);
    }
}
