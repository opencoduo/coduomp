#include "compat/crt/format_compat.h"
#include "compat/crt/sqrt_compat.h"
#include "winding.h"

#include "math/q_math.h"
#include "qcommon/q_memory.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>


void Com_Error(errorParm_t code, const char *format, ...);
/*
 * Complete collision-winding subsystem.  The authoritative bodies occupy
 * CoDUOMP.exe 0x004217a0..0x004230d6 and coduo_lnxded
 * 0x08051408..0x08053668.  The supporting Mac client exports the same
 * canonical names.  Whole-function platform bodies are retained where the
 * instruction streams use different x87 operation graphs or spill points.
 */

/* CoDUOMP.exe 0x004217a0; coduo_lnxded 0x08051408. The CRT printf call at
 * 0x004217cb reaches the shared _output floating conversion, so stdout text is
 * written through the shared adapter. */
void PrintWinding(const winding_t *winding)
{
    for (int32_t pointIndex = 0;
         pointIndex < winding->numpoints;
         ++pointIndex) {
        coduo_crt_fprintf(stdout, "(%5.1f, %5.1f, %5.1f)\n",
                          (double)winding->p[pointIndex][0],
                          (double)winding->p[pointIndex][1],
                          (double)winding->p[pointIndex][2]);
    }
}

/* CoDUOMP.exe 0x004217e0; coduo_lnxded 0x08051484. */
winding_t *AllocWinding(int32_t pointCapacity)
{
    size_t byteCount;

    c_active_windings++;
    if (c_active_windings > c_peak_windings) {
        c_peak_windings = c_active_windings;
    }

    byteCount = sizeof(winding_t) + (size_t)pointCapacity * sizeof(((winding_t *)0)->p[0]);

    /* Windows inlines the malloc/null-check/zero-fill body of
     * Z_MallocInternal here (compare 0x004217fd..0x00421826 with
     * 0x00435530..0x00435553).  Linux calls that same zero-filling allocator
     * at 0x080514bf.  The former explicit Com_Memset therefore modeled the
     * Windows allocator's inlined clear a second time. */
    return Z_MallocInternal(byteCount);
}

/* CoDUOMP.exe 0x00421830; coduo_lnxded 0x080514cc. */
void FreeWinding(winding_t *winding)
{
    if (winding->numpoints == CM_WINDING_FREED_SENTINEL) {
        Com_Error(ERR_FATAL, "\x15" "FreeWinding: freed a freed winding");
    }

    winding->numpoints = CM_WINDING_FREED_SENTINEL;
    c_active_windings--;
    Z_FreeInternal(winding);
}

/* CoDUOMP.exe 0x00421870; coduo_lnxded 0x0805150d. */
void RemoveColinearPoints(winding_t *w)
{
    int32_t i, j, k;
    vec3_t v1, v2;
    int32_t nump;
    vec3_t p[CM_WINDING_TEMP_POINT_LIMIT];
    WIDE_FLOAT dot;

    nump = 0;
    for (i = 0; i < w->numpoints; i++) {
        j = (i + 1) % w->numpoints;
        k = (i + w->numpoints - 1) % w->numpoints;
        v1[0] = (float)((WIDE_FLOAT)w->p[j][0] - (WIDE_FLOAT)w->p[i][0]);
        v1[1] = (float)((WIDE_FLOAT)w->p[j][1] - (WIDE_FLOAT)w->p[i][1]);
        v1[2] = (float)((WIDE_FLOAT)w->p[j][2] - (WIDE_FLOAT)w->p[i][2]);
        v2[0] = (float)((WIDE_FLOAT)w->p[i][0] - (WIDE_FLOAT)w->p[k][0]);
        v2[1] = (float)((WIDE_FLOAT)w->p[i][1] - (WIDE_FLOAT)w->p[k][1]);
        v2[2] = (float)((WIDE_FLOAT)w->p[i][2] - (WIDE_FLOAT)w->p[k][2]);
        (void)VectorNormalize2(v1, v1);
        (void)VectorNormalize2(v2, v2);

        dot = ((WIDE_FLOAT)v2[2] * (WIDE_FLOAT)v1[2] + (WIDE_FLOAT)v2[1] * (WIDE_FLOAT)v1[1])
            + (WIDE_FLOAT)v2[0] * (WIDE_FLOAT)v1[0];
        if (dot < (WIDE_FLOAT)CM_WINDING_COLINEAR_DOT_EPSILON) {
            p[nump][0] = w->p[i][0];
            p[nump][1] = w->p[i][1];
            p[nump][2] = w->p[i][2];
            nump++;
        }
    }

    if (nump == w->numpoints) {
        return;
    }

    w->numpoints = nump;
    Com_Memcpy(w->p, p, (size_t)nump * sizeof(p[0]));
}

