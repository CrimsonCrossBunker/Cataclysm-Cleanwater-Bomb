#include "legacy_frontends/sdl/android_key_parse.h"
#include "legacy_frontends/sdl/sdltiles_android_async.h"
#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES) && defined(__ANDROID__)

#include <jni.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <list>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "core/android_ui_mode.h"
#include "domains/character/character.h"
#include "domains/game/action.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/wcwidth.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/game.h"
#include "game.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/imgui/android_hud.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "sim/session/sim_ui_marshal_port.h"

using namespace sdltiles_shared;

namespace
{

bool is_invlet_in_possession( const int key )
{
    if( !inv_chars.valid( key ) ) {
        return false;
    }
    Character &player_character = get_player_character();
    if( player_character.inventory_state().inv->invlet_to_position( key ) != INT_MIN ) {
        return true;
    }
    if( player_character.inventory_state().worn.item_worn_with_inv_let( key ) ) {
        return true;
    }
    const item_location wielded = player_character.get_wielded_item();
    return wielded && wielded->invlet == key;
}

void populate_quick_shortcuts( quick_shortcuts_t &qsl, const std::string &category,
                               const bool shortcut_right )
{
    if( category == "DEFAULTMODE" ) {
        const std::string default_gameplay_shortcuts =
            get_option<std::string>( "ANDROID_SHORTCUT_DEFAULTS" );
        for( const char c : default_gameplay_shortcuts ) {
            add_key_to_quick_shortcuts( c, category, true );
        }
        return;
    }
    if( !touch_input_context.get_registered_manual_keys().empty() ) {
        qsl.clear();
    }
    const std::vector<std::string> &registered_actions = touch_input_context.get_registered_actions();
    for( const std::string &action : registered_actions ) {
        if( !ignore_action_for_quick_shortcuts( action ) ) {
            add_best_key_for_action_to_quick_shortcuts( action, category, !shortcut_right );
        }
    }
    for( const auto &manual_key : touch_input_context.get_registered_manual_keys() ) {
        input_event event( manual_key.key, input_event_t::keyboard_char );
        add_quick_shortcut( qsl, event, !shortcut_right, true );
    }
}

std::string resolve_quick_shortcut_hint( const int key, const input_event &event,
        const input_context &hint_ctxt, const bool allow_inventory_lookup )
{
    std::string hint_text;
    if( allow_inventory_lookup && touch_input_context.get_category() == "INVENTORY" &&
        inv_chars.valid( key ) ) {
        Character &player_character = get_player_character();
        hint_text = player_character.inventory_state().inv->find_item(
                        player_character.inventory_state().inv->invlet_to_position(
                            key ) ).display_name();
        if( hint_text == "none" ) {
            if( const std::optional<const item *> it =
                    player_character.inventory_state().worn.item_worn_with_inv_let( key ) ) {
                hint_text = it.value()->display_name();
            }
        }
        if( hint_text == "none" ) {
            const item_location wielded = player_character.get_wielded_item();
            if( wielded && wielded->invlet == key ) {
                hint_text = wielded->display_name();
            }
        }
    } else {
        hint_text = hint_ctxt.get_action_name( hint_ctxt.input_to_action( event ) );
        if( allow_inventory_lookup && hint_text == "ERROR" ) {
            hint_text = touch_input_context.get_action_name_for_manual_key( key );
        }
    }
    if( hint_text == "ERROR" || hint_text == "none" ) {
        return std::string();
    }
    return hint_text;
}

void draw_quick_shortcut_item( const int i, const input_event &event, const bool hovered,
                               const bool shortcut_right, const float border,
                               const float width, const float height,
                               const input_context &hint_ctxt, const bool allow_inventory_lookup )
{
    std::string text = event.text;
    const int key = event.get_first_input();
    const float default_text_scale = std::floor( 0.75f * ( height / font->height ) );
    float text_scale = default_text_scale;
    if( text.empty() || text == " " ) {
        text = inp_mngr.get_keyname( key, event.type );
        text_scale = std::min( text_scale, 0.75f * ( width / ( font->width * utf8_width( text ) ) ) );
    }
    const bool check_hint = hovered &&
                            GetTicks() - finger_down_time > static_cast<uint32_t>(
                                get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    std::string hint_text = check_hint
                            ? resolve_quick_shortcut_hint( key, event, hint_ctxt, allow_inventory_lookup )
                            : std::string();
    const bool show_hint = !hint_text.empty();

    const int base_x = shortcut_right
                       ? WindowWidth - static_cast<int>( ( i + 1 ) * width + border )
                       : static_cast<int>( i * width + border );
    const int box_w = static_cast<int>( width - border * 2 );
    const int box_h = static_cast<int>( height );
    SDL_Rect rect{ base_x, static_cast<int>( WindowHeight - height ), box_w, box_h };
    SetRenderDrawColor( renderer, 0, 0, 0,
                        hovered ? 255 : static_cast<Uint8>( get_option<int>( "ANDROID_SHORTCUT_OPACITY_BG" ) * 0.01f *
                                255.0f ) );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    RenderFillRect( renderer, &rect );
    if( hovered ) {
        rect.y = static_cast<int>( WindowHeight - height * 2.2f );
        SetRenderDrawColor( renderer, 0, 0, 196, 255 );
        RenderFillRect( renderer, &rect );
        if( show_hint ) {
            SDL_Rect hint_bg{ 0, static_cast<int>( ( WindowHeight - height ) * 0.5f ),
                              static_cast<int>( WindowWidth ), box_h };
            SetRenderDrawColor( renderer, 0, 0, 0,
                                get_option<int>( "ANDROID_SHORTCUT_OPACITY_BG" ) * 0.01f * 255.0f );
            RenderFillRect( renderer, &hint_bg );
        }
    }
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
    RenderSetScale( renderer, text_scale, text_scale );
    const float label_px = font->width * utf8_width( text ) * text_scale * 0.5f;
    const int text_x = static_cast<int>( ( shortcut_right
                                           ? ( WindowWidth - ( i + 0.5f ) * width - label_px )
                                           : ( ( i + 0.5f ) * width - label_px ) ) / text_scale );
    const int text_y = static_cast<int>( ( WindowHeight - ( height + font->height * text_scale ) *
                                           0.5f ) /
                                         text_scale );
    font->OutputChar( renderer, text, point( text_x + 1, text_y + 1 ), 0,
                      get_option<int>( "ANDROID_SHORTCUT_OPACITY_SHADOW" ) * 0.01f );
    font->OutputChar( renderer, text, point( text_x, text_y ),
                      get_option<int>( "ANDROID_SHORTCUT_COLOR" ),
                      get_option<int>( "ANDROID_SHORTCUT_OPACITY_FG" ) * 0.01f );
    if( hovered ) {
        font->OutputChar( renderer, text, point( text_x, text_y - ( height * 1.2f / text_scale ) ),
                          get_option<int>( "ANDROID_SHORTCUT_COLOR" ) );
        if( show_hint ) {
            hint_text = remove_color_tags( text + " " + hint_text );
            const int hint_length = utf8_width( hint_text );
            float h_scale = default_text_scale;
            if( WindowWidth * 0.9f < font->width * h_scale * hint_length ) {
                h_scale *= ( WindowWidth * 0.9f ) / ( font->width * h_scale * hint_length );
            }
            RenderSetScale( renderer, h_scale, h_scale );
            const int hx = static_cast<int>( ( WindowWidth - ( font->width * hint_length * h_scale ) ) * 0.5f /
                                             h_scale );
            const int hy = static_cast<int>( ( WindowHeight - font->height * h_scale ) * 0.5f / h_scale );
            font->OutputChar( renderer, hint_text, point( hx + 1, hy + 1 ), 0,
                              get_option<int>( "ANDROID_SHORTCUT_OPACITY_SHADOW" ) * 0.01f );
            font->OutputChar( renderer, hint_text, point( hx, hy ),
                              get_option<int>( "ANDROID_SHORTCUT_COLOR" ),
                              get_option<int>( "ANDROID_SHORTCUT_OPACITY_FG" ) * 0.01f );
        }
    }
    RenderSetScale( renderer, 1.0f, 1.0f );
}

void handle_finger_swipe( const float delta_x, const float delta_y, const bool handle_diagonals )
{
    last_tap_time = 0;
    if( !handle_diagonals ) {
        if( delta_x >= 0 && delta_y >= 0 ) {
            last_input = input_event( delta_x > delta_y ? KEY_RIGHT : KEY_DOWN, input_event_t::keyboard_char );
        } else if( delta_x < 0 && delta_y >= 0 ) {
            last_input = input_event( -delta_x > delta_y ? KEY_LEFT : KEY_DOWN, input_event_t::keyboard_char );
        } else if( delta_x >= 0 && delta_y < 0 ) {
            last_input = input_event( delta_x > -delta_y ? KEY_RIGHT : KEY_UP, input_event_t::keyboard_char );
        } else {
            last_input = input_event( -delta_x > -delta_y ? KEY_LEFT : KEY_UP, input_event_t::keyboard_char );
        }
        return;
    }
    const float abs_x = std::abs( delta_x );
    const float abs_y = std::abs( delta_y );
    if( abs_y < abs_x * 0.5f ) {
        last_input = input_event( delta_x > 0 ? KEY_RIGHT : KEY_LEFT, input_event_t::keyboard_char );
    } else if( abs_y < abs_x * 2.0f ) {
        if( delta_x > 0 ) {
            last_input = input_event( delta_y < 0 ? JOY_LS_UP_RIGHT : JOY_LS_DOWN_RIGHT,
                                      input_event_t::gamepad );
        } else {
            last_input = input_event( delta_y < 0 ? JOY_LS_UP_LEFT : JOY_LS_DOWN_LEFT,
                                      input_event_t::gamepad );
        }
    } else {
        last_input = input_event( delta_y < 0 ? KEY_UP : KEY_DOWN, input_event_t::keyboard_char );
    }
}

void handle_finger_tap( const uint32_t ticks, const bool is_default_mode )
{
    const bool interrupting = is_default_mode &&
                              ( get_avatar().has_destination() || get_avatar().mind().activity );
    const int interrupt_key = interrupting ?
                              choose_best_key_for_action( "pause", "DEFAULTMODE" ) : -1;
    if( interrupt_key >= 0 ) {
        last_input = input_event( interrupt_key, input_event_t::keyboard_char );
        last_tap_time = 0;
        return;
    }
    const uint32_t initial_delay = static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) );
    if( ticks - finger_down_time >= initial_delay ) {
        if( is_default_mode ) {
            last_input = input_event( get_key_event_from_string( get_option<std::string>( "ANDROID_TAP_KEY" ) ),
                                      input_event_t::keyboard_char );
        }
    } else if( last_tap_time > 0 && ticks - last_tap_time < initial_delay ) {
        last_input = input_event( KEY_ESCAPE, input_event_t::keyboard_char );
        last_tap_time = 0;
    } else {
        last_tap_time = ticks;
    }
}

} // namespace

