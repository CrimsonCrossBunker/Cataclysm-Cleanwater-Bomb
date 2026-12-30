#include "game.h"
#include "legacy_frontends/input/input_subtile.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#if defined(__ANDROID__)
    #include "core/android_ui_mode.h"
#endif
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"
#include "domains/game/view_action.h"
#include "domains/game/world_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_lazy_z.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/point.h"
#include "domains/creatures/monster.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/game_tile_info_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/tileset_bridge.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/uistate.h"
#include "legacy_frontends/zone_manager_ui.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/frame_clock.h"
#endif

namespace ccb::legacy_frontends::input_subtile
{

bool has_subtile_vehicle_at( const map &here, const tripoint_bub_ms &tile,
                             const std::optional<point> &sub )
{
    if( const optional_vpart_position vp = here.veh_at( tile ); vp && vp->vehicle().is_subtile() ) {
        return true;
    }
    if( !sub ) {
        return false;
    }
    for( const tripoint_bub_ms &near_p : here.points_in_radius( tile, 1 ) ) {
        if( near_p.z() != tile.z() ) {
            continue;
        }
        if( const optional_vpart_position nvp = here.veh_at( near_p );
            nvp && nvp->vehicle().is_subtile() &&
            !nvp->vehicle().parts_at_subtile_world( here, tile, *sub ).empty() ) {
            return true;
        }
    }
    return false;
}

} // namespace ccb::legacy_frontends::input_subtile

