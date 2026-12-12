#include "collision_geometry.h"


#include <math.h>
#include <stdint.h>
#include <string.h>


enum {
    CM_VECTOR_AXIS_COUNT = 3
};

#define CM_FAST_INV_SQRT_MAGIC UINT32_C(0x5f3759df)
#define CM_FLOAT_SIGN_BIT UINT32_C(0x80000000)

/*
 * Complete collision projection/distance cluster:
 *
 *   CoDUOMP.exe   0x00425e20..0x00425ff8
 *   coduo_lnxded  0x08057c66..0x08057fe2
 *
 * The signatures and geometric decisions agree.  The whole-function bodies
 * below preserve genuine compiler/platform differences in x87 operation
 * order and binary32 spill points.
 */

/* Windows retains all three point-line deltas in x87 registers and recomputes
 * the dot product as (Z+Y)+X for each output lane. */
void CM_ProjectPointOntoLine(const vec3_t point, const vec3_t linePoint,
                             const vec3_t lineDirection, vec3_t projected)
{
    const WIDE_FLOAT deltaX =
        (WIDE_FLOAT)point[0] - (WIDE_FLOAT)linePoint[0];
    const WIDE_FLOAT deltaY =
        (WIDE_FLOAT)point[1] - (WIDE_FLOAT)linePoint[1];
    const WIDE_FLOAT deltaZ =
        (WIDE_FLOAT)point[2] - (WIDE_FLOAT)linePoint[2];

    for (int32_t axis = 0; axis < CM_VECTOR_AXIS_COUNT; ++axis) {
        const WIDE_FLOAT dot =
            (deltaZ * (WIDE_FLOAT)lineDirection[2] +
             deltaY * (WIDE_FLOAT)lineDirection[1]) +
            deltaX * (WIDE_FLOAT)lineDirection[0];
        projected[axis] = (float)(
            dot * (WIDE_FLOAT)lineDirection[axis] +
            (WIDE_FLOAT)linePoint[axis]);
    }
}

/* The endpoint scan and strict nearest-endpoint choice agree.  Windows keeps
 * the selected point deltas and (Z+Y)+X squared sum live through return. */
WIDE_FLOAT CM_DistanceSquaredPointToSegment(const vec3_t point,
                                             const vec3_t start,
                                             const vec3_t end,
                                             const vec3_t direction)
{
    vec3_t projected;
    CM_ProjectPointOntoLine(point, start, direction, projected);

    int32_t axis;
    for (axis = 0;
         axis < CM_VECTOR_AXIS_COUNT &&
         !(projected[axis] > start[axis] &&
           projected[axis] > end[axis]) &&
         !(start[axis] > projected[axis] &&
           end[axis] > projected[axis]);
         ++axis) {
    }

    const float *endpoint;
    if (axis < CM_VECTOR_AXIS_COUNT) {
        endpoint =
            fabsl((WIDE_FLOAT)projected[axis] -
                  (WIDE_FLOAT)start[axis]) <
                    fabsl((WIDE_FLOAT)projected[axis] -
                          (WIDE_FLOAT)end[axis])
                ? start
                : end;
    } else {
        endpoint = projected;
    }

    const WIDE_FLOAT deltaX =
        (WIDE_FLOAT)point[0] - (WIDE_FLOAT)endpoint[0];
    const WIDE_FLOAT deltaY =
        (WIDE_FLOAT)point[1] - (WIDE_FLOAT)endpoint[1];
    const WIDE_FLOAT deltaZ =
        (WIDE_FLOAT)point[2] - (WIDE_FLOAT)endpoint[2];
    return (deltaZ * deltaZ + deltaY * deltaY) + deltaX * deltaX;
}

WIDE_FLOAT CM_DistanceSquared(const vec3_t start, const vec3_t end)
{
    const WIDE_FLOAT deltaX =
        (WIDE_FLOAT)end[0] - (WIDE_FLOAT)start[0];
    const WIDE_FLOAT deltaY =
        (WIDE_FLOAT)end[1] - (WIDE_FLOAT)start[1];
    const WIDE_FLOAT deltaZ =
        (WIDE_FLOAT)end[2] - (WIDE_FLOAT)start[2];
    return (deltaZ * deltaZ + deltaY * deltaY) + deltaX * deltaX;
}

/* Both binaries use the signed shift form of the 0x5f3759df seed.  Windows
 * 0x00425fb0..0x00425ff5 keeps value*0.5 and both Newton results live on the
 * x87 stack, forming each step as y * (1.5 - (y*y) * half).  Linux spills the
 * half-value and both Newton results as binary32. */
WIDE_FLOAT CM_FastSqrt(float value)
{
    uint32_t bits;
    float inverseRoot;
    memcpy(&bits, &value, sizeof(bits));
    bits = CM_FAST_INV_SQRT_MAGIC -
           ((bits >> 1) | (bits & CM_FLOAT_SIGN_BIT));
    memcpy(&inverseRoot, &bits, sizeof(inverseRoot));

    const WIDE_FLOAT half = (WIDE_FLOAT)value * 0.5L;
    const WIDE_FLOAT seed = (WIDE_FLOAT)inverseRoot;
    const WIDE_FLOAT first = seed * (1.5L - (seed * seed) * half);
    const WIDE_FLOAT refined = first * (1.5L - (first * first) * half);
    return (WIDE_FLOAT)value * refined;
}

#undef CM_FLOAT_SIGN_BIT
#undef CM_FAST_INV_SQRT_MAGIC
