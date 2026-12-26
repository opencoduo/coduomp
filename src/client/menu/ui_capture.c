#include "ui_runtime.h"
#include "ui_menu_globals.h"
#include "ui_parse.h"
#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_int32_bits.h"

#include <stddef.h>
#include <stdint.h>

void Com_Printf(const char *format, ...);
qboolean Item_ListBox_HandleKey(itemDef_t *item, int32_t key,
                                qboolean force);
int32_t Item_Slider_OverSlider(itemDef_t *item, float x, float y);
qboolean Item_Slider_HandleKey(itemDef_t *item, int32_t key);
qboolean Item_YesNo_HandleKey(itemDef_t *item, int32_t key);
qboolean Item_Multi_HandleKey(itemDef_t *item, int32_t key);
qboolean Item_Bind_HandleKey(itemDef_t *item, int32_t key, qboolean down);

enum {
    CAPTURE_SCROLL_INITIAL_DELAY = 500,
    CAPTURE_SCROLL_ADJUST_DELAY = 150,
    CAPTURE_SCROLL_MINIMUM_DELAY = 20,
    CAPTURE_SCROLL_DELAY_STEP = 40,
    CAPTURE_SCROLL_TRACK_INSET = 17,
    CAPTURE_SCROLL_DOUBLE_THUMB = 32,
    CAPTURE_SCROLL_HALF_THUMB = 8,
    CAPTURE_SLIDER_TRACK_WIDTH = 96
};

/*
 * The retained Windows client functions below are instruction twins after
 * rebasing their module-local calls, globals, strings, and float constants:
 *
 *                              cgame       UI
 * Scroll_ListBox_AutoFunc      0x30054420  0x40015f80
 * Scroll_ListBox_ThumbFunc     0x30054490  0x40015ff0
 * Scroll_Slider_ThumbFunc      0x30054660  0x400161c0
 * Item_StartCapture            0x30054740  0x400162a0
 * Item_StopCapture             0x30054870  0x400163d0
 * Item_HandleKey               0x300549a0  0x40016500
 *
 * The corresponding Mac cgame and UI symbol banks independently retain the
 * same six names.  Each DLL owns separate capture globals, but the state and
 * operation graph are one common ui_shared subsystem.
 */

void Scroll_ListBox_AutoFunc(void *captureDataValue)
{
    scrollInfo_t *info = (scrollInfo_t *)captureDataValue;
    displayContextDef_t *context = DC;

    if (context->realTime > info->nextScrollTime) {
        Item_ListBox_HandleKey(info->item, info->scrollKey, qfalse);
        context = DC;
        info->nextScrollTime = coduo_int32_from_bits((uint32_t)context->realTime + (uint32_t)info->adjustValue);
    }
    if (context->realTime > info->nextAdjustTime) {
        info->nextAdjustTime = coduo_int32_from_bits((uint32_t)context->realTime + CAPTURE_SCROLL_ADJUST_DELAY);
        if (info->adjustValue > CAPTURE_SCROLL_MINIMUM_DELAY) {
            info->adjustValue = coduo_int32_from_bits((uint32_t)info->adjustValue - CAPTURE_SCROLL_DELAY_STEP);
        }
    }
}

void Scroll_ListBox_ThumbFunc(void *p)
{
    scrollInfo_t *si = (scrollInfo_t *)p;
    itemDef_t *item = si->item;
    int32_t pos, max;
    listBoxDef_t *listPtr;
    displayContextDef_t *context;
    float trackOrigin;
    float trackExtent;

    if (item->typeValidated != ITEM_TYPE_LISTBOX) {
        Com_Printf("^1Menu Error: Expecting type: ITEM_TYPE_LISTBOX\n");
        return;
    }
    listPtr = (listBoxDef_t *)item->typeData;
    if (!listPtr) {
        return;
    }

    if ((uint32_t)item->window.flags & WINDOW_HORIZONTAL) {
        context = DC;
        if ((double)context->cursorx == (double)si->xStart) {
            return;
        }
        trackOrigin = item->window.rect.x + CAPTURE_SCROLL_TRACK_INSET;
        /* 0x300544ec..0x300544fb: both subtractions stay on the x87 stack
         * until the binary32 store. */
        trackExtent = (float)((double)item->window.rect.w - CAPTURE_SCROLL_DOUBLE_THUMB - 2.0f);
        max = Item_ListBox_MaxScroll(item);
        context = DC;
        pos = coduo_fp_to_i32_extended(((((double)context->cursorx - trackOrigin) - CAPTURE_SCROLL_HALF_THUMB) * (double)max) / ((double)trackExtent - SCROLLBAR_SIZE));
        if (pos < 0) {
            pos = 0;
        } else if (pos > max) {
            pos = max;
        }
        listPtr->startPos = pos;
        si->xStart = (float)context->cursorx;
    } else {
        context = DC;
        if ((double)context->cursory != (double)si->yStart) {
            trackOrigin = item->window.rect.y + CAPTURE_SCROLL_TRACK_INSET;
            /* 0x3005459a..0x300545a9: as for the horizontal extent. */
            trackExtent = (float)((double)item->window.rect.h - CAPTURE_SCROLL_DOUBLE_THUMB - 2.0f);
            max = Item_ListBox_MaxScroll(item);
            context = DC;
            pos = coduo_fp_to_i32_extended(((((double)context->cursory - trackOrigin) - CAPTURE_SCROLL_HALF_THUMB) * (double)max) / ((double)trackExtent - SCROLLBAR_SIZE));
            if (pos < 0) {
                pos = 0;
            } else if (pos > max) {
                pos = max;
            }
            listPtr->startPos = pos;
            si->yStart = (float)context->cursory;
        }
    }

    if (context->realTime > si->nextScrollTime) {
        Item_ListBox_HandleKey(si->item, si->scrollKey, qfalse);
        context = DC;
        si->nextScrollTime = coduo_int32_from_bits((uint32_t)context->realTime + (uint32_t)si->adjustValue);
    }
    if (context->realTime > si->nextAdjustTime) {
        si->nextAdjustTime = coduo_int32_from_bits((uint32_t)context->realTime + CAPTURE_SCROLL_ADJUST_DELAY);
        if (si->adjustValue > CAPTURE_SCROLL_MINIMUM_DELAY) {
            si->adjustValue = coduo_int32_from_bits((uint32_t)si->adjustValue - CAPTURE_SCROLL_DELAY_STEP);
        }
    }
}

