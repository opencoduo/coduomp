#include "backend.h"

#include "gl_api.h"
#include "gl_state.h"
#include "renderer_gpu_profile.h"

/* NOT_FROM_ORIGINAL_SOURCE: two complete model replays keep visible front
 * surfaces in their visible color even when another surface of the same body is behind them. */
static qboolean coduompXrayOccludedPass;
enum {
    CODUOMP_XRAY_OCCLUDED_PASS,
    CODUOMP_XRAY_VISIBLE_PASS,
    CODUOMP_XRAY_PASS_COUNT
};

/* NOT_FROM_ORIGINAL_SOURCE: flat observer silhouettes against the completed
 * scene depth. Neither pass writes depth or changes the normal scene lighting. */
static void coduomp_xray_stage_iterator(qboolean optimizedSurfaceEnded)
{
    (void)optimizedSurfaceEnded;
    RB_SelectStorage(R_STATIC_VERTEX_MEMORY_HUNK);
    RB_EndMultitexture();
    GL_ClientState(GLS_CLIENT_VERTEX_ARRAY);
    GL_Bind(tr.whiteImage);
    GL_TexEnv(GL_MODULATE);
    GL_Cull(CT_TWO_SIDED);
    /* The legacy GLS_DEPTHFUNC_GREATER spelling selects GL_ALWAYS. Use an
     * actual greater-depth test here and restore the cached LEQUAL state. */
    GL_State(0);
    qglDepthFunc(coduompXrayOccludedPass ? GL_GREATER : GL_LEQUAL);
    /* NOT_FROM_ORIGINAL_SOURCE: the replay can differ by depth-buffer rounding
     * from the material pass, particularly when optimized model drawing used
     * another transform path. Bias both complementary tests toward the viewer
     * so exposed surfaces do not fail against their own depth. Keep depth writes
     * disabled and use only a rasterization-scale offset, not a world-distance
     * allowance that could classify bodies behind walls as visible. */
    qglEnable(GL_POLYGON_OFFSET_FILL);
    qglPolygonOffset(-1.0f, -1.0f);
    if ((backEnd.currentEntity->e.renderfx & RF_CODUOMP_XRAY_FRIENDLY) != 0) {
        if (coduompXrayOccludedPass)
            qglColor4f(0.0f, 0.85f, 1.0f, 1.0f);
        else
            qglColor4f(0.1f, 0.35f, 1.0f, 1.0f);
    } else {
        if (coduompXrayOccludedPass)
            qglColor4f(1.0f, 0.25f, 0.65f, 1.0f);
        else
            qglColor4f(0.65f, 0.25f, 1.0f, 1.0f);
    }
    qglVertexPointer(3, GL_FLOAT, 0, tess.xyz);
    GL_DrawElements(GL_TRIANGLES, tess.indexCount, GL_UNSIGNED_SHORT, tess.indexes);
    qglDisable(GL_POLYGON_OFFSET_FILL);
    qglDepthFunc(GL_LEQUAL);
}

/* NOT_FROM_ORIGINAL_SOURCE: replay only marked model surfaces after
 * world depth is complete. CPU tessellation also supports optimized GPU model
 * submissions without depending on their material programs or vertex stores. */
