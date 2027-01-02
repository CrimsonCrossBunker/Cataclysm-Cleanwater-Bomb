#include "legacy_frontends/sdl/sdltiles_android_async.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <utility>

#include "avatar.h"
#include "core/android_ui_mode.h"
#include "domains/game/action.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "game.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/input/android_imgui_touch.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/input/input_context_actions.h"
#include "legacy_frontends/sdl/sdltiles_internal.h"
#include "sim/session/sim_ui_marshal_port.h"

#if defined(__ANDROID__)
    #include <jni.h>
    #include "legacy_frontends/curses/cursesport.h"
#endif

namespace sdltiles_shared
{

ccb::sim::session::QueuedGameplayInput build_queued_named_gameplay_action(
    const std::string_view act_id, bool &out_is_hot )
{
    const action_id aid = look_up_action( std::string( act_id ) );
    out_is_hot = is_nonmodal_instant_gameplay_action( aid );
    ccb::sim::session::QueuedGameplayInput out;
    out.event_type = static_cast<int>( input_event_t::error );
    out.action.assign( act_id );
    out.requires_ui_sync = !out_is_hot;
    return out;
}

void android_top_level_state_store::publish_shortcuts(
    std::string list_key, std::vector<input_event> shortcuts, const int user_action_counter )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    shortcuts_.list_key = std::move( list_key );
    shortcuts_.shortcuts = std::move( shortcuts );
    shortcuts_.user_action_counter = user_action_counter;
}

android_shortcut_snapshot android_top_level_state_store::snapshot_shortcuts() const
{
    std::lock_guard<std::mutex> lock( mutex_ );
    return shortcuts_;
}

void android_top_level_state_store::queue_shortcut_mutation( android_shortcut_mutation mutation )
{
    std::lock_guard<std::mutex> lock( mutex_ );
    apply_shortcut_mutation_to_snapshot( shortcuts_, mutation );
    if( pending_mutations_.size() < 64 ) {
        pending_mutations_.push_back( std::move( mutation ) );
    }
}

std::vector<android_shortcut_mutation> android_top_level_state_store::take_shortcut_mutations()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    std::vector<android_shortcut_mutation> out;
    out.swap( pending_mutations_ );
    return out;
}

void android_top_level_state_store::reset()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    shortcuts_ = android_shortcut_snapshot{};
    pending_mutations_.clear();
    avatar_busy_.store( false, std::memory_order_release );
    zoom_level_.store( DEFAULT_TILESET_ZOOM, std::memory_order_release );
    pause_interrupt_key_.store( -1, std::memory_order_release );
}

android_top_level_state_store &android_top_level_state()
{
    static android_top_level_state_store store;
    return store;
}

#if defined(__ANDROID__)
namespace
{

uint32_t g_async_last_refresh_seq = 0;
uint32_t g_async_last_visible_frame_seq = 0;
int g_async_pinch_last_sent_zoom = 0;

void show_android_toast_async( const char *const msg )
{
    JNIEnv *const env = static_cast<JNIEnv *>( GetAndroidJNIEnv() );
    jobject activity = static_cast<jobject>( GetAndroidActivity() );
    jclass clazz( env->GetObjectClass( activity ) );
    jstring toast_message = env->NewStringUTF( msg );
    jmethodID method_id = env->GetMethodID( clazz, "toast", "(Ljava/lang/String;)V" );
    env->CallVoidMethod( activity, method_id, toast_message );
    env->DeleteLocalRef( toast_message );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
}

void apply_pending_shortcut_mutations_on_sim()
{
    const std::vector<android_shortcut_mutation> mutations =
        android_top_level_state().take_shortcut_mutations();
    for( const android_shortcut_mutation &m : mutations ) {
        if( m.op == android_shortcut_mutation::kind::add_to_front ) {
            auto &qsl = quick_shortcuts_map[m.list_key.empty() ? "DEFAULTMODE" : m.list_key];
            input_event ev = m.event;
            qsl.remove( ev );
            add_quick_shortcut( qsl, ev, false, true );
            continue;
        }
        auto it_map = quick_shortcuts_map.find( m.list_key );
        if( it_map == quick_shortcuts_map.end() ) {
            continue;
        }
        quick_shortcuts_t &qsl = it_map->second;
        if( m.op == android_shortcut_mutation::kind::remove_event ) {
            qsl.remove( m.event );
            continue;
        }
        if( m.op != android_shortcut_mutation::kind::move_to_front ) {
            continue;
        }
        const int key = m.event.get_first_input();
        auto it = qsl.begin();
        for( ; it != qsl.end(); ++it ) {
            if( it->get_first_input() == key ) {
                break;
            }
        }
        if( it == qsl.end() ) {
            continue;
        }
        it->shortcut_last_used_action_counter = m.action_counter;
        if( get_option<bool>( "ANDROID_SHORTCUT_MOVE_FRONT" ) ) {
            reorder_quick_shortcut( qsl, key, false );
        }
    }
}

void ensure_default_shortcuts_populated_on_sim( const std::string &list_key )
{
    quick_shortcuts_t &qsl = quick_shortcuts_map[list_key];
    if( !qsl.empty() ) {
        return;
    }
    const std::string defaults = get_option<std::string>( "ANDROID_SHORTCUT_DEFAULTS" );
    for( const char c : defaults ) {
        add_key_to_quick_shortcuts( c, "DEFAULTMODE", true );
    }
}

} // namespace

