#include "domains/systems/coordinates.h"
extern "C" {
#include <lua.h>
}
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include <cstddef>
#include <exception>
#include <functional>
#include <initializer_list>
#include <map>
#include <ostream>
#include <unordered_map>

#include "scripting/lua_platform/lua_platform_runtime_internal.h"

#include "scripting/lua_platform/lua_platform_sol.h"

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

namespace cata::lua_platform::rt_dialogue_detail
{
std::optional<declarative_platform_dialogue_topic_registration>
find_declarative_platform_dialogue_topic( const std::string_view topic_id )
{
    for( const std::shared_ptr<runtime> &owner : detail::active_runtime_values() ) {
        if( !owner || !owner->world_is_ready || owner->lua == nullptr ) {
            continue;
        }
        const auto found = owner->declarative_dialogue_topics.find(
                               std::string( topic_id ) );
        if( found != owner->declarative_dialogue_topics.end() ) {
            return declarative_platform_dialogue_topic_registration{ owner, &found->second };
        }
    }
    return std::nullopt;
}

void report_declarative_platform_dialogue_error(
    const declarative_platform_dialogue_topic_registration &registration,
    const std::string_view topic_id, const std::string &error )
{
    DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << registration.owner->mod_id
                                << "' declarative dialogue topic '" << topic_id
                                << "': " << error;
}

std::string evaluate_declarative_platform_dialogue_line(
    const declarative_platform_dialogue_topic_registration &registration,
    ::dialogue &d, const talk_topic &topic )
{
    const sol::object &source = registration.definition->dynamic_line;
    if( source.get_type() == sol::type::string ) {
        const std::string line = source.as<std::string>();
        require_platform_dialogue_text( line, "dynamic_line" );
        if( registration.definition->dynamic_line_translation ) {
            return registration.definition->dynamic_line_translation->translated();
        }
        return line;
    }
    const std::shared_ptr<platform_dialogue_context> context =
        make_platform_dialogue_context( *registration.owner, d, topic.id );
    try {
        if( registration.owner->callback_depth >= 16 ) {
            throw std::runtime_error( "dialogue callback recursion limit reached" );
        }
        const sol::protected_function callback = source.as<sol::protected_function>();
        callback_scope scope( *registration.owner );
        const auto npc_services = npc_services_for_callback( *registration.owner, d, topic.id );
        const sol::protected_function_result result = callback( context );
        context->invalidate();
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error( error.what() );
        }
        if( result.get_type() != sol::type::string ) {
            throw std::invalid_argument( "dynamic_line callback must return a string" );
        }
        const std::string line = result.get<std::string>();
        require_platform_dialogue_text( line, "dynamic_line" );
        return line;
    } catch( ... ) {
        context->invalidate();
        throw;
    }
}

sol::object evaluate_declarative_platform_dialogue_responses(
    const std::shared_ptr<runtime> &owner, const sol::object &source,
    ::dialogue &d, const std::string &topic_id )
{
    if( source.get_type() == sol::type::table ) {
        return source;
    }
    const std::shared_ptr<platform_dialogue_context> context =
        make_platform_dialogue_context( *owner, d, topic_id );
    try {
        if( owner->callback_depth >= 16 ) {
            throw std::runtime_error( "dialogue callback recursion limit reached" );
        }
        const sol::protected_function callback = source.as<sol::protected_function>();
        callback_scope scope( *owner );
        const auto npc_services = npc_services_for_callback( *owner, d, topic_id );
        const sol::protected_function_result result = callback( context );
        context->invalidate();
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error( error.what() );
        }
        if( result.get_type() != sol::type::table ) {
            throw std::invalid_argument(
                "dialogue responses callback must return an array table" );
        }
        return result.get<sol::object>();
    } catch( ... ) {
        context->invalidate();
        throw;
    }
}

