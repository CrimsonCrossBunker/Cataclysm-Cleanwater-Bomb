#include "domains/worldgen/overmap_ui.h"

#include "legacy_frontends/menus/overmap_sidebar_ui.h"
#include "legacy_frontends/menus/overmap_ui_helpers.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "avatar.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/game/sim_world.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_menu.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_debug.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/game_ui.h"
#include "legacy_frontends/menus/overmap_atlas_chart.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/sdl/frame_clock.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/smooth_camera.h"
#endif
#include "legacy_frontends/uistate.h"
#include "sim/world/world_runtime.h"
#include "session/multiplayer/mp_gamestate.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

namespace
{
double overmap_open_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }();
    return threshold;
}

struct OvermapOpenProbe {
    double threshold_ms = overmap_open_slow_threshold_ms();
    std::chrono::steady_clock::time_point open_started =
        threshold_ms > 0.0 ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    std::chrono::steady_clock::time_point draw_started{};
    bool active = threshold_ms > 0.0;

    void before_redraw() {
        if( active ) {
            draw_started = std::chrono::steady_clock::now();
        }
    }

    void after_redraw() {
        if( !active ) {
            return;
        }
        active = false;
        const auto done = std::chrono::steady_clock::now();
        const double total_ms = std::chrono::duration<double, std::milli>( done - open_started ).count();
        const double setup_ms = std::chrono::duration<double, std::milli>( draw_started -
            open_started ).count();
        const double first_redraw_ms = std::chrono::duration<double, std::milli>
                                       ( done - draw_started ).count();
        if( total_ms >= threshold_ms ) {
            DebugLog( D_WARNING, D_MAIN )
                    << "slow overmap_open: total_ms=" << total_ms
                    << " setup_ms=" << setup_ms
                    << " first_redraw_ms=" << first_redraw_ms;
        }
    }
};

void update_tracked_pets_for_overmap()
{
    for( const shared_ptr_fast<monster> &pet : get_creature_tracker().get_monsters_list() ) {
        if( pet->has_flag( mon_flag_PET_MOUNTABLE ) &&
            ( get_avatar().sees( get_map(), *pet ) || pet->mounted_player == &get_avatar() ) ) {
            overmap_buffer.update_tracked_pet( *pet, get_avatar() );
        }
    }
}

void register_overmap_display_context( input_context &ictxt, bool debug_editor )
{
    for( const char *act : {
        "ANY_INPUT", "CONFIRM", "LEVEL_UP", "LEVEL_DOWN", "zoom_in", "zoom_out",
        "HELP_KEYBINDINGS", "MOUSE_MOVE", "SELECT", "CHOOSE_DESTINATION",
        "CHOOSE_DESTINATION_DIRECT", "CENTER_ON_DESTINATION", "GO_TO_DESTINATION",
        "look", "CENTER", "CREATE_NOTE", "DELETE_NOTE", "MARK_DANGER", "SEARCH",
        "LIST_NOTES", "CREATE_POINT_OF_INTEREST", "TOGGLE_MAP_NOTES", "TOGGLE_BLINKING",
        "TOGGLE_OVERLAYS", "TOGGLE_HORDES", "TOGGLE_LAND_USE_CODES", "TOGGLE_CITY_LABELS",
        "TOGGLE_MAP_REVEALS", "TOGGLE_EXPLORED", "TOGGLE_FAST_SCROLL",
        "TOGGLE_OVERMAP_WEATHER", "TOGGLE_FOREST_TRAILS", "TOGGLE_FAST_TRAVEL",
        "COLLAPSE_OVERMAP_SIDEBAR_HEADERS", "EXPAND_OVERMAP_SIDEBAR_HEADERS", "MISSIONS"
    } ) {
        ictxt.register_action( act );
    }
    ictxt.register_directions();
    if( north_america::active() ) {
        ictxt.register_action( "NORTH_AMERICA_ATLAS" );
    }
    if( debug_editor ) {
        for( const char *act : {
            "PLACE_TERRAIN", "PLACE_SPECIAL", "PRINT_NOISE_MAPS",
            "SET_SPECIAL_ARGS", "LONG_TELEPORT", "MODIFY_HORDE", "REVEAL_MAP"
        } ) {
            ictxt.register_action( act );
        }
    }
    ictxt.register_action( "QUIT" );
}

