#include "precompiler.h"

#include "compat/crt/format_compat.h"
#include "precompiler_float.h"
#include "precompiler_services.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void *GetClearedMemory(size_t size);
void FreeMemory(void *memory);
void Log_Write(const char *format, ...);

enum {
    PC_DEFINE_HASH_INDEX_BIAS = 119,
    PC_DEFINE_HASH_SHIFT_A = 10,
    PC_DEFINE_HASH_BUCKET_MASK = PC_DEFINE_HASH_BUCKET_COUNT - 1,
    PC_DEFINE_PARAMETER_NOT_FOUND = -1,
    PC_CTIME_DATE_MONTH_DAY_OFFSET = 4,
    PC_CTIME_DATE_MONTH_DAY_LENGTH = 7,
    PC_CTIME_DATE_YEAR_OFFSET = 20,
    PC_CTIME_DATE_YEAR_LENGTH = 4,
    PC_CTIME_TIME_OFFSET = 11,
    PC_CTIME_TIME_LENGTH = 8
};

/* NOT_FROM_ORIGINAL_SOURCE: common ownership cleanup for copied macro-token
 * lists on malformed expansion paths. */
static void coduo_pc_free_token_list(token_t **tokens)
{
    while (*tokens != NULL) {
        token_t *const token = *tokens;
        *tokens = token->next;
        PC_FreeToken(token);
    }
}

/* Source: CoDUOMP.exe 0x00442cd0..0x00443020.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00442cd0_00443021.mcode.
 * Name: exact same-module Mac symbol PC_ReadDefineParms. */
qboolean PC_ReadDefineParms(source_t *source, const define_t *define, token_t **parms, int32_t maxparms)
{
    token_t token, *t, *last;
    int32_t i, done, lastcomma, numparms, indent;

    if (!PC_ReadSourceToken(source, &token)) {
        SourceError(source, "define %s missing parms", define->name);
        return qfalse;
    }
    if (define->numParms > maxparms) {
        SourceError(source, "define with more than %d parameters", maxparms);
        return qfalse;
    }
    for (i = 0; i < define->numParms; i++)
        parms[i] = NULL;

    if (strcmp(token.string, "(")) {
        PC_UnreadSourceToken(source, &token);
        SourceError(source, "define %s missing parms", define->name);
        return qfalse;
    }

    for (done = 0, numparms = 0, indent = 0; !done;) {
        if (numparms >= maxparms) {
            SourceError(source, "define %s with too many parms", define->name);
            goto failure;
        }
        if (numparms >= define->numParms) {
            SourceWarning(source, "define %s has too many parms", define->name);
            goto failure;
        }
        parms[numparms] = NULL;
        lastcomma = 1;
        last = NULL;
        while (!done) {
            if (!PC_ReadSourceToken(source, &token)) {
                SourceError(source, "define %s incomplete", define->name);
                goto failure;
            }
            if (!strcmp(token.string, ",")) {
                if (indent <= 0) {
                    if (lastcomma)
                        SourceWarning(source, "too many comma's");
                    lastcomma = 1;
                    break;
                }
            }
            lastcomma = 0;
            if (!strcmp(token.string, "(")) {
                indent++;
                continue;
            } else if (!strcmp(token.string, ")")) {
                if (--indent <= 0) {
                    if (!parms[define->numParms - 1])
                        SourceWarning(source, "too few define parms");
                    done = 1;
                    break;
                }
            }
            if (numparms < define->numParms) {
                t = PC_CopyToken(&token);
                t->next = NULL;
                if (last)
                    last->next = t;
                else
                    parms[numparms] = t;
                last = t;
            }
        }
        numparms++;
    }
    return qtrue;

failure:
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    for (i = 0; i < define->numParms; i++)
        coduo_pc_free_token_list(&parms[i]);
    return qfalse;
}

/* Source: CoDUOMP.exe 0x00443030..0x004430d7.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443030_004430d8.mcode.
 * Name: exact same-module Mac symbol PC_StringizeTokens. */
qboolean PC_StringizeTokens(token_t *tokens, token_t *token)
{
    token_t *t;

    token->type = PC_TOKEN_TYPE_STRING;
    token->whitespaceStart = NULL;
    token->whitespaceEnd = NULL;
    token->string[0] = '\0';
    strcat(token->string, "\"");

    /* NOT_FROM_ORIGINAL_SOURCE: every token, both quotes, and the final NUL
     * must fit before publishing the stringized expansion. */
    for (t = tokens; t; t = t->next) {
        const size_t destinationLength = strlen(token->string);
        const size_t sourceLength = strlen(t->string);
        if (sourceLength > MAX_TOKEN_CHARS - 1u - destinationLength) {
            return qfalse;
        }
        strcat(token->string, t->string);
    }

    if (strlen(token->string) >= MAX_TOKEN_CHARS - 1u) {
        return qfalse;
    }
    strcat(token->string, "\"");
    return qtrue;
}

