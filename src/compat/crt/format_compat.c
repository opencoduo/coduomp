#include "compat/crt/format_compat.h"
#include "compat/crt/msvc_compat.h"
#include "compat/coduo_int32_bits.h"

#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/*
 * Visual C++ 7.1 _output, the formatter behind the retail _vsnprintf, vsprintf
 * and fprintf entries. The engine (0x0057143f), cgame (0x3005cbdb), UI
 * (0x4001fb6b) and game (0x2005ad3b) bodies and their class/state tables are
 * identical after address normalization; game VAs are cited below. Every
 * conversion is formatted here, with integer digit generation, on every host.
 *
 * No module code reaches setlocale, so each image's CRT stays in the C locale:
 * the normal-state lead-byte test (0x2005af61..0x2005af7e) never fires and
 * wctomb (0x2005f455, 0x2005f40e..0x2005f41d) stores one byte for a unit up to
 * 0xff and otherwise fails with EILSEQ.
 */

/* _output flag bits (0x2005ade4..0x2005af1e, 0x2005b034..0x2005b338). */
enum {
    CODUO_CRT_OUTPUT_SIGN = 0x01,
    CODUO_CRT_OUTPUT_SIGN_SPACE = 0x02,
    CODUO_CRT_OUTPUT_LEFT = 0x04,
    CODUO_CRT_OUTPUT_LEAD_ZERO = 0x08,
    CODUO_CRT_OUTPUT_LONG = 0x10,
    CODUO_CRT_OUTPUT_SHORT = 0x20,
    CODUO_CRT_OUTPUT_SIGNED = 0x40,
    CODUO_CRT_OUTPUT_ALTERNATE = 0x80,
    CODUO_CRT_OUTPUT_NEGATIVE = 0x100,
    CODUO_CRT_OUTPUT_FORCE_OCTAL = 0x200,
    CODUO_CRT_OUTPUT_WIDE_CHAR = 0x800,
    CODUO_CRT_OUTPUT_INT64 = 0x8000
};

/* Character classes: the low nibble of the lookup table entry. */
typedef enum {
    CODUO_CRT_CLASS_OTHER,
    CODUO_CRT_CLASS_PERCENT,
    CODUO_CRT_CLASS_DOT,
    CODUO_CRT_CLASS_STAR,
    CODUO_CRT_CLASS_ZERO,
    CODUO_CRT_CLASS_DIGIT,
    CODUO_CRT_CLASS_FLAG,
    CODUO_CRT_CLASS_SIZE,
    CODUO_CRT_CLASS_TYPE
} coduo_crt_output_class_t;

/* Parser states: the eight jump-table targets at 0x2005b515. */
typedef enum {
    CODUO_CRT_STATE_NORMAL,
    CODUO_CRT_STATE_PERCENT,
    CODUO_CRT_STATE_FLAG,
    CODUO_CRT_STATE_WIDTH,
    CODUO_CRT_STATE_DOT,
    CODUO_CRT_STATE_PRECISION,
    CODUO_CRT_STATE_SIZE,
    CODUO_CRT_STATE_TYPE,
    CODUO_CRT_STATE_COUNT
} coduo_crt_output_state_t;

/*
 * Host argument widths that maintained platform code passes with C99
 * modifiers (z, j, t and ll) or with a host long wider than 32 bits. The
 * retail grammar has no such modifiers and no retail format spells them;
 * for a 32-bit argument each reading equals the retail one.
 */
typedef enum {
    CODUO_CRT_HOST_WIDTH_NONE,
    CODUO_CRT_HOST_WIDTH_LONG,
    CODUO_CRT_HOST_WIDTH_LONG_LONG,
    CODUO_CRT_HOST_WIDTH_SIZE,
    CODUO_CRT_HOST_WIDTH_INTMAX,
    CODUO_CRT_HOST_WIDTH_PTRDIFF
} coduo_crt_output_host_width_t;

