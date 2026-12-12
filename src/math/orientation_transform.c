#include "q_math.h"


#include <stdint.h>


/*
 * Complete orientation transform bank.  The 0x138-byte Windows cluster is
 * byte-identical in all four authoritative images:
 *
 *   CoDUOMP.exe                 0x004506f0..0x00450828
 *   uo_cgame_mp_x86.dll        0x3004f4e0..0x3004f618
 *   uo_ui_mp_x86.dll           0x40007510..0x40007648
 *   uo_game_mp_x86.dll         0x20058d00..0x20058e38
 *
 * The Linux engine functions at 0x08087ab5, 0x08087b63, 0x08087bfe, and
 * 0x08087ca7 have the same instruction-level arithmetic as the game-module
 * functions at RVAs 0x0009474a, 0x000947f8, 0x00094893, and 0x0009493c.
 * Linux deliberately stores the origin-relative position deltas as binary32;
 * Windows keeps those three values live in x87 registers.  The platforms also
 * retain different addition orders, so each platform body remains whole.
 */


void OrientationPosToWorldPos(const orientation_t *orientation,
                              const vec3_t position, vec3_t worldPosition)
{
    for (int32_t component = 0; component < 3; ++component) {
        worldPosition[component] = (float)(
            (((WIDE_FLOAT)orientation->axis[2][component] * position[2] +
              (WIDE_FLOAT)orientation->axis[0][component] * position[0]) +
             (WIDE_FLOAT)orientation->axis[1][component] * position[1]) +
            (WIDE_FLOAT)orientation->origin[component]);
    }
}

void OrientationDirToWorldDir(const orientation_t *orientation,
                              const vec3_t direction, vec3_t worldDirection)
{
    for (int32_t component = 0; component < 3; ++component) {
        worldDirection[component] = (float)(
            ((WIDE_FLOAT)orientation->axis[2][component] * direction[2] +
             (WIDE_FLOAT)orientation->axis[0][component] * direction[0]) +
            (WIDE_FLOAT)orientation->axis[1][component] * direction[1]);
    }
}

void OrientationPosFromWorldPos(const orientation_t *orientation,
                                const vec3_t worldPosition, vec3_t position)
{
    const WIDE_FLOAT translated0 =
        (WIDE_FLOAT)worldPosition[0] - orientation->origin[0];
    const WIDE_FLOAT translated1 =
        (WIDE_FLOAT)worldPosition[1] - orientation->origin[1];
    const WIDE_FLOAT translated2 =
        (WIDE_FLOAT)worldPosition[2] - orientation->origin[2];

    for (int32_t component = 0; component < 3; ++component) {
        position[component] = (float)(
            ((WIDE_FLOAT)orientation->axis[component][2] * translated2 +
             (WIDE_FLOAT)orientation->axis[component][1] * translated1) +
            (WIDE_FLOAT)orientation->axis[component][0] * translated0);
    }
}

void OrientationDirFromWorldDir(const orientation_t *orientation,
                                const vec3_t worldDirection, vec3_t direction)
{
    for (int32_t component = 0; component < 3; ++component) {
        direction[component] = (float)(
            ((WIDE_FLOAT)orientation->axis[component][2] * worldDirection[2] +
             (WIDE_FLOAT)orientation->axis[component][0] * worldDirection[0]) +
            (WIDE_FLOAT)orientation->axis[component][1] * worldDirection[1]);
    }
}
