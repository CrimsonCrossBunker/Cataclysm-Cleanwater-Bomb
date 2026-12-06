#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "scripting/lua_platform/lua_platform_dialogue.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/items/flag.h"
#include "domains/items/item_uid.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/creatures/creature.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "scripting/lua_platform/lua_platform_creatures.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/systems/translation_gendered.h"

#include "scripting/lua_platform/dialogue/dialogue_internal.h"

namespace cata::lua_platform::dialogue
{
namespace
{
struct stored_response_callback {
    response_callback_origin origin;
    response_callback callback;
    dialogue_session_ptr session;
    std::string topic;
};

struct stored_response_action_callback {
    response_callback_origin origin;
    response_action_callback callback;
    dialogue_session_ptr session;
    std::string topic;
};

std::unordered_map<std::uint64_t, stored_response_callback> response_callbacks;
std::uint64_t next_response_callback_id = 1;
std::unordered_map<std::uint64_t, stored_response_action_callback>
response_action_callbacks;
std::uint64_t next_response_action_callback_id = 1;

} // namespace

namespace dialogue_detail
{
void clear_session_response_callbacks( const dialogue_session &session ) noexcept
{
    for( auto it = response_callbacks.begin(); it != response_callbacks.end(); ) {
        if( it->second.session.get() == &session ) {
            it = response_callbacks.erase( it );
        } else {
            ++it;
        }
    }
    for( auto it = response_action_callbacks.begin(); it != response_action_callbacks.end(); ) {
        if( it->second.session.get() == &session ) {
            it = response_action_callbacks.erase( it );
        } else {
            ++it;
        }
    }
}

} // namespace dialogue_detail



bool valid_topic_id( const std::string_view value )
{
    return !value.empty() && value.size() <= 256 &&
           value.find( '\0' ) == std::string::npos;
}

void require_text( const std::string_view value, const std::string_view api_name,
                   const std::string_view field )
{
    if( value.empty() || value.size() > 4096 ||
        value.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( std::string( api_name ) + " " +
                                     std::string( field ) +
                                     " must contain 1 to 4096 non-NUL bytes" );
    }
}

std::uint64_t register_response_callback( const response_callback_origin origin,
        response_callback callback, dialogue_session_ptr session,
        std::string topic )
{
    if( next_response_callback_id == 0 ) {
        throw std::runtime_error( "dialogue response callback id space is exhausted" );
    }
    const std::uint64_t id = next_response_callback_id++;
    response_callbacks.emplace( id, stored_response_callback{
        origin, std::move( callback ), std::move( session ), std::move( topic )
    } );
    return id;
}

std::uint64_t register_response_action_callback( const response_callback_origin origin,
        response_action_callback callback, dialogue_session_ptr session,
        std::string topic )
{
    if( next_response_action_callback_id == 0 ) {
        throw std::runtime_error( "dialogue response action callback id space is exhausted" );
    }
    const std::uint64_t id = next_response_action_callback_id++;
    response_action_callbacks.emplace( id, stored_response_action_callback{
        origin, std::move( callback ), std::move( session ), std::move( topic )
    } );
    return id;
}

void clear_response_callbacks()
{
    response_callbacks.clear();
    response_action_callbacks.clear();
}

void clear_response_callbacks( ::dialogue &d )
{
    for( auto it = response_callbacks.begin(); it != response_callbacks.end(); ) {
        if( it->second.session && it->second.session->native_dialogue_ == &d ) {
            it = response_callbacks.erase( it );
        } else {
            ++it;
        }
    }
    for( auto it = response_action_callbacks.begin(); it != response_action_callbacks.end(); ) {
        if( it->second.session && it->second.session->native_dialogue_ == &d ) {
            it = response_action_callbacks.erase( it );
        } else {
            ++it;
        }
    }
}

void clear_response_callbacks( const response_callback_origin origin )
{
    for( auto iter = response_callbacks.begin(); iter != response_callbacks.end(); ) {
        if( iter->second.origin == origin ) {
            iter = response_callbacks.erase( iter );
        } else {
            ++iter;
        }
    }
    for( auto iter = response_action_callbacks.begin();
         iter != response_action_callbacks.end(); ) {
        if( iter->second.origin == origin ) {
            iter = response_action_callbacks.erase( iter );
        } else {
            ++iter;
        }
    }
}

talk_topic apply_response_callback( ::dialogue &d, const std::uint64_t response_id,
                                    const talk_topic &fallback, const bool trial_success )
{
    const auto found = response_callbacks.find( response_id );
    if( found == response_callbacks.end() ) {
        return fallback;
    }
    if( found->second.session &&
        !found->second.session->active_for( found->second.topic, &d ) ) {
        return fallback;
    }
    stored_response_callback stored = std::move( found->second );
    response_callbacks.erase( found );
    return stored.callback( d, fallback, trial_success );
}

void apply_response_action_callback( ::dialogue &d, const std::uint64_t response_id,
                                     const bool trial_success )
{
    const auto found = response_action_callbacks.find( response_id );
    if( found == response_action_callbacks.end() ) {
        return;
    }
    if( found->second.session &&
        !found->second.session->active_for( found->second.topic, &d ) ) {
        return;
    }
    stored_response_action_callback stored = std::move( found->second );
    response_action_callbacks.erase( found );
    stored.callback( d, trial_success );
}

translation deferred_translation_from_descriptor(
    const sol::table &descriptor, const std::string_view field_name,
    const std::string &text, const std::string_view api_name )
{
    const std::string field( field_name );
    const sol::object raw_translation = descriptor.raw_get<sol::object>( field );
    if( !raw_translation.valid() || raw_translation.get_type() == sol::type::nil ) {
        return no_translation( text );
    }
    const std::string field_label = std::string( api_name ) + " field '" + field + "'";
    if( raw_translation.get_type() != sol::type::table ) {
        throw std::invalid_argument( field_label + " must be a table" );
    }

    const sol::table translation_options = raw_translation.as<sol::table>();
    for( const auto &entry : translation_options ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument( field_label + " keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "context" ) {
            throw std::invalid_argument( std::string( field_label ).append( " has unknown field '" ).append(
                                             key ).append( "'" ) );
        }
    }

    const sol::object raw_context = translation_options.raw_get<sol::object>( "context" );
    if( !raw_context.valid() || raw_context.get_type() == sol::type::nil ) {
        return to_translation( text );
    }
    if( raw_context.get_type() != sol::type::string ) {
        throw std::invalid_argument( field_label + ".context must be a string" );
    }
    const std::string context = raw_context.as<std::string>();
    if( context.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument( field_label + ".context must not contain NUL" );
    }
    return to_translation( context, text );
}

talk_response response_from_table( const sol::table &descriptor,
                                   const response_descriptor_options &options )
{
    for( const auto &entry : descriptor ) {
        if( entry.first.get_type() != sol::type::string ) {
            if( options.reject_non_string_keys ) {
                throw std::invalid_argument( std::string( options.api_name ) + " " +
                                             std::string( options.descriptor_name ) +
                                             " keys must be strings" );
            }
            continue;
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "text" && key != "topic" && key != "on_select" &&
            key != "text_translation" && options.additional_fields.count( key ) == 0 ) {
            throw std::invalid_argument( std::string( options.api_name ) + " " +
                                         std::string( options.descriptor_name ) + " " +
                                         std::string( options.unknown_field_verb ) +
                                         " unknown field '" + key + "'" );
        }
    }

    const sol::object raw_text = descriptor.raw_get<sol::object>( "text" );
    if( !raw_text.valid() || raw_text.get_type() != sol::type::string ) {
        throw std::invalid_argument( std::string( options.api_name ) +
                                     " response requires string field 'text'" );
    }
    const std::string text = raw_text.as<std::string>();
    options.require_text( text, "response text" );

    std::string next_topic = "TALK_NONE";
    const sol::object raw_topic = descriptor.raw_get<sol::object>( "topic" );
    if( raw_topic.valid() && raw_topic.get_type() != sol::type::nil ) {
        if( raw_topic.get_type() != sol::type::string ) {
            throw std::invalid_argument( std::string( options.api_name ) +
                                         " response field 'topic' must be a string" );
        }
        next_topic = raw_topic.as<std::string>();
        if( !options.valid_topic( next_topic ) ) {
            throw std::invalid_argument( std::string( options.api_name ) +
                                         " response topic has an invalid id" );
        }
    }

    talk_response response;
    response.truetext = deferred_translation_from_descriptor(
                            descriptor, "text_translation", text, options.api_name );
    response.truefalse_condition = []( const_dialogue const & ) {
        return true;
    };
    response.success.next_topic = talk_topic( next_topic );

    const sol::object raw_on_select = descriptor.raw_get<sol::object>( "on_select" );
    if( raw_on_select.valid() && raw_on_select.get_type() != sol::type::nil ) {
        if( raw_on_select.get_type() != sol::type::function ) {
            throw std::invalid_argument( std::string( options.api_name ) +
                                         " response field 'on_select' must be a function" );
        }
        response.lua_response_id = options.register_on_select(
                                       raw_on_select.as<sol::protected_function>() );
    }
    return response;
}

} // namespace cata::lua_platform::dialogue
#endif
