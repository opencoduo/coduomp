#include "collision_server_trace.h"

#include "collision_box_trace.h"
#include "collision_entity_traversal.h"
#include "collision_server_entity.h"
#include "collision_static_model_trace.h"
#include "math/q_math.h"
#include "server/engine/server_game_data.h"

#include <string.h>

enum {
    SV_TRACE_OWNER_NONE = -1,
    SV_SIGHT_TRACE_ENTITY_HIT = -1
};

/*
 * Complete public server trace-query cluster shared by the Windows
 * client/listen server and Linux dedicated server:
 *
 *   CoDUOMP.exe   0x00467c20..0x0046857c
 *   coduo_lnxded  0x0809afc9..0x0809bc1e
 *
 * World/static-model ordering, owner suppression, point/swept selection,
 * linked-entity traversal, and result construction agree.  The swept-work
 * setup blocks retain their proven platform spill patterns.  That is a
 * floating-point realization difference inside one original subsystem, not
 * separate client and dedicated-server ownership.
 */

void SV_Trace(trace_t *results, const vec3_t start, const vec3_t mins, const vec3_t maxs, const vec3_t end,
              int32_t passEntityNum, int32_t contentMask, qboolean capsule, qboolean useDObj,
              const uint8_t *dobjTracePartState, qboolean locational)
{
    trace_t trace;
    WIDE_FLOAT traceExtentRaw;

    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (passEntityNum != ENTITYNUM_NONE &&
        (passEntityNum < 0 || passEntityNum >= sv_numGentities || passEntityNum >= MAX_GENTITIES)) {
        passEntityNum = ENTITYNUM_NONE;
    }

    if (!mins) {
        mins = vec3_origin;
    }
    if (!maxs) {
        maxs = vec3_origin;
    }

    memset(&trace, 0, sizeof(trace));
    trace.fraction = 1.0f;
    CM_BoxTrace(&trace, start, end, mins, maxs, 0, contentMask, capsule);
    trace.entityNum = trace.fraction != 1.0f ? ENTITYNUM_WORLD : ENTITYNUM_NONE;
    if (trace.fraction == 0.0f) {
        *results = trace;
        return;
    }

    if (locational) {
        CM_PointTraceStaticModels(&trace, start, end, contentMask);
        if (trace.fraction == 0.0f) {
            *results = trace;
            return;
        }
    }

    /* Both originals evaluate one flat x87 chain, rather than three
     * separately rounded axis differences. */
    traceExtentRaw = ((((WIDE_FLOAT)maxs[0] - (WIDE_FLOAT)mins[0]) + (WIDE_FLOAT)maxs[1]) - (WIDE_FLOAT)mins[1]
                      + (WIDE_FLOAT)maxs[2])
        - (WIDE_FLOAT)mins[2];
    if (traceExtentRaw == 0.0L) {
        cmPointTraceWork_t clip;

        clip.bestTrace = trace;
        clip.contentsMask = contentMask;
        clip.start[0] = start[0];
        clip.start[1] = start[1];
        clip.start[2] = start[2];
        clip.end[0] = end[0];
        clip.end[1] = end[1];
        clip.end[2] = end[2];
        clip.passEntityNum = passEntityNum;
        clip.useDObj = useDObj;
        clip.dobjTracePartState = dobjTracePartState;
        if (passEntityNum != ENTITYNUM_NONE) {
            clip.passOwnerNum = SV_GentityNum(passEntityNum)->ownerNum;
            if (clip.passOwnerNum == ENTITYNUM_NONE) {
                clip.passOwnerNum = SV_TRACE_OWNER_NONE;
            }
        } else {
            clip.passOwnerNum = SV_TRACE_OWNER_NONE;
        }

        CM_PointTraceToEntities(&clip);
        *results = clip.bestTrace;
    } else {
        cmClipMoveWork_t clip;
        WIDE_FLOAT halfXRaw;
        float halfX;
        WIDE_FLOAT halfYRaw;
        float halfY;
        float deltaZ;
        WIDE_FLOAT halfZRaw;
        float halfZ;
        float centerX;
        WIDE_FLOAT centerYRaw;
        float centerZSum;
        WIDE_FLOAT centerZRaw;

        clip.bestTrace = trace;
        clip.contentsMask = contentMask;
        clip.passEntityNum = passEntityNum;
        clip.capsule = capsule;
        if (passEntityNum != ENTITYNUM_NONE) {
            clip.passOwnerNum = SV_GentityNum(passEntityNum)->ownerNum;
            if (clip.passOwnerNum == ENTITYNUM_NONE) {
                clip.passOwnerNum = SV_TRACE_OWNER_NONE;
            }
        } else {
            clip.passOwnerNum = SV_TRACE_OWNER_NONE;
        }

        /* CoDUOMP.exe 0x00467d2f..0x00467f91 retains selected PC=53
         * intermediates; the X half-size and Y/Z center paths are not the same
         * sequence of binary32 spills used by the dedicated binary. */
        halfXRaw = ((WIDE_FLOAT)maxs[0] - (WIDE_FLOAT)mins[0]) * 0.5L;
        halfX = (float)halfXRaw;
        halfYRaw = ((WIDE_FLOAT)maxs[1] - (WIDE_FLOAT)mins[1]) * 0.5L;
        halfY = (float)halfYRaw;
        deltaZ = (float)((WIDE_FLOAT)maxs[2] - (WIDE_FLOAT)mins[2]);
        halfZRaw = (WIDE_FLOAT)deltaZ * 0.5L;
        halfZ = (float)halfZRaw;
        clip.mins[0] = (float)-halfXRaw;
        clip.mins[1] = -halfY;
        clip.mins[2] = (float)-halfZRaw;
        clip.maxs[0] = halfX;
        clip.maxs[1] = halfY;
        clip.maxs[2] = halfZ;
        /* Windows 0x00467ef3..0x00467f09 pads the stored binary32 X half-size and the
         * x87-live Y half-size. */
        clip.expandedHalfSize[0] = (float)((WIDE_FLOAT)halfX + 1.0L);
        clip.expandedHalfSize[1] = (float)(halfYRaw + 1.0L);
        clip.expandedHalfSize[2] = (float)(halfZRaw + 1.0L);

        centerX = (float)(((WIDE_FLOAT)maxs[0] + (WIDE_FLOAT)mins[0]) * 0.5L);
        centerYRaw = ((WIDE_FLOAT)maxs[1] + (WIDE_FLOAT)mins[1]) * 0.5L;
        centerZSum = (float)((WIDE_FLOAT)maxs[2] + (WIDE_FLOAT)mins[2]);
        centerZRaw = (WIDE_FLOAT)centerZSum * 0.5L;
        clip.start[0] = start[0] + centerX;
        clip.start[1] = (float)((WIDE_FLOAT)start[1] + centerYRaw);
        clip.start[2] = (float)((WIDE_FLOAT)start[2] + centerZRaw);
        clip.end[0] = end[0] + centerX;
        clip.end[1] = (float)((WIDE_FLOAT)end[1] + centerYRaw);
        clip.end[2] = (float)((WIDE_FLOAT)end[2] + centerZRaw);

        CM_ClipMoveToEntities(&clip);

        if (clip.bestTrace.fraction < trace.fraction) {
            /* Windows retains the X/Y deltas; Z and all Linux deltas are rounded
             * to binary32 before interpolation.  Windows 0x00467fe2..0x00467fed
             * keeps the Z product and sum live until the endpoint store. */
            const WIDE_FLOAT deltaX = (WIDE_FLOAT)end[0] - (WIDE_FLOAT)start[0];
            const WIDE_FLOAT deltaY = (WIDE_FLOAT)end[1] - (WIDE_FLOAT)start[1];
            const float deltaZ = end[2] - start[2];
            clip.bestTrace.endpos[0] = (float)(deltaX * (WIDE_FLOAT)clip.bestTrace.fraction + (WIDE_FLOAT)start[0]);
            clip.bestTrace.endpos[1] = (float)(deltaY * (WIDE_FLOAT)clip.bestTrace.fraction + (WIDE_FLOAT)start[1]);
            clip.bestTrace.endpos[2] = (float)((WIDE_FLOAT)deltaZ * (WIDE_FLOAT)clip.bestTrace.fraction
                                               + (WIDE_FLOAT)start[2]);
        }
        *results = clip.bestTrace;
    }
}

