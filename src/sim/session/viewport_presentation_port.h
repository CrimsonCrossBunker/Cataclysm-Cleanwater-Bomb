#pragma once
#ifndef CATA_SRC_SIM_SESSION_VIEWPORT_PRESENTATION_PORT_H
#define CATA_SRC_SIM_SESSION_VIEWPORT_PRESENTATION_PORT_H

#include <chrono>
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
class JsonObject;
class monster;
struct weather_printable;

namespace cata_mp
{
struct dialogue_view_prompt;
} // namespace cata_mp

namespace ccb::sim::session
{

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
        virtual void load_tileset() = 0;
        virtual void reload_tileset() = 0;
        virtual bool take_screenshot() = 0;
        virtual bool take_screenshot_to_path( std::string_view /*path*/ ) {
            return false;
        }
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
        virtual bool is_relative_pos_in_terrain_window( int dx, int dy ) {
            return is_valid_in_terrain_window( dx, dy );
        }
        virtual std::pair<int, int> terrain_window_size() {
            return { 0, 0 };
        }
        virtual int terminal_height() {
            return 24;
        }
        virtual void release_game_windows( const void *game_ptr ) = 0;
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
        virtual bool poll_search_cancel() = 0;
        virtual bool is_mouse_enabled() = 0;
        virtual int key_f_code( int n ) = 0;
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
        virtual void render_terminal_screen(
            int left, int top, const std::vector<std::pair<int, std::string>> &lines ) = 0;
        virtual void sync_mp_dialogue_view(
            bool reset, const cata_mp::dialogue_view_prompt &prompt ) = 0;
        virtual void clear_mp_dialogue_view() = 0;
        virtual void sync_music_volume() = 0;
        virtual void omap_force_quit() = 0;
        virtual void redraw_viewport() = 0;
        virtual void trigger_screen_shake_from_sound( int /*heard_volume*/ ) {}
        virtual void snap_smooth_motion() {}
        virtual bool present_vehicle_substep( int /*step_index*/, bool /*has_more_steps*/ ) {
            return false;
        }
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
void load_tileset();
void reload_tileset();
bool take_screenshot();
bool take_screenshot_to_path( std::string_view path );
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
bool is_relative_pos_in_terrain_window( int dx, int dy );
std::pair<int, int> terrain_window_size();
int terminal_height();
void release_game_windows( const void *game_ptr );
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
bool poll_search_cancel();
bool is_mouse_enabled();
int key_f_code( int n );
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
void render_terminal_screen(
    int left, int top, const std::vector<std::pair<int, std::string>> &lines );
void sync_mp_dialogue_view( bool reset, const cata_mp::dialogue_view_prompt &prompt );
void clear_mp_dialogue_view();
void sync_music_volume();
void omap_force_quit();
void redraw_viewport();
void trigger_screen_shake_from_sound( int heard_volume );
void snap_smooth_motion();
bool can_pace_vehicle_substep( int step_index ) noexcept;
bool present_vehicle_substep( int step_index, bool has_more_steps );

// Audio / SFX / music presentation sub-port (registered cleanly via audio frontend).
enum class SoundMusicId : int { mp3 = 0, instrument = 1, sound = 2, title = 3, last = 4 };

struct QueuedSoundSpec {
    std::string id;
    std::string variant;
    std::string season;
    bool indoors = false;
    bool night = false;
    int volume = 0;
    double angle_degrees = 0.0;
    unsigned int random_seed = 0;
};

struct MeleeSoundSequenceSpec {
    QueuedSoundSpec swing;
    std::optional<QueuedSoundSpec> hit;
    int weapon_volume = 0;
    bool target_monster = false;
};

class IAudioPresentationPort
{
    public:
        virtual ~IAudioPresentationPort() = default;
        virtual bool is_sound_initialized() const = 0;
        virtual bool is_sound_enabled() const = 0;
        virtual bool is_active_music_id( SoundMusicId id ) const = 0;
        virtual SoundMusicId active_music_id() const = 0;
        virtual std::string active_music_id_string() const = 0;
        virtual void activate_music_id( SoundMusicId id ) = 0;
        virtual void activate_music_id_by_name( std::string_view name ) = 0;
        virtual void deactivate_music_id( SoundMusicId id ) = 0;
        virtual void deactivate_music_id_by_name( std::string_view name ) = 0;
        virtual void deactivate_music_id_all() = 0;
        virtual void update_music_id_is_empty_flag( SoundMusicId id, bool non_empty ) = 0;
        virtual void update_music_id_is_empty_flag_by_name( std::string_view name, bool non_empty ) = 0;
        virtual void play_music( std::string_view playlist ) = 0;
        virtual void play_active_music() = 0;
        virtual void set_temporary_music( std::string_view playlist ) = 0;
        virtual void clear_temporary_music() = 0;
        virtual void stop_music() = 0;
        virtual void update_music_volume() = 0;
        virtual bool has_variant_sound( std::string_view id, std::string_view variant,
                                        std::string_view season, std::optional<bool> is_indoors,
                                        std::optional<bool> is_night ) const = 0;
        virtual bool has_exact_variant_sound( std::string_view id, std::string_view variant,
                                              std::string_view season, std::optional<bool> is_indoors,
                                              std::optional<bool> is_night ) const = 0;
        virtual void play_variant_sound( std::string_view id, std::string_view variant,
                                         std::string_view season, std::optional<bool> is_indoors,
                                         std::optional<bool> is_night, int volume ) = 0;
        virtual void play_positional_variant_sound( std::string_view id, std::string_view variant,
                std::string_view season, std::optional<bool> is_indoors,
                std::optional<bool> is_night, int volume, double angle_degrees,
                double pitch_min, double pitch_max ) = 0;
        virtual void play_ambient_variant_sound( std::string_view id, std::string_view variant,
                std::string_view season, std::optional<bool> is_indoors,
                std::optional<bool> is_night, int volume, int channel,
                int fade_in_duration_ms, double pitch, int loops ) = 0;
        virtual void play_sound_file( std::string_view file, int volume, bool absolute_path ) = 0;
        virtual void queue_melee_sound( MeleeSoundSequenceSpec sequence ) = 0;
        virtual void queue_gunshot( QueuedSoundSpec sound,
                                    std::chrono::steady_clock::time_point burst_start,
                                    int rpm, int shot_index ) = 0;
        virtual void process_queued_sounds() = 0;
        virtual std::optional<std::uint32_t> queued_sound_wait_ms() const = 0;
        virtual void clear_queued_sounds() = 0;
        virtual void fade_audio_group( int group, int duration_ms ) = 0;
        virtual void stop_all_sfx( int fade_out_ms ) = 0;
        virtual void stop_reserved_channel( int channel, int fade_out_ms ) = 0;
        virtual bool is_reserved_channel_playing( int channel ) const = 0;
        virtual bool is_reserved_channel_fading_out( int channel ) const = 0;
        virtual bool is_reserved_channel_playing_cached( const int channel ) const {
            return is_reserved_channel_playing( channel );
        }
        virtual bool is_reserved_channel_fading_out_cached( const int channel ) const {
            return is_reserved_channel_fading_out( channel );
        }
        virtual bool is_audio_group_playing_cached( int /*group*/, bool /*exclude_fading_out*/ ) const {
            return true;
        }
        virtual bool is_active_music_synced_cached() const {
            return false;
        }
        virtual int set_reserved_channel_volume( int channel, int volume ) = 0;
        virtual void set_reserved_channel_playback_rate( int channel, float rate ) = 0;
        virtual int get_reserved_channel_volume( int channel ) const = 0;
        virtual int get_reserved_channel_volume_cached( const int channel ) const {
            return get_reserved_channel_volume( channel );
        }
        virtual void set_reserved_channel_position( int channel, int angle_deg, int distance ) = 0;
        virtual void set_time_slowed_hint( bool /*slowed*/ ) noexcept {}
        virtual void load_sound_effects( const JsonObject & ) {}
        virtual void load_sound_effect_preload( const JsonObject & ) {}
        virtual void load_playlist( const JsonObject & ) {}
};

void register_audio_presentation_port( IAudioPresentationPort *port ) noexcept;
IAudioPresentationPort *audio_presentation_port() noexcept;
IAudioPresentationPort &active_audio_presentation_port() noexcept;

bool is_sound_initialized() noexcept;
bool is_sound_enabled() noexcept;
bool is_active_music_id( SoundMusicId id );
SoundMusicId active_music_id();
std::string active_music_id_string();
void activate_music_id( SoundMusicId id );
void activate_music_id_by_name( std::string_view name );
void deactivate_music_id( SoundMusicId id );
void deactivate_music_id_by_name( std::string_view name );
void deactivate_music_id_all();
void update_music_id_is_empty_flag( SoundMusicId id, bool non_empty );
void update_music_id_is_empty_flag_by_name( std::string_view name, bool non_empty );
void play_music( std::string_view playlist );
void play_active_music();
void set_temporary_music( std::string_view playlist );
void clear_temporary_music();
void stop_music();
void update_music_volume();
bool has_variant_sound( std::string_view id, std::string_view variant, std::string_view season,
                        std::optional<bool> is_indoors, std::optional<bool> is_night );
bool has_exact_variant_sound( std::string_view id, std::string_view variant,
                              std::string_view season,
                              std::optional<bool> is_indoors, std::optional<bool> is_night );
void play_variant_sound( std::string_view id, std::string_view variant, std::string_view season,
                         std::optional<bool> is_indoors, std::optional<bool> is_night, int volume );
void play_positional_variant_sound( std::string_view id, std::string_view variant,
                                    std::string_view season, std::optional<bool> is_indoors,
                                    std::optional<bool> is_night, int volume, double angle_degrees,
                                    double pitch_min = -1.0, double pitch_max = -1.0 );
void play_ambient_variant_sound( std::string_view id, std::string_view variant,
                                 std::string_view season, std::optional<bool> is_indoors,
                                 std::optional<bool> is_night, int volume, int channel,
                                 int fade_in_duration_ms, double pitch = -1.0, int loops = -1 );
void play_sound_file( std::string_view file, int volume, bool absolute_path = false );
void queue_melee_sound( MeleeSoundSequenceSpec sequence );
void queue_gunshot( QueuedSoundSpec sound, std::chrono::steady_clock::time_point burst_start,
                    int rpm, int shot_index );
void process_queued_sounds();
std::optional<std::uint32_t> queued_sound_wait_ms();
void clear_queued_sounds();
void fade_audio_group( int group, int duration_ms );
void stop_all_sfx( int fade_out_ms );
void stop_reserved_channel( int channel, int fade_out_ms );
bool is_reserved_channel_playing( int channel );
bool is_reserved_channel_fading_out( int channel );
int set_reserved_channel_volume( int channel, int volume );
void set_reserved_channel_playback_rate( int channel, float rate );
int get_reserved_channel_volume( int channel );
void set_reserved_channel_position( int channel, int angle_deg, int distance );
void set_time_slowed_hint( bool slowed ) noexcept;
void load_sound_effects( const JsonObject &jsobj );
void load_sound_effect_preload( const JsonObject &jsobj );
void load_playlist( const JsonObject &jsobj );

} // namespace ccb::sim::session

#endif // CATA_SRC_SIM_SESSION_VIEWPORT_PRESENTATION_PORT_H