std::string get_quick_shortcut_name( const std::string &category )
{
    if( category == "DEFAULTMODE" && android_has_active_world() &&
        g->check_zone( zone_type_id( "NO_AUTO_PICKUP" ), get_player_character().pos_bub() ) &&
        get_option<bool>( "ANDROID_SHORTCUT_ZONE" ) ) {
        return "DEFAULTMODE____SHORTCUTS";
    }
    return category;
}

float android_get_display_density()
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jmethodID method_id = env->GetMethodID( clazz, "getDisplayDensity", "()F" );
    jfloat ans = env->CallFloatMethod( activity, method_id );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
    return ans;
}

void sdltiles_shared::get_quick_shortcut_dimensions_for_count(
    const std::size_t count, float &border, float &width, float &height )
{
    const float shortcut_dimensions_authored_density = 3.0f;
    float screen_density_scale = android_get_display_density() / shortcut_dimensions_authored_density;
    border = std::floor( screen_density_scale * get_option<int>( "ANDROID_SHORTCUT_BORDER" ) );
    width = std::floor( screen_density_scale * get_option<int>( "ANDROID_SHORTCUT_WIDTH_MAX" ) );
    float min_width = std::floor( screen_density_scale * std::min(
                                      get_option<int>( "ANDROID_SHORTCUT_WIDTH_MIN" ),
                                      get_option<int>( "ANDROID_SHORTCUT_WIDTH_MAX" ) ) );
    float usable_window_width = WindowWidth * get_option<int>( "ANDROID_SHORTCUT_SCREEN_PERCENTAGE" ) *
                                0.01f;
    if( count > 0 && width * count > usable_window_width ) {
        width *= usable_window_width / ( width * count );
        if( width < min_width ) {
            width = min_width;
        }
    }
    width = std::floor( width );
    height = std::floor( screen_density_scale * get_option<int>( "ANDROID_SHORTCUT_HEIGHT" ) );
}

