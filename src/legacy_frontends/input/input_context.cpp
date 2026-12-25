#include "legacy_frontends/input/input_context.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string_view>
#include <type_traits>
#include <utility>

#include "domains/game/action.h"
#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
#endif
#include "core/android_ui_mode.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "game.h"
#include "domains/systems/help.h"
#include "imgui/imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context_actions.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/render3d/render3d.h"
#include "legacy_frontends/sdl/sdltiles.h" // IWYU pragma: keep
#include "legacy_frontends/curses/cursesport.h" // IWYU pragma: keep
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_profile.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"

#include "legacy_frontends/input/input_context_internal.h"

using namespace ccb::legacy_frontends::input_detail;

namespace
{
template <class T1, class T2>
struct ContainsPredicate {
    const T1 &container;

    explicit ContainsPredicate( const T1 &container ) : container( container ) { }

    // Operator overload required to leverage std functional interface.
    bool operator()( T2 c ) {
        return std::find( container.begin(), container.end(), c ) != container.end();
    }
};
} // namespace

bool input_context::action_uses_input( const std::string &action_id,
                                       const input_event &event ) const
{
    const auto &events = inp_mngr.get_action_attributes( action_id, category ).input_events;
    return std::find( events.begin(), events.end(), event ) != events.end();
}

std::string input_context::get_conflicts(
    const input_event &event, const std::string &ignore_action ) const
{
    return enumerate_as_string( registered_actions.begin(), registered_actions.end(),
    [ this, &event, &ignore_action ]( const std::string & action ) {
        return action != ignore_action && action_uses_input( action, event )
               ? get_action_name( action ) : std::string();
    } );
}

void input_context::clear_conflicting_keybindings( const input_event &event,
        const std::string &ignore_action )
{
    // The default context is always included to cover cases where the same
    // keybinding exists for the same action in both the global and local
    // contexts.
    input_manager::t_actions &default_actions = inp_mngr.action_contexts[default_context_id];
    input_manager::t_actions &category_actions = inp_mngr.action_contexts[category];

    for( const std::string &registered_action : registered_actions ) {
        if( registered_action == ignore_action ) {
            continue;
        }
        input_manager::t_actions::iterator default_action = default_actions.find( registered_action );
        input_manager::t_actions::iterator category_action = category_actions.find( registered_action );
        if( default_action != default_actions.end() ) {
            std::vector<input_event> &events = default_action->second.input_events;
            events.erase( std::remove( events.begin(), events.end(), event ), events.end() );
        }
        if( category_action != category_actions.end() ) {
            std::vector<input_event> &events = category_action->second.input_events;
            events.erase( std::remove( events.begin(), events.end(), event ), events.end() );
        }
    }
}

static const std::string ANY_INPUT = "ANY_INPUT";
static const std::string HELP_KEYBINDINGS = "HELP_KEYBINDINGS";
static const std::string COORDINATE = "COORDINATE";
static const std::string TIMEOUT = "TIMEOUT";

const std::string &input_context::input_to_action( const input_event &inp ) const
{
    for( const std::string &elem : registered_actions ) {
        const std::string &action = elem;
        const std::vector<input_event> &check_inp = inp_mngr.get_input_for_action( action, category );

        // Does this action have our queried input event in its keybindings?
        for( const input_event &check_inp_i : check_inp ) {
            if( check_inp_i == inp ) {
                return action;
            }
        }
    }
    return CATA_ERROR;
}

input_context *input_context_stack_impl::reap()
{
    input_context *ret = nullptr;
    while( !stack.empty() ) {
        std::shared_ptr<input_context_handle> handle = stack.back().lock();
        if( handle ) {
            ret = handle->cxtx;
            break;
        }
        stack.pop_back();
    }
    return ret;
}

input_context *input_context_stack_impl::back()
{
    return reap();
}

void input_context_stack_impl::pop()
{
    if( reap() ) {
        stack.pop_back();
    }
}

void input_context_stack_impl::remove( const std::shared_ptr<input_context_handle> &context )
{
    stack.remove_if( [&]( const std::weak_ptr<input_context_handle> &entry ) {
        return entry.expired() || entry.lock() == context;
    } );
}

void input_context_stack_impl::push( std::shared_ptr<input_context_handle> const &context )
{
    reap();
    stack.push_back( context );
}

#if defined(__ANDROID__) || defined(TILES) || defined(IMTUI) || defined(HEADLESS)
    input_context_stack_impl input_context::input_context_stack;
