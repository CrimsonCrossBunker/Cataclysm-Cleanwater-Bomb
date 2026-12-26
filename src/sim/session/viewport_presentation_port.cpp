#include "sim/session/viewport_presentation_port.h"

#include <atomic>
#include <utility>

#include "sim/session/sim_ui_marshal_port.h"

namespace ccb::sim::session
{
namespace
{

std::atomic<IViewportPresentationPort *> g_viewport_port{ nullptr };

IViewportPresentationPort *viewport_port_storage() noexcept
{
    return g_viewport_port.load( std::memory_order_acquire );
}

template<typename Fn>
auto ui_sync( Fn &&fn ) -> decltype( fn( *viewport_port_storage() ) )
{
    return marshal_to_ui_if_on_sim( [&]() {
        return fn( *viewport_port_storage() );
    } );
}

template<typename Fn>
void ui_async( Fn &&fn )
{
    if( on_sim_thread() ) {
        post_async_to_ui_thread( [f = std::forward<Fn>( fn )]() mutable {
            if( IViewportPresentationPort *const p = viewport_port_storage() )
            {
                f( *p );
            }
        } );
        return;
    }
    if( IViewportPresentationPort *const p = viewport_port_storage() ) {
        fn( *p );
    }
}

} // namespace

void register_viewport_presentation_port( IViewportPresentationPort *const port ) noexcept
{
    g_viewport_port.store( port, std::memory_order_release );
}

IViewportPresentationPort *viewport_presentation_port() noexcept
{
    return viewport_port_storage();
}

void invalidate_main_ui()
{
    if( on_sim_thread() ) {
        request_viewport_invalidation_from_sim();
    } else if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->invalidate_main_ui();
    }
}

void mark_main_ui_resize()
{
    ui_async( []( IViewportPresentationPort & p ) {
        p.mark_main_ui_resize();
    } );
}

void refresh_display()
{
    if( on_sim_thread() ) {
        request_viewport_invalidation_from_sim();
    } else if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->refresh_display();
    }
}

void drain_renderer_recovery()
{
    if( !on_sim_thread() && viewport_port_storage() != nullptr ) {
        viewport_port_storage()->drain_renderer_recovery();
    }
}

std::shared_ptr<void> add_main_draw_callback( std::function<void()> cb )
{
    return viewport_port_storage() != nullptr
    ? ui_sync( [&]( IViewportPresentationPort & p ) {
        return p.add_main_draw_callback( std::move( cb ) );
    } )
        : nullptr;
}

void temp_exit_fullscreen()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.temp_exit_fullscreen();
        } );
    }
}

void reenter_fullscreen()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.reenter_fullscreen();
        } );
    }
}

void toggle_fullscreen()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.toggle_fullscreen();
        } );
    }
}

void toggle_pixel_minimap()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.toggle_pixel_minimap();
        } );
    }
}

void load_tileset()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.load_tileset();
        } );
    }
}

void reload_tileset()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.reload_tileset();
        } );
    }
}

bool take_screenshot()
{
    return viewport_port_storage() != nullptr &&
    ui_sync( []( IViewportPresentationPort & p ) {
        return p.take_screenshot();
    } );
}

bool take_screenshot_to_path( const std::string_view path )
{
    return viewport_port_storage() != nullptr &&
    ui_sync( [&]( IViewportPresentationPort & p ) {
        return p.take_screenshot_to_path( path );
    } );
}

void set_window_title( const std::string &title )
{
    ui_async( [title]( IViewportPresentationPort & p ) {
        p.set_window_title( title );
    } );
}

std::vector<std::string> capture_curses_screen_text()
{
    return viewport_port_storage() != nullptr
    ? ui_sync( []( IViewportPresentationPort & p ) {
        return p.capture_curses_screen_text();
    } )
        : std::vector<std::string> {};
}

bool show_crash_error_dialog(
    const std::string &title, const std::string &body, std::string &out_err )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->show_crash_error_dialog( title, body, out_err );
    }
    out_err.clear();
    return true;
}