/* CoDUOMP.exe 0x004219c0; coduo_lnxded 0x080517a4. */
void WindingPlane(const winding_t *w, vec3_t normal, float *dist)
{
    vec3_t v1, v2;

    v1[0] = (float)((WIDE_FLOAT)w->p[1][0] - (WIDE_FLOAT)w->p[0][0]);
    v1[1] = (float)((WIDE_FLOAT)w->p[1][1] - (WIDE_FLOAT)w->p[0][1]);
    v1[2] = (float)((WIDE_FLOAT)w->p[1][2] - (WIDE_FLOAT)w->p[0][2]);
    v2[0] = (float)((WIDE_FLOAT)w->p[2][0] - (WIDE_FLOAT)w->p[0][0]);
    v2[1] = (float)((WIDE_FLOAT)w->p[2][1] - (WIDE_FLOAT)w->p[0][1]);
    v2[2] = (float)((WIDE_FLOAT)w->p[2][2] - (WIDE_FLOAT)w->p[0][2]);

    normal[0] = (float)((WIDE_FLOAT)v2[1] * (WIDE_FLOAT)v1[2] - (WIDE_FLOAT)v2[2] * (WIDE_FLOAT)v1[1]);
    normal[1] = (float)((WIDE_FLOAT)v2[2] * (WIDE_FLOAT)v1[0] - (WIDE_FLOAT)v2[0] * (WIDE_FLOAT)v1[2]);
    normal[2] = (float)((WIDE_FLOAT)v2[0] * (WIDE_FLOAT)v1[1] - (WIDE_FLOAT)v2[1] * (WIDE_FLOAT)v1[0]);
    (void)VectorNormalize2(normal, normal);

    *dist = (float)(((WIDE_FLOAT)w->p[0][0] * (WIDE_FLOAT)normal[0] + (WIDE_FLOAT)w->p[0][2] * (WIDE_FLOAT)normal[2])
                    + (WIDE_FLOAT)w->p[0][1] * (WIDE_FLOAT)normal[1]);
}

/* CoDUOMP.exe 0x00421a70; coduo_lnxded 0x08051863. */
float WindingArea(const winding_t *winding)
{
    float area = 0.0f;
    for (int32_t pointIndex = 2;
         pointIndex < winding->numpoints;
         ++pointIndex) {
        vec3_t edge0;
        vec3_t edge1;
        for (int32_t axis = 0;
             axis < CM_PATCH_VECTOR_AXIS_COUNT;
             ++axis) {
            edge0[axis] = (float)(
                (WIDE_FLOAT)winding->p[pointIndex - 1][axis] -
                (WIDE_FLOAT)winding->p[0][axis]);
            edge1[axis] = (float)(
                (WIDE_FLOAT)winding->p[pointIndex][axis] -
                (WIDE_FLOAT)winding->p[0][axis]);
        }

        vec3_t cross;
        cross[0] = (float)(
            (WIDE_FLOAT)edge1[1] * (WIDE_FLOAT)edge0[2] -
            (WIDE_FLOAT)edge1[2] * (WIDE_FLOAT)edge0[1]);
        cross[1] = (float)(
            (WIDE_FLOAT)edge1[2] * (WIDE_FLOAT)edge0[0] -
            (WIDE_FLOAT)edge1[0] * (WIDE_FLOAT)edge0[2]);
        cross[2] = (float)(
            (WIDE_FLOAT)edge1[0] * (WIDE_FLOAT)edge0[1] -
            (WIDE_FLOAT)edge1[1] * (WIDE_FLOAT)edge0[0]);

        const WIDE_FLOAT lengthSquared =
            ((WIDE_FLOAT)cross[2] * (WIDE_FLOAT)cross[2] +
             (WIDE_FLOAT)cross[1] * (WIDE_FLOAT)cross[1]) +
            (WIDE_FLOAT)cross[0] * (WIDE_FLOAT)cross[0];
        const float length = (float)coduomp_crt_sqrtl(lengthSquared);
        area = (float)((WIDE_FLOAT)length * 0.5L +
                       (WIDE_FLOAT)area);
    }
    return area;
}