#endif

#if defined(__ANDROID__)
void input_context::register_manual_key( manual_key mk )
{
    // Prevent duplicates
    for( const manual_key &manual_key : registered_manual_keys )
        if( manual_key.key == mk.key ) {
            return;
        }

    registered_manual_keys.push_back( mk );
}

void input_context::register_manual_key( int key, const std::string text )
{
    // Prevent duplicates
    for( const manual_key &manual_key : registered_manual_keys )
        if( manual_key.key == key ) {
            return;
        }

    registered_manual_keys.push_back( manual_key( key, text ) );
}
#endif

void input_context::register_action( const std::string &action_descriptor )
{
    register_action( action_descriptor, translation() );
}

void input_context::register_action( const std::string &action_descriptor,
                                     const translation &name )
{
    if( action_descriptor == "ANY_INPUT" ) {
        registered_any_input = true;
    } else if( action_descriptor == "COORDINATE" ) {
        handling_coordinate_input = true;
    }

    if( std::find( registered_actions.begin(), registered_actions.end(),
                   action_descriptor ) == registered_actions.end() ) {
        registered_actions.push_back( action_descriptor );
    }
    if( !name.empty() ) {
        action_name_overrides[action_descriptor] = name;
    }
}

std::vector<input_event> input_context::keys_bound_to( const std::string &action_descriptor,
        const int maximum_modifier_count,
        const bool restrict_to_printable,
        const bool restrict_to_keyboard ) const
{
    std::vector<input_event> result;
    const std::vector<input_event> &events = inp_mngr.get_input_for_action( action_descriptor,
            category );
    for( const input_event &events_event : events ) {
        // Ignore non-keyboard input
        if( ( !restrict_to_keyboard || ( events_event.type == input_event_t::keyboard_char
                                         || events_event.type == input_event_t::keyboard_code ) )
            && is_event_type_enabled( events_event.type )
            && events_event.sequence.size() == 1
            && ( maximum_modifier_count < 0
                 || events_event.modifiers.size() <= static_cast<size_t>( maximum_modifier_count ) ) ) {
            if( !restrict_to_printable || ( events_event.sequence.front() < 0xFF &&
                                            events_event.sequence.front() != ' ' &&
                                            isprint( events_event.sequence.front() ) ) ) {
                result.emplace_back( events_event );
            }
        }
    }
    return result;
}

std::string input_context::get_available_single_char_hotkeys( std::string requested_keys )
{
    for( const auto &registered_action : registered_actions ) {

        const std::vector<input_event> &events = inp_mngr.get_input_for_action( registered_action,
                category );
        for( const input_event &events_event : events ) {
            // Only consider keyboard events without modifiers
            if( events_event.type == input_event_t::keyboard_char && events_event.modifiers.empty() ) {
                requested_keys.erase( std::remove_if( requested_keys.begin(), requested_keys.end(),
                                                      ContainsPredicate<std::vector<int>, char>(
                                                              events_event.sequence ) ),
                                      requested_keys.end() );
            }
        }
    }

    return requested_keys;
}

bool input_context::disallow_lower_case_or_non_modified_letters( const input_event &evt )
{
    const int ch = evt.get_first_input();
    switch( evt.type ) {
        case input_event_t::keyboard_char:
            // std::lower from <cctype> is undefined outside unsigned char range
            // and std::lower from <locale> may throw bad_cast for some locales
            return ch < 'a' || ch > 'z';
        case input_event_t::keyboard_code:
            return !( evt.modifiers.empty() && ( ( ch >= 'a' && ch <= 'z' ) || ( ch >= 'A' && ch <= 'Z' ) ) );
        default:
            return true;
    }
}

bool input_context::allow_all_keys( const input_event & )
{
    return true;
}

