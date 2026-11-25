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
#include "activity_handlers.h"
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
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "debug_capture.h"
#include "editmap.h"
#include "enums.h"
#include "event_bus.h"
#include "flexbuffer_json-inl.h"
#include "game_constants.h"
#include "gates.h"
#include "iexamine.h"
#include "input.h"
#include "input_context.h"
#include "input_popup.h"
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
#include "live_view.h"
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
#include "panels.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "popup.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "ui_extended_description.h"
#include "ui_helpers.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "view_action.h"
#include "viewer.h"
#include "vpart_position.h"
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
#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

static void draw_trail( const tripoint_bub_ms &start, const tripoint_bub_ms &end, bool bDrawX );

static shared_ptr_fast<game::draw_callback_t> create_trail_callback(
    const std::optional<tripoint_bub_ms> &trail_start,
    const std::optional<tripoint_bub_ms> &trail_end,
    const bool &trail_end_x
)
{
    return make_shared_fast<game::draw_callback_t>(
    [&]() {
        if( trail_start && trail_end ) {
            draw_trail( trail_start.value(), trail_end.value(), trail_end_x );
        }
    } );
}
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
            route = here.route( who.pos_bub(), pathfinding_target::point( p ),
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

std::optional<tripoint_bub_ms> game::look_around()
{
    tripoint_bub_ms center = u.pos_bub() + u.view_offset;
    look_around_result result = look_around( /*show_window=*/true, center, center, false, false,
        false );
    return result.position;
}

look_around_result game::look_around(
    const bool show_window, tripoint_bub_ms &center, const tripoint_bub_ms &start_point,
    bool has_first_point,
    bool select_zone, bool peeking, bool is_moving_zone, const tripoint_bub_ms &end_point,
    bool change_lv )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        return look_around_result{};
    }
    map &here = get_map();
    const int view_z_range = here.observer_z_range( u );

    bVMonsterLookFire = false;

    temp_exit_fullscreen();

    tripoint_bub_ms lp( is_moving_zone ? ( tripoint_bub_ms( ( start_point.raw() + end_point.raw() ) /
            2 ) ) : start_point ); // cursor
    int &lx = lp.x();
    int &ly = lp.y();
    int &lz = lp.z();

    int soffset = get_option<int>( "FAST_SCROLL_OFFSET" );
    static bool fast_scroll = false;

    std::unique_ptr<ui_adaptor> ui;
    catacurses::window w_info;
    if( show_window ) {
        ui = std::make_unique<ui_adaptor>();
        ui->on_screen_resize( [&]( ui_adaptor & ui ) {
            int panel_width = panel_manager::get_manager().get_current_layout().panels().begin()->get_width();
            //FIXME: w_pixel_minimap is only reducing the height by one?
            int height = pixel_minimap_option ? TERMY - getmaxy( w_pixel_minimap ) : TERMY;

            // If particularly small, base height on panel width irrespective of other elements.
            // Value here is attempting to get a square-ish result assuming 1x2 proportioned font.
            if( height < panel_width / 2 ) {
                height = panel_width / 2;
            }

            int la_y = 0;
            int la_x = TERMX - panel_width;
            std::string position = get_option<std::string>( "LOOKAROUND_POSITION" );
            if( position == "left" ) {
                if( get_option<std::string>( "SIDEBAR_POSITION" ) == "right" ) {
                    la_x = panel_manager::get_manager().get_width_left();
                } else {
                    la_x = panel_manager::get_manager().get_width_left() - panel_width;
                }
            }
            int la_h = height;
            int la_w = panel_width;
            w_info = catacurses::newwin( la_h, la_w, point( la_x, la_y ) );

            ui.position_from_window( w_info );
        } );
        ui->mark_resize();
    }

    dbg( D_PEDANTIC_INFO ) << ": calling handle_input()";

    std::string action;
    input_context ctxt( "LOOK" );
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        ctxt.set_hud_scene( "gameplay.look", _( "Look around" ) );
    }
