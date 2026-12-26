// Source: uo_cgame_mp_x86.dll 0x30031510..0x300315dc
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30031510_300315dc.mcode

#include "../client_recovered.h"
#include "../globals.h"

#include <stdint.h>

/*
 * CG_DrawRedScore (0x30031510) — HUD-stat display member of the CG_R_TEXT_PAINT
 * emitter family (the 0x30031.. trap-54 / HUD-emit cluster). It renders the current
 * value of one parallel HUD-stat integer (cgs.scores1, the middle
 * sibling of the d8/dc/e0 array) into a short text buffer, runs the trap-52 keyed
 * helper, and then issues one cgame trap 54 (CG_R_TEXT_PAINT) draw whose two leading
 * float coordinates it computes from the caller's object (rect) plus the trap-52
 * result.
 *
 * Register + stack ABI (proven from the instruction stream):
 *   EBX (reg)  : rect — a rectDef_t pointer, never saved/restored here (a
 *                caller-provided register argument, like the ESI-object siblings).
 *                Its floats f_0/f_4/f_8/f_c are all read.
 *   [E+0x04] font  : MOV EBP,[ESP+0x28] at entry (kept in EBP across the body).
 *   [E+0x08] scale  : trap-52 "b" arg and second trap-54 caller word.
 *   [E+0x0C] color  : third trap-54 caller word.
 *   [E+0x10] textStyle  : trailing trap-54 word (last argument).
 *   (E = entry ESP. Plain RET, no imm -> the four stack args are caller-cleaned:
 *   cdecl.)
 *
 * Body:
 *   1. statValue = cgs.scores1.  If it holds the -9999 "unset"
 *      sentinel (CMP EAX,0xffffd8f1), format "-" into the 16-byte display buffer;
 *      otherwise format "%i" of statValue. The formatter is Com_sprintf with dest in
 *      EDI (a 16-byte stack buffer) and size in ESI (16), so:
 *          Com_sprintf(buf, 16, "-")            when unset
 *          Com_sprintf(buf, 16, "%i", statValue) otherwise
 *      ("-" is cg_hudStatUnsetText; "%i" is an ordinary format literal.)
 *   2. r = cgame_syscall(CG_R_TEXT_WIDTH, buf, font, scale, 0). The keyed trap-52 helper
 *      returns an int32 (the machine code FISUBs it, i.e. treats it as an integer).
 *   3. Compute two float coordinates:
 *          coordA = (rect->w + rect->x) - (float)r   (FLD f_8; FADD f_0; FISUB r)
 *          coordB =  rect->h + rect->y               (FLD f_c; FADD f_4)
 *      and emit them as raw 32-bit float bit patterns (the code FSTPs each to a
 *      dword then forwards the dword to the variadic trap, never promoting to
 *      double), exactly as the other trap-54 emitters do.
 *   4. cgame_syscall(CG_R_TEXT_PAINT, bits(coordA), bits(coordB), font, scale, color,
 *                    buf, 0, 0, textStyle).
 *
 * Name adjudication: the .mcode header's size-matched guess "MenuParse_itemDef"
 * is REJECTED. This function parses no menu/itemDef tokens; it is a fixed-arity
 * HUD-stat display emitter that formats one integer and dispatches cgame trap 54
 * through *0x30085e9c, structurally a twin of the 0x304480e0-stat display emitter
 * at the adjacent 0x300315e0 and of CG_Draw1stPlace (0x30031b60), the
 * other reader of this same stat slot. The match was a pure 0xcc size collision
 * with no behavioral basis (the contract forbids size-based naming). The engine
 * service behind trap 52 / trap 54 is unproven (no cgame syscall-id table
 * recovered). Retail UO ui_mp/menudef.h assigns owner-draw id 28 the exact name
 * CG_RED_SCORE, and the same-module macOS binary exports CG_DrawRedScore.
 */

/* 16-byte display-string buffer used as the trap-54 string argument. Proven from
 * MOV ESI,0x10 (the Com_sprintf size) and LEA EDI,[ESP+0x18] (dest). */
enum { CG_HUDSTAT_STRING_SIZE = 16 };

void CG_DrawRedScore(rectDef_t *rect /* EBX */, intptr_t font, intptr_t scale, intptr_t color, intptr_t textStyle)
{
    int32_t value;
    char num[CG_HUDSTAT_STRING_SIZE];
    float coordA;
    float coordB;

    /* MOV EAX,[0x304480dc] ; CMP EAX,0xffffd8f1 (== -9999). Signed sentinel gate. */
    if (cgs.scores1 == CG_SCORE_VALUE_UNSET) {
        /* JNZ not taken: PUSH "-" ; Com_sprintf(buf, 16, "-"). */
        Com_sprintf(num, CG_HUDSTAT_STRING_SIZE, cg_hudStatUnsetText);
    } else {
        /* PUSH cgs.scores1 ; PUSH "%i" ; Com_sprintf(buf, 16, "%i", cgs.scores1). */
        Com_sprintf(num, CG_HUDSTAT_STRING_SIZE, "%i", cgs.scores1);
    }

    /*
     * cgame_syscall(CG_R_TEXT_WIDTH, buf, font, scale, 0) -> int32.  (id first, then
     * PUSH &buf ; PUSH EBP(font) ; PUSH ECX(scale) ; PUSH 0.)  The trap-52 helper
     * returns an integer (FISUB below reads it as an integer memory operand).
     */
    value = (int32_t)cgame_syscall(CG_R_TEXT_WIDTH, (intptr_t)num, font, scale, 0);

    /* FLD f_8 ; FADD f_0 ; FISUB (integer)value (0x3003159e). value is
     * subtracted as an INTEGER straight into the 80-bit chain -- no FSTP DWORD
     * rounds it first, so no (float) cast here (that would round under -std=c11). */
    coordA = (float)(((WIDE_FLOAT)rect->w + (WIDE_FLOAT)rect->x) - (WIDE_FLOAT)value);
    /* FLD f_c ; FADD f_4. */
    coordB = rect->h + rect->y;

    /*
     * cgame_syscall(CG_R_TEXT_PAINT, bits(coordA), bits(coordB), font, scale, color,
     *               buf, 0, 0, textStyle) — the 10-slot trap-54 draw frame. Both floats
     * are forwarded as their raw 32-bit words (FSTP float -> dword), matching the
     * rest of the CG_R_TEXT_PAINT emitter family.
     */
    cgame_syscall(CG_R_TEXT_PAINT, CG_FloatBits(coordA), CG_FloatBits(coordB), font, scale, color, (intptr_t)num, 0,
                  0, textStyle);
}
