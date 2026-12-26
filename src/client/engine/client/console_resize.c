#include "console.h"

#include "cgame.h"

#include <string.h>

enum {
    CON_MINIMUM_VIDEO_WIDTH = 640,
    CON_GLYPH_WIDTH = 8,
    CON_HORIZONTAL_MARGIN_GLYPHS = 2,
    CON_DEFAULT_LINE_WIDTH = 78,
    CON_DEFAULT_TOTAL_LINES = 840
};

/* Source: CoDUOMP.exe 0x004093f0..0x004095d1.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004093f0_004095d2.mcode.
 * Name and signature: exact same-module Mac symbol Con_CheckResize. */
void Con_CheckResize(void)
{
    int32_t i, j, width, oldwidth, oldtotallines, numlines, numchars;
    uint16_t tbuf[CON_TEXT_CELL_COUNT];

    width = cls.rendererConfig.vidWidth;
    if (width < CON_MINIMUM_VIDEO_WIDTH)
        width = CON_MINIMUM_VIDEO_WIDTH;
    width = width / CON_GLYPH_WIDTH - CON_HORIZONTAL_MARGIN_GLYPHS;
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (width > CON_TEXT_CELL_COUNT)
        width = CON_TEXT_CELL_COUNT;

    if (width == con.lineWidth)
        return;

    if (width < 1) {
        con.lineWidth = CON_DEFAULT_LINE_WIDTH;
        con.totalLines = CON_DEFAULT_TOTAL_LINES;
        for (i = 0; i < CON_TEXT_CELL_COUNT; i++)
            con.text[i] = CON_EMPTY_TEXT_CELL;
    } else {
        oldwidth = con.lineWidth;
        con.lineWidth = width;
        oldtotallines = con.totalLines;
        con.totalLines = CON_TEXT_CELL_COUNT / con.lineWidth;
        numlines = oldtotallines;

        if (con.totalLines < numlines)
            numlines = con.totalLines;

        numchars = oldwidth;

        if (con.lineWidth < numchars)
            numchars = con.lineWidth;

        memcpy(tbuf, con.text, sizeof(tbuf));
        for (i = 0; i < CON_TEXT_CELL_COUNT; i++)
            con.text[i] = CON_EMPTY_TEXT_CELL;

        for (i = 0; i < numlines; i++) {
            for (j = 0; j < numchars; j++) {
                con.text[(con.totalLines - i - 1) * con.lineWidth + j] =
                    tbuf[((con.currentLine - i + oldtotallines) % oldtotallines) * oldwidth + j];
            }
        }

        Con_ClearNotify();
        Con_ClearMiniConsole();
        Con_ClearSubtitles();
    }

    con.currentLine = con.totalLines - 1;
    con.displayLine = con.currentLine;
    coduomp_console_manually_scrolled = qfalse;
}
