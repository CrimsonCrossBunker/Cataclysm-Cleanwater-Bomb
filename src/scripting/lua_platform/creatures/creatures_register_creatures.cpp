#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/character/character.h"
#include "domains/creatures/monster.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

namespace
{

void register_creatures_query_functions(
    sol::table &creatures,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read )
{
    creatures.set_function(
        "avatar",
    [current_runtime_generation, current_world_generation, require_read]() {
        require_read();
        const game_handle_runtime runtime = current_runtime_generation();
        ccb::sim::WorldRuntime *const rt = runtime.world_runtime();
        if( rt == nullptr || rt->primary_avatar() == nullptr ) {
            throw std::runtime_error( "services.creatures.avatar requires an active world" );
        }
        return make_creature_handle(
                   rt->u(), runtime, current_world_generation() );
    } );
    creatures.set_function(
        "snapshot",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return creature_snapshot_result(
                   lua_state, handle, current_runtime_generation(), current_world_generation() );
    } );
    creatures.set_function(
        "volume_ml",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        sol::state_view state( lua_state );
        const native_handle_result<Creature> resolved = handle.resolve_creature(
                    current_runtime_generation(), current_world_generation() );
        if( !resolved ) {
            return make_game_error_result( state, *resolved.error );
        }
        const Creature &creature = *resolved.value;
        const units::volume volume = creature.get_volume();
        return make_game_value_result(
                   state, sol::make_object( state, units::to_milliliter( volume ) ) );
    } );
    creatures.set_function(
        "nearby",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & observer,
    const sol::optional<sol::table> &options ) {
        require_read();
        return nearby_creatures(
                   lua_state, observer, options, current_runtime_generation(),
                   current_world_generation() );
    } );
    creatures.set_function(
        "at",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const script_tripoint_coord & position,
    const sol::optional<bool> &allow_hallucination ) {
        require_read();
        return creature_at(
                   lua_state, position, current_runtime_generation(),
                   current_world_generation(), allow_hallucination.value_or( true ) );
    } );
    creatures.set_function(
        "can_see",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & observer,
    const game_handle & target ) {
        require_read();
        sol::state_view state( lua_state );
        const game_handle_runtime runtime = current_runtime_generation();
        const std::size_t world_gen = current_world_generation();
        const native_handle_result<Creature> resolved_observer =
            observer.resolve_creature( runtime, world_gen );
        if( !resolved_observer ) {
            return make_game_error_result( state, *resolved_observer.error );
        }
        const native_handle_result<Creature> resolved_target =
            target.resolve_creature( runtime, world_gen );
        if( !resolved_target ) {
            return make_game_error_result( state, *resolved_target.error );
        }
        ccb::sim::WorldRuntime *const rt =
            resolved_observer.value->world() != nullptr ? resolved_observer.value->world() :
            runtime.world_runtime();
        if( rt == nullptr || rt->active_map_context() == nullptr ) {
            return make_game_error_result( state, {
                "unavailable", "No active game map is available"
            } );
        }
        const map &here = rt->current_map();
        return make_game_value_result(
                   state, sol::make_object(
                       state, resolved_observer.value->sees(
                           here, *resolved_target.value ) ) );
    } );
    creatures.set_function(
        "player_can_see",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & target ) {
        require_read();
        sol::state_view state( lua_state );
        const game_handle_runtime runtime = current_runtime_generation();
        const native_handle_result<Creature> resolved_target =
            target.resolve_creature( runtime, current_world_generation() );
        if( !resolved_target ) {
            return make_game_error_result( state, *resolved_target.error );
        }
        ccb::sim::WorldRuntime *const rt =
            resolved_target.value->world() != nullptr ? resolved_target.value->world() :
            runtime.world_runtime();
        if( rt == nullptr || rt->active_map_context() == nullptr ||
            rt->player_view() == nullptr ) {
            return make_game_error_result( state, {
                "unavailable", "No active game world view is available"
            } );
        }
        const map &here = rt->current_map();
        const viewer &player_view = *rt->player_view();
        return make_game_value_result(
                   state, sol::make_object(
                       state, player_view.sees(
                           here, *resolved_target.value ) ) );
    } );
}

