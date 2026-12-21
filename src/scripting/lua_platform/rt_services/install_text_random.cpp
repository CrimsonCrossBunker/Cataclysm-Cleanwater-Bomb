#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/bionics.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/global_vars.h"
#include "scripting/lua_platform/hook_registry.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/rng.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/char_health_ops.h"

static const efftype_id effect_sleep( "sleep" );

namespace cata::lua_platform::rt_services_detail
{

namespace
{

enum class progression_kind : int {
    mutation,
    spell,
    recipe,
    bionic
};

progression_kind parse_progression_kind( const std::string_view kind )
{
    if( kind == "mutation" ) {
        return progression_kind::mutation;
    }
    if( kind == "spell" ) {
        return progression_kind::spell;
    }
    if( kind == "recipe" ) {
        return progression_kind::recipe;
    }
    if( kind == "bionic" ) {
        return progression_kind::bionic;
    }
    throw std::invalid_argument(
        "services.progression.grant_random_missing kind must be mutation, spell, recipe, or bionic" );
}

// Match f_roll_remainder through its talker facade. In particular, talker
// has_recipe checks learned state; Character::has_recipe also considers books.
bool progression_candidate_missing( talker &target, const progression_kind kind,
                                    const std::string &id )
{
    switch( kind ) {
        case progression_kind::mutation:
            return !target.has_trait( trait_id( id ) );
        case progression_kind::spell:
            return target.get_spell_level( spell_id( id ) ) == -1;
        case progression_kind::recipe:
            return !target.has_recipe( recipe_id( id ) );
        case progression_kind::bionic:
            return !target.has_bionic( bionic_id( id ) );
    }
    return false;
}

std::string grant_progression_candidate( talker &target,
        const progression_kind kind,
        const std::string &id )
{
    switch( kind ) {
        case progression_kind::mutation: {
            const trait_id selected( id );
            target.set_mutation( selected );
            return selected->name();
        }
        case progression_kind::spell: {
            const spell_id selected( id );
            target.set_spell_level( selected, 1 );
            return selected->name.translated();
        }
        case progression_kind::recipe: {
            const recipe_id selected( id );
            target.learn_recipe( selected );
            return selected->result_name();
        }
        case progression_kind::bionic: {
            const bionic_id selected( id );
            target.add_bionic( selected );
            return selected->name.translated();
        }
    }
    throw std::invalid_argument( "services.progression received an unsupported kind" );
}

std::vector<int> platform_random_weights( const sol::table &weights )
{
    // The native weighted list has no row-count limit.  The selected row is
    // returned as int64, so retain only that representational boundary.
    constexpr std::size_t maximum_entries = static_cast<std::size_t>(
            std::numeric_limits<std::int64_t>::max() );
    const std::size_t count = require_dense_array(
                                  weights, "services.random.weighted_index weights",
                                  0, maximum_entries );
    std::vector<int> result;
    result.reserve( count );
    std::int64_t total_weight = 0;
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object raw_weight = weights.raw_get<sol::object>( index );
        if( !raw_weight.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "services.random.weighted_index weights must be native integers" );
        }
        const std::int64_t weight = raw_weight.as<std::int64_t>();
        if( weight < std::numeric_limits<int>::min() ||
            weight > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                "services.random.weighted_index weights exceed native integer bounds" );
        }
        if( weight > 0 ) {
            if( total_weight > std::numeric_limits<int>::max() - weight ) {
                throw std::invalid_argument(
                    "services.random.weighted_index total exceeds native integer bounds" );
            }
            total_weight += weight;
        }
        result.push_back( static_cast<int>( weight ) );
    }
    return result;
}

sol::optional<std::int64_t> platform_random_weighted_index(
    const std::vector<int> &weights,
    const ccb::sim::WorldRuntime *world )
{
    weighted_int_list<std::size_t> weighted_entries;
    for( std::size_t index = 0; index < weights.size(); ++index ) {
        // Keep the original 1-based row after the native list drops nonpositive weights.
        weighted_entries.add( index + 1, weights[index] );
    }
    const std::size_t *picked = weighted_entries.pick( ccb::sim::random::bits( world ) );
    if( picked == nullptr ) {
        return sol::nullopt;
    }
    return static_cast<std::int64_t>( *picked );
}

