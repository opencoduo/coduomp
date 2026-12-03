#include "backend.h"
#include "compat/coduo_fp_conversion.h"
#include "compat/crt/pow_compat.h"

#include "gl_api.h"
#include "gl_state.h"
#include "renderer_gpu_profile.h"
#include "client/common/client_video_settings.h"

#include "../client/debug_lines.h"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../platform/sdl_platform.h"
#endif

#include <math.h>
#include <string.h>

/* Source: CoDUOMP.exe 0x004c0910..0x004c0949.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c0910_004c0949.mcode.
 * Name: same-module Mac symbol RB_Text_Paint.
 *
 * The standalone Windows body is unreferenced because
 * RB_ExecuteRenderCommands contains an inlined copy. */
const void *RB_Text_Paint(const text_paint_command_t *command)
{
    const int32_t textLength = RB_Text_PaintWithCursor(
        command->fontHandle, command->text,
        command->x, command->y, command->scale, &command->color,
        command->cursorPosition, command->cursorCharacter,
        command->fixedAdvance, command->textStyle);
    const size_t commandSize =
        offsetof(text_paint_command_t, text) +
        (size_t)textLength + 1u;
    const size_t alignedCommandSize =
        (commandSize + (sizeof(int32_t) - 1u)) &
        ~(sizeof(int32_t) - 1u);

    return (const uint8_t *)command + alignedCommandSize;
}

/* NOT_FROM_ORIGINAL_SOURCE: apply one command-ordered cgame presentation
 * transition. Flush pending 2D geometry before changing the viewport, then
 * update an already-active 2D projection for the following composition. */
static const void *coduomp_rb_set_cgame_2d_presentation(
    const coduomp_cgame_2d_presentation_command_t *command)
{
    if (tess.indexCount != 0)
        RB_EndSurface();

    coduomp_backend_cgame_2d_compat_active = command->enabled;
    coduomp_backend_cgame_2d_stretch_active = command->stretched;
    coduomp_backend_cgame_text_width_scale = command->textWidthScale;
    if (backEnd.projection2D != qfalse)
        coduomp_apply_2d_presentation_viewport();

    return command + 1;
}

/* NOT_FROM_ORIGINAL_SOURCE: apply one command-ordered console presentation
 * transition. Pending geometry must be flushed because this scope selects a
 * different viewport and text projection from both cgame and fullscreen UI. */
static const void *coduomp_rb_set_console_2d_presentation(
    const coduomp_console_2d_presentation_command_t *command)
{
    if (tess.indexCount != 0)
        RB_EndSurface();

    coduomp_backend_console_2d_compat_active = command->enabled;
    if (backEnd.projection2D != qfalse)
        coduomp_apply_2d_presentation_viewport();

    return command + 1;
}

/* NOT_FROM_ORIGINAL_SOURCE: apply one command-ordered UI presentation
 * transition. This keeps a menu background and every item painted after it on
 * one fitted canvas even if menu scripts rebuild the open-menu stack. */
static const void *coduomp_rb_set_ui_2d_presentation(
    const coduomp_ui_2d_presentation_command_t *command)
{
    if (tess.indexCount != 0)
        RB_EndSurface();

    coduomp_backend_ui_2d_compat_active = command->enabled;
    coduomp_backend_ui_2d_stretch_active = command->stretched;
    if (backEnd.projection2D != qfalse)
        coduomp_apply_2d_presentation_viewport();

    return command + 1;
}


/* Source: CoDUOMP.exe 0x004c0950..0x004c09a1.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c0950_004c09a1.mcode.
 * Name: same-module Mac symbol RB_DrawSurfs.
 *
 * The two REP MOVSD blocks establish the original command layout: a complete
 * 0x188-byte refdef followed by a complete 0x260-byte viewParms record. */
const void *RB_DrawSurfs(const drawSurfsCommand_t *command)
{
    if (tess.indexCount != 0)
        RB_EndSurface();

    backEnd.refdef = command->refdef;
    backEnd.viewParms = command->viewParms;
    RB_RenderDrawSurfList(command->drawSurfs, command->numDrawSurfs);
    return command + 1;
}

/* Source: CoDUOMP.exe 0x004c09b0..0x004c09fa.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c09b0_004c09fa.mcode.
 * Name: same-module Mac symbol RB_DrawBuffer. */
