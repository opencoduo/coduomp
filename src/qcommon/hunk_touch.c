#include "hunk.h"

#include <stdint.h>

enum {
    HUNK_TOUCH_WORD_SHIFT = 2,
    HUNK_TOUCH_WORD_STRIDE = 64
};

int32_t Sys_Milliseconds(void);
void Com_Printf(const char *format, ...);

/*
 * CoDUOMP.exe 0x004356a0 and coduo_lnxded 0x0806bcbf retain the same two
 * pretouch loops and final diagnostic.  Arithmetic which the i386 bodies
 * perform in dwords is expressed through uint32_t so native builds retain
 * the original wrapping checksum and millisecond subtraction.
 */
void Com_TouchMemory(void)
{
    uint32_t start, end;
    size_t i, j;
    uint32_t sum;

    start = (uint32_t)Sys_Milliseconds();

    sum = 0;

    j = hunk_low.permanent >> HUNK_TOUCH_WORD_SHIFT;
    for (i = 0; i < j; i += HUNK_TOUCH_WORD_STRIDE) {
        sum += (uint32_t)((const int32_t *)hunk_data)[i];
    }

    i = (s_hunkTotal - hunk_high.permanent) >> HUNK_TOUCH_WORD_SHIFT;
    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    j = hunk_high.permanent >> HUNK_TOUCH_WORD_SHIFT;
    for (; i < j; i += HUNK_TOUCH_WORD_STRIDE) {
        sum += (uint32_t)((const int32_t *)hunk_data)[i];
    }

    end = (uint32_t)Sys_Milliseconds();

    Com_Printf("Com_TouchMemory: %i msec. Using sum: %d\n", (int32_t)(end - start), (int32_t)sum);
}