bool evaluate_platform_dialogue_boolean(
    const std::shared_ptr<runtime> &owner, ::dialogue &d,
    const std::string &topic_id, const sol::object &source,
    const std::string_view field )
{
    if( source.get_type() == sol::type::boolean ) {
        return source.as<bool>();
    }
    if( source.get_type() != sol::type::function ) {
        throw std::invalid_argument( "dialogue " + std::string( field ) +
                                     " must be a boolean or function" );
    }
    const std::shared_ptr<platform_dialogue_context> context =
        make_platform_dialogue_context( *owner, d, topic_id, false );
    try {
        if( owner->callback_depth >= 16 ) {
            throw std::runtime_error( "dialogue callback recursion limit reached" );
        }
        const sol::protected_function callback = source.as<sol::protected_function>();
        callback_scope scope( *owner );
        const auto npc_services = npc_services_for_callback( *owner, d, topic_id );
        const sol::protected_function_result result = callback( context );
        context->invalidate();
        if( !result.valid() ) {
            const sol::error error = result;
            throw std::runtime_error( error.what() );
        }
        if( result.return_count() != 1 || result.get_type() != sol::type::boolean ) {
            throw std::invalid_argument( "dialogue " + std::string( field ) +
                                         " callback must return one boolean" );
        }
        return result.get<bool>();
    } catch( ... ) {
        context->invalidate();
        throw;
    }
}

dialogue_consequence platform_dialogue_consequence( const std::string &value )
{
    if( value.empty() || value == "none" ) {
        return dialogue_consequence::none;
    }
    if( value == "hostile" ) {
        return dialogue_consequence::hostile;
    }
    if( value == "helpless" ) {
        return dialogue_consequence::helpless;
    }
    if( value == "action" ) {
        return dialogue_consequence::action;
    }
    throw std::invalid_argument(
        "dialogue consequence must be none, hostile, helpless, or action" );
}

npc_opinion platform_dialogue_opinion( const sol::object &source,
                                       const std::string_view field )
{
    npc_opinion result;
    if( !source.valid() || source.get_type() == sol::type::nil ) {
        return result;
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( "dialogue " + std::string( field ) +
                                     " must be a table" );
    }
    const sol::table values = source.as<sol::table>();
    for( const auto &entry : values ) {
        if( !entry.first.is<std::string>() || !entry.second.is<lua_Integer>() ) {
            throw std::invalid_argument( "dialogue opinion fields require integer values" );
        }
        const std::string key = entry.first.as<std::string>();
        const std::int64_t native_value = entry.second.as<std::int64_t>();
        if( !fits_native_int( native_value ) ) {
            throw std::invalid_argument(
                "dialogue opinion value is outside the native integer range" );
        }
        const int value = static_cast<int>( native_value );
        if( key == "trust" ) {
            result.trust = value;
        } else if( key == "fear" ) {
            result.fear = value;
        } else if( key == "value" ) {
            result.value = value;
        } else if( key == "anger" ) {
            result.anger = value;
        } else if( key == "owed" ) {
            result.owed = value;
        } else if( key == "sold" ) {
            result.sold = value;
        } else {
            throw std::invalid_argument( "dialogue opinion has unknown field '" + key + "'" );
        }
    }
    return result;
}