void require_snippet_key( std::string_view value,
                          const std::string_view api_name )
{
    if( value.empty() || value.size() > 512 ||
        value.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires 1 to 512 non-NUL bytes" );
    }
}

unsigned int next_snippet_seed( const std::weak_ptr<runtime> &weak )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( owner ) {
        require_hook_purity( owner.get(), "services.snippets" );
    }
    if( !owner || !owner->world_is_ready || owner->callback_depth <= 0 ) {
        throw std::runtime_error(
            "Platform snippet randomness is only available inside a runtime callback" );
    }
    return static_cast<unsigned int>( owner->random_engine() );
}

const ccb::sim::WorldRuntime *require_native_snippet_world( const std::weak_ptr<runtime> &weak )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( owner ) {
        require_hook_purity( owner.get(), "services.snippets" );
    }
    if( !owner || !owner->world_is_ready || owner->callback_depth <= 0 ) {
        throw std::runtime_error(
            "Native snippet randomness is only available inside a runtime callback" );
    }
    return owner->world_runtime;
}

sol::table snippet_record( sol::state_view state, const snippet_id &id )
{
    sol::table record = state.create_table();
    record["id"] = id.str();
    const std::optional<translation> text = SNIPPET.get_snippet_by_id( id );
    record["text"] = text ? text->translated() : std::string();
    const std::optional<translation> name = SNIPPET.get_name_by_id( id );
    if( name ) {
        record["name"] = name->translated();
    } else {
        record["name"] = sol::nil;
    }
    return record;
}

std::shared_ptr<runtime> require_random_runtime(
    const std::weak_ptr<runtime> &weak,
    const bool native_enchantment = false )
{
    const std::shared_ptr<runtime> owner = weak.lock();
    if( owner ) {
        require_hook_purity( owner.get(), "services.random" );
    }
    if( !owner || owner->callback_depth <= 0 ||
        ( !owner->world_is_ready && !( native_enchantment && owner->native_enchantment_random ) ) ) {
        throw std::runtime_error(
            "Platform gameplay randomness is only available inside a runtime callback" );
    }
    return owner;
}

std::int64_t platform_random_integer(
    const std::weak_ptr<runtime> &weak,
    const std::int64_t minimum,
    const std::int64_t maximum )
{
    if( minimum < std::numeric_limits<int>::min() ||
        maximum > std::numeric_limits<int>::max() || minimum > maximum ) {
        throw std::invalid_argument(
            "services.random.int requires an ordered range within native integer bounds" );
    }
    const std::shared_ptr<runtime> owner = require_random_runtime( weak );
    std::uniform_int_distribution<std::int64_t> distribution( minimum, maximum );
    return distribution( owner->random_engine );
}

