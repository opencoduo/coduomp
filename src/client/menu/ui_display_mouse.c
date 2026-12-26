// Sources: uo_cgame_mp_x86.dll 0x3005b1a0..0x3005b24c and
//          uo_ui_mp_x86.dll    0x4001cec0..0x4001cf6c
//
// Display_MouseMove — route cursor motion through the UI menu stack.  The
// size-only mcode name CG_FadeColor is rejected: no color state is accessed.

#include "ui_runtime.h"

#include "compat/coduo_int32_bits.h"
#include "ui_menu_globals.h"

qboolean Display_MouseMove(menuDef_t *menu, int32_t x, int32_t y)
{
    int32_t i;

    if (menu == NULL) {
        menu = Menu_GetFocused();
        if (menu && (menu->window.flags & (int32_t)WINDOW_MODAL)) {
            Menu_HandleMouseMove(menu, (float)x, (float)y);
            return qtrue;
        }
        for (i = coduo_int32_from_bits((uint32_t)openMenuCount - 1u); i >= 0; i--) {
            if (Menu_HandleMouseMove(menuStack[i], (float)x, (float)y)) {
                break;
            }
        }
    } else {
        /* ECX is the menu pointer at entry.  0x3005b229-0x3005b238: the two integer
         * stack arguments feed a bare FILD straight into the FADD (FILD [ESP+n];
         * FADD [ECX+m]; FSTP [ECX+m]) -- no intermediate float store -- so no
         * (float) cast here, which would round the int under -std=c11 (Class 4). */
        menu->window.rect.x += x;
        menu->window.rect.y += y;
        Menu_UpdatePosition(menu);
    }
    return qtrue;
}
