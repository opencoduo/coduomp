#include "backend.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_native_x87.h"
#include "compat/coduo_x87_eval.h"
#include "../math/vector_math.h"

#include <math.h>
#include <string.h>

#define RB_SPRITE_RADIANS_PER_DEGREE \
    0.01745329238474369f /* 0x3c8efa35 */
#define RB_AXIS_LENGTH        16.0f
#define RB_AXIS_LINE_WIDTH     3.0f
#define RB_DEFAULT_LINE_WIDTH  1.0f
#define RB_RAIL_TEXTURE_SCALE  0.00390625f /* 0x3b800000, 1 / 256 */
#define RB_RAIL_DISC_RADIUS_SCALE 0.25f
#define RB_RAIL_DISC_START_ANGLE_DEGREES 45
#define RB_RAIL_DISC_ANGLE_STEP_DEGREES 90
#define RB_RAIL_DISC_POINT_COUNT 4
#define RB_PI_F 3.1415927410125732f /* 0x40490fdb */
#define RB_INV_180_F \
    0.0055555556900799274f /* 0x3bb60b61, 1 / 180 */
#define RB_LIGHTNING_CORE_WIDTH 8.0f
#define RB_LIGHTNING_PLANE_COUNT 4
#define RB_LIGHTNING_ROTATION_DEGREES 45.0f
#define RB_CYLINDER_MIN_SIDE_COUNT 8
#define RB_CYLINDER_MAX_SIDE_COUNT 32
#define RB_CYLINDER_INV_90 \
    0.011111111380159855f /* 0x3c360b61, 1 / 90 */
#define RB_CYLINDER_INV_1024 0.0009765625f /* 0x3a800000, 1 / 1024 */
#define RB_CYLINDER_TWO_PI \
    6.2831854820251465f /* 0x40c90fdb, 2 * pi as float */
#define RB_BEAM_SEGMENT_COUNT 6
#define RB_BEAM_RADIUS 4.0f
#define RB_BEAM_DEGREES_PER_SEGMENT 60.0f

/* Source: CoDUOMP.exe 0x004f3c00..0x004f3c10.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f3c00_004f3c11.mcode and the
 * rb_surfaceTable initializer at 0x005ce970.
 * Name: exact same-module Mac symbol RB_SurfaceBad. Surface-table slot zero
 * prints the original diagnostic through the renderer print import and
 * continues. */
void RB_SurfaceBad(renderer_surface_t *surface)
{
    (void)surface;
    ri.Printf(R_PRINT_ALL, "Bad surface tesselated.\n");
}

/* Source: CoDUOMP.exe 0x004f3c20.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f3c20_004f3c21.mcode and the
 * rb_surfaceTable initializer at 0x005ce970.
 * Name: exact same-module Mac symbol RB_SurfaceSkip. Surface-table slot one
 * deliberately consumes no data and emits no geometry. */
void RB_SurfaceSkip(renderer_surface_t *surface)
{
    (void)surface;
}

/* Source: CoDUOMP.exe 0x004f1400..0x004f1483.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f1400_004f1484.mcode.
 * Name: exact same-module Mac symbol RB_SurfaceSplash. Renderer-entity type 5
 * selects this body in RB_SurfaceEntity. MSVC inlines the separately emitted
 * RB_AddQuadStamp wrapper here and calls RB_AddQuadStampExt directly.
 *
 * The initial negation and optional mirror negation are kept as two operations
 * because they also preserve the original signed-zero result for a zero-radius
 * entity. */
void RB_SurfaceSplash(void)
{
    const refEntity_t *const entity = &backEnd.currentEntity->e;
    vec3_t left = {-entity->radius, 0.0f, 0.0f};
    vec3_t up = {0.0f, entity->radius, 0.0f};

    if (backEnd.viewParms.isMirror != qfalse) {
        left[0] = -left[0];
    }

    RB_AddQuadStampExt(entity->origin, left, up, entity->shaderRGBA,
                       0.0f, 0.0f, 1.0f, 1.0f);
}

/* Source: CoDUOMP.exe 0x004f1490..0x004f1661.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f1490_004f1662.mcode.
 * Name: exact same-module Mac symbol RB_SurfaceSprite. Renderer-entity type 4
 * selects this body. A zero rotation keeps the camera right/up basis; a
 * nonzero rotation applies the entity's authored clockwise screen rotation.
 * MSVC again inlines RB_AddQuadStamp. */
