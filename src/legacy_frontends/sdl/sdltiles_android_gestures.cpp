#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES) && defined(__ANDROID__)

#include <jni.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <set>
#include <string>
#include <vector>

#include "avatar.h"
#include "core/android_ui_mode.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/combat/sling.h"
#include "domains/game/action.h"
#include "domains/game/sim_world.h"
#include "domains/game/worldfactory.h"
#include "domains/items/flag.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/input/android_imgui_touch.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context_actions.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "sim/session/sim_ui_marshal_port.h"

using namespace sdltiles_shared;

namespace
{

void android_show_toast( const char *msg )
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jstring toast_message = env->NewStringUTF( msg );
    jmethodID method_id = env->GetMethodID( clazz, "toast", "(Ljava/lang/String;)V" );
    env->CallVoidMethod( activity, method_id, toast_message );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
}

void android_scan_tile_actions( Character &player_character, map &here, const int dx, const int dy,
                                std::set<action_id> &actions, std::set<action_id> &actions_remove )
{
    const tripoint_bub_ms bub_pos( player_character.posx( here ) + dx,
                                   player_character.posy( here ) + dy,
                                   player_character.posz() );
    if( const optional_vpart_position vp = here.veh_at( bub_pos ) ) {
        if( vp.part_with_feature( "CONTROLS", true ) ) {
            actions.insert( ACTION_CONTROL_VEHICLE );
        }
        const std::optional<vpart_reference> openablepart = vp.part_with_feature( "OPENABLE", true );
        if( openablepart && openablepart->part().open && ( dx != 0 || dy != 0 ) ) {
            actions.insert( ACTION_CLOSE );
        }
        const std::optional<vpart_reference> curtainpart = vp.part_with_feature( "CURTAIN", true );
        if( curtainpart && curtainpart->part().open && ( dx != 0 || dy != 0 ) ) {
            actions.insert( ACTION_CLOSE );
        }
        const std::optional<vpart_reference> cargopart = vp.cargo();
        if( cargopart && !cargopart->items().empty() ) {
            actions.insert( ACTION_PICKUP );
        }
    }
    if( dx != 0 || dy != 0 ) {
        if( can_interact_at( ACTION_CLOSE, here, bub_pos ) ) {
            actions.insert( ACTION_CLOSE );
        }
        if( can_interact_at( ACTION_EXAMINE, here, bub_pos ) ) {
            actions.insert( ACTION_EXAMINE );
        }
    } else {
        ( can_interact_at( ACTION_BUTCHER, here,
                           bub_pos ) ? actions : actions_remove ).insert( ACTION_BUTCHER );
        ( can_interact_at( ACTION_MOVE_UP, here,
                           bub_pos ) ? actions : actions_remove ).insert( ACTION_MOVE_UP );
        ( can_interact_at( ACTION_MOVE_DOWN, here,
                           bub_pos ) ? actions : actions_remove ).insert( ACTION_MOVE_DOWN );
    }
    if( can_interact_at( ACTION_PICKUP, here, bub_pos ) ) {
        actions.insert( ACTION_PICKUP );
    }
}