/* CoDUOMP.exe 0x00421b60; coduo_lnxded 0x0805199e. */
void WindingBounds(const winding_t *winding, vec3_t mins, vec3_t maxs)
{
    int32_t pointIndex;
    int32_t axis;
    float coordinate;

    mins[0] = mins[1] = mins[2] = (float)CM_WINDING_WORLD_COORD_LIMIT;
    maxs[0] = maxs[1] = maxs[2] = (float)-CM_WINDING_WORLD_COORD_LIMIT;

    for (pointIndex = 0; pointIndex < winding->numpoints; ++pointIndex) {
        for (axis = 0; axis < CM_PATCH_VECTOR_AXIS_COUNT; ++axis) {
            coordinate = winding->p[pointIndex][axis];
            if (coordinate < mins[axis]) {
                mins[axis] = coordinate;
            }
            if (coordinate > maxs[axis]) {
                maxs[axis] = coordinate;
            }
        }
    }
}

/* CoDUOMP.exe 0x00421c00; coduo_lnxded 0x08051a91. */
void WindingCenter(const winding_t *winding, vec3_t center)
{
    center[0] = 0.0f;
    center[1] = 0.0f;
    center[2] = 0.0f;

    for (int32_t pointIndex = 0;
         pointIndex < winding->numpoints;
         ++pointIndex) {
        center[0] = (float)((WIDE_FLOAT)center[0] +
                            (WIDE_FLOAT)winding->p[pointIndex][0]);
        center[1] = (float)((WIDE_FLOAT)center[1] +
                            (WIDE_FLOAT)winding->p[pointIndex][1]);
        center[2] = (float)((WIDE_FLOAT)center[2] +
                            (WIDE_FLOAT)winding->p[pointIndex][2]);
    }

    const WIDE_FLOAT scale = 1.0L / (WIDE_FLOAT)winding->numpoints;
    center[0] = (float)(scale * (WIDE_FLOAT)center[0]);
    center[1] = (float)(scale * (WIDE_FLOAT)center[1]);
    center[2] = (float)(scale * (WIDE_FLOAT)center[2]);
}

/* CoDUOMP.exe 0x00421c60; coduo_lnxded 0x08051b87. */
winding_t *BaseWindingForPlane(const vec3_t normal, float dist)
{
    int32_t i, x;
    float max, v;
    vec3_t org, vright, vup = {0.0f, 0.0f, 0.0f};
    winding_t *w;
    float originMinusRight;
    float originPlusRight;

    max = (float)-CM_WINDING_WORLD_COORD_LIMIT;
    x = -1;
    for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++) {
        v = fabsf(normal[i]);
        if (max < v) {
            x = i;
            max = v;
        }
    }

    if (x == -1) {
        Com_Error(ERR_DROP, "\x15" "BaseWindingForPlane: no axis found");
    }

    if (x < 2) {
        vup[2] = 1.0f;
    } else {
        vup[0] = 1.0f;
    }

    v = (float)(((WIDE_FLOAT)vup[0] * (WIDE_FLOAT)normal[0] + (WIDE_FLOAT)vup[2] * (WIDE_FLOAT)normal[2])
                + (WIDE_FLOAT)vup[1] * (WIDE_FLOAT)normal[1]);
    for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++) {
        vup[i] = (float)((WIDE_FLOAT)vup[i] + (WIDE_FLOAT)-v * (WIDE_FLOAT)normal[i]);
    }
    (void)VectorNormalize2(vup, vup);

    for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++) {
        org[i] = (float)((WIDE_FLOAT)dist * (WIDE_FLOAT)normal[i]);
    }

    vright[0] = (float)((WIDE_FLOAT)vup[1] * (WIDE_FLOAT)normal[2] - (WIDE_FLOAT)vup[2] * (WIDE_FLOAT)normal[1]);
    vright[1] = (float)((WIDE_FLOAT)vup[2] * (WIDE_FLOAT)normal[0] - (WIDE_FLOAT)vup[0] * (WIDE_FLOAT)normal[2]);
    vright[2] = (float)((WIDE_FLOAT)vup[0] * (WIDE_FLOAT)normal[1] - (WIDE_FLOAT)vup[1] * (WIDE_FLOAT)normal[0]);

    for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++) {
        vup[i] = (float)((WIDE_FLOAT)vup[i] * (WIDE_FLOAT)CM_WINDING_WORLD_COORD_LIMIT);
        vright[i] = (float)((WIDE_FLOAT)vright[i] * (WIDE_FLOAT)CM_WINDING_WORLD_COORD_LIMIT);
    }

    w = AllocWinding(4);
    for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++) {
        originMinusRight = (float)((WIDE_FLOAT)org[i] - (WIDE_FLOAT)vright[i]);
        originPlusRight = (float)((WIDE_FLOAT)org[i] + (WIDE_FLOAT)vright[i]);
        w->p[0][i] = (float)((WIDE_FLOAT)originMinusRight + (WIDE_FLOAT)vup[i]);
        w->p[1][i] = (float)((WIDE_FLOAT)originPlusRight + (WIDE_FLOAT)vup[i]);
        w->p[2][i] = (float)((WIDE_FLOAT)originPlusRight - (WIDE_FLOAT)vup[i]);
        w->p[3][i] = (float)((WIDE_FLOAT)originMinusRight - (WIDE_FLOAT)vup[i]);
    }
    w->numpoints = 4;
    return w;
}

