#include "collision_point_contents.h"

#include "qcommon/collision_map_types.h"
#include "collision_queries.h"
#include "math/q_math.h"

#include <stdint.h>


extern collisionLeaf_t *cm_leafs;
extern int32_t *cm_leafbrushes;
extern collisionBrush_t *cm_brushes;

/*
 * Complete shared point-contents subsystem:
 *
 *   CoDUOMP.exe   CM_PointContents            0x00425970
 *                 CM_TransformedPointContents 0x00425a60
 *   coduo_lnxded  CM_PointContents            0x080575a9
 *                 CM_TransformedPointContents 0x0805772b
 *
 * Both targets select the same leaves, brushes, planes, and contents bits.
 * The Windows expressions retain the genuine x87 order difference:
 * Windows evaluates the plane and forward dot products as (Z+Y)+X, while Linux
 * evaluates them as (X+Y)+Z.  Every transformed coordinate is stored to binary32 before
 * CM_PointContents consumes it.
 */

int32_t CM_PointContents(const vec3_t p, int32_t model)
{
    int32_t i, k;
    const collisionLeaf_t *leaf;
    const collisionBrush_t *b;
    const collisionBrushSide_t *side;
    const cplane_t *plane;
    WIDE_FLOAT distance;
    int32_t contents;

    if (model != CM_WORLD_MODEL) {
        leaf = &CM_ClipHandleToModel(model)->leaf;
    } else {
        leaf = &cm_leafs[CM_PointLeafnum(p)];
    }

    contents = 0;
    for (k = 0; k < (int32_t)leaf->numLeafBrushes; k++) {
        b = &cm_brushes[cm_leafbrushes[leaf->firstLeafBrush + k]];

        for (i = 0; i < 3; i++) {
            if (p[i] < b->mins[i] || b->maxs[i] < p[i]) {
                goto nextBrush;
            }
        }

        side = b->nonAxialSides;
        for (i = b->nonAxialSideCount; i; i--, side++) {
            plane = side->plane;
            distance = ((WIDE_FLOAT)plane->normal[2] * (WIDE_FLOAT)p[2] + (WIDE_FLOAT)plane->normal[1] * (WIDE_FLOAT)p[1])
                + (WIDE_FLOAT)plane->normal[0] * (WIDE_FLOAT)p[0];
            if (distance > (WIDE_FLOAT)plane->dist) {
                goto nextBrush;
            }
        }

        contents |= b->contents;
nextBrush:
        ;
    }

    return contents;
}

int32_t CM_TransformedPointContents(const vec3_t point, int32_t modelHandle,
                                    const vec3_t origin, const vec3_t angles)
{
    vec3_t transformed = {
        point[0] - origin[0],
        point[1] - origin[1],
        point[2] - origin[2]
    };

    if (modelHandle != CM_TEMP_BOX_MODEL_HANDLE &&
        (angles[0] != 0.0f || angles[1] != 0.0f || angles[2] != 0.0f)) {
        vec3_t forward;
        vec3_t right;
        vec3_t up;
        const vec3_t translated = {
            transformed[0], transformed[1], transformed[2]
        };

        AngleVectors(angles, forward, right, up);

        transformed[0] = (float)(
            ((WIDE_FLOAT)translated[2] * (WIDE_FLOAT)forward[2] +
             (WIDE_FLOAT)translated[1] * (WIDE_FLOAT)forward[1]) +
            (WIDE_FLOAT)translated[0] * (WIDE_FLOAT)forward[0]);
        /* Windows 0x00425b04..0x00425b3c sums the right lane as (X+Z)+Y
         * and the up lane as (Y+X)+Z; only the forward lane is (Z+Y)+X. */
        transformed[1] = (float)-(
            ((WIDE_FLOAT)translated[0] * (WIDE_FLOAT)right[0] +
             (WIDE_FLOAT)translated[2] * (WIDE_FLOAT)right[2]) +
            (WIDE_FLOAT)translated[1] * (WIDE_FLOAT)right[1]);
        transformed[2] = (float)(
            ((WIDE_FLOAT)translated[1] * (WIDE_FLOAT)up[1] +
             (WIDE_FLOAT)translated[0] * (WIDE_FLOAT)up[0]) +
            (WIDE_FLOAT)translated[2] * (WIDE_FLOAT)up[2]);
    }

    return CM_PointContents(transformed, modelHandle);
}