void shutdown_curses_on_crash()
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->shutdown_curses_on_crash();
    }
}

int get_zoom()
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->get_zoom();
    }
    return 16;
}

void set_zoom( const int level )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [level]( IViewportPresentationPort & p ) {
            p.set_zoom( level );
        } );
    }
}

void zoom_in()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.zoom_in();
        } );
    }
}

void zoom_out()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.zoom_out();
        } );
    }
}

void set_overmap_zoom( const int level )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [level]( IViewportPresentationPort & p ) {
            p.set_overmap_zoom( level );
        } );
    }
}

bool is_tileset_isometric()
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->is_tileset_isometric();
    }
    return false;
}

bool camera_map_to_screen_delta( int &dx, int &dy )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->camera_map_to_screen_delta( dx, dy );
    }
    return false;
}

bool camera_screen_to_map_delta( int &dx, int &dy )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->camera_screen_to_map_delta( dx, dy );
    }
    return false;
}

bool is_in_viewport( const ccb::protocol::world_coord &p, const int margin )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->is_in_viewport( p, margin );
    }
    return false;
}

bool is_valid_in_terrain_window( const int x, const int y )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->is_valid_in_terrain_window( x, y );
    }
    return false;
}

bool is_relative_pos_in_terrain_window( const int dx, const int dy )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->is_relative_pos_in_terrain_window( dx, dy );
    }
    return false;
}

std::pair<int, int> terrain_window_size()
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->terrain_window_size();
    }
    return { 0, 0 };
}

int terminal_height()
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->terminal_height();
    }
    return 24;
}

void release_game_windows( const void *const game_ptr )
{
    if( game_ptr != nullptr && viewport_port_storage() != nullptr ) {
        ui_sync( [game_ptr]( IViewportPresentationPort & p ) {
            p.release_game_windows( game_ptr );
        } );
    }
}

void panel_manager_init()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.panel_manager_init();
        } );
    }
}

void ensure_mp_hud()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.ensure_mp_hud();
        } );
    }
}

void mark_mp_hud_resize()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.mark_mp_hud_resize();
        } );
    }
}

void reset_mp_hud()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & p ) {
            p.reset_mp_hud();
        } );
    }
}

void draw_ter_default( const bool draw_sounds )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [draw_sounds]( IViewportPresentationPort & p ) {
            p.draw_ter_default( draw_sounds );
        } );
    }
}

void draw_ter_at( const ccb::protocol::world_coord &center, const bool looking,
                  const bool draw_sounds )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & p ) {
            p.draw_ter_at( center, looking, draw_sounds );
        } );
    }
}

void draw_async_anim(
    const ccb::protocol::world_coord &p, const std::string_view tile_id,
    const std::string &ncstr, const PresentationColorAttr &nccol )
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->draw_async_anim( p, tile_id, ncstr, nccol );
    }
}

void draw_bullet(
    const ccb::protocol::world_coord &t, const int i,
    const std::vector<ccb::protocol::world_coord> &trajectory,
    const char bullet, const std::string_view custom_sprite )
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->draw_bullet( t, i, trajectory, bullet, custom_sprite );
    }
}

void draw_bullet_line(
    const std::vector<ccb::protocol::world_coord> &trajectory,
    const char bullet, const std::string_view custom_sprite )
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->draw_bullet_line( trajectory, bullet, custom_sprite );
    }
}

void draw_bullet_async(
    const std::vector<ccb::protocol::world_coord> &trajectory,
    const char bullet, const bool as_line, const std::string_view custom_sprite )
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->draw_bullet_async(
            trajectory, bullet, as_line, custom_sprite );
    }
}

void draw_creature_attack( const Creature &attacker, const Creature &target )
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->draw_creature_attack( attacker, target );
    }
}

void draw_hit_mon(
    const ccb::protocol::world_coord &p, const monster &m,
    const bool dead, const int dam, const Creature *const source )
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->draw_hit_mon( p, m, dead, dam, source );
    }
}