namespace
{

bool apply_response_conditionals(
    const std::shared_ptr<runtime> &owner, const std::string &topic_id,
    ::dialogue &d, const sol::table &descriptor,
    const bool debug_ignore_conditionals, const bool repeat_response,
    declarative_platform_dialogue_response &generated )
{
    const sol::object condition = descriptor.raw_get<sol::object>( "condition" );
    if( condition.valid() && condition.get_type() != sol::type::nil ) {
        generated.condition_exists = true;
        generated.condition_result = evaluate_platform_dialogue_boolean(
                                         owner, d, topic_id, condition, "response condition" );
    }
    // Native gen_repeat_response only tests condition. It does not apply
    // show_always, show_condition, failure explanations, or the debug override.
    if( repeat_response && generated.condition_exists && !generated.condition_result ) {
        generated.response.truetext = translation();
        return true;
    }
    bool show_anyway = !repeat_response && descriptor.get_or( "show_always", false );
    const sol::object show_condition = descriptor.raw_get<sol::object>( "show_condition" );
    if( !repeat_response && show_condition.valid() &&
        show_condition.get_type() != sol::type::nil ) {
        show_anyway = show_anyway || evaluate_platform_dialogue_boolean(
                          owner, d, topic_id, show_condition, "response show_condition" );
    }
    show_anyway = show_anyway || debug_ignore_conditionals;
    generated.response.show_reason = descriptor.get_or(
                                         "show_reason", descriptor.get_or(
                                                 "failure_explanation", std::string() ) );
    generated.response.ignore_conditionals = generated.condition_exists &&
        !generated.condition_result && show_anyway;
    if( generated.condition_exists && !generated.condition_result && !show_anyway ) {
        const std::string failure_topic = descriptor.get_or( "failure_topic", std::string() );
        const std::string explanation = descriptor.get_or( "failure_explanation", std::string() );
        if( failure_topic.empty() && explanation.empty() ) {
            generated.response.truetext = translation();
            return true;
        }
        if( !failure_topic.empty() && !valid_platform_dialogue_id( failure_topic ) ) {
            throw std::invalid_argument( "dialogue failure_topic has an invalid id" );
        }
        if( !explanation.empty() ) {
            require_platform_dialogue_text( explanation, "failure_explanation" );
            generated.response.truetext = no_translation(
                                              "*" + explanation + ": " +
                                              generated.response.truetext.translated() );
        }
        generated.response.success.next_topic = talk_topic(
                failure_topic.empty() ? "TALK_NONE" : failure_topic );
        generated.condition_exists = false;
        generated.condition_result = true;
    }
    return false;
}

void apply_response_text_condition(
    const std::shared_ptr<runtime> &owner, const std::string &topic_id,
    ::dialogue &d, const sol::table &descriptor,
    declarative_platform_dialogue_response &generated )
{
    const sol::object text_condition = descriptor.raw_get<sol::object>( "text_condition" );
    const sol::object false_text = descriptor.raw_get<sol::object>( "false_text" );
    const sol::object false_text_translation =
        descriptor.raw_get<sol::object>( "false_text_translation" );
    if( text_condition.valid() && text_condition.get_type() != sol::type::nil ) {
        if( !false_text.valid() || false_text.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "dialogue text_condition requires string field false_text" );
        }
        const std::string alternate_text = false_text.as<std::string>();
        require_platform_dialogue_text( alternate_text, "response false_text" );
        const translation alternate_translation =
            cata::lua_platform::dialogue::deferred_translation_from_descriptor(
                descriptor, "false_text_translation", alternate_text, "dialogue" );
        generated.response.falsetext = alternate_translation;
        // Native truefalsetext conditions run while creating the option line,
        // after topic response generation and speaker effects.
        if( text_condition.get_type() == sol::type::boolean ) {
            const bool result = text_condition.as<bool>();
            generated.response.deferred_text_condition = [result]( ::dialogue & ) {
                return result;
            };
        } else if( text_condition.get_type() == sol::type::function ) {
            const std::string &condition_topic_id = topic_id;
            const std::weak_ptr<runtime> weak_text_condition_owner( owner );
            const cata::lua_platform::dialogue::dialogue_session_ptr text_condition_session =
                cata::lua_platform::dialogue::session_for(
                    d, topic_id, owner->handle_runtime(),
                    detail::runtime_world_generation_storage() );
            generated.response.deferred_text_condition =
                [weak_text_condition_owner, condition_topic_id,
                 text_condition_session,
            text_condition]( ::dialogue & current_dialogue ) {
                const std::shared_ptr<runtime> callback_owner =
                    weak_text_condition_owner.lock();
                if( !callback_owner || !callback_owner->world_is_ready ||
                    callback_owner->lua == nullptr ) {
                    return false;
                }
                const std::vector<std::shared_ptr<runtime>> &active_runtimes =
                    detail::active_runtime_values();
                if( std::find( active_runtimes.begin(), active_runtimes.end(),
                               callback_owner ) == active_runtimes.end() ) {
                    return false;
                }
                const cata::lua_platform::game_handle_runtime runtime_identity =
                    callback_owner->handle_runtime();
                const std::size_t world_generation =
                    detail::runtime_world_generation_storage();
                if( !text_condition_session ||
                    text_condition_session->validation_error(
                        &current_dialogue, runtime_identity, world_generation ) ||
                    !text_condition_session->active_for(
                        condition_topic_id, runtime_identity, world_generation,
                        &current_dialogue ) ) {
                    return false;
                }
                try {
                    return evaluate_platform_dialogue_boolean(
                               callback_owner, current_dialogue, condition_topic_id,
                               text_condition, "response text_condition" );
                } catch( const std::exception &exception ) {
                    DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << callback_owner->mod_id
                                                << "' dialogue text_condition '"
                                                << condition_topic_id << "': " << exception.what();
                } catch( ... ) {
                    DebugLog( D_ERROR, D_MAIN ) << "Lua-first Mod '" << callback_owner->mod_id
                                                << "' dialogue text_condition '"
                                                << condition_topic_id
                                                << "' failed with an unknown exception";
                }
                return false;
            };
        } else {
            throw std::invalid_argument(
                "dialogue response text_condition must be a boolean or function" );
        }
    } else if( false_text.valid() && false_text.get_type() != sol::type::nil ) {
        throw std::invalid_argument( "dialogue false_text requires text_condition" );
    } else if( false_text_translation.valid() &&
               false_text_translation.get_type() != sol::type::nil ) {
        throw std::invalid_argument(
            "dialogue false_text_translation requires false_text and text_condition" );
    }
}

