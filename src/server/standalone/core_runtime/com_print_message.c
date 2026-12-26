#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "core_runtime_private.h"

void Com_PrintMessage(int32_t channel, const char *message)
{
    size_t messageLength;
    size_t redirectMessageLength;
    size_t redirectLength;
    size_t redirectCapacityLimit;
    time_t rawTime;
    struct tm *localTime;

    PB_Print(message, CODUO_COM_PB_PRINT_LIMIT);

    if (rd_buffer != NULL) {
        if (channel != CODUO_COM_PRINT_CHANNEL_DEVELOPER) {
            redirectMessageLength = strlen(message);
            redirectLength = strlen(rd_buffer);
            redirectCapacityLimit =
                (size_t)(rd_buffersize -
                         CODUO_COM_REDIRECT_NUL_BYTE);
            if (redirectCapacityLimit <
                redirectLength + redirectMessageLength) {
                rd_flush(rd_buffer);
                rd_buffer[0] = '\0';
            }
            Q_strcat(rd_buffer, rd_buffersize, message);
        }
        return;
    }

    if (channel != CODUO_COM_PRINT_CHANNEL_DEVELOPER) {
        if (dedicated != NULL &&
            dedicated->integer == CODUO_COM_DEDICATED_DISABLED) {
            CL_ConsolePrint(channel, message, CODUO_COM_CONSOLE_STUB_ARG2,
                            CODUO_COM_CONSOLE_STUB_ARG3);
        }
        Sys_Print(message);
    }

    if (com_logfile == NULL ||
        com_logfile->integer == CODUO_COM_LOGFILE_DISABLED) {
        return;
    }

    if (logfile == CODUO_COM_LOG_FILE_CLOSED_HANDLE &&
        FS_Initialized() != qfalse &&
        com_printMessageOpeningLog == qfalse) {
        com_printMessageOpeningLog = qtrue;
        time(&rawTime);
        localTime = localtime(&rawTime);
        logfile = FS_FOpenTextFileWrite("console_mp_server.log");
        Com_Printf("logfile opened on %s\n", asctime(localTime));
        if (com_logfile->integer > CODUO_COM_LOGFILE_SYNC_THRESHOLD) {
            FS_ForceFlush(logfile);
        }
        com_printMessageOpeningLog = qfalse;
    }

    if (logfile != CODUO_COM_LOG_FILE_CLOSED_HANDLE &&
        FS_Initialized() != qfalse) {
        messageLength = strlen(message);
        FS_Write(message, (int32_t)messageLength,
                 logfile);
    }
}
