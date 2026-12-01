#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "action.h"
#include "cata_utility.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "dev_bridge.h"
#include "explosion.h"
#include "explosion_light.h"
#include "game.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "legacy_frontends/menus/live_view.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/tileset_bridge.h"
#include "loading_ui.h"
#include "memory_fast.h"
#include "monster.h"
#include "mp_gamestate.h"
#include "output.h"
#include "sdlsound.h"
#include "sim/session/viewport_presentation_port.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "weather.h"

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
        void reload_tileset() override {
            if( g ) {
                g->reload_tileset();
            }
        }
        bool take_screenshot() override {
            return g ? g->take_screenshot() : false;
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
            ccb::legacy_frontends::shutdown_curses_on_crash();
        }

        int get_zoom() override {
            return g ? g->get_zoom() : 16;
        }
        void set_zoom( const int level ) override {
            if( g ) {
                g->set_zoom( level );
            }
        }
        void zoom_in() override {
            if( g ) {
                g->zoom_in();
            }
        }
        void zoom_out() override {
            if( g ) {
                g->zoom_out();
            }
        }
        void set_overmap_zoom( const int level ) override {
            if( g ) {
                g->set_overmap_zoom( level );
            }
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
        bool is_live_view_enabled( live_view &lv ) override {
            return lv.is_enabled();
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
            explosion_handler::draw_explosion( to_bub( p ), radius, to_nc_color( col ) );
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
            explosion_handler::draw_custom_explosion(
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
        bool is_mouse_enabled() override {
            return ::is_mouse_enabled();
        }
        int key_f_code( const int n ) override {
            return KEY_F( n );
        }
        int input_event_first_input( const input_event &ev ) override {
            return ev.get_first_input();
        }
        std::string input_event_short_desc( const input_event &ev ) override {
            return ev.short_description();
        }
        std::string input_event_long_desc( const input_event &ev ) override {
            return ev.long_description();
        }
        void default_mode_keys_bound_to_into(
            const std::string &action_id_str, const int max_mod_count, const bool restrict_printable,
            std::vector<input_event> &out_keys ) override {
            const input_context ctxt = get_default_mode_input_context();
            out_keys = ctxt.keys_bound_to( action_id_str, max_mod_count, restrict_printable );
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
        ~LegacyViewportPresentationAdapter() override {
            for( const auto &entry : term_windows_ ) {
                menus::destroy_computer_terminal_window( entry.second );
            }
            for( const auto &entry : frontend_windows_ ) {
                menus::destroy_game_frontend_windows( entry.second );
            }
        }

        computer_terminal_window *find_terminal_window(
            const ss::ComputerTerminalSessionId session_id ) const {
            const auto it = term_windows_.find( session_id );
            return it != term_windows_.end() ? it->second : nullptr;
        }

        ss::ComputerTerminalSessionId open_computer_terminal_session() override {
            computer_terminal_window *const win = menus::create_computer_terminal_window();
            if( win == nullptr ) {
                return 0;
            }
            const ss::ComputerTerminalSessionId id = next_term_id_++;
            term_windows_.emplace( id, win );
            return id;
        }
        void close_computer_terminal_session(
            const ss::ComputerTerminalSessionId session_id ) override {
            const auto it = term_windows_.find( session_id );
            if( it != term_windows_.end() ) {
                menus::destroy_computer_terminal_window( it->second );
                term_windows_.erase( it );
            }
        }
        ss::TerminalDims2D computer_terminal_session_dims(
            const ss::ComputerTerminalSessionId session_id ) override {
            computer_terminal_window *const win = find_terminal_window( session_id );
            return ss::TerminalDims2D{
                menus::computer_terminal_window_width( win ),
                menus::computer_terminal_window_height( win )
            };
        }
        void refresh_computer_terminal_session(
            const ss::ComputerTerminalSessionId session_id, const int left, const int top,
            const std::vector<std::pair<int, std::string>> &lines ) override {
            computer_terminal_window *const win = find_terminal_window( session_id );
            if( win != nullptr ) {
                menus::refresh_computer_terminal_window( win, left, top, lines );
            }
        }
        ss::FrontendWindowsHandleId open_frontend_windows() override {
            game_frontend_windows *const win = menus::create_game_frontend_windows();
            if( win == nullptr ) {
                return 0;
            }
            const ss::FrontendWindowsHandleId id = next_frontend_win_id_++;
            frontend_windows_.emplace( id, win );
            return id;
        }
        void close_frontend_windows( const ss::FrontendWindowsHandleId windows_id ) override {
            const auto it = frontend_windows_.find( windows_id );
            if( it != frontend_windows_.end() ) {
                menus::destroy_game_frontend_windows( it->second );
                frontend_windows_.erase( it );
            }
        }
        void sync_music_volume() override {
            ::update_music_volume();
        }

    private:
        ss::ComputerTerminalSessionId next_term_id_ = 1;
        std::unordered_map<ss::ComputerTerminalSessionId, computer_terminal_window *> term_windows_;
        ss::FrontendWindowsHandleId next_frontend_win_id_ = 1;
        std::unordered_map<ss::FrontendWindowsHandleId, game_frontend_windows *> frontend_windows_;
};

LegacyViewportPresentationAdapter viewport_presentation_adapter;

} // namespace

computer_terminal_window *lookup_legacy_terminal_window( const std::uint64_t session_id )
{
    return viewport_presentation_adapter.find_terminal_window( session_id );
}

void register_legacy_viewport_presentation() noexcept
{
    ss::register_viewport_presentation_port( &viewport_presentation_adapter );
}

void unregister_legacy_viewport_presentation() noexcept
{
    ss::register_viewport_presentation_port( nullptr );
}

} // namespace ccb::legacy_frontends::menus
