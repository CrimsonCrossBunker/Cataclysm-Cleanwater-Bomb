#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "game.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <climits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_item_handling.h"
#include "activity_type.h"
#include "android_ui_mode.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "butchery.h"
#include "cata_utility.h"
#include "character.h"
#include "clzones.h"
#include "computer.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "debug_capture.h"
#include "debug_menu.h"
#include "diary.h"
#include "editmap.h"
#include "effect_on_condition.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "flexbuffer_json-inl.h"
#include "game_inventory.h"
#include "gates.h"
#include "iexamine.h"
#include "input.h"
#include "input_context.h"
#include "input_enums.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "line.h"
#include "live_view.h"
#include "loading_ui.h"
#include "lua_platform_hooks.h"
#include "lua_platform_loader.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "main_menu.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "messages.h"
#include "monexamine.h"
#include "monster.h"
#include "monstergenerator.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "north_america.h"
#include "npc.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "power_network.h"
#include "rng.h"
#include "safe_reference.h"
#include "safemode_ui.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_input_popup.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "ui_manager.h"
#include "uistate.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "weather.h"
#include "worldfactory.h"
#if defined(__ANDROID__)
#endif
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif

// Checks input to see if mouse was moved and handles the mouse view box accordingly.
// Returns true if input requires breaking out into a game action.
bool game::handle_mouseview( input_context &ctxt, std::string &action )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        action = "TIMEOUT";
        return false;
    }
    std::optional<tripoint_bub_ms> liveview_pos;

    do {
        action = ctxt.handle_input();
        if( action == "MOUSE_MOVE" ) {
            const std::optional<tripoint_bub_ms> mouse_pos = ctxt.get_coordinates( w_terrain,
                ter_view_p.raw().xy(),
                true );
            if( mouse_pos && ( !liveview_pos || *mouse_pos != *liveview_pos ) ) {
                liveview_pos = mouse_pos;
                liveview.show( liveview_pos->raw() );
            } else if( !mouse_pos ) {
                liveview_pos.reset();
                liveview.hide();
            }
            ui_manager::redraw();
        }
    } while( action == "MOUSE_MOVE" ); // Freeze animation when moving the mouse

    if( action != "TIMEOUT" ) {
        // Keyboard event, break out of animation loop
        liveview.hide();
        return false;
    }

    // Mouse movement or un-handled key
    return true;
}

std::pair<tripoint_rel_ms, tripoint_rel_ms> game::mouse_edge_scrolling( input_context &ctxt,
        const int speed,
        const tripoint_rel_ms &last, bool iso )
{
    const int rate = get_option<int>( "EDGE_SCROLL" );
    std::pair<tripoint_rel_ms, tripoint_rel_ms> ret = std::make_pair( tripoint_rel_ms::zero, last );
    if( rate == -1 ) {
        // Fast return when the option is disabled.
        return ret;
    }
    // Ensure the parameters are used even if the #if below is false
    ( void ) ctxt;
    ( void ) speed;
    ( void ) iso;
#if !defined(TUI)
    if( !is_mouse_active_for_edge_scrolling() ) {
        return std::make_pair( tripoint_rel_ms::zero, tripoint_rel_ms::zero );
    }
    std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    if( now < last_mouse_edge_scroll + std::chrono::milliseconds( rate ) ) {
        return ret;
    } else {
        last_mouse_edge_scroll = now;
    }
    const input_event event = ctxt.get_raw_input();
    if( event.type == input_event_t::mouse || event.type == input_event_t::timeout ) {
        // event.mouse_pos is in display_buffer coordinates, whose size follows
        // the actual window and can be smaller than the configured
        // TERMINAL_X/Y (e.g. a window narrower than requested).  Comparing
        // against the configured projected size would make the right/bottom
        // edge unreachable, so measure against the real buffer.
        //
        // The input loop re-samples the cursor into mouse_pos every frame,
        // including for timeout events, so evaluate the edge test on the
        // sampled position for both event kinds.  This keeps edge scrolling
        // working while an overlay panel (e.g. the ImGui overmap sidebar)
        // captures mouse motion events: the game only sees timeouts then, and
        // reusing the last motion vector would leave it stuck at zero.
        int buffer_width = 0;
        int buffer_height = 0;
        get_display_buffer_dims( &buffer_width, &buffer_height );
        if( buffer_width <= 0 || buffer_height <= 0 ) {
            buffer_width = projected_window_width();
            buffer_height = projected_window_height();
        }
        const point_rel_ms threshold( buffer_width / 100, buffer_height / 100 );
        if( event.mouse_pos.x <= threshold.x() ) {
            ret.first.x() -= speed;
            if( iso ) {
                ret.first.y() -= speed;
            }
        } else if( event.mouse_pos.x >= buffer_width - threshold.x() ) {
            ret.first.x() += speed;
            if( iso ) {
                ret.first.y() += speed;
            }
        }
        if( event.mouse_pos.y <= threshold.y() ) {
            ret.first.y() -= speed;
            if( iso ) {
                ret.first.x() += speed;
            }
        } else if( event.mouse_pos.y >= buffer_height - threshold.y() ) {
            ret.first.y() += speed;
            if( iso ) {
                ret.first.x() -= speed;
            }
        }
        ret.second = ret.first;
    }
#endif
    return ret;
}

