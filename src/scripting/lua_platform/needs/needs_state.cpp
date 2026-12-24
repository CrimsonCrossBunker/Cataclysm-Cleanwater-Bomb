#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_needs.h"

extern "C" {
#include <lua.h>
}
#include "domains/character/stomach.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"

#include "scripting/lua_platform/needs/needs_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"

namespace cata::lua_platform::needs_detail
{
namespace
{
morale_type require_morale_id(
    const script_game_id &id, const std::string &api_name )
{
    if( id.kind() != "morale" || !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<morale>" );
    }
    return morale_type( id.value() );
}

sol::table morale_state(
    sol::state_view lua, const Character &character,
    const sol::optional<script_game_id> &requested_type,
    const std::string &api_name )
{
    sol::table result = lua.create_table();
    result["total"] = character.get_morale_level();
    if( requested_type ) {
        const morale_type native_type =
            require_morale_id( *requested_type, api_name );
        result["type"] = *requested_type;
        result["type_bonus"] =
            character.has_morale( native_type );
    }
    return result;
}

struct morale_add_options {
    int maximum_bonus = 0;
    script_time_duration duration =
        script_time_duration::from_native( 1_hours );
    script_time_duration decay_start =
        script_time_duration::from_native( 30_minutes );
    bool capped = false;
};

morale_add_options read_morale_add_options(
    const sol::optional<sol::table> &requested )
{
    morale_add_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.needs.add_morale option names must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key == "maximum_bonus" ) {
            if( !entry.second.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.needs.add_morale maximum_bonus must be an integer" );
            }
            const lua_Integer value = entry.second.as<lua_Integer>();
            if( value < -maximum_morale_magnitude ||
                value > maximum_morale_magnitude ) {
                throw std::invalid_argument(
                    "services.needs.add_morale maximum_bonus must be within "
                    "-1000000..1000000" );
            }
            result.maximum_bonus = static_cast<int>( value );
        } else if( key == "duration" || key == "decay_start" ) {
            if( !entry.second.is<script_time_duration>() ) {
                throw std::invalid_argument(
                    "services.needs.add_morale option '" + key +
                    "' must be a TimeDuration" );
            }
            const script_time_duration value =
                entry.second.as<script_time_duration>();
            if( value.to_native() < 0_turns ||
                value.to_native() > 10000_days ) {
                throw std::invalid_argument(
                    "services.needs.add_morale option '" + key +
                    "' must be within 0 turns..10000 days" );
            }
            if( key == "duration" ) {
                result.duration = value;
            } else {
                result.decay_start = value;
            }
        } else if( key == "capped" ) {
            if( !entry.second.is<bool>() ) {
                throw std::invalid_argument(
                    "services.needs.add_morale capped must be a boolean" );
            }
            result.capped = entry.second.as<bool>();
        } else {
            throw std::invalid_argument(
                "services.needs.add_morale received unknown option '" +
                key + "'" );
        }
    }
    return result;
}

struct sleep_adjustments {
    std::optional<script_time_duration> daily;
    std::optional<script_time_duration> continuous;
};

sleep_adjustments read_sleep_adjustments(
    const sol::table &requested )
{
    sleep_adjustments result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.needs.modify_sleep option keys "
                "must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "daily" && key != "continuous" ) {
            throw std::invalid_argument(
                "services.needs.modify_sleep received unknown option '" +
                key + "'" );
        }
        if( !entry.second.is<script_time_duration>() ) {
            throw std::invalid_argument(
                "services.needs.modify_sleep option '" + key +
                "' must be a TimeDuration" );
        }
        const script_time_duration value =
            entry.second.as<script_time_duration>();
        if( value.turns() < -maximum_sleep_adjustment_turns ||
            value.turns() > maximum_sleep_adjustment_turns ) {
            throw std::invalid_argument(
                "services.needs.modify_sleep option '" + key +
                "' cannot exceed 366 days in magnitude" );
        }
        if( key == "daily" ) {
            result.daily = value;
        } else {
            result.continuous = value;
        }
    }
    if( !result.daily && !result.continuous ) {
        throw std::invalid_argument(
            "services.needs.modify_sleep requires "
            "at least one adjustment" );
    }
    return result;
}