void RB_SurfaceSprite(void)
{
    vec3_t left, up;
    float radius;
    float radius2;
    float s, c;
    float ang;
    WIDE_FLOAT leftCosineRaw;
    WIDE_FLOAT leftNegativeSineRaw;
    float leftNegativeSine;
    WIDE_FLOAT upCosineRaw;
    WIDE_FLOAT upSineRaw;
    float upSine;

    radius = backEnd.currentEntity->e.radius;
    radius2 = backEnd.currentEntity->e.radius2;

    if (backEnd.currentEntity->e.rotation == 0.0f) {
        left[0] = backEnd.viewParms.orientation.axis[1][0] * radius;
        left[1] = backEnd.viewParms.orientation.axis[1][1] * radius;
        left[2] = backEnd.viewParms.orientation.axis[1][2] * radius;
        up[0] = backEnd.viewParms.orientation.axis[2][0] * radius2;
        up[1] = backEnd.viewParms.orientation.axis[2][1] * radius2;
        up[2] = backEnd.viewParms.orientation.axis[2][2] * radius2;
    } else {
        ang = backEnd.currentEntity->e.rotation * RB_SPRITE_RADIANS_PER_DEGREE;
        coduo_x87_sincosf(ang, &s, &c);

        leftCosineRaw = (WIDE_FLOAT)c * (WIDE_FLOAT)radius;
        leftNegativeSineRaw = -(WIDE_FLOAT)s * (WIDE_FLOAT)radius;
        leftNegativeSine = (float)leftNegativeSineRaw;
        upCosineRaw = (WIDE_FLOAT)c * (WIDE_FLOAT)radius2;
        upSineRaw = (WIDE_FLOAT)s * (WIDE_FLOAT)radius2;
        upSine = (float)upSineRaw;

        /* 0x004f1543..0x004f15a8 retains cosine*radius for all three basis
         * products. The negative-sine product remains live only for X after
         * its 0x004f1579 float store; Y/Z reload the rounded copy. */
        left[0] = (float)(leftNegativeSineRaw * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[2][0] +
                          leftCosineRaw * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[1][0]);
        left[1] = (float)((WIDE_FLOAT)leftNegativeSine * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[2][1] +
                          (WIDE_FLOAT)(float)(leftCosineRaw * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[1][1]));
        left[2] = (float)((WIDE_FLOAT)leftNegativeSine * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[2][2] +
                          (WIDE_FLOAT)(float)(leftCosineRaw * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[1][2]));

        /* 0x004f15ac..0x004f160e is the matching radius2 chain. */
        up[0] = (float)(upSineRaw * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[1][0] +
                        upCosineRaw * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[2][0]);
        up[1] = (float)((WIDE_FLOAT)upSine * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[1][1] +
                        (WIDE_FLOAT)(float)(upCosineRaw * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[2][1]));
        up[2] = (float)((WIDE_FLOAT)upSine * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[1][2] +
                        (WIDE_FLOAT)(float)(upCosineRaw * (WIDE_FLOAT)backEnd.viewParms.orientation.axis[2][2]));
    }

    if (backEnd.viewParms.isMirror) {
        left[0] = -left[0];
        left[1] = -left[1];
        left[2] = -left[2];
    }

    RB_AddQuadStampExt(backEnd.currentEntity->e.origin, left, up, backEnd.currentEntity->e.shaderRGBA,
                       0.0f, 0.0f, 1.0f, 1.0f);
}

/* Source: CoDUOMP.exe 0x004f1670..0x004f184f.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f1670_004f1850.mcode.
 * Name: exact same-module Mac symbol RB_SurfaceOrientedQuad. Renderer-entity
 * type 12 selects this body. Its forward axis supplies an orthogonal local
 * right/up basis; the remaining rotation, scale, mirror, and stamp operations
 * match RB_SurfaceSprite. */
void RB_SurfaceOrientedQuad(void)
{
    const refEntity_t *const entity = &backEnd.currentEntity->e;
    vec3_t basisRight;
    vec3_t basisUp;
    vec3_t left;
    vec3_t up;

    MakeNormalVectors(entity->axis[0], basisRight, basisUp);

    if (entity->rotation == 0.0f) {
        for (int32_t component = 0; component < 3; ++component) {
            left[component] =
                basisRight[component] * entity->radius;
            up[component] =
                basisUp[component] * entity->radius2;
        }
    } else {
        const float radians =
            entity->rotation * RB_SPRITE_RADIANS_PER_DEGREE;
        float cosine;
        float sine;

        coduo_x87_sincosf(radians, &sine, &cosine);
        const WIDE_FLOAT leftCosineRaw =
            (WIDE_FLOAT)cosine * (WIDE_FLOAT)entity->radius;
        const WIDE_FLOAT leftNegativeSineRaw =
            -(WIDE_FLOAT)sine * (WIDE_FLOAT)entity->radius;
        const float leftNegativeSine = (float)leftNegativeSineRaw;
        const WIDE_FLOAT upCosineRaw =
            (WIDE_FLOAT)cosine * (WIDE_FLOAT)entity->radius2;
        const WIDE_FLOAT upSineRaw =
            (WIDE_FLOAT)sine * (WIDE_FLOAT)entity->radius2;
        const float upSine = (float)upSineRaw;

        /* 0x004f1732..0x004f178a follows the sprite chain against the
         * generated local basis, except that the X cosine product is also
         * stored as a float (0x004f1746) before the wide negative-sine term
         * is added to it (0x004f176e). */
        left[0] = (float)(
            leftNegativeSineRaw * (WIDE_FLOAT)basisUp[0] +
            (WIDE_FLOAT)(float)(leftCosineRaw *
                                 (WIDE_FLOAT)basisRight[0]));
        left[1] = (float)(
            (WIDE_FLOAT)leftNegativeSine * (WIDE_FLOAT)basisUp[1] +
            (WIDE_FLOAT)(float)(leftCosineRaw *
                                 (WIDE_FLOAT)basisRight[1]));
        left[2] = (float)(
            (WIDE_FLOAT)leftNegativeSine * (WIDE_FLOAT)basisUp[2] +
            (WIDE_FLOAT)(float)(leftCosineRaw *
                                 (WIDE_FLOAT)basisRight[2]));

        /* 0x004f178e..0x004f17ec retains upSine only for X after its
         * 0x004f17bc float store. */
        up[0] = (float)(
            upSineRaw * (WIDE_FLOAT)basisRight[0] +
            upCosineRaw * (WIDE_FLOAT)basisUp[0]);
        up[1] = (float)(
            (WIDE_FLOAT)upSine * (WIDE_FLOAT)basisRight[1] +
            (WIDE_FLOAT)(float)(upCosineRaw *
                                 (WIDE_FLOAT)basisUp[1]));
        up[2] = (float)(
            (WIDE_FLOAT)upSine * (WIDE_FLOAT)basisRight[2] +
            (WIDE_FLOAT)(float)(upCosineRaw *
                                 (WIDE_FLOAT)basisUp[2]));
    }

    if (backEnd.viewParms.isMirror != qfalse) {
        for (int32_t component = 0; component < 3; ++component) {
            left[component] = -left[component];
        }
    }

    RB_AddQuadStampExt(entity->origin, left, up, entity->shaderRGBA,
                       0.0f, 0.0f, 1.0f, 1.0f);
}