const void *RB_DrawBuffer(const drawBufferCommand_t *command)
{
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    /* NOT_FROM_ORIGINAL_SOURCE: compiler-gated GPU diagnostic timing. */
    const qboolean gpuProfileStarted = coduomp_gpu_profile_begin(
        CODUOMP_GPU_PROFILE_PHASE_CLEAR, NULL);
#endif
    /* NOT_FROM_ORIGINAL_SOURCE: an error abort between a scope's queued open
     * and close markers leaves the backend presentation flags stuck across
     * frames. No legitimate scope spans this frame-begin command, so it
     * restores the neutral presentation state. */
    coduomp_backend_cgame_2d_compat_active = qfalse;
    coduomp_backend_cgame_2d_stretch_active = qfalse;
    coduomp_backend_cgame_text_width_scale = 1.0f;
    coduomp_backend_console_2d_compat_active = qfalse;
    coduomp_backend_ui_2d_compat_active = qfalse;
    coduomp_backend_ui_2d_stretch_active = qfalse;
    qglDrawBuffer(command->buffer);

    if (r_clear->integer != 0) {
        qglClearColor(tr.identityLight, 0.0f, tr.identityLight * 0.5f, 1.0f);
        qglClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }

    if ((r_aspectMode == NULL || r_aspectMode->integer != CODUOMP_ASPECT_MODE_FIT_SCREEN) &&
        ((r_aspectMode != NULL && r_aspectMode->integer == CODUOMP_ASPECT_MODE_LETTERBOX) ||
         (r_uifullscreen != NULL && r_uifullscreen->integer != 0))) {
        /* COMPATIBILITY_PATCH (NOT_FROM_ORIGINAL_SOURCE): erase the complete
         * drawable before classic 4:3 presentation or fullscreen 2D menus
         * restrict their viewport. Native gameplay leaves its full-width 3D
         * scene visible behind the aspect-correct HUD. The explicit full
         * scissor matters because the previous frame may have ended with the
         * fitted 2D scissor still active. */
        qglViewport(0, 0, glConfig.vidWidth, glConfig.vidHeight);
        qglScissor(0, 0, glConfig.vidWidth, glConfig.vidHeight);
        qglClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        qglClear(GL_COLOR_BUFFER_BIT);
    }

#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    coduomp_gpu_profile_end(gpuProfileStarted);
#endif
    return command + 1;
}

/* Source: CoDUOMP.exe 0x004c0c80..0x004c0d08.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c0c80_004c0d08.mcode.
 * Name: same-module Mac symbol RB_SaveScreen. */
const void *RB_SaveScreen(const save_screen_command_t *command)
{
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    /* NOT_FROM_ORIGINAL_SOURCE: compiler-gated GPU diagnostic timing. */
    qboolean gpuProfileStarted;
#endif

    if (!backEnd.projection2D)
        RB_SetGL2D();
    if (tess.vertexCount != 0)
        RB_EndSurface();

#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    gpuProfileStarted = coduomp_gpu_profile_begin(
        CODUOMP_GPU_PROFILE_PHASE_SCREEN_COPY, NULL);
#endif
    RB_EndMultitexture();
    GL_Bind(tr.screenImage);
    qglCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0,
                         glConfig.vidWidth, glConfig.vidHeight);
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    coduomp_gpu_profile_end(gpuProfileStarted);
#endif

    tr.screenImageSaveTime = backEnd.refdef.time;
    tr.screenImageSMax =
        (float)glConfig.vidWidth / (float)tr.screenImageWidth;
    tr.screenImageTMax =
        (float)glConfig.vidHeight / (float)tr.screenImageHeight;
    return command + 1;
}

/* Source: CoDUOMP.exe 0x004c0d10..0x004c0de6.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c0d10_004c0de6.mcode.
 * Name: same-module Mac symbol RB_BlendSavedScreen.
 *
 * The base, clamp, scale, and rounding bias retain the exact constants
 * loaded at 0x004c0d42, 0x004c0d55, 0x004c0d6a, and 0x004c0d82. */
