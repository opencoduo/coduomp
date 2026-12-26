// Source: uo_cgame_mp_x86.dll 0x3005a490..0x3005a4e5;
//         uo_ui_mp_x86.dll    0x4001c0b0..0x4001c105 (exact after rebasing).
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3005a490_3005a4e5.mcode

#include "ui_parse.h"
#include "ui_runtime.h"

void Com_Printf(const char *format, ...);

void Item_InitControls(itemDef_t *item)
{
    listBoxDef_t *listPtr;

    if (!item) {
        return;
    }
    if (item->type == ITEM_TYPE_LISTBOX) {
        listPtr = Item_GetListBoxDef(item);
        item->cursorPos = 0;
        if (listPtr) {
            listPtr->startPos = 0;
            listPtr->endPos = 0;
            listPtr->cursorPos = 0;
        }
    }
}
