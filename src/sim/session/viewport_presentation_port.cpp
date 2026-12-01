#include "sim/session/viewport_presentation_port.h"

#include <utility>

namespace ccb::sim::session
{
namespace
{

IViewportPresentationPort *g_viewport_presentation_port = nullptr;

} // namespace

void register_viewport_presentation_port( IViewportPresentationPort *const port ) noexcept
{
    g_viewport_presentation_port = port;
}

IViewportPresentationPort *viewport_presentation_port() noexcept
{
    return g_viewport_presentation_port;
}

void invalidate_main_ui()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->invalidate_main_ui();
    }
}

void mark_main_ui_resize()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->mark_main_ui_resize();
    }
}

void refresh_display()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->refresh_display();
    }
}

void drain_renderer_recovery()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->drain_renderer_recovery();
    }
}

std::shared_ptr<void> add_main_draw_callback( std::function<void()> cb )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->add_main_draw_callback( std::move( cb ) );
    }
    return nullptr;
}

void temp_exit_fullscreen()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->temp_exit_fullscreen();
    }
}

void reenter_fullscreen()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->reenter_fullscreen();
    }
}

void toggle_fullscreen()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->toggle_fullscreen();
    }
}

void toggle_pixel_minimap()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->toggle_pixel_minimap();
    }
}

void reload_tileset()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->reload_tileset();
    }
}

bool take_screenshot()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->take_screenshot();
    }
    return false;
}

void set_window_title( const std::string &title )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->set_window_title( title );
    }
}

std::vector<std::string> capture_curses_screen_text()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->capture_curses_screen_text();
    }
    return {};
}

bool show_crash_error_dialog(
    const std::string &title, const std::string &body, std::string &out_err )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->show_crash_error_dialog( title, body, out_err );
    }
    out_err.clear();
    return true;
}

void shutdown_curses_on_crash()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->shutdown_curses_on_crash();
    }
}

int get_zoom()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->get_zoom();
    }
    return 16;
}

void set_zoom( const int level )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->set_zoom( level );
    }
}

void zoom_in()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->zoom_in();
    }
}

void zoom_out()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->zoom_out();
    }
}

void set_overmap_zoom( const int level )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->set_overmap_zoom( level );
    }
}

bool is_tileset_isometric()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->is_tileset_isometric();
    }
    return false;
}

bool camera_map_to_screen_delta( int &dx, int &dy )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->camera_map_to_screen_delta( dx, dy );
    }
    return false;
}

bool camera_screen_to_map_delta( int &dx, int &dy )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->camera_screen_to_map_delta( dx, dy );
    }
    return false;
}

bool is_in_viewport( const ccb::protocol::world_coord &p, const int margin )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->is_in_viewport( p, margin );
    }
    return false;
}

bool is_valid_in_terrain_window( const int x, const int y )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->is_valid_in_terrain_window( x, y );
    }
    return false;
}

bool is_live_view_enabled( live_view &lv )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->is_live_view_enabled( lv );
    }
    return false;
}

void panel_manager_init()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->panel_manager_init();
    }
}

void ensure_mp_hud()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->ensure_mp_hud();
    }
}

void mark_mp_hud_resize()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->mark_mp_hud_resize();
    }
}

void reset_mp_hud()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->reset_mp_hud();
    }
}

void draw_ter_default( const bool draw_sounds )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_ter_default( draw_sounds );
    }
}

void draw_ter_at(
    const ccb::protocol::world_coord &center, const bool looking, const bool draw_sounds )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_ter_at( center, looking, draw_sounds );
    }
}

void draw_async_anim(
    const ccb::protocol::world_coord &p, const std::string_view tile_id,
    const std::string &ncstr, const PresentationColorAttr &nccol )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_async_anim( p, tile_id, ncstr, nccol );
    }
}

void draw_bullet(
    const ccb::protocol::world_coord &t, const int i,
    const std::vector<ccb::protocol::world_coord> &trajectory,
    const char bullet, const std::string_view custom_sprite )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_bullet( t, i, trajectory, bullet, custom_sprite );
    }
}

void draw_bullet_line(
    const std::vector<ccb::protocol::world_coord> &trajectory,
    const char bullet, const std::string_view custom_sprite )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_bullet_line( trajectory, bullet, custom_sprite );
    }
}

void draw_bullet_async(
    const std::vector<ccb::protocol::world_coord> &trajectory,
    const char bullet, const bool as_line, const std::string_view custom_sprite )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_bullet_async(
            trajectory, bullet, as_line, custom_sprite );
    }
}

void draw_creature_attack( const Creature &attacker, const Creature &target )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_creature_attack( attacker, target );
    }
}

void draw_hit_mon(
    const ccb::protocol::world_coord &p, const monster &m,
    const bool dead, const int dam, const Creature *const source )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_hit_mon( p, m, dead, dam, source );
    }
}

void draw_hit_player(
    const Character &p, const int dam, const float damage_fraction, const Creature *const source )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_hit_player( p, dam, damage_fraction, source );
    }
}

void draw_highlight( const ccb::protocol::world_coord &p )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_highlight( p );
    }
}

void draw_line_center(
    const ccb::protocol::world_coord &p,
    const ccb::protocol::world_coord &center_point,
    const std::vector<ccb::protocol::world_coord> &points, const bool noreveal )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_line_center( p, center_point, points, noreveal );
    }
}

void draw_line_path(
    const ccb::protocol::world_coord &p,
    const std::vector<ccb::protocol::world_coord> &points )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_line_path( p, points );
    }
}

