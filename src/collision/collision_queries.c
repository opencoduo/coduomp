#include "collision_queries.h"

#include "qcommon/q_shared_types.h"

#include <stddef.h>
#include <stdint.h>

extern int32_t cm_numSubModels;
extern collisionModel_t *cm_models;
extern int32_t cm_numClusters;
extern char *cm_entityString;
extern collisionLeaf_t *cm_leafs;
extern collisionNode_t *cm_nodes;
extern int32_t cm_numBrushes;
extern collisionBrush_t *cm_brushes;
extern collisionBrush_t *cm_boxBrush;
extern collisionModel_t cm_boxModel;
extern int32_t cm_numLeafBrushes;
extern int32_t *cm_leafbrushes;
extern int32_t cm_clusterBytes;
extern uint8_t *cm_visibility;
extern qboolean cm_visibilityLoaded;
extern cplane_t *cm_planes;

void Com_Error(errorParm_t code, const char *format, ...);

/*
 * Collision-model and public query core shared by the Windows client/listen
 * server and Linux dedicated server.  The retained model-handle blocks are
 * CoDUOMP.exe 0x0041d7e0..0x0041da7e and coduo_lnxded
 * 0x0804bc58..0x0804c018.  The short metadata accessors agree directly after
 * relocation and ABI scheduling are removed.  Supporting Mac symbols provide
 * the canonical CM_ClipHandleToModel, CM_InlineModel, CM_NumInlineModels,
 * CM_EntityString, CM_LeafCluster, CM_LeafArea, CM_InitBoxHull,
 * CM_TempBoxModel, CM_TempBoxModelContents, CM_ModelBounds, and
 * CM_SignbitsForNormal names.
 */

const collisionModel_t *CM_ClipHandleToModel(int32_t handle)
{
    if (handle < 0) {
        Com_Error(ERR_DROP,
                  "\x15" "CM_ClipHandleToModel: bad handle %i", handle);
    }

    if (handle < cm_numSubModels) {
        return &cm_models[handle];
    }

    if (handle == CM_TEMP_BOX_MODEL_HANDLE ||
        handle == CM_TEMP_CAPSULE_MODEL_HANDLE) {
        return &cm_boxModel;
    }

    if (handle < CM_MAX_CLIP_HANDLE) {
        Com_Error(ERR_DROP,
                  "\x15"
                  "CM_ClipHandleToModel: bad handle %i < %i < %i",
                  cm_numSubModels, handle, CM_MAX_CLIP_HANDLE);
    }

    Com_Error(ERR_DROP,
              "\x15" "CM_ClipHandleToModel: bad handle %i",
              handle + CM_MAX_CLIP_HANDLE);
    return NULL;
}

int32_t CM_InlineModel(int32_t modelNum)
{
    if (modelNum < 0 || modelNum >= cm_numSubModels) {
        Com_Error(ERR_DROP, "\x15" "CM_InlineModel: bad number");
    }
    return modelNum;
}

int32_t CM_NumClusters(void)
{
    return cm_numClusters;
}

int32_t CM_NumInlineModels(void)
{
    return cm_numSubModels;
}

char *CM_EntityString(void)
{
    return cm_entityString;
}

int32_t CM_LeafCluster(int32_t leafNum)
{
    return cm_leafs[leafNum].cluster;
}

int32_t CM_LeafArea(int32_t leafNum)
{
    return cm_leafs[leafNum].area;
}

void CM_InitBoxHull(void)
{
    cm_boxBrush = &cm_brushes[cm_numBrushes];
    cm_boxBrush->nonAxialSideCount = 0;
    cm_boxBrush->nonAxialSides = NULL;
    cm_boxBrush->contents = -1;
    cm_boxBrush->axialMaterialIndices[0] = -1;
    cm_boxBrush->axialMaterialIndices[1] = -1;
    cm_boxBrush->axialMaterialIndices[2] = -1;
    cm_boxBrush->axialMaterialIndices[3] = -1;
    cm_boxBrush->axialMaterialIndices[4] = -1;
    cm_boxBrush->axialMaterialIndices[5] = -1;

    cm_boxModel.leaf.numLeafBrushes = 1;
    cm_boxModel.leaf.firstLeafBrush = cm_numLeafBrushes;
    cm_leafbrushes[cm_numLeafBrushes] = cm_numBrushes;
}