/* Source: CoDUOMP.exe 0x004f1ab0..0x004f22c6.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f1ab0_004f22c7.mcode.
 * Name and source-level vector, GL-state, and immediate-mode calls: exact
 * same-module Mac symbol RB_SurfaceBeam. MSVC inlines the immediate-mode
 * color, begin, vertex, end, and cleanup helpers, which accounts for most of
 * the much larger Windows body.
 *
 * Both rings intentionally remain in beam-local coordinates: one is centered
 * at zero and the other at oldorigin-origin. This body itself applies no
 * entity-origin translation. */
void RB_SurfaceBeam(void)
{
    const refEntity_t *e;
    int32_t i;
    vec3_t perpvec;
    vec3_t direction, normalized_direction;
    vec3_t start_points[RB_BEAM_SEGMENT_COUNT], end_points[RB_BEAM_SEGMENT_COUNT];

    e = &backEnd.currentEntity->e;

    direction[0] = e->oldorigin[0] - e->origin[0];
    normalized_direction[0] = direction[0];
    direction[1] = e->oldorigin[1] - e->origin[1];
    normalized_direction[1] = direction[1];
    direction[2] = e->oldorigin[2] - e->origin[2];
    normalized_direction[2] = direction[2];

    if (VectorNormalize(normalized_direction) == 0.0f)
        return;

    PerpendicularVector(perpvec, normalized_direction);

    perpvec[0] *= RB_BEAM_RADIUS;
    perpvec[1] *= RB_BEAM_RADIUS;
    perpvec[2] *= RB_BEAM_RADIUS;

    for (i = 0; i < RB_BEAM_SEGMENT_COUNT; i++) {
        RotatePointAroundVector(start_points[i], normalized_direction, perpvec, (float)i * RB_BEAM_DEGREES_PER_SEGMENT);
        end_points[i][0] = direction[0] + start_points[i][0];
        end_points[i][1] = direction[1] + start_points[i][1];
        end_points[i][2] = direction[2] + start_points[i][2];
    }

    GL_Bind(tr.whiteImage);
    GL_State(GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE);
    RB_BeginImmediateMode();
    RB_glColor3f(1.0f, 0.0f, 0.0f);
    RB_glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i <= RB_BEAM_SEGMENT_COUNT; i++) {
        RB_glVertex3fv(start_points[i % RB_BEAM_SEGMENT_COUNT]);
        RB_glVertex3fv(end_points[i % RB_BEAM_SEGMENT_COUNT]);
    }
    RB_glEnd();
    RB_EndImmediateMode();
}

/* Source: CoDUOMP.exe 0x004f1850..0x004f1aa2.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f1850_004f1aa3.mcode and
 * rb_surfaceTable[2] at 0x005ce978.
 * Name and source-level RB_CheckOverflow call: exact same-module Mac symbol
 * RB_SurfacePolychain. The source vertex is the public 32-byte polyVert_t:
 * XYZ, base ST, lightmap ST, then four packed color bytes. */
void RB_SurfacePolychain(renderer_surface_t *surfaceData)
{
    srfPoly_t *p = (srfPoly_t *)surfaceData;
    int32_t i, j;
    float *xyz;
    float *st;
    float *lightmapSt;
    uint32_t *color;
    const renderer_light_t *light;
    float radiusSquared;
    uint32_t lightBit;
    WIDE_FLOAT d0, d1, d2;
    WIDE_FLOAT distanceSquared;

    RB_CheckOverflow(p->numVerts, (p->numVerts - 2) * 3);

    /* The original reloads tess.vertexCount at 0x004f188f, after the
     * RB_CheckOverflow flush path returns, so a mid-batch flush rebases this
     * surface at the fresh batch start. A pre-call snapshot writes the poly at
     * stale offsets and emits wrapped fan indexes after a flush. */
    xyz = &tess.xyz[tess.vertexCount * tess.vertexComponentCount];
    st = tess.texCoords[R_TESS_BASE_TEXCOORD_SET][tess.vertexCount];
    lightmapSt = tess.texCoords[R_TESS_LIGHTMAP_TEXCOORD_SET][tess.vertexCount];
    color = &tess.vertexColors[tess.vertexCount];
    for (i = 0; i < p->numVerts; xyz += tess.vertexComponentCount, st += 2, lightmapSt += 2, color++, i++) {
        xyz[0] = p->verts[i].xyz[0];
        xyz[1] = p->verts[i].xyz[1];
        xyz[2] = p->verts[i].xyz[2];
        st[0] = p->verts[i].st[0];
        st[1] = p->verts[i].st[1];
        lightmapSt[0] = p->verts[i].lightmapCoords[0];
        lightmapSt[1] = p->verts[i].lightmapCoords[1];
        memcpy(color, p->verts[i].modulate, sizeof(*color));
    }

    if (tr.refdef.num_dlights > 0 && (tess.shader->lightingFlags & SHADER_LIGHTING_PER_ENTITY)) {
        for (i = 0; i < tr.refdef.num_dlights; i++) {
            lightBit = 1u << (uint32_t)i;

            if (tess.dlightBits & lightBit)
                continue;

            light = &tr.refdef.dlights[i];
            radiusSquared = light->radius * light->radius;
            for (j = 0; j < p->numVerts; j++) {
                /* 0x004f19b0..0x004f19d1 keeps the three differences and
                 * the squared distance on the x87 stack through the compare
                 * with the stored float radius squared. */
                d0 = (WIDE_FLOAT)p->verts[j].xyz[0] - (WIDE_FLOAT)light->transformedPosition[0];
                d1 = (WIDE_FLOAT)p->verts[j].xyz[1] - (WIDE_FLOAT)light->transformedPosition[1];
                d2 = (WIDE_FLOAT)p->verts[j].xyz[2] - (WIDE_FLOAT)light->transformedPosition[2];
                distanceSquared = (d2 * d2 + d1 * d1) + d0 * d0;

                if (distanceSquared < (WIDE_FLOAT)radiusSquared) {
                    tess.dlightBits |= lightBit;
                    break;
                }
            }
        }
    }

    for (i = 0; i < p->numVerts - 2; i++) {
        tess.indexes[tess.indexCount + 0] = (uint16_t)tess.vertexCount;
        tess.indexes[tess.indexCount + 1] = (uint16_t)(tess.vertexCount + i + 1);
        tess.indexes[tess.indexCount + 2] = (uint16_t)(tess.vertexCount + i + 2);
        tess.indexCount += 3;
    }

    tess.vertexCount += p->numVerts;
}

