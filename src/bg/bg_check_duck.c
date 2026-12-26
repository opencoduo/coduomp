// Source: uo_cgame_mp_x86.dll 0x3000b010..0x3000b941
//         uo_game_mp_x86.dll  0x2000add0..0x2000b701
//         game.mp.uo.i386.so  RVA 0x00027e16..0x0002937c
//
// PM_CheckDuck -- update prone/crouch state, collision bounds, view height, and
// the prone ground-pitch offsets for the current pmove. The identity is proved by
// the same-module PPC symbol and the body; the mcode's size-based cursor-hint name
// is rejected.  The two Windows bodies have the same 637-instruction graph
// after relocation normalization.  Their only semantic instruction difference
// is the module-owned prone-debug threshold, retained by the local service
// adapter.  Supporting Mac cgame/game symbols independently name equal-size
// 0xb58-byte PM_CheckDuck bodies at code offsets 0x5ba0 and 0x6480.

#include "bg_pmove.h"

#include "bg_pmove_services.h"
#include "bg_weapon.h"
#include "compat/coduo_int32_bits.h"
#include "math/q_math.h"

#include <stdint.h>

enum {
    PM_EVENT_PRONE_BLOCKED_ALT = 142,
    PM_EVENT_PRONE_BLOCKED = 143,
    PM_EVENT_STANCE_RAISE_BLOCKED = 144,

    PM_VIEWHEIGHT_PRONE_LERP_TIME = 1800
};

/* Repeated predictable-event append emitted inline at four stance branches. */
#define PM_APPEND_STANCE_EVENT(ps_, event_) do {                            \
    int32_t pm_event_index_ = (ps_)->eventIndex & (MAX_PS_EVENTS - 1);      \
    (ps_)->events[pm_event_index_] = (event_);                              \
    (ps_)->eventParms[pm_event_index_] = 0;                                \
    (ps_)->eventIndex = coduo_int32_from_bits((uint32_t)(ps_)->eventIndex + 1u);  \
} while (0)

/* Repeated viewheight-transition animation reset at 0x3000b570/0x3000b5ce. */
#define PM_RESET_TORSO_FOR_VIEWHEIGHT_CHANGE(ps_) do {                      \
    if ((ps_)->weaponState != WEAPON_STATE_DEPLOYING &&                        \
        (ps_)->weaponState != WEAPON_STATE_BREAKING_DOWN &&                       \
        ((ps_)->torsoAnim & ~ANIM_TOGGLEBIT) != 0) {                        \
        (ps_)->torsoAnim = (~(ps_)->torsoAnim) & ANIM_TOGGLEBIT;            \
    }                                                                       \
} while (0)

