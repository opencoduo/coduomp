#include "q_math.h"



/*
 * The four Windows bodies are instruction-identical apart from relocated
 * constants: CoDUOMP.exe 0x00433660, cgame 0x3004b7c0, UI 0x40003790, and
 * game 0x20018810. The two Linux bodies at coduo_lnxded 0x0806977c and game
 * RVA 0x0003d3cf agree after accounting for PIC.
 *
 * Windows folds the squared magnitude as w*w + z*z + y*y + x*x. Linux folds
 * x*x + y*y + z*z + w*w and reuses the first two input lanes as the rounded
 * scaled-X/scaled-Y temporaries. The resulting formulas agree for ordinary
 * inputs, but the operation order and x87 precision differ observably. The
 * complete platform bodies preserve both original graphs and their in-place
 * read-before-write behavior.
 */
void ConvertQuatToMat(float quaternionAndMatrix[9])
{
    const float x = quaternionAndMatrix[0];
    const float y = quaternionAndMatrix[1];
    const float z = quaternionAndMatrix[2];
    const float w = quaternionAndMatrix[3];
    float xSquared;
    float ySquared;
    float zSquared;
    float lengthSquared;

    xSquared = (float)((WIDE_FLOAT)x * x);
    ySquared = (float)((WIDE_FLOAT)y * y);
    zSquared = (float)((WIDE_FLOAT)z * z);
    lengthSquared = (float)((((WIDE_FLOAT)w * w + zSquared) +
                             ySquared) + xSquared);

    if (lengthSquared != 0.0f) {
        float scale;
        float xx;
        float yy;
        float zz;
        float scaledX;
        float scaledY;
        float xy;
        float xz;
        float xw;
        float yz;
        float yw;
        float zw;

        scale = (float)((WIDE_FLOAT)2.0f / lengthSquared);
        xx = (float)((WIDE_FLOAT)xSquared * scale);
        yy = (float)((WIDE_FLOAT)ySquared * scale);
        zz = (float)((WIDE_FLOAT)zSquared * scale);
        scaledX = (float)((WIDE_FLOAT)x * scale);
        scaledY = (float)((WIDE_FLOAT)y * scale);
        xy = (float)((WIDE_FLOAT)scaledX * y);
        xz = (float)((WIDE_FLOAT)scaledX * z);
        xw = (float)((WIDE_FLOAT)scaledX * w);
        yz = (float)((WIDE_FLOAT)scaledY * z);
        yw = (float)((WIDE_FLOAT)scaledY * w);
        zw = (float)((WIDE_FLOAT)z * w * scale);

        quaternionAndMatrix[0] =
            (float)((WIDE_FLOAT)1.0f - ((WIDE_FLOAT)zz + yy));
        quaternionAndMatrix[1] = (float)((WIDE_FLOAT)zw + xy);
        quaternionAndMatrix[2] = (float)((WIDE_FLOAT)xz - yw);
        quaternionAndMatrix[3] = (float)((WIDE_FLOAT)xy - zw);
        quaternionAndMatrix[4] =
            (float)((WIDE_FLOAT)1.0f - ((WIDE_FLOAT)zz + xx));
        quaternionAndMatrix[5] = (float)((WIDE_FLOAT)yz + xw);
        quaternionAndMatrix[6] = (float)((WIDE_FLOAT)yw + xz);
        quaternionAndMatrix[7] = (float)((WIDE_FLOAT)yz - xw);
        quaternionAndMatrix[8] =
            (float)((WIDE_FLOAT)1.0f - ((WIDE_FLOAT)yy + xx));
        return;
    }

    quaternionAndMatrix[0] = 1.0f;
    quaternionAndMatrix[1] = 0.0f;
    quaternionAndMatrix[2] = 0.0f;
    quaternionAndMatrix[3] = 0.0f;
    quaternionAndMatrix[4] = 1.0f;
    quaternionAndMatrix[5] = 0.0f;
    quaternionAndMatrix[6] = 0.0f;
    quaternionAndMatrix[7] = 0.0f;
    quaternionAndMatrix[8] = 1.0f;
}