/* CoDUOMP.exe 0x00421f50; coduo_lnxded 0x08051ebb. */
winding_t *CopyWinding(const winding_t *winding)
{
    size_t byteCount;
    winding_t *copy;

    copy = AllocWinding(winding->numpoints);
    byteCount = sizeof(winding_t) + (size_t)winding->numpoints * sizeof(winding->p[0]);
    Com_Memcpy(copy, winding, byteCount);
    return copy;
}

/* CoDUOMP.exe 0x00421f80; coduo_lnxded 0x08051f03. */
winding_t *ReverseWinding(const winding_t *winding)
{
    winding_t *const reverse = AllocWinding(winding->numpoints);
    for (int32_t pointIndex = 0;
         pointIndex < winding->numpoints;
         ++pointIndex) {
        const int32_t sourceIndex = winding->numpoints - pointIndex - 1;
        reverse->p[pointIndex][0] = winding->p[sourceIndex][0];
        reverse->p[pointIndex][1] = winding->p[sourceIndex][1];
        reverse->p[pointIndex][2] = winding->p[sourceIndex][2];
    }
    reverse->numpoints = winding->numpoints;
    return reverse;
}
/* CoDUOMP.exe 0x00421fd0; coduo_lnxded 0x08051fe8. */
void ClipWindingEpsilon(const winding_t *in, const vec3_t normal, float dist, float epsilon, winding_t **front,
                        winding_t **back)
{
    float dists[CM_WINDING_TEMP_POINT_LIMIT];
    int32_t sides[CM_WINDING_TEMP_POINT_LIMIT];
    int32_t counts[CM_WINDING_SIDE_COUNT];
    int32_t i, j;
    const float *p1, *p2;
    vec3_t mid;
    winding_t *f, *b;
    int32_t maxpts;
    uint32_t normalBits;

    counts[0] = counts[1] = counts[2] = 0;

    for (i = 0; i < in->numpoints; i++) {
        cm_windingSplitDist = (float)((((WIDE_FLOAT)in->p[i][2] * (WIDE_FLOAT)normal[2]
                                        + (WIDE_FLOAT)in->p[i][0] * (WIDE_FLOAT)normal[0])
                                       + (WIDE_FLOAT)in->p[i][1] * (WIDE_FLOAT)normal[1])
                                      - (WIDE_FLOAT)dist);
        dists[i] = cm_windingSplitDist;

        if (epsilon < cm_windingSplitDist) {
            sides[i] = CM_WINDING_SIDE_FRONT;
        } else if (cm_windingSplitDist < -epsilon) {
            sides[i] = CM_WINDING_SIDE_BACK;
        } else {
            sides[i] = CM_WINDING_SIDE_ON;
        }
        counts[sides[i]]++;
    }

    sides[i] = sides[0];
    dists[i] = dists[0];

    *front = *back = NULL;

    if (!counts[CM_WINDING_SIDE_FRONT]) {
        *back = CopyWinding(in);
        return;
    }
    if (!counts[CM_WINDING_SIDE_BACK]) {
        *front = CopyWinding(in);
        return;
    }

    maxpts = in->numpoints + CM_WINDING_SPLIT_EXTRA_POINTS;

    *front = f = AllocWinding(maxpts);
    *back = b = AllocWinding(maxpts);

    for (i = 0; i < in->numpoints; i++) {
        p1 = in->p[i];

        if (sides[i] == CM_WINDING_SIDE_ON) {
            for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
                f->p[f->numpoints][j] = p1[j];
            }
            f->numpoints++;
            for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
                b->p[b->numpoints][j] = p1[j];
            }
            b->numpoints++;
            continue;
        }

        if (sides[i] == CM_WINDING_SIDE_FRONT) {
            for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
                f->p[f->numpoints][j] = p1[j];
            }
            f->numpoints++;
        }
        if (sides[i] == CM_WINDING_SIDE_BACK) {
            for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
                b->p[b->numpoints][j] = p1[j];
            }
            b->numpoints++;
        }

        if (sides[i + 1] == CM_WINDING_SIDE_ON || sides[i + 1] == sides[i]) {
            continue;
        }

        p2 = in->p[(i + 1) % in->numpoints];

        cm_windingSplitDist = (float)((WIDE_FLOAT)dists[i] / ((WIDE_FLOAT)dists[i] - (WIDE_FLOAT)dists[i + 1]));
        for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
            memcpy(&normalBits, &normal[j], sizeof(normalBits));
            if (normalBits == UINT32_C(0x3f800000)) {
                mid[j] = dist;
            } else if (normalBits == UINT32_C(0xbf800000)) {
                mid[j] = -dist;
            } else {
                mid[j] = (float)((WIDE_FLOAT)p1[j] + ((WIDE_FLOAT)p2[j] - (WIDE_FLOAT)p1[j]) * (WIDE_FLOAT)cm_windingSplitDist);
            }
        }

        for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
            f->p[f->numpoints][j] = mid[j];
        }
        f->numpoints++;
        for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
            b->p[b->numpoints][j] = mid[j];
        }
        b->numpoints++;
    }

    if (f->numpoints > maxpts || b->numpoints > maxpts) {
        Com_Error(ERR_DROP, "\x15" "ClipWinding: points exceeded estimate");
    }
    if (f->numpoints > CM_WINDING_MAX_POINTS || b->numpoints > CM_WINDING_MAX_POINTS) {
        Com_Error(ERR_DROP, "\x15" "ClipWinding: MAX_POINTS_ON_WINDING");
    }
}