int find_android_shortcut_index_at(
    const android_shortcut_snapshot &snap, const float x, const float y,
    const float width, const float height, const float max_w, const bool shortcut_right )
{
    if( y < WindowHeight - height ) {
        return -1;
    }
    int probe = 0;
    for( std::size_t idx = 0; idx < snap.shortcuts.size(); ++idx ) {
        if( ( probe + 1 ) * width > max_w ) {
            continue;
        }
        ++probe;
        if( shortcut_right ? ( x > WindowWidth - ( probe * width ) ) : ( x < probe * width ) ) {
            return static_cast<int>( idx );
        }
    }
    return -1;
}

namespace
{

std::optional<input_event> find_shortcut_under_finger_async(
    const android_shortcut_snapshot &snap, const bool down )
{
    if( !android_legacy_shortcuts_enabled() || !quick_shortcuts_enabled ||
        snap.shortcuts.empty() ) {
        return std::nullopt;
    }
    float border = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    get_quick_shortcut_dimensions_for_count( snap.shortcuts.size(), border, width, height );
    const float max_w = WindowWidth *
                        get_option<int>( "ANDROID_SHORTCUT_SCREEN_PERCENTAGE" ) * 0.01f;
    const bool shortcut_right = get_option<std::string>( "ANDROID_SHORTCUT_POSITION" ) == "right";
    const int idx = find_android_shortcut_index_at(
                        snap, down ? finger_down_x : finger_curr_x,
                        down ? finger_down_y : finger_curr_y,
                        width, height, max_w, shortcut_right );
    return idx >= 0 ? std::optional<input_event>( snap.shortcuts[idx] ) : std::nullopt;
}

bool forward_android_event( const input_event &evt, const bool is_repeat = false,
                            const bool vibrate = true )
{
    if( evt.type == input_event_t::error ) {
        return true;
    }
    if( vibrate && ( evt.type == input_event_t::keyboard_char ||
                     evt.type == input_event_t::gamepad ) ) {
        android_vibrate();
    }
    return enqueue_top_level_event_from_ui_bridge( evt, is_repeat );
}

input_event make_swipe_input_event( const float delta_x, const float delta_y )
{
    const float abs_x = std::abs( delta_x );
    const float abs_y = std::abs( delta_y );
    if( abs_y < abs_x * 0.5f ) {
        return input_event( delta_x > 0 ? KEY_RIGHT : KEY_LEFT, input_event_t::keyboard_char );
    }
    if( abs_y < abs_x * 2.0f ) {
        if( delta_x > 0 ) {
            return input_event( delta_y < 0 ? JOY_LS_UP_RIGHT : JOY_LS_DOWN_RIGHT,
                                input_event_t::gamepad );
        }
        return input_event( delta_y < 0 ? JOY_LS_UP_LEFT : JOY_LS_DOWN_LEFT,
                            input_event_t::gamepad );
    }
    return input_event( delta_y < 0 ? KEY_UP : KEY_DOWN, input_event_t::keyboard_char );
}

bool dispatch_finger_direction_or_tap_async( const uint32_t ticks, const bool is_repeat )
{
    if( android_imgui_touch::should_force_tap_interrupt(
            android_is_tap_interrupt_busy(), is_quick_shortcut_touch,
            is_two_finger_touch || is_three_finger_touch ) ) {
        const int interrupt_key = android_top_level_state().pause_interrupt_key();
        last_tap_time = 0;
        return interrupt_key >= 0
               ? forward_android_event(
                   input_event( interrupt_key, input_event_t::keyboard_char ), is_repeat )
               : true;
    }
    const float delta_x = finger_curr_x - finger_down_x;
    const float delta_y = finger_curr_y - finger_down_y;
    const float dist = std::hypot( delta_x, delta_y );
    const float deadzone = get_option<float>( "ANDROID_DEADZONE_RANGE" ) *
                           std::max( WindowWidth, WindowHeight );
    if( dist > deadzone ) {
        return forward_android_event( make_swipe_input_event( delta_x, delta_y ), is_repeat );
    }
    const uint32_t initial_delay =
        static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    if( ticks - finger_down_time >= initial_delay ) {
        const int tap_key = get_key_event_from_string(
                                get_option<std::string>( "ANDROID_TAP_KEY" ) );
        return forward_android_event(
                   input_event( tap_key, input_event_t::keyboard_char ), is_repeat );
    }
    if( last_tap_time > 0 && ticks - last_tap_time < initial_delay ) {
        last_tap_time = 0;
        return forward_android_event(
                   input_event( KEY_ESCAPE, input_event_t::keyboard_char ), false );
    }
    last_tap_time = ticks;
    return true;
}

bool handle_async_two_finger_release()
{
    if( pinch_zoom_handled ) {
        return true;
    }
    const float x1 = finger_curr_x - finger_down_x;
    const float y1 = finger_curr_y - finger_down_y;
    const float d1 = std::hypot( x1, y1 );
    const float x2 = second_finger_curr_x - second_finger_down_x;
    const float y2 = second_finger_curr_y - second_finger_down_y;
    const float d2 = std::hypot( x2, y2 );
    const float longest = std::max( WindowWidth, WindowHeight );
    if( std::max( d1, d2 ) < get_option<float>( "ANDROID_DEADZONE_RANGE" ) * longest ) {
        const int k = get_key_event_from_string( get_option<std::string>( "ANDROID_2_TAP_KEY" ) );
        return forward_android_event( input_event( k, input_event_t::keyboard_char ) );
    }
    const float dot = ( x1 * x2 + y1 * y2 ) / std::max( 1e-4f, d1 * d2 );
    if( dot > 0.0f ) {
        const float dratio = d1 / std::max( 1e-4f, d2 );
        if( dratio > 0.3f && dratio < ( 1.0f / 0.3f ) ) {
            const float xavg = 0.5f * ( x1 + x2 );
            const float yavg = 0.5f * ( y1 + y2 );
            const char *opt = nullptr;
            if( xavg > 0 && xavg > std::abs( yavg ) ) {
                opt = "ANDROID_2_SWIPE_LEFT_KEY";
            } else if( xavg < 0 && -xavg > std::abs( yavg ) ) {
                opt = "ANDROID_2_SWIPE_RIGHT_KEY";
            } else {
                opt = ( yavg > 0 && yavg > std::abs( xavg ) )
                      ? "ANDROID_2_SWIPE_DOWN_KEY"
                      : "ANDROID_2_SWIPE_UP_KEY";
            }
            const int k = get_key_event_from_string( get_option<std::string>( opt ) );
            return forward_android_event( input_event( k, input_event_t::keyboard_char ) );
        }
        return true;
    }
    const float down_dist = std::hypot( finger_down_x - second_finger_down_x,
                                        finger_down_y - second_finger_down_y );
    const float curr_dist = std::hypot( finger_curr_x - second_finger_curr_x,
                                        finger_curr_y - second_finger_curr_y );
    if( curr_dist < down_dist * 0.9f ) {
        const int k = get_key_event_from_string(
                          get_option<std::string>( "ANDROID_PINCH_IN_KEY" ) );
        return forward_android_event( input_event( k, input_event_t::keyboard_char ) );
    }
    if( curr_dist > down_dist / 0.9f ) {
        const int k = get_key_event_from_string(
                          get_option<std::string>( "ANDROID_PINCH_OUT_KEY" ) );
        return forward_android_event( input_event( k, input_event_t::keyboard_char ) );
    }
    return true;
}

bool handle_async_three_finger_release()
{
    const float x1 = finger_curr_x - finger_down_x;
    const float y1 = finger_curr_y - finger_down_y;
    const float d1 = std::hypot( x1, y1 );
    const float x2 = second_finger_curr_x - second_finger_down_x;
    const float y2 = second_finger_curr_y - second_finger_down_y;
    const float d2 = std::hypot( x2, y2 );
    const float d3 = std::hypot( third_finger_curr_x - third_finger_down_x,
                                 third_finger_curr_y - third_finger_down_y );
    const float longest = std::max( WindowWidth, WindowHeight );
    if( std::max( d1, std::max( d2, d3 ) ) <
        get_option<float>( "ANDROID_DEADZONE_RANGE" ) * longest ) {
        if( android_legacy_shortcuts_enabled() ) {
            quick_shortcuts_enabled = !quick_shortcuts_enabled;
            quick_shortcuts_toggle_handled = true;
            needupdate = true;
            show_android_toast_async( quick_shortcuts_enabled
                                      ? "Shortcuts visible" : "Shortcuts hidden" );
        }
        return true;
    }
    const float dot = ( x1 * x2 + y1 * y2 ) / std::max( 1e-4f, d1 * d2 );
    const float dot2 = ( x1 * ( third_finger_curr_x - third_finger_down_x ) +
                         y1 * ( third_finger_curr_y - third_finger_down_y ) ) /
                       std::max( 1e-4f, d1 * d3 );
    if( dot > 0.0f && dot2 > 0.0f ) {
        const float dratio = d1 / std::max( 1e-4f, d2 );
        if( dratio > 0.3f && dratio < ( 1.0f / 0.3f ) ) {
            const float xavg = 0.5f * ( x1 + x2 );
            const float yavg = 0.5f * ( y1 + y2 );
            int key = 0;
            if( xavg > 0 && xavg > std::abs( yavg ) ) {
                key = '\t';
            } else if( xavg < 0 && -xavg > std::abs( yavg ) ) {
                key = KEY_BTAB;
            } else {
                key = ( yavg > 0 && yavg > std::abs( xavg ) ) ? KEY_NPAGE : KEY_PPAGE;
            }
            return forward_android_event( input_event( key, input_event_t::keyboard_char ) );
        }
    }
    return true;
}

void update_async_pinch_zoom()
{
    if( !android_ui_mode::is_new_ui_build() ||
        !get_option<bool>( "ANDROID_CONTINUOUS_ZOOM" ) ||
        pinch_start_distance <= 0.0f || pinch_start_zoom <= 0 ) {
        return;
    }
    const float dx = finger_curr_x - second_finger_curr_x;
    const float dy = finger_curr_y - second_finger_curr_y;
    const float current_distance = std::hypot( dx, dy );
    if( current_distance <= 0.0f ) {
        return;
    }
    const int configured_min = get_option<int>( "ANDROID_ZOOM_MIN" );
    const int configured_max = get_option<int>( "ANDROID_ZOOM_MAX" );
    const int minimum_zoom = std::min( configured_min, configured_max );
    const int maximum_zoom = std::max( configured_min, configured_max );
    const float scaled_zoom = pinch_start_zoom * current_distance / pinch_start_distance;
    int target_zoom = static_cast<int>( std::lround( scaled_zoom ) );
    target_zoom = 2 * static_cast<int>( std::lround( target_zoom / 2.0f ) );
    target_zoom = std::clamp( target_zoom, minimum_zoom, maximum_zoom );
    if( target_zoom != g_async_pinch_last_sent_zoom ) {
        g_async_pinch_last_sent_zoom = target_zoom;
        pinch_zoom_handled = true;
        const std::string sentinel = "__ANDROID_SET_ZOOM__:" + std::to_string( target_zoom );
        push_ui_sentinel_to_sim_bridge( sentinel.c_str() );
    }
}

bool handle_async_finger_down( const SDL_Event &ev, const uint32_t ticks )
{
    const int slot = finger_slot_for( GetFingerID( ev ), true );
    if( slot == 0 ) {
        finger_down_x = finger_curr_x = GetFingerX( ev, WindowWidth );
        finger_down_y = finger_curr_y = GetFingerY( ev, WindowHeight );
        finger_down_time = ticks;
        finger_repeat_time = 0;
        const android_shortcut_snapshot snap = android_top_level_state().snapshot_shortcuts();
        is_quick_shortcut_touch = android_legacy_shortcuts_enabled() &&
                                  find_shortcut_under_finger_async( snap, false ).has_value();
        if( !is_quick_shortcut_touch ) {
            update_finger_repeat_delay();
        }
        needupdate = true;
    } else if( slot == 1 && !is_quick_shortcut_touch ) {
        second_finger_down_x = second_finger_curr_x = GetFingerX( ev, WindowWidth );
        second_finger_down_y = second_finger_curr_y = GetFingerY( ev, WindowHeight );
        is_two_finger_touch = true;
        if( android_ui_mode::is_new_ui_build() ) {
            pinch_start_distance = std::hypot( finger_down_x - second_finger_down_x,
                                               finger_down_y - second_finger_down_y );
            pinch_start_zoom = android_top_level_state().zoom_level();
            g_async_pinch_last_sent_zoom = pinch_start_zoom;
            pinch_zoom_handled = false;
        }
    } else if( slot == 2 && !is_quick_shortcut_touch ) {
        third_finger_down_x = third_finger_curr_x = GetFingerX( ev, WindowWidth );
        third_finger_down_y = third_finger_curr_y = GetFingerY( ev, WindowHeight );
        is_three_finger_touch = true;
        is_two_finger_touch = false;
        pinch_start_distance = 0.0f;
        pinch_start_zoom = 0;
        pinch_zoom_handled = false;
    }
    return true;
}

bool handle_async_finger_motion( const SDL_Event &ev )
{
    const int slot = finger_slot_for( GetFingerID( ev ), false );
    if( slot == 0 ) {
        finger_curr_x = GetFingerX( ev, WindowWidth );
        finger_curr_y = GetFingerY( ev, WindowHeight );
        if( !is_quick_shortcut_touch ) {
            update_finger_repeat_delay();
        }
        needupdate = true;
        if( !android_imgui_touch::should_suppress_virtual_joystick(
                android_is_tap_interrupt_busy(), false ) &&
            get_option<bool>( "ANDROID_VIRTUAL_JOYSTICK_FOLLOW" ) && !is_two_finger_touch &&
            !is_three_finger_touch ) {
            const float max_dist = ( get_option<float>( "ANDROID_DEADZONE_RANGE" ) +
                                     get_option<float>( "ANDROID_REPEAT_DELAY_RANGE" ) ) *
                                   std::max( WindowWidth, WindowHeight );
            android_imgui_touch::apply_virtual_joystick_follow(
                finger_down_x, finger_down_y, finger_curr_x, finger_curr_y, max_dist );
        }
        if( android_ui_mode::is_new_ui_build() && is_two_finger_touch ) {
            update_async_pinch_zoom();
        }
    } else if( slot == 1 ) {
        second_finger_curr_x = GetFingerX( ev, WindowWidth );
        second_finger_curr_y = GetFingerY( ev, WindowHeight );
        if( android_ui_mode::is_new_ui_build() && is_two_finger_touch ) {
            update_async_pinch_zoom();
        }
    } else if( slot == 2 ) {
        third_finger_curr_x = GetFingerX( ev, WindowWidth );
        third_finger_curr_y = GetFingerY( ev, WindowHeight );
    }
    return true;
}

bool handle_async_finger_up( const SDL_Event &ev, const uint32_t ticks )
{
    bool keep_draining = true;
    const int slot = finger_slot_for( GetFingerID( ev ), false );
    if( slot == 0 ) {
        finger_curr_x = GetFingerX( ev, WindowWidth );
        finger_curr_y = GetFingerY( ev, WindowHeight );
        if( is_quick_shortcut_touch ) {
            const android_shortcut_snapshot snap = android_top_level_state().snapshot_shortcuts();
            const std::optional<input_event> qs = find_shortcut_under_finger_async( snap, false );
            if( qs ) {
                android_shortcut_mutation mutation{
                    android_shortcut_mutation::kind::move_to_front,
                    snap.list_key, *qs, snap.user_action_counter
                };
                android_top_level_state().queue_shortcut_mutation( std::move( mutation ) );
                keep_draining = forward_android_event( *qs );
            } else {
                const std::optional<input_event> qs_down =
                    find_shortcut_under_finger_async( snap, true );
                const uint32_t initial_delay =
                    static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
                if( qs_down && ticks - finger_down_time <= initial_delay &&
                    finger_curr_y < finger_down_y &&
                    finger_down_y - finger_curr_y > std::abs( finger_down_x - finger_curr_x ) ) {
                    android_shortcut_mutation mutation{
                        android_shortcut_mutation::kind::remove_event,
                        snap.list_key, *qs_down, snap.user_action_counter
                    };
                    android_top_level_state().queue_shortcut_mutation( std::move( mutation ) );
                }
            }
        } else if( is_two_finger_touch ) {
            keep_draining = handle_async_two_finger_release();
        } else if( is_three_finger_touch ) {
            keep_draining = handle_async_three_finger_release();
        } else {
            const float held_distance = std::hypot( finger_curr_x - finger_down_x,
                                                    finger_curr_y - finger_down_y );
            const float hold_deadzone = get_option<float>( "ANDROID_DEADZONE_RANGE" ) *
                                        std::max( WindowWidth, WindowHeight );
            const uint32_t initial_delay =
                static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
            const bool precision_hold = android_ui_mode::is_new_ui_build() &&
                                        get_option<bool>( "ANDROID_LONG_PRESS_CONTEXT" ) &&
                                        ticks - finger_down_time > initial_delay &&
                                        held_distance < hold_deadzone;
            if( precision_hold ) {
                input_event right_click( MouseInput::RightButtonReleased, input_event_t::mouse );
                const SDL_Point raw_touch{
                    static_cast<int>( std::lround( finger_curr_x ) ),
                    static_cast<int>( std::lround( finger_curr_y ) )
                };
                const SDL_Point touch_point = window_to_display_buffer_coords( raw_touch );
                right_click.mouse_pos = point( touch_point.x, touch_point.y );
                keep_draining = forward_android_event( right_click, false, false );
            } else if( ticks - finger_down_time <= initial_delay ||
                       android_is_tap_interrupt_busy() ) {
                keep_draining = dispatch_finger_direction_or_tap_async( ticks, false );
            }
        }
        third_finger_down_x = third_finger_curr_x = -1.0f;
        second_finger_down_x = second_finger_curr_x = -1.0f;
        finger_down_x = finger_curr_x = -1.0f;
        third_finger_down_y = third_finger_curr_y = -1.0f;
        second_finger_down_y = second_finger_curr_y = -1.0f;
        finger_down_y = finger_curr_y = -1.0f;
        is_two_finger_touch = false;
        is_three_finger_touch = false;
        is_quick_shortcut_touch = false;
        pinch_start_distance = 0.0f;
        pinch_start_zoom = 0;
        g_async_pinch_last_sent_zoom = 0;
        pinch_zoom_handled = false;
        finger_down_time = 0;
        finger_repeat_time = 0;
        needupdate = true;
    } else if( slot == 1 && is_two_finger_touch ) {
        second_finger_curr_x = GetFingerX( ev, WindowWidth );
        second_finger_curr_y = GetFingerY( ev, WindowHeight );
    } else if( slot == 2 && is_three_finger_touch ) {
        third_finger_curr_x = GetFingerX( ev, WindowWidth );
        third_finger_curr_y = GetFingerY( ev, WindowHeight );
    }
    finger_slot_clear( GetFingerID( ev ) );
    return keep_draining;
}

} // namespace
#endif // __ANDROID__

