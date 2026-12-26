#include "ui_runtime.h"

#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_int32_bits.h"

#include <string.h>

enum {
    UI_TEXT_ALIGN_CENTER = 1,
    UI_TEXT_ALIGN_RIGHT = 2,
    UI_TEXT_ALIGN_CENTER_WITH_VALUE = 3,
    ITEM_TEXT_CVAR_BUFFER_SIZE = 256
};

/* Original instruction twins: uo_cgame_mp_x86.dll 0x30055630 and
 * uo_ui_mp_x86.dll 0x40017190. */
extern displayContextDef_t *DC;

void Item_SetTextExtents(itemDef_t *item, int32_t *width, int32_t *height, const char *text)
{
    const char *textPtr = (text) ? text : item->text;

    if (textPtr == NULL) {
        return;
    }

    *width = coduo_fp_to_i32_extended((WIDE_FLOAT)item->textRect.w);
    *height = coduo_fp_to_i32_extended((WIDE_FLOAT)item->textRect.h);

    if (*width == 0 || ((item->type == ITEM_TYPE_OWNERDRAW || item->cvar) && item->textalignment == UI_TEXT_ALIGN_CENTER) || item->textalignment == UI_TEXT_ALIGN_CENTER_WITH_VALUE) {
        int32_t originalWidth = DC->textWidth(textPtr, item->font, item->textscale, 0);

        if (item->type == ITEM_TYPE_OWNERDRAW && (item->textalignment == UI_TEXT_ALIGN_CENTER || item->textalignment == UI_TEXT_ALIGN_RIGHT)) {
            int32_t extraWidth = DC->ownerDrawWidth(item->window.ownerDraw, item->font, item->textscale);

            originalWidth = coduo_int32_from_bits((uint32_t)originalWidth + (uint32_t)extraWidth);
        } else if ((item->type == ITEM_TYPE_EDITFIELD || item->type == ITEM_TYPE_NUMERICFIELD || item->type == ITEM_TYPE_UPREDITFIELD) && item->textalignment == UI_TEXT_ALIGN_CENTER && item->cvar) {
            char buff[ITEM_TEXT_CVAR_BUFFER_SIZE];
            int32_t extraWidth;

            DC->getCVarString(item->cvar, buff, ITEM_TEXT_CVAR_BUFFER_SIZE);
            extraWidth = DC->textWidth(buff, item->font, item->textscale, 0);
            originalWidth = coduo_int32_from_bits((uint32_t)originalWidth + (uint32_t)extraWidth);
        } else if (item->textalignment == UI_TEXT_ALIGN_CENTER_WITH_VALUE) {
            int32_t extraWidth;

            /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
            extraWidth = DC->textWidth(textPtr, item->font, item->textscale, 0);
            originalWidth = coduo_int32_from_bits((uint32_t)originalWidth + (uint32_t)extraWidth);
        }

        *width = DC->textWidth(textPtr, item->font, item->textscale, 0);
        *height = DC->textHeight(item->font, item->textscale);

        {
            int32_t widthForCache = *width;
            uint32_t alignYBits;
            uint32_t alignXBits;
            int32_t heightForCache;
            int32_t alignment;

            memcpy(&alignYBits, &item->textaligny, sizeof(alignYBits));
            memcpy(&alignXBits, &item->textalignx, sizeof(alignXBits));
            item->textRect.w = (float)widthForCache;
            heightForCache = *height;
            memcpy(&item->textRect.y, &alignYBits, sizeof(alignYBits));
            alignment = item->textalignment;
            item->textRect.h = (float)heightForCache;
            memcpy(&item->textRect.x, &alignXBits, sizeof(alignXBits));

            if (alignment == UI_TEXT_ALIGN_RIGHT) {
                /* bare FILD at 0x4001736d: originalWidth stays an exact integer. */
                item->textRect.x = (float)((WIDE_FLOAT)item->textalignx - (WIDE_FLOAT)originalWidth);
            } else if (alignment == UI_TEXT_ALIGN_CENTER || alignment == UI_TEXT_ALIGN_CENTER_WITH_VALUE) {
                /* bare FILD at 0x40017388: originalWidth/2 stays an exact integer. */
                item->textRect.x = (float)((WIDE_FLOAT)item->textalignx - (WIDE_FLOAT)(originalWidth / 2));
            }
        }

        if (item->window.border != 0) {
            item->textRect.x += item->window.borderSize;
            item->textRect.y += item->window.borderSize;
        }
        item->textRect.x = item->window.rect.x + item->textRect.x;
        item->textRect.y = item->window.rect.y + item->textRect.y;
    }
}