/* Source: CoDUOMP.exe 0x004f3a00..0x004f3b3f.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f3a00_004f3b40.mcode.
 * Name and source-level helper calls: exact same-module Mac symbol
 * RB_SurfaceAxis. MSVC inlines RB_glLineWidth, RB_glBegin, RB_glColor3f,
 * RB_glEnd, and RB_EndImmediateMode while retaining RB_glVertex3f calls. */
void RB_SurfaceAxis(void)
{
    RB_BeginImmediateMode();
    GL_Bind(tr.whiteImage);
    RB_glLineWidth(RB_AXIS_LINE_WIDTH);
    RB_glBegin(GL_LINES);

    RB_glColor3f(1.0f, 0.0f, 0.0f);
    RB_glVertex3f(0.0f, 0.0f, 0.0f);
    RB_glVertex3f(RB_AXIS_LENGTH, 0.0f, 0.0f);

    RB_glColor3f(0.0f, 1.0f, 0.0f);
    RB_glVertex3f(0.0f, 0.0f, 0.0f);
    RB_glVertex3f(0.0f, RB_AXIS_LENGTH, 0.0f);

    RB_glColor3f(0.0f, 0.0f, 1.0f);
    RB_glVertex3f(0.0f, 0.0f, 0.0f);
    RB_glVertex3f(0.0f, 0.0f, RB_AXIS_LENGTH);

    RB_glEnd();
    RB_glLineWidth(RB_DEFAULT_LINE_WIDTH);
    RB_EndImmediateMode();
}

/* Source: CoDUOMP.exe 0x004f22d0..0x004f2504.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f22d0_004f2505.mcode.
 * Name and source-level RB_CheckOverflow call: exact same-module Mac symbol
 * DoLine. The side vector is already normalized; radius supplies the signed
 * offset on both sides of the two endpoints. */
static void DoLine(const vec3_t start, const vec3_t end,
                   const vec3_t side, float radius)
{
    uint32_t packedColor;
    int32_t baseVertex;
    int32_t xyzOffset;

    RB_CheckOverflow(4, 6);
    baseVertex = tess.vertexCount;
    xyzOffset = baseVertex * tess.vertexComponentCount;

    /* Retail adds each unstored radius*side product (negated with fchs
     * for the minus edges) to the endpoint (0x004f233b..0x004f244e). */
    for (int32_t component = 0; component < 3; ++component) {
        tess.xyz[xyzOffset + component] =
            start[component] + (WIDE_FLOAT)radius * side[component];
    }
    xyzOffset += tess.vertexComponentCount;
    for (int32_t component = 0; component < 3; ++component) {
        tess.xyz[xyzOffset + component] =
            start[component] - (WIDE_FLOAT)radius * side[component];
    }
    xyzOffset += tess.vertexComponentCount;
    for (int32_t component = 0; component < 3; ++component) {
        tess.xyz[xyzOffset + component] =
            end[component] + (WIDE_FLOAT)radius * side[component];
    }
    xyzOffset += tess.vertexComponentCount;
    for (int32_t component = 0; component < 3; ++component) {
        tess.xyz[xyzOffset + component] =
            end[component] - (WIDE_FLOAT)radius * side[component];
    }

    tess.texCoords[R_TESS_BASE_TEXCOORD_SET][baseVertex + 0][0] = 0.0f;
    tess.texCoords[R_TESS_BASE_TEXCOORD_SET][baseVertex + 0][1] = 0.0f;
    tess.texCoords[R_TESS_BASE_TEXCOORD_SET][baseVertex + 1][0] = 1.0f;
    tess.texCoords[R_TESS_BASE_TEXCOORD_SET][baseVertex + 1][1] = 0.0f;
    tess.texCoords[R_TESS_BASE_TEXCOORD_SET][baseVertex + 2][0] = 0.0f;
    tess.texCoords[R_TESS_BASE_TEXCOORD_SET][baseVertex + 2][1] = 1.0f;
    tess.texCoords[R_TESS_BASE_TEXCOORD_SET][baseVertex + 3][0] = 1.0f;
    tess.texCoords[R_TESS_BASE_TEXCOORD_SET][baseVertex + 3][1] = 1.0f;

    memcpy(&packedColor, backEnd.currentEntity->e.shaderRGBA,
           sizeof(packedColor));
    tess.vertexColors[baseVertex + 0] = packedColor;
    tess.vertexColors[baseVertex + 1] = packedColor;
    tess.vertexColors[baseVertex + 2] = packedColor;
    tess.vertexColors[baseVertex + 3] = packedColor;

    tess.indexes[tess.indexCount + 0] = (uint16_t)(baseVertex + 0);
    tess.indexes[tess.indexCount + 1] = (uint16_t)(baseVertex + 1);
    tess.indexes[tess.indexCount + 2] = (uint16_t)(baseVertex + 2);
    tess.indexes[tess.indexCount + 3] = (uint16_t)(baseVertex + 2);
    tess.indexes[tess.indexCount + 4] = (uint16_t)(baseVertex + 1);
    tess.indexes[tess.indexCount + 5] = (uint16_t)(baseVertex + 3);

    tess.indexCount += 6;
    tess.vertexCount += 4;
}

/* Source: CoDUOMP.exe 0x004f2510..0x004f2601.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f2510_004f2602.mcode.
 * Name and source-level CrossProduct, VectorNormalize, and DoLine calls:
 * exact same-module Mac symbol RB_SurfaceLine. */
