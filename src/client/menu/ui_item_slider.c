#include "ui_runtime.h"

#include "compat/coduo_native_x87.h"

#include <stddef.h>
#include <stdint.h>

enum {
    UI_SLIDER_TEXT_GAP = 8,
    UI_SLIDER_TRACK_WIDTH = 96,
    UI_SLIDER_VALUE_GAP = 8,
    UI_SLIDER_USABLE_WIDTH = 84,
    UI_SLIDER_THUMB_CENTER = 6,
    UI_SLIDER_THUMB_HALF_WIDTH = 5,
    UI_SLIDER_THUMB_WIDTH = 10,
    UI_SLIDER_THUMB_TOP_OFFSET = 2,
    UI_SLIDER_THUMB_HEIGHT = 20,
    UI_SLIDER_PULSE_PERIOD = 75,
    UI_SLIDER_THUMB_REGION = WINDOW_LB_THUMB
};

extern displayContextDef_t *DC;

void Com_Printf(const char *format, ...);
void Item_Text_Paint(itemDef_t *item);

/* NOT_FROM_ORIGINAL_SOURCE: identify the improved graphics controls that
 * display their value and support right-click reset to their own default. */
static qboolean ui_compat_is_graphics_value_slider(const itemDef_t *item)
{
    if (item->window.name == NULL || item->cvar == NULL)
        return qfalse;
    return (Q_stricmp(item->window.name, "coduomp_field_of_view") == 0 && Q_stricmp(item->cvar, "cg_fov") == 0) ||
           (Q_stricmp(item->window.name, "coduomp_contrast") == 0 && Q_stricmp(item->cvar, "r_contrast") == 0);
}

/*
 * This complete slider geometry/input/paint cluster is instruction-identical
 * between the original Windows client modules after rebasing image-local
 * globals, constants, strings, and calls:
 *
 *                                   cgame       UI
 * Item_Slider_ThumbPosition         0x30052d80  0x400148d0
 * Item_Slider_OverSlider            0x30052e50  0x400149a0
 * Item_Slider_HandleKey             0x30054880  0x400163e0
 * Item_Slider_Paint                 0x30056c80  0x400187e0
 */
WIDE_FLOAT Item_Slider_ThumbPosition(itemDef_t *item)
{
    WIDE_FLOAT value;
    float x;
    editFieldDef_t *editDef = Item_GetEditFieldDef(item);

    if (!editDef) {
        return 0.0L;
    }

    if (item->text) {
        /* 0x30052ddd..0x30052def: the text extent sum stays wide through the
         * gap addition; only the origin is stored. */
        x = (float)((WIDE_FLOAT)item->textRect.w + item->textRect.x + UI_SLIDER_TEXT_GAP);
    } else {
        x = item->window.rect.x;
    }

    value = DC->getCVarValue(item->cvar);

    if (value < (WIDE_FLOAT)editDef->minVal) {
        value = editDef->minVal;
    } else if (value > (WIDE_FLOAT)editDef->maxVal) {
        value = editDef->maxVal;
    }

    return ((value - (WIDE_FLOAT)editDef->minVal) / ((WIDE_FLOAT)editDef->maxVal - (WIDE_FLOAT)editDef->minVal)) * UI_SLIDER_USABLE_WIDTH + (WIDE_FLOAT)x + UI_SLIDER_THUMB_CENTER;
}

int32_t Item_Slider_OverSlider(itemDef_t *item, float x, float y)
{
    const WIDE_FLOAT left =
        Item_Slider_ThumbPosition(item) - UI_SLIDER_THUMB_HALF_WIDTH;
    const float top =
        item->window.rect.y - UI_SLIDER_THUMB_TOP_OFFSET;

    /* ui 0x400149bd..0x40014a03, cgame 0x30052e6d..0x30052eb3: each bound accepts only on an ordered compare
     * (x >= left, x <= left + 10, y >= top, top + 20 >= y), so an unordered
     * coordinate misses the thumb; the bottom edge is the unrounded top + 20. */
    if ((WIDE_FLOAT)x >= left &&
        (WIDE_FLOAT)x <= left + UI_SLIDER_THUMB_WIDTH &&
        y >= top &&
        (WIDE_FLOAT)y <= (WIDE_FLOAT)top + UI_SLIDER_THUMB_HEIGHT) {
        return UI_SLIDER_THUMB_REGION;
    }
    return 0;
}