/* Source: CoDUOMP.exe 0x004430e0..0x00443174.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004430e0_00443175.mcode.
 * Name: exact same-module Mac symbol PC_MergeTokens. */
qboolean PC_MergeTokens(token_t *t1, const token_t *t2)
{
    if (t1->type == PC_TOKEN_TYPE_NAME && (t2->type == PC_TOKEN_TYPE_NAME || t2->type == PC_TOKEN_TYPE_NUMBER)) {
        const size_t tokenLength = strlen(t1->string);
        const size_t nextLength = strlen(t2->string);
        /* NOT_FROM_ORIGINAL_SOURCE: both complete tokens and the final NUL
         * must fit before changing the destination token. */
        if (tokenLength >= MAX_TOKEN_CHARS || nextLength >= MAX_TOKEN_CHARS ||
            nextLength > MAX_TOKEN_CHARS - 1u - tokenLength) {
            return qfalse;
        }
        strcat(t1->string, t2->string);
        return qtrue;
    }

    if (t1->type == PC_TOKEN_TYPE_STRING && t2->type == PC_TOKEN_TYPE_STRING) {
        const size_t tokenLength = strlen(t1->string);
        const size_t nextLength = strlen(t2->string);
        /* NOT_FROM_ORIGINAL_SOURCE: both quoted tokens must form one complete
         * terminated token before either input is changed. */
        if (tokenLength == 0 || nextLength == 0 || tokenLength >= MAX_TOKEN_CHARS || nextLength >= MAX_TOKEN_CHARS ||
            nextLength - 1u > MAX_TOKEN_CHARS - tokenLength) {
            return qfalse;
        }
        t1->string[tokenLength - 1u] = '\0';
        strcat(t1->string, &t2->string[1]);
        return qtrue;
    }
    return qfalse;
}

/* Source: CoDUOMP.exe 0x00443180..0x004431cf.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00443180_004431d0.mcode.
 * Role name: the botlib PC_PrintDefineHashTable diagnostic. */
void PC_PrintDefineHashTable(define_t **defineHash)
{
    int32_t bucket;
    for (bucket = 0; bucket < PC_DEFINE_HASH_BUCKET_COUNT; ++bucket) {
        define_t *define;
        Log_Write("%4d:", bucket);
        for (define = defineHash[bucket]; define != NULL; define = define->hashNext) {
            Log_Write(" %s", define->name);
        }
        Log_Write("\n");
    }
}

/* Source: CoDUOMP.exe 0x004431d0..0x00443207.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004431d0_00443208.mcode.
 * Name: exact same-module Mac symbol PC_NameHash. */
uint32_t PC_NameHash(const char *name)
{
    uint32_t hash = 0;
    int32_t index;
    int32_t signedHash;
    int32_t foldedHash;
    for (index = 0; name[index] != '\0'; ++index) {
        const int32_t character = (int8_t)name[index];
        hash += (uint32_t)((index + PC_DEFINE_HASH_INDEX_BIAS) * character);
    }

    signedHash = (int32_t)hash;
    foldedHash = signedHash >> PC_DEFINE_HASH_SHIFT_A;
    foldedHash ^= signedHash;
    foldedHash >>= PC_DEFINE_HASH_SHIFT_A;
    foldedHash ^= signedHash;
    return (uint32_t)foldedHash & PC_DEFINE_HASH_BUCKET_MASK;
}

/* Source: CoDUOMP.exe 0x00443210..0x00443220.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00443210_00443221.mcode.
 * Name: exact same-module Mac symbol PC_AddDefineToHash. */
void PC_AddDefineToHash(define_t *define, define_t **defineHash)
{
    const uint32_t bucket = PC_NameHash(define->name);
    define->hashNext = defineHash[bucket];
    defineHash[bucket] = define;
}

/* Source: CoDUOMP.exe 0x00443230..0x00443299.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443230_0044329a.mcode.
 * Name: exact same-module Mac symbol PC_FindHashedDefine. */
define_t *PC_FindHashedDefine(define_t **defineHash, const char *name)
{
    const uint32_t bucket = PC_NameHash(name);
    define_t *define;
    for (define = defineHash[bucket]; define != NULL; define = define->hashNext) {
        if (strcmp(define->name, name) == 0)
            return define;
    }
    return NULL;
}

