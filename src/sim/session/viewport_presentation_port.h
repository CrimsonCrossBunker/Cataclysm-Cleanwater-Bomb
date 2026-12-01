#pragma once
#ifndef CATA_SRC_SIM_SESSION_VIEWPORT_PRESENTATION_PORT_H
#define CATA_SRC_SIM_SESSION_VIEWPORT_PRESENTATION_PORT_H

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "protocol/handles.h"

class Character;
class Creature;
class live_view;
class monster;
struct input_event;
struct weather_printable;

namespace ccb::sim::session
{

using ComputerTerminalSessionId = std::uint64_t;
using FrontendWindowsHandleId = std::uint64_t;

struct TerminalDims2D {
    int width = 78;
    int height = 22;
};

struct PresentationColorAttr {
    int color_pair_index = 0;
    bool is_bold = false;
    bool is_blink = false;
};

struct RgbaColor4 {
    std::uint8_t r = 255;
    std::uint8_t g = 255;
    std::uint8_t b = 255;
    std::uint8_t a = 255;
};

struct CustomExplosionTile {
    ccb::protocol::world_coord pos;
    PresentationColorAttr color;
};

struct CustomExplosionDrawParams {
    std::vector<CustomExplosionTile> area;
    std::optional<std::string> tile_id;
    std::string light_effect_id;
    std::optional<ccb::protocol::world_coord> epicenter;
    bool circular_shockwave = true;
    std::optional<ccb::protocol::world_coord> shock_target;
    double arc_degrees = 0.0;
};

/**
 * Pure-L1 non-blocking frontend presentation, animation, viewport, and
 * non-blocking input-pump / keybind-query port. Registered when interactive
 * UI rendering is active; unregistered callers receive safe non-blocking no-ops.
 */
class IViewportPresentationPort
{
    public:
        virtual ~IViewportPresentationPort() = default;

        // Main UI, screen capture, crash display, and window lifecycle
        virtual void invalidate_main_ui() = 0;
        virtual void mark_main_ui_resize() = 0;
        virtual void refresh_display() = 0;
        virtual void drain_renderer_recovery() = 0;
        virtual std::shared_ptr<void> add_main_draw_callback( std::function<void()> cb ) = 0;
        virtual void temp_exit_fullscreen() = 0;
        virtual void reenter_fullscreen() = 0;
        virtual void toggle_fullscreen() = 0;
        virtual void toggle_pixel_minimap() = 0;
        virtual void reload_tileset() = 0;
        virtual bool take_screenshot() = 0;
        virtual void set_window_title( const std::string &title ) = 0;
        virtual std::vector<std::string> capture_curses_screen_text() = 0;
        virtual bool show_crash_error_dialog(
            const std::string &title, const std::string &body, std::string &out_err ) = 0;
        virtual void shutdown_curses_on_crash() = 0;

        // Zoom, viewport, and HUD state
        virtual int get_zoom() = 0;
        virtual void set_zoom( int level ) = 0;
        virtual void zoom_in() = 0;
        virtual void zoom_out() = 0;
        virtual void set_overmap_zoom( int level ) = 0;
        virtual bool is_tileset_isometric() = 0;
        virtual bool camera_map_to_screen_delta( int &dx, int &dy ) = 0;
        virtual bool camera_screen_to_map_delta( int &dx, int &dy ) = 0;
        virtual bool is_in_viewport( const ccb::protocol::world_coord &p, int margin ) = 0;
        virtual bool is_valid_in_terrain_window( int x, int y ) = 0;
        virtual bool is_live_view_enabled( live_view &lv ) = 0;
        virtual void panel_manager_init() = 0;
        virtual void ensure_mp_hud() = 0;
        virtual void mark_mp_hud_resize() = 0;
        virtual void reset_mp_hud() = 0;

        // Non-blocking draw and explosion VFX notifications
        virtual void draw_ter_default( bool draw_sounds ) = 0;
        virtual void draw_ter_at(
            const ccb::protocol::world_coord &center, bool looking, bool draw_sounds ) = 0;
        virtual void draw_async_anim(
            const ccb::protocol::world_coord &p, std::string_view tile_id,
            const std::string &ncstr, const PresentationColorAttr &nccol ) = 0;
        virtual void draw_bullet(
            const ccb::protocol::world_coord &t, int i,
            const std::vector<ccb::protocol::world_coord> &trajectory,
            char bullet, std::string_view custom_sprite ) = 0;
        virtual void draw_bullet_line(
            const std::vector<ccb::protocol::world_coord> &trajectory,
            char bullet, std::string_view custom_sprite ) = 0;
        virtual void draw_bullet_async(
            const std::vector<ccb::protocol::world_coord> &trajectory,
            char bullet, bool as_line, std::string_view custom_sprite ) = 0;
        virtual void draw_creature_attack( const Creature &attacker, const Creature &target ) = 0;
        virtual void draw_hit_mon(
            const ccb::protocol::world_coord &p, const monster &m,
            bool dead, int dam, const Creature *source ) = 0;
        virtual void draw_hit_player(
            const Character &p, int dam, float damage_fraction, const Creature *source ) = 0;
        virtual void draw_highlight( const ccb::protocol::world_coord &p ) = 0;
        virtual void draw_line_center(
            const ccb::protocol::world_coord &p,
            const ccb::protocol::world_coord &center_point,
            const std::vector<ccb::protocol::world_coord> &points, bool noreveal ) = 0;
        virtual void draw_line_path(
            const ccb::protocol::world_coord &p,
            const std::vector<ccb::protocol::world_coord> &points ) = 0;
        virtual void draw_sct() = 0;
        virtual void draw_weather( const weather_printable &wprint ) = 0;
        virtual void draw_explosion(
            const ccb::protocol::world_coord &p, int radius,
            const PresentationColorAttr &col ) = 0;
        virtual void draw_custom_explosion( const CustomExplosionDrawParams &params ) = 0;

