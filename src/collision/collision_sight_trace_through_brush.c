#include "collision_brush_traces.h"

extern collisionBrush_t *cm_brushes;


/*
 * Complete sight-segment brush clipping primitive:
 *
 *   CoDUOMP.exe  0x00428ae0..0x00428ffc
 *   coduo_lnxded 0x0805b67d..0x0805bdac
 *
 * The interval decisions and one-based brush result agree.  Windows retains
 * selected end distances and quotient comparisons at PC=53; Linux stores the
 * corresponding values as binary32 under PC=64.
 */

int32_t CM_SightTraceThroughBrush(
    const traceWork_t *traceWork,
    const collisionBrush_t *brush)
{
    float enterFraction = 0.0f;
    float leaveFraction = 1.0f;
    float sign = -1.0f;
    const float *brushBounds = brush->mins;
    qboolean maxsPass = qfalse;

    if (traceWork->sphere.use != qfalse) {
        for (;;) {
            for (int32_t axis = 0;
                 axis < 3; ++axis) {
                /* 0x428b30..0x428b3f: the bound difference and signed
                 * product stay wide until this binary32 store. */
                const float startDistance = (float)(
                    ((WIDE_FLOAT)traceWork->start[axis] -
                     brushBounds[axis]) *
                        sign -
                    traceWork->sphereExtents[axis]);
                const WIDE_FLOAT endDistanceRaw =
                    ((WIDE_FLOAT)traceWork->end[axis] -
                     brushBounds[axis]) *
                        sign -
                    traceWork->sphereExtents[axis];

                if (startDistance > 0.0f) {
                    const float fractionDelta = (float)(
                        (WIDE_FLOAT)startDistance -
                        endDistanceRaw);
                    if (endDistanceRaw > 0.0L)
                        return 0;

                    /* 0x428b7a, 0x428d42, 0x428e1c and 0x428f55 compare the
                     * enter product without a binary32 store. */
                    if ((WIDE_FLOAT)enterFraction *
                            fractionDelta <
                        startDistance) {
                        const WIDE_FLOAT enterCandidate =
                            (WIDE_FLOAT)startDistance /
                            (WIDE_FLOAT)fractionDelta;
                        enterFraction = (float)enterCandidate;
                        if ((WIDE_FLOAT)leaveFraction <=
                            enterCandidate) {
                            return 0;
                        }
                    }
                } else if (endDistanceRaw > 0.0L) {
                    const WIDE_FLOAT
                        fractionDeltaRaw =
                            (WIDE_FLOAT)startDistance -
                            endDistanceRaw;
                    if ((WIDE_FLOAT)leaveFraction *
                            fractionDeltaRaw <
                        startDistance) {
                        leaveFraction = (float)(
                            (WIDE_FLOAT)startDistance /
                            fractionDeltaRaw);
                        if (leaveFraction <=
                            enterFraction) {
                            return 0;
                        }
                    }
                }
            }

            if (maxsPass != qfalse)
                break;
            sign = 1.0f;
            brushBounds = brush->maxs;
            maxsPass = qtrue;
        }

        const collisionBrushSide_t *side =
            brush->nonAxialSides;
        for (int32_t sideCount =
                 brush->nonAxialSideCount;
             sideCount != 0;
             --sideCount, ++side) {
            const cplane_t *const plane =
                side->plane;
            const WIDE_FLOAT planeDistanceRaw =
                (WIDE_FLOAT)plane->dist +
                traceWork->sphere.radius;
            const WIDE_FLOAT sphereOffsetRaw =
                ((WIDE_FLOAT)plane->normal[0] *
                      traceWork->sphere.offset[0] +
                  (WIDE_FLOAT)plane->normal[1] *
                      traceWork->sphere.offset[1]) +
                (WIDE_FLOAT)plane->normal[2] *
                    traceWork->sphere.offset[2];
            WIDE_FLOAT localStart[3];
            vec3_t localEnd;

            if (sphereOffsetRaw > 0.0L) {
                for (int32_t axis = 0;
                     axis < 3; ++axis) {
                    localStart[axis] =
                        (WIDE_FLOAT)traceWork->start[axis] -
                        traceWork->sphere
                            .offset[axis];
                    localEnd[axis] =
                        traceWork->end[axis] -
                        traceWork->sphere
                            .offset[axis];
                }
            } else {
                for (int32_t axis = 0;
                     axis < 3; ++axis) {
                    localStart[axis] =
                        (WIDE_FLOAT)traceWork->start[axis] +
                        traceWork->sphere
                            .offset[axis];
                    localEnd[axis] =
                        traceWork->end[axis] +
                        traceWork->sphere
                            .offset[axis];
                }
            }

            const float startDistance = (float)(
                (localStart[0] *
                      plane->normal[0] +
                 localStart[2] *
                      plane->normal[2]) +
                localStart[1] *
                    plane->normal[1] -
                planeDistanceRaw);
            const WIDE_FLOAT endDistanceRaw =
                ((WIDE_FLOAT)localEnd[0] *
                      plane->normal[0] +
                 (WIDE_FLOAT)localEnd[2] *
                      plane->normal[2]) +
                (WIDE_FLOAT)localEnd[1] *
                    plane->normal[1] -
                planeDistanceRaw;

            if (startDistance > 0.0f) {
                const float fractionDelta = (float)(
                    (WIDE_FLOAT)startDistance -
                    endDistanceRaw);
                if (endDistanceRaw > 0.0L)
                    return 0;

                if ((WIDE_FLOAT)enterFraction *
                        fractionDelta <
                    startDistance) {
                    const WIDE_FLOAT enterCandidate =
                        (WIDE_FLOAT)startDistance /
                        (WIDE_FLOAT)fractionDelta;
                    enterFraction = (float)enterCandidate;
                    if ((WIDE_FLOAT)leaveFraction <=
                        enterCandidate) {
                        return 0;
                    }
                }
            } else if (endDistanceRaw > 0.0L) {
                const WIDE_FLOAT fractionDeltaRaw =
                    (WIDE_FLOAT)startDistance -
                    endDistanceRaw;
                if ((WIDE_FLOAT)leaveFraction *
                        fractionDeltaRaw <
                    startDistance) {
                    leaveFraction = (float)(
                        (WIDE_FLOAT)startDistance /
                        fractionDeltaRaw);
                    if (leaveFraction <=
                        enterFraction) {
                        return 0;
                    }
                }
            }
        }
    } else {
        for (;;) {
            for (int32_t axis = 0;
                 axis < 3; ++axis) {
                /* 0x428dd4..0x428de0 mirrors the sphere pass. */
                const float startDistance = (float)(
                    ((WIDE_FLOAT)traceWork->start[axis] -
                     brushBounds[axis]) *
                        sign -
                    traceWork->maxs[axis]);
                const WIDE_FLOAT endDistanceRaw =
                    ((WIDE_FLOAT)traceWork->end[axis] -
                     brushBounds[axis]) *
                        sign -
                    traceWork->maxs[axis];

                if (startDistance > 0.0f) {
                    const float fractionDelta = (float)(
                        (WIDE_FLOAT)startDistance -
                        endDistanceRaw);
                    if (endDistanceRaw > 0.0L)
                        return 0;

                    if ((WIDE_FLOAT)enterFraction *
                            fractionDelta <
                        startDistance) {
                        const WIDE_FLOAT enterCandidate =
                            (WIDE_FLOAT)startDistance /
                            (WIDE_FLOAT)fractionDelta;
                        enterFraction = (float)enterCandidate;
                        if ((WIDE_FLOAT)leaveFraction <=
                            enterCandidate) {
                            return 0;
                        }
                    }
                } else if (endDistanceRaw > 0.0L) {
                    const WIDE_FLOAT
                        fractionDeltaRaw =
                            (WIDE_FLOAT)startDistance -
                            endDistanceRaw;
                    if ((WIDE_FLOAT)leaveFraction *
                            fractionDeltaRaw <
                        startDistance) {
                        leaveFraction = (float)(
                            (WIDE_FLOAT)startDistance /
                            fractionDeltaRaw);
                        if (leaveFraction <=
                            enterFraction) {
                            return 0;
                        }
                    }
                }
            }

            if (maxsPass != qfalse)
                break;
            sign = 1.0f;
            brushBounds = brush->maxs;
            maxsPass = qtrue;
        }

        const collisionBrushSide_t *side =
            brush->nonAxialSides;
        for (int32_t sideCount =
                 brush->nonAxialSideCount;
             sideCount != 0;
             --sideCount, ++side) {
            const cplane_t *const plane =
                side->plane;
            const float *const cornerOffset =
                traceWork->offsets[
                    plane->signbits];
            const WIDE_FLOAT planeDistanceRaw =
                (WIDE_FLOAT)plane->dist -
                (((WIDE_FLOAT)cornerOffset[2] *
                      plane->normal[2] +
                  (WIDE_FLOAT)cornerOffset[1] *
                      plane->normal[1]) +
                 (WIDE_FLOAT)cornerOffset[0] *
                     plane->normal[0]);
            const float startDistance = (float)(
                ((WIDE_FLOAT)traceWork->start[0] *
                      plane->normal[0] +
                 (WIDE_FLOAT)traceWork->start[2] *
                      plane->normal[2]) +
                (WIDE_FLOAT)traceWork->start[1] *
                    plane->normal[1] -
                planeDistanceRaw);
            const WIDE_FLOAT endDistanceRaw =
                ((WIDE_FLOAT)traceWork->end[0] *
                      plane->normal[0] +
                 (WIDE_FLOAT)traceWork->end[2] *
                      plane->normal[2]) +
                (WIDE_FLOAT)traceWork->end[1] *
                    plane->normal[1] -
                planeDistanceRaw;

            if (startDistance > 0.0f) {
                const float fractionDelta = (float)(
                    (WIDE_FLOAT)startDistance -
                    endDistanceRaw);
                if (endDistanceRaw > 0.0L)
                    return 0;

                if ((WIDE_FLOAT)enterFraction *
                        fractionDelta <
                    startDistance) {
                    const WIDE_FLOAT enterCandidate =
                        (WIDE_FLOAT)startDistance /
                        (WIDE_FLOAT)fractionDelta;
                    enterFraction = (float)enterCandidate;
                    if ((WIDE_FLOAT)leaveFraction <=
                        enterCandidate) {
                        return 0;
                    }
                }
            } else if (endDistanceRaw > 0.0L) {
                const WIDE_FLOAT fractionDeltaRaw =
                    (WIDE_FLOAT)startDistance -
                    endDistanceRaw;
                if ((WIDE_FLOAT)leaveFraction *
                        fractionDeltaRaw <
                    startDistance) {
                    leaveFraction = (float)(
                        (WIDE_FLOAT)startDistance /
                        fractionDeltaRaw);
                    if (leaveFraction <=
                        enterFraction) {
                        return 0;
                    }
                }
            }
        }
    }

    return (int32_t)(brush - cm_brushes) + 1;
}
