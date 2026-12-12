#include "q_math.h"



/*
 * Complete XSurface affine-transform cluster.
 *
 * The Windows client bodies are CoDUOMP.exe 0x0049e8e0..0x0049ea36.
 * The Linux dedicated bodies are coduo_lnxded 0x080c5086..0x080c5337.
 * They share signatures, DObjSkelMat layout, output-store order, and the same
 * transformations.  Windows uses compiler-selected lane-specific x87 fold
 * orders under PC=53; Linux folds every dot product in X,Y,Z order under
 * PC=64.  The complete platform bodies preserve that genuine arithmetic
 * distinction.  Each lane is stored to binary32 before the next lane starts.
 */


void XSurfaceTransformPoint43(const vec3_t point,
                              const DObjSkelMat *matrix,
                              vec3_t out)
{
    out[0] = (float)(
        (((WIDE_FLOAT)point[2] * matrix->axis[2][0] +
          (WIDE_FLOAT)point[1] * matrix->axis[1][0]) +
         (WIDE_FLOAT)point[0] * matrix->axis[0][0]) +
        (WIDE_FLOAT)matrix->origin[0]);
    out[1] = (float)(
        (((WIDE_FLOAT)point[0] * matrix->axis[0][1] +
          (WIDE_FLOAT)point[2] * matrix->axis[2][1]) +
         (WIDE_FLOAT)point[1] * matrix->axis[1][1]) +
        (WIDE_FLOAT)matrix->origin[1]);
    out[2] = (float)(
        (((WIDE_FLOAT)point[0] * matrix->axis[0][2] +
          (WIDE_FLOAT)point[2] * matrix->axis[2][2]) +
         (WIDE_FLOAT)point[1] * matrix->axis[1][2]) +
        (WIDE_FLOAT)matrix->origin[2]);
}

void XSurfaceAccumulateWeightedPoint43(
    const vec3_t point, float weight,
    const DObjSkelMat *matrix, vec3_t out)
{
    out[0] = (float)((
        (((WIDE_FLOAT)point[1] * matrix->axis[1][0] +
          (WIDE_FLOAT)point[2] * matrix->axis[2][0]) +
         (WIDE_FLOAT)point[0] * matrix->axis[0][0]) +
        (WIDE_FLOAT)matrix->origin[0]) * (WIDE_FLOAT)weight +
        (WIDE_FLOAT)out[0]);
    out[1] = (float)((
        (((WIDE_FLOAT)point[1] * matrix->axis[1][1] +
          (WIDE_FLOAT)point[2] * matrix->axis[2][1]) +
         (WIDE_FLOAT)point[0] * matrix->axis[0][1]) +
        (WIDE_FLOAT)matrix->origin[1]) * (WIDE_FLOAT)weight +
        (WIDE_FLOAT)out[1]);
    out[2] = (float)((
        (((WIDE_FLOAT)point[1] * matrix->axis[1][2] +
          (WIDE_FLOAT)point[2] * matrix->axis[2][2]) +
         (WIDE_FLOAT)point[0] * matrix->axis[0][2]) +
        (WIDE_FLOAT)matrix->origin[2]) * (WIDE_FLOAT)weight +
        (WIDE_FLOAT)out[2]);
}

void XSurfaceTransformNormal43(const vec3_t normal,
                               const DObjSkelMat *matrix,
                               vec3_t out)
{
    out[0] = (float)(
        ((WIDE_FLOAT)normal[2] * matrix->axis[2][0] +
         (WIDE_FLOAT)normal[1] * matrix->axis[1][0]) +
        (WIDE_FLOAT)normal[0] * matrix->axis[0][0]);
    out[1] = (float)(
        ((WIDE_FLOAT)normal[0] * matrix->axis[0][1] +
         (WIDE_FLOAT)normal[2] * matrix->axis[2][1]) +
        (WIDE_FLOAT)normal[1] * matrix->axis[1][1]);
    out[2] = (float)(
        ((WIDE_FLOAT)normal[0] * matrix->axis[0][2] +
         (WIDE_FLOAT)normal[2] * matrix->axis[2][2]) +
        (WIDE_FLOAT)normal[1] * matrix->axis[1][2]);
}

void XSurfaceTransformVectorRows43(
    const vec3_t vector, const DObjSkelMat *matrix,
    vec3_t out)
{
    out[0] = (float)(
        ((WIDE_FLOAT)vector[1] * matrix->axis[0][1] +
         (WIDE_FLOAT)vector[2] * matrix->axis[0][2]) +
        (WIDE_FLOAT)vector[0] * matrix->axis[0][0]);
    out[1] = (float)(
        ((WIDE_FLOAT)vector[0] * matrix->axis[1][0] +
         (WIDE_FLOAT)vector[1] * matrix->axis[1][1]) +
        (WIDE_FLOAT)vector[2] * matrix->axis[1][2]);
    out[2] = (float)(
        ((WIDE_FLOAT)vector[0] * matrix->axis[2][0] +
         (WIDE_FLOAT)vector[1] * matrix->axis[2][1]) +
        (WIDE_FLOAT)vector[2] * matrix->axis[2][2]);
}
