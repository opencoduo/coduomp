// Source: uo_cgame_mp_x86.dll syscall adapters installed by
// CG_UIDisplayContextInit (0x3002da90).
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3003def0_3003df01.mcode,
// FUN_3003df40_3003df4a.mcode, FUN_3003e090_3003e0a1.mcode,
// FUN_3003e2a0_3003e2bb.mcode, FUN_3003f100_3003f11e.mcode,
// FUN_3003f120_3003f139.mcode, and FUN_3003f140_3003f15e.mcode.

#include "../client_recovered.h"

const char *trap_SE_TranslateReference(const char *reference)
{
    return (const char *)cgame_syscall(CG_SE_TRANSLATE_REFERENCE,
                                       (intptr_t)reference);
}

void trap_R_ClearScene(void)
{
    (void)cgame_syscall(CG_R_CLEAR_SCENE);
}

void trap_R_RenderScene(const refdef_t *refdef)
{
    (void)cgame_syscall(CG_R_RENDER_SCENE, (intptr_t)refdef);
}

void trap_R_ModelBounds(int32_t model, vec3_t mins, vec3_t maxs)
{
    (void)cgame_syscall(CG_R_MODEL_BOUNDS, model,
                        (intptr_t)mins, (intptr_t)maxs);
}

void trap_Key_GetBindingBuf(int32_t keynum, char *buffer,
                            int32_t bufferSize)
{
    (void)cgame_syscall(CG_KEY_GET_BINDING_BUF, keynum,
                        (intptr_t)buffer, bufferSize);
}

void trap_Key_SetBinding(int32_t keynum, const char *binding)
{
    (void)cgame_syscall(CG_KEY_SET_BINDING, keynum, (intptr_t)binding);
}

void trap_Key_KeynumToStringBuf(int32_t keynum, char *buffer,
                                int32_t bufferSize)
{
    (void)cgame_syscall(CG_KEY_KEYNUM_TO_STRING_BUF, keynum,
                        (intptr_t)buffer, bufferSize);
}

/* Exact Mac cgame symbols at 0x1004d720, 0x1004d6c0, 0x1004d660, and
 * 0x1004d5e0.  The Windows compiler inlines the same veneers into the
 * ui_shared parser callers. */
int32_t trap_PC_LoadSource(const char *filename)
{
    return (int32_t)cgame_syscall(CG_PC_LOAD_SOURCE, (intptr_t)filename);
}

void trap_PC_FreeSource(int32_t sourceHandle)
{
    (void)cgame_syscall(CG_PC_FREE_SOURCE, sourceHandle);
}

qboolean trap_PC_ReadToken(int32_t sourceHandle, pc_token_t *token)
{
    return (qboolean)cgame_syscall(CG_PC_READ_TOKEN, sourceHandle,
                                   (intptr_t)token);
}

void trap_PC_SourceFileAndLine(int32_t sourceHandle, char *filename,
                               int32_t *line)
{
    (void)cgame_syscall(CG_PC_SOURCE_FILE_AND_LINE, sourceHandle,
                        (intptr_t)filename, (intptr_t)line);
}

/*
 * Retail keeps a body for each of these syscall wrappers (0x3003d480..0x3003f390).
 * Link-time code generation inlines every call, and the callers here issue the
 * same syscalls directly; the wrappers are restored under their original names.
 */