void get_quick_shortcut_dimensions( quick_shortcuts_t &qsl, float &border, float &width,
                                    float &height )
{
    sdltiles_shared::get_quick_shortcut_dimensions_for_count( qsl.size(), border, width, height );
}

input_event *get_quick_shortcut_under_finger( bool down )
{
    if( !android_legacy_shortcuts_enabled() || !quick_shortcuts_enabled ||
        ( touch_input_context.get_category() == "DEFAULTMODE" && !android_has_active_world() ) ) {
        return NULL;
    }
    quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name(
                                 touch_input_context.get_category() )];
    float border = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    get_quick_shortcut_dimensions( qsl, border, width, height );
    const float finger_y = down ? finger_down_y : finger_curr_y;
    if( finger_y < WindowHeight - height ) {
        return NULL;
    }
    int i = 0;
    const bool shortcut_right = get_option<std::string>( "ANDROID_SHORTCUT_POSITION" ) == "right";
    const float finger_x = down ? finger_down_x : finger_curr_x;
    for( std::list<input_event>::iterator it = qsl.begin(); it != qsl.end(); ++it ) {
        if( ( i + 1 ) * width > WindowWidth * get_option<int>( "ANDROID_SHORTCUT_SCREEN_PERCENTAGE" ) *
            0.01f ) {
            continue;
        }
        i++;
        if( shortcut_right ? ( finger_x > WindowWidth - ( i * width ) ) : ( finger_x < i * width ) ) {
            return &( *it );
        }
    }
    return NULL;
}

