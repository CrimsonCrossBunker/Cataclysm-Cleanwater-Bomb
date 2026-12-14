#pragma once

#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "map_helpers_tests.h"

#include <cstddef>

namespace lua_environment_test
{

inline std::size_t field_square_index( const point &offset )
{
    const int row = offset.y + 2;
    const int column = offset.x + 2;
    return static_cast<std::size_t>( row ) * 5 + static_cast<std::size_t>( column );
}

inline int loaded_adjacent_map_zlevel( map &here, const tripoint_bub_ms &center )
{
    for( const int z : {
             center.z() + 1, center.z() - 1
         } ) {
        if( here.inbounds_z( z ) &&
            map_meddler::get_submap_at_grid(
                here, tripoint_rel_sm{ center.x() / SEEX, center.y() / SEEY, z } ) != nullptr ) {
            return z;
        }
    }
    return center.z();
}

} // namespace lua_environment_test

#endif // CATA_ENABLE_LUA_PLATFORM
