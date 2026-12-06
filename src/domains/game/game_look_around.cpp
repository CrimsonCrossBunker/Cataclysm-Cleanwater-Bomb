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

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_item_handling.h"
#include "android_ui_mode.h"
#include "auto_pickup.h"
#include "avatar_action.h"
#include "cached_options.h"
#include "cata_utility.h"
#include "character.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "computer.h"
#include "construction.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "debug_capture.h"
#include "enums.h"
#include "event_bus.h"
#include "flexbuffer_json-inl.h"
#include "game_constants.h"
#include "gates.h"
#include "iexamine.h"
#include "sim/world/world_runtime.h"
#include "inventory.h"
#include "item_activation.h"
#include "item_contents.h"
#include "item_disposition.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "line.h"
#include "loading_ui.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "messages.h"
#include "mission.h"
#include "monexamine.h"
#include "monster.h"
#include "monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "mtype.h"
#include "omdata.h"
#include "options.h"
#include "domains/systems/output_text.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "uistate.h"
#include "veh_appliance.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "view_action.h"
#include "viewer.h"
#include "vpart_position.h"
#include "walking.h"
#include "weather.h"
#include "worldfactory.h"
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
