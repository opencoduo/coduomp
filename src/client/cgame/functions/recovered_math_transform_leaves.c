// Complete math/transform leaves recovered from their exact x87 instruction flow.

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

// Source RVA: 0x3003b4d0
WIDE_FLOAT CG_CubicInterpolate(float t, float p0, float p1,
                                float p2, float p3)
{
    /* 0x3003b4d0..0x3003b4ea: a = p3-p2+p1-p0 stays in an st register (no
     * float store) before both uses; long double keeps it unrounded. */
    const WIDE_FLOAT tWide = t;
    const WIDE_FLOAT p0Wide = p0;
    const WIDE_FLOAT p1Wide = p1;
    const WIDE_FLOAT p2Wide = p2;
    const WIDE_FLOAT p3Wide = p3;
    const WIDE_FLOAT a = p3Wide - p2Wide + p1Wide - p0Wide;

    return p1Wide + tWide * ((p2Wide - p0Wide) +
           tWide * ((p0Wide - p1Wide) - a + tWide * a));
}

// Source RVA: 0x3001ffd0
void TransformPoint(const float matrix[16], const vec3_t point,
                                 vec3_t out)
{
    /* FADDP chain order per component (0x3001ffd0/0x3001ffe9/0x30020004):
     * out[0] sums (m8*p2 + m4*p1) + m0*p0; out[1]/out[2] sum
     * (m1*p0 + m9*p2) + m5*p1 shape.  Association changes the rounding. */
    const WIDE_FLOAT outX =
        (((WIDE_FLOAT)matrix[8] * point[2] +
          (WIDE_FLOAT)matrix[4] * point[1]) +
         (WIDE_FLOAT)matrix[0] * point[0]) + matrix[12];
    out[0] = (float)outX;

    const WIDE_FLOAT outY =
        (((WIDE_FLOAT)matrix[1] * point[0] +
          (WIDE_FLOAT)matrix[9] * point[2]) +
         (WIDE_FLOAT)matrix[5] * point[1]) + matrix[13];
    out[1] = (float)outY;

    const WIDE_FLOAT outZ =
        (((WIDE_FLOAT)matrix[2] * point[0] +
          (WIDE_FLOAT)matrix[10] * point[2]) +
         (WIDE_FLOAT)matrix[6] * point[1]) + matrix[14];
    out[2] = (float)outZ;
}

// Source RVA: 0x30044cc0
void CG_CalculateWeaponPosition_SwayMovement(vec3_t angles)
{
    angles[1] -= cg.weaponSwayOffset[1];
    angles[2] += cg.weaponSwayOffset[2];
}

// Source RVA: 0x3003c7a0
void SetShellshockState(shellshock_t *params,
                                     int32_t startTime, int32_t duration)
{
    cg.shellShockSwayParams = params;
    cg.shellShockSwayStartTime = startTime;
    cg.shellShockSwayDuration = duration;
}
