#include <stdlib.h>

#include "../module/ui_functions.h"
#include "client/common/client_legacy_crt.h"

typedef enum {
    UI_STATUS_VALUE_TEXT = 0,
    UI_STATUS_VALUE_BOOLEAN = 1,
    UI_STATUS_VALUE_FRIENDLY_FIRE = 2
} uiStatusValueType_t;

typedef struct {
    const char *key;
    const char *label;
    uiStatusValueType_t valueType;
} uiStatusField_t;

/* Source: uo_ui_mp_x86.dll data 0x40040308..0x40040427.
 * PE_RELOCATION_VALUES_VERIFIED: all 48 key/label pointers target the listed
 * strings in record order; every valueType word matches the PE bytes. */
static const uiStatusField_t ui_statusFields[] = {
    {"sv_hostname", "@EXE_SV_INFO_SERVERNAME", UI_STATUS_VALUE_TEXT},
    {"address", "@EXE_SV_INFO_ADDRESS", UI_STATUS_VALUE_TEXT},
    {"pswrd", "@EXE_SV_INFO_PASSWORD", UI_STATUS_VALUE_BOOLEAN},
    {"gamename", "@EXE_SV_INFO_GAMENAME", UI_STATUS_VALUE_TEXT},
    {"g_gametype", "@EXE_SV_INFO_GAMETYPE", UI_STATUS_VALUE_TEXT},
    {"sv_pure", "@EXE_SV_INFO_PURE", UI_STATUS_VALUE_BOOLEAN},
    {"mapname", "@EXE_SV_INFO_MAP", UI_STATUS_VALUE_TEXT},
    {"shortversion", "@EXE_SV_INFO_VERSION", UI_STATUS_VALUE_TEXT},
    {"protocol", "@EXE_SV_INFO_PROTOCOL", UI_STATUS_VALUE_TEXT},
    {"sv_maxping", "@EXE_SV_INFO_MAXPING", UI_STATUS_VALUE_TEXT},
    {"sv_minping", "@EXE_SV_INFO_MINPING", UI_STATUS_VALUE_TEXT},
    {"sv_maxrate", "@EXE_SV_INFO_MAXRATE", UI_STATUS_VALUE_TEXT},
    {"sv_floodprotect", "@EXE_SV_INFO_FLOODPROTECT",
     UI_STATUS_VALUE_BOOLEAN},
    {"sv_allowanonymous", "@EXE_SV_INFO_ALLOWANON", UI_STATUS_VALUE_TEXT},
    {"sv_maxclients", "@EXE_SV_INFO_MAXCLIENTS", UI_STATUS_VALUE_TEXT},
    {"sv_privateclients", "@EXE_SV_INFO_PRIVATECLIENTS",
     UI_STATUS_VALUE_TEXT},
    {"scr_friendlyFire", "@EXE_SV_INFO_FRIENDLY_FIRE",
     UI_STATUS_VALUE_FRIENDLY_FIRE},
    {"fs_game", "@EXE_SV_INFO_MOD", UI_STATUS_VALUE_TEXT},
    {"mod", "@MENU_MODS", UI_STATUS_VALUE_BOOLEAN},
    {"scr_killcam", "@EXE_SV_INFO_KILLCAM", UI_STATUS_VALUE_BOOLEAN},
    {"sv_punkbuster", "@PATCH_1_3_PUNKBUSTER", UI_STATUS_VALUE_BOOLEAN},
    {"scr_allow_jeeps", "@GMI_EXE_SV_INFO_ALLOW_JEEPS",
     UI_STATUS_VALUE_BOOLEAN},
    {"scr_allow_tanks", "@GMI_EXE_SV_INFO_ALLOW_TANKS",
     UI_STATUS_VALUE_BOOLEAN},
    {"g_timeoutsallowed", "@PATCH_1_5_SV_INFO_TIMEOUTSALLOWED",
     UI_STATUS_VALUE_TEXT}
};

// NOT_FROM_ORIGINAL_SOURCE: expression-level factoring of the switch at
// 0x4000dfcb..0x4000dffd.
static const char *UI_StatusFriendlyFireName(int32_t value)
{
    // NOT_FROM_ORIGINAL_SOURCE: expression-level factoring of the switch at
    // 0x4000dfcb..0x4000dffd.
    switch (value) {
    case 0:
        return "@MENU_SHARED";
    case 1:
        return "@MENU_ON";
    case 2:
        return "@MENU_REFLECT";
    default:
        return "@MENU_OFF";
    }
}

// Source: uo_ui_mp_x86.dll 0x4000ded0..0x4000e041
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000ded0_4000e041.mcode
// Exact same-module PPC symbol: UI_SortServerStatusInfo.
void UI_SortServerStatusInfo(uiServerStatusInfo_t *info)
{
    enum { UI_STATUS_KEY_COMPARE_LIMIT = 99999 };
    size_t i;
    int32_t j, index;
    const char *tmp1, *tmp2;

    index = 0;
    for (i = 0; i < sizeof(ui_statusFields) / sizeof(ui_statusFields[0]); i++) {
        for (j = 0; j < info->numLines; j++) {
            if (!info->lines[j].column[1] || info->lines[j].column[1][0]) {
                continue;
            }
            if (info->lines[j].column[0] && !Q_stricmpn(ui_statusFields[i].key, info->lines[j].column[0], UI_STATUS_KEY_COMPARE_LIMIT)) {
                tmp1 = info->lines[index].column[0];
                tmp2 = info->lines[index].column[3];
                info->lines[index].column[0] = info->lines[j].column[0];
                info->lines[index].column[3] = info->lines[j].column[3];
                info->lines[j].column[0] = tmp1;
                info->lines[j].column[3] = tmp2;

                if (ui_statusFields[i].label[0]) {
                    info->lines[index].column[0] = ui_statusFields[i].label;
                }
                if (ui_statusFields[i].valueType == UI_STATUS_VALUE_BOOLEAN) {
                    if (coduo_crt_atoi(info->lines[index].column[3])) {
                        info->lines[index].column[3] = "@EXE_YES";
                    } else {
                        info->lines[index].column[3] = "@EXE_NO";
                    }
                }
                if (ui_statusFields[i].valueType == UI_STATUS_VALUE_FRIENDLY_FIRE) {
                    info->lines[index].column[3] = UI_StatusFriendlyFireName(coduo_crt_atoi(info->lines[index].column[3]));
                }
                index++;
            }
        }
    }
}
