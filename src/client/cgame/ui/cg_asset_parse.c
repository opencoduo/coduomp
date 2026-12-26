// Source: uo_cgame_mp_x86.dll 0x3002cb40..0x3002d106
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3002cb40_3002d106.mcode
//
// CG_Asset_Parse - parse an assetGlobalDef block used by the HUD/menu system.
// The source handle arrives in ECX and the menu asset loadMode is the sole
// stack argument in the original i386 DLL; represented here as ordinary C args.
// Name corroborated by the same-module PPC symbol bank. The mechanical
// G_ParseScrVehicleInfo header guess is rejected: every operation is a PC-parser
// read or a UI font/shader/sound/fade asset assignment.

#include "client/cgame/client_recovered.h"

enum {
    UI_STRING_COMPARE_LIMIT = 99999
};

qboolean CG_Asset_Parse(int32_t handle, int32_t loadMode)
{
    pc_token_t token;
    const char *tempStr;
    int pointSize;

    if (!trap_PC_ReadToken(handle, &token)) {
        return qfalse;
    }
    if (Q_stricmp(token.string, "{") != 0) {
        return qfalse;
    }

    while (1) {
        if (!trap_PC_ReadToken(handle, &token)) {
            return qfalse;
        }

        if (Q_stricmp(token.string, "}") == 0) {
            return qtrue;
        }

        if (Q_stricmp(token.string, "font") == 0) {
            if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
                return qfalse;
            }
            cgDC.registerFont(tempStr, pointSize, &cgDC.textFont, loadMode);
            continue;
        }

        if (Q_stricmp(token.string, "smallFont") == 0) {
            if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
                return qfalse;
            }
            cgDC.registerFont(tempStr, pointSize, &cgDC.smallFont, loadMode);
            continue;
        }

        if (Q_stricmp(token.string, "bigfont") == 0) {
            if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
                return qfalse;
            }
            cgDC.registerFont(tempStr, pointSize, &cgDC.bigFont, loadMode);
            continue;
        }

        if (Q_stricmp(token.string, "extrabigfont") == 0) {
            if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
                return qfalse;
            }
            cgDC.registerFont(tempStr, pointSize, &cgDC.extraBigFont, loadMode);
            continue;
        }

        if (Q_stricmp(token.string, "boldFont") == 0) {
            if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
                return qfalse;
            }
            cgDC.registerFont(tempStr, pointSize, &cgDC.boldFont, loadMode);
            continue;
        }

        if (Q_stricmp(token.string, "consoleFont") == 0) {
            if (!PC_String_Parse(handle, &tempStr) || !PC_Int_Parse(handle, &pointSize)) {
                return qfalse;
            }
            cgDC.registerFont(tempStr, pointSize, &cgDC.consoleFont, loadMode);
            continue;
        }

        if (Q_stricmp(token.string, "gradientbar") == 0) {
            if (!PC_String_Parse(handle, &tempStr)) {
                return qfalse;
            }
            cgDC.gradientBar = trap_R_RegisterShaderNoMip(tempStr, loadMode);
            continue;
        }

        if (Q_stricmp(token.string, "menuEnterSound") == 0) {
            if (!PC_String_Parse(handle, &tempStr)) {
                return qfalse;
            }
            cgDC.menuEnterSound = trap_Com_SoundAliasString(tempStr);
            continue;
        }

        if (Q_stricmp(token.string, "menuExitSound") == 0) {
            if (!PC_String_Parse(handle, &tempStr)) {
                return qfalse;
            }
            cgDC.menuExitSound = trap_Com_SoundAliasString(tempStr);
            continue;
        }

        if (Q_stricmp(token.string, "itemFocusSound") == 0) {
            if (!PC_String_Parse(handle, &tempStr)) {
                return qfalse;
            }
            cgDC.itemFocusSound = trap_Com_SoundAliasString(tempStr);
            continue;
        }

        if (Q_stricmp(token.string, "menuBuzzSound") == 0) {
            if (!PC_String_Parse(handle, &tempStr)) {
                return qfalse;
            }
            cgDC.menuBuzzSound = trap_Com_SoundAliasString(tempStr);
            continue;
        }

        if (Q_stricmp(token.string, "cursor") == 0) {
            if (!PC_String_Parse(handle, &cgDC.cursorName)) {
                return qfalse;
            }
            cgDC.cursor = trap_R_RegisterShaderNoMip(cgDC.cursorName, loadMode);
            continue;
        }

        if (Q_stricmp(token.string, "fadeClamp") == 0) {
            if (!PC_Float_Parse(handle, &cgDC.menuFadeClamp)) {
                return qfalse;
            }
            continue;
        }

        if (Q_stricmp(token.string, "fadeCycle") == 0) {
            if (!PC_Int_Parse(handle, &cgDC.menuFadeCycle)) {
                return qfalse;
            }
            continue;
        }

        if (Q_stricmp(token.string, "fadeAmount") == 0) {
            if (!PC_Float_Parse(handle, &cgDC.menuFadeAmountOut)) {
                return qfalse;
            }
            continue;
        }

        if (Q_stricmp(token.string, "fadeInAmount") == 0) {
            if (!PC_Float_Parse(handle, &cgDC.menuFadeAmountIn)) {
                return qfalse;
            }
            continue;
        }

        if (Q_stricmp(token.string, "shadowX") == 0) {
            if (!PC_Float_Parse(handle, &cgDC.shadowX)) {
                return qfalse;
            }
            continue;
        }

        if (Q_stricmp(token.string, "shadowY") == 0) {
            if (!PC_Float_Parse(handle, &cgDC.shadowY)) {
                return qfalse;
            }
            continue;
        }

        if (Q_stricmp(token.string, "shadowColor") == 0) {
            if (!PC_Color_Parse(handle, cgDC.shadowColor)) {
                return qfalse;
            }
            cgDC.shadowFadeClamp = cgDC.shadowColor[3];
            continue;
        }
    }
}
