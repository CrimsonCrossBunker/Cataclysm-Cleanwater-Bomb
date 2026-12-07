#include "activities/activity_helpers.h" // IWYU pragma: associated
#include "activities/activity_item_handling.h" // IWYU pragma: associated

#include "domains/map/line.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_type.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "activities/chopping_activity.h"
#include "domains/map/clzones.h"
#include "domains/map/zone_work.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/fire.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"

namespace zone_sorting
{

vehicle *grabbed_cart( const Character &who, const map &here )
{
    if( who.get_grab_type() != object_type::VEHICLE || !ccb::domains::character::grab_matches( who,  here ) ) {
        return nullptr;
    }
    const auto vp = here.veh_at( who.pos_bub( here ) + who.body_state().grab_point );
    return vp ? &vp->vehicle() : nullptr;
}

// Cache routes computed by route_length() for reuse by route_to_destination().
// Avoids recomputing the same A* when the sorter probes route distance and
// then immediately routes to the same destination.
namespace
{
struct zone_route_cache {
    static constexpr size_t max_entries = 200;

    character_id owner;
    tripoint_bub_ms start;
    object_type grab_type = object_type::NONE;
    tripoint_rel_ms grab_point;
    int arm_str = 0;
    units::mass veh_mass = 0_gram;
    // destination -> route. Empty route means unreachable.
    std::unordered_map<tripoint_bub_ms, std::vector<tripoint_bub_ms>> entries;
    // FIFO eviction order -- front is oldest.
    std::deque<tripoint_bub_ms> insertion_order;
    bool initialized = false;
    safe_reference<map> context;
    time_point turn = calendar::before_time_starts;
    uint64_t map_revision = 0;
    uint64_t grab_generation = 0;
    int64_t vehicle_id = 0;

    void ensure_valid( const Character &who, map &here ) {
        const time_point now = calendar::now( who.world() );
        const object_type gt = who.get_grab_type();
        const tripoint_rel_ms gp = who.body_state().grab_point;
        int cur_arm_str = 0;
        units::mass cur_veh_mass = 0_gram;
        const vehicle *cart = grabbed_cart( who, here );
        const int64_t current_vehicle = cart ? cart->uid().get_value() : 0;
        if( cart ) {
            if( cart->get_points().size() == 1 ) {
                cur_arm_str = ccb::domains::character::get_arm_str( who );
                cur_veh_mass = cart->total_mass( here );
            }
        }
        if( !initialized || context.get() != &here || turn != now ||
            map_revision != here.pathfinding_cache_revision() || grab_generation != ccb::domains::character::grab_generation( who ) ||
            vehicle_id != current_vehicle || owner != who.getID() || start != who.pos_bub() ||
            grab_type != gt ||
            grab_point != gp || arm_str != cur_arm_str || veh_mass != cur_veh_mass ) {
            owner = who.getID();
            start = who.pos_bub();
            grab_type = gt;
            grab_point = gp;
            arm_str = cur_arm_str;
            veh_mass = cur_veh_mass;
            entries.clear();
            insertion_order.clear();
            initialized = true;
            context = here.get_context_reference();
            turn = now;
            map_revision = here.pathfinding_cache_revision();
            grab_generation = ccb::domains::character::grab_generation( who );
            vehicle_id = current_vehicle;
        }
    }

    const std::vector<tripoint_bub_ms> *find( const tripoint_bub_ms &dest ) const {
        auto it = entries.find( dest );
        if( it != entries.end() ) {
            return &it->second;
        }
        return nullptr;
    }

    void store( const tripoint_bub_ms &dest, std::vector<tripoint_bub_ms> route ) {
        auto it = entries.find( dest );
        if( it != entries.end() ) {
            it->second = std::move( route );
            return;
        }
        while( entries.size() >= max_entries && !insertion_order.empty() ) {
            entries.erase( insertion_order.front() );
            insertion_order.pop_front();
        }
        entries.emplace( dest, std::move( route ) );
        insertion_order.push_back( dest );
    }
};

zone_route_cache &world_zone_route_cache( const ccb::sim::WorldRuntime *const world,
        zone_route_cache &fallback )
{
    if( world != nullptr ) {
        std::shared_ptr<void> &slot = world->zone_route_cache_slot();
        if( !slot ) {
            slot = std::make_shared<zone_route_cache>();
        }
        return *std::static_pointer_cast<zone_route_cache>( slot );
    }
    return fallback;
}
} // namespace

bool route_to_destination( Character &you, player_activity &act,
                           const tripoint_bub_ms &dest, zone_activity_stage &stage )
{
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return false;
    }
    map &here = you.world()->current_map();
    zone_route_cache fallback_cache;
    zone_route_cache &cache = world_zone_route_cache( here.world(), fallback_cache );
    std::vector<tripoint_bub_ms> route;