std::pair<tripoint_rel_omt, tripoint_rel_omt> game::mouse_edge_scrolling( input_context &ctxt,
        const int speed,
        const tripoint_rel_omt &last, bool iso )
{
    // It's the same operation technically, just using different coordinate systems.
    const std::pair<tripoint_rel_ms, tripoint_rel_ms> temp = game::mouse_edge_scrolling( ctxt, speed,
        tripoint_rel_ms( last.raw() ), iso );

    return {tripoint_rel_omt( temp.first.raw() ), tripoint_rel_omt( temp.second.raw() )};
}

tripoint_rel_ms game::mouse_edge_scrolling_terrain( input_context &ctxt )
{
    std::pair<tripoint_rel_ms, tripoint_rel_ms> ret = mouse_edge_scrolling( ctxt,
        std::max( DEFAULT_TILESET_ZOOM / uistate.tileset_zoom, 1 ),
        last_mouse_edge_scroll_vector_terrain, g->is_tileset_isometric() );
    last_mouse_edge_scroll_vector_terrain = ret.second;
    last_mouse_edge_scroll_vector_overmap = tripoint_rel_omt::zero;
    return ret.first;
}

tripoint_rel_omt game::mouse_edge_scrolling_overmap( input_context &ctxt )
{
    // overmap has no iso mode
    auto ret = mouse_edge_scrolling( ctxt, 2, last_mouse_edge_scroll_vector_overmap, false );
    last_mouse_edge_scroll_vector_overmap = ret.second;
    last_mouse_edge_scroll_vector_terrain = tripoint_rel_ms::zero;
    return ret.first;
}

