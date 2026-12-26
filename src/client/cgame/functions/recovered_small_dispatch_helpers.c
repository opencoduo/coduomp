// Source: uo_cgame_mp_x86.dll at the RVAs noted below.
// Evidence: corresponding cgame_mp/mcode/uo_cgame_mp_x86/FUN_*.mcode records.

#include "client/cgame/client_recovered.h"
#include "client/cgame/globals.h"
#include "compat/coduo_native_x87.h"

#include <math.h>
#include <string.h>

void CG_UpdateCvars(void) /* 0x3002b260 */
{
    int32_t i;
    const cvarTable_t *cv;

    for (i = 0, cv = cg_cvarTable; i < CG_CVAR_TABLE_COUNT; i++, cv++) {
        trap_Cvar_Update(cv->vmCvar);
    }
    cgame_compat_update_presentation_cvars();
    cgame_compat_configure_screen_scales();
}

/* The Mac CG_VoiceChatListForClient is the corresponding selector used by
 * CG_VoiceChatLocal; this Windows leaf selects one of the two voice-chat lists
 * from the client's animation/team state. */
cgVoiceChatTable_t *CG_VoiceChatListForClient(int32_t clientNum) /* 0x30039fc0 */
{
    /* The leaf itself performs the target dword IMUL lookup with no check;
     * callers own the client-number domain. */
    const clientInfo_t *state = cgame_compat_unchecked_clientinfo(&bgs.clientinfo[0], clientNum);

    if (!state->infoValid) {
        return &cg_voiceChatTables[0];
    }
    if (state->team == TEAM_AXIS) {
        return &cg_voiceChatTables[0];
    }
    return &cg_voiceChatTables[1];
}

void CG_TransitionEntity(centity_t *cent) /* 0x3003c9a0 */
{
    cent->currentState = cent->nextState;
    cent->currentValid = 1;
    CG_CheckEvents(cent);
}