enum {
    CODUO_CRT_OUTPUT_FIRST_CLASSIFIED = ' ',
    CODUO_CRT_OUTPUT_LAST_CLASSIFIED = 'x',
    CODUO_CRT_OUTPUT_CLASS_MASK = 0x0f,
    CODUO_CRT_OUTPUT_STATE_SHIFT = 4,
    CODUO_CRT_OUTPUT_NO_PRECISION = -1,
    CODUO_CRT_OUTPUT_FAILED = -1,
    CODUO_CRT_OUTPUT_DECIMAL_BASE = 10,
    CODUO_CRT_OUTPUT_OCTAL_BASE = 8,
    CODUO_CRT_OUTPUT_HEX_BASE = 16,
    /* Retail integer text buffer and precision cap (0x2005b35a, 0x2005b371). */
    CODUO_CRT_OUTPUT_BUFFER_SIZE = 512,
    CODUO_CRT_OUTPUT_MAX_INTEGER_PRECISION = 512,
    /* 2 * sizeof(void *) on the 32-bit original (0x2005b277). */
    CODUO_CRT_OUTPUT_POINTER_PRECISION = 8,
    /* hexadd for X/p and x (0x2005adaf, 0x2005b233). */
    CODUO_CRT_OUTPUT_HEX_UPPER_ADJUST = 'A' - '9' - 1,
    CODUO_CRT_OUTPUT_HEX_LOWER_ADJUST = 'a' - '9' - 1,
    /* '0' then hexadd + 'Q': "0X" or "0x" (0x2005b292..0x2005b29e). */
    CODUO_CRT_OUTPUT_HEX_PREFIX_BIAS = 'Q',
    CODUO_CRT_OUTPUT_PREFIX_SIZE = 2,
    /* MB_LEN_MAX of the original CRT. */
    CODUO_CRT_OUTPUT_MULTIBYTE_SIZE = 5,
    CODUO_CRT_OUTPUT_C_LOCALE_MAX_UNIT = 0xff
};

/*
 * __lookuptable, 0x2006d278..0x2006d2d0. Entry ch - ' ' holds the class of
 * ' '..'x' in its low nibble; entry class * 8 + state holds the next state in
 * its high nibble. Other bytes have class OTHER.
 */
static const uint8_t coduo_crt_output_lookup[CODUO_CRT_OUTPUT_LAST_CLASSIFIED - CODUO_CRT_OUTPUT_FIRST_CLASSIFIED + 1] = {
    0x06, 0x00, 0x00, 0x06, 0x00, 0x01, 0x00, 0x00, 0x10, 0x00, 0x03, 0x06, 0x00, 0x06, 0x02, 0x10,
    0x04, 0x45, 0x45, 0x45, 0x05, 0x05, 0x05, 0x05, 0x05, 0x35, 0x30, 0x00, 0x50, 0x00, 0x00, 0x00,
    0x00, 0x20, 0x28, 0x38, 0x50, 0x58, 0x07, 0x08, 0x00, 0x37, 0x30, 0x30, 0x57, 0x50, 0x07, 0x00,
    0x00, 0x20, 0x20, 0x08, 0x00, 0x00, 0x00, 0x00, 0x08, 0x60, 0x68, 0x60, 0x60, 0x60, 0x60, 0x00,
    0x00, 0x70, 0x70, 0x78, 0x78, 0x78, 0x78, 0x08, 0x07, 0x08, 0x00, 0x00, 0x07, 0x00, 0x08, 0x08,
    0x08, 0x00, 0x00, 0x08, 0x00, 0x08, 0x00, 0x07, 0x08
};

/* __nullstring and __wnullstring (0x2006d2e4, 0x2006d2d4). */
static const char coduo_crt_output_null_string[] = "(null)";
static const wchar_t coduo_crt_output_wide_null_string[] = L"(null)";

/* The ANSI_STRING/UNICODE_STRING record read by %Z (0x2005b0f2..0x2005b12e);
 * the buffer holds bytes or wide units by the conversion's width flags. */
typedef struct {
    uint16_t length;
    uint16_t maximumLength;
    void *buffer;
} coduo_crt_counted_string_t;

/*
 * The string or file stream _output writes through. A string stream counts
 * down _cnt and stores at _ptr; with a null buffer it only counts, as the
 * retail write helpers do (0x2005ac8e..0x2005ac98, 0x2005ace5..0x2005acfb).
 */
typedef struct {
    FILE *file;
    char *cursor;
    uint32_t remaining;
    int32_t written;
} coduo_crt_output_stream_t;

/* Per-conversion state. text, wideText and textLength persist between
 * conversions as the retail locals do; the rest is reset by each '%'. */
typedef struct {
    int flags;
    int32_t width;
    int32_t precision;
    coduo_crt_output_host_width_t hostWidth;
    char prefix[CODUO_CRT_OUTPUT_PREFIX_SIZE];
    int32_t prefixLength;
    const char *text;
    const wchar_t *wideText;
    int32_t textLength;
    int wide;
    int noOutput;
} coduo_crt_output_conversion_t;

/* NOT_FROM_ORIGINAL_SOURCE: wrapping int32 addition of the retail counters. */
static int32_t coduo_crt_output_add(int32_t value, int32_t addend)
{
    return coduo_int32_from_bits(coduo_int32_bits(value) + coduo_int32_bits(addend));
}

