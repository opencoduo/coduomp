#include "com_redirect.h"

#include <stddef.h>

/*
 * Complete common print-redirection state and lifecycle.  The original bodies
 * agree on both authoritative engine targets:
 *
 * Function            Windows       Linux
 * Com_BeginRedirect   0x00439880    0x0806fde8
 * Com_EndRedirect     0x004398b0    0x0806fe21
 *
 * The buffer, size, and flush state reside at Windows 0x00982790,
 * 0x00980228, and 0x00980678, and Linux 0x08253504, 0x08253508, and
 * 0x0825350c, respectively.  Both bodies ignore an incomplete redirect triple.
 *
 * The supporting Mac client also exports both canonical names.  The state is
 * installed around remote-console execution so ordinary common prints can be
 * returned to the requesting address.  Console output and Com_Printf remain
 * target-owned consumers of this common state.
 */
char *rd_buffer;
int32_t rd_buffersize;
com_redirect_flush_t rd_flush;

void Com_BeginRedirect(char *buffer, int32_t bufferSize,
                       com_redirect_flush_t flush)
{
    if (buffer == NULL || bufferSize == 0 || flush == NULL) {
        return;
    }

    rd_buffer = buffer;
    rd_buffersize = bufferSize;
    rd_flush = flush;
    rd_buffer[0] = '\0';
}

void Com_EndRedirect(void)
{
    if (rd_flush != NULL) {
        rd_flush(rd_buffer);
    }

    rd_buffer = NULL;
    rd_buffersize = 0;
    rd_flush = NULL;
}
