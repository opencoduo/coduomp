#include <string.h>

#include "../module/ui_functions.h"

enum {
    UI_STATUS_ADDRESS_COPY_SIZE = 63,
    UI_STATUS_PLAYER_SECTION_LIMIT = UI_SERVER_STATUS_MAX_LINES - 3
};

// Source: uo_ui_mp_x86.dll 0x4000e050..0x4000e36e
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000e050_4000e36e.mcode
// Exact same-module PPC symbol: UI_GetServerStatusInfo.
qboolean UI_GetServerStatusInfo(const char *serverAddress, uiServerStatusInfo_t *info)
{
    static const char empty[] = "";
    char *p, *score, *ping, *name;
    int32_t i;

    if (!info) {
        trap_LAN_ServerStatus(serverAddress, NULL, 0);
        return qfalse;
    }
    memset(info, 0, sizeof(*info));
    if (trap_LAN_ServerStatus(serverAddress, info->text, sizeof(info->text))) {
        strncpy(info->address, serverAddress, UI_STATUS_ADDRESS_COPY_SIZE);
        info->address[UI_STATUS_ADDRESS_COPY_SIZE] = '\0';
        p = info->text;
        info->numLines = 0;
        info->lines[info->numLines].column[0] = "address";
        info->lines[info->numLines].column[1] = empty;
        info->lines[info->numLines].column[2] = empty;
        info->lines[info->numLines].column[3] = info->address;
        info->numLines++;

        while (p && *p) {
            p = strchr(p, '\\');
            /* A missing separator ends the text: the player section is not
             * parsed from the remaining setting text. */
            if (!p) {
                break;
            }
            *p++ = '\0';
            if (*p == '\\') {
                break;
            }
            info->lines[info->numLines].column[0] = p;
            info->lines[info->numLines].column[1] = empty;
            info->lines[info->numLines].column[2] = empty;
            p = strchr(p, '\\');
            if (!p) {
                break;
            }
            *p++ = '\0';
            info->lines[info->numLines].column[3] = p;

            info->numLines++;
            if (info->numLines >= UI_SERVER_STATUS_MAX_LINES) {
                break;
            }
        }

        if (info->numLines < UI_STATUS_PLAYER_SECTION_LIMIT) {
            info->lines[info->numLines].column[0] = empty;
            info->lines[info->numLines].column[1] = empty;
            info->lines[info->numLines].column[2] = empty;
            info->lines[info->numLines].column[3] = empty;
            info->numLines++;

            info->lines[info->numLines].column[0] = "@EXE_SV_INFO_NUM";
            info->lines[info->numLines].column[1] = "@EXE_SV_INFO_SCORE";
            info->lines[info->numLines].column[2] = "@EXE_SV_INFO_PING";
            info->lines[info->numLines].column[3] = "@EXE_SV_INFO_NAME";
            info->numLines++;

            i = 0;
            while (p && *p) {
                if (*p == '\\') {
                    *p++ = '\0';
                }
                if (!p) {
                    break;
                }
                score = p;
                p = strchr(p, ' ');
                if (!p) {
                    break;
                }
                *p++ = '\0';
                ping = p;
                p = strchr(p, ' ');
                if (!p) {
                    break;
                }
                *p++ = '\0';
                name = p;

                /* NOT_FROM_ORIGINAL_SOURCE: retain at most MAX_CLIENTS rows. Each
                 * generated number owns a fixed slot so the table scales with the
                 * configured client limit. */
                if (i >= MAX_CLIENTS) {
                    break;
                }

                Com_sprintf(info->numberText[i], sizeof(info->numberText[i]), "%d", i);
                info->lines[info->numLines].column[0] = info->numberText[i];
                info->lines[info->numLines].column[1] = score;
                info->lines[info->numLines].column[2] = ping;
                info->lines[info->numLines].column[3] = name;
                info->numLines++;
                if (info->numLines >= UI_SERVER_STATUS_MAX_LINES) {
                    break;
                }
                p = strchr(p, '\\');
                if (!p) {
                    break;
                }
                *p++ = '\0';
                i++;
            }
        }
        UI_SortServerStatusInfo(info);
        return qtrue;
    }
    return qfalse;
}
