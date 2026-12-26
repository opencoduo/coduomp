#include "ui_runtime.h"
#include "compat/coduo_int32_bits.h"
#include "ui_parse.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

extern displayContextDef_t *DC;
extern itemDef_t *captureItem;
extern int32_t g_waitingForKey;
extern int32_t g_editingField;

/*
 * The authoritative Windows cgame/UI bodies are instruction-identical after
 * rebasing their module-local calls and display-context global:
 *
 *                              cgame       UI
 * Menu_ClearFocus              0x300510a0  0x40012bc0
 * Script_SetFocus              0x300521b0  0x40013d00
 * Item_SetFocus                0x30052920  0x40014470
 * Menu_GetItemUnderCursor      0x300533d0  0x40014f20
 * Item_SetMouseOver            0x30053440  0x40014f90
 * Item_MouseEnter              0x30053260  0x40014db0
 * Item_MouseLeave              0x30053390  0x40014ee0
 * Menu_SetPrevCursorItem       0x30054ac0  0x40016620
 * Menu_SetNextCursorItem       0x30054ba0  0x40016700
 * Menu_HandleMouseMove         0x30058a10  0x4001a580
 *
 * Both Mac modules retain Menu_ClearFocus and Item_SetMouseOver.  The latter
 * resolves cgame's reconstruction-local Window_SetFlag1 spelling: the original
 * interface takes an itemDef_t, whose leading window owns the +0x48 flag word.
 * The exact PE32 pair and UI interface resolve Menu_GetItemUnderCursor.
 */

itemDef_t *Menu_ClearFocus(menuDef_t *menu)
{
    int32_t i;
    itemDef_t *ret = NULL;

    if (menu == NULL) {
        return NULL;
    }

    for (i = 0; i < menu->itemCount; i++) {
        if (menu->items[i]->window.flags & WINDOW_HASFOCUS) {
            ret = menu->items[i];
        }
        menu->items[i]->window.flags &= ~WINDOW_HASFOCUS;
        if (menu->items[i]->leaveFocus) {
            Item_RunScript(menu->items[i], menu->items[i]->leaveFocus);
        }
    }

    return ret;
}

void Script_SetFocus(itemDef_t *item, char **args)
{
    const char *name;
    itemDef_t *focusItem;

    if (String_Parse(args, &name)) {
        focusItem = Menu_FindItemByName(item->parent, name);
        if (focusItem && !(focusItem->window.flags & WINDOW_DECORATION) && !(focusItem->window.flags & WINDOW_HASFOCUS)) {
            Menu_ClearFocus(item->parent);
            focusItem->window.flags |= WINDOW_HASFOCUS;
            if (focusItem->onFocus) {
                Item_RunScript(focusItem, focusItem->onFocus);
            }
            if (DC->itemFocusSound) {
                DC->startLocalSound(DC->itemFocusSound);
            }
        }
    }
}

qboolean Item_SetFocus(itemDef_t *item, float x, float y)
{
    int32_t i;
    itemDef_t *oldFocus;
    /* Both originals snapshot the default sound before even testing item. */
    const char *sfx = DC->itemFocusSound;
    qboolean playSound = qfalse;
    menuDef_t *parent;
    const char *onFocus;

    if (item == NULL || item->window.flags & WINDOW_DECORATION || item->window.flags & WINDOW_HASFOCUS || !(item->window.flags & WINDOW_VISIBLE)) {
        return qfalse;
    }

    /* This parent read precedes both cvar callbacks in the original bodies. */
    parent = item->parent;

    if (item->cvarFlags & ITEM_CVAR_ENABLE_MASK && !Item_EnableShowViaCvar(item, ITEM_CVAR_ENABLE)) {
        return qfalse;
    }

    if (item->cvarFlags & ITEM_CVAR_SHOW_MASK && !Item_EnableShowViaCvar(item, ITEM_CVAR_SHOW)) {
        return qfalse;
    }

    oldFocus = Menu_ClearFocus(parent);

    if (item->type == ITEM_TYPE_TEXT) {
        rectDef_t r;

        /* The originals copy x/w/h as integer words and evaluate only the y
         * subtraction in x87, preserving their binary32 payload behavior. */
        memcpy(&r.x, &item->textRect.x, sizeof(r.x));
        r.y = item->textRect.y - item->textRect.h;
        memcpy(&r.w, &item->textRect.w, sizeof(r.w));
        memcpy(&r.h, &item->textRect.h, sizeof(r.h));
        if (Rect_ContainsPoint(&r, x, y)) {
            item->window.flags |= WINDOW_HASFOCUS;
            if (item->focusSound) {
                sfx = item->focusSound;
            }
            playSound = qtrue;
        } else {
            if (oldFocus) {
                /* Both original bodies fetch the script before publishing the
                 * restored focus flag. */
                onFocus = oldFocus->onFocus;
                oldFocus->window.flags |= WINDOW_HASFOCUS;
                if (onFocus) {
                    Item_RunScript(oldFocus, onFocus);
                }
            }
        }
    } else {
        onFocus = item->onFocus;
        item->window.flags |= WINDOW_HASFOCUS;
        if (onFocus) {
            Item_RunScript(item, onFocus);
        }
        if (item->focusSound) {
            sfx = item->focusSound;
        }
        playSound = qtrue;
    }

    if (playSound && sfx) {
        DC->startLocalSound(sfx);
    }

    for (i = 0; i < parent->itemCount; i++) {
        if (parent->items[i] == item) {
            parent->cursorItem = i;
            break;
        }
    }

    return qtrue;
}