void parse_response_trial_modifiers( const sol::table &trial,
                                     declarative_platform_dialogue_response &generated )
{
    sol::object modifiers = trial.raw_get<sol::object>( "modifiers" );
    if( ( !modifiers.valid() || modifiers.get_type() == sol::type::nil ) &&
        trial.raw_get<sol::object>( "mod" ).valid() ) {
        modifiers = trial.raw_get<sol::object>( "mod" );
    }
    if( !modifiers.valid() || modifiers.get_type() == sol::type::nil ) {
        return;
    }
    if( modifiers.get_type() != sol::type::table ) {
        throw std::invalid_argument( "dialogue trial modifiers must be an array table" );
    }
    const sol::table entries = modifiers.as<sol::table>();
    const std::size_t count = detail::checked_dense_array(
                                  entries, "dialogue trial modifiers", 0, 64 );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw_entry = entries.raw_get<sol::object>( index );
        if( raw_entry.get_type() != sol::type::table ) {
            throw std::invalid_argument( "dialogue trial modifiers must contain tables" );
        }
        const sol::table entry = raw_entry.as<sol::table>();
        std::string modifier;
        std::int64_t factor = 0;
        const sol::object named_modifier = entry.raw_get<sol::object>( "kind" );
        if( named_modifier.valid() && named_modifier.get_type() != sol::type::nil ) {
            validate_platform_dialogue_descriptor_keys(
                entry, { "kind", "factor" }, "trial modifier" );
            if( named_modifier.get_type() != sol::type::string ) {
                throw std::invalid_argument( "dialogue trial modifier kind must be a string" );
            }
            modifier = named_modifier.as<std::string>();
            const sol::object named_factor = entry.raw_get<sol::object>( "factor" );
            if( !named_factor.is<lua_Integer>() ) {
                throw std::invalid_argument( "dialogue trial modifier factor must be an integer" );
            }
            factor = named_factor.as<std::int64_t>();
        } else {
            detail::checked_dense_array( entry, "dialogue trial modifier", 2, 2 );
            const sol::object raw_modifier = entry.raw_get<sol::object>( 1 );
            const sol::object raw_factor = entry.raw_get<sol::object>( 2 );
            if( raw_modifier.get_type() != sol::type::string || !raw_factor.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "dialogue trial modifier requires a string and integer" );
            }
            modifier = raw_modifier.as<std::string>();
            factor = raw_factor.as<std::int64_t>();
        }
        if( modifier.empty() || modifier.size() > 64 ||
            modifier.find( '\0' ) != std::string::npos || !fits_native_int( factor ) ) {
            throw std::invalid_argument( "dialogue trial modifier is outside native limits" );
        }
        generated.response.trial.modifiers.emplace_back( modifier, static_cast<int>( factor ) );
    }
}