void publish_android_top_level_sim_state( game &g_inst, const Character &u, map &here )
{
    android_top_level_state().set_avatar_busy_for_tap_interrupt(
        u.has_destination() || static_cast<bool>( u.mind().activity ) );
    android_top_level_state().set_zoom_level( g_inst.get_zoom() );
#if defined(__ANDROID__)
    ( void )here;
    android_top_level_state().set_pause_interrupt_key(
        choose_best_key_for_action( "pause", "DEFAULTMODE" ) );
    if( !android_legacy_shortcuts_enabled() ) {
        return;
    }
    const std::string list_key = get_quick_shortcut_name( "DEFAULTMODE" );
    ensure_default_shortcuts_populated_on_sim( list_key );
    apply_pending_shortcut_mutations_on_sim();
    android_refresh_surrounding_shortcuts( "DEFAULTMODE" );
    std::vector<input_event> copy;
    if( const auto it = quick_shortcuts_map.find( list_key ); it != quick_shortcuts_map.end() ) {
        copy.assign( it->second.begin(), it->second.end() );
    }
    android_top_level_state().publish_shortcuts(
        list_key, std::move( copy ), g_inst.get_user_action_counter() );
#else
    ( void )here;
#endif
}

void flush_android_pending_shortcut_mutations_on_sim()
{
#if defined(__ANDROID__)
    if( !android_legacy_shortcuts_enabled() ) {
        return;
    }
    ensure_default_shortcuts_populated_on_sim( get_quick_shortcut_name( "DEFAULTMODE" ) );
    apply_pending_shortcut_mutations_on_sim();
#endif
}

