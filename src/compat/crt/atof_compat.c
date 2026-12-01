#include "compat/crt/msvc_compat.h"
#include "compat/crt/scan_compat.h"
#include "compat/coduo_int32_bits.h"

#include <string.h>

/* Windows C-locale decimal conversions. Function RVAs identify the
 * game module's CRT copy. Parsing never delegates to the host CRT or x87 emulation. */
enum {
    CODUO_CRT_DECIMAL_LIMBS = 5,
    CODUO_CRT_PRODUCT_LIMBS = 6,
    CODUO_CRT_LIMB_BITS = 16,
    CODUO_CRT_EXTENDED_BIAS = 16383,
    CODUO_CRT_EXTENDED_INFINITY = 32767,
    CODUO_CRT_PRODUCT_OVERFLOW_SUM = 49149,
    CODUO_CRT_PRODUCT_UNDERFLOW_SUM = 16319,
    CODUO_CRT_POWER_GROUP_BITS = 3,
    CODUO_CRT_POWER_GROUP_SIZE = 7
};

/* An 80-bit integer significand and a separate biased exponent. This is the
 * decimal converter's working format, not the host long-double format. */
typedef struct {
    uint16_t significand[CODUO_CRT_DECIMAL_LIMBS];
    uint16_t exponent;
} coduo_crt_decimal80_t;

/* NOT_FROM_ORIGINAL_SOURCE: unsigned limb arithmetic shared by normalization
 * and the decimal power multiplication. Limbs run from least to most significant. */
