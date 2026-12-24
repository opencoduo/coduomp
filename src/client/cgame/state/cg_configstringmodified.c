#include "../client_recovered.h"
#include "../globals.h"
#include "qcommon/qcommon_limits.h"
#include "compat/crt/scan_compat.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Source: uo_cgame_mp_x86.dll 0x30038e70..0x30039382
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30038e70_30039382.mcode
//
// CG_ConfigStringModified — refresh the cgame gameState and dispatch the changed
// config-string index supplied as command argument 1. The same-module PPC name
// agrees with the complete x86 behavior. The former weapon-position assignment
// was a forbidden size match; this routine performs no weapon-position math.

enum {
    CS_CLIENT_STATE_11    = 11,
    CS_HUD_STAT_14        = 14,
    CG_ASSET_SORT_2D      = 5,
    CG_HUD_TEXT_CAPACITY  = 255
};

void CG_ConfigStringModified(void)
{
    int32_t index;
    const char *value;

    trap_Argv(1, g_textScratchBuffer, (int32_t)sizeof(g_textScratchBuffer));
    index = coduo_crt_atoi(g_textScratchBuffer);
    trap_GetGameState(&cgs.gameState);

    if (index < 0 || index >= MAX_CONFIGSTRINGS) {
        CG_Error("CG_ConfigString: bad index: %i", index);
    }
    value = &cgs.gameState.stringData[cgs.gameState.stringOffsets[index]];

    if (index == CS_ITEMS) {
        CG_RegisterItems();
    } else if (index == CS_AMBIENT) {
        CG_StartAmbient();
    } else if (index == CS_SERVERINFO) {
        CG_ParseServerinfo();
    } else if (index >= CS_CONFIGVALUE_NAMES &&
               index < CS_CONFIGVALUE_VALUES + CS_CONFIGVALUE_COUNT) {
        CG_ParseWolfinfo();
    } else if (index == CS_TEAM_SCORE_AXIS) {
        cgs.scores1 = coduo_crt_atoi(value);
    } else if (index == CS_TEAM_SCORE_ALLIES) {
        cgs.scores2 = coduo_crt_atoi(value);
    } else if (index == CS_HUD_STAT_14) {
        cgs.levelStartTime = coduo_crt_atoi(value);
    } else if (index == CS_VOTE_TIME) {
        cgs.voteTime = coduo_crt_atoi(value);
        if (cgs.voteTime != 0) {
            cgs.voteTime = coduo_int32_from_bits(
                (uint32_t)cgs.voteTime +
                (uint32_t)cgame_syscall(CG_MILLISECONDS));
        }
        cgs.voteModified = qtrue;
    } else if (index == CS_VOTE_YES) {
        cgs.voteYes = coduo_crt_atoi(value);
        cgs.voteModified = qtrue;
    } else if (index == CS_VOTE_NO) {
        cgs.voteNo = coduo_crt_atoi(value);
        cgs.voteModified = qtrue;
    } else if (index == CS_VOTE_STRING) {
        /* Localized directly through CG_SE_LOCALIZE_MESSAGE (push 0x39 at 0x3003908e), with
         * no CG_TranslateMessage key-binding substitution. */
        const char *display = (const char *)(intptr_t)cgame_syscall(
            CG_SE_LOCALIZE_MESSAGE, (intptr_t)value, (intptr_t)"vote string");
        strncpy(cgs.voteString, display, CG_HUD_TEXT_CAPACITY);
        cgs.voteString[CG_HUD_TEXT_CAPACITY] = '\0';
    } else if (index == CS_TIMEOUT_TIME) {
        cgs.timeoutEndTime = coduo_crt_atoi(value);
        if (cgs.timeoutEndTime != 0) {
            cgs.timeoutEndTime = coduo_int32_from_bits(
                (uint32_t)cgs.timeoutEndTime +
                (uint32_t)cgame_syscall(CG_MILLISECONDS));
        }
        cgs.timeoutActive = 0;
    } else if (index == CS_TIMEOUT_STRING) {
        /* Localized directly through CG_SE_LOCALIZE_MESSAGE (push 0x39 at 0x30039126), with
         * no CG_TranslateMessage key-binding substitution. */
        const char *display = (const char *)(intptr_t)cgame_syscall(
            CG_SE_LOCALIZE_MESSAGE, (intptr_t)value, (intptr_t)"timeout string");
        strncpy(cgs.timeoutString, display, CG_HUD_TEXT_CAPACITY);
        cgs.timeoutString[CG_HUD_TEXT_CAPACITY] = '\0';
    } else if (index == CS_FOGVARS) {
        CG_ParseFog();
    } else if (index >= CS_MODELS && index < CS_SOUNDS) {
        cgs.gameModels[index - CS_MODELS] = trap_R_RegisterModel(value, 7);
    } else if (index >= CS_EFFECTS && index < CS_FX) {
        cgs.effectDefs[index - CS_EFFECTS] = (uint32_t)trap_FX_RegisterEffect(value);
    } else if (index >= CS_SHELLSHOCKS &&
               index < CS_SHELLSHOCKS + CS_SHELLSHOCKS_COUNT) {
        shellshock_t *params;

        if (value[0] == '\0' || CG_LoadShellShockCvars(value) == 0) {
            return;
        }
        params = index == CS_SHELLSHOCKS
                     ? &cgs.shellshocks[0]
                     : &cgs.shellshocks[index - CS_SHELLSHOCKS];
        CG_SetShellShockParmsFromCvars(params);
    } else if (index >= CS_SCRIPTMENUS &&
               index < CS_SCRIPTMENUS + CS_SCRIPTMENUS_COUNT) {
        CG_PrecacheScriptMenu(index);
    } else if (index >= CS_STATUS_ICONS && index < CS_HEAD_ICONS) {
        trap_R_RegisterShaderNoMip(CG_ConfigString(index), CG_ASSET_SORT_2D);
    } else if (index >= CS_HEAD_ICONS && index < CS_LOCATIONS) {
        trap_R_RegisterShader(CG_ConfigString(index), CG_ASSET_SORT_2D);
    } else if (index >= CS_SHADERS && index < CS_SHADERS + CS_SHADERS_COUNT) {
        CG_RegisterServerShader(index);
    } else if (index == CS_CLIENT_STATE_11) {
        CG_NorthDirectionChanged();
    } else if (index == CS_WIND) {
        enum { CG_WIND_CONFIG_VALUE_COUNT = 4 };
        float windValues[CG_WIND_CONFIG_VALUE_COUNT];
        vec3_t direction;
        float intensity;
        char buffer[BIG_INFO_STRING];
        const char *const windString = CG_ConfigString(index);
        const size_t windStringLength = strlen(windString);

        /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
        if (windStringLength >= sizeof(buffer)) {
            Com_Error(ERR_DROP,
                      "\x15" "CG_ConfigStringModified: wind config string "
                      "exceeds BIG_INFO_STRING");
            return;
        }
        memcpy(buffer, windString, windStringLength + 1);
        /* Windows cgame 0x39358: module CRT sscanf (0x3005bf24) with
         * "%f %f %f %f" (0x3007a334). */
        if (coduo_crt_scan_floats(buffer, windValues,
                                  CG_WIND_CONFIG_VALUE_COUNT) !=
            CG_WIND_CONFIG_VALUE_COUNT) {
            Com_Error(ERR_DROP,
                      "\x15" "CG_ConfigStringModified: invalid wind config "
                      "string");
            return;
        }
        direction[0] = windValues[0];
        direction[1] = windValues[1];
        direction[2] = windValues[2];
        intensity = windValues[3];
        trap_FX_SetWind(direction, intensity);
    }
}