bool ignore_action_for_quick_shortcuts( const std::string &action )
{
    return action == "UP" || action == "DOWN" || action == "LEFT" || action == "RIGHT"
           || action == "LEFTUP" || action == "LEFTDOWN" || action == "RIGHTUP"
           || action == "RIGHTDOWN" || action == "QUIT" || action == "CONFIRM"
           || action == "MOVE_SINGLE_ITEM" || action == "MOVE_ARMOR"
           || action == "ANY_INPUT" || action == "DELETE_TEMPLATE";
}

void add_quick_shortcut( quick_shortcuts_t &qsl, input_event &event, bool back,
                         bool reset_shortcut_last_used_action_counter )
{
    if( reset_shortcut_last_used_action_counter && g ) {
        event.shortcut_last_used_action_counter = g->get_user_action_counter();
    }
    if( back ) {
        qsl.push_back( event );
    } else {
        qsl.push_front( event );
    }
}

void reorder_quick_shortcut( quick_shortcuts_t &qsl, int key, bool back )
{
    for( const auto &event : qsl ) {
        if( event.get_first_input() == key ) {
            input_event event_copy = event;
            qsl.remove( event_copy );
            add_quick_shortcut( qsl, event_copy, back, false );
            break;
        }
    }
}

void reorder_quick_shortcuts( quick_shortcuts_t &qsl )
{
    if( get_option<std::string>( "ANDROID_SHORTCUT_POSITION" ) == "right" ) {
        reorder_quick_shortcut( qsl, KEY_PPAGE, false );
        reorder_quick_shortcut( qsl, KEY_NPAGE, false );
        reorder_quick_shortcut( qsl, KEY_BTAB, false );
        reorder_quick_shortcut( qsl, '\t', false );
        reorder_quick_shortcut( qsl, '<', false );
        reorder_quick_shortcut( qsl, '>', false );
        reorder_quick_shortcut( qsl, '?', false );
    } else {
        reorder_quick_shortcut( qsl, KEY_NPAGE, false );
        reorder_quick_shortcut( qsl, KEY_PPAGE, false );
        reorder_quick_shortcut( qsl, '\t', false );
        reorder_quick_shortcut( qsl, KEY_BTAB, false );
        reorder_quick_shortcut( qsl, '>', false );
        reorder_quick_shortcut( qsl, '<', false );
        reorder_quick_shortcut( qsl, '?', false );
    }
}

