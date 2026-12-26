#include <stdlib.h>

#include "ui_functions.h"
#include "ui_globals.h"
#include "compat/crt/qsort_compat.h"

enum {
    UI_NO_CINEMATIC = -1
};

// NOT_FROM_ORIGINAL_SOURCE: C type bridge for the enum-typed syscall wrapper.
static void ui_compat_execute_text_callback(int32_t executionMode,
                                            const char *text)
{
    trap_Cmd_ExecuteText((cbufExec_t)executionMode, text);
}

// Source: uo_ui_mp_x86.dll 0x4000f900..0x4000fde6
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000f900_4000fde6.mcode
// Exact same-module PPC symbol: _UI_Init.
void UI_Init(void)
{
    const char *menuFiles;
    int32_t index;

    UI_RegisterCvars();
    UI_InitMemory();
    trap_Cvar_Set("ui_menuFiles", "ui_mp/menus.txt");
    trap_GetGlconfig(&uiInfo.context.glConfig);

    /* Machine code multiplies by the pre-rounded float reciprocals
     * 1/480 (0x40035a48) and 1/640 (0x40035a44), not a runtime divide;
     * the constant-folded 1.0f/N reproduces those exact float constants.
     * vidWidth/vidHeight enter via bare FILD (0x4000f934/0x4000f959,
     * reused for bias) with no intermediate float store, so there is
     * no (float) cast on them: an explicit cast would round the operand the
     * DLL keeps exact in 80-bit (Class 4). */
    uiInfo.context.yscale =
        uiInfo.context.glConfig.vidHeight * (1.0f / 480.0f);
    uiInfo.context.xscale =
        uiInfo.context.glConfig.vidWidth * (1.0f / 640.0f);
    if (uiInfo.context.glConfig.vidWidth * 480 >
        uiInfo.context.glConfig.vidHeight * 640) {
        /* 0x4000f97a..0x4000f98a: the aspect product and difference stay on
         * the x87 stack until the bias store. */
        uiInfo.context.bias = (float)(
            ((WIDE_FLOAT)uiInfo.context.glConfig.vidWidth -
             (WIDE_FLOAT)uiInfo.context.glConfig.vidHeight *
                 (4.0f / 3.0f)) * 0.5f);
    } else {
        uiInfo.context.bias = 0.0f;
    }

    uiInfo.context.registerShaderNoMip = trap_R_RegisterShaderNoMip;
    uiInfo.context.setColor = UI_SetColor;
    uiInfo.context.drawHandlePic = UI_DrawHandlePic;
    uiInfo.context.drawStretchPic = trap_R_DrawStretchPic;
    uiInfo.context.drawText = trap_R_Text_Paint;
    uiInfo.context.textWidth = trap_R_Text_Width;
    uiInfo.context.textHeight = trap_R_Text_Height;
    uiInfo.context.translateString = trap_SE_TranslateReference;
    uiInfo.context.getLocalizedString = UI_SafeTranslateString;
    uiInfo.context.localizeWithBinding = trap_SE_LocalizeMessage;
    uiInfo.context.setFont = Text_SetActiveFont;
    uiInfo.context.registerModel = trap_R_RegisterModel;
    uiInfo.context.modelBounds = trap_R_ModelBounds;
    uiInfo.context.fillRect = UI_FillRect;
    uiInfo.context.drawRect = UI_DrawRectWithSize;
    uiInfo.context.drawSides = UI_DrawSidesWithSize;
    uiInfo.context.drawTopBottom = UI_DrawTopBottomWithSize;
    uiInfo.context.clearScene = trap_R_ClearScene;
    uiInfo.context.addRefEntityToScene = trap_R_AddRefEntity;
    uiInfo.context.renderScene = trap_R_RenderScene;
    uiInfo.context.registerFont = trap_R_RegisterFont;
    uiInfo.context.ownerDrawItem = UI_OwnerDraw;
    uiInfo.context.ownerDrawValue = UI_GetValue;
    uiInfo.context.ownerDrawVisible = UI_OwnerDrawVisible;
    uiInfo.context.runScript = UI_RunMenuScript;
    uiInfo.context.getTeamColor = UI_GetTeamColor;
    uiInfo.context.getCVarString = trap_Cvar_VariableStringBuffer;
    uiInfo.context.getCVarValue =
        ui_compat_display_cvar_value;
    uiInfo.context.setCVar = trap_Cvar_Set;
    uiInfo.context.getConfigString = UI_ConfigString;
    uiInfo.context.drawTextWithCursor =
        trap_R_Text_PaintWithCursor;
    uiInfo.context.setOverstrikeMode = trap_Key_SetOverstrikeMode;
    uiInfo.context.getOverstrikeMode = trap_Key_GetOverstrikeMode;
    uiInfo.context.startLocalSound = trap_MSS_PlayLocalSoundAlias;
    uiInfo.context.ownerDrawHandleKey = UI_OwnerDrawHandleKey;
    uiInfo.context.feederCount = UI_FeederCount;
    uiInfo.context.feederItemText = UI_FeederItemText;
    uiInfo.context.resolveTextToken = UI_FileText;
    uiInfo.context.feederItemImage = UI_FeederItemImage;
    uiInfo.context.feederSelection = UI_FeederSelection;
    uiInfo.context.feederAddItem = UI_FeederAddItem;
    uiInfo.context.getAutoUpdate = trap_GetAutoUpdate;
    uiInfo.context.runningGame = trap_RunningGame;
    uiInfo.context.setBinding = trap_Key_SetBinding;
    uiInfo.context.getBindingBuf = trap_Key_GetBindingBuf;
    uiInfo.context.keynumToStringBuf =
        trap_Key_KeynumToStringBuf;
    uiInfo.context.executeText = ui_compat_execute_text_callback;
    uiInfo.context.error = Com_Error;
    uiInfo.context.print = Com_Printf;
    uiInfo.context.pause = UI_Pause;
    uiInfo.context.ownerDrawWidth = UI_OwnerDrawWidth;
    uiInfo.context.registerAsset = trap_S_RegisterSound;
    uiInfo.context.playCinematic = UI_PlayCinematic;
    uiInfo.context.stopCinematic = UI_StopCinematic;
    uiInfo.context.drawCinematic = UI_DrawCinematic;
    uiInfo.context.runCinematicFrame = UI_RunCinematicFrame;

    Init_Display(&uiInfo.context);
    String_Init();
    uiInfo.context.whiteShader =
        trap_R_RegisterShaderNoMip("white", R_IMAGE_TRACK_UI);
    UI_AssetCache();
    (void)trap_Milliseconds();

    ui_gameTypeListReservedMarker = 0;
    ui_teamCount = 0;
    ui_teamListReservedMarker = 0;
    UI_GetGameTypesList();
    UI_LoadArenas();

    trap_Cvar_VariableStringBuffer("ui_menuFiles", ui_menuFilesBuffer,
                                   sizeof(ui_menuFilesBuffer));
    menuFiles = ui_menuFilesBuffer[0] != '\0'
                    ? ui_menuFilesBuffer
                    : "ui_mp/menus.txt";
    UI_LoadMenus(menuFiles, qtrue, R_IMAGE_TRACK_UI);
    UI_LoadMenus("ui_mp/ingame.txt", qfalse, R_IMAGE_TRACK_UI);
    trap_Cvar_Set(UI_COMPAT_CONSOLE_BIND_CAPTURE_CVAR, "0");
    ui_compat_extend_graphics_menu();
    ui_compat_extend_sound_menu();
    ui_compat_extend_misc_binding_menu();
    ui_compat_extend_advanced_menu();
    ui_compat_brand_main_menu_version();
    ui_compat_remove_single_player_menu_item();
    for (index = 0; index < menuCount; ++index) {
        Menus_Close(&Menus[index]);
    }

    /* 0x4000fc8a..0x4000fd14 emits six direct registrations and stores; the
     * retail image has no intervening name-pointer table or indexing loop. */
    ui_serverHardwareShaders[0] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_unknown", R_IMAGE_TRACK_UI);
    ui_serverHardwareShaders[1] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_linux_dedicated", R_IMAGE_TRACK_UI);
    ui_serverHardwareShaders[2] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_win_dedicated", R_IMAGE_TRACK_UI);
    ui_serverHardwareShaders[3] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_mac_dedicated", R_IMAGE_TRACK_UI);
    ui_serverHardwareShaders[4] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_win_listen", R_IMAGE_TRACK_UI);
    ui_serverHardwareShaders[5] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_mac_listen", R_IMAGE_TRACK_UI);
    ui_punkbusterShader = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/punkbusterlogo", R_IMAGE_TRACK_UI);
    trap_LAN_LoadCachedServers();

    if (ui_serverSortKey != LAN_SERVER_SORT_PING) {
        ui_serverSortKey = LAN_SERVER_SORT_PING;
        coduo_crt_qsort(ui_displayServers,
                            (size_t)ui_displayServerCount,
                            sizeof(ui_displayServers[0]),
                            UI_ServersQsortCompare);
    }

    /* 0x4000fd63..0x4000fd82 tests only x87 C0: a negative or unordered
     * value selects "1"; zero and positive values select "0". */
    trap_Cvar_Set(
        "ui_mousePitch",
        !(trap_Cvar_VariableValue("m_pitch") >= 0.0f) ? "1" : "0");
    ui_serverMapCinematic = UI_NO_CINEMATIC;
    ui_previewMovie = UI_NO_CINEMATIC;
    trap_Cvar_Register(NULL, "debug_protocol", "",
                       0);
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (ui_netGameType < 0 || ui_netGameType >= ui_gameTypeCount) {
        ui_netGameType = 0;
        trap_Cvar_Set("ui_netGameType", "0");
    }
    trap_Cvar_Set("ui_netGameTypeName",
                  ui_gameTypes[ui_netGameType].gameType);
    trap_Cvar_Register(NULL, "ui_multiplayer", "1", CVAR_ROM);
}
