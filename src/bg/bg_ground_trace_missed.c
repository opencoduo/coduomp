#include "bg_pmove.h"

#include <stdint.h>

void Com_Printf(const char *format, ...);

/*
 * Sources:
 *   uo_cgame_mp_x86.dll 0x3000a2a0..0x3000a46a
 *   uo_game_mp_x86.dll  0x2000a060..0x2000a229
 *   game.mp.uo.i386.so  0x0002656d..0x00026822
 *
 * PM_GroundTraceMissed probes beneath a player who has lost the current
 * supporting trace, updates the moving-lift latch, optionally starts the
 * walk-off animation, and marks the player airborne.  The two Windows bodies
 * retain the same instruction graph apart from module addresses.  Linux keeps
 * the same source decisions but calls BG_AnimScriptEvent instead of inlining
 * it, which supplies the canonical source-level call used here.
 */

#define PM_GROUNDTRACE_DROP_GROUNDED 64.0f
#define PM_GROUNDTRACE_DROP_AIRBORNE 1.0f
#define PM_GROUNDTRACE_SNAP_FRACTION 0.015625f

void PM_GroundTraceMissed(void)
{
    trace_t trace;
    vec3_t end;

    if (pm->ps->groundEntityNum != ENTITYNUM_NONE) {
        if (pm->debugMove != 0) {
            Com_Printf("%i:lift\n", c_pmove);
        }

        end[0] = pm->ps->psOrigin[0];
        end[1] = pm->ps->psOrigin[1];
        end[2] = pm->ps->psOrigin[2] - PM_GROUNDTRACE_DROP_GROUNDED;
        pm->trace(&trace, pm->ps->psOrigin, pm->mins, pm->maxs, end, pm->ps->psClientNum, pm->traceMask);

        if (trace.fraction == 1.0f) {
            if (pm->command.forwardmove >= 0) {
                BG_AnimScriptEvent(pm->ps, ANIM_EVENT_JUMP, qfalse, qtrue);
            } else {
                BG_AnimScriptEvent(pm->ps, ANIM_EVENT_JUMP_BACK, qfalse, qtrue);
            }
            pml.groundLiftFlag = qfalse;
        } else {
            pml.groundLiftFlag = trace.fraction < PM_GROUNDTRACE_SNAP_FRACTION ? qtrue : qfalse;
        }
    } else {
        end[0] = pm->ps->psOrigin[0];
        end[1] = pm->ps->psOrigin[1];
        end[2] = pm->ps->psOrigin[2] - PM_GROUNDTRACE_DROP_AIRBORNE;
        pm->trace(&trace, pm->ps->psOrigin, pm->mins, pm->maxs, end, pm->ps->psClientNum, pm->traceMask);
        pml.groundLiftFlag = trace.fraction != 1.0f ? qtrue : qfalse;
    }

    pm->ps->groundEntityNum = ENTITYNUM_NONE;
    pml.groundPlane = qfalse;
    pml.walking = qfalse;
}
