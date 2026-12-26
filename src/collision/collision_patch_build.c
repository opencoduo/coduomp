#include "collision_patch_build.h"
#include "collision_queries.h"

#include "math/q_math.h"
#include "qcommon/hunk.h"

#include <math.h>
#include <stddef.h>
#include <string.h>


/*
 * Complete curved-patch collision builder shared by the Windows client engine
 * and the Linux dedicated engine.  The retained function boundaries and
 * control flow agree across both binaries.  Whole-function behavior bodies are
 * used only where the original instruction streams differ in operation order
 * or binary32 spill points; storage duration and allocator differences stay at
 * the affected declarations and call sites.
 */

void Com_DPrintf(const char *format, ...);
void Com_Error(errorParm_t code, const char *format, ...);
void *Com_Memcpy(void *destination, const void *source, size_t count);
void *Com_Memset(void *destination, int value, size_t count);
void Com_Printf(const char *format, ...);

enum {
    CM_PATCH_BEVEL_AXIS_MIN = -1,
    CM_PATCH_BEVEL_AXIS_MAX = 1,
    CM_PATCH_EDGE_BOTTOM = 0,
    CM_PATCH_EDGE_RIGHT = 1,
    CM_PATCH_EDGE_TOP = 2,
    CM_PATCH_EDGE_LEFT = 3,
    CM_PATCH_EDGE_DIAGONAL_DESCENDING = 4,
    CM_PATCH_EDGE_DIAGONAL_ASCENDING = 5,
    CM_PATCH_BORDER_INWARD_LOWER_TRIANGLE = 0,
    CM_PATCH_BORDER_INWARD_UPPER_TRIANGLE = 1,
    CM_PATCH_BORDER_INWARD_QUAD = -1,
    CM_PATCH_HUNK_ALIGNMENT = 32,
    CM_PATCH_WORLD_COORD_LIMIT = 131072
};

/* The executable compares the normalized edge and point-plane distances to
 * double constants. ChopWindingInPlace receives the separately rounded float
 * 0.1f argument at both call sites. */
static const double CM_PATCH_BEVEL_EDGE_LENGTH_MIN = 0.5;
static const double CM_PATCH_BEVEL_PLANE_EPSILON = 0.1;
static const float CM_PATCH_CHOP_EPSILON = 0.10000000149011612f;
static const double CM_PATCH_GRID_POINT_EPSILON = 0.1;
static const double CM_PATCH_PLANE_NORMAL_EPSILON = 0.0001;
static const double CM_PATCH_PLANE_DISTANCE_EPSILON = 0.02;
static const double CM_PATCH_POINT_PLANE_EPSILON = 0.1;

/* Windows original storage: 0x008d09b0, preceded by numPlanes at
 * 0x008d09ac.  Both original builders populate one private 4096-plane work
 * bank per binary; the complete shared subsystem therefore owns that bank. */
patchPlane_t planes[CM_PATCH_PLANE_LIMIT];
int32_t numPlanes;
int32_t c_active_windings; /* original 0x0494ddac */
int32_t c_peak_windings; /* original 0x0494ddb0 */
float cm_windingSplitDist; /* original 0x008e49b0 */
float cm_windingChopDist; /* original 0x008e49b4 */


/* NOT_FROM_ORIGINAL_SOURCE: typed factoring of the repeated four-dword plane
 * loads and optional sign flip in CM_AddFacetBevels. */
static void CM_LoadPatchFacetPlane(int32_t planeIndex, qboolean inward,
                                   vec4_t plane)
{
    plane[0] = planes[planeIndex].normal[0];
    plane[1] = planes[planeIndex].normal[1];
    plane[2] = planes[planeIndex].normal[2];
    plane[3] = planes[planeIndex].dist;

    if (inward == qfalse) {
        plane[0] = -plane[0];
        plane[1] = -plane[1];
        plane[2] = -plane[2];
        plane[3] = -plane[3];
    }
}

/* Source: CoDUOMP.exe 0x0041e310..0x0041e3ff.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041e310_0041e3ff.mcode.
 * Name: exact same-module Mac symbol CM_PlaneEqual. The normal tolerance is
 * the original double 0.0001 (0x3f1a36e2eb1c432d), and the distance tolerance
 * is double 0.02 (0x3f947ae147ae147b). Both comparisons are strict. */
qboolean CM_PlaneEqual(const vec4_t left, const vec4_t right, qboolean *flipped)
{
    if (fabsl((WIDE_FLOAT)right[0] - (WIDE_FLOAT)left[0]) < (WIDE_FLOAT)CM_PATCH_PLANE_NORMAL_EPSILON &&
        fabsl((WIDE_FLOAT)right[1] - (WIDE_FLOAT)left[1]) < (WIDE_FLOAT)CM_PATCH_PLANE_NORMAL_EPSILON &&
        fabsl((WIDE_FLOAT)right[2] - (WIDE_FLOAT)left[2]) < (WIDE_FLOAT)CM_PATCH_PLANE_NORMAL_EPSILON &&
        fabsl((WIDE_FLOAT)right[3] - (WIDE_FLOAT)left[3]) < (WIDE_FLOAT)CM_PATCH_PLANE_DISTANCE_EPSILON) {
        *flipped = qfalse;
        return qtrue;
    }

    if (fabsl((WIDE_FLOAT)right[0] + (WIDE_FLOAT)left[0]) < (WIDE_FLOAT)CM_PATCH_PLANE_NORMAL_EPSILON &&
        fabsl((WIDE_FLOAT)right[1] + (WIDE_FLOAT)left[1]) < (WIDE_FLOAT)CM_PATCH_PLANE_NORMAL_EPSILON &&
        fabsl((WIDE_FLOAT)right[2] + (WIDE_FLOAT)left[2]) < (WIDE_FLOAT)CM_PATCH_PLANE_NORMAL_EPSILON &&
        fabsl((WIDE_FLOAT)right[3] + (WIDE_FLOAT)left[3]) < (WIDE_FLOAT)CM_PATCH_PLANE_DISTANCE_EPSILON) {
        *flipped = qtrue;
        return qtrue;
    }

    return qfalse;
}

/* Source: CoDUOMP.exe 0x0041e400..0x0041e45f.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041e400_0041e45f.mcode.
 * Name: exact same-module Mac symbol CM_SnapVector. Only the first component
 * within the strict double 0.0001 tolerance is used. */
void CM_SnapVector(vec3_t normal)
{
    int32_t i;

    for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++) {
        if (fabsl((WIDE_FLOAT)normal[i] - 1.0L) < (WIDE_FLOAT)CM_PATCH_PLANE_NORMAL_EPSILON) {
            normal[0] = 0.0f;
            normal[1] = 0.0f;
            normal[2] = 0.0f;
            normal[i] = 1.0f;
            break;
        }
        if (fabsl((WIDE_FLOAT)normal[i] + 1.0L) < (WIDE_FLOAT)CM_PATCH_PLANE_NORMAL_EPSILON) {
            normal[0] = 0.0f;
            normal[1] = 0.0f;
            normal[2] = 0.0f;
            normal[i] = -1.0f;
            break;
        }
    }
}

