#include "ui_runtime.h"
#include "compat/coduo_native_x87.h"

#include "compat/coduo_int32_bits.h"
#include "ui_menu_globals.h"

#include <math.h>

enum {
    UI_TEXTFIELD_VALUE_GAP = 8,
    UI_TEXTFIELD_PULSE_PERIOD = 75,
    UI_TEXTFIELD_INSERT_CURSOR = '|',
    UI_TEXTFIELD_OVERSTRIKE_CURSOR = '_'
};

/* Original instruction twins: uo_cgame_mp_x86.dll 0x30056120 and
 * uo_ui_mp_x86.dll 0x40017c80. */
extern displayContextDef_t *DC;
void Com_Printf(const char *format, ...);

void Item_TextField_Paint(itemDef_t *item)
{
    char buff[MAX_STRING_CHARS];
    vec4_t newColor, lowLight;
    int32_t offset;
    int32_t pulseStep;
    float fraction;
    float valueX;
    menuDef_t *parent;
    editFieldDef_t *editPtr = Item_GetEditFieldDef(item);

    if (!editPtr) {
        return;
    }

    Item_Text_Paint(item);

    buff[0] = '\0';

    if (item->cvar) {
        DC->getCVarString(item->cvar, buff, sizeof(buff));
    }

    parent = item->parent;

    if (item->window.flags & WINDOW_HASFOCUS) {
        lowLight[0] = parent->focusColor[0] * 0.8f;
        lowLight[1] = parent->focusColor[1] * 0.8f;
        lowLight[2] = parent->focusColor[2] * 0.8f;
        lowLight[3] = parent->focusColor[3] * 0.8f;
        pulseStep = DC->realTime / UI_TEXTFIELD_PULSE_PERIOD;
        fraction = (float)((coduo_x87_sinl((WIDE_FLOAT)pulseStep) + 1.0f) * 0.5f);
        LerpColor(newColor, parent->focusColor, lowLight, fraction);
    } else {
        newColor[0] = item->window.foreColor[0];
        newColor[1] = item->window.foreColor[1];
        newColor[2] = item->window.foreColor[2];
        newColor[3] = item->window.foreColor[3];
    }

    offset = (item->text && *item->text) ? UI_TEXTFIELD_VALUE_GAP : 0;
    if (item->window.flags & WINDOW_HASFOCUS && g_editingField) {
        int8_t cursor = DC->getOverstrikeMode() ? UI_TEXTFIELD_OVERSTRIKE_CURSOR : UI_TEXTFIELD_INSERT_CURSOR;

        valueX = (float)((WIDE_FLOAT)item->textRect.w + (WIDE_FLOAT)item->textRect.x + (WIDE_FLOAT)offset);
        DC->drawTextWithCursor(valueX, item->textRect.y, item->font, item->textscale, newColor, buff + editPtr->paintOffset, coduo_int32_from_bits((uint32_t)item->cursorPos - (uint32_t)editPtr->paintOffset), cursor, editPtr->maxPaintChars, item->textStyle);
    } else {
        valueX = (float)((WIDE_FLOAT)item->textRect.w + (WIDE_FLOAT)item->textRect.x + (WIDE_FLOAT)offset);
        DC->drawText(valueX, item->textRect.y, item->font, item->textscale, newColor, buff + editPtr->paintOffset, 0, editPtr->maxPaintChars, item->textStyle);
    }
}
