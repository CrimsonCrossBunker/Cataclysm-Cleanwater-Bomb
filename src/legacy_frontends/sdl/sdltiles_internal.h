#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_SDL_SDLTILES_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_SDL_SDLTILES_INTERNAL_H

#if defined(TILES)

#include <array>
#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "domains/systems/coordinates.h"
#include "domains/map/point.h"
#include "domains/systems/color_loader.h"
#include "domains/systems/debug.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/sdl/atlas_bake_plan.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/sdl_font.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_quad_batch.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "legacy_frontends/sdl/tileset_loader.h"

#if defined(__ANDROID__)
    #include "legacy_frontends/input/android_imgui_touch.h"
    #include "legacy_frontends/input/hover_mouse_input.h"
    #include "legacy_frontends/input/input_context.h"
#endif

#ifndef dbg
    #define dbg(x) DebugLog((x),D_SDL) << __FILE__ << ":" << __LINE__ << ": "
#endif

extern std::unique_ptr<cataimgui::client> imclient;
extern input_event last_input;
extern renderer_resource_coordinator renderer_coordinator;

#if defined(__ANDROID__)
    using quick_shortcuts_t = std::list<input_event>;
    extern std::map<std::string, quick_shortcuts_t> quick_shortcuts_map;
    extern input_context touch_input_context;
    extern uint32_t finger_repeat_delay;
#endif

namespace sdltiles_3d
{
void on_renderer_created( SDL_Renderer *r );
void on_renderer_destroyed();
bool draw_terrain_window( SDL_Renderer *r, const SDL_FRect &dest,
                          const tripoint_bub_ms &ter_view_p, cata_tiles *tiles );
void disable_mouse_capture( SDL_Renderer *r );
void on_window_focus_lost( SDL_Renderer *r );
void request_camera_redraw();
void redraw_camera_if_due();
bool handle_mouse_motion( const SDL_Event &ev, const SDL_Event &ev_display );
bool handle_mouse_button_down( SDL_Renderer *r, Uint8 button );
bool handle_mouse_button_up( Uint8 button );
bool handle_mouse_wheel( float wheel_y );
std::optional<tripoint_bub_ms> try_screen_to_tile( const point &coordinate );
std::optional<std::pair<tripoint_bub_ms, point>> try_screen_to_subtile( const point &coordinate );
} // namespace sdltiles_3d

namespace sdltiles_shared
{
extern tileset_cache ts_cache;
extern uint32_t lastupdate;
extern bool needupdate;
extern bool recovery_redraw_pending;
extern bool last_input_has_explicit_mouse_pos;
extern Font_Ptr font;
extern Font_Ptr gui_font;
extern Font_Ptr map_font;
extern Font_Ptr overmap_font;
extern Font_Ptr fixture_font;
extern bool test_fixture_acquired_ttf;
extern SDL_Window_Ptr window;
extern SDL_Renderer_Ptr renderer;
extern Uint32 pixel_format;
extern SDL_Texture_Ptr display_buffer;
extern GeometryRenderer_Ptr geometry;
extern text_batch curses_text_batch;
extern std::unique_ptr<cata_shader::variant_pass> shared_variant_pass;
extern std::unique_ptr<smooth_lightmap> shared_lightmap;
extern int WindowWidth;
extern int WindowHeight;
extern int DrawableWidth;
extern int DrawableHeight;
extern int inputdelay;
extern int TERMINAL_WIDTH;
extern int TERMINAL_HEIGHT;
extern bool fullscreen;
extern int scaling_factor;
extern int test_drawable_override_w;
extern int test_drawable_override_h;
extern Uint32 renderer_watch_window_id;
extern tile_atlas_config applied_atlas_config;
extern std::optional<bool> test_shader_variants_override;

#if defined(__ANDROID__)
extern hover_mouse_input_state android_hover_mouse_input;
extern SDL_Texture_Ptr touch_joystick;
extern bool quick_shortcuts_enabled;

enum class android_imgui_tap_phase : int {
    idle = 0,
    press,
    release
};

struct android_imgui_touch_runtime {
    android_imgui_touch::gesture gesture;
    bool captures_touch = false;
    ImGuiID scroll_window = 0;
    float pending_scroll_y = 0.0F;
    float pointer_x = 0.0F;
    float pointer_y = 0.0F;
    float touch_slop = 12.0F;
    std::uint32_t tap_time = 0;
    std::uint32_t last_frame_time = 0;
    android_imgui_tap_phase tap_phase = android_imgui_tap_phase::idle;
    bool frame_pending = false;
    bool wake_owner_after_frame = false;
    bool completed_tap_after_frame = false;
    bool tap_hit_interactive_item = false;
    bool last_tap_was_imgui = false;
};

constexpr std::uint32_t android_imgui_frame_interval = 16;
extern android_imgui_touch_runtime android_imgui_touch_state;
extern int preview_terminal_width;
extern int preview_terminal_height;
extern uint32_t preview_terminal_change_time;

struct android_visible_frame_inbox {
    std::atomic<uint32_t> seq{ 0 };
    std::atomic<int> x{ 0 };
    std::atomic<int> y{ 0 };
    std::atomic<int> w{ 0 };
    std::atomic<int> h{ 0 };
    std::atomic<bool> valid{ false };
    std::atomic<bool> visible{ false };