void apply_response_trial(
    const std::shared_ptr<runtime> &owner, const std::string &topic_id,
    ::dialogue &d, const sol::table &descriptor,
    declarative_platform_dialogue_response &generated )
{
    const sol::object trial_object = descriptor.raw_get<sol::object>( "trial" );
    if( !trial_object.valid() || trial_object.get_type() == sol::type::nil ) {
        return;
    }
    if( trial_object.get_type() != sol::type::table ) {
        throw std::invalid_argument( "dialogue trial must be a table" );
    }
    const sol::table trial = trial_object.as<sol::table>();
    validate_platform_dialogue_descriptor_keys( trial, {
        "kind", "type", "difficulty", "skill", "skill_required",
        "condition", "modifiers", "mod"
    }, "trial" );
    const std::string kind = trial.get_or( "kind", trial.get_or( "type", std::string( "none" ) ) );
    if( kind == "none" ) {
        generated.response.trial.type = TALK_TRIAL_NONE;
    } else if( kind == "lie" ) {
        generated.response.trial.type = TALK_TRIAL_LIE;
    } else if( kind == "persuade" ) {
        generated.response.trial.type = TALK_TRIAL_PERSUADE;
    } else if( kind == "intimidate" ) {
        generated.response.trial.type = TALK_TRIAL_INTIMIDATE;
    } else if( kind == "skill_check" ) {
        generated.response.trial.type = TALK_TRIAL_SKILL_CHECK;
    } else if( kind == "condition" ) {
        generated.response.trial.type = TALK_TRIAL_CONDITION;
    } else {
        throw std::invalid_argument( "dialogue trial has unknown kind '" + kind + "'" );
    }
    const std::int64_t difficulty = trial.get_or<std::int64_t>( "difficulty", 0 );
    if( !fits_native_int( difficulty ) ) {
        throw std::invalid_argument( "dialogue trial difficulty is outside native range" );
    }
    generated.response.trial.difficulty = static_cast<int>( difficulty );
    generated.response.trial.skill_required = trial.get_or(
            "skill", trial.get_or( "skill_required", std::string() ) );
    if( generated.response.trial.type == TALK_TRIAL_SKILL_CHECK &&
        ( generated.response.trial.skill_required.empty() ||
          !skill_id( generated.response.trial.skill_required ).is_valid() ) ) {
        throw std::invalid_argument( "dialogue skill trial requires a valid skill" );
    }
    const sol::object trial_condition = trial.raw_get<sol::object>( "condition" );
    if( generated.response.trial.type == TALK_TRIAL_CONDITION ) {
        if( !trial_condition.valid() || trial_condition.get_type() == sol::type::nil ) {
            throw std::invalid_argument( "dialogue condition trial requires condition" );
        }
        const bool result = evaluate_platform_dialogue_boolean(
                                owner, d, topic_id, trial_condition, "trial condition" );
        generated.response.trial.condition = [result]( const const_dialogue & ) {
            return result;
        };
    } else if( trial_condition.valid() && trial_condition.get_type() != sol::type::nil ) {
        throw std::invalid_argument(
            "dialogue trial condition is only valid for condition trials" );
    }
    parse_response_trial_modifiers( trial, generated );
}

void apply_response_outcomes_and_training(
    const sol::table &descriptor, declarative_platform_dialogue_response &generated )
{
    const std::string success_topic = descriptor.get_or(
                                          "success_topic", generated.response.success.next_topic.id );
    const std::string failure_topic = descriptor.get_or(
                                          "failure_topic", std::string( "TALK_NONE" ) );
    if( !valid_platform_dialogue_id( success_topic ) ||
        !valid_platform_dialogue_id( failure_topic ) ) {
        throw std::invalid_argument( "dialogue response result topic has an invalid id" );
    }
    const std::string topic_item = descriptor.get_or( "topic_item", std::string() );
    const std::string success_item = descriptor.get_or( "success_item", topic_item );
    const std::string failure_item = descriptor.get_or( "failure_item", topic_item );
    const std::string topic_reason = descriptor.get_or( "topic_reason", std::string() );
    const std::string success_reason = descriptor.get_or( "success_reason", topic_reason );
    const std::string failure_reason = descriptor.get_or( "failure_reason", topic_reason );
    const auto validate_topic_payload = []( const std::string & item_id,
    const std::string & reason, const char *phase ) {
        if( ( !item_id.empty() && !itype_id( item_id ).is_valid() ) ||
            reason.size() > 4096 || reason.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument( std::string( "dialogue " ) + phase +
                                         " topic payload is invalid" );
        }
    };
    validate_topic_payload( success_item, success_reason, "success" );
    validate_topic_payload( failure_item, failure_reason, "failure" );
    generated.response.success.next_topic = talk_topic(
            success_topic, success_item.empty() ? itype_id::NULL_ID() :
            itype_id( success_item ), success_reason );
    generated.response.failure.next_topic = talk_topic(
            failure_topic, failure_item.empty() ? itype_id::NULL_ID() :
            itype_id( failure_item ), failure_reason );
    generated.response.success.opinion = platform_dialogue_opinion(
            descriptor.raw_get<sol::object>( "success_opinion" ), "success_opinion" );
    generated.response.failure.opinion = platform_dialogue_opinion(
            descriptor.raw_get<sol::object>( "failure_opinion" ), "failure_opinion" );
    generated.response.success.mission_opinion = platform_dialogue_opinion(
            descriptor.raw_get<sol::object>( "success_mission_opinion" ),
            "success_mission_opinion" );
    generated.response.failure.mission_opinion = platform_dialogue_opinion(
            descriptor.raw_get<sol::object>( "failure_mission_opinion" ),
            "failure_mission_opinion" );

    const dialogue_consequence success_consequence = platform_dialogue_consequence(
            descriptor.get_or( "success_consequence", std::string() ) );
    const dialogue_consequence failure_consequence = platform_dialogue_consequence(
            descriptor.get_or( "failure_consequence", std::string() ) );
    if( success_consequence != dialogue_consequence::none ) {
        generated.response.success.set_effect_consequence(
        talk_effect_fun_t( []( ::dialogue & ) {} ), success_consequence );
    }
    if( failure_consequence != dialogue_consequence::none ) {
        generated.response.failure.set_effect_consequence(
        talk_effect_fun_t( []( ::dialogue & ) {} ), failure_consequence );
    }

    const std::string skill = descriptor.get_or( "skill", std::string() );
    const std::string style = descriptor.get_or( "style", std::string() );
    const std::string spell = descriptor.get_or( "spell", std::string() );
    const std::string proficiency = descriptor.get_or( "proficiency", std::string() );
    if( !skill.empty() ) {
        generated.response.skill = skill_id( skill );
    }
    if( !style.empty() ) {
        generated.response.style = matype_id( style );
    }
    if( !spell.empty() ) {
        generated.response.dialogue_spell = spell_id( spell );
    }
    if( !proficiency.empty() ) {
        generated.response.proficiency = proficiency_id( proficiency );
    }
}

