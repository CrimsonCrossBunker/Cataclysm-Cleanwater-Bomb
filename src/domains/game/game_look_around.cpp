#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"

#include <algorithm>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "core/android_ui_mode.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/systems/game_constants.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/systems/loading_ui.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/view_action.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#if defined(__ANDROID__)
#endif

namespace ccb::domains::game
{

std::optional<std::vector<tripoint_bub_ms>> safe_route_to( const ccb::sim::WorldRuntime &wr,
        Character &who, const tripoint_bub_ms &target, int threshold,
        const std::function<void( const std::string &msg )> &report, bool observed_destination )
{
    map &here = wr.current_map();
    if( !observed_destination && !who.sees( here, target ) ) {
        report( _( "You can't see the destination." ) );
        return std::nullopt;
    }
    if( rl_dist( who.pos_bub(), target ) <= threshold ) {
        return {}; // no need to move anywhere, already near destination
    }
    using route_t = std::vector<tripoint_bub_ms>;
    const auto get_shorter_route = [&who]( const route_t &a, const route_t &b ) {
        if( a.empty() ) {
            return b; // if route is empty return the non-empty one
        } else if( b.empty() ) {
            return a; // if route is empty return the non-empty one
        } else if( a.size() != b.size() ) {
            return a.size() < b.size() ? a : b; // if both non empty return shortest length in tiles
        } else {
            // if both are equal length in tiles return the one closest to target
            const float dist_a = rl_dist_exact( who.pos_bub().raw(), a.back().raw() );
            const float dist_b = rl_dist_exact( who.pos_bub().raw(), b.back().raw() );
            return dist_a < dist_b ? a : b;
        }
    };
    const bool use_grab_routing = has_grabbed_single_tile_vehicle( who, here );

    route_t shortest_route;
    for( const tripoint_bub_ms &p : here.points_in_radius( target, threshold, 0 ) ) {
        if( is_dangerous_tile( wr, p ) ) {
            continue;
        }
        route_t route;
        if( use_grab_routing ) {
            route = route_with_grab( here, who, pathfinding_target::point( p ),
            [&wr]( const tripoint_bub_ms & pt ) {
                return is_dangerous_tile( wr, pt );
            } );
        } else {
            route = ccb::domains::maps::route( here,  who.pos_bub(), pathfinding_target::point( p ),
            who.get_pathfinding_settings(), [&wr]( const tripoint_bub_ms & pt ) {
                return is_dangerous_tile( wr, pt );
            } );
        }
        if( route.empty() ) {
            continue; // no route
        }
        shortest_route = get_shorter_route( shortest_route, route );
    }
    if( shortest_route.empty() ) {
        report( _( "You can't travel there." ) );
        return std::nullopt;
    }
    return shortest_route;
}

std::optional<view_action> list_surroundings( ccb::sim::WorldRuntime &wr, bool defer_action )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    defer_action = defer_action || ccb::domains::maps::observer_viewpoint( sw.m, sw.u ).has_value();
    const std::optional<tripoint_bub_ms> path_start = ccb::domains::maps::observer_position( sw.m, sw.u );
    std::optional<ccb::protocol::world_coord> start_wc;
    if( path_start ) {
        start_wc = ccb::protocol::world_coord{ path_start->x(), path_start->y(), path_start->z() };
    }
    std::optional<view_action> selection;
    ccb::sim::prompts::run_surroundings_menu(
        sw.u, sw.m, defer_action, 55, start_wc,
    [&selection]( const view_action &sel ) {
        selection = sel;
    } );
    return selection;
}

bool apply_view_action( ccb::sim::WorldRuntime &wr, const view_action &selection )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    if( ccb::domains::maps::observer_viewpoint( here,  sw.u ) || !selection.visible_to( sw.u, here ) ) {
        return false;
    }
    // visibility was queried through the copied observation; all gameplay below
    // uses the real actor and restored sight caches.
    ccb::domains::maps::build_map_cache( here,  sw.u.posz() );
    here.update_visibility_cache( sw.u.posz() );
    if( selection.action == view_action::kind::travel ) {
        const auto route = safe_route_to( wr, sw.u, here.get_bub( selection.target ),
                                          selection.distance,
        [&here]( const std::string & msg ) {
            ccb::sim::messages::push( here.world(),  msg );
        }, true );
        if( route && !route->empty() ) {
            ccb::domains::character::set_destination( sw.u,  *route );
            return true;
        }
    } else if( selection.action == view_action::kind::fire ) {
        if( selection.subject && sw.u.sees( here, *selection.subject ) ) {
            sw.u.mind().last_target = shared_from( wr, *selection.subject );
            sw.u.body_state().recoil = MAX_RECOIL;
            avatar_action::fire_wielded_weapon( sw.u );
            return true;
        }
    } else if( selection.action == view_action::kind::blind_throw ||
               selection.action == view_action::kind::blind_throw_wielded ) {
        if( selection.observation ) {
            const tripoint_bub_ms from = here.get_bub( selection.observation->position );
            if( selection.action == view_action::kind::blind_throw_wielded ) {
                avatar_action::plthrow_wielded( sw.u, from );
            } else {
                item_location source;
                avatar_action::plthrow( sw.u, source, from );
            }
            return true;
        }
    } else if( selection.action == view_action::kind::rename ) {
        if( monster *mon = selection.subject ? selection.subject->as_monster() : nullptr ) {
            if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
                return wr.mp_hooks()->client_name_monster(
                           wr, *mon,
                           ccb::protocol::world_coord{
                               selection.origin.x(), selection.origin.y(), selection.origin.z() },
                           selection.name,
                           selection.observation ? &*selection.observation : nullptr );
            }
            mon->nickname = selection.name;
            return true;
        }
    }
    return false;
}

} // namespace ccb::domains::game