void PM_CheckDuck(void)
{
    trace_t trace;
    vec3_t start;
    vec3_t end;
    float targetPitch;
    float pitchInput;
    float pitchDelta;
    qboolean wasProne;
    effectiveStance_t stance;
    playerState_t *ps;

    pm->weaponAnimscriptEnabled = qfalse;
    if (pm->ps->pmType == PM_TYPE_SPECTATOR) {
        pm->mins[0] = -8.0f;
        pm->mins[1] = -8.0f;
        pm->mins[2] = -8.0f;
        pm->maxs[0] = 8.0f;
        pm->maxs[1] = 8.0f;
        pm->maxs[2] = 16.0f;
        pm->ps->playerStateFlags &= ~(PMF_PRONE | PMF_DUCKED);
        if (pm->command.wbuttons & PM_WBUTTON_PRONE) {
            pm->command.wbuttons &= (uint8_t)~PM_WBUTTON_PRONE;
            PM_APPEND_STANCE_EVENT(pm->ps, PM_EVENT_PRONE_BLOCKED_ALT);
        }
        pm->trace = pm->trace3;
        pm->ps->entityStateFlags |= EF_STANCE_VALID;
        pm->ps->viewHeightTarget = 0;
        pm->ps->viewHeightCurrent = 0.0f;
        return;
    }

    wasProne = (pm->ps->playerStateFlags & PMF_PRONE) != 0;
    pm->mins[0] = pm->ps->playerMins[0];
    pm->mins[1] = pm->ps->playerMins[1];
    pm->maxs[0] = pm->ps->playerMaxs[0];
    pm->maxs[1] = pm->ps->playerMaxs[1];
    pm->mins[2] = pm->ps->playerMins[2];

    if (pm->ps->pmType >= PM_TYPE_DEAD) {
        pm->maxs[2] = pm->ps->playerMaxs[2];
        pm->ps->viewHeightTarget = pm->ps->deadViewHeight;
        pm->trace = (pm->ps->playerStateFlags & PMF_PRONE) ? pm->trace2 : pm->trace3;
        pm->ps->entityStateFlags |= EF_STANCE_VALID;
        PM_ViewHeightAdjust();
        return;
    }

    if (pm->ps->entityStateFlags & EF_RESTRICTED_MASK) {
        if ((pm->ps->entityStateFlags & EF_FORCE_PRONE) && !(pm->ps->entityStateFlags & EF_FORCE_CROUCH)) {
            pm->ps->playerStateFlags |= PMF_PRONE;
            pm->ps->playerStateFlags &= ~PMF_DUCKED;
        } else if ((pm->ps->entityStateFlags & EF_FORCE_CROUCH) && !(pm->ps->entityStateFlags & EF_FORCE_PRONE)) {
            pm->ps->playerStateFlags |= PMF_DUCKED;
            pm->ps->playerStateFlags &= ~PMF_PRONE;
        } else {
            pm->ps->playerStateFlags &= ~(PMF_PRONE | PMF_DUCKED);
        }
    } else if (!(pm->ps->playerStateFlags & PMF_FOLLOW)
               && (!(pm->ps->playerStateFlags & PMF_ADS) || BG_PM_WEAPON_INFO(pm->ps->currentWeapon)->weaponClass != WEAPCLASS_LMG)) {
        if ((pm->ps->playerStateFlags & PMF_LADDER) && (pm->command.wbuttons & PM_WBUTTON_STANCE_MASK)) {
            pm->command.wbuttons &= (uint8_t)~PM_WBUTTON_STANCE_MASK;
            PM_APPEND_STANCE_EVENT(pm->ps, PM_EVENT_PRONE_BLOCKED_ALT);
        }
        if (pm->command.wbuttons & PM_WBUTTON_PRONE) {
            /* 0x3000b2a8 rereads pm after BG_CheckProne. */
            if ((pm->ps->playerStateFlags & PMF_PRONE)
                || (pm->ps->groundEntityNum != ENTITYNUM_NONE && pm->waterlevel == 0
                    && BG_CheckProne(pm->ps->psClientNum, pm->ps->psOrigin, pm->maxs[0], 30.0f, pm->ps->viewAngles[1], &pm->ps->torsoHeight,
                                     &pm->ps->torsoPitch, &pm->ps->waistPitch, qfalse, qtrue, NULL, pm->trace3, pm->trace2, qfalse, 60.0f,
                                     pm->entityType))) {
                pm->ps->playerStateFlags |= PMF_PRONE;
                pm->ps->playerStateFlags &= ~PMF_DUCKED;
            } else if (pm->ps->groundEntityNum != ENTITYNUM_NONE) {
                pm->ps->playerStateFlags |= PMF_PRONE_BLOCKED;
                if (!(pm->command.wbuttons & PM_WBUTTON_STANCE_LATCH)) {
                    if (pm->ps->playerStateFlags & PMF_DUCKED) {
                        PM_APPEND_STANCE_EVENT(pm->ps, PM_EVENT_PRONE_BLOCKED);
                    } else {
                        PM_APPEND_STANCE_EVENT(pm->ps, PM_EVENT_PRONE_BLOCKED_ALT);
                    }
                }
            }
        } else if (pm->command.wbuttons & PM_WBUTTON_CROUCH) {
            if (pm->ps->playerStateFlags & PMF_PRONE) {
                pm->maxs[2] = 50.0f;
                pm->trace3(&trace, pm->ps->psOrigin, pm->mins, pm->maxs, pm->ps->psOrigin, pm->ps->psClientNum,
                           coduo_int32_from_bits((uint32_t)pm->traceMask & ~CONTENTS_BODY));
                /* 0x3000b345 unconditionally rereads pm after the callback. */
                if (!trace.allsolid) {
                    pm->ps->playerStateFlags &= ~PMF_PRONE;
                    pm->ps->playerStateFlags |= PMF_DUCKED;
                } else if (!(pm->command.wbuttons & PM_WBUTTON_STANCE_LATCH)) {
                    PM_APPEND_STANCE_EVENT(pm->ps, PM_EVENT_STANCE_RAISE_BLOCKED);
                }
            } else {
                pm->ps->playerStateFlags |= PMF_DUCKED;
            }
        } else if (pm->ps->playerStateFlags & PMF_PRONE) {
            pm->maxs[2] = pm->ps->playerMaxs[2];
            pm->trace3(&trace, pm->ps->psOrigin, pm->mins, pm->maxs, pm->ps->psOrigin, pm->ps->psClientNum,
                       coduo_int32_from_bits((uint32_t)pm->traceMask & ~CONTENTS_BODY));
            /* 0x3000b3b8 unconditionally rereads pm after the callback. */
            if (!trace.allsolid) {
                pm->ps->playerStateFlags &= ~(PMF_PRONE | PMF_DUCKED);
            } else {
                pm->maxs[2] = 50.0f;
                pm->trace3(&trace, pm->ps->psOrigin, pm->mins, pm->maxs, pm->ps->psOrigin, pm->ps->psClientNum,
                           coduo_int32_from_bits((uint32_t)pm->traceMask & ~CONTENTS_BODY));
                /* 0x3000b40c unconditionally rereads pm after the callback. */
                if (!trace.allsolid) {
                    pm->ps->playerStateFlags &= ~PMF_PRONE;
                    pm->ps->playerStateFlags |= PMF_DUCKED;
                } else if (!(pm->command.wbuttons & PM_WBUTTON_STANCE_LATCH)) {
                    PM_APPEND_STANCE_EVENT(pm->ps, PM_EVENT_STANCE_RAISE_BLOCKED);
                }
            }
        } else if (pm->ps->playerStateFlags & PMF_DUCKED) {
            pm->maxs[2] = pm->ps->playerMaxs[2];
            pm->trace3(&trace, pm->ps->psOrigin, pm->mins, pm->maxs, pm->ps->psOrigin, pm->ps->psClientNum,
                       coduo_int32_from_bits((uint32_t)pm->traceMask & ~CONTENTS_BODY));
            /* 0x3000b463 unconditionally rereads pm after the callback. */
            if (!trace.allsolid) {
                pm->ps->playerStateFlags &= ~PMF_DUCKED;
            } else if (!(pm->command.wbuttons & PM_WBUTTON_STANCE_LATCH)) {
                /* 0x3000b472..0x3000b4a1: standing up from crouch is blocked —
                 * append event 143 (parm 0) when the stance latch is clear. */
                PM_APPEND_STANCE_EVENT(pm->ps, PM_EVENT_PRONE_BLOCKED);
            }
        }
    }

    /* 0x3000b4a7 path join rereads pm->ps. */
    if (!pm->ps->viewHeightLerpTime) {
        if (pm->ps->playerStateFlags & PMF_PRONE) {
            if (pm->ps->viewHeightTarget == pm->ps->standViewHeight) {
                pm->ps->viewHeightTarget = pm->ps->crouchViewHeight;
            } else {
                if (bg_compat_pmove_prone_debug_trace_enabled()) {
                    (void)BG_CheckProne(pm->ps->psClientNum, pm->ps->psOrigin, pm->maxs[0], 30.0f, pm->ps->viewAngles[1], NULL, NULL,
                                        NULL, qfalse, pm->ps->groundEntityNum != ENTITYNUM_NONE, NULL, pm->trace3, pm->trace2, qfalse,
                                        60.0f, pm->entityType);
                    /* 0x3000b542 rereads pm after BG_CheckProne. */
                }
                if (pm->ps->viewHeightTarget != pm->ps->proneViewHeight) {
                    pm->ps->viewHeightTarget = pm->ps->proneViewHeight;
                    pm->weaponAnimscriptEnabled = qtrue;
                    PM_RESET_TORSO_FOR_VIEWHEIGHT_CHANGE(pm->ps);
                    pm->ps->playerStateFlags |= PMF_WALLJUMP;
                    pm->ps->pmTime = PM_VIEWHEIGHT_PRONE_LERP_TIME;
                }
            }
        } else if (pm->ps->viewHeightTarget == pm->ps->proneViewHeight) {
            pm->ps->viewHeightTarget = pm->ps->crouchViewHeight;
            pm->weaponAnimscriptEnabled = qtrue;
            PM_RESET_TORSO_FOR_VIEWHEIGHT_CHANGE(pm->ps);
        } else {
            /* 0x3000b5f8..0x3000b610: no crouchViewHeight guard — the select
             * runs whenever viewHeightTarget != proneViewHeight. */
            if (pm->ps->playerStateFlags & PMF_DUCKED) {
                pm->ps->viewHeightTarget = pm->ps->crouchViewHeight;
            } else {
                pm->ps->viewHeightTarget = pm->ps->standViewHeight;
            }
        }
    }

    PM_ViewHeightAdjust();
    /* 0x3000b61b rereads pm at the callback boundary. */
    stance = PM_GetEffectiveStance(pm->ps);
    if (stance == EFFECTIVE_STANCE_PRONE) {
        /* 0x3000b63d..0x3000b67c: prone viewheight — 50.0/30.0 hull select,
         * prone eflag 0x40 on, crouch eflag 0x20 off. */
        if (!(pm->ps->playerStateFlags & (PMF_PRONE | PMF_DUCKED))) {
            pm->maxs[2] = pm->ps->playerMaxs[2];
        } else if (pm->ps->playerStateFlags & PMF_DUCKED) {
            pm->maxs[2] = 50.0f;
        } else {
            pm->maxs[2] = 30.0f;
        }
        pm->ps->entityStateFlags |= EF_PRONE;
        pm->ps->entityStateFlags &= ~EF_CROUCHING;
    } else if (stance == EFFECTIVE_STANCE_CROUCH) {
        /* 0x3000b680..0x3000b6ad: crouched viewheight — 50.0 hull when any
         * stance bit is set, crouch eflag 0x20 on, prone eflag 0x40 off. */
        if (!(pm->ps->playerStateFlags & (PMF_PRONE | PMF_DUCKED))) {
            pm->maxs[2] = pm->ps->playerMaxs[2];
        } else {
            pm->maxs[2] = 50.0f;
        }
        pm->ps->entityStateFlags |= EF_CROUCHING;
        pm->ps->entityStateFlags &= ~EF_PRONE;
    } else {
        pm->maxs[2] = pm->ps->playerMaxs[2];
        pm->ps->entityStateFlags &= ~(EF_CROUCHING | EF_PRONE);
    }

    if (pm->ps->playerStateFlags & PMF_PRONE) {
        pm->trace = pm->trace2;
        pm->ps->entityStateFlags |= EF_STANCE_VALID;
        if (!wasProne) {
            if (pm->command.forwardmove || pm->command.rightmove) {
                pm->ps->playerStateFlags &= ~PMF_PRONE_MOVEMENT_OVERRIDE;
                PM_ClearAimDownSightFlag();
            }
            ps = pm->ps;
            start[0] = ps->psOrigin[0];
            start[1] = ps->psOrigin[1];
            start[2] = (float)((WIDE_FLOAT)ps->psOrigin[2] + 10.0L);
            pm->trace2(&trace, ps->psOrigin, pm->mins, pm->maxs, start, ps->psClientNum,
                       coduo_int32_from_bits((uint32_t)pm->traceMask & ~CONTENTS_BODY));
            start[0] = trace.endpos[0];
            start[1] = trace.endpos[1];
            start[2] = trace.endpos[2];

            /* 0x3000b77d rereads pm after the upward trace. */
            pm->trace2(&trace, start, pm->mins, pm->maxs, pm->ps->psOrigin, pm->ps->psClientNum,
                       coduo_int32_from_bits((uint32_t)pm->traceMask & ~CONTENTS_BODY));
            /* 0x3000b7bf rereads pm after the return trace. */
            pm->ps->psOrigin[0] = trace.endpos[0];
            pm->ps->psOrigin[1] = trace.endpos[1];
            pm->ps->psOrigin[2] = trace.endpos[2];

            /* 0x3000b7df..0x3000b7e7: seed the prone yaw baseline from the current
             * view yaw on prone entry. */
            pm->ps->proneDirection = pm->ps->viewAngles[1];
            end[0] = pm->ps->psOrigin[0];
            end[1] = pm->ps->psOrigin[1];
            end[2] = (float)((WIDE_FLOAT)pm->ps->psOrigin[2] - 0.25L);
            pm->trace2(&trace, pm->ps->psOrigin, pm->mins, pm->maxs, end, pm->ps->psClientNum,
                       coduo_int32_from_bits((uint32_t)pm->traceMask & ~CONTENTS_BODY));

            /* 0x3000b855..0x3000b868: TEST AH,0x5; JP — the zero path is taken on
             * startsolid OR fraction >= 1.0; the ground-normal pitch runs only when
             * the down trace actually hit something (fraction < 1.0). */
            if (!trace.startsolid && trace.fraction < 1.0f) {
                /* 0x3000b86a rereads pm before pitch projection. */
                targetPitch = (float)PitchForYawOnNormal(pm->ps->proneDirection, trace.normal);
                pm->ps->proneDirectionPitch = targetPitch;
            } else {
                /* 0x3000b890 rereads pm for the zero-pitch store. */
                pm->ps->proneDirectionPitch = 0.0f;
            }

            ps = pm->ps;
            pitchInput = (float)((WIDE_FLOAT)ps->proneDirectionPitch - (WIDE_FLOAT)ps->viewAngles[0]);
            pitchDelta = AngleNormalize180(pitchInput);
            /* 0x3000b8c4/0x3000b8ee: both clamp compares are strict; at exactly
             * +/-45 the targetPitch copy is taken. */
            if (pitchDelta < -45.0f) {
                ps->proneTorsoPitch = (float)((WIDE_FLOAT)ps->viewAngles[0] - 45.0L);
            } else if (pitchDelta > 45.0f) {
                ps->proneTorsoPitch = (float)((WIDE_FLOAT)ps->viewAngles[0] + 45.0L);
            } else {
                ps->proneTorsoPitch = ps->proneDirectionPitch;
            }
        }
    } else {
        pm->trace = pm->trace3;
        pm->ps->entityStateFlags |= EF_STANCE_VALID;
    }
}
