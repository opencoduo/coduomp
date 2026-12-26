// Source: uo_cgame_mp_x86.dll 0x30038060..0x3003837a
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30038060_3003837a.mcode
//
// CG_ParseScores — consume the `scores` server-command arguments, rebuild the
// 64-row client scoreboard, and derive per-team row counts/average pings.
//
// The .mcode name `G_TouchTriggers` is rejected: this function reads argv[1..],
// fills the scoreboard globals, registers status icons, and performs no entity
// trigger/contact work.  Behavior plus the same-module PPC name CG_ParseScores
// identifies it directly.

#include "../client_recovered.h"
#include "../globals.h"

#include <string.h>

enum {
    CG_SCORE_MAX_CLIENTS = 64,
    CG_SCORE_FIRST_CLIENT_ARG = 4,
    CG_SCORE_ARGS_PER_CLIENT = 5,
    CG_SCORE_STATUS_FIRST = 1,
    CG_SCORE_STATUS_LAST = 16,
    CG_SCORE_STATUS_CONFIG_BASE = 21
};

void CG_ParseScores(void)
{
    int32_t i;
    int32_t clientArg;

    cg.numScores = coduo_crt_atoi(CG_Argv(1));
    if (cg.numScores > CG_SCORE_MAX_CLIENTS) {
        cg.numScores = CG_SCORE_MAX_CLIENTS;
    }

    memset(cg.teamScores, 0, sizeof(cg.teamScores));
    cg.teamScores[TEAM_AXIS] = coduo_crt_atoi(CG_Argv(2));
    cg.teamScores[TEAM_ALLIES] = coduo_crt_atoi(CG_Argv(3));

    memset(cg.scores, 0, sizeof(cg.scores));
    memset(cg.scoreboardTeamPings, 0, sizeof(cg.scoreboardTeamPings));
    memset(cg.scoreboardTeamCount, 0, sizeof(cg.scoreboardTeamCount));

    for (i = 0, clientArg = CG_SCORE_FIRST_CLIENT_ARG; i < cg.numScores; i = coduo_int32_from_bits((uint32_t)i + 1u), clientArg = coduo_int32_from_bits((uint32_t)clientArg + CG_SCORE_ARGS_PER_CLIENT)) {
        cg.scores[i].client = coduo_crt_atoi(CG_Argv(clientArg));
        cg.scores[i].score = coduo_crt_atoi(CG_Argv(coduo_int32_from_bits((uint32_t)clientArg + 1u)));
        cg.scores[i].ping = coduo_crt_atoi(CG_Argv(coduo_int32_from_bits((uint32_t)clientArg + 2u)));
        cg.scores[i].deaths = coduo_crt_atoi(CG_Argv(coduo_int32_from_bits((uint32_t)clientArg + 3u)));
        cg.scores[i].statusIcon = coduo_crt_atoi(CG_Argv(coduo_int32_from_bits((uint32_t)clientArg + 4u)));
        if (cg.scores[i].statusIcon >= CG_SCORE_STATUS_FIRST && cg.scores[i].statusIcon <= CG_SCORE_STATUS_LAST) {
            cg.scores[i].statusIcon = trap_R_RegisterShaderNoMip(CG_ConfigString(cg.scores[i].statusIcon + CG_SCORE_STATUS_CONFIG_BASE), 5);
        }

        if (cg.scores[i].client < 0 || cg.scores[i].client >= CG_SCORE_MAX_CLIENTS) {
            cg.scores[i].client = 0;
        }

        /* 0x30038278 MOV [eax+0x305e1f68],edx: store this row's score
         * ([esi+0x4]) in clientInfo_t.score (+0x34), read by retail owner-draw
         * CG_PLAYER_SCORE (21). The server command producer at 0x20021864..82
         * supplies each row as clientNum, score, ping, deaths, statusIcon. */
        bgs.clientinfo[cg.scores[i].client].score = cg.scores[i].score;
        cg.scores[i].team = bgs.clientinfo[cg.scores[i].client].infoValid ? bgs.clientinfo[cg.scores[i].client].team : TEAM_FREE;

        /* clientState_t.team is a two-bit snapshot netfield, so the direct
         * four-row aggregate lookup at 0x30038295/0x300382a2 has domain 0..3. */
        cg.scoreboardTeamCount[cg.scores[i].team] = coduo_int32_from_bits((uint32_t)cg.scoreboardTeamCount[cg.scores[i].team] + 1u);
        cg.scoreboardTeamPings[cg.scores[i].team] = coduo_int32_from_bits((uint32_t)cg.scoreboardTeamPings[cg.scores[i].team] + (uint32_t)cg.scores[i].ping);
    }

    for (i = 0; i < 4; i = coduo_int32_from_bits((uint32_t)i + 1u)) {
        if (cg.scoreboardTeamCount[i] >= 1 && cg.scoreboardTeamPings[i] >= 1) {
            cg.scoreboardTeamPings[i] /= cg.scoreboardTeamCount[i];
        } else {
            cg.scoreboardTeamPings[i] = 0;
        }
    }
}
