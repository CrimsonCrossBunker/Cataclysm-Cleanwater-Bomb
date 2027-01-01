#include "legacy_frontends/curses/cursesdef.h" // IWYU pragma: associated
#include "legacy_frontends/sdl/sdltiles.h" // IWYU pragma: associated

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/point.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/render25d/render25d_entry.h"
#include "legacy_frontends/render3d/render3d.h"

#if defined(TILES)

#include <atomic>
#include <cstdint>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

#include "domains/systems/options.h"
#include "game.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdltiles_internal.h"

std::unique_ptr<cataimgui::client> imclient;

std::shared_ptr<cata_tiles> tilecontext;
std::shared_ptr<cata_tiles> closetilecontext;
std::shared_ptr<cata_tiles> fartilecontext;
std::unique_ptr<cata_tiles> overmap_tilecontext;
palette_array windowsPalette;
input_event last_input;

int fontwidth;
int fontheight;

renderer_resource_coordinator renderer_coordinator;

#if defined(__ANDROID__)
    uint32_t finger_repeat_delay = 500;
    input_context touch_input_context;
    std::map<std::string, quick_shortcuts_t> quick_shortcuts_map;
#endif

namespace
{
bool render3d_camera_redraw_pending = false;
std::mutex tilecontext_mutex;
} // namespace

std::shared_ptr<cata_tiles> load_tilecontext_safe()
{
    std::lock_guard<std::mutex> lock( tilecontext_mutex );
    return tilecontext;
}

void store_tilecontext_safe( std::shared_ptr<cata_tiles> next )
{
    std::lock_guard<std::mutex> lock( tilecontext_mutex );
    tilecontext = std::move( next );
}

namespace sdltiles_shared
{

tileset_cache ts_cache;
uint32_t lastupdate = 0;
bool needupdate = false;
bool recovery_redraw_pending = false;
bool last_input_has_explicit_mouse_pos = false;
Font_Ptr font;
Font_Ptr gui_font;
Font_Ptr map_font;
Font_Ptr overmap_font;
Font_Ptr fixture_font;
bool test_fixture_acquired_ttf = false;
SDL_Window_Ptr window;
SDL_Renderer_Ptr renderer;
Uint32 pixel_format = SDL_PIXELFORMAT_UNKNOWN;
SDL_Texture_Ptr display_buffer;
GeometryRenderer_Ptr geometry;
text_batch curses_text_batch;
std::unique_ptr<cata_shader::variant_pass> shared_variant_pass;
std::unique_ptr<smooth_lightmap> shared_lightmap;
int WindowWidth = 0;
int WindowHeight = 0;
int DrawableWidth = 0;
int DrawableHeight = 0;
int inputdelay = 0;
int TERMINAL_WIDTH = 0;
int TERMINAL_HEIGHT = 0;
bool fullscreen = false;
int scaling_factor = 0;
int test_drawable_override_w = -1;
int test_drawable_override_h = -1;
Uint32 renderer_watch_window_id = 0;
tile_atlas_config applied_atlas_config;
std::optional<bool> test_shader_variants_override;

#if defined(__ANDROID__)
hover_mouse_input_state android_hover_mouse_input;
SDL_Texture_Ptr touch_joystick;
bool quick_shortcuts_enabled = true;
android_imgui_touch_runtime android_imgui_touch_state;
int preview_terminal_width = -1;
int preview_terminal_height = -1;
uint32_t preview_terminal_change_time = 0;
android_visible_frame_inbox visible_frame_inbox;
std::atomic<uint32_t> android_display_refresh_sequence{ 0 };
std::mutex extra_button_input_mutex;
std::deque<input_event> extra_button_inputs;
float finger_down_x = -1.0f;
float finger_down_y = -1.0f;
float finger_curr_x = -1.0f;
float finger_curr_y = -1.0f;
float second_finger_down_x = -1.0f;
float second_finger_down_y = -1.0f;
float second_finger_curr_x = -1.0f;
float second_finger_curr_y = -1.0f;
float third_finger_down_x = -1.0f;
float third_finger_down_y = -1.0f;
float third_finger_curr_x = -1.0f;
float third_finger_curr_y = -1.0f;
uint32_t finger_down_time = 0;
uint32_t finger_repeat_time = 0;
uint32_t last_tap_time = 0;
uint32_t ac_back_down_time = 0;
float pinch_start_distance = 0.0f;
int pinch_start_zoom = 0;
bool pinch_zoom_handled = false;
bool is_two_finger_touch = false;
bool is_three_finger_touch = false;
bool is_quick_shortcut_touch = false;
bool quick_shortcuts_toggle_handled = false;
bool needs_sdl_surface_visibility_refresh = true;
const input_context *touch_input_context_owner = nullptr;
#else
bool window_focus = false;
bool text_input_active_when_regaining_focus = false;
#endif

} // namespace sdltiles_shared