void register_creatures_predicate_and_health_functions(
    sol::table &creatures,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    creatures.set_function(
        "has_line_of_sight",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & observer,
    const game_handle & target ) {
        require_read();
        return creature_line_of_sight(
                   lua_state, observer, target, current_runtime_generation(),
                   current_world_generation() );
    } );
    creatures.set_function(
        "visible_monsters",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & observer,
    const std::string & direction ) {
        require_read();
        return visible_monsters_by_direction(
                   lua_state, observer, direction, current_runtime_generation(),
                   current_world_generation() );
    } );
    creatures.set_function(
        "has_species",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & species ) {
        require_read();
        return creature_has_species(
                   lua_state, handle, species, current_runtime_generation(),
                   current_world_generation() );
    } );
    creatures.set_function(
        "has_flag",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & flag ) {
        require_read();
        return creature_has_flag(
                   lua_state, handle, flag, current_runtime_generation(),
                   current_world_generation() );
    } );
    creatures.set_function(
        "has_flag_text",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & flag ) {
        require_read();
        return creature_has_flag_text(
                   lua_state, handle, flag, current_runtime_generation(),
                   current_world_generation() );
    } );
    creatures.set_function(
        "has_body_type",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & body_type ) {
        require_read();
        return creature_has_body_type(
                   lua_state, handle, body_type, current_runtime_generation(),
                   current_world_generation() );
    } );
    creatures.set_function(
        "damage",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & target,
            const script_game_id & damage_type, const double amount,
    const sol::optional<sol::table> &options ) {
        require_write();
        return damage_creature(
                   lua_state, target, damage_type, amount, options,
                   current_runtime_generation(), current_world_generation() );
    } );
    creatures.set_function(
        "heal",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & body_part, const int amount ) {
        require_write();
        return heal_creature(
                   lua_state, handle, body_part, amount,
                   current_runtime_generation(), current_world_generation() );
    } );
}

void register_monsters_query_and_combat_functions(
    sol::table &monsters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    monsters.set_function( "type_has_flag", [require_read]( const script_game_id & type,
    const script_game_id & flag ) {
        require_read();
        if( type.kind() != "monster" || !type.is_valid() ||
            flag.kind() != "monster_flag" || !flag.is_valid() ) {
            throw std::invalid_argument(
                "services.monsters.type_has_flag requires valid monster and monster_flag IDs" );
        }
        return mtype_id( type.value() )->has_flag( mon_flag_str_id( flag.value() ) );
    } );
    monsters.set_function(
        "cast_spell",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & spell, const sol::optional<sol::table> &options ) {
        require_write();
        return cast_spell_from_handle(
                   lua_state, handle, spell, options, current_runtime_generation(),
                   current_world_generation(), spell_caster_kind::monster );
    } );
    monsters.set_function(
        "nearby",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const script_tripoint_coord & origin, const int radius,
    const sol::object & ids ) {
        require_read();
        return nearby_monsters( lua_state, origin, radius,
                                read_optional_table( ids, "services.monsters.nearby ids" ),
                                current_runtime_generation(), current_world_generation() );
    } );
    monsters.set_function(
        "seeing_position",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const script_tripoint_coord & position, const int radius ) {
        require_read();
        return monsters_seeing_position(
                   lua_state, position, radius, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function( "set_hp", [current_runtime_generation, current_world_generation,
                                require_write]( sol::this_state lua, const game_handle & handle, const std::int64_t hp ) {
        require_write();
        if( hp < std::numeric_limits<int>::min() || hp > std::numeric_limits<int>::max() ) {
            throw std::invalid_argument( "services.monsters.set_hp requires a native integer" );
        }
        sol::state_view state( lua );
        std::optional<game_handle_error> error;
        monster *entry = resolve_exact_monster( handle, current_runtime_generation(),
                                                current_world_generation(), error );
        if( !entry ) {
            return make_game_error_result( state, *error );
        }
        entry->set_hp( static_cast<int>( hp ) );
        return make_game_value_result( state, sol::make_object( state, entry->get_hp() ) );
    } );
    monsters.set_function(
        "set_disposition",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & values ) {
        require_write();
        return change_monster_disposition(
                   lua_state, handle, values, false, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "modify_disposition",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::table & deltas ) {
        require_write();
        return change_monster_disposition(
                   lua_state, handle, deltas, true, current_runtime_generation(),
                   current_world_generation() );
    } );
}

void register_monsters_control_and_count_functions(
    sol::table &monsters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    monsters.set_function(
        "set_friendly",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const bool friendly ) {
        require_write();
        return set_monster_friendly(
                   lua_state, handle, friendly, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "set_summon",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_time_duration & lifespan,
            const sol::optional<game_handle> &summoner,
    const sol::optional<bool> &temporary_drop_items ) {
        require_write();
        return configure_monster_summon(
                   lua_state, handle, lifespan, summoner, temporary_drop_items,
                   current_runtime_generation(), current_world_generation() );
    } );
    monsters.set_function(
        "count_nearby",
        [current_runtime_generation, require_read](
            sol::this_state lua_state, const script_tripoint_coord & origin,
    const sol::object & ids, const sol::optional<sol::table> &options ) {
        require_read();
        return count_nearby_monsters(
                   lua_state, current_runtime_generation().world_runtime(), origin,
                   read_optional_table( ids, "services.monsters.count_nearby ids" ), options,
                   nearby_monster_filter_kind::type );
    } );
    monsters.set_function(
        "count_species_nearby",
        [current_runtime_generation, require_read](
            sol::this_state lua_state, const script_tripoint_coord & origin,
    const sol::object & species, const sol::optional<sol::table> &options ) {
        require_read();
        return count_nearby_monsters(
                   lua_state, current_runtime_generation().world_runtime(), origin,
                   read_optional_table( species, "services.monsters.count_species_nearby species" ),
                   options, nearby_monster_filter_kind::species );
    } );
    monsters.set_function(
        "count_groups_nearby",
        [current_runtime_generation, require_read](
            sol::this_state lua_state, const script_tripoint_coord & origin,
    const sol::object & groups, const sol::optional<sol::table> &options ) {
        require_read();
        return count_nearby_monsters(
                   lua_state, current_runtime_generation().world_runtime(), origin,
                   read_optional_table( groups, "services.monsters.count_groups_nearby groups" ),
                   options, nearby_monster_filter_kind::group );
    } );
    monsters.set_function(
        "die",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_write();
        return die_monster( lua_state, handle, options,
                            current_runtime_generation(), current_world_generation() );
    } );
}

