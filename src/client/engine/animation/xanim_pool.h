#ifndef CODUOMP_XANIM_POOL_H
#define CODUOMP_XANIM_POOL_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

#include "animation/xanim.h"
#include "animation/xanim_compat.h"

struct DObj_s;

extern XAnimInfo xanim_infoPoolNodes[XANIM_POOL_NODE_COUNT];
extern uint16_t xanim_endNotifyHandle;
extern int32_t xanim_inUse;
extern int32_t xanim_highWater;
extern XAnimTree *xanim_curTree;
extern int32_t xanim_clientNotifyCount;
extern xanim_deferred_notify_t
    xanim_notifyList[XANIM_DEFERRED_NOTIFY_CAPACITY];

#endif