bool pump_android_hud_queued_actions_from_ui( const bool driving_mode )
{
    if( !android_ui_mode::is_new_ui_build() || !cata::input_context_actions::has_pending() ) {
        return false;
    }
    const input_context &ctxt = get_default_mode_input_context_for_mode( driving_mode );
    std::string act_id;
    if( !cata::input_context_actions::consume( ctxt.registered_action_ids(), act_id ) ) {
        return false;
    }
    bool hot = false;
    ccb::sim::session::QueuedGameplayInput item =
        build_queued_named_gameplay_action( act_id, hot );
    if( !hot ) {
        ccb::sim::session::pause_top_level_input_from_ui();
    }
    if( !ccb::sim::session::push_gameplay_input_from_ui( std::move( item ) ) ) {
        ccb::sim::session::pause_top_level_input_from_ui();
        return true;
    }
    return !hot;
}

#if defined(__ANDROID__)
void on_android_top_level_key_event( const Uint32 sdl_ev_type, const input_event &key_evt )
{
    const int lc = key_evt.get_first_input();
    const bool named = lc > 0 && !inp_mngr.get_keyname( lc, input_event_t::keyboard_char ).empty();
    const auto d = resolve_android_top_level_key_shortcut(
                       sdl_ev_type, key_evt, android_is_hardware_keyboard_available(),
                       get_option<bool>( "ANDROID_AUTO_KEYBOARD" ),
                       android_legacy_shortcuts_enabled(), named );
    if( d.stop_text_input ) {
        focus_aware_stop_text_input();
        needupdate = true;
    }
    if( d.add_shortcut ) {
        const android_shortcut_snapshot snap = android_top_level_state().snapshot_shortcuts();
        android_top_level_state().queue_shortcut_mutation( {
            android_shortcut_mutation::kind::add_to_front,
            snap.list_key, d.shortcut_event, snap.user_action_counter
        } );
        needupdate = true;
    }
}