std::string input_context::get_desc( const std::string &action_descriptor,
                                     const unsigned int max_limit,
                                     const input_context::input_event_filter &evt_filter ) const
{
    if( action_descriptor == "ANY_INPUT" ) {
        return "(*)"; // * for wildcard
    }

    bool is_local = false;
    const std::vector<input_event> &events = inp_mngr.get_input_for_action( action_descriptor,
            category, &is_local );

    if( events.empty() ) {
        if( is_local ) {
            bool global_empty = inp_mngr.get_input_for_action( action_descriptor ).empty();
            return global_empty ? _( "Unbound locally!" ) : _( "Unbound locally!  Underlying global." );
        } else {
            return _( "Unbound globally!" );
        }
    }

    std::vector<input_event> inputs_to_show;
    for( const input_event &event : events ) {
        if( is_event_type_enabled( event.type ) && evt_filter( event ) ) {
            inputs_to_show.push_back( event );
        }

        if( max_limit > 0 && inputs_to_show.size() == max_limit ) {
            break;
        }
    }

    if( inputs_to_show.empty() ) {
        return pgettext( "keybinding", "None applicable" );
    }

    const std::string separator = inputs_to_show.size() > 2 ? _( ", or " ) : _( " or " );
    std::string rval;
    for( size_t i = 0; i < inputs_to_show.size(); ++i ) {
        rval += inputs_to_show[i].long_description();

        // We're generating a list separated by "," and "or"
        if( i + 2 == inputs_to_show.size() ) {
            rval += separator;
        } else if( i + 1 < inputs_to_show.size() ) {
            rval += ", ";
        }
    }
    return rval;
}


std::string input_context::get_button_text( const std::string &action_descriptor ) const
{
    std::string action_name = get_action_name( action_descriptor );
    if( action_name.empty() ) {
        action_name = action_descriptor;
    }
    return get_button_text( action_descriptor, action_name );
}

std::string input_context::get_button_text( const std::string &action_descriptor,
        const std::string &action_text ) const
{
    if( action_descriptor == "ANY_INPUT" ) {
        return ""; // what sort of crazy button would this be?
    }

    bool is_local = false;
    const std::vector<input_event> &events = inp_mngr.get_input_for_action( action_descriptor,
            category, &is_local );
    if( events.empty() ) {
        return action_text;
    }

    std::vector<input_event> inputs_to_show;
    for( const input_event &event : events ) {
        if( is_event_type_enabled( event.type ) ) {
            inputs_to_show.push_back( event );
        }
    }

    if( inputs_to_show.empty() ) {
        return action_text;
    } else {
        return string_format( "[%s] %s", inputs_to_show[0].long_description(), action_text );
    }
}


namespace
{

std::optional<std::string> find_inline_desc_replacement(
    const input_context &self, const std::vector<input_event> &events,
    const input_context::input_event_filter &evt_filter,
    const std::string &text, const translation &inline_fmt, bool &any_enabled )
{
    any_enabled = false;
    for( const input_event &evt : events ) {
        if( !self.is_event_type_enabled( evt.type ) || !evt_filter( evt ) ) {
            continue;
        }
        any_enabled = true;
        if( ( evt.type == input_event_t::keyboard_char || evt.type == input_event_t::keyboard_code ) &&
            evt.modifiers.empty() && evt.sequence.size() == 1 ) {
            const int ch = evt.get_first_input();
            if( ch > ' ' && ch <= '~' ) {
                const std::string key = utf32_to_utf8( ch );
                const int pos = ci_find_substr( text, key );
                if( pos >= 0 ) {
                    return string_format( inline_fmt.translated(), text.substr( 0, pos ),
                                          key, text.substr( pos + key.size() ) );
                }
            }
        }
    }
    return std::nullopt;
}

} // namespace

std::string input_context::get_desc(
    const std::string &action_descriptor,
    const std::string &text,
    const input_context::input_event_filter &evt_filter,
    const translation &inline_fmt,
    const translation &separate_fmt ) const
{
    if( action_descriptor == "ANY_INPUT" ) {
        //~ keybinding description for anykey
        return string_format( separate_fmt.translated(), pgettext( "keybinding", "any" ), text );
    }
    const auto &events = inp_mngr.get_input_for_action( action_descriptor, category );
    bool any_enabled = false;
    if( const std::optional<std::string> match = find_inline_desc_replacement(
                *this, events, evt_filter, text, inline_fmt, any_enabled ) ) {
        return *match;
    }
    if( !any_enabled ) {
        //~ keybinding description for unbound or non-applicable keys
        return string_format( separate_fmt.translated(), pgettext( "keybinding", "n/a" ), text );
    }
    return string_format( separate_fmt.translated(), get_desc( action_descriptor, 1, evt_filter ),
                          text );
}

