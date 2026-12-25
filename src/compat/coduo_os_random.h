#ifndef CODUO_OS_RANDOM_H
#define CODUO_OS_RANDOM_H

/* NOT_FROM_ORIGINAL_SOURCE: operating-system random bytes for values that a
 * remote party must not be able to predict. The CRT rand() stream is left
 * untouched; callers mix these bytes in alongside their original draws. */

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
__declspec(dllimport) unsigned char __stdcall SystemFunction036(void *randomBuffer, unsigned long randomBufferLength);
#elif defined(__APPLE__)
#include <stdlib.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

/* NOT_FROM_ORIGINAL_SOURCE: fills the buffer and returns nonzero on success;
 * on failure the buffer is zeroed and zero is returned. */
static inline int coduo_os_random_bytes(void *buffer, size_t size)
{
#if defined(_WIN32)
    if (SystemFunction036(buffer, (unsigned long)size) != 0)
        return 1;
#elif defined(__APPLE__)
    arc4random_buf(buffer, size);
    return 1;
#else
    const int descriptor = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (descriptor >= 0) {
        size_t filled = 0;
        while (filled < size) {
            const ssize_t count = read(descriptor, (uint8_t *)buffer + filled, size - filled);
            if (count <= 0)
                break;
            filled += (size_t)count;
        }
        close(descriptor);
        if (filled == size)
            return 1;
    }
#endif
    for (size_t i = 0; i < size; ++i)
        ((uint8_t *)buffer)[i] = 0;
    return 0;
}

#endif