bool pump_android_top_level_pre_sdl_events( const bool driving_mode, const uint32_t ticks )
{
    const uint32_t refresh_seq =
        android_display_refresh_sequence.load( std::memory_order_acquire );
    const uint32_t visible_seq = visible_frame_inbox.even_sequence();
    if( refresh_seq != g_async_last_refresh_seq ||
        visible_seq != g_async_last_visible_frame_seq ) {
        g_async_last_refresh_seq = refresh_seq;
        g_async_last_visible_frame_seq = visible_seq;
        needupdate = true;
    }
    if( needs_sdl_surface_visibility_refresh ) {
        needs_sdl_surface_visibility_refresh = false;
        JNIEnv *const env = static_cast<JNIEnv *>( GetAndroidJNIEnv() );
        jobject activity = static_cast<jobject>( GetAndroidActivity() );
        jclass clazz( env->GetObjectClass( activity ) );
        jmethodID method_id = env->GetMethodID( clazz, "show_sdl_surface", "()V" );
        env->CallVoidMethod( activity, method_id );
        env->DeleteLocalRef( activity );
        env->DeleteLocalRef( clazz );
    }
    if( android_is_hardware_keyboard_available() &&
        !IsTextInputActive( sdltiles_shared::window.get() ) ) {
        focus_aware_start_text_input();
    }
    if( pump_android_hud_queued_actions_from_ui( driving_mode ) ) {
        return false;
    }
    if( android_legacy_shortcuts_enabled() ) {
        input_event extra_ev;
        while( ccb::sim::session::is_top_level_input_ready() &&
               pop_extra_button_input( extra_ev ) ) {
            if( !forward_android_event( extra_ev ) ) {
                return false;
            }
        }
    }
    const uint32_t initial_delay =
        static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    if( !is_quick_shortcut_touch && !is_two_finger_touch && !is_three_finger_touch &&
        last_tap_time > 0 && ticks - last_tap_time >= initial_delay ) {
        last_tap_time = 0;
        const int tap_key = get_key_event_from_string(
                                get_option<std::string>( "ANDROID_TAP_KEY" ) );
        if( !forward_android_event( input_event( tap_key, input_event_t::keyboard_char ) ) ) {
            return false;
        }
    }
    return true;
}

