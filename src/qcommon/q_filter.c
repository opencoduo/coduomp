#include "q_string.h"

#include "compat/crt/msvc_compat.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>


enum {
    COM_FILTER_CHUNK_SIZE = 1024
};

/* NOT_FROM_ORIGINAL_SOURCE: both retail bodies pass a sign-extended byte to
 * their target CRT toupper.  MSVC returns -128..-2 unchanged, whereas glibc's
 * signed-char compatibility entries return the corresponding unsigned byte.
 * Keep that CRT boundary distinction out of the original matcher bodies. */
static int coduo_filter_toupper(int value)
{
    const int signedValue = (int)(int8_t)(uint8_t)value;

    if (signedValue < EOF) {
        return signedValue;
    }
    /* CoDUOMP.exe toupper 0x0056d2f0: C-locale ASCII folding, independent
     * of any host locale. */
    return coduo_crt_toupper(signedValue);
}

/*
 * Complete common wildcard-filter subsystem.  The Windows client and Linux
 * dedicated server retain the same control flow and byte-width operations:
 *
 *                            CoDUOMP.exe          coduo_lnxded
 * Com_StringContains         0x004350f0           0x0806b538
 * Com_Filter                 0x004351b0           0x0806b606
 * Com_FilterPath             0x004353d0           0x0806b926
 *
 * Their only target-library distinction is the signed-byte toupper result
 * isolated above.  Com_FilterPath uses two 64-byte buffers, normalizes '\\'
 * and ':' to '/', and truncates both inputs at MAX_QPATH - 1.
 */

const char *Com_StringContains(const char *haystack, const char *needle, qboolean caseSensitive)
{
    const int32_t maximumOffset = (int32_t)strlen(haystack) - (int32_t)strlen(needle);
    int32_t offset;

    for (offset = 0; offset <= maximumOffset; ++offset, ++haystack) {
        int32_t index;

        for (index = 0; needle[index] != '\0'; ++index) {
            if (caseSensitive != qfalse) {
                if (haystack[index] != needle[index]) {
                    break;
                }
            } else if (coduo_filter_toupper(haystack[index]) != coduo_filter_toupper(needle[index])) {
                break;
            }
        }
        if (needle[index] == '\0') {
            return haystack;
        }
    }

    return NULL;
}

qboolean Com_Filter(const char *filter, const char *name, qboolean caseSensitive)
{
    char buf[COM_FILTER_CHUNK_SIZE];
    const char *ptr;
    int32_t i;
    qboolean found;

    while (*filter) {
        if (*filter == '*') {
            filter++;
            for (i = 0; *filter; i++) {
                if (*filter == '*' || *filter == '?') {
                    break;
                }
                /* NOT_FROM_ORIGINAL_SOURCE: a literal filter chunk and its
                 * terminator must fit the fixed matching buffer. */
                if (i >= COM_FILTER_CHUNK_SIZE - 1) {
                    return qfalse;
                }
                buf[i] = *filter;
                filter++;
            }
            buf[i] = '\0';
            if (strlen(buf)) {
                ptr = Com_StringContains(name, buf, caseSensitive);
                if (!ptr) {
                    return qfalse;
                }
                name = ptr + strlen(buf);
            }
        } else if (*filter == '?') {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (*name == '\0') {
                return qfalse;
            }
            filter++;
            name++;
        } else if (*filter == '[' && *(filter + 1) == '[') {
            filter++;
        } else if (*filter == '[') {
            filter++;
            found = qfalse;
            while (*filter && !found) {
                if (*filter == ']' && *(filter + 1) != ']') {
                    break;
                }
                if (*(filter + 1) == '-' && *(filter + 2) && (*(filter + 2) != ']' || *(filter + 3) == ']')) {
                    if (caseSensitive) {
                        const int32_t nameCharacter = (int32_t)(int8_t)(uint8_t)*name;

                        if (nameCharacter >= (int32_t)(int8_t)(uint8_t)*filter && nameCharacter <= (int32_t)(int8_t)(uint8_t)*(filter + 2)) {
                            found = qtrue;
                        }
                    } else {
                        const int32_t nameCharacter = coduo_filter_toupper(*name);

                        if (nameCharacter >= coduo_filter_toupper(*filter) && nameCharacter <= coduo_filter_toupper(*(filter + 2))) {
                            found = qtrue;
                        }
                    }
                    filter += 3;
                } else {
                    if (caseSensitive) {
                        if (*filter == *name) {
                            found = qtrue;
                        }
                    } else {
                        if (coduo_filter_toupper(*filter) == coduo_filter_toupper(*name)) {
                            found = qtrue;
                        }
                    }
                    filter++;
                }
            }
            if (!found) {
                return qfalse;
            }
            while (*filter) {
                if (*filter == ']' && *(filter + 1) != ']') {
                    break;
                }
                filter++;
            }
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (*filter == '\0') {
                return qfalse;
            }
            filter++;
            name++;
        } else {
            if (caseSensitive) {
                if (*filter != *name) {
                    return qfalse;
                }
            } else {
                if (coduo_filter_toupper(*filter) != coduo_filter_toupper(*name)) {
                    return qfalse;
                }
            }
            filter++;
            name++;
        }
    }
    return qtrue;
}

qboolean Com_FilterPath(const char *filter, const char *name, qboolean caseSensitive)
{
    int32_t i;
    char new_filter[MAX_QPATH];
    char new_name[MAX_QPATH];

    for (i = 0; i < MAX_QPATH - 1 && filter[i]; i++) {
        if (filter[i] == '\\' || filter[i] == ':') {
            new_filter[i] = '/';
        } else {
            new_filter[i] = filter[i];
        }
    }
    new_filter[i] = '\0';
    for (i = 0; i < MAX_QPATH - 1 && name[i]; i++) {
        if (name[i] == '\\' || name[i] == ':') {
            new_name[i] = '/';
        } else {
            new_name[i] = name[i];
        }
    }
    new_name[i] = '\0';
    return Com_Filter(new_filter, new_name, caseSensitive);
}