const void *RB_BlendSavedScreen(
    const blend_saved_screen_command_t *command)
{
    if (!backEnd.projection2D)
        RB_SetGL2D();

    /* 0x004c0d22 reads backEnd.refdef.time only AFTER the conditional
     * RB_SetGL2D above, which restamps it with ri.Milliseconds(); the blend
     * follows the 3D view, so this always measures wall-clock milliseconds
     * since RB_SaveScreen stamped the same field. Reading it before the call
     * subtracts a wall-clock stamp from the scene's game time and never blends. */
    const int32_t elapsed = backEnd.refdef.time - tr.screenImageSaveTime;

    if (elapsed < command->duration) {
        const double blendBase = 0.009999999776482582;
        const double roundingBias = 9.313225746154785e-10;
        /* 0x004c0d42 FLD 0.01 first (pow base, st1), then FILD elapsed /
         * FIDIV duration (exponent, st0) before _CIpow: the retained fraction
         * is 0.01^(elapsed/duration), fading toward 0.01 as the level ramps
         * down. 0x004c0d55..0x004c0d7a retains the pow result through the
         * clamp and multiplication, then performs the sole binary32 spill. */
        long double blendRaw = coduomp_math_powl(
            (long double)blendBase,
            (long double)elapsed / (long double)command->duration);
        renderer_rgba8_t color = {
            .components = {255, 255, 255, 0}
        };

        if (blendRaw > (long double)0.9900000095367432f)
            blendRaw = (long double)0.9900000095367432f;
        const float blend = (float)(
            blendRaw * (long double)255.0f);
        /* 0x004c0d82..0x004c0d98: binary64 bias add, FISTP m32 under
         * round-to-nearest, then the low byte is stored. */
        color.components[3] =
            (uint8_t)coduo_fp_round_to_i32_f64((double)blend + roundingBias);

        RB_DrawStretchPic(tr.screenImageShader,
                          0.0f, 0.0f,
                          (float)glConfig.vidWidth,
                          (float)glConfig.vidHeight,
                          0.0f, tr.screenImageTMax,
                          tr.screenImageSMax, 0.0f,
                          &color);
    }

    return command + 1;
}

/* Source: CoDUOMP.exe 0x004c0a00..0x004c0c74.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c0a00_004c0c74.mcode.
 * Name: same-module Mac symbol RB_ShowImages. */
void RB_ShowImages(void)
{
    const float columnScale = 0.03125f;
    const float rowScale = 0.0416666679084301f;
    const float imageSizeScale = 0.0009765625f;
    int32_t startTime;

    if (!backEnd.projection2D)
        RB_SetGL2D();

    qglClear(GL_COLOR_BUFFER_BIT);
    qglFinish();
    startTime = ri.Milliseconds();

    GL_Bind(tr.screenImage);
    qglCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0,
                         glConfig.vidWidth, glConfig.vidHeight);

    for (int32_t imageIndex = 0; imageIndex < tr.imageCount; ++imageIndex) {
        image_t *image = tr.images[imageIndex];
        if (image->link.textureSheet != NULL)
            continue;

        tr.showImagesShader->stages[0]->bundle[0].image[0] = image;
        RB_BeginSurface(tr.showImagesShader, 3);

        /* 0x004c0aad begins these dimensions only after the sheet-image
         * rejection and RB_BeginSurface side effects above. */
        long double widthRaw =
            (long double)glConfig.vidWidth *
            (long double)columnScale;
        long double heightRaw =
            (long double)glConfig.vidHeight *
            (long double)rowScale;
        const int32_t column = imageIndex % 32;
        const int32_t row = imageIndex / 32;
        const float x = (float)(
            (long double)column * widthRaw);
        const long double yRaw =
            (long double)row * heightRaw;
        const float y = (float)yRaw;

        if (r_showImages->integer == 2) {
            widthRaw =
                (widthRaw * (long double)image->uploadWidth) *
                (long double)imageSizeScale;
            heightRaw =
                (heightRaw * (long double)image->uploadHeight) *
                (long double)imageSizeScale;
        }

        /* 0x4c0b3d..0x4c0bfb keeps Y, width, and height on the x87 stack;
         * X was explicitly rounded before the right-edge addition. */
        const float right = (float)(
            (long double)x + widthRaw);
        const float bottom = (float)(
            yRaw + heightRaw);

        tess.xyz[0] = x;
        tess.xyz[1] = y;
        tess.xyz[2] = 0.0f;
        tess.xyz[3] = right;
        tess.xyz[4] = y;
        tess.xyz[5] = 0.0f;
        tess.xyz[6] = right;
        tess.xyz[7] = bottom;
        tess.xyz[8] = 0.0f;
        tess.xyz[9] = x;
        tess.xyz[10] = bottom;
        tess.xyz[11] = 0.0f;

        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][0][0] = 0.0f;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][0][1] = 0.0f;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][1][0] = 1.0f;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][1][1] = 0.0f;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][2][0] = 1.0f;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][2][1] = 1.0f;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][3][0] = 0.0f;
        tess.texCoords[R_TESS_BASE_TEXCOORD_SET][3][1] = 1.0f;

        tess.indexes[0] = 0;
        tess.indexes[1] = 1;
        tess.indexes[2] = 3;
        tess.indexes[3] = 3;
        tess.indexes[4] = 1;
        tess.indexes[5] = 2;
        tess.indexCount = 6;
        tess.vertexCount = 4;
        RB_EndSurface();
    }

    qglFinish();
    ri.Printf(R_PRINT_ALL, "%i msec to draw all images\n",
              ri.Milliseconds() - startTime);
}

