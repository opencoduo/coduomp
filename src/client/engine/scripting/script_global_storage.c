#include "script_runtime.h"

/*
 * NOT_FROM_ORIGINAL_SOURCE_STORAGE_FILE
 *
 * This is a portable source-level storage aggregation, not a claim that these
 * independently linked C objects reproduce the original executable's physical
 * global layout. The recovered script compiler, VM, string pool, and variable
 * allocator prove the state roles through their original machine-code
 * consumers; keeping their definitions together makes missing storage a link
 * error instead of allowing translation units to invent private copies. Exact
 * original addresses remain a separate recovery audit where they affect
 * behavior or ownership.
 */

uint8_t script_codeNeedsDeferredCheck;
int32_t script_codegenState;
int32_t script_codeDepth;
int32_t script_codeMaxStackDepth;
int32_t script_codeMaxLocalDepth;
size_t script_codeTempSize;
uint8_t *script_codeEmitPos;
uint8_t *script_codeLastOpcodePos;
uint32_t script_codeChecksum; /* original 0x0389fe44 */
uint8_t script_codeAddStringRefs;
uint16_t script_currentFunctionRoot;
script_code_string_fixup_t *script_codeStringFixups;

int32_t script_debugReportMode;
uint8_t script_runtimeActive;  /* original 0x0389fe4e */
uint32_t script_sourcePosTableCapacity[2];
uint32_t script_sourcePosTableCount[2];
script_source_pos_record_t *script_sourcePosTableBuffers[2];
uint32_t script_sourcePosPoolCapacity;
uint32_t script_sourcePosPoolCount;
uint32_t *script_sourcePosPool;
uint8_t *script_sourcePosLastCodePos;
uint32_t script_sourceCodePosCount;
uint32_t script_sourceFileCount;
uint32_t script_sourceFileCapacity;
script_source_file_record_t *script_sourceFiles;
/*
 * Original initialized-data value: no serialized source-file set is active.
 * ShutdownOpcodeLookup restores this sentinel after freeing saved sources.
 */
int32_t script_savedSourceFileCount =
    SCRIPT_SAVED_SOURCE_FILE_COUNT_NONE;
script_saved_source_file_t *script_savedSourceFiles;
uint8_t *script_codeTransferBase;
uint8_t *script_codeTransferEnd;
uint8_t *script_codeBase;
uint8_t *script_developerOpBuffer;
int32_t script_developerOpcodePatchCapacity;
uint8_t **script_developerOpcodePatchTable;
qboolean script_runtimeDeveloperScriptFlag;
uint8_t *script_vmFrameBackup[SCRIPT_FRAME_BACKUP_COUNT];
uint8_t script_frameBackupOpcode[SCRIPT_FRAME_BACKUP_COUNT];
int32_t script_pendingLoadCount;
scr_script_load_record_t *script_precacheScriptList;
uint16_t script_scriptHandles;
uint16_t script_codeObject;
uint8_t script_scriptsLoading;
uint8_t script_loadingAnimTree;
uint8_t *script_codeEnd;
int32_t xanim_poolPayloadSlot;
int32_t script_activeAnimTreeHandle; /* original 0x009d65c8 */
int32_t script_animCheckEnabled;
uint16_t script_animCurrentTreeRoot; /* original 0x009d65cc */
uint16_t script_currentTreeIndex; /* original 0x009d67a0 */
const char *script_animParseStart; /* original 0x009d5fb4 */
char *script_animParsePos; /* original 0x009d5fb8 */
int32_t script_animTreeCounts[SCRIPT_ANIM_SLOT_COUNT];
XAnim *script_animTrees[SCRIPT_ANIM_SLOT_COUNT][SCRIPT_ANIM_TREE_SLOT_COUNT];
uint16_t script_animTreeHandles[SCRIPT_ANIM_SLOT_COUNT]
                               [SCRIPT_ANIM_TREE_SLOT_COUNT];
uint16_t script_animTreeRoot;
const char *script_sourcePos;
const char *script_sourceFilename;
int32_t script_callStackDepth;
uint8_t *script_returnStack[32];
int32_t script_developerEnabled;
uint8_t script_forceErrorReport;
script_vm_callback_slot_t
    script_gameImportRoutines[SCRIPT_IMPORT_CALLBACK_COUNT];
script_vm_callback_slot_t
    script_exportCallbacks[SCRIPT_EXPORT_CALLBACK_COUNT];
script_variable_node_t script_varNodes[SCRIPT_VARIABLE_NODE_COUNT];
Variable script_variableIndirections[SCRIPT_VARIABLE_NODE_COUNT];
uint16_t script_entityTypeClassMapRoot;
uint16_t script_classMapRoot;
script_class_map_entry_t *script_entityTypeUsageRecords;
uint32_t script_entityTypeUsageCount;
uint16_t script_timeArrayHandle;
uint16_t script_pauseArrayHandle;
uint16_t script_levelObject;
uint16_t script_gameObject;
uint32_t script_currentTimeKey;
int32_t script_loopWatchdogWarningFlag;
uint16_t script_animObject;
uint16_t script_tempValueHandle;
uint32_t script_vmParamNum;
const char *script_errorMessage;
const char *script_errorSource;
int32_t script_errorParameterIndex;
const char *script_variableTypeNames[] = {
    "undefined",
    "string",
    "localized string",
    "vector",
    "float",
    "int",
    "codepos",
    "object",
    "key/value",
    "function",
    "stack",
    "animation",
    "thread",
    "entity",
    "struct",
    "array",
    "dead thread",
    "dead entity",
    "dead object",
};
VariableValue *script_valueStackTop;
VariableValue *script_stackTop;
uint32_t script_valueStackDepth;
VariableValue script_valueStack[SCRIPT_VALUE_STACK_COUNT];
uint32_t script_loopWatchdogTick;
script_variable_type_t script_coerceLeftType;
script_variable_type_t script_coerceRightType;
uint16_t *script_canonicalStrMap;
uint16_t script_stringCanonicalCount;
unsigned char *script_stringPoolBase;
uint8_t *script_vectorLocalPoolBase;
size_t script_vectorPoolByteCount;
uint8_t *script_memoryArenaEnd;
uint8_t *script_importFieldBuffer;
uint16_t *script_variableToObjectId;
uint16_t *script_idMap;
uint16_t script_savedObjectCount;
uint8_t *script_serializationCursor;
script_memory_block_t script_memoryBlocks[SCRIPT_MEMORY_BLOCK_COUNT];
uint8_t script_memoryBitWidthTable[256];
uint8_t script_memoryPopcountTable[256];
uint8_t script_memoryLogBits[256];
uint16_t script_memoryHead[17];
int32_t script_memoryNumBuckets;
int32_t script_memoryAllocatedCount;
script_string_hash_slot_t script_stringHashSlots[16384];
script_string_hash_slot_t *script_stringFreeHashSlot;
size_t script_codeSize;
script_code_offset_patch_t *script_breakPatchList;
script_code_offset_patch_t *script_continuePatchList;
uint8_t script_caseAllowed;
uint8_t script_caseAllowedInDeveloperBlock;
script_switch_case_record_t *script_caseRecordList;
uint8_t script_breakAllowed;
uint8_t script_breakAllowedInDeveloperBlock;
uint8_t script_continueAllowed;
uint8_t script_continueAllowedInDeveloperBlock;