int choose_best_key_for_action( const std::string &action, const std::string &category )
{
    const std::vector<input_event> &events = inp_mngr.get_input_for_action( action, category );
    int best_key = -1;
    for( const auto &events_event : events ) {
        if( events_event.type == input_event_t::keyboard_char && events_event.sequence.size() == 1 ) {
            const bool is_ascii_char = isprint( events_event.sequence.front() ) &&
                                       events_event.sequence.front() < 0xFF;
            const bool is_best_ascii_char = best_key >= 0 && isprint( best_key ) && best_key < 0xFF;
            if( best_key < 0 || ( is_ascii_char && !is_best_ascii_char ) ) {
                best_key = events_event.sequence.front();
            }
        }
    }
    return best_key;
}

bool add_key_to_quick_shortcuts( int key, const std::string &category, bool back )
{
    if( key > 0 ) {
        quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name( category )];
        input_event event = input_event( key, input_event_t::keyboard_char );
        quick_shortcuts_t::iterator it = std::find( qsl.begin(), qsl.end(), event );
        if( it != qsl.end() ) {
            ( *it ).shortcut_last_used_action_counter = g->get_user_action_counter();
        } else {
            add_quick_shortcut( qsl, event, back, true );
            return true;
        }
    }
    return false;
}

bool add_best_key_for_action_to_quick_shortcuts( std::string action_str,
        const std::string &category, bool back )
{
    return add_key_to_quick_shortcuts( choose_best_key_for_action( action_str, category ),
                                       category, back );
}

bool add_best_key_for_action_to_quick_shortcuts( action_id action, const std::string &category,
        bool back )
{
    return add_best_key_for_action_to_quick_shortcuts( action_ident( action ), category, back );
}

void remove_action_from_quick_shortcuts( std::string action_str, const std::string &category )
{
    quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name( category )];
    for( const auto &event : inp_mngr.get_input_for_action( action_str, category ) ) {
        qsl.remove( event );
    }
}

void remove_action_from_quick_shortcuts( action_id action, const std::string &category )
{
    remove_action_from_quick_shortcuts( action_ident( action ), category );
}

bool remove_expired_actions_from_quick_shortcuts( const std::string &category )
{
    const int remove_turns = get_option<int>( "ANDROID_SHORTCUT_REMOVE_TURNS" );
    if( remove_turns <= 0 || category != "DEFAULTMODE" || !android_has_active_world() ) {
        return false;
    }
    bool ret = false;
    quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name( category )];
    quick_shortcuts_t::iterator it = qsl.begin();
    while( it != qsl.end() ) {
        if( g->get_user_action_counter() - ( *it ).shortcut_last_used_action_counter > remove_turns ) {
            it = qsl.erase( it );
            ret = true;
        } else {
            ++it;
        }
    }
    return ret;
}

void remove_stale_inventory_quick_shortcuts()
{
    if( !get_option<bool>( "ANDROID_INVENTORY_AUTOADD" ) ) {
        return;
    }
    quick_shortcuts_t &qsl = quick_shortcuts_map["INVENTORY"];
    quick_shortcuts_t::iterator it = qsl.begin();
    while( it != qsl.end() ) {
        const int key = ( *it ).get_first_input();
        if( inv_chars.valid( key ) && !is_invlet_in_possession( key ) ) {
            it = qsl.erase( it );
        } else {
            ++it;
        }
    }
}

