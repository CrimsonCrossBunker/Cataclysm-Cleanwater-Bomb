#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES) && defined(__ANDROID__)

#include <jni.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

#include "core/android_ui_mode.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/game/worldfactory.h"
#include "game.h"
#include "legacy_frontends/imgui/android_hud.h"
#include "legacy_frontends/input/android_imgui_touch.h"
#include "legacy_frontends/input/input_context_actions.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/sdl/android_key_parse.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/sdltiles_android_async.h"
#include "sim/prompts/gameplay_bridge_port.h"

using namespace sdltiles_shared;

namespace
{

constexpr int CATA_MAX_FINGERS = 3;
constexpr SDL_FingerID INVALID_FINGER_ID = -1;
SDL_FingerID finger_id_slots[CATA_MAX_FINGERS] = {
    INVALID_FINGER_ID, INVALID_FINGER_ID, INVALID_FINGER_ID
};

void on_native_ime_insets_changed( const jint left, const jint top, const jint right,
                                   const jint bottom, const jboolean visible )
{
    visible_frame_inbox.publish( left, top, right, bottom, visible == JNI_TRUE );
    PushWakeEvent();
}

int get_android_shortcut_height()
{
    constexpr float shortcut_authored_density = 3.0f;
    const float density = std::max( 1.0f, android_get_display_density() );
    return std::max( 1, static_cast<int>( std::floor( density / shortcut_authored_density *
                                          get_option<int>( "ANDROID_SHORTCUT_HEIGHT" ) ) ) );
}

bool android_map_zoom_context()
{
    const std::string &category = touch_input_context.get_category();
    return android_has_active_world() && ( category == "DEFAULTMODE" || category == "LOOK" );
}

} // namespace

