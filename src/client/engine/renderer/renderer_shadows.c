#include "backend.h"

#include "gl_api.h"
#include "gl_state.h"
#include "renderer_cvars.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    R_MAX_SHADOW_VERTICES = R_MAX_TESS_VERTICES / 2,
    R_MAX_SHADOW_EDGES_PER_VERTEX = 32,
    R_MAX_SHADOW_TRIANGLES = R_MAX_TESS_INDEXES / 3
};

typedef struct renderer_shadow_edge_s {
    int32_t secondVertex;
    qboolean facing;
} renderer_shadow_edge_t;

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(_Alignof(renderer_shadow_edge_t) == 4,
               "i386 shadow-edge alignment changed");
_Static_assert(offsetof(renderer_shadow_edge_t, secondVertex) == 0x00,
               "i386 shadow-edge second vertex moved");
_Static_assert(offsetof(renderer_shadow_edge_t, facing) == 0x04,
               "i386 shadow-edge facing flag moved");
_Static_assert(sizeof(renderer_shadow_edge_t) == 0x08,
               "i386 shadow-edge size changed");
#endif

/* Original Windows storage: triangle-facing flags at 0x027937d8, the
 * 65,536-by-32 edge table at 0x028137d8, and per-vertex edge counts at
 * 0x038137d8. Only the first half of the tessellation vertices may be used by
 * a shadow volume because its extruded copy occupies the second half. */
static qboolean
    facing[R_MAX_SHADOW_TRIANGLES]; /* 0x027937d8 */
static renderer_shadow_edge_t
    rendererShadowEdges[R_MAX_TESS_VERTICES]
                       [R_MAX_SHADOW_EDGES_PER_VERTEX]; /* 0x028137d8 */
static int32_t
    numEdgeDefs[R_MAX_TESS_VERTICES]; /* 0x038137d8 */

/* Source: CoDUOMP.exe 0x004e8710..0x004e8842.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e8710_004e8843.mcode.
 * Name: exact same-module Mac symbol RB_ProjectionShadowDeform. The three
 * orientation-axis Z components form world-up in the entity's local frame;
 * every tessellation vertex is projected along the adjusted entity light
 * direction onto the entity's world-Z shadow plane. */
void RB_ProjectionShadowDeform(void)
{
    float *xyz;
    int32_t i;
    WIDE_FLOAT h;
    vec3_t ground;
    vec3_t light;
    float groundDist;
    WIDE_FLOAT d;
    WIDE_FLOAT lightDir[3];
    float lightDirZ;
    WIDE_FLOAT adjustment;
    float inverseD;

    ground[0] = backEnd.orientation.axis[0][2];
    ground[1] = backEnd.orientation.axis[1][2];
    ground[2] = backEnd.orientation.axis[2][2];

    groundDist = backEnd.orientation.origin[2] - backEnd.currentEntity->e.shadowPlane;

    lightDir[0] = (WIDE_FLOAT)backEnd.currentEntity->lightDir[0];
    lightDir[1] = (WIDE_FLOAT)backEnd.currentEntity->lightDir[1];
    lightDir[2] = (WIDE_FLOAT)backEnd.currentEntity->lightDir[2];
    lightDirZ = backEnd.currentEntity->lightDir[2];
    d = (lightDir[2] * (WIDE_FLOAT)ground[2] + lightDir[1] * (WIDE_FLOAT)ground[1]) + lightDir[0] * (WIDE_FLOAT)ground[0];
    if (d < 0.5L) {
        adjustment = 0.5L - d;

        /* 0x004e8781..0x004e87b5 keeps the three adjusted directions in x87
         * registers. Only Z is also stored as float, and the recomputed dot
         * consumes its retained value. */
        lightDir[0] += adjustment * (WIDE_FLOAT)ground[0];
        lightDir[1] += adjustment * (WIDE_FLOAT)ground[1];
        lightDir[2] += adjustment * (WIDE_FLOAT)ground[2];
        lightDirZ = (float)lightDir[2];
        d = (lightDir[2] * (WIDE_FLOAT)ground[2] + lightDir[1] * (WIDE_FLOAT)ground[1]) + lightDir[0] * (WIDE_FLOAT)ground[0];
    }
    inverseD = (float)(1.0L / d);

    /* 0x004e87ce..0x004e87e7 multiplies retained X/Y by the rounded inverse,
     * then reloads the stored float Z for the third component. */
    light[0] = (float)(lightDir[0] * (WIDE_FLOAT)inverseD);
    light[1] = (float)(lightDir[1] * (WIDE_FLOAT)inverseD);
    light[2] = lightDirZ * inverseD;

    xyz = tess.xyz;
    for (i = 0; i < tess.vertexCount; i++, xyz += tess.vertexComponentCount) {
        /* Retain the plane distance through all three projections; only
         * each resulting vertex coordinate rounds to float. */
        h = (WIDE_FLOAT)xyz[2] * ground[2] + (WIDE_FLOAT)xyz[1] * ground[1] + (WIDE_FLOAT)xyz[0] * ground[0] + groundDist;

        xyz[0] = (float)((WIDE_FLOAT)xyz[0] - (WIDE_FLOAT)light[0] * h);
        xyz[1] = (float)((WIDE_FLOAT)xyz[1] - (WIDE_FLOAT)light[1] * h);
        xyz[2] = (float)((WIDE_FLOAT)xyz[2] - (WIDE_FLOAT)light[2] * h);
    }
}

