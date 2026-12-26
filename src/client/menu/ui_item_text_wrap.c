#include "ui_runtime.h"

#include "compat/coduo_int32_bits.h"
#include "qcommon/q_string.h"

#include <string.h>

enum {
    UI_TEXT_ALIGN_CENTER = 1,
    UI_TEXT_ALIGN_RIGHT = 2,
    UI_TEXT_LINE_SPACING = 5,
    UI_TEXT_HARD_NEWLINE = '\r'
};

/* Original instruction twins: uo_cgame_mp_x86.dll 0x30055d50 and
 * uo_ui_mp_x86.dll 0x400178b0. */
extern displayContextDef_t *DC;

void Item_Text_Wrapped_Paint(itemDef_t *item, const char *text, const vec4_t color)
{
    const char *p, *start;
    char buff[MAX_STRING_CHARS];
    int32_t height, width, copyLength;
    size_t lineLength;
    float x, y;

    height = DC->textHeight(item->font, item->textscale);
    y = item->textRect.y;
    start = text;
    p = strchr(text, UI_TEXT_HARD_NEWLINE);
    while (p && *p) {
        lineLength = (size_t)(p - start);
        copyLength = lineLength < MAX_STRING_CHARS ? (int32_t)lineLength : MAX_STRING_CHARS - 1;
        /* NOT_FROM_ORIGINAL_SOURCE: keep the rendered line within the shared
         * text capacity, including its terminator. */
        Q_strncpyz(buff, start, copyLength + 1);
        buff[copyLength] = '\0';
        if (item->textalignment == UI_TEXT_ALIGN_CENTER) {
            width = DC->textWidth(buff, item->font, item->textscale, 0);

            /* bare FILD at 0x40017956: width stays an exact integer. */
            x = (float)((WIDE_FLOAT)item->textRect.x + ((WIDE_FLOAT)item->textRect.w - (WIDE_FLOAT)width) * 0.5f);
        } else if (item->textalignment == UI_TEXT_ALIGN_RIGHT) {
            /* Class 1: the DLL spills textRect.x+textRect.w to a float slot
             * across the textWidth call (0x4001799b) and reloads it before
             * the width subtract (bare FILD, 0x400179ac). */
            float rightEdge = item->textRect.w + item->textRect.x;

            width = DC->textWidth(buff, item->font, item->textscale, 0);
            x = (float)((WIDE_FLOAT)rightEdge - (WIDE_FLOAT)width);
        } else {
            x = item->textRect.x;
        }
        DC->drawText(x, y, item->font, item->textscale, color, buff, 0, 0, item->textStyle);
        /* bare FILD at 0x40017a0b: height+spacing stays an exact int. */
        {
            int32_t lineStep = coduo_int32_from_bits((uint32_t)height + UI_TEXT_LINE_SPACING);
            y = (float)((WIDE_FLOAT)lineStep + (WIDE_FLOAT)y);
        }
        start += p - start + 1;
        p = strchr(p + 1, UI_TEXT_HARD_NEWLINE);
    }
    if (item->textalignment == UI_TEXT_ALIGN_CENTER) {
        width = DC->textWidth(start, item->font, item->textscale, 0);

        /* bare FILD at 0x40017a59: width stays an exact integer. */
        x = (float)((WIDE_FLOAT)item->textRect.x + ((WIDE_FLOAT)item->textRect.w - (WIDE_FLOAT)width) * 0.5f);
    } else if (item->textalignment == UI_TEXT_ALIGN_RIGHT) {
        /* Class 1: the DLL spills textRect.x+textRect.w to a float slot
         * across the textWidth call (0x40017a9e) and reloads it before
         * the width subtract (bare FILD, 0x40017aab). */
        float rightEdge = item->textRect.w + item->textRect.x;

        width = DC->textWidth(start, item->font, item->textscale, 0);
        x = (float)((WIDE_FLOAT)rightEdge - (WIDE_FLOAT)width);
    } else {
        x = item->textRect.x;
    }
    DC->drawText(x, y, item->font, item->textscale, color, start, 0, 0, item->textStyle);
}