struct health_adjustments {
    std::optional<int> lifestyle;
    std::optional<int> daily_health;
};

health_adjustments read_health_adjustments(
    const sol::table &requested )
{
    health_adjustments result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.needs.set_health option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "lifestyle" && key != "daily_health" ) {
            throw std::invalid_argument(
                "services.needs.set_health received unknown option '" +
                key + "'" );
        }
        if( !entry.second.is<int>() ) {
            throw std::invalid_argument(
                "services.needs.set_health option '" + key +
                "' must be an integer" );
        }
        const int value = entry.second.as<int>();
        if( value < -200 || value > 200 ) {
            throw std::invalid_argument(
                "services.needs.set_health option '" + key +
                "' must be within -200..200" );
        }
        if( key == "lifestyle" ) {
            result.lifestyle = value;
        } else {
            result.daily_health = value;
        }
    }
    if( !result.lifestyle && !result.daily_health ) {
        throw std::invalid_argument(
            "services.needs.set_health requires "
            "at least one adjustment" );
    }
    return result;
}

struct health_deltas {
    std::optional<int> lifestyle;
    std::optional<int> daily_health;
    std::optional<int> daily_health_cap;
    std::optional<int> health_tally;
};

health_deltas read_health_deltas(
    const sol::table &requested )
{
    health_deltas result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.needs.modify_health option keys "
                "must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "lifestyle" && key != "daily_health" &&
            key != "daily_health_cap" &&
            key != "health_tally" ) {
            throw std::invalid_argument(
                "services.needs.modify_health received unknown option '" +
                key + "'" );
        }
        if( !entry.second.is<int>() ) {
            throw std::invalid_argument(
                "services.needs.modify_health option '" + key +
                "' must be an integer" );
        }
        const int value = entry.second.as<int>();
        const int maximum =
            key == "health_tally" ?
            maximum_need_magnitude : 200;
        if( value < -maximum || value > maximum ) {
            throw std::invalid_argument(
                "services.needs.modify_health option '" + key +
                "' exceeds its supported magnitude" );
        }
        if( key == "lifestyle" ) {
            result.lifestyle = value;
        } else if( key == "daily_health" ) {
            result.daily_health = value;
        } else if( key == "daily_health_cap" ) {
            result.daily_health_cap = value;
        } else {
            result.health_tally = value;
        }
    }
    if( !result.lifestyle && !result.daily_health &&
        !result.daily_health_cap && !result.health_tally ) {
        throw std::invalid_argument(
            "services.needs.modify_health requires "
            "at least one adjustment" );
    }
    if( result.daily_health.has_value() !=
        result.daily_health_cap.has_value() ) {
        throw std::invalid_argument(
            "services.needs.modify_health daily_health and "
            "daily_health_cap must be provided together" );
    }
    return result;
}

} // namespace

sol::table get_morale(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.needs.morale";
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
                   state, morale_state(
                       state, *character, requested_type,
                       std::string( api_name ) ) ) );
}

