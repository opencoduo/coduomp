// Source: uo_cgame_mp_x86.dll 0x3001b7d0..0x3001bbb7
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3001b7d0_3001bbb7.mcode
//
// CG_DrawVote -- draw either the active team-kill complaint prompt/status or the
// current server vote. Identity is proven by the cgs voteTime/voteYes/voteNo/
// voteString globals, the "vote yes"/"vote no" key binding queries, the complaint
// localization tokens, and the remaining-seconds calculation. The .mcode header's
// CG_DrawTracer label is rejected as a forbidden size match: no trajectory, tracer,
// scene, or effect operation occurs here.

#include "../client_recovered.h"
#include "client/common/client_format_validation.h"

#include <stdint.h>
#include <string.h>

#define PS_EFLAG_VOTE_KEYS_HIDDEN ((uint32_t)0x10000)

/* COMPATIBILITY_PATCH (NOT_FROM_ORIGINAL_SOURCE): the vote/complaint text
 * block is authored left-flush at x=8 like the notify feed directly above
 * it; give the complete composition the same native left-edge translation
 * so the two columns stay aligned on widescreen. */
#define CG_VOTE_TEXT_X (8.0f + cgame_compat_left_hud_virtual_offset())

enum {
    CG_VOTE_TEXT_STYLE = 3,
    /* Jump table @0x3001bbb8: cgs.complaintClientNum+4 indexes; -1 -> "CGAME_COMPLAINTFILED"
     * (0x3001b8c4), -2 -> DISMISSED, -3 -> SERVERHOST, -4 -> "CGAME_SERVERHOSTTEAMKILLED"
     * (0x3001b8d9). A prior pass had these enum values reversed (FILED=-4..TEAMKILL=-1),
     * so every complaint status string was shown for the wrong code. */
    CG_COMPLAINT_STATUS_FILED = -1,
    CG_COMPLAINT_STATUS_DISMISSED = -2,
    CG_COMPLAINT_STATUS_SERVER_HOST = -3,
    CG_COMPLAINT_STATUS_HOST_TEAMKILL = -CG_COMPLAINT_STATUS_COUNT
};

