#include "precompiler.h"

#include "compat/coduo_int32_bits.h"
#include "compat/crt/format_compat.h"
#include "precompiler_float.h"
#include "precompiler_services.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void *GetMemory(size_t size);
void *GetClearedMemory(size_t size);
void FreeMemory(void *memory);

/* Original global-define list head at CoDUOMP.exe 0x04927e80; the Linux
 * dedicated parser owns the same process-global list. */
define_t *globaldefines;

/* NOT_FROM_ORIGINAL_SOURCE: isolate the proved token payload ABI.  Windows
 * stores binary64; Linux stores an x87 TBYTE in the same logical field. */
static void coduo_pc_store_synthetic_float_from_i32(token_t *token,
                                                     int32_t value)
{
    token->floatValue = (double)value;
}

/* NOT_FROM_ORIGINAL_SOURCE: binary64-input companion for $evalfloat. */
static void coduo_pc_store_synthetic_float_from_f64(token_t *token,
                                                     double value)
{
    token->floatValue = value;
}

/* NOT_FROM_ORIGINAL_SOURCE: both i386 compilers lower the $evalfloat integer
 * payload through a signed-qword x87 conversion and retain its low dword. */
static int32_t coduo_pc_f64_to_low_i32(double value)
{
    uint32_t lowBits = 0;
    int32_t result;

    if (value >= -0x1p63 && value < 0x1p63) {
        lowBits = (uint32_t)(uint64_t)(int64_t)value;
    }
    memcpy(&result, &lowBits, sizeof(result));
    return result;
}

/* Source: CoDUOMP.exe 0x00443db0..0x00443e14.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443db0_00443e15.mcode.
 * Name: exact same-module Mac symbol PC_ReadLine. */
