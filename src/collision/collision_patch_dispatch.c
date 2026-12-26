#include "collision_patch_dispatch.h"

#include "collision_patch_trace.h"
#include "collision_terrain_dispatch.h"
#include "collision_trace_bounds.h"

#include <stdint.h>


extern dshader_t *cm_materials;

/*
 * Complete terrain-patch dispatch pair:
 *
 *   CoDUOMP.exe  CM_TraceThroughPatch      0x004269f0..0x00426a74
 *                CM_SightTraceThroughPatch 0x00428aa0..0x00428ad1
 *   coduo_lnxded CM_TraceThroughPatch      0x08058e30..0x08058f08
 *                CM_SightTraceThroughPatch 0x0805b60b..0x0805b67b
 *
 * Both binaries use +0x24 for the curved-grid patchCollide_t and +0x28 for
 * the indexed terrain triangle soup, and install the same material metadata
 * only when the delegated trace lowers the fraction.  Windows uses signaling
 * FCOMP for that last comparison while Linux uses quiet FUCOMPP; only that
 * floating-point status difference requires platform selection.
 */
void CM_TraceThroughPatch(traceWork_t *tw, const collisionTerrainPatch_t *patch)
{
    float oldFrac;

    if (!CM_TraceWorkIntersectsBounds(tw, patch->bounds[0], patch->bounds[1])) {
        return;
    }

    oldFrac = tw->trace.fraction;

    if (patch->curveCollide) {
        CM_TraceThroughPatchCollide(tw, patch->curveCollide);
    } else {
        CM_TraceThroughTerrainCollide(tw, patch->terrainCollide);
    }

    if (tw->trace.fraction < oldFrac) {
        tw->trace.surfaceFlags = cm_materials[patch->materialIndex].surfaceFlags;
        tw->trace.contents = patch->contents;
        tw->trace.material = cm_materials[patch->materialIndex].shader;
    }
}

qboolean CM_SightTraceThroughPatch(
    const traceWork_t *traceWork,
    const collisionTerrainPatch_t *terrainPatch)
{
    /* Preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (CM_TraceWorkIntersectsBounds(traceWork, terrainPatch->bounds[0],
                                     terrainPatch->bounds[1]) == qfalse) {
        return qtrue;
    }

    if (terrainPatch->curveCollide != NULL) {
        return CM_SightTraceThroughPatchCollide(
            traceWork, terrainPatch->curveCollide);
    }

    return CM_SightTraceThroughTerrainCollide(
        traceWork, terrainPatch->terrainCollide);
}