// Source: uo_cgame_mp_x86.dll 0x3003d480..0x3003d488; retail retains this wrapper without a caller.
int32_t PASSFLOAT(float value)
{
    int32_t bits;

    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// Source: uo_cgame_mp_x86.dll 0x3003d490..0x3003d49c; retail inlines its calls.
void trap_Print(const char *message)
{
    cgame_syscall(CG_PRINT, (intptr_t)message);
}

// Source: uo_cgame_mp_x86.dll 0x3003d4a0..0x3003d4ac; retail inlines its calls.
void trap_Error(const char *message)
{
    cgame_syscall(CG_ERROR, (intptr_t)message);
}

// Source: uo_cgame_mp_x86.dll 0x3003d520..0x3003d52b; retail inlines its calls.
int32_t trap_Milliseconds(void)
{
    return (int32_t)cgame_syscall(CG_MILLISECONDS);
}

// Source: uo_cgame_mp_x86.dll 0x3003d560..0x3003d56c; retail inlines its calls.
void trap_Cvar_Update(vmCvar_t *vmCvar)
{
    cgame_syscall(CG_CVAR_UPDATE, (intptr_t)vmCvar);
}

// Source: uo_cgame_mp_x86.dll 0x3003d5f0..0x3003d5fe; retail inlines its calls.
int32_t trap_FS_FOpenFile(const char *qpath, int32_t *handle, int32_t mode)
{
    return (int32_t)cgame_syscall(CG_FS_FOPEN_FILE, (intptr_t)qpath, (intptr_t)handle, mode);
}

// Source: uo_cgame_mp_x86.dll 0x3003d600..0x3003d60e; retail inlines its calls.
int32_t trap_FS_Read(void *buffer, int32_t length, int32_t handle)
{
    return (int32_t)cgame_syscall(CG_FS_READ, (intptr_t)buffer, length, handle);
}

// Source: uo_cgame_mp_x86.dll 0x3003d610..0x3003d61e; retail inlines its calls.
int32_t trap_FS_Write(const void *buffer, int32_t length, int32_t handle)
{
    return (int32_t)cgame_syscall(CG_FS_WRITE, (intptr_t)buffer, length, handle);
}

// Source: uo_cgame_mp_x86.dll 0x3003d620..0x3003d62c; retail inlines its calls.
void trap_FS_FCloseFile(int32_t handle)
{
    cgame_syscall(CG_FS_FCLOSE_FILE, handle);
}

// Source: uo_cgame_mp_x86.dll 0x3003d630..0x3003d643; retail inlines its calls.
int32_t trap_FS_GetFileList(const char *path, const char *extension, char *listBuffer, int32_t bufferSize)
{
    return (int32_t)cgame_syscall(CG_FS_GETFILELIST, (intptr_t)path, (intptr_t)extension, (intptr_t)listBuffer,
                                  bufferSize);
}

// Source: uo_cgame_mp_x86.dll 0x3003d690..0x3003d69c; retail inlines its calls.
void trap_SendConsoleCommand(const char *text)
{
    cgame_syscall(CG_SEND_CONSOLE_COMMAND, (intptr_t)text);
}

// Source: uo_cgame_mp_x86.dll 0x3003d6c0..0x3003d6c9; retail inlines its calls.
void trap_UpdateScreen(void)
{
    cgame_syscall(CG_UPDATE_SCREEN);
}

// Source: uo_cgame_mp_x86.dll 0x3003d810..0x3003d832; retail inlines its calls.
void trap_CM_BoxTrace(trace_t *results, const vec3_t start, const vec3_t end, const vec3_t mins,
                      const vec3_t maxs, int32_t model, int32_t brushmask)
{
    cgame_syscall(CG_CM_BOX_TRACE, (intptr_t)results, (intptr_t)start, (intptr_t)end, (intptr_t)mins,
                  (intptr_t)maxs, model, brushmask);
}

// Source: uo_cgame_mp_x86.dll 0x3003d870..0x3003d892; retail inlines its calls.
void trap_CM_CapsuleTrace(trace_t *results, const vec3_t start, const vec3_t end, const vec3_t mins,
                          const vec3_t maxs, int32_t model, int32_t brushmask)
{
    cgame_syscall(CG_CM_CAPSULE_TRACE, (intptr_t)results, (intptr_t)start, (intptr_t)end, (intptr_t)mins,
                  (intptr_t)maxs, model, brushmask);
}

// Source: uo_cgame_mp_x86.dll 0x3003e2f0..0x3003e2fc; retail inlines its calls.
void trap_GetGlconfig(glconfig_t *glconfig)
{
    cgame_syscall(CG_GET_GLCONFIG, (intptr_t)glconfig);
}

// Source: uo_cgame_mp_x86.dll 0x3003e3e0..0x3003e3eb; retail retains this wrapper without a caller.
int32_t trap_Key_GetCatcher(void)
{
    return (int32_t)cgame_syscall(CG_KEY_GET_CATCHER);
}

// Source: uo_cgame_mp_x86.dll 0x3003e3f0..0x3003e3fc; retail retains this wrapper without a caller.
void trap_Key_SetCatcher(int32_t catcher)
{
    cgame_syscall(CG_KEY_SET_CATCHER, catcher);
}

// Source: uo_cgame_mp_x86.dll 0x3003e530..0x3003e53f; retail inlines its calls.
int32_t trap_SurfaceTypeFromName(const char *name)
{
    return (int32_t)cgame_syscall(CG_SURFACE_TYPE_FROM_NAME, (intptr_t)name);
}

// Source: uo_cgame_mp_x86.dll 0x3003e540..0x3003e54f; retail inlines its calls.
const char *trap_SurfaceTypeToName(int32_t surfaceType)
{
    return (const char *)(uintptr_t)cgame_syscall(CG_SURFACE_TYPE_TO_NAME, surfaceType);
}

// Source: uo_cgame_mp_x86.dll 0x3003e550..0x3003e55c; retail retains this wrapper without a caller.
int32_t trap_RealTime(qtime_t *qtime)
{
    return (int32_t)cgame_syscall(CG_REAL_TIME, (intptr_t)qtime);
}

// Source: uo_cgame_mp_x86.dll 0x3003e570..0x3003e58d; retail inlines its calls.
int32_t trap_CIN_PlayCinematic(const char *name, int32_t x, int32_t y, int32_t width, int32_t height,
                               int32_t bits)
{
    return (int32_t)cgame_syscall(CG_CIN_PLAY_CINEMATIC, (intptr_t)name, x, y, width, height, bits);
}

// Source: uo_cgame_mp_x86.dll 0x3003e590..0x3003e59c; retail inlines its calls.
int32_t trap_CIN_StopCinematic(int32_t handle)
{
    return (int32_t)cgame_syscall(CG_CIN_STOP_CINEMATIC, handle);
}

// Source: uo_cgame_mp_x86.dll 0x3003e5a0..0x3003e5ac; retail inlines its calls.
int32_t trap_CIN_RunCinematic(int32_t handle)
{
    return (int32_t)cgame_syscall(CG_CIN_RUN_CINEMATIC, handle);
}

// Source: uo_cgame_mp_x86.dll 0x3003e5b0..0x3003e5bc; retail inlines its calls.
void trap_CIN_DrawCinematic(int32_t handle)
{
    cgame_syscall(CG_CIN_DRAW_CINEMATIC, handle);
}

// Source: uo_cgame_mp_x86.dll 0x3003e5c0..0x3003e5d8; retail inlines its calls.
void trap_CIN_SetExtents(int32_t handle, int32_t x, int32_t y, int32_t width, int32_t height)
{
    cgame_syscall(CG_CIN_SET_EXTENTS, handle, x, y, width, height);
}

// Source: uo_cgame_mp_x86.dll 0x3003e5e0..0x3003e5ed; retail retains this wrapper without a caller.
qboolean trap_GetEntityToken(char *buffer, int32_t bufferSize)
{
    return (qboolean)cgame_syscall(CG_R_GET_ENTITY_TOKEN, (intptr_t)buffer, bufferSize);
}

// Source: uo_cgame_mp_x86.dll 0x3003e720..0x3003e744; retail inlines its calls.
void trap_XAnimClearGoalWeight(XAnimTree *tree, uint32_t anim, float blendTime)
{
    cgame_syscall(CG_XANIM_CLEAR_GOAL_WEIGHT, (intptr_t)tree, (uint16_t)anim, CG_FloatBits(blendTime));
}

// Source: uo_cgame_mp_x86.dll 0x3003e750..0x3003e774; retail inlines its calls.
void trap_XAnimClearTreeGoalWeights(XAnimTree *tree, uint32_t animIndex, float blendTime)
{
    cgame_syscall(CG_XANIM_CLEAR_TREE_GOAL_WEIGHTS, (intptr_t)tree, (uint16_t)animIndex, CG_FloatBits(blendTime));
}

// Source: uo_cgame_mp_x86.dll 0x3003e7b0..0x3003e7fb; retail retains this wrapper without a caller.
int32_t trap_XAnimSetCompleteGoalWeightKnob(XAnimTree *tree, uint32_t anim, float weight, float blendTime,
                                            float rate, uint16_t notifyName, qboolean restart)
{
    return (int32_t)cgame_syscall(CG_XANIM_SET_COMPLETE_GOAL_WEIGHT_KNOB, (intptr_t)tree, (uint16_t)anim,
                                  CG_FloatBits(weight), CG_FloatBits(blendTime), CG_FloatBits(rate), notifyName,
                                  restart);
}

// Source: uo_cgame_mp_x86.dll 0x3003e930..0x3003e954; retail inlines its calls.
void trap_XAnimSetAnimRate(XAnimTree *tree, uint32_t anim, float rate)
{
    cgame_syscall(CG_XANIM_SET_ANIM_RATE, (intptr_t)tree, (uint16_t)anim, CG_FloatBits(rate));
}

// Source: uo_cgame_mp_x86.dll 0x3003e9a0..0x3003e9c4; retail inlines its calls.
void trap_XAnimSetTime(XAnimTree *tree, uint32_t anim, float time)
{
    cgame_syscall(CG_XANIM_SET_TIME, (intptr_t)tree, (uint16_t)anim, CG_FloatBits(time));
}

// Source: uo_cgame_mp_x86.dll 0x3003ea50..0x3003ea60; retail inlines its calls.
void trap_DObjCalcAnim(struct DObj_s *obj, uint32_t *partBits)
{
    cgame_syscall(CG_DOBJ_CALC_ANIM, (intptr_t)obj, (intptr_t)partBits);
}

// Source: uo_cgame_mp_x86.dll 0x3003ea70..0x3003ea7f; retail inlines its calls.
void trap_DObjDisplayAnim(struct DObj_s *obj)
{
    cgame_syscall(CG_DOBJ_DISPLAY_ANIM, (intptr_t)obj);
}

// Source: uo_cgame_mp_x86.dll 0x3003ea80..0x3003ea9c; retail retains this wrapper without a caller.
void trap_XAnimCalcDelta(XAnimTree *tree, uint32_t anim, float *rot, float *trans, qboolean useGoalWeight)
{
    cgame_syscall(CG_XANIM_CALC_DELTA, (intptr_t)tree, (uint16_t)anim, (intptr_t)rot, (intptr_t)trans, useGoalWeight);
}

// Source: uo_cgame_mp_x86.dll 0x3003eaa0..0x3003eabb; retail inlines its calls.
void trap_XAnimCalcAbsDelta(XAnimTree *tree, uint32_t anim, float *rot, float *trans)
{
    cgame_syscall(CG_XANIM_CALC_ABS_DELTA, (intptr_t)tree, (uint16_t)anim, (intptr_t)rot, (intptr_t)trans);
}

// Source: uo_cgame_mp_x86.dll 0x3003eac0..0x3003eafc; retail inlines its calls.
void trap_XAnimGetRelDelta(uint32_t anim, float *rot, float *trans, float time1, float time2)
{
    cgame_syscall(CG_XANIM_GET_REL_DELTA, (int32_t)(anim >> SCR_ANIM_TREE_INDEX_SHIFT), (uint16_t)anim,
                  (intptr_t)rot, (intptr_t)trans, CG_FloatBits(time1), CG_FloatBits(time2));
}

// Source: uo_cgame_mp_x86.dll 0x3003eb00..0x3003eb2d; retail retains this wrapper without a caller.
void trap_XAnimGetAbsDelta(uint32_t anim, float *rot, float *trans, float time)
{
    cgame_syscall(CG_XANIM_GET_ABS_DELTA, (int32_t)(anim >> SCR_ANIM_TREE_INDEX_SHIFT), (uint16_t)anim,
                  (intptr_t)rot, (intptr_t)trans, CG_FloatBits(time));
}

// Source: uo_cgame_mp_x86.dll 0x3003eb50..0x3003eb5f; retail inlines its calls.
DObjAnimMat *trap_DObjGetRotTransArray(struct DObj_s *obj)
{
    return (DObjAnimMat *)(uintptr_t)cgame_syscall(CG_DOBJ_GET_ROT_TRANS_ARRAY, (intptr_t)obj);
}

// Source: uo_cgame_mp_x86.dll 0x3003eb60..0x3003eb71; retail inlines its calls.
qboolean trap_DObjSetRotTransIndex(struct DObj_s *obj, const uint32_t *partBits, int32_t boneIndex)
{
    return (qboolean)cgame_syscall(CG_DOBJ_SET_ROT_TRANS_INDEX, (intptr_t)obj, (intptr_t)partBits, boneIndex);
}

// Source: uo_cgame_mp_x86.dll 0x3003eb80..0x3003eb91; retail inlines its calls.
qboolean trap_DObjSetControlRotTransIndex(struct DObj_s *obj, const uint32_t *partBits, int32_t boneIndex)
{
    return (qboolean)cgame_syscall(CG_DOBJ_SET_CONTROL_ROT_TRANS_INDEX, (intptr_t)obj, (intptr_t)partBits,
                                   boneIndex);
}

// Source: uo_cgame_mp_x86.dll 0x3003ebd0..0x3003ebe9; retail retains this wrapper without a caller.
void UnresolvedFunction_3003ebd0(const DObjModel *models, uint16_t numModels, XAnimTree *tree, int32_t handle)
{
    cgame_syscall(CG_DOBJ_CREATE, (intptr_t)models, numModels, (intptr_t)tree, handle);
}

// Source: uo_cgame_mp_x86.dll 0x3003ec30..0x3003ec3f; retail retains this wrapper without a caller.
XAnim *trap_XAnimGetAnims(XAnimTree *tree)
{
    return (XAnim *)(uintptr_t)cgame_syscall(CG_XANIM_GET_ANIMS, (intptr_t)tree);
}

// Source: uo_cgame_mp_x86.dll 0x3003ec50..0x3003ec60; retail inlines its calls.
int32_t trap_DObjCreateSkelForBone(struct DObj_s *obj, int32_t boneIndex)
{
    return (int32_t)cgame_syscall(CG_DOBJ_CREATE_SKEL_FOR_BONE, (intptr_t)obj, boneIndex);
}

// Source: uo_cgame_mp_x86.dll 0x3003ec70..0x3003ec80; retail inlines its calls.
int32_t trap_DObjCreateSkelForBones(struct DObj_s *obj, uint32_t *partBits)
{
    return (int32_t)cgame_syscall(CG_DOBJ_CREATE_SKEL_FOR_BONES, (intptr_t)obj, (intptr_t)partBits);
}

// Source: uo_cgame_mp_x86.dll 0x3003ec90..0x3003eca1; retail inlines its calls.
void trap_DObjGetHierarchyBits(struct DObj_s *obj, int32_t boneIndex, uint32_t *partBits)
{
    cgame_syscall(CG_DOBJ_GET_HIERARCHY_BITS, (intptr_t)obj, boneIndex, (intptr_t)partBits);
}

// Source: uo_cgame_mp_x86.dll 0x3003ecb0..0x3003ecc0; retail inlines its calls.
void trap_DObjCalcSkel(struct DObj_s *obj, uint32_t *partBits)
{
    cgame_syscall(CG_DOBJ_CALC_SKEL, (intptr_t)obj, (intptr_t)partBits);
}

// Source: uo_cgame_mp_x86.dll 0x3003ecd0..0x3003ecdf; retail retains this wrapper without a caller.
qboolean trap_XModelExists(const char *name)
{
    return (qboolean)cgame_syscall(CG_XMODEL_EXISTS, (intptr_t)name);
}

// Source: uo_cgame_mp_x86.dll 0x3003ed00..0x3003ed0f; retail inlines its calls.
int32_t trap_DObjNumBones(struct DObj_s *obj)
{
    return (int32_t)cgame_syscall(CG_DOBJ_NUM_BONES, (intptr_t)obj);
}

// Source: uo_cgame_mp_x86.dll 0x3003ed10..0x3003ed20; retail inlines its calls.
int32_t trap_DObjGetBoneIndex(struct DObj_s *obj, const char *name)
{
    return (int32_t)cgame_syscall(CG_DOBJ_GET_BONE_INDEX, (intptr_t)obj, (intptr_t)name);
}

// Source: uo_cgame_mp_x86.dll 0x3003ed70..0x3003ed7f; retail inlines its calls.
XAnimTree *trap_DObjGetTree(struct DObj_s *obj)
{
    return (XAnimTree *)(uintptr_t)cgame_syscall(CG_DOBJ_GET_TREE, (intptr_t)obj);
}

// Source: uo_cgame_mp_x86.dll 0x3003ed80..0x3003ed9c; retail inlines its calls.
qboolean trap_XAnimIsPrimitive(uint32_t anim)
{
    return (qboolean)cgame_syscall(CG_XANIM_IS_PRIMITIVE, (int32_t)(anim >> SCR_ANIM_TREE_INDEX_SHIFT),
                                   (uint16_t)anim);
}

// Source: uo_cgame_mp_x86.dll 0x3003eda0..0x3003edb3; retail inlines its calls.
int32_t trap_XAnimGetLength(XAnim *anims, uint16_t animIndex)
{
    return (int32_t)cgame_syscall(CG_XANIM_GET_LENGTH, (intptr_t)anims, animIndex);
}

// Source: uo_cgame_mp_x86.dll 0x3003edc0..0x3003edd5; retail inlines its calls.
qboolean trap_XAnimHasFinished(XAnimTree *tree, uint32_t anim)
{
    return (qboolean)cgame_syscall(CG_XANIM_HAS_FINISHED, (intptr_t)tree, (uint16_t)anim);
}

// Source: uo_cgame_mp_x86.dll 0x3003ee30..0x3003ee3f; retail inlines its calls.
int32_t trap_XAnimGetAnimTreeSize(XAnim *anims)
{
    return (int32_t)cgame_syscall(CG_XANIM_GET_ANIM_TREE_SIZE, (intptr_t)anims);
}

// Source: uo_cgame_mp_x86.dll 0x3003ee40..0x3003ee50; retail inlines its calls.
void trap_XAnimCloneAnimTree(const XAnimTree *from, XAnimTree *to)
{
    cgame_syscall(CG_XANIM_CLONE_ANIM_TREE, (intptr_t)from, (intptr_t)to);
}

// Source: uo_cgame_mp_x86.dll 0x3003ee60..0x3003ee6f; retail retains this wrapper without a caller.
void trap_DObjDumpInfo(struct DObj_s *obj)
{
    cgame_syscall(CG_DOBJ_DUMP_INFO, (intptr_t)obj);
}

// Source: uo_cgame_mp_x86.dll 0x3003eeb0..0x3003eebf; retail inlines its calls.
void *trap_Z_MallocInternal(int32_t size)
{
    return (void *)(uintptr_t)cgame_syscall(CG_Z_MALLOC_INTERNAL, size);
}

// Source: uo_cgame_mp_x86.dll 0x3003eec0..0x3003eecf; retail inlines its calls.
void trap_Z_FreeInternal(void *pointer)
{
    cgame_syscall(CG_Z_FREE_INTERNAL, (intptr_t)pointer);
}

// Source: uo_cgame_mp_x86.dll 0x3003eed0..0x3003eeeb; retail inlines its calls.
void trap_AddDebugLine(const vec3_t start, const vec3_t end, const vec4_t color, qboolean depthTest,
                       int32_t duration)
{
    cgame_syscall(CG_ADD_DEBUG_LINE, (intptr_t)start, (intptr_t)end, (intptr_t)color, depthTest, duration);
}

// Source: uo_cgame_mp_x86.dll 0x3003eef0..0x3003ef00; retail inlines its calls.
void *trap_GetWeaponInfoMemory(int32_t size, int32_t *alreadyAllocated)
{
    return (void *)(uintptr_t)cgame_syscall(CG_GET_WEAPON_INFO_MEMORY, size, (intptr_t)alreadyAllocated);
}

// Source: uo_cgame_mp_x86.dll 0x3003ef10..0x3003ef1f; retail inlines its calls.
void trap_FreeWeaponInfoMemory(int32_t source)
{
    cgame_syscall(CG_FREE_WEAPON_INFO_MEMORY, source);
}

// Source: uo_cgame_mp_x86.dll 0x3003ef20..0x3003ef2f; retail inlines its calls.
void *trap_Hunk_AllocInternal(int32_t size)
{
    return (void *)(uintptr_t)cgame_syscall(CG_HUNK_ALLOC_ALIGN, size);
}

// Source: uo_cgame_mp_x86.dll 0x3003ef30..0x3003ef3f; retail inlines its calls.
void *trap_Hunk_AllocLowInternal(int32_t size)
{
    return (void *)(uintptr_t)cgame_syscall(CG_HUNK_ALLOC_LOW_ALIGN, size);
}

// Source: uo_cgame_mp_x86.dll 0x3003ef40..0x3003ef50; retail retains this wrapper without a caller.
void *trap_Hunk_AllocAlignInternal(int32_t size, int32_t alignment)
{
    return (void *)(uintptr_t)cgame_syscall(CG_HUNK_ALLOC_ALIGN_EXPLICIT, size, alignment);
}

// Source: uo_cgame_mp_x86.dll 0x3003ef60..0x3003ef70; retail inlines its calls.
void *trap_Hunk_AllocLowAlignInternal(int32_t size, int32_t alignment)
{
    return (void *)(uintptr_t)cgame_syscall(CG_HUNK_ALLOC_LOW_ALIGN_EXPLICIT, size, alignment);
}
