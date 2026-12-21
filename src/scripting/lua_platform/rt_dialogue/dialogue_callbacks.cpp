#include "domains/items/item_reload.h"
extern "C" {
}
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/systems/translation.h"
#include <cstddef>
#include <exception>
#include <functional>
#include <initializer_list>
#include <map>
#include <unordered_map>

#include "scripting/lua_platform/lua_platform_runtime_internal.h"


#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/items/item_category.h"
#include "domains/items/itype.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
// Sol instantiates the bound member signatures, which need the complete ID type.
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: keep
#include "scripting/lua_platform/lua_platform_canvas.h"
#include "scripting/lua_platform/lua_platform_dialogue.h"
#include "scripting/lua_platform/lua_platform_npc_services.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"

#include "scripting/lua_platform/rt_dialogue/rt_dialogue_internal.h"
#include "item.h"

namespace cata::lua_platform::rt_dialogue_detail
{
void add_declarative_platform_dialogue_response(
    ::dialogue &d, const std::shared_ptr<runtime> &owner,
    const std::string &topic_id, const sol::table &descriptor,
    const bool insert_before_standard_exits, const bool insert_front,
    const std::optional<itype_id> &repeat_item, bool &switch_done )
{
    // Native repeat responses do not use json_talk_response's debug override.
    const bool debug_ignore_conditionals = d.debug_ignore_conditionals && !repeat_item;
    declarative_platform_dialogue_response generated =
        declarative_platform_dialogue_response_from_table(
            owner, topic_id, d, descriptor, debug_ignore_conditionals,
            repeat_item.has_value() );
    if( repeat_item ) {
        generated.response.success.next_topic.item_type = *repeat_item;
        generated.response.failure.next_topic.item_type = *repeat_item;
    }
    if( generated.response.truetext.empty() ||
        ( generated.switch_response && switch_done &&
          !debug_ignore_conditionals ) ) {
        return;
    }
    d.add_gen_response( generated.response, insert_front,
                        generated.condition_exists,
                        generated.condition_result,
                        insert_before_standard_exits );
    if( generated.switch_response && !generated.default_response &&
        ( generated.condition_result || debug_ignore_conditionals ) ) {
        switch_done = true;
    }
}

void add_declarative_platform_dialogue_responses(
    ::dialogue &d, const std::shared_ptr<runtime> &owner,
    const std::string &topic_id, const sol::object &responses_object,
    const bool insert_before_standard_exits, bool &switch_done )
{
    if( responses_object.get_type() != sol::type::table ) {
        throw std::invalid_argument( "dialogue responses must be an array table" );
    }
    const sol::table responses = responses_object.as<sol::table>();
    const std::size_t count = detail::checked_dense_array(
                                  responses, "dialogue responses", 0,
                                  maximum_platform_dialogue_responses_per_topic );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw_response = responses.raw_get<sol::object>( index );
        if( !raw_response.valid() || raw_response.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                "dialogue responses must contain descriptor tables" );
        }
        add_declarative_platform_dialogue_response(
            d, owner, topic_id, raw_response.as<sol::table>(),
            insert_before_standard_exits, false, std::nullopt, switch_done );
    }
}

void append_platform_dialogue_repeat_ids(
    const sol::table &descriptor, const char *singular_field,
    const char *plural_field, const std::string_view label,
    std::vector<std::string> &ids )
{
    const sol::object singular = descriptor.raw_get<sol::object>( singular_field );
    if( singular.valid() && singular.get_type() != sol::type::nil ) {
        if( singular.get_type() != sol::type::string ) {
            throw std::invalid_argument( "dialogue " + std::string( label ) +
                                         " must be a string" );
        }
        ids.push_back( singular.as<std::string>() );
    }
    const sol::object plural = descriptor.raw_get<sol::object>( plural_field );
    if( !plural.valid() || plural.get_type() == sol::type::nil ) {
        return;
    }
    if( plural.get_type() != sol::type::table ) {
        throw std::invalid_argument( "dialogue " + std::string( label ) +
                                     " list must be an array table" );
    }
    const sol::table values = plural.as<sol::table>();
    const std::size_t count = detail::checked_dense_array(
                                  values, label, 0, 1024 );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = values.raw_get<sol::object>( index );
        if( value.get_type() != sol::type::string ) {
            throw std::invalid_argument( "dialogue " + std::string( label ) +
                                         " list must contain strings" );
        }
        ids.push_back( value.as<std::string>() );
    }
}