void draw_terminal_size_preview()
{
    const bool preview_terminal_dirty = preview_terminal_width != get_option<int>( "TERMINAL_X" ) *
                                        fontwidth
                                        || preview_terminal_height != get_option<int>( "TERMINAL_Y" ) * fontheight;
    if( preview_terminal_dirty ||
        ( preview_terminal_change_time > 0 && GetTicks() - preview_terminal_change_time < 1000 ) ) {
        if( preview_terminal_dirty ) {
            preview_terminal_width = get_option<int>( "TERMINAL_X" ) * fontwidth;
            preview_terminal_height = get_option<int>( "TERMINAL_Y" ) * fontheight;
            preview_terminal_change_time = GetTicks();
        }
        SetRenderDrawColor( renderer, 255, 255, 255, 255 );
        SDL_Rect previewrect = get_android_render_rect( preview_terminal_width, preview_terminal_height );
        RenderDrawRect( renderer, &previewrect );
        SetRenderDrawColor( renderer, 0, 0, 0, 255 );
    }
}

namespace sdltiles_shared
{

void android_request_repaint()
{
    needupdate = true;
    ui_manager::redraw_invalidated();
}

void android_force_full_redraw()
{
    ui_manager::invalidate_all_ui_adaptors();
    ui_manager::redraw_invalidated();
    needupdate = true;
}

void android_service_display_refresh_requests()
{
    if( renderer_should_abort_frame() ) {
        return;
    }
    static uint32_t serviced_request_sequence = 0;
    static unsigned serviced_render_epoch = 0;
    const uint32_t requested_sequence =
        android_display_refresh_sequence.load( std::memory_order_acquire );
    const unsigned render_epoch =
        cata_cursesport::curses_render_epoch.load( std::memory_order_acquire );
    if( requested_sequence == serviced_request_sequence &&
        render_epoch == serviced_render_epoch ) {
        return;
    }
    serviced_request_sequence = requested_sequence;
    serviced_render_epoch = render_epoch;
    android_force_full_redraw();
    serviced_render_epoch = cata_cursesport::curses_render_epoch.load( std::memory_order_acquire );
}

bool android_keyboard_occludes_shortcuts()
{
    if( !IsTextInputActive( sdltiles_shared::window.get() ) ) {
        return false;
    }
    SDL_Rect frame;
    bool has_frame = false;
    bool visible = false;
    visible_frame_inbox.read_frame( frame, has_frame, visible );
    return has_frame ? ( visible && frame.h > 0 ) : true;
}

bool android_wants_text_input( input_context &ctx )
{
    return is_string_input( ctx ) || ctx.allow_text_entry
           || cataimgui::client::want_text_input();
}

void android_sync_touch_input_context()
{
    if( ccb::sim::session::has_active_sim_thread() &&
        !ccb::sim::session::is_in_sim_ui_sync_call() ) {
        return;
    }
    input_context *new_input_context = input_context::input_context_stack.back();
    if( !new_input_context ) {
        return;
    }
    const bool owner_changed = new_input_context != touch_input_context_owner;
    const bool category_changed = new_input_context->get_category() !=
                                  touch_input_context.get_category();
    const bool scene_changed = new_input_context->get_hud_scene_id() !=
                               touch_input_context.get_hud_scene_id();
    const bool same_default_gameplay_context =
        !category_changed && !scene_changed &&
        new_input_context->get_category() == "DEFAULTMODE" &&
        new_input_context->get_registered_manual_keys().empty() &&
        touch_input_context.get_registered_manual_keys().empty();
    const bool screen_changed =
        ( owner_changed || category_changed || scene_changed ) && !same_default_gameplay_context;
    if( screen_changed && touch_input_context.allow_text_entry &&
        !android_wants_text_input( *new_input_context ) &&
        IsTextInputActive( sdltiles_shared::window.get() ) &&
        get_option<bool>( "ANDROID_AUTO_KEYBOARD" ) ) {
        focus_aware_stop_text_input();
    }
    touch_input_context = *new_input_context;
    touch_input_context_owner = new_input_context;
    if( screen_changed ) {
        android_cancel_imgui_touch();
        last_tap_time = 0;
        android_imgui_touch_state.last_tap_was_imgui = false;
        android_force_full_redraw();
    }
}

bool pop_extra_button_input( input_event &event )
{
    std::scoped_lock lock( extra_button_input_mutex );
    if( extra_button_inputs.empty() ) {
        return false;
    }
    event = extra_button_inputs.front();
    extra_button_inputs.pop_front();
    return true;
}

} // namespace sdltiles_shared

