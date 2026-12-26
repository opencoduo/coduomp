#include "ui_runtime.h"
#include "compat/coduo_native_x87.h"

#include "compat/coduo_int32_bits.h"

#include <math.h>

enum {
    UI_TEXT_STYLE_PULSE = 1,
    UI_TEXT_PULSE_PERIOD = 75,
    UI_TEXT_BLINK_PERIOD = 256,
    UI_ITEM_ENABLE_DISABLE_MASK = ITEM_CVAR_ENABLE | ITEM_CVAR_DISABLE
};

/* Original instruction twins: uo_cgame_mp_x86.dll 0x30055890 and
 * uo_ui_mp_x86.dll 0x400173f0. */
extern displayContextDef_t *DC;

void Item_TextColor(itemDef_t *item, vec4_t newColor)
{
    vec4_t lowLight;
    float fraction;
    int32_t pulseStep;
    menuDef_t *parent = item->parent;
    float fadeInAmount = parent->fadeInAmount;
    float fadeAmount = parent->fadeAmount;
    float fadeClamp = parent->fadeClamp;

    if ((item->window.flags & (WINDOW_FADINGOUT | WINDOW_FADINGIN)) && DC->realTime > item->window.nextTime) {
        item->window.nextTime = coduo_int32_from_bits((uint32_t)DC->realTime + (uint32_t)parent->fadeCycle);
        if (item->window.flags & WINDOW_FADINGOUT) {
            /* FST-keep at 0x4001744a..0x40017450: the store rounds
             * foreColor[3] to float, but the FCOMP tests the unrounded
             * 80-bit difference. */
            WIDE_FLOAT fadedAlpha = (WIDE_FLOAT)item->window.foreColor[3] - fadeAmount;
            item->window.foreColor[3] = (float)fadedAlpha;
            if (fadedAlpha <= 0.0f) {
                item->window.flags &= ~(WINDOW_FADINGOUT | WINDOW_VISIBLE);
            }
        } else {
            /* FST-keep at 0x4001746f..0x40017475: as above. */
            WIDE_FLOAT fadedAlpha = (WIDE_FLOAT)fadeInAmount + item->window.foreColor[3];
            item->window.foreColor[3] = (float)fadedAlpha;
            if (fadedAlpha >= fadeClamp) {
                item->window.foreColor[3] = fadeClamp;
                item->window.flags &= ~WINDOW_FADINGIN;
            }
        }
    }

    if (item->window.flags & WINDOW_HASFOCUS) {
        pulseStep = DC->realTime / UI_TEXT_PULSE_PERIOD;
        lowLight[0] = parent->focusColor[0] * 0.8f;
        lowLight[1] = parent->focusColor[1] * 0.8f;
        lowLight[2] = parent->focusColor[2] * 0.8f;
        lowLight[3] = parent->focusColor[3] * 0.8f;
        fraction = (float)((coduo_x87_sinl((WIDE_FLOAT)pulseStep) + 1.0f) * 0.5f);
        LerpColor(newColor, parent->focusColor, lowLight, fraction);
    } else if (item->textStyle == UI_TEXT_STYLE_PULSE && !((DC->realTime / UI_TEXT_BLINK_PERIOD) & 1)) {
        pulseStep = DC->realTime / UI_TEXT_PULSE_PERIOD;
        lowLight[0] = item->window.foreColor[0] * 0.8f;
        lowLight[1] = item->window.foreColor[1] * 0.8f;
        lowLight[2] = item->window.foreColor[2] * 0.8f;
        lowLight[3] = item->window.foreColor[3] * 0.8f;
        fraction = (float)((coduo_x87_sinl((WIDE_FLOAT)pulseStep) + 1.0f) * 0.5f);
        LerpColor(newColor, item->window.foreColor, lowLight, fraction);
    } else {
        newColor[0] = item->window.foreColor[0];
        newColor[1] = item->window.foreColor[1];
        newColor[2] = item->window.foreColor[2];
        newColor[3] = item->window.foreColor[3];
    }

    if (item->enableCvar && *item->enableCvar && item->cvarTest && *item->cvarTest) {
        if ((item->cvarFlags & UI_ITEM_ENABLE_DISABLE_MASK) && !Item_EnableShowViaCvar(item, ITEM_CVAR_ENABLE)) {
            newColor[0] = parent->disableColor[0];
            newColor[1] = parent->disableColor[1];
            newColor[2] = parent->disableColor[2];
            newColor[3] = parent->disableColor[3];
        }
    }
}