static void coduomp_draw_spectator_xray(const drawSurf_t *drawSurfs, int32_t count)
{
    qboolean any = qfalse;
    for (int32_t i = 0; i < backEnd.refdef.num_entities; ++i) {
        if (backEnd.refdef.entities[i].e.renderfx & RF_CODUOMP_SPECTATOR_XRAY) {
            any = qtrue;
            break;
        }
    }
    if (!any || backEnd.viewParms.isPortal)
        return;

    const uint32_t savedState = glState.glStateBits;
    const renderer_static_vertex_memory_source_t savedStorage = glState.currentStorageMode;
    shader_t overlay = *tr.defaultShader;
    overlay.optimalStageIteratorFunc = coduomp_xray_stage_iterator;
    overlay.surfaceFlags = 0;
    overlay.flags = 0;
    overlay.lightingFlags = 0;
    qglMatrixMode(GL_PROJECTION);
    qglLoadMatrixf(backEnd.viewParms.projectionMatrix);
    qglMatrixMode(GL_MODELVIEW);
    qglDepthRange(0.0, 1.0);
    GL_Normalize(0);

    for (int32_t pass = 0; pass < CODUOMP_XRAY_PASS_COUNT; ++pass) {
        coduompXrayOccludedPass = pass == CODUOMP_XRAY_OCCLUDED_PASS;
        for (int32_t i = 0; i < count; ++i) {
            const drawSurf_t *draw = &drawSurfs[i];
            const int32_t type = draw->surface->surfaceType;
            if ((draw->sort & R_SORT_WORLD_ENTITY) != 0 ||
                type < R_SURFACE_XMODEL_RIGID || type > R_SURFACE_XMODEL_WEIGHT_SSE)
                continue;
            shader_t *material = tr.sortedShaders[(draw->sort >> R_SORT_SHADER_SHIFT) & R_SORT_SHADER_MASK];
            if (material == tr.stencilShadowShader)
                continue;
            const uint32_t entityIndex = (draw->sort >> R_SORT_ENTITY_SHIFT) & R_SORT_ENTITY_MASK;
            if (entityIndex >= (uint32_t)backEnd.refdef.num_entities)
                continue;
            trRefEntity_t *entity = &backEnd.refdef.entities[entityIndex];
            if ((entity->e.renderfx & RF_CODUOMP_SPECTATOR_XRAY) == 0 ||
                (entity->e.renderfx & RF_DEPTH_RANGE_FLAGS) != 0)
                continue;
            backEnd.currentEntity = entity;
            R_RotateForEntity(entity, &backEnd.viewParms, &backEnd.orientation);
            qglLoadMatrixf(backEnd.orientation.modelMatrix);
            RB_BeginSurface(&overlay, R_DYNAMIC_TESS_STORAGE);
            renderer_surface_t *surface = draw->surface;
            if (type == R_SURFACE_XMODEL_WEIGHT || type == R_SURFACE_XMODEL_WEIGHT_SSE ||
                type == R_SURFACE_XMODEL_RIGID || type == R_SURFACE_XMODEL_RIGID_SSE) {
                rb_surfaceTable[type](surface);
            } else {
                RB_SurfaceXModelRigid(surface);
            }
            if (tess.indexCount != 0)
                coduomp_xray_stage_iterator(qfalse);
            tess.indexCount = 0;
            tess.vertexCount = 0;
        }
    }
    RB_BeginSurface(tr.defaultShader, R_DYNAMIC_TESS_STORAGE);
    RB_SelectStorage(savedStorage);
    GL_State(savedState);
    qglColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    backEnd.currentEntity = &tr.worldEntity;
    backEnd.orientation = backEnd.viewParms.world;
    qglLoadMatrixf(backEnd.viewParms.world.modelMatrix);
}

/* Source: CoDUOMP.exe 0x004bec70..0x004bf1f0.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004bec70_004bf1f1.mcode.
 * Name: same-module Mac symbol RB_RenderDrawSurfList.
 *
 * The Windows sort word is proved directly by the shifts and masks at
 * 0x004becfb..0x004bed2c: shader[29:18], storage[31:30], entity[17:8],
 * two batch-separation bits at 0 and 2, and bit 1 selecting the renderer's
 * world entity. The four-entry depth-range behavior is proved by the jump and
 * byte tables at 0x004bf1f4..0x004bf21c. */