void SV_SightTrace(int32_t *traceResult, const vec3_t start,
                   const vec3_t mins, const vec3_t maxs, const vec3_t end,
                   int32_t passEntityNum, int32_t passOwnerNum,
                   int32_t contentMask, qboolean capsule)
{
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (passEntityNum != ENTITYNUM_NONE &&
        (passEntityNum < 0 || passEntityNum >= sv_numGentities ||
         passEntityNum >= MAX_GENTITIES)) {
        passEntityNum = ENTITYNUM_NONE;
    }
    if (passOwnerNum != ENTITYNUM_NONE &&
        (passOwnerNum < 0 || passOwnerNum >= sv_numGentities ||
         passOwnerNum >= MAX_GENTITIES)) {
        passOwnerNum = ENTITYNUM_NONE;
    }

    const float *const traceMins = mins != NULL ? mins : vec3_origin;
    const float *const traceMaxs = maxs != NULL ? maxs : vec3_origin;

    *traceResult = CM_BoxSightTrace(
        *traceResult, start, end, traceMins, traceMaxs,
        0, contentMask, capsule);
    if (*traceResult != 0) {
        return;
    }

    int32_t passEntityOwnerNum = SV_TRACE_OWNER_NONE;
    if (passEntityNum != ENTITYNUM_NONE) {
        const int32_t ownerNum = SV_GentityNum(passEntityNum)->ownerNum;
        if (ownerNum != ENTITYNUM_NONE) {
            passEntityOwnerNum = ownerNum;
        }
    }

    int32_t passOwnerOwnerNum = SV_TRACE_OWNER_NONE;
    if (passOwnerNum != ENTITYNUM_NONE) {
        const int32_t ownerNum = SV_GentityNum(passOwnerNum)->ownerNum;
        if (ownerNum != ENTITYNUM_NONE) {
            passOwnerOwnerNum = ownerNum;
        }
    }

    const WIDE_FLOAT traceExtentRaw =
        ((((WIDE_FLOAT)traceMaxs[0] - (WIDE_FLOAT)traceMins[0]) +
          (WIDE_FLOAT)traceMaxs[1]) -
         (WIDE_FLOAT)traceMins[1] + (WIDE_FLOAT)traceMaxs[2]) -
        (WIDE_FLOAT)traceMins[2];
    if (traceExtentRaw == 0.0L) {
        cmPointSightTraceWork_t work;

        work.start[0] = start[0];
        work.start[1] = start[1];
        work.start[2] = start[2];
        work.end[0] = end[0];
        work.end[1] = end[1];
        work.end[2] = end[2];
        work.passEntityNum = passEntityNum;
        work.passOwnerNum = passOwnerNum;
        work.passEntityOwnerNum = passEntityOwnerNum;
        work.passOwnerOwnerNum = passOwnerOwnerNum;
        work.contentsMask = contentMask;

        *traceResult = CM_PointSightTraceToEntities(&work);
        return;
    }

    cmClipSightTraceWork_t work;
    const WIDE_FLOAT halfXRaw =
        ((WIDE_FLOAT)traceMaxs[0] - (WIDE_FLOAT)traceMins[0]) * 0.5L;
    const float halfX = (float)halfXRaw;
    const WIDE_FLOAT halfYRaw =
        ((WIDE_FLOAT)traceMaxs[1] - (WIDE_FLOAT)traceMins[1]) * 0.5L;
    const float halfY = (float)halfYRaw;
    const float deltaZ = (float)(
        (WIDE_FLOAT)traceMaxs[2] - (WIDE_FLOAT)traceMins[2]);
    const WIDE_FLOAT halfZRaw = (WIDE_FLOAT)deltaZ * 0.5L;
    const float halfZ = (float)halfZRaw;
    work.mins[0] = (float)-halfXRaw;
    work.mins[1] = -halfY;
    work.mins[2] = (float)-halfZRaw;
    work.maxs[0] = halfX;
    work.maxs[1] = halfY;
    work.maxs[2] = halfZ;
    /* Windows 0x00468265..0x0046827b pads the stored binary32 X half-size and the
     * x87-live Y half-size. */
    work.expandedHalfSize[0] = (float)((WIDE_FLOAT)halfX + 1.0L);
    work.expandedHalfSize[1] = (float)(halfYRaw + 1.0L);
    work.expandedHalfSize[2] = (float)(halfZRaw + 1.0L);

    const float centerX = (float)(
        ((WIDE_FLOAT)traceMaxs[0] + (WIDE_FLOAT)traceMins[0]) * 0.5L);
    const WIDE_FLOAT centerYRaw =
        ((WIDE_FLOAT)traceMaxs[1] + (WIDE_FLOAT)traceMins[1]) * 0.5L;
    const float centerZSum = (float)(
        (WIDE_FLOAT)traceMaxs[2] + (WIDE_FLOAT)traceMins[2]);
    const WIDE_FLOAT centerZRaw = (WIDE_FLOAT)centerZSum * 0.5L;
    work.start[0] = start[0] + centerX;
    work.start[1] = (float)((WIDE_FLOAT)start[1] + centerYRaw);
    work.start[2] = (float)((WIDE_FLOAT)start[2] + centerZRaw);
    work.end[0] = end[0] + centerX;
    work.end[1] = (float)((WIDE_FLOAT)end[1] + centerYRaw);
    work.end[2] = (float)((WIDE_FLOAT)end[2] + centerZRaw);

    work.passEntityNum = passEntityNum;
    work.passOwnerNum = passOwnerNum;
    work.passEntityOwnerNum = passEntityOwnerNum;
    work.passOwnerOwnerNum = passOwnerOwnerNum;
    work.contentsMask = contentMask;
    work.capsule = capsule;

    *traceResult = CM_ClipSightTraceToEntities(&work);
}