itemDef_t *Menu_GetItemUnderCursor(menuDef_t *menu, float x, float y)
{
    const int32_t itemCount = menu->itemCount;
    int32_t index;

    for (index = 0; index < itemCount; ++index) {
        itemDef_t *item = menu->items[index];

        /* Positive ordered comparisons preserve the paired x87 NaN rejection.
         * 0x300533f7..0x3005341b: the far edges stay wide into FCOMP. */
        if (item != NULL && x >= item->window.rect.x &&
            (WIDE_FLOAT)x <= (WIDE_FLOAT)item->window.rect.x + item->window.rect.w &&
            y >= item->window.rect.y &&
            (WIDE_FLOAT)y <= (WIDE_FLOAT)item->window.rect.y + item->window.rect.h) {
            return item;
        }
    }
    return NULL;
}

void Item_SetMouseOver(itemDef_t *item, qboolean mouseOver)
{
    if (item == NULL) {
        return;
    }
    if (mouseOver) {
        item->window.flags |= WINDOW_MOUSEOVER;
    } else {
        item->window.flags &= ~WINDOW_MOUSEOVER;
    }
}

void Item_MouseEnter(itemDef_t *item, float x, float y)
{
    rectDef_t r;
    uint32_t flags;

    if (item) {
        /* Both PE32 bodies copy the unchanged lanes as words and perform only the
         * baseline-minus-height operation in x87. */
        memcpy(&r, &item->textRect, sizeof(r));
        r.y = r.y - r.h;

        if (item->cvarFlags & ITEM_CVAR_ENABLE_MASK && !Item_EnableShowViaCvar(item, ITEM_CVAR_ENABLE)) {
            return;
        }

        if (item->cvarFlags & ITEM_CVAR_SHOW_MASK && !Item_EnableShowViaCvar(item, ITEM_CVAR_SHOW)) {
            return;
        }

        /* The original bodies snapshot flags before the hit test result branches. */
        flags = (uint32_t)item->window.flags;
        if (Rect_ContainsPoint(&r, x, y)) {
            if (!(flags & WINDOW_MOUSEOVERTEXT)) {
                Item_RunScript(item, item->mouseEnterText);
                item->window.flags = (int32_t)((uint32_t)item->window.flags | WINDOW_MOUSEOVERTEXT);
            }
            if (!(item->window.flags & WINDOW_MOUSEOVER)) {
                Item_RunScript(item, item->mouseEnter);
                item->window.flags = (int32_t)((uint32_t)item->window.flags | WINDOW_MOUSEOVER);
            }
        } else {
            if (flags & WINDOW_MOUSEOVERTEXT) {
                Item_RunScript(item, item->mouseExitText);
                item->window.flags = (int32_t)((uint32_t)item->window.flags & ~WINDOW_MOUSEOVERTEXT);
            }
            if (!(item->window.flags & WINDOW_MOUSEOVER)) {
                Item_RunScript(item, item->mouseEnter);
                item->window.flags = (int32_t)((uint32_t)item->window.flags | WINDOW_MOUSEOVER);
            }

            if (item->type == ITEM_TYPE_LISTBOX) {
                Item_ListBox_MouseEnter(item, x, y);
            }
        }
    }
}

void Item_MouseLeave(itemDef_t *item)
{
    if (item == NULL) {
        return;
    }
    if ((item->window.flags & WINDOW_MOUSEOVERTEXT) != 0) {
        Item_RunScript(item, item->mouseExitText);
        item->window.flags &= ~WINDOW_MOUSEOVERTEXT;
    }
    Item_RunScript(item, item->mouseExit);
    item->window.flags &= ~(WINDOW_LB_LEFTARROW | WINDOW_LB_RIGHTARROW);
}

