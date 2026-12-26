#include "../client_recovered.h"
#include "../globals.h"

// Source: uo_cgame_mp_x86.dll 0x3001d160..0x3001d200
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3001d160_3001d200.mcode
//
// CG_TileClear — fill the letterbox border around a cropped 3D view with a tiling
// shader. When the 3D view does not cover the whole backbuffer, the four regions
// outside it (top, bottom, left, right) must be repainted each frame so stale
// pixels don't show through; this routine tiles cgs.media.backTileShader across
// each of those four edges via CG_TileClearBox (0x3001d0d0). When the view IS the
// full screen it returns without drawing anything.
//
// NAME: matches Quake3 CG_TileClear exactly — the "skip if the render rect equals
// (0,0,vidWidth,vidHeight)" guard followed by four CG_TileClearBox edge draws is
// the canonical CG_TileClear shape. The same-module PPC bank
// (cgame_mp/inputs/ppc_function_names.tsv) lists cgame_mp!CG_TileClear as the parent
// of cgame_mp!CG_TileClearBox, and its helper here (0x3001d0d0) is CG_TileClearBox.
// The .mcode size-matched guess "InitWeaponInfo" is REJECTED: InitWeaponInfo parses
// and populates weapon-config structures; this function reads a view rectangle and
// vidWidth/vidHeight, tests for full-screen coverage, and issues four 2D tile-fill
// draws — no weapon data, no parsing. Size matching (win 0xa0 == 0xa0) is forbidden
// by the contract and is not evidence.
//
// GLOBALS consumed (resolved during this reconstruction, renamed at their
// definitions in globals.h/globals.c):
//   cg.refdef.x      = [0x30487a78]  render rect x      (EAX)
//   cg.refdef.y      = [0x30487a7c]  render rect y      (ESI)
//   cg.refdef.width  = [0x30487a80]  render rect width  (ECX)
//   cg.refdef.height = [0x30487a84]  render rect height (EDI)
//   cgs.glconfig.vidWidth  = [0x30447a88]  backbuffer width  (EBX)
//   cgs.glconfig.vidHeight = [0x30447a8c]  backbuffer height (EBP)
//   cgs.media.backTileShader = [0x3044b6f0] tiling shader handle (reloaded into
//                                           EAX before each CG_TileClearBox call).
//
// FULL-SCREEN GUARD (0x3001d16e..0x3001d198): the code draws unless ALL of
//   rx == 0 && ry == 0 && rw == vidWidth && rh == vidHeight
// hold. Instruction proof:
//   TEST EAX,EAX ; JNZ draw      -> rx != 0        => draw
//   TEST ESI,ESI ; JNZ draw      -> ry != 0        => draw
//   CMP  ECX,EBX ; JNZ draw      -> rw != vidWidth => draw
//   CMP  EDI,EBP ; JZ  skip      -> rh == vidHeight => (all four equal) skip
//
// The four CG_TileClearBox argument tuples below were derived by a byte-exact
// stack simulation of the interleaved PUSH / MOV [ESP+n] stream (each callee takes
// hShader in EAX plus arg0..arg3 as cdecl stack slots [ESP+4..+0x10], and does not
// clean the caller's args — the caller balances with ADD ESP,0x40 at 0x3001d1f5).
// Note the integer edge arithmetic is computed in registers and forwarded as-is:
//   edgeXR = rx + rw - 1   (LEA [ECX+EAX-1] at 0x3001d19f, spilled and reloaded)
//   edgeYB = ry + rh - 1   (LEA [EDI+ESI-1] at 0x3001d1b1)
// CG_TileClearBox maps these four edges to ordinary x/y/w/h and derives tiled
// texture coordinates from the integer edges before forwarding the shader.
//
// i386 calling convention: standard cdecl, no arguments (RET with no immediate at
// 0x3001d1ff; the trailing ADD ESP,8 unwinds the two-dword local scratch reserved
// by SUB ESP,8 at entry). EBX/EBP/ESI/EDI save/restore is ABI, not source behavior.

void CG_TileClear(void)
{
    int32_t top, bottom, left, right;
    int32_t w, h;

    /* 0x3001d160..0x3001d186: the machine code loads x, width, vidWidth,
     * vidHeight, y, height in this order before testing the captured x. */
    w = cgs.glconfig.vidWidth;
    h = cgs.glconfig.vidHeight;

    // Full-screen 3D view: nothing outside it to clear.
    if (cg.refdef.x == 0 && cg.refdef.y == 0 && cg.refdef.width == w && cg.refdef.height == h) {
        return;
    }

    // Precomputed inclusive right/bottom edges (x+width-1, y+height-1), matching the two
    // LEA instructions; computed with 32-bit wrapping semantics.
    top = cg.refdef.y;
    bottom = coduo_int32_from_bits((uint32_t)top + (uint32_t)cg.refdef.height - 1u);
    left = cg.refdef.x;
    right = coduo_int32_from_bits((uint32_t)left + (uint32_t)cg.refdef.width - 1u);

    // CALL1 (0x3001d1b5): top strip. args (arg0..arg3) = (0, 0, w, top).
    CG_TileClearBox((int32_t)cgs.media.backTileShader, 0, 0, w, top);

    // CALL2 (0x3001d1c6): bottom strip. args = (0, bottom, w, h-bottom).
    CG_TileClearBox((int32_t)cgs.media.backTileShader, 0, bottom, w, coduo_int32_from_bits((uint32_t)h - (uint32_t)bottom));

    // CALL3 (0x3001d1dc): left strip. args = (0, top, left, height).
    // (arg2 = left via ECX reloaded from the spilled x at [ESP+0x30]; EDI recomputed
    //  as (bottom - top) + 1 = height.)
    CG_TileClearBox((int32_t)cgs.media.backTileShader, 0, top, left,
                    coduo_int32_from_bits((uint32_t)bottom - (uint32_t)top + 1u));

    // CALL4 (0x3001d1f0): right strip. args = (right, top, w-right, height).
    // (arg0/EAX = right reloaded from the spilled x+width-1 at [ESP+0x44];
    //  arg2 = w - right via SUB EBX,EAX.)
    CG_TileClearBox((int32_t)cgs.media.backTileShader, right, top, coduo_int32_from_bits((uint32_t)w - (uint32_t)right),
                    coduo_int32_from_bits((uint32_t)bottom - (uint32_t)top + 1u));
}