void install_snippets_service( sol::state &lua, sol::table &services,
                               const service_install_context &ctx )
{
    const std::weak_ptr<runtime> &weak = ctx.weak;
    const auto &require_read = ctx.require_read;

    sol::table snippets = lua.create_table();
    snippets.set_function( "has_category", [require_read](
                               const std::string & category ) {
        require_read();
        require_snippet_key( category, "services.snippets.has_category" );
        return SNIPPET.has_category( category );
    } );
    snippets.set_function( "has", [require_read]( const std::string & id ) {
        require_read();
        require_snippet_key( id, "services.snippets.has" );
        return SNIPPET.has_snippet_with_id( snippet_id( id ) );
    } );
    snippets.set_function( "get", [require_read](
                               sol::this_state state, const std::string & id ) {
        require_read();
        require_snippet_key( id, "services.snippets.get" );
        sol::state_view lua_state( state );
        const snippet_id native_id( id );
        if( !SNIPPET.has_snippet_with_id( native_id ) ) {
            return sol::make_object( lua_state, sol::lua_nil );
        }
        return sol::make_object( lua_state, snippet_record( lua_state, native_id ) );
    } );
    snippets.set_function( "expand", [require_read, weak]( const std::string & text ) {
        require_read();
        if( text.size() > maximum_presentation_text_bytes ||
            text.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.snippets.expand text exceeds its native string limit" );
        }
        return SNIPPET.expand( text, next_snippet_seed( weak ) );
    } );
    snippets.set_function( "random", [require_read, weak](
                               sol::this_state state, const std::string & category ) {
        require_read();
        require_snippet_key( category, "services.snippets.random" );
        sol::state_view lua_state( state );
        const std::optional<translation> selected =
            SNIPPET.random_from_category( category, next_snippet_seed( weak ) );
        if( !selected ) {
            return sol::make_object( lua_state, sol::lua_nil );
        }
        return sol::make_object(
                   lua_state, SNIPPET.expand(
                       selected->translated(), next_snippet_seed( weak ) ) );
    } );
    snippets.set_function( "native_random", [require_read, weak](
                               sol::this_state state, const std::string & category ) {
        require_read();
        const ccb::sim::WorldRuntime *const world = require_native_snippet_world( weak );
        sol::state_view lua_state( state );
        const std::optional<translation> selected = SNIPPET.random_from_category( category, world );
        if( !selected ) {
            return sol::make_object( lua_state, sol::lua_nil );
        }
        return sol::make_object( lua_state, SNIPPET.expand( selected->translated(), world ) );
    } );
    snippets.set_function( "native_random_id", [require_read, weak](
                               const std::string & category ) {
        require_read();
        const ccb::sim::WorldRuntime *const world = require_native_snippet_world( weak );
        return std::string( SNIPPET.random_id_from_category( category, world ).str() );
    } );
    snippets.set_function( "native_expand", [require_read, weak]( const std::string & text ) {
        require_read();
        const ccb::sim::WorldRuntime *const world = require_native_snippet_world( weak );
        return SNIPPET.expand( text, world );
    } );
    snippets.set_function( "random_named", [require_read, weak](
                               sol::this_state state, const std::string & category ) {
        require_read();
        require_snippet_key( category, "services.snippets.random_named" );
        sol::state_view lua_state( state );
        const snippet_id selected = SNIPPET.random_id_from_category(
                                        category, next_snippet_seed( weak ) );
        if( selected.is_null() ) {
            return sol::make_object( lua_state, sol::lua_nil );
        }
        return sol::make_object( lua_state, snippet_record( lua_state, selected ) );
    } );
    services["snippets"] = std::move( snippets );
}

