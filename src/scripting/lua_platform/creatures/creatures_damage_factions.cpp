#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

sol::table damage_character(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_damage_type, const double amount,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( requested_damage_type.kind() != "damage_type" ) {
        throw std::invalid_argument(
            "services.characters.damage requires GameId<damage_type>" );
    }
    if( !requested_damage_type.is_valid() ) {
        throw std::invalid_argument(
            "services.characters.damage requires a valid GameId<damage_type>" );
    }
    if( !std::isfinite( amount ) || amount < -maximum_character_damage ||
        amount > maximum_character_damage ) {
        throw std::invalid_argument(
            "services.characters.damage amount must be finite and within -1000000..1000000" );
    }
    const character_damage_options options = read_character_damage_options(
                requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    bodypart_id selected_body_part;
    if( options.body_part ) {
        selected_body_part = character_body_part(
                                 *character, *options.body_part,
                                 "services.characters.damage" );
    } else {
        selected_body_part = character->select_body_part(
                                 options.min_hit, options.max_hit,
                                 options.can_attack_high, options.hit_roll );
        if( selected_body_part == bodypart_str_id::NULL_ID() ) {
            return make_game_error_result( state, {
                "unavailable",
                "No body part satisfies the requested damage hit constraints"
            } );
        }
    }

    const damage_type_id damage_type( requested_damage_type.value() );
    const int before = character->get_part_hp_cur( selected_body_part );
    damage_instance damage;
    damage.add_damage( damage_type,
                       static_cast<float>( amount ),
                       static_cast<float>( options.armor_penetration ),
                       static_cast<float>( options.armor_penetration_multiplier ),
                       static_cast<float>( options.damage_multiplier ), 1.0f, 1.0f );
    const dealt_damage_instance dealt = character->deal_damage(
                                            character, selected_body_part, damage );
    Character *after_character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( after_character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int after = after_character->get_part_hp_cur( selected_body_part );

    sol::table value = state.create_table();
    value["damage_type"] = requested_damage_type;
    value["body_part"] = script_game_id(
                             "body_part", selected_body_part.id().str() );
    value["requested"] = amount;
    value["before"] = before;
    value["after"] = after;
    value["dealt"] = dealt.type_damage( damage_type );
    value["total_dealt"] = dealt.total_damage();
    value["changed"] = before != after;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table damage_creature(
    sol::this_state lua, const game_handle &target_handle,
    const script_game_id &requested_damage_type, const double amount,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.creatures.damage";
    if( requested_damage_type.kind() != "damage_type" ) {
        throw std::invalid_argument(
            "services.creatures.damage requires GameId<damage_type>" );
    }
    if( !requested_damage_type.is_valid() ) {
        throw std::invalid_argument(
            "services.creatures.damage requires a valid GameId<damage_type>" );
    }
    if( !std::isfinite( amount ) || amount < -maximum_character_damage ||
        amount > maximum_character_damage ) {
        throw std::invalid_argument(
            "services.creatures.damage amount must be finite and within "
            "-1000000..1000000" );
    }
    const character_damage_options options = read_character_damage_options(
                requested_options, std::string( api_name ), true );
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved_target =
        target_handle.resolve_creature( runtime_generation, world_generation );
    if( !resolved_target ) {
        return make_game_error_result( state, *resolved_target.error );
    }
    Creature *target = resolved_target.value;

    bodypart_id selected_body_part;
    if( options.body_part ) {
        selected_body_part = creature_body_part(
                                 *target, *options.body_part,
                                 std::string( api_name ) );
    } else {
        selected_body_part = target->select_body_part(
                                 options.min_hit, options.max_hit,
                                 options.can_attack_high, options.hit_roll );
        if( selected_body_part == bodypart_str_id::NULL_ID() ) {
            return make_game_error_result( state, {
                "unavailable",
                "No body part satisfies the requested damage hit constraints"
            } );
        }
    }

    Creature *source = nullptr;
    if( options.source ) {
        const native_handle_result<Creature> resolved_source =
            options.source->resolve_creature( runtime_generation, world_generation );
        if( !resolved_source ) {
            return make_game_error_result( state, *resolved_source.error );
        }
        source = resolved_source.value;
    }

    const damage_type_id damage_type( requested_damage_type.value() );
    const int before = target->get_hp( selected_body_part );
    damage_instance damage;
    damage.add_damage( damage_type,
                       static_cast<float>( amount ),
                       static_cast<float>( options.armor_penetration ),
                       static_cast<float>( options.armor_penetration_multiplier ),
                       static_cast<float>( options.damage_multiplier ), 1.0f, 1.0f );
    const dealt_damage_instance dealt = target->deal_damage(
                                            source, selected_body_part, damage );

    // Damage callbacks can remove the target; do not read through the old pointer.
    const native_handle_result<Creature> after_target =
        target_handle.resolve_creature( runtime_generation, world_generation );
    if( !after_target ) {
        return make_game_error_result( state, *after_target.error );
    }
    const int after = after_target.value->get_hp( selected_body_part );
    sol::table value = state.create_table();
    value["damage_type"] = requested_damage_type;
    value["body_part"] = script_game_id(
                             "body_part", selected_body_part.id().str() );
    value["requested"] = amount;
    value["before"] = before;
    value["after"] = after;
    value["dealt"] = dealt.type_damage( damage_type );
    value["total_dealt"] = dealt.total_damage();
    value["changed"] = before != after;
    if( options.source ) {
        value["source"] = *options.source;
    } else {
        value["source"] = sol::nil;
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table heal_creature(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_body_part, const int amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    constexpr std::string_view api_name = "services.creatures.heal";
    if( amount <= 0 || amount > maximum_character_healing ) {
        throw std::invalid_argument(
            "services.creatures.heal amount must be between 1 and 10000" );
    }
    sol::state_view state( lua );
    const native_handle_result<Creature> resolved =
        handle.resolve_creature( runtime_generation, world_generation );
    if( !resolved ) {
        return make_game_error_result( state, *resolved.error );
    }
    const bodypart_id part = creature_body_part(
                                 *resolved.value, requested_body_part,
                                 std::string( api_name ) );
    const int before = resolved.value->get_hp( part );
    resolved.value->heal_bp( part, amount );

    const native_handle_result<Creature> after_creature =
        handle.resolve_creature( runtime_generation, world_generation );
    if( !after_creature ) {
        return make_game_error_result( state, *after_creature.error );
    }
    const int after = after_creature.value->get_hp( part );
    const int maximum = after_creature.value->get_hp_max( part );
    sol::table value = state.create_table();
    value["body_part"] = requested_body_part;
    value["requested"] = amount;
    value["before"] = before;
    value["after"] = after;
    value["maximum"] = maximum;
    value["healed"] = after - before;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table add_character_faction_trust(
    sol::this_state lua, const game_handle &handle,
    const std::int64_t amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( amount < -maximum_faction_trust_adjustment ||
        amount > maximum_faction_trust_adjustment ) {
        throw std::invalid_argument(
            "services.characters.add_faction_trust amount must be within "
            "-1000000..1000000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    faction *character_faction = character->get_faction();
    if( character_faction == nullptr ) {
        return make_game_error_result( state, {
            "unavailable",
            "services.characters.add_faction_trust requires a character faction"
        } );
    }
    const std::int64_t before = character_faction->trusts_u;
    const std::int64_t after = before + amount;
    if( after < std::numeric_limits<int>::min() ||
        after > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            "services.characters.add_faction_trust would exceed native integer bounds" );
    }
    character_faction->trusts_u = static_cast<int>( after );

    sol::table value = state.create_table();
    value["faction_id"] = character_faction->id.str();
    value["before"] = before;
    value["after"] = after;
    value["applied"] = amount;
    value["changed"] = before != after;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

static std::optional<npc_factions::relationship> character_relationship_from_name(
    const std::string_view name )
{
    const auto found = npc_factions::relation_strs.find( std::string( name ) );
    if( found == npc_factions::relation_strs.end() ) {
        return std::nullopt;
    }
    return found->second;
}

sol::table set_character_faction_relationship(
    sol::this_state lua, const game_handle &source_handle,
    const game_handle &target_handle, const std::string &relationship,
    const bool enabled, const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::optional<npc_factions::relationship> relation =
        character_relationship_from_name( relationship );
    if( !relation ) {
        throw std::invalid_argument(
            "services.characters.set_faction_relationship received an "
            "unknown relationship '" + relationship + "'" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> source_error;
    const Character *source = resolve_exact_character(
                                  source_handle, runtime_generation,
                                  world_generation, source_error );
    if( source == nullptr ) {
        return make_game_error_result( state, *source_error );
    }
    std::optional<game_handle_error> target_error;
    Character *target = resolve_exact_character(
                            target_handle, runtime_generation,
                            world_generation, target_error );
    if( target == nullptr ) {
        return make_game_error_result( state, *target_error );
    }
    faction *source_faction = source->get_faction();
    faction *target_faction = target->get_faction();
    if( source_faction == nullptr || target_faction == nullptr ) {
        return make_game_error_result( state, {
            "unavailable",
            "services.characters.set_faction_relationship requires both "
            "characters to have factions"
        } );
    }
    const std::string source_id = source_faction->id.str();
    const std::string target_id = target_faction->id.str();
    auto &relation_bits = target_faction->relations[source_id];
    const std::size_t relation_index = static_cast<std::size_t>( *relation );
    const bool before = relation_bits.test( relation_index );
    relation_bits.set( relation_index, enabled );

    sol::table value = state.create_table();
    value["source_faction"] = source_id;
    value["target_faction"] = target_id;
    value["relationship"] = relationship;
    value["before"] = before;
    value["after"] = enabled;
    value["changed"] = before != enabled;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table set_character_movement_mode(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_mode,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_mode, "move_mode",
        "services.characters.set_movement_mode" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const move_mode_id mode( requested_mode.value() );
    if( !ccb::domains::character::can_switch_to( *character,  mode ) ) {
        return make_game_error_result(
        state, {
            "unavailable",
            "The requested movement mode is unavailable to this character"
        } );
    }
    const move_mode_id before = character->current_movement_mode();
    character->set_movement_mode( mode );

    sol::table value = state.create_table();
    value["before"] = script_game_id( "move_mode", before.str() );
    value["after"] = script_game_id(
                         "move_mode",
                         character->current_movement_mode().str() );
    value["changed"] = before != character->current_movement_mode();
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