/* Source: CoDUOMP.exe 0x004e7e10..0x004e7e45.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e7e10_004e7e45.mcode.
 * Name: exact same-module Mac symbol R_AddEdgeDef. The Windows LTCG body of
 * RB_ShadowTessEnd at 0x004e83df..0x004e8471 additionally contains three
 * inlined copies of this append operation. */
void R_AddEdgeDef(int32_t firstVertex, int32_t secondVertex, qboolean facing)
{
    if (numEdgeDefs[firstVertex] == R_MAX_SHADOW_EDGES_PER_VERTEX)
        return;

    rendererShadowEdges[firstVertex][numEdgeDefs[firstVertex]].secondVertex = secondVertex;
    rendererShadowEdges[firstVertex][numEdgeDefs[firstVertex]].facing = facing;
    numEdgeDefs[firstVertex]++;
}

/* Source: CoDUOMP.exe 0x004e7e50..0x004e81d1.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e7e50_004e81d2.mcode.
 * Name and source-level immediate-mode calls: exact same-module Mac symbol
 * R_RenderShadowEdges. The Windows LTCG body inlines the four vertex helpers,
 * RB_glEnd, and RB_EndImmediateMode. */
void R_RenderShadowEdges(void)
{
    int32_t i;
    int32_t c, c2;
    int32_t j, k;
    int32_t i2;
    int32_t hit[2];

    RB_BeginImmediateMode();

    for (i = 0; i < tess.vertexCount; i++) {
        c = numEdgeDefs[i];
        for (j = 0; j < c; j++) {
            if (!rendererShadowEdges[i][j].facing)
                continue;

            hit[0] = 0;
            hit[1] = 0;

            i2 = rendererShadowEdges[i][j].secondVertex;
            c2 = numEdgeDefs[i2];
            for (k = 0; k < c2; k++) {
                if (rendererShadowEdges[i2][k].secondVertex == i)
                    hit[rendererShadowEdges[i2][k].facing]++;
            }

            if (hit[1] == 0) {
                RB_glBegin(GL_TRIANGLE_STRIP);
                RB_glVertex3fv(&tess.xyz[(size_t)i * (size_t)tess.vertexComponentCount]);
                RB_glVertex3fv(&tess.xyz[(size_t)(i + tess.vertexCount) * (size_t)tess.vertexComponentCount]);
                RB_glVertex3fv(&tess.xyz[(size_t)i2 * (size_t)tess.vertexComponentCount]);
                RB_glVertex3fv(&tess.xyz[(size_t)(i2 + tess.vertexCount) * (size_t)tess.vertexComponentCount]);
                RB_glEnd();
            }
        }
    }

    RB_EndImmediateMode();
}

/* Source: CoDUOMP.exe 0x004e81e0..0x004e85a5.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e81e0_004e85a6.mcode.
 * Name: exact same-module Mac symbol RB_ShadowTessEnd. The Windows build
 * inlines R_AddEdgeDef, GL_Bind, GL_State, GL_Cull, and both calls to
 * R_RenderShadowEdges; the maintained source restores those boundaries. */