qboolean Menu_HandleMouseMove(menuDef_t *menu, float x, float y)
{
    int32_t i, pass;
    qboolean focusSet = qfalse;
    itemDef_t *overItem;
    itemDef_t *focusItem = NULL;

    if (menu == NULL) {
        return qfalse;
    }

    if (!(menu->window.flags & WINDOW_MOUSE_ACTIVE)) {
        return qfalse;
    }

    if (captureItem) {
        return qfalse;
    }

    if (g_waitingForKey || g_editingField) {
        return qfalse;
    }

    for (pass = 0; pass < 2; pass++) {
        for (i = coduo_int32_from_bits((uint32_t)menu->itemCount - 1u); i >= 0; i--) {
            if (!(menu->items[i]->window.flags & WINDOW_MOUSE_ACTIVE)) {
                continue;
            }

            if (menu->items[i]->cvarFlags & ITEM_CVAR_ENABLE_MASK && !Item_EnableShowViaCvar(menu->items[i], ITEM_CVAR_ENABLE)) {
                continue;
            }

            /* Each cvar callback can replace the menu slot. Both binaries
             * therefore re-read it before the next gate and after that gate. */
            if (menu->items[i]->cvarFlags & ITEM_CVAR_SHOW_MASK && !Item_EnableShowViaCvar(menu->items[i], ITEM_CVAR_SHOW)) {
                continue;
            }

            overItem = menu->items[i];
            if (overItem->window.flags & WINDOW_HASFOCUS && !focusItem) {
                focusItem = overItem;
            }

            if (Rect_ContainsPoint(&overItem->window.rect, x, y)) {
                if (pass == 1) {
                    if (overItem->type == ITEM_TYPE_TEXT && overItem->text) {
                        if (!Rect_ContainsPoint(Item_CorrectedTextRect(overItem), x, y)) {
                            continue;
                        }
                    }
                    if ((overItem->window.flags & WINDOW_VISIBLE) && !(overItem->window.flags & WINDOW_FADINGOUT)) {
                        Item_MouseEnter(overItem, x, y);

                        if (!focusSet) {
                            focusSet = Item_SetFocus(overItem, x, y);
                            if (focusSet) {
                                focusItem = overItem;
                            }
                        }
                    }
                }
            } else if (overItem->window.flags & WINDOW_MOUSEOVER) {
                Item_MouseLeave(overItem);
                Item_SetMouseOver(menu->items[i], qfalse);
            }
        }
    }

    if (!focusSet) {
        if (focusItem && !Rect_ContainsPoint(&focusItem->window.rect, x, y)) {
            Menu_ClearFocus(menu);
        }
        return qfalse;
    }
    return qtrue;
}

itemDef_t *Menu_SetPrevCursorItem(menuDef_t *menu)
{
    qboolean wrapped = qfalse;
    const int32_t oldCursor = menu->cursorItem;
    displayContextDef_t *display;
    itemDef_t *item;
    int32_t cursorY;
    int32_t cursorX;
    float mouseY;
    float mouseX;

    if (menu->cursorItem < 0) {
        menu->cursorItem = coduo_int32_from_bits((uint32_t)menu->itemCount - 1u);
        wrapped = qtrue;
    }

    while (menu->cursorItem > -1) {
        menu->cursorItem = coduo_int32_from_bits((uint32_t)menu->cursorItem - 1u);
        if (menu->cursorItem < 0 && !wrapped) {
            wrapped = qtrue;
            menu->cursorItem = coduo_int32_from_bits((uint32_t)menu->itemCount - 1u);
        }
        if (menu->cursorItem < 0) {
            break;
        }

        /* The paired bodies read y, the candidate, then x before focusing. */
        display = DC;
        cursorY = display->cursory;
        item = menu->items[menu->cursorItem];
        cursorX = display->cursorx;
        if (Item_SetFocus(item, (float)cursorX, (float)cursorY)) {
            item = menu->items[menu->cursorItem];
            mouseY = item->window.rect.y + 1.0f;
            mouseX = item->window.rect.x + 1.0f;
            Menu_HandleMouseMove(menu, mouseX, mouseY);
            /* The callback can mutate the menu, so the originals re-read both
             * cursorItem and the selected item for the return value. */
            return menu->items[menu->cursorItem];
        }
    }
    menu->cursorItem = oldCursor;
    return NULL;
}

itemDef_t *Menu_SetNextCursorItem(menuDef_t *menu)
{
    qboolean wrapped = qfalse;
    const int32_t oldCursor = menu->cursorItem;
    displayContextDef_t *display;
    itemDef_t *item;
    int32_t cursorY;
    int32_t cursorX;
    float mouseY;
    float mouseX;

    if (menu->cursorItem == -1) {
        menu->cursorItem = 0;
        wrapped = qtrue;
    }

    while (menu->cursorItem < menu->itemCount) {
        menu->cursorItem = coduo_int32_from_bits((uint32_t)menu->cursorItem + 1u);
        if (menu->cursorItem >= menu->itemCount) {
            if (wrapped) {
                if (oldCursor == -1) {
                    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
                    menu->cursorItem = oldCursor;
                    return NULL;
                }
                return menu->items[oldCursor];
            }
            wrapped = qtrue;
            menu->cursorItem = 0;
        }

        display = DC;
        cursorY = display->cursory;
        item = menu->items[menu->cursorItem];
        cursorX = display->cursorx;
        if (Item_SetFocus(item, (float)cursorX, (float)cursorY)) {
            item = menu->items[menu->cursorItem];
            mouseY = item->window.rect.y + 1.0f;
            mouseX = item->window.rect.x + 1.0f;
            Menu_HandleMouseMove(menu, mouseX, mouseY);
            return menu->items[menu->cursorItem];
        }
    }
    menu->cursorItem = oldCursor;
    return NULL;
}