/* Source: CoDUOMP.exe 0x004c0df0..0x004c1109.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c0df0_004c1109.mcode.
 * Name and source-level helper boundaries: same-module Mac RB_SwapBuffers call
 * graph. MSVC inlines CL_UpdateDebugData, GL_Cull, RB_glColor3fv,
 * RB_gl{Begin,Vertex2i,End}, and RB_EndImmediateMode into the Windows body.
 * The maintained source restores those original boundaries while retaining
 * the exact Windows conditions, table values, and command result. */
const void *RB_SwapBuffers(const swapBuffersCommand_t *command)
{
    static const int32_t overdrawStencilReferences[] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 20, 40, 80, 200
    };
    static const vec3_t overdrawColors[] = {
        {0.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f},
        {0.0f, 1.0f, 1.0f},
        {0.0f, 0.0f, 1.0f},
        {1.0f, 1.0f, 0.0f},
        {1.0f, 0.699999988079071f, 0.0f},
        {1.0f, 0.0f, 0.0f},
        {1.0f, 0.30000001192092896f, 0.30000001192092896f},
        {1.0f, 0.5f, 0.5f},
        {1.0f, 0.0f, 0.699999988079071f},
        {1.0f, 0.0f, 1.0f},
        {0.5199999809265137f, 0.4099999964237213f,
         0.30000001192092896f},
        {1.0f, 1.0f, 1.0f},
        {0.5f, 0.5f, 0.5f}
    };

    if (tess.indexCount != 0)
        RB_EndSurface();

#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    /* NOT_FROM_ORIGINAL_SOURCE: the pending 2D surface ends above. Close its
     * query before platform presentation; GLimp_EndFrame separately measures
     * the output-composite GPU pass without spanning the blocking window swap. */
    coduomp_gpu_profile_suspend_segment();
