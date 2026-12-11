#include "legacy_frontends/input/input.h"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <functional>
#include <locale>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>

#include "domains/game/action.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/input_enums.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/input/input_context.h" // IWYU pragma: keep
#include "legacy_frontends/sdl/sdltiles.h" // IWYU pragma: keep

static const std::string default_context_id( "default" );

bool is_mouse_enabled()
{
#if defined(_WIN32) && !defined(TILES)
    return false;
#else
    return true;
#endif
}

bool is_keycode_mode_supported()
{
#if defined(TILES) && !defined(__ANDROID__) && !(defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE == 1)
    return keycode_mode;
#else
    return false;
#endif
}

//helper function for those have problem inputting certain characters.
std::string get_input_string_from_file( const std::string &fname )
{
    std::string ret;
    read_from_file_optional( fname, [&ret]( std::istream & fin ) {
        getline( fin, ret );
        //remove utf8 bmm
        if( !ret.empty() && static_cast<unsigned char>( ret[0] ) == 0xef ) {
            ret.erase( 0, 3 );
        }
        while( !ret.empty() && ( ret.back() == '\r' || ret.back() == '\n' ) ) {
            ret.erase( ret.size() - 1, 1 );
        }
    } );
    return ret;
}

input_event::input_event( const std::set<keymod_t> &mod, const int s, const input_event_t t )
    : type( t ), modifiers( mod ), edit_refresh( false )
{
    sequence.emplace_back( s );
#if defined(__ANDROID__)
    shortcut_last_used_action_counter = 0;
#endif
}

int input_event::get_first_input() const
{
    if( sequence.empty() ) {
        return UNKNOWN_UNICODE;
    }
    return sequence[0];
}

bool input_event::operator!=( const input_event &other ) const
{
    return !operator==( other );
}

static const std::vector<std::pair<keymod_t, translation>> keymod_long_desc = {
    { keymod_t::ctrl,  to_translation( "key modifier", "CTRL-" ) },
    { keymod_t::alt,   to_translation( "key modifier", "ALT-" ) },
    { keymod_t::shift, to_translation( "key modifier", "SHIFT-" ) },
};

std::string input_event::long_description() const
{
    std::string rval;
    for( const auto &v : keymod_long_desc ) {
        if( modifiers.count( v.first ) ) {
            rval += v.second.translated();
        }
    }
    for( const int code : sequence ) {
        rval += inp_mngr.get_keyname( code, type );
    }
    return rval;
}

static const std::vector<std::pair<keymod_t, std::string>> keymod_short_desc = {
    { keymod_t::ctrl,  "^" },
    { keymod_t::alt,   "\u2325" }, // option key
    { keymod_t::shift, "\u21E7" }, // upwards white arrow
};

std::string input_event::short_description() const
{
    std::string rval;
    for( const auto &v : keymod_short_desc ) {
        if( modifiers.count( v.first ) ) {
            rval += v.second;
        }
    }
    for( const int code : sequence ) {
        rval += inp_mngr.get_keyname( code, type );
    }
    return rval;
}

bool input_event::compare_type_mod_code( const input_event &lhs, const input_event &rhs )
{
    return std::tie( lhs.type, lhs.modifiers, lhs.sequence )
           < std::tie( rhs.type, rhs.modifiers, rhs.sequence );
}

input_manager inp_mngr;

void input_manager::init()
{
    std::map<char, action_id> keymap;
    std::string keymap_file_loaded_from;
    std::set<action_id> unbound_keymap;
    load_keyboard_settings( keymap, keymap_file_loaded_from, unbound_keymap );
    init_keycode_mapping();
    reset_timeout();

    try {
        load( PATH_INFO::keybindings(), false );
    } catch( const JsonError &err ) {
        throw std::runtime_error( err.what() );
    }
    try {
        load( PATH_INFO::keybindings_vehicle(), false );
    } catch( const JsonError &err ) {
        throw std::runtime_error( err.what() );
    }
    basic_action_contexts = action_contexts;
    try {
        load( PATH_INFO::user_keybindings(), true );
    } catch( const JsonError &err ) {
        throw std::runtime_error( err.what() );
    }

    if( keymap_file_loaded_from.empty() || ( keymap.empty() && unbound_keymap.empty() ) ) {
        return;
    }
    t_actions &actions = action_contexts["DEFAULTMODE"];
    std::set<action_id> touched;
    for( const std::pair<const char, action_id> &a : keymap ) {
        const std::string action_id = action_ident( a.second );
        std::string context = "DEFAULTMODE";
        if( action_contexts[default_context_id].count( action_id ) > 0 ) {
            context = default_context_id;
        } else if( touched.count( a.second ) == 0 ) {
            action_contexts[action_id].clear();
            touched.insert( a.second );
        }
        add_input_for_action( action_id, context, input_event( a.first, input_event_t::keyboard_char ) );
    }
    for( const action_id &elem : unbound_keymap ) {
        actions[action_ident( elem )].input_events.clear();
    }
    try {
        save();
    } catch( std::exception &err ) {
        debugmsg( "Could not write imported keybindings: %s", err.what() );
        return;
    }
    if( !keymap_file_loaded_from.empty() ) {
        remove_file( keymap_file_loaded_from );
    }
}

