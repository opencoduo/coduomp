// Source: uo_cgame_mp_x86.dll 0x3003d940..0x3003db5f
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3003d940_3003db5f.mcode
//
// trap_R_RegisterModel(const char *name, int category) -> qhandle_t model handle.
//
// Register a render model by name and return its engine qhandle_t
// (0 => the model could not be loaded). This is a thin trap wrapper with an
// inline "pump the loading screen while precaching" body:
//
//   * If a client snapshot is already installed (cg.snap != NULL), OR a
//     synchronous redraw is already in progress (cg_updateScreenActive != 0),
//     it skips straight to the registration trap. During normal play the
//     precache work is done, so this is the fast path.
//
//   * Otherwise (loading/connecting, no snapshot, no reentry) it runs one pass
//     of the connect/loading screen — identical to the loading half of
//     CG_DrawActive (0x3001c120): clear the three cl_serverload* cvars the
//     server set, draw the current map's levelshot (or "menu/art/unknownmap")
//     full-screen via trap_R_DrawStretchPic, draw the com_expectedhunkusage
//     progress bar (fraction = trap(0x3f) / atoi(...), clamped to 1.0), and
//     force a synchronous present via trap_UpdateScreen (trap 0x19). This makes
//     the load screen animate between successive asset registrations.
//
//   * In every case it finally forwards (name, category) to the register-model
//     trap cgame_syscall(CG_R_REGISTER_MODEL /*0x2d*/, name, category) and
//     returns the full qhandle_t result.
//
// TWIN: CG_RegisterShader (0x3003db80) is byte-for-byte identical to this
// function except its terminal trap id is CG_REGISTER_MATERIAL (0x30, register
// shader/material) instead of CG_R_REGISTER_MODEL (0x2d, register model). They
// are the classic id-Tech trap_R_RegisterModel / CG_RegisterShader register pair,
// each carrying the same loading-screen pump so that both model and shader
// precache passes update the screen.
//
// NAME ADJUDICATION: the .mcode header's mechanical name "ScriptMover_Updatemove"
// is REJECTED — a pure size-match ("win size 0x21f, matched size 0x220") against
// a game_mp_uo SERVER script-mover routine (wrong DLL, forbidden as an identity
// signal). This function does no mover/script work: it resets client-only
// cl_serverload* cvars, draws the "levelshots/%s.tga" / "menu/art/unknownmap"
// loading art, and forwards (name, category) to the register-MODEL trap 0x2d,
// with the qhandle_t consumed as a model handle by every caller
// (CG_BuildCorpseDObjModels category 7, CG_RegisterItemVisuals categories 6/7).
// The name trap_R_RegisterModel is already used across the corpus (globals.h weapon
// registration comments) for 0x3003d940; this reconstruction confirms it.
//
// i386/ABI facts recorded but NOT source-level behavior:
//   * /GS stack cookie: __security_cookie (0x30081650) is snapshotted into the
//     frame on entry ([ESP+0x58]) and verified by __security_check_cookie
//     (0x30061639, ECX = saved cookie) on the single RET. Omitted from the body.
//   * cdecl, caller-cleaned (RET, not RET imm; the caller does ADD ESP,8 over the
//     two pushed args). The terminal syscall result is returned unchanged in EAX;
//     consumers that own 16-bit DObj handle fields word-store it.
//   * EBX/ESI are callee-saved and used as the loading-pump's key/scratch
//     registers (EBX = "mapname" key pointer, ESI = the levelshot shader handle);
//     they carry no cross-call state relevant to the source.

#include "../globals.h"
#include "../client_recovered.h"

#include <stddef.h>
#include <stdint.h>

/*
 * trap_R_RegisterModel (0x3003d940).
 *
 * `name` is the first stack argument ([ESP+0x60] after SUB ESP,0x5c) and
 * `category` the second ([ESP+0x64]); both are forwarded to the register trap in
 * that order. The intervening loading-screen pump uses neither argument.
 */
qhandle_t trap_R_RegisterModel(const char *name, int category)
{
    /* Retail inlines CG_DrawInformation(qfalse) here: the loading screen is
     * pumped while no snapshot is installed and no redraw is in progress. */
    CG_DrawInformation(qfalse);
    return (qhandle_t)cgame_syscall(CG_R_REGISTER_MODEL, (intptr_t)name, category);
}