void CG_DrawVote(void)
{
    const char *s;
    const char *yes;
    const char *no;
    char str1[256];
    char str2[256];
    float color[4] = {1.0f, 1.0f, 0.0f, 1.0f};
    int32_t sec;
    char *binding;
    int32_t voteNo;
    int32_t voteYes;

    /* 0x3001b7f0..0x3001b893 skips only the binding construction when the
     * entry reads say that neither display is active. It does not return:
     * both timing globals are read again at 0x3001b89a. */
    if (cgs.complaintEndTime > cg.time || cgs.voteTime) {
        /* Both complaint and ordinary vote text can show the current yes/no
         * bindings. The DLL uses CRT strncpy(count=255) followed by an explicit
         * byte-255 NUL. */
        if (GetKeyBindingLocalizedString("vote yes", &binding)) {
            strncpy(str1, binding, 255);
        } else {
            strncpy(str1, "vote yes", 255);
        }
        str1[255] = '\0';

        if (GetKeyBindingLocalizedString("vote no", &binding)) {
            strncpy(str2, binding, 255);
        } else {
            strncpy(str2, "vote no", 255);
        }
        str2[255] = '\0';
    }

    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (cgs.complaintEndTime > cg.time) {
        const char *statusToken = NULL;

        switch (cgs.complaintClientNum) {
        case CG_COMPLAINT_STATUS_FILED:
            statusToken = "CGAME_COMPLAINTFILED";
            break;
        case CG_COMPLAINT_STATUS_DISMISSED:
            statusToken = "CGAME_COMPLAINTDISMISSED";
            break;
        case CG_COMPLAINT_STATUS_SERVER_HOST:
            statusToken = "CGAME_COMPLAINTSERVERHOST";
            break;
        case CG_COMPLAINT_STATUS_HOST_TEAMKILL:
            statusToken = "CGAME_SERVERHOSTTEAMKILLED";
            break;
        default:
            break;
        }

        if (statusToken) {
            s = CG_SafeTranslateString(statusToken);
            if (s) {
                /* This one status leg calls the syscall pointer directly at
                 * 0x3001b92c; the other four draw sites call the wrapper at
                 * 0x3003de30. Preserve the distinct call target. */
                cgame_syscall(CG_R_TEXT_PAINT, CG_FloatBits(CG_VOTE_TEXT_X), CG_FloatBits(200.0f), 0, CG_FloatBits(0.20833333f), (intptr_t)color, (intptr_t)s, 0, 0, CG_VOTE_TEXT_STYLE);
            }
            /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
            return;
        }

        int32_t validityClientNum = cgs.complaintClientNum;
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        if ((uint32_t)validityClientNum >= MAX_CLIENTS) {
            Com_Error(ERR_DROP, "\x15" "CG_DrawVote: invalid complaint client number " "%i", validityClientNum);
            return;
        }
        if (!bgs.clientinfo[validityClientNum].infoValid) {
            return;
        }

        /* 0x3001b960 translates first, then 0x3001b96f reloads the possibly
         * callback-mutated client number and repeats the target-width IMUL. */
        const char *teamkillFormat = CG_SafeTranslateString("CGAME_COMPLAINTTEAMKILLFILE");
        int32_t nameClientNum = cgs.complaintClientNum;
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        if ((uint32_t)nameClientNum >= MAX_CLIENTS) {
            Com_Error(ERR_DROP, "\x15" "CG_DrawVote: invalid complaint client number " "%i after localization", nameClientNum);
            return;
        }
        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        if (!client_compat_validate_format_signature(teamkillFormat, "s")) {
            Com_Printf("WARNING: rejected invalid complaint format\n");
            s = teamkillFormat;
        } else {
            s = va(teamkillFormat, bgs.clientinfo[nameClientNum].name);
        }
        trap_R_Text_Paint(CG_FloatBits(CG_VOTE_TEXT_X), CG_FloatBits(200.0f), 0, CG_FloatBits(0.20833333f), (intptr_t)color, (intptr_t)s, 0, 0, CG_VOTE_TEXT_STYLE);

        /* 0x3001b9ae/0x3001b9b6: va() receives BOTH str1 and str2 (PUSH str2 then
         * str1); the format has two %s. A prior pass passed only str1. */
        const char *const pressFormat = CG_SafeTranslateString("CGAME_PRESSYESNO");
        if (!client_compat_validate_format_signature(pressFormat, "ss")) {
            Com_Printf("WARNING: rejected invalid vote-key format\n");
            s = pressFormat;
        } else {
            s = va(pressFormat, str1, str2);
        }
        trap_R_Text_Paint(CG_FloatBits(CG_VOTE_TEXT_X), CG_FloatBits(210.0f), 0, CG_FloatBits(0.20833333f), (intptr_t)color, (intptr_t)s, 0, 0, CG_VOTE_TEXT_STYLE);
        return;
    }

    /* 0x3001ba02..0x3001ba08: without an active vote the target returns before
     * clearing voteModified, playing the alert, or querying milliseconds. */
    if (!cgs.voteTime) {
        return;
    }

    if (cgs.voteModified != qfalse) {
        snapshot_t *soundSnap = cg.snap;
        const void *soundOrigin = &soundSnap->ps.psOrigin;
        cgs.voteModified = qfalse;
        int32_t soundClientNum = soundSnap->ps.psClientNum;
        const char *talkSound = cgs.media.talkSound;
        /* NOT_FROM_ORIGINAL_SOURCE: keep the local notification's nonspatial
         * owner stable without changing its captured spatial source. */
        cgame_compat_play_local_sound_alias(soundClientNum, soundOrigin, talkSound);
    }

    sec = coduo_int32_from_bits((uint32_t)cgs.voteTime - (uint32_t)trap_Milliseconds()) / 1000;
    if (sec < 0) {
        if (sec < -2) {
            return;
        }
        sec = 0;
    }

    /* The entity-state flag is tested at 0x3001ba6f, before either path's
     * translation/format/draw calls. Do not reload cg.snap after them.
     * Both paths read voteNo before voteYes (0x3001badb/0x3001bae1 and
     * 0x3001bb56/0x3001bb5d), after both translation calls. */
    if (cg.snap->ps.entityStateFlags & PS_EFLAG_VOTE_KEYS_HIDDEN) {
        s = va("%s(%i):%s", CG_SafeTranslateString("CGAME_VOTE"), sec, cgs.voteString);
        trap_R_Text_Paint(CG_FloatBits(CG_VOTE_TEXT_X), CG_FloatBits(200.0f), 0, CG_FloatBits(0.20833333f), (intptr_t)color, (intptr_t)s, 0, 0, CG_VOTE_TEXT_STYLE);
        no = CG_SafeTranslateString("CGAME_NO");
        yes = CG_SafeTranslateString("CGAME_YES");
        voteNo = cgs.voteNo;
        voteYes = cgs.voteYes;
        s = va("%s:%i, %s:%i", yes, voteYes, no, voteNo);
        trap_R_Text_Paint(CG_FloatBits(CG_VOTE_TEXT_X), CG_FloatBits(210.0f), 0, CG_FloatBits(0.20833333f), (intptr_t)color, (intptr_t)s, 0, 0, CG_VOTE_TEXT_STYLE);
    } else {
        s = va("%s(%i):%s", CG_SafeTranslateString("CGAME_VOTE"), sec, cgs.voteString);
        trap_R_Text_Paint(CG_FloatBits(CG_VOTE_TEXT_X), CG_FloatBits(200.0f), 0, CG_FloatBits(0.20833333f), (intptr_t)color, (intptr_t)s, 0, 0, CG_VOTE_TEXT_STYLE);
        no = CG_SafeTranslateString("CGAME_NO");
        yes = CG_SafeTranslateString("CGAME_YES");
        voteNo = cgs.voteNo;
        voteYes = cgs.voteYes;
        s = va("%s(%s):%i, %s(%s):%i", yes, str1, voteYes, no, str2, voteNo);
        trap_R_Text_Paint(CG_FloatBits(CG_VOTE_TEXT_X), CG_FloatBits(210.0f), 0, CG_FloatBits(0.20833333f), (intptr_t)color, (intptr_t)s, 0, 0, CG_VOTE_TEXT_STYLE);
    }
}