bool android_autoadd_surrounding_shortcuts( quick_shortcuts_t &qsl, const std::string &category )
{
    static int last_moves_since_last_save = -1;
    if( last_moves_since_last_save == g->get_moves_since_last_save() ) {
        return false;
    }
    last_moves_since_last_save = g->get_moves_since_last_save();
    bool changed = false;
    std::set<action_id> actions;
    std::set<action_id> actions_remove;
    Character &player_character = get_player_character();

    if( !ccb::domains::character::get_hostile_creatures( player_character,
            MAX_VIEW_DISTANCE ).empty() ) {
        if( !player_character.body_state().controlling_vehicle ) {
            actions.insert( ACTION_CYCLE_MOVE );
        }
        if( const item_location wielded = player_character.get_wielded_item() ) {
            if( wielded->is_gun() || is_sling_launcher( *wielded ) || wielded->has_flag( flag_REACH_ATTACK ) ) {
                actions.insert( ACTION_FIRE );
            }
        }
    }
    if( player_character.is_running() ) {
        actions.insert( ACTION_TOGGLE_RUN );
    }
    if( player_character.is_crouching() ) {
        actions.insert( ACTION_TOGGLE_CROUCH );
    }
    if( player_character.is_prone() ) {
        actions.insert( ACTION_TOGGLE_PRONE );
    }
    if( actions.find( ACTION_CYCLE_MOVE ) == actions.end() ) {
        actions_remove.insert( ACTION_CYCLE_MOVE );
    }

    map &here = get_map();
    for( int dx = -1; dx <= 1; dx++ ) {
        for( int dy = -1; dy <= 1; dy++ ) {
            android_scan_tile_actions( player_character, here, dx, dy, actions, actions_remove );
        }
    }
    for( const action_id id : {
             ACTION_CONTROL_VEHICLE, ACTION_CLOSE, ACTION_EXAMINE, ACTION_PICKUP
         } ) {
        if( actions.find( id ) == actions.end() ) {
            actions_remove.insert( id );
        }
    }
    if( g && !g->check_safe_mode_allowed( false ) ) {
        actions.insert( ACTION_IGNORE_ENEMY );
        actions.insert( ACTION_TOGGLE_SAFEMODE );
    } else {
        actions_remove.insert( ACTION_IGNORE_ENEMY );
        actions_remove.insert( ACTION_TOGGLE_SAFEMODE );
    }
    if( player_character.get_hunger() > 100 || player_character.get_thirst() > 40 ) {
        actions.insert( ACTION_EAT );
    }
    if( player_character.get_sleepiness() > sleepiness_levels::DEAD_TIRED ) {
        actions.insert( ACTION_SLEEP );
    }
    for( const action_id action : actions ) {
        if( add_best_key_for_action_to_quick_shortcuts( action, category,
                !get_option<bool>( "ANDROID_SHORTCUT_AUTOADD_FRONT" ) ) ) {
            changed = true;
        }
    }
    const size_t old_size = qsl.size();
    for( const action_id action_remove : actions_remove ) {
        remove_action_from_quick_shortcuts( action_remove, category );
    }
    if( qsl.size() != old_size ) {
        changed = true;
    }
    return changed;
}

void android_handle_two_finger_release( const bool is_default_mode )
{
    if( pinch_zoom_handled || ( !is_default_mode &&
                                touch_input_context.get_category() != "OVERMAP" ) ) {
        return;
    }
    const float x1 = finger_curr_x - finger_down_x;
    const float y1 = finger_curr_y - finger_down_y;
    const float d1 = std::sqrt( x1 * x1 + y1 * y1 );
    const float x2 = second_finger_curr_x - second_finger_down_x;
    const float y2 = second_finger_curr_y - second_finger_down_y;
    const float d2 = std::sqrt( x2 * x2 + y2 * y2 );
    const float longest_window_edge = std::max( WindowWidth, WindowHeight );
    if( std::max( d1, d2 ) < get_option<float>( "ANDROID_DEADZONE_RANGE" ) * longest_window_edge ) {
        last_input = input_event( get_key_event_from_string(
                                      get_option<std::string>( "ANDROID_2_TAP_KEY" ) ),
                                  input_event_t::keyboard_char );
        return;
    }
    const float dot = ( x1 * x2 + y1 * y2 ) / ( d1 * d2 );
    if( dot > 0.0f ) {
        const float dratio = d1 / d2;
        if( dratio > 0.3f && dratio < ( 1.0f / 0.3f ) ) {
            const float xavg = 0.5f * ( x1 + x2 );
            const float yavg = 0.5f * ( y1 + y2 );
            if( xavg > 0 && xavg > std::abs( yavg ) ) {
                last_input = input_event( get_key_event_from_string(
                                              get_option<std::string>( "ANDROID_2_SWIPE_LEFT_KEY" ) ), input_event_t::keyboard_char );
            } else if( xavg < 0 && -xavg > std::abs( yavg ) ) {
                last_input = input_event( get_key_event_from_string(
                                              get_option<std::string>( "ANDROID_2_SWIPE_RIGHT_KEY" ) ), input_event_t::keyboard_char );
            } else {
                last_input = input_event( get_key_event_from_string(
                                              get_option<std::string>( yavg > 0 && yavg > std::abs( xavg )
                                                      ? "ANDROID_2_SWIPE_DOWN_KEY" : "ANDROID_2_SWIPE_UP_KEY" ) ),
                                          input_event_t::keyboard_char );
            }
        }
        return;
    }
    const float down_dist = std::hypot( finger_down_x - second_finger_down_x,
                                        finger_down_y - second_finger_down_y );
    const float curr_dist = std::hypot( finger_curr_x - second_finger_curr_x,
                                        finger_curr_y - second_finger_curr_y );
    if( curr_dist < down_dist * 0.9f ) {
        last_input = input_event( get_key_event_from_string(
                                      get_option<std::string>( "ANDROID_PINCH_IN_KEY" ) ), input_event_t::keyboard_char );
    } else if( curr_dist > down_dist / 0.9f ) {
        last_input = input_event( get_key_event_from_string(
                                      get_option<std::string>( "ANDROID_PINCH_OUT_KEY" ) ), input_event_t::keyboard_char );
    }
}

