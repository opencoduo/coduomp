#include "filesystem.h"
#include "filesystem_services.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "compat/crt/format_compat.h"

enum {
    FS_PRINTF_BUFFER_SIZE = 4096
};

/* Source: CoDUOMP.exe 0x0042e340..0x0042e3ae. Name and signature: exact
 * same-module Mac symbol FS_Printf. */
void FS_Printf(int32_t h, const char *fmt, ...)
{
    va_list argptr;
    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    char msg[FS_PRINTF_BUFFER_SIZE];
    int32_t formattedLength;

    va_start(argptr, fmt);
    /* 0x0042e36b formats with the CRT vsprintf (0x0056d475); the shared
     * adapter reproduces its conversions. */
    formattedLength = coduo_crt_vsnprintf(msg, sizeof(msg), fmt, argptr);
    va_end(argptr);

    /* NOT_FROM_ORIGINAL_SOURCE: write only a complete formatted record that
     * fits the fixed staging buffer. An exact fit leaves no terminator and is
     * rejected with longer output. */
    if (formattedLength < 0 || (size_t)formattedLength >= sizeof(msg)) {
        Com_Printf("FS_Printf: formatted output exceeds %i bytes\n", FS_PRINTF_BUFFER_SIZE - 1);
        return;
    }

    /* 0x0042e377..0x0042e38e: the written length is the text's strlen. */
    (void)FS_Write(msg, (int32_t)strlen(msg), h);
}

/* Source: CoDUOMP.exe 0x0042e290..0x0042e333 and coduo_lnxded
 * 0x08062983..0x08062a7e. Name and signature: exact same-module Mac symbol
 * FS_Write. */
int32_t FS_Write(const void *buffer, int32_t len, int32_t h)
{
    uint32_t block, remaining;
    uint32_t written;
    const uint8_t *buf;
    int32_t tries;
    FILE *f;

    filesystem_compat_check_started();

    /* NOT_FROM_ORIGINAL_SOURCE: require a nonnegative transfer count before
     * accessing either the handle or source. */
    if (len < 0) {
        Com_Printf("FS_Write: negative byte count %i\n", len);
        return 0;
    }

    if (!h)
        return 0;

    f = (FILE *)fs_handleFiles[h].ioObject;
    buf = (const uint8_t *)buffer;

    remaining = (uint32_t)len;
    tries = 0;
    while (remaining) {
        block = remaining;
        written = (uint32_t)fwrite(buf, 1, (size_t)block, f);
        if (written == 0) {
            if (!tries) {
                tries = 1;
            } else {
                Com_Printf("FS_Write: 0 bytes written\n");
                return 0;
            }
        }

        if (written == UINT32_MAX) {
            Com_Printf("FS_Write: -1 bytes written\n");
            return 0;
        }

        remaining -= written;
        buf += written;
    }
    if (fs_handleFiles[h].sync)
        (void)fflush(f);
    return len;
}

/* Source: CoDUOMP.exe 0x0042e910..0x0042e967. Name and signature: exact
 * same-module Mac symbol FS_WriteFile. */
void FS_WriteFile(const char *qpath, const void *buffer, int32_t byteCount)
{
    int32_t handle;

    filesystem_compat_check_started();

    if (qpath == NULL || buffer == NULL)
        Com_Error(ERR_FATAL, "\x15" "FS_WriteFile: NULL parameter");

    handle = FS_FOpenFileWrite(qpath);
    if (handle == 0) {
        Com_Printf("Failed to open %s\n", qpath);
        return;
    }

    (void)FS_Write(buffer, byteCount, handle);
    FS_FCloseFile(handle);
}
