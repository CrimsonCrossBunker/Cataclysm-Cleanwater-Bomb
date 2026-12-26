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

namespace cata::lua_platform::needs_detail
{
namespace
{
void require_vitamin_id(
    const script_game_id &id, const std::string_view api_name )
{
    if( id.kind() != "vitamin" || !id.is_valid() ) {
        throw std::invalid_argument(
            std::string( api_name ) +
            " requires a valid GameId<vitamin>" );
    }
}

sol::table snapshot_gut_vitamin(
    sol::state_view lua, const Character &character,
    const vitamin_id &id )
{
    sol::table result = lua.create_table();
    result["id"] = script_game_id( "vitamin", id.str() );
    result["amount"] = character.metabolism().guts.get_vitamin( id );
    return result;
}

} // namespace

sol::table set_calories(
    sol::this_state lua, const game_handle &handle,
    const int requested_kcal,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_kcal < 0 ||
        requested_kcal > maximum_stored_kcal ) {
        throw std::invalid_argument(
            "services.needs.set_calories kcal "
            "must be within 0..2000000" );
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
    character->set_stored_kcal( requested_kcal );
    sol::table value = state.create_table();
    value["requested"] = requested_kcal;
    value["before"] = std::move( before );
    value["after"] =
        snapshot_needs( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table modify_calories(
    sol::this_state lua, const game_handle &handle,
    const int requested_delta, const bool ignore_weariness,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_delta < std::numeric_limits<int>::min() / 1000 ||
        requested_delta > std::numeric_limits<int>::max() / 1000 ) {
        throw std::invalid_argument(
            "services.needs.modify_calories delta must fit the native calorie conversion" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    const int before_kcal = character->get_stored_kcal();
    sol::table before =
        snapshot_needs( state, *character );
    character->mod_stored_kcal(
        requested_delta, ignore_weariness );
    const int after_kcal = character->get_stored_kcal();
    sol::table value = state.create_table();
    value["requested_delta"] = requested_delta;
    value["applied_delta"] = after_kcal - before_kcal;
    value["before"] = std::move( before );
    value["after"] =
        snapshot_needs( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_gut_calories(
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
    return make_game_value_result(
               state, sol::make_object(
                   state, character->metabolism().guts.get_calories() ) );
}

sol::table set_gut_calories(
    sol::this_state lua, const game_handle &handle,
    const int requested_kcal,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_kcal < 0 ) {
        throw std::invalid_argument(
            "services.needs.set_gut_calories kcal cannot be negative" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int before = character->metabolism().guts.get_calories();
    character->metabolism().guts.mod_calories( requested_kcal - before );
    sol::table value = state.create_table();
    value["requested"] = requested_kcal;
    value["before"] = before;
    value["after"] = character->metabolism().guts.get_calories();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table modify_gut_calories(
    sol::this_state lua, const game_handle &handle,
    const int requested_delta,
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
    const int before = character->metabolism().guts.get_calories();
    character->metabolism().guts.mod_calories( requested_delta );
    const int after = character->metabolism().guts.get_calories();
    sol::table value = state.create_table();
    value["requested_delta"] = requested_delta;
    value["applied_delta"] = after - before;
    value["before"] = before;
    value["after"] = after;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_gut_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_vitamin_id( id, "services.needs.get_gut_vitamin" );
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
                   state, snapshot_gut_vitamin(
                       state, *character, vitamin_id( id.value() ) ) ) );
}

sol::table set_gut_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id, const int requested_amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_vitamin_id( id, "services.needs.set_gut_vitamin" );
    if( requested_amount < 0 ) {
        throw std::invalid_argument(
            "services.needs.set_gut_vitamin amount cannot be negative" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const vitamin_id vitamin( id.value() );
    sol::table before = snapshot_gut_vitamin( state, *character, vitamin );
    character->metabolism().guts.set_vitamin( vitamin, requested_amount );
    sol::table value = state.create_table();
    value["requested"] = requested_amount;
    value["before"] = std::move( before );
    value["after"] = snapshot_gut_vitamin( state, *character, vitamin );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table modify_gut_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id, const int requested_delta,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_vitamin_id( id, "services.needs.modify_gut_vitamin" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const vitamin_id vitamin( id.value() );
    const int before_amount = character->metabolism().guts.get_vitamin( vitamin );
    sol::table before = snapshot_gut_vitamin( state, *character, vitamin );
    character->metabolism().guts.mod_vitamin( vitamin, requested_delta );
    const int after_amount = character->metabolism().guts.get_vitamin( vitamin );
    sol::table value = state.create_table();
    value["requested_delta"] = requested_delta;
    value["applied_delta"] = after_amount - before_amount;
    value["before"] = std::move( before );
    value["after"] = snapshot_gut_vitamin( state, *character, vitamin );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_vitamin_id( id, "services.needs.get_vitamin" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int amount =
        character->vitamin_get( vitamin_id( id.value() ) );
    return make_game_value_result(
               state, sol::make_object( state, amount ) );
}

sol::table set_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id, const int requested_amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_vitamin_id( id, "services.needs.set_vitamin" );
    if( std::abs( static_cast<std::int64_t>( requested_amount ) ) >
        maximum_need_magnitude ) {
        throw std::invalid_argument(
            "services.needs.set_vitamin amount is outside its limit" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const vitamin_id vitamin( id.value() );
    const int before = character->vitamin_get( vitamin );
    ccb::domains::character::vitamin_set( *character,  vitamin, requested_amount );
    sol::table value = state.create_table();
    value["id"] = id;
    value["before"] = before;
    value["after"] = character->vitamin_get( vitamin );
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table modify_vitamin(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &id, const int requested_delta,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_vitamin_id( id, "services.needs.modify_vitamin" );
    if( std::abs( static_cast<std::int64_t>( requested_delta ) ) >
        maximum_need_magnitude ) {
        throw std::invalid_argument(
            "services.needs.modify_vitamin delta is outside its limit" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const vitamin_id vitamin( id.value() );
    const int before = character->vitamin_get( vitamin );
    character->vitamin_mod( vitamin, requested_delta );
    sol::table value = state.create_table();
    value["id"] = id;
    value["before"] = before;
    value["after"] = character->vitamin_get( vitamin );
    value["requested_delta"] = requested_delta;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

sol::table get_daily_calories(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_day,
    const sol::optional<std::string> &requested_type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const int day = requested_day.value_or( 0 );
    if( day < 0 || day > 30 ) {
        throw std::invalid_argument(
            "services.needs.daily_calories day must be within 0..30" );
    }
    const std::string type = requested_type.value_or( "total" );
    if( type != "spent" && type != "gained" &&
        type != "ingested" && type != "total" ) {
        throw std::invalid_argument(
            "services.needs.daily_calories type must be spent, gained, ingested, or total" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( !character->has_calorie_diary() ) {
        return make_game_error_result(
        state, {
            "wrong_subtype",
            "Calorie diary history exists only for the avatar"
        } );
    }
    const int amount = character->get_daily_calories(
                           static_cast<unsigned>( day ), type );
    sol::table value = state.create_table();
    value["day"] = day;
    value["type"] = type;
    value["calories"] = amount;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}


} // namespace cata::lua_platform::needs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
