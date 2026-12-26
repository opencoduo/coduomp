#include "ui_runtime.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_int32_bits.h"
#include "ui_menu_globals.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern displayContextDef_t *DC;
void Com_Printf(const char *format, ...);

enum {
    LISTBOX_SCROLLBAR_HALF_PIXELS = 8
};

/*
 * Complete shared listbox geometry and hover subsystem.  Each cgame/UI pair is
 * instruction-identical after rebasing only image-local calls, globals, and
 * constants:
 *
 *                                  cgame       UI
 * Item_ListBox_MaxScroll           0x30052b90  0x400146e0
 * Item_ListBox_ThumbPosition       0x30052c00  0x40014750
 * Item_ListBox_ThumbDrawPosition   0x30052cd0  0x40014820
 * Item_ListBox_OverLB              0x30052ed0  0x40014a20
 * Item_ListBox_MouseEnter          0x30053110  0x40014c60
 *
 * The shared input and paint bodies use a target boundary for the UI DLL's
 * additional server-list selection synchronization.
 */

int32_t Item_ListBox_MaxScroll(itemDef_t *item)
{
    listBoxDef_t *listPtr = Item_GetListBoxDef(item);
    int32_t count = DC->feederCount(item->special);
    int32_t max;

    if (!listPtr) {
        return 0;
    }

    if (item->window.flags & WINDOW_HORIZONTAL) {
        max = coduo_int32_from_bits(
            (uint32_t)count - (uint32_t)coduo_fp_to_i32_extended((WIDE_FLOAT)item->window.rect.w / listPtr->elementWidth) + 1u);
    } else {
        max = coduo_int32_from_bits(
            (uint32_t)count - (uint32_t)coduo_fp_to_i32_extended((WIDE_FLOAT)item->window.rect.h / listPtr->elementHeight) + 1u);
    }

    if (max < 0) {
        return 0;
    }
    return max;
}

int32_t Item_ListBox_ThumbPosition(itemDef_t *item)
{
    WIDE_FLOAT pos;
    float extent;
    float origin;
    int32_t max;
    listBoxDef_t *listPtr = Item_GetListBoxDef(item);

    if (!listPtr) {
        return 0;
    }

    max = Item_ListBox_MaxScroll(item);
    if (item->window.flags & WINDOW_HORIZONTAL) {
        extent = item->window.rect.w;
        origin = item->window.rect.x;
    } else {
        extent = item->window.rect.h;
        origin = item->window.rect.y;
    }

    /* The original FIDIV leaves this quotient in the x87 stack through the
     * following FILD/FMUL; there is no binary32 spill before conversion. */
    if (max > 0) {
        pos = ((WIDE_FLOAT)extent - (WIDE_FLOAT)(SCROLLBAR_SIZE * 2) - 2.0L - (WIDE_FLOAT)SCROLLBAR_SIZE) / (WIDE_FLOAT)max;
    } else {
        pos = 0.0L;
    }

    return coduo_fp_to_i32_extended((WIDE_FLOAT)listPtr->startPos * pos + (WIDE_FLOAT)origin + (WIDE_FLOAT)(SCROLLBAR_SIZE + 1));
}

int32_t Item_ListBox_ThumbDrawPosition(itemDef_t *item)
{
    int32_t min, max;
    WIDE_FLOAT edge;

    if (captureItem == item) {
        if (item->window.flags & WINDOW_HORIZONTAL) {
            edge = (WIDE_FLOAT)item->window.rect.x + (WIDE_FLOAT)(SCROLLBAR_SIZE + 1);
            min = coduo_fp_to_i32_extended(edge);
            edge = ((WIDE_FLOAT)item->window.rect.w + (WIDE_FLOAT)item->window.rect.x) - (WIDE_FLOAT)(SCROLLBAR_SIZE * 2) - 1.0L;
            max = coduo_fp_to_i32_extended(edge);
            if (DC->cursorx >= coduo_int32_from_bits((uint32_t)min + LISTBOX_SCROLLBAR_HALF_PIXELS) &&
                DC->cursorx <= coduo_int32_from_bits((uint32_t)max + LISTBOX_SCROLLBAR_HALF_PIXELS)) {
                return coduo_int32_from_bits((uint32_t)DC->cursorx - LISTBOX_SCROLLBAR_HALF_PIXELS);
            } else {
                return Item_ListBox_ThumbPosition(item);
            }
        } else {
            edge = (WIDE_FLOAT)item->window.rect.y + (WIDE_FLOAT)(SCROLLBAR_SIZE + 1);
            min = coduo_fp_to_i32_extended(edge);
            edge = ((WIDE_FLOAT)item->window.rect.h + (WIDE_FLOAT)item->window.rect.y) - (WIDE_FLOAT)(SCROLLBAR_SIZE * 2) - 1.0L;
            max = coduo_fp_to_i32_extended(edge);
            if (DC->cursory >= coduo_int32_from_bits((uint32_t)min + LISTBOX_SCROLLBAR_HALF_PIXELS) &&
                DC->cursory <= coduo_int32_from_bits((uint32_t)max + LISTBOX_SCROLLBAR_HALF_PIXELS)) {
                return coduo_int32_from_bits((uint32_t)DC->cursory - LISTBOX_SCROLLBAR_HALF_PIXELS);
            } else {
                return Item_ListBox_ThumbPosition(item);
            }
        }
    } else {
        return Item_ListBox_ThumbPosition(item);
    }
}