static void coduo_crt_shift_limbs_left(uint16_t *limbs, size_t count)
{
    uint32_t carry = 0;
    for (size_t i = 0; i < count; ++i) {
        uint32_t value = ((uint32_t)limbs[i] << 1) | carry;
        limbs[i] = (uint16_t)value;
        carry = value >> CODUO_CRT_LIMB_BITS;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: bounded unsigned shift used for gradual underflow. */
static void coduo_crt_shift_limbs_right(uint16_t *limbs, size_t count)
{
    uint16_t carry = 0;
    while (count != 0) {
        --count;
        uint16_t next = (uint16_t)(limbs[count] << (CODUO_CRT_LIMB_BITS - 1));
        limbs[count] = (uint16_t)((limbs[count] >> 1) | carry);
        carry = next;
    }
}

/* RVA 0x6788a: decimal digits are accumulated as an integer, then normalized with bit 79
 * explicit. The parser supplies at most 24 digits and a nonzero value. */
static coduo_crt_decimal80_t coduo_crt_digits_to_decimal80(const unsigned char *digits, size_t count)
{
    coduo_crt_decimal80_t value = {{0}, CODUO_CRT_EXTENDED_BIAS + CODUO_CRT_DECIMAL_LIMBS * CODUO_CRT_LIMB_BITS - 1};
    for (size_t digit = 0; digit < count; ++digit) {
        uint32_t carry = digits[digit];
        for (size_t i = 0; i < CODUO_CRT_DECIMAL_LIMBS; ++i) {
            uint32_t lane = (uint32_t)value.significand[i] * 10u + carry;
            value.significand[i] = (uint16_t)lane;
            carry = lane >> CODUO_CRT_LIMB_BITS;
        }
    }
    while ((value.significand[CODUO_CRT_DECIMAL_LIMBS - 1] & 0x8000u) == 0) {
        coduo_crt_shift_limbs_left(value.significand, CODUO_CRT_DECIMAL_LIMBS);
        --value.exponent;
    }
    return value;
}

/* RVA 0x67968: multiply the parser's nonnegative working values. The CRT accumulates only
 * product diagonals 4 through 8, then rounds the remaining 80 bits to nearest,
 * ties to even. Carries from the omitted low diagonals are deliberately absent. */
static void coduo_crt_multiply_decimal80(coduo_crt_decimal80_t *value, const coduo_crt_decimal80_t *factor)
{
    uint16_t product[CODUO_CRT_PRODUCT_LIMBS] = {0};
    int exponent = value->exponent + factor->exponent;

    if (value->exponent >= CODUO_CRT_EXTENDED_INFINITY || factor->exponent >= CODUO_CRT_EXTENDED_INFINITY || exponent > CODUO_CRT_PRODUCT_OVERFLOW_SUM) {
        *value = (coduo_crt_decimal80_t){{0, 0, 0, 0, 0x8000}, CODUO_CRT_EXTENDED_INFINITY};
        return;
    }
    if (exponent <= CODUO_CRT_PRODUCT_UNDERFLOW_SUM) {
        *value = (coduo_crt_decimal80_t){{0}, 0};
        return;
    }
    if (value->exponent == 0) {
        ++exponent;
        uint16_t nonzero = 0;
        for (size_t i = 0; i < CODUO_CRT_DECIMAL_LIMBS; ++i)
            nonzero |= value->significand[i];
        if (nonzero == 0)
            return;
    }
    if (factor->exponent == 0)
        ++exponent;

    for (size_t diagonal = CODUO_CRT_DECIMAL_LIMBS - 1; diagonal < 2 * CODUO_CRT_DECIMAL_LIMBS - 1; ++diagonal) {
        size_t lane = diagonal - (CODUO_CRT_DECIMAL_LIMBS - 1);
        for (size_t i = lane; i < CODUO_CRT_DECIMAL_LIMBS; ++i) {
            size_t j = diagonal - i;
            uint32_t term = (uint32_t)value->significand[i] * factor->significand[j];
            uint32_t previous = (uint32_t)product[lane] | ((uint32_t)product[lane + 1] << CODUO_CRT_LIMB_BITS);
            uint32_t sum = previous + term;
            product[lane] = (uint16_t)sum;
            product[lane + 1] = (uint16_t)(sum >> CODUO_CRT_LIMB_BITS);
            /* The last diagonal cannot carry: the complete retained product
             * is strictly smaller than 2^96 for two 80-bit significands. */
            if (sum < previous)
                ++product[lane + 2];
        }
    }
    exponent -= CODUO_CRT_EXTENDED_BIAS - 1;
    while (exponent > 0 && (product[CODUO_CRT_PRODUCT_LIMBS - 1] & 0x8000u) == 0) {
        coduo_crt_shift_limbs_left(product, CODUO_CRT_PRODUCT_LIMBS);
        --exponent;
    }
    if (exponent <= 0) {
        --exponent;
        uint16_t sticky = 0;
        while (exponent < 0) {
            sticky |= product[0] & 1u;
            coduo_crt_shift_limbs_right(product, CODUO_CRT_PRODUCT_LIMBS);
            ++exponent;
        }
        product[0] |= sticky;
    }
    if (product[0] > 0x8000u || (product[0] == 0x8000u && (product[1] & 1u) != 0)) {
        size_t lane = 1;
        while (lane < CODUO_CRT_PRODUCT_LIMBS && ++product[lane] == 0)
            ++lane;
        if (lane == CODUO_CRT_PRODUCT_LIMBS) {
            product[CODUO_CRT_PRODUCT_LIMBS - 1] = 0x8000;
            ++exponent;
        }
    }
    if (exponent >= CODUO_CRT_EXTENDED_INFINITY) {
        *value = (coduo_crt_decimal80_t){{0, 0, 0, 0, 0x8000}, CODUO_CRT_EXTENDED_INFINITY};
        return;
    }
    for (size_t i = 0; i < CODUO_CRT_DECIMAL_LIMBS; ++i)
        value->significand[i] = product[i + 1];
    value->exponent = (uint16_t)exponent;
}

/* Powers 10^(d * 8^group), d=1..7, through the final 10^4096 entry. */
static const coduo_crt_decimal80_t coduo_crt_positive_powers[] = {
    {{0x0000, 0x0000, 0x0000, 0x0000, 0xa000}, 0x4002},
    {{0x0000, 0x0000, 0x0000, 0x0000, 0xc800}, 0x4005},
    {{0x0000, 0x0000, 0x0000, 0x0000, 0xfa00}, 0x4008},
    {{0x0000, 0x0000, 0x0000, 0x0000, 0x9c40}, 0x400c},
    {{0x0000, 0x0000, 0x0000, 0x0000, 0xc350}, 0x400f},
    {{0x0000, 0x0000, 0x0000, 0x0000, 0xf424}, 0x4012},
    {{0x0000, 0x0000, 0x0000, 0x8000, 0x9896}, 0x4016},
    {{0x0000, 0x0000, 0x0000, 0x2000, 0xbebc}, 0x4019},
    {{0x0000, 0x0000, 0x0400, 0xc9bf, 0x8e1b}, 0x4034},
    {{0x0000, 0xa100, 0xcced, 0x1bce, 0xd3c2}, 0x404e},
    {{0xf020, 0xb59e, 0x2b70, 0xada8, 0x9dc5}, 0x4069},
    {{0x5dd0, 0x25fd, 0x1ae5, 0x4f8e, 0xeb19}, 0x4083},
    {{0x9671, 0x95d7, 0x0e43, 0x8d05, 0xaf29}, 0x409e},
    {{0xbff9, 0x44a0, 0x81ed, 0x8f12, 0x8281}, 0x40b9},
    {{0x3cbf, 0xa6d5, 0xffcf, 0x1f49, 0xc278}, 0x40d3},
    {{0xc66f, 0x8ce0, 0x80e9, 0x47c9, 0x93ba}, 0x41a8},
    {{0x85bc, 0x556b, 0x3927, 0xf78d, 0xe070}, 0x427c},
    {{0xddbc, 0xde8e, 0x9df9, 0xebfb, 0xaa7e}, 0x4351},
    {{0xe6a1, 0xe376, 0xf2cc, 0x2f29, 0x8184}, 0x4426},
    {{0x1028, 0xaa17, 0xaef8, 0xe310, 0xc4c5}, 0x44fa},
    {{0xa7eb, 0xf3d4, 0xebf7, 0x4ae1, 0x957a}, 0x45cf},
    {{0xcc65, 0x91c7, 0xa60e, 0xa0ae, 0xe319}, 0x46a3},
    {{0x650d, 0x0c17, 0x8175, 0x7586, 0xc976}, 0x4d48},
    {{0x4258, 0xa7e4, 0x3993, 0x353b, 0xb2b8}, 0x53ed},
    {{0xa74d, 0x5de5, 0xc53d, 0x3b5d, 0x9e8b}, 0x5a92},
    {{0x5dff, 0xf0a6, 0x20a1, 0x54c0, 0x8ca5}, 0x6137},
    {{0xfdd1, 0x5a8b, 0xd88b, 0x5d25, 0xf989}, 0x67db},
    {{0x95aa, 0xf3f8, 0xbf27, 0xc8a2, 0xdd5d}, 0x6e80},
    {{0xc94c, 0x979b, 0x8a20, 0x5202, 0xc460}, 0x7525},
};

static const coduo_crt_decimal80_t coduo_crt_negative_powers[] = {
    {{0xcccd, 0xcccd, 0xcccc, 0xcccc, 0xcccc}, 0x3ffb},
    {{0x3d71, 0xd70a, 0x70a3, 0x0a3d, 0xa3d7}, 0x3ff8},
    {{0x645a, 0xdf3b, 0x8d4f, 0x6e97, 0x8312}, 0x3ff5},
    {{0xd3c3, 0x652c, 0xe219, 0x1758, 0xd1b7}, 0x3ff1},
    {{0x0fd0, 0x8423, 0x1b47, 0xac47, 0xa7c5}, 0x3fee},
    {{0xa640, 0x69b6, 0xaf6c, 0xbd05, 0x8637}, 0x3feb},
    {{0x3d33, 0x42bc, 0xe57a, 0x94d5, 0xd6bf}, 0x3fe7},
    {{0xfdc2, 0xcefd, 0x8461, 0x7711, 0xabcc}, 0x3fe4},
    {{0x4c2f, 0xe15b, 0xc44d, 0x94be, 0xe695}, 0x3fc9},
    {{0xc492, 0x3b53, 0x4475, 0x14cd, 0x9abe}, 0x3faf},
    {{0x67de, 0x94ba, 0x4539, 0x1ead, 0xcfb1}, 0x3f94},
    {{0x2324, 0xe2c6, 0xbabc, 0x313b, 0x8b61}, 0x3f7a},
    {{0x5561, 0xc159, 0xb17e, 0x7c53, 0xbb12}, 0x3f5f},
    {{0xeed7, 0x8d2f, 0xbe06, 0x8592, 0xfb15}, 0x3f44},
    {{0x3f24, 0xe9a5, 0xa539, 0xea27, 0xa87f}, 0x3f2a},
    {{0xac7d, 0xe4a1, 0x64bc, 0x467c, 0xddd0}, 0x3e55},
    {{0x7b63, 0xcc06, 0x5423, 0x8377, 0x91ff}, 0x3d81},
    {{0xfa91, 0x193a, 0x637a, 0x4325, 0xc031}, 0x3cac},
    {{0x8921, 0x38d1, 0x4782, 0xb897, 0xfd00}, 0x3bd7},
    {{0x88dc, 0x0858, 0xb11b, 0xe3e8, 0xa686}, 0x3b03},
    {{0x84c6, 0x4245, 0xb607, 0x7599, 0xdb37}, 0x3a2e},
    {{0x7133, 0xd21c, 0xdb23, 0xee32, 0x9049}, 0x395a},
    {{0x87a6, 0xc0be, 0xda57, 0x82a5, 0xa2a6}, 0x32b5},
    {{0x68e2, 0x11b2, 0x52a7, 0x449f, 0xb759}, 0x2c10},
    {{0x4925, 0x2de4, 0x3436, 0x534f, 0xceae}, 0x256b},
    {{0x598f, 0xa404, 0xdec0, 0x7dc2, 0xe8fb}, 0x1ec6},
    {{0xe79e, 0x5a88, 0x9157, 0xbf3c, 0x8350}, 0x1822},
    {{0x4b4e, 0x6265, 0x83fd, 0xaf8f, 0x9406}, 0x117d},
    {{0x2de4, 0x9fde, 0xd2ce, 0x04c8, 0xa6dd}, 0x0ad8},
};

/* RVA 0x67b9a: apply decimal powers in increasing octal groups. Before the first multiply,
 * atof discards the low extension word. Power-table entries whose extension
 * is at least halfway have their next 32-bit lane decremented before use. */
static void coduo_crt_scale_decimal80(coduo_crt_decimal80_t *value, int exponent)
{
    const coduo_crt_decimal80_t *powers = coduo_crt_positive_powers;
    if (exponent == 0)
        return;
    if (exponent < 0) {
        exponent = -exponent;
        powers = coduo_crt_negative_powers;
    }
    value->significand[0] = 0;
    size_t group = 0;
    while (exponent != 0) {
        unsigned digit = (unsigned)exponent & CODUO_CRT_POWER_GROUP_SIZE;
        exponent >>= CODUO_CRT_POWER_GROUP_BITS;
        if (digit != 0) {
            coduo_crt_decimal80_t factor = powers[group * CODUO_CRT_POWER_GROUP_SIZE + digit - 1];
            if (factor.significand[0] >= 0x8000u) {
                uint32_t lane = (uint32_t)factor.significand[1] | ((uint32_t)factor.significand[2] << CODUO_CRT_LIMB_BITS);
                --lane;
                factor.significand[1] = (uint16_t)lane;
                factor.significand[2] = (uint16_t)(lane >> CODUO_CRT_LIMB_BITS);
            }
            coduo_crt_multiply_decimal80(value, &factor);
        }
        ++group;
    }
}

enum {
    CODUO_CRT_PARSE_UNDERFLOW = 1,
    CODUO_CRT_PARSE_OVERFLOW = 2,
    CODUO_CRT_PARSE_INVALID = 4,
    CODUO_CRT_DECIMAL_SIGN = 32768,
    CODUO_CRT_DECIMAL_INFINITY_EXPONENT = 32767,
    CODUO_CRT_DECIMAL_DIGITS = 24,
    CODUO_CRT_DECIMAL_BUFFER_DIGITS = 25,
    CODUO_CRT_DECIMAL_EXPONENT_LIMIT = 5200
};

/* NOT_FROM_ORIGINAL_SOURCE: the C-locale atof path of the decimal parser;
 * optional end-pointer and implicit-exponent modes are not exposed. */
static unsigned coduo_crt_parse_decimal80(const char *text, coduo_crt_decimal80_t *out)
{
    const unsigned char *cursor = (const unsigned char *)text;
    unsigned char digits[CODUO_CRT_DECIMAL_BUFFER_DIGITS];
    size_t count = 0;
    uint32_t decimalShift = 0;
    uint16_t sign = 0;
    int haveDigits = 0;
    int explicitExponent = 0;

    *out = (coduo_crt_decimal80_t){0};
    while (*cursor == ' ' || *cursor == '\t' || *cursor == '\n' || *cursor == '\r') {
        ++cursor;
    }
    if (*cursor == '+' || *cursor == '-') {
        if (*cursor == '-') {
            sign = CODUO_CRT_DECIMAL_SIGN;
        }
        ++cursor;
    }

    /* Leading integer zeros do not occupy significant-digit slots. */
    while (*cursor == '0') {
        haveDigits = 1;
        ++cursor;
    }
    while (*cursor >= '0' && *cursor <= '9') {
        haveDigits = 1;
        if (count < sizeof(digits)) {
            digits[count++] = (unsigned char)(*cursor - '0');
        } else {
            ++decimalShift;
        }
        ++cursor;
    }

    if (*cursor == '.') {
        ++cursor;
        if (count == 0) {
            while (*cursor == '0') {
                haveDigits = 1;
                --decimalShift;
                ++cursor;
            }
        }
        while (*cursor >= '0' && *cursor <= '9') {
            haveDigits = 1;
            if (count < sizeof(digits)) {
                digits[count++] = (unsigned char)(*cursor - '0');
                --decimalShift;
            }
            ++cursor;
        }
    }

    out->exponent = sign;
    if (!haveDigits) {
        /* The caller maps this status to positive zero, even after '-'. */
        return CODUO_CRT_PARSE_INVALID;
    }

    if (*cursor == 'e' || *cursor == 'E' || *cursor == 'd' || *cursor == 'D') {
        int exponentSign = 1;
        ++cursor;
        if (*cursor == '+' || *cursor == '-') {
            if (*cursor == '-') {
                exponentSign = -1;
            }
            ++cursor;
        }
        /* A missing exponent digit leaves the mantissa's numeric value intact.
         * The original also rewinds endptr to the marker; atof discards it. */
        while (*cursor >= '0' && *cursor <= '9') {
            if (explicitExponent <= CODUO_CRT_DECIMAL_EXPONENT_LIMIT) {
                explicitExponent = explicitExponent * 10 + (*cursor - '0');
                if (explicitExponent > CODUO_CRT_DECIMAL_EXPONENT_LIMIT) {
                    explicitExponent = CODUO_CRT_DECIMAL_EXPONENT_LIMIT + 1;
                }
            }
            ++cursor;
        }
        explicitExponent *= exponentSign;
    }

    if (count > CODUO_CRT_DECIMAL_DIGITS) {
        /* RVA 0x64417 tests buffer[23], not the discarded buffer[24]. */
        if (digits[CODUO_CRT_DECIMAL_DIGITS - 1] >= 5) {
            ++digits[CODUO_CRT_DECIMAL_DIGITS - 1];
        }
        count = CODUO_CRT_DECIMAL_DIGITS;
        ++decimalShift;
    }
    if (count == 0) {
        return 0;
    }
    while (digits[count - 1] == 0) {
        --count;
        ++decimalShift;
    }

    *out = coduo_crt_digits_to_decimal80(digits, count);
    int32_t exponent = coduo_int32_from_bits(decimalShift + (uint32_t)explicitExponent);
    if (exponent > CODUO_CRT_DECIMAL_EXPONENT_LIMIT) {
        *out = (coduo_crt_decimal80_t){0};
        out->significand[4] = CODUO_CRT_DECIMAL_SIGN;
        out->exponent = CODUO_CRT_DECIMAL_INFINITY_EXPONENT | sign;
        return CODUO_CRT_PARSE_OVERFLOW;
    }
    if (exponent < -CODUO_CRT_DECIMAL_EXPONENT_LIMIT) {
        *out = (coduo_crt_decimal80_t){0};
        out->exponent = sign;
        return CODUO_CRT_PARSE_UNDERFLOW;
    }
    coduo_crt_scale_decimal80(out, exponent);
    out->exponent |= sign;
    return 0;
}

enum {
    CODUO_CRT_BINARY64_CONVERT_OK = 0,
    CODUO_CRT_BINARY64_CONVERT_OVERFLOW = 1,
    CODUO_CRT_BINARY64_CONVERT_UNDERFLOW = 2
};

/* RVA 63e7a: logical right shift of three most-significant-first words.
 * The binary32 and binary64 converters use counts from 0 through 53. */
static void coduo_crt_atof_shift_right96(uint32_t words[3], unsigned count)
{
    const unsigned wholeWords = count / 32;
    const unsigned partialBits = count % 32;
    const uint32_t original[3] = {words[0], words[1], words[2]};

    for (unsigned target = 0; target != 3; ++target) {
        uint32_t value = 0;
        if (target >= wholeWords) {
            const unsigned source = target - wholeWords;
            value = original[source] >> partialBits;
            if (partialBits != 0 && source != 0)
                value |= original[source - 1] << (32 - partialBits);
        }
        words[target] = value;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: specializes RVA 63dc8 and its 63d49/63d7b/677b0
 * dependencies for the binary64 format's fixed precision of 53 bits.
 * Bit 0 in the original helper's indexing is the most significant bit.
 * Increment retained bit 52 only when bit 53 and some lower bit are set.
 * An exact halfway value is therefore left toward zero, not ties-to-even.
 * The guard bit itself is kept here; the final packing shift discards it. */
static int coduo_crt_atof_round53(uint32_t words[3])
{
    const uint32_t guardBit = UINT32_C(1) << 10;
    const uint32_t retainedIncrement = UINT32_C(1) << 11;
    const uint32_t lowerMask = guardBit - 1;
    int carry = 0;

    if ((words[1] & guardBit) != 0 &&
        ((words[1] & lowerMask) != 0 || words[2] != 0)) {
        const uint32_t oldMiddle = words[1];
        words[1] += retainedIncrement;
        if (words[1] < oldMiddle) {
            ++words[0];
            carry = words[0] == 0;
        }
    }
    words[1] &= ~lowerMask;
    words[2] = 0;
    return carry;
}

/* RVA 6404d selects format table 82c40 and calls 63ef5.
 * Format fields are {1024, -1023, 53, 11, 64, 1023}.
 * The result is the exact binary64 representation, independent of host FP.
 * Status 2 includes nonzero subnormals, not just a result rounded to zero. */
static int coduo_crt_atof_decimal80_to_binary64(const coduo_crt_decimal80_t *input, uint64_t *outputBits)
{
    const uint64_t sign = (uint64_t)(input->exponent & UINT16_C(0x8000)) << 48;
    const unsigned biasedExponent = input->exponent & UINT16_C(0x7fff);
    uint32_t words[3] = {
        (uint32_t)input->significand[3] | (uint32_t)input->significand[4] << 16,
        (uint32_t)input->significand[1] | (uint32_t)input->significand[2] << 16,
        (uint32_t)input->significand[0] << 16
    };
    const uint32_t saved[3] = {words[0], words[1], words[2]};
    int exponent = (int)biasedExponent - 16383;

    if (biasedExponent == 0) {
        *outputBits = sign;
        return (words[0] | words[1] | words[2]) == 0
            ? CODUO_CRT_BINARY64_CONVERT_OK
            : CODUO_CRT_BINARY64_CONVERT_UNDERFLOW;
    }

    exponent += coduo_crt_atof_round53(words);
    if (exponent < -1076) {
        *outputBits = sign;
        return CODUO_CRT_BINARY64_CONVERT_UNDERFLOW;
    }
    if (exponent <= -1023) {
        /* 63f95..63fc5 restores the unrounded significand but retains the
         * exponent after the first round's carry. The second carry is ignored.
         * Preserve this dependency and the final 12-bit shift literally. */
        words[0] = saved[0];
        words[1] = saved[1];
        words[2] = saved[2];
        coduo_crt_atof_shift_right96(words, (unsigned)(-1023 - exponent));
        (void)coduo_crt_atof_round53(words);
        coduo_crt_atof_shift_right96(words, 12);
        *outputBits = sign | (uint64_t)words[0] << 32 | words[1];
        return CODUO_CRT_BINARY64_CONVERT_UNDERFLOW;
    }
    if (exponent >= 1024) {
        *outputBits = sign | UINT64_C(0x7ff0000000000000);
        return CODUO_CRT_BINARY64_CONVERT_OVERFLOW;
    }

    words[0] &= UINT32_C(0x7fffffff);
    coduo_crt_atof_shift_right96(words, 11);
    *outputBits = sign | (uint64_t)(exponent + 1023) << 52 |
        (uint64_t)words[0] << 32 | words[1];
    return CODUO_CRT_BINARY64_CONVERT_OK;
}

/* RVA 0x5a08e: C-locale atof. Decimal parsing and binary64 rounding are performed with
 * integer arithmetic. Loading the completed representation supplies the normal
 * double return convention without depending on the host decimal parser. */
double coduo_crt_atof(const char *string)
{
    coduo_crt_decimal80_t decimal;
    uint64_t bits = 0;
    double result;

    while (*string == ' ' || (*string >= '\t' && *string <= '\r'))
        ++string;
    if ((coduo_crt_parse_decimal80(string, &decimal) & CODUO_CRT_PARSE_INVALID) == 0)
        (void)coduo_crt_atof_decimal80_to_binary64(&decimal, &bits);
    /* This constructs a double from its encoded IEEE representation. */
    memcpy(&result, &bits, sizeof(result));
    return result;
}

enum {
    CODUO_CRT_OUTPUT_DIGITS = 17,
    CODUO_CRT_OUTPUT_BUFFER = 24,
    CODUO_CRT_OUTPUT_WORD_BITS = 32,
    CODUO_CRT_OUTPUT_ALIGN_SHIFT = 8,
    CODUO_CRT_OUTPUT_DIGIT_SHIFT = 24,
    CODUO_CRT_OUTPUT_FRACTION_EXPONENT = 16382,
    CODUO_CRT_OUTPUT_BINARY64_BIAS_ADJUST = 15360,
    CODUO_CRT_OUTPUT_ESTIMATE_EXPONENT_FACTOR = 19728,
    CODUO_CRT_OUTPUT_ESTIMATE_BYTE_FACTOR = 77,
    CODUO_CRT_OUTPUT_ESTIMATE_BYTE_SHIFT = 8,
    CODUO_CRT_OUTPUT_ESTIMATE_SHIFT = 16,
    CODUO_CRT_OUTPUT_SPECIAL_POSITION = 1,
    CODUO_CRT_FORMAT_DEFAULT_PRECISION = 6,
    CODUO_CRT_FORMAT_MAX_PRECISION = 512,
    CODUO_CRT_FORMAT_G_MIN_EXPONENT = -4,
    CODUO_CRT_FORMAT_EXPONENT_HUNDREDS = 100,
    CODUO_CRT_FORMAT_EXPONENT_TENS = 10
};

#define CODUO_CRT_OUTPUT_ESTIMATE_OFFSET UINT32_C(0x134312f4)
#define CODUO_CRT_OUTPUT_INTEGER_BIT UINT32_C(0x80000000)
#define CODUO_CRT_OUTPUT_QUIET_BIT UINT32_C(0x40000000)
#define CODUO_CRT_OUTPUT_INDEFINITE_HIGH UINT32_C(0xc0000000)
#define CODUO_CRT_OUTPUT_DIGIT_MASK UINT32_C(0x00ffffff)

/* Decimal coefficient produced by the CRT's 17-digit converter. */
typedef struct {
    int position;
    char sign;
    char digits[CODUO_CRT_OUTPUT_BUFFER];
} coduo_crt_output_decimal_t;

/* NOT_FROM_ORIGINAL_SOURCE: one-bit left shift of the 96-bit fixed-point
 * word, least significant word first (engine RVA 17e696). */
static void coduo_crt_output_shift_left96(uint32_t words[3])
{
    words[2] = words[2] << 1 | words[1] >> (CODUO_CRT_OUTPUT_WORD_BITS - 1);
    words[1] = words[1] << 1 | words[0] >> (CODUO_CRT_OUTPUT_WORD_BITS - 1);
    words[0] <<= 1;
}

/* NOT_FROM_ORIGINAL_SOURCE: one-bit logical right shift (engine RVA 17e6c4). */
static void coduo_crt_output_shift_right96(uint32_t words[3])
{
    words[0] = words[0] >> 1 | words[1] << (CODUO_CRT_OUTPUT_WORD_BITS - 1);
    words[1] = words[1] >> 1 | words[2] << (CODUO_CRT_OUTPUT_WORD_BITS - 1);
    words[2] >>= 1;
}

/* NOT_FROM_ORIGINAL_SOURCE: 96-bit addition modulo 2^96 (engine RVA 17e638). */
static void coduo_crt_output_add96(uint32_t words[3], const uint32_t addend[3])
{
    uint32_t carry = 0;
    for (int i = 0; i < 3; ++i) {
        const uint32_t sum = words[i] + addend[i];
        const uint32_t next = sum < words[i];
        words[i] = sum + carry;
        carry = next | (words[i] < sum);
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: the converter's zero coefficient, " 0" at
 * position 0, shared by zero input and an all-zero 17-digit expansion. */
static void coduo_crt_output_zero(coduo_crt_output_decimal_t *output)
{
    output->position = 0;
    output->sign = ' ';
    output->digits[0] = '0';
    output->digits[1] = '\0';
}

/* NOT_FROM_ORIGINAL_SOURCE: engine RVAs 17df14 (binary64 to the 80-bit
 * integer significand) and 17eced (mode zero, 17 digits, as requested by
 * 17dfce). Zero of either sign becomes " 0" with position 0. Infinity and
 * NaN produce position 1 and the tokens 1#INF, 1#SNAN, 1#IND (negative
 * quiet NaN with an empty payload) or 1#QNAN. A finite value is scaled by
 * an integer estimate of its decimal exponent through the shared power
 * multiplication, corrected by the stored 1/10 constant when it reaches
 * one, then expanded to 18 digits in 96-bit fixed point. The 18th digit
 * rounds half up; otherwise trailing zeros are removed. Pure integer code. */
static void coduo_crt_output_decimal(uint64_t bits, coduo_crt_output_decimal_t *output)
{
    static const coduo_crt_decimal80_t tenth = {{0xcccc, 0xcccc, 0xcccc, 0xcccc, 0xcccc}, 0x3ffb};
    const unsigned binaryExponent = (unsigned)(bits >> 52) & 0x7ffu;
    uint64_t significand = (bits & UINT64_C(0x000fffffffffffff)) << 11;
    unsigned exponent;

    output->sign = (bits >> 63) != 0 ? '-' : ' ';
    if (binaryExponent == 0) {
        if (significand == 0) {
            coduo_crt_output_zero(output);
            return;
        }
        exponent = CODUO_CRT_OUTPUT_BINARY64_BIAS_ADJUST + 1;
        while ((significand >> 63) == 0) {
            significand <<= 1;
            --exponent;
        }
    } else {
        significand |= UINT64_C(1) << 63;
        exponent = binaryExponent == 0x7ffu ? (unsigned)CODUO_CRT_EXTENDED_INFINITY
                                            : binaryExponent + CODUO_CRT_OUTPUT_BINARY64_BIAS_ADJUST;
    }

    const uint32_t high = (uint32_t)(significand >> 32);
    const uint32_t low = (uint32_t)significand;
    if (exponent == CODUO_CRT_EXTENDED_INFINITY) {
        const char *token;
        if ((high != CODUO_CRT_OUTPUT_INTEGER_BIT || low != 0) && (high & CODUO_CRT_OUTPUT_QUIET_BIT) == 0)
            token = "1#SNAN";
        else if (output->sign == '-' && high == CODUO_CRT_OUTPUT_INDEFINITE_HIGH && low == 0)
            token = "1#IND";
        else if (high == CODUO_CRT_OUTPUT_INTEGER_BIT && low == 0)
            token = "1#INF";
        else
            token = "1#QNAN";
        output->position = CODUO_CRT_OUTPUT_SPECIAL_POSITION;
        strcpy(output->digits, token);
        return;
    }

    /* 17edf0..17ee1b: the low 16 bits of the arithmetic shift, sign-extended. */
    const uint32_t estimate = exponent * (uint32_t)CODUO_CRT_OUTPUT_ESTIMATE_EXPONENT_FACTOR +
        ((exponent >> CODUO_CRT_OUTPUT_ESTIMATE_BYTE_SHIFT) + 2u * (high >> CODUO_CRT_OUTPUT_DIGIT_SHIFT)) *
            (uint32_t)CODUO_CRT_OUTPUT_ESTIMATE_BYTE_FACTOR -
        CODUO_CRT_OUTPUT_ESTIMATE_OFFSET;
    const uint32_t estimateHigh = (estimate >> CODUO_CRT_OUTPUT_ESTIMATE_SHIFT) & 0xffffu;
    int position = (int)(estimateHigh & 0x7fffu) - (int)(estimateHigh & 0x8000u);

    /* The constructed extension word is zero, so the scale helper's clearing
     * of it matches the output caller's preserve-extension mode. */
    coduo_crt_decimal80_t scaled = {
        {0, (uint16_t)low, (uint16_t)(low >> 16), (uint16_t)high, (uint16_t)(high >> 16)},
        (uint16_t)exponent
    };
    coduo_crt_scale_decimal80(&scaled, -position);
    if (scaled.exponent >= CODUO_CRT_EXTENDED_BIAS) {
        ++position;
        coduo_crt_multiply_decimal80(&scaled, &tenth);
    }

    uint32_t fraction[3] = {
        (uint32_t)scaled.significand[0] | (uint32_t)scaled.significand[1] << 16,
        (uint32_t)scaled.significand[2] | (uint32_t)scaled.significand[3] << 16,
        (uint32_t)scaled.significand[4]
    };
    const int alignment = (int)scaled.exponent - CODUO_CRT_OUTPUT_FRACTION_EXPONENT;
    for (int i = 0; i < CODUO_CRT_OUTPUT_ALIGN_SHIFT; ++i)
        coduo_crt_output_shift_left96(fraction);
    if (alignment < 0) {
        for (unsigned count = (unsigned)-alignment & 0xffu; count != 0; --count)
            coduo_crt_output_shift_right96(fraction);
    }

    char digits[CODUO_CRT_OUTPUT_DIGITS + 1];
    for (int i = 0; i <= CODUO_CRT_OUTPUT_DIGITS; ++i) {
        const uint32_t saved[3] = {fraction[0], fraction[1], fraction[2]};
        coduo_crt_output_shift_left96(fraction);
        coduo_crt_output_shift_left96(fraction);
        coduo_crt_output_add96(fraction, saved);
        coduo_crt_output_shift_left96(fraction);
        digits[i] = (char)('0' + (fraction[2] >> CODUO_CRT_OUTPUT_DIGIT_SHIFT));
        fraction[2] &= CODUO_CRT_OUTPUT_DIGIT_MASK;
    }

    int last = CODUO_CRT_OUTPUT_DIGITS - 1;
    if (digits[CODUO_CRT_OUTPUT_DIGITS] >= '5') {
        while (last >= 0 && digits[last] == '9')
            digits[last--] = '0';
        if (last < 0) {
            last = 0;
            ++position;
        }
        ++digits[last];
    } else {
        while (last >= 0 && digits[last] == '0')
            --last;
        if (last < 0) {
            coduo_crt_output_zero(output);
            return;
        }
    }
    memcpy(output->digits, digits, (size_t)last + 1);
    output->digits[last + 1] = '\0';
    output->position = position;
}

/* NOT_FROM_ORIGINAL_SOURCE: _fptostr (game RVA 67f5d, engine 17de9d). Copy
 * count coefficient bytes after a leading zero, padding with zeros, then round
 * half up on the next coefficient byte unless count is negative. A carry into
 * the leading zero keeps it and advances the decimal position; otherwise the
 * leading zero is removed. */
static void coduo_crt_fptostr(char *output, int count, coduo_crt_output_decimal_t *decimal)
{
    const char *digits = decimal->digits;
    char *cursor = output;
    *cursor++ = '0';
    for (int i = 0; i < count; ++i)
        *cursor++ = *digits != '\0' ? *digits++ : '0';
    *cursor = '\0';
    if (count >= 0 && (signed char)*digits >= '5') {
        --cursor;
        while (*cursor == '9')
            *cursor-- = '0';
        ++*cursor;
    }
    if (*output == '1')
        ++decimal->position;
    else
        memmove(output, output + 1, strlen(output + 1) + 1);
}

/* NOT_FROM_ORIGINAL_SOURCE: game RVA 6470c (engine 1780dc) opens count bytes
 * at cursor by moving its terminated tail. */
static void coduo_crt_format_insert(char *cursor, size_t count)
{
    if (count != 0)
        memmove(cursor + count, cursor, strlen(cursor) + 1);
}

/* NOT_FROM_ORIGINAL_SOURCE: _cftoe2 (game RVA 64729, engine 1780f9). The
 * general form first opens room for the radix. The first digit moves before
 * the radix, then "e+000" (or "E+000") is written after precision digits and
 * receives the signed decimal exponent unless the 17-digit coefficient is
 * zero. The C-locale radix is '.'. */
static void coduo_crt_cftoe2(char *buffer, int precision, int caps, const coduo_crt_output_decimal_t *decimal, int generalFormat)
{
    const int negative = decimal->sign == '-';
    char *cursor = buffer;

    if (generalFormat)
        coduo_crt_format_insert(buffer + negative, precision > 0);
    if (negative)
        *cursor++ = '-';
    if (precision > 0) {
        cursor[0] = cursor[1];
        *++cursor = '.';
    }
    char *exponentText = strcpy(cursor + !generalFormat + precision, "e+000");
    if (caps)
        *exponentText = 'E';
    ++exponentText;
    if (decimal->digits[0] != '0') {
        int exponent = decimal->position - 1;
        if (exponent < 0) {
            exponent = -exponent;
            *exponentText = '-';
        }
        ++exponentText;
        if (exponent >= CODUO_CRT_FORMAT_EXPONENT_HUNDREDS) {
            *exponentText = (char)(*exponentText + exponent / CODUO_CRT_FORMAT_EXPONENT_HUNDREDS);
            exponent %= CODUO_CRT_FORMAT_EXPONENT_HUNDREDS;
        }
        ++exponentText;
        if (exponent >= CODUO_CRT_FORMAT_EXPONENT_TENS) {
            *exponentText = (char)(*exponentText + exponent / CODUO_CRT_FORMAT_EXPONENT_TENS);
            exponent %= CODUO_CRT_FORMAT_EXPONENT_TENS;
        }
        exponentText[1] = (char)(exponentText[1] + exponent);
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: _cftof2 (game RVA 64843, engine 178213). The
 * digits before the decimal position stay in place (a lone '0' is opened when
 * the position is not positive); a nonzero precision opens the radix and, for
 * a negative position, leading fractional zeros: all of them in general form,
 * otherwise at most precision. The general-form clamp for a magnitude equal to
 * precision is unreachable from _cftog but kept with the body. */
static void coduo_crt_cftof2(char *buffer, int precision, const coduo_crt_output_decimal_t *decimal, int generalFormat)
{
    const int negative = decimal->sign == '-';
    const int position = decimal->position;
    char *cursor = buffer;

    if (generalFormat && position - 1 == precision) {
        char *last = buffer + negative + position - 1;
        last[0] = '0';
        last[1] = '\0';
    }
    if (negative)
        *cursor++ = '-';
    if (position <= 0) {
        coduo_crt_format_insert(cursor, 1);
        *cursor++ = '0';
    } else {
        cursor += position;
    }
    if (precision > 0) {
        coduo_crt_format_insert(cursor, 1);
        *cursor++ = '.';
        if (position < 0) {
            int zeros = -position;
            if (!generalFormat && precision < zeros)
                zeros = precision;
            coduo_crt_format_insert(cursor, (size_t)zeros);
            memset(cursor, '0', (size_t)zeros);
        }
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: _cfltcvt (game RVA 649db) and its _cftoe (647d7),
 * _cftof (648df) and _cftog (64941) cases. Each converts the binary64 value
 * with the 17-digit converter above (_fltout2, 6808e). Exponent form rounds
 * precision + 1 digits; fixed form rounds through precision fractional digits.
 * General form rounds precision significant digits, selects exponent form when
 * the rounded exponent is below -4 or at least the precision, and otherwise
 * drops the digit added by a rounding carry before fixed formatting. */
static void coduo_crt_cfltcvt(char *buffer, uint64_t bits, int conversion, int precision, int caps)
{
    coduo_crt_output_decimal_t decimal;
    coduo_crt_output_decimal(bits, &decimal);
    const int negative = decimal.sign == '-';

    if (conversion == 'e' || conversion == 'E') {
        coduo_crt_fptostr(buffer + negative + (precision > 0), precision + 1, &decimal);
        coduo_crt_cftoe2(buffer, precision, caps, &decimal, 0);
    } else if (conversion == 'f') {
        coduo_crt_fptostr(buffer + negative, decimal.position + precision, &decimal);
        coduo_crt_cftof2(buffer, precision, &decimal, 0);
    } else {
        const int magnitude = decimal.position - 1;
        char *digits = buffer + negative;
        coduo_crt_fptostr(digits, precision, &decimal);
        const int roundedMagnitude = decimal.position - 1;
        if (roundedMagnitude < CODUO_CRT_FORMAT_G_MIN_EXPONENT || roundedMagnitude >= precision) {
            coduo_crt_cftoe2(buffer, precision, caps, &decimal, 1);
        } else {
            if (magnitude < roundedMagnitude)
                digits[strlen(digits) - 1] = '\0';
            coduo_crt_cftof2(buffer, precision, &decimal, 1);
        }
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: _forcdecpt (game RVA 6462d). Unless the text
 * starts with an exponent marker, skip its first byte and following digits,
 * then insert the radix there. */
static void coduo_crt_forcdecpt(char *buffer)
{
    if (coduo_crt_tolower((signed char)*buffer) != 'e') {
        do
            ++buffer;
        while (coduo_crt_isdigit((signed char)*buffer) != 0);
    }
    char held = *buffer;
    *buffer++ = '.';
    do {
        const char next = *buffer;
        *buffer = held;
        held = next;
    } while (*buffer++ != '\0');
}

/* NOT_FROM_ORIGINAL_SOURCE: _cropzeros (game RVA 64669, engine 178039)
 * removes trailing fractional zeros and then a bare radix, keeping any
 * exponent suffix. */
static void coduo_crt_cropzeros(char *buffer)
{
    char *cursor = buffer;
    while (*cursor != '\0' && *cursor != '.')
        ++cursor;
    if (*cursor++ == '\0')
        return;
    while (*cursor != '\0' && *cursor != 'e' && *cursor != 'E')
        ++cursor;
    const char *tail = cursor;
    char *last = cursor - 1;
    while (*last == '0')
        --last;
    if (*last == '.')
        --last;
    do {
        *++last = *tail;
    } while (*tail++ != '\0');
}

/* NOT_FROM_ORIGINAL_SOURCE: the floating-point case of _output, game RVAs
 * 5b02a..5b1f8 (the engine, cgame and UI bodies are instruction-identical).
 * E and G select a capital exponent marker and fold to e and g. A missing
 * precision becomes 6, zero becomes 1 for g and G, and larger values are capped
 * at 512. Retail converts a precision above 163 in a heap buffer of precision
 * plus 349 bytes, falling back to 163 only if that allocation fails; text here
 * always has that capacity. '#' with zero precision forces a radix; g and G
 * without '#' crop trailing zeros. The text keeps any leading '-' for the
 * caller's sign and padding logic. */
void coduo_crt_format_float(char *text, double value, int conversion, int precision, int alternate)
{
    uint64_t bits;
    int caps = 0;

    memcpy(&bits, &value, sizeof(bits));
    if (conversion == 'E' || conversion == 'G') {
        caps = 1;
        conversion += 'a' - 'A';
    }
    if (precision < 0) {
        precision = CODUO_CRT_FORMAT_DEFAULT_PRECISION;
    } else if (precision == 0) {
        if (conversion == 'g')
            precision = 1;
    } else if (precision > CODUO_CRT_FORMAT_MAX_PRECISION) {
        precision = CODUO_CRT_FORMAT_MAX_PRECISION;
    }
    coduo_crt_cfltcvt(text, bits, conversion, precision, caps);
    if (alternate && precision == 0)
        coduo_crt_forcdecpt(text);
    if (conversion == 'g' && !alternate)
        coduo_crt_cropzeros(text);
}

/* NOT_FROM_ORIGINAL_SOURCE: sprintf(destination, "%g", value) through the
 * Windows CRT conversion above, independently of the host formatter. The
 * caller-sized copy is a bounded adaptation; it returns the full length. */
int coduo_crt_format_g(char *destination, size_t size, double value)
{
    char text[CODUO_CRT_FLOAT_TEXT_SIZE];
    size_t length;

    coduo_crt_format_float(text, value, 'g', -1, 0);
    length = strlen(text);
    if (size != 0) {
        const size_t copied = length < size ? length : size - 1;
        memcpy(destination, text, copied);
        destination[copied] = '\0';
    }
    return (int)length;
}

enum {
    CODUO_CRT_BINARY32_WORD_BITS = 32,
    CODUO_CRT_BINARY32_PRECISION = 24,
    CODUO_CRT_BINARY32_EXPONENT_BITS = 8,
    CODUO_CRT_BINARY32_MIN_EXPONENT = -127,
    CODUO_CRT_BINARY32_MAX_EXPONENT = 128,
    CODUO_CRT_BINARY32_EXPONENT_BIAS = 127
};

/* NOT_FROM_ORIGINAL_SOURCE: the 24-bit specialization of RVA 63dc8.
 * As in its binary64 use, an exact halfway value remains toward zero. */
static int coduo_crt_scan_round24(uint32_t words[3])
{
    const uint32_t guardBit = UINT32_C(1) << (CODUO_CRT_BINARY32_WORD_BITS - CODUO_CRT_BINARY32_PRECISION - 1);
    const uint32_t retainedIncrement = UINT32_C(1) << (CODUO_CRT_BINARY32_WORD_BITS - CODUO_CRT_BINARY32_PRECISION);
    const uint32_t lowerMask = guardBit - 1;
    int carry = 0;

    if ((words[0] & guardBit) != 0 &&
        ((words[0] & lowerMask) != 0 || words[1] != 0 || words[2] != 0)) {
        words[0] += retainedIncrement;
        carry = words[0] < retainedIncrement;
    }
    words[0] &= ~lowerMask;
    words[1] = 0;
    words[2] = 0;
    return carry;
}

/* NOT_FROM_ORIGINAL_SOURCE: RVA 64063 selects the binary32 format
 * {128, -127, 24, 8, 32, 127} for converter 63ef5. This specialization
 * returns only the encoded result; the scanf adapter ignores conversion status. */
static uint32_t coduo_crt_scan_decimal80_to_binary32(const coduo_crt_decimal80_t *input)
{
    const uint32_t sign = (uint32_t)(input->exponent & UINT16_C(0x8000)) << 16;
    const unsigned biasedExponent = input->exponent & UINT16_C(0x7fff);
    uint32_t words[3] = {
        (uint32_t)input->significand[3] | (uint32_t)input->significand[4] << 16,
        (uint32_t)input->significand[1] | (uint32_t)input->significand[2] << 16,
        (uint32_t)input->significand[0] << 16
    };
    const uint32_t saved[3] = {words[0], words[1], words[2]};
    int exponent = (int)biasedExponent - CODUO_CRT_EXTENDED_BIAS;

    if (biasedExponent == 0)
        return sign;
    exponent += coduo_crt_scan_round24(words);
    if (exponent < CODUO_CRT_BINARY32_MIN_EXPONENT - CODUO_CRT_BINARY32_PRECISION)
        return sign;
    if (exponent <= CODUO_CRT_BINARY32_MIN_EXPONENT) {
        /* The subnormal path restores the unrounded significand but keeps
         * the first round's exponent carry and ignores the second carry. */
        words[0] = saved[0];
        words[1] = saved[1];
        words[2] = saved[2];
        coduo_crt_atof_shift_right96(words, (unsigned)(CODUO_CRT_BINARY32_MIN_EXPONENT - exponent));
        (void)coduo_crt_scan_round24(words);
        return sign | (words[0] >> (CODUO_CRT_BINARY32_EXPONENT_BITS + 1));
    }
    if (exponent >= CODUO_CRT_BINARY32_MAX_EXPONENT)
        return sign | UINT32_C(0x7f800000);
    return sign | (uint32_t)(exponent + CODUO_CRT_BINARY32_EXPONENT_BIAS) <<
        (CODUO_CRT_BINARY32_WORD_BITS - CODUO_CRT_BINARY32_EXPONENT_BITS - 1) |
        (words[0] & UINT32_C(0x7fffffff)) >> CODUO_CRT_BINARY32_EXPONENT_BITS;
}

enum {
    CODUO_CRT_SCAN_INPUT_FAILURE = -1,
    CODUO_CRT_SCAN_MATCH_FAILURE = 0,
    CODUO_CRT_SCAN_CONVERTED = 1,
    CODUO_CRT_SCAN_FLOAT_LIMIT = 349,
    CODUO_CRT_SCAN_VECTOR_LANES = 3
};

/* NOT_FROM_ORIGINAL_SOURCE: C-locale whitespace consumed by the numeric
 * conversions and the intervening spaces in the fixed vector format. */
static const char *coduo_crt_scan_skip_space(const char *text)
{
    while (*text == ' ' || (*text >= '\t' && *text <= '\r'))
        ++text;
    return text;
}

/* NOT_FROM_ORIGINAL_SOURCE: the unqualified %f path of scanner RVA 5ce00,
 * through adapter 646ce and converter 64170. The scanner accepts decimal
 * syntax with e/E, bounds the token after its optional sign to 349 characters,
 * and writes a destination only after matching a mantissa digit. */
static int coduo_crt_scan_float_cursor(const char **text, float *output)
{
    const char *cursor = coduo_crt_scan_skip_space(*text);
    char token[CODUO_CRT_SCAN_FLOAT_LIMIT + 2];
    size_t length = 0;
    unsigned remaining = CODUO_CRT_SCAN_FLOAT_LIMIT;
    int haveDigits = 0;

    if (*cursor == '-' || *cursor == '+') {
        if (*cursor == '-')
            token[length++] = '-';
        ++cursor;
    }
    while (remaining != 0 && *cursor >= '0' && *cursor <= '9') {
        token[length++] = *cursor++;
        --remaining;
        haveDigits = 1;
    }
    if (remaining != 0 && *cursor == '.') {
        token[length++] = *cursor++;
        --remaining;
        while (remaining != 0 && *cursor >= '0' && *cursor <= '9') {
            token[length++] = *cursor++;
            --remaining;
            haveDigits = 1;
        }
    }
    if (haveDigits && remaining != 0 && (*cursor == 'e' || *cursor == 'E')) {
        token[length++] = 'e';
        ++cursor;
        --remaining;
        if (remaining != 0 && (*cursor == '-' || *cursor == '+')) {
            if (*cursor == '-')
                token[length++] = '-';
            ++cursor;
            --remaining;
        }
        while (remaining != 0 && *cursor >= '0' && *cursor <= '9') {
            token[length++] = *cursor++;
            --remaining;
        }
    }
    *text = cursor;
    if (!haveDigits)
        return *cursor == '\0' ? CODUO_CRT_SCAN_INPUT_FAILURE : CODUO_CRT_SCAN_MATCH_FAILURE;

    token[length] = '\0';
    coduo_crt_decimal80_t decimal;
    (void)coduo_crt_parse_decimal80(token, &decimal);
    const uint32_t bits = coduo_crt_scan_decimal80_to_binary32(&decimal);
    memcpy(output, &bits, sizeof(bits));
    return CODUO_CRT_SCAN_CONVERTED;
}

/* NOT_FROM_ORIGINAL_SOURCE: typed entry point for the original %f format. */
int coduo_crt_scan_float(const char *text, float *output)
{
    return coduo_crt_scan_float_cursor(&text, output);
}

/* NOT_FROM_ORIGINAL_SOURCE: typed entry point for the original %f %f %f
 * format. Earlier successful lanes remain written if a later match fails. */
int coduo_crt_scan_vec3(const char *text, float *output)
{
    int count = 0;
    while (count != CODUO_CRT_SCAN_VECTOR_LANES) {
        int result = coduo_crt_scan_float_cursor(&text, &output[count]);
        if (result != CODUO_CRT_SCAN_CONVERTED)
            return count == 0 ? result : count;
        ++count;
    }
    return count;
}

/* NOT_FROM_ORIGINAL_SOURCE: repeat the same conversion and assignment-count
 * rules for longer fixed float sequences, including the seven-value fog format. */
int coduo_crt_scan_floats(const char *text, float *output, int valueCount)
{
    int count = 0;
    while (count < valueCount) {
        int result = coduo_crt_scan_float_cursor(&text, &output[count]);
        if (result != CODUO_CRT_SCAN_CONVERTED)
            return count == 0 ? result : count;
        ++count;
    }
    return count;
}

enum {
    CODUO_CRT_SCAN_DECIMAL = 10,
    CODUO_CRT_SCAN_HEXADECIMAL = 16,
    CODUO_CRT_SCAN_HEX_LETTER_VALUE = 10,
    CODUO_CRT_SCAN_HEX_FIELDS = 2
};

/* NOT_FROM_ORIGINAL_SOURCE: the unqualified %d and %x paths of engine
 * scanner RVA 171c91, whose graph the game copy at RVA 5ce00 shares. After C-locale whitespace and one
 * optional sign, %x consumes a 0x/0X prefix without counting it as a digit
 * (engine 1724d3..1725aa); a lone 0 is pushed back and scanned as a digit.
 * Digits accumulate in a dword (engine 1727df..17285e: shift by four for
 * hexadecimal, times ten for decimal), the optional negation wraps
 * (1728bf), and only a converted field stores a dword (17291e). Without a
 * digit, end of input is an input failure and any other byte a match failure. */
static int coduo_crt_scan_integer_cursor(const char **text, int radix, uint32_t *output)
{
    const char *cursor = coduo_crt_scan_skip_space(*text);
    uint32_t bits = 0;
    int negative = 0;
    int haveDigits = 0;

    if (*cursor == '-' || *cursor == '+') {
        negative = *cursor == '-';
        ++cursor;
    }
    if (radix == CODUO_CRT_SCAN_HEXADECIMAL && cursor[0] == '0' && (cursor[1] == 'x' || cursor[1] == 'X'))
        cursor += 2;
    for (;;) {
        const char character = *cursor;
        uint32_t digit;

        if (character >= '0' && character <= '9')
            digit = (uint32_t)(character - '0');
        else if (radix == CODUO_CRT_SCAN_HEXADECIMAL && character >= 'a' && character <= 'f')
            digit = (uint32_t)(character - 'a') + CODUO_CRT_SCAN_HEX_LETTER_VALUE;
        else if (radix == CODUO_CRT_SCAN_HEXADECIMAL && character >= 'A' && character <= 'F')
            digit = (uint32_t)(character - 'A') + CODUO_CRT_SCAN_HEX_LETTER_VALUE;
        else
            break;
        bits = bits * (uint32_t)radix + digit;
        haveDigits = 1;
        ++cursor;
    }
    *text = cursor;
    if (!haveDigits)
        return *cursor == '\0' ? CODUO_CRT_SCAN_INPUT_FAILURE : CODUO_CRT_SCAN_MATCH_FAILURE;
    if (negative)
        bits = 0u - bits;
    *output = bits;
    return CODUO_CRT_SCAN_CONVERTED;
}

/* NOT_FROM_ORIGINAL_SOURCE: the unqualified %d path of scanner RVA 5ce00.
 * Decimal accumulation wraps at 32 bits before the optional negation; a
 * failed conversion leaves the destination unchanged. */
int coduo_crt_scan_int(const char *text, int32_t *output)
{
    uint32_t bits;
    const int result = coduo_crt_scan_integer_cursor(&text, CODUO_CRT_SCAN_DECIMAL, &bits);

    if (result == CODUO_CRT_SCAN_CONVERTED)
        *output = coduo_int32_from_bits(bits);
    return result;
}

/* NOT_FROM_ORIGINAL_SOURCE: a fixed sequence of unqualified %d values
 * separated by format whitespace, such as "%d %d". Format whitespace and each
 * %d skip the same input whitespace; earlier values survive a later failure. */
int coduo_crt_scan_ints(const char *text, int32_t *output, int valueCount)
{
    int count = 0;
    while (count < valueCount) {
        uint32_t bits;
        const int result = coduo_crt_scan_integer_cursor(&text, CODUO_CRT_SCAN_DECIMAL, &bits);
        if (result != CODUO_CRT_SCAN_CONVERTED)
            return count == 0 ? result : count;
        output[count++] = coduo_int32_from_bits(bits);
    }
    return count;
}

/* NOT_FROM_ORIGINAL_SOURCE: typed entry point for the original %x format. */
int coduo_crt_scan_hex(const char *text, uint32_t *output)
{
    return coduo_crt_scan_integer_cursor(&text, CODUO_CRT_SCAN_HEXADECIMAL, output);
}

/* NOT_FROM_ORIGINAL_SOURCE: the "%x/%x" format followed by valueCount
 * "/%g" fields. A literal format byte reads the next input byte without
 * skipping whitespace (engine 172930..17298d); a mismatch or end of input
 * ends the scan with the current count. %g selects the same conversion as
 * %f (engine dispatch 171f69..171f6c), so it reuses the binary32 cursor. */
int coduo_crt_scan_hex_pair_floats(const char *text, uint32_t *first, uint32_t *second, float *values, int valueCount)
{
    uint32_t *const hexFields[CODUO_CRT_SCAN_HEX_FIELDS] = {first, second};
    int count = 0;

    for (int field = 0; field < CODUO_CRT_SCAN_HEX_FIELDS + valueCount; ++field) {
        int result;

        if (field != 0) {
            if (*text != '/')
                return count;
            ++text;
        }
        if (field < CODUO_CRT_SCAN_HEX_FIELDS)
            result = coduo_crt_scan_integer_cursor(&text, CODUO_CRT_SCAN_HEXADECIMAL, hexFields[field]);
        else
            result = coduo_crt_scan_float_cursor(&text, &values[field - CODUO_CRT_SCAN_HEX_FIELDS]);
        if (result != CODUO_CRT_SCAN_CONVERTED)
            return count == 0 ? result : count;
        ++count;
    }
    return count;
}
