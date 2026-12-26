#ifndef CODUO_XANIM_PRIVATE_H
#define CODUO_XANIM_PRIVATE_H

#include <stddef.h>
#include <string.h>

#include "server/standalone/bindings/coduo_engine_structs.h"
#include "scripting/script_anim.h"
#include "animation/xanim.h"
#include "animation/xanim_asset_load.h"
#include "animation/xanim_compat.h"
#include "animation/xanim_eval.h"

extern XAnimTree *xanim_curTree;
extern int32_t xanim_clientNotifyCount;
extern xanim_deferred_notify_t
    xanim_notifyList[XANIM_DEFERRED_NOTIFY_CAPACITY];
extern uint16_t xanim_endNotifyHandle;
extern int16_t xanim_serverNowFrame;
extern float xanim_evalCurrentTime;
extern uint16_t xanim_evalRootName;
extern int16_t xanim_evalFromFrame;
extern float xanim_evalBaseTime;
extern float xanim_noteTime;
extern float xanim_evalTimeStep;
extern int16_t xanim_serverLastFrame;
extern float xanim_notifyEndTime;
extern XAnimInfo xanim_infoPoolNodes[XANIM_POOL_NODE_COUNT];
extern int32_t xanim_highWater;
extern int32_t xanim_inUse;
XAnim *Scr_GetAnims(uint32_t treeIndex);
const char *XAnimGetAnimTreeDebugName(XAnim *tree);

#endif