/* CoDUOMP.exe 0x004227b0; coduo_lnxded 0x08052cfd. */
winding_t *ChopWinding(winding_t *winding,
                       const vec3_t normal, float distance)
{
    winding_t *front;
    winding_t *back;
    ClipWindingEpsilon(winding, normal, distance,
                       CM_WINDING_CLIP_EPSILON, &front, &back);
    FreeWinding(winding);
    if (back != NULL) {
        FreeWinding(back);
    }
    return front;
}

/* CoDUOMP.exe 0x00422450; coduo_lnxded 0x0805275d. */
void ChopWindingInPlace(winding_t **inout, const vec3_t normal, float dist, float epsilon)
{
    winding_t *in;
    float dists[CM_WINDING_TEMP_POINT_LIMIT];
    int32_t sides[CM_WINDING_TEMP_POINT_LIMIT];
    int32_t counts[CM_WINDING_SIDE_COUNT];
    int32_t i, j;
    const float *p1, *p2;
    vec3_t mid;
    winding_t *f;
    int32_t maxpts;
    uint32_t normalBits;

    in = *inout;
    counts[0] = counts[1] = counts[2] = 0;

    for (i = 0; i < in->numpoints; i++) {
        cm_windingChopDist = (float)((((WIDE_FLOAT)in->p[i][2] * (WIDE_FLOAT)normal[2]
                                       + (WIDE_FLOAT)in->p[i][0] * (WIDE_FLOAT)normal[0])
                                      + (WIDE_FLOAT)in->p[i][1] * (WIDE_FLOAT)normal[1])
                                     - (WIDE_FLOAT)dist);
        dists[i] = cm_windingChopDist;

        if (epsilon < cm_windingChopDist) {
            sides[i] = CM_WINDING_SIDE_FRONT;
        } else if (cm_windingChopDist < -epsilon) {
            sides[i] = CM_WINDING_SIDE_BACK;
        } else {
            sides[i] = CM_WINDING_SIDE_ON;
        }
        counts[sides[i]]++;
    }

    sides[i] = sides[0];
    dists[i] = dists[0];

    if (!counts[CM_WINDING_SIDE_FRONT]) {
        FreeWinding(in);
        *inout = NULL;
        return;
    }
    if (!counts[CM_WINDING_SIDE_BACK]) {
        return;
    }

    maxpts = in->numpoints + CM_WINDING_SPLIT_EXTRA_POINTS;

    f = AllocWinding(maxpts);

    for (i = 0; i < in->numpoints; i++) {
        p1 = in->p[i];

        /* 0x004225f6..0x00422622 keeps an on-plane point and moves to the
         * next point without generating a split point. */
        if (sides[i] == CM_WINDING_SIDE_ON) {
            for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
                f->p[f->numpoints][j] = p1[j];
            }
            f->numpoints++;
            continue;
        }

        if (sides[i] == CM_WINDING_SIDE_FRONT) {
            for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
                f->p[f->numpoints][j] = p1[j];
            }
            f->numpoints++;
        }

        if (sides[i + 1] == CM_WINDING_SIDE_ON || sides[i + 1] == sides[i]) {
            continue;
        }

        p2 = in->p[(i + 1) % in->numpoints];

        cm_windingChopDist = (float)((WIDE_FLOAT)dists[i] / ((WIDE_FLOAT)dists[i] - (WIDE_FLOAT)dists[i + 1]));
        for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
            memcpy(&normalBits, &normal[j], sizeof(normalBits));
            if (normalBits == UINT32_C(0x3f800000)) {
                mid[j] = dist;
            } else if (normalBits == UINT32_C(0xbf800000)) {
                mid[j] = -dist;
            } else {
                mid[j] = (float)((WIDE_FLOAT)p1[j] + ((WIDE_FLOAT)p2[j] - (WIDE_FLOAT)p1[j]) * (WIDE_FLOAT)cm_windingChopDist);
            }
        }

        for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
            f->p[f->numpoints][j] = mid[j];
        }
        f->numpoints++;
    }

    if (f->numpoints > maxpts) {
        Com_Error(ERR_DROP, "\x15" "ClipWinding: points exceeded estimate");
    }
    if (f->numpoints > CM_WINDING_MAX_POINTS) {
        Com_Error(ERR_DROP, "\x15" "ClipWinding: MAX_POINTS_ON_WINDING");
    }

    FreeWinding(in);
    *inout = f;
}