void advance_overmap_display_path(
    const std::vector<tripoint_abs_omt> &display_path,
    std::vector<tripoint_abs_omt>::const_reverse_iterator &display_path_iter,
    std::chrono::time_point<std::chrono::steady_clock> &last_advance,
    tripoint_abs_omt &curs, std::string &action, bool &force_break )
{
    if( display_path.empty() ) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    std::chrono::milliseconds advance_time = std::chrono::milliseconds( 1000 ) / display_path.size();
    advance_time = std::max( advance_time, std::chrono::milliseconds( 1 ) );
    if( now <= last_advance + advance_time ) {
        return;
    }
    if( display_path_iter != display_path.rend() ) {
        curs = *display_path_iter;
        last_advance = now;
        display_path_iter++;
    } else if( now > last_advance + advance_time * 10 ) {
        action = "QUIT";
        force_break = true;
    }
}

void handle_overmap_notes_and_travel_action(
    std::string &action, tripoint_abs_omt &curs, bool &keep_overmap_ui )
{
    if( action == "CREATE_NOTE" ) {
        overmap_ui::create_note( curs );
    } else if( action == "DELETE_NOTE" ) {
        if( overmap_buffer.has_note( curs ) && query_yn( _( "Really delete note?" ) ) ) {
            overmap_buffer.delete_note( curs );
            cata_mp::mp_sync_note_delete( curs );
        }
    } else if( action == "MARK_DANGER" ) {
        const int danger_radius = overmap_buffer.note_danger_radius( curs );
        if( danger_radius >= 0 && query_yn( _( "Remove dangerous mark?" ) ) ) {
            overmap_buffer.mark_note_dangerous( curs, 0, false );
            cata_mp::mp_sync_note_danger( curs, 0, false );
            return;
        }
        const bool has_note = overmap_buffer.has_note( curs ) ||
                              overmap_ui::create_note( curs, _( "Create a danger note." ) );
        const int max_amount = 20;
        int amount = clamp( danger_radius, 0, max_amount );
        // NOLINTNEXTLINE(cata-text-style): No need for two whitespaces
        if( has_note && query_int( amount, true, _( "Danger radius in overmap squares? (0-%d)" ),
                                   max_amount ) && amount >= 0 && amount <= max_amount ) {
            overmap_buffer.mark_note_dangerous( curs, amount, true );
            cata_mp::mp_sync_note_danger( curs, amount, true );
        }
    } else if( action == "LIST_NOTES" ) {
        const point_abs_omt p = overmap_ui::draw_notes( curs );
        if( !p.is_invalid() ) {
            curs.x() = p.x();
            curs.y() = p.y();
        }
    } else if( action == "CREATE_POINT_OF_INTEREST" ) {
        overmap_ui::toggle_point_of_interest( curs );
    } else if( action == "GO_TO_DESTINATION" ) {
        avatar &player_character = get_avatar();
        if( !player_character.mind().omt_path.empty() ) {
            const bool driving = player_character.body_state().in_vehicle &&
                                 player_character.body_state().controlling_vehicle;
            if( overmap_ui::try_travel_to_destination(
                    player_character, curs, player_character.mind().omt_path.front(), driving ) ) {
                action = "QUIT";
                keep_overmap_ui |= uistate.overmap_only_auto_travel;
            }
        }
    } else if( action == "CENTER_ON_DESTINATION" ) {
        avatar &player_character = get_avatar();
        if( !player_character.mind().omt_path.empty() ) {
            const tripoint_abs_omt p = player_character.mind().omt_path[0];
            curs.x() = p.x();
            curs.y() = p.y();
        }
    } else if( action == "CHOOSE_DESTINATION" || action == "CHOOSE_DESTINATION_DIRECT" ) {
        avatar &player_character = get_avatar();
        const bool driving = player_character.body_state().in_vehicle &&
                             player_character.body_state().controlling_vehicle;
        std::vector<tripoint_abs_omt> path = overmap_ui::get_overmap_path_to(
                curs, driving, action == "CHOOSE_DESTINATION_DIRECT" );
        const bool same_path_selected = path == player_character.mind().omt_path;
        if( !same_path_selected ) {
            player_character.mind().omt_path.swap( path );
        } else if( !player_character.mind().omt_path.empty() &&
                   overmap_ui::try_travel_to_destination( player_character, curs, curs, driving ) ) {
            action = "QUIT";
            keep_overmap_ui |= uistate.overmap_only_auto_travel;
        }
    }
}

