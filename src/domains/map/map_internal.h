#ifndef CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H

#include "domains/character/character_action_guard.h"
#include "domains/map/map.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/vision_preparation.h"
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
#include "domains/items/active_item_cache.h"
#include "domains/items/ammo.h"
#include "domains/items/ammo_effect.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/map/bresenham.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_type_traits.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/worldgen/climate_seasons.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/map/coords_fwd.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/do_turn.h"
#include "domains/map/drawing_primitives.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/map/finite_water.h"
#include "domains/combat/fragment_cloud.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/game_constants.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/crafting/smoking_rack.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/systems/magic_ter_furn_transform.h"
#include "domains/map/map_accessories.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_visibility.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/missions/mission.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mondeath.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pocket_type.h"
#include "domains/map/power_network.h"
#include "domains/systems/profiling.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/items/relic.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/scent_map.h"
#include "domains/map/shadowcasting.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/systems/weighted_list.h"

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
void memorize_terrain_at( map &here, Character &you, const tripoint_bub_ms &p,
                          const std::array<bool, 5> &invisible );
void memorize_furniture_at( map &here, Character &you, const tripoint_bub_ms &p,
                            const std::array<bool, 5> &invisible );
void memorize_trap_at( map &here, Character &you, const tripoint_bub_ms &p,
                       const std::array<bool, 5> &invisible );
void memorize_part_con_at( map &here, Character &you, const tripoint_bub_ms &p,
                           const std::array<bool, 5> &invisible );
void memorize_vpart_at( map &here, Character &you, const tripoint_bub_ms &p,
                        const std::array<bool, 5> &invisible );

} // namespace ccb::internal::map_split

#endif // CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H
