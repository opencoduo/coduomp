#include "ui_runtime.h"
#include "ui_menu_globals.h"
#include "ui_parse.h"
#include "compat/coduo_fp_conversion.h"
#include "compat/coduo_int32_bits.h"

#include <stddef.h>
#include <stdint.h>

enum {
    UI_CINEMATIC_UNINITIALIZED = -1,
    UI_CINEMATIC_FAILED = -2
};

/*
 * The retained Windows cgame/UI bodies are instruction twins after rebasing
 * calls, globals, strings, and constants:
 *
 *                          cgame       UI
 * GradientBar_Paint        0x300509f0  0x40012510
 * Window_Paint             0x30050ad0  0x400125f0
 * Menu_Paint               0x30058bf0  0x4001a760
 *
 * The exact GradientBar_Paint name comes from both Mac client modules.  It
 * supersedes cgame's reconstruction-local CG_OwnerDraw_PaintAssetShader name;
 * the two PE32 helper bodies are byte-for-byte equivalent after relocating DC.
 */

void GradientBar_Paint(const rectDef_t *rect, const vec4_t color)
{
    DC->setColor(color);
    DC->drawHandlePic(rect->x, rect->y, rect->w, rect->h, DC->gradientBar);
    DC->setColor(NULL);
}

void Window_Paint(windowDef_t *w, float fadeAmount, float fadeInAmount, float fadeClamp, float fadeCycle)
{
    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    vec4_t color = { 0.0f, 0.0f, 0.0f, 0.0f };
    rectDef_t fillRect = w->rect;

    if (debugMode) {
        color[0] = color[1] = color[2] = color[3] = 1.0f;
        DC->drawRect(w->rect.x, w->rect.y, w->rect.w, w->rect.h, 1.0f, color);
    }

    if (w == NULL || (w->style == WINDOW_STYLE_EMPTY && w->border == WINDOW_BORDER_NONE)) {
        return;
    }

    if (w->border != WINDOW_BORDER_NONE) {
        fillRect.x += w->borderSize;
        fillRect.y += w->borderSize;
        /* 0x30050b78..0x30050b95: borderSize + 1 stays on the x87 stack for
         * both subtractions. */
        fillRect.w -= (WIDE_FLOAT)w->borderSize + 1.0f;
        fillRect.h -= (WIDE_FLOAT)w->borderSize + 1.0f;
    }

    if (w->style == WINDOW_STYLE_FILLED) {
        if (w->background) {
            if ((w->flags & (WINDOW_FADINGOUT | WINDOW_FADINGIN)) && DC->realTime > w->nextTime) {
                int32_t cycleMs = coduo_fp_to_i32_extended(fadeCycle);
                int32_t realTime = DC->realTime;

                w->nextTime = coduo_int32_from_bits((uint32_t)realTime + (uint32_t)cycleMs);
                if (w->flags & WINDOW_FADINGOUT) {
                    /* Both originals store the rounded binary32 alpha but
                     * compare the retained PC=53 result. */
                    double newAlpha = (double)w->backColor[3] - fadeAmount;

                    w->backColor[3] = (float)newAlpha;
                    if (newAlpha <= 0.0) {
                        w->flags &= ~(int32_t)(WINDOW_FADINGOUT | WINDOW_VISIBLE);
                    }
                } else {
                    double newAlpha = (double)w->backColor[3] + fadeInAmount;

                    w->backColor[3] = (float)newAlpha;
                    if (newAlpha >= fadeClamp) {
                        w->backColor[3] = fadeClamp;
                        w->flags &= ~(int32_t)WINDOW_FADINGIN;
                    }
                }
            }
            DC->setColor(w->backColor);
            DC->drawHandlePic(fillRect.x, fillRect.y, fillRect.w, fillRect.h, w->background);
            DC->setColor(NULL);
        } else {
            DC->fillRect(fillRect.x, fillRect.y, fillRect.w, fillRect.h, w->backColor);
        }
    } else if (w->style == WINDOW_STYLE_GRADIENT) {
        GradientBar_Paint(&fillRect, w->backColor);
    } else if (w->style == WINDOW_STYLE_SHADER) {
        if (w->flags & WINDOW_FORECOLORSET) {
            DC->setColor(w->foreColor);
        }
        DC->drawHandlePic(fillRect.x, fillRect.y, fillRect.w, fillRect.h, w->background);
        DC->setColor(NULL);
    } else if (w->style == WINDOW_STYLE_TEAMCOLOR) {
        if (DC->getTeamColor) {
            DC->getTeamColor(color);
            DC->fillRect(fillRect.x, fillRect.y, fillRect.w, fillRect.h, color);
        }
    } else if (w->style == WINDOW_STYLE_CINEMATIC) {
        if (w->cinematic == UI_CINEMATIC_UNINITIALIZED) {
            w->cinematic = DC->playCinematic(w->cinematicName, fillRect.x, fillRect.y, fillRect.w, fillRect.h);
            if (w->cinematic == UI_CINEMATIC_UNINITIALIZED) {
                w->cinematic = UI_CINEMATIC_FAILED;
            }
        }
        if (w->cinematic >= 0) {
            DC->runCinematicFrame(w->cinematic);
            DC->drawCinematic(w->cinematic, fillRect.x, fillRect.y, fillRect.w, fillRect.h);
        }
    } else if (w->style == WINDOW_STYLE_SHADER_NO_TINT) {
        if (w->background) {
            if (w->flags & WINDOW_FORECOLORSET) {
                DC->setColor(w->foreColor);
            }
            DC->drawHandlePic(fillRect.x, fillRect.y, fillRect.w, fillRect.h, w->background);
            DC->setColor(NULL);
        }
    }

    if (w->border == WINDOW_BORDER_FULL) {
        if (w->style == WINDOW_STYLE_TEAMCOLOR) {
            if (color[0] > 0.0f) {
                color[0] = 1.0f;
                color[1] = color[2] = 0.5f;
            } else {
                color[2] = 1.0f;
                color[0] = color[1] = 0.5f;
            }
            color[3] = 1.0f;
            DC->drawRect(w->rect.x, w->rect.y, w->rect.w, w->rect.h, w->borderSize, color);
        } else {
            DC->drawRect(w->rect.x, w->rect.y, w->rect.w, w->rect.h, w->borderSize, w->borderColor);
        }
    } else if (w->border == WINDOW_BORDER_HORIZONTAL) {
        DC->setColor(w->borderColor);
        DC->drawTopBottom(w->rect.x, w->rect.y, w->rect.w, w->rect.h, w->borderSize);
        DC->setColor(NULL);
    } else if (w->border == WINDOW_BORDER_VERTICAL) {
        DC->setColor(w->borderColor);
        DC->drawSides(w->rect.x, w->rect.y, w->rect.w, w->rect.h, w->borderSize);
        DC->setColor(NULL);
    } else if (w->border == WINDOW_BORDER_KCGRADIENT) {
        rectDef_t r = w->rect;

        r.h = w->borderSize;
        GradientBar_Paint(&r, w->borderColor);
        /* 0x30050f10..0x30050f1e: the sum stays wide through the subtraction. */
        r.y = (float)((WIDE_FLOAT)w->rect.h + w->rect.y - 1.0f);
        GradientBar_Paint(&r, w->borderColor);
    }
}

