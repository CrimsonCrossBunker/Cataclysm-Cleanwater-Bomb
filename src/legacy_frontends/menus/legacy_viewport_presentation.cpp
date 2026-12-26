#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/game/action.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "session/dev_bridge.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/tileset_bridge.h"
#include "domains/systems/loading_ui.h"
#include "domains/systems/memory_fast.h"
#include "session/multiplayer/mp_gamestate.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap_ui.h"
#include "legacy_frontends/audio/sdlsound.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/screen_shake.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "session/input_replay.h"
#include "domains/systems/debug.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/sdl_utils.h"
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

namespace ccb::internal::mp_split
{
void mark_mp_hud_resize();
void reset_mp_hud();
} // namespace ccb::internal::mp_split

namespace ccb::legacy_frontends::menus
{
namespace
{

namespace ss = ccb::sim::session;
using ccb::protocol::world_coord;

tripoint_bub_ms to_bub( const world_coord &wc )
{
    return tripoint_bub_ms( wc.x, wc.y, wc.z );
}

tripoint_abs_ms to_abs( const world_coord &wc )
{
    return tripoint_abs_ms( wc.x, wc.y, wc.z );
}

std::vector<tripoint_bub_ms> to_bub_vec( const std::vector<world_coord> &pts )
{
    std::vector<tripoint_bub_ms> out;
    out.reserve( pts.size() );
    for( const world_coord &wc : pts ) {
        out.push_back( to_bub( wc ) );
    }
    return out;
}

nc_color to_nc_color( const ss::PresentationColorAttr &c )
{
    nc_color col = nc_color::from_color_pair_index( c.color_pair_index );
    if( c.is_bold ) {
        col = col.bold();
    }
    if( c.is_blink ) {
        col = col.blink();
    }
    return col;
}

struct DrawCallbackHolder {
    shared_ptr_fast<game::draw_callback_t> cb;
};

class LegacyViewportPresentationAdapter final : public ss::IViewportPresentationPort
{
    public:
        void invalidate_main_ui() override {
            if( g ) {
                g->invalidate_main_ui_adaptor();
            }
        }
        void mark_main_ui_resize() override {
            if( g ) {
                g->mark_main_ui_adaptor_resize();
            }
        }
        void refresh_display() override {
            ::refresh_display();
        }
        void drain_renderer_recovery() override {
            ::drain_renderer_recovery();
        }
        std::shared_ptr<void> add_main_draw_callback( std::function<void()> cb ) override {
            if( !g || !cb ) {
                return nullptr;
            }
            auto holder = std::make_shared<DrawCallbackHolder>();
            holder->cb = make_shared_fast<game::draw_callback_t>( std::move( cb ) );
            g->add_draw_callback( holder->cb );
            return holder;
        }
        void temp_exit_fullscreen() override {
            if( g ) {
                g->temp_exit_fullscreen();
            }
        }
        void reenter_fullscreen() override {
            if( g ) {
                g->reenter_fullscreen();
            }
        }
        void toggle_fullscreen() override {
            if( g ) {
                g->toggle_fullscreen();
            }
        }
        void toggle_pixel_minimap() override {
            if( g ) {
                g->toggle_pixel_minimap();
            }
        }
        void load_tileset() override {
#if defined(TILES)
            ccb::legacy_frontends::load_tileset_bridge();
#endif
        }
        void reload_tileset() override {
            if( g ) {
                g->reload_tileset();
            }
        }
        bool take_screenshot() override {
            return g ? g->take_screenshot() : false;
        }
        bool take_screenshot_to_path( const std::string_view path ) override {
            if( !g || path.empty() ) {
                return false;
            }
            ui_manager::redraw();
            return g->take_screenshot( path );
        }
        void set_window_title( const std::string &title ) override {
            ::set_title( title );
        }
        std::vector<std::string> capture_curses_screen_text() override {
            return ::dev_bridge::capture_curses_screen_text();
        }
        bool show_crash_error_dialog(
            const std::string &title, const std::string &body, std::string &out_err ) override {
#if defined(TILES)
            if( SDL_ShowSimpleMessageBox(
                    SDL_MESSAGEBOX_ERROR, title.c_str(), body.c_str(), nullptr ) != 0 ) {
                const char *err = SDL_GetError();
                out_err = err != nullptr ? err : "";
                return false;
            }
#else
            ( void )title;
            ( void )body;
#endif
            out_err.clear();
            return true;
        }
        void shutdown_curses_on_crash() override {
            ccb::domains::systems::set_debug_ui_screen_ready( false );
            ccb::legacy_frontends::shutdown_curses_on_crash();
        }

