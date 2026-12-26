#include "ui_runtime.h"
#include "ui_menu_globals.h"
#include "ui_parse.h"
#include "compat/coduo_int32_bits.h"

#include <stddef.h>
#include <stdint.h>

qboolean Item_Bind_HandleKey(itemDef_t *item, int32_t key, qboolean down);
qboolean Item_TextField_HandleKey(itemDef_t *item, int32_t key);
qboolean Menu_OverActiveItem(menuDef_t *menu, float x, float y);
/*
 * The authoritative Windows cgame/UI bodies are instruction twins after
 * rebasing their calls, globals, strings, and switch-table addresses:
 *
 *                          cgame       UI
 * Menus_HandleOOBClick     0x30054ec0  0x40016a20
 * Menu_HandleKey           0x300550a0  0x40016c00
 *
 * Each pair also has the same byte extent (0x155 and 0x440 respectively), and
 * the supporting Mac modules retain both exact source names.
 */

void Menus_HandleOOBClick(menuDef_t *menu, int32_t key, qboolean down)
{
    displayContextDef_t *display;
    uint32_t lastIndexBits;
    uint32_t indexBits;

    if (menu == NULL) {
        return;
    }
    if (down && ((uint32_t)menu->window.flags & WINDOW_OOB_CLICK)) {
        Menu_RunCloseScript(menu);
        menu->window.flags &= ~(int32_t)(WINDOW_HASFOCUS | WINDOW_VISIBLE);
    }

    /* Close scripts can mutate either the display context or open-menu stack.
     * Preserve the original snapshot/reload points around those callbacks. */
    display = DC;
    lastIndexBits = (uint32_t)openMenuCount - 1u;
    indexBits = lastIndexBits;
    while (coduo_int32_from_bits(indexBits) >= 0) {
        int32_t cursorY = display->cursory;
        menuDef_t *candidate = menuStack[indexBits];
        int32_t cursorX = display->cursorx;

        if (Menu_OverActiveItem(candidate, (float)cursorX, (float)cursorY)) {
            uint32_t clearIndexBits = lastIndexBits;

            while (coduo_int32_from_bits(clearIndexBits) >= 0) {
                menuStack[clearIndexBits]->window.flags &= ~(int32_t)WINDOW_HASFOCUS;
                clearIndexBits -= 1u;
            }
            menuStack[indexBits]->window.flags |= (int32_t)(WINDOW_HASFOCUS | WINDOW_VISIBLE);

            cursorY = display->cursory;
            cursorX = display->cursorx;
            Display_MouseMove(NULL, cursorX, cursorY);
            {
                displayContextDef_t *movementDisplay = DC;
                int32_t movementY = movementDisplay->cursory;
                menuDef_t *movementMenu = menuStack[indexBits];
                int32_t movementX = movementDisplay->cursorx;

                Menu_HandleMouseMove(movementMenu, (float)movementX, (float)movementY);
            }
            Menu_HandleKey(menuStack[indexBits], key, down);
            display = DC;
            break;
        }
        indexBits -= 1u;
    }

    if (Menus_VisibleCount() == 0) {
        ui_pause_t pause = display->pause;

        if (pause) {
            pause(qfalse);
        }
    }
    Display_CloseCinematics();
}