/* Source: CoDUOMP.exe 0x0041e460..0x0041e535.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041e460_0041e535.mcode.
 * Name: exact same-module Mac symbol CM_FindPlane2. */
int32_t CM_FindPlane2(const vec4_t plane, qboolean *flipped)
{
    int32_t i;

    for (i = 0; i < numPlanes; i++) {
        const vec4_t storedPlane = {planes[i].normal[0], planes[i].normal[1], planes[i].normal[2], planes[i].dist};

        if (CM_PlaneEqual(plane, storedPlane, flipped))
            return i;
    }

    if (numPlanes == CM_PATCH_PLANE_LIMIT)
        Com_Error(ERR_DROP, "\x15" "MAX_PATCH_PLANES");

    planes[numPlanes].normal[0] = plane[0];
    planes[numPlanes].normal[1] = plane[1];
    planes[numPlanes].normal[2] = plane[2];
    planes[numPlanes].dist = plane[3];
    planes[numPlanes].signbits = CM_SignbitsForNormal(plane);
    numPlanes++;
    *flipped = qfalse;
    return numPlanes - 1;
}

/* Source: CoDUOMP.exe 0x0041da80..0x0041db38.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041da80_0041db38.mcode.
 * Name: exact same-module Mac symbol CM_PlaneFromPoints. This collision-local
 * variant is instruction-identical to the engine's later PlaneFromPoints
 * body, but writes the plane into a plain vec4_t. Each edge and cross-product
 * component is rounded to float at its original stack/output store. */
qboolean CM_PlaneFromPoints(vec4_t plane, const vec3_t point0, const vec3_t point1, const vec3_t point2)
{
    vec3_t d1;
    vec3_t d2;
    int32_t axis;

    for (axis = 0; axis < CM_PATCH_VECTOR_AXIS_COUNT; axis++) {
        d1[axis] = (float)((WIDE_FLOAT)point1[axis] - (WIDE_FLOAT)point0[axis]);
        d2[axis] = (float)((WIDE_FLOAT)point2[axis] - (WIDE_FLOAT)point0[axis]);
    }

    plane[0] = (float)((WIDE_FLOAT)d2[1] * (WIDE_FLOAT)d1[2] - (WIDE_FLOAT)d2[2] * (WIDE_FLOAT)d1[1]);
    plane[1] = (float)((WIDE_FLOAT)d2[2] * (WIDE_FLOAT)d1[0] - (WIDE_FLOAT)d2[0] * (WIDE_FLOAT)d1[2]);
    plane[2] = (float)((WIDE_FLOAT)d2[0] * (WIDE_FLOAT)d1[1] - (WIDE_FLOAT)d2[1] * (WIDE_FLOAT)d1[0]);

    if (VectorNormalize(plane) == 0.0f)
        return qfalse;

    plane[3] = (float)(((WIDE_FLOAT)plane[0] * (WIDE_FLOAT)point0[0] + (WIDE_FLOAT)plane[1] * (WIDE_FLOAT)point0[1]) +
                       (WIDE_FLOAT)plane[2] * (WIDE_FLOAT)point0[2]);
    return qtrue;
}

/* Source: CoDUOMP.exe 0x0041db40..0x0041db97.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041db40_0041db98.mcode.
 * Name and signature: exact same-module Mac symbol CM_NeedsSubdivision.
 * MSVC also inlines this body into CM_SubdivideGridColumns. */
qboolean CM_NeedsSubdivision(
    const vec3_t point0, const vec3_t point1,
    const vec3_t point2, int32_t maxError)
{
    WIDE_FLOAT bend[3];

    for (int32_t axis = 0;
         axis < CM_PATCH_VECTOR_AXIS_COUNT;
         ++axis) {
        bend[axis] =
            ((WIDE_FLOAT)point0[axis] +
             (WIDE_FLOAT)point2[axis]) -
            ((WIDE_FLOAT)point1[axis] +
             (WIDE_FLOAT)point1[axis]);
    }

    const WIDE_FLOAT lengthSquared =
        (bend[2] * bend[2] +
         bend[1] * bend[1]) +
        bend[0] * bend[0];
    return sqrtl(lengthSquared) * 0.25L >
                   (WIDE_FLOAT)maxError
               ? qtrue
               : qfalse;
}

/* Source: CoDUOMP.exe 0x0041dba0..0x0041dc20.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041dba0_0041dc21.mcode.
 * Name and signature: exact same-module Mac symbol CM_Subdivide. The rounded
 * first midpoint is reloaded for the center while the second midpoint remains
 * in x87 extended precision after its float store. MSVC also inlines this body
 * into CM_SubdivideGridColumns. */
void CM_Subdivide(const vec3_t point0, const vec3_t point1, const vec3_t point2, vec3_t midpoint01, vec3_t center,
                  vec3_t midpoint12)
{
    int32_t axis;
    WIDE_FLOAT midpoint12Extended;

    for (axis = 0; axis < CM_PATCH_VECTOR_AXIS_COUNT; axis++) {
        midpoint01[axis] = (float)(((WIDE_FLOAT)point0[axis] + (WIDE_FLOAT)point1[axis]) * 0.5L);
        midpoint12Extended = ((WIDE_FLOAT)point1[axis] + (WIDE_FLOAT)point2[axis]) * 0.5L;
        midpoint12[axis] = (float)midpoint12Extended;
        center[axis] = (float)(((WIDE_FLOAT)midpoint01[axis] + midpoint12Extended) * 0.5L);
    }
}

/* Source: CoDUOMP.exe 0x0041e540..0x0041e6f6.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041e540_0041e6f6.mcode.
 * Name: exact same-module Mac symbol CM_FindPlane. Candidate planes must face
 * the same direction and contain all three input points within the original
 * double 0.1 tolerance. The x87 expressions group Y+Z before X and remain
 * extended through each comparison; the source preserves that ordering. */