/* Source: CoDUOMP.exe 0x004432a0..0x004432f9.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_004432a0_004432fa.mcode.
 * Role name: the botlib PC_FindDefine list lookup. */
define_t *PC_FindDefine(define_t *defines, const char *name)
{
    define_t *define;
    for (define = defines; define != NULL; define = define->next) {
        if (strcmp(define->name, name) == 0)
            return define;
    }
    return NULL;
}

/* Source: CoDUOMP.exe 0x00443300..0x0044335a.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443300_0044335b.mcode.
 * Name: exact same-module Mac symbol PC_FindDefineParm. */
int32_t PC_FindDefineParm(const define_t *define, const char *name)
{
    int32_t parmIndex = 0;
    token_t *parm;
    for (parm = define->parms; parm != NULL; parm = parm->next, ++parmIndex) {
        if (strcmp(parm->string, name) == 0)
            return parmIndex;
    }
    return PC_DEFINE_PARAMETER_NOT_FOUND;
}

/* Source: CoDUOMP.exe 0x00443360..0x004433f6.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443360_004433f7.mcode.
 * Name: exact same-module Mac symbol PC_FreeDefine. */
void PC_FreeDefine(define_t *define)
{
    token_t *parm;
    token_t *token;
    for (parm = define->parms; parm != NULL;) {
        token_t *next = parm->next;
        PC_FreeToken(parm);
        parm = next;
    }
    for (token = define->tokens; token != NULL;) {
        token_t *next = token->next;
        PC_FreeToken(token);
        token = next;
    }
    FreeMemory(define);
}

/* Source: CoDUOMP.exe 0x00443400..0x00443545.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443400_00443546.mcode.
 * Role name: install the four standard botlib builtin definitions. */
void PC_AddBuiltinDefines(source_t *source)
{
    int32_t i;
    define_t *define;
    /* The original constructs these five records in its stack frame. Host
     * pointers widen naturally; the Win32 record stride remains eight bytes. */
    const struct builtin {
        const char *string;
        enum pc_builtin_define_e builtin;
    } builtin[] = {
        {"__LINE__", PC_BUILTIN_LINE},
        {"__FILE__", PC_BUILTIN_FILE},
        {"__DATE__", PC_BUILTIN_DATE},
        {"__TIME__", PC_BUILTIN_TIME},
        {NULL, PC_BUILTIN_NONE}
    };

    for (i = 0; builtin[i].string; i++) {
        define = GetClearedMemory(sizeof(define_t) + strlen(builtin[i].string) + 1);
        define->name = define->nameStorage;
        strcpy(define->name, builtin[i].string);
        define->flags |= PC_DEFINE_FLAG_BUILTIN;
        define->builtin = builtin[i].builtin;
        PC_AddDefineToHash(define, source->defineHash);
    }
}

/* Source: CoDUOMP.exe 0x00443550..0x0044373e.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443550_0044373f.mcode.
 * Name: exact same-module Mac symbol PC_ExpandBuiltinDefine. */
