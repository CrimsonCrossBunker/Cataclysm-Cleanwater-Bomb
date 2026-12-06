#include "domains/game/game_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "activities/activity_type.h"
#include "core/android_ui_mode.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/debug_menu.h"
#include "domains/character/diary.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/systems/loading_ui.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/map/power_network.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/safemode_ui.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/gameplay_prompt_port.h"
#if defined(__ANDROID__)
#endif

namespace ccb::domains::game
{

vehicle *remoteveh( ccb::sim::WorldRuntime &wr )
{
    return get_remote_vehicle( ccb::internal::game_split::sim_world_ref( wr ).u,
                               wr.current_map() );
}

void setremoteveh( ccb::sim::WorldRuntime &wr, vehicle *veh )
{
    set_remote_vehicle( ccb::internal::game_split::sim_world_ref( wr ).u, wr.current_map(), veh );
}

bool try_get_left_click_action( ccb::sim::WorldRuntime &wr, action_id &act,
                                const tripoint_bub_ms &mouse_target )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    bool new_destination = true;
    if( !sw.destination_preview.empty() ) {
        auto &final_destination = sw.destination_preview.back();
        if( final_destination.xy() == mouse_target.xy() ) {
            // Second click
            new_destination = false;
            ccb::domains::character::set_destination( sw.u,  sw.destination_preview );
            sw.destination_preview.clear();
            act = ccb::domains::character::get_next_auto_move_direction( sw.u );
            if( act == ACTION_NULL ) {
                // Something went wrong
                ccb::domains::character::clear_destination( sw.u );
                return false;
            }
        }
    }

    if( new_destination ) {
        const std::optional<std::vector<tripoint_bub_ms>> try_route =
        safe_route_to( wr, sw.u, mouse_target, 0, [&wr]( const std::string & msg ) {
            ccb::sim::messages::push( &wr,  msg );
        } );
        if( try_route.has_value() ) {
            sw.destination_preview = *try_route;
            return true;
        }
        return false;
    }

    return true;
}

bool queue_contextual_actions( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &target,
                               const std::vector<action_id> &actions )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( actions.empty() ) {
        return false;
    }

    map &here = wr.current_map();
    for( const action_id action : actions ) {
        if( !can_interact_at( action, here, target ) ) {
            ccb::sim::messages::push( here.world(),  m_info,
                                      _( "That action is no longer available at the selected tile." ) );
            return false;
        }
    }

    const bool needs_current_tile = std::any_of( actions.begin(), actions.end(),
    []( const action_id action ) {
        return action == ACTION_MOVE_UP || action == ACTION_MOVE_DOWN;
    } );
    if( needs_current_tile && target != sw.u.pos_bub() ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "Vertical movement can only be queued for your current tile." ) );
        return false;
    }

    const player_activity queued_action( contextual_action_activity_actor( here.get_abs( target ),
            actions ) );
    if( square_dist( target.xy(), sw.u.pos_bub().xy() ) <= 1 ) {
        sw.u.assign_activity( queued_action );
        return true;
    }

    const std::optional<std::vector<tripoint_bub_ms>> route = safe_route_to( wr, sw.u, target, 1,
    [&here]( const std::string & msg ) {
        ccb::sim::messages::push( here.world(),  msg );
    } );
    if( !route ) {
        return false;
    }

    ccb::domains::character::set_destination( sw.u,  *route, queued_action );
    ccb::sim::messages::push( here.world(),  m_info,
                              n_gettext( "Queued %d action at the selected tile.",
                                         "Queued %d actions at the selected tile.", actions.size() ),
                              static_cast<int>( actions.size() ) );
    return true;
}

#if defined(__ANDROID__)
namespace
{

bool handle_android_right_click_queue( ccb::sim::WorldRuntime &wr, tripoint_bub_ms &mouse_target )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    // A stationary long press arrives as a synthetic secondary click.  Use it
    // only to seed a visible cursor: releasing the finger must never immediately
    // execute an action on a possibly obscured or misidentified tile.
    const int previous_zoom = ccb::sim::session::get_zoom();
    const int configured_min = options_manager::get_option<int>( wr.options(),
        "ANDROID_ZOOM_MIN" );
    const int configured_max = options_manager::get_option<int>( wr.options(),
        "ANDROID_ZOOM_MAX" );
    const int minimum_zoom = std::min( configured_min, configured_max );
    const int maximum_zoom = std::max( configured_min, configured_max );
    const int selection_zoom = std::clamp( options_manager::get_option<int>( wr.options(),
        "ANDROID_CONTEXT_ZOOM" ),
                                           minimum_zoom, maximum_zoom );
    const int temporary_zoom = std::max( previous_zoom, selection_zoom );
    if( temporary_zoom != previous_zoom ) {
        ccb::sim::session::set_zoom( temporary_zoom );
        ccb::sim::session::mark_main_ui_resize();
    }