namespace
{

constexpr int current_keybinding_version = 2;

std::vector<input_event> create_keybinding_events_for_method( const JsonObject &keybinding )
{
    const std::string input_method = keybinding.get_string( "input_method" );
    std::vector<input_event> new_events( 1 );
    if( input_method == "keyboard_any" ) {
        new_events.resize( 2 );
        new_events[0].type = input_event_t::keyboard_char;
        new_events[1].type = input_event_t::keyboard_code;
    } else if( input_method == "keyboard_char" || input_method == "keyboard" ) {
        new_events[0].type = input_event_t::keyboard_char;
    } else if( input_method == "keyboard_code" ) {
        new_events[0].type = input_event_t::keyboard_code;
    } else if( input_method == "gamepad" ) {
        new_events[0].type = input_event_t::gamepad;
    } else if( input_method == "mouse" ) {
        new_events[0].type = input_event_t::mouse;
    } else {
        keybinding.throw_error_at( "input_method", "unknown input_method" );
    }
    return new_events;
}

void parse_keybinding_modifiers( const JsonObject &keybinding, std::vector<input_event> &new_events )
{
    if( !keybinding.has_member( "mod" ) ) {
        return;
    }
    for( const JsonValue val : keybinding.get_array( "mod" ) ) {
        const std::string str = val;
        keymod_t mod = keymod_t::ctrl;
        if( str == "ctrl" ) {
            mod = keymod_t::ctrl;
        } else if( str == "alt" ) {
            mod = keymod_t::alt;
        } else if( str == "shift" ) {
            mod = keymod_t::shift;
        } else {
            val.throw_error( "unknown modifier name" );
        }
        for( input_event &new_event : new_events ) {
            new_event.modifiers.emplace( mod );
        }
    }
}

void parse_keybinding_keys( const input_manager &mgr, const JsonObject &keybinding,
                            std::vector<input_event> &new_events )
{
    if( keybinding.has_array( "key" ) ) {
        for( const std::string line : keybinding.get_array( "key" ) ) {
            for( input_event &new_event : new_events ) {
                new_event.sequence.push_back( mgr.get_keycode( new_event.type, line ) );
            }
        }
        return;
    }
    for( input_event &new_event : new_events ) {
        new_event.sequence.push_back(
            mgr.get_keycode( new_event.type, keybinding.get_string( "key" ) ) );
    }
}

void upgrade_v1_return_events( const std::vector<input_event> &new_events,
                               input_manager::t_input_event_list &events )
{
    for( const input_event &evt : new_events ) {
        if( evt.type != input_event_t::keyboard_char ) {
            continue;
        }
        input_event new_evt = evt;
        bool has_return = false;
        for( int &key : new_evt.sequence ) {
            if( key == '\n' ) {
                key = KEY_ENTER;
                has_return = true;
            }
        }
        if( has_return && std::find( events.begin(), events.end(), new_evt ) == events.end() ) {
            events.emplace_back( new_evt );
        }
    }
}

void append_split_shift_down_event( const input_event &evt,
                                  input_manager::t_input_event_list &repaired )
{
    for( const int key : evt.sequence ) {
        if( key == 0 ) {
            continue;
        }
        input_event replacement = evt;
        replacement.sequence = { key };
        if( std::find( repaired.begin(), repaired.end(), replacement ) == repaired.end() ) {
            repaired.push_back( replacement );
        }
    }
}

void repair_vehicle_shift_down_events( input_manager::t_input_event_list &events )
{
    input_manager::t_input_event_list repaired;
    for( const input_event &evt : events ) {
        // The original default accidentally joined two alternative keys into a sequence.
        const bool is_legacy_joined =
            evt.modifiers.empty() && evt.sequence.size() == 2 && evt.sequence[0] == '-' &&
            ( ( evt.type == input_event_t::keyboard_char && evt.sequence[1] == 0 ) ||
              ( evt.type == input_event_t::keyboard_code && evt.sequence[1] == keycode::kp_minus ) );
        if( is_legacy_joined ) {
            append_split_shift_down_event( evt, repaired );
        } else if( std::find( repaired.begin(), repaired.end(), evt ) == repaired.end() ) {
            repaired.push_back( evt );
        }
    }
    events = std::move( repaired );
}

void write_keybinding_modifiers( JsonOut &jsout, const std::set<keymod_t> &modifiers )
{
    if( modifiers.empty() ) {
        return;
    }
    jsout.member( "mod" );
    jsout.start_array();
    for( const keymod_t mod : modifiers ) {
        if( mod == keymod_t::ctrl ) {
            jsout.write( "ctrl" );
        } else if( mod == keymod_t::alt ) {
            jsout.write( "alt" );
        } else if( mod == keymod_t::shift ) {
            jsout.write( "shift" );
        } else {
            throw std::runtime_error( "unknown keymod_t" );
        }
    }
    jsout.end_array();
}

void write_keybinding_event( const input_manager &mgr, JsonOut &jsout, const input_event &event )
{
    jsout.start_object();
    if( event.type == input_event_t::keyboard_char ) {
        jsout.member( "input_method", "keyboard_char" );
    } else if( event.type == input_event_t::keyboard_code ) {
        jsout.member( "input_method", "keyboard_code" );
    } else if( event.type == input_event_t::gamepad ) {
        jsout.member( "input_method", "gamepad" );
    } else if( event.type == input_event_t::mouse ) {
        jsout.member( "input_method", "mouse" );
    } else {
        throw std::runtime_error( "unknown input_event_t" );
    }
    write_keybinding_modifiers( jsout, event.modifiers );
    jsout.member( "key" );
    jsout.start_array();
    for( const int seq_code : event.sequence ) {
        jsout.write( mgr.get_keyname( seq_code, event.type, true ) );
    }
    jsout.end_array();
    jsout.end_object();
}

} // namespace