void install_text_service( sol::state &lua, sol::table &services,
                           const service_install_context &ctx )
{
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_read = ctx.require_read;

    const std::weak_ptr<runtime> &weak = ctx.weak;
    sol::table text_services = lua.create_table();
    text_services.set_function( "expand_for", [weak, require_read, runtime_generation,
            world_generation](
                                    sol::this_state state, const std::string & text,
                                    const sol::object & speaker_argument,
                                    const sol::object & interlocutor_argument,
                                    const sol::object & item_argument, const sol::object & context_argument,
                                    const sol::optional<bool> &fallback_to_avatar ) {
        require_read();
        sol::state_view lua_state( state );
        sol::optional<cata::lua_platform::game_handle> interlocutor_handle;
        if( interlocutor_argument.valid() && interlocutor_argument.get_type() != sol::type::nil ) {
            if( !interlocutor_argument.is<cata::lua_platform::game_handle>() ) {
                throw std::invalid_argument( "services.text.expand_for interlocutor must be a GameHandle or nil" );
            }
            interlocutor_handle = interlocutor_argument.as<cata::lua_platform::game_handle>();
        }
        sol::optional<std::string> item_id;
        if( item_argument.valid() && item_argument.get_type() != sol::type::nil ) {
            if( item_argument.get_type() != sol::type::string ) {
                throw std::invalid_argument( "services.text.expand_for item ID must be a string or nil" );
            }
            item_id = item_argument.as<std::string>();
        }
        const sol::optional<sol::table> context = cata::lua_platform::read_optional_table(
                context_argument, "services.text.expand_for context" );
        const bool use_avatar_fallback = fallback_to_avatar.value_or( false );
        const Creature *speaker = nullptr;
        if( speaker_argument.valid() && speaker_argument.get_type() != sol::type::nil ) {
            if( !speaker_argument.is<cata::lua_platform::game_handle>() ) {
                throw std::invalid_argument( "services.text.expand_for speaker must be a GameHandle or nil" );
            }
            const auto resolved = speaker_argument.as<cata::lua_platform::game_handle>().resolve_creature(
                                      runtime_generation(), world_generation() );
            if( !resolved ) {
                return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
            }
            speaker = resolved.value;
        } else if( !use_avatar_fallback ) {
            throw std::invalid_argument( "services.text.expand_for nil speaker requires avatar fallback" );
        }
        const Creature *interlocutor = nullptr;
        if( interlocutor_handle ) {
            const cata::lua_platform::native_handle_result<Creature> resolved =
                interlocutor_handle->resolve_creature(
                    runtime_generation(), world_generation() );
            if( !resolved ) {
                return cata::lua_platform::make_game_error_result(
                           lua_state, *resolved.error );
            }
            interlocutor = resolved.value;
        }
        global_variables::impl_t context_values;
        if( context ) {
            for( const auto &entry : *context ) {
                if( entry.first.get_type() != sol::type::string ) {
                    throw std::invalid_argument( "services.text.expand_for context keys must be strings" );
                }
                const std::string key = entry.first.as<std::string>();
                context_values.emplace( key, cata::lua_platform::script_diag_value_from_lua(
                                            entry.second, "services.text.expand_for context value",
                                            std::numeric_limits<std::size_t>::max(),
                                            cata::lua_platform::script_diag_value_read_policy::native_range ) );
            }
        }
        const_dialogue dialogue_context(
            speaker == nullptr ? nullptr : get_const_talker_for( *speaker ),
            interlocutor == nullptr ? nullptr : get_const_talker_for( *interlocutor ), {}, context_values );
        const std::shared_ptr<runtime> owner = weak.lock();
        ccb::sim::WorldRuntime *const world =
            ( speaker != nullptr && speaker->world() != nullptr ) ? speaker->world() :
            ( interlocutor != nullptr && interlocutor->world() != nullptr ) ? interlocutor->world() :
            ( owner ? owner->world_runtime : nullptr );
        const std::unique_ptr<const_talker> default_participant = use_avatar_fallback ?
            get_const_talker_for( world->u() ) :
            std::make_unique<const_talker>();
        std::string expanded = text;
        parse_tags(
            expanded, dialogue_context.has_alpha ?
            *dialogue_context.const_actor( false ) : *default_participant,
            dialogue_context.has_beta ?
            *dialogue_context.const_actor( true ) : *default_participant,
            dialogue_context,
            item_id && !item_id->empty() ?
            itype_id( *item_id ) : itype_id::NULL_ID() );
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object(
                       lua_state, std::move( expanded ) ) );
    } );
    services["text"] = std::move( text_services );
}