void android_handle_three_finger_release()
{
    const float x1 = finger_curr_x - finger_down_x;
    const float y1 = finger_curr_y - finger_down_y;
    const float d1 = std::sqrt( x1 * x1 + y1 * y1 );
    const float x2 = second_finger_curr_x - second_finger_down_x;
    const float y2 = second_finger_curr_y - second_finger_down_y;
    const float d2 = std::sqrt( x2 * x2 + y2 * y2 );
    const float d3 = std::hypot( third_finger_curr_x - third_finger_down_x,
                                 third_finger_curr_y - third_finger_down_y );
    const float longest_window_edge = std::max( WindowWidth, WindowHeight );
    if( std::max( d1, std::max( d2, d3 ) ) <
        get_option<float>( "ANDROID_DEADZONE_RANGE" ) * longest_window_edge ) {
        if( android_legacy_shortcuts_enabled() ) {
            quick_shortcuts_enabled = !quick_shortcuts_enabled;
            quick_shortcuts_toggle_handled = true;
            android_show_toast( quick_shortcuts_enabled ? "Shortcuts visible" : "Shortcuts hidden" );
        }
        return;
    }
    const float dot = ( x1 * x2 + y1 * y2 ) / ( d1 * d2 );
    const float dot2 = ( x1 * ( third_finger_curr_x - third_finger_down_x ) +
                         y1 * ( third_finger_curr_y - third_finger_down_y ) ) / ( d1 * d3 );
    if( dot > 0.0f && dot2 > 0.0f ) {
        const float dratio = d1 / d2;
        if( dratio > 0.3f && dratio < ( 1.0f / 0.3f ) ) {
            const float xavg = 0.5f * ( x1 + x2 );
            const float yavg = 0.5f * ( y1 + y2 );
            if( xavg > 0 && xavg > std::abs( yavg ) ) {
                last_input = input_event( '\t', input_event_t::keyboard_char );
            } else if( xavg < 0 && -xavg > std::abs( yavg ) ) {
                last_input = input_event( KEY_BTAB, input_event_t::keyboard_char );
            } else {
                last_input = input_event( yavg > 0 && yavg > std::abs( xavg ) ? KEY_NPAGE : KEY_PPAGE,
                                          input_event_t::keyboard_char );
            }
        }
    }
}

void android_handle_single_finger_release( const uint32_t ticks, const bool is_default_mode )
{
    const bool tap_interrupt_busy = is_default_mode &&
                                    ( android_is_tap_interrupt_busy() ||
                                      get_avatar().has_destination() ||
                                      static_cast<bool>( get_avatar().mind().activity ) );
    if( android_imgui_touch::should_force_tap_interrupt(
            tap_interrupt_busy, is_quick_shortcut_touch,
            is_two_finger_touch || is_three_finger_touch ) ) {
        android_imgui_touch_state.last_tap_was_imgui = false;
        handle_finger_input( ticks );
        return;
    }
    const float held_distance = std::hypot( finger_curr_x - finger_down_x,
                                            finger_curr_y - finger_down_y );
    const float hold_deadzone = get_option<float>( "ANDROID_DEADZONE_RANGE" ) *
                                std::max( WindowWidth, WindowHeight );
    const uint32_t initial_delay = static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    const bool precision_hold = android_ui_mode::is_new_ui_build() && is_default_mode &&
                                get_option<bool>( "ANDROID_LONG_PRESS_CONTEXT" ) &&
                                ticks - finger_down_time > initial_delay &&
                                held_distance < hold_deadzone;
    if( precision_hold ) {
        last_input = input_event( MouseInput::RightButtonReleased, input_event_t::mouse );
        const SDL_Point touch_point = window_to_display_buffer_coords( SDL_Point{
            static_cast<int>( std::lround( finger_curr_x ) ),
            static_cast<int>( std::lround( finger_curr_y ) )
        } );
        last_input.mouse_pos = point( touch_point.x, touch_point.y );
        last_input_has_explicit_mouse_pos = true;
        return;
    }
    if( ticks - finger_down_time > initial_delay ) {
        return;
    }
    if( android_ui_mode::is_new_ui_build() && !is_default_mode &&
        touch_input_context.is_action_registered( "SELECT" ) && held_distance < hold_deadzone ) {
        if( last_tap_time > 0 && ticks - last_tap_time < initial_delay ) {
            last_input = input_event( KEY_ESCAPE, input_event_t::keyboard_char );
            last_tap_time = 0;
            android_imgui_touch_state.last_tap_was_imgui = false;
        } else {
            last_input = input_event( MouseInput::LeftButtonReleased, input_event_t::mouse );
            const SDL_Point touch_point = window_to_display_buffer_coords( SDL_Point{
                static_cast<int>( std::lround( finger_curr_x ) ),
                static_cast<int>( std::lround( finger_curr_y ) )
            } );
            last_input.mouse_pos = point( touch_point.x, touch_point.y );
            last_input_has_explicit_mouse_pos = true;
            last_tap_time = ticks;
            android_imgui_touch_state.last_tap_was_imgui = false;
        }
    } else {
        android_imgui_touch_state.last_tap_was_imgui = false;
        handle_finger_input( ticks );
    }
}