void Menu_HandleKey(menuDef_t *menu, int32_t key, qboolean down)
{
    itemDef_t *item = NULL;
    int32_t remaining;
    itemDef_t **itemSlot;

    Menu_HandleMouseMove(menu, (float)DC->cursorx, (float)DC->cursory);

    if (g_waitingForKey && down) {
        Item_Bind_HandleKey(g_bindItem, key, down);
        return;
    }

    if (g_editingField && down) {
        if (!Item_TextField_HandleKey(g_editItem, key)) {
            g_editingField = qfalse;
            g_editItem = NULL;
            return;
        } else if (key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3) {
            g_editingField = qfalse;
            g_editItem = NULL;
            Display_MouseMove(NULL, DC->cursorx, DC->cursory);
        } else {
            return;
        }
    }

    if (menu == NULL) {
        return;
    }

    if (down && !(menu->window.flags & WINDOW_MODAL) && !Rect_ContainsPoint(&menu->window.rect, (float)DC->cursorx, (float)DC->cursory)) {
        if (!inHandleKey && (key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3)) {
            inHandleKey = qtrue;
            Menus_HandleOOBClick(menu, key, down);
            inHandleKey = qfalse;
            return;
        }
    }

    for (remaining = menu->itemCount, itemSlot = &menu->items[0]; remaining > 0; remaining = coduo_int32_from_bits((uint32_t)remaining - 1u), itemSlot++) {
        if ((*itemSlot)->window.flags & WINDOW_HASFOCUS) {
            item = *itemSlot;
        }
    }

    if (item != NULL) {
        if (Item_HandleKey(item, key, down)) {
            Item_RunScript(item, item->action);
            return;
        }
    }

    if (!down) {
        return;
    }

    if (key > 0 && key <= MAX_KEYS - 1 && menu->onKey[key]) {
        /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
        itemDef_t it = {0};

        it.parent = menu;
        Item_RunScript(&it, menu->onKey[key]);
        return;
    }
    if (menu->onKey[MAX_KEYS - 1]) {
        /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
        itemDef_t it = {0};

        it.parent = menu;
        Item_RunScript(&it, menu->onKey[MAX_KEYS - 1]);
    }

    switch (key) {
    case K_F11:
        if (DC->getCVarValue("developer")) {
            debugMode ^= 1;
        }
        break;

    case K_F12:
        if (DC->getCVarValue("developer")) {
            DC->executeText(EXEC_APPEND, "screenshot\n");
        }
        break;

    case K_KP_UPARROW:
    case K_UPARROW:
    case K_LEFTARROW:
    case K_MWHEELUP:
        Menu_SetPrevCursorItem(menu);
        break;

    case K_ESCAPE:
        if (!g_waitingForKey && menu->onESC) {
            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            itemDef_t it = {0};

            it.parent = menu;
            Item_RunScript(&it, menu->onESC);
        }
        break;

    case K_TAB:
    case K_KP_DOWNARROW:
    case K_DOWNARROW:
    case K_RIGHTARROW:
    case K_MWHEELDOWN:
        Menu_SetNextCursorItem(menu);
        break;

    case K_MOUSE1:
    case K_MOUSE2:
        if (item) {
            if (item->type == ITEM_TYPE_TEXT) {
                if (Rect_ContainsPoint(Item_CorrectedTextRect(item), (float)DC->cursorx, (float)DC->cursory)) {
                    Item_Action(item);
                }
            } else if (item->type == ITEM_TYPE_EDITFIELD || item->type == ITEM_TYPE_NUMERICFIELD || item->type == ITEM_TYPE_UPREDITFIELD) {
                if (Rect_ContainsPoint(&item->window.rect, (float)DC->cursorx, (float)DC->cursory)) {
                    editFieldDef_t *editPtr = Item_GetEditFieldDef(item);
                    if (editPtr) {
                        editPtr->paintOffset = 0;
                    }
                    item->cursorPos = 0;
                    g_editingField = qtrue;
                    g_editItem = item;
                    DC->setOverstrikeMode(qtrue);
                }
            } else {
                if (Rect_ContainsPoint(&item->window.rect, (float)DC->cursorx, (float)DC->cursory)) {
                    Item_Action(item);
                }
            }
        }
        break;

    case K_KP_ENTER:
    case K_ENTER:
    case K_MOUSE3:
        if (item) {
            if (item->type == ITEM_TYPE_EDITFIELD || item->type == ITEM_TYPE_NUMERICFIELD || item->type == ITEM_TYPE_UPREDITFIELD) {
                item->cursorPos = 0;
                g_editingField = qtrue;
                g_editItem = item;
                DC->setOverstrikeMode(qtrue);
            } else {
                Item_Action(item);
            }
        }
        break;
    }
}