        // Tileset state queries and animation triggers
        virtual bool is_tileset_build_enabled() = 0;
        virtual void sync_tileset_zoom( int tileset_zoom, int overmap_zoom ) = 0;
        virtual std::string find_bullet_sprite_id(
            const std::string &item_type_id, bool is_thrown,
            const std::string &ammo_type_id ) = 0;
        virtual void mark_tileset_draw_cache_dirty() = 0;
        virtual bool has_gliding_or_shake_anim() = 0;
        virtual bool void_tileset_async_anim() = 0;
        virtual bool has_blinking_minimap() = 0;
        virtual bool expire_tileset_hit_animations() = 0;
        virtual bool has_animated_tiles() = 0;
        virtual void start_creature_move_anim(
            const ccb::protocol::world_coord &old_pos_abs,
            const ccb::protocol::world_coord &new_pos_abs, bool is_avatar ) = 0;

        // Loading splash, non-blocking input pump, keybind metadata, color, and terminal window
        virtual void loading_ui_show( const std::string &context, const std::string &step ) = 0;
        virtual void loading_ui_done() = 0;
        virtual void input_init() = 0;
        virtual void pump_input_events() = 0;
        virtual bool is_mouse_enabled() = 0;
        virtual int key_f_code( int n ) = 0;
        virtual int input_event_first_input( const input_event &ev ) = 0;
        virtual std::string input_event_short_desc( const input_event &ev ) = 0;
        virtual std::string input_event_long_desc( const input_event &ev ) = 0;
        virtual void default_mode_keys_bound_to_into(
            const std::string &action_id_str, int max_mod_count, bool restrict_printable,
            std::vector<input_event> &out_keys ) = 0;
        virtual int default_mode_first_bound_key(
            const std::string &action_id_str, int fallback_key ) = 0;
        virtual std::string default_mode_press_x(
            const std::string &action_id_str, const std::string &key_bound_pre,
            const std::string &key_bound_suf, const std::string &key_unbound ) = 0;
        virtual bool default_mode_has_bound_keys( const std::string &action_id_str ) = 0;
        virtual std::string get_keybind_action_name(
            const std::string &category, const std::string &action_id_str ) = 0;
        virtual std::string format_dialogue_keybind_tag(
            const std::string &category, const std::string &keybind,
            const std::string &raw_tag ) = 0;
        virtual bool is_key_bound_in_spell_menu( char key ) = 0;
        virtual RgbaColor4 curses_color_to_rgba( const PresentationColorAttr &col ) = 0;
        virtual ComputerTerminalSessionId open_computer_terminal_session() = 0;
        virtual void close_computer_terminal_session( ComputerTerminalSessionId session_id ) = 0;
        virtual TerminalDims2D computer_terminal_session_dims(
            ComputerTerminalSessionId session_id ) = 0;
        virtual void refresh_computer_terminal_session(
            ComputerTerminalSessionId session_id, int left, int top,
            const std::vector<std::pair<int, std::string>> &lines ) = 0;
        virtual FrontendWindowsHandleId open_frontend_windows() = 0;
        virtual void close_frontend_windows( FrontendWindowsHandleId windows_id ) = 0;
        virtual void sync_music_volume() = 0;
};

void register_viewport_presentation_port( IViewportPresentationPort *port ) noexcept;
IViewportPresentationPort *viewport_presentation_port() noexcept;

void invalidate_main_ui();
void mark_main_ui_resize();
void refresh_display();
void drain_renderer_recovery();
std::shared_ptr<void> add_main_draw_callback( std::function<void()> cb );
void temp_exit_fullscreen();
void reenter_fullscreen();
void toggle_fullscreen();
void toggle_pixel_minimap();
void reload_tileset();
bool take_screenshot();
void set_window_title( const std::string &title );
std::vector<std::string> capture_curses_screen_text();
bool show_crash_error_dialog(
    const std::string &title, const std::string &body, std::string &out_err );
void shutdown_curses_on_crash();

int get_zoom();
void set_zoom( int level );
void zoom_in();
void zoom_out();
void set_overmap_zoom( int level );
bool is_tileset_isometric();
bool camera_map_to_screen_delta( int &dx, int &dy );
bool camera_screen_to_map_delta( int &dx, int &dy );
bool is_in_viewport( const ccb::protocol::world_coord &p, int margin = 0 );
bool is_valid_in_terrain_window( int x, int y );
bool is_live_view_enabled( live_view &lv );
void panel_manager_init();
void ensure_mp_hud();
void mark_mp_hud_resize();
void reset_mp_hud();

void draw_ter_default( bool draw_sounds = true );
void draw_ter_at(
    const ccb::protocol::world_coord &center, bool looking = false, bool draw_sounds = true );
void draw_async_anim(
    const ccb::protocol::world_coord &p, std::string_view tile_id,
    const std::string &ncstr = {}, const PresentationColorAttr &nccol = {} );
void draw_bullet(
    const ccb::protocol::world_coord &t, int i,
    const std::vector<ccb::protocol::world_coord> &trajectory,
    char bullet, std::string_view custom_sprite = {} );
void draw_bullet_line(
    const std::vector<ccb::protocol::world_coord> &trajectory,
    char bullet, std::string_view custom_sprite = {} );
void draw_bullet_async(
    const std::vector<ccb::protocol::world_coord> &trajectory,
    char bullet, bool as_line, std::string_view custom_sprite = {} );
void draw_creature_attack( const Creature &attacker, const Creature &target );
void draw_hit_mon(
    const ccb::protocol::world_coord &p, const monster &m,
    bool dead = false, int dam = -1, const Creature *source = nullptr );
void draw_hit_player(
    const Character &p, int dam, float damage_fraction = 1.0f,
    const Creature *source = nullptr );
void draw_highlight( const ccb::protocol::world_coord &p );
void draw_line_center(
    const ccb::protocol::world_coord &p,
    const ccb::protocol::world_coord &center_point,
    const std::vector<ccb::protocol::world_coord> &points, bool noreveal = false );
void draw_line_path(
    const ccb::protocol::world_coord &p,
    const std::vector<ccb::protocol::world_coord> &points );
void draw_sct();
void draw_weather( const weather_printable &wprint );
void draw_explosion(
    const ccb::protocol::world_coord &p, int radius, const PresentationColorAttr &col );
void draw_custom_explosion( const CustomExplosionDrawParams &params );

bool is_tileset_build_enabled();
void sync_tileset_zoom( int tileset_zoom, int overmap_zoom );
std::string find_bullet_sprite_id(
    const std::string &item_type_id, bool is_thrown, const std::string &ammo_type_id );
void mark_tileset_draw_cache_dirty();
bool has_gliding_or_shake_anim();
bool void_tileset_async_anim();
bool has_blinking_minimap();
bool expire_tileset_hit_animations();
bool has_animated_tiles();
void start_creature_move_anim(
    const ccb::protocol::world_coord &old_pos_abs,
    const ccb::protocol::world_coord &new_pos_abs, bool is_avatar );

void loading_ui_show( const std::string &context, const std::string &step );
void loading_ui_done();
void input_init();
void pump_input_events();
bool is_mouse_enabled();
int key_f_code( int n );
int input_event_first_input( const input_event &ev );
std::string input_event_short_desc( const input_event &ev );
std::string input_event_long_desc( const input_event &ev );
void default_mode_keys_bound_to_into(
    const std::string &action_id_str, int max_mod_count, bool restrict_printable,
    std::vector<input_event> &out_keys );
int default_mode_first_bound_key( const std::string &action_id_str, int fallback_key );
std::string default_mode_press_x(
    const std::string &action_id_str, const std::string &key_bound_pre,
    const std::string &key_bound_suf, const std::string &key_unbound );
bool default_mode_has_bound_keys( const std::string &action_id_str );
std::string get_keybind_action_name(
    const std::string &category, const std::string &action_id_str );
std::string format_dialogue_keybind_tag(
    const std::string &category, const std::string &keybind, const std::string &raw_tag );
bool is_key_bound_in_spell_menu( char key );
RgbaColor4 curses_color_to_rgba( const PresentationColorAttr &col );
ComputerTerminalSessionId open_computer_terminal_session();
void close_computer_terminal_session( ComputerTerminalSessionId session_id );
TerminalDims2D computer_terminal_session_dims( ComputerTerminalSessionId session_id );
void refresh_computer_terminal_session(
    ComputerTerminalSessionId session_id, int left, int top,
    const std::vector<std::pair<int, std::string>> &lines );
FrontendWindowsHandleId open_frontend_windows();
void close_frontend_windows( FrontendWindowsHandleId windows_id );
void sync_music_volume();

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_VIEWPORT_PRESENTATION_PORT_H
