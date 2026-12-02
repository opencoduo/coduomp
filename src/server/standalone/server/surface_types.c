#include "surface_types.h"

#include "qcommon/q_collision_types.h"
#include "qcommon/q_string.h"

#include <stddef.h>

/* Material names in surface-type order (SURFACE_TYPE_BARK .. ASPHALT), as in
 * the original Win32 infoParms table at 0x005ce4c8. */
static const char *const surfaceTypeNames[SURFACE_TYPE_COUNT - 1] = {
    "bark", "brick", "carpet", "cloth", "concrete", "dirt", "flesh",
    "foliage", "glass", "grass", "gravel", "ice", "metal", "mud", "paper",
    "plaster", "rock", "sand", "snow", "water", "wood", "asphalt"
};

static const char surfaceTypeDefaultName[] = "default";

/* Source: CoDUOMP.exe Com_SurfaceTypeFromName 0x0043d760..0x0043d7b3:
 * "default" is type 0, a material name is its table position plus one, and
 * any other name is invalid. */
int32_t SurfaceTypeFromName(const char *name)
{
    if (Q_strcasecmp(name, surfaceTypeDefaultName) == 0)
        return SURFACE_TYPE_DEFAULT;

    for (size_t index = 0; index < SURFACE_TYPE_COUNT - 1; ++index) {
        if (Q_strcasecmp(name, surfaceTypeNames[index]) == 0)
            return (int32_t)index + SURFACE_TYPE_BARK;
    }

    return SURFACE_TYPE_INVALID;
}

/* Source: CoDUOMP.exe Com_SurfaceTypeToName 0x0043d7c0..0x0043d7d8. */
const char *SurfaceTypeToName(int32_t surfaceType)
{
    if (surfaceType > SURFACE_TYPE_DEFAULT && surfaceType < SURFACE_TYPE_COUNT)
        return surfaceTypeNames[surfaceType - SURFACE_TYPE_BARK];
    return surfaceTypeDefaultName;
}
