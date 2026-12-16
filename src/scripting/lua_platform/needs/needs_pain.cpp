#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_needs.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>

#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/systems/type_id.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/needs/needs_internal.h"

namespace cata::lua_platform::needs_detail
{

namespace
{
Creature *resolve_exact_pain_creature(
    const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    const native_handle_result<Creature> resolved =
        handle.resolve_creature( runtime_generation, world_generation );
    if( !resolved ) {
        error = resolved.error;
        return nullptr;
    }
    return resolved.value;
}

Character *resolve_exact_pain_character(
    const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    std::optional<game_handle_error> &error )
{
    Creature *creature = resolve_exact_pain_creature(
                             handle, runtime_generation, world_generation, error );
    if( creature == nullptr ) {
        return nullptr;
    }
    Character *character = creature->as_character();
    if( character == nullptr ) {
        error = { "wrong_target", "Expected a character handle" };
        return nullptr;
    }
    return character;
}
} // namespace

sol::table modify_raw_pain_character(
    sol::this_state lua_state, const game_handle &handle, const int delta,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_pain_character(
                               handle, runtime_generation, world_generation, error );
    if( !character ) {
        return make_game_error_result( state, *error );
    }
    const std::int64_t pain = static_cast<std::int64_t>( character->get_pain() ) + delta;
    character->set_pain( static_cast<int>( std::clamp<std::int64_t>(
            pain, 0, std::numeric_limits<int>::max() ) ) );
    return make_game_value_result( state, sol::make_object( state, character->get_pain() ) );
}

sol::table modify_pain_character(
    sol::this_state lua_state, const game_handle &handle, const int delta,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_pain_character(
                               handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    character->mod_pain( delta );
    return make_game_value_result( state, sol::make_object( state, true ) );
}

sol::table get_base_pain_creature(
    sol::this_state lua_state, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    const Creature *creature = resolve_exact_pain_creature(
                                   handle, runtime_generation, world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result( state, sol::make_object( state, creature->Creature::get_pain() ) );
}

sol::table set_base_pain_creature(
    sol::this_state lua_state, const game_handle &handle, const int amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_pain_creature(
                             handle, runtime_generation, world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    creature->set_pain( std::max( 0, amount ) );
    return make_game_value_result( state, sol::make_object( state, creature->Creature::get_pain() ) );
}

sol::table modify_base_pain_creature(
    sol::this_state lua_state, const game_handle &handle, const int delta,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Creature *creature = resolve_exact_pain_creature(
                             handle, runtime_generation, world_generation, error );
    if( creature == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::int64_t next = static_cast<std::int64_t>( creature->Creature::get_pain() ) + delta;
    creature->set_pain( static_cast<int>( std::clamp<std::int64_t>(
            next, 0, std::numeric_limits<int>::max() ) ) );
    return make_game_value_result( state, sol::make_object( state, creature->Creature::get_pain() ) );
}

sol::table relieve_pain_character(
    sol::this_state lua_state, const game_handle &handle, const int amount,
    const script_game_id &thermal_relief, const script_time_duration &duration,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( thermal_relief.kind() != "effect" ) {
        throw std::invalid_argument( "services.needs.relieve_pain requires a GameId<effect>" );
    }
    sol::state_view state( lua_state );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_pain_character(
                               handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( amount >= 1 ) {
        ccb::domains::character::relieve_pain(
            *character, amount, efftype_id( thermal_relief.value() ), duration.to_native() );
    }
    return make_game_value_result( state, sol::make_object( state, true ) );
}

} // namespace cata::lua_platform::needs_detail

#endif // CATA_ENABLE_LUA_PLATFORM
