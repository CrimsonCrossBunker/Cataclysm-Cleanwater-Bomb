#ifndef CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H
#define CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H

#include "domains/character/character_action_guard.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/map/map_destruction_ops.h" // IWYU pragma: export
#include "domains/map/map_fields_scent_ops.h" // IWYU pragma: export
#include "domains/map/map_items_ops.h" // IWYU pragma: export
#include "domains/map/map_pathfinding_ops.h" // IWYU pragma: export
#include "domains/map/map_vehicle_ops.h" // IWYU pragma: export
#include "domains/map/map_vision_ops.h" // IWYU pragma: export
#include "domains/map/map_world_ops.h" // IWYU pragma: export
#include "sim/world/world_session_hooks.h" // IWYU pragma: export
#include "sim/world/world_runtime.h" // IWYU pragma: export
#include "domains/systems/vision_preparation.h" // IWYU pragma: export
#include <algorithm> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <climits> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstdlib> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <ostream> // IWYU pragma: export
#include <queue> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <type_traits> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include "domains/items/active_item_cache.h" // IWYU pragma: export
#include "domains/items/ammo.h" // IWYU pragma: export
#include "domains/items/ammo_effect.h" // IWYU pragma: export
#include "domains/camp/basecamp.h" // IWYU pragma: export
#include "domains/character/bodypart.h" // IWYU pragma: export
#include "domains/map/bresenham.h" // IWYU pragma: export
#include "domains/systems/cached_options.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_assert.h" // IWYU pragma: export
#include "domains/systems/cata_type_traits.h" // IWYU pragma: export
#include "domains/systems/cata_utility.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/worldgen/climate_seasons.h" // IWYU pragma: export
#include "domains/map/clzones.h" // IWYU pragma: export
#include "domains/systems/colony.h" // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/crafting/construction.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/crafting/craft_reservation.h" // IWYU pragma: export
#include "domains/map/coords_fwd.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/map/cuboid_rectangle.h" // IWYU pragma: export
#include "domains/map/current_map.h" // IWYU pragma: export
#include "domains/combat/damage.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/game/do_turn.h" // IWYU pragma: export
#include "domains/map/drawing_primitives.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/combat/explosion.h" // IWYU pragma: export
#include "domains/map/field.h" // IWYU pragma: export
#include "domains/map/field_type.h" // IWYU pragma: export
#include "domains/items/flag.h" // IWYU pragma: export
#include "domains/map/finite_water.h" // IWYU pragma: export
#include "domains/combat/fragment_cloud.h" // IWYU pragma: export
#include "domains/creatures/fungal_effects.h" // IWYU pragma: export
#include "domains/systems/game_constants.h" // IWYU pragma: export
#include "domains/items/harvest.h" // IWYU pragma: export
#include "domains/iexamine/iexamine.h" // IWYU pragma: export
#include "domains/crafting/smoking_rack.h" // IWYU pragma: export
#include "domains/items/item_category.h" // IWYU pragma: export
#include "domains/items/item_factory.h" // IWYU pragma: export
#include "domains/items/item_group.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/items/item_source.h" // IWYU pragma: export
#include "domains/items/item_wakeup.h" // IWYU pragma: export
#include "domains/items/itype.h" // IWYU pragma: export
#include "domains/iuse/iuse.h" // IWYU pragma: export
#include "domains/iuse/iuse_actor.h" // IWYU pragma: export
#include "domains/map/lightmap.h" // IWYU pragma: export
#include "domains/map/line.h" // IWYU pragma: export
#include "domains/systems/magic_ter_furn_transform.h" // IWYU pragma: export
#include "domains/map/map_accessories.h" // IWYU pragma: export
#include "domains/map/map_iterator.h" // IWYU pragma: export
#include "domains/map/map_visibility.h" // IWYU pragma: export
#include "domains/map/map_memory.h" // IWYU pragma: export
#include "domains/map/map_selector.h" // IWYU pragma: export
#include "domains/map/map_simulation_regions.h" // IWYU pragma: export
#include "domains/map/mapbuffer.h" // IWYU pragma: export
#include "domains/map/mapdata.h" // IWYU pragma: export
#include "domains/worldgen/mapgen.h" // IWYU pragma: export
#include "domains/items/material.h" // IWYU pragma: export
#include "domains/systems/math_defines.h" // IWYU pragma: export
#include "domains/missions/mission.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/systems/messages.h" // IWYU pragma: export
#include "domains/creatures/mondeath.h" // IWYU pragma: export
#include "domains/creatures/mongroup.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/worldgen/north_america.h" // IWYU pragma: export
#include "domains/worldgen/north_america_soil.h" // IWYU pragma: export
#include "domains/systems/options.h" // IWYU pragma: export
#include "domains/systems/output_text.h" // IWYU pragma: export
#include "domains/worldgen/overmap.h" // IWYU pragma: export
#include "domains/worldgen/overmap_map_data_cache.h" // IWYU pragma: export
#include "domains/systems/overmapbuffer.h" // IWYU pragma: export
#include "domains/map/pathfinding.h" // IWYU pragma: export
#include "domains/items/pocket_type.h" // IWYU pragma: export
#include "domains/map/power_network.h" // IWYU pragma: export
#include "domains/systems/profiling.h" // IWYU pragma: export
#include "domains/combat/projectile.h" // IWYU pragma: export
#include "domains/combat/ranged.h" // IWYU pragma: export
#include "domains/items/relic.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "domains/systems/safe_reference.h" // IWYU pragma: export
#include "domains/creatures/scent_map.h" // IWYU pragma: export
#include "domains/map/shadowcasting.h" // IWYU pragma: export
#include "domains/systems/sounds.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/map/submap.h" // IWYU pragma: export
#include "domains/map/tileray.h" // IWYU pragma: export
#include "domains/systems/translations.h" // IWYU pragma: export
#include "domains/map/trap.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/systems/units_utility.h" // IWYU pragma: export
#include "domains/systems/value_ptr.h" // IWYU pragma: export
#include "domains/vehicles/veh_type.h" // IWYU pragma: export
#include "domains/vehicles/vehicle_selector.h" // IWYU pragma: export
#include "domains/game/viewer.h" // IWYU pragma: export
#include "domains/vehicles/vpart_position.h" // IWYU pragma: export
#include "domains/vehicles/vpart_range.h" // IWYU pragma: export
#include "domains/worldgen/weather.h" // IWYU pragma: export
#include "domains/systems/weighted_list.h" // IWYU pragma: export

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
void reconcile_loaded_submaps( map &map_self, const std::vector<tripoint_rel_sm> &loaded_grids );
bool omt_submaps_complete( mapbuffer &mb, const tripoint_abs_sm &grid_sm_base );
bool generate_incomplete_omt( map &here, mapbuffer &mb, const tripoint_abs_omt &grid_abs_omt,
                              bool main_inbounds, bool &main_requires_cleanup,
                              std::optional<int> lazy_focus_z = std::nullopt );
void attach_loaded_submap_at_grid( map &m, const point_bub_sm &grid, int z, submap *tmpsub,
                                   bool update_vehicles, bool already_active, bool replica,
                                   bool main_inbounds, bool &main_requires_cleanup );

} // namespace ccb::internal::map_split

#endif // CATA_SRC_DOMAINS_MAP_MAP_INTERNAL_H