void apply_response_callbacks(
    const std::shared_ptr<runtime> &owner, const std::string &topic_id,
    ::dialogue &d, const sol::table &descriptor,
    const std::optional<sol::protected_function> &on_select,
    declarative_platform_dialogue_response &generated )
{
    const auto optional_callback = []( const sol::object & value,
    const char *field ) -> std::optional<sol::protected_function> {
        if( !value.valid() || value.get_type() == sol::type::nil )
        {
            return std::nullopt;
        }
        if( value.get_type() != sol::type::function )
        {
            throw std::invalid_argument( std::string( "dialogue " ) + field +
                                         " must be a function" );
        }
        return value.as<sol::protected_function>();
    };
    const std::optional<sol::protected_function> success_callback =
        optional_callback( descriptor.raw_get<sol::object>( "on_success" ), "on_success" );
    const std::optional<sol::protected_function> failure_callback =
        optional_callback( descriptor.raw_get<sol::object>( "on_failure" ), "on_failure" );
    const std::optional<sol::protected_function> action_callback =
        optional_callback( descriptor.raw_get<sol::object>( "on_action" ), "on_action" );
    if( action_callback ) {
        const std::weak_ptr<runtime> weak_owner( owner );
        const cata::lua_platform::game_handle_runtime runtime_identity =
            owner->handle_runtime();
        const cata::lua_platform::dialogue::dialogue_session_ptr session =
            cata::lua_platform::dialogue::session_for(
                d, topic_id, runtime_identity,
                detail::runtime_world_generation_storage() );
        const std::uint64_t action_id =
            cata::lua_platform::dialogue::register_response_action_callback(
                cata::lua_platform::dialogue::response_callback_origin::platform,
                [weak_owner, topic_id, session, callback = *action_callback](
        ::dialogue & active_dialogue, const bool trial_success ) mutable {
            invoke_platform_dialogue_action_callback(
                weak_owner, topic_id, session, callback, active_dialogue,
                trial_success );
        }, session, topic_id );
        // Both branches share a one-shot ID; native response selection applies only one.
        generated.response.success.set_effect(
            talk_effect_fun_t( talk_effect_fun_t::func(
        [action_id]( ::dialogue & active_dialogue ) {
            cata::lua_platform::dialogue::apply_response_action_callback(
                active_dialogue, action_id, true );
        } ) ) );
        generated.response.failure.set_effect(
            talk_effect_fun_t( talk_effect_fun_t::func(
        [action_id]( ::dialogue & active_dialogue ) {
            cata::lua_platform::dialogue::apply_response_action_callback(
                active_dialogue, action_id, false );
        } ) ) );
    }
    if( on_select || success_callback || failure_callback ) {
        const std::weak_ptr<runtime> weak_owner( owner );
        const cata::lua_platform::game_handle_runtime runtime_identity =
            owner->handle_runtime();
        const cata::lua_platform::dialogue::dialogue_session_ptr session =
            cata::lua_platform::dialogue::session_for(
                d, topic_id, runtime_identity,
                detail::runtime_world_generation_storage() );
        generated.response.lua_response_id =
            cata::lua_platform::dialogue::register_response_callback(
                cata::lua_platform::dialogue::response_callback_origin::platform,
                [weak_owner, topic_id, session, on_select, success_callback, failure_callback](
                    ::dialogue & active_dialogue, const talk_topic & fallback,
        const bool trial_success ) mutable {
            const std::shared_ptr<runtime> active_owner = weak_owner.lock();
            if( !active_owner || !active_owner->world_is_ready || !session ||
                !session->active_for( topic_id, &active_dialogue ) ||
                session->validation_error( &active_dialogue,
                                           active_owner->handle_runtime(),
                                           detail::runtime_world_generation_storage() ) ) {
                return fallback;
            }
            talk_topic result = fallback;
            const std::optional<sol::protected_function> &phase_callback =
                trial_success ? success_callback : failure_callback;
            if( phase_callback ) {
                result = invoke_platform_dialogue_response_callback(
                             weak_owner, topic_id, *phase_callback, active_dialogue,
                             result, trial_success );
            }
            if( on_select && session->active_for( topic_id, &active_dialogue ) &&
                !session->validation_error( &active_dialogue, active_owner->handle_runtime(),
                                            detail::runtime_world_generation_storage() ) ) {
                result = invoke_platform_dialogue_response_callback(
                             weak_owner, topic_id, *on_select, active_dialogue,
                             result, trial_success );
            }
            return result;
        }, session, topic_id );
    }
}

} // namespace

