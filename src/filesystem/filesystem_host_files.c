#include "filesystem.h"
#include "filesystem_path_security.h"
#include "filesystem_services.h"

#include "qcommon/q_string.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

#if defined(_WIN32)
#include <windows.h>
#endif

enum {
    FS_SAVE_PREFIX_LENGTH = 4
};

/* Source: CoDUOMP.exe 0x0042ccb0..0x0042cda7. The binary's own diagnostics
 * identify this low-level host-path helper as FS_CopyFile. The Linux body
 * agrees on journal exclusions, allocation, transfer sizes, error behavior,
 * destination creation, and ownership. */
void FS_CopyFile(const char *fromOSPath, char *toOSPath)
{
    FILE *f;
    long hostFileLength;
    int32_t len;
    size_t transferSize;
    unsigned char *buf;

    if (strstr(fromOSPath, "journal.dat") || strstr(fromOSPath, "journaldata.dat"))
        return;

    f = fopen(fromOSPath, "rb");
    if (!f)
        return;

    (void)fseek(f, 0, SEEK_END);
    hostFileLength = ftell(f);
    if (hostFileLength < 0 || hostFileLength > INT32_MAX) {
        /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
        (void)fclose(f);
        Com_Error(ERR_FATAL, "\x15" "Invalid file length in FS_Copyfiles()\n");
        return;
    }
    len = (int32_t)hostFileLength;
    transferSize = (size_t)len;
    (void)fseek(f, 0, SEEK_SET);

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    buf = NULL;
    if (transferSize != 0) {
        buf = malloc(transferSize);
        if (buf == NULL) {
            (void)fclose(f);
            Com_Error(ERR_FATAL, "\x15" "Out of memory in FS_Copyfiles()\n");
            return;
        }
    }
    if (transferSize != 0 && fread(buf, 1, transferSize, f) != transferSize)
        Com_Error(ERR_FATAL, "\x15" "Short read in FS_Copyfiles()\n");
    (void)fclose(f);

    if (FS_CreatePath(toOSPath)) {
        free(buf);
        return;
    }

    f = fopen(toOSPath, "wb");
    if (!f) {
        free(buf);
        return;
    }

    if (transferSize != 0 && fwrite(buf, 1, transferSize, f) != transferSize)
        Com_Error(ERR_FATAL, "\x15" "Short write in FS_Copyfiles()\n");

    (void)fclose(f);
    free(buf);
}

/* Source: CoDUOMP.exe 0x0042cdb0..0x0042cf4a. Name: exact same-module Mac
 * symbol FS_CopyFileOS. Both original bodies perform the same low-level copy;
 * compiler factoring differs, so the maintained common body calls the proven
 * FS_CopyFile operation. */
void FS_CopyFileOS(const char *sourceQPath, const char *destQPath)
{
    /* NOT_FROM_ORIGINAL_SOURCE: both qpaths must remain below the selected
     * game root. */
    if (coduo_compat_path_is_safe_relative(sourceQPath) == qfalse ||
        coduo_compat_path_is_safe_relative(destQPath) == qfalse) {
        Com_Printf("WARNING: refusing unsafe copy path\n");
        return;
    }

    char sourceOSPath[MAX_OSPATH];
    char destOSPath[MAX_OSPATH];
    const char *const stateRoot =
        filesystem_compat_state_root(fs_homepath->string);

    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    FS_BuildOSPath(stateRoot, fs_gamedir,
                   sourceQPath, sourceOSPath);
    FS_BuildOSPath(stateRoot, fs_gamedir,
                   destQPath, destOSPath);

    char resolvedPath[MAX_OSPATH];
    if (filesystem_compat_resolve_case_path(
            stateRoot, sourceOSPath,
            resolvedPath, sizeof(resolvedPath)) != qfalse) {
        Q_strncpyz(sourceOSPath, resolvedPath, sizeof(sourceOSPath));
    }

    if (strstr(sourceOSPath, "journal.dat") != NULL ||
        strstr(sourceOSPath, "journaldata.dat") != NULL) {
        Com_Printf("Ignoring journal files\n");
        return;
    }

    FS_CopyFile(sourceOSPath, destOSPath);
}

/* Source: CoDUOMP.exe 0x0042cf50..0x0042cf57. Name and direct CRT operation:
 * exact same-module Mac symbol FS_Remove; Linux agrees. */
void FS_Remove(const char *osPath)
{
    (void)remove(osPath);
}

/* Source: CoDUOMP.exe 0x0042cf60..0x0042cfdf. Name and root-path behavior:
 * exact same-module Mac symbol FS_FileExists; Linux agrees. */