bool handle_overmap_toggle_or_debug_action(
    std::string &action, const ui_adaptor &ui, overmap_sidebar &om_sidebar,
    const tripoint_abs_omt &orig, tripoint_abs_omt &curs,
    overmap_ui::overmap_draw_data_t &data, const map &here )
{
    if( action == "TOGGLE_BLINKING" ) {
        uistate.overmap_blinking = !uistate.overmap_blinking;
        if( !uistate.overmap_blinking ) {
            uistate.overmap_show_overlays = true;
        } else {
            data.show_explored = true;
        }
    } else if( action == "TOGGLE_OVERLAYS" ) {
        if( uistate.overmap_blinking ) {
            uistate.overmap_blinking = false;
            uistate.overmap_show_overlays = false;
            data.show_explored = false;
        } else {
            uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
            data.show_explored = !data.show_explored;
        }
    } else if( action == "TOGGLE_LAND_USE_CODES" && debug_mode ) {
        uistate.overmap_show_land_use_codes = !uistate.overmap_show_land_use_codes;
        if( g != nullptr ) {
            sync_overmap_ui_to_world_runtime( g->runtime() );
        }
    } else if( action == "TOGGLE_MAP_NOTES" ) {
        uistate.overmap_show_map_notes = !uistate.overmap_show_map_notes;
        if( g != nullptr ) {
            sync_overmap_ui_to_world_runtime( g->runtime() );
        }
    } else if( action == "TOGGLE_HORDES" ) {
        uistate.overmap_show_hordes = !uistate.overmap_show_hordes;
    } else if( action == "TOGGLE_CITY_LABELS" ) {
        uistate.overmap_show_city_labels = !uistate.overmap_show_city_labels;
    } else if( action == "TOGGLE_MAP_REVEALS" ) {
        uistate.overmap_show_revealed_omts = !uistate.overmap_show_revealed_omts;
    } else if( action == "TOGGLE_EXPLORED" ) {
        overmap_buffer.toggle_explored( curs );
    } else if( action == "TOGGLE_OVERMAP_WEATHER" ) {
        if( here.is_outside( get_player_character().pos_bub() ) ) {
            uistate.overmap_visible_weather = !uistate.overmap_visible_weather;
        }
    } else if( action == "TOGGLE_FAST_SCROLL" ) {
        uistate.overmap_fast_scroll = !uistate.overmap_fast_scroll;
    } else if( action == "TOGGLE_FOREST_TRAILS" ) {
        uistate.overmap_show_forest_trails = !uistate.overmap_show_forest_trails;
        if( g != nullptr ) {
            sync_overmap_ui_to_world_runtime( g->runtime() );
        }
    } else if( action == "TOGGLE_FAST_TRAVEL" ) {
        uistate.overmap_only_auto_travel = !uistate.overmap_only_auto_travel;
    } else if( action == "SEARCH" ) {
        return overmap_ui::search( ui, om_sidebar, curs, orig );
    } else if( action == "PLACE_TERRAIN" || action == "PLACE_SPECIAL" ) {
        overmap_ui::place_ter_or_special( ui, curs, action );
    } else if( action == "SET_SPECIAL_ARGS" ) {
        overmap_ui::set_special_args( curs );
    } else if( action == "LONG_TELEPORT" && !curs.is_invalid() ) {
        if( debug_menu::teleport_to_overmap( curs ) ) {
            action = "QUIT";
        }
    } else if( action == "MODIFY_HORDE" ) {
        overmap_ui::modify_horde_func( curs );
    } else if( action == "PRINT_NOISE_MAPS" ) {
        om_debug::print_noise_maps( curs );
    } else if( action == "REVEAL_MAP" ) {
        debug_menu::prompt_map_reveal( curs );
    } else if( action == "MISSIONS" ) {
        g->list_missions();
    } else if( action == "COLLAPSE_OVERMAP_SIDEBAR_HEADERS" ) {
        uistate.overmap_sidebar_state.set_all( false );
    } else if( action == "EXPAND_OVERMAP_SIDEBAR_HEADERS" ) {
        uistate.overmap_sidebar_state.set_all( true );
    }
    return true;
}

