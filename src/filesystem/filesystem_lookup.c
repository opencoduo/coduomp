#include "filesystem.h"

#include "compat/coduo_ctype_compat.h"
#include "compat/coduo_int32_bits.h"

#include <ctype.h>

/* Source: CoDUOMP.exe 0x0042c990..0x0042c9e5.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0042c990_0042c9e6.mcode.
 * Name and signature: exact same-module Mac symbol FS_HashFileName. The
 * original passes sign-extended name bytes to the locale-aware CRT tolower,
 * normalizes backslashes, and ignores the extension beginning at the first
 * period. The signed shifts reproduce the x86 SAR hash mixing. */
uint32_t FS_HashFileName(const char *fname, int32_t hashSize)
{
    int32_t i;
    uint32_t hash;
    int32_t letter;

    hash = 0;
    i = 0;
    while (fname[i] != '\0') {
        letter = tolower(coduo_ctype_signed_byte_arg(fname[i]));
        if (letter == '.')
            break;
        if (letter == '\\')
            letter = '/';
        hash += (uint32_t)letter * (uint32_t)(i + 119);
        i++;
    }
    hash = coduo_int32_sar_bits(hash, 20U) ^ coduo_int32_sar_bits(hash, 10U) ^ hash;
    hash &= ((uint32_t)hashSize - 1u);
    return hash;
}
