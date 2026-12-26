// Source: uo_cgame_mp_x86.dll 0x3003f610..0x3003f994
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3003f610_3003f994.mcode
//
// CG_OffsetThirdPersonView — position the ordinary chase camera behind the
// predicted player, clip it against world geometry, and aim it back at a focus
// point 512 units in front of the player.  The role is proved by the view-origin
// and view-angle dataflow and by its call from the third-person branch of the
// refdef builder at 0x30041cb1.  The size-only Scr_Vehicle_DamageScale guess is
// rejected; this function reads no vehicle damage state.
//
#include "compat/crt/sqrt_compat.h"
#include "../client_recovered.h"
#include "../globals.h"
#include "compat/coduo_native_x87.h"
#include "compat/crt/atan2_compat.h"

#include <math.h>
#include <stdint.h>

enum {
    CG_THIRD_PERSON_TRACE_MODEL = 49,
    CG_THIRD_PERSON_VERTICAL_TRACE_MODEL = 32,
    CG_THIRD_PERSON_TRACE_CONTENTS_0x20 = 0x20
};

static const float CG_THIRD_PERSON_MAX_FOCUS_PITCH = 45.0f;
static const float CG_THIRD_PERSON_FOCUS_DISTANCE = 512.0f;
static const float CG_THIRD_PERSON_CAMERA_RAISE = 8.0f;
static const float CG_THIRD_PERSON_COLLISION_LIFT = 32.0f;
static const float CG_THIRD_PERSON_VERTICAL_TRACE_HEIGHT = 1000.0f;
static const float CG_THIRD_PERSON_MIN_HORIZONTAL_DISTANCE = 1.0f;
static const float CG_DEGREES_TO_RADIANS = 0.017453292f;
static const float CG_NEGATIVE_RADIANS_TO_DEGREES = -57.295776f;

