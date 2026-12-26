#include "backend.h"

#include "gl_state.h"
#include "renderer_cvars.h"

/* Source: CoDUOMP.exe 0x004e3300..0x004e390e.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e3300_004e390e.mcode.
 * Provisional name: the Windows body performs the established id-renderer
 * R_CullLocalBox operation. LTCG unrolled all eight local bounds corners and
 * their orientation transforms before the four-plane classification. */
cull_result_t R_CullLocalBox(const vec3_t bounds[2])
{
    int32_t i;
    int32_t j;
    vec3_t transformed[8];
    float dists[8];
    vec3_t v;
    const renderer_frustum_plane_t *frust;
    int32_t anyBack;
    int32_t front;
    int32_t back;
    float xAfterAxis0;
    float xAfterAxis1;
    float yAfterAxis1;
    float zAfterAxis0;
    WIDE_FLOAT distanceRaw;

    if (r_nocull->integer != 0)
        return CULL_CLIP;

    for (i = 0; i < 8; i++) {
        v[0] = bounds[i & 1][0];
        v[1] = bounds[(i >> 1) & 1][1];
        v[2] = bounds[(i >> 2) & 1][2];

        /* 0x004e331f..0x004e3892 uses a stable x87 schedule for all eight
         * unrolled corners. X rounds after each first two additions, Y keeps
         * origin+axis0 live until axis1, and Z keeps axis1 live until axis2. */
        xAfterAxis0 = (float)((WIDE_FLOAT)tr.orientation.origin[0] + (WIDE_FLOAT)tr.orientation.axis[0][0] * (WIDE_FLOAT)v[0]);
        xAfterAxis1 = (float)((WIDE_FLOAT)xAfterAxis0 + (WIDE_FLOAT)tr.orientation.axis[1][0] * (WIDE_FLOAT)v[1]);
        transformed[i][0] = (float)((WIDE_FLOAT)xAfterAxis1 + (WIDE_FLOAT)tr.orientation.axis[2][0] * (WIDE_FLOAT)v[2]);

        yAfterAxis1 = (float)(((WIDE_FLOAT)tr.orientation.axis[0][1] * (WIDE_FLOAT)v[0] + (WIDE_FLOAT)tr.orientation.origin[1]) +
                              (WIDE_FLOAT)tr.orientation.axis[1][1] * (WIDE_FLOAT)v[1]);
        transformed[i][1] = (float)((WIDE_FLOAT)yAfterAxis1 + (WIDE_FLOAT)tr.orientation.axis[2][1] * (WIDE_FLOAT)v[2]);

        zAfterAxis0 = (float)((WIDE_FLOAT)tr.orientation.axis[0][2] * (WIDE_FLOAT)v[0] + (WIDE_FLOAT)tr.orientation.origin[2]);
        transformed[i][2] = (float)(((WIDE_FLOAT)tr.orientation.axis[1][2] * (WIDE_FLOAT)v[1] + (WIDE_FLOAT)zAfterAxis0) +
                                    (WIDE_FLOAT)tr.orientation.axis[2][2] * (WIDE_FLOAT)v[2]);
    }

    anyBack = 0;
    for (i = 0; i < R_FRUSTUM_PLANE_COUNT; i++) {
        frust = &tr.viewParms.frustum[i];

        front = back = 0;
        for (j = 0; j < 8; j++) {
            /* 0x004e389c..0x004e38ba stores the dot as float for its local
             * copy, but the plane comparison consumes the retained x87 sum. */
            distanceRaw = ((WIDE_FLOAT)transformed[j][2] * (WIDE_FLOAT)frust->normal[2] +
                           (WIDE_FLOAT)transformed[j][1] * (WIDE_FLOAT)frust->normal[1]) +
                          (WIDE_FLOAT)transformed[j][0] * (WIDE_FLOAT)frust->normal[0];
            dists[j] = (float)distanceRaw;
            (void)dists;
            if (distanceRaw > (WIDE_FLOAT)frust->distance) {
                front = 1;
                if (back)
                    break;
            } else {
                back = 1;
            }
        }
        if (!front)
            return CULL_OUT;
        anyBack |= back;
    }

    if (!anyBack)
        return CULL_IN;

    return CULL_CLIP;
}

/* Source: CoDUOMP.exe 0x004e3910..0x004e392b.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e3910_004e392b.mcode.
 * Provisional name: role and call pair prove the conventional renderer helper
 * R_CullLocalPointAndRadius. */
cull_result_t R_CullLocalPointAndRadius(const vec3_t point, float radius)
{
    vec3_t worldPoint;

    R_LocalPointToWorld(point, worldPoint);
    return R_CullPointAndRadius(worldPoint, radius);
}