input_context get_default_mode_input_context()
{
    static input_context default_ctxt = [] {
        input_context ctxt( "DEFAULTMODE", keyboard_mode::keycode );
#if defined(__ANDROID__)
        if( android_ui_mode::is_new_ui_build() )
    {
        ctxt.set_hud_scene( "gameplay.map", _( "Game map" ) );
        }
#endif
        // Because those keys move the character, they don't pan, as their original name says
        ctxt.set_iso( true );
        ctxt.register_action( "UP", to_translation( "Move north" ) );
        ctxt.register_action( "RIGHTUP", to_translation( "Move northeast" ) );
        ctxt.register_action( "RIGHT", to_translation( "Move east" ) );
        ctxt.register_action( "RIGHTDOWN", to_translation( "Move southeast" ) );
        ctxt.register_action( "DOWN", to_translation( "Move south" ) );
        ctxt.register_action( "LEFTDOWN", to_translation( "Move southwest" ) );
        ctxt.register_action( "LEFT", to_translation( "Move west" ) );
        ctxt.register_action( "LEFTUP", to_translation( "Move northwest" ) );
        ctxt.register_action( "pause" );
        ctxt.register_action( "LEVEL_DOWN", to_translation( "Descend stairs" ) );
        ctxt.register_action( "LEVEL_UP", to_translation( "Ascend stairs" ) );
        ctxt.register_action( "center" );
        ctxt.register_action( "shift_n" );
        ctxt.register_action( "shift_ne" );
        ctxt.register_action( "shift_e" );
        ctxt.register_action( "shift_se" );
        ctxt.register_action( "shift_s" );
        ctxt.register_action( "shift_sw" );
        ctxt.register_action( "shift_w" );
        ctxt.register_action( "shift_nw" );
        ctxt.register_action( "cycle_move" );
        ctxt.register_action( "cycle_move_reverse" );
        ctxt.register_action( "reset_move" );
        ctxt.register_action( "toggle_run" );
        ctxt.register_action( "toggle_crouch" );
        ctxt.register_action( "toggle_prone" );
        ctxt.register_action( "open_movement" );
        ctxt.register_action( "open" );
        ctxt.register_action( "close" );
        ctxt.register_action( "smash" );
        ctxt.register_action( "loot" );
        ctxt.register_action( "examine" );
        ctxt.register_action( "examine_and_pickup" );
        ctxt.register_action( "interact", to_translation( "Interact with tile" ) );
        ctxt.register_action( "advinv" );
        ctxt.register_action( "pickup" );
        ctxt.register_action( "pickup_all" );
        ctxt.register_action( "grab" );
        ctxt.register_action( "haul" );
        ctxt.register_action( "haul_toggle" );
        ctxt.register_action( "butcher" );
        ctxt.register_action( "chat" );
        ctxt.register_action( "look" );
        ctxt.register_action( "peek" );
        ctxt.register_action( "listitems" );
        ctxt.register_action( "zones" );
        ctxt.register_action( "inventory" );
        ctxt.register_action( "compare" );
        ctxt.register_action( "organize" );
        ctxt.register_action( "apply" );
        ctxt.register_action( "apply_wielded" );
        ctxt.register_action( "wear" );
        ctxt.register_action( "take_off" );
        ctxt.register_action( "eat" );
        ctxt.register_action( "open_consume" );
        ctxt.register_action( "read" );
        ctxt.register_action( "wield" );
        ctxt.register_action( "pick_style" );
        ctxt.register_action( "active_technique" );
        ctxt.register_action( "reload_item" );
        ctxt.register_action( "reload_weapon" );
        ctxt.register_action( "reload_wielded" );
        ctxt.register_action( "insert" );
        ctxt.register_action( "unload" );
        ctxt.register_action( "throw" );
        ctxt.register_action( "throw_wielded" );
        ctxt.register_action( "fire" );
        ctxt.register_action( "fire_sweep" );
        ctxt.register_action( "cast_spell" );
        ctxt.register_action( "recast_spell" );
        ctxt.register_action( "fire_burst" );
        ctxt.register_action( "select_fire_mode" );
        ctxt.register_action( "select_default_ammo" );
        ctxt.register_action( "drop" );
        ctxt.register_action( "unload_container" );
        ctxt.register_action( "drop_adj" );
        ctxt.register_action( "bionics" );
        ctxt.register_action( "mutations" );
        ctxt.register_action( "medical" );
        ctxt.register_action( "bodystatus" );
        ctxt.register_action( "sort_armor" );
        ctxt.register_action( "wait" );
        ctxt.register_action( "craft" );
        ctxt.register_action( "recraft" );
        ctxt.register_action( "long_craft" );
        ctxt.register_action( "construct" );
        ctxt.register_action( "disassemble" );
        ctxt.register_action( "sleep" );
        ctxt.register_action( "control_vehicle" );
        ctxt.register_action( "auto_travel_mode" );
        ctxt.register_action( "safemode" );
        ctxt.register_action( "autosafe" );
        ctxt.register_action( "autoattack" );
        ctxt.register_action( "ignore_enemy" );
        ctxt.register_action( "whitelist_enemy" );
        ctxt.register_action( "workout" );
        ctxt.register_action( "save" );
        ctxt.register_action( "quicksave" );
#if !defined(RELEASE)
        ctxt.register_action( "quickload" );
#endif
        ctxt.register_action( "snapshot_menu" );
        ctxt.register_action( "quit_to_snapshot" );
        ctxt.register_action( "SUICIDE" );
        ctxt.register_action( "player_data" );
        ctxt.register_action( "map" );
        ctxt.register_action( "sky" );
        ctxt.register_action( "missions" );
        ctxt.register_action( "factions" );
        ctxt.register_action( "morale" );
        ctxt.register_action( "messages" );
        ctxt.register_action( "help" );
        ctxt.register_action( "HELP_KEYBINDINGS" );
        ctxt.register_action( "open_options" );
        ctxt.register_action( "open_autopickup" );
        ctxt.register_action( "open_autonotes" );
        ctxt.register_action( "open_safemode" );
        ctxt.register_action( "open_distraction_manager" );
        ctxt.register_action( "open_color" );
        ctxt.register_action( "open_world_mods" );
        ctxt.register_action( "debug" );
        ctxt.register_action( "debug_scent" );
        ctxt.register_action( "debug_scent_type" );
        ctxt.register_action( "debug_temp" );
        ctxt.register_action( "debug_visibility" );
        ctxt.register_action( "debug_lighting" );
        ctxt.register_action( "debug_radiation" );
        ctxt.register_action( "debug_hour_timer" );
        ctxt.register_action( "debug_mode" );
        ctxt.register_action( "zoom_out" );
        ctxt.register_action( "zoom_in" );
#if !defined(__ANDROID__) && !defined(EMSCRIPTEN)
        ctxt.register_action( "toggle_fullscreen" );
#endif
        ctxt.register_action( "toggle_pixel_minimap" );
        ctxt.register_action( "toggle_panel_adm" );
        ctxt.register_action( "reload_tileset" );
        ctxt.register_action( "toggle_auto_features" );
        ctxt.register_action( "toggle_auto_pulp_butcher" );
        ctxt.register_action( "toggle_auto_mining" );
        ctxt.register_action( "toggle_auto_foraging" );
        ctxt.register_action( "toggle_auto_pickup" );
        ctxt.register_action( "toggle_thief_mode" );
        ctxt.register_action( "toggle_prevent_occlusion" );
        ctxt.register_action( "diary" );
        ctxt.register_action( "action_menu" );
        ctxt.register_action( "main_menu" );
#ifdef MP_ENABLED
        ctxt.register_action( "coop_session" );
#endif
        ctxt.register_action( "item_action_menu" );
        ctxt.register_action( "ANY_INPUT" );
        ctxt.register_action( "COORDINATE" );
        ctxt.register_action( "MOUSE_MOVE" );
        ctxt.register_action( "SELECT" );
        ctxt.register_action( "CLICK_AND_DRAG" );
        ctxt.register_action( "SEC_SELECT" );
        return ctxt;
    }();
    return default_ctxt;
}

