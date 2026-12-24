// Source: uo_cgame_mp_x86.dll 0x30004d80

#include "client/cgame/client_recovered.h"

/* BG_DObjCreate forwards a model set to the client DObj create syscall. Retail
 * keeps this body although its callers inline the same trap. */
void BG_DObjCreate(const DObjModel *models, uint16_t numModels, XAnimTree *tree, int32_t handle)
{
    trap_DObjCreate(models, numModels, tree, handle);
}