qboolean FS_FileExists(const char *qpath)
{
    if (coduo_compat_path_is_safe_relative(qpath) == qfalse)
        return qfalse;

    /* COMPATIBILITY_PATCH (NOT_FROM_ORIGINAL_SOURCE): inspect the same
     * canonical directory used by FS_FOpenFileWrite so numbered screenshots
     * cannot overwrite files merely because a server namespace changed. */
    if (strncmp(qpath, "screenshots/", sizeof("screenshots/") - 1u) == 0)
        return coduomp_fs_root_file_exists(fs_homepath->string, qpath);

    char osPath[MAX_OSPATH];
    const char *const stateRoot =
        filesystem_compat_state_root(fs_homepath->string);
    FS_BuildOSPath(stateRoot, fs_gamedir, qpath, osPath);
    FILE *const f = filesystem_compat_fopen_read(stateRoot, osPath);
    if (f) {
        (void)fclose(f);
        return qtrue;
    }
    return qfalse;
}

/* Source: CoDUOMP.exe 0x0043f3e0..0x0043f46e. Name and root-path behavior:
 * exact same-module Mac symbol FS_SV_FileExists. Both original bodies remove
 * the empty leaf's trailing separator before opening the host path. */
qboolean FS_SV_FileExists(const char *file)
{
    return coduomp_fs_root_file_exists(fs_homepath->string, file);
}

/* NOT_FROM_ORIGINAL_SOURCE: explicit-root form used by the client namespace
 * while FS_SV_FileExists retains the original fs_homepath root. */
qboolean coduomp_fs_root_file_exists(const char *root, const char *qpath)
{
    if (root == NULL || root[0] == '\0' ||
        coduo_compat_path_is_safe_relative(qpath) == qfalse) {
        return qfalse;
    }

    char osPath[MAX_OSPATH];
    FS_BuildOSPath(root, qpath, "", osPath);
    osPath[strlen(osPath) - 1] = '\0';

    FILE *const file = filesystem_compat_fopen_read(
        root, osPath);
    if (file == NULL)
        return qfalse;

    (void)fclose(file);
    return qtrue;
}

/* NOT_FROM_ORIGINAL_SOURCE: explicit-root removal used by the client
 * namespace. Case recovery preserves the existing native-client behavior. */
void coduomp_fs_root_remove(const char *root, const char *qpath)
{
    if (root == NULL || root[0] == '\0' ||
        coduo_compat_path_is_safe_relative(qpath) == qfalse) {
        return;
    }

    char osPath[MAX_OSPATH];
    FS_BuildOSPath(root, qpath, "", osPath);
    osPath[strlen(osPath) - 1] = '\0';

    char resolvedPath[MAX_OSPATH];
    if (filesystem_compat_resolve_case_path(
            root, osPath, resolvedPath, sizeof(resolvedPath)) != qfalse) {
        Q_strncpyz(osPath, resolvedPath, sizeof(osPath));
    }
    FS_Remove(osPath);
}

/* Source: CoDUOMP.exe 0x0043f7d0..0x0043f8c3. Name and path-root behavior:
 * exact same-module Mac symbol FS_SV_Rename. Linux agrees on the rename then
 * copy/remove fallback. */
void FS_SV_Rename(const char *from, const char *to)
{
    coduomp_fs_root_rename(fs_homepath->string, from, to);
}

/* NOT_FROM_ORIGINAL_SOURCE: explicit-root form used by the client namespace
 * while FS_SV_Rename retains the original fs_homepath root. */
void coduomp_fs_root_rename(const char *root,
                            const char *sourceQPath,
                            const char *destQPath)
{
    filesystem_compat_check_started();

    if (root == NULL || root[0] == '\0' ||
        coduo_compat_path_is_safe_relative(sourceQPath) == qfalse ||
        coduo_compat_path_is_safe_relative(destQPath) == qfalse) {
        Com_Printf("WARNING: refusing unsafe rename path\n");
        return;
    }

    char sourceOSPath[MAX_OSPATH];
    char destOSPath[MAX_OSPATH];
    FS_BuildOSPath(root, sourceQPath, "", sourceOSPath);
    FS_BuildOSPath(root, destQPath, "", destOSPath);
    sourceOSPath[strlen(sourceOSPath) - 1] = '\0';
    destOSPath[strlen(destOSPath) - 1] = '\0';

    char resolvedPath[MAX_OSPATH];
    if (filesystem_compat_resolve_case_path(
            root, sourceOSPath,
            resolvedPath, sizeof(resolvedPath)) != qfalse) {
        Q_strncpyz(sourceOSPath, resolvedPath, sizeof(sourceOSPath));
    }
    if (filesystem_compat_resolve_case_path(
            root, destOSPath,
            resolvedPath, sizeof(resolvedPath)) != qfalse) {
        Q_strncpyz(destOSPath, resolvedPath, sizeof(destOSPath));
    }

    if (fs_debug->integer != 0) {
        Com_Printf("FS_SV_Rename: %s --> %s\n",
                   sourceOSPath, destOSPath);
    }

    if (rename(sourceOSPath, destOSPath) != 0) {
        FS_CopyFile(sourceOSPath, destOSPath);
        FS_Remove(sourceOSPath);
    }
    filesystem_compat_host_paths_changed();
}

