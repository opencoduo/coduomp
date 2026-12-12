#include "xmodel.h"


/*
 * XModel quaternion-to-axis expansion.
 *
 * Windows authority: CoDUOMP.exe 0x0049ce40..0x0049cf67.
 * Linux authority: coduo_lnxded 0x080c4eb4..0x080c5084.
 *
 * The inputs, output slots, zero-length fallback, and matrix result agree.
 * The original compilers selected different x87 operation graphs and spill
 * points, so the complete behavior bodies remain separate.  Windows retains
 * length, scale, xx/yy/zz, xy, and zw in PC=53 x87 registers.  Linux stores
 * length, scale, all scaled squares, and all pair products as binary32 under
 * the server PC=64 policy before forming the output expressions.
 */

void XModelExpandQuatToAxis(float *quat)
{
    const float q0 = quat[0];
    const float q1 = quat[1];
    const float q2 = quat[2];
    const float q3 = quat[3];

    const float q0Sq = (float)((WIDE_FLOAT)q0 * (WIDE_FLOAT)q0);
    const float q1Sq = (float)((WIDE_FLOAT)q1 * (WIDE_FLOAT)q1);
    const float q2Sq = (float)((WIDE_FLOAT)q2 * (WIDE_FLOAT)q2);
    const WIDE_FLOAT lengthSq =
        (((WIDE_FLOAT)q3 * (WIDE_FLOAT)q3 + (WIDE_FLOAT)q2Sq) +
         (WIDE_FLOAT)q1Sq) +
        (WIDE_FLOAT)q0Sq;

    if (lengthSq != (WIDE_FLOAT)0.0f) {
        const WIDE_FLOAT scale = (WIDE_FLOAT)2.0f / lengthSq;
        const WIDE_FLOAT xx = (WIDE_FLOAT)q0Sq * scale;
        const WIDE_FLOAT yy = (WIDE_FLOAT)q1Sq * scale;
        const WIDE_FLOAT zz = (WIDE_FLOAT)q2Sq * scale;
        const WIDE_FLOAT x = (WIDE_FLOAT)q0 * scale;
        const WIDE_FLOAT xy = x * (WIDE_FLOAT)q1;
        const float xz = (float)(x * (WIDE_FLOAT)q2);
        const float xw = (float)(x * (WIDE_FLOAT)q3);
        const WIDE_FLOAT y = (WIDE_FLOAT)q1 * scale;
        const float yz = (float)(y * (WIDE_FLOAT)q2);
        const float yw = (float)(y * (WIDE_FLOAT)q3);
        const WIDE_FLOAT zw =
            ((WIDE_FLOAT)q3 * (WIDE_FLOAT)q2) * scale;

        quat[0] = (float)((WIDE_FLOAT)1.0f - (zz + yy));
        quat[1] = (float)(zw + xy);
        quat[2] = (float)((WIDE_FLOAT)xz - (WIDE_FLOAT)yw);
        quat[4] = (float)(xy - zw);
        quat[5] = (float)((WIDE_FLOAT)1.0f - (zz + xx));
        quat[6] = (float)((WIDE_FLOAT)yz + (WIDE_FLOAT)xw);
        quat[8] = (float)((WIDE_FLOAT)yw + (WIDE_FLOAT)xz);
        quat[9] = (float)((WIDE_FLOAT)yz - (WIDE_FLOAT)xw);
        quat[10] = (float)((WIDE_FLOAT)1.0f - (yy + xx));
        return;
    }

    quat[0] = 1.0f;
    quat[1] = 0.0f;
    quat[2] = 0.0f;
    quat[4] = 0.0f;
    quat[5] = 1.0f;
    quat[6] = 0.0f;
    quat[8] = 0.0f;
    quat[9] = 0.0f;
    quat[10] = 1.0f;
}