/* NOT_FROM_ORIGINAL_SOURCE: the low word of a dword as a signed value. */
static int32_t coduo_crt_output_int16_from_bits(uint32_t bits)
{
    const int32_t low = (int32_t)(bits & UINT16_MAX);

    return low > INT16_MAX ? low - (int32_t)UINT16_MAX - 1 : low;
}

/* NOT_FROM_ORIGINAL_SOURCE: write_char (0x2005ac8e). A failed write sets the
 * count to -1; a counting string stream only increments it. */
static void coduo_crt_output_char(coduo_crt_output_stream_t *stream, char character)
{
    int stored;

    if (stream->file == NULL && stream->cursor == NULL) {
        stream->written = coduo_crt_output_add(stream->written, 1);
        return;
    }
    if (stream->file != NULL) {
        stored = putc((unsigned char)character, stream->file) != EOF;
    } else {
        stream->remaining -= 1u;
        stored = coduo_int32_from_bits(stream->remaining) >= 0;
        if (stored)
            *stream->cursor++ = character;
    }
    stream->written = stored ? coduo_crt_output_add(stream->written, 1) : CODUO_CRT_OUTPUT_FAILED;
}

/* NOT_FROM_ORIGINAL_SOURCE: write_multi_char (0x2005acc1); a nonpositive count
 * writes nothing and a failed write stops the run. */