void add_declarative_platform_dialogue_repeat_responses(
    ::dialogue &d, const std::shared_ptr<runtime> &owner,
    const std::string &topic_id, const sol::object &source,
    const bool insert_before_standard_exits, bool &switch_done )
{
    if( !source.valid() || source.get_type() == sol::type::nil ) {
        return;
    }
    const sol::object evaluated = evaluate_declarative_platform_dialogue_responses(
                                      owner, source, d, topic_id );
    if( evaluated.get_type() != sol::type::table ) {
        throw std::invalid_argument(
            "dialogue repeat_responses must be an array table" );
    }
    const sol::table repeat_responses = evaluated.as<sol::table>();
    const std::size_t count = detail::checked_dense_array(
                                  repeat_responses, "dialogue repeat_responses", 0,
                                  maximum_platform_dialogue_repeat_responses_per_topic );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw_repeat = repeat_responses.raw_get<sol::object>( index );
        if( raw_repeat.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                "dialogue repeat_responses must contain descriptor tables" );
        }
        const sol::table repeat = raw_repeat.as<sol::table>();
        validate_platform_dialogue_descriptor_keys( repeat, {
            "actor", "include_containers", "item", "items", "category",
            "categories", "response"
        }, "repeat response" );
        const std::string actor_name = repeat.get_or( "actor", std::string( "speaker" ) );
        bool beta = false;
        if( actor_name == "speaker" ) {
            beta = false;
        } else if( actor_name == "interlocutor" ) {
            beta = true;
        } else {
            throw std::invalid_argument(
                "dialogue repeat response actor must be speaker or interlocutor" );
        }
        if( !d.has_actor( beta ) ) {
            continue;
        }
        const sol::object raw_response = repeat.raw_get<sol::object>( "response" );
        if( raw_response.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                "dialogue repeat response requires a response descriptor table" );
        }

        std::vector<std::string> item_ids;
        std::vector<std::string> category_ids;
        append_platform_dialogue_repeat_ids(
            repeat, "item", "items", "repeat response items", item_ids );
        append_platform_dialogue_repeat_ids(
            repeat, "category", "categories", "repeat response categories", category_ids );
        if( item_ids.empty() && category_ids.empty() ) {
            throw std::invalid_argument(
                "dialogue repeat response requires items or categories" );
        }

        const const_talker *actor = ( beta ? d.has_beta : d.has_alpha ) ?
                                    d.const_actor( beta ) : nullptr;
        if( actor == nullptr ) {
            continue;
        }
        std::set<itype_id> matches;
        for( const std::string &item_id_string : item_ids ) {
            const itype_id item_id( item_id_string );
            if( !item_id.is_valid() ) {
                throw std::invalid_argument(
                    "dialogue repeat response has an invalid item id" );
            }
            if( actor->charges_of( item_id ) > 0 || actor->has_amount( item_id, 1 ) ) {
                matches.insert( item_id );
            }
        }
        const bool include_containers = repeat.get_or( "include_containers", false );
        for( const std::string &category_id_string : category_ids ) {
            const item_category_id category_id( category_id_string );
            if( !category_id.is_valid() ) {
                throw std::invalid_argument(
                    "dialogue repeat response has an invalid item category id" );
            }
            const std::vector<const item *> items = actor->const_items_with(
            [category_id, include_containers]( const item & candidate ) {
                if( include_containers ) {
                    return ccb::domains::items::get_category_of_contents( candidate ).get_id() == category_id;
                }
                return candidate.type && candidate.type->category_force == category_id;
            } );
            for( const item *candidate : items ) {
                if( candidate != nullptr ) {
                    matches.insert( candidate->typeId() );
                }
            }
        }
        for( const itype_id &item_id : matches ) {
            add_declarative_platform_dialogue_response(
                d, owner, topic_id, raw_response.as<sol::table>(),
                insert_before_standard_exits, true, item_id, switch_done );
        }
    }
}