bool dispatch_android_top_level_sdl_event(
    const SDL_Event &ev, const uint32_t ticks, bool &out_keep_draining )
{
    out_keep_draining = true;
    if( IsWindowEvent( ev ) ) {
        const Uint32 wid = GetWindowEventID( ev );
        if( wid == CATA_WINDOWEVENT_FOCUS_LOST ) {
            if( get_option<bool>( "ANDROID_QUICKSAVE" ) ) {
                push_ui_sentinel_to_sim_bridge( "__ANDROID_QUICKSAVE__" );
                out_keep_draining = false;
            }
            return true;
        }
        return false;
    }
    if( ev.type == CATA_KEYDOWN && GetKeysym( ev ).sym == SDLK_AC_BACK ) {
        if( ac_back_down_time == 0 ) {
            ac_back_down_time = ticks;
            quick_shortcuts_toggle_handled = false;
        }
        return true;
    }
    if( ev.type == CATA_KEYUP && GetKeysym( ev ).sym == SDLK_AC_BACK ) {
        const uint32_t initial_delay =
            static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
        if( ( !android_ui_mode::is_new_ui_build() || ac_back_down_time > 0 ) &&
            ticks - ac_back_down_time <= initial_delay ) {
            if( IsTextInputActive( sdltiles_shared::window.get() ) ) {
                focus_aware_stop_text_input();
            } else {
                focus_aware_start_text_input();
            }
            needupdate = true;
        }
        ac_back_down_time = 0;
        return true;
    }
    if( ev.type == CATA_FINGERDOWN ) {
        out_keep_draining = handle_async_finger_down( ev, ticks );
        return true;
    }
    if( ev.type == CATA_FINGERMOTION ) {
        out_keep_draining = handle_async_finger_motion( ev );
        return true;
    }
    if( ev.type == CATA_FINGERUP ) {
        out_keep_draining = handle_async_finger_up( ev, ticks );
        return true;
    }
    return false;
}

