#include "precompiler.h"

#include "compat/coduo_int32_bits.h"
#include "precompiler_float.h"

#include <stddef.h>
#include <string.h>

enum {
    PC_EVAL_MAX_VALUES = 64,
    PC_EVAL_MAX_OPERATORS = 64
};


/* NOT_FROM_ORIGINAL_SOURCE: release copied expression-token lists through one
 * ownership path on every parser result. */
static void coduo_pc_free_evaluation_tokens(token_t **tokens)
{
    while (*tokens != NULL) {
        token_t *const token = *tokens;
        *tokens = token->next;
        PC_FreeToken(token);
    }
}

#if defined(__cplusplus)
#define PC_EVAL_ALIGNAS_EIGHT alignas(8)
#else
#define PC_EVAL_ALIGNAS_EIGHT _Alignas(8)
#endif

typedef struct value_s value_t;
typedef struct operator_s operator_t;


struct value_s {
    int32_t intValue;
    /* Windows aligns this binary64 slot to +0x08; Linux places it at +0x04.
     * coduo_lnxded 0x0807a9d1..0x0807a9e8 proves the 0x18 Linux stride, and
     * 0x0807ab96..0x0807abbd proves the TBYTE-load/QWORD-store boundary. */
    PC_EVAL_ALIGNAS_EIGHT double floatValue;
    int32_t parentheses;
    value_t *prev;
    value_t *next;
};


struct operator_s {
    int32_t operator;
    int32_t priority;
    int32_t parentheses;
    operator_t *prev;
    operator_t *next;
};

#undef PC_EVAL_ALIGNAS_EIGHT

