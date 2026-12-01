#include "xmodel.h"

#include "animation_private.h"

#include <string.h>

enum {
    XMODEL_BONE_INDEX_NOT_FOUND = -1,
    XMODEL_LOD_NOT_FOUND = -1,
    XMODEL_TRIANGLE_INDEX_COUNT = XSURFACE_TRIANGLE_INDEX_COUNT
};

const char xmodel_defaultName[] = "DEFAULT";

/* This state is owned exclusively by the three public LOD-test accessors.
 * CoDUOMP.exe uses RVA 0x78d500 for the distance override, RVA 0x78d504 for
 * the enable byte and RVA 0x78d508 for 20-byte LOD records. coduo_lnxded uses
 * RVA 0x40e9c0, RVA 0x40e9bc and RVA 0x40e980, respectively. */
static qboolean xmodel_testLodsEnabled;
static float xmodel_testLodDistanceOverride;
static XModelLodInfo xmodel_testLodRecords[XMODEL_LOD_COUNT];

/*
 * Complete common XModel/XSurface accessor cluster.
 *
 * Windows authority: CoDUOMP.exe 0x0049e690..0x0049ee01, with
 * XSurfaceGetTris at 0x0049e7e0 and XModelGetName at 0x0049e8c0.
 * Linux authority: coduo_lnxded 0x080c3f5e..0x080c4657.
 * The different optimizer output retains the same field walks, signed count
 * domains, comparisons, and returned values.
 */

const char *XModelGetName(const XModel *model)
{
    return model->name;
}

int32_t XModelNumBones(const XModel *model)
{
    return model->info->parts->data.xmodelParts
        ->partNameTableSlot->partNameTable->count;
}

const uint16_t *XModelBoneNames(const XModel *model)
{
    return model->info->parts->data.xmodelParts
        ->partNameTableSlot->partNameTable->handles;
}

int32_t XModelGetBoneIndex(const XModel *model, uint16_t partName)
{
    const XModelPartNameTable *table =
        model->info->parts->data.xmodelParts
            ->partNameTableSlot->partNameTable;

    for (int32_t index = table->count - 1; index >= 0; --index) {
        if (table->handles[index] == partName) {
            return index;
        }
    }
    return XMODEL_BONE_INDEX_NOT_FOUND;
}

void XModelGetBounds(const XModel *model, vec3_t mins, vec3_t maxs)
{
    const XModelInfo *info = model->info;

    /* Copy each lane's bits in order, including when the vectors overlap,
     * without evaluating the stored floating-point values. */
    memmove(&mins[0], &info->mins[0], sizeof(mins[0]));
    memmove(&mins[1], &info->mins[1], sizeof(mins[1]));
    memmove(&mins[2], &info->mins[2], sizeof(mins[2]));
    memmove(&maxs[0], &info->maxs[0], sizeof(maxs[0]));
    memmove(&maxs[1], &info->maxs[1], sizeof(maxs[1]));
    memmove(&maxs[2], &info->maxs[2], sizeof(maxs[2]));
}

int32_t XModelGetSurfaces(const XModel *model, XSurface ***surfacesOut,
                          int32_t lodIndex)
{
    const XModelSurfsData *surfs =
        model->info->lodRecords[lodIndex].surfs->surfs;

    *surfacesOut = surfs->surfaces;
    return surfs->surfaceCount;
}

const char *XModelGetSurfaceName(const XModel *model,
                                 int32_t surfaceIndex, int32_t lodIndex)
{
    const XModelLodInfo *lod = &model->info->lodRecords[lodIndex];
    /* NOT_FROM_ORIGINAL_SOURCE: geometry may omit trailing material names.
     * Resolve those slots to the existing default without reading past the
     * authored name table. */
    if (surfaceIndex < 0 || surfaceIndex >= lod->surfaceCount) {
        return xmodel_defaultName;
    }
    const uint16_t name = lod->surfaceNameTable[surfaceIndex];

    return name != 0 ? SL_ConvertToString(name) : xmodel_defaultName;
}

XSurface *XSurfaceCloneSurface(const XSurface *surface,
                               xmodel_asset_alloc_fn alloc)
{
    XSurface *clone = alloc(sizeof(*clone));

    *clone = *surface;
    clone->optimizedDataATI = NULL;
    clone->optimizedDataNV = NULL;
    clone->texCoords = alloc(
        (size_t)((uint32_t)(int32_t)surface->vertexCount *
                 (uint32_t)sizeof(surface->texCoords[0])));
    memcpy(clone->texCoords, surface->texCoords,
           (size_t)((uint32_t)(int32_t)surface->vertexCount *
                    (uint32_t)sizeof(surface->texCoords[0])));
    return clone;
}

int32_t XSurfaceGetNumVerts(const XSurface *surface)
{
    return surface->vertexCount;
}

int32_t XSurfaceGetNumTris(const XSurface *surface)
{
    return surface->triangleCount;
}

int32_t XSurfaceTileMode(const XSurface *surface)
{
    return surface->tileMode;
}

