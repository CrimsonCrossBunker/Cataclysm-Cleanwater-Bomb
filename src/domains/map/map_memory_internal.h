#pragma once
#ifndef CATA_SRC_DOMAINS_MAP_MAP_MEMORY_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_MAP_MEMORY_INTERNAL_H

#include <string>

#include "domains/game/worldfactory.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "sim/world/world_runtime.h"

namespace ccb::internal::map_memory_split
{

inline constexpr int kMmSize = MAPSIZE * 2;

inline tripoint_abs_sm mmr_to_sm_copy( const tripoint &p )
{
    return tripoint_abs_sm( p.x * MM_REG_SIZE, p.y * MM_REG_SIZE, p.z );
}

inline cata_path find_mm_dir( const ccb::sim::WorldRuntime *world )
{
    return PATH_INFO::current_dimension_player_save_path( world ) + ".mm1";
}

inline std::string find_region_filename( const tripoint &p )
{
    return string_format( "%d.%d.%d.mmr", p.x, p.y, p.z );
}

inline bool world_compression_enabled( const ccb::sim::WorldRuntime *world )
{
    const WORLD *const cur = world != nullptr ? world->current_world() : nullptr;
    return cur != nullptr && cur->has_compression_enabled();
}

struct reg_coord_pair {
    tripoint reg;
    point_abs_sm sm_loc;

    explicit reg_coord_pair( const tripoint_abs_sm &p ) : sm_loc( p.xy() ) {
        reg = tripoint( sm_to_mmr_remain( sm_loc.x(), sm_loc.y() ), p.z() );
    }
};

} // namespace ccb::internal::map_memory_split

#endif // CATA_SRC_DOMAINS_MAP_MAP_MEMORY_INTERNAL_H
