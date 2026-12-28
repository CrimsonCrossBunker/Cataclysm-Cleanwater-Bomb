#define MP_ENABLED
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <string>
#include <utility>

#include "core/android_ui_mode.h"
#include "avatar.h"
#include "domains/systems/coordinates.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/input/input_subtile.h"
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
    std::optional<point> liveview_sub;

    do {
        action = ctxt.handle_input();
        if( action == "MOUSE_MOVE" ) {
            const std::optional<std::pair<tripoint_bub_ms, point>> mouse_sub =
                        ctxt.get_subtile_coordinates( game_windows( *this ).w_terrain,
                                ter_view_p.raw().xy(), true );
            if( mouse_sub ) {
                const tripoint_bub_ms pos = mouse_sub->first;
                const std::optional<point> sub =
                    ccb::legacy_frontends::input_subtile::has_subtile_vehicle_at(
                        get_map(), pos, mouse_sub->second )
                    ? std::optional<point>( mouse_sub->second )
                    : std::nullopt;
                if( !liveview_pos || pos != *liveview_pos || sub != liveview_sub ) {
                    liveview_pos = pos;
                    liveview_sub = sub;
                    game_windows( *this ).liveview->show( liveview_pos->raw(), liveview_sub );
                }
            } else if( liveview_pos ) {
                liveview_pos.reset();
                liveview_sub.reset();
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

namespace
{

void register_default_move_and_interact_actions( input_context &ctxt )
{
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
    for( const char *act : {
             "shift_n", "shift_ne", "shift_e", "shift_se", "shift_s", "shift_sw",
             "shift_w", "shift_nw", "cycle_move", "cycle_move_reverse", "reset_move",
             "toggle_run", "toggle_crouch", "toggle_prone", "open_movement",
             "open", "close", "smash", "loot", "examine", "examine_and_pickup"
         } ) {
        ctxt.register_action( act );
    }
    ctxt.register_action( "interact", to_translation( "Interact with tile" ) );
    for( const char *act : {
             "advinv", "pickup", "pickup_all", "grab", "haul", "haul_toggle",
             "butcher", "chat", "look", "peek", "listitems", "zones"
         } ) {
        ctxt.register_action( act );
    }
}

void register_default_inv_combat_craft_actions( input_context &ctxt, bool driving )
{
    for( const char *act : {
             "inventory", "compare"
         } ) {
        ctxt.register_action( act );
    }
    ctxt.register_action( driving ? "vehicle_shift_up" : "organize" );
    for( const char *act : {
             "apply", "apply_wielded", "wear", "take_off", "eat", "open_consume",
             "read", "wield", "pick_style", "active_technique", "reload_item",
             "reload_weapon", "reload_wielded", "insert", "unload", "throw",
             "throw_wielded", "fire", "fire_sweep", "cast_spell", "recast_spell",
             "fire_burst", "select_fire_mode", "release_bolt", "select_default_ammo", "drop",
             "unload_container", "drop_adj", "bionics", "mutations", "medical",
             "bodystatus", "sort_armor", "tidy_containers", "tidy_containers_rules",
             "wait", "craft"
         } ) {
        ctxt.register_action( act );
    }
    ctxt.register_action( driving ? "vehicle_shift_down" : "recraft" );
    for( const char *act : {
             "long_craft", "construct", "disassemble", "sleep", "control_vehicle",
             "auto_travel_mode", "safemode", "autosafe", "autoattack",
             "ignore_enemy", "whitelist_enemy", "workout"
         } ) {
        ctxt.register_action( act );
    }
}

void register_default_ui_debug_and_mouse_actions( input_context &ctxt )
{
    for( const char *act : {
             "save", "quicksave"
         } ) {
        ctxt.register_action( act );
    }
#if !defined(RELEASE)
    ctxt.register_action( "quickload" );
#endif
    for( const char *act : {
             "snapshot_menu", "quit_to_snapshot", "SUICIDE", "player_data", "map", "sky",
             "missions", "factions", "morale", "messages", "help", "HELP_KEYBINDINGS",
             "open_options", "open_autopickup", "open_autonotes", "open_safemode",
             "open_distraction_manager", "open_color", "open_world_mods",
             "debug", "debug_scent", "debug_scent_type", "debug_temp",
             "debug_visibility", "debug_lighting", "debug_radiation", "debug_hour_timer",
             "debug_mode", "zoom_out", "zoom_in"
         } ) {
        ctxt.register_action( act );
    }
#if !defined(__ANDROID__) && !defined(EMSCRIPTEN)
    ctxt.register_action( "toggle_fullscreen" );
#endif
    for( const char *act : {
             "toggle_pixel_minimap", "toggle_panel_adm", "reload_tileset",
             "toggle_auto_features", "toggle_auto_pulp_butcher", "toggle_auto_mining",
             "toggle_auto_foraging", "toggle_auto_pickup", "toggle_thief_mode",
             "toggle_prevent_occlusion", "diary", "action_menu", "main_menu"
         } ) {
        ctxt.register_action( act );
    }
#ifdef MP_ENABLED
    ctxt.register_action( "coop_session" );
#endif
    for( const char *act : {
             "item_action_menu", "ANY_INPUT", "COORDINATE", "MOUSE_MOVE",
             "SELECT", "CLICK_AND_DRAG", "SEC_SELECT"
         } ) {
        ctxt.register_action( act );
    }
}

input_context make_default_mode_input_context( bool driving )
{
    input_context ctxt( "DEFAULTMODE", keyboard_mode::keycode, /*register_on_stack=*/false );
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        ctxt.set_hud_scene( "gameplay.map", _( "Game map" ) );
    }
#endif
    register_default_move_and_interact_actions( ctxt );
    register_default_inv_combat_craft_actions( ctxt, driving );
    register_default_ui_debug_and_mouse_actions( ctxt );
    return ctxt;
}

} // namespace

const input_context &get_default_mode_input_context_for_mode( const bool driving )
{
    static input_context default_ctxt = make_default_mode_input_context( false );
    static input_context driving_ctxt = make_default_mode_input_context( true );
    return driving ? driving_ctxt : default_ctxt;
}

input_context get_default_mode_input_context()
{
    bool driving = g && get_player_character().body_state().controlling_vehicle;
#ifdef MP_ENABLED
    driving = driving || ( cata_mp::is_client_mode() && cata_mp::client_ctrl_veh() );
#endif
    return get_default_mode_input_context_for_mode( driving );
}

bool is_hot_sim_only_gameplay_action( const action_id act ) noexcept
{
    switch( act ) {
        case ACTION_MOVE_FORTH:
        case ACTION_MOVE_FORTH_RIGHT:
        case ACTION_MOVE_RIGHT:
        case ACTION_MOVE_BACK_RIGHT:
        case ACTION_MOVE_BACK:
        case ACTION_MOVE_BACK_LEFT:
        case ACTION_MOVE_LEFT:
        case ACTION_MOVE_FORTH_LEFT:
        case ACTION_MOVE_DOWN:
        case ACTION_MOVE_UP:
        case ACTION_PAUSE:
        case ACTION_TIMEOUT:
        case ACTION_QUICKSAVE:
        case ACTION_CYCLE_MOVE:
        case ACTION_CYCLE_MOVE_REVERSE:
        case ACTION_RESET_MOVE:
        case ACTION_TOGGLE_RUN:
        case ACTION_TOGGLE_CROUCH:
        case ACTION_TOGGLE_PRONE:
        case ACTION_TOGGLE_AUTO_TRAVEL_MODE:
        case ACTION_TOGGLE_SAFEMODE:
        case ACTION_IGNORE_ENEMY:
        case ACTION_TOGGLE_THIEF_MODE:
            return true;
        default:
            return false;
    }
}

bool is_nonmodal_instant_gameplay_action( const action_id act ) noexcept
{
    if( is_hot_sim_only_gameplay_action( act ) ) {
        return true;
    }
    switch( act ) {
        case ACTION_TOGGLE_AUTO_FEATURES:
        case ACTION_TOGGLE_AUTO_PULP_BUTCHER:
        case ACTION_TOGGLE_AUTO_MINING:
        case ACTION_TOGGLE_AUTO_FORAGING:
        case ACTION_TOGGLE_AUTO_PICKUP:
        case ACTION_TOGGLE_AUTOSAFE:
        case ACTION_TOGGLE_PREVENT_OCCLUSION:
            return true;
        default:
            return false;
    }
}