qboolean Item_Slider_HandleKey(itemDef_t *item, int32_t key)
{
    editFieldDef_t *editField;
    float origin;
    WIDE_FLOAT value;

    if (!(item->window.flags & WINDOW_HASFOCUS) || !item->cvar || !Rect_ContainsPoint(&item->window.rect, DC->cursorx, DC->cursory)) {
        return qfalse;
    }
    if (key != K_MOUSE1 && key != K_ENTER && key != K_MOUSE2 && key != K_MOUSE3) {
        return qfalse;
    }

    editField = Item_GetEditFieldDef(item);
    if (editField == NULL) {
        return qfalse;
    }
    /* COMPATIBILITY_PATCH (NOT_FROM_ORIGINAL_SOURCE): the improved graphics
     * menu's FOV and contrast sliders use their default range value as a right-click
     * reset. Other sliders retain the original right-click positioning. */
    if (key == K_MOUSE2 && ui_compat_is_graphics_value_slider(item)) {
        DC->setCVar(item->cvar, va("%f", (double)editField->defVal));
        return qtrue;
    }
    if (item->text != NULL) {
        /* 0x30054906..0x30054918: as in Item_Slider_ThumbPosition. */
        origin = (float)((WIDE_FLOAT)item->textRect.w + item->textRect.x + UI_SLIDER_TEXT_GAP);
    } else {
        origin = item->window.rect.x;
    }
    if (!Rect_ContainsPoint(&item->window.rect, DC->cursorx, DC->cursory)) {
        return qfalse;
    }

    value = (WIDE_FLOAT)editField->minVal +
            (((WIDE_FLOAT)(float)DC->cursorx - (WIDE_FLOAT)origin) *
             (WIDE_FLOAT)(1.0f / (float)UI_SLIDER_TRACK_WIDTH)) *
            ((WIDE_FLOAT)editField->maxVal -
             (WIDE_FLOAT)editField->minVal);
    DC->setCVar(item->cvar, va("%f", (double)value));
    return qtrue;
}

void Item_Slider_Paint(itemDef_t *item)
{
    vec4_t color, lowLight;
    float trackX;
    float rectY;
    float fraction;
    WIDE_FLOAT thumbX;
    const char *cvar = item->cvar;
    float cvarValue = 0.0f;
    menuDef_t *parent = item->parent;

    if (cvar != NULL) {
        cvarValue = (float)DC->getCVarValue(cvar);
    }

    if (item->window.flags & WINDOW_HASFOCUS) {
        lowLight[0] = parent->focusColor[0] * 0.8f;
        lowLight[1] = parent->focusColor[1] * 0.8f;
        lowLight[2] = parent->focusColor[2] * 0.8f;
        lowLight[3] = parent->focusColor[3] * 0.8f;
        fraction = (float)((coduo_x87_sinl((WIDE_FLOAT)(DC->realTime / UI_SLIDER_PULSE_PERIOD)) + 1.0L) * 0.5L);
        LerpColor(color, parent->focusColor, lowLight, fraction);
    } else {
        color[0] = item->window.foreColor[0];
        color[1] = item->window.foreColor[1];
        color[2] = item->window.foreColor[2];
        color[3] = item->window.foreColor[3];
    }

    rectY = item->window.rect.y;
    if (item->text) {
        Item_Text_Paint(item);
        trackX = (float)((WIDE_FLOAT)item->textRect.w + (WIDE_FLOAT)item->textRect.x + UI_SLIDER_TEXT_GAP);
    } else {
        trackX = item->window.rect.x;
    }
    DC->setColor(color);
    DC->drawHandlePic(trackX, rectY, UI_SLIDER_TRACK_WIDTH, 16.0f, DC->sliderBar);

    thumbX = Item_Slider_ThumbPosition(item);
    DC->drawHandlePic((float)(thumbX - UI_SLIDER_THUMB_HALF_WIDTH), (float)((WIDE_FLOAT)rectY - UI_SLIDER_THUMB_TOP_OFFSET), UI_SLIDER_THUMB_WIDTH, UI_SLIDER_THUMB_HEIGHT, DC->sliderThumb);

    /* COMPATIBILITY_PATCH (NOT_FROM_ORIGINAL_SOURCE): show the direct cg_fov
     * or contrast value beside the improved graphics-menu slider. */
    if (ui_compat_is_graphics_value_slider(item)) {
        displayContextDef_t *const display = DC;
        const char *const valueFormat = Q_stricmp(cvar, "r_contrast") == 0 ? "%.2f" : "%.1f";

        display->drawText(trackX + UI_SLIDER_TRACK_WIDTH +
                              UI_SLIDER_VALUE_GAP,
                          item->textRect.y, item->font, item->textscale,
                          color, va(valueFormat, (double)cvarValue),
                          0.0f, 0, item->textStyle);
    }
}