    // Check if route_length() already computed a path for this destination.
    cache.ensure_valid( you, here );
    bool used_grab_routing = false;
    bool from_cache = false;
    if( const std::vector<tripoint_bub_ms> *cached = cache.find( dest ) ) {
        if( !cached->empty() ) {
            route = *cached;
            from_cache = true;
            used_grab_routing = ( you.get_grab_type() == object_type::VEHICLE );
        }
    }

    if( route.empty() && !from_cache ) {
        // Use grab-aware A* when dragging a single-tile vehicle - searches over
        // (position, grab_direction) state so both player and cart can move.
        if( has_grabbed_single_tile_vehicle( you, here ) ) {
            // Single-tile vehicle: use grab-aware A*. If no path found,
            // treat as unreachable (don't fall back to player-only routing
            // which would cause cart collisions).
            used_grab_routing = true;
            route = route_with_grab( here, you, pathfinding_target::adjacent( dest ) );
        } else {
            route = ccb::domains::maps::route( here,  you, pathfinding_target::adjacent( dest ) );
        }
    }

    add_msg_debug( debugmode::DF_ACTIVITY,
                   "route_to_dest: dest=(%d,%d) %s route_len=%zu %s",
                   dest.x(), dest.y(),
                   from_cache ? "cached" :
                   ( used_grab_routing ? "grab_astar" : "normal_astar" ),
                   route.size(),
                   route.empty() ? "FAILED" : "OK" );

    if( route.empty() ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "%s can't reach the source tile.  Try to sort out loot without a cart." ),
                                  you.disp_name() );
        return false;
    }
    // set the destination and restart activity after player arrives there
    // note: we don't need to check for safe mode,
    // the activity will be restarted only if player arrives on destination tile
    stage = DO;
    ccb::domains::character::set_destination( you,  route, act );
    you.mind().activity.set_to_null();
    return true;
}

int route_length( const Character &you, const tripoint_bub_ms &dest )
{
    if( square_dist( you.pos_bub(), dest ) <= 1 ) {
        return 0;
    }

    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return 0;
    }
    map &here = you.world()->current_map();
    zone_route_cache fallback_cache;
    zone_route_cache &cache = world_zone_route_cache( here.world(), fallback_cache );
    cache.ensure_valid( you, here );

    if( const std::vector<tripoint_bub_ms> *cached = cache.find( dest ) ) {
        return cached->empty() ? INT_MAX : static_cast<int>( cached->size() );
    }

    std::vector<tripoint_bub_ms> route;

    if( has_grabbed_single_tile_vehicle( you, here ) ) {
        route = route_with_grab( here, you, pathfinding_target::adjacent( dest ) );
    } else {
        route = ccb::domains::maps::route( here,  you, pathfinding_target::adjacent( dest ) );
    }

    cache.store( dest, route );
    return route.empty() ? INT_MAX : static_cast<int>( route.size() );
}

std::optional<tripoint_bub_ms> worst_drag_tile_on_route(
    const Character &who, const std::vector<tripoint_abs_ms> &dropoff_coords )
{
    if( who.world() == nullptr || !who.world()->active_map_context() ) {
        return std::nullopt;
    }
    map &here = who.world()->current_map();
    if( !grabbed_cart( who, here ) ) {
        return std::nullopt;
    }
    const tripoint_bub_ms veh_pos = who.pos_bub() + who.body_state().grab_point;
    const optional_vpart_position ovp = here.veh_at( veh_pos );
    if( !ovp || ovp->vehicle().get_points().size() != 1 ) {
        return std::nullopt;
    }
    if( dropoff_coords.empty() ) {
        return std::nullopt;
    }
    const tripoint_bub_ms dest_bub = here.get_bub( dropoff_coords.front() );
    // Trigger route computation and caching in world zone_route_cache.
    const int rlen = route_length( who, dest_bub );
    if( rlen == INT_MAX || rlen == 0 ) {
        return std::nullopt;
    }
    zone_route_cache fallback_cache;
    zone_route_cache &cache = world_zone_route_cache( here.world(), fallback_cache );
    cache.ensure_valid( who, here );
    const std::vector<tripoint_bub_ms> *route = cache.find( dest_bub );
    if( !route || route->empty() ) {
        return std::nullopt;
    }
    vehicle &veh = ovp->vehicle();
    const units::mass cur_mass = veh.total_mass( here );
    int worst_req = 0;
    std::optional<tripoint_bub_ms> worst_tile;
    for( const tripoint_bub_ms &pos : *route ) {
        const int req = ccb::domains::vehicles::kinematics::drag_str_req_at( veh,  here, pos, cur_mass );
        if( req > worst_req ) {
            worst_req = req;
            worst_tile = pos;
        }
    }
    return worst_tile;
}

int viewport_bbox::width() const
{
    return max_corner.x() - min_corner.x();
}

int viewport_bbox::height() const
{
    return max_corner.y() - min_corner.y();
}

