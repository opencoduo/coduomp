/* NOT_FROM_ORIGINAL_SOURCE: shared native arithmetic cores for extended
 * source expressions. These adapters preserve the documented operation and
 * rounding boundaries. Power uses the shared CRT dispatch and table provider;
 * other unsupported domains use platform math. There is no software x87 backend. */
#ifndef CODUO_WIDE_MATH_H
#define CODUO_WIDE_MATH_H

#include "compat/coduo_x87_eval.h"
#include <math.h>
#include "compat/coduo_x87_math_ops.h"
#include "compat/crt/pow_compat.h"

#if CODUO_X87_MATH_AVAILABLE

#define CODUOMP_X87_TRIG_LIMIT 0x1p63L
#define CODUOMP_X87_PRECISION_MASK 0x0300u
#define CODUOMP_X87_NEAREST_MASKED 0x007fu

/* NOT_FROM_ORIGINAL_SOURCE: classification without an SDK binary64 narrowing. */
static CODUO_MATH_INLINE int coduomp_math_finitel(WIDE_FLOAT value)
{
    return value <= CODUO_MATH_LDBL_MAX && value >= -CODUO_MATH_LDBL_MAX;
}

/* NOT_FROM_ORIGINAL_SOURCE: preserve an extended sine operand and result.
 * FSIN leaves |x| >= 2^63 unchanged; use platform range reduction there. */
static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_sinl(WIDE_FLOAT value)
{
    if (value > -CODUOMP_X87_TRIG_LIMIT && value < CODUOMP_X87_TRIG_LIMIT)
        return coduomp_x87_sin(value);
    return (WIDE_FLOAT)sin((double)value);
}

/* NOT_FROM_ORIGINAL_SOURCE: extended cosine with the same hardware range. */
static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_cosl(WIDE_FLOAT value)
{
    if (value > -CODUOMP_X87_TRIG_LIMIT && value < CODUOMP_X87_TRIG_LIMIT)
        return coduomp_x87_cos(value);
    return (WIDE_FLOAT)cos((double)value);
}

/* NOT_FROM_ORIGINAL_SOURCE: the CRT core factors (1+x)*(1-x), not 1-x*x.
 * Keep arithmetic in C and the raw result without a binary64 return store. */
static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_asinl(WIDE_FLOAT value)
{
    if (value >= -1.0L && value <= 1.0L) {
        const WIDE_FLOAT root = coduomp_x87_sqrt((1.0L + value) * (1.0L - value));
        return coduomp_x87_atan2(value, root);
    }
    return (WIDE_FLOAT)asin((double)value);
}

/* NOT_FROM_ORIGINAL_SOURCE: the same CRT core with reversed FPATAN operands. */
static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_acosl(WIDE_FLOAT value)
{
    if (value >= -1.0L && value <= 1.0L) {
        const WIDE_FLOAT root = coduomp_x87_sqrt((1.0L + value) * (1.0L - value));
        return coduomp_x87_atan2(root, value);
    }
    return (WIDE_FLOAT)acos((double)value);
}

/* NOT_FROM_ORIGINAL_SOURCE: retain the hardware square-root result. */
static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_sqrtl(WIDE_FLOAT value)
{
    return coduomp_x87_sqrt(value);
}

/* NOT_FROM_ORIGINAL_SOURCE: the inlined water logarithm loads LN2 then FYL2X.
 * No double call boundary or CRT control-word change occurs at this site. */
static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_logl(WIDE_FLOAT value)
{
    if (value > 0.0L && coduomp_math_finitel(value))
        return coduomp_x87_log2_product(coduomp_x87_ln2(), value);
    return (WIDE_FLOAT)log((double)value);
}

/* NOT_FROM_ORIGINAL_SOURCE: shared finite exponent core. FRNDINT follows the
 * active rounding mode; the remainder is in [-1,1], F2XM1's input interval.
 * FSCALE avoids narrowing the integer part to a C integer or multiplying by
 * an intermediate power of two that could overflow independently. */
static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_exp2l_finite(WIDE_FLOAT value)
{
    const WIDE_FLOAT integer = coduomp_x87_round(value);
    const WIDE_FLOAT fraction = value - integer;
    const WIDE_FLOAT significand = coduomp_x87_exp2m1(fraction) + 1.0L;
    return coduomp_x87_scale(significand, integer);
}

/* NOT_FROM_ORIGINAL_SOURCE: the inlined water exponential multiplies by the
 * hardware LOG2E constant before the shared exponent core. */
static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_expl(WIDE_FLOAT value)
{
    if (coduomp_math_finitel(value)) {
        const WIDE_FLOAT exponent = value * coduomp_x87_log2e();
        if (coduomp_math_finitel(exponent))
            return coduomp_math_exp2l_finite(exponent);
    }
    return (WIDE_FLOAT)exp((double)value);
}
#else

/* NOT_FROM_ORIGINAL_SOURCE: platform fallbacks when native x87 is unavailable.
 * Microsoft has no extended long-double CRT ABI; binary64 is intentional.
 * These rendering fallbacks prioritize native platform speed over emulation. */
#define CODUOMP_PLATFORM_UNARY(name) \
    static CODUO_MATH_INLINE WIDE_FLOAT coduomp_math_##name##l(WIDE_FLOAT value) \
    { return (WIDE_FLOAT)name((double)value); }

CODUOMP_PLATFORM_UNARY(sin)
CODUOMP_PLATFORM_UNARY(cos)
CODUOMP_PLATFORM_UNARY(asin)
CODUOMP_PLATFORM_UNARY(acos)
CODUOMP_PLATFORM_UNARY(sqrt)
CODUOMP_PLATFORM_UNARY(log)
CODUOMP_PLATFORM_UNARY(exp)
#undef CODUOMP_PLATFORM_UNARY
#endif
#endif