    tripoint_bub_ms center = mouse_target;
    ccb::sim::prompts::LookAroundRequest req;
    req.show_window = true;
    req.center_bub = { center.x(), center.y(), center.z() };
    req.start_point_bub = { mouse_target.x(), mouse_target.y(), mouse_target.z() };
    req.has_first_point = false;
    req.select_zone = false;
    req.peeking = false;
    req.is_moving_zone = false;
    req.end_point_bub = { 0, 0, 0 };
    req.change_lv = false;
    ccb::sim::prompts::LookAroundResponse res;
    std::optional<view_action> selection;
    ccb::sim::prompts::look_around_ext_into( req, res, &selection );
    look_around_result selected;
    if( res.position_bub.has_value() ) {
        selected.position = tripoint_bub_ms(
                                res.position_bub->x, res.position_bub->y, res.position_bub->z );
    }
    selected.peek_action = res.peek_action;
    selected.selection = selection;

    // Restore an automatic temporary zoom, but preserve an explicit pinch made
    // while the selection cursor was open.
    if( ccb::sim::session::get_zoom() == temporary_zoom && previous_zoom != temporary_zoom ) {
        ccb::sim::session::set_zoom( previous_zoom );
        ccb::sim::session::mark_main_ui_resize();
    }
    if( !selected.position ) {
        return false;
    }
    mouse_target = *selected.position;

    static constexpr std::array<action_id, 8> contextual_actions = {
        ACTION_EXAMINE, ACTION_PICKUP, ACTION_OPEN, ACTION_CLOSE,
        ACTION_BUTCHER, ACTION_CHAT, ACTION_MOVE_UP, ACTION_MOVE_DOWN
    };
    const auto has_contextual_action = [&]( const tripoint_bub_ms & pos ) {
        return std::any_of( contextual_actions.begin(), contextual_actions.end(),
        [&]( const action_id candidate ) {
            return can_interact_at( candidate, here, pos );
        } );
    };

    // If the finger landed on empty ground, snap to the nearest visible actionable
    // tile in a one-tile halo.  The highlighted cursor still gives the player a
    // chance to adjust before this point.
    if( !has_contextual_action( mouse_target ) ) {
        std::optional<tripoint_bub_ms> snapped;
        int best_distance = INT_MAX;
        for( const tripoint_bub_ms &candidate : here.points_in_radius( mouse_target, 1 ) ) {
            if( candidate.z() != mouse_target.z() || !sw.u.sees( here, candidate ) ||
                !has_contextual_action( candidate ) ) {
                continue;
            }
            const int distance = square_dist( mouse_target.xy(), candidate.xy() );
            if( distance < best_distance ) {
                best_distance = distance;
                snapped = candidate;
            }
        }
        if( !snapped ) {
            ccb::sim::messages::push( here.world(),  _( "Nothing relevant near the selected tile." ) );
            return false;
        }
        mouse_target = *snapped;
    }

    std::vector<action_id> actions;
    while( true ) {
        const action_id selected_action = ccb::sim::prompts::handle_interact_menu_ui(
            here, { mouse_target.x(), mouse_target.y(), mouse_target.z() } );
        if( selected_action == ACTION_NULL ) {
            break;
        }
        actions.push_back( selected_action );
        if( !ccb::sim::prompts::confirm_gameplay_yn( "game::android_queue_action",
                _( "Queue another action for this tile?" ) ) ) {
            break;
        }
    }

    queue_contextual_actions( wr, mouse_target, actions );
    return false;
}

} // namespace
#endif

bool try_get_right_click_action( ccb::sim::WorldRuntime &wr, action_id &act,
                                 tripoint_bub_ms &mouse_target )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    const bool cleared_destination = !sw.destination_preview.empty();
    ccb::domains::character::clear_destination( sw.u );
    sw.destination_preview.clear();

    if( cleared_destination ) {
        // Produce no-op if auto move had just been cleared on this action
        // e.g. from a previous single left mouse click. This has the effect
        // of right-click canceling an auto move before it is initiated.
        return false;
    }

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        return handle_android_right_click_queue( wr, mouse_target );
    }
#endif

    const bool is_adjacent = square_dist( mouse_target.xy(), sw.u.pos_bub().xy() ) <= 1;
    const bool is_self = square_dist( mouse_target.xy(), sw.u.pos_bub().xy() ) <= 0;
    if( const monster *const mon = wr.creatures()->creature_at<monster>( mouse_target ) ) {
        if( !sw.u.sees( here, *mon ) ) {
            ccb::sim::messages::push( here.world(),  _( "Nothing relevant here." ) );
            return false;
        }

        if( !sw.u.get_wielded_item() || !sw.u.get_wielded_item()->is_gun() ) {
            ccb::sim::messages::push( here.world(),  m_info, _( "You are not wielding a ranged weapon." ) );
            return false;
        }

        // TODO: Add weapon range check. This requires weapon to be reloaded.

        act = ACTION_FIRE;
    } else if( is_adjacent &&
               here.close_door( tripoint_bub_ms( mouse_target.xy(), sw.u.posz() ),
                                !here.is_outside( sw.u.pos_bub() ), true ) ) {
        act = ACTION_CLOSE;
    } else if( is_self ) {
        act = ACTION_PICKUP;
    } else if( is_adjacent ) {
        act = ACTION_EXAMINE;
    } else {
        ccb::sim::messages::push( here.world(),  _( "Nothing relevant here." ) );
        return false;
    }

    return true;
}

} // namespace ccb::domains::game