void Menu_Paint(menuDef_t *menu, qboolean forcePaint)
{
    displayContextDef_t *display;
    int32_t index;

    if (menu == NULL) {
        return;
    }
    if (((uint32_t)menu->window.flags & WINDOW_VISIBLE) == 0u && !forcePaint) {
        return;
    }
    if (menu->window.ownerDrawFlags != 0) {
        int32_t ownerDrawFlags = menu->window.ownerDrawFlags;
        ui_ownerDrawVisible_t ownerDrawVisible;

        display = DC;
        ownerDrawVisible = display->ownerDrawVisible;
        if (ownerDrawVisible != NULL && !ownerDrawVisible(ownerDrawFlags)) {
            return;
        }
    }

    if (forcePaint) {
        menu->window.flags |= (int32_t)WINDOW_MOUSE_INTERACTIVE;
        Menus_AddToStack(menu);
    }
    if (menu->fullScreen != 0) {
        qhandle_t background = menu->window.background;

        display = DC;
        display->drawHandlePic(0.0f, 0.0f, 640.0f, 480.0f, background);
    }

    Window_Paint(&menu->window, menu->fadeAmount, menu->fadeInAmount, menu->fadeClamp, (float)menu->fadeCycle);
    for (index = 0; index < menu->itemCount; ++index) {
        Item_Paint(menu->items[index]);
    }

    if (debugMode != 0) {
        vec4_t color;

        color[0] = color[2] = color[3] = 1.0f;
        color[1] = 0.0f;
        display = DC;
        display->drawRect(menu->window.rect.x, menu->window.rect.y, menu->window.rect.w, menu->window.rect.h, 1.0f, color);
    }
}