std::optional<platform_dialogue_handler> find_platform_dialogue_handler(
    const std::string_view topic_id )
{
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready || owner->lua == nullptr ) {
            continue;
        }
        const auto registration = owner->dialogue_topics.find(
                                      std::string( topic_id ) );
        if( registration == owner->dialogue_topics.end() ) {
            continue;
        }
        return platform_dialogue_handler{ owner, registration->second };
    }
    return std::nullopt;
}

sol::protected_function_result invoke_platform_dialogue_handler(
    const platform_dialogue_handler &registration, ::dialogue &d,
    const talk_topic &topic, const std::string_view phase )
{
    runtime &owner = *registration.owner;
    const auto handler = owner.handlers.find( registration.handler_id );
    if( handler == owner.handlers.end() ) {
        throw std::runtime_error( "missing dialogue handler '" +
                                  registration.handler_id + "'" );
    }
    if( owner.callback_depth >= 16 ) {
        throw std::runtime_error( "dialogue callback recursion limit reached" );
    }
    const const_talker *speaker = d.has_alpha ?
                                  d.const_actor( false ) : nullptr;
    const const_talker *interlocutor = d.has_beta ?
                                       d.const_actor( true ) : nullptr;
    sol::table payload = platform_callback_payload( owner, {
        { "speaker", speaker },
        { "interlocutor", interlocutor },
        { "has_speaker", d.has_alpha },
        { "has_interlocutor", d.has_beta },
        { "by_radio", d.by_radio },
        { "reason", d.reason },
        { "topic", topic.id },
        { "phase", std::string( phase ) }
    } );
    sol::protected_function callback = handler->second.callback;
    callback_scope scope( owner );
    return callback( payload );
}

void report_platform_dialogue_error( const platform_dialogue_handler &registration,
                                     const std::string_view topic_id,
                                     const std::string &error )
{
    DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << registration.owner->mod_id
                                << "' dialogue topic '" << topic_id << "': " << error;
}

void add_platform_dialogue_response( ::dialogue &d, const std::string &text,
                                     const std::string &next_topic )
{
    talk_response response;
    response.truetext = no_translation( text );
    response.truefalse_condition = []( const_dialogue const & ) {
        return true;
    };
    response.success.next_topic = talk_topic( next_topic );
    d.add_gen_response( response, false );
}

} // namespace cata::lua_platform::rt_dialogue_detail

namespace cata::lua_platform
{
using namespace rt_dialogue_detail;

std::optional<std::string> platform_dialogue_dynamic_line( ::dialogue &d,
        const talk_topic &topic )
{
    const std::optional<declarative_platform_dialogue_topic_registration>
    declarative_registration = find_declarative_platform_dialogue_topic( topic.id );
    if( declarative_registration ) {
        try {
            return evaluate_declarative_platform_dialogue_line(
                       *declarative_registration, d, topic );
        } catch( const std::exception &exception ) {
            report_declarative_platform_dialogue_error(
                *declarative_registration, topic.id, exception.what() );
            return "&This dialogue is unavailable because its Lua handler failed.";
        }
    }
    const std::optional<platform_dialogue_handler> registration =
        find_platform_dialogue_handler( topic.id );
    if( !registration ) {
        return std::nullopt;
    }
    try {
        const sol::protected_function_result result =
            invoke_platform_dialogue_handler( *registration, d, topic, "line" );
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error( error.what() );
        }
        if( result.get_type() != sol::type::string ) {
            throw std::runtime_error( "line phase must return a string" );
        }
        std::string line = result.get<std::string>();
        if( line.empty() || line.size() > 16384 ||
            line.find( '\0' ) != std::string::npos ) {
            throw std::runtime_error( "line must contain 1 to 16384 non-NUL bytes" );
        }
        return line;
    } catch( const std::exception &exception ) {
        report_platform_dialogue_error( *registration, topic.id, exception.what() );
        return "&This dialogue is unavailable because its Lua handler failed.";
    }
}

