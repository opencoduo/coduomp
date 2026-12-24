#include "../module/ui_functions.h"
#include "compat/crt/format_compat.h"

#include <stdarg.h>
#include <stdio.h>

// Source: uo_ui_mp_x86.dll 0x40007760..0x400077b7
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_40007760_400077b7.mcode
// Exact same-module PPC symbol: Com_Error.
void Com_Error(errorParm_t level, const char *format, ...)
{
    char message[MAX_STRING_CHARS];
    va_list arguments;

    (void)level;
    va_start(arguments, format);
    /* NOT_FROM_ORIGINAL_SOURCE: bound the formatted text to its fixed
     * destination. UI 0x40007787 calls the module CRT vsprintf (0x4001df31);
     * the shared adapter reproduces its conversions. */
    (void)coduo_crt_vsnprintf(message, sizeof(message) - 1, format, arguments);
    va_end(arguments);
    message[sizeof(message) - 1] = '\0';
    trap_Error(va("%s", message));
}

// Source: uo_ui_mp_x86.dll 0x400077c0..0x40007817
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_400077c0_40007817.mcode
// Exact same-module PPC symbol: Com_Printf.
void Com_Printf(const char *format, ...)
{
    char message[MAX_STRING_CHARS];
    va_list arguments;

    va_start(arguments, format);
    /* NOT_FROM_ORIGINAL_SOURCE: bound formatted errors to the fixed message
     * buffer. The vsprintf at 0x400077e7 reaches the module CRT _output
     * (0x4001fb6b); the shared adapter reproduces its conversions. */
    (void)coduo_crt_vsnprintf(message, sizeof(message) - 1, format, arguments);
    va_end(arguments);
    message[sizeof(message) - 1] = '\0';
    trap_Print(va("%s", message));
}

// Source: uo_ui_mp_x86.dll 0x40007820..0x4000784c. Quake 3's
// UI_ClampCvar, retained without a caller; its body is the same as
// Com_Clamp.
float UI_ClampCvar(float min, float max, float value)
{
    if (value < min) {
        return min;
    }
    if (value > max) {
        return max;
    }
    return value;
}
