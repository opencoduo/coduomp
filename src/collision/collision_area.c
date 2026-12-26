#include "collision_area.h"

#include "qcommon/collision_map_types.h"
#include "collision_map_load.h"

#include <stdint.h>

void Com_Error(errorParm_t code, const char *format, ...);

/*
 * Complete area-portal flood subsystem.  The authoritative bodies agree on
 * all state changes, branches, error levels, and recursion:
 *
 *   CoDUOMP.exe   0x00425b90..0x00425d4c
 *   coduo_lnxded  0x08057890..0x08057b14
 *
 * The canonical CM_FloodArea_* spellings are exported by the Windows/Mac
 * engine family.  The former Linux recovered FloodArea_* names were local
 * reconstruction artifacts.
 */

void CM_FloodArea_r(int32_t areaNum, int32_t floodNum)
{
    collisionArea_t *const area = &cm.areas[areaNum];
    int32_t *portals;
    int32_t otherArea;

    if (area->floodValid == cm.floodvalid) {
        if (area->floodNum == floodNum) {
            return;
        }
        Com_Error(ERR_DROP, "\x15" "FloodArea_r: reflooded");
    }

    area->floodNum = floodNum;
    area->floodValid = cm.floodvalid;

    portals = &cm.areaPortals[areaNum * cm.numAreas];
    for (otherArea = 0; otherArea < cm.numAreas; ++otherArea) {
        if (portals[otherArea] > 0) {
            CM_FloodArea_r(otherArea, floodNum);
        }
    }
}

void CM_FloodAreaConnections(void)
{
    int32_t floodNum = 0;

    cm.floodvalid++;
    for (int32_t areaNum = 0; areaNum < cm.numAreas; ++areaNum) {
        if (cm.areas[areaNum].floodValid != cm.floodvalid) {
            floodNum++;
            CM_FloodArea_r(areaNum, floodNum);
        }
    }
}

void CM_AdjustAreaPortalState(int32_t area1, int32_t area2, qboolean open)
{
    if (area1 < 0 || area2 < 0) {
        return;
    }

    if (area1 >= cm.numAreas || area2 >= cm.numAreas) {
        Com_Error(ERR_DROP,
                  "\x15" "CM_ChangeAreaPortalState: bad area number");
    }

    if (open != qfalse) {
        cm.areaPortals[area1 * cm.numAreas + area2]++;
        cm.areaPortals[area2 * cm.numAreas + area1]++;
    } else if (cm.areaPortals[area2 * cm.numAreas + area1] != 0) {
        cm.areaPortals[area1 * cm.numAreas + area2]--;
        cm.areaPortals[area2 * cm.numAreas + area1]--;

        if (cm.areaPortals[area2 * cm.numAreas + area1] < 0) {
            Com_Error(ERR_DROP,
                      "\x15"
                      "CM_AdjustAreaPortalState: negative reference count");
        }
    }

    CM_FloodAreaConnections();
}

qboolean CM_AreasConnected(int32_t area1, int32_t area2)
{
    if (area1 < 0 || area2 < 0) {
        return qfalse;
    }
    return cm.areas[area1].floodNum == cm.areas[area2].floodNum;
}
