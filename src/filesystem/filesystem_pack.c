#include "compat/coduo_posix.h"
#include "filesystem.h"
#include "filesystem_path_security.h"
#include "filesystem_services.h"

#include "qcommon/q_checksum.h"
#include "qcommon/q_memory.h"
#include "qcommon/q_string.h"

#include <stdint.h>
#include <string.h>
#include <sys/stat.h>

enum {
    FS_ARCHIVE_OK = 0,
    FS_PACK_HASH_MAXIMUM = 2048
};

void Com_Printf(const char *format, ...);

/*
 * Common pak catalog construction:
 *
 *   CoDUOMP.exe   0x0042e970..0x0042ede5
 *   coduo_lnxded  0x080632b9..0x08063873
 *
 * Both bodies publish the archive header count, perform the same two metadata
 * passes, build the same hash/list records, and checksum the same nonempty
 * entry CRCs. Target-local services expose only the distinct ZIP library.
 */
pack_t *FS_LoadZipFile(const char *zipfile, const char *basename)
{
    struct stat archiveStatus;
    qboolean archiveSizeUnsupported = qfalse;
    fileInPack_t *buildBuffer;
    pack_t *pack;
    void *uf;
    uint32_t entryCount;
    uint32_t i;
    size_t len;
    size_t remainingNameBytes;
    size_t basenameLength;
    uint32_t hash;
    uint32_t fs_numHeaderLongs;
    uint32_t *fs_headerLongs;
    int32_t checksumBytes;
    char *namePtr;
    int32_t hashSize;

    if (stat(zipfile, &archiveStatus) == 0) {
        archiveSizeUnsupported = !S_ISREG(archiveStatus.st_mode) || archiveStatus.st_size < 0 ||
                                 (uintmax_t)archiveStatus.st_size > FS_MAX_PAK_ARCHIVE_BYTES ? qtrue : qfalse;
    } else {
        archiveSizeUnsupported = qtrue;
    }

    /* NOT_FROM_ORIGINAL_SOURCE: require a measured regular archive extent
     * within both the configured package policy and signed position domain. */
    if (archiveSizeUnsupported) {
        Com_Printf("WARNING: refusing pak '%s': archive size is unavailable or exceeds FS_MAX_PAK_ARCHIVE_BYTES\n",
                   zipfile);
        return NULL;
    }

    fs_numHeaderLongs = 0;

    if (!filesystem_compat_archive_open_catalog(zipfile, &uf, &entryCount)) {
        return NULL;
    }

    /* NOT_FROM_ORIGINAL_SOURCE: validate the central-directory count against
     * the configured catalog policy before accounting or allocation. */
    if (entryCount > FS_MAX_PAK_ENTRIES) {
        Com_Printf("WARNING: refusing pak '%s': %u entries exceed FS_MAX_PAK_ENTRIES\n", zipfile, entryCount);
        filesystem_compat_archive_close_catalog(uf);
        return NULL;
    }

    fs_packFiles += (int32_t)entryCount;

    len = 0;
    if (entryCount != 0 && filesystem_compat_archive_go_to_first(uf) != FS_ARCHIVE_OK) {
        /* NOT_FROM_ORIGINAL_SOURCE: a declared nonempty catalog must expose a
         * readable first row before its header count is accepted. */
        Com_Printf("WARNING: refusing pak '%s': could not select first entry\n", zipfile);
        fs_packFiles -= (int32_t)entryCount;
        filesystem_compat_archive_close_catalog(uf);
        return NULL;
    }
    for (i = 0; i < entryCount; i++) {
        /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
        /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
        char filename_inzip[FS_PACK_NAME_SIZE];
        filesystem_compat_archive_file_info_t file_info;
        size_t filenameLength;

        if (filesystem_compat_archive_get_current_info(uf, &file_info, filename_inzip, sizeof(filename_inzip)) !=
            FS_ARCHIVE_OK) {
            /* NOT_FROM_ORIGINAL_SOURCE: every declared row must provide
             * complete metadata before the catalog count is published. */
            Com_Printf("WARNING: refusing pak '%s': could not read entry metadata\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            return NULL;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: the separately reported filename length
         * must leave a NUL slot before C-string operations begin. */
        if (file_info.filenameLength >= sizeof(filename_inzip)) {
            Com_Printf("WARNING: refusing pak '%s' with an overlong entry name\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            return NULL;
        }
        /* NOT_FROM_ORIGINAL_SOURCE: the raw archive-name field may include its
         * final NUL, but must not hide additional bytes after the C string. */
        filenameLength = strlen(filename_inzip);
        if ((size_t)file_info.filenameLength != filenameLength &&
            (size_t)file_info.filenameLength != filenameLength + 1u) {
            Com_Printf("WARNING: refusing pak '%s' with an embedded-NUL entry name\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            return NULL;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: validate each declared uncompressed size
         * against the configured entry policy before publication. */
        if (file_info.uncompressedSize > FS_MAX_PAK_ENTRY_BYTES) {
            Com_Printf("WARNING: refusing pak '%s': entry '%s' exceeds FS_MAX_PAK_ENTRY_BYTES\n", zipfile,
                       filename_inzip);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            return NULL;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: every archive entry must remain relative
         * and below the virtual filesystem root. */
        if (!coduo_compat_path_is_safe_relative(filename_inzip)) {
            Com_Printf("WARNING: refusing pak '%s' with unsafe entry '%s'\n", zipfile, filename_inzip);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            return NULL;
        }

        len += filenameLength + 1u;
        if (i + 1u < entryCount && filesystem_compat_archive_go_to_next(uf) != FS_ARCHIVE_OK) {
            Com_Printf("WARNING: refusing pak '%s': could not select next entry\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            return NULL;
        }
    }

    buildBuffer = Z_MallocInternal((size_t)entryCount * sizeof(*buildBuffer) + len);
    namePtr = (char *)(buildBuffer + entryCount);
    fs_headerLongs = Z_MallocInternal((size_t)entryCount * sizeof(*fs_headerLongs));

    hashSize = 1;
    while ((uint32_t)hashSize <= entryCount && hashSize < FS_PACK_HASH_MAXIMUM) {
        hashSize <<= 1;
    }

    pack = Z_MallocInternal(sizeof(*pack) + (size_t)hashSize * sizeof(*pack->hashTable));
    pack->hashSize = hashSize;
    pack->hashTable = (fileInPack_t **)(pack + 1);

    Q_strncpyz(pack->pakFilename, zipfile, FS_PACK_NAME_SIZE);
    Q_strncpyz(pack->pakBasename, basename, FS_PACK_NAME_SIZE);
    basenameLength = strlen(pack->pakBasename);
    if (basenameLength > 4 && !Q_stricmp(pack->pakBasename + basenameLength - 4, ".pk3"))
        pack->pakBasename[basenameLength - 4] = '\0';

    pack->zipFile = uf;
    pack->numFiles = (int32_t)entryCount;

    remainingNameBytes = len;
    if (entryCount != 0 && filesystem_compat_archive_go_to_first(uf) != FS_ARCHIVE_OK) {
        Com_Printf("WARNING: refusing pak '%s': could not reselect first entry\n", zipfile);
        fs_packFiles -= (int32_t)entryCount;
        filesystem_compat_archive_close_catalog(uf);
        Z_FreeInternal(pack);
        Z_FreeInternal(fs_headerLongs);
        Z_FreeInternal(buildBuffer);
        return NULL;
    }
    for (i = 0; i < entryCount; i++) {
        int32_t j;
        char filename_inzip[FS_PACK_NAME_SIZE];
        filesystem_compat_archive_file_info_t file_info;
        size_t filenameLength;
        size_t publishedNameBytes;
        int32_t zipPosition;

        if (filesystem_compat_archive_get_current_info(uf, &file_info, filename_inzip, sizeof(filename_inzip)) !=
            FS_ARCHIVE_OK) {
            /* NOT_FROM_ORIGINAL_SOURCE: every publication-pass row must expose
             * complete metadata or the partial catalog is released. */
            Com_Printf("WARNING: refusing pak '%s': could not reread entry metadata\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            Z_FreeInternal(pack);
            Z_FreeInternal(fs_headerLongs);
            Z_FreeInternal(buildBuffer);
            return NULL;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: repeat the filename-length proof at the
         * publication pass before lowercase, hash, or copy operations. */
        if (file_info.filenameLength >= sizeof(filename_inzip)) {
            Com_Printf("WARNING: refusing pak '%s' with an overlong entry name\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            Z_FreeInternal(pack);
            Z_FreeInternal(fs_headerLongs);
            Z_FreeInternal(buildBuffer);
            return NULL;
        }
        filenameLength = strlen(filename_inzip);
        if ((size_t)file_info.filenameLength != filenameLength &&
            (size_t)file_info.filenameLength != filenameLength + 1u) {
            Com_Printf("WARNING: refusing pak '%s' with an embedded-NUL entry name\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            Z_FreeInternal(pack);
            Z_FreeInternal(fs_headerLongs);
            Z_FreeInternal(buildBuffer);
            return NULL;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: repeat the configured entry-size proof at
         * the publication pass. */
        if (file_info.uncompressedSize > FS_MAX_PAK_ENTRY_BYTES) {
            Com_Printf("WARNING: refusing pak '%s': entry '%s' exceeds FS_MAX_PAK_ENTRY_BYTES\n", zipfile,
                       filename_inzip);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            Z_FreeInternal(pack);
            Z_FreeInternal(fs_headerLongs);
            Z_FreeInternal(buildBuffer);
            return NULL;
        }

        /* NOT_FROM_ORIGINAL_SOURCE: repeat the relative-path proof for the
         * filename actually observed and published by the second pass. */
        if (!coduo_compat_path_is_safe_relative(filename_inzip)) {
            Com_Printf("WARNING: refusing pak '%s' with unsafe entry '%s'\n", zipfile, filename_inzip);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            Z_FreeInternal(pack);
            Z_FreeInternal(fs_headerLongs);
            Z_FreeInternal(buildBuffer);
            return NULL;
        }

        publishedNameBytes = filenameLength + 1u;
        /* NOT_FROM_ORIGINAL_SOURCE: bound publication by the trailing name
         * pool measured during the first metadata pass. */
        if (publishedNameBytes > remainingNameBytes) {
            Com_Printf("WARNING: refusing pak '%s': entry names changed while loading\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            Z_FreeInternal(pack);
            Z_FreeInternal(fs_headerLongs);
            Z_FreeInternal(buildBuffer);
            return NULL;
        }
        remainingNameBytes -= publishedNameBytes;

        if (file_info.uncompressedSize != 0)
            fs_headerLongs[fs_numHeaderLongs++] = file_info.crc;
        Q_strlwr(filename_inzip);
        hash = FS_HashFileName(filename_inzip, pack->hashSize);
        buildBuffer[i].name = namePtr;
        strcpy(buildBuffer[i].name, filename_inzip);
        for (j = (int32_t)strlen(namePtr) - 1; j >= 0; j--) {
            if (namePtr[j] == '/' || namePtr[j] == '\\')
                break;
        }
        buildBuffer[i].data.name = namePtr + j + 1;
        namePtr += publishedNameBytes;

        zipPosition = filesystem_compat_archive_get_current_position(uf);
        /* NOT_FROM_ORIGINAL_SOURCE: publish a catalog row only with a valid
         * central-directory position for later member opening. */
        if (zipPosition < 0) {
            Com_Printf("WARNING: refusing pak '%s': could not save entry position\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            Z_FreeInternal(pack);
            Z_FreeInternal(fs_headerLongs);
            Z_FreeInternal(buildBuffer);
            return NULL;
        }
        buildBuffer[i].zipPosition = zipPosition;
        buildBuffer[i].next = pack->hashTable[hash];
        pack->hashTable[hash] = &buildBuffer[i];
        if (i + 1u < entryCount && filesystem_compat_archive_go_to_next(uf) != FS_ARCHIVE_OK) {
            Com_Printf("WARNING: refusing pak '%s': could not reselect next entry\n", zipfile);
            fs_packFiles -= (int32_t)entryCount;
            filesystem_compat_archive_close_catalog(uf);
            Z_FreeInternal(pack);
            Z_FreeInternal(fs_headerLongs);
            Z_FreeInternal(buildBuffer);
            return NULL;
        }
    }

    checksumBytes = (int32_t)(fs_numHeaderLongs * sizeof(*fs_headerLongs));
    pack->checksum = (int32_t)Com_BlockChecksum(fs_headerLongs, checksumBytes);
    pack->pureChecksum = (int32_t)Com_BlockChecksumKey(fs_headerLongs, checksumBytes, fs_checksumFeed);

    Z_FreeInternal(fs_headerLongs);

    pack->fileList = buildBuffer;
    return pack;
}