extern "C" {

    JNIEXPORT void JNICALL
    Java_com_crimsoncrossbunker_cataclysmcb_CataclysmDDA_onNativeImeInsetsChanged(
        JNIEnv *env, jclass jcls, jint left, jint top, jint right, jint bottom, jboolean visible )
    {
        ( void )env;
        ( void )jcls;
        on_native_ime_insets_changed( left, top, right, bottom, visible );
    }

    JNIEXPORT void JNICALL
    Java_com_crimsoncrossbunker_cataclysmcb_CataclysmDDA_nativeRequestDisplayRefresh(
        JNIEnv *env, jclass jcls )
    {
        ( void )env;
        ( void )jcls;
        android_display_refresh_sequence.fetch_add( 1, std::memory_order_release );
    }

    JNIEXPORT void JNICALL Java_com_cleverraven_cataclysmdda_CataclysmDDA_onNativeImeInsetsChanged(
        JNIEnv *env, jclass jcls, jint left, jint top, jint right, jint bottom, jboolean visible )
    {
        ( void )env;
        ( void )jcls;
        on_native_ime_insets_changed( left, top, right, bottom, visible );
    }

    JNIEXPORT void JNICALL
    Java_com_crimsoncrossbunker_cataclysmcb_CataclysmDDA_nativeButtonClick(
        JNIEnv *env, jclass jcls, jstring text )
    {
        ( void )jcls;
        if( android_ui_mode::is_new_ui_build() || text == nullptr ) {
            return;
        }
        const char *raw_text = env->GetStringUTFChars( text, nullptr );
        if( raw_text == nullptr ) {
            return;
        }
        const std::string text_s( raw_text );
        env->ReleaseStringUTFChars( text, raw_text );
        const std::optional<input_event> event = parse_android_extra_button_event( text_s );
        if( !event ) {
            return;
        }
        {
            std::scoped_lock lock( extra_button_input_mutex );
            extra_button_inputs.push_back( *event );
        }
        PushWakeEvent();
    }

    JNIEXPORT jboolean JNICALL
    Java_com_crimsoncrossbunker_cataclysmcb_CataclysmDDA_nativeEnqueueHudAction(
        JNIEnv *env, jclass jcls, jstring action, jint context_revision,
        jboolean dangerous_authorized )
    {
        ( void )jcls;
        if( !android_ui_mode::is_new_ui_build() || action == nullptr ) {
            return JNI_FALSE;
        }
        const char *raw_action = env->GetStringUTFChars( action, nullptr );
        if( raw_action == nullptr ) {
            return JNI_FALSE;
        }
        const std::string action_s( raw_action );
        env->ReleaseStringUTFChars( action, raw_action );
        const bool accepted = cata::input_context_actions::enqueue( action_s,
                              context_revision, dangerous_authorized == JNI_TRUE );
        if( accepted ) {
            PushWakeEvent();
        }
        return accepted ? JNI_TRUE : JNI_FALSE;
    }

    JNIEXPORT jstring JNICALL
    Java_com_crimsoncrossbunker_cataclysmcb_CataclysmDDA_nativeGetHudSnapshot(
        JNIEnv *env, jclass jcls, jint known_catalog_revision )
    {
        ( void )jcls;
        if( !android_ui_mode::is_new_ui_build() ) {
            return env->NewStringUTF( "{}" );
        }
        const std::string snapshot = android_hud::snapshot_json( known_catalog_revision );
        return env->NewStringUTF( snapshot.c_str() );
    }

    JNIEXPORT jstring JNICALL
    Java_com_crimsoncrossbunker_cataclysmcb_CataclysmDDA_nativeGetHudLayoutSchema(
        JNIEnv *env, jclass jcls, jstring source_id )
    {
        ( void )jcls;
        if( !android_ui_mode::is_new_ui_build() || source_id == nullptr ) {
            return env->NewStringUTF( "{}" );
        }
        const char *raw_source_id = env->GetStringUTFChars( source_id, nullptr );
        if( raw_source_id == nullptr ) {
            return env->NewStringUTF( "{}" );
        }
        const std::string schema = android_hud::layout_schema_json( raw_source_id );
        env->ReleaseStringUTFChars( source_id, raw_source_id );
        return env->NewStringUTF( schema.c_str() );
    }

    JNIEXPORT void JNICALL
    Java_com_crimsoncrossbunker_cataclysmcb_CataclysmDDA_nativeSetHudMinimapRect(
        JNIEnv *env, jclass jcls, jint x, jint y, jint width, jint height,
        jint viewport_width, jint viewport_height, jboolean visible )
    {
        ( void )env;
        ( void )jcls;
        if( !android_ui_mode::is_new_ui_build() ) {
            return;
        }
        android_hud::set_minimap_rect( {
            point( x, y ), width, height, viewport_width, viewport_height, visible == JNI_TRUE
        } );
        PushWakeEvent();
    }

    JNIEXPORT void JNICALL
    Java_com_crimsoncrossbunker_cataclysmcb_CataclysmDDA_nativeSetHudSubscriptions(
        JNIEnv *env, jclass jcls, jstring encoded_sources )
    {
        ( void )jcls;
        if( !android_ui_mode::is_new_ui_build() ) {
            return;
        }
        std::string requests;
        if( encoded_sources != nullptr ) {
            const char *raw_sources = env->GetStringUTFChars( encoded_sources, nullptr );
            if( raw_sources != nullptr ) {
                requests = raw_sources;
                env->ReleaseStringUTFChars( encoded_sources, raw_sources );
            }
        }
        android_hud::set_subscriptions( requests );
        PushWakeEvent();
    }

} // "C"

