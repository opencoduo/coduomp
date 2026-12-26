#include "xanim_pool.h"
#include "animation/xanim_eval.h"

/* CoDUOMP.exe-owned XAnim runtime storage.  The shared runtime subsystem
 * consumes these through the common declarations in animation_private.h. */
XAnimInfo xanim_infoPoolNodes[XANIM_POOL_NODE_COUNT]; /* 0x00b6ad10 */
uint16_t xanim_endNotifyHandle;
int32_t xanim_inUse;
int32_t xanim_highWater;
XAnimTree *xanim_curTree;
float xanim_evalCurrentTime;
int16_t xanim_serverLastFrame;
float xanim_notifyEndTime;
float xanim_evalTimeStep;
int16_t xanim_evalFromFrame;
float xanim_evalBaseTime;
float xanim_noteTime;
int16_t xanim_serverNowFrame;
uint16_t xanim_evalRootName;
int32_t xanim_clientNotifyCount;
xanim_deferred_notify_t
    xanim_notifyList[XANIM_DEFERRED_NOTIFY_CAPACITY];
uint16_t xanim_rootTreeHandle;
int32_t xanim_evalPartCount;
uint32_t xanim_usedBits[DOBJ_PART_BITSET_WORD_COUNT];
uint32_t xanim_ignoreBits[DOBJ_PART_BITSET_WORD_COUNT];
uint8_t xanim_leafOutputMode;
int32_t xanim_evalPoolWeightSelector;
DObj *xanim_currentEvalState;
int32_t xanim_evalChildCount;
XModel **xanim_animChildRefs;
size_t xanim_bytes;
