#include "sim/world/world_runtime.h"
#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

bool character_has_profession(
    const Character &character, const profession_id &requested )
{
    const profession *current = character.identity().prof;
    if( current != nullptr && current->get_profession_id() == requested ) {
        return true;
    }
    if( requested.is_valid() && requested->is_hobby() ) {
        for( const profession *hobby : ccb::domains::character::get_hobbies( character ) ) {
            if( hobby->get_profession_id() == requested ) {
                return true;
            }
        }
    }
    return false;
}

bool character_is_alive_value( const Character &character,
                               const ccb::sim::WorldRuntime * )
{
    return !character.is_dead_state();
}

bool character_is_underwater_value( const Character &character,
                                    const ccb::sim::WorldRuntime *world )
{
    const ccb::sim::WorldRuntime *const rt =
        character.world() != nullptr ? character.world() : world;
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        return false;
    }
    const map &here = rt->current_map();
    // This intentionally mirrors conditional_t::f_is_underwater: the
    // legacy predicate asks whether the actor's current tile is divable,
    // rather than whether Creature::underwater is already set.
    return here.is_divable( character.pos_bub( here ) );
}

sol::table character_boolean_query(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    bool ( *predicate )( const Character &, const ccb::sim::WorldRuntime * ) )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object(
                   state, predicate( *character, runtime_generation.world_runtime() ) ) );
}

void require_id_kind( const script_game_id &id, const std::string &kind,
                      const std::string &api_name )
{
    if( id.kind() != kind ) {
        throw std::invalid_argument(
            api_name + " requires GameId<" + kind + ">" );
    }
    if( !id.is_valid() ) {
        throw std::invalid_argument(
            api_name + " requires a valid GameId<" + kind + ">" );
    }
}

bodypart_id character_body_part(
    const Character &character, const script_game_id &requested,
    const std::string &api_name, const bool native_fallback )
{
    require_id_kind( requested, "body_part", api_name );
    const bodypart_id result =
        bodypart_str_id( requested.value() ).id();
    if( native_fallback ) {
        return result;
    }
    const std::vector<bodypart_id> available =
        character.get_all_body_parts();
    if( std::find( available.begin(), available.end(), result ) ==
        available.end() ) {
        throw std::invalid_argument(
            api_name + " body part is not present on this character" );
    }
    return result;
}