/* CoDUOMP.exe 0x00422850; coduo_lnxded 0x08052d53. */
void CheckWinding(const winding_t *w)
{
    int32_t i, j;
    const float *p1, *p2;
    float d, edgedist;
    vec3_t dir, edgenormal, facenormal;
    float area;
    float facedist;
    WIDE_FLOAT edgeLengthSquared;
    float edgeLength;

    if (w->numpoints < CM_WINDING_MIN_POINT_COUNT) {
        Com_Error(ERR_DROP, "\x15" "CheckWinding: %i points", w->numpoints);
    }

    area = WindingArea(w);
    if (area < CM_WINDING_MIN_AREA) {
        Com_Error(ERR_DROP, "\x15" "CheckWinding: %f area", (double)area);
    }

    WindingPlane(w, facenormal, &facedist);

    for (i = 0; i < w->numpoints; i++) {
        p1 = w->p[i];

        for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
            if (p1[j] > (float)CM_WINDING_WORLD_COORD_LIMIT || p1[j] < (float)-CM_WINDING_WORLD_COORD_LIMIT) {
                Com_Error(ERR_DROP, "\x15" "CheckFace: BUGUS_RANGE: %f", (double)p1[j]);
            }
        }

        j = i + 1 == w->numpoints ? 0 : i + 1;

        d = (float)((((WIDE_FLOAT)p1[0] * (WIDE_FLOAT)facenormal[0] + (WIDE_FLOAT)p1[2] * (WIDE_FLOAT)facenormal[2])
                     + (WIDE_FLOAT)p1[1] * (WIDE_FLOAT)facenormal[1])
                    - (WIDE_FLOAT)facedist);
        if (d < -CM_WINDING_CLIP_EPSILON || d > CM_WINDING_CLIP_EPSILON) {
            Com_Error(ERR_DROP, "\x15" "CheckWinding: point off plane");
        }

        p2 = w->p[j];
        dir[0] = (float)((WIDE_FLOAT)p2[0] - (WIDE_FLOAT)p1[0]);
        dir[1] = (float)((WIDE_FLOAT)p2[1] - (WIDE_FLOAT)p1[1]);
        dir[2] = (float)((WIDE_FLOAT)p2[2] - (WIDE_FLOAT)p1[2]);

        edgeLengthSquared = ((WIDE_FLOAT)dir[2] * (WIDE_FLOAT)dir[2] + (WIDE_FLOAT)dir[1] * (WIDE_FLOAT)dir[1])
            + (WIDE_FLOAT)dir[0] * (WIDE_FLOAT)dir[0];
        edgeLength = (float)coduomp_crt_sqrtl(edgeLengthSquared);
        if (edgeLength < CM_WINDING_CLIP_EPSILON) {
            Com_Error(ERR_DROP, "\x15" "CheckWinding: degenerate edge");
        }

        CrossProduct(facenormal, dir, edgenormal);
        (void)VectorNormalize2(edgenormal, edgenormal);

        edgedist = (float)(((WIDE_FLOAT)edgenormal[0] * (WIDE_FLOAT)p1[0] + (WIDE_FLOAT)edgenormal[2] * (WIDE_FLOAT)p1[2])
                           + (WIDE_FLOAT)edgenormal[1] * (WIDE_FLOAT)p1[1]);
        edgedist = (float)((WIDE_FLOAT)edgedist + (WIDE_FLOAT)CM_WINDING_CLIP_EPSILON);

        for (j = 0; j < w->numpoints; j++) {
            if (j == i) {
                continue;
            }
            d = (float)(((WIDE_FLOAT)edgenormal[2] * (WIDE_FLOAT)w->p[j][2] + (WIDE_FLOAT)edgenormal[0] * (WIDE_FLOAT)w->p[j][0])
                        + (WIDE_FLOAT)edgenormal[1] * (WIDE_FLOAT)w->p[j][1]);
            if (edgedist < d) {
                Com_Error(ERR_DROP, "\x15" "CheckWinding: non-convex");
            }
        }
    }
}

