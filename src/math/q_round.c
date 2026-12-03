#include "q_math.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_native_x87.h"

#include <limits.h>
#include <math.h>

/* Source: CoDUOMP.exe 0x00408e90..0x00408eb0.
 * Evidence: the exact qword at 0x005b9d00 is 2^-30. The x87 body adds that
 * binary64 bias to the binary32 input and converts with FISTP under the
 * process round-to-nearest policy. Name: exact Mac client symbol FastRound. */
int32_t FastRound(float value)
{
    /* NaN or an out-of-range sum produces the masked FISTP result INT32_MIN;
     * the portable conversion keeps that and nearest-even on every host. */
    return coduo_fp_round_to_i32_f64((double)value + 0x1p-30);
}