static uint32_t android_virtual_joystick_show_delay( const uint32_t initial_delay )
{
    // Delay the virtual joystick (and ANDROID_HIDE_HOLDS shortcut hiding)
    // past the double-tap detection window so single/double taps do not flash
    // the joystick or hide the bottom shortcut bar.
    constexpr uint32_t kMinGraceMs = 80;
    constexpr uint32_t kMaxGraceMs = 200;
    const uint32_t grace_ms = std::clamp( initial_delay / 3, kMinGraceMs, kMaxGraceMs );
    return initial_delay + grace_ms;
}

void draw_quick_shortcuts()
{
    if( !android_legacy_shortcuts_enabled() || !quick_shortcuts_enabled ||
        android_keyboard_occludes_shortcuts() ||
        ( get_option<bool>( "ANDROID_HIDE_HOLDS" ) && !is_quick_shortcut_touch && finger_down_time > 0 &&
          GetTicks() - finger_down_time >= android_virtual_joystick_show_delay(
              static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) ) ) ) ) {
        return;
    }
    const bool shortcut_right = get_option<std::string>( "ANDROID_SHORTCUT_POSITION" ) == "right";
    if( ccb::sim::session::has_active_sim_thread() &&
        !ccb::sim::session::is_in_sim_ui_sync_call() ) {
        const android_shortcut_snapshot snap = android_top_level_state().snapshot_shortcuts();
        if( snap.shortcuts.empty() ) {
            return;
        }
        float border = 0.0f;
        float width = 0.0f;
        float height = 0.0f;
        get_quick_shortcut_dimensions_for_count( snap.shortcuts.size(), border, width, height );
        const float max_w = WindowWidth * get_option<int>( "ANDROID_SHORTCUT_SCREEN_PERCENTAGE" ) * 0.01f;
        const input_context &hint_ctxt = get_default_mode_input_context_for_mode(
                                             ccb::sim::session::is_top_level_driving_mode() );
        const int hovered_idx = is_quick_shortcut_touch
                                ? find_android_shortcut_index_at( snap, finger_curr_x, finger_curr_y,
                                        width, height, max_w, shortcut_right )
                                : -1;
        int i = 0;
        for( std::size_t idx = 0; idx < snap.shortcuts.size(); ++idx ) {
            if( ( i + 1 ) * width > max_w ) {
                continue;
            }
            draw_quick_shortcut_item( i, snap.shortcuts[idx], static_cast<int>( idx ) == hovered_idx,
                                      shortcut_right, border, width, height, hint_ctxt, false );
            if( ( ++i + 1 ) * width > WindowWidth ) {
                break;
            }
        }
        return;
    }

    android_sync_touch_input_context();
    std::string &category = touch_input_context.get_category();
    if( category == "DEFAULTMODE" && !android_has_active_world() ) {
        return;
    }
    const bool is_default_mode = category == "DEFAULTMODE";
    quick_shortcuts_t &qsl = quick_shortcuts_map[get_quick_shortcut_name( category )];
    if( qsl.empty() || !touch_input_context.get_registered_manual_keys().empty() ) {
        populate_quick_shortcuts( qsl, category, shortcut_right );
    }
    if( !is_default_mode ) {
        reorder_quick_shortcuts( qsl );
    }

    float border = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    get_quick_shortcut_dimensions( qsl, border, width, height );
    input_event *hovered_quick_shortcut = get_quick_shortcut_under_finger();
    int i = 0;
    for( const input_event &event : qsl ) {
        if( ( i + 1 ) * width > WindowWidth * get_option<int>( "ANDROID_SHORTCUT_SCREEN_PERCENTAGE" ) *
            0.01f ) {
            continue;
        }
        const bool hovered = is_quick_shortcut_touch && hovered_quick_shortcut == &event;
        draw_quick_shortcut_item( i, event, hovered, shortcut_right, border, width, height,
                                  touch_input_context, true );
        i++;
        if( ( i + 1 ) * width > WindowWidth ) {
            break;
        }
    }
}

