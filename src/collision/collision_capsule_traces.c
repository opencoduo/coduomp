#include "collision_capsule_traces.h"

#include "collision_brush_traces.h"
#include "collision_geometry.h"
#include "collision_queries.h"
#include "math/q_math.h"
#include "collision_map_load.h"

#include <math.h>
#include <stdint.h>

/*
 * Complete temporary-capsule collision subsystem. The authoritative entry
 * points are:
 *
 *   CoDUOMP.exe  0x004262f0..0x0042657c, 0x00426580..0x004266ee,
 *                0x00427300..0x00427bca, 0x00429140..0x0042981d
 *   coduo_lnxded 0x0805848f..0x080589fd, 0x080599e6..0x0805a58e,
 *                0x0805bf30..0x0805c909
 *
 * The platform bodies retain their proven x87 operation graphs and spill
 * points. Linux's exported symbols provide the canonical operation names;
 * the former Windows-only Probe/TempBox reconstruction names described these
 * same functions and were normalized before extraction.
 */
/* Source: CoDUOMP.exe 0x004262f0..0x0042657c.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004262f0_0042657d.mcode.
 * Name: same-family Linux symbol CM_TestCapsuleInCapsule. The helper
 * checks the two capsule cap centers against the temporary box's upper and
 * lower rounded ends, then checks the intervening cylinder band. */
void CM_TestCapsuleInCapsule(traceWork_t *tw)
{
    int32_t i;
    int32_t cap;
    vec3_t top;
    vec3_t offset;
    WIDE_FLOAT bottomXRaw;
    float bottomY;
    float bottomZ;
    WIDE_FLOAT halfwidthRaw;
    float halfheight;
    WIDE_FLOAT radiusRaw;
    float offs;
    WIDE_FLOAT expandedRadiusRaw;
    float r;
    WIDE_FLOAT topDeltaXRaw;
    WIDE_FLOAT topDeltaYRaw;
    float bottomDeltaX;
    WIDE_FLOAT bottomDeltaYRaw;
    float capZ;
    float topDeltaX;
    float topDeltaY;
    WIDE_FLOAT zOffset;
    WIDE_FLOAT cylinderHalfHeight;
    WIDE_FLOAT distanceSquared;

    for (i = 0; i < 3; i++) {
        top[i] = tw->start[i] + tw->sphere.offset[i];
        offset[i] = (cm.box_model.mins[i] + cm.box_model.maxs[i]) * 0.5f;
    }

    /* The lower cap's X offset stays live through the center subtraction;
     * its Y and Z coordinates have already been stored as floats. */
    bottomXRaw = (WIDE_FLOAT)tw->start[0] - tw->sphere.offset[0];
    bottomY = tw->start[1] - tw->sphere.offset[1];
    bottomZ = tw->start[2] - tw->sphere.offset[2];

    /* Radius selection retains the X extent, and the expanded radius is
     * squared before its first float store. */
    halfwidthRaw = (WIDE_FLOAT)cm.box_model.maxs[0] - offset[0];
    halfheight = cm.box_model.maxs[2] - offset[2];
    radiusRaw = halfwidthRaw > halfheight ? halfheight : halfwidthRaw;
    offs = (float)((WIDE_FLOAT)halfheight - radiusRaw);
    expandedRadiusRaw = radiusRaw + tw->sphere.radius;
    r = (float)(expandedRadiusRaw * expandedRadiusRaw);

    topDeltaXRaw = (WIDE_FLOAT)offset[0] - top[0];
    topDeltaYRaw = (WIDE_FLOAT)offset[1] - top[1];
    bottomDeltaX = (float)((WIDE_FLOAT)offset[0] - bottomXRaw);
    bottomDeltaYRaw = (WIDE_FLOAT)offset[1] - bottomY;
    capZ = offset[2] + offs;

    for (cap = 0; cap < 2; cap++) {
        const WIDE_FLOAT deltaX = cap == 0 ? topDeltaXRaw : bottomDeltaX;
        const WIDE_FLOAT deltaY = cap == 0 ? topDeltaYRaw : bottomDeltaYRaw;
        const WIDE_FLOAT deltaZ = (WIDE_FLOAT)capZ - (cap == 0 ? top[2] : bottomZ);

        distanceSquared = (deltaZ * deltaZ + deltaY * deltaY) + deltaX * deltaX;
        if (distanceSquared < r) {
            tw->trace.allsolid = qtrue;
            tw->trace.startsolid = qtrue;
            tw->trace.fraction = 0.0f;
        }
    }

    capZ = offset[2] - offs;
    /* Against the lower stationary cap, the upper moving cap reloads its
     * saved X/Y differences. The lower moving cap retains Y and reloads X. */
    topDeltaX = (float)topDeltaXRaw;
    topDeltaY = (float)topDeltaYRaw;
    for (cap = 0; cap < 2; cap++) {
        const WIDE_FLOAT deltaX = cap == 0 ? topDeltaX : bottomDeltaX;
        const WIDE_FLOAT deltaY = cap == 0 ? topDeltaY : bottomDeltaYRaw;
        const WIDE_FLOAT deltaZ = (WIDE_FLOAT)capZ - (cap == 0 ? top[2] : bottomZ);

        distanceSquared = (deltaZ * deltaZ + deltaY * deltaY) + deltaX * deltaX;
        if (distanceSquared < r) {
            tw->trace.allsolid = qtrue;
            tw->trace.startsolid = qtrue;
            tw->trace.fraction = 0.0f;
        }
    }

    zOffset = (WIDE_FLOAT)tw->start[2] - offset[2];
    cylinderHalfHeight = (WIDE_FLOAT)offs + tw->sphere.halfheight - tw->sphere.radius;
    if (zOffset <= cylinderHalfHeight && -cylinderHalfHeight <= zOffset) {
        distanceSquared = topDeltaYRaw * topDeltaYRaw + topDeltaXRaw * topDeltaXRaw;
        if (distanceSquared < r) {
            tw->trace.allsolid = qtrue;
            tw->trace.startsolid = qtrue;
            tw->trace.fraction = 0.0f;
        }
    }
}

