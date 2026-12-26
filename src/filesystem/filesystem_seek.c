#include "filesystem.h"
#include "filesystem_services.h"

#include <stdio.h>
#include <stdint.h>

enum {
    FS_ZIP_SEEK_BUFFER_SIZE = 65536
};

/* Source: CoDUOMP.exe 0x0042e3b0..0x0042e5f5 and coduo_lnxded
 * 0x08062ad4..0x08062eb0. Name and signature: exact same-module Mac symbol
 * FS_Seek. The original offset is one signed 32-bit word throughout. Archive
 * backward movement reopens the saved member and forward movement consumes
 * decompressed bytes. Target services retain the Windows recursive streamed
 * seek versus Linux stream-thread dispatch and each ZIP implementation. */
int32_t FS_Seek(int32_t f, int32_t offset, int32_t origin)
{
    int32_t _origin;
    uint8_t foo[FS_ZIP_SEEK_BUFFER_SIZE];

    filesystem_compat_check_started();

    if (fs_handleFiles[f].seekCallbackGuard) {
        fs_handleFiles[f].seekCallbackGuard = qfalse;
        filesystem_compat_stream_seek(f, offset, origin);
        fs_handleFiles[f].seekCallbackGuard = qtrue;
    }

    if (fs_handleFiles[f].zipArchive) {
        int32_t currentPosition;
        int32_t fileLength = 0;
        int64_t targetPosition;
        int32_t remainder;
        int32_t requestedBytes;
        int32_t bytesRead;

        if (offset == 0 && origin == FS_SEEK_ORIGIN_SET)
            return filesystem_compat_archive_rewind(&fs_handleFiles[f]);
        if (offset == 0 && origin == FS_SEEK_ORIGIN_CURRENT)
            return 0;

        currentPosition = filesystem_compat_archive_tell(&fs_handleFiles[f]);

        if (origin == FS_SEEK_ORIGIN_CURRENT) {
            targetPosition = (int64_t)currentPosition + (int64_t)offset;
        } else if (origin == FS_SEEK_ORIGIN_END) {
            fileLength = FS_filelength(f);
            if (fileLength < 0) {
                Com_Printf("FS_Seek: invalid archive length\n");
                return -1;
            }
            targetPosition = (int64_t)fileLength + (int64_t)offset;
        } else if (origin == FS_SEEK_ORIGIN_SET) {
            targetPosition = (int64_t)offset;
        } else {
            return -1;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: validate the resolved archive position in
         * the nonnegative signed domain before any rewind changes state. */
        if (currentPosition < 0 || targetPosition < 0 || targetPosition > INT32_MAX) {
            Com_Printf("FS_Seek: invalid archive target position\n");
            return -1;
        }

        if (origin == FS_SEEK_ORIGIN_CURRENT) {
            if (offset < 0) {
                if (filesystem_compat_archive_rewind(&fs_handleFiles[f]) != 0)
                    return -1;
                remainder = (int32_t)((uint32_t)offset + (uint32_t)currentPosition);
            } else {
                remainder = offset;
            }
        } else if (origin == FS_SEEK_ORIGIN_END) {
            /* NOT_FROM_ORIGINAL_SOURCE: derive the target from the single
             * validated live length above. */
            if (targetPosition < currentPosition) {
                if (filesystem_compat_archive_rewind(&fs_handleFiles[f]) != 0)
                    return -1;
                remainder = (int32_t)targetPosition;
            } else {
                remainder = (int32_t)(targetPosition - currentPosition);
            }
        } else {
            if (offset < currentPosition) {
                if (filesystem_compat_archive_rewind(&fs_handleFiles[f]) != 0)
                    return -1;
                remainder = offset;
            } else {
                remainder = (int32_t)((uint32_t)offset - (uint32_t)currentPosition);
            }
        }

        while (remainder) {
            if (remainder < FS_ZIP_SEEK_BUFFER_SIZE) {
                requestedBytes = remainder;
            } else {
                requestedBytes = FS_ZIP_SEEK_BUFFER_SIZE;
            }
            bytesRead = FS_Read(foo, requestedBytes, f);

            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (bytesRead != requestedBytes)
                return -1;
            remainder -= requestedBytes;
        }
        return 0;
    } else {
        FILE *file;

        file = (FILE *)fs_handleFiles[f].ioObject;
        switch (origin) {
        case FS_SEEK_ORIGIN_CURRENT:
            _origin = SEEK_CUR;
            break;
        case FS_SEEK_ORIGIN_END:
            _origin = SEEK_END;
            break;
        case FS_SEEK_ORIGIN_SET:
            _origin = SEEK_SET;
            break;
        default:
            return 0;
        }
        return fseek(file, offset, _origin);
    }
}