void RB_SurfaceLine(void)
{
    const refEntity_t *const entity = &backEnd.currentEntity->e;
    vec3_t start;
    vec3_t end;
    vec3_t startFromView;
    vec3_t endFromView;
    vec3_t side;

    for (int32_t component = 0; component < 3; ++component) {
        start[component] = entity->origin[component];
        end[component] = entity->oldorigin[component];
        startFromView[component] =
            start[component] -
            backEnd.viewParms.orientation.origin[component];
        endFromView[component] =
            end[component] -
            backEnd.viewParms.orientation.origin[component];
    }

    CrossProduct(startFromView, endFromView, side);
    (void)VectorNormalize(side);
    DoLine(start, end, side, entity->radius);
}

/* Source: CoDUOMP.exe 0x004f2610..0x004f2c9a.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f2610_004f2c9b.mcode.
 * Name and source-level vector, trigonometric, and overflow calls: exact
 * same-module Mac symbol RB_SurfaceCylinder.
 *
 * The projected-size expression retains the executable's separate exact
 * float constants and FastRound conversion. The endpoint at entity.origin
 * uses radius2 (+0x64); entity.oldorigin uses radius (+0x7c). */
void RB_SurfaceCylinder(void)
{
    const refEntity_t *const entity = &backEnd.currentEntity->e;
    vec3_t midpointFromView;
    vec3_t direction;
    vec3_t right;
    vec3_t up;
    vec3_t originRing[RB_CYLINDER_MAX_SIDE_COUNT + 1];
    vec3_t oldOriginRing[RB_CYLINDER_MAX_SIDE_COUNT + 1];
    uint32_t packedColor;
    float distance;
    float sideFraction;
    float angleStep;
    int32_t sideCount;

    /* 0x004f261e..0x004f2676: the X midpoint is stored as a float before the
     * view origin is subtracted, the Z sum is stored before it is halved, and
     * Y stays at x87 width until its final store. */
    {
        const float midpointX = (float)coduo_round_f32(
            ((WIDE_FLOAT)entity->origin[0] + (WIDE_FLOAT)entity->oldorigin[0]) * 0.5L);
        const float sumZ = (float)coduo_round_f32(
            (WIDE_FLOAT)entity->oldorigin[2] + (WIDE_FLOAT)entity->origin[2]);

        midpointFromView[0] = (float)coduo_round_f32(
            (WIDE_FLOAT)midpointX - (WIDE_FLOAT)backEnd.viewParms.orientation.origin[0]);
        midpointFromView[1] = (float)coduo_round_f32(
            ((WIDE_FLOAT)entity->oldorigin[1] + (WIDE_FLOAT)entity->origin[1]) * 0.5L -
            (WIDE_FLOAT)backEnd.viewParms.orientation.origin[1]);
        midpointFromView[2] = (float)coduo_round_f32(
            (WIDE_FLOAT)sumZ * 0.5L - (WIDE_FLOAT)backEnd.viewParms.orientation.origin[2]);
    }
    distance = VectorNormalize(midpointFromView);

    /* 0x004f267f..0x004f269f keeps the products and difference on the x87
     * stack; only the FastRound argument is stored as float. */
    sideCount = FastRound((float)(
        (1.0L -
         (WIDE_FLOAT)distance *
             ((WIDE_FLOAT)backEnd.viewParms.fovX * RB_CYLINDER_INV_90) *
             RB_CYLINDER_INV_1024) *
        (WIDE_FLOAT)RB_CYLINDER_MAX_SIDE_COUNT));
    if (sideCount < RB_CYLINDER_MIN_SIDE_COUNT)
        sideCount = RB_CYLINDER_MIN_SIDE_COUNT;
    else if (sideCount > RB_CYLINDER_MAX_SIDE_COUNT)
        sideCount = RB_CYLINDER_MAX_SIDE_COUNT;

    RB_CheckOverflow(sideCount * 2 + 2, sideCount * 6);

    /* The original re-reads tess.vertexCount after the RB_CheckOverflow call
     * (fresh loads of 0x04844d88 at 0x004f28c0..0x004f2c8d for every index
     * word, the vertex loop base, and the final count), so a mid-batch flush
     * rebases this surface at the fresh batch start. */
    const int32_t baseVertex = tess.vertexCount;

    for (int32_t component = 0; component < 3; ++component) {
        direction[component] =
            entity->origin[component] - entity->oldorigin[component];
    }
    (void)VectorNormalize(direction);
    MakeNormalVectors(direction, right, up);

    /* 0x004f2752..0x004f2772 stores the reciprocal as sideFraction and
     * multiplies the retained x87 quotient by 2*pi for angleStep. */
    const WIDE_FLOAT sideFractionRaw =
        1.0L / (WIDE_FLOAT)sideCount;
    sideFraction = (float)sideFractionRaw;
    angleStep = (float)(
        sideFractionRaw * (WIDE_FLOAT)RB_CYLINDER_TWO_PI);
    for (int32_t sideIndex = 0; sideIndex < sideCount; ++sideIndex) {
        const float angle = (float)sideIndex * angleStep;
        float sine;
        float cosine;

        coduo_x87_sincosf(angle, &sine, &cosine);

        /* 0x004f27b2..0x004f2854: the scaled sine and cosine stay on the x87
         * stack, and the endpoint is added after the up/right sum. */
        const WIDE_FLOAT cosineRadius2 = (WIDE_FLOAT)cosine * (WIDE_FLOAT)entity->radius2;
        const WIDE_FLOAT sineRadius2 = (WIDE_FLOAT)sine * (WIDE_FLOAT)entity->radius2;
        const WIDE_FLOAT cosineRadius = (WIDE_FLOAT)cosine * (WIDE_FLOAT)entity->radius;
        const WIDE_FLOAT sineRadius = (WIDE_FLOAT)sine * (WIDE_FLOAT)entity->radius;

        for (int32_t component = 0; component < 3; ++component) {
            originRing[sideIndex][component] = (float)coduo_round_f32(
                ((WIDE_FLOAT)up[component] * cosineRadius2 + sineRadius2 * (WIDE_FLOAT)right[component]) +
                (WIDE_FLOAT)entity->origin[component]);
        }
        for (int32_t component = 0; component < 3; ++component) {
            oldOriginRing[sideIndex][component] = (float)coduo_round_f32(
                ((WIDE_FLOAT)up[component] * cosineRadius + sineRadius * (WIDE_FLOAT)right[component]) +
                (WIDE_FLOAT)entity->oldorigin[component]);
        }
    }
    for (int32_t component = 0; component < 3; ++component) {
        originRing[sideCount][component] = originRing[0][component];
        oldOriginRing[sideCount][component] = oldOriginRing[0][component];
    }

    for (int32_t sideIndex = 0; sideIndex < sideCount; ++sideIndex) {
        const int32_t firstVertex = baseVertex + sideIndex * 2;

        tess.indexes[tess.indexCount + 0] = (uint16_t)(firstVertex + 0);
        tess.indexes[tess.indexCount + 1] = (uint16_t)(firstVertex + 1);
        tess.indexes[tess.indexCount + 2] = (uint16_t)(firstVertex + 3);
        tess.indexes[tess.indexCount + 3] = (uint16_t)(firstVertex + 3);
        tess.indexes[tess.indexCount + 4] = (uint16_t)(firstVertex + 2);
        tess.indexes[tess.indexCount + 5] = (uint16_t)(firstVertex + 0);
        tess.indexCount += 6;
    }

    memcpy(&packedColor, entity->shaderRGBA, sizeof(packedColor));
    for (int32_t sideIndex = 0; sideIndex <= sideCount; ++sideIndex) {
        const int32_t originVertex = baseVertex + sideIndex * 2;
        const int32_t oldOriginVertex = originVertex + 1;
        /* 0x004f28a9..0x004f28ad copies sideFraction (+0x1c) over the angular
         * step (+0x14) before 0x004f29c4..0x004f2c3c multiplies every emitted
         * S coordinate by it, so S runs from 0 to 1 around the cylinder. */
        const float textureS = (float)sideIndex * sideFraction;
        int32_t xyzOffset =
            originVertex * tess.vertexComponentCount;

        for (int32_t component = 0; component < 3; ++component) {
            tess.xyz[xyzOffset + component] =
                originRing[sideIndex][component];
        }
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][originVertex][0] =
            textureS;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][originVertex][1] = 1.0f;
        tess.vertexColors[originVertex] = packedColor;

        xyzOffset += tess.vertexComponentCount;
        for (int32_t component = 0; component < 3; ++component) {
            tess.xyz[xyzOffset + component] =
                oldOriginRing[sideIndex][component];
        }
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][oldOriginVertex][0] =
            textureS;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][oldOriginVertex][1] = 0.0f;
        tess.vertexColors[oldOriginVertex] = packedColor;
    }

    tess.vertexCount = baseVertex + sideCount * 2 + 2;
}

