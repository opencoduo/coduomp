#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "core_runtime_private.h"
#include "compat/crt/format_compat.h"

int32_t Com_VPrintf(const char *format, va_list args)
{
    char text[CODUO_COM_PRINT_FORMAT_BUFFER_SIZE];
    size_t textLength;
    size_t redirectLength;
    size_t redirectTextLength;
    size_t redirectCapacityLimit;
    time_t rawTime;
    struct tm *localTime;

    /* The retail Com_VPrintf (CoDUOMP.exe 0x00439ab2) formats with the CRT
     * _vsnprintf; the shared adapter reproduces its count bound and
     * conversions, and the final byte stays a terminator. */
    (void)coduo_crt_vsnprintf(text, sizeof(text), format, args);
    text[sizeof(text) - 1] = '\0';
    PB_Print(text, CODUO_COM_PB_PRINT_LIMIT);

    if (rd_buffer != NULL) {
        redirectTextLength = strlen(text);
        redirectLength = strlen(rd_buffer);
        redirectCapacityLimit =
            (size_t)(rd_buffersize -
                     CODUO_COM_REDIRECT_NUL_BYTE);
        if (redirectCapacityLimit < redirectLength + redirectTextLength) {
            rd_flush(rd_buffer);
            rd_buffer[0] = '\0';
        }
        Q_strcat(rd_buffer, rd_buffersize, text);
        return (int32_t)strlen(text);
    }

    if (dedicated != NULL &&
        dedicated->integer == CODUO_COM_DEDICATED_DISABLED) {
        CL_ConsolePrint(CODUO_COM_PRINT_CHANNEL_DEFAULT, text,
                        CODUO_COM_CONSOLE_STUB_ARG2,
                        CODUO_COM_CONSOLE_STUB_ARG3);
    }
    Sys_Print(text);

    if (com_logfile != NULL &&
        com_logfile->integer != CODUO_COM_LOGFILE_DISABLED) {
        if (logfile == CODUO_COM_LOG_FILE_CLOSED_HANDLE &&
            FS_Initialized() != qfalse &&
            com_vprintfOpeningLog == qfalse) {
            com_vprintfOpeningLog = qtrue;
            time(&rawTime);
            localTime = localtime(&rawTime);
            logfile = FS_FOpenFileWrite("etconsole.log");
            Com_Printf("logfile opened on %s\n", asctime(localTime));
            if (com_logfile->integer > CODUO_COM_LOGFILE_SYNC_THRESHOLD) {
                FS_ForceFlush(logfile);
            }
            com_vprintfOpeningLog = qfalse;
        }

        if (logfile != CODUO_COM_LOG_FILE_CLOSED_HANDLE &&
            FS_Initialized() != qfalse) {
            textLength = strlen(text);
            FS_Write(text, (int32_t)textLength,
                     logfile);
        }
    }

    return (int32_t)strlen(text);
}

void Com_Printf(const char *format, ...)
{
    char text[CODUO_COM_PRINT_FORMAT_BUFFER_SIZE];
    va_list args;

    va_start(args, format);
    (void)coduo_crt_vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    text[sizeof(text) - 1] = '\0';
    Com_PrintMessage(CODUO_COM_PRINT_CHANNEL_DEFAULT, text);
}

void Com_DPrintf(const char *format, ...)
{
    char text[CODUO_COM_PRINT_FORMAT_BUFFER_SIZE];
    va_list args;

    if (com_developer == NULL || com_developer->integer == 0) {
        return;
    }

    va_start(args, format);
    (void)coduo_crt_vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    text[sizeof(text) - 1] = '\0';
    Com_Printf("%s", text);
}