void android_handle_finger_motion( const SDL_Event &ev )
{
    const int slot = finger_slot_for( GetFingerID( ev ), false );
    if( slot == 0 ) {
        finger_curr_x = GetFingerX( ev, WindowWidth );
        finger_curr_y = GetFingerY( ev, WindowHeight );
        if( android_imgui_touch_state.captures_touch ) {
            const ImVec2 position = android_imgui_touch_position( finger_curr_x, finger_curr_y );
            android_imgui_touch_state.pointer_x = position.x;
            android_imgui_touch_state.pointer_y = position.y;
            android_apply_imgui_motion( android_imgui_touch_state.gesture.move(
                                            position.x, position.y, android_touch_event_time( ev ),
                                            android_imgui_touch_state.touch_slop,
                                            android_imgui_touch_state.scroll_window != 0 ) );
        } else {
            if( !is_quick_shortcut_touch ) {
                update_finger_repeat_delay();
            }
            needupdate = true;
            const bool busy = android_is_tap_interrupt_busy() ||
                              ( touch_input_context.get_category() == "DEFAULTMODE" &&
                                android_has_active_world() &&
                                ( get_avatar().has_destination() ||
                                  static_cast<bool>( get_avatar().mind().activity ) ) );
            if( !android_imgui_touch::should_suppress_virtual_joystick( busy, false ) &&
                get_option<bool>( "ANDROID_VIRTUAL_JOYSTICK_FOLLOW" ) && !is_two_finger_touch &&
                !is_three_finger_touch ) {
                const float max_dist = ( get_option<float>( "ANDROID_DEADZONE_RANGE" ) +
                                         get_option<float>( "ANDROID_REPEAT_DELAY_RANGE" ) ) *
                                       std::max( WindowWidth, WindowHeight );
                android_imgui_touch::apply_virtual_joystick_follow(
                    finger_down_x, finger_down_y, finger_curr_x, finger_curr_y, max_dist );
            }
        }
        if( android_ui_mode::is_new_ui_build() && is_two_finger_touch ) {
            android_update_pinch_zoom();
        }
    } else if( slot == 1 ) {
        second_finger_curr_x = GetFingerX( ev, WindowWidth );
        second_finger_curr_y = GetFingerY( ev, WindowHeight );
        if( android_ui_mode::is_new_ui_build() && is_two_finger_touch ) {
            android_update_pinch_zoom();
        }
    } else if( slot == 2 ) {
        third_finger_curr_x = GetFingerX( ev, WindowWidth );
        third_finger_curr_y = GetFingerY( ev, WindowHeight );
    }
}

