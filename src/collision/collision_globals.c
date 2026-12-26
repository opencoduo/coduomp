#include "collision_map_load.h"

#include <stddef.h>
#include <stdint.h>

clipMap_t cm; /* original 0x0494ddc0..0x04957f1b */
uint8_t *cmod_base; /* original 0x04957f1c */
int32_t cm_checksum; /* original 0x008d09a8 */
cvar_t *cm_noCurves; /* original 0x0494ddbc */
cvar_t *cm_playerCurveClip; /* original 0x04957f20 */

#if UINTPTR_MAX == UINT32_MAX
_Static_assert(offsetof(clipMap_t, numStaticModels) == 0x40,
               "i386 clipMap_t static-model count offset changed");
_Static_assert(offsetof(clipMap_t, numMaterials) == 0x48,
               "i386 clipMap_t material count offset changed");
_Static_assert(offsetof(clipMap_t, numEntityChars) == 0xa0,
               "i386 clipMap_t entity-string length offset changed");
_Static_assert(offsetof(clipMap_t, floodvalid) == 0xbc,
               "i386 clipMap_t flood counter offset changed");
_Static_assert(offsetof(clipMap_t, checkcount) == 0xc0,
               "i386 clipMap_t check counter offset changed");
_Static_assert(offsetof(clipMap_t, worldMins) == 0xc4,
               "i386 clipMap_t world bounds offset changed");
_Static_assert(offsetof(clipMap_t, box_brush) == 0xdc,
               "i386 clipMap_t box brush offset changed");
_Static_assert(offsetof(clipMap_t, box_model) == 0xe0,
               "i386 clipMap_t box model offset changed");
_Static_assert(offsetof(clipMap_t, worldSectorRoot) == 0x108,
               "i386 clipMap_t world-sector root offset changed");
_Static_assert(offsetof(clipMap_t, freeWorldSectors) == 0x130,
               "i386 clipMap_t free world-sector list offset changed");
_Static_assert(offsetof(clipMap_t, nullWorldSector) == 0x134,
               "i386 clipMap_t null world-sector offset changed");
_Static_assert(offsetof(clipMap_t, worldSectors) == 0x15c,
               "i386 clipMap_t world-sector pool offset changed");
_Static_assert(sizeof(clipMap_t) == 0xa15c,
               "i386 clipMap_t size changed");
#endif

