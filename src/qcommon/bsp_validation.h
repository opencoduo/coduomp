#ifndef QCOMMON_BSP_VALIDATION_H
#define QCOMMON_BSP_VALIDATION_H

#include "bsp_types.h"

#include <stdint.h>

enum {
    CODUO_BSP_VALIDATION_VALID = -1,
    CODUO_BSP_VALIDATION_SHORT_HEADER = -2
};

/* NOT_FROM_ORIGINAL_SOURCE: common security-validation helper for the
 * renderer, collision loader, and retained map-lump utilities. A nonnegative
 * result identifies the first negative length or nonempty lump whose signed
 * offset/length does not form a range inside the loaded file. Empty lumps do
 * not consume file bytes, and shipped/community maps can leave their unused
 * offsets outside the file. */
static inline int32_t coduo_compat_bsp_invalid_lump_index(
    const void *fileData, int32_t fileLength)
{
    if (fileData == NULL || fileLength < (int32_t)sizeof(dheader_t)) {
        return CODUO_BSP_VALIDATION_SHORT_HEADER;
    }

    const dheader_t *const header = (const dheader_t *)fileData;
    const uint32_t fileSize = (uint32_t)fileLength;

    for (int32_t lumpIndex = 0; lumpIndex < HEADER_LUMPS; ++lumpIndex) {
        const int32_t fileOffset = header->lumps[lumpIndex].fileofs;
        const int32_t lumpLength = header->lumps[lumpIndex].filelen;

        if (lumpLength == 0) {
            continue;
        }

        if (fileOffset < 0 || lumpLength < 0 ||
            (uint32_t)fileOffset > fileSize ||
            (uint32_t)lumpLength > fileSize - (uint32_t)fileOffset) {
            return lumpIndex;
        }
    }

    return CODUO_BSP_VALIDATION_VALID;
}

/* NOT_FROM_ORIGINAL_SOURCE: map loading retains the declared light count,
 * while the renderer supplies zeroes for unavailable light bytes. Permit that
 * bounded prefix only for loading; direct lump reads and rewrites stay strict.
 * Retain the file-size bound on the declared lighting allocation. */
static inline int32_t coduo_compat_bsp_invalid_load_lump_index(const void *fileData, int32_t fileLength)
{
    if (fileData == NULL || fileLength < (int32_t)sizeof(dheader_t))
        return CODUO_BSP_VALIDATION_SHORT_HEADER;

    dheader_t boundedHeader = *(const dheader_t *)fileData;
    lump_t *const lights = &boundedHeader.lumps[BSP_LUMP_LIGHTS];
    if (lights->filelen > 0 && lights->filelen <= fileLength &&
        lights->fileofs >= 0 && lights->fileofs <= fileLength) {
        const int32_t availableBytes = fileLength - lights->fileofs;
        if (lights->filelen > availableBytes)
            lights->filelen = availableBytes;
    }
    return coduo_compat_bsp_invalid_lump_index(&boundedHeader, fileLength);
}

/* NOT_FROM_ORIGINAL_SOURCE: recursive BSP node and AABB tree walks use one
 * native stack frame per level, so map trees are limited to this depth. The
 * deepest shipped node tree is 150 levels and the deepest AABB tree is 9. */
enum {
    CODUO_BSP_TREE_MAX_DEPTH = 8192
};

/* NOT_FROM_ORIGINAL_SOURCE: the caller has already proven that every child
 * node index exceeds its parent's and lies inside the node table. This adds
 * that no node has two parents, so each root walk visits a node at most once,
 * and that no node lies deeper than CODUO_BSP_TREE_MAX_DEPTH. nodeDepths is
 * nodeCount entries of caller scratch. A nonnegative result identifies the
 * first offending child node. */
static inline int32_t coduo_compat_bsp_invalid_node_tree_index(const dnode_t *nodes, int32_t nodeCount,
                                                               int32_t *nodeDepths)
{
    for (int32_t nodeIndex = 0; nodeIndex < nodeCount; ++nodeIndex)
        nodeDepths[nodeIndex] = 0;

    for (int32_t nodeIndex = 0; nodeIndex < nodeCount; ++nodeIndex) {
        /* A node no parent names (the root included) starts its own walk. */
        const int32_t depth = nodeDepths[nodeIndex] != 0 ? nodeDepths[nodeIndex] : 1;
        for (int32_t childIndex = 0; childIndex < 2; ++childIndex) {
            const int32_t child = nodes[nodeIndex].children[childIndex];
            if (child < 0)
                continue;
            if (nodeDepths[child] != 0 || depth >= CODUO_BSP_TREE_MAX_DEPTH)
                return child;
            nodeDepths[child] = depth + 1;
        }
    }

    return CODUO_BSP_VALIDATION_VALID;
}

#endif