/* Source: CoDUOMP.exe 0x004f2ca0..0x004f2e86.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f2ca0_004f2e87.mcode.
 * Name: exact same-module Mac symbol DoRailCore. Unlike DoLine, this original
 * helper relies on its callers' surface capacity and does not invoke
 * RB_CheckOverflow. */
static void DoRailCore(const vec3_t start, const vec3_t end, const vec3_t up, float len, float spanWidth)
{
    int32_t vbase;
    const float t = len * RB_RAIL_TEXTURE_SCALE;
    float *xyz;
    float *st;
    uint32_t *color;
    uint32_t rgba;

    xyz = &tess.xyz[tess.vertexCount * tess.vertexComponentCount];
    st = tess.texCoords[R_TESS_BASE_TEXCOORD_SET][tess.vertexCount];
    color = &tess.vertexColors[tess.vertexCount];
    memcpy(&rgba, backEnd.currentEntity->e.shaderRGBA, sizeof(rgba));

    /* Retail adds each unstored width*side product (negated with fchs
     * for the minus edges) to the endpoint (0x004f2cb1..0x004f2dd4). */
    xyz[0] = start[0] + (WIDE_FLOAT)spanWidth * up[0];
    xyz[1] = start[1] + (WIDE_FLOAT)spanWidth * up[1];
    xyz[2] = start[2] + (WIDE_FLOAT)spanWidth * up[2];
    xyz += tess.vertexComponentCount;
    *st++ = 0.0f;
    *st++ = 0.0f;
    *color++ = rgba;

    xyz[0] = start[0] - (WIDE_FLOAT)spanWidth * up[0];
    xyz[1] = start[1] - (WIDE_FLOAT)spanWidth * up[1];
    xyz[2] = start[2] - (WIDE_FLOAT)spanWidth * up[2];
    xyz += tess.vertexComponentCount;
    *st++ = 0.0f;
    *st++ = 1.0f;
    *color++ = rgba;

    xyz[0] = end[0] + (WIDE_FLOAT)spanWidth * up[0];
    xyz[1] = end[1] + (WIDE_FLOAT)spanWidth * up[1];
    xyz[2] = end[2] + (WIDE_FLOAT)spanWidth * up[2];
    xyz += tess.vertexComponentCount;
    *st++ = t;
    *st++ = 0.0f;
    *color++ = rgba;

    xyz[0] = end[0] - (WIDE_FLOAT)spanWidth * up[0];
    xyz[1] = end[1] - (WIDE_FLOAT)spanWidth * up[1];
    xyz[2] = end[2] - (WIDE_FLOAT)spanWidth * up[2];
    *st++ = t;
    *st = 1.0f;
    *color = rgba;

    vbase = tess.vertexCount;
    tess.indexes[tess.indexCount++] = (uint16_t)vbase;
    tess.indexes[tess.indexCount++] = (uint16_t)(vbase + 1);
    tess.indexes[tess.indexCount++] = (uint16_t)(vbase + 2);

    tess.indexes[tess.indexCount++] = (uint16_t)(vbase + 2);
    tess.indexes[tess.indexCount++] = (uint16_t)(vbase + 1);
    tess.indexes[tess.indexCount++] = (uint16_t)(vbase + 3);

    tess.vertexCount += 4;
}

