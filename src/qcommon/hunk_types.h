#ifndef QCOMMON_HUNK_TYPES_H
#define QCOMMON_HUNK_TYPES_H

#include <stddef.h>
#include <stdint.h>

#if defined(__cplusplus)
#define HUNK_TYPES_STATIC_ASSERT static_assert
#define HUNK_TYPES_ALIGNOF alignof
#else
#define HUNK_TYPES_STATIC_ASSERT _Static_assert
#define HUNK_TYPES_ALIGNOF _Alignof
#endif

#define HUNK_TEMP_MAGIC UINT32_C(0x89537892)
#define HUNK_TEMP_FREED_MAGIC UINT32_C(0x89537893)

enum {
    HUNK_ALIGNMENT = 32,
    HUNK_TEMP_ALIGNMENT = 16
};

/* CoDUOMP.exe and coduo_lnxded agree on the complete 0x18-byte i386 debug
 * log node: size +0x00, printed +0x04, next +0x08, label +0x0c, source file
 * +0x10, and source line +0x14. Linux Hunk_Log at 0x0806bd84 walks the
 * linked records and Hunk_SmallLog at 0x0806bedd groups them by source. */
typedef struct hunk_log_block_s {
    size_t size;
    uint8_t printed;
    uint8_t padding05[3];
    struct hunk_log_block_s *next;
    const char *label;
    const char *sourceFile;
    int32_t sourceLine;
} hunk_log_block_t;

/* Both original i386 engines reserve a 0x10-byte header before temporary
 * hunk payloads and access only magic +0x00 and the size delta +0x04. Native
 * hosts widen the size field while retaining the same 16-byte header extent. */
typedef struct hunk_temp_header_s {
    uint32_t magic;
    size_t sizeDelta;
#if UINTPTR_MAX == UINT32_MAX
    uint8_t unused08[8];
#endif
} hunk_temp_header_t;

/* One side of the hunk (Quake 3 hunkUsed_t). Windows keeps the high side at
 * 0x00967874 and the low side at 0x0096788c, with the hunk log list and file
 * between them; Linux keeps the same four cursors per side. Native hosts widen
 * the cursors to size_t. */
typedef struct hunkUsed_s {
    size_t mark;
    size_t tempMark;
    size_t permanent;
    size_t temp;
} hunkUsed_t;

#if UINTPTR_MAX == UINT32_MAX
HUNK_TYPES_STATIC_ASSERT(HUNK_TYPES_ALIGNOF(hunk_log_block_t) == 4,
               "i386 hunk-log block alignment changed");
HUNK_TYPES_STATIC_ASSERT(sizeof(hunk_log_block_t) == 0x18,
               "i386 hunk-log block extent changed");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_log_block_t, size) == 0x00,
               "i386 hunk-log size moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_log_block_t, printed) == 0x04,
               "i386 hunk-log printed flag moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_log_block_t, next) == 0x08,
               "i386 hunk-log link moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_log_block_t, label) == 0x0c,
               "i386 hunk-log label moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_log_block_t, sourceFile) == 0x10,
               "i386 hunk-log source file moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_log_block_t, sourceLine) == 0x14,
               "i386 hunk-log source line moved");
HUNK_TYPES_STATIC_ASSERT(HUNK_TYPES_ALIGNOF(hunk_temp_header_t) == 4,
               "i386 hunk temporary-header alignment changed");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_temp_header_t, magic) == 0x00,
               "i386 hunk temporary magic moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_temp_header_t, sizeDelta) == 0x04,
               "i386 hunk temporary size delta moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunk_temp_header_t, unused08) == 0x08,
               "i386 hunk temporary unused tail moved");
HUNK_TYPES_STATIC_ASSERT(sizeof(hunkUsed_t) == 0x10,
               "i386 hunk side extent changed");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunkUsed_t, mark) == 0x00,
               "i386 hunk mark moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunkUsed_t, tempMark) == 0x04,
               "i386 hunk temporary mark moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunkUsed_t, permanent) == 0x08,
               "i386 hunk permanent use moved");
HUNK_TYPES_STATIC_ASSERT(offsetof(hunkUsed_t, temp) == 0x0c,
               "i386 hunk temporary use moved");
#endif
HUNK_TYPES_STATIC_ASSERT(sizeof(hunk_temp_header_t) == 0x10,
               "hunk temporary-header extent changed");

#undef HUNK_TYPES_STATIC_ASSERT
#undef HUNK_TYPES_ALIGNOF

#endif