declarative_platform_dialogue_response declarative_platform_dialogue_response_from_table(
    const std::shared_ptr<runtime> &owner, const std::string &topic_id,
    ::dialogue &d, const sol::table &descriptor,
    const bool debug_ignore_conditionals, const bool repeat_response )
{
    std::optional<sol::protected_function> on_select;
    declarative_platform_dialogue_response generated;
    const cata::lua_platform::dialogue::response_descriptor_options response_options = {
        "dialogue", "response descriptor", "has", true,
        []( const std::string_view text, const std::string_view field )
        {
            require_platform_dialogue_text( text, field );
        },
        []( const std::string_view id )
        {
            return valid_platform_dialogue_id( id );
        },
        [&on_select]( sol::protected_function callback )
        {
            on_select = std::move( callback );
            return std::uint64_t{ 0 };
        },
        {
            "condition", "show_always", "show_condition", "show_reason",
            "failure_explanation", "failure_topic", "switch", "default",
            "false_text", "false_text_translation", "text_condition", "trial",
            "success_topic",
            "on_action", "on_success", "on_failure", "success_consequence",
            "failure_consequence", "success_opinion", "failure_opinion",
            "success_mission_opinion", "failure_mission_opinion",
            "topic_item", "topic_reason", "success_item", "failure_item",
            "success_reason", "failure_reason", "skill", "style", "spell",
            "proficiency"
        }
    };
    generated.response = cata::lua_platform::dialogue::response_from_table(
                             descriptor, response_options );
    generated.response.lua_response_id.reset();

    if( apply_response_conditionals(
            owner, topic_id, d, descriptor, debug_ignore_conditionals,
            repeat_response, generated ) ) {
        return generated;
    }
    apply_response_text_condition( owner, topic_id, d, descriptor, generated );
    apply_response_trial( owner, topic_id, d, descriptor, generated );
    apply_response_outcomes_and_training( descriptor, generated );
    apply_response_callbacks( owner, topic_id, d, descriptor, on_select, generated );
    generated.switch_response = descriptor.get_or( "switch", false );
    generated.default_response = descriptor.get_or( "default", false );
    return generated;
}

} // namespace cata::lua_platform::rt_dialogue_detail

#endif // CATA_ENABLE_LUA_PLATFORM
