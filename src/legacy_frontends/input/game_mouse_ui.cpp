#define MP_ENABLED
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <utility>

#include "core/android_ui_mode.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/live_view.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/uistate.h"
#if !defined(TUI)
    #include "legacy_frontends/curses/cursesport.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#elif defined(TILES)
    #include "legacy_frontends/sdl/sdltiles.h"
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
            const std::optional<tripoint_bub_ms> mouse_pos = ctxt.get_coordinates( game_windows(
                    *this ).w_terrain,
                ter_view_p.raw().xy(),
                true );
            if( mouse_pos && ( !liveview_pos || *mouse_pos != *liveview_pos ) ) {
                liveview_pos = mouse_pos;
                game_windows( *this ).liveview->show( liveview_pos->raw() );
            } else if( !mouse_pos ) {
                liveview_pos.reset();
                game_windows( *this ).liveview->hide();
            }
            ui_manager::redraw();
        }
    } while( action == "MOUSE_MOVE" ); // Freeze animation when moving the mouse

    if( action != "TIMEOUT" ) {
        // Keyboard event, break out of animation loop
        game_windows( *this ).liveview->hide();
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

void game::on_options_changed()
{
#if defined(TILES)
    on_tiles_options_changed();
#endif
    refresh_mouse_config();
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