void install_lore_and_messages_services( sol::state &lua, sol::table &services,
        const service_install_context &ctx )
{
    const std::weak_ptr<runtime> &weak = ctx.weak;
    const auto &require_read = ctx.require_read;
    const auto &require_write = ctx.require_write;

    sol::table lore = lua.create_table();
    lore.set_function( "knows_snippet", [weak, require_read]( const std::string & id ) {
        require_read();
        require_snippet_key( id, "services.lore.knows_snippet" );
        const std::shared_ptr<runtime> owner = weak.lock();
        return owner && owner->world_runtime != nullptr &&
               owner->world_runtime->sim_ops() != nullptr &&
               owner->world_runtime->sim_ops()->has_seen_snippet( id );
    } );
    lore.set_function( "remember_snippet", [weak, require_write]( const std::string & id ) {
        require_write();
        require_snippet_key( id, "services.lore.remember_snippet" );
        const snippet_id native_id( id );
        if( !native_id.is_null() && !SNIPPET.has_snippet_with_id( native_id ) ) {
            throw std::invalid_argument(
                "services.lore.remember_snippet requires an existing identified snippet or the native null id" );
        }
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || owner->world_runtime == nullptr ||
            owner->world_runtime->sim_ops() == nullptr ) {
            return false;
        }
        const bool known = owner->world_runtime->sim_ops()->has_seen_snippet( native_id.str() );
        owner->world_runtime->sim_ops()->add_snippet( native_id.str() );
        return !known;
    } );
    lore.set_function( "known_snippets", [weak, require_read]( sol::this_state state ) {
        require_read();
        sol::state_view lua_state( state );
        const std::shared_ptr<runtime> owner = weak.lock();
        const std::vector<std::string> known =
            ( owner && owner->world_runtime != nullptr &&
              owner->world_runtime->sim_ops() != nullptr ) ?
            owner->world_runtime->sim_ops()->known_snippets() : std::vector<std::string> {};
        sol::table result = lua_state.create_table(
                                static_cast<int>( known.size() ), 0 );
        std::size_t index = 0;
        for( const std::string &id : known ) {
            result[++index] = id;
        }
        return result;
    } );
    services["lore"] = std::move( lore );

    const auto platform_message_type = []( const std::string_view name ) {
        return parse_platform_message_type( name, "services.messages" );
    };
    const auto add_audible_message = [weak, require_write,
                                      platform_message_type]( const std::string & message,
                                          const sol::optional<std::string> &type,
                                          const bool from_outdoors ) {
        require_write();
        if( message.size() > 8192 ||
            message.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.messages audible message exceeds its native string limit" );
        }
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner ) {
            throw std::runtime_error( "stale Platform runtime" );
        }
        Character &player = owner->world_runtime->u();
        if( player.has_effect( effect_sleep ) || player.is_deaf() ) {
            return false;
        }
        if( from_outdoors ) {
            const map &here = owner->world_runtime->current_map();
            const int depth = std::max( 0, -here.get_abs_sub().z() );
            if( depth > 0 ) {
                const double hearing = std::max(
                                           0.01, static_cast<double>( ccb::domains::character::hearing_ability( player ) ) );
                const int denominator = std::max(
                                            1, static_cast<int>( std::ceil(
                                                    2.0 * depth / hearing ) ) );
                std::uniform_int_distribution<int> distribution( 1, denominator );
                if( distribution( owner->random_engine ) != 1 ) {
                    return false;
                }
            }
        }
        player.add_msg_if_player(
            game_message_params( platform_message_type(
                                     type.value_or( "neutral" ) ) ), message );
        return true;
    };
    sol::table platform_messages = services["messages"];
    platform_messages.set_function( "add", [weak, platform_message_type](
                                        const std::string & message, const sol::optional<std::string> &type ) {
        const std::shared_ptr<runtime> owner = weak.lock();
        if( !owner || !owner->world_is_ready ) {
            throw std::runtime_error(
                "services.messages.add is only available after world_ready" );
        }
        require_hook_purity( owner.get(), "services.messages.add" );
        if( message.size() > 8192 || message.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.messages.add message exceeds its native string limit" );
        }
        ccb::sim::messages::push( owner->world_runtime,
                                  game_message_params( platform_message_type(
                                              type.value_or( "neutral" ) ) ), message );
        return true;
    } );
    platform_messages.set_function( "add_if_audible", [add_audible_message](
                                        const std::string & message, const sol::optional<std::string> &type ) {
        return add_audible_message( message, type, false );
    } );
    platform_messages.set_function( "add_from_outdoors", [add_audible_message](
                                        const std::string & message, const sol::optional<std::string> &type ) {
        return add_audible_message( message, type, true );
    } );
    services["messages"] = std::move( platform_messages );
}

void install_random_core_functions( sol::table &random,
                                    const std::weak_ptr<runtime> &weak )
{
    random.set_function( "int", [weak]( const std::int64_t minimum,
                                        const std::int64_t maximum ) {
        return platform_random_integer( weak, minimum, maximum );
    } );
    random.set_function( "native_int", [weak]( const std::int64_t minimum,
            const std::int64_t maximum ) {
        if( minimum < std::numeric_limits<int>::min() ||
            minimum > std::numeric_limits<int>::max() ||
            maximum < std::numeric_limits<int>::min() ||
            maximum > std::numeric_limits<int>::max() || minimum > maximum ) {
            throw std::invalid_argument(
                "services.random.native_int requires an ordered range within native integer bounds" );
        }
        const std::shared_ptr<runtime> owner = require_random_runtime( weak, true );
        return ccb::sim::random::range( owner->world_runtime, static_cast<int>( minimum ),
                                        static_cast<int>( maximum ) );
    } );
    random.set_function( "native_float", [weak]( const double minimum,
            const double maximum ) {
        const std::shared_ptr<runtime> owner = require_random_runtime( weak, true );
        // Reuse the native distribution, reversed-range handling, diagnostics
        // and draw count instead of advancing the Mod's isolated stream.
        return rng_float( owner->world_runtime, minimum, maximum );
    } );
    random.set_function( "native_probability", [weak]( const double numerator,
            const double denominator ) {
        const std::shared_ptr<runtime> owner = require_random_runtime( weak, true );
        return ccb::sim::random::ratio( owner->world_runtime, numerator, denominator );
    } );
    random.set_function( "weighted_index", [weak]( const sol::table & weights ) {
        const std::vector<int> native_weights = platform_random_weights( weights );
        const std::shared_ptr<runtime> owner = require_random_runtime( weak );
        return platform_random_weighted_index( native_weights, owner->world_runtime );
    } );
    random.set_function( "chance", [weak]( const std::int64_t numerator,
                                           const std::int64_t denominator ) {
        const std::shared_ptr<runtime> owner = require_random_runtime( weak );
        if( denominator <= 0 || denominator > 1000000000LL || numerator < 0 ||
            numerator > denominator ) {
            throw std::invalid_argument(
                "services.random.chance requires 0 <= numerator <= denominator <= 1000000000" );
        }
        if( numerator == 0 ) {
            return false;
        }
        if( numerator == denominator ) {
            return true;
        }
        std::uniform_int_distribution<std::int64_t> distribution( 1, denominator );
        return distribution( owner->random_engine ) <= numerator;
    } );
}