/* Source: CoDUOMP.exe 0x00426580..0x004266ee.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00426580_004266ef.mcode.
 * Name: same-family Linux symbol CM_TestBoundingBoxInCapsule. The
 * temporary model is treated as a capsule: the trace endpoints are recentered
 * on it, its x/z extents provide the capsule radius and half-height, and the
 * moving bounding box is installed as the brush tested for containment. */
void CM_TestBoundingBoxInCapsule(traceWork_t *tw)
{
    vec3_t boxMaxsFromCenter;
    WIDE_FLOAT offset;
    int32_t i;

    /* Recentring consumes each live center; only the resulting extents and
     * trace endpoints are rounded to floats. */
    for (i = 0; i < 3; i++) {
        offset = ((WIDE_FLOAT)cm.box_model.mins[i] + cm.box_model.maxs[i]) * 0.5L;
        boxMaxsFromCenter[i] = (float)((WIDE_FLOAT)cm.box_model.maxs[i] - offset);
        tw->start[i] = (float)((WIDE_FLOAT)tw->start[i] - offset);
        tw->end[i] = (float)((WIDE_FLOAT)tw->end[i] - offset);
    }

    tw->sphere.use = qtrue;
    tw->sphere.radius = (boxMaxsFromCenter[0] > boxMaxsFromCenter[2]) ? boxMaxsFromCenter[2] : boxMaxsFromCenter[0];
    tw->sphere.halfheight = boxMaxsFromCenter[2];
    tw->sphere.offset[0] = 0.0f;
    tw->sphere.offset[1] = 0.0f;
    tw->sphere.offset[2] = boxMaxsFromCenter[2] - tw->sphere.radius;

    CM_TempBoxModel(tw->mins, tw->maxs, cm.box_brush->contents, qfalse);
    CM_TestBoxInBrush(tw, cm.box_brush);
}
/* Source: CoDUOMP.exe 0x00427300..0x004274d3.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00427300_004274d4.mcode.
 * Name: same-family Linux symbol CM_TraceSphereThroughSphere. Returns qfalse
 * when the probe installs a blocking result and qtrue when the swept capsule
 * misses the sphere or cannot improve the current fraction. */
qboolean CM_TraceSphereThroughSphere(
    traceWork_t *traceWork,
    const vec3_t start, const vec3_t end,
    const vec3_t sphereOrigin,
    float sphereRadius)
{
    vec3_t delta = {
        start[0] - sphereOrigin[0],
        start[1] - sphereOrigin[1],
        start[2] - sphereOrigin[2]
    };

    const WIDE_FLOAT combinedRadiusRaw =
        (WIDE_FLOAT)sphereRadius +
        traceWork->sphere.radius;
    const float radiusSquared = (float)(
        combinedRadiusRaw * combinedRadiusRaw);
    /* 0x0042733a..0x0042735e accumulates Z + Y + X, stores the distance as
     * float, and compares the retained x87 result against zero. */
    const WIDE_FLOAT startDistanceMinusRadiusRaw =
        (((WIDE_FLOAT)delta[2] * (WIDE_FLOAT)delta[2] +
          (WIDE_FLOAT)delta[1] * (WIDE_FLOAT)delta[1]) +
         (WIDE_FLOAT)delta[0] * (WIDE_FLOAT)delta[0]) -
        (WIDE_FLOAT)radiusSquared;
    const float startDistanceMinusRadius =
        (float)startDistanceMinusRadiusRaw;

    if (startDistanceMinusRadiusRaw <= (WIDE_FLOAT)0.0f) {
        traceWork->trace.fraction = 0.0f;
        traceWork->trace.startsolid = qtrue;
        VectorNormalize2(
            delta, traceWork->trace.normal);
        traceWork->trace.contents =
            cm.box_brush->contents;

        /* Endpoint differences remain wide through the allsolid test. */
        const WIDE_FLOAT endDeltaX = (WIDE_FLOAT)end[0] - sphereOrigin[0];
        const WIDE_FLOAT endDeltaY = (WIDE_FLOAT)end[1] - sphereOrigin[1];
        const WIDE_FLOAT endDeltaZ = (WIDE_FLOAT)end[2] - sphereOrigin[2];
        const WIDE_FLOAT endDistanceSquaredRaw =
            (endDeltaZ * endDeltaZ + endDeltaY * endDeltaY) + endDeltaX * endDeltaX;
        if (endDistanceSquaredRaw <=
            (WIDE_FLOAT)radiusSquared) {
            traceWork->trace.allsolid = qtrue;
        }
        return qfalse;
    }

    /* 0x004273df..0x00427407 likewise accumulates Z + Y + X and tests the
     * retained dot product after saving its float copy. */
    const WIDE_FLOAT deltaDotRaw =
        ((WIDE_FLOAT)delta[2] * (WIDE_FLOAT)traceWork->delta[2] +
         (WIDE_FLOAT)delta[1] * (WIDE_FLOAT)traceWork->delta[1]) +
        (WIDE_FLOAT)delta[0] * (WIDE_FLOAT)traceWork->delta[0];
    const float deltaDot = (float)deltaDotRaw;
    if (deltaDotRaw >= (WIDE_FLOAT)0.0f)
        return qtrue;

    const WIDE_FLOAT discriminantRaw =
        (WIDE_FLOAT)deltaDot * (WIDE_FLOAT)deltaDot -
        (WIDE_FLOAT)traceWork->deltaLengthSquared *
            (WIDE_FLOAT)startDistanceMinusRadius;
    const float discriminant = (float)discriminantRaw;
    if (discriminantRaw < (WIDE_FLOAT)0.0f)
        return qtrue;

    vec3_t normal;
    const float startDistance =
        VectorNormalize2(delta, normal);
    /* 0x00427448..0x0042746a retains both quotients across the base-fraction
     * float store, then adds them and compares the wide enter fraction. */
    const WIDE_FLOAT epsilonFractionRaw =
        (WIDE_FLOAT)startDistance * (WIDE_FLOAT)0.125f /
        (WIDE_FLOAT)deltaDot;
    const WIDE_FLOAT baseFractionRaw =
        (-(WIDE_FLOAT)deltaDot -
         sqrt((double)discriminant)) /
        (WIDE_FLOAT)traceWork->deltaLengthSquared;
    const float baseFraction = (float)baseFractionRaw;
    const WIDE_FLOAT enterFractionRaw =
        baseFractionRaw + epsilonFractionRaw;
    const float enterFraction = (float)enterFractionRaw;
    (void)baseFraction;

    if (!(enterFractionRaw <
          (WIDE_FLOAT)traceWork->trace.fraction)) {
        return qtrue;
    }

    traceWork->trace.fraction =
        enterFractionRaw > (WIDE_FLOAT)0.0f
            ? enterFraction
            : 0.0f;
    for (int32_t axis = 0; axis < 3; ++axis) {
        traceWork->trace.normal[axis] =
            normal[axis];
    }
    traceWork->trace.contents =
        cm.box_brush->contents;
    return qfalse;
}