void RB_RenderDrawSurfList(const drawSurf_t *drawSurfs,
                           int32_t drawSurfCount)
{
    const float originalFloatTime = backEnd.refdef.floatTime;
    uint32_t previousSort = UINT32_MAX;
    shader_t *previousShader = NULL;
    int32_t previousEntityNumber = -1;
    renderer_static_vertex_memory_source_t previousStorageMode =
        R_STATIC_VERTEX_MEMORY_NONE;
    uint32_t previousBatchFlag0 = 0;
    uint32_t previousBatchFlag2 = UINT32_MAX;
    uint32_t previousDepthRangeFlags = 0;
    uint32_t currentDepthRangeFlags = 0;
    uint32_t shaderFlagChanges = 0;
    int32_t drawSurfIndex;
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    /* NOT_FROM_ORIGINAL_SOURCE: compiler-gated GPU diagnostic timing. */
    qboolean gpuProfileStarted;
#endif

#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    gpuProfileStarted = coduomp_gpu_profile_begin(
        CODUOMP_GPU_PROFILE_PHASE_VIEW_SETUP, NULL);
#endif
    RB_BeginDrawingView();
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    coduomp_gpu_profile_end(gpuProfileStarted);
#endif
    backEnd.pc.surfaceCount += drawSurfCount;
    backEnd.currentEntity = &tr.worldEntity;

    for (drawSurfIndex = 0; drawSurfIndex < drawSurfCount;
         ++drawSurfIndex) {
        const drawSurf_t *drawSurf = &drawSurfs[drawSurfIndex];
        const uint32_t sort = drawSurf->sort;
        shader_t *shader;
        int32_t entityNumber;
        renderer_static_vertex_memory_source_t storageMode;
        uint32_t batchFlag0;
        uint32_t batchFlag2;
        qboolean entityChanged;
        qboolean batchChanged;

        /* Consecutive surfaces with the same sort key reuse the current state. */
        if (sort == previousSort) {
            const int32_t surfaceType = *(const int32_t *)drawSurf->surface;

            rb_surfaceTable[surfaceType](drawSurf->surface);
            continue;
        }

        shader = tr.sortedShaders[
            (sort >> R_SORT_SHADER_SHIFT) & R_SORT_SHADER_MASK];
        storageMode = (renderer_static_vertex_memory_source_t)(
            (sort >> R_SORT_STORAGE_SHIFT) & R_SORT_STORAGE_MASK);
        entityNumber = (int32_t)((sort >> R_SORT_ENTITY_SHIFT) &
                                 R_SORT_ENTITY_MASK);
        batchFlag0 = sort & R_SORT_BATCH_FLAG0;
        batchFlag2 = (sort & R_SORT_BATCH_FLAG2) != 0;
        if ((sort & R_SORT_WORLD_ENTITY) != 0)
            entityNumber = R_WORLD_ENTITY_NUMBER;

        entityChanged = entityNumber != previousEntityNumber;
        batchChanged = shader != previousShader ||
                       storageMode != previousStorageMode ||
                       batchFlag0 != previousBatchFlag0 ||
                       batchFlag2 != previousBatchFlag2;

        if (batchChanged ||
            (entityChanged &&
             (shader->flags & SHADER_FLAG_ENTITY_MERGABLE) == 0)) {
            if (previousShader != NULL) {
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
                /* NOT_FROM_ORIGINAL_SOURCE: record all sort-key fields that
                 * changed at this batch boundary. Reasons intentionally
                 * overlap when more than one field changes together. */
                uint32_t breakReasons = 0;

                if (shader != previousShader)
                    breakReasons |= CODUOMP_GPU_PROFILE_BREAK_SHADER;
                if (storageMode != previousStorageMode)
                    breakReasons |= CODUOMP_GPU_PROFILE_BREAK_STORAGE;
                if (batchFlag0 != previousBatchFlag0)
                    breakReasons |= CODUOMP_GPU_PROFILE_BREAK_DLIGHT;
                if (batchFlag2 != previousBatchFlag2)
                    breakReasons |= CODUOMP_GPU_PROFILE_BREAK_BATCH_FLAG2;
                if (entityChanged &&
                    (shader->flags & SHADER_FLAG_ENTITY_MERGABLE) == 0) {
                    breakReasons |= CODUOMP_GPU_PROFILE_BREAK_ENTITY;
                }
                coduomp_gpu_profile_note_drawsurf_break(
                    breakReasons, shader);
#endif
                RB_EndSurface();
                shaderFlagChanges = previousShader->flags ^ shader->flags;
            }

            if (entityNumber == R_WORLD_ENTITY_NUMBER) {
                backEnd.currentEntity = &tr.worldEntity;
            } else {
                backEnd.currentEntity = &backEnd.refdef.entities[entityNumber];
            }

            if (storageMode != glState.currentStorageMode) {
                if (glConfig.vertexArrayRangeMode !=
                    R_VERTEX_ARRAY_RANGE_NONE) {
                    RB_SelectStorageNV(storageMode);
                } else if (glConfig.vertexArrayObjectATIAvailable) {
                    RB_SelectStorageATI(storageMode);
                }
                glState.currentStorageMode = storageMode;
            }

            RB_BeginSurface(shader, R_DYNAMIC_TESS_STORAGE);
            previousShader = shader;
            previousStorageMode = storageMode;
            previousBatchFlag0 = batchFlag0;
            previousBatchFlag2 = batchFlag2;
        }

        if (entityChanged) {
            trRefEntity_t *entity;

            currentDepthRangeFlags = 0;
            if (entityNumber != R_WORLD_ENTITY_NUMBER) {
                entity = &backEnd.refdef.entities[entityNumber];
                backEnd.currentEntity = entity;
                /* 0x4bee0c..0x4bee4e stores the entity-relative time but
                 * retains it for the shader offset subtraction. */
                const long double entityTimeRaw =
                    (long double)originalFloatTime -
                    (long double)entity->e.shaderTime;
                backEnd.refdef.floatTime = (float)entityTimeRaw;
                tess.shaderTime = (float)(
                    entityTimeRaw -
                    (long double)shader->timeOffset);

                if ((shader->flags & SHADER_FLAG_ENTITY_MERGABLE) != 0) {
                    backEnd.orientation = backEnd.viewParms.world;
                } else if (entity->e.reType >= RT_BRUSH_MODEL &&
                           entity->e.reType <= RT_STATIC_MODEL) {
                    R_RotateForEntity(entity, &backEnd.viewParms,
                                      &backEnd.orientation);
                } else {
                    backEnd.orientation = backEnd.viewParms.world;
                }

                if (entity->dlightBits != 0U) {
                    R_TransformDlights(backEnd.refdef.entityDlightCount,
                                       backEnd.refdef.dlights,
                                       &backEnd.orientation);
                }

                currentDepthRangeFlags =
                    (uint32_t)entity->e.renderfx &
                    RF_DEPTH_RANGE_FLAGS;

                /* 0x4beec6 TEST [shader+0x54],0x18; JE else; CALL 0x4bea30
                 * (RB_EnableHWLights): the shader-lighting conditional belongs to the
                 * NON-world arm only. A prior pass hoisted it below the if/else so it
                 * also ran for the world entity; the DLL's world arm instead does an
                 * unconditional GL_Normalize(0) (0x4bef9c) -- no lightingFlags test and
                 * no HW-lights. */
                if ((shader->lightingFlags &
                     SHADER_LIGHTING_ENTITY_MASK) != 0) {
                    RB_EnableHWLights();
                    GL_Normalize(entity->normalizationTarget);
                } else {
                    GL_Normalize(0);
                }
            } else {
                entity = &tr.worldEntity;
                backEnd.refdef.floatTime = originalFloatTime;
                backEnd.currentEntity = entity;
                backEnd.orientation = backEnd.viewParms.world;
                tess.shaderTime = originalFloatTime - shader->timeOffset;
                R_TransformDlights(backEnd.refdef.num_dlights,
                                   backEnd.refdef.dlights,
                                   &backEnd.orientation);
                GL_Normalize(0);
            }

            qglLoadMatrixf(backEnd.orientation.modelMatrix);

            if (currentDepthRangeFlags != previousDepthRangeFlags) {
                double depthRangeFar;

                switch (currentDepthRangeFlags) {
                case 0:
                    depthRangeFar = 1.0;
                    break;
                case RF_DEPTHHACK:
                    qglMatrixMode(GL_PROJECTION);
                    qglLoadMatrixf(
                        backEnd.viewParms.depthHackProjectionMatrix);
                    qglMatrixMode(GL_MODELVIEW);
                    depthRangeFar = 0.20000000298023224;
                    break;
                case RF_CROSSHAIR:
                case RF_DEPTHHACK | RF_CROSSHAIR:
                    depthRangeFar = 0.5;
                    break;
                default:
                    /* Masking above makes this unreachable. */
                    depthRangeFar = 1.0;
                    break;
                }

                qglDepthRange(0.0, depthRangeFar);
                if (previousDepthRangeFlags == RF_DEPTHHACK) {
                    qglMatrixMode(GL_PROJECTION);
                    qglLoadMatrixf(backEnd.viewParms.projectionMatrix);
                    qglMatrixMode(GL_MODELVIEW);
                }
                previousDepthRangeFlags = currentDepthRangeFlags;
            }

            previousEntityNumber = entityNumber;
        } else {
            trRefEntity_t *entity = backEnd.currentEntity;

            if ((shader->lightingFlags &
                 SHADER_LIGHTING_ENTITY_MASK) != 0) {
                if (RB_EnableHWLights())
                    qglLoadMatrixf(backEnd.orientation.modelMatrix);
                GL_Normalize(entity->normalizationTarget);
            } else {
                GL_Normalize(0);
            }

            if (entityNumber != R_WORLD_ENTITY_NUMBER &&
                (shaderFlagChanges & SHADER_FLAG_ENTITY_MERGABLE) != 0) {
                if ((shader->flags &
                     SHADER_FLAG_ENTITY_MERGABLE) != 0) {
                    backEnd.orientation = backEnd.viewParms.world;
                } else if (entity->e.reType >= RT_BRUSH_MODEL &&
                           entity->e.reType <= RT_STATIC_MODEL) {
                    R_RotateForEntity(entity, &backEnd.viewParms,
                                      &backEnd.orientation);
                } else {
                    backEnd.orientation = backEnd.viewParms.world;
                }
                qglLoadMatrixf(backEnd.orientation.modelMatrix);
            }
        }

        {
            const int32_t surfaceType = *(const int32_t *)drawSurf->surface;

            rb_surfaceTable[surfaceType](drawSurf->surface);
        }
        previousSort = sort;
    }

    if (previousShader != NULL)
        RB_EndSurface();

    if (tr.defaultStorageMode != glState.currentStorageMode) {
        if (glConfig.vertexArrayRangeMode != R_VERTEX_ARRAY_RANGE_NONE) {
            RB_SelectStorageNV(tr.defaultStorageMode);
        } else if (glConfig.vertexArrayObjectATIAvailable) {
            RB_SelectStorageATI(tr.defaultStorageMode);
        }
        glState.currentStorageMode = tr.defaultStorageMode;
    }

    backEnd.refdef.floatTime = originalFloatTime;
    backEnd.currentEntity = &tr.worldEntity;
    backEnd.orientation = backEnd.viewParms.world;
    R_TransformDlights(backEnd.refdef.num_dlights,
                       backEnd.refdef.dlights,
                       &backEnd.orientation);
    qglLoadMatrixf(backEnd.viewParms.world.modelMatrix);
    if (currentDepthRangeFlags != 0)
        qglDepthRange(0.0, 1.0);

#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    gpuProfileStarted = coduomp_gpu_profile_begin(
        CODUOMP_GPU_PROFILE_PHASE_SHADOWS, NULL);
#endif
    RB_ShadowFinish();
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    coduomp_gpu_profile_end(gpuProfileStarted);
    gpuProfileStarted = coduomp_gpu_profile_begin(
        CODUOMP_GPU_PROFILE_PHASE_FLARES, NULL);
#endif
    RB_RenderFlares();
#if defined(CODUOMP_RENDERER_GPU_PROFILE)
    coduomp_gpu_profile_end(gpuProfileStarted);
#endif
    /* NOT_FROM_ORIGINAL_SOURCE: color only after the scene depth is complete. */
    coduomp_draw_spectator_xray(drawSurfs, drawSurfCount);

}