int32_t CM_FindPlane(const vec3_t point0, const vec3_t point1, const vec3_t point2)
{
    vec4_t plane;
    int32_t i;
    WIDE_FLOAT d;

    if (!CM_PlaneFromPoints(plane, point0, point1, point2))
        return -1;

    for (i = 0; i < numPlanes; i++) {
        d = ((WIDE_FLOAT)plane[1] * (WIDE_FLOAT)planes[i].normal[1] + (WIDE_FLOAT)plane[2] * (WIDE_FLOAT)planes[i].normal[2]) +
            (WIDE_FLOAT)plane[0] * (WIDE_FLOAT)planes[i].normal[0];
        if (d < 0.0L)
            continue;

        d = ((WIDE_FLOAT)point0[2] * (WIDE_FLOAT)planes[i].normal[2] + (WIDE_FLOAT)point0[1] * (WIDE_FLOAT)planes[i].normal[1]) +
            (WIDE_FLOAT)point0[0] * (WIDE_FLOAT)planes[i].normal[0] - (WIDE_FLOAT)planes[i].dist;
        if (d < -(WIDE_FLOAT)CM_PATCH_POINT_PLANE_EPSILON || d > (WIDE_FLOAT)CM_PATCH_POINT_PLANE_EPSILON)
            continue;

        d = ((WIDE_FLOAT)point1[2] * (WIDE_FLOAT)planes[i].normal[2] + (WIDE_FLOAT)point1[1] * (WIDE_FLOAT)planes[i].normal[1]) +
            (WIDE_FLOAT)point1[0] * (WIDE_FLOAT)planes[i].normal[0] - (WIDE_FLOAT)planes[i].dist;
        if (d < -(WIDE_FLOAT)CM_PATCH_POINT_PLANE_EPSILON || d > (WIDE_FLOAT)CM_PATCH_POINT_PLANE_EPSILON)
            continue;

        d = ((WIDE_FLOAT)point2[2] * (WIDE_FLOAT)planes[i].normal[2] + (WIDE_FLOAT)point2[1] * (WIDE_FLOAT)planes[i].normal[1]) +
            (WIDE_FLOAT)point2[0] * (WIDE_FLOAT)planes[i].normal[0] - (WIDE_FLOAT)planes[i].dist;
        if (d < -(WIDE_FLOAT)CM_PATCH_POINT_PLANE_EPSILON || d > (WIDE_FLOAT)CM_PATCH_POINT_PLANE_EPSILON)
            continue;

        return i;
    }

    if (numPlanes == CM_PATCH_PLANE_LIMIT)
        Com_Error(ERR_DROP, "\x15" "MAX_PATCH_PLANES");

    planes[numPlanes].normal[0] = plane[0];
    planes[numPlanes].normal[1] = plane[1];
    planes[numPlanes].normal[2] = plane[2];
    planes[numPlanes].dist = plane[3];
    planes[numPlanes].signbits = CM_SignbitsForNormal(plane);
    numPlanes++;
    return numPlanes - 1;
}

/* Source: CoDUOMP.exe 0x0041e700..0x0041e754, recovered from the executable
 * gap. Name and signature: exact same-module Mac symbol
 * CM_PointOnPlaneSide. The Windows body retains the dot product in x87
 * extended precision and groups the Z and Y terms before adding X. */
int32_t CM_PointOnPlaneSide(const vec3_t point, int32_t planeIndex)
{
    const patchPlane_t *plane;
    WIDE_FLOAT distance;

    if (planeIndex == -1)
        return CM_WINDING_SIDE_ON;

    plane = &planes[planeIndex];
    distance = ((WIDE_FLOAT)point[2] * (WIDE_FLOAT)plane->normal[2] + (WIDE_FLOAT)point[1] * (WIDE_FLOAT)plane->normal[1]) +
               (WIDE_FLOAT)point[0] * (WIDE_FLOAT)plane->normal[0] - (WIDE_FLOAT)plane->dist;

    if (distance > (WIDE_FLOAT)CM_PATCH_POINT_PLANE_EPSILON) {
        return CM_WINDING_SIDE_FRONT;
    }
    if (distance < -(WIDE_FLOAT)CM_PATCH_POINT_PLANE_EPSILON) {
        return CM_WINDING_SIDE_BACK;
    }
    return CM_WINDING_SIDE_ON;
}

/* Source: CoDUOMP.exe 0x0041e760..0x0041e78b.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041e760_0041e78c.mcode.
 * Name and signature: exact same-module Mac symbol CM_GridPlane. If the
 * requested triangle has no plane, the other triangle in the same grid cell
 * supplies the fallback value. */
int32_t CM_GridPlane(const patchPlaneGrid_t planeGrid,
                     int32_t x, int32_t y, int32_t triangle)
{
    const int32_t plane = planeGrid[x][y][triangle];
    if (plane != -1)
        return plane;
    return planeGrid[x][y][triangle == 0 ? 1 : 0];
}

/* Source: CoDUOMP.exe 0x0041e790..0x0041e9f5.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041e790_0041e9f5.mcode.
 * Name: exact same-module Mac symbol CM_EdgePlaneNum. The adjacent surface
 * plane supplies a point pushed four units along its normal; that third point
 * and the selected edge define the border plane. */
int32_t CM_EdgePlaneNum(const cGrid_t *grid, const patchPlaneGrid_t planeGrid, int32_t x, int32_t y, int32_t edge)
{
    const float *p1, *p2;
    vec3_t up;
    int32_t p;
    int32_t i;

    switch (edge) {
    case CM_PATCH_EDGE_BOTTOM:
        p1 = grid->points[x][y];
        p2 = grid->points[x + 1][y];
        p = CM_GridPlane(planeGrid, x, y, 0);
        if (p < 0)
            return -1;
        for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++)
            up[i] = (float)((WIDE_FLOAT)planes[p].normal[i] * 4.0L + (WIDE_FLOAT)p1[i]);
        return CM_FindPlane(p1, p2, up);

    case CM_PATCH_EDGE_TOP:
        p1 = grid->points[x][y + 1];
        p2 = grid->points[x + 1][y + 1];
        p = CM_GridPlane(planeGrid, x, y, 1);
        if (p < 0)
            return -1;
        for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++)
            up[i] = (float)((WIDE_FLOAT)planes[p].normal[i] * 4.0L + (WIDE_FLOAT)p1[i]);
        return CM_FindPlane(p2, p1, up);

    case CM_PATCH_EDGE_LEFT:
        p1 = grid->points[x][y];
        p2 = grid->points[x][y + 1];
        p = CM_GridPlane(planeGrid, x, y, 1);
        if (p < 0)
            return -1;
        for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++)
            up[i] = (float)((WIDE_FLOAT)planes[p].normal[i] * 4.0L + (WIDE_FLOAT)p1[i]);
        return CM_FindPlane(p2, p1, up);

    case CM_PATCH_EDGE_RIGHT:
        p1 = grid->points[x + 1][y];
        p2 = grid->points[x + 1][y + 1];
        p = CM_GridPlane(planeGrid, x, y, 0);
        if (p < 0)
            return -1;
        for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++)
            up[i] = (float)((WIDE_FLOAT)planes[p].normal[i] * 4.0L + (WIDE_FLOAT)p1[i]);
        return CM_FindPlane(p1, p2, up);

    case CM_PATCH_EDGE_DIAGONAL_DESCENDING:
        p1 = grid->points[x + 1][y + 1];
        p2 = grid->points[x][y];
        p = CM_GridPlane(planeGrid, x, y, 0);
        if (p < 0)
            return -1;
        for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++)
            up[i] = (float)((WIDE_FLOAT)planes[p].normal[i] * 4.0L + (WIDE_FLOAT)p1[i]);
        return CM_FindPlane(p1, p2, up);

    case CM_PATCH_EDGE_DIAGONAL_ASCENDING:
        p1 = grid->points[x][y];
        p2 = grid->points[x + 1][y + 1];
        p = CM_GridPlane(planeGrid, x, y, 1);
        if (p < 0)
            return -1;
        for (i = 0; i < CM_PATCH_VECTOR_AXIS_COUNT; i++)
            up[i] = (float)((WIDE_FLOAT)planes[p].normal[i] * 4.0L + (WIDE_FLOAT)p1[i]);
        return CM_FindPlane(p1, p2, up);
    }

    Com_Error(ERR_DROP, "\x15" "CM_EdgePlaneNum: bad edge name");
    return -1;
}

