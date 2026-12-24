#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

struct character_demographic_updates {
    std::optional<int> age;
    std::optional<int> height_cm;
    std::optional<bool> male;
};

static character_demographic_updates read_character_demographic_updates(
    const sol::table &requested )
{
    character_demographic_updates result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.characters.set_demographics field names must be strings" );
        }
        const std::string key =
            entry.first.as<std::string>();
        if( key == "male" ) {
            if( entry.second.get_type() != sol::type::boolean ) {
                throw std::invalid_argument(
                    "services.characters.set_demographics male must be a boolean" );
            }
            result.male = entry.second.as<bool>();
            continue;
        }
        if( key != "age" && key != "height_cm" ) {
            throw std::invalid_argument(
                "services.characters.set_demographics received unknown field '" +
                key + "'" );
        }
        if( !entry.second.is<lua_Integer>() ) {
            throw std::invalid_argument(
                "services.characters.set_demographics field '" + key +
                "' must be an integer" );
        }
        const lua_Integer value =
            entry.second.as<lua_Integer>();
        if( key == "age" ) {
            if( value < 0 || value > 10000 ) {
                throw std::invalid_argument(
                    "services.characters.set_demographics age must be within 0..10000" );
            }
            result.age = static_cast<int>( value );
        } else {
            if( value <= 0 || value > 10000 ) {
                throw std::invalid_argument(
                    "services.characters.set_demographics height_cm must be within 1..10000" );
            }
            result.height_cm = static_cast<int>( value );
        }
    }
    if( !result.age && !result.height_cm && !result.male ) {
        throw std::invalid_argument(
            "services.characters.set_demographics requires age, height_cm or male" );
    }
    return result;
}

sol::table character_demographic_state(
    sol::state_view lua, const Character &character )
{
    sol::table result = lua.create_table();
    result["age"] = character.age();
    result["base_age"] = ccb::domains::character::base_age( character );
    result["height_cm"] = character.height();
    result["base_height_cm"] = ccb::domains::character::base_height( character );
    result["male"] = character.get_gender();
    result["bmi"] = ccb::domains::character::get_bmi( character );
    result["fat_bmi"] = character.get_bmi_fat();
    result["lean_bmi"] = ccb::domains::character::get_bmi_lean( character );
    result["bmi_permil"] = static_cast<int>(
                               std::round(
                                   character.get_bmi_fat() * 1000.0f ) );
    result["size_index"] = static_cast<int>(
                               character.get_size() );
    return result;
}

