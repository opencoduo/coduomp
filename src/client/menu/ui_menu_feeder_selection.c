// Sources: uo_cgame_mp_x86.dll 0x300588b0..0x3005897a and
//          uo_ui_mp_x86.dll    0x4001a420..0x4001a4ea
//
// Menu_SetFeederSelection -- set every item in a menu bound to a given feeder
// to the requested row, resetting listbox scroll/cursor state when row zero is
// selected. Name confirmed by the ui_mp Mac symbol (0xf8 bytes).
// Register ABI: menu ECX, optional menuName EAX; feeder/index are stack args.

#include "ui_runtime.h"

extern displayContextDef_t *DC;

void Com_Printf(const char *format, ...);

void Menu_SetFeederSelection(menuDef_t *menu, const char *name, int32_t feeder, int32_t index)
{
    if (menu == NULL) {
        if (name == NULL) {
            menu = Menu_GetFocused();
        } else {
            menu = Menus_FindByName(name);
        }
    }

    if (menu) {
        int32_t i;
        float feederID = (float)feeder;

        for (i = 0; i < menu->itemCount; i++) {
            if (menu->items[i]->special == feederID) {
                if (index == 0) {
                    listBoxDef_t *listPtr = Item_GetListBoxDef(menu->items[i]);
                    if (!listPtr) {
                        continue;
                    }
                    listPtr->cursorPos = 0;
                    listPtr->startPos = 0;
                }
                /* 0x30058931 reloads menu->items[i] before storing the item cursor,
                 * after the optional listbox-state checks above. */
                menu->items[i]->cursorPos = index;
                DC->feederSelection(menu->items[i]->special, menu->items[i]->cursorPos);
            }
        }
    }
}