/* Source: CoDUOMP.exe 0x0041ea10..0x0041ed42.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041ea10_0041ed42.mcode.
 * Name: exact same-module Mac symbol CM_SetBorderInward. Every border plane is
 * classified against the three triangle vertices or four quad vertices.
 * Distances remain extended and use strict double ±0.1 thresholds. */
void CM_SetBorderInward(facet_t *facet, const cGrid_t *grid, const patchPlaneGrid_t planeGrid, int32_t x, int32_t y,
                        int32_t mode)
{
    int32_t k, l;
    const float *points[4];
    int32_t numPoints;
    int32_t front, back;
    int32_t side;

    (void)planeGrid;

    switch (mode) {
    case CM_PATCH_BORDER_INWARD_QUAD:
        points[0] = grid->points[x][y];
        points[1] = grid->points[x + 1][y];
        points[2] = grid->points[x + 1][y + 1];
        points[3] = grid->points[x][y + 1];
        numPoints = 4;
        break;
    case CM_PATCH_BORDER_INWARD_LOWER_TRIANGLE:
        points[0] = grid->points[x][y];
        points[1] = grid->points[x + 1][y];
        points[2] = grid->points[x + 1][y + 1];
        numPoints = 3;
        break;
    case CM_PATCH_BORDER_INWARD_UPPER_TRIANGLE:
        points[0] = grid->points[x + 1][y + 1];
        points[1] = grid->points[x][y + 1];
        points[2] = grid->points[x][y];
        numPoints = 3;
        break;
    default:
        Com_Error(ERR_FATAL, "\x15" "CM_SetBorderInward: bad parameter");
        numPoints = 0;
        break;
    }

    for (k = 0; k < facet->numBorders; k++) {
        front = 0;
        back = 0;

        if (facet->borderPlanes[k] != -1) {
            for (l = 0; l < numPoints; l++) {
                side = CM_PointOnPlaneSide(points[l], facet->borderPlanes[k]);
                if (side == CM_WINDING_SIDE_FRONT) {
                    front++;
                }
                if (side == CM_WINDING_SIDE_BACK) {
                    back++;
                }
            }
        }

        if (front && !back) {
            facet->borderInward[k] = qtrue;
        } else if (back && !front) {
            facet->borderInward[k] = qfalse;
        } else if (!front && !back) {
            facet->borderPlanes[k] = -1;
        } else {
            Com_DPrintf("WARNING: CM_SetBorderInward: mixed plane sides\n");
            facet->borderInward[k] = qfalse;
        }
    }
}

/* Source: CoDUOMP.exe 0x0041ed50..0x0041ef37.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041ed50_0041ef37.mcode.
 * Name: exact same-module Mac symbol CM_ValidateFacet. Clipping must leave a
 * nonempty winding whose bounds stay inside the original ±131072 world
 * coordinate domain and whose extent does not exceed 131072 on any axis. */
qboolean CM_ValidateFacet(const facet_t *facet)
{
    vec4_t plane;
    int32_t j;
    winding_t *w;
    vec3_t bounds[2];

    if (facet->surfacePlane == -1)
        return qfalse;

    CM_LoadPatchFacetPlane(facet->surfacePlane, qtrue, plane);
    w = BaseWindingForPlane(plane, plane[3]);
    for (j = 0; j < facet->numBorders && w; j++) {
        if (facet->borderPlanes[j] == -1) {
            FreeWinding(w);
            return qfalse;
        }
        CM_LoadPatchFacetPlane(facet->borderPlanes[j], facet->borderInward[j], plane);
        ChopWindingInPlace(&w, plane, plane[3], CM_PATCH_CHOP_EPSILON);
    }

    if (!w)
        return qfalse;

    WindingBounds(w, bounds[0], bounds[1]);
    FreeWinding(w);

    for (j = 0; j < CM_PATCH_VECTOR_AXIS_COUNT; j++) {
        if ((WIDE_FLOAT)bounds[1][j] - (WIDE_FLOAT)bounds[0][j] > (WIDE_FLOAT)CM_PATCH_WORLD_COORD_LIMIT)
            return qfalse;
        if (bounds[0][j] >= (float)CM_PATCH_WORLD_COORD_LIMIT)
            return qfalse;
        if (bounds[1][j] <= (float)-CM_PATCH_WORLD_COORD_LIMIT)
            return qfalse;
    }
    return qtrue;
}

/* Source: CoDUOMP.exe 0x0041ef40..0x0041f7a3.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041ef40_0041f7a3.mcode.
 * Name: exact same-module Mac symbol CM_AddFacetBevels. */
