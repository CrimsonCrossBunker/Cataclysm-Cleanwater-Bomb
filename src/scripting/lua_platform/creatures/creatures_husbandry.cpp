#include "scripting/lua_platform/creatures/creatures_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

#include "domains/character/character.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/calendar.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::creatures_service_detail
{
namespace
{

const efftype_id effect_pet( "pet" );

void require_item_game_id( const script_game_id &item_id, const char *api_name )
{
    if( item_id.kind() != "item" || !item_id.is_valid() ) {
        throw std::invalid_argument( std::string( api_name ) + " requires a valid item GameId" );
    }
}

int monster_current_day( const monster &entry )
{
    return to_days<int>( calendar::now( entry.world() ) - calendar::turn_zero );
}

sol::object optional_time_point_to_lua(
    sol::state_view state, const std::optional<time_point> &value,
    const ccb::sim::WorldRuntime *const world )
{
    if( !value.has_value() ) {
        return sol::make_object( state, sol::lua_nil );
    }
    return sol::make_object( state, script_time_point::from_native( *value, world ) );
}

} // namespace

sol::table get_monster_ammo(
    sol::this_state lua, const game_handle &handle, const script_game_id &item_id,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    require_item_game_id( item_id, "services.monsters.get_ammo" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const auto found = entry->ammo.find( itype_id( item_id.value() ) );
    sol::table value = state.create_table();
    value["item"] = item_id;
    value["exists"] = found != entry->ammo.end();
    value["amount"] = found != entry->ammo.end() ? found->second : 0;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_monster_ammo(
    sol::this_state lua, const game_handle &handle, const script_game_id &item_id,
    const std::int64_t amount,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    require_item_game_id( item_id, "services.monsters.set_ammo" );
    if( amount < 0 || amount > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.monsters.set_ammo amount must be a non-negative integer" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const itype_id native_id( item_id.value() );
    const auto found = entry->ammo.find( native_id );
    const int before = found != entry->ammo.end() ? found->second : 0;
    const int after = static_cast<int>( amount );
    entry->ammo[native_id] = after;
    sol::table value = state.create_table();
    value["item"] = item_id;
    value["before"] = before;
    value["after"] = after;
    value["changed"] = found == entry->ammo.end() || before != after;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_monster_all_ammo(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = state.create_table();
    for( const auto &[ammo_id, amount] : entry->ammo ) {
        value[ammo_id.str()] = amount;
    }
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table make_monster_pet(
    sol::this_state lua, const game_handle &handle, const sol::object &actor_obj,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    Character *actor = nullptr;
    if( actor_obj.valid() && actor_obj.get_type() != sol::type::nil ) {
        if( !actor_obj.is<game_handle>() ) {
            throw std::invalid_argument(
                "services.monsters.make_pet actor must be a Character GameHandle or nil" );
        }
        const game_handle actor_handle = actor_obj.as<game_handle>();
        const native_handle_result<Creature> resolved_actor =
            actor_handle.resolve_creature( runtime_generation, world_generation );
        if( !resolved_actor ) {
            return make_game_error_result( state, *resolved_actor.error );
        }
        actor = resolved_actor.value->as_character();
        if( actor == nullptr ) {
            return make_game_error_result( state, {
                "wrong_kind",
                "services.monsters.make_pet actor must resolve to a Character"
            } );
        }
    }
    const safe_reference<Creature> self_ref = entry->get_safe_reference();
    if( actor != nullptr ) {
        entry->make_pet( *actor );
    } else {
        entry->make_pet();
    }
    sol::table value = state.create_table();
    const bool alive = self_ref && !entry->is_dead();
    value["friendly"] = alive && entry->friendly != 0;
    value["pet"] = alive && entry->has_effect( effect_pet );
    value["tracked"] = actor != nullptr;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_monster_reproduction(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = state.create_table();
    value["reproduces"] = entry->get_reproduces();
    value["baby_timer"] = optional_time_point_to_lua(
                              state, entry->get_baby_timer(), entry->world() );
    value["type_reproduces"] = entry->type != nullptr && entry->type->reproduces;
    value["type_baby_count"] = entry->type != nullptr ? entry->type->baby_count : 0;
    if( entry->type != nullptr && entry->type->baby_timer.has_value() ) {
        value["type_baby_timer_turns"] = to_turns<std::int64_t>( *entry->type->baby_timer );
    } else {
        value["type_baby_timer_turns"] = sol::lua_nil;
    }
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_monster_baby_timer(
    sol::this_state lua, const game_handle &handle, const sol::object &time_obj,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    bool clear = true;
    time_point target = calendar::turn_zero;
    if( time_obj.valid() && time_obj.get_type() != sol::type::nil ) {
        if( !time_obj.is<script_time_point>() ) {
            throw std::invalid_argument(
                "services.monsters.set_baby_timer time must be a TimePoint or nil" );
        }
        clear = false;
        target = time_obj.as<script_time_point>().to_native();
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const std::optional<time_point> before = entry->get_baby_timer();
    if( clear ) {
        entry->clear_baby_timer();
    } else {
        entry->set_baby_timer( target );
    }
    sol::table value = state.create_table();
    value["before"] = optional_time_point_to_lua( state, before, entry->world() );
    value["after"] = optional_time_point_to_lua( state, entry->get_baby_timer(), entry->world() );
    value["cleared"] = clear;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_monster_reproduces(
    sol::this_state lua, const game_handle &handle, const bool reproduces,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool before = entry->get_reproduces();
    entry->set_reproduces( reproduces );
    if( reproduces ) {
        entry->init_baby_timer_if_unset();
    }
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->get_reproduces();
    value["changed"] = before != entry->get_reproduces();
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table get_monster_upgrade_state(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = state.create_table();
    value["upgrades"] = entry->get_upgrades();
    value["can_upgrade"] = entry->can_upgrade();
    value["upgrade_time"] = entry->get_upgrade_time();
    value["current_day"] = monster_current_day( *entry );
    value["type_age_grow"] = entry->type != nullptr ? entry->type->age_grow : -1;
    value["type_half_life"] = entry->type != nullptr ? entry->type->half_life : -1;
    if( entry->type != nullptr && !entry->type->upgrade_into.is_null() ) {
        value["upgrade_into"] = script_game_id( "monster", entry->type->upgrade_into.str() );
    } else {
        value["upgrade_into"] = sol::lua_nil;
    }
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_monster_upgrade_time(
    sol::this_state lua, const game_handle &handle, const std::int64_t day,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    if( day < std::numeric_limits<int>::min() || day > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.monsters.set_upgrade_time day must be a native integer" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int before = entry->get_upgrade_time();
    entry->set_upgrade_time( static_cast<int>( day ) );
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->get_upgrade_time();
    value["current_day"] = monster_current_day( *entry );
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_monster_upgrade_in_days(
    sol::this_state lua, const game_handle &handle, const std::int64_t days,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    if( days < 0 || days > 1000000 ) {
        throw std::invalid_argument(
            "services.monsters.set_upgrade_in_days days must be within 0..1000000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int before = entry->get_upgrade_time();
    const int cur_day = monster_current_day( *entry );
    entry->set_upgrade_time( cur_day + static_cast<int>( days ) );
    sol::table value = state.create_table();
    value["before"] = before;
    value["after"] = entry->get_upgrade_time();
    value["current_day"] = cur_day;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

sol::table try_monster_upgrade(
    sol::this_state lua, const game_handle &handle, const sol::optional<bool> &pin_time,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    monster *const entry = resolve_exact_monster(
                               handle, runtime_generation, world_generation, error );
    if( entry == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const mtype_id before_type = entry->type != nullptr ? entry->type->id : mtype_id::NULL_ID();
    const safe_reference<Creature> self_ref = entry->get_safe_reference();
    entry->try_upgrade( pin_time.value_or( true ) );
    const bool alive = self_ref && !entry->is_dead();
    const mtype_id after_type = ( alive && entry->type != nullptr ) ?
                                entry->type->id : before_type;
    sol::table value = state.create_table();
    value["before_type"] = script_game_id( "monster", before_type.str() );
    value["after_type"] = script_game_id( "monster", after_type.str() );
    value["upgraded"] = before_type != after_type;
    value["upgrade_time"] = alive ? entry->get_upgrade_time() : -1;
    value["alive"] = alive;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