void apply_platform_dialogue_speaker_effects( ::dialogue &d,
        const talk_topic &topic )
{
    const auto apply_source = [&d, &topic](
                                  const std::shared_ptr<runtime> &owner, const sol::object & source,
    const std::string_view label ) {
        if( !owner || !source.valid() || source.get_type() == sol::type::nil ||
            !mission_dialogue::participants_live( d ) ) {
            return;
        }
        try {
            std::vector<sol::protected_function> callbacks;
            if( source.get_type() == sol::type::function ) {
                callbacks.push_back( source.as<sol::protected_function>() );
            } else if( source.get_type() == sol::type::table ) {
                const sol::table values = source.as<sol::table>();
                const std::size_t count = detail::checked_dense_array(
                                              values, "dialogue speaker effects", 0, 256 );
                callbacks.reserve( count );
                for( std::size_t index = 1; index <= count; ++index ) {
                    const sol::object value = values.raw_get<sol::object>( index );
                    if( value.get_type() != sol::type::function ) {
                        throw std::invalid_argument(
                            "dialogue speaker effects must contain functions" );
                    }
                    callbacks.push_back( value.as<sol::protected_function>() );
                }
            } else {
                throw std::invalid_argument(
                    "dialogue speaker effects must be a function or array table" );
            }
            for( sol::protected_function &callback : callbacks ) {
                if( !mission_dialogue::participants_live( d ) ) {
                    return;
                }
                const std::shared_ptr<platform_dialogue_context> context =
                    make_platform_dialogue_context( *owner, d, topic.id, true );
                if( owner->callback_depth >= 16 ) {
                    context->invalidate();
                    throw std::runtime_error(
                        "dialogue callback recursion limit reached" );
                }
                callback_scope scope( *owner );
                const auto npc_services = npc_services_for_callback( *owner, d, topic.id );
                const sol::protected_function_result result = callback( context );
                context->invalidate();
                if( !result.valid() ) {
                    const sol::error error = result;
                    throw std::runtime_error( error.what() );
                }
            }
        } catch( const std::exception &exception ) {
            DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << owner->mod_id
                                        << "' dialogue " << label << " '"
                                        << topic.id << "': " << exception.what();
        }
    };

    const std::optional<declarative_platform_dialogue_topic_registration>
    registration = find_declarative_platform_dialogue_topic( topic.id );
    if( registration ) {
        apply_source( registration->owner,
                      registration->definition->speaker_effects, "topic" );
    }
    // Callbacks can replace the active list; keep the runtimes alive during iteration.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const std::vector<std::shared_ptr<runtime>> runtimes = detail::active_runtime_values();
    for( const std::shared_ptr<runtime> &owner : runtimes ) {
        if( !owner || !owner->world_is_ready || owner->lua == nullptr ) {
            continue;
        }
        for( const runtime::declarative_dialogue_extension &extension :
             owner->declarative_dialogue_extensions ) {
            if( extension.id == topic.id ) {
                apply_source( owner, extension.speaker_effects, "extension" );
            }
        }
    }
}

