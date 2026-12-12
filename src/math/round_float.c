#include "q_math.h"
#include "compat/crt/pow_compat.h"
#include "compat/crt/modf_compat.h"

/*
 * The complete fixed-decimal rounding body is retained in every authoritative
 * Windows component and both Linux server components:
 *
 *   CoDUOMP.exe                 0x00434f00
 *   uo_cgame_mp_x86.dll        0x3004d060
 *   uo_ui_mp_x86.dll           0x40005070
 *   uo_game_mp_x86.dll         0x2001a0b0
 *   coduo_lnxded               0x0806b2e2
 *   game.mp.uo.i386.so         RVA 0x0003f200
 *
 * The four Windows bodies are instruction-identical apart from call and data
 * relocations.  Both Linux bodies use the same arithmetic and store graph:
 * convert decimals to binary64, scale by pow(10), store the product to
 * binary64, split it with modf, adjust the binary64 whole part by one at the
 * two half thresholds, then multiply by pow(0.1) and narrow once to binary32.
 * Native x87 builds inherit the Windows process precision control; wide C
 * intermediates preserve the two multiplies until their explicit stores.
 *
 * Linux game exports the canonical RoundFloat name.  The supporting Mac
 * engine instead exports round_decimal for the engine copy; that is a naming
 * difference only, so the shared reconstruction uses RoundFloat throughout.
 */
float RoundFloat(float value, int32_t decimals)
{
    const double exponent = (double)decimals;
    double scaled;
    double whole;
    double fraction;

    scaled = (double)(coduomp_math_powl(10.0, exponent) * (WIDE_FLOAT)value);
    fraction = coduomp_crt_modf(scaled, &whole);

    if (fraction >= 0.5) {
        whole += 1.0;
    } else if (fraction <= -0.5) {
        whole -= 1.0;
    }

    return (float)(coduomp_math_powl(0.1, exponent) * (WIDE_FLOAT)whole);
}