SDL_Rect get_android_render_rect( float DisplayBufferWidth, float DisplayBufferHeight )
{
    const SDL_Rect bounds = get_android_content_bounds();
    const float DisplayBufferAspect = DisplayBufferWidth / DisplayBufferHeight;
    const float BoundsAspect = static_cast<float>( bounds.w ) / static_cast<float>( bounds.h );

    SDL_Rect dstrect;
    if( BoundsAspect < DisplayBufferAspect ) {
        dstrect.w = bounds.w;
        dstrect.h = static_cast<int>( bounds.w / DisplayBufferAspect );
        dstrect.x = bounds.x;
        dstrect.y = bounds.y;
    } else {
        dstrect.w = static_cast<int>( bounds.h * DisplayBufferAspect );
        dstrect.h = bounds.h;
        dstrect.x = bounds.x + static_cast<int>( 0.5f * ( bounds.w - dstrect.w ) );
        dstrect.y = bounds.y;
    }

    SDL_Rect ime_visible_frame;
    bool has_ime_visible_frame = false;
    bool ime_visible = false;
    visible_frame_inbox.read_frame( ime_visible_frame, has_ime_visible_frame, ime_visible );
    if( get_option<bool>( "ANDROID_KEYBOARD_SCREEN_SCALE" ) && has_ime_visible_frame &&
        ime_visible && ime_visible_frame.w > 0 && ime_visible_frame.h > 0 ) {
        const int ime_right = ime_visible_frame.x + ime_visible_frame.w;
        const int ime_bottom = ime_visible_frame.y + ime_visible_frame.h;
        if( ime_right < dstrect.x + dstrect.w ) {
            dstrect.w = std::max( 1, ime_right - dstrect.x );
        }
        if( ime_bottom < dstrect.y + dstrect.h ) {
            dstrect.h = std::max( 1, ime_bottom - dstrect.y );
        }
    }
    return dstrect;
}

