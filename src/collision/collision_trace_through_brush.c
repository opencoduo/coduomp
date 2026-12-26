#include "collision_brush_traces.h"


extern dshader_t *cm_materials;


/*
 * Complete swept-volume brush clipping primitive:
 *
 *   CoDUOMP.exe  0x00426a80..0x0042721b
 *   coduo_lnxded 0x08058f0a..0x08059874
 *
 * Both bodies clip the same enter/leave interval and select the same side.
 * Windows retains selected end distances and quotient comparisons at PC=53;
 * Linux stores those intermediates as binary32 under PC=64.  The separate
 * complete bodies preserve the original spill boundaries.
 */

void CM_TraceThroughBrush(traceWork_t *tw, const collisionBrush_t *brush)
{
    const float enterEpsilon = 0.125f;
    int32_t i;
    const cplane_t *plane;
    WIDE_FLOAT dist;
    float enterFrac;
    float leaveFrac;
    float d1;
    WIDE_FLOAT d2;
    float f;
    WIDE_FLOAT leaveDelta;
    qboolean allsolid;
    float sign;
    const collisionBrushSide_t *leadside;
    const float *bounds;
    qboolean maxsPass;
    const collisionBrushSide_t *side;
    int32_t sideCount;
    WIDE_FLOAT t;
    WIDE_FLOAT frac;
    WIDE_FLOAT enterCandidate;
    float workOffset;
    const float *offset;
    cplane_t axialPlane = {0};
    collisionBrushSide_t axialSide = {
        &axialPlane, 0
    };
    WIDE_FLOAT startp[3];
    vec3_t endp;

    enterFrac = 0.0f;
    leaveFrac = tw->trace.fraction;
    allsolid = qtrue;
    leadside = NULL;
    sign = -1.0f;
    bounds = brush->mins;
    maxsPass = qfalse;

    for (;;) {
        for (i = 0; i < 3; i++) {
            workOffset = tw->sphere.use ? tw->sphereExtents[i] : tw->maxs[i];
            /* 0x426af0..0x426aff and 0x426e80..0x426e8c keep the bound
             * difference and signed product wide until this binary32 store. */
            d1 = (float)(((WIDE_FLOAT)tw->start[i] - bounds[i]) * sign - workOffset);
            d2 = ((WIDE_FLOAT)tw->end[i] - bounds[i]) * sign - workOffset;

            if (d1 > 0.0f) {
                f = (float)((WIDE_FLOAT)d1 - d2);

                if (d2 > 0.0L) {
                    if (f <= 0.0f || d2 >= (WIDE_FLOAT)enterEpsilon) {
                        return;
                    }
                    allsolid = qfalse;
                }

                frac = (WIDE_FLOAT)d1 - enterEpsilon;
                if ((WIDE_FLOAT)enterFrac * f < frac) {
                    /* 0x00426b8d/0x00426de4 stores the quotient as the next
                     * enter fraction, but compares the retained x87 value. */
                    enterCandidate = frac / f;
                    enterFrac = (float)enterCandidate;
                    if ((WIDE_FLOAT)leaveFrac <= enterCandidate) {
                        return;
                    }
                } else if (leadside) {
                    continue;
                }

                axialPlane.normal[0] = 0.0f;
                axialPlane.normal[1] = 0.0f;
                axialPlane.normal[2] = 0.0f;
                axialPlane.normal[i] = sign;
                axialSide.materialIndex = brush->axialMaterialIndices[maxsPass * 3 + i];
                leadside = &axialSide;
            } else if (d2 > 0.0L) {
                leaveDelta = (WIDE_FLOAT)d1 - d2;

                allsolid = qfalse;
                if ((WIDE_FLOAT)leaveFrac * leaveDelta < d1) {
                    leaveFrac = (float)((WIDE_FLOAT)d1 / leaveDelta);
                    if (leaveFrac <= enterFrac) {
                        return;
                    }
                }
            }
        }

        if (maxsPass) {
            break;
        }
        sign = 1.0f;
        bounds = brush->maxs;
        maxsPass = qtrue;
    }

    sideCount = brush->nonAxialSideCount;
    side = brush->nonAxialSides;
    while (sideCount) {
        plane = side->plane;

        if (tw->sphere.use) {
            dist = (WIDE_FLOAT)plane->dist + tw->sphere.radius;
            t = ((WIDE_FLOAT)plane->normal[2] * tw->sphere.offset[2] + (WIDE_FLOAT)plane->normal[0] * tw->sphere.offset[0])
                + (WIDE_FLOAT)plane->normal[1] * tw->sphere.offset[1];

            if (t > 0.0L) {
                for (i = 0; i < 3; i++) {
                    startp[i] = (WIDE_FLOAT)tw->start[i] - tw->sphere.offset[i];
                    endp[i] = tw->end[i] - tw->sphere.offset[i];
                }
            } else {
                for (i = 0; i < 3; i++) {
                    startp[i] = (WIDE_FLOAT)tw->start[i] + tw->sphere.offset[i];
                    endp[i] = tw->end[i] + tw->sphere.offset[i];
                }
            }

            d1 = (float)((startp[2] * plane->normal[2] + startp[1] * plane->normal[1]) + startp[0] * plane->normal[0] - dist);
            d2 = ((WIDE_FLOAT)endp[2] * plane->normal[2] + (WIDE_FLOAT)endp[1] * plane->normal[1])
                + (WIDE_FLOAT)endp[0] * plane->normal[0] - dist;
        } else {
            offset = tw->offsets[plane->signbits];
            dist = (WIDE_FLOAT)plane->dist
                - (((WIDE_FLOAT)offset[2] * plane->normal[2] + (WIDE_FLOAT)offset[0] * plane->normal[0])
                   + (WIDE_FLOAT)offset[1] * plane->normal[1]);
            d1 = (float)(((WIDE_FLOAT)tw->start[1] * plane->normal[1] + (WIDE_FLOAT)tw->start[0] * plane->normal[0])
                         + (WIDE_FLOAT)tw->start[2] * plane->normal[2] - dist);
            d2 = ((WIDE_FLOAT)tw->end[1] * plane->normal[1] + (WIDE_FLOAT)tw->end[2] * plane->normal[2])
                + (WIDE_FLOAT)tw->end[0] * plane->normal[0] - dist;
        }

        if (d1 > 0.0f) {
            f = (float)((WIDE_FLOAT)d1 - d2);

            if (d2 > 0.0L) {
                if (f <= 0.0f || d2 >= (WIDE_FLOAT)enterEpsilon) {
                    return;
                }
                allsolid = qfalse;
            }

            frac = (WIDE_FLOAT)d1 - enterEpsilon;
            if ((WIDE_FLOAT)enterFrac * f < frac) {
                /* 0x00426f17/0x004270e4 follows the same retained quotient
                 * rule for arbitrary brush sides. */
                enterCandidate = frac / f;
                enterFrac = (float)enterCandidate;
                if ((WIDE_FLOAT)leaveFrac <= enterCandidate) {
                    return;
                }
                leadside = side;
            } else if (!leadside) {
                leadside = side;
            }
        } else if (d2 > 0.0L) {
            leaveDelta = (WIDE_FLOAT)d1 - d2;

            allsolid = qfalse;
            if ((WIDE_FLOAT)leaveFrac * leaveDelta < d1) {
                leaveFrac = (float)((WIDE_FLOAT)d1 / leaveDelta);
                if (leaveFrac <= enterFrac) {
                    return;
                }
            }
        }

        sideCount--;
        side++;
    }

    tw->trace.contents = brush->contents;
    if (!leadside) {
        tw->trace.startsolid = qtrue;
        if (allsolid) {
            tw->trace.allsolid = qtrue;
            tw->trace.fraction = 0.0f;
        }
        return;
    }

    tw->trace.fraction = enterFrac;
    for (i = 0; i < 3; i++) {
        tw->trace.normal[i] = leadside->plane->normal[i];
    }
    tw->trace.surfaceFlags = cm_materials[leadside->materialIndex].surfaceFlags;
    tw->trace.material = cm_materials[leadside->materialIndex].shader;
}