void RB_ShadowTessEnd(void)
{
    int32_t i;
    int32_t numTris;
    vec3_t lightDir;
    vec3_t extrusion;
    const float *src;
    float *dst;

    if (tess.vertexCount >= R_MAX_SHADOW_VERTICES)
        return;
    if (glConfig.stencilBits < 4)
        return;

    lightDir[0] = backEnd.currentEntity->lightDir[0];
    lightDir[1] = backEnd.currentEntity->lightDir[1];
    lightDir[2] = backEnd.currentEntity->lightDir[2];
    extrusion[0] = lightDir[0] * 512.0f;
    extrusion[1] = lightDir[1] * 512.0f;
    extrusion[2] = lightDir[2] * 512.0f;

    src = tess.xyz;
    dst = &tess.xyz[(size_t)tess.vertexComponentCount * (size_t)tess.vertexCount];
    for (i = 0; i < tess.vertexCount; i++) {
        dst[0] = src[0] - extrusion[0];
        dst[1] = src[1] - extrusion[1];
        dst[2] = src[2] - extrusion[2];
        src += tess.vertexComponentCount;
        dst += tess.vertexComponentCount;
    }

    memset(numEdgeDefs, 0, (size_t)tess.vertexCount * sizeof(numEdgeDefs[0]));

    numTris = tess.indexCount / 3;
    for (i = 0; i < numTris; i++) {
        int32_t i1, i2, i3;
        vec3_t d1, d2, normal;
        const float *v1, *v2, *v3;
        float d;

        i1 = tess.indexes[i * 3 + 0];
        i2 = tess.indexes[i * 3 + 1];
        i3 = tess.indexes[i * 3 + 2];

        v1 = &tess.xyz[(size_t)i1 * (size_t)tess.vertexComponentCount];
        v2 = &tess.xyz[(size_t)i2 * (size_t)tess.vertexComponentCount];
        v3 = &tess.xyz[(size_t)i3 * (size_t)tess.vertexComponentCount];

        d1[0] = v2[0] - v1[0];
        d1[1] = v2[1] - v1[1];
        d1[2] = v2[2] - v1[2];
        d2[0] = v3[0] - v1[0];
        d2[1] = v3[1] - v1[1];
        d2[2] = v3[2] - v1[2];

        /* Retail rounds only the stored normal lanes and the stored dot;
         * products and partial sums stay on the x87 stack
         * (0x004e8354..0x004e83b2). */
        normal[0] = (WIDE_FLOAT)d1[1] * d2[2] - (WIDE_FLOAT)d1[2] * d2[1];
        normal[1] = (WIDE_FLOAT)d1[2] * d2[0] - (WIDE_FLOAT)d1[0] * d2[2];
        normal[2] = (WIDE_FLOAT)d1[0] * d2[1] - (WIDE_FLOAT)d1[1] * d2[0];

        d = (WIDE_FLOAT)normal[2] * lightDir[2] + (WIDE_FLOAT)normal[1] * lightDir[1] + (WIDE_FLOAT)normal[0] * lightDir[0];
        if (d > 0.0f)
            facing[i] = qtrue;
        else
            facing[i] = qfalse;

        R_AddEdgeDef(i1, i2, facing[i]);
        R_AddEdgeDef(i2, i3, facing[i]);
        R_AddEdgeDef(i3, i1, facing[i]);
    }

    GL_Bind(tr.whiteImage);
    /* 0x004e8496 MOV EAX,0x12 = GLS_SRCBLEND_ONE(0x02) | GLS_DSTBLEND_ZERO(0x10),
     * i.e. blend func (GL_ONE, GL_ZERO). A prior pass used GLS_DSTBLEND_ONE (0x20 ->
     * 0x22), an additive dest factor that over-brightens the shadow fill. */
    GL_State(GLS_SRCBLEND_ONE | GLS_DSTBLEND_ZERO);
    qglColor3f(0.20000000298023224f, 0.20000000298023224f, 0.20000000298023224f);
    qglColorMask(qfalse, qfalse, qfalse, qfalse);
    qglEnable(GL_STENCIL_TEST);
    qglStencilFunc(GL_ALWAYS, 1, UINT8_MAX);

    GL_Cull(CT_BACK_SIDED);
    qglStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    R_RenderShadowEdges();

    GL_Cull(CT_FRONT_SIDED);
    qglStencilOp(GL_KEEP, GL_KEEP, GL_DECR);
    R_RenderShadowEdges();

    qglColorMask(qtrue, qtrue, qtrue, qtrue);
}

/* Source: CoDUOMP.exe 0x004e85b0..0x004e8702.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004e85b0_004e8703.mcode.
 * Name: exact same-module Mac symbol RB_ShadowFinish. The Windows LTCG body
 * inlines GL_Cull, GL_Bind, GL_State, the immediate vertex calls, RB_glEnd,
 * and RB_EndImmediateMode. */
void RB_ShadowFinish(void)
{
    if (cg_shadows->integer != 2 || glConfig.stencilBits < 4)
        return;

    qglEnable(GL_STENCIL_TEST);
    qglStencilFunc(GL_NOTEQUAL, 0, UINT8_MAX);
    qglDisable(GL_CLIP_PLANE0);
    GL_Cull(CT_TWO_SIDED);
    GL_Bind(tr.whiteImage);
    qglLoadIdentity();

    RB_BeginImmediateMode();
    RB_glColor3f(0.60000002384185791f, 0.60000002384185791f, 0.60000002384185791f);
    GL_State(GLS_DEPTHMASK_TRUE | GLS_SRCBLEND_DST_COLOR | GLS_DSTBLEND_ZERO);
    RB_glBegin(GL_QUADS);
    RB_glVertex3f(-100.0f, 100.0f, -10.0f);
    RB_glVertex3f(100.0f, 100.0f, -10.0f);
    RB_glVertex3f(100.0f, -100.0f, -10.0f);
    RB_glVertex3f(-100.0f, -100.0f, -10.0f);
    RB_glEnd();

    qglDisable(GL_STENCIL_TEST);
    RB_EndImmediateMode();
}
