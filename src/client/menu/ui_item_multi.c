#include "ui_runtime.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_native_x87.h"
#include "qcommon/q_string.h"

#include <stddef.h>
#include <stdint.h>

enum {
    UI_MULTI_COMPARE_LIMIT = 99999,
    UI_MULTI_VALUE_GAP = 8,
    UI_MULTI_PULSE_PERIOD = 75
};

extern displayContextDef_t *DC;

void Com_Printf(const char *format, ...);
void Item_Text_Paint(itemDef_t *item);

/*
 * Except for the explicitly marked compatibility behavior below, this complete
 * multi-item runtime is instruction-identical between the two original Windows
 * client modules after rebasing image-local strings, globals, and calls:
 *
 *                                   cgame       UI
 * Item_Multi_CountSettings          0x30053ac0  0x40015620
 * Item_Multi_FindCvarByValue        0x30053af0  0x40015650
 * Item_Multi_Setting                0x30053c00  0x40015760
 * Item_Multi_HandleKey              0x30053d10  0x40015870
 * Item_Multi_Paint                  0x30056560  0x400180c0
 */
int32_t Item_Multi_CountSettings(itemDef_t *item)
{
    multiDef_t *multiPtr = Item_GetMultiDef(item);

    if (multiPtr == NULL) {
        return 0;
    }
    return multiPtr->count;
}

int32_t Item_Multi_FindCvarByValue(itemDef_t *item)
{
    char buff[MAX_STRING_CHARS];
    float value = 0.0f;
    int32_t i;
    multiDef_t *multiPtr = Item_GetMultiDef(item);

    if (multiPtr) {
        if (multiPtr->strDef) {
            DC->getCVarString(item->cvar, buff, sizeof(buff));
        } else {
            value = DC->getCVarValue(item->cvar);
        }
        for (i = 0; i < multiPtr->count; i++) {
            if (multiPtr->strDef) {
                if (multiPtr->cvarStr[i] != NULL && Q_stricmpn(multiPtr->cvarStr[i], buff, UI_MULTI_COMPARE_LIMIT) == 0) {
                    return i;
                }
            } else {
                if (multiPtr->cvarValue[i] == value) {
                    return i;
                }
            }
        }
    }
    return 0;
}

const char *Item_Multi_Setting(itemDef_t *item)
{
    char buff[MAX_STRING_CHARS];
    float value = 0.0f;
    int32_t i;
    multiDef_t *multiPtr = Item_GetMultiDef(item);

    if (multiPtr) {
        if (multiPtr->strDef) {
            DC->getCVarString(item->cvar, buff, sizeof(buff));
        } else {
            value = DC->getCVarValue(item->cvar);
        }
        for (i = 0; i < multiPtr->count; i++) {
            if (multiPtr->strDef) {
                if (multiPtr->cvarStr[i] != NULL && Q_stricmpn(multiPtr->cvarStr[i], buff, UI_MULTI_COMPARE_LIMIT) == 0) {
                    return multiPtr->cvarList[i];
                }
            } else {
                if (multiPtr->cvarValue[i] == value) {
                    return multiPtr->cvarList[i];
                }
            }
        }
    }
    return "";
}

qboolean Item_Multi_HandleKey(itemDef_t *item, int32_t key)
{
    multiDef_t *multiPtr = Item_GetMultiDef(item);
    int32_t current;
    int32_t count;

    if (!multiPtr) {
        return qfalse;
    }
    /* 0x30053d4f..0x30053d7b: the far edges stay wide into FCOM. */
    if (!Rect_ContainsPoint(&item->window.rect, DC->cursorx, DC->cursory) || !(item->window.flags & WINDOW_HASFOCUS) || !item->cvar) {
        return qfalse;
    }
    if (key != K_MOUSE1 && key != K_ENTER && key != K_MOUSE2 && key != K_MOUSE3) {
        return qfalse;
    }

    current = Item_Multi_FindCvarByValue(item);
    count = Item_Multi_CountSettings(item);
    /* COMPATIBILITY_PATCH (NOT_FROM_ORIGINAL_SOURCE): right-click cycles to
     * the previous choice while left-click, Enter, and middle-click retain the
     * original forward direction. */
    if (key == K_MOUSE2 && count > 0) {
        current = current > 0 ? current - 1 : count - 1;
    } else {
        ++current;
        if (current < 0 || current >= count) {
            current = 0;
        }
    }

    if (multiPtr->strDef) {
        DC->setCVar(item->cvar, multiPtr->cvarStr[current]);
    } else {
        const float value = multiPtr->cvarValue[current];
        const int32_t integerValue =
            coduo_fp_to_i32_extended((WIDE_FLOAT)value);

        if ((WIDE_FLOAT)integerValue == (WIDE_FLOAT)value) {
            DC->setCVar(item->cvar, va("%i", integerValue));
        } else {
            DC->setCVar(item->cvar, va("%f", (double)value));
        }
    }
    return qtrue;
}

void Item_Multi_Paint(itemDef_t *item)
{
    vec4_t newColor, lowLight;
    const char *text = "";
    float x;
    float fraction;
    menuDef_t *parent = item->parent;

    if (item->window.flags & WINDOW_HASFOCUS) {
        lowLight[0] = parent->focusColor[0] * 0.8f;
        lowLight[1] = parent->focusColor[1] * 0.8f;
        lowLight[2] = parent->focusColor[2] * 0.8f;
        lowLight[3] = parent->focusColor[3] * 0.8f;
        fraction = (float)((coduo_x87_sinl((WIDE_FLOAT)(DC->realTime / UI_MULTI_PULSE_PERIOD)) + 1.0L) * 0.5L);
        LerpColor(newColor, parent->focusColor, lowLight, fraction);
    } else {
        newColor[0] = item->window.foreColor[0];
        newColor[1] = item->window.foreColor[1];
        newColor[2] = item->window.foreColor[2];
        newColor[3] = item->window.foreColor[3];
    }

    text = Item_Multi_Setting(item);
    if (*text == '@') {
        text = DC->getLocalizedString(text + 1);
    }

    if (item->text) {
        Item_Text_Paint(item);
        x = (float)((WIDE_FLOAT)item->textRect.w + (WIDE_FLOAT)item->textRect.x + UI_MULTI_VALUE_GAP);
    } else {
        x = item->textRect.x;
    }
    DC->drawText(x, item->textRect.y, item->font, item->textscale, newColor, text, 0, 0, item->textStyle);
}