qboolean PC_ExpandBuiltinDefine(source_t *source, const token_t *deftoken, const define_t *define,
                                token_t **firsttoken, token_t **lasttoken)
{
    token_t *token;
    time_t t;
    const char *curtime;

    token = PC_CopyToken(deftoken);
    switch (define->builtin) {
    case PC_BUILTIN_LINE:
        coduo_crt_snprintf(token->string, sizeof(token->string), "%d", deftoken->line);
        token->intValue = deftoken->line;
        token->floatValue = (double)deftoken->line;
        token->type = PC_TOKEN_TYPE_NUMBER;
        token->subtype = PC_TOKEN_SUBTYPE_DECIMAL_INTEGER;
        *firsttoken = token;
        *lasttoken = token;
        break;
    case PC_BUILTIN_FILE:
        strcpy(token->string, source->scriptStack->filename);
        token->type = PC_TOKEN_TYPE_NAME;
        token->subtype = (int32_t)strlen(token->string);
        *firsttoken = token;
        *lasttoken = token;
        break;
    case PC_BUILTIN_DATE:
        t = time(NULL);
        curtime = ctime(&t);
        strcpy(token->string, "\"");
        strncat(token->string, curtime + PC_CTIME_DATE_MONTH_DAY_OFFSET, PC_CTIME_DATE_MONTH_DAY_LENGTH);
        strncat(token->string + PC_CTIME_DATE_MONTH_DAY_LENGTH, curtime + PC_CTIME_DATE_YEAR_OFFSET,
                PC_CTIME_DATE_YEAR_LENGTH);
        strcat(token->string, "\"");
        /* NOT_FROM_ORIGINAL_SOURCE: the C runtime retains ownership of the
         * static ctime result; there is intentionally no release here. */
        token->type = PC_TOKEN_TYPE_NAME;
        token->subtype = (int32_t)strlen(token->string);
        *firsttoken = token;
        *lasttoken = token;
        break;
    case PC_BUILTIN_TIME:
        t = time(NULL);
        curtime = ctime(&t);
        strcpy(token->string, "\"");
        strncat(token->string, curtime + PC_CTIME_TIME_OFFSET, PC_CTIME_TIME_LENGTH);
        strcat(token->string, "\"");
        /* NOT_FROM_ORIGINAL_SOURCE: the C runtime retains ownership of the
         * static ctime result; there is intentionally no release here. */
        token->type = PC_TOKEN_TYPE_NAME;
        token->subtype = (int32_t)strlen(token->string);
        *firsttoken = token;
        *lasttoken = token;
        break;
    default:
        *firsttoken = NULL;
        *lasttoken = NULL;
        break;
    }
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00443750..0x00443a9a.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443750_00443a9b.mcode.
 * Name: exact same-module Mac symbol PC_ExpandDefine. */
qboolean PC_ExpandDefine(source_t *source, const token_t *deftoken, const define_t *define,
                         token_t **firsttoken, token_t **lasttoken)
{
    token_t *parms[PC_DEFINE_MAX_PARMS], *pt, *t;
    const token_t *dt;
    token_t *t1, *t2, *first, *last, token;
    int32_t parmnum, i;

    if (define->builtin) {
        return PC_ExpandBuiltinDefine(source, deftoken, define, firsttoken, lasttoken);
    }

    if (define->numParms) {
        if (!PC_ReadDefineParms(source, define, parms, PC_DEFINE_MAX_PARMS))
            return qfalse;
    }

    first = NULL;
    last = NULL;

    for (dt = define->tokens; dt; dt = dt->next) {
        parmnum = PC_DEFINE_PARAMETER_NOT_FOUND;

        if (dt->type == PC_TOKEN_TYPE_NAME)
            parmnum = PC_FindDefineParm(define, dt->string);

        if (parmnum >= 0) {
            for (pt = parms[parmnum]; pt; pt = pt->next) {
                t = PC_CopyToken(pt);
                t->next = NULL;
                if (last)
                    last->next = t;
                else
                    first = t;
                last = t;
            }
        } else {
            if (dt->string[0] == '#' && dt->string[1] == '\0') {
                if (dt->next)
                    parmnum = PC_FindDefineParm(define, dt->next->string);
                else
                    parmnum = PC_DEFINE_PARAMETER_NOT_FOUND;
                if (parmnum >= 0) {
                    dt = dt->next;
                    if (!PC_StringizeTokens(parms[parmnum], &token)) {
                        SourceError(source, "can't stringize tokens");
                        goto failure;
                    }
                    t = PC_CopyToken(&token);
                } else {
                    SourceWarning(source, "stringizing operator without define parameter");
                    continue;
                }
            } else {
                t = PC_CopyToken(dt);
            }

            t->next = NULL;
            if (last)
                last->next = t;
            else
                first = t;
            last = t;
        }
    }

    for (t = first; t;) {
        if (t->next) {
            if (t->next->string[0] == '#' && t->next->string[1] == '#') {
                t1 = t;
                t2 = t->next->next;
                if (t2) {
                    if (!PC_MergeTokens(t1, t2)) {
                        SourceError(source, "can't merge %s with %s", t1->string, t2->string);
                        goto failure;
                    }
                    PC_FreeToken(t1->next);
                    t1->next = t2->next;
                    if (t2 == last)
                        last = t1;
                    PC_FreeToken(t2);
                    /* 0x00443999 returns directly to the test at 0x00443900, retaining
                     * the merged left token so a following ## is processed as part of
                     * the same paste chain. */
                    continue;
                }
            }
        }
        t = t->next;
    }

    *firsttoken = first;
    *lasttoken = last;

    for (i = 0; i < define->numParms; i++) {
        coduo_pc_free_token_list(&parms[i]);
    }
    return qtrue;

failure:
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    coduo_pc_free_token_list(&first);
    for (i = 0; i < define->numParms; i++)
        coduo_pc_free_token_list(&parms[i]);
    return qfalse;
}

/* Source: CoDUOMP.exe 0x00443aa0..0x00443aef.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443aa0_00443af0.mcode.
 * Name: exact same-module Mac symbol PC_ExpandDefineIntoSource. */
qboolean PC_ExpandDefineIntoSource(source_t *source,
                                   const token_t *token,
                                   const define_t *define)
{
    token_t *firstToken;
    token_t *lastToken;
    if (PC_ExpandDefine(source, token, define, &firstToken, &lastToken) ==
        qfalse) {
        return qfalse;
    }
    if (firstToken == NULL || lastToken == NULL)
        return qfalse;

    lastToken->next = source->tokens;
    source->tokens = firstToken;
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00443af0..0x00443b4e.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443af0_00443b4f.mcode.
 * Name: exact same-module Mac symbol PC_ConvertPath. The Windows body writes
 * backslashes; maintained POSIX builds select their native slash after the
 * same duplicate-separator collapse. */
void PC_ConvertPath(char *path)
{
    char *ptr;

    for (ptr = path; *ptr;) {
        if ((*ptr == '\\' || *ptr == '/') && (*(ptr + 1) == '\\' || *(ptr + 1) == '/')) {
            memmove(ptr, ptr + 1, strlen(ptr));
        } else {
            ptr++;
        }
    }

    for (ptr = path; *ptr;) {
        if (*ptr == '/' || *ptr == '\\') {
#if defined(_WIN32)
            *ptr = '\\';
#else
            *ptr = '/';
#endif
        }
        ptr++;
    }
}

/* Source: CoDUOMP.exe 0x00443b50..0x00443dad.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00443b50_00443dae.mcode.
 * Name: exact same-module Mac symbol PC_Directive_include. */
qboolean PC_Directive_include(source_t *source)
{
    script_t *script;
    token_t token;
    char path[PC_SOURCE_INCLUDE_PATH_CAPACITY];

    if (source->skip > 0)
        return qtrue;
    if (!PC_ReadSourceToken(source, &token)) {
        SourceError(source, "#include without file name");
        return qfalse;
    }
    if (token.linesCrossed > 0) {
        SourceError(source, "#include without file name");
        return qfalse;
    }
    if (token.type == PC_TOKEN_TYPE_STRING) {
        StripDoubleQuotes(token.string);
        PC_ConvertPath(token.string);
        script = LoadScriptFile(token.string);
        if (!script) {
            const size_t baseLength = strlen(source->includePath);
            const size_t nameLength = strlen(token.string);
            /* NOT_FROM_ORIGINAL_SOURCE: the complete base path, include name,
             * and NUL must fit; never substitute a truncated include path. */
            if (baseLength >= sizeof(path) || nameLength > sizeof(path) - 1u - baseLength) {
                SourceError(source, "include path is too long");
                return qfalse;
            }
            memcpy(path, source->includePath, baseLength);
            memcpy(path + baseLength, token.string, nameLength + 1u);
            script = LoadScriptFile(path);
        }
    } else if (token.type == PC_TOKEN_TYPE_PUNCTUATION && *token.string == '<') {
        size_t includeLength = strlen(source->includePath);
        if (includeLength >= sizeof(path)) {
            SourceError(source, "include path is too long");
            return qfalse;
        }
        memcpy(path, source->includePath, includeLength + 1u);
        while (PC_ReadSourceToken(source, &token)) {
            size_t tokenLength;
            if (token.linesCrossed > 0) {
                PC_UnreadSourceToken(source, &token);
                break;
            }
            if (token.type == PC_TOKEN_TYPE_PUNCTUATION && *token.string == '>')
                break;
            tokenLength = strlen(token.string);
            /* NOT_FROM_ORIGINAL_SOURCE: every include token and the final NUL
             * must remain inside the complete pathname capacity. */
            if (tokenLength > sizeof(path) - 1u - includeLength) {
                SourceError(source, "include path is too long");
                return qfalse;
            }
            memcpy(path + includeLength, token.string, tokenLength + 1u);
            includeLength += tokenLength;
        }
        if (*token.string != '>')
            SourceWarning(source, "#include missing trailing >");
        if (!strlen(path)) {
            SourceError(source, "#include without file name between < >");
            return qfalse;
        }
        PC_ConvertPath(path);
        script = LoadScriptFile(path);
    } else {
        SourceError(source, "#include without file name");
        return qfalse;
    }
    if (!script) {
        SourceError(source, "file %s not found", path);
        return qfalse;
    }
    PC_PushScript(source, script);
    return qtrue;
}
