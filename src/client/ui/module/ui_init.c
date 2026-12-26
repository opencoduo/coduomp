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
    trap_GetGlconfig(&uiInfo.uiDC.glConfig);

    /* Machine code multiplies by the pre-rounded float reciprocals
     * 1/480 (0x40035a48) and 1/640 (0x40035a44), not a runtime divide;
     * the constant-folded 1.0f/N reproduces those exact float constants.
     * vidWidth/vidHeight enter via bare FILD (0x4000f934/0x4000f959,
     * reused for bias) with no intermediate float store, so there is
     * no (float) cast on them: an explicit cast would round the operand the
     * DLL keeps exact in 80-bit (Class 4). */
    uiInfo.uiDC.yscale =
        uiInfo.uiDC.glConfig.vidHeight * (1.0f / 480.0f);
    uiInfo.uiDC.xscale =
        uiInfo.uiDC.glConfig.vidWidth * (1.0f / 640.0f);
    if (uiInfo.uiDC.glConfig.vidWidth * 480 >
        uiInfo.uiDC.glConfig.vidHeight * 640) {
        /* 0x4000f97a..0x4000f98a: the aspect product and difference stay on
         * the x87 stack until the bias store. */
        uiInfo.uiDC.bias = (float)(
            ((WIDE_FLOAT)uiInfo.uiDC.glConfig.vidWidth -
             (WIDE_FLOAT)uiInfo.uiDC.glConfig.vidHeight *
                 (4.0f / 3.0f)) * 0.5f);
    } else {
        uiInfo.uiDC.bias = 0.0f;
    }

    uiInfo.uiDC.registerShaderNoMip = trap_R_RegisterShaderNoMip;
    uiInfo.uiDC.setColor = UI_SetColor;
    uiInfo.uiDC.drawHandlePic = UI_DrawHandlePic;
    uiInfo.uiDC.drawStretchPic = trap_R_DrawStretchPic;
    uiInfo.uiDC.drawText = trap_R_Text_Paint;
    uiInfo.uiDC.textWidth = trap_R_Text_Width;
    uiInfo.uiDC.textHeight = trap_R_Text_Height;
    uiInfo.uiDC.translateString = trap_SE_TranslateReference;
    uiInfo.uiDC.getLocalizedString = UI_SafeTranslateString;
    uiInfo.uiDC.localizeWithBinding = trap_SE_LocalizeMessage;
    uiInfo.uiDC.setFont = Text_SetActiveFont;
    uiInfo.uiDC.registerModel = trap_R_RegisterModel;
    uiInfo.uiDC.modelBounds = trap_R_ModelBounds;
    uiInfo.uiDC.fillRect = UI_FillRect;
    uiInfo.uiDC.drawRect = UI_DrawRectWithSize;
    uiInfo.uiDC.drawSides = UI_DrawSidesWithSize;
    uiInfo.uiDC.drawTopBottom = UI_DrawTopBottomWithSize;
    uiInfo.uiDC.clearScene = trap_R_ClearScene;
    uiInfo.uiDC.drawSides = UI_DrawSidesWithSize;
    uiInfo.uiDC.addRefEntityToScene = trap_R_AddRefEntity;
    uiInfo.uiDC.renderScene = trap_R_RenderScene;
    uiInfo.uiDC.registerFont = trap_R_RegisterFont;
    uiInfo.uiDC.ownerDrawItem = UI_OwnerDraw;
    uiInfo.uiDC.ownerDrawValue = UI_GetValue;
    uiInfo.uiDC.ownerDrawVisible = UI_OwnerDrawVisible;
    uiInfo.uiDC.runScript = UI_RunMenuScript;
    uiInfo.uiDC.getTeamColor = UI_GetTeamColor;
    uiInfo.uiDC.setCVar = trap_Cvar_Set;
    uiInfo.uiDC.getCVarString = trap_Cvar_VariableStringBuffer;
    uiInfo.uiDC.getCVarValue = ui_compat_display_cvar_value;
    uiInfo.uiDC.getConfigString = UI_ConfigString;
    uiInfo.uiDC.drawTextWithCursor = trap_R_Text_PaintWithCursor;
    uiInfo.uiDC.setOverstrikeMode = trap_Key_SetOverstrikeMode;
    uiInfo.uiDC.getOverstrikeMode = trap_Key_GetOverstrikeMode;
    uiInfo.uiDC.startLocalSound = trap_MSS_PlayLocalSoundAlias;
    uiInfo.uiDC.ownerDrawHandleKey = UI_OwnerDrawHandleKey;
    uiInfo.uiDC.feederCount = UI_FeederCount;
    uiInfo.uiDC.feederItemImage = UI_FeederItemImage;
    uiInfo.uiDC.feederItemText = UI_FeederItemText;
    uiInfo.uiDC.resolveTextToken = UI_FileText;
    uiInfo.uiDC.feederSelection = UI_FeederSelection;
    uiInfo.uiDC.feederAddItem = UI_FeederAddItem;
    uiInfo.uiDC.setBinding = trap_Key_SetBinding;
    uiInfo.uiDC.getBindingBuf = trap_Key_GetBindingBuf;
    uiInfo.uiDC.keynumToStringBuf = trap_Key_KeynumToStringBuf;
    uiInfo.uiDC.executeText = ui_compat_execute_text_callback;
    uiInfo.uiDC.error = Com_Error;
    uiInfo.uiDC.print = Com_Printf;
    uiInfo.uiDC.pause = UI_Pause;
    uiInfo.uiDC.ownerDrawWidth = UI_OwnerDrawWidth;
    uiInfo.uiDC.registerAsset = trap_S_RegisterSound;
    uiInfo.uiDC.playCinematic = UI_PlayCinematic;
    uiInfo.uiDC.stopCinematic = UI_StopCinematic;
    uiInfo.uiDC.drawCinematic = UI_DrawCinematic;
    uiInfo.uiDC.runCinematicFrame = UI_RunCinematicFrame;
    uiInfo.uiDC.getAutoUpdate = trap_GetAutoUpdate;
    uiInfo.uiDC.runningGame = trap_RunningGame;

    Init_Display(&uiInfo.uiDC);
    String_Init();
    uiInfo.uiDC.whiteShader =
        trap_R_RegisterShaderNoMip("white", R_IMAGE_TRACK_UI);
    UI_AssetCache();
    (void)trap_Milliseconds();

    uiInfo.teamCount = 0;
    uiInfo.characterCount = 0;
    uiInfo.aliasCount = 0;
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
    uiInfo.serverHardwareShaders[0] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_unknown", R_IMAGE_TRACK_UI);
    uiInfo.serverHardwareShaders[1] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_linux_dedicated", R_IMAGE_TRACK_UI);
    uiInfo.serverHardwareShaders[2] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_win_dedicated", R_IMAGE_TRACK_UI);
    uiInfo.serverHardwareShaders[3] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_mac_dedicated", R_IMAGE_TRACK_UI);
    uiInfo.serverHardwareShaders[4] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_win_listen", R_IMAGE_TRACK_UI);
    uiInfo.serverHardwareShaders[5] = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/server_hardware_mac_listen", R_IMAGE_TRACK_UI);
    uiInfo.punkbusterShader = trap_R_RegisterShaderNoMip(
        "ui_mp/assets/punkbusterlogo", R_IMAGE_TRACK_UI);
    trap_LAN_LoadCachedServers();

    if (uiInfo.serverStatus.sortKey != LAN_SERVER_SORT_PING) {
        uiInfo.serverStatus.sortKey = LAN_SERVER_SORT_PING;
        coduo_crt_qsort(uiInfo.serverStatus.displayServers,
                            (size_t)uiInfo.serverStatus.numDisplayServers,
                            sizeof(uiInfo.serverStatus.displayServers[0]),
                            UI_ServersQsortCompare);
    }

    /* 0x4000fd63..0x4000fd82 tests only x87 C0: a negative or unordered
     * value selects "1"; zero and positive values select "0". */
    trap_Cvar_Set(
        "ui_mousePitch",
        (trap_Cvar_VariableValue("m_pitch") >= 0.0f) ? "0" : "1");
    uiInfo.serverStatus.currentServerCinematic = UI_NO_CINEMATIC;
    uiInfo.previewMovie = UI_NO_CINEMATIC;
    trap_Cvar_Register(NULL, "debug_protocol", "",
                       0);
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (ui_netGameType < 0 || ui_netGameType >= uiInfo.numGameTypes) {
        ui_netGameType = 0;
        trap_Cvar_Set("ui_netGameType", "0");
    }
    trap_Cvar_Set("ui_netGameTypeName",
                  uiInfo.gameTypes[ui_netGameType].gameType);
    trap_Cvar_Register(NULL, "ui_multiplayer", "1", CVAR_ROM);
}