/* Source: CoDUOMP.exe 0x004274e0..0x0042773e.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004274e0_0042773f.mcode.
 * Name: same-family Linux symbol CM_TraceCylinderThroughCylinder. The horizontal
 * quadratic finds the swept cylinder hit; the result is accepted only when
 * its z coordinate lies within the combined capsule/cylinder half-height. */
qboolean CM_TraceCylinderThroughCylinder(
    traceWork_t *traceWork,
    const vec3_t cylinderOrigin,
    float cylinderHalfHeight,
    float cylinderRadius)
{
    vec3_t startDelta = {
        traceWork->start[0] -
            cylinderOrigin[0],
        traceWork->start[1] -
            cylinderOrigin[1],
        0.0f
    };
    const WIDE_FLOAT startDeltaZRaw =
        (WIDE_FLOAT)traceWork->start[2] -
        cylinderOrigin[2];

    const WIDE_FLOAT combinedRadiusRaw =
        (WIDE_FLOAT)cylinderRadius +
        traceWork->sphere.radius;
    const float radialStartDistance = (float)(
        (WIDE_FLOAT)startDelta[1] * startDelta[1] +
        (WIDE_FLOAT)startDelta[0] * startDelta[0] -
        combinedRadiusRaw * combinedRadiusRaw);

    if (radialStartDistance <= 0.0f) {
        /* Windows 0x00427540..0x00427550 rounds only the complete
         * (halfheight - radius) + cylinderHalfHeight sum. */
        const float expandedHalfHeight = (float)(
            ((WIDE_FLOAT)traceWork->sphere.halfheight -
             (WIDE_FLOAT)traceWork->sphere.radius) +
            (WIDE_FLOAT)cylinderHalfHeight);
        if ((WIDE_FLOAT)expandedHalfHeight <
                startDeltaZRaw ||
            startDeltaZRaw <
                -expandedHalfHeight) {
            return qtrue;
        }

        traceWork->trace.fraction = 0.0f;
        traceWork->trace.startsolid = qtrue;
        VectorNormalize2(
            startDelta,
            traceWork->trace.normal);
        traceWork->trace.contents =
            cm.box_brush->contents;

        startDelta[0] =
            traceWork->end[0] -
            cylinderOrigin[0];
        startDelta[1] =
            traceWork->end[1] -
            cylinderOrigin[1];
        const WIDE_FLOAT endDeltaZRaw =
            (WIDE_FLOAT)traceWork->end[2] -
            cylinderOrigin[2];
        /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
        if (endDeltaZRaw <=
                expandedHalfHeight &&
            -expandedHalfHeight <=
                endDeltaZRaw) {
            traceWork->trace.allsolid = qtrue;
        }
        return qfalse;
    }

    /* 0x004275ec..0x0042760b stores this dot product but compares the
     * retained x87 sum. */
    const WIDE_FLOAT radialDeltaDotRaw =
        (WIDE_FLOAT)startDelta[1] *
            (WIDE_FLOAT)traceWork->delta[1] +
        (WIDE_FLOAT)startDelta[0] *
            (WIDE_FLOAT)traceWork->delta[0];
    const float radialDeltaDot = (float)radialDeltaDotRaw;
    if (radialDeltaDotRaw >= (WIDE_FLOAT)0.0f)
        return qtrue;

    /* Windows 0x00427611..0x00427621 keeps both squares live and rounds
     * only their sum. */
    const float radialDeltaLengthSquared = (float)(
        (WIDE_FLOAT)traceWork->delta[0] *
            (WIDE_FLOAT)traceWork->delta[0] +
        (WIDE_FLOAT)traceWork->delta[1] *
            (WIDE_FLOAT)traceWork->delta[1]);
    const WIDE_FLOAT discriminantRaw =
        (WIDE_FLOAT)radialDeltaDot *
            (WIDE_FLOAT)radialDeltaDot -
        (WIDE_FLOAT)radialDeltaLengthSquared *
            (WIDE_FLOAT)radialStartDistance;
    const float discriminant = (float)discriminantRaw;
    if (discriminantRaw < (WIDE_FLOAT)0.0f)
        return qtrue;

    startDelta[2] = 0.0f;
    vec3_t hitNormal;
    const float startLength =
        VectorNormalize2(startDelta, hitNormal);
    const float epsilonFraction =
        startLength * 0.125f /
        radialDeltaDot;
    const WIDE_FLOAT baseFractionRaw =
        (-(WIDE_FLOAT)radialDeltaDot -
         sqrt((double)discriminant)) /
        (WIDE_FLOAT)radialDeltaLengthSquared;
    const WIDE_FLOAT hitFractionRaw =
        baseFractionRaw + (WIDE_FLOAT)epsilonFraction;
    const float hitFraction = (float)hitFractionRaw;

    /* 0x00427689 stores hitFraction for the later Z calculation while the
     * retained sum controls the current-fraction rejection. */
    if (!((WIDE_FLOAT)traceWork->trace.fraction >
          hitFractionRaw)) {
        return qtrue;
    }

    /* 0x0042769e..0x004276d5 retains both values through the two height
     * comparisons; hitFraction itself is reloaded from its float copy. */
    const WIDE_FLOAT expandedHalfHeightRaw =
        ((WIDE_FLOAT)traceWork->sphere.halfheight -
         (WIDE_FLOAT)traceWork->sphere.radius) +
        (WIDE_FLOAT)cylinderHalfHeight;
    const WIDE_FLOAT zAtHitRaw =
        (((WIDE_FLOAT)hitFraction -
          (WIDE_FLOAT)epsilonFraction) *
             (WIDE_FLOAT)traceWork->delta[2] +
         (WIDE_FLOAT)traceWork->start[2]) -
        (WIDE_FLOAT)cylinderOrigin[2];
    if (expandedHalfHeightRaw < zAtHitRaw ||
        zAtHitRaw < -expandedHalfHeightRaw) {
        return qtrue;
    }

    traceWork->trace.fraction =
        hitFraction > 0.0f
            ? hitFraction
            : 0.0f;
    for (int32_t axis = 0; axis < 3; ++axis) {
        traceWork->trace.normal[axis] =
            hitNormal[axis];
    }
    traceWork->trace.contents =
        cm.box_brush->contents;
    return qfalse;
}