void draw_hit_player(
    const Character &p, const int dam, const float damage_fraction, const Creature *const source )
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->draw_hit_player( p, dam, damage_fraction, source );
    }
}

void draw_highlight( const ccb::protocol::world_coord &p )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & v ) {
            v.draw_highlight( p );
        } );
    }
}

void draw_line_center(
    const ccb::protocol::world_coord &p, const ccb::protocol::world_coord &center_point,
    const std::vector<ccb::protocol::world_coord> &points, const bool noreveal )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & v ) {
            v.draw_line_center( p, center_point, points, noreveal );
        } );
    }
}

void draw_line_path(
    const ccb::protocol::world_coord &p,
    const std::vector<ccb::protocol::world_coord> &points )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & v ) {
            v.draw_line_path( p, points );
        } );
    }
}

void draw_sct()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & v ) {
            v.draw_sct();
        } );
    }
}

void draw_weather( const weather_printable &wprint )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & v ) {
            v.draw_weather( wprint );
        } );
    }
}

void draw_explosion(
    const ccb::protocol::world_coord &p, const int radius, const PresentationColorAttr &col )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & v ) {
            v.draw_explosion( p, radius, col );
        } );
    }
}

void draw_custom_explosion( const CustomExplosionDrawParams &params )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & v ) {
            v.draw_custom_explosion( params );
        } );
    }
}

bool is_tileset_build_enabled()
{
    return viewport_port_storage() != nullptr &&
           viewport_port_storage()->is_tileset_build_enabled();
}

void sync_tileset_zoom( const int tileset_zoom, const int overmap_zoom )
{
    ui_async( [tileset_zoom, overmap_zoom]( IViewportPresentationPort & v ) {
        v.sync_tileset_zoom( tileset_zoom, overmap_zoom );
    } );
}

std::string find_bullet_sprite_id(
    const std::string &item_type_id, const bool is_thrown, const std::string &ammo_type_id )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->find_bullet_sprite_id(
                   item_type_id, is_thrown, ammo_type_id );
    }
    return std::string{};
}

void mark_tileset_draw_cache_dirty()
{
    if( viewport_port_storage() != nullptr ) {
        viewport_port_storage()->mark_tileset_draw_cache_dirty();
    }
}

bool has_gliding_or_shake_anim()
{
    return viewport_port_storage() != nullptr &&
    ui_sync( []( IViewportPresentationPort & v ) {
        return v.has_gliding_or_shake_anim();
    } );
}

bool void_tileset_async_anim()
{
    if( on_sim_thread() ) {
        ui_async( []( IViewportPresentationPort & v ) {
            v.void_tileset_async_anim();
        } );
        return false;
    }
    return viewport_port_storage() != nullptr &&
           viewport_port_storage()->void_tileset_async_anim();
}

bool has_blinking_minimap()
{
    return viewport_port_storage() != nullptr &&
    ui_sync( []( IViewportPresentationPort & v ) {
        return v.has_blinking_minimap();
    } );
}

bool expire_tileset_hit_animations()
{
    return viewport_port_storage() != nullptr &&
    ui_sync( []( IViewportPresentationPort & v ) {
        return v.expire_tileset_hit_animations();
    } );
}

bool has_animated_tiles()
{
    return viewport_port_storage() != nullptr &&
    ui_sync( []( IViewportPresentationPort & v ) {
        return v.has_animated_tiles();
    } );
}

void start_creature_move_anim(
    const ccb::protocol::world_coord &old_pos_abs,
    const ccb::protocol::world_coord &new_pos_abs, const bool is_avatar )
{
    ui_async( [old_pos_abs, new_pos_abs, is_avatar]( IViewportPresentationPort & v ) {
        v.start_creature_move_anim( old_pos_abs, new_pos_abs, is_avatar );
    } );
}

void loading_ui_show( const std::string &context, const std::string &step )
{
    ui_async( [context, step]( IViewportPresentationPort & v ) {
        v.loading_ui_show( context, step );
    } );
}