namespace sdltiles_shared
{

bool android_imgui_fast_frames_requested()
{
    return android_imgui_touch_state.captures_touch ||
           android_imgui_touch_state.frame_pending ||
           android_imgui_touch_state.gesture.animating() ||
           android_imgui_touch_state.tap_phase != android_imgui_tap_phase::idle;
}

bool android_legacy_shortcuts_enabled()
{
    return !android_ui_mode::is_new_ui_build();
}

SDL_Rect get_android_content_bounds()
{
    SDL_Rect bounds{ 0, 0, WindowWidth, WindowHeight };
    if( get_option<bool>( "ANDROID_RENDER_SAFE_AREA" ) ) {
        SDL_Rect safe;
        if( SDL_GetWindowSafeArea( sdltiles_shared::window.get(), &safe ) && safe.w > 0 && safe.h > 0 ) {
            bounds = safe;
        }
    }
    if( android_legacy_shortcuts_enabled() && !get_option<bool>( "ANDROID_SHORTCUT_OVERLAP" ) &&
        quick_shortcuts_enabled ) {
        bounds.h = std::max( 1, bounds.h - get_android_shortcut_height() );
    }
    return bounds;
}

point get_android_terminal_size()
{
    if( get_option<std::string>( "ANDROID_TERMINAL_SIZE" ) == "manual" ) {
        return point( get_option<int>( "TERMINAL_X" ), get_option<int>( "TERMINAL_Y" ) );
    }
    constexpr float target_cell_height_dp = 10.0f;
    constexpr int maximum_auto_terminal_width = 160;
    constexpr int maximum_auto_terminal_height = 48;
    const SDL_Rect bounds = get_android_content_bounds();
    const float density = std::max( 1.0f, android_get_display_density() );
    int rows = std::clamp( static_cast<int>( std::lround( bounds.h /
                           ( density * target_cell_height_dp ) ) ),
                           EVEN_MINIMUM_TERM_HEIGHT, maximum_auto_terminal_height );
    rows -= rows % 2;

    const float cell_aspect = static_cast<float>( fontwidth ) / static_cast<float>( fontheight );
    int columns = std::clamp( static_cast<int>( std::lround( static_cast<float>( bounds.w ) /
                              static_cast<float>( bounds.h ) * rows / cell_aspect ) ),
                              EVEN_MINIMUM_TERM_WIDTH, maximum_auto_terminal_width );
    columns -= columns % 2;
    return point( columns, rows );
}

bool android_has_active_world()
{
    return world_generator && world_generator->current_world;
}

void android_begin_pinch_zoom()
{
    pinch_start_distance = std::hypot( finger_down_x - second_finger_down_x,
                                       finger_down_y - second_finger_down_y );
    pinch_start_zoom = g ? g->get_zoom() : 0;
    pinch_zoom_handled = false;
}

void android_update_pinch_zoom()
{
    if( !android_ui_mode::is_new_ui_build() ||
        !get_option<bool>( "ANDROID_CONTINUOUS_ZOOM" ) || !android_map_zoom_context() ||
        !g || pinch_start_distance <= 0.0f || pinch_start_zoom <= 0 ) {
        return;
    }
    const float current_distance = std::hypot( finger_curr_x - second_finger_curr_x,
                                   finger_curr_y - second_finger_curr_y );
    if( current_distance <= 0.0f ) {
        return;
    }
    const int configured_min = get_option<int>( "ANDROID_ZOOM_MIN" );
    const int configured_max = get_option<int>( "ANDROID_ZOOM_MAX" );
    const int minimum_zoom = std::min( configured_min, configured_max );
    const int maximum_zoom = std::max( configured_min, configured_max );
    int target_zoom = static_cast<int>( std::lround( pinch_start_zoom * current_distance /
                                        pinch_start_distance ) );
    target_zoom = 2 * static_cast<int>( std::lround( target_zoom / 2.0f ) );
    target_zoom = std::clamp( target_zoom, minimum_zoom, maximum_zoom );

    if( target_zoom != g->get_zoom() ) {
        g->set_zoom( target_zoom );
        g->mark_main_ui_adaptor_resize();
        android_request_repaint();
        ui_manager::redraw_invalidated();
        needupdate = true;
        pinch_zoom_handled = true;
    }
}

int finger_slot_for( const SDL_FingerID id, const bool create_if_missing )
{
    for( int i = 0; i < CATA_MAX_FINGERS; ++i ) {
        if( finger_id_slots[i] == id ) {
            return i;
        }
    }
    if( create_if_missing ) {
        for( int i = 0; i < CATA_MAX_FINGERS; ++i ) {
            if( finger_id_slots[i] == INVALID_FINGER_ID ) {
                finger_id_slots[i] = id;
                return i;
            }
        }
    }
    return -1;
}

std::uint32_t android_touch_event_time( const SDL_Event &event )
{
    const std::uint64_t timestamp_ms = event.tfinger.timestamp / 1000000ULL;
    return timestamp_ms > 0 ? static_cast<std::uint32_t>( timestamp_ms ) : GetTicks();
}

void finger_slot_clear( const SDL_FingerID id )
{
    for( int i = 0; i < CATA_MAX_FINGERS; ++i ) {
        if( finger_id_slots[i] == id ) {
            finger_id_slots[i] = INVALID_FINGER_ID;
            return;
        }
    }
}

ImVec2 android_imgui_touch_position( const float raw_x, const float raw_y )
{
    const SDL_Point position = window_to_display_buffer_coords( SDL_Point{
        static_cast<int>( std::lround( raw_x ) ), static_cast<int>( std::lround( raw_y ) )
    } );
    return ImVec2( static_cast<float>( position.x ), static_cast<float>( position.y ) );
}

void android_process_imgui_pointer( const Uint32 event_type, const float x, const float y )
{
    if( !imclient || !imclient->any_window_shown() ) {
        return;
    }
    SDL_Event mouse_event{};
    mouse_event.type = event_type;
    if( event_type == CATA_MOUSEMOTION ) {
        mouse_event.motion.windowID = SDL_GetWindowID( sdltiles_shared::window.get() );
        mouse_event.motion.which = SDL_TOUCH_MOUSEID;
        mouse_event.motion.x = x;
        mouse_event.motion.y = y;
    } else {
        mouse_event.button.windowID = SDL_GetWindowID( sdltiles_shared::window.get() );
        mouse_event.button.which = SDL_TOUCH_MOUSEID;
        mouse_event.button.button = SDL_BUTTON_LEFT;
        mouse_event.button.clicks = 1;
        mouse_event.button.x = x;
        mouse_event.button.y = y;
    }
    imclient->process_input( &mouse_event );
}

float android_imgui_touch_slop()
{
    const float native_touch_slop = 8.0F * std::max( 1.0F, android_get_display_density() );
    if( ImGui::GetCurrentContext() == nullptr ) {
        return native_touch_slop;
    }
    return std::max( native_touch_slop, ImGui::GetIO().MouseDragThreshold * 2.0F );
}

void android_request_imgui_touch_frame()
{
    android_imgui_touch_state.frame_pending = true;
    needupdate = true;
}

void android_cancel_imgui_touch()
{
    const bool pointer_is_down = android_imgui_touch_state.gesture.pointer_is_down() ||
                                 android_imgui_touch_state.tap_phase ==
                                 android_imgui_tap_phase::release;
    if( pointer_is_down ) {
        cataimgui::client::clear_active_item();
        android_process_imgui_pointer( CATA_MOUSEMOTION,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        android_process_imgui_pointer( CATA_MOUSEBUTTONUP,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        android_request_imgui_touch_frame();
    }
    android_imgui_touch_state.gesture.cancel();
    android_imgui_touch_state.captures_touch = false;
    android_imgui_touch_state.scroll_window = 0;
    android_imgui_touch_state.pending_scroll_y = 0.0F;
    android_imgui_touch_state.tap_phase = android_imgui_tap_phase::idle;
    android_imgui_touch_state.frame_pending = pointer_is_down;
    android_imgui_touch_state.wake_owner_after_frame = false;
    android_imgui_touch_state.completed_tap_after_frame = false;
    android_imgui_touch_state.tap_hit_interactive_item = false;
}

void android_service_imgui_touch( const std::uint32_t now )
{
    if( !imclient || !imclient->any_window_shown() ) {
        android_imgui_touch_state.gesture.cancel();
        android_imgui_touch_state.captures_touch = false;
        android_imgui_touch_state.scroll_window = 0;
        android_imgui_touch_state.pending_scroll_y = 0.0F;
        android_imgui_touch_state.tap_phase = android_imgui_tap_phase::idle;
        android_imgui_touch_state.frame_pending = false;
        android_imgui_touch_state.wake_owner_after_frame = false;
        android_imgui_touch_state.completed_tap_after_frame = false;
        android_imgui_touch_state.tap_hit_interactive_item = false;
        return;
    }

    const bool animation_pending = android_imgui_touch_state.gesture.animating();
    const bool tap_pending = android_imgui_touch_state.tap_phase != android_imgui_tap_phase::idle;
    if( !android_imgui_touch_state.frame_pending && !animation_pending && !tap_pending ) {
        return;
    }
    if( now - android_imgui_touch_state.last_frame_time < android_imgui_frame_interval ) {
        needupdate = true;
        return;
    }

    android_imgui_touch_state.last_frame_time = now;
    bool keep_animating = false;
    if( animation_pending ) {
        const android_imgui_touch::animation_result animation =
            android_imgui_touch_state.gesture.animate( now );
        android_imgui_touch_state.pending_scroll_y += animation.scroll_delta_y;
        keep_animating = animation.active;
    }
    if( android_imgui_touch_state.pending_scroll_y != 0.0F ) {
        const bool moved = cataimgui::client::scroll_window_y(
                               android_imgui_touch_state.scroll_window,
                               android_imgui_touch_state.pending_scroll_y );
        android_imgui_touch_state.pending_scroll_y = 0.0F;
        if( !moved && android_imgui_touch_state.gesture.animating() ) {
            android_imgui_touch_state.gesture.stop_inertia();
            keep_animating = false;
        }
    }

    const android_imgui_tap_phase tap_phase = android_imgui_touch_state.tap_phase;
    android_imgui_touch_state.frame_pending = false;
    if( tap_phase == android_imgui_tap_phase::press ) {
        android_process_imgui_pointer( CATA_MOUSEMOTION,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        android_process_imgui_pointer( CATA_MOUSEBUTTONDOWN,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        android_imgui_touch_state.tap_phase = android_imgui_tap_phase::release;
        android_imgui_touch_state.frame_pending = true;
    } else if( tap_phase == android_imgui_tap_phase::release ) {
        android_process_imgui_pointer( CATA_MOUSEBUTTONUP,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        android_imgui_touch_state.tap_phase = android_imgui_tap_phase::idle;
        android_imgui_touch_state.wake_owner_after_frame = true;
        android_imgui_touch_state.completed_tap_after_frame = true;
    }

    ui_manager::redraw_invalidated();
    if( tap_phase == android_imgui_tap_phase::press ) {
        android_imgui_touch_state.tap_hit_interactive_item =
            cataimgui::client::any_item_hovered_or_active();
    } else if( tap_phase == android_imgui_tap_phase::release ) {
        android_imgui_touch_state.tap_hit_interactive_item |=
            cataimgui::client::any_item_hovered_or_active();
    }
    needupdate = true;
    android_imgui_touch_state.frame_pending |= keep_animating;

    if( android_imgui_touch_state.wake_owner_after_frame &&
        last_input.type == input_event_t::error ) {
        android_imgui_touch_state.wake_owner_after_frame = false;
        const std::uint32_t initial_delay =
            static_cast<std::uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
        if( android_imgui_touch::should_emit_double_tap_escape(
                android_imgui_touch_state.completed_tap_after_frame,
                android_imgui_touch_state.tap_hit_interactive_item,
                last_tap_time, android_imgui_touch_state.tap_time, initial_delay ) ) {
            last_input = input_event( KEY_ESCAPE, input_event_t::keyboard_char );
            last_tap_time = 0;
            android_imgui_touch_state.last_tap_was_imgui = false;
        } else {
            last_input.type = input_event_t::timeout;
            if( android_imgui_touch_state.completed_tap_after_frame ) {
                if( android_imgui_touch_state.tap_hit_interactive_item ) {
                    last_tap_time = 0;
                    android_imgui_touch_state.last_tap_was_imgui = false;
                } else {
                    last_tap_time = android_imgui_touch_state.tap_time;
                    android_imgui_touch_state.last_tap_was_imgui = true;
                }
            }
        }
        android_imgui_touch_state.completed_tap_after_frame = false;
        android_imgui_touch_state.tap_hit_interactive_item = false;
    }
}

void android_apply_imgui_motion( const android_imgui_touch::motion_result &motion )
{
    bool pointer_event = false;
    if( motion.cancel_pointer_drag ) {
        cataimgui::client::clear_active_item();
        android_process_imgui_pointer( CATA_MOUSEMOTION,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        android_process_imgui_pointer( CATA_MOUSEBUTTONUP,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        pointer_event = true;
    } else if( motion.begin_pointer_drag ) {
        android_process_imgui_pointer( CATA_MOUSEMOTION,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        android_process_imgui_pointer( CATA_MOUSEBUTTONDOWN,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        pointer_event = true;
    } else if( android_imgui_touch_state.gesture.mode() ==
               android_imgui_touch::gesture_mode::pointer_drag ) {
        android_process_imgui_pointer( CATA_MOUSEMOTION,
                                       android_imgui_touch_state.pointer_x,
                                       android_imgui_touch_state.pointer_y );
        pointer_event = true;
    }

    android_imgui_touch_state.pending_scroll_y += motion.scroll_delta_y;
    if( pointer_event || motion.begin_vertical_scroll || motion.scroll_delta_y != 0.0F ) {
        android_request_imgui_touch_frame();
    }
}

void android_handle_imgui_finger_release( const std::uint32_t event_ms,
        const std::uint32_t tap_ticks, const ImVec2 &position )
{
    android_imgui_touch_state.pointer_x = position.x;
    android_imgui_touch_state.pointer_y = position.y;
    const android_imgui_touch::release_result released =
        android_imgui_touch_state.gesture.release(
            position.x, position.y, event_ms, android_imgui_touch_state.touch_slop,
            android_imgui_touch_state.scroll_window != 0 );
    android_imgui_touch::motion_result final_motion = released.motion;
    const bool pointer_started_on_release = final_motion.begin_pointer_drag;
    final_motion.begin_pointer_drag = false;
    android_apply_imgui_motion( final_motion );
    if( released.tap ) {
        android_imgui_touch_state.tap_time = tap_ticks;
        android_imgui_touch_state.tap_phase = android_imgui_tap_phase::press;
        android_imgui_touch_state.completed_tap_after_frame = false;
        android_imgui_touch_state.tap_hit_interactive_item = false;
        android_request_imgui_touch_frame();
    } else if( released.release_pointer && !pointer_started_on_release ) {
        android_process_imgui_pointer( CATA_MOUSEMOTION, position.x, position.y );
        android_process_imgui_pointer( CATA_MOUSEBUTTONUP, position.x, position.y );
        android_imgui_touch_state.wake_owner_after_frame = true;
        android_imgui_touch_state.completed_tap_after_frame = false;
        android_request_imgui_touch_frame();
    }
    android_imgui_touch_state.captures_touch = false;
    android_imgui_touch_state.tap_time = tap_ticks;
}

std::uint32_t android_monotonic_ticks()
{
    return static_cast<std::uint32_t>( ccb::frame_clock::monotonic_now_ms() );
}

bool android_is_tap_interrupt_busy()
{
    return ccb::sim::session::is_activity_progress_active() ||
           android_top_level_state().avatar_busy_for_tap_interrupt();
}

} // namespace sdltiles_shared

void draw_virtual_joystick()
{
    const std::uint32_t initial_delay =
        static_cast<std::uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    if( !get_option<bool>( "ANDROID_SHOW_VIRTUAL_JOYSTICK" ) ||
        !android_imgui_touch::is_virtual_joystick_hold_active(
            finger_down_time, android_monotonic_ticks(), initial_delay,
            android_is_tap_interrupt_busy(), android_imgui_touch_state.captures_touch,
            is_quick_shortcut_touch, is_two_finger_touch || is_three_finger_touch ) ) {
        return;
    }
    SetTextureAlphaMod( touch_joystick,
                        get_option<int>( "ANDROID_VIRTUAL_JOYSTICK_OPACITY" ) * 0.01f * 255.0f );
    const float longest_window_edge = std::max( WindowWidth, WindowHeight );
    SDL_Rect dstrect;
    dstrect.w = dstrect.h = get_option<float>( "ANDROID_DEADZONE_RANGE" ) * longest_window_edge * 2;
    dstrect.x = finger_down_x - dstrect.w / 2;
    dstrect.y = finger_down_y - dstrect.h / 2;
    RenderCopy( renderer, touch_joystick, NULL, &dstrect );

    dstrect.w = dstrect.h = ( get_option<float>( "ANDROID_DEADZONE_RANGE" ) +
                              get_option<float>( "ANDROID_REPEAT_DELAY_RANGE" ) ) * longest_window_edge * 2;
    dstrect.x = finger_down_x - dstrect.w / 2;
    dstrect.y = finger_down_y - dstrect.h / 2;
    RenderCopy( renderer, touch_joystick, NULL, &dstrect );

    dstrect.w = dstrect.h = dstrect.w / 2;
    dstrect.x = finger_down_x + ( finger_curr_x - finger_down_x ) / 2 - dstrect.w / 2;
    dstrect.y = finger_down_y + ( finger_curr_y - finger_down_y ) / 2 - dstrect.h / 2;
    RenderCopy( renderer, touch_joystick, NULL, &dstrect );
}

#endif // TILES && __ANDROID__