void CM_AddFacetBevels(facet_t *facet)
{
    int32_t i, j, k, l;
    int32_t axis, dir;
    qboolean flipped;
    qboolean back;
    vec4_t surfacePlane, plane, border, newplane;
    float d;
    WIDE_FLOAT dot;
    const float *point;
    winding_t *w, *w2;
    vec3_t mins, maxs, vec, vec2;

    CM_LoadPatchFacetPlane(facet->surfacePlane, qtrue, surfacePlane);
    w = BaseWindingForPlane(surfacePlane, surfacePlane[3]);
    for (j = 0; j < facet->numBorders && w; j++) {
        if (facet->borderPlanes[j] == facet->surfacePlane)
            continue;
        CM_LoadPatchFacetPlane(facet->borderPlanes[j], facet->borderInward[j], plane);
        ChopWindingInPlace(&w, plane, plane[3], CM_PATCH_CHOP_EPSILON);
    }
    if (!w)
        return;

    WindingBounds(w, mins, maxs);

    for (axis = 0; axis < CM_PATCH_VECTOR_AXIS_COUNT; axis++) {
        for (dir = CM_PATCH_BEVEL_AXIS_MIN; dir <= CM_PATCH_BEVEL_AXIS_MAX; dir += 2) {
            plane[0] = 0.0f;
            plane[1] = 0.0f;
            plane[2] = 0.0f;
            plane[3] = 0.0f;
            plane[axis] = (float)dir;
            plane[3] = dir == 1 ? maxs[axis] : -mins[axis];

            if (CM_PlaneEqual(surfacePlane, plane, &flipped))
                continue;

            for (i = 0; i < facet->numBorders; i++) {
                CM_LoadPatchFacetPlane(facet->borderPlanes[i], qtrue, border);
                if (CM_PlaneEqual(border, plane, &flipped))
                    break;
            }

            if (i == facet->numBorders) {
                /* NOT_FROM_ORIGINAL_SOURCE: reserve one border slot for the
                 * mandatory surface-plane entry appended below. */
                if (facet->numBorders >= CM_PATCH_FACET_BEVEL_BORDER_LIMIT) {
                    Com_Error(ERR_DROP, "\x15" "CM_AddFacetBevels: too many bevels");
                }

                facet->borderPlanes[facet->numBorders] = CM_FindPlane2(plane, &flipped);
                facet->borderNoAdjust[facet->numBorders] = qfalse;
                facet->borderInward[facet->numBorders] = flipped;
                facet->numBorders++;
            }
        }
    }

    for (j = 0; j < w->numpoints; j++) {
        k = (j + 1) % w->numpoints;
        for (axis = 0; axis < CM_PATCH_VECTOR_AXIS_COUNT; axis++) {
            vec[axis] = (float)((WIDE_FLOAT)w->p[j][axis] - (WIDE_FLOAT)w->p[k][axis]);
        }

        if ((double)VectorNormalize(vec) < CM_PATCH_BEVEL_EDGE_LENGTH_MIN)
            continue;
        CM_SnapVector(vec);
        for (k = 0; k < CM_PATCH_VECTOR_AXIS_COUNT; k++)
            if (vec[k] == -1.0f || vec[k] == 1.0f)
                break;
        if (k < CM_PATCH_VECTOR_AXIS_COUNT)
            continue;

        for (axis = 0; axis < CM_PATCH_VECTOR_AXIS_COUNT; axis++) {
            for (dir = CM_PATCH_BEVEL_AXIS_MIN; dir <= CM_PATCH_BEVEL_AXIS_MAX; dir += 2) {
                vec2[0] = 0.0f;
                vec2[1] = 0.0f;
                vec2[2] = 0.0f;
                vec2[axis] = (float)dir;
                CrossProduct(vec, vec2, plane);
                if ((double)VectorNormalize(plane) < CM_PATCH_BEVEL_EDGE_LENGTH_MIN)
                    continue;

                /* Windows forms x + (y + z); Linux forms (x + y) + z.  Both
                 * round only the final value to the float bevel-distance
                 * slot. */
                plane[3] = (float)((WIDE_FLOAT)w->p[j][0] * (WIDE_FLOAT)plane[0] +
                                   ((WIDE_FLOAT)w->p[j][1] * (WIDE_FLOAT)plane[1] +
                                    (WIDE_FLOAT)w->p[j][2] * (WIDE_FLOAT)plane[2]));

                back = qfalse;
                for (l = 0; l < w->numpoints; l++) {
                    /* Windows unrolls this scan by four
                     * (0x0041f300..0x0041f45a).  The second through fourth
                     * points of each full group sum (Z+Y)+X; the first point
                     * of each group and every remainder point
                     * (0x0041f470..0x0041f486) sum (Z+X)+Y. */
                    point = w->p[l];
                    if (l < (w->numpoints & ~3) && (l & 3) != 0) {
                        dot = ((WIDE_FLOAT)point[2] * (WIDE_FLOAT)plane[2] + (WIDE_FLOAT)point[1] * (WIDE_FLOAT)plane[1]) +
                              (WIDE_FLOAT)point[0] * (WIDE_FLOAT)plane[0];
                    } else {
                        dot = ((WIDE_FLOAT)point[2] * (WIDE_FLOAT)plane[2] + (WIDE_FLOAT)point[0] * (WIDE_FLOAT)plane[0]) +
                              (WIDE_FLOAT)point[1] * (WIDE_FLOAT)plane[1];
                    }
                    d = (float)(dot - (WIDE_FLOAT)plane[3]);

                    if ((double)d > CM_PATCH_BEVEL_PLANE_EPSILON)
                        break;
                    if ((double)d < -CM_PATCH_BEVEL_PLANE_EPSILON)
                        back = qtrue;
                }
                if (l < w->numpoints)
                    continue;
                if (!back)
                    continue;

                for (i = 0; i < facet->numBorders; i++) {
                    CM_LoadPatchFacetPlane(facet->borderPlanes[i], qtrue, border);
                    if (CM_PlaneEqual(border, plane, &flipped))
                        break;
                }

                if (i == facet->numBorders) {
                    /* NOT_FROM_ORIGINAL_SOURCE: a provisional edge may use the
                     * final slot only until its candidate result is known. */
                    if (facet->numBorders >= CM_PATCH_FACET_BORDER_PLANE_LIMIT) {
                        Com_Error(ERR_DROP, "\x15" "CM_AddFacetBevels: too many borders");
                    }

                    facet->borderPlanes[facet->numBorders] = CM_FindPlane2(plane, &flipped);

                    for (k = 0; k < facet->numBorders; k++) {
                        if (facet->borderPlanes[facet->numBorders] == facet->borderPlanes[k])
                            Com_Printf("WARNING: bevel plane already used\n");
                    }

                    facet->borderNoAdjust[facet->numBorders] = qfalse;
                    facet->borderInward[facet->numBorders] = flipped;

                    w2 = CopyWinding(w);
                    CM_LoadPatchFacetPlane(facet->borderPlanes[facet->numBorders], facet->borderInward[facet->numBorders],
                                           newplane);
                    ChopWindingInPlace(&w2, newplane, newplane[3], CM_PATCH_CHOP_EPSILON);
                    if (!w2) {
                        Com_DPrintf("WARNING: CM_AddFacetBevels... invalid bevel\n");
                        continue;
                    } else {
                        FreeWinding(w2);
                    }

                    /* NOT_FROM_ORIGINAL_SOURCE: once accepted, the candidate
                     * must still leave room for the mandatory surface plane. */
                    if (facet->numBorders >= CM_PATCH_FACET_BEVEL_BORDER_LIMIT) {
                        Com_Error(ERR_DROP, "\x15" "CM_AddFacetBevels: too many bevels");
                    }
                    facet->numBorders++;
                }
            }
        }
    }
    FreeWinding(w);

    /* NOT_FROM_ORIGINAL_SOURCE: retain a final capacity gate immediately
     * before the mandatory append. */
    if (facet->numBorders >= CM_PATCH_FACET_BORDER_PLANE_LIMIT) {
        Com_Error(ERR_DROP, "\x15" "CM_AddFacetBevels: too many borders");
    }
    facet->borderPlanes[facet->numBorders] = facet->surfacePlane;
    facet->borderNoAdjust[facet->numBorders] = qfalse;
    facet->borderInward[facet->numBorders] = qtrue;
    facet->numBorders++;
}

/* Source: CoDUOMP.exe 0x0041f7b0..0x0041ffb6.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041f7b0_0041ffb6.mcode.
 * Name: exact same-module Mac symbol CM_PatchCollideFromGrid.
 *
 * The 0x708a8-byte probed Windows stack frame contains planeGrid and facets.
 * Keeping both arrays local preserves the client executable's ownership; they
 * are copied into permanent hunk storage before the function returns. */