void setup_overmap_display_ui( overmap_ui::overmap_draw_data_t &data, input_context &ictxt,
                               bool debug_editor )
{
    data.ui->on_screen_resize( []( ui_adaptor & ui ) {
        OVERMAP_LEGEND_WIDTH = clamp( TERMX / 5, 28, 55 );
        OVERMAP_WINDOW_HEIGHT = TERMY;
        OVERMAP_WINDOW_WIDTH = TERMX - OVERMAP_LEGEND_WIDTH;
        OVERMAP_WINDOW_TERM_WIDTH = OVERMAP_WINDOW_WIDTH;
        OVERMAP_WINDOW_TERM_HEIGHT = OVERMAP_WINDOW_HEIGHT;
        to_overmap_font_dimension( OVERMAP_WINDOW_WIDTH, OVERMAP_WINDOW_HEIGHT );
        game_windows( *g ).w_overmap = catacurses::newwin( OVERMAP_WINDOW_HEIGHT,
            OVERMAP_WINDOW_WIDTH, point::zero );
        ui.position_from_window( catacurses::stdscr );
    } );
    data.ui->mark_resize();
    data.cursor_pos = data.select != tripoint_abs_omt( -1, -1, -1 ) ? data.select : data.origin_pos;
    register_overmap_display_context( ictxt, debug_editor );
    data.show_explored = true;
    data.ui->on_redraw( [&]( ui_adaptor & ) {
        overmap_ui::draw( g->overmap_data );
    } );
}

bool handle_overmap_navigation_action(
    std::string &action, input_context &ictxt, ui_adaptor &ui,
    const tripoint_abs_omt &orig, tripoint_abs_omt &curs,
    const overmap_ui::overmap_draw_data_t &data, const map &here,
    int fast_scroll_offset, tripoint_abs_omt &ret )
{
    std::optional<tripoint_rel_omt> mouse_pos;
    if( const std::optional<tripoint_rel_omt> vec = ictxt.get_direction_rel_omt( action ) ) {
        curs += vec->xy().raw() * ( uistate.overmap_fast_scroll ? fast_scroll_offset : 1 );
        return true;
    }
    if( action == "MOUSE_MOVE" || action == "TIMEOUT" ) {
        tripoint_rel_omt edge_scroll = g->mouse_edge_scrolling_overmap( ictxt );
        if( edge_scroll != tripoint_rel_omt::zero ) {
            if( action == "MOUSE_MOVE" ) {
                edge_scroll.raw() *= 2;
            }
            curs += edge_scroll;
        }
        return true;
    }
    if( action == "SELECT" &&
        ( mouse_pos = ictxt.get_coordinates_rel_omt( game_windows( *g ).w_overmap, point::zero, true ) ) ) {
        curs += mouse_pos->xy().raw();
        return true;
    }
    if( action == "look" ) {
        const tripoint_abs_ms pos = project_combine( curs, g->overmap_data.origin_remainder );
        const tripoint_bub_ms pos_rel = here.get_bub( pos );
        if( !here.inbounds_z( pos_rel.z() ) &&
            std::abs( pos_rel.z() - here.get_abs_sub().z() ) > here.z_range() ) {
            return true;
        }
        uistate.open_menu = [pos_rel]() {
            tripoint_bub_ms pos_cpy = pos_rel;
            g->look_around( true, pos_cpy, pos_rel, false, false, false, false, pos_rel );
        };
        action = "QUIT";
        return true;
    }
    if( action == "NORTH_AMERICA_ATLAS" ) {
        overmap_ui::show_north_america_chart( curs.xy(), debug_mode || data.debug_editor );
        return true;
    }
    if( action == "CENTER" ) {
        curs = orig;
        return true;
    }
    if( action == "LEVEL_DOWN" || action == "LEVEL_UP" ) {
        const bool atlas = north_america::elevation_active( &g->runtime() );
        const int bottom = atlas ? north_america::minimum_overmap_z( &g->runtime(), curs.xy() ) :
                           -OVERMAP_DEPTH;
        const int top = atlas ? north_america::maximum_overmap_z( &g->runtime(), curs.xy() ) :
                        OVERMAP_HEIGHT;
        curs.z() = std::clamp( curs.z() + ( action == "LEVEL_UP" ? 1 : -1 ), bottom, top );
        return true;
    }
    if( action == "zoom_out" ) {
        g->zoom_out_overmap();
        ui.mark_resize();
        return true;
    }
    if( action == "zoom_in" ) {
        g->zoom_in_overmap();
        ui.mark_resize();
        return true;
    }
    if( action == "CONFIRM" ) {
        ret = curs;
        return true;
    }
    if( action == "QUIT" ) {
        ret = tripoint_abs_omt::invalid;
        return true;
    }
    return false;
}

