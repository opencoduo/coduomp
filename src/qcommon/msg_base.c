#include "msg.h"

#include "compat/coduo_fp_conversion.h"
#include "huffman.h"
#include "q_string.h"
#include "qcommon_limits.h"

#include <stdint.h>
#include <string.h>

enum {
    MSG_WRITE_BITS_REQUIRED_SPACE = 4,
    MSG_WORD_BIT_INDEX_MASK = 31,
    MSG_BYTE_MASK = 255,
    MSG_SHORT_MASK = 65535,
    MSG_READ_OVERFLOW_VALUE = -1
};

#define MSG_ANGLE_TO_BYTE_SCALE 0.7111111283302307f
#define MSG_ANGLE_TO_SHORT_SCALE 182.04444885253906f
#define MSG_ANGLE16_FROM_SHORT_SCALE 0.0054931640625f

void Com_Printf(const char *format, ...);

/*
 * Complete base message cursor and primitive-codec subsystem.
 *
 * CoDUOMP.exe 0x004495a0..0x00449dd0 and coduo_lnxded
 * 0x0808012c..0x08080b14 agree on the msg_t state transitions, wire byte
 * order, capacity decisions, string limits and cleaning, and the three
 * independent static reader buffers. Compiler inlining and calling-convention
 * differences do not alter those results. The angle writers retain the only
 * observable arithmetic/conversion differences as complete platform bodies.
 */
static char msg_readString[MAX_STRING_CHARS];
static char msg_readBigString[BIG_INFO_STRING];
static char msg_readStringLine[MAX_STRING_CHARS];

void MSG_Init(msg_t *message, uint8_t *data, int32_t maxsize)
{
    if (msgInit == qfalse) {
        MSG_initHuffman();
    }

    memset(message, 0, sizeof(*message));
    message->data = data;
    message->maxsize = maxsize;
}

void MSG_BeginReading(msg_t *message)
{
    message->readcount = 0;
    message->bit = 0;
}

void MSG_WriteBits(msg_t *message, int32_t value, int32_t bitCount)
{
    int32_t bitInByte;
    uint32_t valueBits;

    if ((int32_t)((uint32_t)message->maxsize - (uint32_t)message->cursize) < MSG_WRITE_BITS_REQUIRED_SPACE) {
        message->overflowed = qtrue;
        return;
    }

    valueBits = (uint32_t)value;
    while (bitCount) {
        bitInByte = message->bit & 7;
        if (!bitInByte) {
            message->bit = (int32_t)((uint32_t)message->cursize << 3U);
            message->data[message->cursize] = 0;
            message->cursize++;
        }
        if (valueBits & UINT32_C(1)) {
            message->data[message->bit >> 3] |= (uint8_t)(UINT32_C(1) << bitInByte);
        }
        message->bit++;
        /* Both i386 bodies use SAR. Preserve its sign fill without depending
         * on implementation-defined right shift of a negative C value. */
        valueBits = (valueBits >> 1U) | (valueBits & UINT32_C(0x80000000));
        bitCount--;
    }
}

void MSG_WriteBit0(msg_t *message)
{
    if (message->cursize >= message->maxsize) {
        message->overflowed = qtrue;
        return;
    }

    if ((message->bit & 7) == 0) {
        message->bit = (int32_t)((uint32_t)message->cursize << 3U);
        message->data[message->cursize] = 0;
        ++message->cursize;
    }
    ++message->bit;
}

void MSG_WriteBit1(msg_t *message)
{
    int32_t bitInByte;

    if (message->cursize >= message->maxsize) {
        message->overflowed = qtrue;
        return;
    }

    bitInByte = message->bit & 7;
    if (bitInByte == 0) {
        message->bit = (int32_t)((uint32_t)message->cursize << 3U);
        message->data[message->cursize] = 0;
        ++message->cursize;
    }
    message->data[message->bit >> 3] |=
        (uint8_t)(UINT32_C(1) << bitInByte);
    ++message->bit;
}

int32_t MSG_ReadBits(msg_t *msg, int32_t bits)
{
    uint32_t value;
    int32_t bitIndex;
    int32_t i;

    value = 0;
    for (i = 0; i < bits; i++) {
        bitIndex = msg->bit & 7;
        if (!bitIndex) {
            /* NOT_FROM_ORIGINAL_SOURCE: crossing the declared message extent
             * publishes the established overflow cursor and no fabricated
             * bits. */
            if (msg->readcount < 0 || msg->readcount >= msg->cursize) {
                msg->readcount = msg->cursize + 1;
                return 0;
            }
            msg->bit = (int32_t)((uint32_t)msg->readcount << 3U);
            msg->readcount++;
        }

        if (msg->bit < 0 || (msg->bit >> 3) >= msg->cursize) {
            msg->readcount = msg->cursize + 1;
            return 0;
        }
        value |= (uint32_t)((msg->data[msg->bit >> 3] >> bitIndex) & 1) << ((uint32_t)i & MSG_WORD_BIT_INDEX_MASK);
        msg->bit++;
    }

    return (int32_t)value;
}