void register_creature_color_grading_services(
    sol::table &creatures,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    creatures.set_function(
        "get_color_grading_mask",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        sol::state_view state( lua_state );
        const native_handle_result<Creature> resolved = handle.resolve_creature(
                    current_runtime_generation(), current_world_generation() );
        if( !resolved ) {
            return make_game_error_result( state, *resolved.error );
        }
        return make_game_value_result( state, color_grading_mask_to_lua(
                                           state, resolved.value->get_color_grading_mask() ) );
    } );
    creatures.set_function(
        "set_color_grading_mask",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const sol::object & mask ) {
        require_write();
        sol::state_view state( lua_state );
        const native_handle_result<Creature> resolved = handle.resolve_creature(
                    current_runtime_generation(), current_world_generation() );
        if( !resolved ) {
            return make_game_error_result( state, *resolved.error );
        }
        resolved.value->set_color_grading_mask( color_grading_mask_from_lua(
                mask, "services.creatures.set_color_grading_mask" ) );
        return make_game_value_result( state, color_grading_mask_to_lua(
                                           state, resolved.value->get_color_grading_mask() ) );
    } );
}

void register_monsters_husbandry_functions(
    sol::table &monsters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    monsters.set_function(
        "get_ammo",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle, const script_game_id & item_id ) {
        require_read();
        return get_monster_ammo(
                   lua_state, handle, item_id, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "set_ammo",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & item_id, const std::int64_t amount ) {
        require_write();
        return set_monster_ammo(
                   lua_state, handle, item_id, amount, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "get_all_ammo",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_monster_all_ammo(
                   lua_state, handle, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "make_pet",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const sol::object & actor ) {
        require_write();
        return make_monster_pet(
                   lua_state, handle, actor, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "get_reproduction",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_monster_reproduction(
                   lua_state, handle, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "set_baby_timer",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const sol::object & time ) {
        require_write();
        return set_monster_baby_timer(
                   lua_state, handle, time, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "set_reproduces",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const bool reproduces ) {
        require_write();
        return set_monster_reproduces(
                   lua_state, handle, reproduces, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "get_upgrade_state",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return get_monster_upgrade_state(
                   lua_state, handle, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "set_upgrade_time",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const std::int64_t day ) {
        require_write();
        return set_monster_upgrade_time(
                   lua_state, handle, day, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "set_upgrade_in_days",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle, const std::int64_t days ) {
        require_write();
        return set_monster_upgrade_in_days(
                   lua_state, handle, days, current_runtime_generation(),
                   current_world_generation() );
    } );
    monsters.set_function(
        "try_upgrade",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<bool> &pin_time ) {
        require_write();
        return try_monster_upgrade(
                   lua_state, handle, pin_time, current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace

void register_creatures_and_monsters_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    sol::table creatures = lua.create_table();
    register_creatures_query_functions(
        creatures, current_runtime_generation, current_world_generation, require_read );
    register_creature_color_grading_services(
        creatures, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_creatures_predicate_and_health_functions(
        creatures, current_runtime_generation, current_world_generation,
        require_read, require_write );
    services["creatures"] = std::move( creatures );

    sol::table monsters = lua.create_table();
    register_monsters_query_and_combat_functions(
        monsters, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_monsters_control_and_count_functions(
        monsters, current_runtime_generation, current_world_generation,
        require_read, require_write );
    register_monsters_husbandry_functions(
        monsters, current_runtime_generation, current_world_generation,
        require_read, require_write );
    services["monsters"] = std::move( monsters );
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
