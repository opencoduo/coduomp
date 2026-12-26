// Source: uo_cgame_mp_x86.dll 0x30059e20..0x30059f7c;
//         uo_ui_mp_x86.dll    0x4001b990..0x4001baec.
// The transformation is identical; parser token reads use the owning module's
// canonical trap_PC_ReadToken boundary.
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30059e20_30059f7c.mcode

#include "ui_parse.h"
#include "ui_memory.h"
#include "ui_runtime.h"
#include "qcommon/sound_types.h"

#include <string.h>

void Com_Printf(const char *format, ...);

#if defined(__APPLE__) || defined(__linux__) || defined(_WIN32)
/* NOT_FROM_ORIGINAL_SOURCE: retail menu data hard-codes the Windows Miles
 * provider list. Replace it with the complete backends this client can use. */
static void coduomp_audio_ui_append_backend(multiDef_t *multi, const char *name, const char *value)
{
    if (multi->count >= MAX_MULTI_CVARS)
        return;
    multi->cvarList[multi->count] = String_Alloc(name);
    multi->cvarStr[multi->count] = String_Alloc(value);
    ++multi->count;
}

/* NOT_FROM_ORIGINAL_SOURCE: the engine probes Miles before UI initialization;
 * include it only when that executable can load the installed DLL. */
static void coduomp_audio_ui_replace_backends(
    itemDef_t *item, multiDef_t *multi)
{
    if (item->cvar == NULL ||
        strcmp(item->cvar, "ui_mss_3d_provider") != 0)
        return;
    multi->count = 0;
    coduomp_audio_ui_append_backend(multi, AUDIO_BACKEND_MINIAUDIO_NAME, AUDIO_BACKEND_MINIAUDIO_NAME);
#if defined(_WIN32) && UINTPTR_MAX == UINT32_MAX
    if (DC->getCVarValue(AUDIO_BACKEND_MILES_AVAILABLE_CVAR) != 0.0f)
        coduomp_audio_ui_append_backend(multi, AUDIO_BACKEND_MILES_NAME, AUDIO_BACKEND_MILES_PROVIDER_NAME);
#elif defined(__APPLE__) || defined(__linux__)
    coduomp_audio_ui_append_backend(multi, AUDIO_BACKEND_OPENAL_NAME, AUDIO_BACKEND_OPENAL_NAME);
#endif
}
#endif

qboolean ItemParse_cvarStrList(itemDef_t *item, int handle)
{
    pc_token_t token;
    multiDef_t *multiPtr;
    int pass;

    Item_ValidateTypeData(item, handle);
    if (!item->typeData)
        return qfalse;
    multiPtr = Item_GetMultiDef(item);
    if (!multiPtr)
        return qfalse;

    multiPtr->count = 0;
    multiPtr->strDef = qtrue;
    if (!trap_PC_ReadToken(handle, &token))
        return qfalse;
    if (*token.string != '{')
        return qfalse;

    pass = 0;
    while (1) {
        if (!trap_PC_ReadToken(handle, &token)) {
            PC_SourceError(handle, "end of file inside menu item\n");
            return qfalse;
        }
        /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
        if (*token.string == '}') {
#if defined(__APPLE__) || defined(__linux__) || defined(_WIN32)
            coduomp_audio_ui_replace_backends(item, multiPtr);
#endif
            return qtrue;
        }
        if (*token.string == ',' || *token.string == ';')
            continue;

        if (pass == 0) {
            multiPtr->cvarList[multiPtr->count] = String_Alloc(token.string);
            pass = 1;
        } else {
            multiPtr->cvarStr[multiPtr->count] = String_Alloc(token.string);
            pass = 0;
            multiPtr->count++;
            /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (multiPtr->count >= MAX_MULTI_CVARS)
                return qfalse;
        }
    }
}
