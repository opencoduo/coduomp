// Source: uo_cgame_mp_x86.dll at the RVAs noted below.
// Evidence: corresponding cgame_mp/mcode/uo_cgame_mp_x86/FUN_*.mcode records.

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

#include <math.h>
#include <string.h>

void CG_FreeLocalEntity(localEntity_t *le) /* 0x3002aa30 */
{
    if (!le->prev) {
        CG_Error("CG_FreeLocalEntity: not active");
    }

    /* The target issues individual loads in a fixed order: next is loaded before
     * the DEC/store, and prev and next are reloaded around the first link write.
     * The statements below perform those same loads and stores. */
    cg_numLocalEntities = coduo_int32_from_bits((uint32_t)cg_numLocalEntities - 1u); /* aa42..aa4b */

    le->prev->next = le->next;                 /* 0x3002aa47..0x3002aa52 */
    le->next->prev = le->prev;                 /* 0x3002aa55..0x3002aa60 */

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    le->prev = NULL;
    le->next = cg_freeLocalEntities;           /* 0x3002aa5a */
    cg_freeLocalEntities = le;
}

void CG_LoadingString(const char *text) /* 0x3002a4e0 */
{
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (!text) {
        cg.infoScreenText[0] = '\0';
    } else {
        Q_strncpyz(cg.infoScreenText, text, sizeof(cg.infoScreenText));
    }

    if (text && text[0]) {
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        CG_Printf("%s", va("LOADING... %s\n", text));
    }
    trap_UpdateScreen();
}

void CG_FlameLerpVec(const vec3_t from, const vec3_t to, float fraction,
                vec3_t out) /* 0x30023b20 */
{
    /* 0x30023b20: inverse stays unrounded in st(0) across the three
     * multiplies (FLD ST0 copies, no float store); each inverse*from[k]
     * is STORED to out[k] (rounds to float) and then reloaded by the
     * fraction*to[k] add -- two roundings per component, in this order.
     * 0x30023b20..0x30023b26: 1.0f - fraction is itself unrounded, and each
     * fraction*to[k] product feeds its FADD without a store (0x30023b3e..0x30023b5f). */
    WIDE_FLOAT inverse = 1.0L - (WIDE_FLOAT)fraction;
    out[0] = (float)(inverse * from[0]);
    out[1] = (float)(inverse * from[1]);
    out[2] = (float)(inverse * from[2]);
    out[0] = (float)((WIDE_FLOAT)fraction * to[0] + out[0]);
    out[1] = (float)((WIDE_FLOAT)fraction * to[1] + out[1]);
    out[2] = (float)((WIDE_FLOAT)fraction * to[2] + out[2]);
}

qboolean CG_CheckDrawScoreboardLine(int32_t *line, float y,
                                     float height) /* 0x30036ed0 */
{
    if (cg.scoreboardOverflowed != 0) {
        return qfalse;
    }
    if (*line < cg.scoreboardScrollPos) {
        *line = coduo_int32_from_bits((uint32_t)*line + 1u);
        return qfalse;
    }
    WIDE_FLOAT bottom = (WIDE_FLOAT)y + (WIDE_FLOAT)height;
    /* TEST AH,0x41 takes the draw path for ordered <= and unordered. */
    if (!(bottom > 432.0f)) {
        *line = coduo_int32_from_bits((uint32_t)*line + 1u);
        return qtrue;
    }
    cg.scoreboardOverflowed = qtrue;
    return qfalse;
}