/* Source: CoDUOMP.exe 0x004e3930..0x004e39a8.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e3930_004e39a8.mcode.
 * Name and source-level argument roles: same-module Mac symbol
 * R_CullPointAndRadius. The Windows body tests the four front-end frustum
 * planes and returns the original in/clip/out classification. */
cull_result_t R_CullPointAndRadius(const vec3_t point, float radius)
{
    int32_t planeIndex;
    WIDE_FLOAT dist;
    const renderer_frustum_plane_t *frust;
    qboolean mightBeClipped = qfalse;

    if (r_nocull->integer != 0)
        return CULL_CLIP;

    for (planeIndex = 0; planeIndex < R_FRUSTUM_PLANE_COUNT; ++planeIndex) {
        frust = &tr.viewParms.frustum[planeIndex];
        /* 0x004e3957..0x004e3982 keeps the dot/distance result in x87 for
         * both radius comparisons. */
        dist = (((WIDE_FLOAT)frust->normal[0] * (WIDE_FLOAT)point[0] + (WIDE_FLOAT)frust->normal[2] * (WIDE_FLOAT)point[2]) +
                (WIDE_FLOAT)frust->normal[1] * (WIDE_FLOAT)point[1]) -
               (WIDE_FLOAT)frust->distance;
        if (dist < -(WIDE_FLOAT)radius)
            return CULL_OUT;
        else if (dist <= (WIDE_FLOAT)radius)
            mightBeClipped = qtrue;
    }

    if (mightBeClipped)
        return CULL_CLIP;
    return CULL_IN;
}

/* Source: CoDUOMP.exe 0x004e39b0..0x004e3a13.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e39b0_004e3a13.mcode.
 * Name: same-module Mac symbol R_LocalNormalToWorld. */
void R_LocalNormalToWorld(const vec3_t local, vec3_t world)
{
    /* 0x004e39b0..0x004e3a0f stores once after the complete
     * (axis0*X + axis2*Z) + axis1*Y x87 graph. */
    world[0] = (float)(((WIDE_FLOAT)tr.orientation.axis[0][0] * (WIDE_FLOAT)local[0] + (WIDE_FLOAT)tr.orientation.axis[2][0] * (WIDE_FLOAT)local[2]) +
                       (WIDE_FLOAT)tr.orientation.axis[1][0] * (WIDE_FLOAT)local[1]);
    world[1] = (float)(((WIDE_FLOAT)tr.orientation.axis[0][1] * (WIDE_FLOAT)local[0] + (WIDE_FLOAT)tr.orientation.axis[2][1] * (WIDE_FLOAT)local[2]) +
                       (WIDE_FLOAT)tr.orientation.axis[1][1] * (WIDE_FLOAT)local[1]);
    world[2] = (float)(((WIDE_FLOAT)tr.orientation.axis[0][2] * (WIDE_FLOAT)local[0] + (WIDE_FLOAT)tr.orientation.axis[2][2] * (WIDE_FLOAT)local[2]) +
                       (WIDE_FLOAT)tr.orientation.axis[1][2] * (WIDE_FLOAT)local[1]);
}

/* Source: CoDUOMP.exe 0x004e3a20..0x004e3a95.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e3a20_004e3a95.mcode.
 * Provisional name: the body is R_LocalNormalToWorld plus the orientation
 * origin, and the caller at 0x004e3910 uses it to cull a local point. */
void R_LocalPointToWorld(const vec3_t local, vec3_t world)
{
    /* 0x004e3a20..0x004e3a91 adds the origin to the complete retained
     * local-normal transform before the sole binary32 store. */
    world[0] = (float)((((WIDE_FLOAT)tr.orientation.axis[0][0] * (WIDE_FLOAT)local[0] + (WIDE_FLOAT)tr.orientation.axis[2][0] * (WIDE_FLOAT)local[2]) +
                        (WIDE_FLOAT)tr.orientation.axis[1][0] * (WIDE_FLOAT)local[1]) +
                       (WIDE_FLOAT)tr.orientation.origin[0]);
    world[1] = (float)((((WIDE_FLOAT)tr.orientation.axis[0][1] * (WIDE_FLOAT)local[0] + (WIDE_FLOAT)tr.orientation.axis[2][1] * (WIDE_FLOAT)local[2]) +
                        (WIDE_FLOAT)tr.orientation.axis[1][1] * (WIDE_FLOAT)local[1]) +
                       (WIDE_FLOAT)tr.orientation.origin[1]);
    world[2] = (float)((((WIDE_FLOAT)tr.orientation.axis[0][2] * (WIDE_FLOAT)local[0] + (WIDE_FLOAT)tr.orientation.axis[2][2] * (WIDE_FLOAT)local[2]) +
                        (WIDE_FLOAT)tr.orientation.axis[1][2] * (WIDE_FLOAT)local[1]) +
                       (WIDE_FLOAT)tr.orientation.origin[2]);
}
