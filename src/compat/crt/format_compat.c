#include "compat/crt/format_compat.h"
#include "compat/crt/msvc_compat.h"
#include "compat/coduo_int32_bits.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* _output flag bits (game RVAs 5ade4..5ae2b). */
enum {
    CODUO_CRT_OUTPUT_SIGN = 0x01,
    CODUO_CRT_OUTPUT_SIGN_SPACE = 0x02,
    CODUO_CRT_OUTPUT_LEFT = 0x04,
    CODUO_CRT_OUTPUT_LEAD_ZERO = 0x08,
    CODUO_CRT_OUTPUT_ALTERNATE = 0x80,
    CODUO_CRT_OUTPUT_NEGATIVE = 0x100
};

enum {
    CODUO_CRT_OUTPUT_NO_PRECISION = -1,
    CODUO_CRT_OUTPUT_DECIMAL_BASE = 10,
    CODUO_CRT_OUTPUT_HOST_FORMAT_SIZE = 64,
    CODUO_CRT_OUTPUT_HOST_TEXT_SIZE = 128
};

/* Argument widths recognized when delegating a non-floating conversion. */
typedef enum {
    CODUO_CRT_LENGTH_DEFAULT,
    CODUO_CRT_LENGTH_CHAR,
    CODUO_CRT_LENGTH_SHORT,
    CODUO_CRT_LENGTH_LONG,
    CODUO_CRT_LENGTH_LONG_LONG,
    CODUO_CRT_LENGTH_LONG_DOUBLE,
    CODUO_CRT_LENGTH_INTMAX,
    CODUO_CRT_LENGTH_SIZE,
    CODUO_CRT_LENGTH_PTRDIFF
} coduo_crt_output_length_t;

typedef struct {
    int flags;
    int widthStar;
    int32_t width;
    int precisionStar;
    int32_t precision;
    coduo_crt_output_length_t length;
    char conversion;
} coduo_crt_output_spec_t;

/* Bounded string stream: bytes beyond count are counted, not stored. A null
 * destination only counts, as retail _vsnprintf does for a null buffer. */
typedef struct {
    char *destination;
    size_t count;
    size_t length;
    int failed;
} coduo_crt_output_t;

/* NOT_FROM_ORIGINAL_SOURCE: parse one conversion after '%': flags, width,
 * precision and length, accepting the host spellings used by maintained
 * source in addition to the original I64/I32/w modifiers. */
static const char *coduo_crt_output_parse(const char *cursor, coduo_crt_output_spec_t *spec)
{
    uint32_t value;

    memset(spec, 0, sizeof(*spec));
    spec->precision = CODUO_CRT_OUTPUT_NO_PRECISION;
    for (;; ++cursor) {
        if (*cursor == '-')
            spec->flags |= CODUO_CRT_OUTPUT_LEFT;
        else if (*cursor == '+')
            spec->flags |= CODUO_CRT_OUTPUT_SIGN;
        else if (*cursor == ' ')
            spec->flags |= CODUO_CRT_OUTPUT_SIGN_SPACE;
        else if (*cursor == '#')
            spec->flags |= CODUO_CRT_OUTPUT_ALTERNATE;
        else if (*cursor == '0')
            spec->flags |= CODUO_CRT_OUTPUT_LEAD_ZERO;
        else
            break;
    }
    if (*cursor == '*') {
        spec->widthStar = 1;
        ++cursor;
    } else {
        for (value = 0; *cursor >= '0' && *cursor <= '9'; ++cursor)
            value = value * CODUO_CRT_OUTPUT_DECIMAL_BASE + (uint32_t)(*cursor - '0');
        spec->width = coduo_int32_from_bits(value);
    }
    if (*cursor == '.') {
        ++cursor;
        if (*cursor == '*') {
            spec->precisionStar = 1;
            ++cursor;
        } else {
            for (value = 0; *cursor >= '0' && *cursor <= '9'; ++cursor)
                value = value * CODUO_CRT_OUTPUT_DECIMAL_BASE + (uint32_t)(*cursor - '0');
            spec->precision = coduo_int32_from_bits(value);
        }
    }
    switch (*cursor) {
    case 'h':
        ++cursor;
        spec->length = CODUO_CRT_LENGTH_SHORT;
        if (*cursor == 'h') {
            ++cursor;
            spec->length = CODUO_CRT_LENGTH_CHAR;
        }
        break;
    case 'l':
        ++cursor;
        spec->length = CODUO_CRT_LENGTH_LONG;
        if (*cursor == 'l') {
            ++cursor;
            spec->length = CODUO_CRT_LENGTH_LONG_LONG;
        }
        break;
    case 'w':
        ++cursor;
        spec->length = CODUO_CRT_LENGTH_LONG;
        break;
    case 'q':
        ++cursor;
        spec->length = CODUO_CRT_LENGTH_LONG_LONG;
        break;
    case 'L':
        ++cursor;
        spec->length = CODUO_CRT_LENGTH_LONG_DOUBLE;
        break;
    case 'j':
        ++cursor;
        spec->length = CODUO_CRT_LENGTH_INTMAX;
        break;
    case 'z':
        ++cursor;
        spec->length = CODUO_CRT_LENGTH_SIZE;
        break;
    case 't':
        ++cursor;
        spec->length = CODUO_CRT_LENGTH_PTRDIFF;
        break;
    case 'I':
        ++cursor;
        if (cursor[0] == '6' && cursor[1] == '4') {
            cursor += 2;
            spec->length = CODUO_CRT_LENGTH_LONG_LONG;
        } else if (cursor[0] == '3' && cursor[1] == '2') {
            cursor += 2;
        }
        break;
    default:
        break;
    }
    spec->conversion = *cursor;
    return cursor;
}