void android_handle_finger_down( const SDL_Event &ev, const uint32_t ticks )
{
    const int slot = finger_slot_for( GetFingerID( ev ), true );
    if( slot == 0 ) {
        finger_down_x = finger_curr_x = GetFingerX( ev, WindowWidth );
        finger_down_y = finger_curr_y = GetFingerY( ev, WindowHeight );
        finger_down_time = ticks;
        finger_repeat_time = 0;
        is_quick_shortcut_touch = android_legacy_shortcuts_enabled() &&
                                  get_quick_shortcut_under_finger() != nullptr;
        if( !is_quick_shortcut_touch ) {
            update_finger_repeat_delay();
        }
        const bool window_shown = imclient && imclient->any_window_shown();
        const ImVec2 touch_pos = window_shown
                                 ? android_imgui_touch_position( finger_curr_x, finger_curr_y )
                                 : ImVec2( 0.0F, 0.0F );
        const bool touch_scrollable_window =
            !android_ui_mode::is_new_ui_build() && !is_quick_shortcut_touch && window_shown &&
            cataimgui::client::is_touch_scrollable_window_at( touch_pos.x, touch_pos.y );
        const bool capture_imgui = android_imgui_touch::should_capture_touch(
                                       android_ui_mode::is_new_ui_build(), window_shown,
                                       is_quick_shortcut_touch, touch_scrollable_window,
                                       touch_input_context.get_hud_scene_id() );
        if( capture_imgui ) {
            android_cancel_imgui_touch();
            android_imgui_touch_state.captures_touch = true;
            android_imgui_touch_state.pointer_x = touch_pos.x;
            android_imgui_touch_state.pointer_y = touch_pos.y;
            android_imgui_touch_state.touch_slop = android_imgui_touch_slop();
            android_imgui_touch_state.scroll_window =
                cataimgui::client::vertical_scroll_window_at( touch_pos.x, touch_pos.y );
            android_imgui_touch_state.gesture.press(
                touch_pos.x, touch_pos.y, android_touch_event_time( ev ) );
        } else {
            needupdate = true;
        }
    } else if( slot == 1 && !is_quick_shortcut_touch ) {
        if( android_imgui_touch_state.captures_touch ) {
            android_cancel_imgui_touch();
        }
        second_finger_down_x = second_finger_curr_x = GetFingerX( ev, WindowWidth );
        second_finger_down_y = second_finger_curr_y = GetFingerY( ev, WindowHeight );
        is_two_finger_touch = true;
        if( android_ui_mode::is_new_ui_build() ) {
            android_begin_pinch_zoom();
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
}

void android_handle_finger_up( const SDL_Event &ev, const uint32_t ticks )
{
    const bool is_default_mode = touch_input_context.get_category() == "DEFAULTMODE" &&
                                 android_has_active_world();
    const int slot = finger_slot_for( GetFingerID( ev ), false );
    if( slot == 0 ) {
        finger_curr_x = GetFingerX( ev, WindowWidth );
        finger_curr_y = GetFingerY( ev, WindowHeight );
        const bool imgui_touch = android_imgui_touch_state.captures_touch;
        if( imgui_touch ) {
            android_handle_imgui_finger_release( android_touch_event_time( ev ), ticks,
                                                 android_imgui_touch_position( finger_curr_x, finger_curr_y ) );
        } else if( is_quick_shortcut_touch ) {
            input_event *qs = get_quick_shortcut_under_finger();
            if( qs ) {
                if( g ) {
                    qs->shortcut_last_used_action_counter = g->get_user_action_counter();
                }
                last_input = *qs;
                if( get_option<bool>( "ANDROID_SHORTCUT_MOVE_FRONT" ) ) {
                    quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name(
                                                 touch_input_context.get_category() )];
                    reorder_quick_shortcut( qsl, qs->get_first_input(), false );
                }
            } else {
                qs = get_quick_shortcut_under_finger( true );
                const uint32_t delay =
                    static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
                if( qs && ticks - finger_down_time <= delay &&
                    finger_curr_y < finger_down_y &&
                    finger_down_y - finger_curr_y > std::abs( finger_down_x - finger_curr_x ) ) {
                    const input_event to_remove = *qs;
                    const std::string list_name =
                        get_quick_shortcut_name( touch_input_context.get_category() );
                    quick_shortcuts_map[list_name].remove( to_remove );
                }
            }
        } else if( is_two_finger_touch ) {
            android_handle_two_finger_release( is_default_mode );
        } else if( is_three_finger_touch ) {
            android_handle_three_finger_release();
        } else {
            android_handle_single_finger_release( ticks, is_default_mode );
        }
        third_finger_down_x = third_finger_curr_x = second_finger_down_x = second_finger_curr_x =
                                  finger_down_x = finger_curr_x = -1.0f;
        third_finger_down_y = third_finger_curr_y = second_finger_down_y = second_finger_curr_y =
                                  finger_down_y = finger_curr_y = -1.0f;
        is_two_finger_touch = false;
        is_three_finger_touch = false;
        pinch_start_distance = 0.0f;
        pinch_start_zoom = 0;
        pinch_zoom_handled = false;
        finger_down_time = 0;
        finger_repeat_time = 0;
        if( imgui_touch ) {
            android_request_imgui_touch_frame();
        } else {
            android_request_repaint();
        }
    } else if( slot == 1 && is_two_finger_touch ) {
        second_finger_curr_x = GetFingerX( ev, WindowWidth );
        second_finger_curr_y = GetFingerY( ev, WindowHeight );
    } else if( slot == 2 && is_three_finger_touch ) {
        third_finger_curr_x = GetFingerX( ev, WindowWidth );
        third_finger_curr_y = GetFingerY( ev, WindowHeight );
    }
    finger_slot_clear( GetFingerID( ev ) );
}

} // namespace