        int get_zoom() override {
            return g ? g->get_zoom() : 16;
        }
        void set_zoom( const int level ) override {
            ss::marshal_to_ui_if_on_sim( [level]() {
                if( g ) {
                    g->set_zoom( level );
                }
            } );
        }
        void zoom_in() override {
            ss::marshal_to_ui_if_on_sim( []() {
                if( g ) {
                    g->zoom_in();
                }
            } );
        }
        void zoom_out() override {
            ss::marshal_to_ui_if_on_sim( []() {
                if( g ) {
                    g->zoom_out();
                }
            } );
        }
        void set_overmap_zoom( const int level ) override {
            ss::marshal_to_ui_if_on_sim( [level]() {
                if( g ) {
                    g->set_overmap_zoom( level );
                }
            } );
        }
        bool is_tileset_isometric() override {
            return g ? g->is_tileset_isometric() : false;
        }
        bool camera_map_to_screen_delta( int &dx, int &dy ) override {
            return ccb::legacy_frontends::menus::camera_map_to_screen_delta( dx, dy );
        }
        bool camera_screen_to_map_delta( int &dx, int &dy ) override {
            return ccb::legacy_frontends::menus::camera_screen_to_map_delta( dx, dy );
        }
        bool is_in_viewport( const world_coord &p, const int margin ) override {
            return g ? g->is_in_viewport( to_bub( p ), margin ) : false;
        }
        bool is_valid_in_terrain_window( const int x, const int y ) override {
            return ::is_valid_in_w_terrain( point_rel_ms( x, y ) );
        }
        bool is_relative_pos_in_terrain_window( const int dx, const int dy ) override {
            return ::is_valid_in_w_terrain( point_rel_ms( POSX + dx, POSY + dy ) );
        }
        std::pair<int, int> terrain_window_size() override {
            return { TERRAIN_WINDOW_WIDTH, TERRAIN_WINDOW_HEIGHT };
        }
        int terminal_height() override {
            return TERMY;
        }
        void release_game_windows( const void *const game_ptr ) override {
            menus::release_legacy_game_windows( game_ptr );
        }
        void panel_manager_init() override {
            panel_manager::get_manager().init();
        }
        void ensure_mp_hud() override {
            cata_mp::ensure_mp_hud();
        }
        void mark_mp_hud_resize() override {
            ccb::internal::mp_split::mark_mp_hud_resize();
        }
        void reset_mp_hud() override {
            ccb::internal::mp_split::reset_mp_hud();
        }

