#include "legacy_frontends/input/input.h"

#include <locale>
#include <sstream>
#include <string>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/systems/input_enums.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"

static const std::string default_context_id( "default" );
static constexpr int char_key_beg = ' ';
static constexpr int char_key_end = '~';

static int str_to_int( const std::string &number )
{
    std::istringstream buffer( number );
    buffer.imbue( std::locale::classic() );
    int result;
    buffer >> result;
    return result;
}

static std::string int_to_str( int number )
{
    std::ostringstream buffer;
    buffer.imbue( std::locale::classic() );
    buffer << number;
    return buffer.str();
}

static std::string format_known_keyname( int ch, input_event_t inp_type,
        const std::string &raw_name, bool portable )
{
    if( inp_type == input_event_t::keyboard_char ) {
        if( IS_F_KEY( ch ) ) {
            return portable ? raw_name : string_format( pgettext( "function key name", "F%d" ),
                    F_KEY_NUM( ch ) );
        }
        if( IS_CTRL_CHAR( ch ) && !IS_NAMED_CTRL_CHAR( ch ) ) {
            return portable ? raw_name : string_format( pgettext( "control key name", "CTRL+%c" ), ch + 64 );
        }
        if( ch >= char_key_beg && ch <= char_key_end && ch != ' ' ) {
            return raw_name;
        }
    } else if( inp_type == input_event_t::keyboard_code ) {
        if( ch >= char_key_beg && ch < char_key_end && ch != ' ' ) {
            return raw_name;
        }
    }
    return portable ? raw_name : pgettext( "key name", raw_name.c_str() );
}

int input_manager::get_keycode( const input_event_t inp_type, const std::string &name ) const
{
    const t_name_to_key_map *map = nullptr;
    switch( inp_type ) {
        default:
            break;
        case input_event_t::keyboard_char:
            map = &keyboard_char_keyname_to_keycode;
            break;
        case input_event_t::keyboard_code:
            map = &keyboard_code_keyname_to_keycode;
            break;
        case input_event_t::gamepad:
            map = &gamepad_keyname_to_keycode;
            break;
        case input_event_t::mouse:
            map = &mouse_keyname_to_keycode;
            break;
    }
    if( map ) {
        const auto it = map->find( name );
        if( it != map->end() ) {
            return it->second;
        }
    }
    // Not found in map, try to parse as int
    if( name.compare( 0, 8, "UNKNOWN_" ) == 0 ) {
        return str_to_int( name.substr( 8 ) );
    }
    return 0;
}

std::string input_manager::get_keyname( int ch, input_event_t inp_type, bool portable ) const
{
    const t_key_to_name_map *map = nullptr;
    switch( inp_type ) {
        default:
            break;
        case input_event_t::keyboard_char:
            map = &keyboard_char_keycode_to_keyname;
            break;
        case input_event_t::keyboard_code:
            map = &keyboard_code_keycode_to_keyname;
            break;
        case input_event_t::gamepad:
            map = &gamepad_keycode_to_keyname;
            break;
        case input_event_t::mouse:
            map = &mouse_keycode_to_keyname;
            break;
    }
    if( map != nullptr ) {
        const auto it = map->find( ch );
        if( it != map->end() ) {
            return format_known_keyname( ch, inp_type, it->second, portable );
        }
    }
    return portable ? std::string( "UNKNOWN_" ) + int_to_str( ch )
           : string_format( _( "unknown key %ld" ), ch );
}

void input_manager::check_keybind( const std::string &category, const std::string &keybind,
                                   const std::string &context ) const
{
    if( action_contexts.find( category ) != action_contexts.end() ) {
        const t_actions &act_cat = action_contexts.at( category );
        if( act_cat.find( keybind ) == act_cat.end() ) {
            debugmsg( "Invalid keybind %s in valid category %s from %s", keybind, category, context );
        }
    } else {
        debugmsg( "Invalid keybind category %s for keybind %s from %s", category, keybind, context );
    }
}

const std::vector<input_event> &input_manager::get_input_for_action( const std::string
        &action_descriptor, const std::string &context, bool *overwrites_default )
{
    const action_attributes &attributes = get_action_attributes( action_descriptor, context,
        overwrites_default );
    return attributes.input_events;
}

int input_manager::get_first_char_for_action( const std::string &action_descriptor,
        const std::string &context )
{
    std::vector<input_event> input_events = get_input_for_action( action_descriptor, context );
    return input_events.empty() ? 0 : input_events[0].get_first_input();
}