namespace sdltiles_3d
{

void on_renderer_created( SDL_Renderer *r )
{
    render3d::on_renderer_created( r );
}

void on_renderer_destroyed()
{
    render3d::on_renderer_destroyed();
}

bool draw_terrain_window( SDL_Renderer *r, const SDL_FRect &dest,
                          const tripoint_bub_ms &ter_view_p, cata_tiles *tiles )
{
    render3d::draw_terrain_window( r, dest, ter_view_p, tiles );
    // Any full terrain draw satisfies a pending camera request, even if
    // another UI path happened to redraw before the camera interval.
    render3d_camera_redraw_pending = false;
    return render3d::available();
}

void disable_mouse_capture( SDL_Renderer *r )
{
    render3d::sync_mouse_capture( r, false );
}

void on_window_focus_lost( SDL_Renderer *r )
{
    render25d::cancel_orbit();
    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) && render3d::mouse_captured() ) {
        render3d::sync_mouse_capture( r, false );
        request_camera_redraw();
    } else {
        render3d::sync_mouse_capture( r, false );
    }
}

void request_camera_redraw()
{
    render3d_camera_redraw_pending = true;
    sdltiles_shared::needupdate = true;
    if( g ) {
        g->invalidate_main_ui_adaptor();
    }
}

void redraw_camera_if_due()
{
    if( !render3d_camera_redraw_pending || !ccb::frame_clock::present_due() ) {
        return;
    }
    render3d_camera_redraw_pending = false;
    ui_manager::redraw_invalidated();
}

bool handle_mouse_motion( const SDL_Event &ev, const SDL_Event &ev_display )
{
    if( render25d::handle_orbit_motion( ev.motion.xrel, ev.motion.yrel ) ) {
        request_camera_redraw();
        return true;
    }
    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) && render3d::mouse_captured() ) {
        // right-click-toggled mouse look: relative motion steers
        // the 3D camera; do not feed the game's mouseover pipeline
        render3d::note_mouse_look( ev.motion.xrel, ev.motion.yrel );
        request_camera_redraw();
        return true;
    }
    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) && render3d::available() ) {
        render3d::note_mouse_position( point( static_cast<int>( ev_display.motion.x ),
                                              static_cast<int>( ev_display.motion.y ) ) );
        request_camera_redraw();
    }
    return false;
}

bool handle_mouse_button_down( SDL_Renderer *r, const Uint8 button )
{
    if( button == SDL_BUTTON_RIGHT ) {
        if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) &&
            ( render3d::available() || render3d::mouse_captured() ) ) {
            // Each click toggles persistent mouse look; no button hold is required.
            render3d::sync_mouse_capture( r, !render3d::mouse_captured() );
            request_camera_redraw();
            return true;
        }
        return false;
    }
    if( button == SDL_BUTTON_MIDDLE ) {
        if( render25d::handle_orbit_button( true ) ) {
            request_camera_redraw();
        }
        return true;
    }
    return false;
}

bool handle_mouse_button_up( const Uint8 button )
{
    if( button == SDL_BUTTON_RIGHT ) {
        // Persistent mouse look is toggled only by another right click,
        // focus loss, or leaving 3D, never by the button release.
        return get_option<bool>( "RENDER3D_EXPERIMENTAL" ) &&
               ( render3d::available() || render3d::mouse_captured() );
    }
    if( button == SDL_BUTTON_MIDDLE ) {
        if( render25d::handle_orbit_button( false ) ) {
            request_camera_redraw();
        }
        return true;
    }
    return false;
}

bool handle_mouse_wheel( const float wheel_y )
{
    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ) {
        // 3D camera zoom; do not feed the game's scroll pipeline
        render3d::note_mouse_wheel( wheel_y );
        request_camera_redraw();
        return true;
    }
    return false;
}

std::optional<tripoint_bub_ms> try_screen_to_tile( const point &coordinate )
{
    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) && render3d::available() ) {
        return render3d::screen_to_tile( coordinate );
    }
    return std::nullopt;
}

std::optional<std::pair<tripoint_bub_ms, point>> try_screen_to_subtile( const point &coordinate )
{
    if( get_option<bool>( "RENDER3D_EXPERIMENTAL" ) && render3d::available() ) {
        return render3d::screen_to_subtile( coordinate );
    }
    return std::nullopt;
}

} // namespace sdltiles_3d

#endif // TILES

bool window_contains_point_relative( const catacurses::window &win, const point &p )
{
    const point bound = point( catacurses::getmaxx( win ), catacurses::getmaxy( win ) );
    const half_open_rectangle<point> win_bounds( point::zero, bound );
    return win_bounds.contains( p );
}
