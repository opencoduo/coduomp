#include "ui_functions.h"
#include "ui_globals.h"

#include <stddef.h>

enum {
    UI_VIRTUAL_WIDTH = 640,
    UI_VIRTUAL_HEIGHT = 480
};

// Source: uo_ui_mp_x86.dll 0x4000fec0..0x4000ff21
// Evidence: cgame_mp/mcode/uo_ui_mp_x86/FUN_4000fec0_4000ff21.mcode
// Same-module PPC symbol/call graph: _UI_MouseEvent.
void UI_MouseEvent(int32_t deltaX, int32_t deltaY)
{
    uiInfo.uiDC.cursorx += deltaX;
    if (uiInfo.uiDC.cursorx < 0) {
        uiInfo.uiDC.cursorx = 0;
    } else if (uiInfo.uiDC.cursorx > UI_VIRTUAL_WIDTH) {
        uiInfo.uiDC.cursorx = UI_VIRTUAL_WIDTH;
    }

    uiInfo.uiDC.cursory += deltaY;
    if (uiInfo.uiDC.cursory < 0) {
        uiInfo.uiDC.cursory = 0;
    } else if (uiInfo.uiDC.cursory > UI_VIRTUAL_HEIGHT) {
        uiInfo.uiDC.cursory = UI_VIRTUAL_HEIGHT;
    }

    if (Menu_Count() > 0) {
        Display_MouseMove(NULL, uiInfo.uiDC.cursorx, uiInfo.uiDC.cursory);
    }
}
