#include "collision_terrain_trace.h"
#include "collision_map_load.h"

#include <math.h>
#include <stdint.h>

/*
 * Swept sphere/capsule trace against triangle soup:
 *
 *   CoDUOMP.exe  0x00424930..0x00425117
 *   coduo_lnxded 0x080558dd..0x08056772
 *
 * The complete authoritative bodies retain their original operation graphs.
 */
/* Source: CoDUOMP.exe 0x00424930..0x00425117.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00424930_00425117.mcode.
 * Name: exact same-module Mac symbol CM_TraceSphereThroughTerrainCollide.
 * Triangle-face crossings use the expanded radius; barycentric misses select
 * deduplicated finite edges or vertices for quadratic swept-sphere tests. */
void CM_TraceSphereThroughTerrainCollide(
    traceWork_t *traceWork,
    const collisionTriangleSoup_t *terrainCollide)
{
    const WIDE_FLOAT cylinderHalfHeightRaw =
        (WIDE_FLOAT)traceWork->sphere.halfheight -
        traceWork->sphere.radius;
    float verticalSpan;
    if (terrainCollide->negativeZOnly != 0) {
        verticalSpan = (float)(
            -2.0L * cylinderHalfHeightRaw);
        traceWork->start[2] = (float)(
            (WIDE_FLOAT)traceWork->start[2] +
            cylinderHalfHeightRaw);
        traceWork->end[2] = (float)(
            (WIDE_FLOAT)traceWork->end[2] +
            cylinderHalfHeightRaw);
    } else {
        verticalSpan = (float)(
            2.0L * cylinderHalfHeightRaw);
        traceWork->start[2] = (float)(
            (WIDE_FLOAT)traceWork->start[2] -
            cylinderHalfHeightRaw);
        traceWork->end[2] = (float)(
            (WIDE_FLOAT)traceWork->end[2] -
            cylinderHalfHeightRaw);
    }

    const float expandedRadius =
        traceWork->sphere.radius + 0.125f;
    const float negativeExpandedRadius =
        -expandedRadius;
    const float fractionEpsilon =
        0.000009999999747378752f;

    for (int32_t triangleIndex = 0;
         triangleIndex <
             (int32_t)terrainCollide->triangleCount;
         ++triangleIndex) {
        const collisionSoupTriangle_t *const
            triangle =
                &terrainCollide
                     ->triangles[triangleIndex];
        const WIDE_FLOAT endDistanceRaw =
            ((WIDE_FLOAT)triangle->plane.components.normal[2] *
                 traceWork->end[2] +
             (WIDE_FLOAT)triangle->plane.components.normal[1] *
                 traceWork->end[1]) +
            (WIDE_FLOAT)triangle->plane.components.normal[0] *
                traceWork->end[0] -
            triangle->plane.components.distance;
        if (!(endDistanceRaw < expandedRadius ||
              isunordered(endDistanceRaw,
                          expandedRadius)))
            continue;

        const WIDE_FLOAT startDistanceRaw =
            ((WIDE_FLOAT)triangle->plane.components.normal[1] *
                 traceWork->start[1] +
             (WIDE_FLOAT)triangle->plane.components.normal[0] *
                 traceWork->start[0]) +
            (WIDE_FLOAT)triangle->plane.components.normal[2] *
                traceWork->start[2] -
            triangle->plane.components.distance;
        const float startDistance =
            (float)startDistanceRaw;
        const float distanceDelta =
            (float)(startDistanceRaw -
                    endDistanceRaw);
        if (!(distanceDelta > 0.0f ||
              isunordered(distanceDelta, 0.0f)))
            continue;

        if (!(startDistance >
                  negativeExpandedRadius ||
              isunordered(startDistance,
                          negativeExpandedRadius))) {
            const WIDE_FLOAT oppositeCapDistance =
                (WIDE_FLOAT)verticalSpan *
                    triangle->plane.components.normal[2] +
                startDistance;
            if (!(oppositeCapDistance >
                      negativeExpandedRadius ||
                  isunordered(
                      oppositeCapDistance,
                      negativeExpandedRadius))) {
                continue;
            }

            const float inverseNormalZ =
                1.0f /
                triangle->plane.components.normal[2];
            const float sAtStart = (float)(
                ((WIDE_FLOAT)triangle->svec[1] *
                     traceWork->start[1] +
                 (WIDE_FLOAT)triangle->svec[0] *
                     traceWork->start[0]) +
                (WIDE_FLOAT)triangle->svec[2] *
                    traceWork->start[2] -
                triangle->svec[3]);
            const float tAtStart = (float)(
                ((WIDE_FLOAT)triangle->tvec[1] *
                     traceWork->start[1] +
                 (WIDE_FLOAT)triangle->tvec[0] *
                     traceWork->start[0]) +
                (WIDE_FLOAT)triangle->tvec[2] *
                    traceWork->start[2] -
                triangle->tvec[3]);

            const WIDE_FLOAT firstZOffset =
                ((WIDE_FLOAT)negativeExpandedRadius -
                 startDistance) *
                inverseNormalZ;
            const WIDE_FLOAT firstSRaw =
                firstZOffset *
                    triangle->svec[2] +
                sAtStart;
            const float firstS =
                (float)firstSRaw;
            const WIDE_FLOAT firstT =
                firstZOffset *
                    triangle->tvec[2] +
                tAtStart;
            if (firstSRaw >= 0.0f &&
                firstT >= 0.0f &&
                (WIDE_FLOAT)firstS + firstT <=
                    1.0f) {
                traceWork->trace.normal[0] =
                    triangle->plane.components.normal[0];
                traceWork->trace.normal[1] =
                    triangle->plane.components.normal[1];
                traceWork->trace.normal[2] =
                    triangle->plane.components.normal[2];
                traceWork->trace.fraction = 0.0f;
                traceWork->trace.startsolid =
                    qtrue;
                return;
            }

            const WIDE_FLOAT secondZOffset =
                !isunordered(oppositeCapDistance,
                             expandedRadius) &&
                        oppositeCapDistance <
                            expandedRadius
                    ? (WIDE_FLOAT)verticalSpan
                    : ((WIDE_FLOAT)expandedRadius -
                       startDistance) *
                          inverseNormalZ;
            const WIDE_FLOAT secondSRaw =
                secondZOffset *
                    triangle->svec[2] +
                sAtStart;
            const float secondS =
                (float)secondSRaw;
            const WIDE_FLOAT secondT =
                secondZOffset *
                    triangle->tvec[2] +
                tAtStart;
            /* 0x00424b45..0x00424b81 uses the asymmetric x87 status
             * tests from the original: the second-cap candidate is rejected
             * only by ordered s < 0, t < 0, or s+t > 1 comparisons. */
            if (!(secondSRaw < 0.0f) &&
                !(secondT < 0.0f) &&
                !((WIDE_FLOAT)secondS + secondT >
                  1.0f)) {
                traceWork->trace.normal[0] =
                    triangle->plane.components.normal[0];
                traceWork->trace.normal[1] =
                    triangle->plane.components.normal[1];
                traceWork->trace.normal[2] =
                    triangle->plane.components.normal[2];
                traceWork->trace.fraction = 0.0f;
                traceWork->trace.startsolid =
                    qtrue;
                return;
            }
            continue;
        }

        WIDE_FLOAT faceFraction;
        WIDE_FLOAT facePoint[3];
        if (!isunordered(startDistance,
                         expandedRadius) &&
            startDistance < expandedRadius) {
            faceFraction = 0.0L;
            facePoint[0] = traceWork->start[0];
            facePoint[1] = traceWork->start[1];
            facePoint[2] = traceWork->start[2];
        } else {
            faceFraction =
                ((WIDE_FLOAT)startDistance -
                 expandedRadius) /
                distanceDelta;
            if (!isunordered(
                    faceFraction,
                    traceWork->trace.fraction) &&
                faceFraction >
                    traceWork->trace.fraction) {
                continue;
            }
            for (int32_t axis = 0; axis < 3;
                 ++axis) {
                facePoint[axis] =
                    (WIDE_FLOAT)traceWork->start[axis] +
                    faceFraction *
                        traceWork->delta[axis];
            }
        }

        const float faceS = (float)(
            ((WIDE_FLOAT)facePoint[1] *
                 triangle->svec[1] +
             (WIDE_FLOAT)facePoint[0] *
                 triangle->svec[0]) +
            (WIDE_FLOAT)facePoint[2] *
                triangle->svec[2] -
            triangle->svec[3]);
        const WIDE_FLOAT faceT =
            ((WIDE_FLOAT)facePoint[2] *
                 triangle->tvec[2] +
             (WIDE_FLOAT)facePoint[1] *
                 triangle->tvec[1]) +
            (WIDE_FLOAT)facePoint[0] *
                triangle->tvec[0] -
            triangle->tvec[3];

        int32_t outsideMask = 0;
        if ((WIDE_FLOAT)faceS + faceT > 1.0f)
            outsideMask |= 1;
        if (faceS < 0.0f)
            outsideMask |= 2;
        if (faceT < 0.0f)
            outsideMask |= 4;

        if (outsideMask == 0) {
            traceWork->trace.normal[0] =
                triangle->plane.components.normal[0];
            traceWork->trace.normal[1] =
                triangle->plane.components.normal[1];
            traceWork->trace.normal[2] =
                triangle->plane.components.normal[2];
            if (faceFraction <=
                fractionEpsilon) {
                traceWork->trace.fraction = 0.0f;
                traceWork->trace.startsolid =
                    qtrue;
                return;
            }
            traceWork->trace.fraction =
                (float)(
                    faceFraction -
                    fractionEpsilon);
            continue;
        }

        const WIDE_FLOAT radiusSquared =
            (WIDE_FLOAT)expandedRadius *
            expandedRadius;
        for (int32_t corner = 0;
             corner < CM_TRIANGLE_VERTEX_COUNT;
             ++corner) {
            WIDE_FLOAT featureFraction;
            vec3_t featureNormal;

            if ((outsideMask &
                 (1 << corner)) != 0) {
                collisionSoupEdge_t *const edge =
                    triangle->oppositeEdges[corner];
                if (edge == NULL ||
                    edge->checkcount ==
                        cm.checkcount) {
                    continue;
                }
                edge->checkcount = cm.checkcount;

                /* Keep all three differences live through the edge projections;
                 * the first binary32 stores are the projected coordinates. */
                WIDE_FLOAT relativeStart[3];
                for (int32_t axis = 0;
                     axis < 3; ++axis) {
                    relativeStart[axis] =
                        (WIDE_FLOAT)traceWork->start[axis] -
                        edge->origin[axis];
                }
                const float radialStart0 =
                    (float)(
                        ((WIDE_FLOAT)relativeStart[0] *
                             edge->radialAxes[0][0] +
                         (WIDE_FLOAT)relativeStart[2] *
                             edge->radialAxes[0][2]) +
                        (WIDE_FLOAT)relativeStart[1] *
                            edge->radialAxes[0][1]);
                const float radialStart1 =
                    (float)(
                        ((WIDE_FLOAT)relativeStart[0] *
                             edge->radialAxes[1][0] +
                         (WIDE_FLOAT)relativeStart[2] *
                             edge->radialAxes[1][2]) +
                        (WIDE_FLOAT)relativeStart[1] *
                            edge->radialAxes[1][1]);
                const float edgeStart =
                    (float)(
                        ((WIDE_FLOAT)relativeStart[2] *
                             edge->unitDirection[2] +
                         (WIDE_FLOAT)relativeStart[1] *
                             edge->unitDirection[1]) +
                        (WIDE_FLOAT)relativeStart[0] *
                            edge->unitDirection[0]);
                const WIDE_FLOAT radialConstantRaw =
                        (WIDE_FLOAT)radialStart1 *
                            radialStart1 +
                        (WIDE_FLOAT)radialStart0 *
                            radialStart0 -
                        radiusSquared;
                const float radialConstant =
                    (float)radialConstantRaw;

                if (radialConstantRaw <= 0.0f) {
                    if (edgeStart < 0.0f ||
                        edgeStart > edge->length) {
                        continue;
                    }
                    traceWork->trace.normal[0] =
                        triangle->plane.components.normal[0];
                    traceWork->trace.normal[1] =
                        triangle->plane.components.normal[1];
                    traceWork->trace.normal[2] =
                        triangle->plane.components.normal[2];
                    traceWork->trace.fraction =
                        0.0f;
                    traceWork->trace.startsolid =
                        qtrue;
                    return;
                }

                const float radialDelta0 =
                    (float)(
                        ((WIDE_FLOAT)traceWork->delta[0] *
                             edge->radialAxes[0][0] +
                         (WIDE_FLOAT)traceWork->delta[1] *
                             edge->radialAxes[0][1]) +
                        (WIDE_FLOAT)traceWork->delta[2] *
                            edge->radialAxes[0][2]);
                const float radialDelta1 =
                    (float)(
                        ((WIDE_FLOAT)traceWork->delta[1] *
                             edge->radialAxes[1][1] +
                         (WIDE_FLOAT)traceWork->delta[0] *
                             edge->radialAxes[1][0]) +
                        (WIDE_FLOAT)traceWork->delta[2] *
                            edge->radialAxes[1][2]);
                const WIDE_FLOAT radialLinearRaw =
                        (WIDE_FLOAT)radialStart1 *
                            radialDelta1 +
                        (WIDE_FLOAT)radialStart0 *
                            radialDelta0;
                const float radialLinear =
                    (float)radialLinearRaw;
                if (!(radialLinearRaw < 0.0f ||
                      isunordered(radialLinearRaw,
                                  0.0f)))
                    continue;

                const WIDE_FLOAT radialQuadratic =
                    (WIDE_FLOAT)radialDelta1 *
                        radialDelta1 +
                    (WIDE_FLOAT)radialDelta0 *
                        radialDelta0;
                const WIDE_FLOAT discriminant =
                    (WIDE_FLOAT)radialLinear *
                        radialLinear -
                    radialQuadratic *
                        radialConstant;
                if (!(discriminant > 0.0L ||
                      isunordered(discriminant, 0.0L)))
                    continue;

                const WIDE_FLOAT
                    featureFractionRaw =
                    (-sqrtl(discriminant) -
                     radialLinear) /
                    radialQuadratic;
                featureFraction =
                    (float)featureFractionRaw;
                if (!(featureFractionRaw <
                      traceWork->trace.fraction)) {
                    continue;
                }

                const WIDE_FLOAT edgeAtHit =
                    (((WIDE_FLOAT)traceWork->delta[2] *
                          edge->unitDirection[2] +
                      (WIDE_FLOAT)traceWork->delta[0] *
                          edge->unitDirection[0]) +
                     (WIDE_FLOAT)traceWork->delta[1] *
                         edge->unitDirection[1]) *
                        featureFraction +
                    edgeStart;
                if (edgeAtHit < 0.0L ||
                    edgeAtHit > edge->length) {
                    continue;
                }

                const WIDE_FLOAT inverseRadius =
                    1.0L / expandedRadius;
                const WIDE_FLOAT normalAxis0 =
                    ((WIDE_FLOAT)radialDelta0 *
                         featureFraction +
                     radialStart0) *
                    inverseRadius;
                const float normalAxis1 = (float)(
                    ((WIDE_FLOAT)radialDelta1 *
                         featureFraction +
                     radialStart1) *
                    inverseRadius);
                for (int32_t axis = 0;
                     axis < 3; ++axis) {
                    const float axis0Term = (float)(
                        normalAxis0 *
                        edge->radialAxes[0][axis]);
                    featureNormal[axis] = (float)(
                        (WIDE_FLOAT)axis0Term +
                        (WIDE_FLOAT)normalAxis1 *
                            edge->radialAxes[1][axis]);
                }
            } else {
                collisionSoupVertex_t *const vertex =
                    triangle->vertices[corner];
                if (vertex == NULL ||
                    vertex->checkcount ==
                        cm.checkcount) {
                    continue;
                }
                vertex->checkcount =
                    cm.checkcount;

                vec3_t relativeStart;
                for (int32_t axis = 0;
                     axis < 2; ++axis) {
                    relativeStart[axis] =
                        traceWork->start[axis] -
                        vertex->position[axis];
                }
                /* FST retains the unrounded Z difference for the first product;
                 * the other factor and subsequent uses reload its float slot. */
                const WIDE_FLOAT relativeStartZRaw =
                    (WIDE_FLOAT)traceWork->start[2] - vertex->position[2];
                relativeStart[2] = (float)relativeStartZRaw;
                const WIDE_FLOAT vertexConstantRaw =
                        (relativeStartZRaw *
                             relativeStart[2] +
                         (WIDE_FLOAT)relativeStart[1] *
                             relativeStart[1]) +
                        (WIDE_FLOAT)relativeStart[0] *
                            relativeStart[0] -
                        radiusSquared;
                const float vertexConstant =
                    (float)vertexConstantRaw;
                if (vertexConstantRaw <= 0.0f) {
                    traceWork->trace.normal[0] =
                        triangle->plane.components.normal[0];
                    traceWork->trace.normal[1] =
                        triangle->plane.components.normal[1];
                    traceWork->trace.normal[2] =
                        triangle->plane.components.normal[2];
                    traceWork->trace.fraction =
                        0.0f;
                    traceWork->trace.startsolid =
                        qtrue;
                    return;
                }

                const WIDE_FLOAT vertexLinearRaw =
                        ((WIDE_FLOAT)relativeStart[1] *
                             traceWork->delta[1] +
                         (WIDE_FLOAT)relativeStart[0] *
                             traceWork->delta[0]) +
                        (WIDE_FLOAT)relativeStart[2] *
                            traceWork->delta[2];
                const float vertexLinear =
                    (float)vertexLinearRaw;
                if (!(vertexLinearRaw < 0.0f ||
                      isunordered(vertexLinearRaw,
                                  0.0f)))
                    continue;

                const WIDE_FLOAT discriminant =
                    (WIDE_FLOAT)vertexLinear *
                        vertexLinear -
                    (WIDE_FLOAT)
                        traceWork
                            ->deltaLengthSquared *
                        vertexConstant;
                if (!(discriminant >= 0.0L ||
                      isunordered(discriminant, 0.0L)))
                    continue;

                featureFraction =
                    (-sqrtl(discriminant) -
                     vertexLinear) /
                    traceWork
                        ->deltaLengthSquared;
                if (!(featureFraction <
                      traceWork->trace.fraction)) {
                    continue;
                }

                const WIDE_FLOAT inverseRadius =
                    1.0L / expandedRadius;
                for (int32_t axis = 0;
                     axis < 3; ++axis) {
                    featureNormal[axis] = (float)(
                        ((WIDE_FLOAT)traceWork
                             ->delta[axis] *
                             featureFraction +
                         relativeStart[axis]) *
                        inverseRadius);
                }
            }

            traceWork->trace.normal[0] =
                featureNormal[0];
            traceWork->trace.normal[1] =
                featureNormal[1];
            traceWork->trace.normal[2] =
                featureNormal[2];
            /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (traceWork->trace.fraction <=
                fractionEpsilon) {
                traceWork->trace.fraction = 0.0f;
                traceWork->trace.startsolid =
                    qtrue;
                return;
            }
            traceWork->trace.fraction =
                (float)(
                    featureFraction -
                    fractionEpsilon);
        }
    }
}