void draw_sct()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_sct();
    }
}

void draw_weather( const weather_printable &wprint )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_weather( wprint );
    }
}

void draw_explosion(
    const ccb::protocol::world_coord &p, const int radius, const PresentationColorAttr &col )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_explosion( p, radius, col );
    }
}

void draw_custom_explosion( const CustomExplosionDrawParams &params )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->draw_custom_explosion( params );
    }
}

bool is_tileset_build_enabled()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->is_tileset_build_enabled();
    }
    return false;
}

void sync_tileset_zoom( const int tileset_zoom, const int overmap_zoom )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->sync_tileset_zoom( tileset_zoom, overmap_zoom );
    }
}

std::string find_bullet_sprite_id(
    const std::string &item_type_id, const bool is_thrown, const std::string &ammo_type_id )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->find_bullet_sprite_id(
                   item_type_id, is_thrown, ammo_type_id );
    }
    return {};
}

void mark_tileset_draw_cache_dirty()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->mark_tileset_draw_cache_dirty();
    }
}

bool has_gliding_or_shake_anim()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->has_gliding_or_shake_anim();
    }
    return false;
}

bool void_tileset_async_anim()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->void_tileset_async_anim();
    }
    return false;
}

bool has_blinking_minimap()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->has_blinking_minimap();
    }
    return false;
}

bool expire_tileset_hit_animations()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->expire_tileset_hit_animations();
    }
    return false;
}

bool has_animated_tiles()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->has_animated_tiles();
    }
    return false;
}

void start_creature_move_anim(
    const ccb::protocol::world_coord &old_pos_abs,
    const ccb::protocol::world_coord &new_pos_abs, const bool is_avatar )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->start_creature_move_anim( old_pos_abs, new_pos_abs, is_avatar );
    }
}

void loading_ui_show( const std::string &context, const std::string &step )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->loading_ui_show( context, step );
    }
}

void loading_ui_done()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->loading_ui_done();
    }
}

void input_init()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->input_init();
    }
}

void pump_input_events()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->pump_input_events();
    }
}

bool is_mouse_enabled()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->is_mouse_enabled();
    }
    return false;
}

int key_f_code( const int n )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->key_f_code( n );
    }
    return 0x108 + n;
}

int input_event_first_input( const input_event &ev )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->input_event_first_input( ev );
    }
    return 0;
}

std::string input_event_short_desc( const input_event &ev )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->input_event_short_desc( ev );
    }
    return {};
}

std::string input_event_long_desc( const input_event &ev )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->input_event_long_desc( ev );
    }
    return {};
}

void default_mode_keys_bound_to_into(
    const std::string &action_id_str, const int max_mod_count, const bool restrict_printable,
    std::vector<input_event> &out_keys )
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->default_mode_keys_bound_to_into(
            action_id_str, max_mod_count, restrict_printable, out_keys );
    }
}

int default_mode_first_bound_key( const std::string &action_id_str, const int fallback_key )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->default_mode_first_bound_key(
                   action_id_str, fallback_key );
    }
    return fallback_key;
}

std::string default_mode_press_x(
    const std::string &action_id_str, const std::string &key_bound_pre,
    const std::string &key_bound_suf, const std::string &key_unbound )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->default_mode_press_x(
                   action_id_str, key_bound_pre, key_bound_suf, key_unbound );
    }
    return key_unbound;
}

bool default_mode_has_bound_keys( const std::string &action_id_str )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->default_mode_has_bound_keys( action_id_str );
    }
    return false;
}

std::string get_keybind_action_name(
    const std::string &category, const std::string &action_id_str )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->get_keybind_action_name( category, action_id_str );
    }
    return {};
}

std::string format_dialogue_keybind_tag(
    const std::string &category, const std::string &keybind, const std::string &raw_tag )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->format_dialogue_keybind_tag(
                   category, keybind, raw_tag );
    }
    return raw_tag;
}

bool is_key_bound_in_spell_menu( const char key )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->is_key_bound_in_spell_menu( key );
    }
    return false;
}

RgbaColor4 curses_color_to_rgba( const PresentationColorAttr &col )
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->curses_color_to_rgba( col );
    }
    return RgbaColor4{};
}

ComputerTerminalSessionId open_computer_terminal_session()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->open_computer_terminal_session();
    }
    return 0;
}

void close_computer_terminal_session( const ComputerTerminalSessionId session_id )
{
    if( session_id == 0 ) {
        return;
    }
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->close_computer_terminal_session( session_id );
    }
}

TerminalDims2D computer_terminal_session_dims( const ComputerTerminalSessionId session_id )
{
    if( session_id != 0 && g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->computer_terminal_session_dims( session_id );
    }
    return TerminalDims2D{ 78, 22 };
}

void refresh_computer_terminal_session(
    const ComputerTerminalSessionId session_id, const int left, const int top,
    const std::vector<std::pair<int, std::string>> &lines )
{
    if( session_id != 0 && g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->refresh_computer_terminal_session(
            session_id, left, top, lines );
    }
}

FrontendWindowsHandleId open_frontend_windows()
{
    if( g_viewport_presentation_port != nullptr ) {
        return g_viewport_presentation_port->open_frontend_windows();
    }
    return 0;
}

void close_frontend_windows( const FrontendWindowsHandleId windows_id )
{
    if( windows_id != 0 && g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->close_frontend_windows( windows_id );
    }
}

void sync_music_volume()
{
    if( g_viewport_presentation_port != nullptr ) {
        g_viewport_presentation_port->sync_music_volume();
    }
}

} // namespace ccb::sim::session