void CM_PatchCollideFromGrid(const cGrid_t *grid, patchCollide_t *patchCollide)
{
    int32_t i, j;
    const float *p1, *p2, *p3;
    patchPlaneGrid_t gridPlanes;
    const int32_t (*planeGrid)[CM_PATCH_PLANE_GRID_SIZE][2];
    facet_t facets[CM_PATCH_MAX_FACETS];
    int32_t numFacets;
    facet_t *facet;
    int32_t borders[4];
    qboolean noAdjust[4];

    numPlanes = 0;
    numFacets = 0;

    for (i = 0; i < grid->width - 1; i++) {
        for (j = 0; j < grid->height - 1; j++) {
            p1 = grid->points[i][j];
            p2 = grid->points[i + 1][j];
            p3 = grid->points[i + 1][j + 1];
            gridPlanes[i][j][0] = CM_FindPlane(p1, p2, p3);

            p1 = grid->points[i + 1][j + 1];
            p2 = grid->points[i][j + 1];
            p3 = grid->points[i][j];
            gridPlanes[i][j][1] = CM_FindPlane(p1, p2, p3);
        }
    }

    /* ISO C before C23 does not propagate const through an array typedef.
     * Use one explicit read-only view after construction. */
    planeGrid = (const int32_t (*)[CM_PATCH_PLANE_GRID_SIZE][2])gridPlanes;

    for (i = 0; i < grid->width - 1; i++) {
        for (j = 0; j < grid->height - 1; j++) {
            borders[CM_PATCH_EDGE_BOTTOM] = -1;
            if (j > 0) {
                borders[CM_PATCH_EDGE_BOTTOM] = planeGrid[i][j - 1][1];
            } else if (grid->wrapHeight) {
                borders[CM_PATCH_EDGE_BOTTOM] = planeGrid[i][grid->height - 2][1];
            }
            noAdjust[CM_PATCH_EDGE_BOTTOM] = borders[CM_PATCH_EDGE_BOTTOM] == planeGrid[i][j][0] ? qtrue : qfalse;
            if (borders[CM_PATCH_EDGE_BOTTOM] == -1 || noAdjust[CM_PATCH_EDGE_BOTTOM]) {
                borders[CM_PATCH_EDGE_BOTTOM] = CM_EdgePlaneNum(grid, planeGrid, i, j, CM_PATCH_EDGE_BOTTOM);
            }

            borders[CM_PATCH_EDGE_TOP] = -1;
            if (j < grid->height - 2) {
                borders[CM_PATCH_EDGE_TOP] = planeGrid[i][j + 1][0];
            } else if (grid->wrapHeight) {
                borders[CM_PATCH_EDGE_TOP] = planeGrid[i][0][0];
            }
            noAdjust[CM_PATCH_EDGE_TOP] = borders[CM_PATCH_EDGE_TOP] == planeGrid[i][j][1] ? qtrue : qfalse;
            if (borders[CM_PATCH_EDGE_TOP] == -1 || noAdjust[CM_PATCH_EDGE_TOP]) {
                borders[CM_PATCH_EDGE_TOP] = CM_EdgePlaneNum(grid, planeGrid, i, j, CM_PATCH_EDGE_TOP);
            }

            borders[CM_PATCH_EDGE_LEFT] = -1;
            if (i > 0) {
                borders[CM_PATCH_EDGE_LEFT] = planeGrid[i - 1][j][0];
            } else if (grid->wrapWidth) {
                borders[CM_PATCH_EDGE_LEFT] = planeGrid[grid->width - 2][j][0];
            }
            noAdjust[CM_PATCH_EDGE_LEFT] = borders[CM_PATCH_EDGE_LEFT] == planeGrid[i][j][1] ? qtrue : qfalse;
            if (borders[CM_PATCH_EDGE_LEFT] == -1 || noAdjust[CM_PATCH_EDGE_LEFT]) {
                borders[CM_PATCH_EDGE_LEFT] = CM_EdgePlaneNum(grid, planeGrid, i, j, CM_PATCH_EDGE_LEFT);
            }

            borders[CM_PATCH_EDGE_RIGHT] = -1;
            if (i < grid->width - 2) {
                borders[CM_PATCH_EDGE_RIGHT] = planeGrid[i + 1][j][1];
            } else if (grid->wrapWidth) {
                borders[CM_PATCH_EDGE_RIGHT] = planeGrid[0][j][1];
            }
            noAdjust[CM_PATCH_EDGE_RIGHT] = borders[CM_PATCH_EDGE_RIGHT] == planeGrid[i][j][0] ? qtrue : qfalse;
            if (borders[CM_PATCH_EDGE_RIGHT] == -1 || noAdjust[CM_PATCH_EDGE_RIGHT]) {
                borders[CM_PATCH_EDGE_RIGHT] = CM_EdgePlaneNum(grid, planeGrid, i, j, CM_PATCH_EDGE_RIGHT);
            }

            if (numFacets == CM_PATCH_MAX_FACETS) {
                Com_Error(ERR_DROP, "\x15" "MAX_FACETS");
            }
            facet = &facets[numFacets];
            Com_Memset(facet, 0, sizeof(*facet));

            if (planeGrid[i][j][0] == planeGrid[i][j][1]) {
                if (planeGrid[i][j][0] == -1) {
                    continue;
                }
                facet->surfacePlane = planeGrid[i][j][0];
                facet->numBorders = 4;
                facet->borderPlanes[0] = borders[CM_PATCH_EDGE_BOTTOM];
                facet->borderNoAdjust[0] = noAdjust[CM_PATCH_EDGE_BOTTOM];
                facet->borderPlanes[1] = borders[CM_PATCH_EDGE_RIGHT];
                facet->borderNoAdjust[1] = noAdjust[CM_PATCH_EDGE_RIGHT];
                facet->borderPlanes[2] = borders[CM_PATCH_EDGE_TOP];
                facet->borderNoAdjust[2] = noAdjust[CM_PATCH_EDGE_TOP];
                facet->borderPlanes[3] = borders[CM_PATCH_EDGE_LEFT];
                facet->borderNoAdjust[3] = noAdjust[CM_PATCH_EDGE_LEFT];
                CM_SetBorderInward(facet, grid, planeGrid, i, j, CM_PATCH_BORDER_INWARD_QUAD);
                if (CM_ValidateFacet(facet)) {
                    CM_AddFacetBevels(facet);
                    numFacets++;
                }
            } else {
                facet->surfacePlane = planeGrid[i][j][0];
                facet->numBorders = 3;
                facet->borderPlanes[0] = borders[CM_PATCH_EDGE_BOTTOM];
                facet->borderNoAdjust[0] = noAdjust[CM_PATCH_EDGE_BOTTOM];
                facet->borderPlanes[1] = borders[CM_PATCH_EDGE_RIGHT];
                facet->borderNoAdjust[1] = noAdjust[CM_PATCH_EDGE_RIGHT];
                facet->borderPlanes[2] = planeGrid[i][j][1];
                if (facet->borderPlanes[2] == -1) {
                    facet->borderPlanes[2] = borders[CM_PATCH_EDGE_TOP];
                    if (facet->borderPlanes[2] == -1) {
                        facet->borderPlanes[2] = CM_EdgePlaneNum(grid, planeGrid, i, j, CM_PATCH_EDGE_DIAGONAL_DESCENDING);
                    }
                }
                CM_SetBorderInward(facet, grid, planeGrid, i, j, CM_PATCH_BORDER_INWARD_LOWER_TRIANGLE);
                if (CM_ValidateFacet(facet)) {
                    CM_AddFacetBevels(facet);
                    numFacets++;
                }

                if (numFacets == CM_PATCH_MAX_FACETS) {
                    Com_Error(ERR_DROP, "\x15" "MAX_FACETS");
                }
                facet = &facets[numFacets];
                Com_Memset(facet, 0, sizeof(*facet));

                facet->surfacePlane = planeGrid[i][j][1];
                facet->numBorders = 3;
                facet->borderPlanes[0] = borders[CM_PATCH_EDGE_TOP];
                facet->borderNoAdjust[0] = noAdjust[CM_PATCH_EDGE_TOP];
                facet->borderPlanes[1] = borders[CM_PATCH_EDGE_LEFT];
                facet->borderNoAdjust[1] = noAdjust[CM_PATCH_EDGE_LEFT];
                facet->borderPlanes[2] = planeGrid[i][j][0];
                if (facet->borderPlanes[2] == -1) {
                    facet->borderPlanes[2] = borders[CM_PATCH_EDGE_BOTTOM];
                    if (facet->borderPlanes[2] == -1) {
                        facet->borderPlanes[2] = CM_EdgePlaneNum(grid, planeGrid, i, j, CM_PATCH_EDGE_DIAGONAL_ASCENDING);
                    }
                }
                CM_SetBorderInward(facet, grid, planeGrid, i, j, CM_PATCH_BORDER_INWARD_UPPER_TRIANGLE);
                if (CM_ValidateFacet(facet)) {
                    CM_AddFacetBevels(facet);
                    numFacets++;
                }
            }
        }
    }

    patchCollide->numPlanes = numPlanes;
    patchCollide->numFacets = numFacets;
    patchCollide->facets = Hunk_AllocAlignInternal((size_t)numFacets * sizeof(*patchCollide->facets), CM_PATCH_HUNK_ALIGNMENT);
    Com_Memcpy(patchCollide->facets, facets, (size_t)numFacets * sizeof(*patchCollide->facets));
    patchCollide->planes = Hunk_AllocAlignInternal((size_t)numPlanes * sizeof(*patchCollide->planes), CM_PATCH_HUNK_ALIGNMENT);
    Com_Memcpy(patchCollide->planes, planes, (size_t)numPlanes * sizeof(*patchCollide->planes));
}

