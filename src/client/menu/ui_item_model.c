#include "ui_runtime.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_int32_bits.h"
#include "compat/coduo_native_x87.h"
#include "math/q_math.h"

#include <stdint.h>
#include <string.h>

enum {
    UI_MODEL_ANGLE_COUNT = 360
};

#define UI_MODEL_VIEW_INSET 1.0f
#define UI_MODEL_DEPTH_SCALE 0.2680000066757202f
#define UI_MODEL_MILLISECONDS_PER_SECOND 1000.0f
#define UI_MODEL_FRAME_TRUNCATION_BIAS \
    (0.5 - (1.0 / 1073741824.0))

extern displayContextDef_t *DC;
void Com_Printf(const char *format, ...);

/*
 * The complete menu-model painter is shared by the two original Windows
 * client DLLs.  After rebasing module-local calls, globals, strings, and
 * constants, the instruction streams agree exactly for the full functions:
 *
 *   uo_cgame_mp_x86.dll  Item_Model_Paint  0x30057240..0x30057674
 *   uo_ui_mp_x86.dll     Item_Model_Paint  0x40018da0..0x400191d4
 *
 * Both bodies retain the same binary32 spill points, x87-to-int conversions,
 * callback reloads, animation update order, and model/refdef field writes.
 * Supporting Mac symbols independently retain the canonical function name.
 */
void Item_Model_Paint(itemDef_t *item)
{
    float x, y, w, h;
    refdef_t refdef;
    refEntity_t ent;
    vec3_t mins, maxs, origin;
    vec3_t angles = {0.0f, 0.0f, 0.0f};
    vec3_t right;
    modelDef_t *modelPtr;

    modelPtr = Item_GetModelDef(item);
    if (modelPtr == NULL || !item->asset) {
        return;
    }

    memset(&refdef, 0, sizeof(refdef));
    refdef.viewaxis[0][0] = 1.0f;
    refdef.viewaxis[1][1] = 1.0f;
    refdef.viewaxis[2][2] = 1.0f;
    refdef.rdflags = RDF_NOWORLDMODEL;

    {
        /* Both DLLs spill each rect +/- constant to binary32 before reloading
         * it for the display-scale multiply. */
        float baseX = item->window.rect.x + UI_MODEL_VIEW_INSET;
        float baseY = item->window.rect.y + UI_MODEL_VIEW_INSET;
        float baseWidth;
        float baseHeight;

        baseWidth = item->window.rect.w - 2.0f * UI_MODEL_VIEW_INSET;
        baseHeight = item->window.rect.h - 2.0f * UI_MODEL_VIEW_INSET;
        x = baseX * DC->xscale;
        y = baseY * DC->yscale;
        w = baseWidth * DC->xscale;
        h = baseHeight * DC->yscale;
    }
    refdef.x = coduo_fp_to_i32_extended((WIDE_FLOAT)x);
    refdef.y = coduo_fp_to_i32_extended((WIDE_FLOAT)y);
    refdef.width = coduo_fp_to_i32_extended((WIDE_FLOAT)w);
    refdef.height = coduo_fp_to_i32_extended((WIDE_FLOAT)h);
    refdef.fov_x = (modelPtr->fovX) ? modelPtr->fovX : w;
    refdef.fov_y = (modelPtr->fovY) ? modelPtr->fovY : h;

    DC->modelBounds(item->asset, mins, maxs);
    origin[2] = -0.5f * (maxs[2] + mins[2]);
    origin[1] = 0.5f * (maxs[1] + mins[1]);
    {
        /* The half-height product is stored as binary32 before the divide. */
        float len = 0.5f * (maxs[2] - mins[2]);

        origin[0] = len / UI_MODEL_DEPTH_SCALE;
    }

    DC->clearScene();
    refdef.time = DC->realTime;

    memset(&ent, 0, sizeof(ent));
    if (modelPtr->rotationSpeed) {
        if (DC->realTime > item->window.nextTime) {
            item->window.nextTime = coduo_int32_from_bits((uint32_t)DC->realTime + (uint32_t)modelPtr->rotationSpeed);
            modelPtr->angle = coduo_int32_from_bits((uint32_t)modelPtr->angle + 1u) % UI_MODEL_ANGLE_COUNT;
        }
    }

    angles[1] = (float)modelPtr->angle;
    AngleVectors(angles, ent.axis[0], right, ent.axis[2]);
    /* 0x300574d1..0x30057501: each left-axis lane is 0.0f - right (FLD 0.0f;
     * FSUB), so a +0.0 right lane yields +0.0 rather than -0.0. */
    ent.axis[1][0] = 0.0f - right[0];
    ent.axis[1][1] = 0.0f - right[1];
    ent.axis[1][2] = 0.0f - right[2];

    if (modelPtr->frameTime) {
        int32_t elapsed;
        float elapsedFloat;
        float fpsFloat;

        elapsed = coduo_int32_from_bits((uint32_t)DC->realTime - (uint32_t)modelPtr->frameTime);
        elapsedFloat = (float)elapsed;
        fpsFloat = (float)modelPtr->fps;
        modelPtr->backlerp = (float)(((WIDE_FLOAT)elapsedFloat / UI_MODEL_MILLISECONDS_PER_SECOND) * (WIDE_FLOAT)fpsFloat +
                                     (WIDE_FLOAT)modelPtr->backlerp);
    }
    if (modelPtr->backlerp > 1.0f) {
        int32_t backLerpWhole = coduo_x87_fistp_i32((WIDE_FLOAT)modelPtr->backlerp - UI_MODEL_FRAME_TRUNCATION_BIAS);

        modelPtr->frame = coduo_int32_from_bits((uint32_t)modelPtr->frame + (uint32_t)backLerpWhole);
        /* NOT_FROM_ORIGINAL_SOURCE: the parser establishes a positive frame
         * span; retain the guard for runtime records while preserving the
         * original positive-span frame wrapping behavior. */
        if (modelPtr->numFrames > 0 &&
            coduo_int32_from_bits((uint32_t)modelPtr->frame - (uint32_t)modelPtr->startFrame) > modelPtr->numFrames) {
            modelPtr->frame = coduo_int32_from_bits((uint32_t)(modelPtr->frame % modelPtr->numFrames) + (uint32_t)modelPtr->startFrame);
        }
        modelPtr->oldFrame = coduo_int32_from_bits((uint32_t)modelPtr->oldFrame + (uint32_t)backLerpWhole);
        if (modelPtr->numFrames > 0 &&
            coduo_int32_from_bits((uint32_t)modelPtr->oldFrame - (uint32_t)modelPtr->startFrame) > modelPtr->numFrames) {
            modelPtr->oldFrame =
                coduo_int32_from_bits((uint32_t)(modelPtr->oldFrame % modelPtr->numFrames) + (uint32_t)modelPtr->startFrame);
        }
        modelPtr->backlerp = (float)((WIDE_FLOAT)modelPtr->backlerp - (float)backLerpWhole);
    }

    modelPtr->frameTime = DC->realTime;

    ent.frame = modelPtr->frame;
    ent.oldframe = modelPtr->oldFrame;
    ent.backlerp = 1.0f - modelPtr->backlerp;
    memcpy(ent.origin, origin, sizeof(origin));
    memcpy(ent.lightingOrigin, origin, sizeof(origin));
    ent.renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;
    memcpy(ent.oldorigin, origin, sizeof(origin));
    DC->addRefEntityToScene(&ent);
    DC->renderScene(&refdef);
}