/* Source: CoDUOMP.exe 0x004f2e90..0x004f31b0.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f2e90_004f31b1.mcode.
 * Name and source-level RB_CheckOverflow calls: exact same-module Mac symbol
 * DoRailDiscs. The Windows FSINCOS consumes one float-rounded radians value;
 * the Mac build exposes the original separate sin/cos source calls. */
static void DoRailDiscs(int32_t numSegs, const vec3_t start, const vec3_t dir, const vec3_t right, const vec3_t up)
{
    int32_t i, j;
    vec3_t pos[RB_RAIL_DISC_POINT_COUNT];
    const float scale = (float)r_railWidth->integer * RB_RAIL_DISC_RADIUS_SCALE;
    float c, s;
    float ang;
    WIDE_FLOAT v0, v1;
    float v2;
    WIDE_FLOAT pos1;
    float *xyz;
    float *st;
    uint32_t *color;
    uint32_t rgba;

    if (numSegs > 1)
        numSegs--;
    if (!numSegs)
        return;

    for (i = 0; i < RB_RAIL_DISC_POINT_COUNT; i++) {
        /* 0x004f2ef0..0x004f2f00: both products stay live until radians
         * is stored. */
        ang = (float)((WIDE_FLOAT)(RB_RAIL_DISC_START_ANGLE_DEGREES + i * RB_RAIL_DISC_ANGLE_STEP_DEGREES) * RB_PI_F *
                      RB_INV_180_F);

        coduo_x87_sincosf(ang, &s, &c);

        /* 0x004f2f1a..0x004f2fa7: X and Y keep the scaled ring offset live
         * into the start addition, Z stores it as float first. The stepped
         * Y position adds to the unstored Y sum; X and Z reload the stored
         * positions. */
        v0 = ((WIDE_FLOAT)c * right[0] + (WIDE_FLOAT)s * up[0]) * scale;
        v1 = ((WIDE_FLOAT)c * right[1] + (WIDE_FLOAT)s * up[1]) * scale;
        v2 = (float)(((WIDE_FLOAT)c * right[2] + (WIDE_FLOAT)s * up[2]) * scale);
        pos1 = v1 + start[1];

        pos[i][0] = (float)(v0 + start[0]);
        pos[i][1] = (float)pos1;
        pos[i][2] = v2 + start[2];

        if (numSegs > 1) {
            pos[i][0] += dir[0];
            pos[i][1] = (float)(pos1 + dir[1]);
            pos[i][2] += dir[2];
        }
    }

    memcpy(&rgba, backEnd.currentEntity->e.shaderRGBA, sizeof(rgba));

    for (i = 0; i < numSegs; i++) {
        RB_CheckOverflow(4, 6);

        xyz = &tess.xyz[tess.vertexCount * tess.vertexComponentCount];
        st = tess.texCoords[R_TESS_BASE_TEXCOORD_SET][tess.vertexCount];
        color = &tess.vertexColors[tess.vertexCount];
        for (j = 0; j < RB_RAIL_DISC_POINT_COUNT; j++) {
            xyz[0] = pos[j][0];
            xyz[1] = pos[j][1];
            xyz[2] = pos[j][2];
            xyz += tess.vertexComponentCount;
            *st++ = j < 2 ? 1.0f : 0.0f;
            *st++ = j == 0 || j == 3 ? 0.0f : 1.0f;
            *color++ = rgba;

            pos[j][0] += dir[0];
            pos[j][1] += dir[1];
            pos[j][2] += dir[2];
        }

        tess.indexes[tess.indexCount++] = (uint16_t)(tess.vertexCount + 0);
        tess.indexes[tess.indexCount++] = (uint16_t)(tess.vertexCount + 1);
        tess.indexes[tess.indexCount++] = (uint16_t)(tess.vertexCount + 3);
        tess.indexes[tess.indexCount++] = (uint16_t)(tess.vertexCount + 3);
        tess.indexes[tess.indexCount++] = (uint16_t)(tess.vertexCount + 1);
        tess.indexes[tess.indexCount++] = (uint16_t)(tess.vertexCount + 2);
        tess.vertexCount += 4;
    }
}

/* Source: CoDUOMP.exe 0x004f31c0..0x004f3283.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f31c0_004f3284.mcode.
 * Name and source-level VectorNormalize, MakeNormalVectors, and DoRailDiscs
 * calls: exact same-module Mac symbol RB_SurfaceRailRings. The segment ratio
 * remains retained through the original _ftol2 conversion; only its low
 * dword becomes the signed segment count. */
void RB_SurfaceRailRings(void)
{
    const refEntity_t *e;
    int32_t numSegs;
    float len;
    vec3_t vec;
    vec3_t right, up;
    vec3_t start;
    WIDE_FLOAT rawSegmentCount;

    e = &backEnd.currentEntity->e;

    start[0] = e->oldorigin[0];
    vec[0] = e->origin[0] - start[0];
    start[1] = e->oldorigin[1];
    vec[1] = e->origin[1] - start[1];
    start[2] = e->oldorigin[2];
    vec[2] = e->origin[2] - start[2];

    len = VectorNormalize(vec);
    MakeNormalVectors(vec, right, up);
    rawSegmentCount = (WIDE_FLOAT)len / r_railSegmentLength->value;
    numSegs = coduo_fp_to_i32_extended(rawSegmentCount);
    if (numSegs <= 0)
        numSegs = 1;

    vec[0] = vec[0] * r_railSegmentLength->value;
    vec[1] = vec[1] * r_railSegmentLength->value;
    vec[2] = vec[2] * r_railSegmentLength->value;

    DoRailDiscs(numSegs, start, vec, right, up);
}

/* Source: CoDUOMP.exe 0x004f3290..0x004f33cf.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f3290_004f33d0.mcode.
 * Name and source-level vector/helper calls: exact same-module Mac symbol
 * RB_SurfaceRailCore. */
