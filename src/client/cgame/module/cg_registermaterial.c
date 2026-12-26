// Source: uo_cgame_mp_x86.dll 0x3003db80..0x3003dd9f
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3003db80_3003dd9f.mcode
//
// trap_R_RegisterShader (0x3003db80) — register a render MATERIAL by name and
// return its qhandle_t, pumping the connect/loading screen once first.
//
// This is the generic material register; the earlier first-caller-derived
// CG_RegisterFlameMaterial name was rejected once the wider caller set proved it.
// Its whole payload is the final trap: cgame_syscall(CG_REGISTER_MATERIAL, name,
// param) at 0x3003dd8a, whose result (a qhandle_t) is returned. Callers observe it as
// f(name, param): CG_InitFlameChunks passes (buf, 4), CG_RegisterItemVisuals /
// CG_HeadIcon pass (icon, 5), etc. `param` is the material sort/type flag.
//
// Before that register, when NO snapshot is installed yet and no screen redraw is
// already running (cg.snap == NULL && cg_updateScreenActive == 0), it runs one full
// connect/LOADING-screen frame so the loading bar advances while assets stream in.
// That loading block is byte-identical to the loading half of CG_DrawActive
// (0x3001c120) and to its sibling register-wrappers:
//   * CG_RegisterModel (0x3003d940) — identical body, final trap 0x2d instead of 0x30.
//   * the 0x3002ba50 connect cluster — inlines the same block.
// When a snapshot IS present (cg.snap != NULL), or a redraw is already active, it
// jumps straight to the material register (0x3003dd80) and skips all screen work.
//
// Loading block (mirrors CG_DrawActive's, proven by the same cvars/strings/traps):
//   - mark cg_updateScreenActive = 1 for the duration; DEC it on the way out;
//   - clear each server-set "cl_serverload*" cvar that is currently flagged set
//     (Cvar_Set map/gametype to "", waiting to "0");
//   - resolve the map name from config-string 0 via Info_ValueForKey(info,"mapname"),
//     register its levelshot "levelshots/<map>.tga" (RegisterShader sort 2), falling
//     back to "menu/art/unknownmap" if absent/zero;
//   - R_SetColor(NULL); draw the levelshot full-screen via trap_R_DrawStretchPic
//     (virtual 640x480 scaled by cgs_screenX/YScale, texcoords 0,0..1,1);
//   - read "com_expectedhunkusage", and if > 0 divide the current hunk usage
//     (trap 0x3f) by it, clamp to 1.0, and draw the loading bar via
//     CG_HorizontalPercentBar(200, 468, 240, 10, frac);
//   - trap_UpdateScreen (trap 0x19) to force an out-of-frame present.
//
// Name adjudication: the .mcode size-guess "Weapon_Melee" (from game_mp_uo, wrong
// DLL) is REJECTED — this fires no weapon; it registers a material. The canonical
// address decl trap_R_RegisterShader(const char *name, int param) at 0x3003db80 is
// CORRECT (the many callers CALL this exact address); its comment's vague "flame
// warm-up work guarded by an internal flag" is precisely this loading-screen pump.
// The resolved source-level symbol is trap_R_RegisterShader.
//
// One extra call vs CG_DrawActive: CG_DrawInformation(0) (0x3002a530) is invoked
// once right before EACH RegisterShader as a loading pump; its return is discarded.
//
// i386/ABI facts (not source behavior):
//   * /GS cookie: __security_cookie (0x30081650) is snapshotted into the frame and
//     verified by __security_check_cookie (0x30061639) before RET. Omitted.
//   * The two args (name, param) sit above the return address; the register-material
//     epilogue reads them straight from the incoming stack and the whole frame plus
//     the trap's 3 pushes are freed by one ADD ESP,0x68. Caller-cleaned cdecl.

#include "../globals.h"
#include "../client_recovered.h"

#include <stddef.h>
#include <stdint.h>

qhandle_t trap_R_RegisterShader(const char *name, int param)
{
    /* Retail inlines CG_DrawInformation(qfalse) here: the loading screen is
     * pumped while no snapshot is installed and no redraw is in progress. */
    CG_DrawInformation(qfalse);
    return (qhandle_t)cgame_syscall(CG_REGISTER_MATERIAL, (intptr_t)name, param);
}