void loading_ui_done()
{
    ui_async( []( IViewportPresentationPort & v ) {
        v.loading_ui_done();
    } );
}

void input_init()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & v ) {
            v.input_init();
        } );
    }
}

void pump_input_events()
{
    if( !on_sim_thread() && viewport_port_storage() != nullptr ) {
        viewport_port_storage()->pump_input_events();
    }
}

bool poll_search_cancel()
{
    if( on_sim_thread() ) {
        return consume_cancel_from_sim();
    }
    return viewport_port_storage() != nullptr &&
           viewport_port_storage()->poll_search_cancel();
}

bool is_mouse_enabled()
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->is_mouse_enabled();
    }
    return false;
}

int key_f_code( const int n )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->key_f_code( n );
    }
    return 0x108 + n;
}

int default_mode_first_bound_key( const std::string &action_id_str, const int fallback_key )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->default_mode_first_bound_key(
                   action_id_str, fallback_key );
    }
    return fallback_key;
}

std::string default_mode_press_x(
    const std::string &action_id_str, const std::string &key_bound_pre,
    const std::string &key_bound_suf, const std::string &key_unbound )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->default_mode_press_x(
                   action_id_str, key_bound_pre, key_bound_suf, key_unbound );
    }
    return key_unbound;
}

bool default_mode_has_bound_keys( const std::string &action_id_str )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->default_mode_has_bound_keys( action_id_str );
    }
    return false;
}

std::string get_keybind_action_name(
    const std::string &category, const std::string &action_id_str )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->get_keybind_action_name( category, action_id_str );
    }
    return {};
}

std::string format_dialogue_keybind_tag(
    const std::string &category, const std::string &keybind, const std::string &raw_tag )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->format_dialogue_keybind_tag(
                   category, keybind, raw_tag );
    }
    return raw_tag;
}

bool is_key_bound_in_spell_menu( const char key )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->is_key_bound_in_spell_menu( key );
    }
    return false;
}

RgbaColor4 curses_color_to_rgba( const PresentationColorAttr &col )
{
    if( viewport_port_storage() != nullptr ) {
        return viewport_port_storage()->curses_color_to_rgba( col );
    }
    return RgbaColor4{};
}

void render_terminal_screen(
    const int left, const int top, const std::vector<std::pair<int, std::string>> &lines )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & v ) {
            v.render_terminal_screen( left, top, lines );
        } );
    }
}

void sync_mp_dialogue_view( const bool reset, const cata_mp::dialogue_view_prompt &prompt )
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( [&]( IViewportPresentationPort & v ) {
            v.sync_mp_dialogue_view( reset, prompt );
        } );
    }
}

void clear_mp_dialogue_view()
{
    ui_async( []( IViewportPresentationPort & v ) {
        v.clear_mp_dialogue_view();
    } );
}

void sync_music_volume()
{
    ui_async( []( IViewportPresentationPort & v ) {
        v.sync_music_volume();
    } );
}

void omap_force_quit()
{
    ui_async( []( IViewportPresentationPort & v ) {
        v.omap_force_quit();
    } );
}

void redraw_viewport()
{
    if( viewport_port_storage() != nullptr ) {
        ui_sync( []( IViewportPresentationPort & v ) {
            v.redraw_viewport();
        } );
    }
}

void trigger_screen_shake_from_sound( const int heard_volume )
{
    ui_async( [heard_volume]( IViewportPresentationPort & v ) {
        v.trigger_screen_shake_from_sound( heard_volume );
    } );
}

void snap_smooth_motion()
{
    ui_async( []( IViewportPresentationPort & v ) {
        v.snap_smooth_motion();
    } );
}

bool can_pace_vehicle_substep( const int step_index ) noexcept
{
    return step_index < 6 && viewport_port_storage() != nullptr;
}

bool present_vehicle_substep( const int step_index, const bool has_more_steps )
{
    return viewport_port_storage() != nullptr &&
           viewport_port_storage()->present_vehicle_substep( step_index, has_more_steps );
}

} // namespace ccb::sim::session
