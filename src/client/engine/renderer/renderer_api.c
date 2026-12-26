#include "renderer_api.h"

#include "../client/debug_lines.h"
#include "../client/widescreen_2d_compat.h"
#include "../effects/fx_api.h"

#include <string.h>

void RE_ClearScene(void);
void RE_AddPolysToScene(int32_t shaderHandle, int32_t vertexCount,
                        const polyVert_t *vertices, int32_t polyCount);
void RE_AddCoronaToScene(const vec3_t origin, float red, float green,
                         float blue, float scale, int32_t id,
                         int32_t flags);
void RE_RenderScene(const refdef_t *refdef);
void RE_ClearFlares(void);
void RE_SetColor(const float *rgba);
void RE_StretchPic(float x, float y, float width, float height,
                   float s1, float t1, float s2, float t2,
                   int32_t shaderHandle);
void RE_StretchPicGradient(float x, float y, float width, float height,
                           float s1, float t1, float s2, float t2,
                           int32_t shaderHandle, const float *gradientColor,
                           int32_t gradientType);
void RE_StretchPicRotate(float x, float y, float width, float height,
                         float s1, float t1, float s2, float t2,
                         float angleDegrees, int32_t shaderHandle);
void RE_DrawQuadPic(const vec2_t positions[4], const vec2_t texCoords[4],
                    int32_t shaderHandle);
void RE_BeginFrame(stereoFrame_t stereoFrame);
void coduomp_re_begin_frame_compat(stereoFrame_t stereoFrame);
void RE_EndFrame(int32_t *frontEndMsec, int32_t *backEndMsec);
void RE_SaveScreen(void);
void RE_BlendSavedScreen(int32_t duration);
void RE_TrackStatistics(renderer_frame_statistics_t *statistics);
void R_ResetImageAllocations(void);
void R_FreeImageAllocations(void);
refimport_t ri;
refexport_t re;

/* Source: CoDUOMP.exe 0x004c5280..0x004c550d.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004c5280_004c550e.mcode.
 * The Windows body proves the 38-entry import copy, 59-entry export clear,
 * API version 14, diagnostic, every export-table offset, and every target
 * address. Same-module Mac GetRefAPI corroborates the conventional source ABI
 * order (version, imports) and supplies the exact 59 source function names;
 * Windows machine code remains authoritative for behavior. */
refexport_t *GetRefAPI(int32_t apiVersion,
                              const refimport_t *imports)
{
    /* Renderer-owned return storage at original 0x00d92db0. CL_InitRef copies
     * this table into the client-owned re at original 0x049580a0. */
    static refexport_t re;

    memcpy(&ri, imports, sizeof(ri));
    memset(&re, 0, sizeof(re));

    if (apiVersion != RENDERER_API_VERSION) {
        ri.Printf(R_PRINT_ALL,
                  "Mismatched REF_API_VERSION: expected %i, got %i\n",
                  RENDERER_API_VERSION, apiVersion);
        return NULL;
    }

    re.Shutdown = RE_Shutdown;
    re.BeginRegistration = RE_BeginRegistration;
    re.GetXModelByHandle = RE_GetXModelByHandle;
    re.RegisterModel = RE_RegisterModel;
    re.RegisterShader = RE_RegisterShader;
    re.RegisterShaderNoMip = RE_RegisterShaderNoMip;
    re.LoadWorldMap = RE_LoadWorldMap;
    re.FinishLoadingModels = RE_FinishLoadingModels;
    re.SetIgnorePrecacheErrors =
        RE_SetIgnorePrecacheErrors;
    re.GetIgnorePrecacheErrors =
        RE_GetIgnorePrecacheErrors;
    re.GetShaderFromModel = RE_GetShaderFromModel;
    re.SetFXImageMemory = RE_SetFXImageMemory;
    re.GetFXImageMemory = RE_GetFXImageMemory;
    re.GetImageMemory = RE_GetImageMemory;
    re.GetShaderName = RE_GetShaderName;
    re.GetFarPlaneDist = RE_GetFarPlaneDist;
    re.EndRegistration = RE_EndRegistration;
    re.ClearScene = RE_ClearScene;
    re.AddRefEntityToScene = RE_AddRefEntityToScene;
    re.AddPolyToScene = RE_AddPolyToScene;
    re.AddPolysToScene = RE_AddPolysToScene;
    re.AddLightToScene = RE_AddLightToScene;
    re.SetCullDist = RE_SetCullDist;
    re.AddCoronaToScene = RE_AddCoronaToScene;
    re.SetFog = R_SetFog;
    re.SaveFogState = RE_SaveFogState;
    re.RestoreFogState = RE_RestoreFogState;
    re.RenderScene = RE_RenderScene;
    re.ClearFlares = RE_ClearFlares;
    re.SetColor = RE_SetColor;
    re.StretchPic = coduomp_re_stretch_pic_compat;
    re.StretchPicGradient =
        coduomp_re_stretch_pic_gradient_compat;
    re.StretchPicRotate =
        coduomp_re_stretch_pic_rotate_compat;
    re.DrawQuadPic = coduomp_re_draw_quad_pic_compat;
    re.StretchRaw = RE_StretchRaw;
    re.UploadCinematic = RE_UploadCinematic;
    re.BeginFrame = coduomp_re_begin_frame_compat;
    re.EndFrame = RE_EndFrame;
    re.SaveScreen = RE_SaveScreen;
    re.BlendSavedScreen = RE_BlendSavedScreen;
    re.MarkFragments = RE_MarkFragments;
    re.ModelBounds = R_ModelBounds;
    re.TrackStatistics = RE_TrackStatistics;
    re.PickShader = RE_PickShader;
    re.RegisterFont = RE_RegisterFont;
    re.GetEntityToken = R_GetEntityToken;
    re.ResetImageAllocations = R_ResetImageAllocations;
    re.FreeImageAllocations = R_FreeImageAllocations;
    re.CubemapShot = RE_CubemapShot;
    re.CubemapWaterShot = RE_CubemapWaterShot;
    re.LocateDebugStrings = RE_LocateDebugStrings;
    re.LocateDebugLines = RE_LocateDebugLines;
    re.AddPlume = RE_AddPlume;
    re.TextWidth = RE_Text_Width;
    re.TextHeight = RE_Text_Height;
    re.TextPaint = RE_Text_Paint;
    re.TextConsoleWidth = RE_Text_ConsoleWidth;
    re.TextConsolePaint = RE_Text_ConsolePaint;
    re.TextPaintWithCursor = RE_Text_PaintWithCursor;

    return &re;
}