sol::table character_has_part_temperature(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &body_part, const double minimum,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( !std::isfinite( minimum ) ||
        minimum < -maximum_character_part_temperature ||
        minimum > maximum_character_part_temperature ) {
        throw std::invalid_argument(
            "services.characters.has_part_temp minimum must be finite and within "
            "-1000000..1000000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bodypart_id part = character_body_part(
                                 *character, body_part,
                                 "services.characters.has_part_temp" );
    const int actual = units::to_legacy_bodypart_temp(
                           character->get_part_temp_conv( part ) );
    return make_game_value_result(
               state, sol::make_object( state,
                                        static_cast<double>( actual ) >= minimum ) );
}

sol::table character_armor(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_damage_type,
    const script_game_id &requested_body_part,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_damage_type, "damage_type",
        "services.characters.armor" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bodypart_id part = character_body_part(
                                 *character, requested_body_part,
                                 "services.characters.armor" );
    const damage_type_id damage_type(
        requested_damage_type.value() );
    const double value = character->inventory_state().worn.damage_resist(
                             damage_type, part );
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

sol::table character_coverage(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_body_part,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bodypart_id part = character_body_part(
                                 *character, requested_body_part,
                                 "services.characters.coverage" );
    return make_game_value_result(
               state, sol::make_object(
                   state, character->inventory_state().worn.get_coverage( part ) ) );
}

sol::table character_limb_score(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_score,
    const sol::optional<std::string> &requested_body_part_type,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    require_id_kind(
        requested_score, "limb_score",
        "services.characters.limb_score" );
    bp_type body_part_type = bp_type::num_types;
    if( requested_body_part_type ) {
        if( requested_body_part_type->empty() ||
            requested_body_part_type->size() > 64 ) {
            throw std::invalid_argument(
                "services.characters.limb_score body part type is invalid" );
        }
        body_part_type = io::string_to_enum<bp_type>(
                             *requested_body_part_type );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const double value = character->get_limb_score(
                             limb_score_id( requested_score.value() ),
                             body_part_type );
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

static itype_id canonical_consumption_id( const itype_id &id )
{
    if( id->comestible && !id->comestible->eats_like.is_empty() ) {
        return id->comestible->eats_like;
    }
    return id;
}

sol::table character_consumption_count(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_item,
    const sol::optional<script_time_duration> &requested_window,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    std::optional<itype_id> item_type;
    if( requested_item ) {
        require_id_kind(
            *requested_item, "item",
            "services.characters.consumption_count" );
        item_type = canonical_consumption_id(
                        itype_id( requested_item->value() ) );
    }
    const time_duration window = requested_window ?
                                 requested_window->to_native() : 48_hours;
    if( window < 0_turns || window > 10000_days ) {
        throw std::invalid_argument(
            "services.characters.consumption_count window must be within 0 turns and 10000 days" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    int count = 0;
    for( const consumption_event &event :
         character->metabolism().consumption_history ) {
        if( event.time > calendar::now( character->world() ) - window &&
            ( !item_type ||
              canonical_consumption_id( event.type_id ) == *item_type ) ) {
            ++count;
        }
    }
    return make_game_value_result(
               state, sol::make_object( state, count ) );
}

sol::table character_enchantment_value(
    sol::this_state lua, const game_handle &handle,
    const std::string &key, const sol::optional<double> &requested_base,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const double base = requested_base.value_or( 0.0 );
    if( key.empty() ||
        key.size() > maximum_enchantment_value_key_bytes ||
        key.find( '\0' ) != std::string::npos ) {
        throw std::invalid_argument(
            "services.characters.enchantment_value key is invalid" );
    }
    if( !std::isfinite( base ) ||
        std::abs( base ) > maximum_enchantment_value_base ) {
        throw std::invalid_argument(
            "services.characters.enchantment_value base must be finite and within its limit" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const double value =
        character->enchantment_cache->modify_value( key, base );
    return make_game_value_result(
               state, sol::make_object( state, value ) );
}

sol::table set_character_hp(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_body_part, const int requested_hp,
    const bool native_fallback,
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
    const bodypart_id part = character_body_part(
                                 *character, requested_body_part,
                                 "services.characters.set_hp", native_fallback );
    const int before = character->get_part_hp_cur( part );
    character->set_part_hp_cur( part, requested_hp );
    const int after = character->get_part_hp_cur( part );
    sol::table value = state.create_table();
    value["body_part"] = requested_body_part;
    value["before"] = before;
    value["after"] = after;
    value["maximum"] = character->get_part_hp_max( part );
    value["changed"] = before != after;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

static get_body_part_flags hp_group_flags(
    const std::string &group, const std::string &api_name )
{
    if( group == "ALL" ) {
        return get_body_part_flags::none;
    }
    if( group == "ALL_MAJOR" ) {
        return get_body_part_flags::only_main;
    }
    if( group == "ALL_MINOR" ) {
        return get_body_part_flags::only_minor;
    }
    throw std::invalid_argument(
        api_name + " group must be ALL, ALL_MAJOR, or ALL_MINOR" );
}

sol::table character_hp_group(
    sol::this_state lua, const game_handle &handle,
    const std::string &group,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const get_body_part_flags flags = hp_group_flags(
                                          group,
                                          "services.characters.hp_group" );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::int64_t total = 0;
    for( const bodypart_id &part :
         character->get_all_body_parts( flags ) ) {
        total += character->get_part_hp_cur( part );
    }
    return make_game_value_result(
               state, sol::make_object( state, total ) );
}

sol::table set_character_hp_group(
    sol::this_state lua, const game_handle &handle,
    const std::string &group, const int requested_hp,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::string api_name = "services.characters.set_hp_group";
    const get_body_part_flags flags = hp_group_flags(
                                          group, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    std::int64_t before = 0;
    std::int64_t after = 0;
    const std::vector<bodypart_id> parts =
        character->get_all_body_parts( flags );
    for( const bodypart_id &part : parts ) {
        before += character->get_part_hp_cur( part );
        character->set_part_hp_cur( part, requested_hp );
        after += character->get_part_hp_cur( part );
    }
    sol::table value = state.create_table();
    value["group"] = group;
    value["value_per_part"] = requested_hp;
    value["parts"] = parts.size();
    value["before"] = before;
    value["after"] = after;
    return make_game_value_result(
               state,
               sol::make_object( state, std::move( value ) ) );
}

static int bounded_adjustment( const sol::object &value,
                               const std::string &field )
{
    if( !value.is<lua_Integer>() ) {
        throw std::invalid_argument(
            "services.characters.adjust field '" + field +
            "' must be an integer" );
    }
    const lua_Integer requested = value.as<lua_Integer>();
    if( requested < -maximum_character_adjustment ||
        requested > maximum_character_adjustment ) {
        throw std::invalid_argument(
            "services.characters.adjust field '" + field +
            "' exceeds the per-call limit" );
    }
    return static_cast<int>( requested );
}

character_adjustments read_character_adjustments(
    const sol::table &requested )
{
    character_adjustments result;
    for( const auto &entry : requested ) {
        const sol::object key_object = entry.first;
        if( key_object.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.characters.adjust keys must be strings" );
        }
        const std::string key = key_object.as<std::string>();
        if( key == "cash" ) {
            if( !entry.second.is<lua_Integer>() ) {
                throw std::invalid_argument(
                    "services.characters.adjust field 'cash' must be an integer" );
            }
            const lua_Integer requested_cash = entry.second.as<lua_Integer>();
            constexpr std::int64_t maximum_cash_adjustment = 1000000000LL;
            if( requested_cash < -maximum_cash_adjustment ||
                requested_cash > maximum_cash_adjustment ) {
                throw std::invalid_argument(
                    "services.characters.adjust field 'cash' exceeds the per-call limit" );
            }
            result.cash = static_cast<std::int64_t>( requested_cash );
            continue;
        }
        const int value = bounded_adjustment( entry.second, key );
        if( key == "moves" ) {
            result.moves = value;
        } else if( key == "pain" ) {
            result.pain = value;
        } else if( key == "stamina" ) {
            result.stamina = value;
        } else if( key == "hunger" ) {
            result.hunger = value;
        } else if( key == "thirst" ) {
            result.thirst = value;
        } else if( key == "sleepiness" ) {
            result.sleepiness = value;
        } else if( key == "focus" ) {
            result.focus = value;
        } else if( key == "radiation" ) {
            result.radiation = value;
        } else if( key == "painkiller" ) {
            result.painkiller = value;
        } else if( key == "stored_kcal" ) {
            result.stored_kcal = value;
        } else {
            throw std::invalid_argument(
                "services.characters.adjust received unknown field '" +
                key + "'" );
        }
    }
    return result;
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