#endif
    ctxt.set_iso( true );
    ctxt.register_directions();
    ctxt.register_action( "COORDINATE" );
    if( change_lv && view_z_range > 0 ) {
        ctxt.register_action( "LEVEL_UP" );
        ctxt.register_action( "LEVEL_DOWN" );
    }
    ctxt.register_action( "TOGGLE_FAST_SCROLL" );
    if( !has_first_point && !select_zone && !peeking && !is_moving_zone ) {
        ctxt.register_action( "map" );
    }
    ctxt.register_action( "CHANGE_MONSTER_NAME" );
    ctxt.register_action( "EXTENDED_DESCRIPTION" );
    ctxt.register_action( "SELECT" );
    if( peeking ) {
        ctxt.register_action( "throw_blind" );
        ctxt.register_action( "throw_blind_wielded" );
    }
    if( !select_zone ) {
        ctxt.register_action( "TRAVEL_TO" );
        ctxt.register_action( "LIST_ITEMS" );
    }
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "CENTER" );

    ctxt.register_action( "debug_scent" );
    ctxt.register_action( "debug_scent_type" );
    ctxt.register_action( "debug_temp" );
    ctxt.register_action( "debug_visibility" );
    ctxt.register_action( "debug_lighting" );
    ctxt.register_action( "debug_radiation" );
    ctxt.register_action( "debug_hour_timer" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "zoom_out" );
    ctxt.register_action( "zoom_in" );
    ctxt.register_action( "toggle_pixel_minimap" );

    const int old_levz = peeking ? here.observer_position( u ).z() : here.get_abs_sub().z();
    const int min_levz = std::max( old_levz - view_z_range, -OVERMAP_DEPTH );
    const int max_levz = std::min( old_levz + view_z_range, OVERMAP_HEIGHT );

    here.update_visibility_cache( old_levz );
    const visibility_variables &cache = here.get_visibility_variables_cache();

    bool blink = true;
    look_around_result result;

    shared_ptr_fast<draw_callback_t> ter_indicator_cb;

    if( show_window && ui ) {
        ui->on_redraw( [&]( const ui_adaptor & ) {
            werase( w_info );
            draw_border( w_info );

            center_print( w_info, 0, c_white, string_format( _( "< <color_green>Look around</color> >" ) ) );

            creature_tracker &creatures = get_creature_tracker();
            monster *const mon = creatures.creature_at<monster>( lp, true );
            if( mon && u.sees( here, *mon ) ) {
                std::string mon_name_text = string_format( _( "%s - %s" ),
                    ctxt.get_desc( "CHANGE_MONSTER_NAME" ),
                    ctxt.get_action_name( "CHANGE_MONSTER_NAME" ) );
                mvwprintz( w_info, point( 1, getmaxy( w_info ) - 4 ), c_red, mon_name_text );
            }

            std::string extended_description_text = string_format( _( "%s - %s" ),
                ctxt.get_desc( "EXTENDED_DESCRIPTION" ),
                ctxt.get_action_name( "EXTENDED_DESCRIPTION" ) );
            mvwprintz( w_info, point( 1, getmaxy( w_info ) - 3 ), c_light_green, extended_description_text );

            std::string fast_scroll_text = string_format( _( "%s - %s" ),
                ctxt.get_desc( "TOGGLE_FAST_SCROLL" ),
                ctxt.get_action_name( "TOGGLE_FAST_SCROLL" ) );
            mvwprintz( w_info, point( 1, getmaxy( w_info ) - 2 ), fast_scroll ? c_light_green : c_green,
                       fast_scroll_text );

            if( !ctxt.keys_bound_to( "toggle_pixel_minimap" ).empty() ) {
                std::string pixel_minimap_text = string_format( _( "%s - %s" ),
                    ctxt.get_desc( "toggle_pixel_minimap" ),
                    ctxt.get_action_name( "toggle_pixel_minimap" ) );
                right_print( w_info, getmaxy( w_info ) - 2, 1, pixel_minimap_option ? c_light_green : c_green,
                             pixel_minimap_text );
            }

            int first_line = 1;
            const int last_line = getmaxy( w_info ) - 4;
            pre_print_all_tile_info( lp, w_info, first_line, last_line, cache );

            wnoutrefresh( w_info );
        } );
        ter_indicator_cb = make_shared_fast<draw_callback_t>( [&]() {
            draw_look_around_cursor( lp, cache );
        } );
        add_draw_callback( ter_indicator_cb );
    }

    std::optional<tripoint_bub_ms> zone_start;
    std::optional<tripoint_bub_ms> zone_end;
    bool zone_blink = false;
    bool zone_cursor = true;
    shared_ptr_fast<draw_callback_t> zone_cb = zone_manager_ui::create_zone_callback( zone_start,
        zone_end, zone_blink,
        zone_cursor, is_moving_zone );
    add_draw_callback( zone_cb );

    is_looking = true;
    const tripoint_rel_ms prev_offset = u.view_offset;
