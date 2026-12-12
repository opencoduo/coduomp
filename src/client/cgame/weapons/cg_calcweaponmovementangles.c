#include "../client_recovered.h"
// Source: uo_cgame_mp_x86.dll 0x30044ce0..0x30045063
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30044ce0_30045063.mcode
//
// Construct stance/speed-driven weapon movement angles, smooth the persistent
// three-axis state toward them, and attenuate the result through the first half
// of the ADS transition. Exact original symbol is unresolved; the role-based
// name follows the sole caller at 0x30045070.

enum {
    CG_WEAPON_STANCE_CROUCH = 0x20,
    CG_WEAPON_STANCE_PRONE = 0x40
};

/* Exact .rdata dword at 0x3007bd90: 0x38d1b718. The shorter 0.0001f
 * spelling rounds one ULP lower (0x38d1b717). */
#define CG_WEAPON_MOVE_MINIMUM_STEP_SCALE 0.000100000005f

void CG_CalculateWeaponPosition_BasePosition_movement(vec3_t angles)
{
    const weaponInfo_t *weapon = cg.currentWeaponInfo;
    const playerState_t *ps = &cg.predictedPlayerState;
    const uint8_t stanceFlags = (uint8_t)cg.predictedPlayerEntity.currentState.eFlags;
    const qboolean sprinting =
        (ps->playerStateFlags & PMF_SPRINTING) != 0;
    WIDE_FLOAT thresholdBias = cg_gun_move_minspeed_vmCvar.value;
    float currentSpeed = cg.xyspeed;
    WIDE_FLOAT threshold;
    vec3_t target = { 0.0f, 0.0f, 0.0f };

    if (sprinting) {
        threshold = thresholdBias + weapon->moveThresholdAlt;
    } else if ((stanceFlags & CG_WEAPON_STANCE_PRONE) != 0) {
        threshold = thresholdBias + weapon->moveThresholdProne;
    } else if ((stanceFlags & CG_WEAPON_STANCE_CROUCH) != 0) {
        threshold = thresholdBias + weapon->moveThresholdCrouch;
    } else {
        threshold = thresholdBias + weapon->moveThresholdStand;
    }

    if (currentSpeed > threshold &&
        ps->weaponState != WEAPON_STATE_RELOADING) {
        const vec3_t *move;
        /* ps->speed enters via a bare FILD fed straight into FSUB threshold
         * (0x30044d54 FILD; 0x30044d5a FSUB ST0,ST2 — no FSTP DWORD between), so
         * the DLL keeps it exact; an explicit (float) cast would round it (Class 4). */
        WIDE_FLOAT factor =
            ((WIDE_FLOAT)currentSpeed - threshold) /
            ((WIDE_FLOAT)ps->speed - threshold);
        vec3_t bias = {
            cg_gun_move_f_vmCvar.value,
            cg_gun_move_r_vmCvar.value,
            cg_gun_move_u_vmCvar.value
        };

        if (factor > 1.0L) {
            factor = 1.0L;
        } else if (factor < 0.0L) {
            factor = 0.0L;
        }

        if (sprinting) {
            move = &weapon->sprintMove;
        } else if ((stanceFlags & CG_WEAPON_STANCE_PRONE) != 0) {
            move = &weapon->proneMove;
        } else if ((stanceFlags & CG_WEAPON_STANCE_CROUCH) != 0) {
            move = &weapon->duckedMove;
        } else {
            move = &weapon->standMove;
        }

        for (int i = 0; i < 3; ++i) {
            /* 0x30044da1..0x30044e0d forms factor*move and factor*bias
             * separately. The vertical movement product is stored before its
             * bias is added; the other two products remain wide. */
            WIDE_FLOAT movement = factor * (WIDE_FLOAT)(*move)[i];
            if (i == 2) {
                const float verticalMovement = (float)movement;
                movement = verticalMovement;
            }
            target[i] = (float)(movement + factor * (WIDE_FLOAT)bias[i]);
        }
    }

    if (ps->viewHeightTarget == ps->crouchViewHeight ||
        ps->viewHeightTarget == ps->proneViewHeight) {
        vec3_t crouchBias = {
            cg_gun_ofs_f_vmCvar.value,
            cg_gun_ofs_r_vmCvar.value,
            cg_gun_ofs_u_vmCvar.value
        };
        const vec3_t *stanceOffset =
            ps->viewHeightTarget == ps->crouchViewHeight
                ? &weapon->duckedOffset
                : &weapon->proneOffset;
        WIDE_FLOAT stance0 =
            (WIDE_FLOAT)target[0] + (WIDE_FLOAT)(*stanceOffset)[0];
        WIDE_FLOAT stance1 =
            (WIDE_FLOAT)target[1] + (WIDE_FLOAT)(*stanceOffset)[1];

        /* The third target component alone is FSTP'd before its cvar bias is
         * added (0x30044e9a); components zero and one keep the stance sum live. */
        target[2] = (float)((WIDE_FLOAT)target[2] +
                            (WIDE_FLOAT)(*stanceOffset)[2]);
        target[0] = (float)(stance0 + (WIDE_FLOAT)crouchBias[0]);
        target[1] = (float)(stance1 + (WIDE_FLOAT)crouchBias[1]);
        target[2] = (float)((WIDE_FLOAT)target[2] +
                            (WIDE_FLOAT)crouchBias[2]);
    }

    {
        float *state = cg.weaponPosition.weaponMoveAngles;
        float smoothBias = cg_gun_move_rate_vmCvar.value;
        const float frameTime = (float)(WIDE_FLOAT)cg.frametime;
        const float minimumStep = (float)(
            (WIDE_FLOAT)frameTime *
            (WIDE_FLOAT)CG_WEAPON_MOVE_MINIMUM_STEP_SCALE);

        for (int i = 0; i < 3; ++i) {
            if (target[i] != state[i]) {
                /* proneViewHeight enters via a bare FILD compared directly against
                 * ps->viewHeightCurrent (0x30044ef8 FILD; 0x30044efe FLD; 0x30044f04 FUCOMPP
                 * — no FSTP DWORD), so drop the (float) cast (Class 4). */
                const WIDE_FLOAT smooth = (WIDE_FLOAT)smoothBias +
                    (WIDE_FLOAT)((WIDE_FLOAT)ps->viewHeightCurrent ==
                                  (WIDE_FLOAT)ps->proneViewHeight
                        ? weapon->moveSmoothProne : weapon->moveSmooth);
                WIDE_FLOAT step =
                    ((WIDE_FLOAT)target[i] - (WIDE_FLOAT)state[i]) * smooth *
                    (WIDE_FLOAT)frameTime * (WIDE_FLOAT)0.001f;

                if (state[i] < target[i]) {
                    WIDE_FLOAT newState;
                    if (step < (WIDE_FLOAT)minimumStep) {
                        step = (WIDE_FLOAT)minimumStep;
                    }
                    newState = (WIDE_FLOAT)state[i] + step;
                    state[i] = (float)newState;          /* 0x30044f71 FST */
                    if (newState > (WIDE_FLOAT)target[i]) {
                        state[i] = target[i];
                    }
                } else {
                    WIDE_FLOAT newState;
                    if (step > -(WIDE_FLOAT)minimumStep) {
                        step = -(WIDE_FLOAT)minimumStep;
                    }
                    newState = (WIDE_FLOAT)state[i] + step;
                    state[i] = (float)newState;          /* 0x30044fac FST */
                    if (newState < (WIDE_FLOAT)target[i]) {
                        state[i] = target[i];
                    }
                }
            }
        }

        if (ps->adsFraction == 0.0f) {
            for (int i = 0; i < 3; ++i) {
                angles[i] += state[i];
            }
        } else if (ps->adsFraction < 0.5f) {
            const WIDE_FLOAT scale =
                1.0L - (WIDE_FLOAT)ps->adsFraction * 2.0L;
            for (int i = 0; i < 3; ++i) {
                angles[i] = (float)((WIDE_FLOAT)angles[i] +
                                    (WIDE_FLOAT)state[i] * scale);
            }
        }
    }
}
