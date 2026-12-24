#include "scripting/lua_platform/creatures/creatures_internal.h"
#include "sim/prompts/scripting_prompt_port.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::creatures_service_detail
{

static sol::table character_mutable_state(
    sol::state_view lua, const Character &character )
{
    sol::table result = lua.create_table();
    result["moves"] = character.get_moves();
    result["pain"] = character.get_pain();
    result["stamina"] = character.get_stamina();
    result["hunger"] = character.get_hunger();
    result["thirst"] = character.get_thirst();
    result["sleepiness"] = character.get_sleepiness();
    result["focus"] = character.get_focus();
    result["radiation"] = character.get_rad();
    result["painkiller"] = character.get_painkiller();
    result["stored_kcal"] = character.get_stored_kcal();
    result["cash"] = character.identity().cash;
    return result;
}

sol::table adjust_character(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    const character_adjustments adjustments =
        read_character_adjustments( requested );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    sol::table before = character_mutable_state( state, *character );
    if( adjustments.moves != 0 ) {
        character->mod_moves( adjustments.moves );
    }
    if( adjustments.pain != 0 ) {
        character->mod_pain( adjustments.pain );
    }
    if( adjustments.stamina != 0 ) {
        character->mod_stamina( adjustments.stamina );
    }
    if( adjustments.hunger != 0 ) {
        character->mod_hunger( adjustments.hunger );
    }
    if( adjustments.thirst != 0 ) {
        character->mod_thirst( adjustments.thirst );
    }
    if( adjustments.sleepiness != 0 ) {
        character->mod_sleepiness( adjustments.sleepiness );
    }
    if( adjustments.focus != 0 ) {
        character->mod_focus( adjustments.focus );
    }
    if( adjustments.radiation != 0 ) {
        character->mod_rad( adjustments.radiation );
    }
    if( adjustments.painkiller != 0 ) {
        character->mod_painkiller( adjustments.painkiller );
    }
    if( adjustments.stored_kcal != 0 ) {
        character->mod_stored_kcal( adjustments.stored_kcal, true );
    }
    if( adjustments.cash != 0 ) {
        const std::int64_t next_cash =
            static_cast<std::int64_t>( character->identity().cash ) + adjustments.cash;
        character->identity().cash = static_cast<int>( std::clamp<std::int64_t>(
                                         next_cash,
                                         std::numeric_limits<int>::min(),
                                         std::numeric_limits<int>::max() ) );
    }

    sol::table value = state.create_table();
    value["before"] = std::move( before );
    value["after"] = character_mutable_state( state, *character );
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

sol::table heal_character(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &body_part, const int amount,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation )
{
    if( amount <= 0 || amount > maximum_character_healing ) {
        throw std::invalid_argument(
            "services.characters.heal amount must be between 1 and 10000" );
    }
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character(
                               handle, runtime_generation,
                               world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const bodypart_id part = character_body_part(
                                 *character, body_part,
                                 "services.characters.heal" );
    const int before = character->get_part_hp_cur( part );
    character->heal( part, amount );
    Character *after_character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( after_character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    const int after = after_character->get_part_hp_cur( part );
    const int maximum = after_character->get_part_hp_max( part );

    sol::table value = state.create_table();
    value["body_part"] = body_part;
    value["requested"] = amount;
    value["before"] = before;
    value["after"] = after;
    value["maximum"] = maximum;
    value["healed"] = after - before;
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

struct character_body_part_picker_options {
    std::optional<bool> wounded;
    std::vector<bp_type> types;
    std::vector<bp_type> excluded_types;
    std::vector<json_character_flag> flags;
    std::vector<json_character_flag> excluded_flags;
    std::string title = "Select a body part.";
    bool allow_cancel = true;
};

static std::vector<std::string> body_part_picker_string_array(
    const sol::object &value, const std::string &name )
{
    if( !value.is<sol::table>() ) {
        throw std::invalid_argument(
            "services.characters body part picker option '" + name +
            "' must be an array of strings" );
    }
    const sol::table table = value.as<sol::table>();
    if( table.size() > maximum_body_part_snapshot_limit ) {
        throw std::invalid_argument(
            "services.characters body part picker option '" + name +
            "' exceeds the native body part limit" );
    }
    std::vector<std::string> result;
    result.reserve( table.size() );
    for( std::size_t index = 1; index <= table.size(); ++index ) {
        const sol::object entry = table.raw_get<sol::object>( index );
        if( !entry.valid() || entry.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.characters body part picker option '" + name +
                "' must be a dense array of strings" );
        }
        const std::string text = entry.as<std::string>();
        if( text.empty() || text.size() > 128 ||
            text.find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument(
                "services.characters body part picker option '" + name +
                "' contains an invalid value" );
        }
        result.push_back( text );
    }
    return result;
}

static character_body_part_picker_options read_body_part_picker_options(
    const sol::optional<sol::table> &requested )
{
    character_body_part_picker_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                "services.characters.pick_body_part option names must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "wounded" && key != "types" &&
            key != "exclude_types" && key != "flags" &&
            key != "exclude_flags" && key != "title" &&
            key != "allow_cancel" ) {
            throw std::invalid_argument(
                "services.characters.pick_body_part received unknown option '" +
                key + "'" );
        }
        if( key == "wounded" ) {
            if( !entry.second.is<bool>() ) {
                throw std::invalid_argument(
                    "services.characters.pick_body_part option 'wounded' must be boolean" );
            }
            result.wounded = entry.second.as<bool>();
        } else if( key == "types" || key == "exclude_types" ) {
            const std::vector<std::string> values =
                body_part_picker_string_array( entry.second, key );
            std::vector<bp_type> &destination = key == "types" ?
                                                result.types :
                                                result.excluded_types;
            destination.reserve( values.size() );
            for( const std::string &value : values ) {
                destination.push_back(
                    io::string_to_enum<bp_type>( value ) );
            }
        } else if( key == "flags" || key == "exclude_flags" ) {
            const std::vector<std::string> values =
                body_part_picker_string_array( entry.second, key );
            std::vector<json_character_flag> &destination =
                key == "flags" ? result.flags : result.excluded_flags;
            destination.reserve( values.size() );
            for( const std::string &value : values ) {
                destination.emplace_back( value );
            }
        } else if( key == "title" ) {
            if( !entry.second.is<std::string>() ) {
                throw std::invalid_argument(
                    "services.characters.pick_body_part option 'title' must be a string" );
            }
            result.title = entry.second.as<std::string>();
            if( result.title.empty() || result.title.size() > 512 ||
                result.title.find( '\0' ) != std::string::npos ) {
                throw std::invalid_argument(
                    "services.characters.pick_body_part option 'title' must contain 1..512 bytes" );
            }
        } else if( !entry.second.is<bool>() ) {
            throw std::invalid_argument(
                "services.characters.pick_body_part option 'allow_cancel' must be boolean" );
        } else {
            result.allow_cancel = entry.second.as<bool>();
        }
    }
    return result;
}

sol::table pick_character_body_part(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    const std::size_t world_generation,
    const bool interactive )
{
    const character_body_part_picker_options options =
        read_body_part_picker_options( requested_options );
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    const Character *character = resolve_exact_character(
                                     handle, runtime_generation,
                                     world_generation, error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }
    if( interactive && character->script_actor_kind() != "avatar" ) {
        return make_game_error_result( state, {
            "wrong_target",
            "services.characters.choose_body_part requires the avatar"
        } );
    }

    std::vector<bodypart_id> candidates;
    for( const bodypart_id &part : character->get_all_body_parts(
             get_body_part_flags::only_main | get_body_part_flags::sorted ) ) {
        if( options.wounded &&
            character->get_part( part )->has_wounds() != *options.wounded ) {
            continue;
        }
        if( !options.types.empty() &&
            std::none_of(
                options.types.begin(), options.types.end(),
        [&part]( const bp_type type ) {
        return part->has_type( type );
        } ) ) {
            continue;
        }
        if( std::any_of(
                options.excluded_types.begin(),
                options.excluded_types.end(),
        [&part]( const bp_type type ) {
        return part->has_type( type );
        } ) ) {
            continue;
        }
        if( !std::all_of(
                options.flags.begin(), options.flags.end(),
        [&part]( const json_character_flag & flag ) {
        return part->has_flag( flag );
        } ) ) {
            continue;
        }
        if( std::any_of(
                options.excluded_flags.begin(),
                options.excluded_flags.end(),
        [&part]( const json_character_flag & flag ) {
        return part->has_flag( flag );
        } ) ) {
            continue;
        }
        candidates.push_back( part );
    }
    if( candidates.empty() ) {
        return make_game_error_result( state, {
            "no_match",
            "services.characters.pick_body_part found no matching body part"
        } );
    }
    std::optional<bodypart_id> picked;
    if( interactive && candidates.size() > 1 ) {
        std::vector<std::string> labels;
        labels.reserve( candidates.size() );
        for( const bodypart_id &part : candidates ) {
            labels.push_back( body_part_name( part ) );
        }
        const int chosen = ccb::sim::prompts::choose_scripting_simple_menu( "lua_platform::choose_bodypart",
                           options.title, labels, options.allow_cancel );
        if( chosen >= 0 &&
            chosen < static_cast<int>( candidates.size() ) ) {
            picked = candidates[static_cast<std::size_t>( chosen )];
        }
    } else {
        picked = candidates.at(
                     static_cast<std::size_t>(
                         ccb::sim::random::range( ( character != nullptr ? character->world() : nullptr ),  0,
                                 static_cast<int>( candidates.size() - 1 ) ) ) );
    }
    sol::table value = state.create_table();
    value["accepted"] = picked.has_value();
    value["cancelled"] = !picked.has_value();
    if( picked ) {
        value["body_part"] = script_game_id(
                                 "body_part", picked->id().str() );
    } else {
        value["body_part"] = sol::nil;
    }
    value["candidates"] = candidates.size();
    value["interactive"] = interactive;
    if( options.wounded ) {
        value["wounded"] = *options.wounded;
    }
    return make_game_value_result(
               state, sol::make_object( state, std::move( value ) ) );
}

static double bounded_damage_number( const sol::object &value,
                                     const std::string &field,
                                     const double fallback,
                                     const double minimum,
                                     const double maximum,
                                     const std::string &api_name =
                                             "services.characters.damage" )
{
    if( !value.valid() || value.get_type() == sol::type::lua_nil ) {
        return fallback;
    }
    if( value.get_type() != sol::type::number ) {
        throw std::invalid_argument(
            api_name + " option '" + field +
            "' must be a finite number" );
    }
    const double requested = value.as<double>();
    if( !std::isfinite( requested ) || requested < minimum ||
        requested > maximum ) {
        throw std::invalid_argument(
            api_name + " option '" + field +
            "' is outside its bounded range" );
    }
    return requested;
}

static int bounded_damage_hit_option( const sol::object &value,
                                      const std::string &field,
                                      const int fallback,
                                      const int minimum,
                                      const std::string &api_name =
                                              "services.characters.damage" )
{
    const double requested = bounded_damage_number(
                                 value, field, fallback, minimum,
                                 maximum_character_hit_option, api_name );
    if( std::trunc( requested ) != requested ) {
        throw std::invalid_argument(
            api_name + " option '" + field +
            "' must be an integer" );
    }
    return static_cast<int>( requested );
}

character_damage_options read_character_damage_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name,
    const bool allow_source )
{
    character_damage_options result;
    if( !requested ) {
        return result;
    }
    for( const auto &entry : *requested ) {
        if( entry.first.get_type() != sol::type::string ) {
            throw std::invalid_argument(
                api_name + " option keys must be strings" );
        }
        const std::string key = entry.first.as<std::string>();
        if( key != "body_part" && key != "armor_penetration" &&
            key != "armor_penetration_multiplier" &&
            key != "damage_multiplier" && key != "min_hit" &&
            key != "max_hit" && key != "hit_roll" &&
            key != "can_attack_high" && !( allow_source && key == "source" ) ) {
            throw std::invalid_argument(
                std::string( api_name ).append( " received unknown option '" ).append( key ).append( "'" ) );
        }
    }
    const sol::object body_part = ( *requested )["body_part"];
    if( body_part.valid() && body_part.get_type() != sol::type::lua_nil ) {
        if( !body_part.is<script_game_id>() ) {
            throw std::invalid_argument(
                api_name + " option 'body_part' must be GameId<body_part>" );
        }
        result.body_part = body_part.as<script_game_id>();
    }
    if( allow_source ) {
        const sol::object source = ( *requested )["source"];
        if( source.valid() && source.get_type() != sol::type::lua_nil ) {
            if( !source.is<game_handle>() ) {
                throw std::invalid_argument(
                    api_name + " option 'source' must be a Creature GameHandle" );
            }
            result.source = source.as<game_handle>();
        }
    }
    result.armor_penetration = bounded_damage_number(
                                   ( *requested )["armor_penetration"],
                                   "armor_penetration", result.armor_penetration,
                                   -maximum_character_damage,
                                   maximum_character_damage, api_name );
    result.armor_penetration_multiplier = bounded_damage_number(
            ( *requested )["armor_penetration_multiplier"],
            "armor_penetration_multiplier",
            result.armor_penetration_multiplier,
            -maximum_character_damage_multiplier,
            maximum_character_damage_multiplier, api_name );
    result.damage_multiplier = bounded_damage_number(
                                   ( *requested )["damage_multiplier"],
                                   "damage_multiplier", result.damage_multiplier,
                                   -maximum_character_damage_multiplier,
                                   maximum_character_damage_multiplier,
                                   api_name );
    result.min_hit = bounded_damage_hit_option(
                         ( *requested )["min_hit"], "min_hit", result.min_hit,
                         -1, api_name );
    result.max_hit = bounded_damage_hit_option(
                         ( *requested )["max_hit"], "max_hit", result.max_hit,
                         -1, api_name );
    result.hit_roll = bounded_damage_hit_option(
                          ( *requested )["hit_roll"], "hit_roll", result.hit_roll,
                          -maximum_character_hit_option, api_name );
    const sol::object can_attack_high = ( *requested )["can_attack_high"];
    if( can_attack_high.valid() &&
        can_attack_high.get_type() != sol::type::lua_nil ) {
        if( !can_attack_high.is<bool>() ) {
            throw std::invalid_argument(
                api_name + " option 'can_attack_high' must be boolean" );
        }
        result.can_attack_high = can_attack_high.as<bool>();
    }
    if( result.max_hit != -1 && result.max_hit < result.min_hit ) {
        throw std::invalid_argument(
            api_name + " options require max_hit >= min_hit" );
    }
    return result;
}

bodypart_id creature_body_part(
    const Creature &creature, const script_game_id &requested,
    const std::string &api_name )
{
    require_id_kind( requested, "body_part", api_name );
    const bodypart_id result = bodypart_str_id( requested.value() ).id();
    const std::vector<bodypart_id> available = creature.get_all_body_parts();
    if( std::find( available.begin(), available.end(), result ) ==
        available.end() ) {
        throw std::invalid_argument(
            api_name + " body part is not present on this creature" );
    }
    return result;
}

} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM
