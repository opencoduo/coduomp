#include "collision_trace_entry.h"

#include "collision_brush_traces.h"
#include "collision_capsule_traces.h"
#include "collision_leaf_traces.h"
#include "collision_patch_dispatch.h"
#include "collision_patch_trace.h"
#include "collision_queries.h"
#include "collision_terrain_dispatch.h"
#include "collision_trace_bounds.h"
#include "collision_tree_traces.h"
#include "math/q_math.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern collisionBrush_t *cm_boxBrush;
extern collisionBrush_t *cm_brushes;
extern collisionTerrainPatch_t *cm_terrainPatches;
extern int32_t cm_checkcount;
extern int32_t cm_numBrushes;
extern int32_t cm_numTerrainPatches;

void *Com_Memset(void *destination, int value, size_t count);
float CM_TraceFloatAbs(float value);
/*
 * Complete collision trace entrypoint pair:
 *
 *   CoDUOMP.exe  CM_Trace      0x00427ed0..0x00428569
 *                CM_SightTrace 0x00429b20..0x0042a175
 *   coduo_lnxded CM_Trace      0x0805a9d5..0x0805b144
 *                CM_SightTrace 0x0805cd62..0x0805d458
 *
 * The same dispatch and result contracts are preserved. Platform bodies keep
 * their proven x87 expression graphs, spills, and cached-hit realization.
 */
/* Source: CoDUOMP.exe 0x00427ed0..0x00428569.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00427ed0_0042856a.mcode.
 * Name: exact same-module Mac symbol CM_Trace. Build the centered moving
 * trace record, derive its corner offsets and swept bounds, dispatch either
 * the stationary or moving collision path, and copy the final trace out. */
void CM_Trace(trace_t *trace, const vec3_t start, const vec3_t end, const vec3_t mins, const vec3_t maxs,
              int32_t modelHandle, int32_t contentMask, qboolean capsule, const cmTraceSphereRecord_t *sphere)
{
    const collisionModel_t *cmod;
    traceWork_t tw;
    WIDE_FLOAT deltaZRaw = 0.0L;
    WIDE_FLOAT offsetRaw;
    WIDE_FLOAT endRaw;
    WIDE_FLOAT deltaRaw;
    WIDE_FLOAT maxsSumRaw;
    float sphereOffset;
    int32_t i;

    cmod = CM_ClipHandleToModel(modelHandle);

    cm_checkcount++;
    Com_Memset(&tw, 0, sizeof(tw));
    tw.trace.fraction = trace->fraction;

    if (!mins) {
        mins = vec3_origin;
    }
    if (!maxs) {
        maxs = vec3_origin;
    }

    tw.contents = contentMask;

    for (i = 0; i < 3; i++) {
        /* 0x427f3f..0x427fed: the centered offset and end remain in
         * x87 precision while their float copies are written.  The delta
         * subtracts the rounded centered start from the retained end. */
        offsetRaw = ((WIDE_FLOAT)mins[i] + (WIDE_FLOAT)maxs[i]) * 0.5L;
        tw.mins[i] = (float)((WIDE_FLOAT)mins[i] - offsetRaw);
        tw.maxs[i] = (float)((WIDE_FLOAT)maxs[i] - offsetRaw);
        tw.start[i] = (float)((WIDE_FLOAT)start[i] + offsetRaw);

        endRaw = (WIDE_FLOAT)end[i] + offsetRaw;
        tw.end[i] = (float)endRaw;
        deltaRaw = endRaw - (WIDE_FLOAT)tw.start[i];
        tw.delta[i] = (float)deltaRaw;
        if (i == 2) {
            deltaZRaw = deltaRaw;
        }
    }
    /* 0x427fed..0x428009: only the Z delta remains live after its float
     * store; the Y and X terms are reloaded from their rounded copies. */
    tw.deltaLengthSquared = (float)(deltaZRaw * (WIDE_FLOAT)tw.delta[2] + (WIDE_FLOAT)tw.delta[1] * (WIDE_FLOAT)tw.delta[1]
                                    + (WIDE_FLOAT)tw.delta[0] * (WIDE_FLOAT)tw.delta[0]);

    if (sphere) {
        /* The original copies this complete 36-byte record as nine dwords.
         * A raw copy also permits transformed traces to leave the extents
         * unspecified: moving sphere traces replace them before use. */
        memcpy(&tw.sphere, &sphere->sphere, sizeof(tw.sphere));
        memcpy(tw.sphereExtents, sphere->extents, sizeof(tw.sphereExtents));
    } else {
        tw.sphere.use = capsule;
        tw.sphere.radius = tw.maxs[2] < tw.maxs[0] ? tw.maxs[2] : tw.maxs[0];
        tw.sphere.halfheight = tw.maxs[2];
        tw.sphere.offset[0] = 0.0f;
        tw.sphere.offset[1] = 0.0f;
        tw.sphere.offset[2] = tw.maxs[2] - tw.sphere.radius;
    }

    /* 0x428087..0x4280af leaves this raw sum on the x87 stack until the
     * moving-trace point test at 0x4283fd..0x428417. */
    maxsSumRaw = ((WIDE_FLOAT)tw.maxs[1] + (WIDE_FLOAT)tw.maxs[2]) + (WIDE_FLOAT)tw.maxs[0];
    tw.maxsSum = (float)maxsSumRaw;

    tw.offsets[0][0] = tw.mins[0];
    tw.offsets[0][1] = tw.mins[1];
    tw.offsets[0][2] = tw.mins[2];

    tw.offsets[1][0] = tw.maxs[0];
    tw.offsets[1][1] = tw.mins[1];
    tw.offsets[1][2] = tw.mins[2];

    tw.offsets[2][0] = tw.mins[0];
    tw.offsets[2][1] = tw.maxs[1];
    tw.offsets[2][2] = tw.mins[2];

    tw.offsets[3][0] = tw.maxs[0];
    tw.offsets[3][1] = tw.maxs[1];
    tw.offsets[3][2] = tw.mins[2];

    tw.offsets[4][0] = tw.mins[0];
    tw.offsets[4][1] = tw.mins[1];
    tw.offsets[4][2] = tw.maxs[2];

    tw.offsets[5][0] = tw.maxs[0];
    tw.offsets[5][1] = tw.mins[1];
    tw.offsets[5][2] = tw.maxs[2];

    tw.offsets[6][0] = tw.mins[0];
    tw.offsets[6][1] = tw.maxs[1];
    tw.offsets[6][2] = tw.maxs[2];

    tw.offsets[7][0] = tw.maxs[0];
    tw.offsets[7][1] = tw.maxs[1];
    tw.offsets[7][2] = tw.maxs[2];

    if (tw.sphere.use) {
        for (i = 0; i < 3; i++) {
            sphereOffset = fabsf(tw.sphere.offset[i]);
            /* 0x428194..0x428289: each bound keeps the offset sum or
             * difference in x87 precision until its single binary32 store. */
            if (tw.start[i] < tw.end[i]) {
                tw.bounds[0][i] = (float)(((WIDE_FLOAT)tw.start[i] - sphereOffset) - tw.sphere.radius);
                tw.bounds[1][i] = (float)(((WIDE_FLOAT)tw.end[i] + sphereOffset) + tw.sphere.radius);
            } else {
                tw.bounds[0][i] = (float)(((WIDE_FLOAT)tw.end[i] - sphereOffset) - tw.sphere.radius);
                tw.bounds[1][i] = (float)(((WIDE_FLOAT)tw.start[i] + sphereOffset) + tw.sphere.radius);
            }
        }
    } else {
        for (i = 0; i < 3; i++) {
            if (tw.start[i] < tw.end[i]) {
                tw.bounds[0][i] = tw.start[i] + tw.mins[i];
                tw.bounds[1][i] = tw.end[i] + tw.maxs[i];
            } else {
                tw.bounds[0][i] = tw.end[i] + tw.mins[i];
                tw.bounds[1][i] = tw.start[i] + tw.maxs[i];
            }
        }
    }

    if (start[0] == end[0] && start[1] == end[1] && start[2] == end[2]) {
        if (modelHandle != CM_WORLD_MODEL) {
            if (modelHandle == CM_TEMP_CAPSULE_MODEL_HANDLE) {
                if (cm_boxBrush->contents & contentMask) {
                    if (tw.sphere.use) {
                        CM_TestCapsuleInCapsule(&tw);
                    } else {
                        CM_TestBoundingBoxInCapsule(&tw);
                    }
                }
            } else {
                CM_TestInLeaf(&tw, &cmod->leaf);
            }
        } else {
            CM_PositionTest(&tw);
        }
    } else {
        tw.isPoint = maxsSumRaw == 0.0L;

        if (tw.sphere.use) {
            for (i = 0; i < 3; i++) {
                tw.sphereExtents[i] = tw.sphere.radius + fabsf(tw.sphere.offset[i]);
            }
        }

        if (modelHandle != CM_WORLD_MODEL) {
            if (modelHandle == CM_TEMP_CAPSULE_MODEL_HANDLE) {
                if (cm_boxBrush->contents & tw.contents) {
                    if (tw.sphere.use) {
                        CM_TraceCapsuleThroughCapsule(&tw);
                    } else {
                        CM_TraceBoundingBoxThroughCapsule(&tw);
                    }
                }
            } else {
                CM_TraceThroughLeaf(&tw, &cmod->leaf);
            }
        } else {
            CM_TraceThroughTree(&tw, 0, 0.0f, tw.trace.fraction, tw.start, tw.end);
        }
    }

    /* 0x428505..0x428556: the delta-fraction product stays in x87
     * precision through the start addition and endpoint store. */
    for (i = 0; i < 3; i++) {
        tw.trace.endpos[i] = (float)((WIDE_FLOAT)tw.delta[i] * tw.trace.fraction + start[i]);
    }
    *trace = tw.trace;
}

/* Source: CoDUOMP.exe 0x00429b20..0x0042a175.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00429b20_0042a176.mcode.
 * Name: exact same-module Mac symbol CM_SightTrace. Build the centered
 * sight-work record, optionally recheck a prior encoded hit, and dispatch
 * world, inline-model, or temporary-capsule collision. */
int32_t CM_SightTrace(
    int32_t oldHitNum,
    const vec3_t start, const vec3_t end,
    const vec3_t mins, const vec3_t maxs,
    int32_t modelHandle, const vec3_t origin,
    int32_t contentMask, qboolean capsule,
    const cmTraceSphereRecord_t *sphere)
{
    (void)origin;

    const collisionModel_t *const
        collisionModel =
            CM_ClipHandleToModel(modelHandle);
    traceWork_t traceWork;
    WIDE_FLOAT deltaZRaw = 0.0L;

    cm_checkcount++;
    Com_Memset(
        &traceWork, 0, sizeof(traceWork));
    traceWork.trace.fraction = 1.0f;

    const float *const traceMins =
        mins != NULL ? mins : vec3_origin;
    const float *const traceMaxs =
        maxs != NULL ? maxs : vec3_origin;
    traceWork.contents = contentMask;

    for (int32_t axis = 0; axis < 3;
         ++axis) {
        /* 0x429b81..0x429c38 mirrors CM_Trace: the centering offset and
         * centered end remain wide while their float copies are stored. */
        const WIDE_FLOAT offsetRaw =
            ((WIDE_FLOAT)traceMins[axis] +
             (WIDE_FLOAT)traceMaxs[axis]) *
            0.5L;
        traceWork.mins[axis] = (float)(
            (WIDE_FLOAT)traceMins[axis] - offsetRaw);
        traceWork.maxs[axis] = (float)(
            (WIDE_FLOAT)traceMaxs[axis] - offsetRaw);
        traceWork.start[axis] = (float)(
            (WIDE_FLOAT)start[axis] + offsetRaw);
        const WIDE_FLOAT endRaw =
            (WIDE_FLOAT)end[axis] + offsetRaw;
        traceWork.end[axis] = (float)endRaw;
        const WIDE_FLOAT deltaRaw =
            endRaw - (WIDE_FLOAT)traceWork.start[axis];
        traceWork.delta[axis] = (float)deltaRaw;
        if (axis == 2)
            deltaZRaw = deltaRaw;
    }
    traceWork.deltaLengthSquared = (float)(
        deltaZRaw * (WIDE_FLOAT)traceWork.delta[2] +
        (WIDE_FLOAT)traceWork.delta[1] *
            (WIDE_FLOAT)traceWork.delta[1] +
        (WIDE_FLOAT)traceWork.delta[0] *
            (WIDE_FLOAT)traceWork.delta[0]);

    if (sphere != NULL) {
        memcpy(
            &traceWork.sphere,
            &sphere->sphere,
            sizeof(traceWork.sphere));
        memcpy(
            traceWork.sphereExtents,
            sphere->extents,
            sizeof(traceWork.sphereExtents));
    } else {
        traceWork.sphere.use = capsule;
        traceWork.sphere.radius =
            traceWork.maxs[2] <
                    traceWork.maxs[0]
                ? traceWork.maxs[2]
                : traceWork.maxs[0];
        traceWork.sphere.halfheight =
            traceWork.maxs[2];
        traceWork.sphere.offset[0] = 0.0f;
        traceWork.sphere.offset[1] = 0.0f;
        traceWork.sphere.offset[2] =
            traceWork.maxs[2] -
            traceWork.sphere.radius;
    }

    const WIDE_FLOAT maxsSumRaw =
        ((WIDE_FLOAT)traceWork.maxs[1] +
         (WIDE_FLOAT)traceWork.maxs[2]) +
        (WIDE_FLOAT)traceWork.maxs[0];
    traceWork.maxsSum = (float)maxsSumRaw;

    traceWork.offsets[0][0] =
        traceWork.mins[0];
    traceWork.offsets[0][1] =
        traceWork.mins[1];
    traceWork.offsets[0][2] =
        traceWork.mins[2];
    traceWork.offsets[1][0] =
        traceWork.maxs[0];
    traceWork.offsets[1][1] =
        traceWork.mins[1];
    traceWork.offsets[1][2] =
        traceWork.mins[2];
    traceWork.offsets[2][0] =
        traceWork.mins[0];
    traceWork.offsets[2][1] =
        traceWork.maxs[1];
    traceWork.offsets[2][2] =
        traceWork.mins[2];
    traceWork.offsets[3][0] =
        traceWork.maxs[0];
    traceWork.offsets[3][1] =
        traceWork.maxs[1];
    traceWork.offsets[3][2] =
        traceWork.mins[2];
    traceWork.offsets[4][0] =
        traceWork.mins[0];
    traceWork.offsets[4][1] =
        traceWork.mins[1];
    traceWork.offsets[4][2] =
        traceWork.maxs[2];
    traceWork.offsets[5][0] =
        traceWork.maxs[0];
    traceWork.offsets[5][1] =
        traceWork.mins[1];
    traceWork.offsets[5][2] =
        traceWork.maxs[2];
    traceWork.offsets[6][0] =
        traceWork.mins[0];
    traceWork.offsets[6][1] =
        traceWork.maxs[1];
    traceWork.offsets[6][2] =
        traceWork.maxs[2];
    traceWork.offsets[7][0] =
        traceWork.maxs[0];
    traceWork.offsets[7][1] =
        traceWork.maxs[1];
    traceWork.offsets[7][2] =
        traceWork.maxs[2];

    if (traceWork.sphere.use != qfalse) {
        for (int32_t axis = 0; axis < 3;
             ++axis) {
            const float sphereOffset =
                fabsf(
                    traceWork.sphere
                        .offset[axis]);
            /* 0x429ddf..0x429eec: each bound keeps the offset sum or
             * difference in x87 precision until its single binary32 store. */
            if (traceWork.start[axis] <
                traceWork.end[axis]) {
                traceWork.bounds[0][axis] = (float)(((WIDE_FLOAT)traceWork.start[axis] - sphereOffset) - traceWork.sphere.radius);
                traceWork.bounds[1][axis] = (float)(((WIDE_FLOAT)traceWork.end[axis] + sphereOffset) + traceWork.sphere.radius);
            } else {
                traceWork.bounds[0][axis] = (float)(((WIDE_FLOAT)traceWork.end[axis] - sphereOffset) - traceWork.sphere.radius);
                traceWork.bounds[1][axis] = (float)(((WIDE_FLOAT)traceWork.start[axis] + sphereOffset) + traceWork.sphere.radius);
            }
        }
    } else {
        for (int32_t axis = 0; axis < 3;
             ++axis) {
            if (traceWork.start[axis] <
                traceWork.end[axis]) {
                traceWork.bounds[0][axis] =
                    traceWork.start[axis] +
                    traceWork.mins[axis];
                traceWork.bounds[1][axis] =
                    traceWork.end[axis] +
                    traceWork.maxs[axis];
            } else {
                traceWork.bounds[0][axis] =
                    traceWork.end[axis] +
                    traceWork.mins[axis];
                traceWork.bounds[1][axis] =
                    traceWork.start[axis] +
                    traceWork.maxs[axis];
            }
        }
    }

    traceWork.isPoint = maxsSumRaw == 0.0L;
    if (traceWork.sphere.use != qfalse) {
        for (int32_t axis = 0; axis < 3;
             ++axis) {
            traceWork.sphereExtents[axis] =
                traceWork.sphere.radius +
                fabsf(
                    traceWork.sphere
                        .offset[axis]);
        }
    }

    if (modelHandle != CM_WORLD_MODEL) {
        if (modelHandle ==
            CM_TEMP_CAPSULE_MODEL_HANDLE) {
            if ((cm_boxBrush->contents &
                 traceWork.contents) == 0) {
                return 0;
            }
            if (traceWork.sphere.use !=
                qfalse) {
                return
                    CM_SightTraceCapsuleThroughCapsule(
                        &traceWork);
            }
            return
                CM_SightTraceBoundingBoxThroughCapsule(
                    &traceWork);
        }

        return CM_SightTraceThroughLeaf(
            &traceWork,
            &collisionModel->leaf);
    }

    int32_t sightHit = 0;
    if (oldHitNum > 0) {
        const int32_t hitIndex =
            oldHitNum - 1;
        if (hitIndex < cm_numBrushes) {
            sightHit =
                CM_SightTraceThroughBrush(
                    &traceWork,
                    &cm_brushes[hitIndex]);
        } else {
            const int32_t terrainPatchIndex =
                hitIndex - cm_numBrushes;
            if (terrainPatchIndex <
                cm_numTerrainPatches) {
                collisionTerrainPatch_t *const
                    terrainPatch =
                        &cm_terrainPatches[
                            terrainPatchIndex];
                /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
                if (CM_TraceWorkIntersectsBounds(
                        &traceWork,
                        terrainPatch->bounds[0],
                        terrainPatch->bounds[1]) ==
                    qfalse) {
                    return qtrue;
                }

                if (terrainPatch->curveCollide !=
                    NULL) {
                    sightHit =
                        CM_SightTraceThroughPatchCollide(
                            &traceWork,
                            terrainPatch
                                ->curveCollide);
                } else {
                    sightHit =
                        CM_SightTraceThroughTerrainCollide(
                            &traceWork,
                            terrainPatch
                                ->terrainCollide);
                }
            }
        }
    }

    if (sightHit != 0)
        return sightHit;

    return CM_SightTraceThroughTree(
        &traceWork, 0, 0.0f, 1.0f,
        traceWork.start, traceWork.end);
}