/* Source: CoDUOMP.exe 0x00427740..0x00427a49.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00427740_00427a4a.mcode.
 * Name: same-family Linux symbol CM_TraceCapsuleThroughCapsule. The temporary
 * model is decomposed into two cap spheres and a cylinder; vertical ordering
 * selects the first cap probe and avoids redundant tests. */
void CM_TraceCapsuleThroughCapsule(traceWork_t *tw)
{
    vec3_t offset;
    vec3_t capsuleMaxsFromCenter;
    vec3_t top;
    vec3_t bottom;
    vec3_t starttop;
    vec3_t startbottom;
    vec3_t endtop;
    vec3_t endbottom;
    float radius;
    float halfheight;
    int32_t i;
    WIDE_FLOAT startbottomZRaw;
    WIDE_FLOAT offsetXRaw;
    WIDE_FLOAT capsuleMaxXRaw;
    WIDE_FLOAT radiusRaw;

    /* Windows 0x00427740..0x004277eb compares the unrounded padded
     * capsule bounds. */
    if ((WIDE_FLOAT)tw->bounds[0][0] > (WIDE_FLOAT)cm.box_model.maxs[0] + 1.0L
        || (WIDE_FLOAT)tw->bounds[0][1] > (WIDE_FLOAT)cm.box_model.maxs[1] + 1.0L
        || (WIDE_FLOAT)tw->bounds[0][2] > (WIDE_FLOAT)cm.box_model.maxs[2] + 1.0L
        || (WIDE_FLOAT)tw->bounds[1][0] < (WIDE_FLOAT)cm.box_model.mins[0] - 1.0L
        || (WIDE_FLOAT)tw->bounds[1][1] < (WIDE_FLOAT)cm.box_model.mins[1] - 1.0L
        || (WIDE_FLOAT)tw->bounds[1][2] < (WIDE_FLOAT)cm.box_model.mins[2] - 1.0L) {
        return;
    }

    startbottomZRaw = 0.0L;
    for (i = 0; i < 3; i++) {
        starttop[i] = tw->start[i] + tw->sphere.offset[i];
        if (i == 2) {
            /* 0x00427839 stores this subtraction but retains it until the
             * first cap-order comparison at 0x0042793b. */
            startbottomZRaw = (WIDE_FLOAT)tw->start[i] - (WIDE_FLOAT)tw->sphere.offset[i];
            startbottom[i] = (float)startbottomZRaw;
        } else {
            startbottom[i] = tw->start[i] - tw->sphere.offset[i];
        }
        endtop[i] = tw->end[i] + tw->sphere.offset[i];
        endbottom[i] = tw->end[i] - tw->sphere.offset[i];
        if (i != 0) {
            offset[i] = (cm.box_model.mins[i] + cm.box_model.maxs[i]) * 0.5f;
            capsuleMaxsFromCenter[i] = cm.box_model.maxs[i] - offset[i];
        }
    }

    /* 0x0042788b..0x004278f9 stores center X but retains it through the X
     * extent and radius selection. Y and Z centers are explicitly rounded. */
    offsetXRaw = ((WIDE_FLOAT)cm.box_model.mins[0] + (WIDE_FLOAT)cm.box_model.maxs[0]) * (WIDE_FLOAT)0.5f;
    offset[0] = (float)offsetXRaw;
    capsuleMaxXRaw = (WIDE_FLOAT)cm.box_model.maxs[0] - offsetXRaw;
    capsuleMaxsFromCenter[0] = (float)capsuleMaxXRaw;
    radiusRaw = (WIDE_FLOAT)capsuleMaxsFromCenter[2] < capsuleMaxXRaw ? (WIDE_FLOAT)capsuleMaxsFromCenter[2] : capsuleMaxXRaw;
    radius = (float)radiusRaw;
    halfheight = capsuleMaxsFromCenter[2] - radius;
    top[0] = offset[0];
    top[1] = offset[1];
    top[2] = offset[2] + halfheight;
    bottom[0] = offset[0];
    bottom[1] = offset[1];
    bottom[2] = offset[2] - halfheight;

    if ((WIDE_FLOAT)top[2] < startbottomZRaw) {
        if (!CM_TraceSphereThroughSphere(tw, startbottom, endbottom, top, radius))
            return;
        if (tw->delta[2] >= 0.0f)
            return;
    } else if (starttop[2] < bottom[2]) {
        if (!CM_TraceSphereThroughSphere(tw, starttop, endtop, bottom, radius))
            return;
        if (tw->delta[2] <= 0.0f)
            return;
    }

    if (!CM_TraceCylinderThroughCylinder(tw, offset, halfheight, radius))
        return;

    if (top[2] < endbottom[2]) {
        if (startbottom[2] <= top[2])
            CM_TraceSphereThroughSphere(tw, startbottom, endbottom, top, radius);
    } else if (endtop[2] < bottom[2] && bottom[2] <= starttop[2]) {
        CM_TraceSphereThroughSphere(tw, starttop, endtop, bottom, radius);
    }
}