/* Source: CoDUOMP.exe 0x0042cfe0..0x0042d0c5. Name and fallback sequence:
 * exact same-module Mac symbol FS_Rename. Linux agrees on rename, remove
 * destination, retry rename, then copy/remove. */
void FS_Rename(const char *from, const char *to)
{
    char from_ospath[MAX_OSPATH];
    char to_ospath[MAX_OSPATH];
    char resolvedPath[MAX_OSPATH];
    const char *stateRoot;

    filesystem_compat_check_started();

    if (coduo_compat_path_is_safe_relative(from) == qfalse || coduo_compat_path_is_safe_relative(to) == qfalse) {
        Com_Printf("WARNING: refusing unsafe rename path\n");
        return;
    }

    stateRoot = filesystem_compat_state_root(fs_homepath->string);
    FS_BuildOSPath(stateRoot, fs_gamedir, from, from_ospath);
    FS_BuildOSPath(stateRoot, fs_gamedir, to, to_ospath);

    if (filesystem_compat_resolve_case_path(stateRoot, from_ospath, resolvedPath, sizeof(resolvedPath)))
        Q_strncpyz(from_ospath, resolvedPath, sizeof(from_ospath));
    if (filesystem_compat_resolve_case_path(stateRoot, to_ospath, resolvedPath, sizeof(resolvedPath)))
        Q_strncpyz(to_ospath, resolvedPath, sizeof(to_ospath));

    if (fs_debug->integer)
        Com_Printf("FS_Rename: %s --> %s\n", from_ospath, to_ospath);

    if (rename(from_ospath, to_ospath)) {
        FS_Remove(to_ospath);
        if (rename(from_ospath, to_ospath)) {
            FS_CopyFile(from_ospath, to_ospath);
            FS_Remove(from_ospath);
        }
    }
    filesystem_compat_host_paths_changed();
}

/* Source: CoDUOMP.exe 0x0042e050..0x0042e12b. Name and restricted save-path
 * role: exact same-module Mac symbol FS_Delete. Linux agrees on the four-byte
 * case-sensitive prefix gate and following separator test. */
qboolean FS_Delete(const char *qpath)
{
    filesystem_compat_check_started();

    if (qpath == NULL || qpath[0] == '\0')
        return qfalse;
    if (strncmp(qpath, "save", FS_SAVE_PREFIX_LENGTH) != 0)
        return qfalse;
    if (qpath[FS_SAVE_PREFIX_LENGTH] != '/' &&
        qpath[FS_SAVE_PREFIX_LENGTH] != '\\') {
        return qfalse;
    }

    /* NOT_FROM_ORIGINAL_SOURCE: a save path must remain relative and below the
     * selected game root before host-path construction. */
    if (coduo_compat_path_is_safe_relative(qpath) == qfalse) {
        Com_Printf("WARNING: refusing unsafe delete path\n");
        return qfalse;
    }

    char osPath[MAX_OSPATH];
    FS_BuildOSPath(
        filesystem_compat_state_root(fs_homepath->string),
        fs_gamedir, qpath, osPath);
    return remove(osPath) != -1 ? qtrue : qfalse;
}

/* Source: CoDUOMP.exe 0x0042e130..0x0042e1bb.
 * Evidence: repaired executable-gap boundary and exact same-module Mac symbol
 * FS_MakeReadOnly. Win32 toggles FILE_ATTRIBUTE_READONLY and deliberately
 * returns false when the bit already has the requested value; when it differs,
 * it ignores SetFileAttributesA's result and returns true.
 * The POSIX branch maps that semantic flag to the owner's write permission;
 * it is a platform replacement, not an inferred second original path. */
qboolean FS_MakeReadOnly(const char *qpath, qboolean makeReadOnly)
{
    char osPath[MAX_OSPATH];
    FS_BuildOSPath(
        filesystem_compat_state_root(fs_homepath->string),
        fs_gamedir, qpath, osPath);

#if defined(_WIN32)
    DWORD attributes = GetFileAttributesA(osPath);
    DWORD updatedAttributes = attributes;
    if (makeReadOnly == qfalse)
        updatedAttributes &= ~FILE_ATTRIBUTE_READONLY;
    else
        updatedAttributes |= FILE_ATTRIBUTE_READONLY;
    if (updatedAttributes == attributes)
        return qfalse;
    (void)SetFileAttributesA(osPath, updatedAttributes);
#else
    struct stat status;
    if (stat(osPath, &status) == -1)
        return qfalse;

    const mode_t originalMode = status.st_mode;
    if (makeReadOnly == qfalse)
        status.st_mode |= S_IWUSR;
    else
        status.st_mode &= ~S_IWUSR;
    if (status.st_mode == originalMode)
        return qfalse;
    (void)chmod(osPath, status.st_mode);
#endif

    return qtrue;
}
