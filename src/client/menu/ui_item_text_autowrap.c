#include "ui_runtime.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/crt/ceil_compat.h"
#include "compat/coduo_int32_bits.h"

#include <math.h>

enum {
    UI_TEXT_ALIGN_CENTER = 1,
    UI_TEXT_ALIGN_RIGHT = 2,
    UI_TEXT_LINE_SPACING = 5
};

/* Original instruction twins: uo_cgame_mp_x86.dll 0x30055ad0 and
 * uo_ui_mp_x86.dll 0x40017630. */
extern displayContextDef_t *DC;

void Item_Text_AutoWrapped_Paint(itemDef_t *item, const char *text, const vec4_t color)
{
    const char *p, *newLinePtr;
    char buff[MAX_STRING_CHARS];
    int32_t height, len, textWidth, newLine, newLineWidth, maxWidth;
    float width, y;
    qboolean lineFull;

    newLinePtr = NULL;

    height = DC->textHeight(item->font, item->textscale);
    textWidth = DC->textWidth(text, item->font, item->textscale, 0);
    width = (float)textWidth; /* FST [esp+0xc], FILD value retained */

    if ((WIDE_FLOAT)textWidth > item->window.rect.w) {
        int32_t columns = coduo_fp_to_i32_extended((WIDE_FLOAT)coduomp_crt_ceil((double)((WIDE_FLOAT)width / item->window.rect.w)));

        /* 0x400176bd FILD keeps columns exact in the division; width
         * is the float scratch reloaded at 0x4001769f. */
        maxWidth = coduo_fp_to_i32_extended((WIDE_FLOAT)width / (WIDE_FLOAT)columns);
    } else {
        maxWidth = coduo_fp_to_i32_extended((WIDE_FLOAT)item->window.rect.w);
    }

    y = item->textaligny;
    len = 0;
    buff[0] = '\0';
    newLine = 0;
    newLineWidth = 0;
    p = text;
    while (p) {
        if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\0') {
            newLine = len;
            newLinePtr = p + 1;
            newLineWidth = textWidth;
        }
        textWidth = DC->textWidth(buff, item->font, item->textscale, 0);
        /* NOT_FROM_ORIGINAL_SOURCE: force a visual line break at the shared
         * text capacity. An unbroken word uses the current source position;
         * prior whitespace retains the normal wrapping preference. */
        lineFull = len >= MAX_STRING_CHARS - 1 ? qtrue : qfalse;
        if (lineFull && !newLine) {
            newLine = len;
            newLinePtr = p;
            newLineWidth = textWidth;
        }
        if (lineFull || (newLine && (WIDE_FLOAT)textWidth > item->window.rect.w) || *p == '\n' || *p == '\0' || (*p == ' ' && textWidth > maxWidth)) {
            if (len) {
                if (item->textalignment == UI_TEXT_ALIGN_CENTER) {
                    /* bare FILD at 0x400177b5/0x4001779e: newLineWidth stays an
                     * exact integer. */
                    item->textRect.x = (float)((WIDE_FLOAT)item->textalignx - newLineWidth / 2);
                } else if (item->textalignment == UI_TEXT_ALIGN_RIGHT) {
                    item->textRect.x = (float)((WIDE_FLOAT)item->textalignx - newLineWidth);
                } else {
                    item->textRect.x = item->textalignx;
                }
                item->textRect.y = y;
                if (item->window.border != 0) {
                    item->textRect.x = item->window.borderSize + item->textRect.x;
                    item->textRect.y = item->window.borderSize + item->textRect.y;
                }
                item->textRect.x = item->window.rect.x + item->textRect.x;
                buff[newLine] = '\0';
                item->textRect.y = item->window.rect.y + item->textRect.y;
                DC->drawText(item->textRect.x, item->textRect.y, item->font, item->textscale, color, buff, 0, 0, item->textStyle);
            }
            if (*p == '\0') {
                break;
            }
            /* bare FILD at 0x4001787f: height+spacing stays an exact int. */
            {
                int32_t lineStep = coduo_int32_from_bits((uint32_t)height + UI_TEXT_LINE_SPACING);
                y = (float)((WIDE_FLOAT)lineStep + (WIDE_FLOAT)y);
            }
            p = newLinePtr;
            len = 0;
            newLine = 0;
            newLineWidth = 0;
            continue;
        }
        buff[len] = *p;
        len = coduo_int32_from_bits((uint32_t)len + 1u);
        p++;
        if (buff[len - 1] == '\r') {
            buff[len - 1] = ' ';
        }
        buff[len] = '\0';
    }
}