/* CoDUOMP.exe 0x00422af0; coduo_lnxded 0x08053092. */
int32_t WindingOnPlaneSide(const winding_t *w, const vec3_t normal, float dist)
{
    qboolean front, back;
    int32_t i;
    WIDE_FLOAT d;

    front = qfalse;
    back = qfalse;
    for (i = 0; i < w->numpoints; i++) {
        d = ((WIDE_FLOAT)w->p[i][0] * (WIDE_FLOAT)normal[0] + (WIDE_FLOAT)w->p[i][2] * (WIDE_FLOAT)normal[2])
            + (WIDE_FLOAT)w->p[i][1] * (WIDE_FLOAT)normal[1] - (WIDE_FLOAT)dist;
        if (d < -(WIDE_FLOAT)CM_WINDING_CLIP_EPSILON) {
            if (front) {
                return CM_WINDING_SIDE_CROSS;
            }
            back = qtrue;
            continue;
        }
        if (d > (WIDE_FLOAT)CM_WINDING_CLIP_EPSILON) {
            if (back) {
                return CM_WINDING_SIDE_CROSS;
            }
            front = qtrue;
            continue;
        }
    }

    if (back) {
        return CM_WINDING_SIDE_BACK;
    }
    if (front) {
        return CM_WINDING_SIDE_FRONT;
    }
    return CM_WINDING_SIDE_ON;
}

