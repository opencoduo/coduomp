// Source: uo_cgame_mp_x86.dll 0x3002df30..0x3002e385
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3002df30_3002e385.mcode

#include "../client_recovered.h"
#include "compat/crt/atof_compat.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/*
 * CG_Init is the cgame connection/map-load initializer. The assigned G_RunFrame
 * label is rejected: this body consumes the three CGVM_INIT values, clears the
 * cgs/cg/entity/weapon/item/animation state, obtains glconfig and gameState,
 * precaches map media, then builds the initial vote/timeout HUD strings. The
 * same-module PPC bank names this initialization entry CG_Init, and vmMain's
 * command-1 dispatch proves the call role independently of size.
 *
 * The original i386 ABI carries serverMessageNum in EDX and the remaining two
 * values on the stack. The portable recovered signature keeps their semantic
 * source order.
 */

enum {
    CG_INIT_GAME_VERSION_BYTES = 4,
    CG_INIT_HUD_STAT_CONFIGSTRING = 14
};

void CG_Init(int32_t serverMessageNum, int32_t serverCommandSequence,
             int32_t clientNum)
{
    /* NOT_FROM_ORIGINAL_SOURCE: do not retain a lock from a previous connection. */
    coduomp_reset_spectator_lock();
    memset(&cgs, 0, sizeof(cgs));
    memset(&cg, 0, sizeof(cg));
    memset(cg_entities, 0, sizeof(cg_entities));
    memset(cg_weapons, 0, sizeof(cg_weapons));
    memset(cg_items, 0, sizeof(cg_items));
    memset(&bgs, 0, sizeof(bgs));

    cg_effectTime = 0;
    cg_effectAnimTime = 0;
    cg_effectFrameTime = 0;

    bgs.soundAliasCallback = trap_Com_SoundAliasString;
    bgs.soundEventCallback = CG_PlayEntitySoundAliasByName;

    cg.clientNum = clientNum;
    cgs.processedSnapshotNum = serverMessageNum;
    cgs.serverCommandSequence = serverCommandSequence;

    cgs.media.whiteShader =
        trap_R_RegisterShader(cg_whiteMaterialName, R_IMAGE_TRACK_HUD);
    cgs.media.hudSoftLineShader =
        trap_R_RegisterShader("hudSoftLine", R_IMAGE_TRACK_HUD);
    cgs.media.hudSoftLineHShader =
        trap_R_RegisterShader("hudSoftLineH", R_IMAGE_TRACK_HUD);

    CG_RegisterCvars();
    CG_InitConsoleCommands();

    trap_GetGlconfig(&cgs.glconfig);
    cgs.screenXScale = (float)(
        (WIDE_FLOAT)cgs.glconfig.vidWidth * (WIDE_FLOAT)(1.0f / 640.0f));
    cgs.screenYScale = (float)(
        (WIDE_FLOAT)cgs.glconfig.vidHeight * (WIDE_FLOAT)(1.0f / 480.0f));
    /* COMPATIBILITY_PATCH (NOT_FROM_ORIGINAL_SOURCE): keep the recovered
     * assignments above intact, then let the isolated presentation interface
     * select the proportional centered-canvas scale for native widescreen. */
    cgame_compat_configure_screen_scales();

    trap_GetGameState(&cgs.gameState);

    {
        const char *s;

        s = CG_ConfigString(2);
        if (strcmp(s, "cod")) {
            CG_Error("Client/Server game mismatch: %s/%s", "cod", s);
        }

        s = CG_ConfigString(CG_INIT_HUD_STAT_CONFIGSTRING);
        cgs.levelStartTime = coduo_crt_atoi(s);
    }

    /* 0x3002e080..0x3002e09b: MSVC rand returns 0..32767. The x87 code
     * multiplies by 1/32768, doubles, then subtracts 1. */
    cgs.initialRandomValue = (float)(
        (WIDE_FLOAT)coduo_crt_rand() *
        (WIDE_FLOAT)(1.0f / 32768.0f) * 2.0L - 1.0L);

    CG_ParseServerinfo();
    CG_ParseWolfinfo();
    BG_SetupWeaponInfo();
    CGScr_LoadAnimTrees();

    CG_LoadingString("collision map");
    trap_CM_LoadMap(cgs.mapname);

    String_Init();

    CG_LoadingString("graphics");
    memset(&cg.refdef, 0, sizeof(cg.refdef));
    trap_R_ClearScene();

    CG_LoadingString(cgs.mapname);
    trap_R_LoadWorldMap(cgs.mapname);

    CG_LoadingString("sound aliases");
    trap_Com_LoadSoundAliases(cgs.mapname);

    CG_LoadingString("sounds");
    CG_RegisterSounds();

    CG_LoadingString("game media");
    CG_RegisterGraphics();

    CG_LoadingString("clients");
    CG_AssetCache();
    CG_LoadHudMenu();
    CG_InitFlameChunks();
    CG_InitLocalEntities();
    CG_InitMarkPolys();
    /* 0x3002e2eb clears the visible loading label before config-string assets
     * begin registering and pumping the screen. This is distinct from the full
     * empty-label CG_LoadingString operation that follows. */
    cg.infoScreenText[0] = '\0';
    CG_SetConfigValues();

    CG_LoadingString("");

    CG_NorthDirectionChanged();

    trap_R_FinishLoadingModels();
    trap_MSS_StopSounds(0);
    CG_StartAmbient();
    CG_InitVote();
    CG_InitMatchTimeout();
}
