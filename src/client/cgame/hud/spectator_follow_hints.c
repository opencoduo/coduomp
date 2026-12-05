// Source: uo_cgame_mp_x86.dll 0x3001bd50..0x3001bed8
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3001bd50_3001bed8.mcode
//
// CG_DrawSpectatorFollowHints — draw the spectator "follow" key-hint HUD: up to
// three bottom-of-screen text lines that tell a spectator who is following a player
// which keys advance to the next/previous player and which stops following. Each
// line is "<localized label>: <bound key(s)>" (built with va(label, keyString)),
// drawn white at x=240, font scale 0.2083, stacked down y=416/426/436 via the 2D
// text-draw trap trap_R_Text_Paint (id 54).
//
// Gates (both must pass or the function returns immediately):
//   1. cg_descriptiveText_vmCvar.integer (.data 0x3052f6ac) — a cvar-integer mirror read
//      as a boolean enable flag. `if (!cg_descriptiveText_vmCvar.integer) return;`
//      (MOV EAX,[0x3052f6ac]; TEST EAX,EAX; JZ end at 0x3001bd53/bd58/bd7a).
//   2. cg.snap->ps.playerStateFlags (cg.snap = 0x30459160, field +0x18) must carry
//      at least one of the follow bits: `if (!(flags & 0x300000)) return;`
//      (TEST [EAX+0x18],0x300000; JZ end at 0x3001bd85/bd8c).
//
// After the gates it refreshes the UI key-binding cache (Controls_GetConfig,
// 0x30056790) so the key strings it is about to render reflect the live bindings.
//
// The three lines (each guarded by a distinct playerState flag bit):
//   A. flags & 0x100000  -> label CGAME_FOLLOWNEXTPLAYER, key of "+attack",       y=416
//   B. flags & 0x100000  -> label CGAME_FOLLOWPREVIOUSPLAYER, key of "toggle cl_run", y=426
//      (lines A+B share the 0x100000 branch; if it runs, the running y for line C
//       is advanced to 436, otherwise line C keeps y=416.)
//   C. flags & 0x200000  -> label CGAME_FOLLOWSTOP, key of "toggle cl_run" (or, if
//      that is unbound, "+speed"), y = running y (436 if A/B ran, else 416).
//
// Per-line key lookup (GetKeyBindingLocalizedString, 0x30056b40; register-split ABI
// EAX=&outStr, ECX=command): it fills `keyStr` with the human-readable name of the
// key(s) bound to the command and returns the bound-key count. When the command is
// unbound (count == 0) the machine code overwrites the outStr slot with the command
// literal itself (MOV [ESP],cmd), so the hint falls back to showing the raw command
// token rather than an empty/garbage string. Line C additionally treats a fully
// unbound pair (both "toggle cl_run" and "+speed" return 0) as "skip line C".
//
// The label is localized via CG_SafeTranslateString_Internal("cgame", "CGAME_FOLLOW..."), and
// va(label, keyStr) formats the label (a printf-style format string with one %s
// slot) against the bound key name. The result is drawn with trap_R_Text_Paint's 9-word
// vector (x, y, 0, scale, &color, text, 0, 0, style=3) where &color points at the
// 4-float white RGBA {1,1,1,1} built on the stack at entry.
//
// Name adjudication: the .mcode header's "PM_AirMove" is a pure win-size==0x188
// corpus match with zero behavioral basis and is REJECTED — this is a cgame HUD
// draw routine (reads cg.snap, calls UI_* key-binding helpers, CG_SafeTranslateString_Internal,
// va, and the trap_R_Text_Paint 2D text emitter), not a bg_pmove air-acceleration step
// (no velocity/wishdir/accel math, no pmove_t). Named by proven role. The gate
// global 0x3052f6ac is renamed cg_descriptiveText_vmCvar.integer (its sole DLL reference
// is this read); the exact cvar name is unproven.
//
// Float precision: every coordinate/scale/color constant is a raw 32-bit float
// immediate forwarded verbatim to the variadic trap; passed through CG_FloatBits so
// the bit pattern is reproduced exactly (no double promotion), matching the family.
//   0x43700000 = 240.0f (x)   0x43d00000 = 416.0f   0x43d50000 = 426.0f
//   0x43da0000 = 436.0f       0x3e555555 = 0.20833333f (scale)  0x3f800000 = 1.0f
//
// ABI: plain __cdecl, void(void). SUB ESP,0x18 reserves the frame (outStr slot at
// [ESP+0], the running y at [ESP+4], and the 4-float white color at [ESP+8..0x14]);
// each draw block pushes 8 bytes of va args + 0x24 of trap args and balances them
// with ADD ESP,0x2c (va is cdecl caller-clean); ADD ESP,0x18 / RET closes the frame.