void input_manager::load( const cata_path &file_name, bool is_user_preferences )
{
    std::optional<JsonValue> jsin_opt = json_loader::from_path_opt( file_name );
    if( !jsin_opt.has_value() ) {
        if( action_contexts.empty() ) {
            throw std::runtime_error( std::string( "Could not read " ) + file_name.generic_u8string() );
        }
        return;
    }

    JsonArray actions_json = *jsin_opt;
    for( JsonObject action : actions_json ) {
        const int version = is_user_preferences ? action.get_int( "version", 0 ) : current_keybinding_version;
        const std::string type = action.get_string( "type", "keybinding" );
        if( type != "keybinding" ) {
            debugmsg( "Only objects of type 'keybinding' (not %s) should appear in the "
                      "keybindings file '%s'", type, file_name.generic_u8string() );
            continue;
        }

        const std::string action_id = action.get_string( "id" );
        const std::string context = action.get_string( "category", default_context_id );
        t_actions &actions = action_contexts[context];
        if( action.has_member( "name" ) ) {
            action.read( "name", actions[action_id].name );
        }

        t_input_event_list events;
        for( const JsonObject keybinding : action.get_array( "bindings" ) ) {
            std::vector<input_event> new_events = create_keybinding_events_for_method( keybinding );
            parse_keybinding_modifiers( keybinding, new_events );
            parse_keybinding_keys( *this, keybinding, new_events );
            for( const input_event &evt : new_events ) {
                if( std::find( events.begin(), events.end(), evt ) == events.end() ) {
                    events.emplace_back( evt );
                }
            }
            if( is_user_preferences && version <= 1 ) {
                upgrade_v1_return_events( new_events, events );
            }
        }

        action_attributes &attributes = actions[action_id];
        if( is_user_preferences && version == 0 ) {
            for( const input_event &evt : attributes.input_events ) {
                if( evt.type == input_event_t::keyboard_code ) {
                    events.emplace_back( evt );
                }
            }
        }
        if( is_user_preferences && context == default_context_id && action_id == "vehicle_shift_down" ) {
            repair_vehicle_shift_down_events( events );
        }
        attributes.input_events = events;
        if( action.has_member( "is_user_created" ) ) {
            attributes.is_user_created = action.get_bool( "is_user_created" );
        }
    }
}

void input_manager::save()
{
    write_to_file( PATH_INFO::user_keybindings(), [&]( std::ostream &data_file ) {
        JsonOut jsout( data_file, true );
        jsout.start_array();
        for( const auto &a : action_contexts ) {
            for( const auto &action : a.second ) {
                const t_input_event_list &events = action.second.input_events;
                jsout.start_object();
                jsout.member( "id", action.first );
                jsout.member( "version", current_keybinding_version );
                jsout.member( "category", a.first );
                if( action.second.is_user_created ) {
                    jsout.member( "is_user_created", action.second.is_user_created );
                }
                if( !events.empty() ) {
                    jsout.member( "bindings" );
                    jsout.start_array();
                    for( const input_event &event : events ) {
                        write_keybinding_event( *this, jsout, event );
                    }
                    jsout.end_array();
                }
                jsout.end_object();
            }
        }
        jsout.end_array();
    }, _( "key bindings configuration" ) );
}