/* Source: CoDUOMP.exe 0x00427a50..0x00427bca.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00427a50_00427bcb.mcode.
 * Name: same-family Linux symbol CM_TraceBoundingBoxThroughCapsule. Recenter
 * the temporary capsule, express it in the trace sphere/extents fields, then
 * trace the moving box as the temporary convex brush. */
void CM_TraceBoundingBoxThroughCapsule(traceWork_t *traceWork)
{
    vec3_t offset;
    vec3_t capsuleMaxsFromCenter;
    int32_t i;
    WIDE_FLOAT offsetRaw;
    WIDE_FLOAT capsuleMaxZRaw;
    WIDE_FLOAT radiusRaw;

    /* 0x00427a53..0x00427aa3 retains the X/Y center sums through each extent
     * and endpoint subtraction. The Z center is explicitly float-rounded. */
    for (i = 0; i < 2; i++) {
        offsetRaw = ((WIDE_FLOAT)cm.box_model.mins[i] + (WIDE_FLOAT)cm.box_model.maxs[i]) * (WIDE_FLOAT)0.5f;
        offset[i] = (float)offsetRaw;
        capsuleMaxsFromCenter[i] = (float)((WIDE_FLOAT)cm.box_model.maxs[i] - offsetRaw);
        traceWork->start[i] = (float)((WIDE_FLOAT)traceWork->start[i] - offsetRaw);
        traceWork->end[i] = (float)((WIDE_FLOAT)traceWork->end[i] - offsetRaw);
    }
    offset[2] = (cm.box_model.mins[2] + cm.box_model.maxs[2]) * 0.5f;
    capsuleMaxZRaw = (WIDE_FLOAT)cm.box_model.maxs[2] - (WIDE_FLOAT)offset[2];
    capsuleMaxsFromCenter[2] = (float)capsuleMaxZRaw;
    traceWork->start[2] -= offset[2];
    traceWork->end[2] -= offset[2];

    traceWork->sphere.use = qtrue;
    radiusRaw = capsuleMaxZRaw < (WIDE_FLOAT)capsuleMaxsFromCenter[0] ? capsuleMaxZRaw : (WIDE_FLOAT)capsuleMaxsFromCenter[0];
    traceWork->sphere.radius = (float)radiusRaw;
    traceWork->sphere.halfheight = (float)capsuleMaxZRaw;
    traceWork->sphere.offset[0] = 0.0f;
    traceWork->sphere.offset[1] = 0.0f;
    traceWork->sphere.offset[2] = (float)(capsuleMaxZRaw - radiusRaw);
    traceWork->sphereExtents[0] = (float)radiusRaw;
    traceWork->sphereExtents[1] = (float)radiusRaw;
    traceWork->sphereExtents[2] = (float)capsuleMaxZRaw;

    CM_TempBoxModel(traceWork->mins, traceWork->maxs, cm.box_brush->contents, qfalse);
    CM_TraceThroughBrush(traceWork, cm.box_brush);
}
/* Source: CoDUOMP.exe 0x00429140..0x0042924d.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00429140_0042924e.mcode.
 * Name: exact same-module Mac symbol CM_SightTraceSphereThroughSphere.
 * Returns qfalse when the swept sphere starts intersecting or reaches the
 * expanded sphere before the trace's current fraction; this sight-only test
 * deliberately does not write a collision result. */