/* CoDUOMP.exe 0x00422b90; coduo_lnxded 0x080531a5. */
void AddWindingToConvexHull(const winding_t *source,
                            winding_t **winding,
                            const vec3_t normal)
{
    if (*winding == NULL) {
        *winding = CopyWinding(source);
        return;
    }

    int32_t mergedPointCount = (*winding)->numpoints;
    vec3_t mergedPoints[CM_WINDING_MERGE_POINT_LIMIT];
    vec3_t newPoints[CM_WINDING_MERGE_POINT_LIMIT];
    vec3_t edgeNormals[CM_WINDING_MERGE_POINT_LIMIT];
    qboolean keepEdge[CM_WINDING_MERGE_POINT_LIMIT];

    Com_Memcpy(mergedPoints, (*winding)->p,
               (size_t)mergedPointCount * sizeof(mergedPoints[0]));

    for (int32_t sourcePointIndex = 0;
         sourcePointIndex < source->numpoints;
         ++sourcePointIndex) {
        const float *const sourcePoint =
            source->p[sourcePointIndex];

        for (int32_t pointIndex = 0;
             pointIndex < mergedPointCount;
             ++pointIndex) {
            const int32_t nextPointIndex =
                (pointIndex + 1) % mergedPointCount;
            vec3_t edge;
            for (int32_t axis = 0;
                 axis < CM_PATCH_VECTOR_AXIS_COUNT;
                 ++axis) {
                edge[axis] = (float)(
                    (WIDE_FLOAT)mergedPoints[nextPointIndex][axis] -
                    (WIDE_FLOAT)mergedPoints[pointIndex][axis]);
            }
            (void)VectorNormalize2(edge, edge);
            edgeNormals[pointIndex][0] = (float)(
                (WIDE_FLOAT)edge[2] * (WIDE_FLOAT)normal[1] -
                (WIDE_FLOAT)edge[1] * (WIDE_FLOAT)normal[2]);
            edgeNormals[pointIndex][1] = (float)(
                (WIDE_FLOAT)edge[0] * (WIDE_FLOAT)normal[2] -
                (WIDE_FLOAT)edge[2] * (WIDE_FLOAT)normal[0]);
            edgeNormals[pointIndex][2] = (float)(
                (WIDE_FLOAT)edge[1] * (WIDE_FLOAT)normal[0] -
                (WIDE_FLOAT)edge[0] * (WIDE_FLOAT)normal[1]);
        }

        qboolean pointOutside = qfalse;
        for (int32_t pointIndex = 0;
             pointIndex < mergedPointCount;
             ++pointIndex) {
            vec3_t delta;
            for (int32_t axis = 0;
                 axis < CM_PATCH_VECTOR_AXIS_COUNT;
                 ++axis) {
                delta[axis] = (float)(
                    (WIDE_FLOAT)sourcePoint[axis] -
                    (WIDE_FLOAT)mergedPoints[pointIndex][axis]);
            }

            const float edgeDistance = (float)(
                ((WIDE_FLOAT)delta[2] *
                     (WIDE_FLOAT)edgeNormals[pointIndex][2] +
                 (WIDE_FLOAT)delta[1] *
                     (WIDE_FLOAT)edgeNormals[pointIndex][1]) +
                (WIDE_FLOAT)delta[0] *
                    (WIDE_FLOAT)edgeNormals[pointIndex][0]);
            if (edgeDistance >= CM_WINDING_CLIP_EPSILON) {
                pointOutside = qtrue;
            }
            keepEdge[pointIndex] =
                edgeDistance >= -CM_WINDING_CLIP_EPSILON
                    ? qtrue : qfalse;
        }

        if (pointOutside == qfalse) {
            continue;
        }

        int32_t startEdge = 0;
        while (startEdge < mergedPointCount &&
               (keepEdge[startEdge % mergedPointCount] != qfalse ||
                keepEdge[(startEdge + 1) % mergedPointCount] == qfalse)) {
            startEdge++;
        }
        if (startEdge == mergedPointCount) {
            continue;
        }

        newPoints[0][0] = sourcePoint[0];
        newPoints[0][1] = sourcePoint[1];
        newPoints[0][2] = sourcePoint[2];
        int32_t newPointCount = 1;
        startEdge = (startEdge + 1) % mergedPointCount;

        for (int32_t pointOffset = 0;
             pointOffset < mergedPointCount;
             ++pointOffset) {
            const int32_t edgeIndex =
                (startEdge + pointOffset) % mergedPointCount;
            const int32_t nextPointIndex =
                (startEdge + pointOffset + 1) % mergedPointCount;
            if (keepEdge[edgeIndex] == qfalse ||
                keepEdge[nextPointIndex] == qfalse) {
                newPoints[newPointCount][0] =
                    mergedPoints[nextPointIndex][0];
                newPoints[newPointCount][1] =
                    mergedPoints[nextPointIndex][1];
                newPoints[newPointCount][2] =
                    mergedPoints[nextPointIndex][2];
                newPointCount++;
            }
        }

        mergedPointCount = newPointCount;
        Com_Memcpy(mergedPoints, newPoints,
                   (size_t)newPointCount * sizeof(newPoints[0]));
    }

    FreeWinding(*winding);
    winding_t *const merged = AllocWinding(mergedPointCount);
    merged->numpoints = mergedPointCount;
    *winding = merged;
    Com_Memcpy(merged->p, mergedPoints,
               (size_t)mergedPointCount * sizeof(mergedPoints[0]));
}
