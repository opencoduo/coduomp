#include "ui_runtime.h"

#include "ui_parse.h"

#include <string.h>

enum { UI_SCRIPT_COLOR_FIELD_COMPARE_LIMIT = 99999 };

/*
 * Complete visual-property menu-command cluster.  The authoritative Windows
 * cgame/UI bodies are instruction-identical after rebasing module-local
 * strings, calls, and the display-context global:
 *
 *                                  cgame       UI
 * Script_SetColor                  0x300513f0  0x40012f10
 * Script_SetAsset                  0x300514c0  0x40012fe0
 * Script_SetBackground             0x300514e0  0x40013000
 * Script_SetTeamColor              0x30051590  0x400130b0
 * Script_SetItemColor              0x300515e0  0x40013100
 *
 * Both supporting Mac modules export all five canonical Script_* names.  In
 * particular, Script_SetAsset is not an Item_HandleSetAsset function in the
 * UI module: both Mac symbol tables name it Script_SetAsset, both Windows
 * command tables point directly at the body, and both Windows bodies merely
 * return with String_Parse's otherwise ignored value still in EAX.
 */

void Script_SetColor(itemDef_t *item, char **args)
{
    const char *name;
    int32_t i;
    vec4_t *out;

    if (String_Parse(args, &name) && name) {
        out = NULL;
        if (Q_stricmpn("backcolor", name, UI_SCRIPT_COLOR_FIELD_COMPARE_LIMIT) == 0) {
            out = &item->window.backColor;
            item->window.flags |= WINDOW_BACKCOLOR_SET;
        } else if (Q_stricmpn("forecolor", name, UI_SCRIPT_COLOR_FIELD_COMPARE_LIMIT) == 0) {
            out = &item->window.foreColor;
            item->window.flags |= WINDOW_FORECOLORSET;
        } else if (Q_stricmpn("bordercolor", name, UI_SCRIPT_COLOR_FIELD_COMPARE_LIMIT) == 0) {
            out = &item->window.borderColor;
        }

        if (out) {
            for (i = 0; i < 4; i++) {
                if (!Float_Parse(args, &(*out)[i])) {
                    return;
                }
            }
        }
    }
}

void Script_SetAsset(itemDef_t *item, char **arguments)
{
    const char *discardedAsset;

    (void)item;
    (void)String_Parse(arguments, &discardedAsset);
}

void Script_SetBackground(itemDef_t *item, char **arguments)
{
    const char *background;

    if (!String_Parse(arguments, &background)) {
        return;
    }
    item->window.background =
        DC->registerShaderNoMip(background, item->loadMode);
}

void Script_SetTeamColor(itemDef_t *item, char **args)
{
    (void)args;
    if (DC->getTeamColor) {
        /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
        vec4_t color = { 0.0f, 0.0f, 0.0f, 0.0f };

        DC->getTeamColor(color);
        item->window.backColor[0] = color[0];
        memcpy(&item->window.backColor[1], &color[1], 3u * sizeof(color[0]));
    }
}

void Script_SetItemColor(itemDef_t *item, char **args)
{
    const char *itemname;
    const char *name;
    vec4_t color;
    int32_t i;
    vec4_t *out;

    if (String_Parse(args, &itemname) && String_Parse(args, &name)) {
        itemDef_t *item2;
        int32_t j;
        int32_t count = Menu_ItemsMatchingGroup(item->parent, itemname);

        if (!Color_Parse(args, color)) {
            return;
        }

        for (j = 0; j < count; j++) {
            item2 = Menu_GetMatchingItemByNumber(item->parent, itemname, j);
            if (item2 != NULL && name) {
                out = NULL;
                if (Q_stricmpn("backcolor", name, UI_SCRIPT_COLOR_FIELD_COMPARE_LIMIT) == 0) {
                    out = &item2->window.backColor;
                } else if (Q_stricmpn("forecolor", name, UI_SCRIPT_COLOR_FIELD_COMPARE_LIMIT) == 0) {
                    out = &item2->window.foreColor;
                    item2->window.flags |= WINDOW_FORECOLORSET;
                } else if (Q_stricmpn("bordercolor", name, UI_SCRIPT_COLOR_FIELD_COMPARE_LIMIT) == 0) {
                    out = &item2->window.borderColor;
                }

                if (out) {
                    for (i = 0; i < 4; i++) {
                        (*out)[i] = color[i];
                    }
                }
            }
        }
    }
}