void CG_OffsetThirdPersonView(void)
{
    static const vec3_t traceMins = { -4.0f, -4.0f, -4.0f };
    static const vec3_t traceMaxs = {  4.0f,  4.0f,  4.0f };
    vec3_t forward;
    vec3_t right;
    vec3_t up;
    vec3_t view;
    vec3_t focusAngles;
    trace_t trace;
    vec3_t focusPoint;
    float focusDist;
    float scale;

    /* Start at eye height.  Preserve the incoming pitch for the focus point;
     * death view changes only the focus yaw before the chase offset is built. */
    cg.refdef.vieworg[2] += cg.predictedPlayerState.viewHeightCurrent;

    focusAngles[0] = cg.refdefViewAngles[0];
    focusAngles[1] = cg.refdefViewAngles[1];
    focusAngles[2] = 0.0f;

    if (cg.predictedPlayerState.pmType >= PM_TYPE_DEAD) {
        focusAngles[1] = (float)cg.predictedPlayerState.stats[STAT_DEAD_YAW];
        cg.refdefViewAngles[1] = focusAngles[1];
    }

    if (focusAngles[0] > CG_THIRD_PERSON_MAX_FOCUS_PITCH) {
        focusAngles[0] = CG_THIRD_PERSON_MAX_FOCUS_PITCH;
    }

    /* 0x3003f678..0x3003f76e inlines the two sin/cos pairs instead of calling
     * AngleVectors.  Its Z convention is -sin(pitch). */
    {
        float yaw = focusAngles[1] * CG_DEGREES_TO_RADIANS;
        float pitch = focusAngles[0] * CG_DEGREES_TO_RADIANS;
        float sinYaw;
        float cosYaw;
        float sinPitch;
        float cosPitch;

        /* The original computes yaw first, pitch second, with one FSINCOS for
         * each stored float argument. */
        coduo_x87_sincosf(yaw, &sinYaw, &cosYaw);
        coduo_x87_sincosf(pitch, &sinPitch, &cosPitch);
        forward[0] = cosPitch * cosYaw;
        forward[1] = cosPitch * sinYaw;
        forward[2] = -sinPitch;
    }

    focusPoint[0] = cg.refdef.vieworg[0] + forward[0] * CG_THIRD_PERSON_FOCUS_DISTANCE;
    focusPoint[1] = cg.refdef.vieworg[1] + forward[1] * CG_THIRD_PERSON_FOCUS_DISTANCE;
    focusPoint[2] = cg.refdef.vieworg[2] + forward[2] * CG_THIRD_PERSON_FOCUS_DISTANCE;

    view[0] = cg.refdef.vieworg[0];
    view[1] = cg.refdef.vieworg[1];
    view[2] = cg.refdef.vieworg[2] + CG_THIRD_PERSON_CAMERA_RAISE;

    cg.refdefViewAngles[0] *= 0.5f;
    cg.refdefViewAngles[1] -= cg_thirdPersonAngle.value;

    AngleVectors(cg.refdefViewAngles, forward, right, up);

    /* 0x3003f7a9..0x3003f804: the negated range is stored as a float, then
     * each range*forward product stays wide into its FADD; only the view
     * lane is rounded. */
    scale = -cg_thirdPersonRange.value;
    view[0] = (float)((WIDE_FLOAT)scale * forward[0] + view[0]);
    view[1] = (float)((WIDE_FLOAT)scale * forward[1] + view[1]);
    view[2] = (float)((WIDE_FLOAT)scale * forward[2] + view[2]);

    CG_Trace(CG_THIRD_PERSON_TRACE_MODEL, view, traceMaxs, &trace, cg.refdef.vieworg, traceMins, cg.predictedPlayerState.psClientNum);

    if (trace.fraction != 1.0f) {
        view[0] = trace.endpos[0];
        view[1] = trace.endpos[1];
        /* 0x3003f827..0x3003f861: 1 - fraction, the lift multiply and the
         * endpos add form one x87 chain with a single binary32 store. */
        view[2] = (float)((1.0L - (WIDE_FLOAT)trace.fraction) * CG_THIRD_PERSON_COLLISION_LIFT + trace.endpos[2]);

        CG_Trace(CG_THIRD_PERSON_TRACE_MODEL, view, traceMaxs, &trace, cg.refdef.vieworg, traceMins, cg.predictedPlayerState.psClientNum);
        view[0] = trace.endpos[0];
        view[1] = trace.endpos[1];
        view[2] = trace.endpos[2];

        if (trace.allsolid && (trace.contents & CG_THIRD_PERSON_TRACE_CONTENTS_0x20)) {
            vec3_t start;

            start[0] = view[0];
            start[1] = view[1];
            start[2] = view[2] + CG_THIRD_PERSON_VERTICAL_TRACE_HEIGHT;
            CG_Trace(CG_THIRD_PERSON_VERTICAL_TRACE_MODEL, view, traceMaxs, &trace, start, traceMins, cg.predictedPlayerState.psClientNum);
            view[0] = trace.endpos[0];
            view[1] = trace.endpos[1];
            view[2] = trace.endpos[2];
        }
    }

    cg.refdef.vieworg[0] = view[0];
    cg.refdef.vieworg[1] = view[1];
    cg.refdef.vieworg[2] = view[2];

    focusPoint[0] -= view[0];
    focusPoint[1] -= view[1];
    focusPoint[2] -= view[2];
    /* 0x3003f947: _CIsqrt consumes the sum-of-squares as a raw st(0) (80-bit,
     * not rounded to float); the x87 adapter keeps the argument in ST0 and the
     * store to focusDist (0x3003f94c FSTP DWORD) is the only rounding. */
    focusDist = (float)coduomp_crt_sqrtl((WIDE_FLOAT)focusPoint[0] * focusPoint[0] + (WIDE_FLOAT)focusPoint[1] * focusPoint[1]);
    if (focusDist < CG_THIRD_PERSON_MIN_HORIZONTAL_DISTANCE) {
        focusDist = CG_THIRD_PERSON_MIN_HORIZONTAL_DISTANCE;
    }
    {
        /* _CIatan2 consumes both float loads in x87 precision, then the
         * original explicitly rounds its result to float before scaling. */
        float pitchRadians = (float)coduomp_crt_atan2l((WIDE_FLOAT)focusPoint[2], (WIDE_FLOAT)focusDist);
        cg.refdefViewAngles[0] = pitchRadians * CG_NEGATIVE_RADIANS_TO_DEGREES;
    }
}
