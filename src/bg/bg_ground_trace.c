#include "bg_pmove.h"

#include <stdint.h>

void Com_Printf(const char *format, ...);

/*
 * Sources:
 *   uo_cgame_mp_x86.dll 0x3000a470..0x3000a79c
 *   uo_game_mp_x86.dll  0x2000a230..0x2000a55b
 *   game.mp.uo.i386.so  0x00026823..0x00026cf0
 *
 * This is the complete ground-contact driver: initial trace, all-solid
 * recovery, retry, missed-ground handling, kickoff, steep-plane handling,
 * landing, and touch registration.  The two Windows bodies have the same
 * operation graph.  Linux retains the same decisions.  The only computational
 * distinction is the live x87 dot-product order documented at the comparison.
 */


void PM_GroundTrace(void)
{
    trace_t trace;
    vec3_t start;
    vec3_t end;

    start[0] = pm->ps->psOrigin[0];
    start[1] = pm->ps->psOrigin[1];
    end[0] = pm->ps->psOrigin[0];
    end[1] = pm->ps->psOrigin[1];

    if (pm->ps->entityStateFlags & EF_RESTRICTED_MASK) {
        start[2] = pm->ps->psOrigin[2];
        end[2] = pm->ps->psOrigin[2] - 1.0f;
    } else {
        start[2] = pm->ps->psOrigin[2] + 0.25f;
        end[2] = pm->ps->psOrigin[2] - 0.25f;
    }

    PM_trace(&trace, start, pm->mins, pm->maxs, end, pm->ps->psClientNum, pm->traceMask);
    pml.groundTrace = trace;

    if (trace.allsolid && !PM_CorrectAllSolid(&trace)) {
        return;
    }

    if (trace.startsolid) {
        start[2] = pm->ps->psOrigin[2] - 0.001f;
        PM_trace(&trace, start, pm->mins, pm->maxs, end, pm->ps->psClientNum, pm->traceMask);
        if (trace.startsolid) {
            pm->ps->groundEntityNum = ENTITYNUM_NONE;
            pml.groundPlane = qfalse;
            pml.groundLiftFlag = qfalse;
            pml.walking = qfalse;
            return;
        }
        pml.groundTrace = trace;
    }

    if (trace.fraction == 1.0f) {
        PM_GroundTraceMissed();
        return;
    }

    if (!(pm->ps->playerStateFlags & PMF_LADDER) && pm->ps->velocity[2] > 0.0f) {
        qboolean kickoff;

        /* Windows cgame/game both evaluate Y+X+Z (0x3000a5fc and
         * 0x2000a3bc). Linux evaluates X+Y+Z at 0x00026ab4. All three compare
         * the unspilled x87 value against 10.0. The order is the only genuine
         * platform distinction in this function. */
        const WIDE_FLOAT velocityDot = ((WIDE_FLOAT)trace.normal[1] * (WIDE_FLOAT)pm->ps->velocity[1]
                                        + (WIDE_FLOAT)trace.normal[0] * (WIDE_FLOAT)pm->ps->velocity[0])
                                       + (WIDE_FLOAT)trace.normal[2] * (WIDE_FLOAT)pm->ps->velocity[2];
        kickoff = velocityDot > 10.0L ? qtrue : qfalse;

        if (kickoff != qfalse) {
            if (pm->debugMove != 0) {
                Com_Printf("%i:kickoff\n", c_pmove);
            }

            if (pm->command.forwardmove >= 0) {
                BG_AnimScriptEvent(pm->ps, ANIM_EVENT_JUMP, qfalse, qfalse);
            } else {
                BG_AnimScriptEvent(pm->ps, ANIM_EVENT_JUMP_BACK, qfalse, qfalse);
            }
            pml.groundLiftFlag = qfalse;
            pm->ps->groundEntityNum = ENTITYNUM_NONE;
            pml.groundPlane = qfalse;
            pml.walking = qfalse;
            return;
        }
    }

    if (trace.normal[2] < 0.7f) {
        if (pm->debugMove != 0) {
            Com_Printf("%i:steep\n", c_pmove);
        }
        pm->ps->groundEntityNum = ENTITYNUM_NONE;
        pml.groundPlane = qtrue;
        pml.groundLiftFlag = qtrue;
        pml.walking = qfalse;
        pm->ps->playerStateFlags &= ~(uint32_t)PMF_WALLJUMP;
        pm->ps->jumpOriginZ = 0.0f;
        return;
    }

    pml.groundPlane = qtrue;
    pml.groundLiftFlag = qtrue;
    pml.walking = qtrue;
    if (pm->ps->groundEntityNum == ENTITYNUM_NONE) {
        if (pm->debugMove != 0) {
            Com_Printf("%i:Land\n", c_pmove);
        }
        PM_CrashLand();
    }

    pm->ps->groundEntityNum = trace.entityNum;
    PM_AddTouchEnt(trace.entityNum);
}