static void coduo_crt_output_repeat(coduo_crt_output_stream_t *stream, char character, int32_t count)
{
    while (count > 0) {
        --count;
        coduo_crt_output_char(stream, character);
        if (stream->written == CODUO_CRT_OUTPUT_FAILED)
            break;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: write_string (0x2005ace5). A counting string
 * stream adds the length as given. */
static void coduo_crt_output_string(coduo_crt_output_stream_t *stream, const char *text, int32_t count)
{
    if (stream->file == NULL && stream->cursor == NULL) {
        stream->written = coduo_crt_output_add(stream->written, count);
        return;
    }
    while (count > 0) {
        --count;
        coduo_crt_output_char(stream, *text++);
        if (stream->written == CODUO_CRT_OUTPUT_FAILED)
            break;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: C-locale wctomb (0x2005f3f5..0x2005f452). */
static int32_t coduo_crt_output_wctomb(char *destination, uint32_t unit)
{
    if (unit > CODUO_CRT_OUTPUT_C_LOCALE_MAX_UNIT) {
        errno = EILSEQ;
        return CODUO_CRT_OUTPUT_FAILED;
    }
    *destination = (char)unit;
    return 1;
}

/*
 * NOT_FROM_ORIGINAL_SOURCE: the common integer path (0x2005b0b1..0x2005b3d5).
 * I64 reads 64 bits; otherwise h keeps the low word, sign-extended for d and
 * i. A negative signed value is negated with the '-' prefix flag, then all
 * but I64 keep the low dword. A missing precision means one digit; a given
 * one cancels '0' and is capped at 512. Zero drops the alternate hex prefix.
 * Digits are generated from the end of the 512-byte buffer; '#' with o adds
 * a leading zero unless the text already starts with one.
 */
static void coduo_crt_output_integer(coduo_crt_output_conversion_t *conversion, char *buffer, uint32_t radix,
                                     int32_t hexAdjust, int pointer, va_list *arguments)
{
    const int isSigned = (conversion->flags & CODUO_CRT_OUTPUT_SIGNED) != 0;
    int wideNumber = (conversion->flags & CODUO_CRT_OUTPUT_INT64) != 0;
    uint64_t number;

    if (wideNumber) {
        number = (uint64_t)va_arg(*arguments, unsigned long long);
    } else if (pointer) {
        /* A host pointer keeps its full width; a 32-bit one prints as retail. */
        number = (uint64_t)(uintptr_t)va_arg(*arguments, void *);
        wideNumber = UINTPTR_MAX > UINT32_MAX;
        if ((conversion->flags & CODUO_CRT_OUTPUT_SHORT) != 0) {
            number &= UINT16_MAX;
            wideNumber = 0;
        }
    } else if (conversion->hostWidth != CODUO_CRT_HOST_WIDTH_NONE) {
        switch (conversion->hostWidth) {
        case CODUO_CRT_HOST_WIDTH_LONG:
            number = isSigned ? (uint64_t)(int64_t)va_arg(*arguments, long) : (uint64_t)va_arg(*arguments, unsigned long);
            wideNumber = sizeof(long) > sizeof(int32_t);
            break;
        case CODUO_CRT_HOST_WIDTH_LONG_LONG:
            number = isSigned ? (uint64_t)(int64_t)va_arg(*arguments, long long) : (uint64_t)va_arg(*arguments, unsigned long long);
            wideNumber = 1;
            break;
        case CODUO_CRT_HOST_WIDTH_SIZE:
            number = isSigned ? (uint64_t)(int64_t)va_arg(*arguments, ptrdiff_t) : (uint64_t)va_arg(*arguments, size_t);
            wideNumber = sizeof(size_t) > sizeof(int32_t);
            break;
        case CODUO_CRT_HOST_WIDTH_INTMAX:
            number = isSigned ? (uint64_t)va_arg(*arguments, intmax_t) : (uint64_t)va_arg(*arguments, uintmax_t);
            wideNumber = 1;
            break;
        default:
            number = isSigned ? (uint64_t)(int64_t)va_arg(*arguments, ptrdiff_t) : (uint64_t)(size_t)va_arg(*arguments, ptrdiff_t);
            wideNumber = sizeof(ptrdiff_t) > sizeof(int32_t);
            break;
        }
    } else {
        const uint32_t argument = va_arg(*arguments, unsigned int);

        if ((conversion->flags & CODUO_CRT_OUTPUT_SHORT) != 0)
            number = isSigned ? (uint64_t)(int64_t)coduo_crt_output_int16_from_bits(argument) : (uint64_t)(argument & UINT16_MAX);
        else
            number = isSigned ? (uint64_t)(int64_t)coduo_int32_from_bits(argument) : (uint64_t)argument;
    }

    if (isSigned && (number >> 63) != 0) {
        number = 0 - number;
        conversion->flags |= CODUO_CRT_OUTPUT_NEGATIVE;
    }
    if (!wideNumber)
        number &= UINT32_MAX;

    int32_t precision = conversion->precision;
    if (precision < 0) {
        precision = 1;
    } else {
        conversion->flags &= ~CODUO_CRT_OUTPUT_LEAD_ZERO;
        if (precision > CODUO_CRT_OUTPUT_MAX_INTEGER_PRECISION)
            precision = CODUO_CRT_OUTPUT_MAX_INTEGER_PRECISION;
    }
    if (number == 0)
        conversion->prefixLength = 0;

    char *const last = &buffer[CODUO_CRT_OUTPUT_BUFFER_SIZE - 1];
    char *cursor = last;
    for (;;) {
        const int32_t remaining = precision--;
        if (remaining <= 0 && number == 0)
            break;
        int32_t digit = (int32_t)(number % radix) + '0';
        number /= radix;
        if (digit > '9')
            digit += hexAdjust;
        *cursor-- = (char)digit;
    }

    int32_t textLength = (int32_t)(last - cursor);
    ++cursor;
    if ((conversion->flags & CODUO_CRT_OUTPUT_FORCE_OCTAL) != 0 && (textLength == 0 || *cursor != '0')) {
        *--cursor = '0';
        ++textLength;
    }
    conversion->text = cursor;
    conversion->textLength = textLength;
}

/*
 * NOT_FROM_ORIGINAL_SOURCE: the floating case (0x2005b02a..0x2005b1f8). The
 * binary64 argument is converted by the shared retail conversion with its
 * precision defaults and cap, '#' radix and g cropping; a leading '-' becomes
 * the sign flag. Retail moves a precision above 163 into a heap buffer and
 * falls back to 163 only if that allocation fails; the buffer here always has
 * the largest text's capacity. 'L' is ignored there, so a double is read.
 */
static void coduo_crt_output_float(coduo_crt_output_conversion_t *conversion, char *buffer, char type,
                                   va_list *arguments)
{
    conversion->flags |= CODUO_CRT_OUTPUT_SIGNED;
    const double value = va_arg(*arguments, double);
    coduo_crt_format_float(buffer, value, type, conversion->precision,
                           (conversion->flags & CODUO_CRT_OUTPUT_ALTERNATE) != 0);

    const char *text = buffer;
    if (*text == '-') {
        conversion->flags |= CODUO_CRT_OUTPUT_NEGATIVE;
        ++text;
    }
    conversion->text = text;
    conversion->textLength = (int32_t)strlen(text);
}

/*
 * NOT_FROM_ORIGINAL_SOURCE: s and S (0x2005afe3..0x2005b025,
 * 0x2005b23c..0x2005b272). A missing precision counts up to INT_MAX units;
 * l or w selects wide units. A null pointer prints "(null)" of the selected
 * width.
 */
static void coduo_crt_output_text(coduo_crt_output_conversion_t *conversion, va_list *arguments)
{
    uint32_t limit = conversion->precision == CODUO_CRT_OUTPUT_NO_PRECISION ? (uint32_t)INT32_MAX
                                                                             : coduo_int32_bits(conversion->precision);

    if ((conversion->flags & (CODUO_CRT_OUTPUT_LONG | CODUO_CRT_OUTPUT_WIDE_CHAR)) != 0) {
        const wchar_t *text = va_arg(*arguments, const wchar_t *);
        if (text == NULL)
            text = coduo_crt_output_wide_null_string;
        conversion->wide = 1;
        const wchar_t *end = text;
        while (limit != 0) {
            --limit;
            if (*end == L'\0')
                break;
            ++end;
        }
        conversion->wideText = text;
        conversion->textLength = (int32_t)(end - text);
    } else {
        const char *text = va_arg(*arguments, const char *);
        if (text == NULL)
            text = coduo_crt_output_null_string;
        const char *end = text;
        while (limit != 0) {
            --limit;
            if (*end == '\0')
                break;
            ++end;
        }
        conversion->text = text;
        conversion->textLength = (int32_t)(end - text);
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: Z (0x2005b0f2..0x2005b13c). A wide record's byte
 * length is halved toward zero; a null record or buffer prints "(null)". */
static void coduo_crt_output_counted(coduo_crt_output_conversion_t *conversion, va_list *arguments)
{
    const coduo_crt_counted_string_t *counted = va_arg(*arguments, const coduo_crt_counted_string_t *);

    if (counted == NULL || counted->buffer == NULL) {
        conversion->text = coduo_crt_output_null_string;
        conversion->textLength = (int32_t)strlen(coduo_crt_output_null_string);
        return;
    }
    const int32_t length = coduo_crt_output_int16_from_bits(counted->length);
    if ((conversion->flags & CODUO_CRT_OUTPUT_WIDE_CHAR) != 0) {
        conversion->wideText = counted->buffer;
        conversion->textLength = length / 2;
        conversion->wide = 1;
    } else {
        conversion->wide = 0;
        conversion->text = counted->buffer;
        conversion->textLength = length;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: c and C (0x2005b054..0x2005b0ea). The low word of
 * a wide argument goes through wctomb; its failure suppresses the output. */
static void coduo_crt_output_character(coduo_crt_output_conversion_t *conversion, char *buffer, va_list *arguments)
{
    const uint32_t argument = va_arg(*arguments, unsigned int);

    if ((conversion->flags & (CODUO_CRT_OUTPUT_LONG | CODUO_CRT_OUTPUT_WIDE_CHAR)) != 0) {
        conversion->textLength = coduo_crt_output_wctomb(buffer, argument & UINT16_MAX);
        if (conversion->textLength < 0)
            conversion->noOutput = 1;
    } else {
        buffer[0] = (char)argument;
        conversion->textLength = 1;
    }
    conversion->text = buffer;
}

/* NOT_FROM_ORIGINAL_SOURCE: n (0x2005b2c4..0x2005b2ef) stores the count so far
 * as a short for h and an int otherwise; a C99 or wider host width stores
 * through its own type. Nothing is printed. */
static void coduo_crt_output_count(coduo_crt_output_conversion_t *conversion, int32_t written, va_list *arguments)
{
    void *const destination = va_arg(*arguments, void *);

    switch (conversion->hostWidth) {
    case CODUO_CRT_HOST_WIDTH_LONG:
        *(long *)destination = written;
        break;
    case CODUO_CRT_HOST_WIDTH_LONG_LONG:
        *(long long *)destination = written;
        break;
    case CODUO_CRT_HOST_WIDTH_SIZE:
        *(size_t *)destination = (size_t)(uint32_t)written;
        break;
    case CODUO_CRT_HOST_WIDTH_INTMAX:
        *(intmax_t *)destination = written;
        break;
    case CODUO_CRT_HOST_WIDTH_PTRDIFF:
        *(ptrdiff_t *)destination = written;
        break;
    default:
        if ((conversion->flags & CODUO_CRT_OUTPUT_SHORT) != 0)
            *(short *)destination = (short)coduo_crt_output_int16_from_bits(coduo_int32_bits(written));
        else
            *(int *)destination = written;
        break;
    }
    conversion->noOutput = 1;
}

/*
 * NOT_FROM_ORIGINAL_SOURCE: the common emission (0x2005b3d8..0x2005b4d6).
 * Signed conversions take '-', '+' or ' ' as the prefix. Padding is the width
 * less prefix and text: spaces before the prefix unless '-' or '0' was given,
 * zeros after it for '0' without '-', and spaces after the text for '-'. Wide
 * text is converted unit by unit and stops at the first failed unit.
 */
static void coduo_crt_output_emit(coduo_crt_output_stream_t *stream, coduo_crt_output_conversion_t *conversion)
{
    const int flags = conversion->flags;

    if (conversion->noOutput)
        return;
    if ((flags & CODUO_CRT_OUTPUT_SIGNED) != 0) {
        if ((flags & CODUO_CRT_OUTPUT_NEGATIVE) != 0) {
            conversion->prefix[0] = '-';
            conversion->prefixLength = 1;
        } else if ((flags & CODUO_CRT_OUTPUT_SIGN) != 0) {
            conversion->prefix[0] = '+';
            conversion->prefixLength = 1;
        } else if ((flags & CODUO_CRT_OUTPUT_SIGN_SPACE) != 0) {
            conversion->prefix[0] = ' ';
            conversion->prefixLength = 1;
        }
    }

    const int32_t padding = coduo_int32_from_bits(coduo_int32_bits(conversion->width) - coduo_int32_bits(conversion->prefixLength) -
                                                  coduo_int32_bits(conversion->textLength));
    if ((flags & (CODUO_CRT_OUTPUT_LEFT | CODUO_CRT_OUTPUT_LEAD_ZERO)) == 0)
        coduo_crt_output_repeat(stream, ' ', padding);
    coduo_crt_output_string(stream, conversion->prefix, conversion->prefixLength);
    if ((flags & CODUO_CRT_OUTPUT_LEAD_ZERO) != 0 && (flags & CODUO_CRT_OUTPUT_LEFT) == 0)
        coduo_crt_output_repeat(stream, '0', padding);

    if (conversion->wide && conversion->textLength > 0) {
        const wchar_t *unit = conversion->wideText;
        int32_t count = conversion->textLength;
        char multibyte[CODUO_CRT_OUTPUT_MULTIBYTE_SIZE];

        do {
            --count;
            const int32_t length = coduo_crt_output_wctomb(multibyte, (uint32_t)*unit++);
            if (length <= 0)
                break;
            coduo_crt_output_string(stream, multibyte, length);
        } while (count != 0);
    } else {
        coduo_crt_output_string(stream, conversion->text, conversion->textLength);
    }

    if ((flags & CODUO_CRT_OUTPUT_LEFT) != 0)
        coduo_crt_output_repeat(stream, ' ', padding);
}

/*
 * NOT_FROM_ORIGINAL_SOURCE: _output (0x2005ad3b..0x2005b514). Each format byte
 * is classified and drives the state table; processing stops at the terminator
 * or once a write has failed (0x2005ad7c..0x2005ad86). A '*' width below zero
 * selects '-' and its negation; a '*' precision below zero is absent. I64 and
 * I32 select the argument width, and an I not followed by them or by d, i, o,
 * u, x or X is printed. F, L and N are accepted and ignored. Returns the
 * count written, or -1 after a failed write.
 */
static int32_t coduo_crt_output(coduo_crt_output_stream_t *stream, const char *format, va_list *arguments)
{
    char buffer[CODUO_CRT_FLOAT_TEXT_SIZE];
    coduo_crt_output_conversion_t conversion;
    coduo_crt_output_state_t state = CODUO_CRT_STATE_NORMAL;
    char character;

    memset(&conversion, 0, sizeof(conversion));
    conversion.text = buffer;
    conversion.precision = CODUO_CRT_OUTPUT_NO_PRECISION;
    while ((character = *format++) != '\0' && stream->written >= 0) {
        coduo_crt_output_class_t characterClass = CODUO_CRT_CLASS_OTHER;

        if (character >= CODUO_CRT_OUTPUT_FIRST_CLASSIFIED && character <= CODUO_CRT_OUTPUT_LAST_CLASSIFIED)
            characterClass = (coduo_crt_output_class_t)(coduo_crt_output_lookup[character - CODUO_CRT_OUTPUT_FIRST_CLASSIFIED] & CODUO_CRT_OUTPUT_CLASS_MASK);
        /* Host C99 width modifiers act as size characters inside a conversion. */
        if (state != CODUO_CRT_STATE_NORMAL && state != CODUO_CRT_STATE_TYPE &&
            (character == 'z' || character == 'j' || character == 't'))
            characterClass = CODUO_CRT_CLASS_SIZE;
        state = (coduo_crt_output_state_t)(coduo_crt_output_lookup[characterClass * CODUO_CRT_STATE_COUNT + state] >> CODUO_CRT_OUTPUT_STATE_SHIFT);

        switch (state) {
        case CODUO_CRT_STATE_NORMAL:
            conversion.wide = 0;
            coduo_crt_output_char(stream, character);
            break;
        case CODUO_CRT_STATE_PERCENT:
            conversion.width = 0;
            conversion.prefixLength = 0;
            conversion.wide = 0;
            conversion.noOutput = 0;
            conversion.flags = 0;
            conversion.precision = CODUO_CRT_OUTPUT_NO_PRECISION;
            conversion.hostWidth = CODUO_CRT_HOST_WIDTH_NONE;
            break;
        case CODUO_CRT_STATE_FLAG:
            switch (character) {
            case ' ':
                conversion.flags |= CODUO_CRT_OUTPUT_SIGN_SPACE;
                break;
            case '#':
                conversion.flags |= CODUO_CRT_OUTPUT_ALTERNATE;
                break;
            case '+':
                conversion.flags |= CODUO_CRT_OUTPUT_SIGN;
                break;
            case '-':
                conversion.flags |= CODUO_CRT_OUTPUT_LEFT;
                break;
            case '0':
                conversion.flags |= CODUO_CRT_OUTPUT_LEAD_ZERO;
                break;
            default:
                break;
            }
            break;
        case CODUO_CRT_STATE_WIDTH:
            if (character == '*') {
                conversion.width = va_arg(*arguments, int);
                if (conversion.width < 0) {
                    conversion.flags |= CODUO_CRT_OUTPUT_LEFT;
                    conversion.width = coduo_int32_from_bits(0u - coduo_int32_bits(conversion.width));
                }
            } else {
                conversion.width = coduo_int32_from_bits(coduo_int32_bits(conversion.width) * CODUO_CRT_OUTPUT_DECIMAL_BASE + (uint32_t)(character - '0'));
            }
            break;
        case CODUO_CRT_STATE_DOT:
            conversion.precision = 0;
            break;
        case CODUO_CRT_STATE_PRECISION:
            if (character == '*') {
                conversion.precision = va_arg(*arguments, int);
                if (conversion.precision < 0)
                    conversion.precision = CODUO_CRT_OUTPUT_NO_PRECISION;
            } else {
                conversion.precision = coduo_int32_from_bits(coduo_int32_bits(conversion.precision) * CODUO_CRT_OUTPUT_DECIMAL_BASE + (uint32_t)(character - '0'));
            }
            break;
        case CODUO_CRT_STATE_SIZE:
            switch (character) {
            case 'I':
                if (format[0] == '6' && format[1] == '4') {
                    format += 2;
                    conversion.flags |= CODUO_CRT_OUTPUT_INT64;
                } else if (format[0] == '3' && format[1] == '2') {
                    format += 2;
                    conversion.flags &= ~CODUO_CRT_OUTPUT_INT64;
                } else if (format[0] != 'd' && format[0] != 'i' && format[0] != 'o' && format[0] != 'u' &&
                           format[0] != 'x' && format[0] != 'X') {
                    state = CODUO_CRT_STATE_NORMAL;
                    conversion.wide = 0;
                    coduo_crt_output_char(stream, character);
                }
                break;
            case 'h':
                conversion.flags |= CODUO_CRT_OUTPUT_SHORT;
                break;
            case 'l':
                conversion.flags |= CODUO_CRT_OUTPUT_LONG;
                conversion.hostWidth = conversion.hostWidth == CODUO_CRT_HOST_WIDTH_NONE ? CODUO_CRT_HOST_WIDTH_LONG
                                                                                          : CODUO_CRT_HOST_WIDTH_LONG_LONG;
                break;
            case 'w':
                conversion.flags |= CODUO_CRT_OUTPUT_WIDE_CHAR;
                break;
            case 'z':
                conversion.hostWidth = CODUO_CRT_HOST_WIDTH_SIZE;
                break;
            case 'j':
                conversion.hostWidth = CODUO_CRT_HOST_WIDTH_INTMAX;
                break;
            case 't':
                conversion.hostWidth = CODUO_CRT_HOST_WIDTH_PTRDIFF;
                break;
            default:
                break;
            }
            break;
        case CODUO_CRT_STATE_TYPE:
            switch (character) {
            case 'C':
                if ((conversion.flags & (CODUO_CRT_OUTPUT_SHORT | CODUO_CRT_OUTPUT_LONG | CODUO_CRT_OUTPUT_WIDE_CHAR)) == 0)
                    conversion.flags |= CODUO_CRT_OUTPUT_WIDE_CHAR;
                coduo_crt_output_character(&conversion, buffer, arguments);
                break;
            case 'c':
                coduo_crt_output_character(&conversion, buffer, arguments);
                break;
            case 'Z':
                coduo_crt_output_counted(&conversion, arguments);
                break;
            case 'S':
                if ((conversion.flags & (CODUO_CRT_OUTPUT_SHORT | CODUO_CRT_OUTPUT_LONG | CODUO_CRT_OUTPUT_WIDE_CHAR)) == 0)
                    conversion.flags |= CODUO_CRT_OUTPUT_WIDE_CHAR;
                coduo_crt_output_text(&conversion, arguments);
                break;
            case 's':
                coduo_crt_output_text(&conversion, arguments);
                break;
            case 'E':
            case 'G':
            case 'e':
            case 'f':
            case 'g':
                coduo_crt_output_float(&conversion, buffer, character, arguments);
                break;
            case 'd':
            case 'i':
                conversion.flags |= CODUO_CRT_OUTPUT_SIGNED;
                coduo_crt_output_integer(&conversion, buffer, CODUO_CRT_OUTPUT_DECIMAL_BASE, 0, 0, arguments);
                break;
            case 'u':
                coduo_crt_output_integer(&conversion, buffer, CODUO_CRT_OUTPUT_DECIMAL_BASE, 0, 0, arguments);
                break;
            case 'o':
                if ((conversion.flags & CODUO_CRT_OUTPUT_ALTERNATE) != 0)
                    conversion.flags |= CODUO_CRT_OUTPUT_FORCE_OCTAL;
                coduo_crt_output_integer(&conversion, buffer, CODUO_CRT_OUTPUT_OCTAL_BASE, 0, 0, arguments);
                break;
            case 'p':
            case 'X':
            case 'x': {
                const int pointer = character == 'p';
                const int32_t hexAdjust = character == 'x' ? CODUO_CRT_OUTPUT_HEX_LOWER_ADJUST : CODUO_CRT_OUTPUT_HEX_UPPER_ADJUST;

                if (pointer)
                    conversion.precision = CODUO_CRT_OUTPUT_POINTER_PRECISION;
                if ((conversion.flags & CODUO_CRT_OUTPUT_ALTERNATE) != 0) {
                    conversion.prefix[0] = '0';
                    conversion.prefix[1] = (char)(hexAdjust + CODUO_CRT_OUTPUT_HEX_PREFIX_BIAS);
                    conversion.prefixLength = CODUO_CRT_OUTPUT_PREFIX_SIZE;
                }
                coduo_crt_output_integer(&conversion, buffer, CODUO_CRT_OUTPUT_HEX_BASE, hexAdjust, pointer, arguments);
                break;
            }
            case 'n':
                coduo_crt_output_count(&conversion, stream->written, arguments);
                break;
            default:
                break;
            }
            coduo_crt_output_emit(stream, &conversion);
            break;
        default:
            break;
        }
    }
    return stream->written;
}

/*
 * NOT_FROM_ORIGINAL_SOURCE
 *
 * Visual C++ 7.1 _vsnprintf (game 0x2005a794): an exact fit returns count
 * without a terminator; longer output writes count bytes and returns -1.
 * Shorter output is terminated and returns its length. The attempted final
 * terminator does not change the formatter's saved return value, including
 * empty output with count == 0. A null destination only counts.
 */
int coduo_crt_vsnprintf(char *destination, size_t count,
                        const char *format, va_list arguments)
{
    coduo_crt_output_stream_t stream = {NULL, destination, (uint32_t)count, 0};
    va_list formatArguments;
    int32_t result;

    va_copy(formatArguments, arguments);
    result = coduo_crt_output(&stream, format, &formatArguments);
    va_end(formatArguments);
    if (destination != NULL) {
        stream.remaining -= 1u;
        if (coduo_int32_from_bits(stream.remaining) >= 0)
            *stream.cursor = '\0';
    }
    return result;
}

/* NOT_FROM_ORIGINAL_SOURCE: variadic legacy-MSVC formatting entry. */
int coduo_crt_snprintf(char *destination, size_t count,
                       const char *format, ...)
{
    va_list arguments;
    int result;

    va_start(arguments, format);
    result = coduo_crt_vsnprintf(destination, count, format, arguments);
    va_end(arguments);
    return result;
}

/*
 * NOT_FROM_ORIGINAL_SOURCE
 *
 * Stream entry for the original fprintf, vfprintf and printf callers, which
 * reach the same _output body as the string formatters and write each byte to
 * the stream. Returns the byte count written, or -1 after a failed write.
 */
int coduo_crt_vfprintf(FILE *stream, const char *format, va_list arguments)
{
    coduo_crt_output_stream_t output = {stream, NULL, 0, 0};
    va_list formatArguments;
    int32_t result;

    va_copy(formatArguments, arguments);
    result = coduo_crt_output(&output, format, &formatArguments);
    va_end(formatArguments);
    return result;
}

/* NOT_FROM_ORIGINAL_SOURCE: variadic stream formatting entry. */
int coduo_crt_fprintf(FILE *stream, const char *format, ...)
{
    va_list arguments;
    int result;

    va_start(arguments, format);
    result = coduo_crt_vfprintf(stream, format, arguments);
    va_end(arguments);
    return result;
}