void install_random_sampling_functions( sol::table &random,
                                        const std::weak_ptr<runtime> &weak )
{
    random.set_function( "one_in", [weak]( const double raw_denominator ) {
        const std::shared_ptr<runtime> owner = require_random_runtime( weak );
        const double truncated = std::trunc( raw_denominator );
        if( !std::isfinite( truncated ) || truncated < std::numeric_limits<int>::min() ||
            truncated > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument(
                "services.random.one_in requires a finite denominator within native bounds" );
        }
        const std::int64_t denominator = static_cast<std::int64_t>( truncated );
        if( denominator <= 1 ) {
            return true;
        }
        std::uniform_int_distribution<std::int64_t> distribution( 0, denominator - 1 );
        return distribution( owner->random_engine ) == 0;
    } );
    random.set_function( "probability", [weak]( const double numerator,
            const double denominator ) {
        const std::shared_ptr<runtime> owner = require_random_runtime( weak );
        if( !std::isfinite( numerator ) || !std::isfinite( denominator ) ||
            denominator <= 0.0 || numerator < 0.0 || numerator > denominator ) {
            throw std::invalid_argument(
                "services.random.probability requires finite 0 <= numerator <= denominator" );
        }
        if( numerator == 0.0 ) {
            return false;
        }
        if( numerator == denominator ) {
            return true;
        }
        std::uniform_real_distribution<double> distribution( 0.0, 1.0 );
        return distribution( owner->random_engine ) <= numerator / denominator;
    } );
    random.set_function( "sample_integers", [weak](
                             sol::this_state state, const std::int64_t minimum, const std::int64_t maximum,
                             const std::int64_t requested_count, const sol::optional<bool> &with_replacement ) {
        if( minimum < -1000000000LL || maximum > 1000000000LL || minimum > maximum ||
            requested_count < 0 || requested_count > 1024 ) {
            throw std::invalid_argument(
                "services.random.sample_integers requires an ordered bounded range and 0..1024 samples" );
        }
        const bool replace = with_replacement.value_or( false );
        const std::uint64_t population = static_cast<std::uint64_t>( maximum - minimum ) + 1;
        if( !replace && static_cast<std::uint64_t>( requested_count ) > population ) {
            throw std::invalid_argument(
                "services.random.sample_integers cannot exceed the range without replacement" );
        }
        const std::shared_ptr<runtime> owner = require_random_runtime( weak );
        std::uniform_int_distribution<std::int64_t> distribution( minimum, maximum );
        sol::state_view lua_state( state );
        sol::table result = lua_state.create_table( requested_count, 0 );
        std::unordered_set<std::int64_t> selected;
        for( std::int64_t index = 1; index <= requested_count; ++index ) {
            std::int64_t value = distribution( owner->random_engine );
            if( !replace ) {
                while( !selected.insert( value ).second ) {
                    value = distribution( owner->random_engine );
                }
            }
            result[index] = value;
        }
        return result;
    } );
    random.set_function( "contested", [weak]( const double check,
            const double difficulty, const sol::optional<std::int64_t> &optional_die_size ) {
        const std::int64_t die_size = optional_die_size.value_or( 10 );
        if( !std::isfinite( check ) || !std::isfinite( difficulty ) ||
            die_size <= 0 || die_size > 1000000000LL ) {
            throw std::invalid_argument(
                "services.random.contested requires finite values and a die size within 1..1000000000" );
        }
        return static_cast<double>( platform_random_integer( weak, 1, die_size ) ) + check > difficulty;
    } );
}

