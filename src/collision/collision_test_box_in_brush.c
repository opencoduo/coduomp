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

void CM_TestBoxInBrush(traceWork_t *tw, const collisionBrush_t *brush)
{
    const collisionBrushSide_t *side;
    int32_t sideCount;
    const cplane_t *plane;
    const float *offset;
    WIDE_FLOAT dist;
    WIDE_FLOAT t;
    WIDE_FLOAT d1;
    WIDE_FLOAT startp[3];
    int32_t i;

    if (tw->bounds[0][0] > brush->maxs[0]
        || tw->bounds[0][1] > brush->maxs[1]
        || tw->bounds[0][2] > brush->maxs[2]
        || brush->mins[0] > tw->bounds[1][0]
        || brush->mins[1] > tw->bounds[1][1]
        || brush->mins[2] > tw->bounds[1][2]) {
        return;
    }

    side = brush->nonAxialSides;
    sideCount = brush->nonAxialSideCount;

    if (tw->sphere.use) {
        while (sideCount) {
            plane = side->plane;
            dist = (WIDE_FLOAT)plane->dist + tw->sphere.radius;
            t = ((WIDE_FLOAT)plane->normal[1] * tw->sphere.offset[1] + (WIDE_FLOAT)plane->normal[0] * tw->sphere.offset[0])
                + (WIDE_FLOAT)plane->normal[2] * tw->sphere.offset[2];

            if (t > 0.0L) {
                for (i = 0; i < 3; i++) {
                    startp[i] = (WIDE_FLOAT)tw->start[i] - tw->sphere.offset[i];
                }
            } else {
                for (i = 0; i < 3; i++) {
                    startp[i] = (WIDE_FLOAT)tw->start[i] + tw->sphere.offset[i];
                }
            }

            d1 = (startp[0] * plane->normal[0] + startp[2] * plane->normal[2]) + startp[1] * plane->normal[1] - dist;
            if (d1 > 0.0L) {
                return;
            }

            sideCount--;
            side++;
        }
    } else {
        while (sideCount) {
            plane = side->plane;
            offset = tw->offsets[plane->signbits];
            dist = (WIDE_FLOAT)plane->dist
                - (((WIDE_FLOAT)offset[2] * plane->normal[2] + (WIDE_FLOAT)offset[0] * plane->normal[0])
                   + (WIDE_FLOAT)offset[1] * plane->normal[1]);
            d1 = ((WIDE_FLOAT)tw->start[1] * plane->normal[1] + (WIDE_FLOAT)tw->start[0] * plane->normal[0])
                + (WIDE_FLOAT)tw->start[2] * plane->normal[2] - dist;
            if (d1 > 0.0L) {
                return;
            }

            sideCount--;
            side++;
        }
    }

    tw->trace.allsolid = qtrue;
    tw->trace.startsolid = qtrue;
    tw->trace.fraction = 0.0f;
    tw->trace.contents = brush->contents;
}
