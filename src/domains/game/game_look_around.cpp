#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "game.h"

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
#include "avatar.h"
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
#include "inventory.h"
#include "item.h"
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
#include "lua_platform_runtime.h"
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
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "npc.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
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
#include "vehicle.h"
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
#include "sim/prompts/gameplay_bridge_port.h"
#if defined(__ANDROID__)
#endif
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif

static void draw_trail( const tripoint_bub_ms &start, const tripoint_bub_ms &end, bool bDrawX );

std::optional<std::vector<tripoint_bub_ms>> game::safe_route_to( Character &who,
        const tripoint_bub_ms &target, int threshold,
        const std::function<void( const std::string &msg )> &report, bool observed_destination ) const
{
    map &here = get_map();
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
        if( is_dangerous_tile( p ) ) {
            continue;
        }
        route_t route;
        if( use_grab_routing ) {
            route = route_with_grab( here, who, pathfinding_target::point( p ),
            [this]( const tripoint_bub_ms & p ) {
                return is_dangerous_tile( p );
            } );
        } else {
            route = ccb::domains::maps::route( here,  who.pos_bub(), pathfinding_target::point( p ),
            who.get_pathfinding_settings(), [this]( const tripoint_bub_ms & p ) {
                return is_dangerous_tile( p );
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

void draw_trail( const tripoint_bub_ms &start, const tripoint_bub_ms &end, const bool bDrawX )
{
    map &here = get_map();

    std::vector<tripoint_bub_ms> pts;
    avatar &player_character = get_avatar();
    const tripoint_bub_ms pos = player_character.pos_bub( here );
    tripoint_bub_ms center = pos + player_character.mind().view_offset;
    if( start != end ) {
        //Draw trail
        pts = line_to( start, end, 0, 0 );
    } else {
        //Draw point
        pts.emplace_back( start );
    }

    g->draw_line( end, center, pts );
    if( bDrawX ) {
        char sym = 'X';
        if( end.z() > center.z() ) {
            sym = '^';
        } else if( end.z() < center.z() ) {
            sym = 'v';
        }
        const ccb::sim::prompts::ColorAttrView fg{
            c_white.to_color_pair_index(), c_white.is_bold(), c_white.is_blink()
        };
        if( pts.empty() ) {
            ccb::sim::prompts::draw_terrain_putch( { POSX, POSY }, fg, sym );
        } else {
            const point sp = pts.back().raw().xy() - player_character.mind().view_offset.xy().raw() +
                             point( POSX - pos.x(), POSY - pos.y() );
            ccb::sim::prompts::draw_terrain_putch( { sp.x, sp.y }, fg, sym );
        }
    }
}

void game::draw_trail_to_square( const tripoint_rel_ms &t, bool bDrawX )
{
    ::draw_trail( u.pos_bub(), u.pos_bub() + t, bDrawX );
}
std::optional<view_action> game::list_surroundings( bool defer_action )
{
    defer_action = defer_action || ccb::domains::maps::observer_viewpoint( m,  u ).has_value();
    temp_exit_fullscreen();
    const std::optional<tripoint_bub_ms> path_start = ccb::domains::maps::observer_position( m,  u );
    std::optional<view_action> selection;
    shared_ptr_fast<draw_callback_t> trail_cb;
    ccb::sim::prompts::run_surroundings_menu(
        u, m, defer_action, 55,
    [this, &path_start, &trail_cb](
        const std::function<std::optional<ccb::protocol::world_coord>()> &get_end ) {
        trail_cb = make_shared_fast<draw_callback_t>( [path_start, get_end]() {
            if( path_start && get_end ) {
                if( const std::optional<ccb::protocol::world_coord> wc = get_end() ) {
                    draw_trail( *path_start, tripoint_bub_ms( wc->x, wc->y, wc->z ), true );
                }
            }
        } );
        add_draw_callback( trail_cb );
    },
    [&selection]( const view_action &sel ) {
        selection = sel;
    } );
    reenter_fullscreen();
    return selection;
}

bool game::apply_view_action( const view_action &selection )
{
    map &here = get_map();
    if( ccb::domains::maps::observer_viewpoint( here,  u ) || !selection.visible_to( u, here ) ) {
        return false;
    }
    // visibility was queried through the copied observation; all gameplay below
    // uses the real actor and restored sight caches.
    ccb::domains::maps::build_map_cache( here,  u.posz() );
    here.update_visibility_cache( u.posz() );
    if( selection.action == view_action::kind::travel ) {
        const auto route = safe_route_to( u, here.get_bub( selection.target ), selection.distance,
        []( const std::string & msg ) {
            add_msg( msg );
        }, true );
        if( route && !route->empty() ) {
            ccb::domains::character::set_destination( u,  *route );
            return true;
        }
    } else if( selection.action == view_action::kind::fire ) {
        if( selection.subject && u.sees( here, *selection.subject ) ) {
            u.mind().last_target = shared_from( *selection.subject );
            u.body_state().recoil = MAX_RECOIL;
            avatar_action::fire_wielded_weapon( u );
            return true;
        }
    } else if( selection.action == view_action::kind::blind_throw ||
               selection.action == view_action::kind::blind_throw_wielded ) {
        if( selection.observation ) {
            const tripoint_bub_ms from = here.get_bub( selection.observation->position );
            if( selection.action == view_action::kind::blind_throw_wielded ) {
                avatar_action::plthrow_wielded( u, from );
            } else {
                item_location source;
                avatar_action::plthrow( u, source, from );
            }
            return true;
        }
    } else if( selection.action == view_action::kind::rename ) {
        if( monster *mon = selection.subject ? selection.subject->as_monster() : nullptr ) {
            if( cata_mp::is_client_mode() ) {
                return cata_mp::client_name_monster( *mon, selection.origin, selection.name,
                                                     selection.observation );
            }
            mon->nickname = selection.name;
            return true;
        }
    }
    return false;
}