/* NOT_FROM_ORIGINAL_SOURCE: the _output floating conversions e, E, f, g, G. */
static int coduo_crt_output_is_float(char conversion)
{
    return conversion == 'e' || conversion == 'E' || conversion == 'f' || conversion == 'g' || conversion == 'G';
}

/* NOT_FROM_ORIGINAL_SOURCE: whether a format reaches the floating case. */
static int coduo_crt_output_has_float(const char *format)
{
    coduo_crt_output_spec_t spec;

    while ((format = strchr(format, '%')) != NULL) {
        format = coduo_crt_output_parse(format + 1, &spec);
        if (spec.conversion == '\0')
            return 0;
        if (coduo_crt_output_is_float(spec.conversion))
            return 1;
        ++format;
    }
    return 0;
}

/* NOT_FROM_ORIGINAL_SOURCE: write_string/write_char into the bounded stream. */
static void coduo_crt_output_write(coduo_crt_output_t *output, const char *text, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        if (output->destination != NULL && output->length < output->count)
            output->destination[output->length] = text[i];
        ++output->length;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: write_multi_char; a nonpositive count writes nothing. */
static void coduo_crt_output_repeat(coduo_crt_output_t *output, char character, int32_t count)
{
    while (count-- > 0)
        coduo_crt_output_write(output, &character, 1);
}

/* NOT_FROM_ORIGINAL_SOURCE: game RVAs 5b034..5b1f8 and the common sign,
 * padding and text emission at 5b3d8..5b4d9. A leading '-' in the converted
 * text becomes the sign prefix; otherwise '+' then ' ' apply. Padding is the
 * width less prefix and text: spaces before the prefix unless '-' or '0' was
 * given, zeros after it for '0' without '-', and spaces after the text for
 * '-'. */
static void coduo_crt_output_float(coduo_crt_output_t *output, const coduo_crt_output_spec_t *spec, double value)
{
    char text[CODUO_CRT_FLOAT_TEXT_SIZE];
    const char *body = text;
    int flags = spec->flags;
    char prefix = '\0';
    uint32_t padding;

    coduo_crt_format_float(text, value, spec->conversion, spec->precision, (flags & CODUO_CRT_OUTPUT_ALTERNATE) != 0);
    if (*body == '-') {
        flags |= CODUO_CRT_OUTPUT_NEGATIVE;
        ++body;
    }
    if ((flags & CODUO_CRT_OUTPUT_NEGATIVE) != 0)
        prefix = '-';
    else if ((flags & CODUO_CRT_OUTPUT_SIGN) != 0)
        prefix = '+';
    else if ((flags & CODUO_CRT_OUTPUT_SIGN_SPACE) != 0)
        prefix = ' ';

    const size_t bodyLength = strlen(body);
    padding = coduo_int32_bits(spec->width) - (prefix != '\0') - (uint32_t)bodyLength;
    if ((flags & (CODUO_CRT_OUTPUT_LEFT | CODUO_CRT_OUTPUT_LEAD_ZERO)) == 0)
        coduo_crt_output_repeat(output, ' ', coduo_int32_from_bits(padding));
    if (prefix != '\0')
        coduo_crt_output_write(output, &prefix, 1);
    if ((flags & CODUO_CRT_OUTPUT_LEAD_ZERO) != 0 && (flags & CODUO_CRT_OUTPUT_LEFT) == 0)
        coduo_crt_output_repeat(output, '0', coduo_int32_from_bits(padding));
    coduo_crt_output_write(output, body, bodyLength);
    if ((flags & CODUO_CRT_OUTPUT_LEFT) != 0)
        coduo_crt_output_repeat(output, ' ', coduo_int32_from_bits(padding));
}

/* NOT_FROM_ORIGINAL_SOURCE: append one host-formatted conversion. */
static void coduo_crt_output_host(coduo_crt_output_t *output, const char *format, ...)
{
    char text[CODUO_CRT_OUTPUT_HOST_TEXT_SIZE];
    va_list arguments;
    int length;

    va_start(arguments, format);
    length = vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    if (length < 0) {
        output->failed = 1;
        return;
    }
    if ((size_t)length < sizeof(text)) {
        coduo_crt_output_write(output, text, (size_t)length);
        return;
    }

    char *const largeText = malloc((size_t)length + 1);
    if (largeText == NULL) {
        output->failed = 1;
        return;
    }
    va_start(arguments, format);
    length = vsnprintf(largeText, (size_t)length + 1, format, arguments);
    va_end(arguments);
    if (length < 0)
        output->failed = 1;
    else
        coduo_crt_output_write(output, largeText, (size_t)length);
    free(largeText);
}

/* NOT_FROM_ORIGINAL_SOURCE: rebuild a non-floating conversion with resolved
 * width and precision and format its argument with the host library. */
static void coduo_crt_output_delegate(coduo_crt_output_t *output, const coduo_crt_output_spec_t *spec, va_list *arguments)
{
    static const char *const lengthText[] = {"", "hh", "h", "l", "ll", "ll", "j", "z", "t"};
    char format[CODUO_CRT_OUTPUT_HOST_FORMAT_SIZE];
    int used = 0;
    const char conversion = spec->conversion;

    format[used++] = '%';
    if ((spec->flags & CODUO_CRT_OUTPUT_LEFT) != 0)
        format[used++] = '-';
    if ((spec->flags & CODUO_CRT_OUTPUT_SIGN) != 0)
        format[used++] = '+';
    if ((spec->flags & CODUO_CRT_OUTPUT_SIGN_SPACE) != 0)
        format[used++] = ' ';
    if ((spec->flags & CODUO_CRT_OUTPUT_ALTERNATE) != 0)
        format[used++] = '#';
    if ((spec->flags & CODUO_CRT_OUTPUT_LEAD_ZERO) != 0)
        format[used++] = '0';
    if (spec->width > 0)
        used += snprintf(format + used, sizeof(format) - (size_t)used, "%d", (int)spec->width);
    if (spec->precision >= 0)
        used += snprintf(format + used, sizeof(format) - (size_t)used, ".%d", (int)spec->precision);
    used += snprintf(format + used, sizeof(format) - (size_t)used, "%s%c", conversion == 'a' || conversion == 'A' || conversion == 'F' ? (spec->length == CODUO_CRT_LENGTH_LONG_DOUBLE ? "L" : "") : lengthText[spec->length], conversion);

    switch (conversion) {
    case 'd':
    case 'i':
        switch (spec->length) {
        case CODUO_CRT_LENGTH_LONG:
            coduo_crt_output_host(output, format, va_arg(*arguments, long));
            break;
        case CODUO_CRT_LENGTH_LONG_LONG:
        case CODUO_CRT_LENGTH_LONG_DOUBLE:
            coduo_crt_output_host(output, format, va_arg(*arguments, long long));
            break;
        case CODUO_CRT_LENGTH_INTMAX:
            coduo_crt_output_host(output, format, va_arg(*arguments, intmax_t));
            break;
        case CODUO_CRT_LENGTH_SIZE:
            coduo_crt_output_host(output, format, va_arg(*arguments, size_t));
            break;
        case CODUO_CRT_LENGTH_PTRDIFF:
            coduo_crt_output_host(output, format, va_arg(*arguments, ptrdiff_t));
            break;
        default:
            coduo_crt_output_host(output, format, va_arg(*arguments, int));
            break;
        }
        break;
    case 'o':
    case 'u':
    case 'x':
    case 'X':
        switch (spec->length) {
        case CODUO_CRT_LENGTH_LONG:
            coduo_crt_output_host(output, format, va_arg(*arguments, unsigned long));
            break;
        case CODUO_CRT_LENGTH_LONG_LONG:
        case CODUO_CRT_LENGTH_LONG_DOUBLE:
            coduo_crt_output_host(output, format, va_arg(*arguments, unsigned long long));
            break;
        case CODUO_CRT_LENGTH_INTMAX:
            coduo_crt_output_host(output, format, va_arg(*arguments, uintmax_t));
            break;
        case CODUO_CRT_LENGTH_SIZE:
            coduo_crt_output_host(output, format, va_arg(*arguments, size_t));
            break;
        case CODUO_CRT_LENGTH_PTRDIFF:
            coduo_crt_output_host(output, format, va_arg(*arguments, ptrdiff_t));
            break;
        default:
            coduo_crt_output_host(output, format, va_arg(*arguments, unsigned int));
            break;
        }
        break;
    case 'c':
        if (spec->length == CODUO_CRT_LENGTH_LONG)
            coduo_crt_output_host(output, format, (wint_t)va_arg(*arguments, int));
        else
            coduo_crt_output_host(output, format, va_arg(*arguments, int));
        break;
    case 's':
        if (spec->length == CODUO_CRT_LENGTH_LONG)
            coduo_crt_output_host(output, format, va_arg(*arguments, const wchar_t *));
        else
            coduo_crt_output_host(output, format, va_arg(*arguments, const char *));
        break;
    case 'p':
        coduo_crt_output_host(output, format, va_arg(*arguments, void *));
        break;
    case 'a':
    case 'A':
    case 'F':
        if (spec->length == CODUO_CRT_LENGTH_LONG_DOUBLE)
            coduo_crt_output_host(output, format, va_arg(*arguments, long double));
        else
            coduo_crt_output_host(output, format, va_arg(*arguments, double));
        break;
    case 'n':
        if (spec->length == CODUO_CRT_LENGTH_SHORT)
            *va_arg(*arguments, short *) = (short)output->length;
        else
            *va_arg(*arguments, int *) = (int)output->length;
        break;
    default:
        /* The retail state machine prints an unrecognized type character. */
        coduo_crt_output_write(output, &spec->conversion, 1);
        break;
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: a format with floating conversions is walked one
 * conversion at a time. Floating conversions use the retail CRT conversion and
 * padding; others are delegated to the host. As in _output (game RVAs
 * 5ad78..5b4f6), processing stops once a write exceeds the stream. A '*' width
 * below zero selects '-' and its magnitude (5ae30..5ae57); a '*' precision
 * below zero is absent (5ae7a..5ae9e). 'L' on a floating conversion reads
 * the host long double that maintained source passes; the retail module read
 * a double there. */
static void coduo_crt_output_format(coduo_crt_output_t *output, const char *format, va_list *arguments)
{
    coduo_crt_output_spec_t spec;

    while (*format != '\0' && output->length <= output->count && !output->failed) {
        if (*format != '%') {
            coduo_crt_output_write(output, format++, 1);
            continue;
        }
        format = coduo_crt_output_parse(format + 1, &spec);
        if (spec.conversion == '\0')
            break;
        ++format;
        if (spec.widthStar) {
            spec.width = va_arg(*arguments, int);
            if (spec.width < 0) {
                spec.flags |= CODUO_CRT_OUTPUT_LEFT;
                spec.width = coduo_int32_from_bits(0u - coduo_int32_bits(spec.width));
            }
        }
        if (spec.precisionStar) {
            spec.precision = va_arg(*arguments, int);
            if (spec.precision < 0)
                spec.precision = CODUO_CRT_OUTPUT_NO_PRECISION;
        }
        if (spec.conversion == '%') {
            coduo_crt_output_write(output, &spec.conversion, 1);
        } else if (coduo_crt_output_is_float(spec.conversion)) {
            const double value = spec.length == CODUO_CRT_LENGTH_LONG_DOUBLE
                ? (double)va_arg(*arguments, long double)
                : va_arg(*arguments, double);
            coduo_crt_output_float(output, &spec, value);
        } else {
            coduo_crt_output_delegate(output, &spec, arguments);
        }
    }
}

/*
 * NOT_FROM_ORIGINAL_SOURCE
 *
 * Preserve Visual C++ 7.1 _vsnprintf: an exact fit returns count without a
 * terminator; longer output writes count bytes and returns -1. Shorter output
 * is terminated and returns its length. The attempted final terminator does
 * not change the formatter's saved return value, including empty output with
 * count == 0. The one-byte-wider temporary preserves the final output byte
 * that host vsnprintf would otherwise replace with its terminator. Formats
 * with e, E, f, g or G conversions use the retail floating conversion above;
 * the engine, cgame, UI and game _output bodies are instruction-identical.
 */
int coduo_crt_vsnprintf(char *destination, size_t count,
                        const char *format, va_list arguments)
{
    va_list lengthArguments;
    va_list formatArguments;
    int required;

    if (coduo_crt_output_has_float(format)) {
        coduo_crt_output_t output = {destination, destination != NULL ? count : SIZE_MAX, 0, 0};

        va_copy(formatArguments, arguments);
        coduo_crt_output_format(&output, format, &formatArguments);
        va_end(formatArguments);
        if (output.failed || output.length > output.count) {
            return -1;
        }
        if (destination != NULL && output.length < count) {
            destination[output.length] = '\0';
        }
        return (int)output.length;
    }

    va_copy(lengthArguments, arguments);
    required = vsnprintf(NULL, 0, format, lengthArguments);
    va_end(lengthArguments);
    if (required < 0) {
        return -1;
    }

    if ((size_t)required < count) {
        va_copy(formatArguments, arguments);
        required = vsnprintf(destination, count, format, formatArguments);
        va_end(formatArguments);
        return required;
    }

    if (count != 0 && destination != NULL) {
        char *const outputPrefix = malloc(count + 1);

        if (outputPrefix == NULL) {
            return -1;
        }
        va_copy(formatArguments, arguments);
        required = vsnprintf(outputPrefix, count + 1, format, formatArguments);
        if (required >= 0) {
            memcpy(destination, outputPrefix, count);
        }
        va_end(formatArguments);
        free(outputPrefix);
    }
    return required >= 0 && (size_t)required == count ? required : -1;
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
 * reach the same _output body as the string formatters. Formats with e, E, f,
 * g or G conversions are formatted by the retail floating conversion above and
 * written as one block; other formats are written by the host stream
 * formatter. Returns the byte count written, or -1 on failure.
 */
int coduo_crt_vfprintf(FILE *stream, const char *format, va_list arguments)
{
    va_list lengthArguments;
    va_list formatArguments;
    int length;
    int result;

    if (!coduo_crt_output_has_float(format)) {
        va_copy(formatArguments, arguments);
        result = vfprintf(stream, format, formatArguments);
        va_end(formatArguments);
        return result;
    }

    va_copy(lengthArguments, arguments);
    length = coduo_crt_vsnprintf(NULL, 0, format, lengthArguments);
    va_end(lengthArguments);
    if (length < 0) {
        return -1;
    }

    char *const text = malloc((size_t)length + 1);
    if (text == NULL) {
        return -1;
    }
    va_copy(formatArguments, arguments);
    result = coduo_crt_vsnprintf(text, (size_t)length + 1, format, formatArguments);
    va_end(formatArguments);
    if (result == length && fwrite(text, 1, (size_t)length, stream) != (size_t)length) {
        result = -1;
    }
    free(text);
    return result == length ? result : -1;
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