std::string input_context::get_desc(
    const std::string &action_descriptor,
    const std::string &text,
    const input_event_filter &evt_filter ) const
{

    // Keybinding tips
    static const translation inline_fmt = to_translation(
            //~ %1$s: action description text before key,
            //~ %2$s: key description,
            //~ %3$s: action description text after key.
            "keybinding", "%1$s[<color_light_green>%2$s</color>]%3$s" );
    static const translation separate_fmt = to_translation(
            // \u00A0 is the non-breaking space
            //~ %1$s: key description,
            //~ %2$s: action description.
            "keybinding", "[<color_light_green>%1$s</color>]\u00A0%2$s" );

    return get_desc( action_descriptor, text, evt_filter, inline_fmt,
                     separate_fmt );
}

std::string input_context::describe_key_and_name( const std::string &action_descriptor,
        const input_context::input_event_filter &evt_filter ) const
{
    return get_desc( action_descriptor, get_action_name( action_descriptor ), evt_filter );
}

const std::string &input_context::handle_input()
{
    return handle_input( timeout );
}

void input_context::publish_named_actions_if_needed() const
{
    const bool publish_named_actions =
        android_ui_mode::is_new_ui_build() || cata::lua_platform::is_enabled();
    if( !publish_named_actions ) {
        return;
    }
    const int label_revision = detail::get_current_language_version();
    // Most contexts override only a handful of names.  Fingerprinting those
    // translated labels is much cheaper than rebuilding every action
    // descriptor, and keeps the cache independent of input_context's ABI.
    std::uint64_t catalog_token = 1469598103934665603ULL;
    const auto append_catalog_token = [&catalog_token]( const std::string_view value ) {
        for( const unsigned char byte : value ) {
            catalog_token ^= byte;
            catalog_token *= 1099511628211ULL;
        }
        catalog_token ^= 0xFFU;
        catalog_token *= 1099511628211ULL;
    };
    for( const auto &entry : action_name_overrides ) {
        append_catalog_token( entry.first );
        append_catalog_token( entry.second.translated() );
    }
    if( cata::input_context_actions::needs_publish(
            category, hud_scene_id, hud_scene_title, registered_actions,
            catalog_token, label_revision ) ) {
        std::vector<cata::input_context_actions::action_descriptor> context_actions;
        context_actions.reserve( registered_actions.size() );
        for( const std::string &action : registered_actions ) {
            context_actions.push_back( { action, get_action_name( action ), {}, false, false } );
        }
        cata::input_context_actions::publish(
            category, hud_scene_id, hud_scene_title, context_actions,
            catalog_token, label_revision );
    }
}

const std::string &input_context::handle_input( const int timeout )
{
    // Persistent contexts may have been constructed before another page's context.
    // Publish the context actually receiving input while SDL pumps and redraws.
    scoped_activation active_context( *this );
    const int old_timeout = inp_mngr.get_timeout();
    if( timeout >= 0 ) {
        inp_mngr.set_timeout( timeout );
    }
    next_action.type = input_event_t::error;
    const std::string *result = &CATA_ERROR;
    const bool publish_named_actions =
        android_ui_mode::is_new_ui_build() || cata::lua_platform::is_enabled();
    if( publish_named_actions ) {
        publish_named_actions_if_needed();
        if( cata::input_context_actions::consume( registered_actions, context_direct_action ) ) {
            inp_mngr.set_timeout( old_timeout );
            return context_direct_action;
        }
    }
    while( true ) {

        next_action = inp_mngr.get_input_event( preferred_keyboard_mode );
        // A platform HUD tap can arrive while the backend is polling input.
        // Prefer it over the event that woke this loop without manufacturing a
        // keyboard event.
        if( publish_named_actions &&
            cata::input_context_actions::consume( registered_actions, context_direct_action ) ) {
            result = &context_direct_action;
            break;
        }
        if( next_action.type == input_event_t::timeout ) {
            result = &TIMEOUT;
            break;
        }

        const std::string &action = input_to_action( next_action );

        //Special global key to toggle language to english and back
        if( action == "toggle_language_to_en" ) {
            g->toggle_language_to_en();
            ui_manager::invalidate_all_ui_adaptors();
            ui_manager::redraw_invalidated();
        }

        // Special help action
        if( action == "HELP_KEYBINDINGS" ) {
            inp_mngr.reset_timeout();
            display_menu();
            inp_mngr.set_timeout( timeout );
            result = &HELP_KEYBINDINGS;
            break;
        }

        if( next_action.type == input_event_t::mouse
            && !handling_coordinate_input && action == CATA_ERROR ) {
            continue; // Ignore mouse movement.
        }
        coordinate_input_received = true;
        coordinate = next_action.mouse_pos;

        if( action != CATA_ERROR ) {
            result = &action;
            break;
        }

        // If we registered to receive any input, return ANY_INPUT
        // to signify that an unregistered key was pressed.
        if( registered_any_input ) {
            result = &ANY_INPUT;
            break;
        }

        // If it's an invalid key, just keep looping until the user
        // enters something proper.
    }
    inp_mngr.set_timeout( old_timeout );
    return *result;
}

