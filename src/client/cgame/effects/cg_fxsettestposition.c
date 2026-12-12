// Source: uo_cgame_mp_x86.dll 0x3003f390..0x3003f400
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_3003f390_3003f400.mcode

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"

void CG_FxSetTestPosition(void)
{
    enum { FX_TEST_DISTANCE = 100 };

    WIDE_FLOAT positionX =
        (WIDE_FLOAT)cg.refdef.viewaxis[0][0] * FX_TEST_DISTANCE +
        cg.refdef.vieworg[0];
    WIDE_FLOAT positionY =
        (WIDE_FLOAT)cg.refdef.viewaxis[0][1] * FX_TEST_DISTANCE +
        cg.refdef.vieworg[1];
    WIDE_FLOAT positionZ =
        (WIDE_FLOAT)cg.refdef.viewaxis[0][2] * FX_TEST_DISTANCE +
        cg.refdef.vieworg[2];

    cg.periodicEffectOrigin[0] = (float)positionX;
    cg.periodicEffectOrigin[1] = (float)positionY;
    cg.periodicEffectOrigin[2] = (float)positionZ;

    Com_Printf("\n\nFX Testing position set to: (%f, %f, %f)\n\n",
               cg.periodicEffectOrigin[0],
               cg.periodicEffectOrigin[1],
               (double)positionZ);
}