void install_progression_service( sol::state &lua, sol::table &services,
                                  const service_install_context &ctx )
{
    const std::weak_ptr<runtime> &weak = ctx.weak;
    const auto &runtime_generation = ctx.runtime_generation;
    const auto &world_generation = ctx.world_generation;
    const auto &require_write = ctx.require_write;

    sol::table progression = lua.create_table();
    progression.set_function( "grant_random_missing",
                              [require_write, weak, runtime_generation, world_generation](
                                  sol::this_state state,
                                  const cata::lua_platform::game_handle & handle,
                                  const std::string & raw_kind,
                                  const sol::table & ids ) {
        require_write();
        const progression_kind kind = parse_progression_kind( raw_kind );
        const std::size_t count = require_dense_array(
                                      ids, "services.progression.grant_random_missing ids", 1, 64 );
        std::vector<std::string> candidates;
        candidates.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object raw_id = ids.raw_get<sol::object>( index );
            if( !raw_id.is<cata::lua_platform::script_game_id>() ) {
                throw std::invalid_argument(
                    "services.progression.grant_random_missing ids must be typed GameIds" );
            }
            const cata::lua_platform::script_game_id &id =
                raw_id.as<cata::lua_platform::script_game_id>();
            if( id.kind() != raw_kind || id.value().size() > 256 || !id.is_valid() ) {
                throw std::invalid_argument(
                    "services.progression.grant_random_missing ids must be valid same-kind GameIds no longer than 256 bytes" );
            }
            candidates.push_back( id.value() );
        }

        sol::state_view lua_state( state );
        const cata::lua_platform::native_handle_result<Creature> resolved =
            handle.resolve_creature( runtime_generation(), world_generation() );
        if( !resolved ) {
            return cata::lua_platform::make_game_error_result( lua_state, *resolved.error );
        }
        Character *character = resolved.value->as_character();
        if( character == nullptr ) {
            return cata::lua_platform::make_game_error_result( lua_state, {
                "wrong_target", "services.progression.grant_random_missing requires a character handle"
            } );
        }
        const std::unique_ptr<talker> target = talker::create( *character );

        std::vector<std::size_t> missing;
        missing.reserve( candidates.size() );
        for( std::size_t index = 0; index < candidates.size(); ++index ) {
            if( progression_candidate_missing( *target, kind, candidates[index] ) ) {
                // Preserve every source row, including duplicate IDs, as a separate
                // equally weighted candidate, just as f_roll_remainder does.
                missing.push_back( index );
            }
        }

        sol::table result = lua_state.create_table();
        result["granted"] = false;
        if( !missing.empty() ) {
            const std::shared_ptr<runtime> owner = require_random_runtime( weak );
            const std::size_t selected_index = static_cast<std::size_t>(
                                                   ccb::sim::random::range( owner->world_runtime, 0, static_cast<int>( missing.size() - 1 ) ) );
            const std::string &selected_id = candidates[missing[selected_index]];
            const std::string name = grant_progression_candidate( *target, kind, selected_id );
            result["granted"] = true;
            result["id"] = cata::lua_platform::script_game_id( raw_kind, selected_id );
            result["name"] = name;
        }
        return cata::lua_platform::make_game_value_result(
                   lua_state, sol::make_object( lua_state, std::move( result ) ) );
    } );
    services["progression"] = std::move( progression );
}

} // namespace

void install_services_text_random( sol::state &lua, sol::table &services,
                                   const service_install_context &ctx )
{
    install_snippets_service( lua, services, ctx );
    install_text_service( lua, services, ctx );
    install_lore_and_messages_services( lua, services, ctx );

    // Platform owns an isolated gameplay random stream backed by the runtime's
    // deterministic generator.
    sol::table random = services["random"];
    install_random_core_functions( random, ctx.weak );
    install_random_sampling_functions( random, ctx.weak );
    services["random"] = std::move( random );

    install_progression_service( lua, services, ctx );
}

} // namespace cata::lua_platform::rt_services_detail

#endif // CATA_ENABLE_LUA_PLATFORM