viewport_bbox calc_zone_bbox( const std::unordered_set<tripoint_abs_ms> &tiles )
{
    viewport_bbox bbox;
    if( tiles.empty() ) {
        return bbox;
    }
    auto it = tiles.begin();
    bbox.min_corner = *it;
    bbox.max_corner = *it;
    ++it;
    for( ; it != tiles.end(); ++it ) {
        const tripoint_abs_ms &p = *it;
        bbox.min_corner.x() = std::min( bbox.min_corner.x(), p.x() );
        bbox.min_corner.y() = std::min( bbox.min_corner.y(), p.y() );
        bbox.min_corner.z() = std::min( bbox.min_corner.z(), p.z() );
        bbox.max_corner.x() = std::max( bbox.max_corner.x(), p.x() );
        bbox.max_corner.y() = std::max( bbox.max_corner.y(), p.y() );
        bbox.max_corner.z() = std::max( bbox.max_corner.z(), p.z() );
    }
    bbox.centroid.x() = ( bbox.min_corner.x() + bbox.max_corner.x() ) / 2;
    bbox.centroid.y() = ( bbox.min_corner.y() + bbox.max_corner.y() ) / 2;
    bbox.centroid.z() = ( bbox.min_corner.z() + bbox.max_corner.z() ) / 2;
    return bbox;
}

bool expand_bbox( viewport_bbox &bbox, const tripoint_abs_ms &tile )
{
    bool grew = false;
    if( tile.x() < bbox.min_corner.x() ) {
        bbox.min_corner.x() = tile.x();
        grew = true;
    }
    if( tile.y() < bbox.min_corner.y() ) {
        bbox.min_corner.y() = tile.y();
        grew = true;
    }
    if( tile.x() > bbox.max_corner.x() ) {
        bbox.max_corner.x() = tile.x();
        grew = true;
    }
    if( tile.y() > bbox.max_corner.y() ) {
        bbox.max_corner.y() = tile.y();
        grew = true;
    }
    if( grew ) {
        bbox.centroid.x() = ( bbox.min_corner.x() + bbox.max_corner.x() ) / 2;
        bbox.centroid.y() = ( bbox.min_corner.y() + bbox.max_corner.y() ) / 2;
    }
    return grew;
}

bool expand_bbox_raw( tripoint_abs_ms &bbox_min, tripoint_abs_ms &bbox_max,
                      const tripoint_abs_ms &tile )
{
    bool grew = false;
    if( tile.x() < bbox_min.x() ) {
        bbox_min.x() = tile.x();
        grew = true;
    }
    if( tile.y() < bbox_min.y() ) {
        bbox_min.y() = tile.y();
        grew = true;
    }
    if( tile.x() > bbox_max.x() ) {
        bbox_max.x() = tile.x();
        grew = true;
    }
    if( tile.y() > bbox_max.y() ) {
        bbox_max.y() = tile.y();
        grew = true;
    }
    return grew;
}

int calc_target_zoom( int bbox_w, int bbox_h,
                      int visible_w, int visible_h, int current_zoom,
                      int saved_zoom, int padding )
{
    const int padded_w = bbox_w + padding;
    const int padded_h = bbox_h + padding;
    const int screen_px_w = visible_w * current_zoom;
    const int screen_px_h = visible_h * current_zoom;

    // 64 = most detail / fewest tiles, 4 = least detail / most tiles
    static const std::array<int, 5> zoom_levels = { 64, 32, 16, 8, 4 };
    int best = 4;  // fallback: most zoomed out
    for( const int z : zoom_levels ) {
        if( z > saved_zoom ) {
            continue;  // never zoom in beyond original
        }
        const int tiles_w = screen_px_w / z;
        const int tiles_h = screen_px_h / z;
        if( tiles_w >= padded_w && tiles_h >= padded_h ) {
            best = z;
            break;  // first (largest) that fits
        }
    }
    return best;
}

} // namespace zone_sorting

std::vector<tripoint_bub_ms> route_adjacent( const Character &you, const tripoint_bub_ms &dest )
{
    std::unordered_set<tripoint_bub_ms> passable_tiles;
    if( you.world() == nullptr || !you.world()->active_map_context() ) {
        return {};
    }
    map &here = you.world()->current_map();

    for( const tripoint_bub_ms &tp : here.points_in_radius( dest, 1 ) ) {
        if( tp != you.pos_bub() && here.passable_through( tp ) ) {
            passable_tiles.emplace( tp );
        }
    }

    const std::vector<tripoint_bub_ms> &sorted =
        get_sorted_tiles_by_distance( you.pos_bub(), passable_tiles );

    for( const tripoint_bub_ms &tp : sorted ) {
        std::vector<tripoint_bub_ms> route =
            ccb::domains::maps::route( here,  you, pathfinding_target::point( tp ) );

        if( !route.empty() ) {
            return route;
        }
    }

    return {};
}