#include "client/cgame/globals.h"
#include "client/cgame/client_recovered.h"
#include "client/common/client_format_validation.h"
#include <string.h>

// Text style/flags constant passed as trap_R_Text_Paint's final word for every line.
#define FOLLOW_HINT_TEXT_STYLE 3

/* NOT_FROM_ORIGINAL_SOURCE: applies the one-string localization contract used
 * by all three follow hints. Invalid mounted text remains visible literally. */
static const char *cgame_compat_format_follow_hint(
    const char *format, const char *keyString)
{
    if (client_compat_validate_format_signature(format, "s") == qfalse) {
        Com_Printf("WARNING: rejected invalid spectator-follow format\n");
        return format;
    }
    return va(format, keyString);
}

void CG_DrawSpectatorFollowHints(void)
{
    /* The cvar dword is read at 0x3001bd53 before the four color stores and the
     * captured value is tested afterward. */
    int32_t descriptiveTextEnabled = cg_descriptiveText_vmCvar.integer;
    float followHintColorWhite[4] = { 1.0f, 1.0f, 1.0f, 1.0f };

    if (!descriptiveTextEnabled) {
        return;
    }

    // Both follow bits must be resolvable before doing any work.
    if (!(cg.snap->ps.playerStateFlags & 0x300000u)) {
        return;
    }

    // Refresh the cached key bindings so the rendered key names are current.
    Controls_GetConfig();

    /* 0x3001bd97 snapshots the post-update flags before the running-y store. */
    uint32_t nextPreviousFlags = cg.snap->ps.playerStateFlags;
    float stopLineY = 416.0f;

    if (nextPreviousFlags & 0x100000u) {
        char *keyStr;
        const char *translatedLabel;
        const char *text;

        // Line A: "Next Player" bound to "+attack".
        if (GetKeyBindingLocalizedString("+attack", &keyStr) == 0) {
            keyStr = "+attack"; // unbound: show the raw command token
        }
        translatedLabel = CG_SafeTranslateString_Internal(
            "cgame", "CGAME_FOLLOWNEXTPLAYER");
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        text = cgame_compat_format_follow_hint(translatedLabel, keyStr);
        trap_R_Text_Paint(CG_FloatBits(240.0f), CG_FloatBits(416.0f), 0,
                          CG_FloatBits(0.20833333f),
                          (intptr_t)followHintColorWhite, (intptr_t)text,
                          0, 0, FOLLOW_HINT_TEXT_STYLE);

        // Line B: "Previous Player" bound to "+melee" (0x30076aa8, loaded at
        // 0x3001be0b/0x3001be19). A prior pass used the ADJACENT .rdata string
        // "toggle cl_run" (0x30076a98) -- which is Line C's command, not this one.
        if (GetKeyBindingLocalizedString("+melee", &keyStr) == 0) {
            keyStr = "+melee"; // unbound: show the raw command token
        }
        translatedLabel = CG_SafeTranslateString_Internal(
            "cgame", "CGAME_FOLLOWPREVIOUSPLAYER");
        text = cgame_compat_format_follow_hint(translatedLabel, keyStr);
        trap_R_Text_Paint(CG_FloatBits(240.0f), CG_FloatBits(426.0f), 0,
                          CG_FloatBits(0.20833333f),
                          (intptr_t)followHintColorWhite, (intptr_t)text,
                          0, 0, FOLLOW_HINT_TEXT_STYLE);

        stopLineY = 436.0f;
    }

    if (cg.snap->ps.playerStateFlags & 0x200000u) {
        char *keyStr;
        const char *translatedLabel;
        const char *text;

        // Line C: "Stop Following" — its key is whichever of "toggle cl_run" or
        // "+speed" is currently bound; if neither is bound, the line is skipped.
        if (GetKeyBindingLocalizedString("toggle cl_run", &keyStr) == 0 &&
            GetKeyBindingLocalizedString("+speed", &keyStr) == 0) {
            return;
        }
        translatedLabel =
            CG_SafeTranslateString_Internal("cgame", "CGAME_FOLLOWSTOP");
        text = cgame_compat_format_follow_hint(translatedLabel, keyStr);
        trap_R_Text_Paint(CG_FloatBits(240.0f), CG_FloatBits(stopLineY), 0,
                          CG_FloatBits(0.20833333f),
                          (intptr_t)followHintColorWhite, (intptr_t)text,
                          0, 0, FOLLOW_HINT_TEXT_STYLE);
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: all tracking is local. The only network requests
 * are ordinary spectator button edges; snapshots remain authoritative. */
enum {
    CODUOMP_SPEC_LOCK_NONE = -1,
    CODUOMP_SPEC_COMMAND_BACKUP = 128,
    CODUOMP_SPEC_CAN_CYCLE = 0x100000,
    CODUOMP_SPEC_POLL_MS = 300,
    CODUOMP_SPEC_RETRY_MIN_MS = CODUOMP_SPEC_POLL_MS,
    CODUOMP_SPEC_RETRY_MAX_MS = 3000,
    CODUOMP_SPEC_REPLY_MARGIN_MS = 100,
    CODUOMP_SPEC_BATCH_LIMIT = MAX_CLIENTS / 2,
    CODUOMP_SPEC_CYCLE_NEXT = 1,
    CODUOMP_SPEC_CYCLE_PREVIOUS = -1
};
#define CODUOMP_SPEC_LOCK_SCALE 0.20833333f
#define CODUOMP_SPEC_LOCK_HINT_X 240.0f
#define CODUOMP_SPEC_LOCK_HINT_Y 448.0f
#define CODUOMP_SPEC_LOCK_STATUS_Y 390.0f
#define CODUOMP_SPEC_LOCK_SCREEN_WIDTH 640.0f
static int coduomp_spectator_lock_target = CODUOMP_SPEC_LOCK_NONE;
static qboolean coduomp_lock_input_initialized;
static int coduomp_lock_last_command;
static usercmd_t coduomp_lock_previous_input;
static qboolean coduomp_lock_request_pending;
static qboolean coduomp_lock_batch_draining;
static int coduomp_lock_request_snapshot;
static int coduomp_lock_request_view;
static int coduomp_lock_last_poll;
static int coduomp_lock_request_time;
static int coduomp_lock_request_timeout;
static int coduomp_lock_batch_limit = CODUOMP_SPEC_BATCH_LIMIT;
static int coduomp_lock_last_batch;

/* NOT_FROM_ORIGINAL_SOURCE: temporary view/input changes pause acquisition
 * without changing the player's explicit lock selection. */
void coduomp_suspend_spectator_lock(void)
{
    cgame_syscall(CG_CODUOMP_SPECTATOR_INPUT, CODUOMP_SPEC_INPUT_CANCEL, 0, 0, 0);
    coduomp_lock_batch_draining = qfalse;
    coduomp_lock_request_pending = qfalse;
    coduomp_lock_batch_limit = CODUOMP_SPEC_BATCH_LIMIT;
}

/* NOT_FROM_ORIGINAL_SOURCE: release the selection only on explicit unlock,
 * manual cycling, target departure/spectator team, or a new cgame session. */
void coduomp_clear_spectator_lock(void)
{
    coduomp_suspend_spectator_lock();
    coduomp_spectator_lock_target = CODUOMP_SPEC_LOCK_NONE;
}

/* NOT_FROM_ORIGINAL_SOURCE: reset when initializing or shutting down cgame. */
void coduomp_reset_spectator_lock(void)
{
    coduomp_clear_spectator_lock();
    coduomp_lock_input_initialized = qfalse;
    memset(&coduomp_lock_previous_input, 0, sizeof(coduomp_lock_previous_input));
}

/* NOT_FROM_ORIGINAL_SOURCE: manual wheel navigation uses the same button
 * edges as attack/melee cycling, through a local engine command. It does not
 * send throttled client text commands or change the user's bindings. */
void coduomp_manual_spectator_cycle(qboolean next)
{
    coduomp_clear_spectator_lock();
    cgame_syscall(CG_SEND_CONSOLE_COMMAND,
                  (intptr_t)(next ? "coduomp_specnext\n" : "coduomp_specprev\n"));
}

/* NOT_FROM_ORIGINAL_SOURCE: a departed slot must never transfer its lock to
 * a replacement player, even if several snapshots are processed in one frame. */
void coduomp_spectator_lock_departed(int clientNum)
{
    if (coduomp_spectator_lock_target == clientNum) {
        coduomp_clear_spectator_lock();
        CG_GameMessage("Spectator lock cleared: player disconnected.");
    }
}

/* NOT_FROM_ORIGINAL_SOURCE: allow wheel navigation while the target is dead. */
qboolean coduomp_has_spectator_lock(void)
{
    return coduomp_spectator_lock_target >= 0;
}

/* NOT_FROM_ORIGINAL_SOURCE: jump toggles the lock; manual cycle presses
 * release it. Mask engine-generated acquisition buttons before detecting
 * edges so automatic cycling never unlocks. View-state changes are not input. */
static void coduomp_spectator_lock_input(qboolean canCycle)
{
    int latest = trap_GetCurrentCmdNumber();
    if (!coduomp_lock_input_initialized) {
        coduomp_lock_last_command = latest;
        trap_GetUserCmd(latest, &coduomp_lock_previous_input);
        coduomp_lock_previous_input.buttons &= (uint8_t)~cgame_syscall(CG_CODUOMP_SPECTATOR_INPUT, CODUOMP_SPEC_INPUT_BUTTONS, latest, 0, 0);
        coduomp_lock_input_initialized = qtrue;
        return;
    }
    int count = coduo_wrap_sub_i32(latest, coduomp_lock_last_command);
    if (count < 0 || count > CODUOMP_SPEC_COMMAND_BACKUP) count = CODUOMP_SPEC_COMMAND_BACKUP;
    for (int offset = count - 1; offset >= 0; --offset) {
        usercmd_t cmd;
        int number = coduo_wrap_sub_i32(latest, offset);
        if (!trap_GetUserCmd(number, &cmd)) continue;
        cmd.buttons &= (uint8_t)~cgame_syscall(CG_CODUOMP_SPECTATOR_INPUT, CODUOMP_SPEC_INPUT_BUTTONS, number, 0, 0);
        uint8_t pressed = cmd.buttons & (uint8_t)~coduomp_lock_previous_input.buttons;
        if (!(cmd.buttons & PM_BUTTON_UI_CAPTURE) && (pressed & (PM_BUTTON_FIRE | PM_BUTTON_MELEE))) {
            coduomp_clear_spectator_lock();
        } else if ((canCycle || coduomp_has_spectator_lock()) && !(cmd.buttons & PM_BUTTON_UI_CAPTURE) &&
                   cmd.upmove > 0 && coduomp_lock_previous_input.upmove <= 0) {
            if (coduomp_has_spectator_lock()) {
                coduomp_clear_spectator_lock();
            } else if ((cg.snap->ps.playerStateFlags & PSF_FOLLOWING) &&
                       (uint32_t)cg.snap->ps.psClientNum < MAX_CLIENTS) {
                coduomp_spectator_lock_target = cg.snap->ps.psClientNum;
            }
        }
        coduomp_lock_previous_input = cmd;
    }
    coduomp_lock_last_command = latest;
}

/* NOT_FROM_ORIGINAL_SOURCE: estimate the shortest cycle from the current
 * roster. Dead players and server spectating restrictions are not fully known
 * to the client, so this is only a batch estimate, never a predicted result. */
static int coduomp_spectator_cycle_distance(int start, int target, int direction)
{
    qboolean candidates[MAX_CLIENTS] = {qfalse};
    for (int index = 0; index < cg.snap->numClients; ++index) {
        const clientState_t *client = &cg.snap->clients[index];
        if ((uint32_t)client->clientNum < MAX_CLIENTS && client->clientNum != cg.clientNum &&
            client->team != TEAM_SPECTATOR) candidates[client->clientNum] = qtrue;
    }
    candidates[target] = qtrue;
    int count = 0;
    int slot = start;
    do {
        slot = (slot + direction + MAX_CLIENTS) % MAX_CLIENTS;
        if (candidates[slot]) ++count;
    } while (slot != target);
    return count;
}

/* NOT_FROM_ORIGINAL_SOURCE: batch ordinary cycle requests, then poll the
 * received view. Misses shrink the next batch limit down to one, preventing
 * a stale roster from causing repeated overshoot. Poll every 300 ms while
 * reacquiring, allowing each button batch to drain and its snapshots to arrive
 * before retrying. Stale snapshots never cause more requests. No server
 * extension or new network command is required. */
void coduomp_update_spectator_lock(void)
{
    if (!cg.snap || cg.demoPlayback || (cg.snap->snapFlags & SNAPFLAG_NOT_ACTIVE)) {
        coduomp_suspend_spectator_lock();
        coduomp_lock_input_initialized = qfalse;
        return;
    }
    qboolean canCycle = !(cg.snap->ps.playerStateFlags & PSF_ACTIVE_PLAYER) &&
        (cg.snap->ps.playerStateFlags & CODUOMP_SPEC_CAN_CYCLE) &&
        cg.snap->ps.pmType != PM_TYPE_INTERMISSION;
    coduomp_spectator_lock_input(canCycle);
    int target = coduomp_spectator_lock_target;
    if (target < 0) return;
    if (bgs.clientinfo[target].infoValid && bgs.clientinfo[target].team == TEAM_SPECTATOR) {
        coduomp_clear_spectator_lock();
        CG_GameMessage("Spectator lock cleared: player switched to spectator.");
        return;
    }
    if (!canCycle || !bgs.clientinfo[target].infoValid) {
        /* NOT_FROM_ORIGINAL_SOURCE: scripted following clears cycle permission
         * (original Windows game RVA 0x1c065..0x1c077). View flags, missing
         * presentation data and intermissions suspend input, not selection. */
        coduomp_suspend_spectator_lock();
        return;
    }
    int now = (int)cgame_syscall(CG_MILLISECONDS);
    int view = (cg.snap->ps.playerStateFlags & PSF_FOLLOWING)
        ? cg.snap->ps.psClientNum : CODUOMP_SPEC_LOCK_NONE;
    if (view == target) {
        cgame_syscall(CG_CODUOMP_SPECTATOR_INPUT, CODUOMP_SPEC_INPUT_CANCEL, 0, 0, 0);
        coduomp_lock_request_pending = qfalse;
        coduomp_lock_batch_draining = qfalse;
        coduomp_lock_batch_limit = CODUOMP_SPEC_BATCH_LIMIT;
        return;
    }
    if (coduomp_lock_request_pending) {
        if (cgame_syscall(CG_CODUOMP_SPECTATOR_INPUT, CODUOMP_SPEC_INPUT_PENDING, 0, 0, 0)) return;
        if (coduomp_lock_batch_draining) {
            coduomp_lock_batch_draining = qfalse;
            coduomp_lock_request_time = now;
            coduomp_lock_last_poll = now;
            coduomp_lock_request_snapshot = cg.snap->serverTime;
        }
        if (coduo_wrap_sub_i32(now, coduomp_lock_last_poll) < CODUOMP_SPEC_POLL_MS) return;
        coduomp_lock_last_poll = now;
        if (cg.snap->serverTime == coduomp_lock_request_snapshot) return;
    }

    if (coduomp_lock_request_pending && view == coduomp_lock_request_view &&
        coduo_wrap_sub_i32(now, coduomp_lock_request_time) < coduomp_lock_request_timeout) return;
    if (coduomp_lock_request_pending && coduomp_lock_last_batch > 1) {
        coduomp_lock_batch_limit = coduomp_lock_last_batch / 2;
    }
    /* Stop-follow resets the archive slot; the existing cycle command starts
     * its scan at zero when there is no followed player. */
    int start = (uint32_t)view < MAX_CLIENTS ? view : 0;
    int next = coduomp_spectator_cycle_distance(start, target, CODUOMP_SPEC_CYCLE_NEXT);
    int previous = coduomp_spectator_cycle_distance(start, target, CODUOMP_SPEC_CYCLE_PREVIOUS);
    qboolean forward = next <= previous;
    int count = next <= previous ? next : previous;
    if (count > coduomp_lock_batch_limit) count = coduomp_lock_batch_limit;

    int ping = cg.snap->ping;
    if (ping < 0) ping = 0;
    if (ping > CODUOMP_SPEC_RETRY_MAX_MS) ping = CODUOMP_SPEC_RETRY_MAX_MS;
    int timeout = ping * 2 + CODUOMP_SPEC_REPLY_MARGIN_MS;
    if (timeout < CODUOMP_SPEC_RETRY_MIN_MS) timeout = CODUOMP_SPEC_RETRY_MIN_MS;
    if (timeout > CODUOMP_SPEC_RETRY_MAX_MS) timeout = CODUOMP_SPEC_RETRY_MAX_MS;
    /* Keep batches in the local button queue, outside reliable text commands. */
    if (!cgame_syscall(CG_CODUOMP_SPECTATOR_INPUT, CODUOMP_SPEC_INPUT_QUEUE, forward, count, target)) return;
    coduomp_lock_batch_draining = qtrue;
    coduomp_lock_request_pending = qtrue;
    coduomp_lock_last_batch = count;
    coduomp_lock_request_snapshot = cg.snap->serverTime;
    coduomp_lock_request_view = view;
    coduomp_lock_last_poll = now;
    coduomp_lock_request_time = now;
    coduomp_lock_request_timeout = timeout;
}

/* NOT_FROM_ORIGINAL_SOURCE: persistent lock status and the current jump binding. */
void coduomp_draw_spectator_lock(void)
{
    const int target = coduomp_spectator_lock_target;
    if (!cg.snap || cg.demoPlayback) return;
    /* NOT_FROM_ORIGINAL_SOURCE: a retained lock is not a spectator HUD while
     * the local player is actively playing again after respawn. */
    if (cg.snap->ps.playerStateFlags & PSF_ACTIVE_PLAYER) return;
    if (target == CODUOMP_SPEC_LOCK_NONE &&
        (cg.snap->ps.pmType == PM_TYPE_INTERMISSION || !(cg.snap->ps.playerStateFlags & CODUOMP_SPEC_CAN_CYCLE))) return;
    if (target == CODUOMP_SPEC_LOCK_NONE && !(cg.snap->ps.playerStateFlags & PSF_FOLLOWING)) return;

    const float color[4] = {1.0f, 0.85f, 0.35f, 1.0f};
    const float scale = CODUOMP_SPEC_LOCK_SCALE;
    char *key;
    Controls_GetConfig();
    if (!GetKeyBindingLocalizedString("+gostand", &key) &&
        !GetKeyBindingLocalizedString("+moveup", &key)) key = "Jump";
    const char *hint = va("%s: %s player", key, target >= 0 ? "Unlock" : "Lock");
    trap_R_Text_Paint(CG_FloatBits(CODUOMP_SPEC_LOCK_HINT_X), CG_FloatBits(CODUOMP_SPEC_LOCK_HINT_Y), 0, CG_FloatBits(scale),
                      (intptr_t)color, (intptr_t)hint, 0, 0, FOLLOW_HINT_TEXT_STYLE);
    if (target >= 0) {
        const char *name = bgs.clientinfo[target].infoValid ? bgs.clientinfo[target].name : "player";
        qboolean following = (cg.snap->ps.playerStateFlags & PSF_FOLLOWING) && cg.snap->ps.psClientNum == target;
        const char *status;
        if (following && cg.snap->ps.pmType < PM_TYPE_DEAD) {
            status = va("Locked to %s", name);
        } else if ((cg.snap->ps.playerStateFlags & PSF_FOLLOWING) && !following) {
            status = va("Reacquiring %s...", name);
        } else {
            status = va("Waiting for %s^7 to respawn...", name);
        }
        int width = (int)cgame_syscall(CG_R_TEXT_WIDTH, (intptr_t)status, 0, CG_FloatBits(scale), 0);
        trap_R_Text_Paint(CG_FloatBits((CODUOMP_SPEC_LOCK_SCREEN_WIDTH - width) * 0.5f), CG_FloatBits(CODUOMP_SPEC_LOCK_STATUS_Y), 0, CG_FloatBits(scale),
                          (intptr_t)color, (intptr_t)status, 0, 0, FOLLOW_HINT_TEXT_STYLE);
    }
}