int32_t Item_ListBox_OverLB(itemDef_t *item, float x, float y)
{
    rectDef_t r;
    listBoxDef_t *listPtr;
    float thumbstart;

    (void)DC->feederCount(item->special);
    listPtr = Item_GetListBoxDef(item);
    if (!listPtr) {
        return 0;
    }

    if (item->window.flags & WINDOW_HORIZONTAL) {
        r.x = item->window.rect.x;
        /* 0x30052f41..0x30052f53: the extent sum stays wide through the
         * SCROLLBAR_SIZE subtraction; only the region edge is stored. */
        r.y = (float)((WIDE_FLOAT)item->window.rect.h + item->window.rect.y - SCROLLBAR_SIZE);
        r.h = r.w = SCROLLBAR_SIZE;
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_LEFTARROW;
        }
        r.x = (float)((WIDE_FLOAT)item->window.rect.w + item->window.rect.x - SCROLLBAR_SIZE);
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_RIGHTARROW;
        }
        thumbstart = (float)Item_ListBox_ThumbPosition(item);
        r.x = thumbstart;
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_THUMB;
        }
        r.x = item->window.rect.x + SCROLLBAR_SIZE;
        r.w = thumbstart - r.x;
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_PGUP;
        }
        r.x = thumbstart + SCROLLBAR_SIZE;
        /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
        r.w = item->window.rect.x + item->window.rect.w - SCROLLBAR_SIZE - r.x;
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_PGDN;
        }
    } else {
        /* 0x30053001..0x30053013: as for the horizontal arrows. */
        r.x = (float)((WIDE_FLOAT)item->window.rect.w + item->window.rect.x - SCROLLBAR_SIZE);
        r.y = item->window.rect.y;
        r.h = r.w = SCROLLBAR_SIZE;
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_LEFTARROW;
        }
        r.y = (float)((WIDE_FLOAT)item->window.rect.y + item->window.rect.h - SCROLLBAR_SIZE);
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_RIGHTARROW;
        }
        thumbstart = (float)Item_ListBox_ThumbPosition(item);
        r.y = thumbstart;
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_THUMB;
        }
        r.y = item->window.rect.y + SCROLLBAR_SIZE;
        r.h = thumbstart - r.y;
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_PGUP;
        }
        r.y = thumbstart + SCROLLBAR_SIZE;
        /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
        r.h = item->window.rect.y + item->window.rect.h - SCROLLBAR_SIZE - r.y;
        if (Rect_ContainsPoint(&r, x, y)) {
            return WINDOW_LB_PGDN;
        }
    }
    return 0;
}

void Item_ListBox_MouseEnter(itemDef_t *item, float x, float y)
{
    rectDef_t r;
    listBoxDef_t *listPtr = Item_GetListBoxDef(item);

    if (!listPtr) {
        return;
    }

    item->window.flags &= ~WINDOW_LB_REGION_MASK;
    item->window.flags |= Item_ListBox_OverLB(item, x, y);
    memcpy(&r.x, &item->window.rect.x, sizeof(r.x));
    memcpy(&r.y, &item->window.rect.y, sizeof(r.y));

    if (item->window.flags & WINDOW_HORIZONTAL) {
        if (!(item->window.flags & WINDOW_LB_REGION_MASK)) {
            if (listPtr->elementStyle == LISTBOX_ELEMENT_IMAGE) {
                r.w = (float)((WIDE_FLOAT)item->window.rect.w - (WIDE_FLOAT)listPtr->drawPadding);
                r.h = (float)((WIDE_FLOAT)item->window.rect.h - (WIDE_FLOAT)SCROLLBAR_SIZE);
                if (Rect_ContainsPoint(&r, x, y)) {
                    listPtr->cursorPos = coduo_int32_from_bits(
                        (uint32_t)coduo_fp_to_i32_extended(((WIDE_FLOAT)x - item->window.rect.x) / listPtr->elementWidth) +
                        (uint32_t)listPtr->startPos);
                    if (listPtr->cursorPos >= listPtr->endPos) {
                        listPtr->cursorPos = listPtr->endPos;
                    }
                }
            }
        }
    } else if (!(item->window.flags & WINDOW_LB_REGION_MASK)) {
        r.w = (float)((WIDE_FLOAT)item->window.rect.w - (WIDE_FLOAT)SCROLLBAR_SIZE);
        r.h = (float)((WIDE_FLOAT)item->window.rect.h - (WIDE_FLOAT)listPtr->drawPadding);
        if (Rect_ContainsPoint(&r, x, y)) {
            listPtr->cursorPos = coduo_int32_from_bits(
                (uint32_t)coduo_fp_to_i32_extended((((WIDE_FLOAT)y - 2.0L) - item->window.rect.y) / listPtr->elementHeight) +
                (uint32_t)listPtr->startPos);
            if (listPtr->cursorPos > listPtr->endPos) {
                listPtr->cursorPos = listPtr->endPos;
            }
        }
    }
}