    void publish( int left, int top, int right, int bottom, bool frame_visible ) {
        const uint32_t s = seq.load( std::memory_order_relaxed );
        seq.store( s + 1, std::memory_order_relaxed );
        std::atomic_thread_fence( std::memory_order_release );
        x.store( left, std::memory_order_relaxed );
        y.store( top, std::memory_order_relaxed );
        w.store( std::max( 0, right - left ), std::memory_order_relaxed );
        h.store( std::max( 0, bottom - top ), std::memory_order_relaxed );
        valid.store( true, std::memory_order_relaxed );
        visible.store( frame_visible, std::memory_order_relaxed );
        std::atomic_thread_fence( std::memory_order_release );
        seq.store( s + 2, std::memory_order_relaxed );
    }

    uint32_t read_frame( SDL_Rect &out, bool &has_frame, bool &frame_visible ) const {
        uint32_t s1 = 0;
        uint32_t s2 = 0;
        int rx = 0;
        int ry = 0;
        int rw = 0;
        int rh = 0;
        bool rv = false;
        bool rvisible = false;
        do {
            s1 = seq.load( std::memory_order_acquire );
            rx = x.load( std::memory_order_relaxed );
            ry = y.load( std::memory_order_relaxed );
            rw = w.load( std::memory_order_relaxed );
            rh = h.load( std::memory_order_relaxed );
            rv = valid.load( std::memory_order_relaxed );
            rvisible = visible.load( std::memory_order_relaxed );
            std::atomic_thread_fence( std::memory_order_acquire );
            s2 = seq.load( std::memory_order_relaxed );
        } while( s1 != s2 || ( s1 & 1u ) );
        out.x = rx;
        out.y = ry;
        out.w = rw;
        out.h = rh;
        has_frame = rv;
        frame_visible = rvisible;
        return s1;
    }