const action_attributes &input_manager::get_action_attributes(
    const std::string &action_id,
    const std::string &context,
    bool *overwrites_default,
    bool use_basic_action_contexts )
{
    t_action_contexts &action_contexts_ref = use_basic_action_contexts
        ? basic_action_contexts
        : action_contexts;

    if( context != default_context_id ) {
        // Check if the action exists in the provided context
        const t_action_contexts::const_iterator action_context = action_contexts_ref.find( context );
        if( action_context != action_contexts_ref.end() ) {
            const t_actions::const_iterator action = action_context->second.find( action_id );
            if( action != action_context->second.end() ) {
                if( overwrites_default ) {
                    *overwrites_default = true;
                }

                return action->second;
            }
        }
    }

    // If not, we use the default binding.
    if( overwrites_default ) {
        *overwrites_default = false;
    }

    const t_action_contexts::const_iterator default_ctx_it =
        action_contexts_ref.find( default_context_id );
    if( default_ctx_it != action_contexts_ref.end() ) {
        const t_actions::const_iterator default_action = default_ctx_it->second.find( action_id );
        if( default_action != default_ctx_it->second.end() ) {
            return default_action->second;
        }
    }

    // A new action is created in the event that the requested action is
    // not in the keybindings configuration e.g. the entry is missing.
    action_attributes &created = action_contexts_ref[default_context_id][action_id];
    created.name = get_default_action_name( action_id );
    return created;
}

translation input_manager::get_default_action_name( const std::string &action_id ) const
{
    const t_action_contexts::const_iterator default_action_context = action_contexts.find(
            default_context_id );
    if( default_action_context == action_contexts.end() ) {
        return no_translation( action_id );
    }

    const t_actions::const_iterator default_action = default_action_context->second.find( action_id );
    if( default_action != default_action_context->second.end() ) {
        return default_action->second.name;
    } else {
        return no_translation( action_id );
    }
}

input_manager::t_input_event_list &input_manager::get_or_create_event_list(
    const std::string &action_descriptor, const std::string &context )
{
    // A new context is created in the event that the user creates a local
    // keymapping in a context that doesn't yet exist e.g. a context without
    // any pre-existing keybindings.
    t_actions &actions = action_contexts[context];

    // A new action is created in the event that the user creates a local
    // keymapping that masks a global one.
    if( actions.find( action_descriptor ) == actions.end() ) {
        action_attributes &attributes = actions[action_descriptor];
        attributes.name = get_default_action_name( action_descriptor );
        attributes.is_user_created = true;
    }

    return actions[action_descriptor].input_events;
}

bool input_manager::remove_input_for_action(
    const std::string &action_descriptor, const std::string &context )
{
    const t_action_contexts::iterator action_context = action_contexts.find( context );
    if( action_context == action_contexts.end() ) {
        return false;
    }
    t_actions &actions = action_context->second;
    t_actions::iterator action = actions.find( action_descriptor );
    if( action == actions.end() ) {
        return false;
    }
    if( action->second.is_user_created ) {
        // Since this is a user created hotkey, remove it so that the
        // user will fallback to the hotkey in the default context.
        actions.erase( action );
        return true;
    }
    // If a context no longer has any keybindings remaining for an action but
    // there's an attempt to remove bindings anyway, presumably the user wants
    // to fully remove the binding from that context.
    if( action->second.input_events.empty() ) {
        actions.erase( action );
        return true;
    }
    action->second.input_events.clear();
    return false;
}

void input_manager::add_input_for_action(
    const std::string &action_descriptor, const std::string &context, const input_event &event )
{
    t_input_event_list &events = get_or_create_event_list( action_descriptor, context );
    for( input_event &events_a : events ) {
        if( events_a == event ) {
            return;
        }
    }
    events.push_back( event );
}

int input_manager::get_previously_pressed_key() const
{
    return previously_pressed_key;
}

void input_manager::wait_for_any_key()
{
#if defined(__ANDROID__)
    input_context ctxt( "WAIT_FOR_ANY_KEY", keyboard_mode::keycode );
#endif
    while( true ) {
        const input_event evt = inp_mngr.get_input_event();
        switch( evt.type ) {
            case input_event_t::keyboard_char:
                if( !evt.sequence.empty() ) {
                    return;
                }
                break;
            case input_event_t::keyboard_code:
            // errors are accepted as well to avoid an infinite loop
            case input_event_t::error:
                return;
            default:
                break;
        }
    }
}

keyboard_mode input_manager::actual_keyboard_mode( const keyboard_mode preferred_keyboard_mode )
{
    switch( preferred_keyboard_mode ) {
        case keyboard_mode::keycode:
            return is_keycode_mode_supported() ? keyboard_mode::keycode : keyboard_mode::keychar;
        case keyboard_mode::keychar:
            return keyboard_mode::keychar;
    }
    return keyboard_mode::keychar;
}
