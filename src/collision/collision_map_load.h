#ifndef CODUO_COLLISION_MAP_LOAD_H
#define CODUO_COLLISION_MAP_LOAD_H

#include "qcommon/bsp_types.h"
#include "qcommon/collision_map_types.h"
#include "qcommon/qcommon_runtime_types.h"
#include "qcommon/server_runtime_types.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Complete collision-map loader state shared by the Windows client/listen
 * server and Linux dedicated engine.  The Windows addresses document the
 * original storage identity retained by the recovered client. */
/* Original clipMap_t: one object at CoDUOMP 0x0494ddc0, followed by
 * cmod_base.  Member offsets are the i386 layout; each comment keeps the
 * original address of the storage the member replaces. */
typedef struct clipMap_s {
    char name[MAX_QPATH];                       /* CoDUOMP 0x0494ddc0 */
    int32_t numStaticModels;                    /* CoDUOMP 0x0494de00 */
    worldSectorAreaLink_t *staticModelList;     /* CoDUOMP 0x0494de04 */
    int32_t numMaterials;                       /* CoDUOMP 0x0494de08 */
    dshader_t *materials;                       /* CoDUOMP 0x0494de0c */
    int32_t numBrushSides;                      /* CoDUOMP 0x0494de10 */
    collisionBrushSide_t *brushsides;           /* CoDUOMP 0x0494de14 */
    int32_t numPlanes;                          /* CoDUOMP 0x0494de18 */
    cplane_t *planes;                           /* CoDUOMP 0x0494de1c */
    int32_t numNodes;                           /* CoDUOMP 0x0494de20 */
    collisionNode_t *nodes;                     /* CoDUOMP 0x0494de24 */
    int32_t numLeafs;                           /* CoDUOMP 0x0494de28 */
    collisionLeaf_t *leafs;                     /* CoDUOMP 0x0494de2c */
    int32_t numLeafBrushes;                     /* CoDUOMP 0x0494de30 */
    int32_t *leafbrushes;                       /* CoDUOMP 0x0494de34 */
    int32_t numLeafSurfaces;                    /* CoDUOMP 0x0494de38 */
    int32_t *leafsurfaces;                      /* CoDUOMP 0x0494de3c */
    int32_t numSubModels;                       /* CoDUOMP 0x0494de40 */
    collisionModel_t *cmodels;                  /* CoDUOMP 0x0494de44 */
    int32_t numBrushes;                         /* CoDUOMP 0x0494de48 */
    collisionBrush_t *brushes;                  /* CoDUOMP 0x0494de4c */
    int32_t numClusters;                        /* CoDUOMP 0x0494de50 */
    int32_t clusterBytes;                       /* CoDUOMP 0x0494de54 */
    uint8_t *visibility;                        /* CoDUOMP 0x0494de58 */
    qboolean vised;                             /* CoDUOMP 0x0494de5c */
    int32_t numEntityChars;                     /* CoDUOMP 0x0494de60 */
    char *entityString;                         /* CoDUOMP 0x0494de64 */
    int32_t numAreas;                           /* CoDUOMP 0x0494de68 */
    collisionArea_t *areas;                     /* CoDUOMP 0x0494de6c */
    int32_t *areaPortals;                       /* CoDUOMP 0x0494de70 */
    int32_t numTerrainPatches;                  /* CoDUOMP 0x0494de74 */
    collisionTerrainPatch_t *terrainPatches;    /* CoDUOMP 0x0494de78 */
    int32_t floodvalid;                         /* CoDUOMP 0x0494de7c */
    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    int32_t checkcount;                         /* CoDUOMP 0x0494de80 */
    vec3_t worldMins;                           /* CoDUOMP 0x0494de84 */
    vec3_t worldMaxs;                           /* CoDUOMP 0x0494de90 */
    collisionBrush_t *box_brush;                /* CoDUOMP 0x0494de9c */
    collisionModel_t box_model;                 /* CoDUOMP 0x0494dea0 */
    worldSector_t worldSectorRoot;              /* CoDUOMP 0x0494dec8 */
    worldSector_t *freeWorldSectors;            /* CoDUOMP 0x0494def0 */
    worldSector_t nullWorldSector;              /* CoDUOMP 0x0494def4 */
    worldSector_t worldSectors[SERVER_WORLD_SECTOR_POOL_COUNT]; /* CoDUOMP 0x0494df1c */
} clipMap_t;

extern clipMap_t cm;                                /* CoDUOMP 0x0494ddc0 */
extern uint8_t *cmod_base;                       /* CoDUOMP 0x04957f1c */
extern int32_t cm_checksum;                         /* CoDUOMP 0x008d09a8 */
extern cvar_t *cm_noCurves;                         /* CoDUOMP 0x0494ddbc */
extern cvar_t *cm_playerCurveClip;                  /* CoDUOMP 0x04957f20 */

void CMod_LoadShaders(const lump_t *lump);
void CMod_LoadNodes(const lump_t *lump);
void CMod_LoadSubmodels(const lump_t *lump);
void CMod_LoadBrushes(const lump_t *brushLump,
                      const lump_t *brushSideLump);
void CMod_LoadLeafs(const lump_t *lump);
void CMod_LoadPlanes(const lump_t *lump);
void CMod_LoadLeafBrushes(const lump_t *lump);
void CMod_LoadLeafSurfaces(const lump_t *lump);
void CMod_LoadLeafCurvesAndTerrain(const lump_t *patchLump,
                                   const lump_t *vertexLump,
                                   const lump_t *indexLump);
void CMod_LoadEntityString(const lump_t *lump);
void CMod_LoadVisibility(const lump_t *lump);
void CM_LoadMap(const char *mapName, qboolean clientLoad,
                int32_t *checksum);
void CM_SaveLump(int32_t lumpIndex, const void *replacementData,
                 int32_t replacementLength, int32_t *checksum);
int32_t CM_LoadMapLump(int32_t lumpIndex, void **buffer);
void CM_FreeMapLump(void *buffer);

#ifdef __cplusplus
}
#endif

#endif