sol::table set_character_demographics(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const character_demographic_updates updates =
        read_character_demographic_updates( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table before = character_demographic_state(
                            state, *character );
    if( updates.age ) {
        ccb::domains::character::mod_base_age( *character,
                                               *updates.age - character->age() );
    }
    if( updates.height_cm ) {
        // Mirrors talker_character::set_height and therefore the legacy
        // assignment semantic: the supplied value becomes base height.
        ccb::domains::character::set_base_height( *character,  *updates.height_cm );
    }
    if( updates.male.has_value() ) {
        character->set_gender( *updates.male );
        character = resolve_exact_character(
                        handle, runtime_generation, world_generation, error );
        if( character == nullptr ) {
            return make_game_error_result( state, *error );
        }
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = character_demographic_state(
                         state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table character_attribute_state(
    sol::state_view lua, const Character &character )
{
    sol::table result = lua.create_table();
    result["strength"] = character.get_str();
    result["dexterity"] = character.get_dex();
    result["perception"] = character.get_per();
    result["intelligence"] = character.get_int();
    result["strength_base"] = character.get_str_base();
    result["dexterity_base"] = character.get_dex_base();
    result["perception_base"] = character.get_per_base();
    result["intelligence_base"] = character.get_int_base();
    result["strength_bonus"] = character.get_str_bonus();
    result["dexterity_bonus"] = character.get_dex_bonus();
    result["perception_bonus"] = character.get_per_bonus();
    result["intelligence_bonus"] = character.get_int_bonus();
    return result;
}

struct character_attribute_updates {
    std::optional<int> strength_base;
    std::optional<int> dexterity_base;
    std::optional<int> perception_base;
    std::optional<int> intelligence_base;
    std::optional<int> strength_bonus;
    std::optional<int> dexterity_bonus;
    std::optional<int> perception_bonus;
    std::optional<int> intelligence_bonus;
};

static character_attribute_updates read_character_attribute_updates(
    const sol::table &requested, const std::string &api_name )
{
    character_attribute_updates result;
    for( const auto &entry : requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " field names must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "strength_base" && key != "dexterity_base" &&
            key != "perception_base" && key != "intelligence_base" &&
            key != "strength_bonus" && key != "dexterity_bonus" &&
            key != "perception_bonus" && key != "intelligence_bonus" ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " received unknown field '" ).append( key ).append( "'" ) );
        }
        if( !entry.second.is<lua_Integer>() ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " field '" ).append( key ).append( "' must be an integer" ) );
        }
        const lua_Integer value = entry.second.as<lua_Integer>();
        if( value < -maximum_character_attribute ||
            value > maximum_character_attribute ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " field '" ).append(
                    key ).append( "' must be within -1000000..1000000" ) );
        }
        const int native_value = static_cast<int>( value );
        if( key == "strength_base" ) {
            result.strength_base = native_value;
        } else if( key == "dexterity_base" ) {
            result.dexterity_base = native_value;
        } else if( key == "perception_base" ) {
            result.perception_base = native_value;
        } else if( key == "intelligence_base" ) {
            result.intelligence_base = native_value;
        } else if( key == "strength_bonus" ) {
            result.strength_bonus = native_value;
        } else if( key == "dexterity_bonus" ) {
            result.dexterity_bonus = native_value;
        } else if( key == "perception_bonus" ) {
            result.perception_bonus = native_value;
        } else {
            result.intelligence_bonus = native_value;
        }
    }
    if( !result.strength_base && !result.dexterity_base &&
        !result.perception_base && !result.intelligence_base &&
        !result.strength_bonus && !result.dexterity_bonus &&
        !result.perception_bonus && !result.intelligence_bonus ) {
        throw std::invalid_argument(
            api_name + " requires at least one attribute field" );
    }
    return result;
}

static std::optional<int> adjusted_character_attribute(
    const int current, const int delta )
{
    const std::int64_t adjusted =
        static_cast<std::int64_t>( current ) + delta;
    if( adjusted < -maximum_character_attribute ||
        adjusted > maximum_character_attribute ) {
        return std::nullopt;
    }
    return static_cast<int>( adjusted );
}

