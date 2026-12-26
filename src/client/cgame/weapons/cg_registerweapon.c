// Source: uo_cgame_mp_x86.dll 0x300435d0..0x3004488d
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_300435d0_3004488d.mcode
//
// CG_RegisterWeapon -- lazily register every client-side model, animation,
// material, effect, sound, icon, and localized string used by one weapon.

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

#include <stdint.h>
#include <string.h>

enum {
    CG_WEAPON_DOBJ_MODEL_COUNT = 2,
    CG_REGISTER_WEAPON_SHADER_SORT = 5,
    CG_REGISTER_WEAPON_MODEL_CATEGORY = 7,
    CG_REGISTER_VIEW_MODEL_CATEGORY = 6,
    CG_LOADING_CVAR_BUFFER_SIZE = 64,
};

void CG_RegisterWeapon(int weaponIndex)
{
    weaponInfo_t *weapon;
    cgWeaponInfo_t *weaponInfo;
    const gitem_t *item;
    itemInfo_t *itemInfo;
    XAnim *anims;
    XAnimTree *tree;
    /* The PE32 producer writes every consumed lane below but leaves each
     * abiGap_00a word untouched; CoDUOMP.exe skips that word. */
    DObjModel models[CG_WEAPON_DOBJ_MODEL_COUNT];
    char handModelPath[MAX_QPATH];
    char gunModelPath[MAX_QPATH];
    int32_t i;

    if (!weaponIndex) {
        return;
    }

    weapon = bg_weaponInfos[weaponIndex];
    weaponInfo = &cg_weapons[weaponIndex];
    if (weaponInfo->registered) {
        return;
    }

    memset(weaponInfo, 0, sizeof(*weaponInfo));
    weaponInfo->registered = qtrue;
    weaponInfo->item = &bg_itemlist[weaponIndex];
    item = weaponInfo->item;
    itemInfo = &cg_items[weaponIndex];
    CG_RegisterItemVisuals(weaponIndex);
    weaponInfo->lastRunAnim = -1;

    if (weapon->gunModel[0]) {
        const char *animNames[WEAPON_XANIM_COUNT - 1] = {
            weapon->idleAnim, weapon->emptyIdleAnim, weapon->fireAnim,
            weapon->holdFireAnim, weapon->lastShotAnim, weapon->rechamberAnim,
            weapon->meleeAnim, weapon->reloadAnim, weapon->reloadEmptyAnim,
            weapon->reloadStartAnim, weapon->reloadEndAnim, weapon->raiseAnim,
            weapon->dropAnim, weapon->altRaiseAnim, weapon->altDropAnim,
            weapon->adsFireAnim, weapon->adsLastShotAnim, weapon->adsRechamberAnim,
            weapon->lmgDeployedAnim, weapon->lmgDeployAnim,
            weapon->lmgBreakdownAnim, weapon->adsUpAnim, weapon->adsDownAnim
        };

        if (!weapon->handModel || !weapon->handModel[0]) {
            Com_Error(ERR_DROP, cg_registerWeaponMissingHandError, weapon->displayName);
        }
        if (!weapon->idleAnim || !weapon->idleAnim[0]) {
            Com_Error(ERR_DROP, cg_registerWeaponMissingIdleError, weapon->displayName);
        }

        anims = trap_XAnimCreateAnims("VIEWMODEL", WEAPON_XANIM_COUNT);
        trap_XAnimBlend(anims, WEAPON_XANIM_ROOT, "root", 1, WEAPON_XANIM_COUNT - 1, 0);

        for (i = WEAPON_XANIM_IDLE; i < WEAPON_XANIM_COUNT; i++) {
            const char *animName = animNames[i - 1];
            if (!animName[0]) {
                animName = weapon->idleAnim;
            }
            trap_XAnimPrecache(animName);
            trap_XAnimCreate(anims, i, animName);
        }

        tree = trap_XAnimCreateTree(anims);
        for (i = 0; i < WEAPON_XANIM_COUNT; i++) {
            weaponInfo->animRates[i] = 1.0f;
        }

        /* mcode (e.g. 0x30043832-0x30043843): the length is loaded via a bare
         * FILD (exact) and divided by the duration via FIDIV (integer divisor,
         * exact), with the ONLY float round at the trailing FSTP DWORD store.
         * Both operands must therefore enter exact: long double preserves the
         * x87-register evaluation convention, where a (float) cast would round
         * each operand first (Class 4). */
#define SET_ANIM_RATE(animNumber, durationMsec)                                      \
        do {                                                                         \
            int32_t duration_ = (durationMsec);                                      \
            weaponInfo->animRates[(animNumber)] =                                   \
                duration_ <= 0                                                       \
                    ? 0.0f                                                           \
                    : (WIDE_FLOAT)coduo_int32_from_bits((uint32_t)cgame_syscall(         \
                          CG_XANIM_GET_LENGTH, anims, (animNumber))) /                \
                          (WIDE_FLOAT)duration_;                                     \
        } while (0)

        SET_ANIM_RATE(WEAPON_XANIM_HOLD_FIRE, weapon->specialFireDelay);
        SET_ANIM_RATE(WEAPON_XANIM_MELEE, weapon->meleeTime);
        SET_ANIM_RATE(WEAPON_XANIM_RELOAD, weapon->reloadTime);
        SET_ANIM_RATE(WEAPON_XANIM_RELOAD_EMPTY, weapon->reloadEmptyTime);
        SET_ANIM_RATE(WEAPON_XANIM_RELOAD_START, weapon->reloadStartTime);
        /* Reload-end animation uses the full reload duration; the gameplay
         * reload-end timer is a separate field. */
        SET_ANIM_RATE(WEAPON_XANIM_RELOAD_END, weapon->reloadTime);
        SET_ANIM_RATE(WEAPON_XANIM_RAISE, weapon->switchRaiseTime);
        SET_ANIM_RATE(WEAPON_XANIM_DROP, weapon->lowerTime);
        SET_ANIM_RATE(WEAPON_XANIM_ALT_RAISE, weapon->altSwitchRaiseTime);
        SET_ANIM_RATE(WEAPON_XANIM_ALT_DROP, weapon->altSwitchLowerTime);
        SET_ANIM_RATE(WEAPON_XANIM_LMG_DEPLOY, weapon->adsInTime);
        SET_ANIM_RATE(WEAPON_XANIM_LMG_BREAKDOWN, weapon->adsOutTime);
#undef SET_ANIM_RATE

        cgame_syscall(CG_XANIM_CLEAR_TREE_GOAL_WEIGHTS, tree, 0, 0);
        cgame_syscall(CG_XANIM_SET_GOAL_WEIGHT, tree, 0, CG_FloatBits(1.0f), CG_FloatBits(0.0f), CG_FloatBits(weaponInfo->animRates[0]), 1, 0);

        if (weapon->adsUpAnim[0] && trap_XAnimIsLooping(anims, WEAPON_XANIM_ADS_UP)) {
            Com_Error(ERR_DROP, cg_registerWeaponLoopingAdsError, weapon->adsUpAnim);
        }
        if (weapon->adsDownAnim[0] && trap_XAnimIsLooping(anims, WEAPON_XANIM_ADS_DOWN)) {
            Com_Error(ERR_DROP, cg_registerWeaponLoopingAdsError, weapon->adsDownAnim);
        }

        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        if (strlen(weapon->handModel) > sizeof(handModelPath) - sizeof("xmodel/") || strlen(weapon->gunModel) > sizeof(gunModelPath) - sizeof("xmodel/")) {
            Com_Error(ERR_DROP, "\x15" "CG_RegisterWeapon: model path is too long");
            return;
        }
        Com_sprintf(handModelPath, sizeof(handModelPath), "xmodel/%s", weapon->handModel);
        models[0].modelIndex = (int16_t)trap_R_RegisterModel(handModelPath, CG_REGISTER_VIEW_MODEL_CATEGORY);
        models[0].model = (XModel *)(intptr_t)cgame_syscall(CG_DOBJ_WRAP_MODEL, models[0].modelIndex);
        models[0].tagName = NULL;
        models[0].ignoreCollision = 0;

        Com_sprintf(gunModelPath, sizeof(gunModelPath), "xmodel/%s", weapon->gunModel);
        models[1].modelIndex = (int16_t)trap_R_RegisterModel(gunModelPath, CG_REGISTER_VIEW_MODEL_CATEGORY);
        models[1].model = (XModel *)(intptr_t)cgame_syscall(CG_DOBJ_WRAP_MODEL, models[1].modelIndex);
        models[1].tagName = "tag_weapon";
        models[1].ignoreCollision = 0;

        trap_DObjCreate(models, CG_WEAPON_DOBJ_MODEL_COUNT, tree, weaponIndex + CG_VIEW_WEAPON_DOBJ_HANDLE_BASE);
        weaponInfo->viewDObjSelf = trap_GetDObj(weaponIndex + CG_VIEW_WEAPON_DOBJ_HANDLE_BASE);
        /* 0x30043ba0..0x30043bb6: strncpy of 63 bytes (PUSH 0x3f) into the
         * 64-byte name buffer, then a NUL at name[63]. */
        Q_strncpyz(weaponInfo->name, weapon->handModel, sizeof(weaponInfo->name));
    }

    if (weapon->worldModel[0]) {
        weaponInfo->worldModelHandle = trap_R_RegisterModel(weapon->worldModel, CG_REGISTER_WEAPON_MODEL_CATEGORY);
    }
    if (weapon->worldModel[0] && !weaponInfo->worldModelHandle) {
        Com_Printf(cg_registerWeaponWorldModelWarning, weapon->worldModel);
    }

    if (weapon->viewModel[0]) {
        weaponInfo->viewModelHandle = trap_R_RegisterModel(weapon->viewModel, CG_REGISTER_WEAPON_MODEL_CATEGORY);
    } else {
        weaponInfo->viewModelHandle = 0;
    }
    if (weapon->pickupModel[0]) {
        weaponInfo->pickupModelHandle = trap_R_RegisterModel(weapon->pickupModel, CG_REGISTER_WEAPON_MODEL_CATEGORY);
    } else {
        weaponInfo->pickupModelHandle = 0;
    }

    weaponInfo->itemHudIconShader = trap_R_RegisterShader(item->hudIcon, CG_REGISTER_WEAPON_SHADER_SORT);
    weaponInfo->itemSelectIconShader = trap_R_RegisterShader(va("%s_select", item->hudIcon), CG_REGISTER_WEAPON_SHADER_SORT);
    weaponInfo->itemAmmoIconShader = trap_R_RegisterShader(item->ammoIcon, CG_REGISTER_WEAPON_SHADER_SORT);

    if (weapon->reticleCenter[0]) {
        if (cg.snap == NULL && cg_updateScreenActive == 0) {
            char expectedUsageString[CG_LOADING_CVAR_BUFFER_SIZE];
            int32_t levelShot = 0;
            const char *serverInfo;
            const char *mapName;
            int32_t expectedUsage;

            cg_updateScreenActive = 1;
            if (cl_serverloadmap.string[0] != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadmap",
                              (intptr_t)"");
            }
            if (cl_serverloadgametype.string[0] != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadgametype",
                              (intptr_t)"");
            }
            if (cl_serverloadwaiting.integer != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadwaiting",
                              (intptr_t)"0");
            }

            serverInfo = &cgs.gameState.stringData[cgs.gameState.stringOffsets[0]];
            mapName = Info_ValueForKey(serverInfo, "mapname");
            if (mapName != NULL && mapName[0] != '\0') {
                levelShot = trap_R_RegisterShaderNoMip(
                    va("levelshots/%s.tga", mapName), 2);
            }
            if (levelShot == 0) {
                levelShot = trap_R_RegisterShaderNoMip("menu/art/unknownmap", 2);
            }

            cgame_syscall(CG_R_SETCOLOR, 0);
            trap_R_DrawStretchPic(CG_FloatBits(0.0f * cgs.screenXScale),
                                  CG_FloatBits(0.0f * cgs.screenYScale),
                                  CG_FloatBits(640.0f * cgs.screenXScale),
                                  CG_FloatBits(480.0f * cgs.screenYScale),
                                  CG_FloatBits(0.0f), CG_FloatBits(0.0f),
                                  CG_FloatBits(1.0f), CG_FloatBits(1.0f),
                                  levelShot);

            cgame_syscall(CG_CVAR_VARIABLE_STRING_BUFFER,
                          (intptr_t)"com_expectedhunkusage",
                          (intptr_t)expectedUsageString,
                          (int32_t)sizeof(expectedUsageString));
            expectedUsage = coduo_crt_atoi(expectedUsageString);
            /* mcode note (0x30043e04-0x30043e1c here, repeated in the two
             * clone blocks below): the compiler emits four DEAD 0.8f
             * (0x3f4ccccd) stack stores right after the atoi -- never read,
             * omitted as behavior-neutral. The quotient is FILD [hunk] (exact)
             * / FIDIV [expectedUsage] (integer divisor, exact) with the single
             * float round at the FST DWORD (0x30043e39-0x30043e3d). The retail
             * >1.0 clamp compares the UNROUNDED x87 quotient (FST keeps ST0,
             * then FCOMP vs 1.0 @0x3007bce0), while the rounded copy is passed
             * to the drawing helper. */
            if (expectedUsage > 0) {
                WIDE_FLOAT fractionRaw =
                    (WIDE_FLOAT)coduo_int32_from_bits(
                        (uint32_t)trap_hunkUsed()) /
                    (WIDE_FLOAT)expectedUsage;
                float fraction = (float)fractionRaw;
                if (fractionRaw > 1.0f) {
                    fraction = 1.0f;
                }
                CG_HorizontalPercentBar(200.0f, 468.0f, 240.0f, 10.0f,
                                       fraction);
            }

            cgame_syscall(CG_UPDATE_SCREEN);
            cg_updateScreenActive = coduo_int32_from_bits(
                (uint32_t)cg_updateScreenActive - 1u);
        }
        weaponInfo->reticleCenterShader = (qhandle_t)cgame_syscall(
            CG_R_REGISTERSHADER,
            (intptr_t)weapon->reticleCenter,
            CG_REGISTER_WEAPON_SHADER_SORT);
    }
    if (weapon->reticleSide[0]) {
        if (cg.snap == NULL && cg_updateScreenActive == 0) {
            char expectedUsageString[CG_LOADING_CVAR_BUFFER_SIZE];
            int32_t levelShot = 0;
            const char *serverInfo;
            const char *mapName;
            int32_t expectedUsage;

            cg_updateScreenActive = 1;
            if (cl_serverloadmap.string[0] != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadmap",
                              (intptr_t)"");
            }
            if (cl_serverloadgametype.string[0] != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadgametype",
                              (intptr_t)"");
            }
            if (cl_serverloadwaiting.integer != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadwaiting",
                              (intptr_t)"0");
            }

            serverInfo = &cgs.gameState.stringData[cgs.gameState.stringOffsets[0]];
            mapName = Info_ValueForKey(serverInfo, "mapname");
            if (mapName != NULL && mapName[0] != '\0') {
                levelShot = trap_R_RegisterShaderNoMip(
                    va("levelshots/%s.tga", mapName), 2);
            }
            if (levelShot == 0) {
                levelShot = trap_R_RegisterShaderNoMip("menu/art/unknownmap", 2);
            }

            cgame_syscall(CG_R_SETCOLOR, 0);
            trap_R_DrawStretchPic(CG_FloatBits(0.0f * cgs.screenXScale),
                                  CG_FloatBits(0.0f * cgs.screenYScale),
                                  CG_FloatBits(640.0f * cgs.screenXScale),
                                  CG_FloatBits(480.0f * cgs.screenYScale),
                                  CG_FloatBits(0.0f), CG_FloatBits(0.0f),
                                  CG_FloatBits(1.0f), CG_FloatBits(1.0f),
                                  levelShot);

            cgame_syscall(CG_CVAR_VARIABLE_STRING_BUFFER,
                          (intptr_t)"com_expectedhunkusage",
                          (intptr_t)expectedUsageString,
                          (int32_t)sizeof(expectedUsageString));
            expectedUsage = coduo_crt_atoi(expectedUsageString);
            if (expectedUsage > 0) {
                WIDE_FLOAT fractionRaw =
                    (WIDE_FLOAT)coduo_int32_from_bits(
                        (uint32_t)trap_hunkUsed()) /
                    (WIDE_FLOAT)expectedUsage;
                float fraction = (float)fractionRaw;
                if (fractionRaw > 1.0f) {
                    fraction = 1.0f;
                }
                CG_HorizontalPercentBar(200.0f, 468.0f, 240.0f, 10.0f,
                                       fraction);
            }

            cgame_syscall(CG_UPDATE_SCREEN);
            cg_updateScreenActive = coduo_int32_from_bits(
                (uint32_t)cg_updateScreenActive - 1u);
        }
        weaponInfo->reticleSideShader = (qhandle_t)cgame_syscall(
            CG_R_REGISTERSHADER,
            (intptr_t)weapon->reticleSide,
            CG_REGISTER_WEAPON_SHADER_SORT);
    }
    if (weapon->adsOverlayShader[0]) {
        if (cg.snap == NULL && cg_updateScreenActive == 0) {
            char expectedUsageString[CG_LOADING_CVAR_BUFFER_SIZE];
            int32_t levelShot = 0;
            const char *serverInfo;
            const char *mapName;
            int32_t expectedUsage;

            cg_updateScreenActive = 1;
            if (cl_serverloadmap.string[0] != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadmap",
                              (intptr_t)"");
            }
            if (cl_serverloadgametype.string[0] != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadgametype",
                              (intptr_t)"");
            }
            if (cl_serverloadwaiting.integer != 0) {
                cgame_syscall(CG_CVAR_SET,
                              (intptr_t)"cl_serverloadwaiting",
                              (intptr_t)"0");
            }

            serverInfo = &cgs.gameState.stringData[cgs.gameState.stringOffsets[0]];
            mapName = Info_ValueForKey(serverInfo, "mapname");
            if (mapName != NULL && mapName[0] != '\0') {
                levelShot = trap_R_RegisterShaderNoMip(
                    va("levelshots/%s.tga", mapName), 2);
            }
            if (levelShot == 0) {
                levelShot = trap_R_RegisterShaderNoMip("menu/art/unknownmap", 2);
            }

            cgame_syscall(CG_R_SETCOLOR, 0);
            trap_R_DrawStretchPic(CG_FloatBits(0.0f * cgs.screenXScale),
                                  CG_FloatBits(0.0f * cgs.screenYScale),
                                  CG_FloatBits(640.0f * cgs.screenXScale),
                                  CG_FloatBits(480.0f * cgs.screenYScale),
                                  CG_FloatBits(0.0f), CG_FloatBits(0.0f),
                                  CG_FloatBits(1.0f), CG_FloatBits(1.0f),
                                  levelShot);

            cgame_syscall(CG_CVAR_VARIABLE_STRING_BUFFER,
                          (intptr_t)"com_expectedhunkusage",
                          (intptr_t)expectedUsageString,
                          (int32_t)sizeof(expectedUsageString));
            expectedUsage = coduo_crt_atoi(expectedUsageString);
            if (expectedUsage > 0) {
                WIDE_FLOAT fractionRaw =
                    (WIDE_FLOAT)coduo_int32_from_bits(
                        (uint32_t)trap_hunkUsed()) /
                    (WIDE_FLOAT)expectedUsage;
                float fraction = (float)fractionRaw;
                if (fractionRaw > 1.0f) {
                    fraction = 1.0f;
                }
                CG_HorizontalPercentBar(200.0f, 468.0f, 240.0f, 10.0f,
                                       fraction);
            }

            cgame_syscall(CG_UPDATE_SCREEN);
            cg_updateScreenActive = coduo_int32_from_bits(
                (uint32_t)cg_updateScreenActive - 1u);
        }
        weaponInfo->adsOverlayShader = (qhandle_t)cgame_syscall(
            CG_R_REGISTERSHADER,
            (intptr_t)weapon->adsOverlayShader,
            CG_REGISTER_WEAPON_SHADER_SORT);
    }

    if (weapon->viewFlashEffect[0]) {
        weaponInfo->viewFlashEffect = (uint32_t)trap_FX_RegisterEffect(weapon->viewFlashEffect);
    }
    if (weapon->worldFlashEffect[0]) {
        weaponInfo->worldFlashEffect = (uint32_t)trap_FX_RegisterEffect(weapon->worldFlashEffect);
    }

    weaponInfo->projectileSound = trap_Com_SoundAliasString(weapon->projectileSound);
    weaponInfo->pullbackSound = trap_Com_SoundAliasString(weapon->pullbackSound);
    weaponInfo->fireSound = trap_Com_SoundAliasString(weapon->fireSound);
    weaponInfo->fireEchoSound = trap_Com_SoundAliasString(weapon->fireEchoSound);
    weaponInfo->lastShotSound = trap_Com_SoundAliasString(weapon->lastShotSound);
    weaponInfo->rechamberSound = trap_Com_SoundAliasString(weapon->rechamberSound);
    weaponInfo->reloadSound = trap_Com_SoundAliasString(weapon->reloadSound);
    weaponInfo->reloadEmptySound = trap_Com_SoundAliasString(weapon->reloadEmptySound);
    weaponInfo->reloadStartSound = trap_Com_SoundAliasString(weapon->reloadStartSound);
    weaponInfo->reloadEndSound = trap_Com_SoundAliasString(weapon->reloadEndSound);
    weaponInfo->raiseSound = trap_Com_SoundAliasString(weapon->raiseSound);
    if (!weaponInfo->raiseSound) {
        weaponInfo->raiseSound = trap_Com_SoundAliasString("weap_raise");
    }
    weaponInfo->altSwitchSound = trap_Com_SoundAliasString(weapon->altSwitchSound);
    weaponInfo->putawaySound = trap_Com_SoundAliasString(weapon->putawaySound);
    if (!weaponInfo->putawaySound) {
        weaponInfo->putawaySound = trap_Com_SoundAliasString("weap_putaway");
    }
    weaponInfo->noteTrackSoundA = trap_Com_SoundAliasString(weapon->noteTrackSoundA);
    weaponInfo->noteTrackSoundB = trap_Com_SoundAliasString(weapon->noteTrackSoundB);
    weaponInfo->noteTrackSoundC = trap_Com_SoundAliasString(weapon->noteTrackSoundC);
    weaponInfo->noteTrackSoundD = trap_Com_SoundAliasString(weapon->noteTrackSoundD);
    weaponInfo->loopFireSound = trap_Com_SoundAliasString(weapon->loopFireSound);
    weaponInfo->stopFireSound = trap_Com_SoundAliasString(weapon->stopFireSound);
    weaponInfo->projectileSoundBlend1 = trap_Com_SoundAliasString(weapon->projectileSoundBlend1);
    weaponInfo->projectileSoundBlend2 = trap_Com_SoundAliasString(weapon->projectileSoundBlend2);
    weaponInfo->deploySound = trap_Com_SoundAliasString(weapon->deploySound);
    weaponInfo->breakdownSound = trap_Com_SoundAliasString(weapon->breakdownSound);

    if (!itemInfo->pickupSound) {
        itemInfo->pickupSound = trap_Com_SoundAliasString("weap_pickup");
    }
    itemInfo->pickupSoundAlt = trap_Com_SoundAliasString(weapon->ammoPickupSound);
    if (!itemInfo->pickupSoundAlt) {
        itemInfo->pickupSoundAlt = trap_Com_SoundAliasString("weap_ammo_pickup");
    }

    if (weapon->shellEjectEffect[0]) {
        weaponInfo->shellEjectEffect = (uint32_t)trap_FX_RegisterEffect(weapon->shellEjectEffect);
    }
    if (weapon->lastShotEjectEffect[0]) {
        weaponInfo->lastShotEjectEffect = (uint32_t)trap_FX_RegisterEffect(weapon->lastShotEjectEffect);
    } else {
        weaponInfo->lastShotEjectEffect = weaponInfo->shellEjectEffect;
    }

    if (weapon->clipModel[0]) {
        weaponInfo->clipModelHandle = trap_R_RegisterModel(weapon->clipModel, CG_REGISTER_WEAPON_MODEL_CATEGORY);
        if (!weaponInfo->clipModelHandle) {
            CG_Error(cg_registerWeaponInvalidProjectileModel, weapon->pickupName, weapon->worldModel);
        }
    }
    if (weapon->projectileExplosionEffect[0]) {
        weaponInfo->projectileExplosionEffect = (uint32_t)trap_FX_RegisterEffect(weapon->projectileExplosionEffect);
    }
    weaponInfo->projectileExplosionSound = trap_Com_SoundAliasString(weapon->projectileExplosionSound);
    if (weapon->projectileTrailEffect[0]) {
        weaponInfo->projectileTrailEffect = (uint32_t)trap_FX_RegisterEffect(weapon->projectileTrailEffect);
    }
    weaponInfo->projectileDLight = (float)(WIDE_FLOAT)coduo_int32_from_bits((uint32_t)weapon->projectileDLight);

    if (weapon->hudIcon[0]) {
        weaponInfo->hudIconShader = trap_R_RegisterShader(weapon->hudIcon, CG_REGISTER_WEAPON_SHADER_SORT);
        cgs.media.weaponHudIcons[weaponIndex] = (qhandle_t)weaponInfo->hudIconShader;
    } else {
        cgs.media.weaponHudIcons[weaponIndex] = cgs.media.usableHintShaders[CURSOR_HINT_ACTIVATE];
    }
    if (weapon->killIcon[0]) {
        (void)trap_R_RegisterShader(weapon->killIcon, CG_REGISTER_WEAPON_SHADER_SORT);
    }
    if (weapon->modeIcon[0]) {
        weaponInfo->modeIconShader = trap_R_RegisterShader(weapon->modeIcon, CG_REGISTER_WEAPON_SHADER_SORT);
    }
    if (weapon->ammoIcon[0]) {
        weaponInfo->ammoIconShader = trap_R_RegisterShader(weapon->ammoIcon, CG_REGISTER_WEAPON_SHADER_SORT);
        cgs.media.weaponAmmoIcons[weaponIndex] = (qhandle_t)weaponInfo->ammoIconShader;
    } else {
        cgs.media.weaponAmmoIcons[weaponIndex] = cgs.media.usableHintShaders[CURSOR_HINT_ACTIVATE];
    }

    weaponInfo->displayName = (const char *)(intptr_t)cgame_syscall(CG_SE_TRANSLATE_REFERENCE, (intptr_t)weapon->displayName);
    if (!weaponInfo->displayName) {
        if (cg_languagewarnings.integer) {
            if (cg_languagewarningsaserrors.integer) {
                Com_Error(ERR_LOCALIZATION, cg_registerWeaponErrorDisplayName, weapon->pickupName, weapon->displayName);
            } else {
                Com_Printf(cg_registerWeaponWarnDisplayName, weapon->pickupName, weapon->displayName);
            }
        }
        weaponInfo->displayName = weapon->displayName;
    }

    weaponInfo->modeName = (const char *)(intptr_t)cgame_syscall(CG_SE_TRANSLATE_REFERENCE, (intptr_t)weapon->modeName);
    if (!weaponInfo->modeName) {
        if (cg_languagewarnings.integer) {
            if (cg_languagewarningsaserrors.integer) {
                Com_Error(ERR_LOCALIZATION, cg_registerWeaponErrorModeName, weapon->pickupName, weapon->modeName);
            } else {
                Com_Printf(cg_registerWeaponWarnModeName, weapon->pickupName, weapon->modeName);
            }
        }
        weaponInfo->modeName = weapon->modeName;
    }

    weaponInfo->aiOverlayDescription = (const char *)(intptr_t)cgame_syscall(CG_SE_TRANSLATE_REFERENCE, (intptr_t)weapon->aiOverlayDescription);
    if (!weaponInfo->aiOverlayDescription) {
        if (cg_languagewarnings.integer) {
            if (cg_languagewarningsaserrors.integer) {
                Com_Error(ERR_LOCALIZATION, cg_registerWeaponErrorAiOverlay, weapon->pickupName, weapon->aiOverlayDescription);
            } else {
                Com_Printf(cg_registerWeaponWarnAiOverlay, weapon->pickupName, weapon->aiOverlayDescription);
            }
        }
        weaponInfo->aiOverlayDescription = weapon->aiOverlayDescription;
    }
}