#if UINTPTR_MAX == UINT32_MAX
#define PC_ASSERT_I386_EVAL_FIELD(type, member, offset, extent)                \
    _Static_assert(offsetof(type, member) == (offset),                        \
                   "i386 evaluator field " #type "." #member " moved");      \
    _Static_assert(sizeof(((type *)0)->member) == (extent),                   \
                   "i386 evaluator field " #type "." #member                \
                   " extent changed")
_Static_assert(_Alignof(value_t) == 0x08,
               "original Windows evaluator-value alignment changed");
PC_ASSERT_I386_EVAL_FIELD(value_t, intValue, 0x00, 0x04);
PC_ASSERT_I386_EVAL_FIELD(value_t, floatValue, 0x08, 0x08);
PC_ASSERT_I386_EVAL_FIELD(value_t, parentheses, 0x10, 0x04);
PC_ASSERT_I386_EVAL_FIELD(value_t, prev, 0x14, 0x04);
PC_ASSERT_I386_EVAL_FIELD(value_t, next, 0x18, 0x04);
_Static_assert(sizeof(value_t) == 0x20,
               "original Windows evaluator value stride is 0x20");
_Static_assert(_Alignof(operator_t) == 0x04,
               "original evaluator-operator alignment changed");
PC_ASSERT_I386_EVAL_FIELD(operator_t, operator, 0x00, 0x04);
PC_ASSERT_I386_EVAL_FIELD(operator_t, priority, 0x04, 0x04);
PC_ASSERT_I386_EVAL_FIELD(operator_t, parentheses, 0x08, 0x04);
PC_ASSERT_I386_EVAL_FIELD(operator_t, prev, 0x0c, 0x04);
PC_ASSERT_I386_EVAL_FIELD(operator_t, next, 0x10, 0x04);
_Static_assert(sizeof(operator_t) == 0x14,
               "original evaluator operator stride is 0x14");
#undef PC_ASSERT_I386_EVAL_FIELD
#endif

/* Source: CoDUOMP.exe 0x00444a90..0x00444af0.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00444a90_00444af1.mcode and its
 * compiler-emitted jump/selector tables at 0x00444af4..0x00444b4f.
 * Name: exact same-module Mac symbol PC_OperatorPriority. */
int32_t PC_OperatorPriority(int32_t operatorSubtype)
{
    switch (operatorSubtype) {
    case PC_OPERATOR_MULTIPLY:
    case PC_OPERATOR_DIVIDE:
    case PC_OPERATOR_MODULO:
        return PC_OPERATOR_PRIORITY_MULTIPLICATIVE;
    case PC_OPERATOR_ADD:
    case PC_OPERATOR_SUBTRACT:
        return PC_OPERATOR_PRIORITY_ADDITIVE;
    case PC_OPERATOR_LOGICAL_AND:
        return PC_OPERATOR_PRIORITY_LOGICAL_AND;
    case PC_OPERATOR_LOGICAL_OR:
        return PC_OPERATOR_PRIORITY_LOGICAL_OR;
    case PC_OPERATOR_EQUAL:
    case PC_OPERATOR_NOT_EQUAL:
        return PC_OPERATOR_PRIORITY_EQUALITY;
    case PC_OPERATOR_GREATER_OR_EQUAL:
    case PC_OPERATOR_LESS_OR_EQUAL:
    case PC_OPERATOR_GREATER:
    case PC_OPERATOR_LESS:
        return PC_OPERATOR_PRIORITY_RELATIONAL;
    case PC_OPERATOR_SHIFT_RIGHT:
    case PC_OPERATOR_SHIFT_LEFT:
        return PC_OPERATOR_PRIORITY_SHIFT;
    case PC_OPERATOR_BITWISE_AND:
        return PC_OPERATOR_PRIORITY_BITWISE_AND;
    case PC_OPERATOR_BITWISE_OR:
        return PC_OPERATOR_PRIORITY_BITWISE_OR;
    case PC_OPERATOR_BITWISE_XOR:
        return PC_OPERATOR_PRIORITY_BITWISE_XOR;
    case PC_OPERATOR_BITWISE_NOT:
    case PC_OPERATOR_LOGICAL_NOT:
        return PC_OPERATOR_PRIORITY_UNARY;
    case PC_OPERATOR_TERNARY_COLON:
    case PC_OPERATOR_TERNARY_QUESTION:
        return PC_OPERATOR_PRIORITY_TERNARY;
    default:
        return PC_OPERATOR_PRIORITY_NONE;
    }
}

/* Source: CoDUOMP.exe 0x00444b50..0x004454a9.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00444b50_004454aa.mcode and the two
 * compiler-emitted dispatch-table pairs at 0x004454ac..0x0044556b.
 * The Linux body at 0x0807a7db..0x0807b789 retains the same evaluator and
 * differs only at the proved local-row layout and token-float load boundary.
 * Name: exact same-module Mac symbol PC_EvaluateTokens. */
qboolean PC_EvaluateTokens(source_t *source, token_t *tokens, int32_t *intvalue, double *floatvalue, qboolean integer)
{
    operator_t *o, *firstoperator, *lastoperator;
    value_t *v, *firstvalue, *lastvalue, *v1, *v2;
    token_t *t;
    qboolean brace = qfalse;
    int32_t parentheses = 0;
    qboolean error = qfalse;
    qboolean lastwasvalue = qfalse;
    qboolean negativevalue = qfalse;
    int32_t questmarkintvalue = 0;
    double questmarkfloatvalue = 0.0;
    qboolean gotquestmarkvalue = qfalse;
    operator_t operator_heap[PC_EVAL_MAX_OPERATORS];
    int32_t numoperators = 0;
    value_t value_heap[PC_EVAL_MAX_VALUES];
    int32_t numvalues = 0;

    firstoperator = lastoperator = NULL;
    firstvalue = lastvalue = NULL;
    if (intvalue)
        *intvalue = 0;
    if (floatvalue)
        *floatvalue = 0.0;
    for (t = tokens; t; t = t->next) {
        switch (t->type) {
        case PC_TOKEN_TYPE_NAME: {
            if (lastwasvalue || negativevalue) {
                SourceError(source, "syntax error in #if/#elif");
                error = qtrue;
                break;
            }
            if (strcmp(t->string, "defined")) {
                SourceError(source, "undefined name %s in #if/#elif", t->string);
                error = qtrue;
                break;
            }
            t = t->next;
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            if (!t) {
                SourceError(source, "defined without name in #if/#elif");
                error = qtrue;
                break;
            }
            if (!strcmp(t->string, "(")) {
                brace = qtrue;
                t = t->next;
            }
            if (!t || t->type != PC_TOKEN_TYPE_NAME) {
                SourceError(source, "defined without name in #if/#elif");
                error = qtrue;
                break;
            }
            if (numvalues >= PC_EVAL_MAX_VALUES) {
                SourceError(source, "out of value space\n");
                error = qtrue;
                break;
            }
            v = &value_heap[numvalues++];
            memset(v, 0, sizeof(*v));
            if (PC_FindHashedDefine(source->defineHash, t->string)) {
                v->intValue = 1;
                v->floatValue = 1.0;
            } else {
                v->intValue = 0;
                v->floatValue = 0.0;
            }
            v->parentheses = parentheses;
            v->next = NULL;
            v->prev = lastvalue;
            if (lastvalue)
                lastvalue->next = v;
            else
                firstvalue = v;
            lastvalue = v;
            if (brace) {
                t = t->next;
                if (!t || strcmp(t->string, ")")) {
                    SourceError(source, "defined without ) in #if/#elif");
                    error = qtrue;
                    break;
                }
            }
            brace = qfalse;
            lastwasvalue = qtrue;
            break;
        }
        case PC_TOKEN_TYPE_NUMBER: {
            if (lastwasvalue) {
                SourceError(source, "syntax error in #if/#elif");
                error = qtrue;
                break;
            }
            if (numvalues >= PC_EVAL_MAX_VALUES) {
                SourceError(source, "out of value space\n");
                error = qtrue;
                break;
            }
            v = &value_heap[numvalues++];
            memset(v, 0, sizeof(*v));
            v->intValue = t->intValue;
            v->floatValue = t->floatValue;
            if (negativevalue) {
                v->intValue = -v->intValue;
                v->floatValue = -v->floatValue;
            }
            v->parentheses = parentheses;
            v->next = NULL;
            v->prev = lastvalue;
            if (lastvalue)
                lastvalue->next = v;
            else
                firstvalue = v;
            lastvalue = v;
            lastwasvalue = qtrue;
            negativevalue = qfalse;
            break;
        }
        case PC_TOKEN_TYPE_PUNCTUATION: {
            if (negativevalue) {
                SourceError(source, "misplaced minus sign in #if/#elif");
                error = qtrue;
                break;
            }
            if (t->subtype == PC_OPERATOR_OPEN_PARENTHESIS) {
                parentheses++;
                break;
            } else if (t->subtype == PC_OPERATOR_CLOSE_PARENTHESIS) {
                parentheses--;
                if (parentheses < 0) {
                    SourceError(source, "too many ) in #if/#elsif");
                    error = qtrue;
                }
                break;
            }
            if (!integer) {
                if (t->subtype == PC_OPERATOR_BITWISE_NOT || t->subtype == PC_OPERATOR_MODULO ||
                    t->subtype == PC_OPERATOR_SHIFT_RIGHT || t->subtype == PC_OPERATOR_SHIFT_LEFT ||
                    t->subtype == PC_OPERATOR_BITWISE_AND || t->subtype == PC_OPERATOR_BITWISE_OR ||
                    t->subtype == PC_OPERATOR_BITWISE_XOR) {
                    SourceError(source, "illigal operator %s on floating point operands\n", t->string);
                    error = qtrue;
                    break;
                }
            }
            switch (t->subtype) {
            case PC_OPERATOR_LOGICAL_NOT:
            case PC_OPERATOR_BITWISE_NOT: {
                if (lastwasvalue) {
                    SourceError(source, "! or ~ after value in #if/#elif");
                    error = qtrue;
                    break;
                }
                break;
            }
            case PC_OPERATOR_INCREMENT:
            case PC_OPERATOR_DECREMENT: {
                /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
                SourceError(source, "++ or -- used in #if/#elif");
                error = qtrue;
                break;
            }
            case PC_OPERATOR_SUBTRACT: {
                if (!lastwasvalue) {
                    negativevalue = qtrue;
                    break;
                }
            }
            /* fall through */
            case PC_OPERATOR_MULTIPLY:
            case PC_OPERATOR_DIVIDE:
            case PC_OPERATOR_MODULO:
            case PC_OPERATOR_ADD:

            case PC_OPERATOR_LOGICAL_AND:
            case PC_OPERATOR_LOGICAL_OR:
            case PC_OPERATOR_GREATER_OR_EQUAL:
            case PC_OPERATOR_LESS_OR_EQUAL:
            case PC_OPERATOR_EQUAL:
            case PC_OPERATOR_NOT_EQUAL:

            case PC_OPERATOR_GREATER:
            case PC_OPERATOR_LESS:

            case PC_OPERATOR_SHIFT_RIGHT:
            case PC_OPERATOR_SHIFT_LEFT:

            case PC_OPERATOR_BITWISE_AND:
            case PC_OPERATOR_BITWISE_OR:
            case PC_OPERATOR_BITWISE_XOR:

            case PC_OPERATOR_TERNARY_COLON:
            case PC_OPERATOR_TERNARY_QUESTION: {
                if (!lastwasvalue) {
                    SourceError(source, "operator %s after operator in #if/#elif", t->string);
                    error = qtrue;
                    break;
                }
                break;
            }
            default: {
                SourceError(source, "invalid operator %s in #if/#elif", t->string);
                error = qtrue;
                break;
            }
            }
            if (!error && !negativevalue) {
                if (numoperators >= PC_EVAL_MAX_OPERATORS) {
                    SourceError(source, "out of operator space\n");
                    error = qtrue;
                    break;
                }
                o = &operator_heap[numoperators++];
                memset(o, 0, sizeof(*o));
                o->operator = t->subtype;
                o->priority = PC_OperatorPriority(t->subtype);
                o->parentheses = parentheses;
                o->next = NULL;
                o->prev = lastoperator;
                if (lastoperator)
                    lastoperator->next = o;
                else
                    firstoperator = o;
                lastoperator = o;
                lastwasvalue = qfalse;
            }
            break;
        }
        default: {
            SourceError(source, "unknown %s in #if/#elif", t->string);
            error = qtrue;
            break;
        }
        }
        if (error)
            break;
    }
    if (!error) {
        if (!lastwasvalue) {
            SourceError(source, "trailing operator in #if/#elif");
            error = qtrue;
        } else if (parentheses) {
            SourceError(source, "too many ( in #if/#elif");
            error = qtrue;
        }
    }
    gotquestmarkvalue = qfalse;
    questmarkintvalue = 0;
    questmarkfloatvalue = 0.0;
    while (!error && firstoperator) {
        v = firstvalue;
        for (o = firstoperator; o->next; o = o->next) {
            if (o->parentheses > o->next->parentheses)
                break;
            if (o->parentheses == o->next->parentheses) {
                if (o->priority >= o->next->priority)
                    break;
            }
            if (o->operator != PC_OPERATOR_LOGICAL_NOT && o->operator != PC_OPERATOR_BITWISE_NOT)
                v = v->next;
            if (!v) {
                SourceError(source, "mising values in #if/#elif");
                error = qtrue;
                break;
            }
        }
        if (error)
            break;
        if (!v) {
            SourceError(source, "mising values in #if/#elif");
            error = qtrue;
            break;
        }
        v1 = v;
        v2 = v->next;
        if (!v2 && o->operator != PC_OPERATOR_LOGICAL_NOT && o->operator != PC_OPERATOR_BITWISE_NOT) {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            SourceError(source, "mising values in #if/#elif");
            error = qtrue;
            break;
        }
        switch (o->operator) {
        case PC_OPERATOR_LOGICAL_NOT:
            v1->intValue = !v1->intValue;
            v1->floatValue = !v1->floatValue;
            break;
        case PC_OPERATOR_BITWISE_NOT:
            v1->intValue = ~v1->intValue;
            break;
        case PC_OPERATOR_MULTIPLY:
            v1->intValue = (int32_t)((uint32_t)v1->intValue * (uint32_t)v2->intValue);
            v1->floatValue *= v2->floatValue;
            break;
        case PC_OPERATOR_DIVIDE:
            if (!v2->intValue || !v2->floatValue) {
                SourceError(source, "divide by zero in #if/#elif\n");
                error = qtrue;
                break;
            }
            if (v1->intValue == INT32_MIN && v2->intValue == -1) {
                /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
                SourceError(source, "integer divide overflow in #if/#elif\n");
                error = qtrue;
                break;
            }
            v1->intValue /= v2->intValue;
            v1->floatValue /= v2->floatValue;
            break;
        case PC_OPERATOR_MODULO:
            if (!v2->intValue) {
                SourceError(source, "divide by zero in #if/#elif\n");
                error = qtrue;
                break;
            }
            if (v1->intValue == INT32_MIN && v2->intValue == -1) {
                /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
                SourceError(source, "integer divide overflow in #if/#elif\n");
                error = qtrue;
                break;
            }
            v1->intValue %= v2->intValue;
            break;
        case PC_OPERATOR_ADD:
            v1->intValue = (int32_t)((uint32_t)v1->intValue + (uint32_t)v2->intValue);
            v1->floatValue += v2->floatValue;
            break;
        case PC_OPERATOR_SUBTRACT:
            v1->intValue = (int32_t)((uint32_t)v1->intValue - (uint32_t)v2->intValue);
            v1->floatValue -= v2->floatValue;
            break;
        case PC_OPERATOR_LOGICAL_AND:
            v1->intValue = v1->intValue && v2->intValue;
            v1->floatValue = v1->floatValue && v2->floatValue;
            break;
        case PC_OPERATOR_LOGICAL_OR:
            v1->intValue = v1->intValue || v2->intValue;
            v1->floatValue = v1->floatValue || v2->floatValue;
            break;
        case PC_OPERATOR_GREATER_OR_EQUAL:
            v1->intValue = v1->intValue >= v2->intValue;
            v1->floatValue = v1->floatValue >= v2->floatValue;
            break;
        case PC_OPERATOR_LESS_OR_EQUAL:
            v1->intValue = v1->intValue <= v2->intValue;
            v1->floatValue = v1->floatValue <= v2->floatValue;
            break;
        case PC_OPERATOR_EQUAL:
            v1->intValue = v1->intValue == v2->intValue;
            v1->floatValue = v1->floatValue == v2->floatValue;
            break;
        case PC_OPERATOR_NOT_EQUAL:
            v1->intValue = v1->intValue != v2->intValue;
            v1->floatValue = v1->floatValue != v2->floatValue;
            break;
        case PC_OPERATOR_GREATER:
            v1->intValue = v1->intValue > v2->intValue;
            v1->floatValue = v1->floatValue > v2->floatValue;
            break;
        case PC_OPERATOR_LESS:
            v1->intValue = v1->intValue < v2->intValue;
            v1->floatValue = v1->floatValue < v2->floatValue;
            break;
        case PC_OPERATOR_SHIFT_RIGHT:
            v1->intValue = coduo_int32_from_bits(coduo_int32_sar_bits(coduo_int32_bits(v1->intValue), (uint32_t)v2->intValue & 31u));
            break;
        case PC_OPERATOR_SHIFT_LEFT:
            v1->intValue = coduo_int32_from_bits(coduo_int32_bits(v1->intValue) << ((uint32_t)v2->intValue & 31u));
            break;
        case PC_OPERATOR_BITWISE_AND:
            v1->intValue &= v2->intValue;
            break;
        case PC_OPERATOR_BITWISE_OR:
            v1->intValue |= v2->intValue;
            break;
        case PC_OPERATOR_BITWISE_XOR:
            v1->intValue ^= v2->intValue;
            break;
        case PC_OPERATOR_TERNARY_COLON: {
            if (!gotquestmarkvalue) {
                SourceError(source, ": without ? in #if/#elif");
                error = qtrue;
                break;
            }
            if (integer) {
                if (!questmarkintvalue)
                    v1->intValue = v2->intValue;
            } else {
                if (!questmarkfloatvalue)
                    v1->floatValue = v2->floatValue;
            }
            gotquestmarkvalue = qfalse;
            break;
        }
        case PC_OPERATOR_TERNARY_QUESTION: {
            if (gotquestmarkvalue) {
                SourceError(source, "? after ? in #if/#elif");
                error = qtrue;
                break;
            }
            questmarkintvalue = v1->intValue;
            questmarkfloatvalue = v1->floatValue;
            gotquestmarkvalue = qtrue;
            break;
        }
        }
        if (error)
            break;
        if (o->operator != PC_OPERATOR_LOGICAL_NOT && o->operator != PC_OPERATOR_BITWISE_NOT) {
            if (o->operator != PC_OPERATOR_TERNARY_QUESTION)
                v = v->next;
            if (v->prev)
                v->prev->next = v->next;
            else
                firstvalue = v->next;
            if (v->next)
                v->next->prev = v->prev;
            else
                lastvalue = v->prev;
        }
        if (o->prev)
            o->prev->next = o->next;
        else
            firstoperator = o->next;
        if (o->next)
            o->next->prev = o->prev;
        else
            lastoperator = o->prev;
    }
    (void)lastvalue;
    (void)lastoperator;
    if (firstvalue) {
        if (intvalue)
            *intvalue = firstvalue->intValue;
        if (floatvalue)
            *floatvalue = firstvalue->floatValue;
    }
    if (!error)
        return qtrue;
    if (intvalue)
        *intvalue = 0;
    if (floatvalue)
        *floatvalue = 0.0;
    return qfalse;
}

/* Source: CoDUOMP.exe 0x00445570..0x004457bb.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_00445570_004457bc.mcode.
 * Name: exact same-module Mac symbol PC_Evaluate. */
qboolean PC_Evaluate(source_t *source, int32_t *intvalue, double *floatvalue, qboolean integer)
{
    token_t token, *firsttoken, *lasttoken;
    token_t *t;
    define_t *define;
    qboolean defined = qfalse;
    qboolean evaluated = qfalse;

    if (intvalue)
        *intvalue = 0;
    if (floatvalue)
        *floatvalue = 0.0;
    if (!PC_ReadLine(source, &token)) {
        SourceError(source, "no value after #if/#elif");
        return qfalse;
    }
    firsttoken = NULL;
    lasttoken = NULL;
    do {
        if (token.type == PC_TOKEN_TYPE_NAME) {
            if (defined) {
                defined = qfalse;
                t = PC_CopyToken(&token);
                t->next = NULL;
                if (lasttoken)
                    lasttoken->next = t;
                else
                    firsttoken = t;
                lasttoken = t;
            } else if (!strcmp(token.string, "defined")) {
                defined = qtrue;
                t = PC_CopyToken(&token);
                t->next = NULL;
                if (lasttoken)
                    lasttoken->next = t;
                else
                    firsttoken = t;
                lasttoken = t;
            } else {
                define = PC_FindHashedDefine(source->defineHash, token.string);
                if (!define) {
                    SourceError(source, "can't evaluate %s, not defined", token.string);
                    goto cleanup;
                }
                if (!PC_ExpandDefineIntoSource(source, &token, define))
                    goto cleanup;
            }
        } else if (token.type == PC_TOKEN_TYPE_NUMBER || token.type == PC_TOKEN_TYPE_PUNCTUATION) {
            t = PC_CopyToken(&token);
            t->next = NULL;
            if (lasttoken)
                lasttoken->next = t;
            else
                firsttoken = t;
            lasttoken = t;
        } else {
            SourceError(source, "can't evaluate %s", token.string);
            goto cleanup;
        }
    } while (PC_ReadLine(source, &token));
    if (!PC_EvaluateTokens(source, firsttoken, intvalue, floatvalue, integer))
        goto cleanup;
    evaluated = qtrue;

cleanup:
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    coduo_pc_free_evaluation_tokens(&firsttoken);
    return evaluated;
}

/* Source: CoDUOMP.exe 0x004457c0..0x00445a57.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004457c0_00445a58.mcode.
 * Name: exact same-module Mac symbol PC_DollarEvaluate. */
qboolean PC_DollarEvaluate(source_t *source, int32_t *intvalue, double *floatvalue, qboolean integer)
{
    int32_t indent;
    qboolean defined = qfalse;
    token_t token, *firsttoken, *lasttoken;
    token_t *t;
    define_t *define;
    qboolean evaluated = qfalse;

    if (intvalue)
        *intvalue = 0;
    if (floatvalue)
        *floatvalue = 0.0;
    if (!PC_ReadSourceToken(source, &token)) {
        SourceError(source, "no leading ( after $evalint/$evalfloat");
        return qfalse;
    }
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (strcmp(token.string, "(")) {
        SourceError(source, "no leading ( after $evalint/$evalfloat");
        return qfalse;
    }
    if (!PC_ReadSourceToken(source, &token)) {
        SourceError(source, "nothing to evaluate");
        return qfalse;
    }
    indent = 1;
    firsttoken = NULL;
    lasttoken = NULL;
    do {
        if (token.type == PC_TOKEN_TYPE_NAME) {
            if (defined) {
                defined = qfalse;
                t = PC_CopyToken(&token);
                t->next = NULL;
                if (lasttoken)
                    lasttoken->next = t;
                else
                    firsttoken = t;
                lasttoken = t;
            } else if (!strcmp(token.string, "defined")) {
                defined = qtrue;
                t = PC_CopyToken(&token);
                t->next = NULL;
                if (lasttoken)
                    lasttoken->next = t;
                else
                    firsttoken = t;
                lasttoken = t;
            } else {
                define = PC_FindHashedDefine(source->defineHash, token.string);
                if (!define) {
                    SourceError(source, "can't evaluate %s, not defined", token.string);
                    goto cleanup;
                }
                if (!PC_ExpandDefineIntoSource(source, &token, define))
                    goto cleanup;
            }
        } else if (token.type == PC_TOKEN_TYPE_NUMBER || token.type == PC_TOKEN_TYPE_PUNCTUATION) {
            if (!strcmp(token.string, "("))
                indent++;
            else if (!strcmp(token.string, ")"))
                indent--;
            if (indent <= 0)
                break;
            t = PC_CopyToken(&token);
            t->next = NULL;
            if (lasttoken)
                lasttoken->next = t;
            else
                firsttoken = t;
            lasttoken = t;
        } else {
            SourceError(source, "can't evaluate %s", token.string);
            goto cleanup;
        }
    } while (PC_ReadSourceToken(source, &token));

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (indent != 0) {
        SourceError(source, "missing ) after $evalint/$evalfloat");
        goto cleanup;
    }

    if (!PC_EvaluateTokens(source, firsttoken, intvalue, floatvalue, integer))
        goto cleanup;
    evaluated = qtrue;

cleanup:
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    coduo_pc_free_evaluation_tokens(&firsttoken);
    return evaluated;
}
