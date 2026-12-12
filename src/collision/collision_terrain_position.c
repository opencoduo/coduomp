#include "collision_terrain_trace.h"

#include <math.h>

/*
 * Capsule-cap position test against triangle soup:
 *
 *   CoDUOMP.exe  0x00425120..0x0042550f
 *   coduo_lnxded 0x08056773..0x08056f56
 *
 * The complete authoritative bodies retain their original operation graphs.
 */
/* Source: CoDUOMP.exe 0x00425120..0x0042550f.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00425120_0042550f.mcode.
 * Name: exact same-module Mac symbol
 * CM_PositionTestSphereWithTerrainCollide. The selected capsule cap is tested
 * against each triangle face; projections outside the face are reduced to
 * the implicated edge or vertex before the radius test. */
qboolean CM_PositionTestSphereWithTerrainCollide(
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

    const float radius =
        traceWork->sphere.radius;
    const float negativeRadius = -radius;

    for (int32_t triangleIndex = 0;
         triangleIndex <
             (int32_t)terrainCollide->triangleCount;
         ++triangleIndex) {
        const collisionSoupTriangle_t *const
            triangle =
                &terrainCollide
                     ->triangles[triangleIndex];
        const WIDE_FLOAT planeDistanceRaw =
            ((WIDE_FLOAT)traceWork->start[2] *
                 triangle->plane.components.normal[2] +
             (WIDE_FLOAT)traceWork->start[1] *
                 triangle->plane.components.normal[1]) +
            (WIDE_FLOAT)traceWork->start[0] *
                triangle->plane.components.normal[0] -
            triangle->plane.components.distance;
        const float planeDistance =
            (float)planeDistanceRaw;

        if (!(planeDistanceRaw < radius ||
              isunordered(planeDistanceRaw, radius)))
            continue;

        if (!(planeDistance > negativeRadius ||
              isunordered(planeDistance,
                          negativeRadius))) {
            const WIDE_FLOAT oppositeCapDistance =
                (WIDE_FLOAT)verticalSpan *
                    triangle->plane.components.normal[2] +
                planeDistance;
            if (!(oppositeCapDistance >
                      negativeRadius ||
                  isunordered(oppositeCapDistance,
                              negativeRadius))) {
                continue;
            }

            const float inverseNormalZ =
                1.0f /
                triangle->plane.components.normal[2];
            /* Both cap coordinates accumulate Y, X, Z before the float store. */
            const float sAtCap = (float)(
                ((WIDE_FLOAT)triangle->svec[1] *
                     traceWork->start[1] +
                 (WIDE_FLOAT)triangle->svec[0] *
                     traceWork->start[0]) +
                (WIDE_FLOAT)triangle->svec[2] *
                    traceWork->start[2] -
                triangle->svec[3]);
            const float tAtCap = (float)(
                ((WIDE_FLOAT)triangle->tvec[1] *
                     traceWork->start[1] +
                 (WIDE_FLOAT)triangle->tvec[0] *
                     traceWork->start[0]) +
                (WIDE_FLOAT)triangle->tvec[2] *
                    traceWork->start[2] -
                triangle->tvec[3]);

            const WIDE_FLOAT firstZOffset =
                ((WIDE_FLOAT)negativeRadius -
                 planeDistance) *
                inverseNormalZ;
            const WIDE_FLOAT firstSRaw =
                firstZOffset *
                    triangle->svec[2] +
                sAtCap;
            const float firstS =
                (float)firstSRaw;
            const WIDE_FLOAT firstT =
                firstZOffset *
                    triangle->tvec[2] +
                tAtCap;
            if (firstSRaw >= 0.0f &&
                firstT >= 0.0f &&
                (WIDE_FLOAT)firstS + firstT <=
                    1.0f) {
                return qtrue;
            }

            /* The second sample is clipped at the positive-radius plane when
             * the opposite cap reaches or crosses it; only a shorter segment
             * uses the cap endpoint itself (0x0042529c..0x004252b9). */
            const WIDE_FLOAT secondZOffset =
                !isunordered(oppositeCapDistance,
                             radius) &&
                        oppositeCapDistance < radius
                    ? (WIDE_FLOAT)verticalSpan
                    : ((WIDE_FLOAT)radius -
                       planeDistance) *
                          inverseNormalZ;
            const WIDE_FLOAT secondSRaw =
                secondZOffset *
                    triangle->svec[2] +
                sAtCap;
            const float secondS =
                (float)secondSRaw;
            const WIDE_FLOAT secondT =
                secondZOffset *
                    triangle->tvec[2] +
                tAtCap;
            /* 0x004252c6..0x00425304 rejects the second-cap sample only by
             * ordered s < 0, t < 0, or s+t > 1 comparisons. */
            if (!(secondSRaw < 0.0f) &&
                !(secondT < 0.0f) &&
                !((WIDE_FLOAT)secondS + secondT >
                  1.0f)) {
                return qtrue;
            }
            continue;
        }

        vec3_t projectedPoint;
        for (int32_t axis = 0; axis < 2;
             ++axis) {
            projectedPoint[axis] = (float)(
                (WIDE_FLOAT)traceWork->start[axis] -
                (WIDE_FLOAT)planeDistance *
                    triangle->plane.components.normal[axis]);
        }
        const WIDE_FLOAT projectedPointZRaw =
            (WIDE_FLOAT)traceWork->start[2] -
            (WIDE_FLOAT)planeDistance *
                triangle->plane.components.normal[2];
        projectedPoint[2] =
            (float)projectedPointZRaw;

        const WIDE_FLOAT sCoordinate =
            (projectedPointZRaw *
                 triangle->svec[2] +
             (WIDE_FLOAT)projectedPoint[1] *
                 triangle->svec[1]) +
            (WIDE_FLOAT)projectedPoint[0] *
                triangle->svec[0] -
            triangle->svec[3];
        const WIDE_FLOAT tCoordinateRaw =
            ((WIDE_FLOAT)projectedPoint[2] *
                 triangle->tvec[2] +
             (WIDE_FLOAT)projectedPoint[1] *
                 triangle->tvec[1]) +
            (WIDE_FLOAT)projectedPoint[0] *
                triangle->tvec[0] -
            triangle->tvec[3];
        const float tCoordinate =
            (float)tCoordinateRaw;

        int32_t outsideMask = 0;
        if (sCoordinate +
                tCoordinateRaw >
            1.0f) {
            outsideMask |= 1;
        }
        if (sCoordinate < 0.0f)
            outsideMask |= 2;
        if (tCoordinate < 0.0f)
            outsideMask |= 4;

        if (outsideMask == 0)
            return qtrue;

        const WIDE_FLOAT radiusSquared =
            (WIDE_FLOAT)radius * radius;
        for (int32_t corner = 0;
             corner < CM_TRIANGLE_VERTEX_COUNT;
             ++corner) {
            if ((outsideMask &
                 (1 << corner)) != 0) {
                const collisionSoupEdge_t
                    *const edge =
                        triangle->oppositeEdges[corner];
                if (edge == NULL)
                    continue;

                vec3_t edgeDelta;
                for (int32_t axis = 0;
                     axis < 2; ++axis) {
                    edgeDelta[axis] =
                        traceWork->start[axis] -
                        edge->origin[axis];
                }
                /* The axial projection consumes the live Z difference; closest
                 * point reconstruction later reloads the stored float. */
                const WIDE_FLOAT edgeDeltaZRaw =
                    (WIDE_FLOAT)traceWork->start[2] - edge->origin[2];
                edgeDelta[2] = (float)edgeDeltaZRaw;
                const WIDE_FLOAT edgeDistanceRaw =
                    (edgeDeltaZRaw *
                         edge->unitDirection[2] +
                     (WIDE_FLOAT)edgeDelta[1] *
                         edge->unitDirection[1]) +
                    (WIDE_FLOAT)edgeDelta[0] *
                        edge->unitDirection[0];
                const float edgeDistance =
                    (float)edgeDistanceRaw;
                if (edgeDistanceRaw < 0.0f ||
                    edgeDistance > edge->length) {
                    continue;
                }

                const WIDE_FLOAT closestX =
                    (WIDE_FLOAT)edgeDelta[0] -
                    (WIDE_FLOAT)edgeDistance *
                        edge->unitDirection[0];
                const WIDE_FLOAT closestY =
                    (WIDE_FLOAT)edgeDelta[1] -
                    (WIDE_FLOAT)edgeDistance *
                        edge->unitDirection[1];
                const WIDE_FLOAT closestZ =
                    (WIDE_FLOAT)edgeDelta[2] -
                    (WIDE_FLOAT)edgeDistance *
                        edge->unitDirection[2];
                /* Accumulate Z, Y, X before comparing against radius squared. */
                if (closestZ * closestZ +
                        closestY * closestY +
                        closestX * closestX <
                    radiusSquared) {
                    return qtrue;
                }
            } else {
                const collisionSoupVertex_t
                    *const vertex =
                        triangle->vertices[corner];
                if (vertex == NULL)
                    continue;

                const WIDE_FLOAT deltaX =
                    (WIDE_FLOAT)traceWork->start[0] -
                    vertex->position[0];
                const WIDE_FLOAT deltaY =
                    (WIDE_FLOAT)traceWork->start[1] -
                    vertex->position[1];
                const WIDE_FLOAT deltaZ =
                    (WIDE_FLOAT)traceWork->start[2] -
                    vertex->position[2];
                if (deltaZ * deltaZ +
                        deltaY * deltaY +
                        deltaX * deltaX <
                    radiusSquared) {
                    return qtrue;
                }
            }
        }
    }

    return qfalse;
}
