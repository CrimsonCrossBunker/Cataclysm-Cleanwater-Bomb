#include "scripting/lua_platform/creatures/creatures_internal.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

namespace
{
// Sentinel flag mirrored from conditional_t::f_has_flag (src/condition.cpp):
// u_has_flag checks threshold-crossing state rather than literal flag presence.
static const json_character_flag json_flag_MUTATION_THRESHOLD( "MUTATION_THRESHOLD" );
} // namespace

void register_character_combat_state_services(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write )
{
    characters.set_function(
        "hp",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & body_part ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character( handle, current_runtime_generation(),
            current_world_generation(), error );
        if( !character ) {
            return make_game_error_result( state, *error );
        }
        require_id_kind( body_part, "body_part", "services.characters.hp" );
        const bodypart_id part = bodypart_str_id( body_part.value() ).id();
        return make_game_value_result( state,
                                       sol::make_object( state, character->get_part_hp_cur( part ) ) );
    } );
    characters.set_function(
        "hp_max",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & body_part ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character( handle, current_runtime_generation(),
            current_world_generation(), error );
        if( !character ) {
            return make_game_error_result( state, *error );
        }
        require_id_kind( body_part, "body_part", "services.characters.hp_max" );
        const bodypart_id part = bodypart_str_id( body_part.value() ).id();
        return make_game_value_result( state,
                                       sol::make_object( state, character->get_hp_max( part ) ) );
    } );
    characters.set_function(
        "set_hp",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & body_part, const int hp, const sol::optional<bool> &native_fallback ) {
        require_write();
        return set_character_hp(
                   lua_state, handle, body_part, hp, native_fallback.value_or( false ),
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "hp_group",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & group ) {
        require_read();
        return character_hp_group(
                   lua_state, handle, group,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "set_hp_group",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & group, const int hp ) {
        require_write();
        return set_character_hp_group(
                   lua_state, handle, group, hp,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
    characters.set_function(
        "attack",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & attacker,
            const game_handle & target, const std::string & technique,
    const sol::optional<sol::table> &options ) {
        require_write();
        return attack_character(
                   lua_state, attacker, target, technique, options,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "choose_technique",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & attacker,
            const game_handle & target,
    const sol::optional<sol::table> &options ) {
        require_write();
        return choose_character_technique(
                   lua_state, attacker, target, options,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "ranged_attack",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & attacker,
    const game_handle & target ) {
        require_write();
        return ranged_attack_character(
                   lua_state, attacker, target,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "knockback",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_write();
        return knockback_character(
                   lua_state, handle, options,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "explosion",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_write();
        return explosion_character(
                   lua_state, handle, options,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "emit",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const std::string & emission,
    const sol::optional<double> &chance ) {
        require_write();
        return emit_character(
                   lua_state, handle, emission, chance,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "cast_spell",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & spell, const sol::optional<sol::table> &options ) {
        require_write();
        return cast_spell_from_handle(
                   lua_state, handle, spell, options,
                   current_runtime_generation(), current_world_generation(), spell_caster_kind::character );
    } );
    characters.set_function(
        "die",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_write();
        return die_character(
                   lua_state, handle, options,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "prevent_death",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return prevent_death_character(
                   lua_state, handle,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "recalculate_enchantments",
        [current_runtime_generation, current_world_generation, require_write](
    sol::this_state lua_state, const game_handle & handle ) {
        require_write();
        return recalculate_character_enchantments(
                   lua_state, handle,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "body_parts",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(),
                                         current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        sol::table parts = state.create_table();
        int index = 1;
        for( const bodypart_id &part : character->get_all_body_parts( get_body_part_flags::none ) ) {
            parts[index++] = script_game_id( "body_part", part.id().str() );
        }
        return make_game_value_result( state, sol::make_object( state, std::move( parts ) ) );
    } );
    characters.set_function(
        "random_body_part",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<bool> main_parts_only ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(),
                                         current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const bodypart_id part = character->random_body_part( main_parts_only.value_or( false ) );
        return make_game_value_result( state, sol::make_object( state,
                script_game_id( "body_part", part.id().str() ) ) );
    } );
    characters.set_function(
        "pick_body_part",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_read();
        return pick_character_body_part(
                   lua_state, handle, options,
                   current_runtime_generation(),
                   current_world_generation(), false );
    } );
    characters.set_function(
        "choose_body_part",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const sol::optional<sol::table> &options ) {
        require_write();
        return pick_character_body_part(
                   lua_state, handle, options,
                   current_runtime_generation(),
                   current_world_generation(), true );
    } );
    characters.set_function(
        "damage",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
            const script_game_id & damage_type, const double amount,
    const sol::optional<sol::table> &options ) {
        require_write();
        return damage_character(
                   lua_state, handle, damage_type, amount, options,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "add_faction_trust",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::int64_t amount ) {
        require_write();
        return add_character_faction_trust(
                   lua_state, handle, amount,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "set_faction_relationship",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & source,
            const game_handle & target, const std::string & relationship,
    const bool enabled ) {
        require_write();
        return set_character_faction_relationship(
                   lua_state, source, target, relationship, enabled,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "is_safe",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(),
                                         current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const npc *npc_char = character->as_npc();
        const bool safe = npc_char != nullptr ?
                          npc_char->is_safe() : true;
        return make_game_value_result(
                   state, sol::make_object( state, safe ) );
    } );
    characters.set_function(
        "is_alive",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return character_boolean_query(
                   lua_state, handle, current_runtime_generation(),
                   current_world_generation(), character_is_alive_value );
    } );
    characters.set_function(
        "is_underwater",
        [current_runtime_generation, current_world_generation, require_read](
    sol::this_state lua_state, const game_handle & handle ) {
        require_read();
        return character_boolean_query(
                   lua_state, handle, current_runtime_generation(),
                   current_world_generation(), character_is_underwater_value );
    } );
    characters.set_function(
        "has_part_temp",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & body_part, const double minimum ) {
        require_read();
        return character_has_part_temperature(
                   lua_state, handle, body_part, minimum,
                   current_runtime_generation(), current_world_generation() );
    } );
    characters.set_function(
        "has_flag",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & flag ) {
        require_read();
        if( flag.kind() != "json_flag" ) {
            throw std::invalid_argument(
                "services.characters.has_flag requires GameId<json_flag>" );
        }
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(),
                                         current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const json_character_flag requested( flag.value() );
        const bool present = requested == json_flag_MUTATION_THRESHOLD ?
                             character->crossed_threshold() :
                             character->has_flag( requested );
        return make_game_value_result(
                   state, sol::make_object( state, present ) );
    } );
    characters.set_function(
        "has_profession",
        [current_runtime_generation, current_world_generation, require_read](
            sol::this_state lua_state, const game_handle & handle,
    const std::string & profession_id_string ) {
        require_read();
        sol::state_view state( lua_state );
        std::optional<game_handle_error> error;
        const Character *character = resolve_exact_character(
                                         handle, current_runtime_generation(),
                                         current_world_generation(), error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
        const profession_id requested( profession_id_string );
        const bool present = character_has_profession( *character, requested );
        return make_game_value_result(
                   state, sol::make_object( state, present ) );
    } );
    characters.set_function(
        "add_wet",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const std::int64_t amount ) {
        require_write();
        if( amount < -1000000 || amount > 1000000 ) {
            throw std::invalid_argument(
                "services.characters.add_wet amount must be within -1000000..1000000" );
        }
        sol::state_view state( lua_state );
        const native_handle_result<Creature> resolved =
            handle.resolve_creature(
                current_runtime_generation(), current_world_generation() );
        if( !resolved ) {
            return make_game_error_result( state, *resolved.error );
        }
        Character *character = resolved.value->as_character();
        if( character == nullptr ) {
            return make_game_error_result( state, {
                "wrong_target",
                "services.characters.add_wet requires a character handle"
            } );
        }
        wet_character( *character, static_cast<int>( amount ) );
        return make_game_value_result(
                   state, sol::make_object( state, true ) );
    } );
    characters.set_function(
        "set_movement_mode",
        [current_runtime_generation, current_world_generation, require_write](
            sol::this_state lua_state, const game_handle & handle,
    const script_game_id & mode ) {
        require_write();
        return set_character_movement_mode(
                   lua_state, handle, mode,
                   current_runtime_generation(),
                   current_world_generation() );
    } );
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
