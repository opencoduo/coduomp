/*
 * Shared source adapters for the Windows floating-point-to-integer
 * compiler lowering used by the recovered multiplayer binaries.
 */
#ifndef CODUO_FP_CONVERSION_H
#define CODUO_FP_CONVERSION_H

#include "compat/coduo_x87_eval.h"
#include <float.h>
#include <stdint.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#define CODUO_FP_ALWAYS_INLINE __attribute__((always_inline)) inline
#else
#define CODUO_FP_ALWAYS_INLINE inline
#endif

/*
 * NOT_FROM_ORIGINAL_SOURCE: shared expression of the final integer result
 * produced by the original compiler conversions. The result is the
 * low dword of MSVC `_ftol2`'s signed-qword result; its masked invalid result
 * is INT64_MIN and therefore has a zero low dword. Ordered range comparisons
 * also reject NaNs and infinities.
 *
 * CALL-SITE VERIFICATION REQUIRED: choosing one of these adapters proves only
 * the final conversion width and invalid-result bits. Every caller must still
 * be checked against its own machine code for the operand's original load
 * width, intervening float/double spills and reloads, x87 precision policy,
 * literal widths, and the complete arithmetic operation graph. In particular,
 * passing a value through the binary64 adapter or adding a binary32 cast can
 * round a live x87 expression and change behavior before this conversion.
 */
static CODUO_FP_ALWAYS_INLINE int32_t
coduo_fp_to_i32_extended(WIDE_FLOAT value)
{
    uint32_t lowBits = 0;
    int32_t result;

    /* The byte-identical Windows helper first performs a nearest-mode
     * signed-qword FISTP (uo_game_mp_x86.dll 0x20069c5b) and only then corrects
     * the finite result toward zero. At +2^63-0.5 that first step is already
     * integer-indefinite, so its low dword is zero rather than -1. The nearest
     * result at -2^63+0.5 is INT64_MIN too, and the original returns that value
     * before applying its residual correction. */
    if (value > -9223372036854775808.0L + 0.5L && value < 9223372036854775808.0L - 0.5L) {
        lowBits = (uint32_t)(uint64_t)(int64_t)value;
    }
    memcpy(&result, &lowBits, sizeof(result));
    return result;
}

/*
 * NOT_FROM_ORIGINAL_SOURCE: binary64-input companion. The volatile automatic
 * object preserves a proved m64/ABI rounding boundary even when this adapter
 * is inlined into an x87 build that otherwise retains excess precision.
 */
static CODUO_FP_ALWAYS_INLINE int32_t
coduo_fp_to_i32_f64(double value)
{
    volatile double roundedValue = value;
    return coduo_fp_to_i32_extended((WIDE_FLOAT)roundedValue);
}

/* NOT_FROM_ORIGINAL_SOURCE: unsigned low-dword view of the same conversion. */
static CODUO_FP_ALWAYS_INLINE uint32_t
coduo_fp_to_u32_extended(WIDE_FLOAT value)
{
    return (uint32_t)coduo_fp_to_i32_extended(value);
}

/* NOT_FROM_ORIGINAL_SOURCE: low-byte view used by original AL consumers. */
static CODUO_FP_ALWAYS_INLINE uint8_t
coduo_fp_to_u8_extended(WIDE_FLOAT value)
{
    return (uint8_t)coduo_fp_to_i32_extended(value);
}

/*
 * NOT_FROM_ORIGINAL_SOURCE: portable expression of the original x87
 * `FISTP m32` conversion under the process's round-to-nearest control word.
 *
 * Contract, identical on every supported host and independent of the host's
 * floating-point environment, libm, and integer conversion behavior:
 *   - the exact input value at the width it is passed (binary32, binary64,
 *     or the host's long double) is rounded to the nearest integer, with ties
 *     going to the even integer;
 *   - a NaN, an infinity, or a rounded value outside the signed 32-bit range
 *     produces the masked x87 integer-indefinite result, INT32_MIN.
 * The conversions decode the IEEE representation and round with integer
 * operations only; they perform no floating-point arithmetic. Callers keep
 * any original bias addition and float or double store before this point,
 * and byte destinations take the low byte of the returned int32_t. The long
 * double entry is exact for the width the host provides; it does not widen a
 * binary64 long double to the x87 80-bit format.
 */
#if FLT_RADIX != 2 || FLT_MANT_DIG != 24 || DBL_MANT_DIG != 53
#error "coduo_fp_round_to_i32 requires IEEE binary32 and binary64 types"
#endif
#if defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
    __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "coduo_fp_round_to_i32 decodes little-endian long double layouts"
#endif

#define CODUO_FP_ROUND_INVALID_I32 INT32_MIN
#define CODUO_FP_ROUND_SIGNIFICAND_TOP_BIT 63
#define CODUO_FP_ROUND_I32_MAGNITUDE_LIMIT UINT64_C(0x80000000)

/*
 * NOT_FROM_ORIGINAL_SOURCE: shared rounding core. The value is
 * significand * 2^(exponent - 63), where bit 63 of the significand is set;
 * a nonzero `sticky` records discarded bits strictly below bit 0.
 */
