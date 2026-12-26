#include "filesystem.h"
#include "filesystem_services.h"

#include <stdint.h>
#include <string.h>

enum {
    FS_READ_UNIQUE_HANDLE_FIRST = 51
};

/* Source: CoDUOMP.exe 0x0042e1c0..0x0042e28a and coduo_lnxded
 * 0x08062853..0x08062982. Name and signature: exact same-module Mac symbol
 * FS_Read. Archive handles forward to the target ZIP service. Plain streams
 * retry one zero-byte read, then return the partial count; a -1 result is
 * tolerated only for unique handles 51..63. */
int32_t FS_Read(void *buffer, int32_t len, int32_t f)
{
    uint32_t block, remaining;
    uint32_t read;
    uint8_t *buf;
    qboolean tries;

    filesystem_compat_check_started();

    /* NOT_FROM_ORIGINAL_SOURCE: require a nonnegative transfer count before
     * accessing either the handle or destination. */
    if (len < 0) {
        Com_Printf("FS_Read: negative byte count %i\n", len);
        return 0;
    }

    if (!f)
        return 0;

    buf = (uint8_t *)buffer;

    if (fs_handleFiles[f].zipArchive == NULL) {
        remaining = (uint32_t)len;
        tries = qfalse;
        while (remaining) {
            block = remaining;
            read = (uint32_t)fread(buf, 1, (size_t)block, (FILE *)fs_handleFiles[f].ioObject);
            if (read == 0) {
                if (!tries)
                    tries = qtrue;
                else
                    return len - (int32_t)remaining;
            } else if (read == UINT32_MAX) {
                if (f >= FS_READ_UNIQUE_HANDLE_FIRST && f < FS_HANDLE_COUNT)
                    return -1;
                Com_Error(ERR_FATAL, "\x15" "FS_Read: -1 bytes read");
            }

            remaining -= read;
            buf += read;
        }
        return len;
    } else {
        fileHandleData_t *const fileHandle = &fs_handleFiles[f];
        const int32_t currentPosition = filesystem_compat_archive_tell(fileHandle);
        const int32_t fileLength = filesystem_compat_archive_length(fileHandle);
        uint32_t entryRemaining;
        uint32_t expectedByteCount;
        int32_t bytesRead;

        if (currentPosition < 0 || fileLength < currentPosition) {
            char entryName[FS_HANDLE_NAME_SIZE];
            memcpy(entryName, fileHandle->name, sizeof(entryName));
            entryName[sizeof(entryName) - 1u] = '\0';
            /* NOT_FROM_ORIGINAL_SOURCE: release the current member and any
             * owned archive clone before a nonreturning drop path. */
            FS_FCloseFile(f);
            Com_Error(ERR_DROP, "\x15" "FS_Read: invalid archive state for %s", entryName);
            return -1;
        }

        entryRemaining = (uint32_t)(fileLength - currentPosition);
        expectedByteCount = (uint32_t)len < entryRemaining ? (uint32_t)len : entryRemaining;
        bytesRead = filesystem_compat_archive_read(fileHandle, buffer, (uint32_t)len);

        /* NOT_FROM_ORIGINAL_SOURCE: preserve the inflater's status and any
         * produced prefix. Initialize only the remaining declared bytes before
         * returning the member and its lifetime to the caller. */
        if (bytesRead < 0 || (uint32_t)bytesRead != expectedByteCount) {
            uint32_t completed = bytesRead > 0 ? (uint32_t)bytesRead : 0;
            const int32_t positionAfter = filesystem_compat_archive_tell(fileHandle);
            char entryName[FS_HANDLE_NAME_SIZE];

            if (positionAfter >= currentPosition && (uint32_t)(positionAfter - currentPosition) > completed) {
                completed = (uint32_t)(positionAfter - currentPosition);
            }
            if (completed > expectedByteCount)
                completed = expectedByteCount;
            if (buffer != NULL && completed < expectedByteCount) {
                memset((uint8_t *)buffer + completed, 0, expectedByteCount - completed);
            }
            memcpy(entryName, fileHandle->name, sizeof(entryName));
            entryName[sizeof(entryName) - 1u] = '\0';
            Com_Printf("WARNING: FS_Read: incomplete archive entry %s (%i of %u bytes; %u produced)\n",
                       entryName, bytesRead, expectedByteCount, completed);
        }
        return bytesRead;
    }
}

/* Source: CoDUOMP.exe 0x0043fa30..0x0043fa71 and coduo_lnxded
 * 0x0809d47e..0x0809d4df. Role name: FS_Read2, matching the recovered Linux
 * helper. Both bodies clear and restore the streamed-read guard; the target
 * service retains Windows' folded ordinary read versus Linux's stream-thread
 * dispatch. */
int32_t FS_Read2(void *buffer, int32_t byteCount, int32_t handle)
{
    filesystem_compat_check_started();

    if (handle == 0)
        return 0;

    if (fs_handleFiles[handle].seekCallbackGuard) {
        int32_t bytesRead;

        fs_handleFiles[handle].seekCallbackGuard = qfalse;
        bytesRead = filesystem_compat_streamed_read(buffer, byteCount, handle);
        fs_handleFiles[handle].seekCallbackGuard = qtrue;
        return bytesRead;
    }
    return FS_Read(buffer, byteCount, handle);
}