#endif

    CL_UpdateDebugData();
    RB_DrawDebug();
    CL_FlushDebugData(qfalse);

    if (r_showImages->integer != 0)
        RB_ShowImages();

    if (r_measureOverdraw->integer != 0) {
        if (r_measureOverdraw->integer >= 2) {
            const int32_t pixelCount = (int32_t)(
                (uint32_t)glConfig.vidWidth *
                (uint32_t)glConfig.vidHeight);
            uint8_t *stencilValues =
                ri.Hunk_AllocateTempMemory(
                    (size_t)(uint32_t)pixelCount);
            int32_t stencilSum = 0;

            qglReadPixels(0, 0, glConfig.vidWidth, glConfig.vidHeight,
                          GL_STENCIL_INDEX, GL_UNSIGNED_BYTE, stencilValues);
            for (int32_t pixelIndex = 0;
                 pixelIndex < pixelCount;
                 ++pixelIndex) {
                stencilSum = (int32_t)(
                    (uint32_t)stencilSum +
                    (uint32_t)stencilValues[pixelIndex]);
            }
            backEnd.pc.overdrawSum = (float)(
                (long double)backEnd.pc.overdrawSum +
                (long double)stencilSum);
            ri.Hunk_FreeTempMemory(stencilValues);
        }

        if (r_measureOverdraw->integer != 2) {
            RB_SetGL2D();
            RB_BeginImmediateMode();
            /* The overdraw tint replaces the frame (destination factor zero). */
            GL_State(GLS_DEPTHTEST_DISABLE |
                     GLS_SRCBLEND_ONE |
                     GLS_DSTBLEND_ZERO);
            GL_Bind(tr.whiteImage);
            GL_Cull(CT_TWO_SIDED);
            qglLoadIdentity();
            qglStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);

            for (int32_t colorIndex =
                     (int32_t)(sizeof(overdrawColors) /
                               sizeof(overdrawColors[0])) - 1;
                 colorIndex >= 0;
                 --colorIndex) {
                qglStencilFunc(GL_GEQUAL,
                               overdrawStencilReferences[colorIndex],
                               UINT32_MAX);
                RB_glColor3fv(overdrawColors[colorIndex]);
                RB_glBegin(GL_POLYGON);
                RB_glVertex2i(0, 0);
                RB_glVertex2i(glConfig.vidWidth, 0);
                RB_glVertex2i(glConfig.vidWidth, glConfig.vidHeight);
                RB_glVertex2i(0, glConfig.vidHeight);
                RB_glEnd();
            }

            RB_EndImmediateMode();
        }
    }

    if (glState.finishCalled == qfalse) {
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
        /* NOT_FROM_ORIGINAL_SOURCE: isolate an explicit GPU drain from swap. */
        coduomp_gpu_profile_finish_begin();
#endif
        qglFinish();
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
        coduomp_gpu_profile_finish_end();
#endif
    }

    GLimp_LogComment(
        "***************** RB_SwapBuffers *****************\n\n\n");

    if (r_swapDelay->integer == 0) {
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
        /* NOT_FROM_ORIGINAL_SOURCE: time the complete platform presentation
         * path, not only its GPU gamma-composite commands. */
        coduomp_gpu_profile_present_begin();
#endif
        GLimp_EndFrame();
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
        coduomp_gpu_profile_present_end();
#endif
        backEnd.projection2D = qfalse;
    } else {
        qglFlush();
        backEnd.projection2D = qfalse;
        backEnd.endFramePending = qtrue;
    }

    return command + 1;
}

/* Source: CoDUOMP.exe 0x004c1110..0x004c1274.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c1110_004c1274.mcode.
 * Name: same-module Mac symbol RB_ExecuteRenderCommands.
 *
 * The Windows jump table at 0x004c1274 proves command ids 1 through 11 and
 * their handlers. An id outside that range terminates the command stream. */