namespace sdltiles_shared
{

bool check_messages_android_pre_poll( const uint32_t ticks, const bool allow_touch_repeat )
{
    android_service_display_refresh_requests();
    static uint32_t last_seen_visible_frame_seq = 0;
    const uint32_t cur_visible_frame_seq = visible_frame_inbox.even_sequence();
    if( cur_visible_frame_seq != last_seen_visible_frame_seq ) {
        last_seen_visible_frame_seq = cur_visible_frame_seq;
        android_force_full_redraw();
    }
    if( android_is_hardware_keyboard_available() &&
        !IsTextInputActive( sdltiles_shared::window.get() ) ) {
        focus_aware_start_text_input();
    }
    if( needs_sdl_surface_visibility_refresh ) {
        needs_sdl_surface_visibility_refresh = false;
        JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
        jobject activity = ( jobject )GetAndroidActivity();
        jclass clazz( env->GetObjectClass( activity ) );
        jmethodID method_id = env->GetMethodID( clazz, "show_sdl_surface", "()V" );
        env->CallVoidMethod( activity, method_id );
        env->DeleteLocalRef( activity );
        env->DeleteLocalRef( clazz );
    }
    android_sync_touch_input_context();
    const bool is_default_mode = touch_input_context.get_category() == "DEFAULTMODE" &&
                                 android_has_active_world();
    quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name(
                                 touch_input_context.get_category() )];
    if( needupdate ) {
        try_sdl_update();
    }
    if( !allow_touch_repeat && needupdate ) {
        return false;
    }
    if( is_default_mode && get_option<bool>( "ANDROID_SHORTCUT_AUTOADD" ) ) {
        if( android_autoadd_surrounding_shortcuts( qsl, touch_input_context.get_category() ) ) {
            needupdate = true;
        }
    }
    if( remove_expired_actions_from_quick_shortcuts( touch_input_context.get_category() ) ) {
        needupdate = true;
    }
    const uint32_t initial_delay = static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    if( android_legacy_shortcuts_enabled() && ac_back_down_time > 0 &&
        ticks - ac_back_down_time > initial_delay && !quick_shortcuts_toggle_handled ) {
        quick_shortcuts_enabled = !quick_shortcuts_enabled;
        quick_shortcuts_toggle_handled = true;
        android_request_repaint();
        refresh_display();
        android_show_toast( quick_shortcuts_enabled ? "Shortcuts visible" : "Shortcuts hidden" );
    }
    if( !is_quick_shortcut_touch && !is_two_finger_touch && !is_three_finger_touch &&
        last_tap_time > 0 && ticks - last_tap_time >= initial_delay ) {
        if( android_imgui_touch_state.last_tap_was_imgui ) {
            last_tap_time = 0;
            android_imgui_touch_state.last_tap_was_imgui = false;
        } else {
            if( is_default_mode ) {
                const std::string tap_key = get_option<std::string>( "ANDROID_TAP_KEY" );
                last_input = input_event( get_key_event_from_string( tap_key ),
                                          input_event_t::keyboard_char );
            } else if( !android_ui_mode::is_new_ui_build() ) {
                last_input = input_event( '\n', input_event_t::keyboard_char );
            }
            last_tap_time = 0;
            if( is_default_mode || !android_ui_mode::is_new_ui_build() ) {
                return true;
            }
        }
    }
    if( is_quick_shortcut_touch && finger_down_time > 0 && ticks - finger_down_time > initial_delay ) {
        needupdate = true;
    }
    return false;
}