/* Source: CoDUOMP.exe 0x0041dc30..0x0041dd82.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041dc30_0041dd83.mcode.
 * Name and grid interface: exact same-module Mac symbol CM_TransposeGrid.
 * The two rectangular-grid paths preserve the original one-sided copies
 * outside the square overlap before swapping dimensions and wrap flags. */
void CM_TransposeGrid(cGrid_t *grid)
{
    int32_t i;
    int32_t j;
    int32_t l;
    int32_t axis;
    vec3_t temp;
    qboolean tempWrap;

    if (grid->width > grid->height) {
        for (i = 0; i < grid->height; i++) {
            for (j = i + 1; j < grid->width; j++) {
                if (j < grid->height) {
                    for (axis = 0; axis < 3; axis++) {
                        temp[axis] = grid->points[i][j][axis];
                        grid->points[i][j][axis] = grid->points[j][i][axis];
                        grid->points[j][i][axis] = temp[axis];
                    }
                } else {
                    for (axis = 0; axis < 3; axis++) {
                        grid->points[i][j][axis] = grid->points[j][i][axis];
                    }
                }
            }
        }
    } else {
        for (i = 0; i < grid->width; i++) {
            for (j = i + 1; j < grid->height; j++) {
                if (j < grid->width) {
                    for (axis = 0; axis < 3; axis++) {
                        temp[axis] = grid->points[j][i][axis];
                        grid->points[j][i][axis] = grid->points[i][j][axis];
                        grid->points[i][j][axis] = temp[axis];
                    }
                } else {
                    for (axis = 0; axis < 3; axis++) {
                        grid->points[j][i][axis] = grid->points[i][j][axis];
                    }
                }
            }
        }
    }

    l = grid->width;
    grid->width = grid->height;
    grid->height = l;

    tempWrap = grid->wrapWidth;
    grid->wrapWidth = grid->wrapHeight;
    grid->wrapHeight = tempWrap;
}

/* Source: CoDUOMP.exe 0x0041dd90..0x0041de24.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041dd90_0041de25.mcode.
 * Name and grid interface: exact same-module Mac symbol
 * CM_SetGridWrapWidth. The ordered long-double comparisons preserve the
 * original x87 subtraction against the exact double +/-0.1 constants. */
void CM_SetGridWrapWidth(cGrid_t *grid)
{
    int32_t y;

    for (y = 0; y < grid->height; ++y) {
        int32_t axis;

        for (axis = 0; axis < 3; ++axis) {
            const WIDE_FLOAT delta = (WIDE_FLOAT)grid->points[0][y][axis] - (WIDE_FLOAT)grid->points[grid->width - 1][y][axis];

            if (delta < -(WIDE_FLOAT)CM_PATCH_GRID_POINT_EPSILON || delta > (WIDE_FLOAT)CM_PATCH_GRID_POINT_EPSILON) {
                break;
            }
        }
        if (axis != 3) {
            break;
        }
    }

    grid->wrapWidth = y == grid->height ? qtrue : qfalse;
}

/* Source: CoDUOMP.exe 0x0041de30..0x0041e165.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041de30_0041e166.mcode.
 * Name and max-error interface: exact same-module Mac symbol
 * CM_SubdivideGridColumns. Windows proves the x87 bend-length test,
 * two-column insertion shift, and float-rounded three-point subdivision. */
