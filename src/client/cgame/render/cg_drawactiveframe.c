// Source: uo_cgame_mp_x86.dll 0x30042160..0x30042a01
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30042160_30042a01.mcode
//
// CG_DrawActiveFrame — command-4 cgame frame driver. It installs the frame clocks
// and render-mode arguments, refreshes every registered cvar, pumps snapshots,
// predicts the local player, builds/submits the scene, and finally draws the active
// stereo view. The mcode header's CG_PredictPlayerState_Internal name is rejected:
// that routine is independently proven at 0x30035800, while this function's sole
// caller is vmMain(CGVM_DRAW_ACTIVE_FRAME) and its behavior is the canonical
// CG_DrawActiveFrame pipeline.

#include "../client_recovered.h"
#include "../globals.h"

#include <stdint.h>

enum {
    STEREO_RIGHT = 2,
    CMD_BACKUP = 128,
    CG_FRAME_VIEW_KICK_FLAG_0x80000 = 0x80000
};

/* NOT_FROM_ORIGINAL_SOURCE: the original frame's out-of-range cg_weaponSelect
 * repair (0x30042650..0x300426b5), factored so it can also run straight after
 * the per-frame cvar refresh. */
static void cgame_compat_repair_weapon_select(void)
{
    int32_t slot;

    CG_Printf(cg_invalidWeaponSelectWarning,
                     cg_weaponSelect.integer, bg_numWeapons);

    /* 0x3004266f..0x300426b5: replay every nonzero inventory-slot byte
     * through cg_weaponSelect, then leave the cvar at the literal "0". */
    for (slot = 1; slot < WEAPSLOT_COUNT; ++slot) {
        if (cg.predictedPlayerState.weaponSlots[slot] != 0) {
            /* 0x3004267e: MOVSX EDX,AL — the slot byte is SIGN-extended
             * into va("%i", ...), despite the unsigned storage. */
            trap_Cvar_Set(
                cg_weaponSelectCvarName,
                va("%i",
                   (int32_t)(int8_t)cg.predictedPlayerState.weaponSlots[slot]));
        }
    }
    trap_Cvar_Set(cg_weaponSelectCvarName, "0");
}

