#include "../module/ui_functions.h"
#include "client/common/client_legacy_crt.h"

// Source: uo_ui_mp_x86.dll 0x4000e370..0x4000e3dd
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000e370_4000e3dd.mcode
// Exact same-module PPC symbol: stristr.
const char *stristr(const char *string, const char *substring)
{
    int32_t i;

    while (*string) {
        for (i = 0; substring[i] && string[i]; i++) {
            if (coduo_crt_toupper((int32_t)(signed char)string[i]) != coduo_crt_toupper((int32_t)(signed char)substring[i])) {
                break;
            }
        }
        if (!substring[i]) {
            return string;
        }
        string++;
    }
    return NULL;
}
