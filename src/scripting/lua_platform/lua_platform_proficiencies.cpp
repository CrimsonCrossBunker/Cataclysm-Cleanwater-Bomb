#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_proficiencies.h"

#include "domains/systems/calendar.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "domains/character/proficiency.h"

#include "scripting/lua_platform/proficiencies/proficiencies_internal.h"
#include "domains/character/char_progression_social_ops.h"

namespace cata::lua_platform
{
using namespace proficiencies_detail;

namespace
{
constexpr int default_state_limit = 128;
constexpr int maximum_state_limit = 256;
constexpr int maximum_state_offset = 1000000;

bool is_learning(
    const Character &character, const proficiency_id &id )
{
    const std::vector<proficiency_id> learning =
        ccb::domains::character::learning_proficiencies( character );
    return std::find( learning.begin(), learning.end(), id ) !=
           learning.end();
}

sol::table snapshot_state(
    sol::state_view lua, const Character &character,
    const proficiency &definition )
{
    const proficiency_id id = definition.prof_id();
    const bool known = character.has_proficiency( id );
    const bool learning = !known && is_learning( character, id );
    const bool prerequisites_met =
        ccb::domains::character::has_prof_prereqs( character,  id );
    const time_duration practiced =
        ccb::domains::character::get_proficiency_practiced_time( character,  id );
    sol::table result = lua.create_table();
    result["id"] = script_game_id(
                       "proficiency", id.str() );
    result["name"] = definition.name();
    result["known"] = known;
    result["learning"] = learning;
    result["practice"] =
        character.get_proficiency_practice( id );
    result["practiced"] =
        script_time_duration::from_native( practiced );
    result["remaining"] =
        script_time_duration::from_native(
            known ? 0_seconds :
            ccb::domains::character::proficiency_training_needed( character,  id ) );
    result["prerequisites_met"] = prerequisites_met;
    result["can_practice"] =
        !known && definition.can_learn() && prerequisites_met;
    result["ignore_focus"] = definition.ignore_focus();
    return result;
}

struct state_list_options {
    int offset = 0;
    int limit = default_state_limit;
    bool include_known = true;
    bool include_learning = true;
    bool include_unstarted = true;
};

state_list_options read_state_list_options(
    const sol::optional<sol::table> &requested )
{
    state_list_options result;
    if( requested ) {
        result.offset = requested->get_or(
                            "offset", result.offset );
        result.limit = requested->get_or(
                           "limit", result.limit );
        result.include_known = requested->get_or(
                                   "include_known",
                                   result.include_known );
        result.include_learning = requested->get_or(
                                      "include_learning",
                                      result.include_learning );
        result.include_unstarted = requested->get_or(
                                       "include_unstarted",
                                       result.include_unstarted );
    }
    if( result.offset < 0 || result.offset > maximum_state_offset ) {
        throw std::invalid_argument(
            "services.proficiencies.list offset "
            "must be within 0..1000000" );
    }
    if( result.limit < 0 ) {
        throw std::invalid_argument(
            "services.proficiencies.list limit cannot be negative" );
    }
    result.limit = std::min(
                       result.limit, maximum_state_limit );
    return result;
}

std::vector<const proficiency *> character_definitions(
    const Character &character, const state_list_options &options )
{
    const std::vector<proficiency> &all = proficiency::get_all();
    std::vector<const proficiency *> result;
    result.reserve( all.size() );
    for( const proficiency &definition : all ) {
        const proficiency_id id = definition.prof_id();
        const bool known = character.has_proficiency( id );
        const bool learning = !known && is_learning( character, id );
        if( ( known && !options.include_known ) ||
            ( learning && !options.include_learning ) ||
            ( !known && !learning && !options.include_unstarted ) ) {
            continue;
        }
        result.push_back( &definition );
    }
    std::sort(
        result.begin(), result.end(),
    []( const proficiency * lhs, const proficiency * rhs ) {
        // IDs retain byte order independently of the UI locale.
        // NOLINTNEXTLINE(cata-use-localized-sorting)
        return lhs->prof_id().str() < rhs->prof_id().str();
    } );
    return result;
}

sol::table list_states(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const state_list_options options =
        read_state_list_options( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const std::vector<const proficiency *> definitions =
        character_definitions( *character, options );
    const std::size_t first = std::min<std::size_t>(
                                  options.offset, definitions.size() );
    const std::size_t last = std::min<std::size_t>(
                                 first + options.limit, definitions.size() );
    sol::table items = state.create_table(
                           static_cast<int>( last - first ), 0 );
    for( std::size_t index = first; index < last; ++index ) {
        items[index - first + 1] =
            snapshot_state(
                state, *character, *definitions[index] );
    }
    sol::table value = state.create_table();
    value["items"] = std::move( items );
    value["offset"] = options.offset;
    value["limit"] = options.limit;
    value["total"] = definitions.size();
    value["returned"] = last - first;
    value["has_more"] = last < definitions.size();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_proficiency_id(
        requested_id, "services.proficiencies.get" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, snapshot_state(
                       state, *character,
                       proficiency_id(
                           requested_id.value() ).obj() ) ) );
}

sol::table has_id_text_state(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested_id_text,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    // Native has_proficiency constructs a proficiency_id from raw str_or_var
    // text and checks Character's learned set without requiring a registered
    // definition.  Preserve false for unknown IDs instead of validating a
    // GameId and turning this predicate into an error.
    const bool known = character->has_proficiency(
                           proficiency_id( requested_id_text ) );
    return make_game_value_result(
               state, sol::make_object( state, known ) );
}

struct grant_options {
    bool ignore_requirements = false;
    bool recursive = false;
};

grant_options read_grant_options(
    const sol::optional<sol::table> &requested )
{
    grant_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.proficiencies.grant option keys "
                "must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "ignore_requirements" && key != "recursive" ) {
            throw std::invalid_argument(
                "services.proficiencies.grant received unknown option '" +
                key + "'" );
        }
        if( !entry.second.is<bool>() ) {
            throw std::invalid_argument(
                "services.proficiencies.grant option '" + key +
                "' must be a boolean" );
        }
        if( key == "ignore_requirements" ) {
            result.ignore_requirements =
                entry.second.as<bool>();
        } else {
            result.recursive = entry.second.as<bool>();
        }
    }
    return result;
}

