#ifndef QCOMMON_Q_MEMORY_H
#define QCOMMON_Q_MEMORY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void _copyDWord(unsigned int *dest, const unsigned int constant, const unsigned int count);
void Com_Memcpy(void *dest, const void *src, size_t count);
void Com_Memset(void *dest, int32_t val, size_t count);
char *CopyStringInternal(const char *string);
void *Z_MallocInternal(size_t size);
void Z_FreeInternal(void *memory);

#ifdef __cplusplus
}
#endif

#endif