#if defined(TILES)
    const int prev_tileset_zoom = uistate.tileset_zoom;
    while( is_moving_zone && square_dist( start_point, end_point ) > 256 / get_zoom() &&
           get_zoom() != 4 ) {
        zoom_out();
    }
    mark_main_ui_adaptor_resize();
#endif
    do {
        u.view_offset = center - u.pos_bub();
        if( select_zone ) {
            if( has_first_point ) {
                zone_start = start_point;
                zone_end = lp;
            } else {
                zone_start = lp;
                zone_end = std::nullopt;
            }
            // Actually accessed from the terrain overlay callback `zone_cb` in the
            // call to `ui_manager::redraw`.
            //NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
            zone_blink = blink;
        }

        if( is_moving_zone ) {
            zone_start = lp - ( start_point.raw() + end_point.raw() ) / 2 + start_point.raw();
            zone_end = lp - ( start_point.raw() + end_point.raw() ) / 2 + end_point.raw();
            // Actually accessed from the terrain overlay callback `zone_cb` in the
            // call to `ui_manager::redraw`.
            //NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
            zone_blink = blink;
        }
        ccb::internal::game_split::mark_tileset_draw_cache_dirty();
        invalidate_main_ui_adaptor();
        ui_manager::redraw();

        if( ( select_zone && has_first_point ) || is_moving_zone ) {
            ctxt.set_timeout( get_option<int>( "BLINK_SPEED" ) );
        }

        //Wait for input
        // only specify a timeout here if "EDGE_SCROLL" is enabled
        // otherwise use the previously set timeout
        const tripoint_rel_ms edge_scroll = mouse_edge_scrolling_terrain( ctxt );
        const int scroll_timeout = get_option<int>( "EDGE_SCROLL" );
        const bool edge_scrolling = edge_scroll != tripoint_rel_ms::zero && scroll_timeout >= 0;
        if( edge_scrolling ) {
            action = ctxt.handle_input( scroll_timeout );
        } else {
            action = ctxt.handle_input();
        }
        if( ( action == "LEVEL_UP" || action == "LEVEL_DOWN" || action == "MOUSE_MOVE" ||
              ctxt.get_direction_rel_ms( action ) ) && ( ( select_zone && has_first_point ) ||
                      is_moving_zone ) ) {
            blink = true; // Always draw blink symbols when moving cursor
        } else if( action == "TIMEOUT" ) {
            blink = !blink;
        }
        if( action == "LIST_ITEMS" ) {
            result.selection = list_surroundings( peeking );
            if( result.selection ) {
                break;
            }
        } else if( action == "TOGGLE_FAST_SCROLL" ) {
            fast_scroll = !fast_scroll;
        } else if( action == "map" ) {
            uistate.open_menu = [center, &here]() {
                ui::omap::look_around_map( here.get_abs( center ) );
            };
            break;
        } else if( action == "toggle_pixel_minimap" ) {
            toggle_pixel_minimap();

            if( show_window && ui ) {
                ui->mark_resize();
            }
        } else if( action == "LEVEL_UP" || action == "LEVEL_DOWN" ) {
            const int dz = action == "LEVEL_UP" ? 1 : -1;
            lz = clamp( lz + dz, min_levz, max_levz );
            center.z() = clamp( center.z() + dz, min_levz, max_levz );

            add_msg_debug( debugmode::DF_GAME, "levx: %d, levy: %d, levz: %d",
                           here.get_abs_sub().x(), here.get_abs_sub().y(), center.z() );
            u.view_offset.z() = center.z() - u.posz();
            here.invalidate_map_cache( center.z() );
            // Fix player character not visible from above
            here.build_map_cache( here.observer_position( u ).z() );
            here.invalidate_visibility_cache();
        } else if( action == "TRAVEL_TO" && peeking ) {
            result.selection = select_view_action( view_action::kind::travel, u, here, lp );
            break;
        } else if( action == "TRAVEL_TO" ) {
            const std::optional<std::vector<tripoint_bub_ms>> try_route = safe_route_to( u, lp,
            0,  []( const std::string & msg ) {
                add_msg( msg );
            } );
            if( try_route.has_value() ) {
                u.set_destination( *try_route );
                continue;
            }
        } else if( action == "debug_hour_timer" ) {
            toggle_debug_hour_timer();
        } else if( action == "EXTENDED_DESCRIPTION" ) {
            extended_description_window ext_desc( lp );
            ext_desc.show();
        } else if( action == "CHANGE_MONSTER_NAME" ) {
            creature_tracker &creatures = get_creature_tracker();
            monster *const mon = creatures.creature_at<monster>( lp, true );
            if( mon && u.sees( here, *mon ) ) {
                view_action selected = select_view_action( view_action::kind::rename, u, here, lp, mon );
                if( ccb::core::has_active_ui_prompt_hook() ) {
                    if( const std::optional<std::string> input = ccb::core::try_headless_text_input(
                            "game::rename_monster", _( "Nickname:" ), mon->nickname ) ) {
                        selected.name = *input;
                    }
                } else {
                    string_input_popup_imgui popup( 50, mon->nickname );
                    popup.set_label( _( "Nickname:" ) );
                    selected.name = popup.query();
                }
                if( peeking ) {
                    result.selection = std::move( selected );
                    break;
                }
                apply_view_action( selected );
            }
        } else if( action == "CENTER" ) {
            center = peeking ? here.observer_position( u ) : u.pos_bub();
            lp = center;
            u.view_offset.z() = center.z() - u.posz();
        } else if( action == "MOUSE_MOVE" || action == "TIMEOUT" ) {
            // This block is structured this way so that edge scroll can work
            // whether the mouse is moving at the edge or simply stationary
            // at the edge. But even if edge scroll isn't in play, there's
            // other things for us to do here.

            if( edge_scrolling ) {
                center += action == "MOUSE_MOVE" ? edge_scroll * 2 : edge_scroll;
            } else if( action == "MOUSE_MOVE" ) {
                const std::optional<tripoint_bub_ms> mouse_pos = ctxt.get_coordinates( w_terrain,
                    ter_view_p.raw().xy(),
                    true );
                if( mouse_pos ) {
                    lx = mouse_pos->x();
                    ly = mouse_pos->y();
                }
            }
        } else if( std::optional<tripoint_rel_ms> vec = ctxt.get_direction_rel_ms( action ) ) {
            if( fast_scroll ) {
                vec->x() *= soffset;
                vec->y() *= soffset;
            }

            lx = lx + vec->x();
            ly = ly + vec->y();
            center.x() = center.x() + vec->x();
            center.y() = center.y() + vec->y();
        } else if( action == "throw_blind" ) {
            result.peek_action = PA_BLIND_THROW;
        } else if( action == "throw_blind_wielded" ) {
            result.peek_action = PA_BLIND_THROW_WIELDED;
        } else if( action == "CONFIRM" && peeking ) {
            result.peek_action = PA_MOVE;
        } else if( action == "zoom_in" ) {
            center.xy() = lp.xy();
            zoom_in();
            mark_main_ui_adaptor_resize();
        } else if( action == "zoom_out" ) {
            center.xy() = lp.xy();
            zoom_out();
            mark_main_ui_adaptor_resize();
        }
    } while( action != "QUIT" && action != "CONFIRM" && action != "SELECT" && action != "TRAVEL_TO" &&
             action != "throw_blind" && action != "throw_blind_wielded" );

    if( center.z() != old_levz ) {
        here.invalidate_map_cache( old_levz );
        here.build_map_cache( old_levz );
        u.view_offset.z() = 0;
    }

    ctxt.reset_timeout();
    u.view_offset = prev_offset;
    zone_cb = nullptr;
    is_looking = false;

    reenter_fullscreen();
    bVMonsterLookFire = true;

    if( action == "CONFIRM" || action == "SELECT" ) {
        result.position = is_moving_zone ? zone_start.value() : lp;
    }

