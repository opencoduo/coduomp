#include "../module/ui_functions.h"
#include "../module/ui_globals.h"

// Source: uo_ui_mp_x86.dll 0x4000d790..0x4000d7df
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000d790_4000d7df.mcode
// Exact same-module PPC symbol: UI_InsertServerIntoDisplayList.
void UI_InsertServerIntoDisplayList(int32_t position, int32_t num)
{
    int32_t i;

    if (position < 0 || position > ui_displayServerCount) {
        return;
    }
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (ui_displayServerCount >= UI_MAX_DISPLAY_SERVERS) {
        return;
    }
    if (position <= ui_currentServer) {
        ui_currentServer++;
    }

    ui_displayServerCount++;
    /* NOT_FROM_ORIGINAL_SOURCE: the shift starts at the last live entry so it never writes past the list or the array. */
    for (i = ui_displayServerCount - 1; i > position; i--) {
        ui_displayServers[i] = ui_displayServers[i - 1];
    }
    ui_displayServers[position] = num;
}

// Source: uo_ui_mp_x86.dll 0x4000d7e0..0x4000d82a
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000d7e0_4000d82a.mcode
// Exact same-module PPC symbol: UI_RemoveServerFromDisplayList.
void UI_RemoveServerFromDisplayList(int32_t server)
{
    int32_t i, j;

    for (i = 0; i < ui_displayServerCount; i++) {
        if (ui_displayServers[i] == server) {
            ui_displayServerCount--;
            for (j = i; j < ui_displayServerCount; j++) {
                ui_displayServers[j] = ui_displayServers[j + 1];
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

    len = ui_displayServerCount;
    mid = len;
    offset = 0;
    res = 0;
    while (mid > 0) {
        mid = len >> 1;
        res = trap_LAN_CompareServers(ui_netSource, ui_serverSortKey, ui_serverSortDirection, num, ui_displayServers[offset + mid]);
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
