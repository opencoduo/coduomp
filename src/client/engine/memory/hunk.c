#include "qcommon/hunk.h"

/* Quake 3 hunk sides and total size. CoDUOMP.exe keeps the total at
 * 0x0096786c, the high side at 0x00967874 and the low side at 0x0096788c. */
hunkUsed_t hunk_low, hunk_high;
size_t s_hunkTotal;

/* Original aligned hunk base at 0x0389fd18 and unaligned allocation owner at
 * 0x0389fd1c. */
uint8_t *hunk_data;
uint8_t *hunk_allocData;