#if defined(TILES)
    if( is_moving_zone && get_zoom() != prev_tileset_zoom ) {
        // Reset the tileset zoom to the previous value
        set_zoom( prev_tileset_zoom );
        mark_main_ui_adaptor_resize();
    }
#endif

    return result;
}

look_around_result game::look_around( look_around_params looka_params )
{
    return look_around( looka_params.show_window, looka_params.center, looka_params.start_point,
                        looka_params.has_first_point, looka_params.select_zone, looka_params.peeking, false,
                        tripoint_bub_ms::zero,
                        looka_params.change_lv );
}

void draw_trail( const tripoint_bub_ms &start, const tripoint_bub_ms &end, const bool bDrawX )
{
    map &here = get_map();

    std::vector<tripoint_bub_ms> pts;
    avatar &player_character = get_avatar();
    const tripoint_bub_ms pos = player_character.pos_bub( here );
    tripoint_bub_ms center = pos + player_character.view_offset;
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
        if( pts.empty() ) {
            mvwputch( g->w_terrain, point( POSX, POSY ), c_white, sym );
        } else {
            mvwputch( g->w_terrain, pts.back().raw().xy() - player_character.view_offset.xy().raw() +
                      point( POSX - pos.x(), POSY - pos.y() ),
                      c_white, sym );
        }
    }
}

