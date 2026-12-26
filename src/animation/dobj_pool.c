#include "dobj.h"

#include "qcommon/q_memory.h"
#include "qcommon/qcommon_runtime_types.h"

#include <stdint.h>

int32_t com_skelTimeStamp;
int32_t objHint;
uint16_t serverObjMap[DOBJ_SERVER_HANDLE_COUNT];
uint8_t objAlloced[DOBJ_ALLOC_STATE_BYTES];
DObj objBuf[DOBJ_POOL_COUNT];
uint16_t clientObjMap[DOBJ_CLIENT_HANDLE_COUNT];
qboolean comDObjInitialized;

enum {
    DOBJ_CLIENT_OWNERSHIP = 1,
    DOBJ_SERVER_OWNERSHIP = 2,
    DOBJ_ANY_OWNERSHIP = DOBJ_CLIENT_OWNERSHIP | DOBJ_SERVER_OWNERSHIP
};

void Com_Error(errorParm_t code, const char *format, ...);

/*
 * Complete common DObj pool subsystem.  Windows CoDUOMP.exe retains the
 * accessors at 0x0043cf50..0x0043cf8b and the allocator/lifecycle cluster at
 * 0x0043cf90..0x0043d293.  Linux coduo_lnxded retains the same ten operations
 * at 0x08072593..0x08072a35.  Its former primary/secondary reconstruction
 * names correspond exactly to the original client/server tables: 1152 client
 * handles, 1024 server handles, and two ownership bits per 1024 pool slots.
 */

/* NOT_FROM_ORIGINAL_SOURCE: typed factoring of the packed two-bit ownership
 * arithmetic repeated by the original DObj pool functions. */
static uint8_t coduomp_dobj_ownership_mask(int32_t slot,
                                          uint8_t ownership)
{
    return (uint8_t)(ownership << ((slot & 3) * 2));
}

/* NOT_FROM_ORIGINAL_SOURCE: typed factoring of the repeated packed-bit test. */
static qboolean coduomp_dobj_slot_is_owned(int32_t slot)
{
    return (objAlloced[slot >> 2] &
            coduomp_dobj_ownership_mask(slot, DOBJ_ANY_OWNERSHIP)) != 0
               ? qtrue
               : qfalse;
}

/* NOT_FROM_ORIGINAL_SOURCE: typed factoring of the repeated packed-bit set. */
static void coduomp_dobj_set_ownership(int32_t slot,
                                      uint8_t ownership)
{
    objAlloced[slot >> 2] = (uint8_t)(
        objAlloced[slot >> 2] |
        coduomp_dobj_ownership_mask(slot, ownership));
}

/* NOT_FROM_ORIGINAL_SOURCE: typed factoring of the repeated packed-bit clear. */
static void coduomp_dobj_clear_ownership(int32_t slot,
                                        uint8_t ownership)
{
    objAlloced[slot >> 2] = (uint8_t)(
        objAlloced[slot >> 2] &
        (uint8_t)~coduomp_dobj_ownership_mask(slot, ownership));
}

void Com_InitDObj(void)
{
    Com_Memset(objAlloced, 0, sizeof(objAlloced));
    Com_Memset(clientObjMap, 0,
               sizeof(clientObjMap));
    Com_Memset(serverObjMap, 0,
               sizeof(serverObjMap));
    objHint = 1;
    comDObjInitialized = qtrue;
}

void Com_ShutdownDObj(void)
{
    if (comDObjInitialized != qfalse) {
        comDObjInitialized = qfalse;
    }
}

int32_t Com_GetFreeDObjIndex(void)
{
    int32_t slot;

    for (slot = objHint + 1;
         slot < DOBJ_POOL_COUNT; ++slot) {
        if (coduomp_dobj_slot_is_owned(slot) == qfalse) {
            objHint = slot;
            return slot;
        }
    }

    for (slot = 1; slot <= objHint; ++slot) {
        if (coduomp_dobj_slot_is_owned(slot) == qfalse) {
            objHint = slot;
            return slot;
        }
    }

    Com_Error(ERR_DROP, "\x15" "No free DObjs");
    return 0;
}