bool gen_platform_dialogue_responses( ::dialogue &d, const talk_topic &topic )
{
    const std::optional<declarative_platform_dialogue_topic_registration>
    declarative_registration = find_declarative_platform_dialogue_topic( topic.id );
    if( declarative_registration ) {
        try {
            const sol::object responses =
                evaluate_declarative_platform_dialogue_responses(
                    declarative_registration->owner,
                    declarative_registration->definition->responses,
                    d, topic.id );
            bool switch_done = false;
            add_declarative_platform_dialogue_responses(
                d, declarative_registration->owner, topic.id, responses,
                declarative_registration->definition->insert_before_standard_exits,
                switch_done );
            add_declarative_platform_dialogue_repeat_responses(
                d, declarative_registration->owner, topic.id,
                declarative_registration->definition->repeat_responses,
                declarative_registration->definition->insert_before_standard_exits,
                switch_done );
            return declarative_registration->definition->replace_built_in_responses;
        } catch( const std::exception &exception ) {
            report_declarative_platform_dialogue_error(
                *declarative_registration, topic.id, exception.what() );
            add_platform_dialogue_response( d, "End the conversation.", "TALK_DONE" );
            return true;
        }
    }
    const std::optional<platform_dialogue_handler> registration =
        find_platform_dialogue_handler( topic.id );
    if( !registration ) {
        return false;
    }
    try {
        const sol::protected_function_result result =
            invoke_platform_dialogue_handler( *registration, d, topic, "responses" );
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error( error.what() );
        }
        if( result.get_type() != sol::type::table ) {
            throw std::runtime_error( "responses phase must return an array table" );
        }
        const sol::table responses = result.get<sol::table>();
        const std::size_t count = detail::checked_dense_array(
                                      responses, "dialogue responses", 1,
                                      maximum_platform_dialogue_responses_per_topic );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object entry = responses.raw_get<sol::object>( index );
            if( entry.get_type() != sol::type::table ) {
                throw std::runtime_error( "dialogue responses must contain tables" );
            }
            const sol::table descriptor = entry.as<sol::table>();
            for( const auto &field : descriptor ) {
                if( field.first.get_type() != sol::type::string ) {
                    throw std::runtime_error(
                        "dialogue response descriptor keys must be strings" );
                }
                const std::string key = field.first.as<std::string>();
                if( key != "text" && key != "topic" ) {
                    throw std::runtime_error(
                        "dialogue response descriptor has unknown field '" + key + "'" );
                }
            }
            const sol::object text_value = descriptor.raw_get<sol::object>( "text" );
            if( text_value.get_type() != sol::type::string ) {
                throw std::runtime_error(
                    "dialogue response descriptor requires string field 'text'" );
            }
            const std::string text = text_value.as<std::string>();
            const sol::object topic_value = descriptor.raw_get<sol::object>( "topic" );
            if( topic_value.valid() && topic_value.get_type() != sol::type::nil &&
                topic_value.get_type() != sol::type::string ) {
                throw std::runtime_error(
                    "dialogue response descriptor field 'topic' must be a string" );
            }
            const std::string next_topic = topic_value.valid() &&
                                           topic_value.get_type() == sol::type::string ?
                                           topic_value.as<std::string>() : "TALK_NONE";
            if( text.empty() || text.size() > 16384 ||
                text.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( "dialogue response text is invalid" );
            }
            if( next_topic.empty() || next_topic.size() > 256 ||
                next_topic.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( "dialogue response topic is invalid" );
            }
            add_platform_dialogue_response( d, text, next_topic );
        }
        return true;
    } catch( const std::exception &exception ) {
        report_platform_dialogue_error( *registration, topic.id, exception.what() );
        add_platform_dialogue_response( d, "End the conversation.", "TALK_DONE" );
        return true;
    }
}

void extend_platform_dialogue_responses( ::dialogue &d, const talk_topic &topic )
{
    // Callbacks can replace the active list; keep the runtimes alive during iteration.
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    const std::vector<std::shared_ptr<runtime>> runtimes = detail::active_runtime_values();
    for( const std::shared_ptr<runtime> &owner : runtimes ) {
        if( !owner || !owner->world_is_ready || owner->lua == nullptr ) {
            continue;
        }
        for( const runtime::declarative_dialogue_extension &extension :
             owner->declarative_dialogue_extensions ) {
            if( extension.id != topic.id ) {
                continue;
            }
            try {
                bool switch_done = false;
                if( extension.responses.valid() &&
                    extension.responses.get_type() != sol::type::nil ) {
                    const sol::object responses =
                        evaluate_declarative_platform_dialogue_responses(
                            owner, extension.responses, d, topic.id );
                    add_declarative_platform_dialogue_responses(
                        d, owner, topic.id, responses,
                        extension.insert_before_standard_exits, switch_done );
                }
                add_declarative_platform_dialogue_repeat_responses(
                    d, owner, topic.id, extension.repeat_responses,
                    extension.insert_before_standard_exits, switch_done );
            } catch( const std::exception &exception ) {
                DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << owner->mod_id
                                            << "' declarative dialogue extension '"
                                            << topic.id << "': " << exception.what();
            }
        }
    }
}