void RB_SurfaceRailCore(void)
{
    const refEntity_t *e;
    vec3_t right;
    vec3_t start, end;
    vec3_t v1, v2;
    float len;

    e = &backEnd.currentEntity->e;

    start[0] = e->oldorigin[0];
    end[0] = e->origin[0];
    right[0] = end[0] - start[0];
    start[1] = e->oldorigin[1];
    end[1] = e->origin[1];
    right[1] = end[1] - start[1];
    start[2] = e->oldorigin[2];
    end[2] = e->origin[2];
    right[2] = end[2] - start[2];
    len = VectorNormalize(right);

    v1[0] = start[0] - backEnd.viewParms.orientation.origin[0];
    v2[0] = end[0] - backEnd.viewParms.orientation.origin[0];
    v1[1] = start[1] - backEnd.viewParms.orientation.origin[1];
    v2[1] = end[1] - backEnd.viewParms.orientation.origin[1];
    v1[2] = start[2] - backEnd.viewParms.orientation.origin[2];
    v2[2] = end[2] - backEnd.viewParms.orientation.origin[2];
    (void)VectorNormalize(v1);
    (void)VectorNormalize(v2);
    CrossProduct(v1, v2, right);
    (void)VectorNormalize(right);

    DoRailCore(start, end, right, len, r_railCoreWidth->value);
}

/* Source: CoDUOMP.exe 0x004f33d0..0x004f3548.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f33d0_004f3549.mcode.
 * Name and source-level vector/helper calls: exact same-module Mac symbol
 * RB_SurfaceLightningBolt. The four ribbon planes use the original fixed
 * eight-unit width and cumulative 45-degree rotation. */
void RB_SurfaceLightningBolt(void)
{
    const refEntity_t *e;
    float len;
    vec3_t vec;
    vec3_t right;
    vec3_t start, end;
    vec3_t v1, v2;
    int32_t i;
    vec3_t temp;

    e = &backEnd.currentEntity->e;

    start[0] = e->origin[0];
    end[0] = e->oldorigin[0];
    vec[0] = end[0] - start[0];
    start[1] = e->origin[1];
    end[1] = e->oldorigin[1];
    vec[1] = end[1] - start[1];
    start[2] = e->origin[2];
    end[2] = e->oldorigin[2];
    vec[2] = end[2] - start[2];
    len = VectorNormalize(vec);

    v1[0] = start[0] - backEnd.viewParms.orientation.origin[0];
    v2[0] = end[0] - backEnd.viewParms.orientation.origin[0];
    v1[1] = start[1] - backEnd.viewParms.orientation.origin[1];
    v2[1] = end[1] - backEnd.viewParms.orientation.origin[1];
    v1[2] = start[2] - backEnd.viewParms.orientation.origin[2];
    v2[2] = end[2] - backEnd.viewParms.orientation.origin[2];
    (void)VectorNormalize(v1);
    (void)VectorNormalize(v2);
    CrossProduct(v1, v2, right);
    (void)VectorNormalize(right);

    for (i = 0; i < RB_LIGHTNING_PLANE_COUNT; i++) {
        DoRailCore(start, end, right, len, RB_LIGHTNING_CORE_WIDTH);
        RotatePointAroundVector(temp, vec, right, RB_LIGHTNING_ROTATION_DEGREES);
        right[0] = temp[0];
        right[1] = temp[1];
        right[2] = temp[2];
    }
}

/* Source: CoDUOMP.exe 0x004f3b40..0x004f3bc9 plus selector table
 * 0x004f3bcc..0x004f3bfb.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004f3b40_004f3bca.mcode.
 * Name and target roles: exact same-module Mac symbols. Types 8 and 11 share
 * the ordinary default arm in the Windows selector table; type 14 retains the
 * shipped FX-port diagnostic instead of attempting to draw electricity. */
void RB_SurfaceEntity(renderer_surface_t *surface)
{
    (void)surface;
    switch (backEnd.currentEntity->e.reType) {
    case RT_SPLASH:
        RB_SurfaceSplash();
        break;
    case RT_SPRITE:
        RB_SurfaceSprite();
        break;
    case RT_ORIENTED_QUAD:
        RB_SurfaceOrientedQuad();
        break;
    case RT_BEAM:
        RB_SurfaceBeam();
        break;
    case RT_RAIL_CORE:
        RB_SurfaceRailCore();
        break;
    case RT_RAIL_RINGS:
        RB_SurfaceRailRings();
        break;
    case RT_LIGHTNING:
        RB_SurfaceLightningBolt();
        break;
    case RT_ELECTRICITY:
        ri.Printf(R_PRINT_ALL, "FXPORT RT_ELECTRICITY TDB\n");
        break;
    case RT_LINE:
        RB_SurfaceLine();
        break;
    case RT_CYLINDER:
        RB_SurfaceCylinder();
        break;
    default:
        RB_SurfaceAxis();
        break;
    }
}

#undef RB_DEFAULT_LINE_WIDTH
#undef RB_AXIS_LINE_WIDTH
#undef RB_AXIS_LENGTH
#undef RB_SPRITE_RADIANS_PER_DEGREE
#undef RB_LIGHTNING_ROTATION_DEGREES
#undef RB_LIGHTNING_PLANE_COUNT
#undef RB_LIGHTNING_CORE_WIDTH
#undef RB_INV_180_F
#undef RB_PI_F
#undef RB_RAIL_DISC_POINT_COUNT
#undef RB_RAIL_DISC_ANGLE_STEP_DEGREES
#undef RB_RAIL_DISC_START_ANGLE_DEGREES
#undef RB_RAIL_DISC_RADIUS_SCALE
#undef RB_RAIL_TEXTURE_SCALE
#undef RB_CYLINDER_TWO_PI
#undef RB_CYLINDER_INV_1024
#undef RB_CYLINDER_INV_90
#undef RB_CYLINDER_MAX_SIDE_COUNT
#undef RB_CYLINDER_MIN_SIDE_COUNT
#undef RB_BEAM_DEGREES_PER_SEGMENT
#undef RB_BEAM_RADIUS
#undef RB_BEAM_SEGMENT_COUNT