vehicle *game::remoteveh()
{
    return get_remote_vehicle( u, get_map() );
}

void game::setremoteveh( vehicle *veh )
{
    set_remote_vehicle( u, get_map(), veh );
}

bool game::try_get_left_click_action( action_id &act, const tripoint_bub_ms &mouse_target )
{
    bool new_destination = true;
    if( !destination_preview.empty() ) {
        auto &final_destination = destination_preview.back();
        if( final_destination.xy() == mouse_target.xy() ) {
            // Second click
            new_destination = false;
            u.set_destination( destination_preview );
            destination_preview.clear();
            act = u.get_next_auto_move_direction();
            if( act == ACTION_NULL ) {
                // Something went wrong
                u.clear_destination();
                return false;
            }
        }
    }

    if( new_destination ) {
        const std::optional<std::vector<tripoint_bub_ms>> try_route =
        safe_route_to( u, mouse_target, 0, []( const std::string & msg ) {
            add_msg( msg );
        } );
        if( try_route.has_value() ) {
            destination_preview = *try_route;
            return true;
        }
        return false;
    }

    return true;
}

bool game::queue_contextual_actions( const tripoint_bub_ms &target,
                                     const std::vector<action_id> &actions )
{
    if( actions.empty() ) {
        return false;
    }

    map &here = get_map();
    for( const action_id action : actions ) {
        if( !can_interact_at( action, here, target ) ) {
            add_msg( m_info, _( "That action is no longer available at the selected tile." ) );
            return false;
        }
    }

    const bool needs_current_tile = std::any_of( actions.begin(), actions.end(),
    []( const action_id action ) {
        return action == ACTION_MOVE_UP || action == ACTION_MOVE_DOWN;
    } );
    if( needs_current_tile && target != u.pos_bub() ) {
        add_msg( m_info, _( "Vertical movement can only be queued for your current tile." ) );
        return false;
    }

    const player_activity queued_action( contextual_action_activity_actor( here.get_abs( target ),
            actions ) );
    if( square_dist( target.xy(), u.pos_bub().xy() ) <= 1 ) {
        u.assign_activity( queued_action );
        return true;
    }

    const std::optional<std::vector<tripoint_bub_ms>> route = safe_route_to( u, target, 1,
    []( const std::string & msg ) {
        add_msg( msg );
    } );
    if( !route ) {
        return false;
    }

    u.set_destination( *route, queued_action );
    add_msg( m_info, n_gettext( "Queued %d action at the selected tile.",
                                "Queued %d actions at the selected tile.", actions.size() ),
             static_cast<int>( actions.size() ) );
    return true;
}