void game::draw_trail_to_square( const tripoint_rel_ms &t, bool bDrawX )
{
    ::draw_trail( u.pos_bub(), u.pos_bub() + t, bDrawX );
}
std::optional<view_action> game::list_surroundings( bool defer_action )
{
    defer_action = defer_action || m.observer_viewpoint( u ).has_value();
    temp_exit_fullscreen();
    std::optional<tripoint_bub_ms> path_start = m.observer_position( u );
    std::optional<tripoint_bub_ms> path_end = std::nullopt;
    surroundings_menu vmenu( u, m, path_end, 55 );
    shared_ptr_fast<draw_callback_t> trail_cb = create_trail_callback( path_start, path_end, true );
    add_draw_callback( trail_cb );
    auto selection = vmenu.execute( defer_action );
    reenter_fullscreen();
    return selection;
}

bool game::apply_view_action( const view_action &selection )
{
    map &here = get_map();
    if( here.observer_viewpoint( u ) || !selection.visible_to( u, here ) ) {
        return false;
    }
    // visibility was queried through the copied observation; all gameplay below
    // uses the real actor and restored sight caches.
    here.build_map_cache( u.posz() );
    here.update_visibility_cache( u.posz() );
    if( selection.action == view_action::kind::travel ) {
        const auto route = safe_route_to( u, here.get_bub( selection.target ), selection.distance,
        []( const std::string & msg ) {
            add_msg( msg );
        }, true );
        if( route && !route->empty() ) {
            u.set_destination( *route );
            return true;
        }
    } else if( selection.action == view_action::kind::fire ) {
        if( selection.subject && u.sees( here, *selection.subject ) ) {
            u.last_target = shared_from( *selection.subject );
            u.recoil = MAX_RECOIL;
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