void draw_virtual_joystick()
{
    const uint32_t show_delay = android_virtual_joystick_show_delay(
                                    static_cast<uint32_t>( get_option<int>( "ANDROID_INITIAL_DELAY" ) ) );
    if( !get_option<bool>( "ANDROID_SHOW_VIRTUAL_JOYSTICK" ) ||
        finger_down_time <= 0 ||
        GetTicks() - finger_down_time <= show_delay ||
        is_quick_shortcut_touch || is_two_finger_touch || is_three_finger_touch ) {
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

void update_finger_repeat_delay()
{
    const float delta_x = finger_curr_x - finger_down_x;
    const float delta_y = finger_curr_y - finger_down_y;
    const float dist = std::sqrt( delta_x * delta_x + delta_y * delta_y );
    const float longest_window_edge = std::max( WindowWidth, WindowHeight );
    const float t = clamp<float>( ( dist - ( get_option<float>( "ANDROID_DEADZONE_RANGE" ) *
                                    longest_window_edge ) ) /
                                  std::max( 0.01f, get_option<float>( "ANDROID_REPEAT_DELAY_RANGE" ) * longest_window_edge ),
                                  0.0f, 1.0f );
    const float repeat_delay_min = static_cast<float>( get_option<int>( "ANDROID_REPEAT_DELAY_MIN" ) );
    const float repeat_delay_max = static_cast<float>( get_option<int>( "ANDROID_REPEAT_DELAY_MAX" ) );
    finger_repeat_delay = lerp<float>( std::max( repeat_delay_min, repeat_delay_max ),
                                       std::min( repeat_delay_min, repeat_delay_max ),
                                       std::pow( t, get_option<float>( "ANDROID_SENSITIVITY_POWER" ) ) );
}

bool is_string_input( input_context &ctx )
{
    const std::string &category = ctx.get_category();
    return category == "STRING_INPUT" || category == "STRING_EDITOR" ||
           category == "HELP_KEYBINDINGS";
}

int get_key_event_from_string( const std::string &str )
{
    return parse_android_key_code( str );
}

void handle_finger_input( uint32_t ticks )
{
    const float delta_x = finger_curr_x - finger_down_x;
    const float delta_y = finger_curr_y - finger_down_y;
    const float dist = std::sqrt( delta_x * delta_x + delta_y * delta_y );
    const bool handle_diagonals = touch_input_context.is_action_registered( "LEFTUP" );
    const bool is_default_mode = touch_input_context.get_category() == "DEFAULTMODE" &&
                                 android_has_active_world();
    if( dist > get_option<float>( "ANDROID_DEADZONE_RANGE" ) * std::max( WindowWidth, WindowHeight ) ) {
        handle_finger_swipe( delta_x, delta_y, handle_diagonals );
    } else {
        handle_finger_tap( ticks, is_default_mode );
    }
    if( last_input.type != input_event_t::error ) {
        imclient->process_cata_input( last_input );
    }
}

bool android_is_hardware_keyboard_available()
{
    return SDL_HasKeyboard();
}

void android_vibrate()
{
    const int duration = get_option<int>( "ANDROID_VIBRATION" );
    if( duration > 0 ) {
        JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
        jobject activity = ( jobject )GetAndroidActivity();
        jclass clazz( env->GetObjectClass( activity ) );
        jmethodID method_id = env->GetMethodID( clazz, "vibrate", "(I)V" );
        env->CallVoidMethod( activity, method_id, duration );
        env->DeleteLocalRef( activity );
        env->DeleteLocalRef( clazz );
    }
}

#endif // TILES && __ANDROID__