static CODUO_FP_ALWAYS_INLINE int32_t
coduo_fp_round_normal_to_i32(int negative, int32_t exponent,
                             uint64_t significand, int sticky)
{
    uint64_t magnitude;
    uint64_t remainder;
    uint64_t half;
    int32_t shift;

    if (exponent >= 32)
        return CODUO_FP_ROUND_INVALID_I32; /* |value| >= 2^32 */
    if (exponent < -1)
        return 0; /* |value| < 0.5 */

    shift = CODUO_FP_ROUND_SIGNIFICAND_TOP_BIT - exponent; /* 32..64 */
    half = UINT64_C(1) << (shift - 1);
    if (shift == 64) {
        magnitude = 0;
        remainder = significand;
    } else {
        magnitude = significand >> shift;
        remainder = significand & ((UINT64_C(1) << shift) - 1);
    }
    if (remainder > half ||
        (remainder == half && (sticky != 0 || (magnitude & 1) != 0))) {
        ++magnitude;
    }

    if (negative != 0) {
        if (magnitude > CODUO_FP_ROUND_I32_MAGNITUDE_LIMIT)
            return CODUO_FP_ROUND_INVALID_I32;
        return (int32_t)-(int64_t)magnitude;
    }
    if (magnitude >= CODUO_FP_ROUND_I32_MAGNITUDE_LIMIT)
        return CODUO_FP_ROUND_INVALID_I32;
    return (int32_t)magnitude;
}

/* NOT_FROM_ORIGINAL_SOURCE: binary32 entry for original `FLD m32; FISTP m32`. */
static CODUO_FP_ALWAYS_INLINE int32_t
coduo_fp_round_to_i32_f32(float value)
{
    uint32_t bits;
    uint32_t biasedExponent;

    memcpy(&bits, &value, sizeof(bits));
    biasedExponent = (bits >> 23) & UINT32_C(0xff);
    if (biasedExponent == UINT32_C(0xff))
        return CODUO_FP_ROUND_INVALID_I32; /* infinity or NaN */
    if (biasedExponent == 0)
        return 0; /* zero or subnormal */
    return coduo_fp_round_normal_to_i32(
        (int)(bits >> 31), (int32_t)biasedExponent - 127,
        (uint64_t)((bits & UINT32_C(0x7fffff)) | UINT32_C(0x800000)) << 40,
        0);
}

/* NOT_FROM_ORIGINAL_SOURCE: binary64 entry, used where the original operand
 * is a binary64 value or a binary32 value plus a binary64 bias. */
static CODUO_FP_ALWAYS_INLINE int32_t
coduo_fp_round_to_i32_f64(double value)
{
    uint64_t bits;
    uint32_t biasedExponent;

    memcpy(&bits, &value, sizeof(bits));
    biasedExponent = (uint32_t)(bits >> 52) & UINT32_C(0x7ff);
    if (biasedExponent == UINT32_C(0x7ff))
        return CODUO_FP_ROUND_INVALID_I32; /* infinity or NaN */
    if (biasedExponent == 0)
        return 0; /* zero or subnormal */
    return coduo_fp_round_normal_to_i32(
        (int)(bits >> 63), (int32_t)biasedExponent - 1023,
        ((bits & UINT64_C(0xfffffffffffff)) | UINT64_C(0x10000000000000))
            << 11,
        0);
}

/* NOT_FROM_ORIGINAL_SOURCE: host long double entry for extended x87
 * intermediates. It decodes the host's own long double format exactly:
 * binary64, the x87 80-bit format, or binary128. */
static CODUO_FP_ALWAYS_INLINE int32_t
coduo_fp_round_to_i32_extended(long double value)
{
#if LDBL_MANT_DIG == DBL_MANT_DIG
    return coduo_fp_round_to_i32_f64((double)value);
#elif LDBL_MANT_DIG == 64
    const unsigned char *bytes = (const unsigned char *)&value;
    uint64_t significand;
    uint16_t signExponent;
    uint32_t biasedExponent;

    memcpy(&significand, bytes, sizeof(significand));
    memcpy(&signExponent, bytes + sizeof(significand), sizeof(signExponent));
    biasedExponent = signExponent & UINT32_C(0x7fff);
    if (biasedExponent == UINT32_C(0x7fff))
        return CODUO_FP_ROUND_INVALID_I32; /* infinity, NaN, pseudo-forms */
    if (biasedExponent == 0)
        return 0; /* zero, denormal, or pseudo-denormal */
    if ((significand >> CODUO_FP_ROUND_SIGNIFICAND_TOP_BIT) == 0)
        return CODUO_FP_ROUND_INVALID_I32; /* unnormal: invalid operand */
    return coduo_fp_round_normal_to_i32(
        signExponent >> 15, (int32_t)biasedExponent - 16383, significand, 0);
#elif LDBL_MANT_DIG == 113
    const unsigned char *bytes = (const unsigned char *)&value;
    uint64_t low;
    uint64_t high;
    uint32_t biasedExponent;

    memcpy(&low, bytes, sizeof(low));
    memcpy(&high, bytes + sizeof(low), sizeof(high));
    biasedExponent = (uint32_t)(high >> 48) & UINT32_C(0x7fff);
    if (biasedExponent == UINT32_C(0x7fff))
        return CODUO_FP_ROUND_INVALID_I32; /* infinity or NaN */
    if (biasedExponent == 0)
        return 0; /* zero or subnormal */
    return coduo_fp_round_normal_to_i32(
        (int)(high >> 63), (int32_t)biasedExponent - 16383,
        (UINT64_C(1) << CODUO_FP_ROUND_SIGNIFICAND_TOP_BIT) |
            ((high & UINT64_C(0xffffffffffff)) << 15) | (low >> 49),
        (low & ((UINT64_C(1) << 49) - 1)) != 0);
#else
#error "coduo_fp_round_to_i32_extended: unsupported long double format"
#endif
}

#undef CODUO_FP_ALWAYS_INLINE

#endif