class teleporter_callback : public uilist_callback
{
    private:
        std::map<int, tripoint_abs_omt> index_pairs;
    public:
        explicit teleporter_callback( std::map<int, tripoint_abs_omt> &ip ) : index_pairs( ip ) {}
        float desired_extra_space_right() override {
            return 33 * ImGui::CalcTextSize( "X" ).x;
        }
        void refresh( uilist *menu ) override {
            ImGui::TableSetColumnIndex( 2 );
            const int entnum = menu->previewing;
            if( entnum >= 0 && static_cast<size_t>( entnum ) < index_pairs.size() ) {
                avatar &player_character = get_avatar();
                const int dist = rl_dist( player_character.pos_abs_omt(), index_pairs[entnum] );
                ImGui::Text( _( "Distance: %d %s" ), dist, index_pairs[entnum].to_string().c_str() );
                overmap_ui::draw_overmap_chunk_imgui( player_character, index_pairs[entnum], 29, 21 );
            }
        }
};
} // namespace

namespace overmap_ui
{
void sync_sim_overmap_nav()
{
    if( g == nullptr ) {
        return;
    }
    ccb::sim::SimOvermapNavState &nav = g->sim_world().overmap_nav;
    nav.overmap_only_auto_travel = g->overmap_data.overmap_only_auto_travel;
    nav.distance = g->overmap_data.distance;
    nav.origin_pos = g->overmap_data.origin_pos;
}

tripoint_abs_omt display()
{
    OvermapOpenProbe open_probe;
#if defined(TILES)
    reset_smooth_overmap_camera( /*reset_zoom=*/false );
#endif
    update_tracked_pets_for_overmap();
    if( uistate.overmap_show_land_use_codes && !debug_mode ) {
        uistate.overmap_show_land_use_codes = !uistate.overmap_show_land_use_codes;
    }

    map &here = get_map();
    overmap_draw_data_t &data = g->overmap_data;
    const tripoint_abs_omt &orig = data.origin_pos;
    const std::vector<tripoint_abs_omt> &display_path = data.display_path;
    input_context ictxt( "OVERMAP" );
#if defined(__ANDROID__)
    ictxt.set_hud_scene( "map.overmap", _( "Overmap" ) );
#endif
    background_pane bg_pane;
    data.ui = std::make_shared<ui_adaptor>();
    std::shared_ptr<ui_adaptor> ui = data.ui;
    overmap_sidebar om_sidebar( data, ictxt );
    setup_overmap_display_ui( data, ictxt, data.debug_editor );

    tripoint_abs_omt ret = tripoint_abs_omt::invalid;
    tripoint_abs_omt &curs = data.cursor_pos;
    std::string action;
    const int fast_scroll_offset = get_option<int>( "FAST_SCROLL_OFFSET" );
    auto last_blink = std::chrono::steady_clock::now();
    auto last_advance = std::chrono::steady_clock::now();
    auto display_path_iter = display_path.rbegin();
    bool keep_overmap_ui = false;

    bool map_dirty = true;
    do {
        if( map_dirty ) {
            ui->invalidate_ui();
        }
        open_probe.before_redraw();
        ui_manager::redraw();
        open_probe.after_redraw();
        const map_view_state drawn{ curs, uistate.overmap_show_overlays };
        map_dirty = true;
#if (defined TILES || defined _WIN32 || defined WINDOWS)
        int scroll_timeout = get_option<int>( "EDGE_SCROLL" );
        int timeout_ms = scroll_timeout < 0 ? 33 : scroll_timeout;
        if( overmap_tiles_animated() ) {
            const int frame_ms = ccb::frame_clock::next_frame_wait_ms();
            timeout_ms = timeout_ms < 0 ? frame_ms : std::min( timeout_ms, frame_ms );
        } else {
            ccb::frame_clock::instance().reset_anim_pacing();
        }
        action = ictxt.handle_input( timeout_ms );
#else
        action = ictxt.handle_input( get_option<int>( "BLINK_SPEED" ) );
#endif
        bool force_break = false;
        advance_overmap_display_path( display_path, display_path_iter, last_advance,
                                      curs, action, force_break );
        if( force_break ) {
            break;
        }
        if( !handle_overmap_navigation_action( action, ictxt, *ui, orig, curs, data, here,
                                               fast_scroll_offset, ret ) ) {
            handle_overmap_notes_and_travel_action( action, curs, keep_overmap_ui );
            if( !handle_overmap_toggle_or_debug_action( action, *ui, om_sidebar, orig, curs, data, here ) ) {
                continue;
            }
        }

        const auto now = std::chrono::steady_clock::now();
        if( now > last_blink + std::chrono::milliseconds( get_option<int>( "BLINK_SPEED" ) ) ) {
            if( uistate.overmap_blinking ) {
                uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
            }
            last_blink = now;
        }
        map_dirty = map_redraw_needed( action, drawn,
                                       map_view_state{ curs, uistate.overmap_show_overlays },
                                       overmap_tiles_animated() );
    } while( action != "QUIT" && action != "CONFIRM" );

    if( !keep_overmap_ui ) {
        ui::omap::force_quit();
    } else {
        data.overmap_only_auto_travel = true;
        sync_sim_overmap_nav();
    }
    return overmap_buffer.distance_limit( g->overmap_data.distance, g->overmap_data.origin_pos, ret )
           ? ret : tripoint_abs_omt::invalid;
}
} // namespace overmap_ui

