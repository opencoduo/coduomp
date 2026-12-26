#include "collision_server_entity.h"

#include "compat/coduo_fp_conversion.h"
#include "collision_box_trace.h"
#include "collision_leaf_queries.h"
#include "collision_queries.h"
#include "collision_world_sector.h"
#include "animation/dobj.h"
#include "math/q_math.h"
#include "server/engine/server_game_data.h"

enum {
    SV_WORLD_LINK_LEAF_COUNT = 128,
    SV_WORLD_SOLID_COMPONENT_MIN = 1,
    SV_WORLD_SOLID_COMPONENT_MAX = 255,
    SV_WORLD_SOLID_ZDOWN_SHIFT = 8,
    SV_WORLD_SOLID_ZUP_SHIFT = 16
};

static const float sv_snapVectorEpsilon = 0.0000010000001f;

void Com_DPrintf(const char *format, ...);

/*
 * Complete server-entity world-registration cluster shared by the Windows
 * client/listen server and Linux dedicated server.  The authoritative bodies
 * are CoDUOMP.exe 0x00466f50..0x00467549 and coduo_lnxded
 * 0x08099ca0..0x0809a58d.  Their state changes, bounds, leaf/cluster walks,
 * DObj selection, and world-sector calls agree.  The snap spill and integer
 * conversion result-width differences are retained at their exact sites.
 */

int32_t SV_ClipHandleForEntity(const sharedEntity_t *entity)
{
    if (entity->bmodel != qfalse) {
        return CM_InlineModel(entity->entityState.index);
    }

    if (entity->svFlags & SVF_CAPSULE) {
        return CM_TempBoxModel(entity->mins, entity->maxs, entity->contents, qtrue);
    }
    return CM_TempBoxModel(entity->mins, entity->maxs, entity->contents, qfalse);
}

/*
 * CoDUOMP.exe 0x0045c860..0x0045c904 and coduo_lnxded
 * 0x0808e247..0x0808e2e8 perform the same model lookup, six bound stores,
 * bmodel/content assignments, and final relink.  Windows inlines the model
 * accessors; Linux calls them, which does not change their contract.
 */
void SV_SetBrushModel(sharedEntity_t *entity)
{
    const int32_t model = CM_InlineModel(entity->entityState.index);

    CM_ModelBounds(model, entity->mins, entity->maxs);
    entity->bmodel = qtrue;
    entity->contents = -1;
    SV_LinkEntity(entity);
}

/*
 * CoDUOMP.exe 0x0045cc30..0x0045cc82 and coduo_lnxded
 * 0x0808e6dc..0x0808e758 both trace the requested box from vec3_origin to
 * itself against the entity model with all contents enabled, then return the
 * transformed trace's byte-sized startsolid result.
 */
qboolean SV_EntityContact(const vec3_t mins, const vec3_t maxs,
                          const sharedEntity_t *entity, qboolean capsule)
{
    trace_t trace;
    const int32_t clipHandle = SV_ClipHandleForEntity(entity);

    CM_TransformedBoxTraceExternal(
        &trace, vec3_origin, vec3_origin, mins, maxs, clipHandle, -1,
        entity->currentOrigin, entity->currentAngles, capsule);
    return trace.startsolid != 0 ? qtrue : qfalse;
}

void SV_UnlinkEntity(sharedEntity_t *entity)
{
    svEntity_t *const serverEntity = SV_SvEntityForGentity(entity);

    entity->linked = qfalse;
    CM_UnlinkEntity(serverEntity);
}

void SnapAngles(vec3_t vector)
{
    for (int32_t axis = 0; axis < 3; ++axis) {
        const int32_t rounded = FastRound(vector[axis]);

        /* CoDUOMP.exe 0x00467021 keeps the difference and its square live
         * under the process PC=53 policy until the binary32 comparison. */
        const WIDE_FLOAT difference =
            (WIDE_FLOAT)rounded - (WIDE_FLOAT)vector[axis];
        if (difference * difference <
            (WIDE_FLOAT)sv_snapVectorEpsilon) {
            vector[axis] = (float)rounded;
        }
    }
}