bool check_messages_android_post_reset_wakeups( const uint32_t ticks )
{
    ( void )ticks;
    last_input_has_explicit_mouse_pos = false;
    android_service_imgui_touch( GetTicks() );
    if( last_input.type != input_event_t::error ) {
        return true;
    }
    if( android_legacy_shortcuts_enabled() && pop_extra_button_input( last_input ) ) {
        return true;
    }
    if( android_ui_mode::is_new_ui_build() && cata::input_context_actions::has_pending() ) {
        last_input.type = input_event_t::timeout;
        return true;
    }
    return false;
}

void update_android_hover_mouse_source( const SDL_Event &ev )
{
    if( ( IsWindowEvent( ev ) && GetWindowEventID( ev ) == CATA_WINDOWEVENT_FOCUS_LOST ) ||
        ev.type == CATA_FINGERMOTION || ev.type == CATA_FINGERDOWN ||
        ev.type == CATA_FINGERUP || ev.type == SDL_EVENT_MOUSE_REMOVED ) {
        android_hover_mouse_input.deactivate();
    } else if( ev.type == CATA_MOUSEMOTION ) {
        ev.motion.which == SDL_TOUCH_MOUSEID ? android_hover_mouse_input.deactivate()
        : android_hover_mouse_input.activate();
    } else if( ev.type == CATA_MOUSEBUTTONDOWN || ev.type == CATA_MOUSEBUTTONUP ) {
        ev.button.which == SDL_TOUCH_MOUSEID ? android_hover_mouse_input.deactivate()
        : android_hover_mouse_input.activate();
    } else if( ev.type == CATA_MOUSEWHEEL ) {
        ev.wheel.which == SDL_TOUCH_MOUSEID ? android_hover_mouse_input.deactivate()
        : android_hover_mouse_input.activate();
    }
}

void check_messages_android_focus_lost()
{
    if( world_generator && world_generator->current_world &&
        g && g->sim_world().uquit == QUIT_NO &&
        get_option<bool>( "ANDROID_QUICKSAVE" ) && !std::uncaught_exception() ) {
        g->quicksave( true );
    }
}

bool check_messages_android_keydown_back( const SDL_Event &ev, const uint32_t ticks )
{
    if( GetKeysym( ev ).sym == SDLK_AC_BACK && ac_back_down_time == 0 ) {
        ac_back_down_time = ticks;
        quick_shortcuts_toggle_handled = false;
        return android_ui_mode::is_new_ui_build();
    }
    return false;
}

void check_messages_android_keydown_shortcut( const int lc, bool &text_refresh )
{
    if( !android_is_hardware_keyboard_available() ) {
        if( !android_wants_text_input( touch_input_context ) ) {
            if( get_option<bool>( "ANDROID_AUTO_KEYBOARD" ) ) {
                focus_aware_stop_text_input();
            }
            if( !last_input.text.empty() ||
                !inp_mngr.get_keyname( lc, input_event_t::keyboard_char ).empty() ) {
                quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name(
                                             touch_input_context.get_category() )];
                qsl.remove( last_input );
                add_quick_shortcut( qsl, last_input, false, true );
                android_request_repaint();
                refresh_display();
            }
        } else if( ( lc == '\n' || lc == KEY_ESCAPE ) && get_option<bool>( "ANDROID_AUTO_KEYBOARD" ) ) {
            focus_aware_stop_text_input();
        }
    }
    const bool text_control_key =
        lc == KEY_BACKSPACE || lc == KEY_DC || lc == KEY_LEFT || lc == KEY_RIGHT ||
        lc == KEY_UP || lc == KEY_DOWN || lc == KEY_HOME || lc == KEY_END ||
        lc == KEY_ENTER || lc == '\n' || lc == KEY_ESCAPE;
    if( android_wants_text_input( touch_input_context ) && text_control_key ) {
        text_refresh = true;
    }
}

bool check_messages_android_keyup_back( const SDL_Event &ev, const uint32_t ticks )
{
    if( GetKeysym( ev ).sym != SDLK_AC_BACK ) {
        return false;
    }
    if( ( !android_ui_mode::is_new_ui_build() || ac_back_down_time > 0 ) &&
        ticks - ac_back_down_time <= static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) ) ) {
        if( IsTextInputActive( sdltiles_shared::window.get() ) ) {
            focus_aware_stop_text_input();
        } else {
            focus_aware_start_text_input();
        }
        android_request_repaint();
    }
    ac_back_down_time = 0;
    return android_ui_mode::is_new_ui_build();
}

