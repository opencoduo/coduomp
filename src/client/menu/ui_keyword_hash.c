#include "ui_runtime.h"

#include "compat/coduo_int32_bits.h"
#include "qcommon/q_string.h"

#include <stddef.h>
#include <stdint.h>

enum {
    KEYWORD_HASH_START_WEIGHT = 119,
    KEYWORD_HASH_MIX_SHIFT = 10,
    KEYWORD_HASH_MASK = KEYWORDHASH_SIZE - 1,
    KEYWORD_FIND_COMPARE_LIMIT = 99999
};

/*
 * The three standalone keyword-hash primitives are instruction-identical
 * between the original Windows client modules, apart from image addresses:
 *
 *   uo_cgame_mp_x86.dll  0x30058e40, 0x30058e90, 0x30058eb0
 *   uo_ui_mp_x86.dll     0x4001a9b0, 0x4001aa00, 0x4001aa20
 *
 * Their canonical keywordHash_t interface belongs to the item parser.  Menu
 * setup and parsing use the layout-compatible menuKeywordHash_t record, but
 * retain their own inlined insertion/traversal bodies in both original DLLs.
 */
int32_t KeywordHash_Key(const char *keyword)
{
    uint32_t hash;
    int32_t i, c;

    hash = 0;
    for (i = 0; keyword[i] != '\0'; i++) {
        c = (int8_t)keyword[i];
        if (Q_isupper(c)) {
            hash += (uint32_t)((c + ('a' - 'A')) * (KEYWORD_HASH_START_WEIGHT + i));
        } else {
            hash += (uint32_t)(c * (KEYWORD_HASH_START_WEIGHT + i));
        }
    }
    hash = (uint32_t)coduo_int32_sar((uint32_t)coduo_int32_sar(hash, KEYWORD_HASH_MIX_SHIFT) ^ hash, KEYWORD_HASH_MIX_SHIFT) ^ hash;
    return (int32_t)(hash & KEYWORD_HASH_MASK);
}

void KeywordHash_Add(keywordHash_t **table, keywordHash_t *key)
{
    int32_t hash;

    hash = KeywordHash_Key(key->keyword);
    key->next = table[hash];
    table[hash] = key;
}

keywordHash_t *KeywordHash_Find(keywordHash_t *const *table, const char *keyword)
{
    keywordHash_t *key;
    int32_t hash;

    hash = KeywordHash_Key(keyword);
    for (key = table[hash]; key; key = key->next) {
        if (key->keyword && keyword && !Q_stricmpn(keyword, key->keyword, KEYWORD_FIND_COMPARE_LIMIT)) {
            return key;
        }
    }
    return NULL;
}