void CG_DrawActiveFrame(int32_t serverTime, int32_t stereoView, qboolean demoPlayback, int32_t lockedViewFace, int32_t lockedViewSize, qboolean drawFrame)
{
    int32_t i;
    qboolean renderClientViewport;
    float zoomSensitivity;
    vec3_t viewAngleOffset;

    /* A stereo-right render reuses the prediction/physics delta established by
     * the first eye. Every other frame advances the physics clock and lag ring. */
    if (stereoView != STEREO_RIGHT) {
        cg.oldTime = cg.time;
    }

    cg.demoPlayback = demoPlayback;
    cg.time = serverTime;
    cg_effectTime = serverTime;
    cg.lockedViewFace = lockedViewFace;
    cg.lockedViewSize = lockedViewSize;

    if (stereoView != STEREO_RIGHT) {
        cg.frametime = coduo_int32_from_bits((uint32_t)cg.time - (uint32_t)cg.oldTime);
        if (cg.frametime < 0) {
            cg.frametime = 0;
            cg.oldTime = cg.time;
        }

        CG_AddLagometerFrameInfo();
    }
    cg_effectFrameTime = cg.frametime;

    /* 0x30042209..0x30042225: all 184 table entries, handle field only. */
    for (i = 0; i < CG_CVAR_TABLE_COUNT; ++i) {
        cgame_syscall(CG_CVAR_UPDATE,
                      (intptr_t)cg_cvarTable[i].vmCvar);
    }
    /* NOT_FROM_ORIGINAL_SOURCE: refresh the compatibility cvars beside the
     * recovered table so live presentation-mode changes take effect. */
    cgame_compat_update_presentation_cvars();
    /* NOT_FROM_ORIGINAL_SOURCE: the selected weapon indexes the weapon table
     * during snapshot processing and in weapon commands run between frames,
     * so an out-of-range value is repaired as soon as it is refreshed. */
    if (cg_weaponSelect.integer < 0 || cg_weaponSelect.integer > bg_numWeapons) {
        cgame_compat_repair_weapon_select();
        cgame_syscall(CG_CVAR_UPDATE, (intptr_t)&cg_weaponSelect);
    }

    /* Asset-registration status text owns the frame until it is cleared. */
    if (cg.infoScreenText[0]) {
        if (drawFrame && !cg.snap) {
            /* 0x30042256..0x3004241f is the same guarded levelshot,
             * hunk-progress, UpdateScreen sequence implemented by the
             * no-snapshot half of CG_DrawActive. Reuse that recovered body. */
            CG_DrawActive(stereoView);
        }
        return;
    }

    trap_R_ClearScene();
    CG_ProcessSnapshots();
    /* NOT_FROM_ORIGINAL_SOURCE: tracking runs independently of HUD visibility. */
    coduomp_update_spectator_lock();

    if (!drawFrame) {
        return;
    }
    if (!cg.snap) {
        /* 0x300427ec..0x300429d7 repeats the same no-snapshot draw body. */
        CG_DrawActive(stereoView);
        return;
    }
    if (cg.snap->snapFlags & SNAPFLAG_NOT_ACTIVE) {
        return;
    }

    /* If live input has run ahead of the installed snapshot but is not in the
     * future relative to cg.time, force the connection-information draw. The
     * upper bound reads cg.time after CG_ProcessSnapshots, which may have
     * clamped it forward to the installed snapshot's serverTime; it is not the
     * serverTime argument (CMP EAX,[cg.time] at 0x30042494). */
    if (cl_serverloadmap.string[0] && cl_serverloadgametype.string[0]) {
        usercmd_t oldestCmd;
        int32_t cmdNum;

        cmdNum = coduo_int32_from_bits((uint32_t)trap_GetCurrentCmdNumber() - (uint32_t)(CMD_BACKUP - 1));
        trap_GetUserCmd(cmdNum, &oldestCmd);
        if (oldestCmd.commandTime > cg.snap->ps.commandTime && oldestCmd.commandTime <= cg.time) {
            CG_DrawInformation(qtrue);
            return;
        }
    }

    if (cl_serverloadwaiting.integer) {
        trap_Cvar_Set(cl_serverLoadWaitingCvarName, g_str_zero);
    }
    if (cg_norender.integer) {
        return;
    }

    cg.clientFrame = coduo_int32_from_bits((uint32_t)cg.clientFrame + 1u);
    CG_PredictPlayerState();

    /* motionState is a union at embedded ps+0x62c. Zero selects the manual
     * console shellshock; positive indices select the registered array with the
     * console block occupying conceptual slot zero. */
    if (!cg.snap->ps.motionState.shellshock.index) {
        cg.shellShockSwayParams = &cgs.shellshocks[0];
        cg.shellShockSwayStartTime = cg.shellShockStartTime;
        cg.shellShockSwayDuration = cg.shellShockDuration;
    } else {
        cg.shellShockSwayParams = &cgs.shellshocks[cg.snap->ps.motionState.shellshock.index];
        cg.shellShockSwayStartTime = cg.snap->ps.motionState.shellshock.time;
        cg.shellShockSwayDuration = cg.snap->ps.motionState.shellshock.duration;
    }
    CG_UpdateShellShock(cg.shellShockSwayStartTime, cg.shellShockSwayParams, cg.shellShockSwayDuration);

    cg.renderingThirdPerson = cg_thirdPerson_vmCvar.integer || cg.nextSnap->ps.pmType >= PM_TYPE_DEAD;

    if (cg.nextSnap->ps.playerStateFlags & CG_FRAME_VIEW_KICK_FLAG_0x80000) {
        CG_KickAngles();
    } else {
        cg.viewKickVel[0] = 0.0f;
        cg.viewKickVel[1] = 0.0f;
        cg.viewKickVel[2] = 0.0f;
        cg.viewKickAngles[0] = 0.0f;
        cg.viewKickAngles[1] = 0.0f;
        cg.viewKickAngles[2] = 0.0f;
    }

    renderClientViewport = CG_CalcViewValues();

    if (!cg.lockedViewFace) {
        CG_ShakeCamera();
        AnglesToAxisNegRight(cg.refdef.viewaxis, cg.refdefViewAngles);
        CG_PerturbCamera();
    }

    CG_DrawSkyBoxPortal();
    trap_FX_AdjustTime(cg.time);
    trap_FX_AdjustCamera(&cg.refdef);

    updateTestFX();
    CG_AddPacketEntities();
    CG_AddMarks();
    CG_AddLocalEntities();
    if (!renderClientViewport) {
        CG_AddViewWeapon();
    }
    CG_AddFlameChunks();

    trap_FX_AddScheduledEffects();
    cg.refdef.time = cg.time;

    if (cg_weaponSelect.integer < 0 || cg_weaponSelect.integer > bg_numWeapons) {
        cgame_compat_repair_weapon_select();
    }

    zoomSensitivity = cg.zoomSensitivity;
    /* FUCOMPP/TEST AH,0x44/JNP skips only ordered equality with zero;
     * unordered values fall through and are multiplied just like C !=. */
    if (cg.shellshockMouseSensitivityScale != 0.0f) {
        zoomSensitivity = (float)((WIDE_FLOAT)zoomSensitivity * (WIDE_FLOAT)cg.shellshockMouseSensitivityScale);
    }

    viewAngleOffset[0] = (float)((WIDE_FLOAT)cg.adsViewErrorAngles[0] +
                                 (WIDE_FLOAT)cg.viewKickAngles[0]);
    viewAngleOffset[1] = (float)((WIDE_FLOAT)cg.adsViewErrorAngles[1] +
                                 (WIDE_FLOAT)cg.viewKickAngles[1]);
    viewAngleOffset[2] = (float)((WIDE_FLOAT)cg.adsViewErrorAngles[2] +
                                 (WIDE_FLOAT)cg.viewKickAngles[2]);

    trap_SetUserCmdAimValues(viewAngleOffset);
    trap_SetUserCmdValue(cg_weaponSelect.integer, zoomSensitivity);
    trap_SetClientLerpOrigin(cg.refdef.vieworg[0], cg.refdef.vieworg[1], cg.refdef.vieworg[2]);

    CG_DrawActive(stereoView);

    trap_MSS_SetListener(cg.snap->ps.psClientNum, cg.refdef.vieworg, cg.refdef.viewaxis);
    trap_MSS_UpdateLoopingSounds();

    if (cg_stats.integer) {
        CG_Printf(cg_clientFrameDiagnostic, cg.clientFrame);
    }
}
