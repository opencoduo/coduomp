#include "backend.h"

#include "gl_api.h"
#include "gl_state.h"

/* Source: CoDUOMP.exe 0x004bf820..0x004bf927.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004bf820_004bf927.mcode.
 * Name and signature: same-module Mac symbol RE_UploadCinematic, with argument
 * positions proved by the Windows stack accesses. The display width/height are
 * part of the shared renderer API but this upload-only path does not use them. */
void RE_UploadCinematic(int32_t w, int32_t h, int32_t cols, int32_t rows, const uint8_t *data, int32_t client, qboolean dirty)
{
    image_t *image = tr.scratchImages[client];

    (void)w;
    (void)h;

    GL_Bind(image);
    if (cols != image->width || rows != image->height) {
        image->uploadWidth = (uint16_t)cols;
        image->width = (uint16_t)cols;
        image->uploadHeight = (uint16_t)rows;
        image->height = (uint16_t)rows;
        qglTexImage2D(GL_TEXTURE_2D, 0, 3, cols, rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        if (dirty) {
            qglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, cols, rows, GL_RGBA, GL_UNSIGNED_BYTE, data);
        }
    }
}

/* Source: CoDUOMP.exe 0x004bf340..0x004bf818.
 * Evidence: coduomp/mcode/CoDUOMP/FUN_004bf340_004bf818.mcode.
 * Name and signature: same-module Mac symbol RE_StretchRaw, with all nine
 * arguments independently proved by Windows stack accesses. MSVC inlined the
 * original R_SyncRenderThread and RB immediate-mode calls into this body; they
 * remain source-level calls here. */
void RE_StretchRaw(int32_t x, int32_t y, int32_t w, int32_t h, int32_t cols, int32_t rows, const uint8_t *data, int32_t client, qboolean dirty)
{
    int32_t i, j;
    int32_t start = 0;
    int32_t end;
    image_t *image;
    float columnsFloat;
    float rowsFloat;
    float s0;
    float s1;
    float t0;
    float t1;

    if (!tr.registered)
        return;

    R_SyncRenderThread();
    qglFinish();
    /* NOT_FROM_ORIGINAL_SOURCE: command execution can leave the widescreen
     * backdrop in the pending 2D batch. Submit it before drawing the raw frame
     * so the later frame swap cannot paint that backdrop over the cinematic. */
    if (tess.indexCount != 0)
        RB_EndSurface();

    if (r_speeds->integer != 0)
        start = ri.Milliseconds();

    for (i = 0; (1 << i) < cols; i++) {
    }
    for (j = 0; (1 << j) < rows; j++) {
    }
    if ((1 << i) != cols || (1 << j) != rows) {
        ri.Error(ERR_DROP, "\x15" "Draw_StretchRaw: size not a power of 2: %i by %i", cols, rows);
    }

    image = tr.scratchImages[client];
    GL_Bind(image);
    if (cols == image->width && rows == image->height) {
        if (dirty) {
            qglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, cols, rows, GL_RGBA, GL_UNSIGNED_BYTE, data);
        }
    } else {
        image->uploadWidth = (uint16_t)cols;
        image->width = (uint16_t)cols;
        image->uploadHeight = (uint16_t)rows;
        image->height = (uint16_t)rows;
        qglTexImage2D(GL_TEXTURE_2D, 0, 3, cols, rows, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
        qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        qglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    if (r_speeds->integer) {
        end = ri.Milliseconds();
        ri.Printf(R_PRINT_ALL, "qglTexSubImage2D %i, %i: %i msec\n", cols, rows, end - start);
    }

    RB_SetGL2D();
    RB_BeginImmediateMode();
    RB_glColor3f(tr.identityLight, tr.identityLight, tr.identityLight);
    RB_glBegin(GL_QUADS);

    columnsFloat = (float)cols;
    rowsFloat = (float)rows;
    s0 = 0.5f / columnsFloat;
    t0 = 0.5f / rowsFloat;

    RB_glTexCoord2f(s0, t0);
    RB_glVertex2i(x, y);
    s1 = (columnsFloat - 0.5f) / columnsFloat;
    RB_glTexCoord2f(s1, t0);
    RB_glVertex2i(x + w, y);
    t1 = (rowsFloat - 0.5f) / rowsFloat;
    RB_glTexCoord2f(s1, t1);
    RB_glVertex2i(x + w, y + h);
    RB_glTexCoord2f(s0, t1);
    RB_glVertex2i(x, y + h);

    RB_glEnd();
    RB_EndImmediateMode();
}