int32_t SV_SightTraceToEntity(
    const vec3_t start, const vec3_t mins,
    const vec3_t maxs, const vec3_t end,
    int32_t entityNum, int32_t contentMask,
    qboolean capsule)
{
    /* NOT_FROM_ORIGINAL_SOURCE: preserve this recovered boundary's validated input, state, and compatibility invariants. */
    if (entityNum < 0 || entityNum >= sv_numGentities ||
        entityNum >= MAX_GENTITIES) {
        return 0;
    }

    sharedEntity_t *const gentity = SV_GentityNum(entityNum);
    if ((gentity->contents & contentMask) == 0) {
        return 0;
    }

    WIDE_FLOAT traceAbsMin[3];
    WIDE_FLOAT traceAbsMax[3];
    for (int32_t axis = 0; axis < 3; ++axis) {
        /* CoDUOMP selects this arm for start < end and unordered input. The
         * Linux port spells the test as ordered start < end; finite inputs
         * agree, so retain the main-platform Windows behavior. */
        if (!(start[axis] >= end[axis])) {
            traceAbsMin[axis] = ((WIDE_FLOAT)start[axis] + mins[axis]) - 1.0L;
            traceAbsMax[axis] = ((WIDE_FLOAT)end[axis] + maxs[axis]) + 1.0L;
        } else {
            traceAbsMin[axis] = ((WIDE_FLOAT)end[axis] + mins[axis]) - 1.0L;
            traceAbsMax[axis] = ((WIDE_FLOAT)start[axis] + maxs[axis]) + 1.0L;
        }
        /* Windows 0x0046833f..0x004683f8 keeps the X bounds on the x87
         * stack for the overlap test and stores the Y and Z bounds as
         * binary32. */
        if (axis != 0) {
            traceAbsMin[axis] = (float)traceAbsMin[axis];
            traceAbsMax[axis] = (float)traceAbsMax[axis];
        }
    }

    if (traceAbsMax[0] < gentity->absMin[0] ||
        traceAbsMax[1] < gentity->absMin[1] ||
        traceAbsMax[2] < gentity->absMin[2] ||
        gentity->absMax[0] < traceAbsMin[0] ||
        gentity->absMax[1] < traceAbsMin[1] ||
        gentity->absMax[2] < traceAbsMin[2]) {
        return 0;
    }

    const float *const angles =
        gentity->bmodel != qfalse ? gentity->currentAngles : vec3_origin;
    const int32_t hit = CM_TransformedBoxSightTrace(
        0, start, end, mins, maxs,
        SV_ClipHandleForEntity(gentity), contentMask,
        gentity->currentOrigin, angles, capsule);
    return hit != 0 ? SV_SIGHT_TRACE_ENTITY_HIT : 0;
}