void pump_android_top_level_post_sdl_events( const uint32_t ticks )
{
    const uint32_t initial_delay =
        static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    if( android_legacy_shortcuts_enabled() && ac_back_down_time > 0 &&
        ticks - ac_back_down_time > initial_delay && !quick_shortcuts_toggle_handled ) {
        quick_shortcuts_enabled = !quick_shortcuts_enabled;
        quick_shortcuts_toggle_handled = true;
        needupdate = true;
        show_android_toast_async( quick_shortcuts_enabled
                                  ? "Shortcuts visible" : "Shortcuts hidden" );
    }
    if( !ccb::sim::session::is_top_level_input_ready() || android_is_tap_interrupt_busy() ||
        is_quick_shortcut_touch || is_two_finger_touch || is_three_finger_touch ||
        finger_down_time == 0 || ticks - finger_down_time <= initial_delay ) {
        return;
    }
    const float held_distance = std::hypot( finger_curr_x - finger_down_x,
                                            finger_curr_y - finger_down_y );
    const float hold_deadzone = get_option<float>( "ANDROID_DEADZONE_RANGE" ) *
                                std::max( WindowWidth, WindowHeight );
    const bool precision_hold = android_ui_mode::is_new_ui_build() &&
                                get_option<bool>( "ANDROID_LONG_PRESS_CONTEXT" ) &&
                                held_distance < hold_deadzone;
    if( !precision_hold && ticks - finger_repeat_time > finger_repeat_delay ) {
        ( void )dispatch_finger_direction_or_tap_async( ticks, true );
        finger_repeat_time = ticks;
    }
}

bool android_is_shortcut_touch_active() noexcept
{
    return is_quick_shortcut_touch;
}
#endif // __ANDROID__

} // namespace sdltiles_shared

#endif // TILES
