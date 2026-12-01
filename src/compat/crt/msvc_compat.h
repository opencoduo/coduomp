#ifndef CODUO_MSVC_COMPAT_H
#define CODUO_MSVC_COMPAT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

int32_t coduo_crt_atoi(const char *string);
double coduo_crt_atof(const char *string);
int coduo_crt_format_g(char *destination, size_t size, double value);
/* Retail _output's largest float text: 512 precision digits plus 349 bytes. */
#define CODUO_CRT_FLOAT_TEXT_SIZE (512 + 349)
void coduo_crt_format_float(char *text, double value, int conversion,
                            int precision, int alternate);
int coduo_crt_scan_float(const char *text, float *output);
int coduo_crt_scan_vec3(const char *text, float *output);
int coduo_crt_scan_int(const char *text, int32_t *output);
int32_t coduo_crt_stricmp(const char *left, const char *right);
int32_t coduo_crt_strnicmp(const char *left, const char *right,
                           size_t count);
char *coduo_crt_strlwr(char *text);
char *coduo_crt_strupr(char *text);
int32_t coduo_crt_isalpha(int32_t character);
int32_t coduo_crt_isdigit(int32_t character);
int32_t coduo_crt_isalnum(int32_t character);
int32_t coduo_crt_isspace(int32_t character);
int32_t coduo_crt_tolower(int32_t character);
int32_t coduo_crt_toupper(int32_t character);

#ifdef __cplusplus
}
#endif

#endif
