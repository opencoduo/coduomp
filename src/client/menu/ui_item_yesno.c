#include "ui_runtime.h"

#include "compat/coduo_native_x87.h"

#include <stddef.h>
#include <stdint.h>

enum {
    UI_YESNO_VALUE_GAP = 8,
    UI_YESNO_PULSE_PERIOD = 75
};

extern displayContextDef_t *DC;

void Item_Text_Paint(itemDef_t *item);

/*
 * The original Windows yes/no input and paint bodies are instruction twins:
 *
 *                                   cgame       UI
 * Item_YesNo_HandleKey              0x300539e0  0x40015540
 * Item_YesNo_Paint                  0x300563b0  0x40017f10
 */
qboolean Item_YesNo_HandleKey(itemDef_t *item, int32_t key)
{
    if (item == NULL) {
        return qfalse;
    }

    /* 0x30053a0b..0x30053a36: the far edges stay wide into FCOM, as in
     * Rect_ContainsPoint. */
    if (Rect_ContainsPoint(&item->window.rect, (float)DC->cursorx, (float)DC->cursory) && item->window.flags & WINDOW_HASFOCUS && item->cvar) {
        if (key == K_MOUSE1 || key == K_ENTER || key == K_MOUSE2 || key == K_MOUSE3) {
            DC->setCVar(item->cvar, va("%i", !DC->getCVarValue(item->cvar)));
            return qtrue;
        }
    }
    return qfalse;
}

void Item_YesNo_Paint(itemDef_t *item)
{
    vec4_t newColor, lowLight;
    float value;
    float fraction;
    float x;
    int32_t pulseStep;
    const char *text;
    menuDef_t *parent = item->parent;

    value = (item->cvar) ? DC->getCVarValue(item->cvar) : 0;

    if (item->window.flags & WINDOW_HASFOCUS) {
        lowLight[0] = parent->focusColor[0] * 0.8f;
        lowLight[1] = parent->focusColor[1] * 0.8f;
        lowLight[2] = parent->focusColor[2] * 0.8f;
        lowLight[3] = parent->focusColor[3] * 0.8f;
        pulseStep = DC->realTime / UI_YESNO_PULSE_PERIOD;
        fraction = (float)((coduo_x87_sinl((WIDE_FLOAT)pulseStep) + 1.0L) * 0.5L);
        LerpColor(newColor, parent->focusColor, lowLight, fraction);
    } else {
        newColor[0] = item->window.foreColor[0];
        newColor[1] = item->window.foreColor[1];
        newColor[2] = item->window.foreColor[2];
        newColor[3] = item->window.foreColor[3];
    }

    text = (value != 0) ? DC->getLocalizedString("EXE_YES") : DC->getLocalizedString("EXE_NO");
    if (item->text) {
        Item_Text_Paint(item);
        x = (float)((WIDE_FLOAT)item->textRect.w + (WIDE_FLOAT)item->textRect.x + UI_YESNO_VALUE_GAP);
        DC->drawText(x, item->textRect.y, item->font, item->textscale, newColor, text, 0, 0, item->textStyle);
    } else {
        DC->drawText(item->textRect.x, item->textRect.y, item->font, item->textscale, newColor, text, 0, 0, item->textStyle);
    }
}
