#include "collision_brush_traces.h"


/*
 * Complete position-versus-brush primitive:
 *
 *   CoDUOMP.exe  0x00426000..0x004261bb
 *   coduo_lnxded 0x08057fe3..0x080582c7
 *
 * Bounds, plane selection, side traversal, and result stores agree.  Windows
 * retains its non-axial plane expressions in x87 registers; Linux stores the
 * intermediate plane distance, offset, test point, and final distance as
 * binary32.  The complete platform bodies preserve those proven spill points.
 */

void CM_TestBoxInBrush(
    traceWork_t *traceWork,
    const collisionBrush_t *brush)
{
    for (int32_t axis = 0; axis < 3; ++axis) {
        if (traceWork->bounds[0][axis] >
            brush->maxs[axis]) {
            return;
        }
    }
    for (int32_t axis = 0; axis < 3; ++axis) {
        if (brush->mins[axis] >
            traceWork->bounds[1][axis]) {
            return;
        }
    }

    const collisionBrushSide_t *side = brush->nonAxialSides;
    int32_t sideCount = brush->nonAxialSideCount;

    if (traceWork->sphere.use != qfalse) {
        while (sideCount != 0) {
            const cplane_t *const plane = side->plane;
            const WIDE_FLOAT planeDistRaw =
                (WIDE_FLOAT)plane->dist +
                traceWork->sphere.radius;
            const WIDE_FLOAT sphereOffsetRaw =
                ((WIDE_FLOAT)plane->normal[1] *
                     traceWork->sphere.offset[1] +
                 (WIDE_FLOAT)plane->normal[0] *
                     traceWork->sphere.offset[0]) +
                (WIDE_FLOAT)plane->normal[2] *
                    traceWork->sphere.offset[2];
            WIDE_FLOAT testPoint[3];

            if (sphereOffsetRaw > 0.0L) {
                for (int32_t axis = 0;
                     axis < 3;
                     ++axis) {
                    testPoint[axis] =
                        (WIDE_FLOAT)traceWork->start[axis] -
                        traceWork->sphere.offset[axis];
                }
            } else {
                for (int32_t axis = 0;
                     axis < 3;
                     ++axis) {
                    testPoint[axis] =
                        (WIDE_FLOAT)traceWork->start[axis] +
                        traceWork->sphere.offset[axis];
                }
            }

            const WIDE_FLOAT distanceRaw =
                (testPoint[0] * plane->normal[0] +
                 testPoint[2] * plane->normal[2]) +
                testPoint[1] * plane->normal[1] -
                planeDistRaw;
            if (distanceRaw > 0.0L)
                return;

            ++side;
            --sideCount;
        }
    } else {
        while (sideCount != 0) {
            const cplane_t *const plane = side->plane;
            const float *const offset =
                traceWork->offsets[plane->signbits];
            const WIDE_FLOAT planeDistRaw =
                (WIDE_FLOAT)plane->dist -
                (((WIDE_FLOAT)offset[2] *
                      plane->normal[2] +
                  (WIDE_FLOAT)offset[0] *
                      plane->normal[0]) +
                 (WIDE_FLOAT)offset[1] *
                     plane->normal[1]);
            const WIDE_FLOAT distanceRaw =
                ((WIDE_FLOAT)traceWork->start[1] *
                     plane->normal[1] +
                 (WIDE_FLOAT)traceWork->start[0] *
                     plane->normal[0]) +
                (WIDE_FLOAT)traceWork->start[2] *
                    plane->normal[2] -
                planeDistRaw;
            if (distanceRaw > 0.0L)
                return;

            ++side;
            --sideCount;
        }
    }

    traceWork->trace.allsolid = qtrue;
    traceWork->trace.startsolid = qtrue;
    traceWork->trace.fraction = 0.0f;
    traceWork->trace.contents = brush->contents;
}