qboolean CM_SightTraceSphereThroughSphere(
    const traceWork_t *traceWork,
    const vec3_t start, const vec3_t end,
    const vec3_t sphereOrigin,
    float sphereRadius)
{
    (void)end;

    vec3_t delta = {
        start[0] - sphereOrigin[0],
        start[1] - sphereOrigin[1],
        start[2] - sphereOrigin[2]
    };
    const WIDE_FLOAT combinedRadiusRaw =
        (WIDE_FLOAT)sphereRadius +
        traceWork->sphere.radius;
    const float startDistanceMinusRadius = (float)(
        (((WIDE_FLOAT)delta[2] * delta[2] +
          (WIDE_FLOAT)delta[1] * delta[1]) +
         (WIDE_FLOAT)delta[0] * delta[0]) -
        combinedRadiusRaw * combinedRadiusRaw);

    if (startDistanceMinusRadius <= 0.0f)
        return qfalse;

    /* 0x4291a4..0x4291cc stores the Z + Y + X dot product as float but
     * tests the retained x87 sum. */
    const WIDE_FLOAT deltaDotRaw =
        ((WIDE_FLOAT)traceWork->delta[2] * (WIDE_FLOAT)delta[2] +
         (WIDE_FLOAT)traceWork->delta[1] * (WIDE_FLOAT)delta[1]) +
        (WIDE_FLOAT)traceWork->delta[0] * (WIDE_FLOAT)delta[0];
    const float deltaDot = (float)deltaDotRaw;
    if (deltaDotRaw >= 0.0L)
        return qtrue;

    const float deltaLengthSquared =
        traceWork->deltaLengthSquared;
    const WIDE_FLOAT discriminantRaw =
        (WIDE_FLOAT)deltaDot * (WIDE_FLOAT)deltaDot -
        (WIDE_FLOAT)deltaLengthSquared *
            (WIDE_FLOAT)startDistanceMinusRadius;
    const float discriminant = (float)discriminantRaw;
    if (discriminantRaw < 0.0L)
        return qtrue;

    vec3_t normal;
    const float startDistance =
        VectorNormalize2(delta, normal);
    const float epsilonNumerator =
        deltaDot * 0.125f;
    const WIDE_FLOAT epsilonFractionRaw =
        (WIDE_FLOAT)epsilonNumerator /
        (WIDE_FLOAT)startDistance;
    const WIDE_FLOAT baseFractionRaw =
        (-(WIDE_FLOAT)deltaDot -
         sqrt((double)discriminant)) /
        (WIDE_FLOAT)deltaLengthSquared;
    const float baseFraction = (float)baseFractionRaw;
    const WIDE_FLOAT enterFractionRaw =
        baseFractionRaw + epsilonFractionRaw;
    (void)baseFraction;

    return enterFractionRaw <
                   traceWork->trace.fraction
               ? qfalse
               : qtrue;
}

/* Source: CoDUOMP.exe 0x00429250..0x004293c5.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00429250_004293c6.mcode.
 * Name: exact same-module Mac symbol CM_SightTraceCylinderThroughCylinder.
 * The radial quadratic uses the trace's full deltaLengthSquared, as the
 * original does, and accepts a hit only when its z coordinate lies within
 * the combined capsule/cylinder half-height. */