int32_t CM_TempBoxModel(const vec3_t mins, const vec3_t maxs, int32_t contents, qboolean capsule)
{
    int32_t axis;

    for (axis = 0; axis < 3; ++axis) {
        cm_boxModel.mins[axis] = mins[axis];
        cm_boxModel.maxs[axis] = maxs[axis];
        cm_boxBrush->mins[axis] = mins[axis];
        cm_boxBrush->maxs[axis] = maxs[axis];
    }

    cm_boxBrush->contents = contents;
    return capsule ? CM_TEMP_CAPSULE_MODEL_HANDLE : CM_TEMP_BOX_MODEL_HANDLE;
}

int32_t CM_TempBoxModelContents(void)
{
    return cm_boxBrush->contents;
}

void CM_ModelBounds(int32_t modelHandle, vec3_t mins, vec3_t maxs)
{
    const collisionModel_t *cmod;
    int32_t axis;

    cmod = CM_ClipHandleToModel(modelHandle);
    for (axis = 0; axis < 3; ++axis) {
        mins[axis] = cmod->mins[axis];
        maxs[axis] = cmod->maxs[axis];
    }
}

uint32_t CM_SignbitsForNormal(const vec3_t normal)
{
    uint32_t signbits = 0;
    int32_t axis;
    for (axis = 0; axis < 3; ++axis) {
        if (normal[axis] < 0.0f) {
            signbits |= UINT32_C(1) << axis;
        }
    }
    return signbits;
}

/*
 * CoDUOMP.exe 0x004256a0 compares the live x87 subtract/dot result.  The Linux
 * body at 0x08057184 stores that value to binary32 at 0x080571d0/0x08057205
 * and reloads it before the branch.  Keep this genuine result-affecting split
 * at the whole-function boundary.
 */
int32_t CM_PointLeafnum_r(const vec3_t point, int32_t nodeNum)
{
    const collisionNode_t *node;
    const cplane_t *plane;
    WIDE_FLOAT distance;

    while (nodeNum >= 0) {
        node = &cm_nodes[nodeNum];
        plane = node->plane;
        if (plane->type < 3) {
            distance = (WIDE_FLOAT)point[plane->type] - (WIDE_FLOAT)plane->dist;
        } else {
            distance = (((WIDE_FLOAT)plane->normal[2] * (WIDE_FLOAT)point[2] + (WIDE_FLOAT)plane->normal[1] * (WIDE_FLOAT)point[1])
                        + (WIDE_FLOAT)plane->normal[0] * (WIDE_FLOAT)point[0])
                - (WIDE_FLOAT)plane->dist;
        }
        if (distance < 0.0L) {
            nodeNum = node->children[1];
        } else {
            nodeNum = node->children[0];
        }
    }
    return -1 - nodeNum;
}

int32_t CM_PointLeafnum(const vec3_t point)
{
    return CM_PointLeafnum_r(point, 0);
}

const uint8_t *CM_ClusterPVS(int32_t cluster)
{
    /* CoDUOMP.exe 0x00425b60; coduo_lnxded 0x0805784e.  Invalid clusters and
     * an absent visibility lump both select row zero's base. */
    if (cluster < 0 || cluster >= cm_numClusters ||
        cm_visibilityLoaded == qfalse) {
        return cm_visibility;
    }
    return cm_visibility + cluster * cm_clusterBytes;
}

cplane_t *CM_PlaneForIndex(int32_t planeIndex)
{
    /* CoDUOMP.exe 0x0042bba0; coduo_lnxded 0x0805f986. */
    return &cm_planes[planeIndex];
}
