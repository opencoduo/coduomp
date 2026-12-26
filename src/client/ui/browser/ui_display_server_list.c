#include "../module/ui_functions.h"
#include "../module/ui_globals.h"

// Source: uo_ui_mp_x86.dll 0x4000d790..0x4000d7df
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000d790_4000d7df.mcode
// Exact same-module PPC symbol: UI_InsertServerIntoDisplayList.
void UI_InsertServerIntoDisplayList(int32_t position, int32_t num)
{
    int32_t i;

    if (position < 0 || position > uiInfo.serverStatus.numDisplayServers) {
        return;
    }
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (uiInfo.serverStatus.numDisplayServers >= UI_MAX_DISPLAY_SERVERS) {
        return;
    }
    if (position <= uiInfo.serverStatus.currentServer) {
        uiInfo.serverStatus.currentServer++;
    }

    uiInfo.serverStatus.numDisplayServers++;
    /* NOT_FROM_ORIGINAL_SOURCE: the shift starts at the last live entry so it never writes past the list or the array. */
    for (i = uiInfo.serverStatus.numDisplayServers - 1; i > position; i--) {
        uiInfo.serverStatus.displayServers[i] = uiInfo.serverStatus.displayServers[i - 1];
    }
    uiInfo.serverStatus.displayServers[position] = num;
}

// Source: uo_ui_mp_x86.dll 0x4000d7e0..0x4000d82a
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000d7e0_4000d82a.mcode
// Exact same-module PPC symbol: UI_RemoveServerFromDisplayList.
void UI_RemoveServerFromDisplayList(int32_t server)
{
    int32_t i, j;

    for (i = 0; i < uiInfo.serverStatus.numDisplayServers; i++) {
        if (uiInfo.serverStatus.displayServers[i] == server) {
            uiInfo.serverStatus.numDisplayServers--;
            for (j = i; j < uiInfo.serverStatus.numDisplayServers; j++) {
                uiInfo.serverStatus.displayServers[j] = uiInfo.serverStatus.displayServers[j + 1];
            }
            return;
        }
    }
}

// Source: uo_ui_mp_x86.dll 0x4000d830..0x4000d8a6
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000d830_4000d8a6.mcode
// Exact same-module PPC symbol: UI_BinaryServerInsertion.
void UI_BinaryServerInsertion(int32_t num)
{
    int32_t mid, offset, res, len;

    len = uiInfo.serverStatus.numDisplayServers;
    mid = len;
    offset = 0;
    res = 0;
    while (mid > 0) {
        mid = len >> 1;
        res = trap_LAN_CompareServers(ui_netSource, uiInfo.serverStatus.sortKey, uiInfo.serverStatus.sortDir, num, uiInfo.serverStatus.displayServers[offset + mid]);
        if (res == 0) {
            UI_InsertServerIntoDisplayList(offset + mid, num);
            return;
        } else if (res > 0) {
            offset += mid;
            len -= mid;
        } else {
            len -= mid;
        }
    }
    if (res > 0) {
        offset++;
    }
    UI_InsertServerIntoDisplayList(offset, num);
}