qboolean CM_SightTraceCylinderThroughCylinder(
    const traceWork_t *traceWork,
    const vec3_t cylinderOrigin,
    float cylinderHalfHeight,
    float cylinderRadius)
{
    vec3_t startDelta = {
        traceWork->start[0] -
            cylinderOrigin[0],
        traceWork->start[1] -
            cylinderOrigin[1],
        0.0f
    };
    const WIDE_FLOAT startDeltaZRaw =
        (WIDE_FLOAT)traceWork->start[2] -
        cylinderOrigin[2];
    const WIDE_FLOAT combinedRadiusRaw =
        (WIDE_FLOAT)cylinderRadius +
        traceWork->sphere.radius;
    const float radialStartDistance = (float)(
        (WIDE_FLOAT)startDelta[1] * startDelta[1] +
        (WIDE_FLOAT)startDelta[0] * startDelta[0] -
        combinedRadiusRaw * combinedRadiusRaw);

    if (radialStartDistance <= 0.0f) {
        const WIDE_FLOAT expandedHalfHeightRaw =
            ((WIDE_FLOAT)traceWork->sphere.halfheight -
             traceWork->sphere.radius) +
            cylinderHalfHeight;
        if (expandedHalfHeightRaw <
                startDeltaZRaw ||
            startDeltaZRaw <
                -expandedHalfHeightRaw) {
            return qtrue;
        }
        return qfalse;
    }

    const WIDE_FLOAT radialDeltaDotRaw =
        (WIDE_FLOAT)traceWork->delta[1] *
            (WIDE_FLOAT)startDelta[1] +
        (WIDE_FLOAT)traceWork->delta[0] *
            (WIDE_FLOAT)startDelta[0];
    const float radialDeltaDot = (float)radialDeltaDotRaw;
    if (radialDeltaDotRaw >= 0.0L)
        return qtrue;

    const float deltaLengthSquared =
        traceWork->deltaLengthSquared;
    const WIDE_FLOAT discriminantRaw =
        (WIDE_FLOAT)radialDeltaDot *
            (WIDE_FLOAT)radialDeltaDot -
        (WIDE_FLOAT)deltaLengthSquared *
            (WIDE_FLOAT)radialStartDistance;
    const float discriminant = (float)discriminantRaw;
    if (discriminantRaw < 0.0L)
        return qtrue;

    startDelta[2] = 0.0f;
    vec3_t hitNormal;
    const float radialStartLength =
        VectorNormalize2(
            startDelta, hitNormal);
    const float epsilonNumerator =
        radialDeltaDot * 0.125f;
    const float epsilonFraction = (float)(
        (WIDE_FLOAT)epsilonNumerator /
        (WIDE_FLOAT)radialStartLength);
    const WIDE_FLOAT baseFractionRaw =
        (-(WIDE_FLOAT)radialDeltaDot -
         sqrt((double)discriminant)) /
        (WIDE_FLOAT)deltaLengthSquared;
    const WIDE_FLOAT hitFractionRaw =
        baseFractionRaw +
        (WIDE_FLOAT)epsilonFraction;
    const float hitFraction = (float)hitFractionRaw;

    if (!(hitFractionRaw <
          traceWork->trace.fraction)) {
        return qtrue;
    }

    const WIDE_FLOAT expandedHalfHeightRaw =
        ((WIDE_FLOAT)traceWork->sphere.halfheight -
         (WIDE_FLOAT)traceWork->sphere.radius) +
        (WIDE_FLOAT)cylinderHalfHeight;
    const WIDE_FLOAT zAtHitRaw =
        (((WIDE_FLOAT)hitFraction -
          (WIDE_FLOAT)epsilonFraction) *
             (WIDE_FLOAT)traceWork->delta[2] +
         (WIDE_FLOAT)traceWork->start[2]) -
        (WIDE_FLOAT)cylinderOrigin[2];
    if (expandedHalfHeightRaw < zAtHitRaw ||
        zAtHitRaw < -expandedHalfHeightRaw) {
        return qtrue;
    }

    return qfalse;
}

/* Source: CoDUOMP.exe 0x004293d0..0x00429699.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004293d0_0042969a.mcode.
 * Name: exact same-module Mac symbol CM_SightTraceCapsuleThroughCapsule.
 * The stationary capsule is derived from the global temporary collision
 * model. A blocking cap or cylinder test returns the temporary-model hit
 * sentinel -1; a clear sweep returns zero. */
int32_t CM_SightTraceCapsuleThroughCapsule(
    const traceWork_t *traceWork)
{
    /* Windows 0x004293d0..0x0042947e compares the unrounded padded
     * capsule bounds. */
    for (int32_t axis = 0; axis < 3;
         ++axis) {
        if ((WIDE_FLOAT)traceWork->bounds[0][axis] >
            (WIDE_FLOAT)cm.box_model.maxs[axis] + 1.0L) {
            return 0;
        }
    }
    for (int32_t axis = 0; axis < 3;
         ++axis) {
        if ((WIDE_FLOAT)traceWork->bounds[1][axis] <
            (WIDE_FLOAT)cm.box_model.mins[axis] - 1.0L) {
            return 0;
        }
    }

    vec3_t startOffsetMax;
    vec3_t startOffsetMin;
    vec3_t endOffsetMax;
    vec3_t endOffsetMin;
    WIDE_FLOAT startOffsetMinZRaw = 0.0L;
    for (int32_t axis = 0; axis < 3;
         ++axis) {
        startOffsetMax[axis] =
            traceWork->start[axis] +
            traceWork->sphere.offset[axis];
        if (axis == 2) {
            startOffsetMinZRaw =
                (WIDE_FLOAT)traceWork->start[axis] -
                (WIDE_FLOAT)traceWork->sphere.offset[axis];
            startOffsetMin[axis] =
                (float)startOffsetMinZRaw;
        } else {
            startOffsetMin[axis] =
                traceWork->start[axis] -
                traceWork->sphere.offset[axis];
        }
        endOffsetMax[axis] =
            traceWork->end[axis] +
            traceWork->sphere.offset[axis];
        endOffsetMin[axis] =
            traceWork->end[axis] -
            traceWork->sphere.offset[axis];
    }

    vec3_t capsuleCenter;
    vec3_t capsuleMaxsFromCenter;
    for (int32_t axis = 1; axis < 3;
         ++axis) {
        capsuleCenter[axis] =
            (cm.box_model.mins[axis] +
             cm.box_model.maxs[axis]) *
            0.5f;
        capsuleMaxsFromCenter[axis] =
            cm.box_model.maxs[axis] -
            capsuleCenter[axis];
    }
    const WIDE_FLOAT capsuleCenterXRaw =
        ((WIDE_FLOAT)cm.box_model.mins[0] +
         (WIDE_FLOAT)cm.box_model.maxs[0]) *
        0.5L;
    capsuleCenter[0] = (float)capsuleCenterXRaw;
    const WIDE_FLOAT capsuleMaxXRaw =
        (WIDE_FLOAT)cm.box_model.maxs[0] -
        capsuleCenterXRaw;
    capsuleMaxsFromCenter[0] =
        (float)capsuleMaxXRaw;
    const WIDE_FLOAT capsuleRadiusRaw =
        (WIDE_FLOAT)capsuleMaxsFromCenter[2] <
                capsuleMaxXRaw
            ? (WIDE_FLOAT)capsuleMaxsFromCenter[2]
            : capsuleMaxXRaw;
    const float capsuleRadius =
        (float)capsuleRadiusRaw;
    const float capsuleHalfHeight =
        capsuleMaxsFromCenter[2] -
        capsuleRadius;

    const vec3_t topSphereOrigin = {
        capsuleCenter[0],
        capsuleCenter[1],
        capsuleCenter[2] +
            capsuleHalfHeight
    };
    const vec3_t bottomSphereOrigin = {
        capsuleCenter[0],
        capsuleCenter[1],
        capsuleCenter[2] -
            capsuleHalfHeight
    };

    if ((WIDE_FLOAT)topSphereOrigin[2] <
        startOffsetMinZRaw) {
        if (CM_SightTraceSphereThroughSphere(
                traceWork, startOffsetMin,
                endOffsetMin, topSphereOrigin,
                capsuleRadius) == qfalse) {
            return -1;
        }
        if (traceWork->delta[2] >= 0.0f)
            return 0;
    } else if (startOffsetMax[2] <
               bottomSphereOrigin[2]) {
        if (CM_SightTraceSphereThroughSphere(
                traceWork, startOffsetMax,
                endOffsetMax,
                bottomSphereOrigin,
                capsuleRadius) == qfalse) {
            return -1;
        }
        if (traceWork->delta[2] <= 0.0f)
            return 0;
    }

    if (CM_SightTraceCylinderThroughCylinder(
            traceWork, capsuleCenter,
            capsuleHalfHeight,
            capsuleRadius) == qfalse) {
        return -1;
    }

    if (topSphereOrigin[2] <
        endOffsetMin[2]) {
        if (startOffsetMin[2] <=
                topSphereOrigin[2] &&
            CM_SightTraceSphereThroughSphere(
                traceWork, startOffsetMin,
                endOffsetMin, topSphereOrigin,
                capsuleRadius) == qfalse) {
            return -1;
        }
    } else if (
        endOffsetMax[2] <
            bottomSphereOrigin[2] &&
        bottomSphereOrigin[2] <=
            startOffsetMax[2] &&
        CM_SightTraceSphereThroughSphere(
            traceWork, startOffsetMax,
            endOffsetMax, bottomSphereOrigin,
            capsuleRadius) == qfalse) {
        return -1;
    }

    return 0;
}