void RB_ExecuteRenderCommands(const void *data)
{
    const uint8_t *commandBytes = data;
    const int32_t startTime = ri.Milliseconds();

    if (backEnd.endFramePending != qfalse) {
        backEnd.endFramePending = qfalse;
        GLimp_EndFrame();
    }

#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    /* NOT_FROM_ORIGINAL_SOURCE: delimit one diagnostic backend frame. */
    coduomp_gpu_profile_frame_begin();
#endif

    backEnd.dynamicBuffer.freeBytes = backEnd.dynamicBuffer.capacity;
    backEnd.dynamicBuffer.allocationSequence = 0;
    backEnd.dynamicBuffer.reclaimSequence = 1;
    backEnd.dynamicBuffer.allocations[0].offset = -1;
    backEnd.dynamicBuffer.currentOffset = 0;
    backEnd.dynamicBuffer.frameSerial = tr.dynamicBufferFrameSerial;

    for (;;) {
        int32_t commandId;
        memcpy(&commandId, commandBytes, sizeof(commandId));

#if defined(CODUOMP_RENDERER_GPU_PROFILE)
        /* NOT_FROM_ORIGINAL_SOURCE: group adjacent command classes so phase
         * timing needs only a few non-overlapping queries per frame. */
        switch ((renderer_command_id_t)commandId) {
        case RC_DRAW_SURFS:
            coduomp_gpu_profile_segment(CODUOMP_GPU_PROFILE_PHASE_SCENE);
            break;
        case RC_SET_COLOR:
        case RC_STRETCH_PIC:
        case RC_STRETCH_PIC_GRADIENT:
        case RC_STRETCH_PIC_ROTATE:
        case RC_DRAW_QUAD_PIC:
        case RC_TEXT_PAINT_WITH_CURSOR:
        case RC_SET_CGAME_2D_PRESENTATION:
        case RC_SET_CONSOLE_2D_PRESENTATION:
        case RC_SET_UI_2D_PRESENTATION:
            coduomp_gpu_profile_segment(CODUOMP_GPU_PROFILE_PHASE_2D);
            break;
        case RC_SWAP_BUFFERS:
            /* RB_SwapBuffers closes pending 2D geometry before suspending the
             * command-group query, so the boundary must be set there. */
            break;
        case RC_DRAW_BUFFER:
            coduomp_gpu_profile_segment(CODUOMP_GPU_PROFILE_PHASE_CLEAR);
            break;
        case RC_SAVE_SCREEN:
        case RC_BLEND_SAVED_SCREEN:
            coduomp_gpu_profile_segment(
                CODUOMP_GPU_PROFILE_PHASE_SCREEN_COPY);
            break;
        case RC_END_OF_LIST:
            break;
        default:
            coduomp_gpu_profile_segment(CODUOMP_GPU_PROFILE_PHASE_MISC);
            break;
        }
#endif

        switch ((renderer_command_id_t)commandId) {
        case RC_SET_COLOR:
            commandBytes = RB_SetColor(
                (const setColorCommand_t *)commandBytes);
            break;

        case RC_STRETCH_PIC: {
            const stretchPicCommand_t *command =
                (const stretchPicCommand_t *)commandBytes;

            RB_DrawStretchPic(command->shader,
                              command->x, command->y,
                              command->w, command->h,
                              command->s1, command->t1,
                              command->s2, command->t2,
                              &backEnd.color2D);
            commandBytes = (const uint8_t *)(command + 1);
            break;
        }

        case RC_STRETCH_PIC_GRADIENT:
            commandBytes = RB_StretchPicGradient(
                (const stretch_pic_gradient_command_t *)commandBytes);
            break;

        case RC_STRETCH_PIC_ROTATE:
            commandBytes = RB_StretchPicRotate(
                (const stretch_pic_rotate_command_t *)commandBytes);
            break;

        case RC_DRAW_QUAD_PIC:
            commandBytes = RB_DrawQuadPic(
                (const draw_quad_pic_command_t *)commandBytes);
            break;

        case RC_TEXT_PAINT_WITH_CURSOR:
            commandBytes = RB_Text_Paint(
                (const text_paint_command_t *)commandBytes);
            break;

        case RC_DRAW_SURFS:
            commandBytes = RB_DrawSurfs(
                (const drawSurfsCommand_t *)commandBytes);
            break;

        case RC_DRAW_BUFFER:
            commandBytes = RB_DrawBuffer(
                (const drawBufferCommand_t *)commandBytes);
            break;

        case RC_SAVE_SCREEN:
            commandBytes = RB_SaveScreen(
                (const save_screen_command_t *)commandBytes);
            break;

        case RC_BLEND_SAVED_SCREEN:
            commandBytes = RB_BlendSavedScreen(
                (const blend_saved_screen_command_t *)commandBytes);
            break;

        case RC_SWAP_BUFFERS:
            commandBytes = RB_SwapBuffers(
                (const swapBuffersCommand_t *)commandBytes);
            break;

        case RC_SET_CGAME_2D_PRESENTATION:
            commandBytes = coduomp_rb_set_cgame_2d_presentation(
                (const coduomp_cgame_2d_presentation_command_t *)commandBytes);
            break;

        case RC_SET_CONSOLE_2D_PRESENTATION:
            commandBytes = coduomp_rb_set_console_2d_presentation(
                (const coduomp_console_2d_presentation_command_t *)commandBytes);
            break;

        case RC_SET_UI_2D_PRESENTATION:
            commandBytes = coduomp_rb_set_ui_2d_presentation(
                (const coduomp_ui_2d_presentation_command_t *)commandBytes);
            break;


        case RC_END_OF_LIST:
        default:
            backEnd.pc.commandMsec = ri.Milliseconds() - startTime;
            if (tr.dynamicBufferMaxFrameSerial <
                backEnd.dynamicBuffer.frameSerial) {
                tr.dynamicBufferMaxFrameSerial =
                    backEnd.dynamicBuffer.frameSerial;
            }
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
            /* NOT_FROM_ORIGINAL_SOURCE: collect without waiting for the GPU. */
            coduomp_gpu_profile_frame_end();
#endif
            return;
        }
    }
}
