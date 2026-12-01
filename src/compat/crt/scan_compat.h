#ifndef CODUO_CRT_SCAN_COMPAT_H
#define CODUO_CRT_SCAN_COMPAT_H

#include <stdio.h>
#include "compat/crt/msvc_compat.h"

/* NOT_FROM_ORIGINAL_SOURCE: select the original numeric scanner for the
 * audited scalar and vector formats, independently of the build host. */
#define coduo_compat_scan_float coduo_crt_scan_float
#define coduo_compat_scan_vec3 coduo_crt_scan_vec3
#define coduo_compat_scan_int coduo_crt_scan_int

#ifdef __cplusplus
extern "C" {
#endif

/* NOT_FROM_ORIGINAL_SOURCE: scan a fixed sequence of unqualified %f values
 * separated by format whitespace. Successful earlier values survive failure. */
int coduo_crt_scan_floats(const char *text, float *output, int valueCount);

/* NOT_FROM_ORIGINAL_SOURCE: scan a fixed sequence of unqualified %d values
 * separated by format whitespace. Successful earlier values survive failure. */
int coduo_crt_scan_ints(const char *text, int32_t *output, int valueCount);

/* NOT_FROM_ORIGINAL_SOURCE: the original unqualified %x conversion. */
int coduo_crt_scan_hex(const char *text, uint32_t *output);

/* NOT_FROM_ORIGINAL_SOURCE: the original "%x/%x" format followed by
 * valueCount "/%g" fields, as in "%x/%x/%g" and "%x/%x/%g/%g/%g/%g". */
int coduo_crt_scan_hex_pair_floats(const char *text, uint32_t *first, uint32_t *second, float *values, int valueCount);

#ifdef __cplusplus
}
#endif

#endif
