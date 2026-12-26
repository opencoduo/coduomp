#include "ui_runtime.h"

#include "compat/coduo_int32_bits.h"
#include "qcommon/q_string.h"
#include "ui_menu_globals.h"

#include <string.h>

enum {
    UI_CHAR_BACKSPACE = 8,
    UI_EDIT_INSERT_MAX_CHARS = 255,
};

/* Original instruction twins: uo_cgame_mp_x86.dll 0x30053ea0 and
 * uo_ui_mp_x86.dll 0x40015a00. */
extern displayContextDef_t *DC;
void Com_Printf(const char *format, ...);
qboolean Item_TextField_HandleKey(itemDef_t *item, int32_t key)
{
    char buff[MAX_STRING_CHARS];
    int32_t len;
    itemDef_t *newItem = NULL;
    editFieldDef_t *editPtr = Item_GetEditFieldDef(item);

    if (editPtr && item->cvar) {
        memset(buff, 0, sizeof(buff));
        DC->getCVarString(item->cvar, buff, sizeof(buff));
        len = (int32_t)strlen(buff);
        if (editPtr->maxChars && len > editPtr->maxChars) {
            len = editPtr->maxChars;
        }
        if (key & K_CHAR_FLAG) {
            key &= ~K_CHAR_FLAG;

            if (key == UI_CHAR_BACKSPACE) {
                if (item->cursorPos > 0) {
                    memmove(&buff[item->cursorPos - 1], &buff[item->cursorPos], (size_t)(len + 1 - item->cursorPos));
                    item->cursorPos--;
                    if (item->cursorPos < editPtr->paintOffset) {
                        editPtr->paintOffset--;
                    }
                }
                DC->setCVar(item->cvar, buff);
                return qtrue;
            }

            if (key < ' ' || !item->cvar) {
                return qtrue;
            }

            if (item->type == ITEM_TYPE_NUMERICFIELD) {
                if (!Q_isnumeric(key)) {
                    return qfalse;
                }
            }

            if (item->type == ITEM_TYPE_UPREDITFIELD) {
                if (key >= 'a' && key <= 'z') {
                    key -= 'a' - 'A';
                }
            }

            if (!DC->getOverstrikeMode()) {
                if ((len == UI_EDIT_INSERT_MAX_CHARS) || (editPtr->maxChars && len >= editPtr->maxChars)) {
                    return qtrue;
                }
                memmove(&buff[item->cursorPos + 1], &buff[item->cursorPos], (size_t)(len + 1 - item->cursorPos));
            } else {
                if (editPtr->maxChars && item->cursorPos >= editPtr->maxChars) {
                    if (editPtr->maxCharsGotoNext) {
                        newItem = Menu_SetNextCursorItem(item->parent);
                        if (newItem && (newItem->type == ITEM_TYPE_EDITFIELD || newItem->type == ITEM_TYPE_NUMERICFIELD || newItem->type == ITEM_TYPE_UPREDITFIELD)) {
                            g_editItem = newItem;
                        }
                    }
                    return qtrue;
                }
            }

            buff[item->cursorPos] = (char)key;

            DC->setCVar(item->cvar, buff);

            if (item->cursorPos < len + 1) {
                item->cursorPos++;
                if (editPtr->maxPaintChars && item->cursorPos > editPtr->maxPaintChars) {
                    editPtr->paintOffset++;
                }
            }

            if (editPtr->maxChars && item->cursorPos >= editPtr->maxChars && editPtr->maxCharsGotoNext) {
                newItem = Menu_SetNextCursorItem(item->parent);
                if (newItem && (newItem->type == ITEM_TYPE_EDITFIELD || newItem->type == ITEM_TYPE_NUMERICFIELD || newItem->type == ITEM_TYPE_UPREDITFIELD)) {
                    g_editItem = newItem;
                }
            }

        } else {

            if (key == K_DEL || key == K_KP_DEL) {
                if (item->cursorPos < len) {
                    memmove(buff + item->cursorPos, buff + item->cursorPos + 1, (size_t)(len - item->cursorPos));
                    DC->setCVar(item->cvar, buff);
                }
                return qtrue;
            }

            if (key == K_RIGHTARROW || key == K_KP_RIGHTARROW) {
                if (editPtr->maxPaintChars && item->cursorPos >= editPtr->maxPaintChars && item->cursorPos < len) {
                    item->cursorPos++;
                    editPtr->paintOffset++;
                    return qtrue;
                }
                if (item->cursorPos < len) {
                    item->cursorPos++;
                }
                return qtrue;
            }

            if (key == K_LEFTARROW || key == K_KP_LEFTARROW) {
                if (item->cursorPos > 0) {
                    item->cursorPos--;
                }
                if (item->cursorPos < editPtr->paintOffset) {
                    editPtr->paintOffset--;
                }
                return qtrue;
            }

            if (key == K_HOME || key == K_KP_HOME) {
                item->cursorPos = 0;
                editPtr->paintOffset = 0;
                return qtrue;
            }

            if (key == K_END || key == K_KP_END) {
                item->cursorPos = len;
                if (item->cursorPos > editPtr->maxPaintChars) {
                    editPtr->paintOffset = len - editPtr->maxPaintChars;
                }
                return qtrue;
            }

            if (key == K_INS || key == K_KP_INS) {
                DC->setOverstrikeMode(!DC->getOverstrikeMode());
                return qtrue;
            }
        }

        if (key == K_TAB || key == K_DOWNARROW || key == K_KP_DOWNARROW) {
            newItem = Menu_SetNextCursorItem(item->parent);
            if (newItem && (newItem->type == ITEM_TYPE_EDITFIELD || newItem->type == ITEM_TYPE_NUMERICFIELD || newItem->type == ITEM_TYPE_UPREDITFIELD)) {
                g_editItem = newItem;
            }
        }

        if (key == K_UPARROW || key == K_KP_UPARROW) {
            newItem = Menu_SetPrevCursorItem(item->parent);
            if (newItem && (newItem->type == ITEM_TYPE_EDITFIELD || newItem->type == ITEM_TYPE_NUMERICFIELD || newItem->type == ITEM_TYPE_UPREDITFIELD)) {
                g_editItem = newItem;
            }
        }

        if ((key == K_ENTER || key == K_KP_ENTER) && item->accept) {
            Item_RunScript(item, item->accept);
        }

        if (key == K_ENTER || key == K_KP_ENTER || key == K_ESCAPE) {
            return qfalse;
        }

        return qtrue;
    }
    return qfalse;
}