        void draw_ter_default( const bool draw_sounds ) override {
            if( g ) {
                g->draw_ter( draw_sounds );
            }
        }
        void draw_ter_at(
            const world_coord &center, const bool looking, const bool draw_sounds ) override {
            if( g ) {
                g->draw_ter( to_bub( center ), looking, draw_sounds );
            }
        }
        void draw_async_anim(
            const world_coord &p, const std::string_view tile_id,
            const std::string &ncstr, const ss::PresentationColorAttr &nccol ) override {
            if( g ) {
                g->draw_async_anim( to_bub( p ), tile_id, ncstr, to_nc_color( nccol ) );
            }
        }
        void draw_bullet(
            const world_coord &t, const int i, const std::vector<world_coord> &trajectory,
            const char bullet, const std::string_view custom_sprite ) override {
            if( g ) {
                g->draw_bullet( to_bub( t ), i, to_bub_vec( trajectory ), bullet, custom_sprite );
            }
        }
        void draw_bullet_line(
            const std::vector<world_coord> &trajectory,
            const char bullet, const std::string_view custom_sprite ) override {
            if( g ) {
                g->draw_bullet_line( to_bub_vec( trajectory ), bullet, custom_sprite );
            }
        }
        void draw_bullet_async(
            const std::vector<world_coord> &trajectory,
            const char bullet, const bool as_line, const std::string_view custom_sprite ) override {
            if( g ) {
                g->draw_bullet_async( to_bub_vec( trajectory ), bullet, as_line, custom_sprite );
            }
        }
        void draw_creature_attack( const Creature &attacker, const Creature &target ) override {
            if( g ) {
                g->draw_creature_attack( attacker, target );
            }
        }
        void draw_hit_mon(
            const world_coord &p, const monster &m,
            const bool dead, const int dam, const Creature *const source ) override {
            if( g ) {
                g->draw_hit_mon( to_bub( p ), m, dead, dam, source );
            }
        }
        void draw_hit_player(
            const Character &p, const int dam, const float damage_fraction,
            const Creature *const source ) override {
            if( g ) {
                g->draw_hit_player( p, dam, damage_fraction, source );
            }
        }
        void draw_highlight( const world_coord &p ) override {
            if( g ) {
                g->draw_highlight( to_bub( p ) );
            }
        }
        void draw_line_center(
            const world_coord &p, const world_coord &center_point,
            const std::vector<world_coord> &points, const bool noreveal ) override {
            if( g ) {
                g->draw_line( to_bub( p ), to_bub( center_point ), to_bub_vec( points ), noreveal );
            }
        }
        void draw_line_path(
            const world_coord &p, const std::vector<world_coord> &points ) override {
            if( g ) {
                g->draw_line( to_bub( p ), to_bub_vec( points ) );
            }
        }
        void draw_sct() override {
            if( g ) {
                g->draw_sct();
            }
        }
        void draw_weather( const weather_printable &wprint ) override {
            if( g ) {
                g->draw_weather( wprint );
            }
        }
        void draw_explosion(
            const world_coord &p, const int radius,
            const ss::PresentationColorAttr &col ) override {
            map_draw_ui::draw_explosion_ui( to_bub( p ), radius, to_nc_color( col ) );
        }
        void draw_custom_explosion( const ss::CustomExplosionDrawParams &params ) override {
            std::map<tripoint_bub_ms, nc_color> area;
            for( const ss::CustomExplosionTile &tile : params.area ) {
                area.emplace( to_bub( tile.pos ), to_nc_color( tile.color ) );
            }
            std::optional<tripoint_bub_ms> epi;
            if( params.epicenter.has_value() ) {
                epi = to_bub( *params.epicenter );
            }
            std::optional<tripoint_bub_ms> target;
            if( params.shock_target.has_value() ) {
                target = to_bub( *params.shock_target );
            }
            map_draw_ui::draw_custom_explosion_ui(
                area, params.tile_id, explosion_light_str_id( params.light_effect_id ),
                epi, params.circular_shockwave, target, params.arc_degrees );
        }

        bool is_tileset_build_enabled() override {
            return ccb::legacy_frontends::is_tileset_build_enabled();
        }
        void sync_tileset_zoom( const int tileset_zoom, const int overmap_zoom ) override {
            ccb::legacy_frontends::sync_tileset_zoom_bridge( tileset_zoom, overmap_zoom );
        }
        std::string find_bullet_sprite_id(
            const std::string &item_type_id, const bool is_thrown,
            const std::string &ammo_type_id ) override {
            return ccb::legacy_frontends::find_bullet_sprite_id_bridge(
                       item_type_id, is_thrown, ammo_type_id );
        }
        void mark_tileset_draw_cache_dirty() override {
            ccb::legacy_frontends::mark_tileset_draw_cache_dirty_bridge();
        }
        bool has_gliding_or_shake_anim() override {
            return ccb::legacy_frontends::has_gliding_or_shake_anim_bridge();
        }
        bool void_tileset_async_anim() override {
            return ccb::legacy_frontends::void_tileset_async_anim_bridge();
        }
        bool has_blinking_minimap() override {
            return ccb::legacy_frontends::has_blinking_minimap_bridge();
        }
        bool expire_tileset_hit_animations() override {
            return ccb::legacy_frontends::expire_tileset_hit_animations_bridge();
        }
        bool has_animated_tiles() override {
            return ccb::legacy_frontends::has_animated_tiles_bridge();
        }
        void start_creature_move_anim(
            const world_coord &old_pos_abs, const world_coord &new_pos_abs,
            const bool is_avatar ) override {
            ccb::legacy_frontends::start_creature_move_anim_bridge(
                to_abs( old_pos_abs ), to_abs( new_pos_abs ), is_avatar );
        }

