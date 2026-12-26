#include "filesystem.h"
#include "filesystem_services.h"

#include <string.h>

extern cvar_t *com_journal;
extern int32_t com_journalDataFile;

/* Source: CoDUOMP.exe 0x0042e600..0x0042e88f and coduo_lnxded
 * 0x08062eb0..0x080631f7. Config journaling, temporary-memory ownership,
 * allocation-stack updates, reads, terminators, and returns agree. The
 * dedicated initialized-state assertion remains at its target service
 * boundary. */
int32_t FS_ReadFile(const char *qpath, void **buffer)
{
    int32_t h;
    char *buf;
    qboolean isConfig;
    int32_t len;
    qboolean archiveFile;
    int32_t bytesRead;

    filesystem_compat_check_started();

    if (!qpath || !qpath[0])
        Com_Error(ERR_FATAL, "\x15" "FS_ReadFile with empty name\n");

    buf = NULL;

    if (strstr(qpath, ".cfg")) {
        isConfig = qtrue;
        if (com_journal && com_journal->integer == 2) {
            int32_t r;

            Com_DPrintf("Loading %s from journal file.\n", qpath);
            r = FS_Read(&len, (int32_t)sizeof(len), com_journalDataFile);
            if (r != (int32_t)sizeof(len)) {
                if (buffer != NULL)
                    *buffer = NULL;
                return -1;
            }

            if (!len) {
                if (buffer == NULL)
                    return 1;
                *buffer = NULL;
                return -1;
            }

            /* NOT_FROM_ORIGINAL_SOURCE: a serialized file length must belong to
             * the nonnegative signed filesystem domain before use. */
            if (len < 0) {
                Com_Printf("FS_ReadFile: refusing negative journal length %i for %s\n", len, qpath);
                if (buffer != NULL)
                    *buffer = NULL;
                return -1;
            }
            if (buffer == NULL)
                return len;

            /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
            buf = Hunk_AllocateTempMemoryInternal((size_t)((uint32_t)len + 1u));
            *buffer = buf;

            r = FS_Read(buf, len, com_journalDataFile);
            if (r != len)
                Com_Error(ERR_FATAL, "EXE_ERR_JOURNAL_FILE_READ");

            fs_loadStack++;

            buf[len] = '\0';

            return len;
        }
    } else {
        isConfig = qfalse;
    }

    len = FS_FOpenFileRead(qpath, &h, qfalse);
    if (h == 0) {
        if (buffer)
            *buffer = NULL;

        if (isConfig && com_journal && com_journal->integer == 1) {
            Com_DPrintf("Writing zero for %s to journal file.\n", qpath);
            len = 0;
            (void)FS_Write(&len, (int32_t)sizeof(len), com_journalDataFile);
            FS_Flush(com_journalDataFile);
        }
        return -1;
    }

    /* NOT_FROM_ORIGINAL_SOURCE: a whole-file length must belong to the
     * nonnegative signed filesystem domain; rejection closes the handle and
     * preserves journal alignment. */
    if (len < 0) {
        Com_Printf("FS_ReadFile: refusing negative length %i for %s\n", len, qpath);
        FS_FCloseFile(h);
        if (buffer != NULL)
            *buffer = NULL;

        if (isConfig && com_journal && com_journal->integer == 1) {
            int32_t journalLength = 0;
            Com_DPrintf("Writing zero for %s to journal file.\n", qpath);
            (void)FS_Write(&journalLength, (int32_t)sizeof(journalLength), com_journalDataFile);
            FS_Flush(com_journalDataFile);
        }
        return -1;
    }

    if (!buffer) {
        if (isConfig && com_journal && com_journal->integer == 1) {
            Com_DPrintf("Writing len for %s to journal file.\n", qpath);
            (void)FS_Write(&len, (int32_t)sizeof(len), com_journalDataFile);
            FS_Flush(com_journalDataFile);
        }
        FS_FCloseFile(h);
        return len;
    }

    fs_loadStack++;

    /* The validated signed length has a representable payload-plus-NUL
     * allocation in the maintained host-width allocator. */
    buf = Hunk_AllocateTempMemoryInternal((size_t)((uint32_t)len + 1u));
    *buffer = buf;

    archiveFile = fs_handleFiles[h].zipArchive != NULL ? qtrue : qfalse;
    bytesRead = FS_Read(buf, len, h);
    FS_FCloseFile(h);

    /* NOT_FROM_ORIGINAL_SOURCE: loose files must supply their measured length.
     * Archive reads retain the declared-length buffer, including the produced
     * prefix and the initialized remainder supplied by FS_Read. */
    if (bytesRead != len && !archiveFile) {
        Com_Printf("FS_ReadFile: short read for %s (%i of %i bytes)\n", qpath, bytesRead, len);
        FS_FreeFile(buf);
        *buffer = NULL;
        if (isConfig && com_journal && com_journal->integer == 1) {
            int32_t journalLength = 0;
            (void)FS_Write(&journalLength, (int32_t)sizeof(journalLength), com_journalDataFile);
            FS_Flush(com_journalDataFile);
        }
        return -1;
    }
    buf[len] = '\0';

    if (isConfig && com_journal && com_journal->integer == 1) {
        Com_DPrintf("Writing %s to journal file.\n", qpath);
        (void)FS_Write(&len, (int32_t)sizeof(len), com_journalDataFile);
        (void)FS_Write(buf, len, com_journalDataFile);
        FS_Flush(com_journalDataFile);
    }
    return len;
}