void XSurfaceGetTris(const XSurface *surface,
                     XSurfaceTriangle *triangles, int16_t baseIndex)
{
    const int32_t triangleCount = surface->triangleCount;

    /* NOT_FROM_ORIGINAL_SOURCE: zero triangles are an empty copy; the packed
     * pair path below handles only complete pairs and a separate odd tail. */
    if (triangleCount <= 0) {
        return;
    }

    if (baseIndex == 0) {
        const uint32_t triangleBytes =
            (uint32_t)triangleCount *
            (uint32_t)sizeof(surface->triangles[0]);
        memcpy(triangles, surface->triangles, (size_t)triangleBytes);
        return;
    }

    const uint16_t truncatedBaseIndex = (uint16_t)baseIndex;
    const uint32_t packedBaseIndex =
        (uint32_t)truncatedBaseIndex |
        ((uint32_t)truncatedBaseIndex << 16);
    const uint8_t *sourceBytes = (const uint8_t *)surface->triangles;
    uint8_t *destinationBytes = (uint8_t *)triangles;
    uint32_t trianglePairCount = (uint32_t)triangleCount >> 1;

    while (trianglePairCount != 0) {
        for (int32_t packedLane = 0;
             packedLane < XMODEL_TRIANGLE_INDEX_COUNT; ++packedLane) {
            uint32_t packedIndices;

            memcpy(&packedIndices, sourceBytes, sizeof(packedIndices));
            packedIndices += packedBaseIndex;
            memcpy(destinationBytes, &packedIndices,
                   sizeof(packedIndices));
            sourceBytes += sizeof(packedIndices);
            destinationBytes += sizeof(packedIndices);
        }
        --trianglePairCount;
    }

    if ((triangleCount & 1) != 0) {
        for (int32_t index = 0;
             index < XMODEL_TRIANGLE_INDEX_COUNT; ++index) {
            uint16_t vertexIndex;

            memcpy(&vertexIndex, sourceBytes, sizeof(vertexIndex));
            vertexIndex = (uint16_t)((uint32_t)vertexIndex +
                                     (uint32_t)truncatedBaseIndex);
            memcpy(destinationBytes, &vertexIndex, sizeof(vertexIndex));
            sourceBytes += sizeof(vertexIndex);
            destinationBytes += sizeof(vertexIndex);
        }
    }
}

uint8_t *XSurfaceGetBlendInfoArray(const XSurface *surface)
{
    /* Windows returns this pointer in EAX.  Linux returns a one-pointer
     * aggregate through a hidden result slot (0x080c426a); the observable
     * payload is the same field and the retained Linux engine has no caller
     * that depends on the compiler-specific aggregate ABI. */
    return surface->vertexData.blendPrimaryStream;
}

vec2_t *XSurfaceGetTexCoordArray(const XSurface *surface)
{
    return surface->texCoords;
}

XSurfaceWeightedPoint *XSurfaceGetVertexInfoArray(
    const XSurface *surface)
{
    return surface->weightedPoints;
}

int32_t XSurfaceGetBoneIndex(const XSurface *surface)
{
    return surface->boneIndex;
}

void XSurfaceRemapTextureCoordinates(XSurface *surface,
                                     const vec2_t scale,
                                     const vec2_t offset,
                                     int32_t sourceUIndex,
                                     int32_t sourceVIndex)
{
    int32_t remainingVertices = surface->vertexCount;
    vec2_t *texCoord = surface->texCoords;

    /* NOT_FROM_ORIGINAL_SOURCE: process only the positive in-memory vertex
     * domain established by model loading. */
    while (remainingVertices > 0) {
        const float sourceV = (*texCoord)[sourceVIndex];
        const float sourceU = (*texCoord)[sourceUIndex];

        /* Products stay unstored until the offset add (0x0049e8a0..0x0049e8b8;
         * the inlined copy in R_FixupXModelTexCoords is 0x00517ad3..0x00517af3). */
        (*texCoord)[0] = offset[0] + (WIDE_FLOAT)scale[0] * sourceU;
        (*texCoord)[1] = offset[1] + (WIDE_FLOAT)scale[1] * sourceV;
        ++texCoord;
        --remainingVertices;
    }
}

int32_t XModelGetContents(const XModel *model)
{
    return model->info->contents;
}

int32_t XModelGetNumLods(const XModel *model)
{
    return model->info->lodCount;
}

int16_t XModelGetModelFileCount(const XModel *model)
{
    return model->info->modelFileCount;
}

void XModelSetTestLods(int32_t lodIndex, float distance)
{
    if (lodIndex == 0) {
        xmodel_testLodsEnabled = distance >= 0.0f ? qtrue : qfalse;
    }
    if (distance < 0.0f) {
        distance = 0.0f;
    }
    xmodel_testLodRecords[lodIndex].distance = distance;
}

void XModelSetTestLodDist(float distance)
{
    xmodel_testLodDistanceOverride = distance > 0.0f ? distance : 0.0f;
}

int32_t XModelGetLodForDist(const XModel *model, float distance)
{
    const XModelInfo *info = model->info;
    const XModelLodInfo *lodRecords = xmodel_testLodsEnabled
        ? xmodel_testLodRecords
        : info->lodRecords;

    if (xmodel_testLodDistanceOverride != 0.0f) {
        distance = xmodel_testLodDistanceOverride;
    }

    for (int32_t lodIndex = 0; lodIndex < info->lodCount; ++lodIndex) {
        if (lodRecords[lodIndex].distance == 0.0f ||
            distance < lodRecords[lodIndex].distance) {
            return lodIndex;
        }
    }
    return XMODEL_LOD_NOT_FOUND;
}
