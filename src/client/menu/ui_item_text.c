#include "ui_runtime.h"
#include "qcommon/q_path.h"

/* Original instruction twins: uo_cgame_mp_x86.dll 0x30055fc0 and
 * uo_ui_mp_x86.dll 0x40017b20. */
extern displayContextDef_t *DC;

void Item_Text_Paint(itemDef_t *item)
{
    char text[MAX_STRING_CHARS];
    const char *textPtr;
    int32_t height, width;
    vec4_t color;

    textPtr = item->text;
    if (textPtr == NULL) {
        if (item->cvar == NULL) {
            return;
        }
        DC->getCVarString(item->cvar, text, sizeof(text));
        if (item->window.flags & WINDOW_TEXTCVARSHORT) {
            Com_StripExtension(text, text);
        }
        textPtr = text;
    }

    if (*textPtr == '@') {
        textPtr = DC->getLocalizedString(textPtr + 1);
    }

    Item_TextColor(item, color);

    Item_SetTextExtents(item, &width, &height, textPtr);

    if (*textPtr == '\0') {
        return;
    }

    if (item->window.flags & WINDOW_WRAPPED) {
        Item_Text_Wrapped_Paint(item, textPtr, color);
    } else if (item->window.flags & WINDOW_AUTOWRAPPED) {
        Item_Text_AutoWrapped_Paint(item, textPtr, color);
    } else {
        DC->drawText(item->textRect.x, item->textRect.y, item->font, item->textscale, color, textPtr, 0, 0, item->textStyle);
    }
}