int32_t MSG_ReadBit(msg_t *message)
{
    const int32_t bitInByte = message->bit & 7;
    int32_t bit;

    if (bitInByte == 0) {
        /* NOT_FROM_ORIGINAL_SOURCE: an unavailable source byte publishes the
         * established overflow cursor used by callers. */
        if (message->readcount < 0 ||
            message->readcount >= message->cursize) {
            message->readcount = message->cursize + 1;
            return 0;
        }
        message->bit = (int32_t)((uint32_t)message->readcount << 3U);
        ++message->readcount;
    }

    if (message->bit < 0 ||
        (message->bit >> 3) >= message->cursize) {
        message->readcount = message->cursize + 1;
        return 0;
    }
    bit = (message->data[message->bit >> 3] >> bitInByte) & 1;
    ++message->bit;
    return bit;
}

void MSG_WriteByte(msg_t *message, int32_t value)
{
    if (message->cursize < message->maxsize) {
        message->data[message->cursize++] = (uint8_t)value;
    } else {
        message->overflowed = qtrue;
    }
}

void MSG_WriteData(msg_t *buf, const void *data, int32_t length)
{
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (length < 0 || buf->cursize < 0 || buf->cursize > buf->maxsize || length > buf->maxsize - buf->cursize) {
        buf->overflowed = qtrue;
        return;
    }

    if (length > 0)
        memcpy(buf->data + buf->cursize, data, (size_t)length);
    buf->cursize += length;
}

void MSG_WriteShort(msg_t *msg, int32_t c)
{
    int32_t newsize;

    newsize = (int32_t)((uint32_t)msg->cursize + 2U);
    if (newsize <= msg->maxsize) {
        msg->data[msg->cursize] = (uint8_t)c;
        msg->data[msg->cursize + 1] = (uint8_t)((uint32_t)c >> 8U);
        msg->cursize = newsize;
    } else {
        msg->overflowed = qtrue;
    }
}

void MSG_WriteLong(msg_t *msg, int32_t c)
{
    int32_t newsize;

    newsize = (int32_t)((uint32_t)msg->cursize + 4U);
    if (newsize <= msg->maxsize) {
        msg->data[msg->cursize] = (uint8_t)c;
        msg->data[msg->cursize + 1] = (uint8_t)((uint32_t)c >> 8U);
        msg->data[msg->cursize + 2] = (uint8_t)((uint32_t)c >> 16U);
        msg->data[msg->cursize + 3] = (uint8_t)((uint32_t)c >> 24U);
        msg->cursize = newsize;
    } else {
        msg->overflowed = qtrue;
    }
}

void MSG_WriteString(msg_t *message, const char *string)
{
    int32_t length;
    int32_t index;
    char sanitized[MAX_STRING_CHARS];

    if (string) {
        length = (int32_t)(uint32_t)strlen(string);
        if (length >= MAX_STRING_CHARS) {
            Com_Printf("MSG_WriteString: MAX_STRING_CHARS");
        } else {
            for (index = 0; index < length; ++index) {
                sanitized[index] = (char)Q_CleanCharacter((uint8_t)string[index]);
            }
            sanitized[length] = '\0';
            MSG_WriteData(message, sanitized, length + 1);
            return;
        }
    }
    MSG_WriteData(message, "", 1);
}

void MSG_WriteBigString(msg_t *message, const char *string)
{
    char sanitized[BIG_INFO_STRING];
    int32_t length;
    int32_t index;

    if (string == NULL) {
        MSG_WriteData(message, "", 1);
        return;
    }

    length = (int32_t)(uint32_t)strlen(string);
    if (length >= BIG_INFO_STRING) {
        Com_Printf("MSG_WriteString: BIG_INFO_STRING");
        MSG_WriteData(message, "", 1);
        return;
    }

    Q_strncpyz(sanitized, string, BIG_INFO_STRING);
    for (index = 0; index < length; ++index) {
        sanitized[index] = (char)Q_CleanCharacter((uint8_t)sanitized[index]);
    }
    MSG_WriteData(message, sanitized, length + 1);
}

void MSG_WriteAngle(msg_t *message, float angle)
{
    int32_t packed;

    /* CoDUOMP.exe 0x00449b50 checks capacity before FLD angle, multiplies by
     * the pre-rounded binary32 reciprocal 0x3f360b61, and consumes the low
     * byte of `_ftol2`'s signed-qword result. */
    if (message->cursize >= message->maxsize) {
        message->overflowed = qtrue;
        return;
    }

    packed = coduo_fp_to_i32_extended(
        (WIDE_FLOAT)angle * (WIDE_FLOAT)MSG_ANGLE_TO_BYTE_SCALE);
    message->data[message->cursize++] = (uint8_t)packed;
}