namespace
{

using ccb::legacy_frontends::input_subtile::has_subtile_vehicle_at;

enum class look_around_step {
    next,
    do_continue,
    do_break
};

struct look_around_state {
    avatar &u;
    map &here;
    input_context &ctxt;
    tripoint_bub_ms &center;
    tripoint_bub_ms lp;
    std::optional<point> sub_pos;
    tripoint_bub_ms start_point;
    tripoint_bub_ms end_point;
    int soffset = 0;
    bool &fast_scroll;
    bool has_first_point = false;
    bool select_zone = false;
    bool peeking = false;
    bool is_moving_zone = false;
    int old_levz = 0;
    int min_levz = 0;
    int max_levz = 0;
    bool blink = true;
    std::optional<tripoint_bub_ms> zone_start{};
    std::optional<tripoint_bub_ms> zone_end{};
    bool zone_blink = false;
    look_around_result result{};
};

void configure_look_around_window( game &g_inst, ui_adaptor &ui, catacurses::window &w_info )
{
    const int panel_width =
        panel_manager::get_manager().get_current_layout().panels().begin()->get_width();
    int height = pixel_minimap_option
                 ? TERMY - getmaxy( game_windows( g_inst ).w_pixel_minimap )
                 : TERMY;
    if( height < panel_width / 2 ) {
        height = panel_width / 2;
    }

    int la_x = TERMX - panel_width;
    if( get_option<std::string>( "LOOKAROUND_POSITION" ) == "left" ) {
        if( get_option<std::string>( "SIDEBAR_POSITION" ) == "right" ) {
            la_x = panel_manager::get_manager().get_width_left();
        } else {
            la_x = panel_manager::get_manager().get_width_left() - panel_width;
        }
    }
    w_info = catacurses::newwin( height, panel_width, point( la_x, 0 ) );
    ui.position_from_window( w_info );
}

void register_look_around_actions( input_context &ctxt, bool change_lv, int view_z_range,
                                   bool has_first_point, bool select_zone, bool peeking,
                                   bool is_moving_zone )
{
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
}

void draw_look_around_info( game &g_inst, const catacurses::window &w_info,
                            const look_around_state &st, const visibility_variables &cache )
{
    werase( w_info );
    draw_border( w_info );
    center_print( w_info, 0, c_white, string_format( _( "< <color_green>Look around</color> >" ) ) );

    creature_tracker &creatures = get_creature_tracker();
    monster *const mon = creatures.creature_at<monster>( st.lp, true );
    if( mon && st.u.sees( st.here, *mon ) ) {
        const std::string mon_name_text = string_format( _( "%s - %s" ),
                                          st.ctxt.get_desc( "CHANGE_MONSTER_NAME" ),
                                          st.ctxt.get_action_name( "CHANGE_MONSTER_NAME" ) );
        mvwprintz( w_info, point( 1, getmaxy( w_info ) - 4 ), c_red, mon_name_text );
    }

    const std::string ext_desc_text = string_format( _( "%s - %s" ),
                                      st.ctxt.get_desc( "EXTENDED_DESCRIPTION" ),
                                      st.ctxt.get_action_name( "EXTENDED_DESCRIPTION" ) );
    mvwprintz( w_info, point( 1, getmaxy( w_info ) - 3 ), c_light_green, ext_desc_text );

    const std::string fast_scroll_text = string_format( _( "%s - %s" ),
                                         st.ctxt.get_desc( "TOGGLE_FAST_SCROLL" ),
                                         st.ctxt.get_action_name( "TOGGLE_FAST_SCROLL" ) );
    mvwprintz( w_info, point( 1, getmaxy( w_info ) - 2 ),
               st.fast_scroll ? c_light_green : c_green, fast_scroll_text );

    if( !st.ctxt.keys_bound_to( "toggle_pixel_minimap" ).empty() ) {
        const std::string minimap_text = string_format( _( "%s - %s" ),
                                         st.ctxt.get_desc( "toggle_pixel_minimap" ),
                                         st.ctxt.get_action_name( "toggle_pixel_minimap" ) );
        right_print( w_info, getmaxy( w_info ) - 2, 1,
                     pixel_minimap_option ? c_light_green : c_green, minimap_text );
    }

    int first_line = 1;
    const int last_line = getmaxy( w_info ) - 4;
    game_tile_info_ui::pre_print_all_tile_info(
        g_inst, st.lp, w_info, first_line, last_line, cache, st.sub_pos );
    wnoutrefresh( w_info );
}

void step_look_around_direction( look_around_state &st, tripoint_rel_ms vec )
{
    if( st.fast_scroll ) {
        vec.x() *= st.soffset;
        vec.y() *= st.soffset;
        st.sub_pos.reset();
    }

    if( !st.is_moving_zone && !st.fast_scroll && vec.xy() != point_rel_ms::zero ) {
        if( st.sub_pos ) {
            const point global_sub = st.lp.xy().raw() * 8 + *st.sub_pos + vec.xy().raw();
            const tripoint_bub_ms next_lp( divide_round_down( global_sub.x, 8 ),
                                           divide_round_down( global_sub.y, 8 ), st.lp.z() );
            const point next_sub = global_sub - next_lp.xy().raw() * 8;
            const point_rel_ms tile_delta = next_lp.xy() - st.lp.xy();
            st.lp = next_lp;
            st.center.x() += tile_delta.x();
            st.center.y() += tile_delta.y();
            if( has_subtile_vehicle_at( st.here, st.lp, next_sub ) ) {
                st.sub_pos = next_sub;
            } else {
                st.sub_pos.reset();
            }
        } else {
            st.lp = st.lp + vec.xy();
            st.center.x() += vec.x();
            st.center.y() += vec.y();
            if( has_subtile_vehicle_at( st.here, st.lp, std::nullopt ) ) {
                st.sub_pos = point(
                                 vec.x() > 0 ? 0 : ( vec.x() < 0 ? 7 : 3 ),
                                 vec.y() > 0 ? 0 : ( vec.y() < 0 ? 7 : 3 ) );
            }
        }
        return;
    }

    st.lp.x() += vec.x();
    st.lp.y() += vec.y();
    st.center.x() += vec.x();
    st.center.y() += vec.y();
    if( !st.is_moving_zone && has_subtile_vehicle_at( st.here, st.lp, std::nullopt ) ) {
        st.sub_pos = point( 3, 3 );
    } else {
        st.sub_pos.reset();
    }
}

void handle_look_around_mouse_or_timeout( game &g_inst, look_around_state &st,
        const std::string &action, const tripoint_rel_ms &edge_scroll, bool edge_scrolling )
{
    if( edge_scrolling ) {
        st.center += action == "MOUSE_MOVE" ? edge_scroll * 2 : edge_scroll;
        return;
    }
    if( action != "MOUSE_MOVE" ) {
        return;
    }
    const std::optional<std::pair<tripoint_bub_ms, point>> mouse_sub =
                st.ctxt.get_subtile_coordinates( game_windows( g_inst ).w_terrain,
                        g_inst.ter_view_p.raw().xy(), true );
    if( !mouse_sub ) {
        return;
    }
    st.lp.x() = mouse_sub->first.x();
    st.lp.y() = mouse_sub->first.y();
    if( !st.is_moving_zone && has_subtile_vehicle_at( st.here, st.lp, mouse_sub->second ) ) {
        st.sub_pos = mouse_sub->second;
    } else {
        st.sub_pos.reset();
    }
}

void handle_look_around_level( look_around_state &st, int dz )
{
    const int next_z = clamp( st.center.z() + dz, st.min_levz, st.max_levz );
    if( !st.here.ensure_z_in_window( tripoint_bub_ms( st.center.xy(), next_z ) ) ) {
        return;
    }
    ccb::domains::maps::materialize_deferred_around_focus(
        st.here, tripoint_bub_ms( st.center.xy(), next_z ), 2, true );
    st.lp.z() = clamp( st.lp.z() + dz, st.min_levz, st.max_levz );
    st.center.z() = next_z;

    add_msg_debug( debugmode::DF_GAME, "levx: %d, levy: %d, levz: %d",
                   st.here.get_abs_sub().x(), st.here.get_abs_sub().y(), st.center.z() );
    st.u.mind().view_offset.z() = st.center.z() - st.u.posz();
    st.here.invalidate_map_cache( st.center.z() );
    ccb::domains::maps::build_map_cache(
        st.here, ccb::domains::maps::observer_position( st.here, st.u ).z() );
    st.here.invalidate_visibility_cache();
    if( !has_subtile_vehicle_at( st.here, st.lp, st.sub_pos ) ) {
        st.sub_pos.reset();
    } else if( !st.sub_pos ) {
        st.sub_pos = point( 3, 3 );
    }
}

look_around_step handle_look_around_action( game &g_inst, look_around_state &st,
        const std::string &action, const tripoint_rel_ms &edge_scroll, bool edge_scrolling,
        bool show_window, ui_adaptor *ui )
{
    if( action == "LIST_ITEMS" ) {
        st.result.selection = ccb::domains::game::list_surroundings( g_inst.runtime(), st.peeking );
        return st.result.selection ? look_around_step::do_break : look_around_step::next;
    }
    if( action == "TOGGLE_FAST_SCROLL" ) {
        st.fast_scroll = !st.fast_scroll;
    } else if( action == "map" ) {
        uistate.open_menu = [&here = st.here, center = st.center]() {
            ui::omap::look_around_map( here.get_abs( center ) );
        };
        return look_around_step::do_break;
    } else if( action == "toggle_pixel_minimap" ) {
        g_inst.toggle_pixel_minimap();
        if( show_window && ui ) {
            ui->mark_resize();
        }
    } else if( action == "LEVEL_UP" || action == "LEVEL_DOWN" ) {
        handle_look_around_level( st, action == "LEVEL_UP" ? 1 : -1 );
    } else if( action == "TRAVEL_TO" && st.peeking ) {
        st.result.selection = select_view_action( view_action::kind::travel, st.u, st.here, st.lp );
        return look_around_step::do_break;
    } else if( action == "TRAVEL_TO" ) {
        const std::optional<std::vector<tripoint_bub_ms>> try_route = g_inst.safe_route_to(
        st.u, st.lp, 0, []( const std::string & msg ) {
            add_msg( msg );
        } );
        if( try_route.has_value() ) {
            ccb::domains::character::set_destination( st.u, *try_route );
            return look_around_step::do_continue;
        }
    } else if( action == "debug_hour_timer" ) {
        g_inst.toggle_debug_hour_timer();
    } else if( action == "EXTENDED_DESCRIPTION" ) {
        extended_description_window ext_desc( st.lp );
        ext_desc.show();
    } else if( action == "CHANGE_MONSTER_NAME" ) {
        creature_tracker &creatures = get_creature_tracker();
        monster *const mon = creatures.creature_at<monster>( st.lp, true );
        if( mon && st.u.sees( st.here, *mon ) ) {
            view_action selected = select_view_action(
                                       view_action::kind::rename, st.u, st.here, st.lp, mon );
            if( const std::optional<std::string> input =
                    ccb::legacy_frontends::menus::prompt_text_imgui(
                        "game::rename_monster", 50, mon->nickname, _( "Nickname:" ) ) ) {
                selected.name = *input;
            }
            if( st.peeking ) {
                st.result.selection = std::move( selected );
                return look_around_step::do_break;
            }
            g_inst.apply_view_action( selected );
        }
    } else if( action == "CENTER" ) {
        st.center = st.peeking
                    ? ccb::domains::maps::observer_position( st.here, st.u )
                    : st.u.pos_bub();
        st.lp = st.center;
        st.u.mind().view_offset.z() = st.center.z() - st.u.posz();
        st.sub_pos = has_subtile_vehicle_at( st.here, st.lp, std::nullopt )
                     ? std::optional<point>( point( 3, 3 ) )
                     : std::nullopt;
    } else if( action == "MOUSE_MOVE" || action == "TIMEOUT" ) {
        handle_look_around_mouse_or_timeout( g_inst, st, action, edge_scroll, edge_scrolling );
    } else if( std::optional<tripoint_rel_ms> vec = st.ctxt.get_direction_rel_ms( action ) ) {
        step_look_around_direction( st, *vec );
    } else if( action == "throw_blind" ) {
        st.result.peek_action = PA_BLIND_THROW;
    } else if( action == "throw_blind_wielded" ) {
        st.result.peek_action = PA_BLIND_THROW_WIELDED;
    } else if( action == "CONFIRM" && st.peeking ) {
        st.result.peek_action = PA_MOVE;
    } else if( action == "zoom_in" ) {
        st.center.xy() = st.lp.xy();
        g_inst.zoom_in();
        g_inst.mark_main_ui_adaptor_resize();
    } else if( action == "zoom_out" ) {
        st.center.xy() = st.lp.xy();
        g_inst.zoom_out();
        g_inst.mark_main_ui_adaptor_resize();
    }
    return look_around_step::next;
}

void update_look_around_zones( look_around_state &st )
{
    st.u.mind().view_offset = st.center - st.u.pos_bub();
    if( st.select_zone ) {
        if( st.has_first_point ) {
            st.zone_start = st.start_point;
            st.zone_end = st.lp;
        } else {
            st.zone_start = st.lp;
            st.zone_end = std::nullopt;
        }
        //NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
        st.zone_blink = st.blink;
    }
    if( st.is_moving_zone ) {
        st.zone_start =
            st.lp - ( st.start_point.raw() + st.end_point.raw() ) / 2 + st.start_point.raw();
        st.zone_end =
            st.lp - ( st.start_point.raw() + st.end_point.raw() ) / 2 + st.end_point.raw();
        //NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores)
        st.zone_blink = st.blink;
    }
}

bool should_exit_look_around( const std::string &action )
{
    return action == "QUIT" || action == "CONFIRM" || action == "SELECT" ||
           action == "TRAVEL_TO" || action == "throw_blind" || action == "throw_blind_wielded";
}

std::string run_look_around_loop( game &g_inst, look_around_state &st, bool show_window,
                                  ui_adaptor *ui )
{
    std::string action;
    do {
        update_look_around_zones( st );
        ccb::internal::game_split::mark_tileset_draw_cache_dirty();
        g_inst.invalidate_main_ui_adaptor();
        ui_manager::redraw();

        if( ( st.select_zone && st.has_first_point ) || st.is_moving_zone ) {
            st.ctxt.set_timeout( get_option<int>( "BLINK_SPEED" ) );
        }
        const tripoint_rel_ms edge_scroll = g_inst.mouse_edge_scrolling_terrain( st.ctxt );
        const int scroll_timeout = get_option<int>( "EDGE_SCROLL" );
        const bool edge_scrolling = edge_scroll != tripoint_rel_ms::zero && scroll_timeout >= 0;
        const bool camera_animating = ccb::legacy_frontends::has_gliding_or_shake_anim_bridge();
        if( camera_animating ) {
#if defined(TILES)
            const int anim_wait = std::max( 1, ccb::frame_clock::next_frame_wait_ms() );
#else
            const int anim_wait = 16;
#endif
            int wait_ms = anim_wait;
            if( edge_scrolling ) {
                wait_ms = std::min( scroll_timeout, anim_wait );
            }
            action = st.ctxt.handle_input( wait_ms );
        } else {
#if defined(TILES)
            ccb::frame_clock::instance().reset_anim_pacing();
#endif
            if( edge_scrolling ) {
                action = st.ctxt.handle_input( scroll_timeout );
            } else {
                action = st.ctxt.handle_input();
            }
        }

        if( ( action == "LEVEL_UP" || action == "LEVEL_DOWN" || action == "MOUSE_MOVE" ||
              st.ctxt.get_direction_rel_ms( action ) ) &&
            ( ( st.select_zone && st.has_first_point ) || st.is_moving_zone ) ) {
            st.blink = true;
        } else if( action == "TIMEOUT" && !camera_animating ) {
            st.blink = !st.blink;
        }
        const look_around_step step = handle_look_around_action(
                                          g_inst, st, action, edge_scroll, edge_scrolling, show_window, ui );
        if( step == look_around_step::do_break ) {
            break;
        }
        if( step == look_around_step::do_continue ) {
            continue;
        }
    } while( !should_exit_look_around( action ) );
    return action;
}

} // namespace