void ui::omap::display()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_editor = debug_mode;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::look_around_map( tripoint_abs_ms starting_pos )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    std::tie( g->overmap_data.origin_pos,
              g->overmap_data.origin_remainder ) = project_remain<coords::omt>( starting_pos );
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::display_npc_path( tripoint_abs_omt starting_pos,
                                 const std::vector<tripoint_abs_omt> &display_path )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = starting_pos;
    g->overmap_data.display_path = display_path;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::display_hordes()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    overmap_ui::sync_sim_overmap_nav();
    uistate.overmap_debug_mongroup = true;
    sync_overmap_ui_to_world_runtime( g->runtime() );
    overmap_ui::display();
    uistate.overmap_debug_mongroup = false;
    sync_overmap_ui_to_world_runtime( g->runtime() );
}

void ui::omap::display_weather()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = OVERMAP_HEIGHT;
    g->overmap_data.origin_pos = pos;
    overmap_ui::sync_sim_overmap_nav();
    uistate.overmap_debug_weather = true;
    sync_overmap_ui_to_world_runtime( g->runtime() );
    overmap_ui::display();
    uistate.overmap_debug_weather = false;
    sync_overmap_ui_to_world_runtime( g->runtime() );
}

void ui::omap::display_visible_weather()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = OVERMAP_HEIGHT;
    g->overmap_data.origin_pos = pos;
    overmap_ui::sync_sim_overmap_nav();
    uistate.overmap_visible_weather = true;
    overmap_ui::display();
    uistate.overmap_visible_weather = false;
}

void ui::omap::display_scents()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_scent = true;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::display_editor()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_editor = true;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

void ui::omap::display_zones( const tripoint_abs_omt &center, const tripoint_abs_omt &select,
                              const std::string &zone_name )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = center;
    g->overmap_data.select = select;
    g->overmap_data.zone_position = select;
    g->overmap_data.zone_name = zone_name;
    overmap_ui::sync_sim_overmap_nav();
    overmap_ui::display();
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, bool show_debug_info,
        const int distance )
{
    return choose_point( message, get_player_character().pos_abs_omt(), show_debug_info, distance );
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, const tripoint_abs_omt &origin,
        bool show_debug_info, const int distance )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.message = message;
    g->overmap_data.origin_pos = origin;
    g->overmap_data.debug_info = show_debug_info;
    g->overmap_data.distance = distance;
    overmap_ui::sync_sim_overmap_nav();
    return overmap_ui::display();
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, int z, bool show_debug_info,
        const int distance )
{
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = z;
    return choose_point( message, pos, show_debug_info, distance );
}

void ui::omap::setup_cities_menu( uilist &cities_menu, std::vector<city> &cities_container )
{
    if( !get_option<bool>( "SELECT_STARTING_CITY" ) ) {
        return;
    }
    uilist_entry entry_random_city( RANDOM_CITY_ENTRY, true, '*',
                                    _( "<color_red>* Random city *</color>" ),
                                    _( "Location: <color_white>(?,?)</color>:<color_white>(?,?)</color>" ),
                                    //~ "pop" refers to population count
                                    _( "(pop <color_white>?</color>)" ) );
    cities_menu.entries.emplace_back( entry_random_city );
    cities_menu.desc_enabled = true;
    cities_menu.title = _( "Select a starting city" );
    for( const city &c : cities_container ) {
        uilist_entry entry( c.database_id, true, -1, string_format( _( "%s (size: %d)" ), c.name, c.size ),
                            string_format( _( "Location: <color_white>%s</color>:<color_white>%s</color>" ),
                                           c.pos_om.to_string(), c.pos.to_string() ),
                            //~ "pop" refers to population count
                            string_format( _( "(pop <color_white>%d</color>)" ), c.population ) );
        cities_menu.entries.emplace_back( entry );
    }
}

