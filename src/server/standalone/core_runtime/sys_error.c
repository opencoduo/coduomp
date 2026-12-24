#if !defined(_WIN32)
#include <fcntl.h>
#endif
#include <stdarg.h>
#include <stdio.h>

#include "core_runtime_private.h"
#include "compat/crt/format_compat.h"

void Sys_Error(const char *format, ...)
{
#if !defined(_WIN32)
    int flags;
#endif
    char message[MAX_STRING_CHARS];
    va_list argptr;

#if !defined(_WIN32)
    flags = fcntl(SYS_STDIN_FILE_DESCRIPTOR, SYS_F_GETFL_COMMAND,
                  SYS_F_GETFL_UNUSED_ARGUMENT);
    fcntl(SYS_STDIN_FILE_DESCRIPTOR, SYS_F_SETFL_COMMAND,
          flags & ~SYS_LINUX_O_NONBLOCK);
#endif

    if (sys_ttyConsoleActive != 0) {
        Sys_TTYHideInputLine();
    }

    CL_Shutdown();

    va_start(argptr, format);
    /* NOT_FROM_ORIGINAL_SOURCE: bound the formatted text to its fixed
     * destination. CoDUOMP.exe Sys_Error calls the CRT vsprintf at
     * 0x0046b42c; the shared adapter reproduces its conversions. */
    (void)coduo_crt_vsnprintf(message, sizeof(message) - 1, format, argptr);
    va_end(argptr);
    message[sizeof(message) - 1] = '\0';

    fprintf(stderr, "Sys_Error: %s\n", message);
    Sys_Exit(SYS_ERROR_EXIT_STATUS);
}
