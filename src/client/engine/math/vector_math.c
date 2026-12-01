#include "vector_math.h"
#include "compat/coduo_native_x87.h"

#include "../platform/crt_boundary.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

/* Source: CoDUOMP.exe 0x00431110..0x004311ae.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00431110_004311af.mcode.
 * Name: same-module Mac symbol gunrandom. Both random integers are stored to
 * float before scaling; Windows evaluates sine and cosine together with one
 * FSINCOS instruction. */
void gunrandom(float *x, float *y)
{
    const float degrees =
        ((float)coduo_crt_rand() / 32768.0f) * 360.0f;
    const float radius =
        (float)coduo_crt_rand() / 32768.0f;
    /* CoDUOMP.exe 0x00431166..0x00431176 keeps theta * pi / 180 wide and
     * stores the radian angle to float once. */
    const float radians =
        (float)((long double)degrees * 3.1415927410125732f / 180.0f);
    float sine;
    float cosine;
    coduo_x87_sincosf(radians, &sine, &cosine);

    /* CoDUOMP.exe 0x00431180..0x004311a9: FSINCOS cosine times radius is
     * stored to x, sine times radius to y. */
    *x = (float)((long double)cosine * radius);
    *y = (float)((long double)sine * radius);
}

/* Source: CoDUOMP.exe 0x004c5560..0x004c5580.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c5560_004c5581.mcode.
 * The exact double at 0x005b9bd0 is 0x3fdfffffff000000, or
 * 0.5 - 2^-30. The Windows x87 sequence subtracts it from the float input and
 * converts with FISTP under the active floating-point rounding mode. With the
 * engine's default round-to-nearest mode this is the source-level FastFloor
 * operation. The role-based name complements same-module Mac FastRound; that
 * platform emits no separate FastFloor symbol. */
int32_t FastFloor(float value)
{
    const double floorBias =
        0.499999999068677425384521484375; /* 0.5 - 2^-30 */
    const double rounded = rint((double)value - floorBias);

    /* Masked x87 FISTP produces its signed 32-bit indefinite result for NaN
     * or an out-of-range conversion. Preserve that result on hosts whose
     * native integer conversion would otherwise be undefined. */
    if (!(rounded >= (double)INT32_MIN && rounded <= (double)INT32_MAX))
        return INT32_MIN;

    return (int32_t)rounded;
}

/* Source: CoDUOMP.exe 0x004a6170..0x004a61c2.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004a6170_004a61c3.mcode.
 * Name and signature: exact same-module Mac symbol
 * AxisTransformVector(float const (*)[3], float, float, float, float *). The
 * Windows build carries axis in EAX and transformed in ECX. */
void AxisTransformVector(const axis_t axis, float x, float y, float z,
                         vec3_t transformed)
{
    /* 0x004a6170..0x004a61bf: each lane's products and sums stay on the x87
     * stack until the binary32 store. */
    transformed[0] = (float)(((long double)y * axis[1][0] + (long double)z * axis[2][0]) + (long double)x * axis[0][0]);
    transformed[1] = (float)(((long double)x * axis[0][1] + (long double)y * axis[1][1]) + (long double)z * axis[2][1]);
    transformed[2] = (float)(((long double)x * axis[0][2] + (long double)y * axis[1][2]) + (long double)z * axis[2][2]);
}