bool game::try_get_right_click_action( action_id &act, tripoint_bub_ms &mouse_target )
{
    map &here = get_map();

    const bool cleared_destination = !destination_preview.empty();
    u.clear_destination();
    destination_preview.clear();

    if( cleared_destination ) {
        // Produce no-op if auto move had just been cleared on this action
        // e.g. from a previous single left mouse click. This has the effect
        // of right-click canceling an auto move before it is initiated.
        return false;
    }

#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        // A stationary long press arrives as a synthetic secondary click.  Use it
        // only to seed a visible cursor: releasing the finger must never immediately
        // execute an action on a possibly obscured or misidentified tile.
        const int previous_zoom = get_zoom();
        const int configured_min = get_option<int>( "ANDROID_ZOOM_MIN" );
        const int configured_max = get_option<int>( "ANDROID_ZOOM_MAX" );
        const int minimum_zoom = std::min( configured_min, configured_max );
        const int maximum_zoom = std::max( configured_min, configured_max );
        const int selection_zoom = std::clamp( get_option<int>( "ANDROID_CONTEXT_ZOOM" ),
                                               minimum_zoom, maximum_zoom );
        const int temporary_zoom = std::max( previous_zoom, selection_zoom );
        if( temporary_zoom != previous_zoom ) {
            set_zoom( temporary_zoom );
            mark_main_ui_adaptor_resize();
        }

        tripoint_bub_ms center = mouse_target;
        look_around_result selected = look_around( /*show_window=*/true, center, mouse_target,
            /*has_first_point=*/false, /*select_zone=*/false,
            /*peeking=*/false, /*is_moving_zone=*/false,
            tripoint_bub_ms::zero, /*change_lv=*/false );

        // Restore an automatic temporary zoom, but preserve an explicit pinch made
        // while the selection cursor was open.
        if( get_zoom() == temporary_zoom && previous_zoom != temporary_zoom ) {
            set_zoom( previous_zoom );
            mark_main_ui_adaptor_resize();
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
                if( candidate.z() != mouse_target.z() || !u.sees( here, candidate ) ||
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
                add_msg( _( "Nothing relevant near the selected tile." ) );
                return false;
            }
            mouse_target = *snapped;
        }

        std::vector<action_id> actions;
        while( true ) {
            const action_id selected_action = handle_interact( here, mouse_target );
            if( selected_action == ACTION_NULL ) {
                break;
            }
            actions.push_back( selected_action );
            if( !ccb::internal::game_split::confirm_yn_or_headless( "game::android_queue_action",
                    _( "Queue another action for this tile?" ) ) ) {
                break;
            }
        }

        queue_contextual_actions( mouse_target, actions );
        return false;
    }
#endif

    const bool is_adjacent = square_dist( mouse_target.xy(), u.pos_bub().xy() ) <= 1;
    const bool is_self = square_dist( mouse_target.xy(), u.pos_bub().xy() ) <= 0;
    if( const monster *const mon = get_creature_tracker().creature_at<monster>( mouse_target ) ) {
        if( !u.sees( here, *mon ) ) {
            add_msg( _( "Nothing relevant here." ) );
            return false;
        }

        if( !u.get_wielded_item() || !u.get_wielded_item()->is_gun() ) {
            add_msg( m_info, _( "You are not wielding a ranged weapon." ) );
            return false;
        }

        // TODO: Add weapon range check. This requires weapon to be reloaded.

        act = ACTION_FIRE;
    } else if( is_adjacent &&
               here.close_door( tripoint_bub_ms( mouse_target.xy(), u.posz() ),
                                !here.is_outside( u.pos_bub() ), true ) ) {
        act = ACTION_CLOSE;
    } else if( is_self ) {
        act = ACTION_PICKUP;
    } else if( is_adjacent ) {
        act = ACTION_EXAMINE;
    } else {
        add_msg( _( "Nothing relevant here." ) );
        return false;
    }

    return true;
}
