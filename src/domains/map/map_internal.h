#ifndef CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H

#include "character_action_guard.h"
#include "map.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "vision_preparation.h"
#include <algorithm>
#include <limits>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <ostream>
#include <queue>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include "active_item_cache.h"
#include "ammo.h"
#include "ammo_effect.h"
#include "avatar.h"
#include "basecamp.h"
#include "bodypart.h"
#include "bresenham.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_type_traits.h"
#include "cata_utility.h"
#include "character.h"
#include "character_id.h"
#include "climate_seasons.h"
#include "clzones.h"
#include "colony.h"
#include "color.h"
#include "construction.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "coords_fwd.h"
#include "creature.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "do_turn.h"
#include "drawing_primitives.h"
#include "enums.h"
#include "explosion.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "finite_water.h"
#include "fragment_cloud.h"
#include "fungal_effects.h"
#include "game_constants.h"
#include "harvest.h"
#include "iexamine.h"
#include "smoking_rack.h"
#include "item.h"
#include "item_category.h"
#include "item_factory.h"
#include "item_group.h"
#include "item_location.h"
#include "item_source.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "lightmap.h"
#include "line.h"
#include "magic_ter_furn_transform.h"
#include "map_accessories.h"
#include "map_iterator.h"
#include "map_visibility.h"
#include "map_memory.h"
#include "map_selector.h"
#include "map_simulation_regions.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "mapgen.h"
#include "material.h"
#include "math_defines.h"
#include "mission.h"
#include "memory_fast.h"
#include "messages.h"
#include "mondeath.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "north_america.h"
#include "north_america_soil.h"
#include "options.h"
#include "domains/systems/output_text.h"
#include "overmap.h"
#include "overmap_map_data_cache.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pocket_type.h"
#include "power_network.h"
#include "profiling.h"
#include "projectile.h"
#include "ranged.h"
#include "relic.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "shadowcasting.h"
#include "sounds.h"
#include "string_formatter.h"
#include "submap.h"
#include "tileray.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weighted_list.h"

#define dbg(x) DebugLog((x),D_MAP) << __FILE__ << ":" << __LINE__ << ": "

namespace ccb::internal::map_split
{

template<typename Visitor>
void visit_tile_views( map &here, const tripoint_bub_ms &p, const Visitor &visit )
{
    visit( here, p );
    ccb::sim::WorldRuntime *const world = here.world();
    if( world == nullptr || world->mp_hooks() == nullptr ||
        !world->mp_hooks()->has_regions( *world ) || !here.has_loaded_submap( p ) ) {
        return;
    }
    const submap *const storage = here.unsafe_get_submap_at( p );
    const tripoint_abs_ms absolute = here.get_abs( p );
    world->mp_hooks()->visit_resident_maps( *world, here.bubble_map(), [&]( map & view ) {
        const tripoint_bub_ms local = view.get_bub( absolute );
        if( &view != &here && view.has_loaded_submap( local ) &&
            view.unsafe_get_submap_at( local ) == storage ) {
            visit( view, local );
        }
    } );
}

void add_vehicle_to_list( level_cache &ch, vehicle *veh );
void update_tile_index( std::vector<tripoint_bub_ms> &locations,
                        const tripoint_bub_ms &p, bool present );
bool is_replica_window( const map &terrain );
void memorize_terrain_at( map &here, avatar &you, const tripoint_bub_ms &p,
                          const std::array<bool, 5> &invisible );
void memorize_furniture_at( map &here, avatar &you, const tripoint_bub_ms &p,
                            const std::array<bool, 5> &invisible );
void memorize_trap_at( map &here, avatar &you, const tripoint_bub_ms &p,
                       const std::array<bool, 5> &invisible );
void memorize_part_con_at( map &here, avatar &you, const tripoint_bub_ms &p,
                           const std::array<bool, 5> &invisible );
void memorize_vpart_at( map &here, avatar &you, const tripoint_bub_ms &p,
                        const std::array<bool, 5> &invisible );

} // namespace ccb::internal::map_split

#endif // CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H
