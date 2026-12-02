#include "ui_runtime.h"

#include "ui_menu_globals.h"
#include "ui_parse.h"

#include <stdint.h>

/*
 * These complete UI-runtime utility leaves are instruction-identical between
 * the two authoritative Windows module binaries after rebasing:
 *
 *                               cgame          UI
 * Display_KeyBindPending       0x30057010     0x40018b70
 * AdjustFrom640                0x30057210     0x40018d70
 */

qboolean Display_KeyBindPending(void)
{
    return g_waitingForKey;
}

void AdjustFrom640(float *x, float *y, float *width, float *height)
{
    displayContextDef_t *display = DC;

    /* The original store order is alias-visible.  Each multiplication loads
     * two binary32 operands into x87 and stores its result to binary32 before
     * advancing to the next pointer. */
    *x = (float)((long double)*x * (long double)display->xscale);
    *y = (float)((long double)*y * (long double)display->yscale);
    *width = (float)((long double)*width * (long double)display->xscale);
    *height = (float)((long double)*height * (long double)display->yscale);
}