void invoke_platform_dialogue_action_callback(
    const std::weak_ptr<runtime> &weak_owner, const std::string &topic_id,
    const cata::lua_platform::dialogue::dialogue_session_ptr &session,
    const sol::protected_function &callback, ::dialogue &d, const bool trial_success )
{
    const std::shared_ptr<runtime> owner = weak_owner.lock();
    if( !owner ) {
        return;
    }

    std::shared_ptr<platform_dialogue_context> context;
    const on_out_of_scope invalidate_context( [&]() {
        if( context ) {
            context->invalidate();
        }
    } );
    try {
        if( !owner->world_is_ready || owner->lua == nullptr || !session ||
            !session->active_for( topic_id, &d ) ||
            session->validation_error( &d, owner->handle_runtime(),
                                       detail::runtime_world_generation_storage() ) ) {
            return;
        }
        if( owner->callback_depth >= 16 ) {
            throw std::runtime_error( "dialogue callback recursion limit reached" );
        }
        context = make_platform_dialogue_context( *owner, d, topic_id, true, true );
        callback_scope scope( *owner );
        scoped_npc_service_dialogue service_scope( d, session );
        const sol::protected_function_result result = callback( context, trial_success );
        context->invalidate();
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error( error.what() );
        }
        if( result.return_count() > 0 ) {
            DebugLog( D_WARNING, D_MAIN ) << "Lua-first Mod '" << owner->mod_id
                                          << "' dialogue on_action '" << topic_id
                                          << "' returned values; use on_select to change topics";
        }
    } catch( const std::exception &exception ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << owner->mod_id
                                    << "' dialogue on_action '" << topic_id
                                    << "': " << exception.what();
    } catch( ... ) {
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << owner->mod_id
                                    << "' dialogue on_action '" << topic_id
                                    << "' failed with an unknown exception";
    }
}

talk_topic invoke_platform_dialogue_response_callback(
    const std::weak_ptr<runtime> &weak_owner, const std::string &topic_id,
    const sol::protected_function &callback, ::dialogue &d, const talk_topic &fallback,
    const bool trial_success )
{
    const std::shared_ptr<runtime> owner = weak_owner.lock();
    if( !owner || !owner->world_is_ready || owner->lua == nullptr ) {
        return fallback;
    }
    const std::shared_ptr<platform_dialogue_context> context =
        make_platform_dialogue_context( *owner, d, topic_id );
    try {
        if( owner->callback_depth >= 16 ) {
            throw std::runtime_error( "dialogue callback recursion limit reached" );
        }
        callback_scope scope( *owner );
        const auto npc_services = npc_services_for_callback( *owner, d, topic_id );
        const sol::protected_function_result result = callback(
                context, trial_success, fallback.id );
        context->invalidate();
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error( error.what() );
        }
        if( result.return_count() == 0 || result.get_type() == sol::type::nil ) {
            return fallback;
        }
        if( result.get_type() == sol::type::string ) {
            const std::string next_topic = result.get<std::string>();
            if( valid_platform_dialogue_id( next_topic ) ) {
                return talk_topic( next_topic );
            }
            throw std::invalid_argument(
                "dialogue on_select returned an invalid topic id" );
        }
        if( result.get_type() == sol::type::table ) {
            const sol::table table = result.get<sol::table>();
            validate_platform_dialogue_descriptor_keys(
                table, { "topic", "item", "reason" }, "callback result" );
            const sol::object raw_topic = table.raw_get<sol::object>( "topic" );
            std::string next_topic = fallback.id;
            if( raw_topic.valid() && raw_topic.get_type() != sol::type::nil ) {
                if( raw_topic.get_type() != sol::type::string ) {
                    throw std::invalid_argument(
                        "dialogue on_select result topic must be a string" );
                }
                next_topic = raw_topic.as<std::string>();
            }
            if( !valid_platform_dialogue_id( next_topic ) ) {
                throw std::invalid_argument(
                    "dialogue on_select returned an invalid topic id" );
            }
            const std::string item_id = table.get_or(
                                            "item", fallback.item_type.is_null() ?
                                            std::string() : fallback.item_type.str() );
            const std::string reason = table.get_or( "reason", fallback.reason );
            if( ( !item_id.empty() && !itype_id( item_id ).is_valid() ) ||
                reason.size() > 4096 || reason.find( '\0' ) != std::string::npos ) {
                throw std::invalid_argument(
                    "dialogue on_select returned an invalid topic payload" );
            }
            return talk_topic( next_topic,
                               item_id.empty() ? itype_id::NULL_ID() : itype_id( item_id ),
                               reason );
        }
        throw std::invalid_argument(
            "dialogue callback must return nil, a string, or a topic table" );
    } catch( const std::exception &exception ) {
        context->invalidate();
        DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << owner->mod_id
                                    << "' dialogue on_select '" << topic_id
                                    << "': " << exception.what();
        return fallback;
    }
}
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