        void loading_ui_show( const std::string &context, const std::string &step ) override {
            loading_ui::show( context, step );
        }
        void loading_ui_done() override {
            loading_ui::done();
        }
        void input_init() override {
            inp_mngr.init();
        }
        void pump_input_events() override {
            inp_mngr.pump_events();
        }
        bool poll_search_cancel() override {
            static input_context search_cancel_ctxt;
            static bool registered = false;
            if( !registered ) {
                search_cancel_ctxt.register_action( "QUIT" );
                registered = true;
            }
            return search_cancel_ctxt.handle_input( 1 ) == "QUIT";
        }
        bool is_mouse_enabled() override {
            return ::is_mouse_enabled();
        }
        int key_f_code( const int n ) override {
            return KEY_F( n );
        }
        int default_mode_first_bound_key(
            const std::string &action_id_str, const int fallback_key ) override {
            const input_context ctxt = get_default_mode_input_context();
            const std::vector<input_event> keys = ctxt.keys_bound_to( action_id_str );
            if( !keys.empty() && !keys.front().sequence.empty() ) {
                return keys.front().sequence.front();
            }
            return fallback_key;
        }
        std::string default_mode_press_x(
            const std::string &action_id_str, const std::string &key_bound_pre,
            const std::string &key_bound_suf, const std::string &key_unbound ) override {
            const input_context ctxt = get_default_mode_input_context();
            return ctxt.press_x( action_id_str, key_bound_pre, key_bound_suf, key_unbound );
        }
        bool default_mode_has_bound_keys( const std::string &action_id_str ) override {
            const input_context ctxt = get_default_mode_input_context();
            return !ctxt.keys_bound_to( action_id_str, -1, false ).empty();
        }
        std::string get_keybind_action_name(
            const std::string &category, const std::string &action_id_str ) override {
            const input_context ctxt( category );
            return ctxt.get_action_name( action_id_str );
        }
        std::string format_dialogue_keybind_tag(
            const std::string &category, const std::string &keybind,
            const std::string &raw_tag ) override {
            const input_context ctxt( category );
            const std::vector<input_event> keys = ctxt.keys_bound_to( keybind, -1, false, false );
            if( keys.empty() ) {
                inp_mngr.check_keybind( category, keybind, raw_tag );
                return colorize(
                           string_format( _( "%1$s (\"%2$s\" in keybind category %3$s)" ),
                                          ctxt.get_desc( keybind ),
                                          ctxt.get_action_name( keybind ),
                                          category ),
                           c_red );
            }
            return enumerate_as_string(
                       keys.begin(), keys.end(),
            []( const input_event & k ) {
                return colorize( '\'' + k.long_description() + '\'', c_yellow );
            },
            enumeration_conjunction::or_ );
        }
        bool is_key_bound_in_spell_menu( const char key ) override {
            input_context ctxt( "SPELL_MENU", keyboard_mode::keychar );
            ctxt.register_action( "UILIST.UP" );
            ctxt.register_action( "UILIST.DOWN" );
            ctxt.register_action( "UILIST.LEFT" );
            ctxt.register_action( "UILIST.RIGHT" );
            return ctxt.input_to_action( input_event( key, input_event_t::keyboard_char ) ) != "ERROR";
        }
        ss::RgbaColor4 curses_color_to_rgba( const ss::PresentationColorAttr &col ) override {
#if defined(TILES)
            const SDL_Color sdl = ::curses_color_to_SDL( to_nc_color( col ) );
            return ss::RgbaColor4{ sdl.r, sdl.g, sdl.b, sdl.a };
#else
            ( void )col;
            return ss::RgbaColor4{ 255, 255, 255, 255 };
#endif
        }
        void render_terminal_screen(
            const int left, const int top,
            const std::vector<std::pair<int, std::string>> &lines ) override {
            menus::render_active_computer_terminal( left, top, lines );
        }
        void sync_mp_dialogue_view(
            const bool reset, const cata_mp::dialogue_view_prompt &prompt ) override {
            menus::sync_active_mp_dialogue_window( reset, prompt );
        }
        void clear_mp_dialogue_view() override {
            menus::clear_active_mp_dialogue_window();
        }
        void sync_music_volume() override {
            ::update_music_volume();
        }
        void omap_force_quit() override {
            ui::omap::force_quit();
        }
        void redraw_viewport() override {
            ui_manager::redraw();
        }
        void trigger_screen_shake_from_sound( const int heard_volume ) override {
            maybe_trigger_screen_shake_from_sound( heard_volume );
        }
        void snap_smooth_motion() override {
#if defined(TILES)
            snap_smooth_terrain_camera();
            smooth_entities_snap_all();
#endif
        }
        bool present_vehicle_substep( const int step_index, const bool has_more_steps ) override {
#if defined(TILES)
            if( !has_more_steps || step_index < 0 || step_index >= 6 || g == nullptr ||
                test_mode || input_replay::is_recording() || input_replay::is_replaying() ||
                !get_option<bool>( "ANIMATIONS" ) || !get_option<bool>( "SMOOTH_CAMERA" ) ||
                !get_option<bool>( "SMOOTH_ENTITIES" ) ) {
                return false;
            }
            const auto now = std::chrono::steady_clock::now();
            if( step_index == 0 ) {
                substep_pacing_start_ = now;
            } else if( now - substep_pacing_start_ >= std::chrono::milliseconds( 96 ) ) {
                return false;
            }
            int64_t target_us = ccb::frame_clock::instance().atomic_frame_period_us();
            if( target_us <= 0 ) {
                const double hz = ccb::frame_clock::display_refresh_hz();
                target_us = ( hz >= 24.0 && hz <= 240.0 )
                            ? std::max<int64_t>( 4167, static_cast<int64_t>( std::llround( 1000000.0 / hz ) ) )
                            : 16667;
            }
            if( ccb::sim::session::on_sim_thread() ) {
                if( !ccb::legacy_frontends::is_tileset_render_active() ||
                    ccb::sim::session::is_process_quit_requested() ||
                    ccb::sim::session::has_queued_hot_gameplay_input() ||
                    ccb::sim::session::peek_key_interrupt_from_sim() ) {
                    return false;
                }
                g->publish_gameplay_render_snapshot( false, false );
                ccb::sim::session::request_viewport_invalidation_from_sim();
                const auto pace_until = now + std::chrono::microseconds( target_us );
                while( !ccb::sim::session::peek_key_interrupt_from_sim() &&
                       !ccb::sim::session::is_process_quit_requested() ) {
                    const auto cur = std::chrono::steady_clock::now();
                    if( cur >= pace_until ) {
                        break;
                    }
                    const auto remaining = std::chrono::duration_cast<std::chrono::microseconds>(
                                               pace_until - cur );
                    std::this_thread::sleep_for(
                        std::min( remaining, std::chrono::microseconds( 1000 ) ) );
                }
                return true;
            }
            g->invalidate_main_ui_adaptor();
            ui_manager::redraw();
            inp_mngr.pump_events();
            const auto spent_us = std::chrono::duration_cast<std::chrono::microseconds>(
                                      std::chrono::steady_clock::now() - now ).count();
            if( spent_us < target_us ) {
                SDL_Delay( static_cast<Uint32>( ( target_us - spent_us + 999 ) / 1000 ) );
            }
            return true;
#else
            ( void )step_index;
            ( void )has_more_steps;
            return false;
#endif
        }

    private:
        std::chrono::steady_clock::time_point substep_pacing_start_;
};

LegacyViewportPresentationAdapter viewport_presentation_adapter;

} // namespace

void register_legacy_viewport_presentation() noexcept
{
    ss::register_viewport_presentation_port( &viewport_presentation_adapter );
}

void unregister_legacy_viewport_presentation() noexcept
{
    ss::register_viewport_presentation_port( nullptr );
}

} // namespace ccb::legacy_frontends::menus