    uint32_t even_sequence() const {
        return seq.load( std::memory_order_acquire ) & ~uint32_t( 1 );
    }
};

extern android_visible_frame_inbox visible_frame_inbox;
extern std::atomic<uint32_t> android_display_refresh_sequence;
extern std::mutex extra_button_input_mutex;
extern std::deque<input_event> extra_button_inputs;
extern float finger_down_x;
extern float finger_down_y;
extern float finger_curr_x;
extern float finger_curr_y;
extern float second_finger_down_x;
extern float second_finger_down_y;
extern float second_finger_curr_x;
extern float second_finger_curr_y;
extern float third_finger_down_x;
extern float third_finger_down_y;
extern float third_finger_curr_x;
extern float third_finger_curr_y;
extern uint32_t finger_down_time;
extern uint32_t finger_repeat_time;
extern uint32_t last_tap_time;
extern uint32_t ac_back_down_time;
extern float pinch_start_distance;
extern int pinch_start_zoom;
extern bool pinch_zoom_handled;
extern bool is_two_finger_touch;
extern bool is_three_finger_touch;
extern bool is_quick_shortcut_touch;
extern bool quick_shortcuts_toggle_handled;
extern bool needs_sdl_surface_visibility_refresh;
extern const input_context *touch_input_context_owner;
#else
extern bool window_focus;
extern bool text_input_active_when_regaining_focus;
#endif

void ClearScreen();
void InitSDL();
point compute_display_buffer_dims();
point compute_drawable_dims();
void refresh_drawable_dims();
#if !defined(__ANDROID__)
    SDL_Rect get_display_buffer_render_rect();
    point desktop_terminal_size();
#endif
point window_size_for_pixels( const point &pixels );
bool SetupRenderTarget();
bool SetupInitialRenderTarget( const std::optional<point> &requested_pixel_size );
SDL_Renderer_Ptr create_game_renderer( const std::string &renderer_name, bool software );
void detect_renderer_backend();
void rebuild_geometry_strategy( bool software_renderer );
void prewarm_renderer_resources();
bool SDLCALL renderer_event_watch( void *userdata, SDL_Event *event );
void select_applied_memory_preset();
void WinCreate();
void WinDestroy();
const SDL_Color &color_as_sdl( unsigned char color );
cata_shader::variant_pass *shared_variant_pass_or_null();
void reset_shared_lightmap();
bool present_gate();
bool request_tile_repair_if_needed();
void try_sdl_update();
void reset_display_buffer_scope_for_test();
bool apply_resize_layout( int w, int h );
void draw_gamepad_radial_menu();
void draw_progress_overlays();
void peek_async_fast_forward_interrupt_events();
point draw_string( Font &font, const SDL_Renderer_Ptr &renderer,
                   const std::string &str, point p, unsigned char color );
bool draw_window( Font_Ptr &font, const catacurses::window &w, const point &offset,
                  bool force_full = false );
bool draw_window( Font_Ptr &font, const catacurses::window &w, bool force_full = false );
bool draw_minimap_window( Font_Ptr &font, const catacurses::window &w, bool force_full,
                          const display_buffer_draw_scope &draw_scope,
                          const std::function<void()> &paint );
void begin_alt_code();
bool add_alt_code( char c );
int end_alt_code();
int sdl_keysym_to_curses( const CataKeysym &keysym );
input_event sdl_keysym_to_keychar_evt( const CataKeysym &keysym );
input_event sdl_keysym_to_keycode_evt( const CataKeysym &keysym );
input_event sdl_mouse_button_to_input_event( Uint8 button, bool down );
void handle_imgui_owned_text_event( const SDL_Event &ev, bool &text_refresh );
void focus_aware_start_text_input();
void focus_aware_stop_text_input();
bool enqueue_top_level_event_from_ui_bridge( const input_event &evt, bool is_repeat = false );
void push_ui_sentinel_to_sim_bridge( const char *sentinel_action );
void CheckMessages();

#if defined(__ANDROID__)
SDL_Rect get_android_content_bounds();
point get_android_terminal_size();
bool android_imgui_fast_frames_requested();
bool android_legacy_shortcuts_enabled();
bool android_has_active_world();
void android_sync_touch_input_context();
void android_request_repaint();
void android_force_full_redraw();
void android_service_display_refresh_requests();
bool android_keyboard_occludes_shortcuts();
bool android_wants_text_input( input_context &ctx );
void android_begin_pinch_zoom();
void android_update_pinch_zoom();
int finger_slot_for( SDL_FingerID id, bool create_if_missing );
std::uint32_t android_touch_event_time( const SDL_Event &event );
void finger_slot_clear( SDL_FingerID id );
ImVec2 android_imgui_touch_position( float raw_x, float raw_y );
void android_process_imgui_pointer( Uint32 event_type, float x, float y );
float android_imgui_touch_slop();
void android_request_imgui_touch_frame();
void android_cancel_imgui_touch();
void android_service_imgui_touch( std::uint32_t now );
void android_apply_imgui_motion( const android_imgui_touch::motion_result &motion );
void android_handle_imgui_finger_release( std::uint32_t event_ms, std::uint32_t tap_ticks,
        const ImVec2 &position );
std::uint32_t android_monotonic_ticks();
bool android_is_tap_interrupt_busy();
bool pop_extra_button_input( input_event &event );
bool check_messages_android_pre_poll( std::uint32_t ticks, bool allow_touch_repeat );
bool check_messages_android_post_reset_wakeups( std::uint32_t ticks );
void update_android_hover_mouse_source( const SDL_Event &ev );
void check_messages_android_focus_lost();
bool check_messages_android_keydown_back( const SDL_Event &ev, std::uint32_t ticks );
void check_messages_android_keydown_shortcut( int lc, bool &text_refresh );
bool check_messages_android_keyup_back( const SDL_Event &ev, std::uint32_t ticks );
void check_messages_android_textinput( unsigned lc );
bool handle_android_finger_event_in_check_messages( const SDL_Event &ev, std::uint32_t ticks );
void handle_android_touch_hold_repeat( std::uint32_t ticks, bool allow_touch_repeat, bool quit );
void get_quick_shortcut_dimensions_for_count(
    std::size_t count, float &border, float &width, float &height );
#endif
} // namespace sdltiles_shared

#if defined(__ANDROID__)
SDL_Rect get_android_render_rect( float DisplayBufferWidth, float DisplayBufferHeight );
float android_get_display_density();
void draw_terminal_size_preview();
void draw_quick_shortcuts();
void draw_virtual_joystick();
void update_finger_repeat_delay();
bool is_string_input( input_context &ctx );
int get_key_event_from_string( const std::string &str );
void handle_finger_input( uint32_t ticks );
bool android_is_hardware_keyboard_available();
void android_vibrate();
std::string get_quick_shortcut_name( const std::string &category );
input_event *get_quick_shortcut_under_finger( bool down = false );
bool ignore_action_for_quick_shortcuts( const std::string &action );
void add_quick_shortcut( quick_shortcuts_t &qsl, input_event &event, bool back,
                         bool reset_shortcut_last_used_action_counter );
void reorder_quick_shortcut( quick_shortcuts_t &qsl, int key, bool back );
void reorder_quick_shortcuts( quick_shortcuts_t &qsl );
int choose_best_key_for_action( const std::string &action, const std::string &category );
bool add_key_to_quick_shortcuts( int key, const std::string &category, bool back );
bool add_best_key_for_action_to_quick_shortcuts( std::string action_str,
        const std::string &category, bool back );
bool add_best_key_for_action_to_quick_shortcuts( action_id action, const std::string &category,
        bool back );
void remove_action_from_quick_shortcuts( std::string action_str, const std::string &category );
void remove_action_from_quick_shortcuts( action_id action, const std::string &category );
bool remove_expired_actions_from_quick_shortcuts( const std::string &category );
void remove_stale_inventory_quick_shortcuts();
#endif

#endif // TILES

#endif // CATA_SRC_LEGACY_FRONTENDS_SDL_SDLTILES_INTERNAL_H