void Scroll_Slider_ThumbFunc(void *p)
{
    scrollInfo_t *si = (scrollInfo_t *)p;
    itemDef_t *item = si->item;
    editFieldDef_t *editDef = Item_GetEditFieldDef(item);
    double origin;
    double cursor;
    double value;
    float upper;
    displayContextDef_t *context;

    if (!editDef) {
        return;
    }

    if (item->text) {
        origin = (double)item->textRect.x + item->textRect.w + 8.0;
    } else {
        origin = item->window.rect.x;
    }

    context = DC;
    cursor = context->cursorx;
    if (cursor < origin) {
        cursor = origin;
    } else {
        /* Both PE bodies round the upper endpoint to binary32 before the
         * comparison, even though origin remains in the PC=53 x87 domain. */
        upper = (float)(origin + CAPTURE_SLIDER_TRACK_WIDTH);
        if (cursor > upper) {
            cursor = upper;
        }
    }
    value = (double)editDef->minVal + ((cursor - origin) * (double)(1.0f / 96.0f)) * ((double)editDef->maxVal - editDef->minVal);
    context->setCVar(item->cvar, va("%f", value));
}

void Item_StartCapture(itemDef_t *item, int32_t key)
{
    int32_t flags;
    displayContextDef_t *context;

    switch (item->type) {
    case ITEM_TYPE_LISTBOX:
        context = DC;
        flags = Item_ListBox_OverLB(item, (float)context->cursorx, (float)context->cursory);
        if (flags & (WINDOW_LB_LEFTARROW | WINDOW_LB_RIGHTARROW)) {
            context = DC;
            scrollInfo.nextScrollTime = coduo_int32_from_bits((uint32_t)context->realTime + CAPTURE_SCROLL_INITIAL_DELAY);
            scrollInfo.nextAdjustTime = coduo_int32_from_bits((uint32_t)context->realTime + CAPTURE_SCROLL_ADJUST_DELAY);
            scrollInfo.adjustValue = CAPTURE_SCROLL_INITIAL_DELAY;
            scrollInfo.scrollKey = key;
            scrollInfo.scrollDir = (flags & WINDOW_LB_LEFTARROW) ? qtrue : qfalse;
            scrollInfo.item = item;
            captureData = &scrollInfo;
            captureFunc = Scroll_ListBox_AutoFunc;
            captureItem = item;
        } else if (flags & WINDOW_LB_THUMB) {
            context = DC;
            scrollInfo.scrollKey = key;
            scrollInfo.item = item;
            scrollInfo.xStart = (float)context->cursorx;
            scrollInfo.yStart = (float)context->cursory;
            captureData = &scrollInfo;
            captureFunc = Scroll_ListBox_ThumbFunc;
            captureItem = item;
        }
        break;
    case ITEM_TYPE_SLIDER:
        context = DC;
        flags = Item_Slider_OverSlider(item, (float)context->cursorx, (float)context->cursory);
        if (flags & WINDOW_LB_THUMB) {
            context = DC;
            scrollInfo.scrollKey = key;
            scrollInfo.item = item;
            scrollInfo.xStart = (float)context->cursorx;
            scrollInfo.yStart = (float)context->cursory;
            captureData = &scrollInfo;
            captureFunc = Scroll_Slider_ThumbFunc;
            captureItem = item;
        }
        break;
    }
}

void Item_StopCapture(void)
{
}

qboolean Item_HandleKey(itemDef_t *item, int32_t key, qboolean down)
{
    if (captureItem) {
        Item_StopCapture();
        captureItem = NULL;
        captureFunc = NULL;
        captureData = NULL;
    } else {
        if (down && (key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3)) {
            Item_StartCapture(item, key);
        }
    }

    if (!down) {
        return qfalse;
    }

    switch (item->type) {
    case ITEM_TYPE_BUTTON:
        return qfalse;
    case ITEM_TYPE_RADIOBUTTON:
        return qfalse;
    case ITEM_TYPE_CHECKBOX:
        return qfalse;
    case ITEM_TYPE_EDITFIELD:
    case ITEM_TYPE_NUMERICFIELD:
    case ITEM_TYPE_UPREDITFIELD:
        return qfalse;
    case ITEM_TYPE_COMBO:
        return qfalse;
    case ITEM_TYPE_LISTBOX:
        return Item_ListBox_HandleKey(item, key, qfalse);
    case ITEM_TYPE_YESNO:
        return Item_YesNo_HandleKey(item, key);
    case ITEM_TYPE_MULTI:
        return Item_Multi_HandleKey(item, key);
    case ITEM_TYPE_OWNERDRAW:
        return Item_OwnerDraw_HandleKey(item, key);
    case ITEM_TYPE_BIND:
        return Item_Bind_HandleKey(item, key, down);
    case ITEM_TYPE_SLIDER:
        return Item_Slider_HandleKey(item, key);
    default:
        return qfalse;
    }
}