sol::table change_character_attributes(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested, const bool relative,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::string api_name = relative ?
                                 "services.characters.modify_attributes" :
                                 "services.characters.set_attributes";
    const character_attribute_updates updates =
        read_character_attribute_updates( requested, api_name );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    character_attribute_updates assigned = updates;
    if( relative ) {
        if( updates.strength_base ) {
            assigned.strength_base = adjusted_character_attribute(
                                         character->get_str_base(),
                                         *updates.strength_base );
        }
        if( updates.dexterity_base ) {
            assigned.dexterity_base = adjusted_character_attribute(
                                          character->get_dex_base(),
                                          *updates.dexterity_base );
        }
        if( updates.perception_base ) {
            assigned.perception_base = adjusted_character_attribute(
                                           character->get_per_base(),
                                           *updates.perception_base );
        }
        if( updates.intelligence_base ) {
            assigned.intelligence_base = adjusted_character_attribute(
                                             character->get_int_base(),
                                             *updates.intelligence_base );
        }
        if( updates.strength_bonus ) {
            assigned.strength_bonus = adjusted_character_attribute(
                                          character->get_str_bonus(),
                                          *updates.strength_bonus );
        }
        if( updates.dexterity_bonus ) {
            assigned.dexterity_bonus = adjusted_character_attribute(
                                           character->get_dex_bonus(),
                                           *updates.dexterity_bonus );
        }
        if( updates.perception_bonus ) {
            assigned.perception_bonus = adjusted_character_attribute(
                                            character->get_per_bonus(),
                                            *updates.perception_bonus );
        }
        if( updates.intelligence_bonus ) {
            assigned.intelligence_bonus = adjusted_character_attribute(
                                              character->get_int_bonus(),
                                              *updates.intelligence_bonus );
        }
        if( ( updates.strength_base && !assigned.strength_base ) ||
            ( updates.dexterity_base && !assigned.dexterity_base ) ||
            ( updates.perception_base && !assigned.perception_base ) ||
            ( updates.intelligence_base && !assigned.intelligence_base ) ||
            ( updates.strength_bonus && !assigned.strength_bonus ) ||
            ( updates.dexterity_bonus && !assigned.dexterity_bonus ) ||
            ( updates.perception_bonus && !assigned.perception_bonus ) ||
            ( updates.intelligence_bonus && !assigned.intelligence_bonus ) ) {
            return make_game_error_result( state, {
                "numeric_overflow",
                api_name + " would exceed the supported attribute range"
            } );
        }
    }

    sol::table before = character_attribute_state(
                            state, *character );
    if( assigned.strength_base ) {
        character->set_str_base( *assigned.strength_base );
    }
    if( assigned.dexterity_base ) {
        character->set_dex_base( *assigned.dexterity_base );
    }
    if( assigned.perception_base ) {
        character->set_per_base( *assigned.perception_base );
    }
    if( assigned.intelligence_base ) {
        character->set_int_base( *assigned.intelligence_base );
    }
    if( assigned.strength_bonus ) {
        character->set_str_bonus( *assigned.strength_bonus );
    }
    if( assigned.dexterity_bonus ) {
        character->set_dex_bonus( *assigned.dexterity_bonus );
    }
    if( assigned.perception_bonus ) {
        character->set_per_bonus( *assigned.perception_bonus );
    }
    if( assigned.intelligence_bonus ) {
        character->set_int_bonus( *assigned.intelligence_bonus );
    }
    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = character_attribute_state(
                         state, *character );
    value["relative"] = relative;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table change_character_kill_xp(
    sol::this_state lua, const game_handle &handle,
    const std::int64_t requested, const bool relative,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const std::string api_name = relative ?
                                 "services.characters.modify_kill_xp" :
                                 "services.characters.set_kill_xp";
    if( requested < std::numeric_limits<int>::min() ||
        requested > std::numeric_limits<int>::max() ) {
        throw std::invalid_argument(
            api_name + " value is outside native integer bounds" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int before = character->identity().kill_xp;
    const std::int64_t assigned = relative ?
                                  static_cast<std::int64_t>( before ) + requested :
                                  requested;
    if( assigned < std::numeric_limits<int>::min() ||
        assigned > std::numeric_limits<int>::max() ) {
        return make_game_error_result( state, {
            "numeric_overflow",
            api_name + " would overflow native kill experience"
        } );
    }
    character->identity().kill_xp = static_cast<int>( assigned );
    sol::table value = state.create_table();
    value["before"] = before;
    value["requested"] = requested;
    value["after"] = character->identity().kill_xp;
    value["relative"] = relative;
    return make_game_value_result(
               state, sol::make_object(
                   state, std::move( value ) ) );
}

sol::table character_temperature_state(
    sol::state_view lua, const Character &character )
{
    sol::table result = lua.create_table();
    const std::vector<bodypart_id> parts =
        character.get_all_body_parts();
    if( parts.empty() ) {
        result["available"] = false;
        return result;
    }
    bodypart_id current_extreme = parts.front();
    bodypart_id convergent_extreme = parts.front();
    for( const bodypart_id &part : parts ) {
        if( units::abs(
                character.get_part_temp_cur( part ) - BODYTEMP_NORM ) >
            units::abs(
                character.get_part_temp_cur( current_extreme ) - BODYTEMP_NORM ) ) {
            current_extreme = part;
        }
        if( units::abs(
                character.get_part_temp_conv( part ) - BODYTEMP_NORM ) >
            units::abs(
                character.get_part_temp_conv( convergent_extreme ) - BODYTEMP_NORM ) ) {
            convergent_extreme = part;
        }
    }
    const units::temperature current =
        character.get_part_temp_cur( current_extreme );
    const units::temperature convergent =
        character.get_part_temp_conv( convergent_extreme );
    const units::temperature_delta legacy_delta =
        convergent - current;
    result["available"] = true;
    result["current_extreme_body_part"] = script_game_id(
            "body_part", current_extreme.id().str() );
    result["convergent_extreme_body_part"] = script_game_id(
                "body_part", convergent_extreme.id().str() );
    result["current_celsius"] = units::to_celsius( current );
    result["convergent_celsius"] = units::to_celsius( convergent );
    result["legacy_current"] =
        units::to_legacy_bodypart_temp( current );
    result["legacy_delta"] =
        units::to_legacy_bodypart_temp_delta( legacy_delta );
    result["delta_celsius"] =
        units::to_celsius_delta( legacy_delta );
    return result;
}

int body_part_limit( const sol::optional<int> &requested )
{
    const int value = requested.value_or( default_body_part_snapshot_limit );
    if( value < 0 ) {
        throw std::invalid_argument(
            "services.characters.snapshot body_part_limit cannot be negative" );
    }
    return std::min( value, maximum_body_part_snapshot_limit );
}

sol::table character_body_parts(
    sol::state_view lua, const Character &character, const int limit )
{
    const std::vector<bodypart_id> body_parts =
        character.get_all_body_parts();
    const std::size_t returned = std::min(
                                     body_parts.size(),
                                     static_cast<std::size_t>( limit ) );
    sol::table items = lua.create_table(
                           static_cast<int>( returned ), 0 );
    for( std::size_t index = 0; index < returned; ++index ) {
        const bodypart_id &part = body_parts[index];
        const int hp_max = character.get_part_hp_max( part );
        const int hp = character.get_part_hp_cur( part );
        sol::table entry = lua.create_table();
        entry["id"] = part.id().str();
        entry["name"] = body_part_name( part );
        entry["hp"] = hp;
        entry["hp_max"] = hp_max;
        entry["hp_percent"] = hp_max > 0 ?
                              static_cast<double>( hp ) / hp_max : 0.0;
        entry["encumbrance"] =
            character.get_part_encumbrance( part );
        entry["wetness"] = character.get_part_wetness( part );
        entry["wetness_percent"] =
            character.get_part_wetness_percentage( part );
        entry["temperature_c"] = units::to_celsius(
                                     character.get_part_temp_cur( part ) );
        entry["legacy_temperature"] =
            units::to_legacy_bodypart_temp(
                character.get_part_temp_conv( part ) );
        entry["main"] = part->main_part == part.id();
        entry["frostbite_timer"] =
            character.get_part_frostbite_timer( part );
        entry["broken"] = character.is_limb_broken( part );
        items[index + 1] = std::move( entry );
    }

    sol::table result = lua.create_table();
    result["items"] = std::move( items );
    result["total"] = body_parts.size();
    result["returned"] = returned;
    result["limit"] = limit;
    result["truncated"] = returned < body_parts.size();
    return result;
}

sol::table get_character_gender(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    return make_game_value_result(
               state, sol::make_object( state, character->get_gender() ? "male" : "female" ) );
}

sol::table set_character_gender(
    sol::this_state lua, const game_handle &handle,
    const std::string &gender,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( gender != "male" && gender != "female" ) {
        throw std::invalid_argument( "services.characters.set_gender expects 'male' or 'female'" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bool is_male = gender == "male";
    const bool changed = character->get_gender() != is_male;
    character->set_gender( is_male );
    character = resolve_exact_character( handle, runtime_generation, world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    sol::table value = state.create_table();
    value["gender"] = character->get_gender() ? "male" : "female";
    value["changed"] = changed;
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