void MSG_WriteAngle16(msg_t *message, float angle)
{
    const int32_t end = (int32_t)((uint32_t)message->cursize + 2U);
    int32_t packed;

    /* CoDUOMP.exe 0x00449b80 performs the capacity decision before entering
     * the x87 domain. */
    if (end > message->maxsize) {
        message->overflowed = qtrue;
        return;
    }

    packed = coduo_fp_to_i32_extended(
        (WIDE_FLOAT)angle * (WIDE_FLOAT)MSG_ANGLE_TO_SHORT_SCALE);
    message->data[message->cursize] = (uint8_t)packed;
    message->data[message->cursize + 1] = (uint8_t)((uint32_t)packed >> 8U);
    message->cursize = end;
}

int32_t MSG_ReadByte(msg_t *msg)
{
    int32_t c;

    if (msg->readcount < msg->cursize) {
        c = msg->data[msg->readcount];
        msg->readcount++;
        return c;
    }
    return MSG_READ_OVERFLOW_VALUE;
}

int32_t MSG_ReadShort(msg_t *msg)
{
    int32_t newcount;
    int16_t c;

    newcount = (int32_t)((uint32_t)msg->readcount + 2U);
    if (newcount <= msg->cursize) {
        c = (int16_t)((uint16_t)msg->data[msg->readcount] | (uint16_t)((uint16_t)msg->data[msg->readcount + 1] << 8U));
        msg->readcount = newcount;
        return c;
    }
    return MSG_READ_OVERFLOW_VALUE;
}

int32_t MSG_ReadLong(msg_t *msg)
{
    int32_t newcount;
    int32_t c;

    newcount = (int32_t)((uint32_t)msg->readcount + 4U);
    if (newcount <= msg->cursize) {
        c = (int32_t)((uint32_t)msg->data[msg->readcount] | ((uint32_t)msg->data[msg->readcount + 1] << 8U) |
                      ((uint32_t)msg->data[msg->readcount + 2] << 16U) | ((uint32_t)msg->data[msg->readcount + 3] << 24U));
        msg->readcount = newcount;
        return c;
    }
    return MSG_READ_OVERFLOW_VALUE;
}

char *MSG_ReadString(msg_t *message)
{
    int32_t length;
    int32_t character;

    length = 0;
    while (message->readcount < message->cursize) {
        character = MSG_ReadByte(message);
        if (character == MSG_READ_OVERFLOW_VALUE || character == '\0') {
            break;
        }
        /* NOT_FROM_ORIGINAL_SOURCE: retain the bounded result prefix while
         * consuming the complete wire string through its terminator. */
        if (length < MAX_STRING_CHARS - 1) {
            msg_readString[length++] = (char)Q_CleanCharacter((uint8_t)character);
        }
    }

    msg_readString[length] = '\0';
    return msg_readString;
}

char *MSG_ReadBigString(msg_t *message)
{
    int32_t length;
    int32_t character;

    length = 0;
    while (message->readcount < message->cursize) {
        character = MSG_ReadByte(message);
        if (character == MSG_READ_OVERFLOW_VALUE || character == '\0') {
            break;
        }
        if (character == '%') {
            character = '.';
        }
        /* NOT_FROM_ORIGINAL_SOURCE: preserve the bounded sanitized prefix
         * while consuming through the wire NUL. */
        if (length < BIG_INFO_STRING - 1) {
            msg_readBigString[length++] = (char)Q_CleanCharacter((uint8_t)character);
        }
    }

    msg_readBigString[length] = '\0';
    return msg_readBigString;
}

char *MSG_ReadStringLine(msg_t *message)
{
    int32_t length;
    int32_t character;

    length = 0;
    while (message->readcount < message->cursize) {
        character = MSG_ReadByte(message);
        if (character == MSG_READ_OVERFLOW_VALUE || character == '\0' || character == '\n') {
            break;
        }
        /* NOT_FROM_ORIGINAL_SOURCE: retain the bounded line prefix while
         * consuming through newline or NUL. */
        if (length < MAX_STRING_CHARS - 1) {
            msg_readStringLine[length++] = (char)Q_CleanCharacter((uint8_t)(character == '%' ? '.' : character));
        }
    }

    msg_readStringLine[length] = '\0';
    return msg_readStringLine;
}

float MSG_ReadAngle16(msg_t *message)
{
    /* The scale is exactly 45/8192. Every int16 product is exactly
     * representable in binary32, so the Windows/Linux x87 precision policy
     * cannot change this result. */
    return (float)MSG_ReadShort(message) * MSG_ANGLE16_FROM_SHORT_SCALE;
}

void MSG_ReadData(msg_t *msg, void *data, int32_t len)
{
    int32_t newcount;

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (len < 0) {
        Com_Printf("MSG_ReadData: negative length %i\n", len);
        return;
    }

    newcount = (int32_t)((uint32_t)msg->readcount + (uint32_t)len);
    if (newcount <= msg->cursize) {
        memcpy(data, msg->data + msg->readcount, (size_t)(uint32_t)len);
        msg->readcount = newcount;
    } else {
        memset(data, 0xff, (size_t)(uint32_t)len);
    }
}

#undef MSG_ANGLE16_FROM_SHORT_SCALE
#undef MSG_ANGLE_TO_SHORT_SCALE
#undef MSG_ANGLE_TO_BYTE_SCALE
