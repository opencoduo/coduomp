#include "ui_runtime.h"

#include "compat/coduo_int32_bits.h"
#include "ui_menu_globals.h"

#include <stddef.h>
#include <stdint.h>

extern displayContextDef_t *DC;

/*
 * This complete content-cache/query cluster is instruction-identical between
 * the original Windows client modules after rebasing image-local globals and
 * calls:
 *
 *                                   cgame       UI
 * Window_CacheContents              0x3005b330  0x4001d050
 * Item_CacheContents                0x3005b360  0x4001d080
 * Menu_CacheContents                0x3005b390  0x4001d0b0
 * Display_CacheAll                  0x3005b420  0x4001d140
 * Menu_OverActiveItem               0x3005b450  0x4001d170
 *
 * WINDOW_MOUSE_ACTIVE names the exact 0x00100004 mask tested by both copies.
 */
void Window_CacheContents(windowDef_t *window)
{
    if (window) {
        if (window->cinematicName) {
            int32_t cin = DC->playCinematic(window->cinematicName, 0, 0, 0, 0);
            DC->stopCinematic(cin);
        }
    }
}

void Item_CacheContents(itemDef_t *item)
{
    if (item) {
        Window_CacheContents(&item->window);
    }
}

void Menu_CacheContents(menuDef_t *menu)
{
    if (menu) {
        int32_t i;

        Window_CacheContents(&menu->window);
        for (i = 0; i < menu->itemCount; i++) {
            Item_CacheContents(menu->items[i]);
        }
    }
}

void Display_CacheAll(void)
{
    int32_t i;

    for (i = 0; i < menuCount; i++) {
        Menu_CacheContents(&Menus[i]);
    }
}

qboolean Menu_OverActiveItem(menuDef_t *menu, float x, float y)
{
    if (menu && menu->window.flags & WINDOW_MOUSE_ACTIVE) {
        if (Rect_ContainsPoint(&menu->window.rect, x, y)) {
            int32_t i;

            for (i = 0; i < menu->itemCount; i++) {
                if (!(menu->items[i]->window.flags & WINDOW_MOUSE_ACTIVE)) {
                    continue;
                }

                if (menu->items[i]->window.flags & WINDOW_DECORATION) {
                    continue;
                }

                if (Rect_ContainsPoint(&menu->items[i]->window.rect, x, y)) {
                    itemDef_t *overItem = menu->items[i];

                    if (overItem->type == ITEM_TYPE_TEXT && overItem->text) {
                        if (Rect_ContainsPoint(Item_CorrectedTextRect(overItem), x, y)) {
                            return qtrue;
                        } else {
                            continue;
                        }
                    } else {
                        return qtrue;
                    }
                }
            }
        }
    }
    return qfalse;
}
