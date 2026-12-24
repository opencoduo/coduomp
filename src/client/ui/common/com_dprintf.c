#include "../module/ui_functions.h"

#include <stdarg.h>
#include <stdio.h>
#include "compat/crt/format_compat.h"

enum {
    COM_DEVELOPER_MESSAGE_SIZE = 4096
};

// Source: uo_ui_mp_x86.dll 0x400076e0..0x40007756
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_400076e0_40007756.mcode
// Exact same-module PPC symbol: Com_DPrintf.
void Com_DPrintf(const char *format, ...)
{
    char message[COM_DEVELOPER_MESSAGE_SIZE];
    va_list arguments;

    /* _ftol2 low dword of the cvar value (0x40007707..0x40007713). */
    if (coduo_fp_to_i32_extended(trap_Cvar_VariableValue("com_developer")) == 0) {
        return;
    }

    va_start(arguments, format);
    /* NOT_FROM_ORIGINAL_SOURCE: bound the formatted text to its fixed
     * destination. UI 0x4000772c calls the module CRT vsprintf (0x4001df31);
     * the shared adapter reproduces its conversions. */
    (void)coduo_crt_vsnprintf(message, sizeof(message) - 1, format, arguments);
    va_end(arguments);
    message[sizeof(message) - 1] = '\0';
    Com_Printf("%s", message);
}