sol::table grant_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_proficiency_id(
        requested_id, "services.proficiencies.grant" );
    const grant_options options =
        read_grant_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const proficiency_id id( requested_id.value() );
    const proficiency &definition = id.obj();
    sol::table before =
        snapshot_state( state, *character, definition );
    const bool known_before = character->has_proficiency( id );
    if( !known_before ) {
        character->add_proficiency(
            id, options.ignore_requirements, options.recursive );
        if( character->has_proficiency( id ) ) {
            ccb::domains::character::set_proficiency_practiced_time( *character,
                    id, to_turns<int>( definition.time_to_learn() ) );
        }
    }
    const bool known_after = character->has_proficiency( id );
    sol::table value = state.create_table();
    value["changed"] = known_after != known_before;
    value["accepted"] = known_after;
    value["before"] = std::move( before );
    value["after"] =
        snapshot_state( state, *character, definition );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table remove_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_proficiency_id(
        requested_id, "services.proficiencies.remove" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const proficiency_id id( requested_id.value() );
    const proficiency &definition = id.obj();
    sol::table before =
        snapshot_state( state, *character, definition );
    const bool known_before = character->has_proficiency( id );
    const bool learning_before = is_learning( *character, id );
    ccb::domains::character::lose_proficiency( *character,  id );
    const bool known_after = character->has_proficiency( id );
    const bool learning_after = is_learning( *character, id );
    sol::table value = state.create_table();
    value["changed"] =
        known_before != known_after ||
        learning_before != learning_after;
    value["before"] = std::move( before );
    value["after"] =
        snapshot_state( state, *character, definition );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table practice_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const script_time_duration &requested_amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_proficiency_id(
        requested_id, "services.proficiencies.practice" );
    if( requested_amount.turns() <= 0 ) {
        throw std::invalid_argument(
            "services.proficiencies.practice amount "
            "must be positive" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const proficiency_id id( requested_id.value() );
    const proficiency &definition = id.obj();
    sol::table before =
        snapshot_state( state, *character, definition );
    const int focus_before = character->get_focus();
    const bool learned = character->practice_proficiency(
                             id, requested_amount.to_native() );
    sol::table value = state.create_table();
    value["learned"] = learned;
    value["focus_before"] = focus_before;
    value["focus_after"] = character->get_focus();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_state( state, *character, definition );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_progress_state(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_id,
    const script_time_duration &requested_progress,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation, const bool validate_progress )
{
    require_proficiency_id( requested_id, validate_progress ?
                            "services.proficiencies.set_progress" :
                            "services.proficiencies.set_practiced_time" );
    if( validate_progress && requested_progress.turns() < 0 ) {
        throw std::invalid_argument(
            "services.proficiencies.set_progress progress "
            "cannot be negative" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const proficiency_id id( requested_id.value() );
    const proficiency &definition = id.obj();
    const time_duration progress =
        requested_progress.to_native();
    const time_duration total = definition.time_to_learn();
    if( validate_progress && progress > total ) {
        throw std::invalid_argument(
            "services.proficiencies.set_progress progress "
            "cannot exceed time_to_learn" );
    }
    if( validate_progress && progress == total &&
        !ccb::domains::character::has_prof_prereqs( *character,  id ) ) {
        throw std::invalid_argument(
            "services.proficiencies.set_progress cannot complete "
            "a proficiency with unmet prerequisites" );
    }

    sol::table before =
        snapshot_state( state, *character, definition );
    ccb::domains::character::set_proficiency_practiced_time( *character,
            id, to_turns<int>( progress ) );
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_state( state, *character, definition );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

void register_proficiency_definition_functions(
    sol::table &proficiencies,
    const std::function<void()> &require_read )
{
    proficiencies.set_function(
        "definitions",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_definitions( lua_state, options );
    } );
    proficiencies.set_function(
        "definition",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_definition( lua_state, id );
    } );
    proficiencies.set_function(
        "categories",
        [require_read]( sol::this_state lua_state,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_categories( lua_state, options );
    } );
    proficiencies.set_function(
        "category",
        [require_read]( sol::this_state lua_state,
    const script_game_id & id ) {
        require_read();
        return get_category( lua_state, id );
    } );
}

} // namespace

void install_proficiency_api(
    sol::table &services,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::state_view lua( services.lua_state() );
    sol::table proficiencies = lua.create_table();
    register_proficiency_definition_functions( proficiencies, require_read );
    proficiencies.set_function(
        "list",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        return list_states(
                   lua_state, handle, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    proficiencies.set_function(
        "get",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_read();
        return get_state(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    proficiencies.set_function(
        "has_id_text",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & id_text ) {
        require_read();
        return has_id_text_state(
                   lua_state, handle, id_text,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    proficiencies.set_function(
        "grant",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const sol::optional<sol::table> &options ) {
        require_write();
        return grant_state(
                   lua_state, handle, id, options,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    proficiencies.set_function(
        "remove",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & id ) {
        require_write();
        return remove_state(
                   lua_state, handle, id,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    proficiencies.set_function(
        "practice",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const script_time_duration & amount ) {
        require_write();
        return practice_state(
                   lua_state, handle, id, amount,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    proficiencies.set_function(
        "set_progress",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const script_time_duration & progress ) {
        require_write();
        return set_progress_state(
                   lua_state, handle, id, progress,
                   current_runtime_generation(),
                   current_world_generation(), true );
    } );
    proficiencies.set_function(
        "set_practiced_time",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & id,
    const script_time_duration & progress ) {
        require_write();
        return set_progress_state(
                   lua_state, handle, id, progress,
                   current_runtime_generation(),
                   current_world_generation(), false );
    } );
    services["proficiencies"] = std::move( proficiencies );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
