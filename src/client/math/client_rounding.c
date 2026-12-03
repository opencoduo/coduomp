#include "client_math.h"
#include "compat/coduo_fp_conversion.h"


#include <limits.h>
#include <math.h>
#include <stdint.h>

/*
 * The Windows cgame body at 0x3003b4b0 and UI body at 0x40011850 are
 * instruction-identical after rebasing.  Both load the binary64 constant
 * 0x3fdfffffff000000, subtract it from the binary32 argument in x87, and use
 * the active round-to-nearest FISTP conversion without an intervening store.
 */
int32_t Script_BiasedRoundToInt(float value)
{
    static const double bias = 0.499999999068677425384521484375;

    /* Masked x87 FISTP returns the signed indefinite value for NaN and
     * out-of-range inputs; the portable conversion rounds the extended
     * difference to nearest even and keeps that result on every host. */
    return coduo_fp_round_to_i32_extended((long double)value - (long double)bias);
}
