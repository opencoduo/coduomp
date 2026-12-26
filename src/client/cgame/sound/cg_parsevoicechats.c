// Source: uo_cgame_mp_x86.dll 0x300396f0..0x30039d25
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_300396f0_30039d25.mcode
//
// CG_ParseVoiceChats - load one .voice file into the fixed client voice-chat
// table. The former ClientSpawn label was a size-only server match.

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

#include <stdint.h>
#include <string.h>

enum { CG_VOICE_FILE_BYTES = 0x4000, CG_VOICE_DEFAULT_ICON_SORT = 2 };

qboolean CG_ParseVoiceChats(const char *fileName, cgVoiceChatTable_t *table, int32_t maxVoiceChats)
{
    int32_t len, i, j;
    int32_t f;
    char buf[CG_VOICE_FILE_BYTES + 1];
    char **p, *ptr;
    char *token;
    cgVoiceChatEntry_t *voiceChats;
    cgVoiceChatEntry_t *entry;

    len = trap_FS_FOpenFile(fileName, &f, FS_READ);
    if (!f) {
        trap_Print(va("^1voice chat file not found: %s\n", fileName));
        return qfalse;
    }
    if (len >= CG_VOICE_FILE_BYTES) {
        trap_Print(va("^1voice chat file too large: %s is %i, max allowed is %i", fileName, len, CG_VOICE_FILE_BYTES));
        trap_FS_FCloseFile(f);
        return qfalse;
    }

    trap_FS_Read(buf, len, f);
    buf[len] = 0;
    trap_FS_FCloseFile(f);

    ptr = buf;
    p = &ptr;

    Q_strncpyz(table->fileName, fileName, sizeof(table->fileName));
    voiceChats = table->entries;
    for (i = 0; i < maxVoiceChats; i = coduo_int32_from_bits((uint32_t)i + 1u)) {
        voiceChats[i].name[0] = 0;
    }

    /* Every token read inlines Com_Parse (0x3003980b: test ungetToken at session
     * +0x404, restore the saved cursor, then Com_ParseExt), so the unget issued
     * after a default icon is consumed by the next read. */
    token = Com_Parse(p);
    if (!token || token[0] == 0) {
        return qtrue;
    }
    if (!Q_stricmpn(token, "female", 99999)) {
        table->gender = CG_VOICE_GENDER_FEMALE;
    } else if (!Q_stricmpn(token, "male", 99999)) {
        table->gender = CG_VOICE_GENDER_MALE;
    } else if (!Q_stricmpn(token, "neuter", 99999)) {
        table->gender = CG_VOICE_GENDER_NEUTER;
    } else {
        trap_Print(va("^1expected gender not found in voice chat file: %s\n", fileName));
        return qfalse;
    }

    table->entryCount = 0;
    while (table->entryCount < maxVoiceChats) {
        token = Com_Parse(p);
        if (!token || token[0] == 0) {
            return qtrue;
        }
        entry = &voiceChats[table->entryCount];
        Q_strncpyz(entry->name, token, sizeof(entry->name));
        token = Com_Parse(p);
        /* 0x30039959: the binary tests ONLY token==NULL here (cmp esi,edi; je 0x30039ca3)
         * and routes it -- exactly like a non-"{" token -- to the "expected {" error
         * block (qfalse). There is NO early return-qtrue and no token[0] empty check; an
         * empty token fails Q_stricmpn("{") and lands in the same block. A prior pass
         * added `token==NULL || token[0]=='\0' -> return qtrue`, turning a truncated file
         * (EOF right after an entry name) into a spurious SUCCESS. */
        if (!token || Q_stricmpn(token, "{", 99999)) {
            trap_Print(va("^1expected { found %s in voice chat file: %s\n", token, fileName));
            return qfalse;
        }
        entry->variantCount = 0;
        j = entry->variantCount;
        while (1) {
            token = Com_Parse(p);
            if (!token || token[0] == 0) {
                return qtrue;
            }
            if (!Q_stricmpn(token, "}", 99999)) {
                break;
            }
            entry->sounds[j] = trap_Com_SoundAliasString(token);
            token = Com_Parse(p);
            if (!token || token[0] == 0) {
                return qtrue;
            }
            Q_strncpyz(entry->text[j], token, sizeof(entry->text[j]));
            token = Com_ParseOnLine(p);
            /* 0x30039c10-13: an EMPTY on-line token (token[0]==0) is routed to this
             * default block too (cmp byte[eax],0; je 0x30039b97), alongside token==NULL
             * (0x30039b52 je) and token=="}". The block registers headiconVoiceChat FIRST
             * (0x30039b9b) then sets the unget flag UNCONDITIONALLY (0x30039be6), even
             * when token==NULL. A prior pass omitted the empty-token case (it fell to the
             * else arm and called trap_R_RegisterShader("")), and guarded the unget with
             * token != NULL. */
            if (!token || !token[0] || !Q_stricmpn(token, "}", 99999)) {
                entry->icons[j] = trap_R_RegisterShader("headiconVoiceChat", CG_VOICE_DEFAULT_ICON_SORT);
                Com_UngetToken();
            } else {
                entry->icons[j] = trap_R_RegisterShader(token, CG_VOICE_DEFAULT_ICON_SORT);
                if (!entry->icons[j]) {
                    entry->icons[j] = trap_R_RegisterShader("headiconVoiceChat", CG_VOICE_DEFAULT_ICON_SORT);
                }
            }
            entry->variantCount = coduo_int32_from_bits((uint32_t)entry->variantCount + 1u);
            j = entry->variantCount;
            if (j >= CG_MAX_VOICE_CHATS) {
                break;
            }
        }
        table->entryCount = coduo_int32_from_bits((uint32_t)table->entryCount + 1u);
    }
    return qtrue;
}