void input_context::register_directions()
{
    register_cardinal();
    register_action( "LEFTUP" );
    register_action( "LEFTDOWN" );
    register_action( "RIGHTUP" );
    register_action( "RIGHTDOWN" );
}

void input_context::register_updown()
{
    register_action( "UP" );
    register_action( "DOWN" );
}

void input_context::register_leftright()
{
    register_action( "LEFT" );
    register_action( "RIGHT" );
}

void input_context::register_cardinal()
{
    register_updown();
    register_leftright();
}

void input_context::register_navigate_ui_list()
{
    register_action( "UP", to_translation( "Move cursor up" ) );
    register_action( "DOWN", to_translation( "Move cursor down" ) );
    register_action( "SCROLL_UP", to_translation( "Move cursor up" ) );
    register_action( "SCROLL_DOWN", to_translation( "Move cursor down" ) );
    register_action( "PAGE_UP", to_translation( "Fast scroll up" ) );
    register_action( "PAGE_DOWN", to_translation( "Fast scroll down" ) );
    register_action( "HOME", to_translation( "Scroll to top" ) );
    register_action( "END", to_translation( "Scroll to bottom" ) );
}

// rotate a delta direction clockwise
// dx and dy are -1, 0, or +1. Rotate the indicated direction 1/8 turn clockwise.
static void rotate_direction_cw( int &dx, int &dy )
{
    // convert to
    // 0 1 2
    // 3 4 5
    // 6 7 8
    int dir_num = ( dy + 1 ) * 3 + dx + 1;
    // rotate to
    // 1 2 5
    // 0 4 8
    // 3 6 7
    static const std::array<int, 9> rotate_direction_vec = {{ 1, 2, 5, 0, 4, 8, 3, 6, 7 }};
    dir_num = rotate_direction_vec[dir_num];
    // convert back to -1,0,+1
    dx = dir_num % 3 - 1;
    dy = dir_num / 3 - 1;
}

// This templating ensures that only coord_point with origin::relative is accepted.
// See src/coords_fwd.h and src/coordinates.h
template<typename Point, coords::scale Scale>
static std::optional<coords::coord_point<Point, coords::origin::relative, Scale>>
        get_direction( const std::string &action, bool iso_mode )
{
    using CoordPoint = coords::coord_point<Point, coords::origin::relative, Scale>;
    CoordPoint p;
    if( action == "UP" ) {
        p = CoordPoint::north;
    } else if( action == "DOWN" ) {
        p = CoordPoint::south;
    } else if( action == "LEFT" ) {
        p = CoordPoint::west;
    } else if( action == "RIGHT" ) {
        p = CoordPoint::east;
    } else if( action == "LEFTUP" ) {
        p = CoordPoint::north_west;
    } else if( action == "RIGHTUP" ) {
        p = CoordPoint::north_east;
    } else if( action == "LEFTDOWN" ) {
        p = CoordPoint::south_west;
    } else if( action == "RIGHTDOWN" ) {
        p = CoordPoint::south_east;
    } else {
        return std::nullopt;
    }
#if defined(TILES)
    // 3D: direction prompts follow the camera's screen frame, matching the
    // movement keys; the camera transform replaces the isometric 45-degree
    // step rather than stacking on it
    if( iso_mode && render3d::camera_screen_to_map_delta( p.x(), p.y() ) ) {
        return p;
    }
#endif
    if( iso_mode && g->is_tileset_isometric() ) {
        rotate_direction_cw( p.x(), p.y() );
    }
    return p;
}

std::optional<tripoint_rel_ms> input_context::get_direction_rel_ms( const std::string &action )
const
{
    return get_direction<tripoint, coords::ms>( action, iso_mode );
}

std::optional<tripoint_rel_omt> input_context::get_direction_rel_omt( const std::string &action )
const
{
    return get_direction<tripoint, coords::omt>( action, iso_mode );
}
