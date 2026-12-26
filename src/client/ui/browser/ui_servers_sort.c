#include "../module/ui_functions.h"
#include "compat/crt/qsort_compat.h"

#include <stdlib.h>

// Source: uo_ui_mp_x86.dll 0x4000b6c0..0x4000b6ee
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000b6c0_4000b6ee.mcode
// Exact same-module PPC symbol: UI_ServersQsortCompare.
int32_t UI_ServersQsortCompare(const void *left, const void *right)
{
    return trap_LAN_CompareServers(ui_netSource, uiInfo.serverStatus.sortKey, uiInfo.serverStatus.sortDir, *(const int32_t *)left, *(const int32_t *)right);
}

// Source: uo_ui_mp_x86.dll 0x4000b6f0..0x4000b71c
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000b6f0_4000b71c.mcode
// Exact same-module PPC symbol: UI_ServersSort.
void UI_ServersSort(int32_t column, qboolean force)
{
    if (!force && uiInfo.serverStatus.sortKey == column) {
        return;
    }

    uiInfo.serverStatus.sortKey = column;
    coduo_crt_qsort(uiInfo.serverStatus.displayServers, (size_t)uiInfo.serverStatus.numDisplayServers, sizeof(uiInfo.serverStatus.displayServers[0]), UI_ServersQsortCompare);
}