void check_messages_android_textinput( const unsigned lc )
{
    if( android_is_hardware_keyboard_available() ) {
        return;
    }
    if( !android_wants_text_input( touch_input_context ) ) {
        if( get_option<bool>( "ANDROID_AUTO_KEYBOARD" ) ) {
            focus_aware_stop_text_input();
        }
        quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name(
                                     touch_input_context.get_category() )];
        qsl.remove( last_input );
        add_quick_shortcut( qsl, last_input, false, true );
        android_request_repaint();
        refresh_display();
    } else if( ( lc == '\n' || lc == KEY_ESCAPE ) && get_option<bool>( "ANDROID_AUTO_KEYBOARD" ) ) {
        focus_aware_stop_text_input();
    }
}

bool handle_android_finger_event_in_check_messages( const SDL_Event &ev, const uint32_t ticks )
{
    switch( ev.type ) {
        case CATA_FINGERMOTION:
            android_handle_finger_motion( ev );
            return true;
        case CATA_FINGERDOWN:
            android_handle_finger_down( ev, ticks );
            return true;
        case CATA_FINGERUP:
            android_handle_finger_up( ev, ticks );
            return true;
        default:
            return false;
    }
}

void handle_android_touch_hold_repeat( const uint32_t ticks, const bool allow_touch_repeat,
                                       const bool quit )
{
    static uint32_t joystick_shown_for_down_time = 0;
    if( finger_down_time == 0 ) {
        joystick_shown_for_down_time = 0;
    }
    android_service_imgui_touch( GetTicks() );
    if( needupdate ) {
        try_sdl_update();
    }
    const uint32_t initial_delay = static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    const bool is_default_mode = touch_input_context.get_category() == "DEFAULTMODE" &&
                                 android_has_active_world();
    const bool busy = is_default_mode &&
                      ( android_is_tap_interrupt_busy() || get_avatar().has_destination() ||
                        static_cast<bool>( get_avatar().mind().activity ) );
    if( joystick_shown_for_down_time != finger_down_time &&
        android_imgui_touch::is_virtual_joystick_hold_active(
            finger_down_time, ticks, initial_delay, busy,
            android_imgui_touch_state.captures_touch, is_quick_shortcut_touch,
            is_two_finger_touch || is_three_finger_touch ) ) {
        joystick_shown_for_down_time = finger_down_time;
        android_request_repaint();
    }
    if( ( !allow_touch_repeat && needupdate ) || quit || last_input.type != input_event_t::error ||
        android_imgui_touch::should_suppress_virtual_joystick(
            busy, android_imgui_touch_state.captures_touch ) ||
        is_quick_shortcut_touch || is_two_finger_touch || is_three_finger_touch ||
        finger_down_time == 0 || ticks - finger_down_time <= initial_delay ) {
        return;
    }
    const float held_distance = std::hypot( finger_curr_x - finger_down_x,
                                            finger_curr_y - finger_down_y );
    const float hold_deadzone = get_option<float>( "ANDROID_DEADZONE_RANGE" ) *
                                std::max( WindowWidth, WindowHeight );
    const bool precision_hold = android_ui_mode::is_new_ui_build() && is_default_mode &&
                                get_option<bool>( "ANDROID_LONG_PRESS_CONTEXT" ) &&
                                held_distance < hold_deadzone;
    if( !precision_hold && ticks - finger_repeat_time > finger_repeat_delay ) {
        handle_finger_input( ticks );
        finger_repeat_time = ticks;
    }
}

void android_refresh_surrounding_shortcuts( const std::string &category )
{
    if( !android_has_active_world() ) {
        return;
    }
    quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name( category )];
    bool changed = false;
    if( get_option<bool>( "ANDROID_SHORTCUT_AUTOADD" ) ) {
        changed = android_autoadd_surrounding_shortcuts( qsl, category ) || changed;
    }
    changed = remove_expired_actions_from_quick_shortcuts( category ) || changed;
    if( changed ) {
        android_display_refresh_sequence.fetch_add( 1, std::memory_order_release );
    }
}

} // namespace sdltiles_shared

#endif // TILES && __ANDROID__