std::optional<tripoint_bub_ms> game::look_around()
{
    avatar &u = sim_world().u;
    tripoint_bub_ms center = u.pos_bub() + u.mind().view_offset;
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
    if( ccb::legacy_frontends::menus::is_prompt_headless() ) {
        return look_around_result{};
    }
    avatar &u = sim_world().u;
    map &here = get_map();
    if( !here.ensure_z_in_window( center ) ) {
        return look_around_result{};
    }
    const int view_z_range = ccb::domains::maps::observer_z_range( here, u );
    bVMonsterLookFire = false;
    temp_exit_fullscreen();

    static bool fast_scroll = false;
    const int old_levz = peeking
                         ? ccb::domains::maps::observer_position( here, u ).z()
                         : here.get_abs_sub().z();
    input_context ctxt( "LOOK" );
    register_look_around_actions( ctxt, change_lv, view_z_range, has_first_point,
                                  select_zone, peeking, is_moving_zone );
    tripoint_bub_ms init_lp( is_moving_zone
                             ? tripoint_bub_ms( ( start_point.raw() + end_point.raw() ) / 2 )
                             : start_point );
    std::optional<point> init_sub;
    if( !is_moving_zone && has_subtile_vehicle_at( here, init_lp, std::nullopt ) ) {
        init_sub = point( 3, 3 );
    }
    look_around_state st {
        u, here, ctxt, center, init_lp, init_sub, start_point, end_point,
        get_option<int>( "FAST_SCROLL_OFFSET" ), fast_scroll,
        has_first_point, select_zone, peeking, is_moving_zone, old_levz,
        old_levz - view_z_range,
        old_levz + view_z_range
    };

    here.update_visibility_cache( old_levz );
    const visibility_variables &cache = here.get_visibility_variables_cache();

    std::unique_ptr<ui_adaptor> ui;
    catacurses::window w_info;
    shared_ptr_fast<draw_callback_t> ter_indicator_cb;
    if( show_window ) {
        ui = std::make_unique<ui_adaptor>();
        ui->on_screen_resize( [&]( ui_adaptor & adaptor ) {
            configure_look_around_window( *this, adaptor, w_info );
        } );
        ui->mark_resize();
        ui->on_redraw( [&]( const ui_adaptor & ) {
            draw_look_around_info( *this, w_info, st, cache );
        } );
        ter_indicator_cb = make_shared_fast<draw_callback_t>( [&]() {
            draw_look_around_cursor( st.lp, cache, st.sub_pos );
        } );
        add_draw_callback( ter_indicator_cb );
    }

    bool zone_cursor = true;
    shared_ptr_fast<draw_callback_t> zone_cb = zone_manager_ui::create_zone_callback(
                st.zone_start, st.zone_end, st.zone_blink, zone_cursor, is_moving_zone );
    add_draw_callback( zone_cb );

    is_looking = true;
    const tripoint_rel_ms prev_offset = u.mind().view_offset;
#if defined(TILES)
    const int prev_tileset_zoom = uistate.tileset_zoom;
    while( is_moving_zone && square_dist( start_point, end_point ) > 256 / get_zoom() &&
           get_zoom() != 4 ) {
        zoom_out();
    }
    mark_main_ui_adaptor_resize();
#endif

    DebugLog( D_PEDANTIC_INFO, D_GAME ) << __FILE__ << ":" << __LINE__ << ": : calling handle_input()";
    const std::string action = run_look_around_loop( *this, st, show_window, ui.get() );

    if( center.z() != old_levz ) {
        here.invalidate_map_cache( old_levz );
        ccb::domains::maps::build_map_cache( here, old_levz );
        u.mind().view_offset.z() = 0;
    }

    ctxt.reset_timeout();
    u.mind().view_offset = prev_offset;
    zone_cb = nullptr;
    ter_indicator_cb.reset();
    ui.reset();
    is_looking = false;

    reenter_fullscreen();
    bVMonsterLookFire = true;

    if( action == "CONFIRM" || action == "SELECT" ) {
        st.result.position = is_moving_zone ? st.zone_start.value() : st.lp;
        st.result.subtile = is_moving_zone ? std::nullopt : st.sub_pos;
    }
#if defined(TILES)
    if( is_moving_zone && get_zoom() != prev_tileset_zoom ) {
        set_zoom( prev_tileset_zoom );
        mark_main_ui_adaptor_resize();
    }
#endif
    return st.result;
}

look_around_result game::look_around( look_around_params looka_params )
{
    return look_around( looka_params.show_window, looka_params.center, looka_params.start_point,
                        looka_params.has_first_point, looka_params.select_zone, looka_params.peeking,
                        false, tripoint_bub_ms::zero, looka_params.change_lv );
}
