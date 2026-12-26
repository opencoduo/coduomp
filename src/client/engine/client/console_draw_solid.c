#include "console.h"

#include "cgame.h"
#include "../math/vector_math.h"
#include "../renderer/renderer_api.h"

#include <string.h>

enum {
    CON_VIRTUAL_WIDTH = 640,
    CON_VIRTUAL_HEIGHT = 480,
    CON_SMALL_CHAR_WIDTH = 8,
    CON_SMALL_CHAR_HEIGHT = 16,
    CON_VERSION_BASELINE_OFFSET = 18,
    CON_TEXT_BOTTOM_OFFSET = 48,
    CON_INPUT_BOTTOM_OFFSET = 32,
    CON_BACKSCROLL_INDICATOR_STEP = 4,
    CON_TEXT_FONT = 5,
    CON_TEXT_STYLE = 0
};

/* Exact stored Win32 float constants. SCREEN_SCALE_X is semantically 1/640;
 * CONSOLE_TEXT_SCALE is semantically 1/3. */
#define SCREEN_SCALE_X 0.0015625000232830644f /* 0x3acccccd */
#define CONSOLE_TEXT_SCALE 0.3333333432674408f /* 0x3eaaaaab */
#define CONSOLE_SEPARATOR_ALPHA 0.6000000238418579f /* 0x3f19999a */

/* Source: CoDUOMP.exe 0x0040a720..0x0040a77c.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0040a720_0040a77d.mcode.
 * Name and source boundary: exact same-module Mac symbol Con_DrawInput.
 * MSVC also inlines this helper at the end of Con_DrawSolidConsole. */
void Con_DrawInput(void)
{
    int32_t y;

    if (cls.state != CA_DISCONNECTED && (cls.keyCatchers & KEYCATCH_CONSOLE) == 0) {
        return;
    }

    y = con.visiblePixelHeight - CON_INPUT_BOTTOM_OFFSET;

    re.SetColor(con_miniconColor);
    SCR_DrawSmallChar((int32_t)con.xAdjust, y, ']');
    Field_Draw(&g_consoleField, (int32_t)con.xAdjust + CON_SMALL_CHAR_WIDTH, y);
}

/* Source: CoDUOMP.exe 0x0040afa0..0x0040b290.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_0040afa0_0040b291.mcode.
 * Name and argument: exact same-module Mac symbol Con_DrawSolidConsole. The
 * Win32 optimizer inlines the console-string and input-line drawing wrappers. */
void Con_DrawSolidConsole(float frac)
{
    int32_t i, x, y;
    int32_t rows;
    const uint16_t *text;
    int32_t row;
    int32_t lines;
    vec4_t color;
    WIDE_FLOAT inverseXScale;
    WIDE_FLOAT inverseYScale;

    /* The pixel height and background height truncate unstored x87 products
     * (0x0040afa0..0x0040afae, 0x0040afe0..0x0040aff0). */
    lines = (int32_t)((WIDE_FLOAT)cls.rendererConfig.vidHeight * frac);
    if (lines <= 0)
        return;

    if (lines > cls.rendererConfig.vidHeight)
        lines = cls.rendererConfig.vidHeight;

    con.xAdjust = (float)cls.rendererConfig.vidWidth * SCREEN_SCALE_X * (float)CON_SMALL_CHAR_WIDTH;

    y = (int32_t)((WIDE_FLOAT)frac * (float)CON_VIRTUAL_HEIGHT - 2.0f);
    if (y < 1)
        y = 0;
    else
        SCR_DrawPic(0.0f, 0.0f, (float)CON_VIRTUAL_WIDTH, (float)y, cls.consoleShader);

    color[0] = 0.0f;
    color[1] = 0.0f;
    color[2] = 0.0f;
    color[3] = CONSOLE_SEPARATOR_ALPHA;
    SCR_FillRect(0.0f, (float)y, (float)CON_VIRTUAL_WIDTH, 2.0f, color);

    i = (int32_t)strlen(com_version->string);
    CL_LookupColor('7', color);
    SCR_DrawSmallStringExt(cls.rendererConfig.vidWidth - i * CON_SMALL_CHAR_WIDTH, lines - CON_VERSION_BASELINE_OFFSET, com_version->string, color);

    con.visiblePixelHeight = lines;
    rows = (lines - CON_SMALL_CHAR_WIDTH) / CON_SMALL_CHAR_WIDTH;

    y = lines - CON_TEXT_BOTTOM_OFFSET;

    if (con.displayLine != con.currentLine) {
        CL_LookupColor('7', color);
        re.SetColor(color);
        for (x = 0; x < con.lineWidth; x += CON_BACKSCROLL_INDICATOR_STEP)
            SCR_DrawSmallChar((int32_t)con.xAdjust + (x + 1) * CON_SMALL_CHAR_WIDTH, y, '^');
        y -= CON_SMALL_CHAR_HEIGHT;
        rows--;
    }

    row = con.displayLine;

    if (con.lineCursor == 0)
        row--;

    CL_LookupColor('7', color);

    /* Both inverse scales stay on the x87 stack; only the paint arguments
     * are stored as floats (0x0040b183..0x0040b1f7). */
    inverseXScale = (WIDE_FLOAT)CON_VIRTUAL_WIDTH / cls.rendererConfig.vidWidth;
    inverseYScale = (WIDE_FLOAT)CON_VIRTUAL_HEIGHT / cls.rendererConfig.vidHeight;
    for (i = 0; i < rows; i++, y -= CON_SMALL_CHAR_HEIGHT, row--) {
        if (row < 0)
            break;
        if (con.currentLine - row >= con.totalLines)
            continue;

        text = con.text + (row % con.totalLines) * con.lineWidth;

        re.TextConsolePaint((float)(int32_t)con.xAdjust * inverseXScale, (float)(y + CON_SMALL_CHAR_HEIGHT) * inverseYScale, CON_TEXT_FONT, inverseYScale * CONSOLE_TEXT_SCALE, color, text, inverseXScale * (float)CON_SMALL_CHAR_WIDTH, con.lineWidth, CON_TEXT_STYLE);
    }

    Con_DrawInput();

    re.SetColor(NULL);
}