/* Source: CoDUOMP.exe 0x004296a0..0x0042981a.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004296a0_0042981b.mcode.
 * Name: exact same-module Mac symbol
 * CM_SightTraceBoundingBoxThroughCapsule. Recenter the trace around the
 * temporary capsule, install its sphere description, rebuild the moving
 * temporary box, and delegate to the ordinary brush sight clipper. */
int32_t CM_SightTraceBoundingBoxThroughCapsule(
    traceWork_t *traceWork)
{
    vec3_t capsuleCenter;
    vec3_t capsuleMaxsFromCenter;
    for (int32_t axis = 0; axis < 2;
         ++axis) {
        const WIDE_FLOAT centerRaw =
            ((WIDE_FLOAT)cm.box_model.mins[axis] +
             (WIDE_FLOAT)cm.box_model.maxs[axis]) *
            0.5L;
        capsuleCenter[axis] = (float)centerRaw;
        if (axis == 0) {
            capsuleMaxsFromCenter[axis] = (float)(
                (WIDE_FLOAT)cm.box_model.maxs[axis] -
                centerRaw);
        }
        traceWork->start[axis] = (float)(
            (WIDE_FLOAT)traceWork->start[axis] -
            centerRaw);
        traceWork->end[axis] = (float)(
            (WIDE_FLOAT)traceWork->end[axis] -
            centerRaw);
    }
    capsuleCenter[2] =
        (cm.box_model.mins[2] +
         cm.box_model.maxs[2]) * 0.5f;
    const WIDE_FLOAT capsuleMaxZRaw =
        (WIDE_FLOAT)cm.box_model.maxs[2] -
        (WIDE_FLOAT)capsuleCenter[2];
    capsuleMaxsFromCenter[2] =
        (float)capsuleMaxZRaw;
    traceWork->start[2] -= capsuleCenter[2];
    traceWork->end[2] -= capsuleCenter[2];

    const WIDE_FLOAT capsuleRadiusRaw =
        capsuleMaxZRaw <
                (WIDE_FLOAT)capsuleMaxsFromCenter[0]
            ? capsuleMaxZRaw
            : (WIDE_FLOAT)capsuleMaxsFromCenter[0];

    traceWork->sphere.use = qtrue;
    traceWork->sphere.radius =
        (float)capsuleRadiusRaw;
    traceWork->sphere.halfheight =
        (float)capsuleMaxZRaw;
    traceWork->sphere.offset[0] = 0.0f;
    traceWork->sphere.offset[1] = 0.0f;
    traceWork->sphere.offset[2] =
        (float)(capsuleMaxZRaw -
                capsuleRadiusRaw);
    traceWork->sphereExtents[0] =
        (float)capsuleRadiusRaw;
    traceWork->sphereExtents[1] =
        (float)capsuleRadiusRaw;
    traceWork->sphereExtents[2] =
        (float)capsuleMaxZRaw;

    CM_TempBoxModel(
        traceWork->mins, traceWork->maxs,
        cm.box_brush->contents, qfalse);
    return CM_SightTraceThroughBrush(
        traceWork, cm.box_brush);
}
