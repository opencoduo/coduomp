#include "ui_runtime.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_int32_bits.h"
#include "ui_menu_globals.h"

#include <stdint.h>

extern displayContextDef_t *DC;
void Com_Printf(const char *format, ...);

// Sources: uo_cgame_mp_x86.dll 0x30053490..0x300539da and
//          uo_ui_mp_x86.dll    0x40014fe0..0x40015531.
// The operation graphs are identical after rebasing. UI additionally calls
// UI_SyncServerListSelection before Item_ListBox_MaxScroll; the target adapter
// preserves that original module-specific edge without forking this body.
//
// Item_ListBox_HandleKey — apply a keyboard, wheel, or mouse-scrollbar action
// to a listbox. The original .mcode label CG_SetShellShockParmsFromCvars was a
// size-only match and is rejected: this body validates ITEM_TYPE_LISTBOX, calls
// feederCount/feederSelection, updates listBoxDef_t scroll and cursor members,
// and recognizes the WINDOW_LB_* regions.
//
// ABI: item is in ECX, key in EAX, and force is the sole stack argument. The
// plain RET leaves that argument caller-cleaned; represented as a normal C ABI.

enum {
    LISTBOX_DOUBLE_CLICK_DELAY = 300
};

qboolean Item_ListBox_HandleKey(itemDef_t *item, int32_t key, qboolean force)
{
    listBoxDef_t *listPtr = Item_GetListBoxDef(item);
    /* 0x300534b8..0x300534cb: the count callback precedes the NULL payload
     * check in the machine code, including on the type-error path. */
    int32_t count = DC->feederCount(item->special);
    int32_t max, viewmax;
    int32_t hovered;

    if (!listPtr) {
        return qfalse;
    }

    /* When not forced, only the focused listbox under the cursor consumes the
     * action (0x300534dd..0x30053517). */
    if (force || (Rect_ContainsPoint(&item->window.rect, (float)DC->cursorx, (float)DC->cursory) &&
                  (item->window.flags & WINDOW_HASFOCUS))) {
        client_ui_compat_sync_server_list_selection(item);
        max = Item_ListBox_MaxScroll(item);

        /* 0x30053527..0x3005368e: direction keys are orientation-specific. */
        if (item->window.flags & WINDOW_HORIZONTAL) {
            viewmax = coduo_fp_to_i32_extended((WIDE_FLOAT)item->window.rect.w / listPtr->elementWidth);
            if (key == K_LEFTARROW || key == K_KP_LEFTARROW) {
                if (!listPtr->notselectable) {
                    listPtr->cursorPos = coduo_int32_from_bits((uint32_t)listPtr->cursorPos - 1u);
                    if (listPtr->cursorPos < 0) {
                        listPtr->cursorPos = 0;
                    }
                    if (listPtr->cursorPos < listPtr->startPos) {
                        listPtr->startPos = listPtr->cursorPos;
                    }
                    if (listPtr->cursorPos >= coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax)) {
                        listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->cursorPos - (uint32_t)viewmax + 1u);
                    }
                    item->cursorPos = listPtr->cursorPos;
                    DC->feederSelection(item->special, item->cursorPos);
                } else {
                    listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos - 1u);
                    if (listPtr->startPos < 0) {
                        listPtr->startPos = 0;
                    }
                }
                return qtrue;
            }
            if (key == K_RIGHTARROW || key == K_KP_RIGHTARROW) {
                if (!listPtr->notselectable) {
                    listPtr->cursorPos = coduo_int32_from_bits((uint32_t)listPtr->cursorPos + 1u);
                    if (listPtr->cursorPos < listPtr->startPos) {
                        listPtr->startPos = listPtr->cursorPos;
                    }
                    if (listPtr->cursorPos >= count) {
                        listPtr->cursorPos = coduo_int32_from_bits((uint32_t)count - 1u);
                    }
                    if (listPtr->cursorPos >= coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax)) {
                        listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->cursorPos - (uint32_t)viewmax + 1u);
                    }
                    item->cursorPos = listPtr->cursorPos;
                    DC->feederSelection(item->special, item->cursorPos);
                } else {
                    listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos + 1u);
                    if (listPtr->startPos >= count) {
                        listPtr->startPos = coduo_int32_from_bits((uint32_t)count - 1u);
                    }
                }
                return qtrue;
            }
        } else {
            viewmax = coduo_fp_to_i32_extended((WIDE_FLOAT)item->window.rect.h / listPtr->elementHeight);
            if (key == K_UPARROW || key == K_KP_UPARROW || key == K_MWHEELUP) {
                if (!listPtr->notselectable) {
                    item->cursorPos = coduo_int32_from_bits((uint32_t)item->cursorPos - 1u);
                    if (item->cursorPos < 0) {
                        item->cursorPos = 0;
                    }
                    if (item->cursorPos < listPtr->startPos) {
                        listPtr->startPos = item->cursorPos;
                    }
                    if (item->cursorPos >= coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax)) {
                        listPtr->startPos = coduo_int32_from_bits((uint32_t)item->cursorPos - (uint32_t)viewmax + 1u);
                    }
                    DC->feederSelection(item->special, item->cursorPos);
                } else {
                    listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos - 1u);
                    if (listPtr->startPos < 0) {
                        listPtr->startPos = 0;
                    }
                }
                return qtrue;
            }
            if (key == K_DOWNARROW || key == K_KP_DOWNARROW || key == K_MWHEELDOWN) {
                if (!listPtr->notselectable) {
                    item->cursorPos = coduo_int32_from_bits((uint32_t)item->cursorPos + 1u);
                    if (item->cursorPos < listPtr->startPos) {
                        listPtr->startPos = item->cursorPos;
                    }
                    if (item->cursorPos >= count) {
                        item->cursorPos = coduo_int32_from_bits((uint32_t)count - 1u);
                    }
                    if (item->cursorPos >= coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax)) {
                        listPtr->startPos = coduo_int32_from_bits((uint32_t)item->cursorPos - (uint32_t)viewmax + 1u);
                    }
                    DC->feederSelection(item->special, item->cursorPos);
                } else {
                    listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos + 1u);
                    if (listPtr->startPos > max) {
                        listPtr->startPos = max;
                    }
                }
                return qtrue;
            }
        }
        if (key == K_MOUSE1 || key == K_MOUSE2) {
            if (item->window.flags & WINDOW_LB_LEFTARROW) {
                listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos - 1u);
                if (listPtr->startPos < 0) {
                    listPtr->startPos = 0;
                }
            } else if (item->window.flags & WINDOW_LB_RIGHTARROW) {
                listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos + 1u);
                if (listPtr->startPos > max) {
                    listPtr->startPos = max;
                }
            } else if (item->window.flags & WINDOW_LB_PGUP) {
                listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos - (uint32_t)viewmax);
                if (listPtr->startPos < 0) {
                    listPtr->startPos = 0;
                }
            } else if (item->window.flags & WINDOW_LB_PGDN) {
                listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax);
                if (listPtr->startPos > max) {
                    listPtr->startPos = max;
                }
            } else if (item->window.flags & WINDOW_LB_THUMB) {
            } else {
                if (DC->realTime < lastListBoxClickTime && listPtr->doubleClick && item->cursorPos == listPtr->cursorPos) {
                    Item_RunScript(item, listPtr->doubleClick);
                }
                lastListBoxClickTime = coduo_int32_from_bits((uint32_t)DC->realTime + LISTBOX_DOUBLE_CLICK_DELAY);
                if (item->cursorPos != listPtr->cursorPos) {
                    hovered = listPtr->cursorPos;
                    if (hovered < DC->feederCount(item->special)) {
                        item->cursorPos = hovered;
                    }
                    DC->feederSelection(item->special, item->cursorPos);
                }
            }
            return qtrue;
        }
        if (key == K_HOME || key == K_KP_HOME) {
            if (!listPtr->notselectable) {
                item->cursorPos = 0;
                listPtr->cursorPos = 0;
                listPtr->startPos = 0;
                DC->feederSelection(item->special, item->cursorPos);
            } else {
                listPtr->startPos = 0;
            }
            return qtrue;
        }
        if (key == K_END || key == K_KP_END) {
            if (!listPtr->notselectable) {
                item->cursorPos = coduo_int32_from_bits((uint32_t)count - 1u);
                listPtr->cursorPos = coduo_int32_from_bits((uint32_t)count - 1u);
                if (item->cursorPos >= coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax)) {
                    listPtr->startPos = coduo_int32_from_bits((uint32_t)item->cursorPos - (uint32_t)viewmax + 1u);
                }
                DC->feederSelection(item->special, item->cursorPos);
            } else {
                listPtr->startPos = max;
            }
            return qtrue;
        }
        if (key == K_PGUP || key == K_KP_PGUP) {
            if (!listPtr->notselectable) {
                /* 0x3005377c..0x300537a7: paging moves the listbox cursor, then copies
                 * it to item->cursorPos for the feeder selection. */
                listPtr->cursorPos = coduo_int32_from_bits((uint32_t)listPtr->cursorPos - (uint32_t)viewmax);
                if (listPtr->cursorPos < 0) {
                    listPtr->cursorPos = 0;
                }
                if (listPtr->cursorPos < listPtr->startPos) {
                    listPtr->startPos = listPtr->cursorPos;
                }
                if (listPtr->cursorPos >= coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax)) {
                    listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->cursorPos - (uint32_t)viewmax + 1u);
                }
                item->cursorPos = listPtr->cursorPos;
                DC->feederSelection(item->special, item->cursorPos);
            } else {
                listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos - (uint32_t)viewmax);
                if (listPtr->startPos < 0) {
                    listPtr->startPos = 0;
                }
            }
            return qtrue;
        }
        if (key == K_PGDN || key == K_KP_PGDN) {
            if (!listPtr->notselectable) {
                /* 0x30053716..0x3005374d: as for page up, the listbox cursor is the
                 * paged operand and is copied to item->cursorPos afterwards. */
                listPtr->cursorPos = coduo_int32_from_bits((uint32_t)listPtr->cursorPos + (uint32_t)viewmax);
                if (listPtr->cursorPos < listPtr->startPos) {
                    listPtr->startPos = listPtr->cursorPos;
                }
                if (listPtr->cursorPos >= count) {
                    listPtr->cursorPos = coduo_int32_from_bits((uint32_t)count - 1u);
                }
                if (listPtr->cursorPos >= coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax)) {
                    listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->cursorPos - (uint32_t)viewmax + 1u);
                }
                item->cursorPos = listPtr->cursorPos;
                DC->feederSelection(item->special, item->cursorPos);
            } else {
                listPtr->startPos = coduo_int32_from_bits((uint32_t)listPtr->startPos + (uint32_t)viewmax);
                if (listPtr->startPos > max) {
                    listPtr->startPos = max;
                }
            }
            return qtrue;
        }
    }
    return qfalse;
}
