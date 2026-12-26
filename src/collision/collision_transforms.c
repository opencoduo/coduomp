#include "collision_geometry.h"

#include "math/q_math.h"

#include <stdint.h>


/*
 * Complete collision-local rotation helper cluster:
 *
 *   RotatePoint          CoDUOMP.exe 0x00425d70, coduo_lnxded 0x08057b18
 *   TransposeMatrix      CoDUOMP.exe 0x00425dc0, coduo_lnxded 0x08057bbf
 *   CreateRotationMatrix CoDUOMP.exe 0x00425df0, coduo_lnxded 0x08057c2a
 *
 * CreateRotationMatrix and TransposeMatrix have common source behavior.
 * RotatePoint retains the genuine per-platform x87 graph below.
 */

void CreateRotationMatrix(const vec3_t angles, axis_t matrix)
{
    AngleVectors(angles, matrix[0], matrix[1], matrix[2]);
    VectorInverse(matrix[1]);
}

void RotatePoint(vec3_t point, const axis_t matrix)
{
    vec3_t tvec;

    tvec[0] = point[0];
    tvec[1] = point[1];
    tvec[2] = point[2];
    point[0] = (float)(((WIDE_FLOAT)tvec[2] * (WIDE_FLOAT)matrix[0][2] + (WIDE_FLOAT)tvec[1] * (WIDE_FLOAT)matrix[0][1])
                       + (WIDE_FLOAT)tvec[0] * (WIDE_FLOAT)matrix[0][0]);
    point[1] = (float)(((WIDE_FLOAT)tvec[2] * (WIDE_FLOAT)matrix[1][2] + (WIDE_FLOAT)tvec[1] * (WIDE_FLOAT)matrix[1][1])
                       + (WIDE_FLOAT)tvec[0] * (WIDE_FLOAT)matrix[1][0]);
    point[2] = (float)(((WIDE_FLOAT)tvec[2] * (WIDE_FLOAT)matrix[2][2] + (WIDE_FLOAT)tvec[1] * (WIDE_FLOAT)matrix[2][1])
                       + (WIDE_FLOAT)tvec[0] * (WIDE_FLOAT)matrix[2][0]);
}

void TransposeMatrix(const axis_t matrix, axis_t transpose)
{
    int32_t i, j;

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            transpose[i][j] = matrix[j][i];
        }
    }
}
