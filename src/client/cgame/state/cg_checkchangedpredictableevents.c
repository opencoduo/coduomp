// Source: uo_cgame_mp_x86.dll 0x30034f50..0x30034fd7
// Evidence: cgame_mp/mcode/uo_cgame_mp_x86/FUN_30034f50_30034fd7.mcode

#include "../client_recovered.h"

/* Re-dispatch predicted events whose value changed after prediction.  Only
 * events still represented by the 16-entry prediction history can be checked. */
void CG_CheckChangedPredictableEvents(playerState_t *ps)
{
    int32_t i;
    int32_t event;
    centity_t *cent;

    cent = &cg.predictedPlayerEntity;
    for (i = coduo_int32_from_bits((uint32_t)ps->eventIndex - (uint32_t)MAX_PS_EVENTS); i < ps->eventIndex; i = coduo_int32_from_bits((uint32_t)i + 1u)) {
        if (i >= cg.eventSequence) {
            continue;
        }

        if (i > coduo_int32_from_bits((uint32_t)cg.eventSequence - (uint32_t)MAX_PREDICTED_EVENTS)) {

            if (ps->events[i & (MAX_PS_EVENTS - 1)] != cg.predictableEvents[i & (MAX_PREDICTED_EVENTS - 1)]) {
                event = ps->events[i & (MAX_PS_EVENTS - 1)];
                cent->currentState.eventParm = ps->eventParms[i & (MAX_PS_EVENTS - 1)];
                /* NOT_FROM_ORIGINAL_SOURCE: validate this recovered client-module boundary input and state before use. */
                CG_EntityEvent(cent, event, qtrue, qtrue);

                cg.predictableEvents[i & (MAX_PREDICTED_EVENTS - 1)] = event;

                if (cg_showmiss.integer) {
                    CG_Printf("WARNING: changed predicted event\n");
                }
            }
        }
    }
}
