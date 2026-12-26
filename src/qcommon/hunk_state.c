#include "hunk.h"
#include "hunk_clear_services.h"

#include "filesystem/filesystem.h"

#include <stdint.h>
#include <stdlib.h>

enum { HUNK_MARK_UNSET = 0 };

void Com_Printf(const char *format, ...);
void XModelClearData(void *rangeStart, void *rangeEnd);

/*
 * Complete common hunk state/mark cluster.  The Windows client and Linux
 * dedicated engine perform the same field transitions and use the same
 * half-open free-hunk interval on the two hunkUsed_t sides (hunk_types.h).
 *
 *   CoDUOMP.exe   0x00435af0..0x00435d5a
 *   coduo_lnxded  0x0806c1f1..0x0806c3d3
 *
 * The canonical names follow the exact same-module Mac client symbols.  The
 * former Linux reconstruction names Hunk_RetouchMemory, Hunk_SetHighMark,
 * Hunk_ClearToHighMark, Hunk_SetLowMark, and Hunk_ClearToLowMark described
 * these same original operations rather than separate interfaces.
 */

/* CoDUOMP.exe 0x00435af0; coduo_lnxded 0x0806c1f1. */
size_t Hunk_MemoryRemaining(void)
{
    return s_hunkTotal - hunk_high.temp - hunk_low.temp;
}

/* CoDUOMP.exe 0x00435b10; coduo_lnxded 0x0806c20a. Exact same-module Mac
 * symbol: Hunk_ClearData. */
void Hunk_ClearData(void)
{
    void *const rangeStart = hunk_data + hunk_low.permanent;
    void *const rangeEnd = hunk_data + s_hunkTotal - hunk_high.permanent;

    XModelClearData(rangeStart, rangeEnd);
    FS_ClearDataForFiles(rangeStart, rangeEnd);
}

/* CoDUOMP.exe 0x00435b50; coduo_lnxded 0x0806c258. Exact same-module Mac
 * symbol: Hunk_SetMark2. */
void Hunk_SetMark2(void)
{
    hunk_high.mark = hunk_high.permanent;
}

/* CoDUOMP.exe 0x00435b60; coduo_lnxded 0x0806c267. */
void Hunk_SetHighTempMark(void)
{
    hunk_high.tempMark = hunk_high.permanent;
}

/* CoDUOMP.exe 0x00435b70; coduo_lnxded 0x0806c276. */
qboolean Hunk_CheckHighMark(const void *pointer)
{
    const uint8_t *const highMarkAddress =
        hunk_data + s_hunkTotal - hunk_high.mark;
    return (uintptr_t)pointer >= (uintptr_t)highMarkAddress;
}

/* CoDUOMP.exe 0x00435b90; coduo_lnxded 0x0806c295. Exact same-module Mac
 * symbol: Hunk_ClearToMark2. */
void Hunk_ClearToMark2(void)
{
    hunk_high.temp = hunk_high.mark;
    hunk_high.permanent = hunk_high.mark;
    Hunk_ClearData();
}

/* CoDUOMP.exe 0x00435bd0; coduo_lnxded 0x0806c2b1. */
void Hunk_ClearToHighTempMark(void)
{
    hunk_high.temp = hunk_high.tempMark;
    hunk_high.permanent = hunk_high.tempMark;
    Hunk_ClearData();
}

/* CoDUOMP.exe 0x00435c10; coduo_lnxded 0x0806c2cd. */
qboolean Hunk_HighMarkIsSet(void)
{
    return hunk_high.mark != HUNK_MARK_UNSET;
}

/* CoDUOMP.exe 0x00435c20; coduo_lnxded 0x0806c2f1. Exact same-module Mac
 * symbol: Hunk_SetMarkLow. */
void Hunk_SetMarkLow(void)
{
    hunk_low.mark = hunk_low.permanent;
}

/* CoDUOMP.exe 0x00435c30; coduo_lnxded 0x0806c300. Exact same-module Mac
 * symbol: Hunk_ClearToMarkLow. */
void Hunk_ClearToMarkLow(void)
{
    hunk_low.temp = hunk_low.mark;
    hunk_low.permanent = hunk_low.mark;
    Hunk_ClearData();
}

/* CoDUOMP.exe 0x00435c70; coduo_lnxded 0x0806c31c. Exact same-module Mac
 * symbol: Hunk_ClearToStart. Both original compilers inline Hunk_ClearData here. */
void Hunk_ClearToStart(void)
{
    hunk_low.mark = 0;
    hunk_low.tempMark = 0;
    hunk_low.permanent = 0;
    hunk_low.temp = 0;
    hunk_high.mark = 0;
    hunk_high.tempMark = 0;
    hunk_high.permanent = 0;
    hunk_high.temp = 0;
    hunk_used = 0;

    Com_Printf("Hunk_Clear: reset the hunk ok\n");
    Hunk_ClearData();
    FS_RefreshLookupCache();
}

/*
 * CoDUOMP.exe 0x00435d20 and coduo_lnxded 0x0806c394 retain the same
 * server-game shutdown, hunk clear, and VM clear sequence.  The client engine
 * additionally shuts down cgame/UI before it and cinematics after it; those
 * unavailable dedicated-server edges remain target-owned.
 */
void Hunk_Clear(void)
{
    HUNK_CLEAR_TO_START_PRE_SERVER();
    SV_ShutdownGameProgs();
    HUNK_CLEAR_TO_START_POST_SERVER();
    Hunk_ClearToStart();
    VM_Clear();
}

/* CoDUOMP.exe 0x00435d40; coduo_lnxded 0x0806c3ab. Exact same-module Mac
 * symbol: Hunk_Shutdown. */
void Hunk_Shutdown(void)
{
    free(hunk_allocData);
    hunk_data = NULL;
    hunk_allocData = NULL;
}