std::optional<city> ui::omap::select_city( uilist &cities_menu,
        std::vector<city> &cities_container, bool random )
{
    if( random ) {
        return random_entry( cities_container );
    }
    cities_menu.query();
    if( cities_menu.ret == RANDOM_CITY_ENTRY ) {
        return random_entry( cities_container );
    }
    if( cities_menu.ret == UILIST_CANCEL || cities_menu.entries.size() <= 1 ) {
        return std::nullopt;
    }
    return cities_container[cities_menu.selected - 1];
}

void ui::omap::range_mark( const tripoint_abs_omt &origin, int range, bool add_notes,
                           const std::string &message )
{
    std::vector<tripoint_abs_omt> note_pts;
    if( trigdist ) {
        note_pts.reserve( range * 7 );
        for( const tripoint_abs_omt &pos : points_on_radius_circ( origin, range ) ) {
            note_pts.emplace_back( pos );
        }
    } else {
        note_pts.reserve( range * 8 );
        for( int x = origin.x() - range; x < origin.x() + range + 1; x++ ) {
            note_pts.emplace_back( x, origin.y() - range, origin.z() );
            note_pts.emplace_back( x, origin.y() + range, origin.z() );
        }
        for( int y = origin.y() - range; y < origin.y() + range + 1; y++ ) {
            note_pts.emplace_back( origin.x() - range, y, origin.z() );
            note_pts.emplace_back( origin.x() + range, y, origin.z() );
        }
    }
    path_mark( note_pts, add_notes, message );
}

void ui::omap::line_mark( const tripoint_abs_omt &origin, const tripoint_abs_omt &dest,
                          bool add_notes, const std::string &message )
{
    path_mark( line_to( origin, dest ), add_notes, message );
}

void ui::omap::path_mark( const std::vector<tripoint_abs_omt> &note_pts, bool add_notes,
                          const std::string &message )
{
    for( const tripoint_abs_omt &pt : note_pts ) {
        if( add_notes ) {
            if( !overmap_buffer.has_note( pt ) ) {
                overmap_buffer.add_note( pt, message );
            }
        } else if( overmap_buffer.has_note( pt ) && overmap_buffer.note( pt ) == message ) {
            overmap_buffer.delete_note( pt );
        }
    }
}

void ui::omap::force_quit()
{
    overmap_ui::clear_generated_omts();
    g->overmap_data.ui = nullptr;
    g->overmap_data.overmap_only_auto_travel = false;
    overmap_ui::sync_sim_overmap_nav();
}

std::optional<tripoint_abs_omt> ccb::legacy_frontends::menus::choose_teleport_location_from_map(
    const std::map<tripoint_abs_omt, std::string> &known_teleporters )
{
    uilist teleport_selector;
    teleport_selector.desired_bounds = {
        -1.0,
        -1.0,
        std::max( 80, TERMX * 3 / 8 ) *ImGui::CalcTextSize( "X" ).x,
        clamp( static_cast<int>( known_teleporters.size() ), 24, TERMY * 9 / 10 ) *ImGui::GetTextLineHeightWithSpacing(),
    };

    int index = 0;
    std::map<int, tripoint_abs_omt> index_pairs;
    for( const std::pair<const tripoint_abs_omt, std::string> &gate : known_teleporters ) {
        teleport_selector.addentry( index, true, 0, gate.second );
        index_pairs.emplace( index, gate.first );
        index++;
    }
    teleporter_callback cb( index_pairs );
    teleport_selector.callback = &cb;
    teleport_selector.text = _( "Choose Translocation Location" );
    teleport_selector.query();

    if( teleport_selector.ret >= 0 ) {
        return index_pairs[teleport_selector.ret];
    }
    return std::nullopt;
}

std::optional<tripoint_abs_omt> teleporter_list::choose_teleport_location()
{
    return ccb::legacy_frontends::menus::choose_teleport_location_from_map( known_teleporters );
}