void SV_LinkEntity(sharedEntity_t *entity)
{
    int32_t leafs[SV_WORLD_LINK_LEAF_COUNT];
    int32_t cluster;
    int32_t numLeafs;
    int32_t i, j, k;
    int32_t area;
    int32_t lastLeaf;
    float *origin;
    float *angles;
    svEntity_t *serverEntity;
    DObj *dobj;
    vec2_t mins;
    vec2_t maxs;
    vec3_t modelMins;
    vec3_t modelMaxs;
    float max;

    serverEntity = SV_SvEntityForGentity(entity);

    if (entity->bmodel) {
        entity->entityState.solid = SOLID_BMODEL;
    } else if (entity->contents & (CONTENTS_SOLID | CONTENTS_BODY)) {
        /* Windows consumes the low dword of `_ftol2`'s signed-qword result;
         * Linux stores a signed dword under a temporary truncate control word.
         * The shared adapter preserves the Windows invalid result.
         * These three operation graphs contain only exact float/integer
         * widening and addition/subtraction before the conversion. */
        i = coduo_fp_to_i32_extended((WIDE_FLOAT)entity->maxs[0]);
        if (i < SV_WORLD_SOLID_COMPONENT_MIN) {
            i = SV_WORLD_SOLID_COMPONENT_MIN;
        }
        if (i > SV_WORLD_SOLID_COMPONENT_MAX) {
            i = SV_WORLD_SOLID_COMPONENT_MAX;
        }

        j = coduo_fp_to_i32_extended(1.0L - (WIDE_FLOAT)entity->mins[2]);
        if (j < SV_WORLD_SOLID_COMPONENT_MIN) {
            j = SV_WORLD_SOLID_COMPONENT_MIN;
        }
        if (j > SV_WORLD_SOLID_COMPONENT_MAX) {
            j = SV_WORLD_SOLID_COMPONENT_MAX;
        }

        k = coduo_fp_to_i32_extended((WIDE_FLOAT)entity->maxs[2] + 32.0L);
        if (k < SV_WORLD_SOLID_COMPONENT_MIN) {
            k = SV_WORLD_SOLID_COMPONENT_MIN;
        }
        if (k > SV_WORLD_SOLID_COMPONENT_MAX) {
            k = SV_WORLD_SOLID_COMPONENT_MAX;
        }
        entity->entityState.solid = (k << SV_WORLD_SOLID_ZUP_SHIFT) | (j << SV_WORLD_SOLID_ZDOWN_SHIFT) | i;
    } else {
        entity->entityState.solid = 0;
    }

    SnapAngles(entity->currentAngles);

    angles = entity->currentAngles;
    origin = entity->currentOrigin;

    if (entity->bmodel && (angles[0] != 0.0f || angles[1] != 0.0f || angles[2] != 0.0f)) {
        max = RadiusFromBounds(entity->mins, entity->maxs);
        for (i = 0; i < 3; i++) {
            entity->absMin[i] = origin[i] - max;
            entity->absMax[i] = origin[i] + max;
        }
    } else {
        for (i = 0; i < 3; i++) {
            entity->absMin[i] = origin[i] + entity->mins[i];
            entity->absMax[i] = origin[i] + entity->maxs[i];
        }
    }

    entity->absMin[0] -= 1.0f;
    entity->absMin[1] -= 1.0f;
    entity->absMin[2] -= 1.0f;
    entity->absMax[0] += 1.0f;
    entity->absMax[1] += 1.0f;
    entity->absMax[2] += 1.0f;

    serverEntity->numClusters = 0;
    serverEntity->lastCluster = 0;
    serverEntity->areaNum = -1;
    serverEntity->areaNum2 = -1;

    numLeafs = CM_BoxLeafnums(entity->absMin, entity->absMax, leafs, SV_WORLD_LINK_LEAF_COUNT, &lastLeaf);
    if (!numLeafs) {
        CM_UnlinkEntity(serverEntity);
        return;
    }

    for (i = 0; i < numLeafs; i++) {
        area = CM_LeafArea(leafs[i]);
        if (area != -1) {
            if (serverEntity->areaNum != -1 && serverEntity->areaNum != area) {
                if (serverEntity->areaNum2 != -1 && serverEntity->areaNum2 != area && sv.state == SS_LOADING) {
                    Com_DPrintf("Object %i touching 3 areas at %f %f %f\n", entity->entityState.number, (double)entity->absMin[0],
                                (double)entity->absMin[1], (double)entity->absMin[2]);
                }
                serverEntity->areaNum2 = area;
            } else {
                serverEntity->areaNum = area;
            }
        }
    }

    serverEntity->numClusters = 0;
    for (i = 0; i < numLeafs; i++) {
        cluster = CM_LeafCluster(leafs[i]);
        if (cluster != -1) {
            serverEntity->clusterNums[serverEntity->numClusters] = cluster;
            serverEntity->numClusters++;
            if (serverEntity->numClusters == MAX_ENT_CLUSTERS) {
                break;
            }
        }
    }

    if (i != numLeafs) {
        serverEntity->lastCluster = CM_LeafCluster(lastLeaf);
    }

    entity->linked = qtrue;

    if (!entity->contents) {
        CM_UnlinkEntity(serverEntity);
        return;
    }

    dobj = Com_GetServerDObj(entity->entityState.number);
    if (dobj && (entity->svFlags & SVF_DOBJ_BOUNDS_MASK)) {
        if (entity->svFlags & SVF_DOBJ_USE_DEFAULT_BOUNDS) {
            mins[0] = origin[0] + sv_defaultEntityClipMins[0];
            mins[1] = origin[1] + sv_defaultEntityClipMins[1];
            maxs[0] = origin[0] + sv_defaultEntityClipMaxs[0];
            maxs[1] = origin[1] + sv_defaultEntityClipMaxs[1];
        } else {
            DObjGetBounds(dobj, modelMins, modelMaxs);
            mins[0] = origin[0] + modelMins[0];
            mins[1] = origin[1] + modelMins[1];
            maxs[0] = origin[0] + modelMaxs[0];
            maxs[1] = origin[1] + modelMaxs[1];
        }
        CM_LinkEntity(serverEntity, mins, maxs);
        return;
    }

    CM_LinkEntity(serverEntity, entity->absMin, entity->absMax);
}
