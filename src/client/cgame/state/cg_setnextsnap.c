// Source: uo_cgame_mp_x86.dll 0x3003cc10..0x3003d21c
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3003cc10_3003d21c.mcode
//
// CG_SetNextSnap - install and transition the incoming snapshot. The former
// CG_FakeTrajectoryEffects label was a size-only match; the cg.nextSnap store,
// interpolation math, client-state refresh, and entity transition graph prove
// the same-module CG_SetNextSnap identity.

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

#include <stdint.h>
#include <string.h>

void CG_SetNextSnap(snapshot_t *snap)
{
    int32_t num;
    int32_t j;
    clientState_t *cl;
    clientInfo_t *ci;
    entityState_t *es;
    centity_t *cent;
    const char *str;
    qboolean spawnCountChanged;

    cg.nextSnap = snap;
    trap_DObjInvalidateSkels();

    if (snap->serverTime == cg.snap->serverTime) {
        cg.frameInterpolation = 0.0f;
    } else {
        /* 0x3003cc54 FILD num / 0x3003cc58 FIDIV den: the numerator is loaded as an
         * integer and divided by the integer denominator operand in 80-bit (both
         * exact) -- this is NOT a float/float divide, so keep the operands wide.
         * 0x3003cc5c FST (store-and-keep) rounds the quotient into
         * cg.frameInterpolation while 0x3003cc62 FCOMP tests the UNROUNDED st0
         * against 0.0f -- so the sign test must read the wide quotient, not the
         * float lvalue. */
        int32_t numerator = coduo_wrap_sub_i32(cg.time, cg.snap->serverTime);
        int32_t denominator = coduo_int32_from_bits(
            (uint32_t)snap->serverTime - (uint32_t)cg.snap->serverTime);
        WIDE_FLOAT frac = (WIDE_FLOAT)numerator / (WIDE_FLOAT)denominator;
        cg.frameInterpolation = (float)frac;
        if (frac < 0.0f) {
            cg.frameInterpolation = 0.0f;
        }
    }

    CG_ExecuteNewServerCommands(snap->serverCommandSequence);

    for (num = 0; num < snap->numClients; num++) {
        cl = &snap->clients[num];
        ci = &bgs.clientinfo[cl->clientNum];

        ci->obituaryTeam = ci->infoValid ? ci->team : cl->team;
        ci->infoValid = 1;
        ci->moduleState.active = 1;
        ci->clientNum = cl->clientNum;
        ci->team = cl->team;

        if (strcmp(ci->name, cl->name)) {
            if (ci->name[0]) {
                CG_GameMessage(va("%s^7 %s %s", ci->name, CG_SafeTranslateString_Internal("cgame", "CGAME_PLAYERRENAMES"), cl->name));
            }
            Q_strncpyz(ci->name, cl->name, sizeof(ci->name));
        }

        str = CG_ConfigString(cl->modelindex + CS_MODELS);
        if (strcmp(ci->modelName, str)) {
            Q_strncpyz(ci->modelName, str, sizeof(ci->modelName));
            ci->dobjNeedsUpdate = 1;
        }

        for (j = 0; j < CLIENT_STATE_ATTACHMENT_COUNT; j++) {
            const char *modelName = CG_ConfigString(cl->attachModelIndex[j] + CS_MODELS);
            const char *skinName = CG_ConfigString(cl->attachTagIndex[j] + CS_TAGS);

            if (strcmp(ci->attachModelNames[j], modelName)) {
                Q_strncpyz(ci->attachModelNames[j], modelName, sizeof(ci->attachModelNames[j]));
                ci->dobjNeedsUpdate = 1;
            }
            if (strcmp(ci->attachTagNames[j], skinName)) {
                Q_strncpyz(ci->attachTagNames[j], skinName, sizeof(ci->attachTagNames[j]));
                ci->dobjNeedsUpdate = 1;
            }
        }
    }

    CG_UpdateHandViewmodels(CG_ConfigString(snap->ps.viewModelIndex + CS_MODELS));

    cg.crosshairHealthEntNum = snap->ps.stats[STAT_IDENT_CLIENT_NUM];
    cg.crosshairHealth = snap->ps.stats[STAT_IDENT_CLIENT_HEALTH];

    if (snap->ps.psClientNum != cg.snap->ps.psClientNum) {
        cg_entities[cg.snap->ps.psClientNum].currentValid = 0;
    }

    spawnCountChanged = snap->ps.stats[STAT_SPAWN_COUNT] != cg.snap->ps.stats[STAT_SPAWN_COUNT];

    if (snap->ps.playerStateFlags & PSF_PLAYER_ENTITY_MASK) {
        cent = &cg_entities[snap->ps.psClientNum];
        BG_PlayerStateToEntityState(&snap->ps, &cent->nextState, qfalse);
        /* 0x3003d009..0x3003d031 selects the reset branch from the
         * old cg.snap state before the REP MOVSD at 0x3003d08f. The
         * previous reconstruction repeated these comparisons after the
         * copy, when health and clientNum necessarily matched, and
         * therefore skipped CG_Respawn on a spawn. */
        if (cg.mapRestart || spawnCountChanged || snap->ps.psClientNum != cg.snap->ps.psClientNum) {
            cg.snap->ps = snap->ps;
            CG_ResetEntity(cent);
            CG_Respawn();
        } else if (!cent->currentValid || ((cent->nextState.eFlags ^ cent->currentState.eFlags) & EF_DOBJ_STATE_CHANGED)) {
            cg.snap->ps = snap->ps;
            CG_ResetEntity(cent);
            cg.predictedError[0] = cg.predictedError[1] = cg.predictedError[2] = 0.0f;
        }
    } else if (cg.mapRestart || spawnCountChanged || snap->ps.psClientNum != cg.snap->ps.psClientNum) {
        cg.snap->ps = snap->ps;
        CG_Respawn();
    }

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (spawnCountChanged) {
        int32_t currentWeapon = cg.predictedPlayerState.currentWeapon;

        CG_ResetWeaponAnimTrees(&cg.predictedPlayerState);
        if (currentWeapon > 0 && currentWeapon <= bg_numWeapons) {
            cg_weapons[currentWeapon].lastRunAnim = -1;
        }
    }

    for (num = 0; num < snap->numEntities; num++) {
        es = &snap->entities[num];
        cent = &cg_entities[es->number];
        memcpy(&cent->nextState, es, sizeof(entityState_t));
        if (!cent->currentValid || ((cent->currentState.eFlags ^ es->eFlags) & EF_DOBJ_STATE_CHANGED)) {
            CG_ResetEntity(cent);
        }
    }

    for (num = 0; num < snap->numClients; num++) {
        cent = &cg_entities[snap->clients[num].clientNum];
        if (cent->currentValid) {
            const int32_t entityClientNum = cent->nextState.clientNum;
            /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
            if ((uint32_t)entityClientNum >= (uint32_t)MAX_CLIENTS) {
                Com_Error(ERR_DROP, "\x15" "CG_SetNextSnap: " "invalid entity client number %i", entityClientNum);
                return;
            }
            struct DObj_s *handle = trap_GetDObj(entityClientNum);
            clientInfo_t *anim = &bgs.clientinfo[entityClientNum];
            BG_UpdatePlayerDObj(anim, handle, &cent->nextState, cent->corpseTagState);
        }
    }

    CG_BuildSolidList();

    for (num = 0; num < snap->numEntities; num++) {
        CG_CheckPreEvents(&cg_entities[snap->entities[num].number]);
    }
}