void CM_SubdivideGridColumns(cGrid_t *grid, int32_t maxError)
{
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t axis;
    vec3_t prev;
    vec3_t mid;
    vec3_t next;
    WIDE_FLOAT bend[3];
    WIDE_FLOAT lengthSquared;
    float midpoint01;
    WIDE_FLOAT midpoint12Extended;
    float midpoint12;
    const float maxErrorAsFloat = (float)maxError;

    for (i = 0; i < grid->width - 2;) {
        for (j = 0; j < grid->height; j++) {
            for (axis = 0; axis < 3; axis++) {
                bend[axis] = ((WIDE_FLOAT)grid->points[i][j][axis] + (WIDE_FLOAT)grid->points[i + 2][j][axis]) -
                             ((WIDE_FLOAT)grid->points[i + 1][j][axis] + (WIDE_FLOAT)grid->points[i + 1][j][axis]);
            }
            /* The x87 stack sums y^2 + z^2 first, then adds x^2. */
            lengthSquared = bend[0] * bend[0] + (bend[1] * bend[1] + bend[2] * bend[2]);
            /* 0x0041de61..0x0041de6b converts the integer with FILD and
             * stores it to a float local before the later x87 comparison. */
            if ((WIDE_FLOAT)maxErrorAsFloat < sqrtl(lengthSquared) * 0.25L)
                break;
        }
        if (j == grid->height) {
            i += 2;
            continue;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: reserve both generated grid columns before
         * the first shifted or generated point write. */
        if (grid->width > CM_PATCH_POINT_GRID_SIZE - 2) {
            Com_Error(ERR_DROP, "\x15" "CM_SubdivideGridColumns: MAX_GRID_SIZE");
        }

        for (j = 0; j < grid->height; j++) {
            for (axis = 0; axis < 3; axis++) {
                prev[axis] = grid->points[i][j][axis];
                mid[axis] = grid->points[i + 1][j][axis];
                next[axis] = grid->points[i + 2][j][axis];
            }
            for (k = grid->width - 1; k > i + 1; k--) {
                for (axis = 0; axis < 3; axis++) {
                    grid->points[k + 2][j][axis] = grid->points[k][j][axis];
                }
            }
            for (axis = 0; axis < 3; axis++) {
                midpoint01 = (float)(((WIDE_FLOAT)prev[axis] + (WIDE_FLOAT)mid[axis]) * 0.5L);
                midpoint12Extended = ((WIDE_FLOAT)mid[axis] + (WIDE_FLOAT)next[axis]) * 0.5L;
                midpoint12 = (float)midpoint12Extended;

                grid->points[i + 1][j][axis] = midpoint01;
                grid->points[i + 3][j][axis] = midpoint12;
                /* FST stores midpoint12 to float but retains the extended
                 * value in ST0 for the center calculation. */
                grid->points[i + 2][j][axis] = (float)(((WIDE_FLOAT)midpoint01 + midpoint12Extended) * 0.5L);
            }
        }
        grid->width += 2;
    }
}

/* Source: CoDUOMP.exe 0x0041e170..0x0041e1d9, recovered from the executable
 * gap. Name and signature: exact same-module Mac symbol CM_ComparePoints.
 * The retained Windows body performs each float subtraction in x87 extended
 * precision and accepts the inclusive double-precision +/-0.1 interval. */
qboolean CM_ComparePoints(const vec3_t a, const vec3_t b)
{
    WIDE_FLOAT d;

    d = (WIDE_FLOAT)a[0] - (WIDE_FLOAT)b[0];
    if (d < -(WIDE_FLOAT)CM_PATCH_GRID_POINT_EPSILON || d > (WIDE_FLOAT)CM_PATCH_GRID_POINT_EPSILON) {
        return qfalse;
    }
    d = (WIDE_FLOAT)a[1] - (WIDE_FLOAT)b[1];
    if (d < -(WIDE_FLOAT)CM_PATCH_GRID_POINT_EPSILON || d > (WIDE_FLOAT)CM_PATCH_GRID_POINT_EPSILON) {
        return qfalse;
    }
    d = (WIDE_FLOAT)a[2] - (WIDE_FLOAT)b[2];
    if (d < -(WIDE_FLOAT)CM_PATCH_GRID_POINT_EPSILON || d > (WIDE_FLOAT)CM_PATCH_GRID_POINT_EPSILON) {
        return qfalse;
    }
    return qtrue;
}

/* Source: CoDUOMP.exe 0x0041e1e0..0x0041e309.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041e1e0_0041e30a.mcode.
 * Name and grid interface: exact same-module Mac symbol
 * CM_RemoveDegenerateColumns. Column equality retains the original x87
 * subtraction and exact double +/-0.1 comparisons. */
void CM_RemoveDegenerateColumns(cGrid_t *grid)
{
    int32_t i;
    int32_t j;
    int32_t k;
    int32_t axis;

    for (i = 0; i < grid->width - 1; i++) {
        for (j = 0; j < grid->height; j++) {
            if (!CM_ComparePoints(grid->points[i][j], grid->points[i + 1][j])) {
                break;
            }
        }

        if (j != grid->height) {
            continue;
        }

        for (j = 0; j < grid->height; j++) {
            for (k = i + 2; k < grid->width; k++) {
                for (axis = 0; axis < 3; axis++) {
                    grid->points[k - 1][j][axis] = grid->points[k][j][axis];
                }
            }
        }
        grid->width--;

        i--;
    }
}

/* Source: CoDUOMP.exe 0x0041ffc0..0x0042038b.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0041ffc0_0042038c.mcode.
 * Name and signature: exact same-module Mac symbol
 * CM_GeneratePatchCollide. Windows proves the grid dimensions and parity
 * checks, transposed source-to-grid copy, two subdivision passes, native
 * patch-collide allocation, transformed-grid bounds, and one-unit expansion.
 */
patchCollide_t *CM_GeneratePatchCollide(
    uint32_t width, uint32_t height, int32_t maxError,
    const vec3_t *points, vec3_t bounds[2])
{
    cGrid_t localGrid;
    cGrid_t *const grid = &localGrid;

    if ((int32_t)width <= 2 ||
        (int32_t)height <= 2 ||
        points == NULL) {
        Com_Error(
            ERR_DROP,
            "\x15"
            "CM_GeneratePatchFacets: bad parameters: (%i, %i, %p)",
            width, height, (const void *)points);
    }
    if ((width & 1U) == 0 ||
        (height & 1U) == 0) {
        Com_Error(
            ERR_DROP,
            "\x15"
            "CM_GeneratePatchFacets: even sizes are invalid for quadratic meshes");
    }
    if ((int32_t)width > CM_PATCH_POINT_GRID_SIZE ||
        (int32_t)height > CM_PATCH_POINT_GRID_SIZE) {
        Com_Error(
            ERR_DROP,
            "\x15"
            "CM_GeneratePatchFacets: source is > MAX_GRID_SIZE");
    }

    grid->width = (int32_t)width;
    grid->height = (int32_t)height;
    grid->wrapWidth = qfalse;
    grid->wrapHeight = qfalse;

    for (int32_t x = 0; x < (int32_t)width; ++x) {
        for (int32_t y = 0; y < (int32_t)height; ++y) {
            for (int32_t axis = 0; axis < 3; ++axis) {
                grid->points[x][y][axis] =
                    points[y * width + (uint32_t)x][axis];
            }
        }
    }

    CM_SetGridWrapWidth(grid);
    CM_SubdivideGridColumns(grid, maxError);
    CM_RemoveDegenerateColumns(grid);
    CM_TransposeGrid(grid);
    CM_SetGridWrapWidth(grid);
    CM_SubdivideGridColumns(grid, maxError);
    CM_RemoveDegenerateColumns(grid);

    {
        patchCollide_t *const patchCollide =
            Hunk_AllocAlignInternal(
                sizeof(*patchCollide),
                CM_PATCH_HUNK_ALIGNMENT);

        ClearBounds(bounds[0], bounds[1]);
        for (int32_t x = 0; x < grid->width; ++x) {
            for (int32_t y = 0; y < grid->height; ++y) {
                AddPointToBounds(
                    grid->points[x][y],
                    bounds[0], bounds[1]);
            }
        }

        CM_PatchCollideFromGrid(grid, patchCollide);

        for (int32_t axis = 0; axis < 3; ++axis) {
            bounds[0][axis] -= 1.0f;
            bounds[1][axis] += 1.0f;
        }
        return patchCollide;
    }
}