sol::table add_morale(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_type, const int bonus,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.needs.add_morale";
    if( bonus < -maximum_morale_magnitude ||
        bonus > maximum_morale_magnitude ) {
        throw std::invalid_argument(
            "services.needs.add_morale bonus must be within -1000000..1000000" );
    }
    const morale_type native_type =
        require_morale_id( requested_type,
                           std::string( api_name ) );
    const morale_add_options options =
        read_morale_add_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::optional<script_game_id> type_for_snapshot =
        requested_type;
    sol::table before = morale_state(
                            state, *character, type_for_snapshot,
                            std::string( api_name ) );
    character->add_morale(
        native_type, bonus, options.maximum_bonus,
        options.duration.to_native(),
        options.decay_start.to_native(), options.capped );
    sol::table value = state.create_table();
    value["type"] = requested_type;
    value["bonus"] = bonus;
    value["maximum_bonus"] = options.maximum_bonus;
    value["duration"] = options.duration;
    value["decay_start"] = options.decay_start;
    value["capped"] = options.capped;
    value["before"] = std::move( before );
    value["after"] = morale_state(
                         state, *character, type_for_snapshot,
                         std::string( api_name ) );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table remove_morale(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.needs.remove_morale";
    const morale_type native_type =
        require_morale_id( requested_type,
                           std::string( api_name ) );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::optional<script_game_id> type_for_snapshot =
        requested_type;
    sol::table before = morale_state(
                            state, *character, type_for_snapshot,
                            std::string( api_name ) );
    ccb::domains::character::rem_morale( *character,  native_type );
    sol::table value = state.create_table();
    value["type"] = requested_type;
    value["before"] = std::move( before );
    value["after"] = morale_state(
                         state, *character, type_for_snapshot,
                         std::string( api_name ) );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table clear_morale(
    sol::this_state lua, const game_handle &handle,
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
    sol::optional<script_game_id> no_type;
    sol::table before = morale_state(
                            state, *character, no_type,
                            "services.needs.clear_morale" );
    character->clear_morale();
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = morale_state(
                         state, *character, no_type,
                         "services.needs.clear_morale" );
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table modify_sleep(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested_adjustments,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const sleep_adjustments adjustments =
        read_sleep_adjustments( requested_adjustments );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    sol::table before =
        snapshot_needs( state, *character );
    if( adjustments.daily ) {
        ccb::domains::character::mod_daily_sleep( *character,
                adjustments.daily->to_native() );
    }
    if( adjustments.continuous ) {
        ccb::domains::character::mod_continuous_sleep( *character,
                adjustments.continuous->to_native() );
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_needs( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table reset_sleep(
    sol::this_state lua, const game_handle &handle,
    const std::string &scope,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( scope != "daily" && scope != "continuous" &&
        scope != "all" ) {
        throw std::invalid_argument(
            "services.needs.reset_sleep scope must be "
            "'daily', 'continuous', or 'all'" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    sol::table before =
        snapshot_needs( state, *character );
    if( scope == "daily" || scope == "all" ) {
        ccb::domains::character::reset_daily_sleep( *character );
    }
    if( scope == "continuous" || scope == "all" ) {
        ccb::domains::character::reset_continuous_sleep( *character );
    }
    sol::table value = state.create_table();
    value["scope"] = scope;
    value["before"] = std::move( before );
    value["after"] =
        snapshot_needs( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_health(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested_adjustments,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const health_adjustments adjustments =
        read_health_adjustments( requested_adjustments );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    sol::table before =
        snapshot_needs( state, *character );
    if( adjustments.lifestyle ) {
        ccb::domains::character::set_lifestyle( *character,  *adjustments.lifestyle );
    }
    if( adjustments.daily_health ) {
        ccb::domains::character::set_daily_health( *character,
                *adjustments.daily_health );
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_needs( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table modify_health(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested_deltas,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const health_deltas deltas =
        read_health_deltas( requested_deltas );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    sol::table before =
        snapshot_needs( state, *character );
    if( deltas.lifestyle ) {
        ccb::domains::character::mod_livestyle( *character,  *deltas.lifestyle );
    }
    if( deltas.daily_health ) {
        character->mod_daily_health(
            *deltas.daily_health,
            *deltas.daily_health_cap );
    }
    if( deltas.health_tally ) {
        ccb::domains::character::mod_health_tally( *character,
                *deltas.health_tally );
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] =
        snapshot_needs( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}


} // namespace cata::lua_platform::needs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