void Com_ClientDObjCreate(const DObjModel *models, uint16_t modelCount,
                          XAnimTree *runtimeTree,
                          int32_t entityNum, uint16_t gameId)
{
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if ((uint32_t)entityNum >= DOBJ_CLIENT_HANDLE_COUNT) {
        return;
    }

    const int32_t slot = Com_GetFreeDObjIndex();

    coduomp_dobj_set_ownership(slot, DOBJ_CLIENT_OWNERSHIP);
    clientObjMap[entityNum] = (uint16_t)slot;
    DObjCreate(models, modelCount, runtimeTree, &objBuf[slot], gameId);
}

void Com_ServerDObjCreate(const DObjModel *models, uint16_t modelCount,
                          XAnimTree *runtimeTree,
                          int32_t entityNum, uint16_t gameId)
{
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if ((uint32_t)entityNum >= DOBJ_SERVER_HANDLE_COUNT) {
        return;
    }

    const int32_t slot = Com_GetFreeDObjIndex();

    coduomp_dobj_set_ownership(slot, DOBJ_SERVER_OWNERSHIP);
    serverObjMap[entityNum] = (uint16_t)slot;
    DObjCreate(models, modelCount, runtimeTree, &objBuf[slot], gameId);
}

void Com_SafeClientDObjFree(int32_t entityNum,
                            qboolean releaseRuntimeTree)
{
    if ((uint32_t)entityNum >= DOBJ_CLIENT_HANDLE_COUNT) {
        return;
    }

    const int32_t slot =
        (int16_t)clientObjMap[entityNum];

    if (slot == 0) {
        return;
    }

    clientObjMap[entityNum] = 0;
    coduomp_dobj_clear_ownership(slot, DOBJ_CLIENT_OWNERSHIP);
    if (coduomp_dobj_slot_is_owned(slot) == qfalse) {
        DObjFree(&objBuf[slot], releaseRuntimeTree);
    }
}

void Com_SafeServerDObjFree(int32_t entityNum,
                            qboolean releaseRuntimeTree)
{
    if ((uint32_t)entityNum >= DOBJ_SERVER_HANDLE_COUNT) {
        return;
    }

    const int32_t slot =
        (int16_t)serverObjMap[entityNum];

    if (slot == 0) {
        return;
    }

    serverObjMap[entityNum] = 0;
    coduomp_dobj_clear_ownership(slot, DOBJ_SERVER_OWNERSHIP);
    if (coduomp_dobj_slot_is_owned(slot) == qfalse) {
        DObjFree(&objBuf[slot], releaseRuntimeTree);
    }
}

void Com_MirrorServerDObjsToClient(void)
{
    for (int32_t entityNum = 0;
         entityNum < DOBJ_SERVER_HANDLE_COUNT; ++entityNum) {
        Com_SafeClientDObjFree(entityNum, qfalse);

        const int32_t slot =
            (int16_t)serverObjMap[entityNum];
        clientObjMap[entityNum] = (uint16_t)slot;
        if (slot != 0) {
            coduomp_dobj_set_ownership(slot, DOBJ_CLIENT_OWNERSHIP);
        }
    }
}

DObj *Com_GetClientDObj(int32_t entityNum)
{
    if ((uint32_t)entityNum >= DOBJ_CLIENT_HANDLE_COUNT) {
        return NULL;
    }

    const int16_t handle =
        (int16_t)clientObjMap[entityNum];
    return handle != 0 ? &objBuf[handle] : NULL;
}

DObj *Com_GetServerDObj(int32_t entityNum)
{
    if ((uint32_t)entityNum >= DOBJ_SERVER_HANDLE_COUNT) {
        return NULL;
    }

    const int16_t handle =
        (int16_t)serverObjMap[entityNum];
    return handle != 0 ? &objBuf[handle] : NULL;
}

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(sizeof(serverObjMap) == 0x800,
               "server DObj handle table size changed");
_Static_assert(sizeof(objAlloced) == 0x100,
               "packed DObj allocation-state size changed");
_Static_assert(sizeof(clientObjMap) == 0x900,
               "client DObj handle table size changed");
#endif