qboolean PC_ReadLine(source_t *source, token_t *token)
{
    int32_t crossline;

    crossline = 0;
    do {
        if (!PC_ReadSourceToken(source, token))
            return qfalse;
        if (token->linesCrossed > crossline) {
            PC_UnreadSourceToken(source, token);
            return qfalse;
        }
        crossline = 1;
    } while (!strcmp(token->string, "\\"));
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00443e20..0x00443e33.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00443e20_00443e34.mcode.
 * Name: exact same-module Mac symbol PC_WhiteSpaceBeforeToken. */
qboolean PC_WhiteSpaceBeforeToken(const token_t *token)
{
    return token->whitespaceEnd - token->whitespaceStart > 0 ? qtrue
                                                              : qfalse;
}

/* Source: CoDUOMP.exe 0x00443e40..0x00443e54.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00443e40_00443e55.mcode.
 * Name: exact same-module Mac symbol PC_ClearTokenWhiteSpace. */
void PC_ClearTokenWhiteSpace(token_t *token)
{
    token->whitespaceStart = NULL;
    token->whitespaceEnd = NULL;
    token->linesCrossed = 0;
}

/* Source: CoDUOMP.exe 0x00443e60..0x00443fbe.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443e60_00443fbf.mcode.
 * Name: exact same-module Mac symbol PC_Directive_undef. */
qboolean PC_Directive_undef(source_t *source)
{
    token_t token;
    define_t *define, *lastdefine;
    uint32_t hash;

    if (source->skip > 0)
        return qtrue;
    if (!PC_ReadLine(source, &token)) {
        SourceError(source, "undef without name");
        return qfalse;
    }
    if (token.type != PC_TOKEN_TYPE_NAME) {
        PC_UnreadSourceToken(source, &token);
        SourceError(source, "expected name, found %s", token.string);
        return qfalse;
    }
    hash = PC_NameHash(token.string);
    for (lastdefine = NULL, define = source->defineHash[hash]; define; define = define->hashNext) {
        if (!strcmp(define->name, token.string)) {
            if (define->flags & PC_DEFINE_FLAG_BUILTIN) {
                SourceWarning(source, "can't undef %s", token.string);
            } else {
                if (lastdefine)
                    lastdefine->hashNext = define->hashNext;
                else
                    source->defineHash[hash] = define->hashNext;
                PC_FreeDefine(define);
            }
            break;
        }
        lastdefine = define;
    }
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00443fc0..0x004444d9.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00443fc0_004444da.mcode.
 * Name: exact same-module Mac symbol PC_Directive_define. */
qboolean PC_Directive_define(source_t *source)
{
    token_t token, *t, *last;
    define_t *define;

    if (source->skip > 0)
        return qtrue;
    if (PC_ReadLine(source, &token) == qfalse) {
        SourceError(source, "#define without name");
        return qfalse;
    }
    if (token.type != PC_TOKEN_TYPE_NAME) {
        PC_UnreadSourceToken(source, &token);
        SourceError(source, "expected name after #define, found %s", token.string);
        return qfalse;
    }
    define = PC_FindHashedDefine(source->defineHash, token.string);
    if (define != NULL) {
        if ((define->flags & PC_DEFINE_FLAG_BUILTIN) != 0) {
            SourceError(source, "can't redefine %s", token.string);
            return qfalse;
        }
        SourceWarning(source, "redefinition of %s", token.string);
        PC_UnreadSourceToken(source, &token);
        if (PC_Directive_undef(source) == qfalse)
            return qfalse;
    }
    define = GetMemory(sizeof(*define) + strlen(token.string) + 1);
    memset(define, 0, sizeof(*define));
    define->name = define->nameStorage;
    strcpy(define->name, token.string);
    PC_AddDefineToHash(define, source->defineHash);
    if (PC_ReadLine(source, &token) == qfalse)
        return qtrue;
    if (PC_WhiteSpaceBeforeToken(&token) == qfalse && strcmp(token.string, "(") == 0) {
        last = NULL;
        if (PC_CheckTokenString(source, ")") == qfalse) {
            for (;;) {
                if (PC_ReadLine(source, &token) == qfalse) {
                    SourceError(source, "expected define parameter");
                    return qfalse;
                }
                if (token.type != PC_TOKEN_TYPE_NAME) {
                    SourceError(source, "invalid define parameter");
                    return qfalse;
                }
                if (PC_FindDefineParm(define, token.string) >= 0) {
                    SourceError(source, "two the same define parameters");
                    return qfalse;
                }
                t = PC_CopyToken(&token);
                PC_ClearTokenWhiteSpace(t);
                t->next = NULL;
                if (last)
                    last->next = t;
                else
                    define->parms = t;
                last = t;
                define->numParms++;
                if (PC_ReadLine(source, &token) == qfalse) {
                    SourceError(source, "define parameters not terminated");
                    return qfalse;
                }
                if (strcmp(token.string, ")") == 0)
                    break;
                if (strcmp(token.string, ",") != 0) {
                    SourceError(source, "define not terminated");
                    return qfalse;
                }
            }
        }
        if (PC_ReadLine(source, &token) == qfalse)
            return qtrue;
    }
    last = NULL;
    do {
        t = PC_CopyToken(&token);
        if (t->type == PC_TOKEN_TYPE_NAME && strcmp(t->string, define->name) == 0) {
            SourceError(source, "recursive define (removed recursion)");
            continue;
        }
        PC_ClearTokenWhiteSpace(t);
        t->next = NULL;
        if (last)
            last->next = t;
        else
            define->tokens = t;
        last = t;
    } while (PC_ReadLine(source, &token) != qfalse);
    if (last) {
        if (strcmp(define->tokens->string, "##") == 0 || strcmp(last->string, "##") == 0) {
            SourceError(source, "define with misplaced ##");
            return qfalse;
        }
    }
    return qtrue;
}

/* Source: CoDUOMP.exe 0x004444e0..0x00444682.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004444e0_00444683.mcode.
 * Name: exact same-module Mac symbol PC_DefineFromString. */
define_t *PC_DefineFromString(const char *string)
{
    script_t *script;
    source_t src;
    token_t *t;
    int32_t res, i;
    define_t *def;

    PC_InitTokenHeap();
    script = LoadScriptMemory(string, strlen(string), "*extern");
    memset(&src, 0, sizeof(source_t));
    strncpy(src.filename, "*extern", sizeof(src.filename));
    src.scriptStack = script;
    src.defineHash = GetClearedMemory(PC_DEFINE_HASH_BUCKET_COUNT * sizeof(*src.defineHash));
    res = PC_Directive_define(&src);
    for (t = src.tokens; t; t = src.tokens) {
        src.tokens = src.tokens->next;
        PC_FreeToken(t);
    }
    def = NULL;
    for (i = 0; i < PC_DEFINE_HASH_BUCKET_COUNT; i++) {
        if (src.defineHash[i]) {
            def = src.defineHash[i];
            break;
        }
    }

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (!res) {
        for (i = 0; i < PC_DEFINE_HASH_BUCKET_COUNT; i++) {
            while (src.defineHash[i] != NULL) {
                define_t *const failedDefine = src.defineHash[i];
                src.defineHash[i] = failedDefine->hashNext;
                PC_FreeDefine(failedDefine);
            }
        }
        def = NULL;
    }

    FreeMemory(src.defineHash);
    FreeScript(script);
    if (!res)
        return NULL;
    return def;
}

/* Source: CoDUOMP.exe 0x00444690..0x004446c0.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00444690_004446c1.mcode.
 * Role name: the botlib PC_AddDefineToSource API. */
qboolean PC_AddDefineToSource(source_t *source, const char *string)
{
    define_t *define = PC_DefineFromString(string);
    if (define != NULL)
        PC_AddDefineToHash(define, source->defineHash);
    return define != NULL ? qtrue : qfalse;
}

/* Source: CoDUOMP.exe 0x004446d0..0x004446ed.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004446d0_004446ee.mcode.
 * Name: exact same-module Mac symbol PC_AddGlobalDefine. */
qboolean PC_AddGlobalDefine(const char *string)
{
    define_t *define;

    define = PC_DefineFromString(string);
    if (!define)
        return qfalse;
    define->next = globaldefines;
    globaldefines = define;
    return qtrue;
}

/* Source: CoDUOMP.exe 0x004446f0..0x00444713.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_004446f0_00444714.mcode.
 * Role name: the botlib PC_RemoveGlobalDefine API. */
qboolean PC_RemoveGlobalDefine(const char *name)
{
    define_t **link = &globaldefines;
    while (*link != NULL && strcmp((*link)->name, name) != 0)
        link = &(*link)->next;

    if (*link == NULL)
        return qfalse;

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    define_t *const define = *link;
    *link = define->next;
    PC_FreeDefine(define);
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00444720..0x00444748.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00444720_00444749.mcode.
 * Role name: the botlib PC_RemoveAllGlobalDefines API. */
void PC_RemoveAllGlobalDefines(void)
{
    while (globaldefines != NULL) {
        define_t *define = globaldefines;
        globaldefines = define->next;
        PC_FreeDefine(define);
    }
}

/* Source: CoDUOMP.exe 0x00444750..0x00444833.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00444750_00444834.mcode.
 * Name: exact same-module Mac symbol PC_CopyDefine. The source parameter is
 * present in the original API but is not read by the PE implementation. */
define_t *PC_CopyDefine(source_t *source, const define_t *define)
{
    const token_t *token;
    const token_t *parm;
    size_t nameLength;
    define_t *copy;
    token_t *lastToken;
    token_t *lastParm;

    (void)source;

    nameLength = strlen(define->name);
    copy = GetMemory(sizeof(*copy) + nameLength + 1);
    copy->name = copy->nameStorage;
    strcpy(copy->name, define->name);
    copy->flags = define->flags;
    copy->builtin = define->builtin;
    copy->numParms = define->numParms;
    copy->next = NULL;
    copy->hashNext = NULL;
    copy->tokens = NULL;

    lastToken = NULL;
    for (token = define->tokens; token != NULL; token = token->next) {
        token_t *tokenCopy = PC_CopyToken(token);
        tokenCopy->next = NULL;
        if (lastToken)
            lastToken->next = tokenCopy;
        else
            copy->tokens = tokenCopy;
        lastToken = tokenCopy;
    }

    copy->parms = NULL;
    lastParm = NULL;
    for (parm = define->parms; parm != NULL; parm = parm->next) {
        token_t *parmCopy = PC_CopyToken(parm);
        parmCopy->next = NULL;
        if (lastParm)
            lastParm->next = parmCopy;
        else
            copy->parms = parmCopy;
        lastParm = parmCopy;
    }

    return copy;
}

/* Source: CoDUOMP.exe 0x00444840..0x004448be.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00444840_004448bf.mcode.
 * Name: exact same-module Mac symbol PC_AddGlobalDefinesToSource. */
void PC_AddGlobalDefinesToSource(source_t *source)
{
    define_t *define;
    for (define = globaldefines; define != NULL; define = define->next) {
        define_t *copy = PC_CopyDefine(source, define);
        PC_AddDefineToHash(copy, source->defineHash);
    }
}

/* Source: CoDUOMP.exe 0x004448c0..0x0044499d.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004448c0_0044499e.mcode.
 * Name: exact same-module Mac symbol PC_Directive_if_def. */
qboolean PC_Directive_if_def(source_t *source, int32_t type)
{
    token_t token;
    qboolean skip;

    if (PC_ReadLine(source, &token) == qfalse) {
        SourceError(source, "#ifdef without name");
        return qfalse;
    }
    if (token.type != PC_TOKEN_TYPE_NAME) {
        PC_UnreadSourceToken(source, &token);
        SourceError(source, "expected name after #ifdef, found %s", token.string);
        return qfalse;
    }
    skip = (type == PC_INDENT_TYPE_IFDEF) == (PC_FindHashedDefine(source->defineHash, token.string) == NULL);
    PC_PushIndent(source, type, skip);
    return qtrue;
}

/* Source: CoDUOMP.exe 0x004449a0..0x004449b0.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_004449a0_004449b1.mcode.
 * Name: exact same-module Mac symbol PC_Directive_ifdef. */
qboolean PC_Directive_ifdef(source_t *source)
{
    return PC_Directive_if_def(source, PC_INDENT_TYPE_IFDEF);
}

/* Source: CoDUOMP.exe 0x004449c0..0x004449d0.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_004449c0_004449d1.mcode.
 * Name: exact same-module Mac symbol PC_Directive_ifndef. */
qboolean PC_Directive_ifndef(source_t *source)
{
    return PC_Directive_if_def(source, PC_INDENT_TYPE_IFNDEF);
}

/* Source: CoDUOMP.exe 0x004449e0..0x00444a4d.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004449e0_00444a4e.mcode.
 * Name: exact same-module Mac symbol PC_Directive_else. */
qboolean PC_Directive_else(source_t *source)
{
    int32_t type;
    qboolean skip;
    PC_PopIndent(source, &type, &skip);

    if (type == PC_INDENT_TYPE_NONE) {
        SourceError(source, "misplaced #else");
        return qfalse;
    }
    if (type == PC_INDENT_TYPE_ELSE) {
        SourceError(source, "#else after #else");
        return qfalse;
    }

    PC_PushIndent(source, PC_INDENT_TYPE_ELSE,
                  skip == qfalse ? qtrue : qfalse);
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00444a50..0x00444a8d.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00444a50_00444a8e.mcode.
 * Name: exact same-module Mac symbol PC_Directive_endif. */
qboolean PC_Directive_endif(source_t *source)
{
    int32_t type;
    qboolean skip;
    PC_PopIndent(source, &type, &skip);
    if (type == PC_INDENT_TYPE_NONE) {
        SourceError(source, "misplaced #endif");
        return qfalse;
    }
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00445a60..0x00445ace.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00445a60_00445acf.mcode.
 * Name: exact same-module Mac symbol PC_Directive_elif. */
qboolean PC_Directive_elif(source_t *source)
{
    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    int32_t type;
    qboolean skip;
    int32_t value;

    PC_PopIndent(source, &type, &skip);
    if (type == PC_INDENT_TYPE_NONE || type == PC_INDENT_TYPE_ELSE) {
        SourceError(source, "misplaced #elif");
        return qfalse;
    }
    if (PC_Evaluate(source, &value, NULL, qtrue) == qfalse)
        return qfalse;
    skip = (value == 0);
    PC_PushIndent(source, PC_INDENT_TYPE_ELIF, skip);
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00445ad0..0x00445b0c.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00445ad0_00445b0d.mcode.
 * Name: exact same-module Mac symbol PC_Directive_if. */
qboolean PC_Directive_if(source_t *source)
{
    int32_t value;
    if (PC_Evaluate(source, &value, NULL, qtrue) == qfalse)
        return qfalse;

    PC_PushIndent(source, PC_INDENT_TYPE_IF,
                  value == 0 ? qtrue : qfalse);
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00445b10..0x00445b24.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00445b10_00445b25.mcode.
 * Name: exact same-module Mac symbol PC_Directive_line. */
qboolean PC_Directive_line(source_t *source)
{
    SourceError(source, "#line directive not supported");
    return qfalse;
}

/* Source: CoDUOMP.exe 0x00445b30..0x00445b80.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00445b30_00445b81.mcode.
 * Name: exact same-module Mac symbol PC_Directive_error. */
qboolean PC_Directive_error(source_t *source)
{
    token_t token;
    token.string[0] = '\0';
    (void)PC_ReadSourceToken(source, &token);
    SourceError(source, "#error directive: %s", token.string);
    return qfalse;
}

/* Source: CoDUOMP.exe 0x00445b90..0x00445be3.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00445b90_00445be4.mcode.
 * Name: exact same-module Mac symbol PC_Directive_pragma. */
qboolean PC_Directive_pragma(source_t *source)
{
    token_t token;
    SourceWarning(source, "#pragma directive not supported");
    while (PC_ReadLine(source, &token) != qfalse) {
    }
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00445bf0..0x00445c83.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00445bf0_00445c84.mcode.
 * Name: exact same-module Mac symbol UnreadSignToken. */
void UnreadSignToken(source_t *source)
{
    token_t token;

    token.line = source->scriptStack->line;
    token.whitespaceStart = source->scriptStack->scriptCursor;
    token.whitespaceEnd = source->scriptStack->scriptCursor;
    token.linesCrossed = 0;
    strcpy(token.string, "-");
    token.type = PC_TOKEN_TYPE_PUNCTUATION;
    token.subtype = PC_OPERATOR_SUBTRACT;
    (void)PC_UnreadSourceToken(source, &token);
}

/* Source: CoDUOMP.exe 0x00445c90..0x00445d7f.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00445c90_00445d80.mcode.
 * Name: exact same-module Mac symbol PC_Directive_eval. */
qboolean PC_Directive_eval(source_t *source)
{
    int32_t value;
    token_t token;
    int32_t magnitude;

    if (!PC_Evaluate(source, &value, NULL, qtrue))
        return qfalse;
    token.line = source->scriptStack->line;
    token.whitespaceStart = source->scriptStack->scriptCursor;
    token.whitespaceEnd = source->scriptStack->scriptCursor;
    token.linesCrossed = 0;
    magnitude = value == INT32_MIN ? INT32_MIN : (value < 0 ? -value : value);
    coduo_crt_snprintf(token.string, sizeof(token.string), "%d", magnitude);
    token.type = PC_TOKEN_TYPE_NUMBER;
    token.subtype = PC_TOKEN_SUBTYPE_DECIMAL_INTEGER_LONG;
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    token.intValue = value;
    coduo_pc_store_synthetic_float_from_i32(&token, value);
    (void)PC_UnreadSourceToken(source, &token);
    if (value < 0)
        UnreadSignToken(source);
    return qtrue;
}

/* Source: CoDUOMP.exe 0x00445d80..0x00445e7a.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_00445d80_00445e7b.mcode.
 * Name: exact same-module Mac symbol PC_Directive_evalfloat. */
qboolean PC_Directive_evalfloat(source_t *source)
{
    double value;
    token_t token;

    if (!PC_Evaluate(source, NULL, &value, qfalse))
        return qfalse;
    token.line = source->scriptStack->line;
    token.whitespaceStart = source->scriptStack->scriptCursor;
    token.whitespaceEnd = source->scriptStack->scriptCursor;
    token.linesCrossed = 0;
    coduo_crt_snprintf(token.string, sizeof(token.string), "%1.2f", fabs(value));
    token.type = PC_TOKEN_TYPE_NUMBER;
    token.subtype = PC_TOKEN_SUBTYPE_DECIMAL_FLOAT_LONG;
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    token.intValue = coduo_pc_f64_to_low_i32(value);
    coduo_pc_store_synthetic_float_from_f64(&token, value);
    (void)PC_UnreadSourceToken(source, &token);
    if (value < 0.0)
        UnreadSignToken(source);
    return qtrue;
}

typedef qboolean (*pc_directive_handler_t)(source_t *source);

typedef struct pc_directive_entry_s {
    const char *directiveName;
    pc_directive_handler_t handler;
} pc_directive_entry_t;

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(_Alignof(pc_directive_entry_t) == 0x04,
               "original parser directive-entry alignment changed");
_Static_assert(offsetof(pc_directive_entry_t, directiveName) == 0x00,
               "original parser directive-entry name moved");
_Static_assert(sizeof(((pc_directive_entry_t *)0)->directiveName) == 0x04,
               "original parser directive-entry name extent changed");
_Static_assert(offsetof(pc_directive_entry_t, handler) == 0x04,
               "original parser directive-entry handler moved");
_Static_assert(sizeof(((pc_directive_entry_t *)0)->handler) == 0x04,
               "original parser directive-entry handler extent changed");
_Static_assert(sizeof(pc_directive_entry_t) == 0x08,
               "original parser directive-entry size changed");
#endif

/* Source: CoDUOMP.exe initialized table 0x005c5298..0x005c5310.
 * PE_RELOCATION_VALUES_VERIFIED: all fourteen name/handler pairs and the
 * null terminator match the original pointer values and function entries. */
static const pc_directive_entry_t pc_directives[] = {
    {"if", PC_Directive_if},
    {"ifdef", PC_Directive_ifdef},
    {"ifndef", PC_Directive_ifndef},
    {"elif", PC_Directive_elif},
    {"else", PC_Directive_else},
    {"endif", PC_Directive_endif},
    {"include", PC_Directive_include},
    {"define", PC_Directive_define},
    {"undef", PC_Directive_undef},
    {"line", PC_Directive_line},
    {"error", PC_Directive_error},
    {"pragma", PC_Directive_pragma},
    {"eval", PC_Directive_eval},
    {"evalfloat", PC_Directive_evalfloat},
    {NULL, NULL}
};

/* Source: CoDUOMP.exe 0x00445e80..0x00445fc0.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00445e80_00445fc1.mcode.
 * Name: exact same-module Mac symbol PC_ReadDirective. */
qboolean PC_ReadDirective(source_t *source)
{
    token_t token;
    int32_t i;

    if (!PC_ReadSourceToken(source, &token)) {
        SourceError(source, "found # without name");
        return qfalse;
    }
    if (token.linesCrossed > 0) {
        (void)PC_UnreadSourceToken(source, &token);
        SourceError(source, "found # at end of line");
        return qfalse;
    }
    if (token.type == PC_TOKEN_TYPE_NAME) {
        for (i = 0; pc_directives[i].directiveName; i++) {
            if (!strcmp(pc_directives[i].directiveName, token.string))
                return pc_directives[i].handler(source);
        }
    }
    SourceError(source, "unknown precompiler directive %s", token.string);
    return qfalse;
}

/* Source: CoDUOMP.exe 0x00445fd0..0x004460d2.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00445fd0_004460d3.mcode.
 * Name: exact same-module Mac symbol PC_DollarDirective_evalint. */
qboolean PC_DollarDirective_evalint(source_t *source)
{
    int32_t value;
    token_t token;
    int32_t magnitude;

    if (!PC_DollarEvaluate(source, &value, NULL, qtrue))
        return qfalse;
    token.line = source->scriptStack->line;
    token.whitespaceStart = source->scriptStack->scriptCursor;
    token.whitespaceEnd = source->scriptStack->scriptCursor;
    token.linesCrossed = 0;
    magnitude = value == INT32_MIN ? INT32_MIN : (value < 0 ? -value : value);
    coduo_crt_snprintf(token.string, sizeof(token.string), "%d", magnitude);
    token.type = PC_TOKEN_TYPE_NUMBER;
    token.subtype = PC_TOKEN_SUBTYPE_DECIMAL_INTEGER_LONG;
    token.intValue = value;
    coduo_pc_store_synthetic_float_from_i32(&token, value);
    (void)PC_UnreadSourceToken(source, &token);
    if (value < 0)
        UnreadSignToken(source);
    return qtrue;
}

/* Source: CoDUOMP.exe 0x004460e0..0x004461f4.
 * Evidence: repaired executable-gap record
 * coduomp/mcode/CoDUOMP/FUN_004460e0_004461f5.mcode.
 * Name: exact same-module Mac symbol PC_DollarDirective_evalfloat. */
qboolean PC_DollarDirective_evalfloat(source_t *source)
{
    double value;
    token_t token;

    if (!PC_DollarEvaluate(source, NULL, &value, qfalse))
        return qfalse;
    token.line = source->scriptStack->line;
    token.whitespaceStart = source->scriptStack->scriptCursor;
    token.whitespaceEnd = source->scriptStack->scriptCursor;
    token.linesCrossed = 0;
    coduo_crt_snprintf(token.string, sizeof(token.string), "%1.2f", fabs(value));
    token.type = PC_TOKEN_TYPE_NUMBER;
    token.subtype = PC_TOKEN_SUBTYPE_DECIMAL_FLOAT_LONG;
    token.intValue = coduo_pc_f64_to_low_i32(value);
    coduo_pc_store_synthetic_float_from_f64(&token, value);
    (void)PC_UnreadSourceToken(source, &token);
    if (value < 0.0)
        UnreadSignToken(source);
    return qtrue;
}

/* Source: CoDUOMP.exe initialized table 0x005c5338..0x005c5350.
 * PE_RELOCATION_VALUES_VERIFIED: both name/handler pairs and the null
 * terminator match the original pointer values and function entries. */
static const pc_directive_entry_t pc_dollarDirectives[] = {
    {"evalint", PC_DollarDirective_evalint},
    {"evalfloat", PC_DollarDirective_evalfloat},
    {NULL, NULL}
};

/* Source: CoDUOMP.exe 0x00446200..0x0044635c.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00446200_0044635d.mcode.
 * Name: exact same-module Mac symbol PC_ReadDollarDirective. */
qboolean PC_ReadDollarDirective(source_t *source)
{
    token_t token;
    int32_t i;

    if (!PC_ReadSourceToken(source, &token)) {
        SourceError(source, "found $ without name");
        return qfalse;
    }
    if (token.linesCrossed > 0) {
        (void)PC_UnreadSourceToken(source, &token);
        SourceError(source, "found $ at end of line");
        return qfalse;
    }
    if (token.type == PC_TOKEN_TYPE_NAME) {
        for (i = 0; pc_dollarDirectives[i].directiveName; i++) {
            if (!strcmp(pc_dollarDirectives[i].directiveName, token.string))
                return pc_dollarDirectives[i].handler(source);
        }
    }
    (void)PC_UnreadSourceToken(source, &token);
    SourceError(source, "unknown precompiler directive %s", token.string);
    return qfalse;
}
