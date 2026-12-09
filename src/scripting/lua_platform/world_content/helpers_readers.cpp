#include "scripting/lua_platform/world_content/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::world_content_detail
{

std::set<std::string> read_string_set( const sol::optional<sol::table> &source,
                                       const char *description )
{
    if( !source ) {
        return {};
    }
    const std::vector<std::string> values = read_dense_array<std::string>( *source, description );
    return std::set<std::string>( values.begin(), values.end() );
}

std::vector<std::string> read_string_vector( const sol::optional<sol::table> &source,
        const char *description )
{
    return source ? read_dense_array<std::string>( *source, description ) :
           std::vector<std::string>();
}

void require_known_table_keys( const sol::table &source,
                               const std::set<std::string> &allowed,
                               const std::string_view description )
{
    for( const auto &entry : source ) {
        if( entry.first.get_type() != sol::type::string ||
            allowed.count( entry.first.as<std::string>() ) == 0 ) {
            throw std::invalid_argument(
                std::string( description ) + " contains an unknown field" );
        }
    }
}

price_rule_data read_price_rule( const sol::table &rule )
{
    price_rule_data result;
    result.item = rule.get_or( "item", std::string() );
    result.group = rule.get_or( "group", std::string() );
    result.category = rule.get_or( "category", std::string() );
    result.message = detail::read_singular_text_or(
                         rule.raw_get<sol::object>( "message" ), {}, "price rule message" );
    result.markup = rule.get_or( "markup", 1.0 );
    result.premium = rule.get_or( "premium", 1.0 );
    result.fixed_adjustment = read_optional<double>( rule, "fixed_adjustment" );
    result.price = read_optional<int>( rule, "price" );
    result.condition_handler = rule.get_or( "condition_handler", std::string() );
    if( !std::isfinite( result.markup ) || !std::isfinite( result.premium ) ||
        ( result.fixed_adjustment && !std::isfinite( *result.fixed_adjustment ) ) ) {
        throw std::invalid_argument( "price rule numeric values must be finite" );
    }
    return result;
}

authored_text read_authored_text( const sol::table &source, const std::string &field,
                                  const authored_text &fallback )
{
    return detail::read_singular_text_or( source.raw_get<sol::object>( field ), fallback,
                                          field );
}

std::optional<authored_text> read_optional_authored_text( const sol::table &source,
        const std::string &field )
{
    const sol::object value = source.raw_get<sol::object>( field );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return std::nullopt;
    }
    return detail::read_singular_text( value, {}, field );
}

std::array<int, 3> read_point( const sol::table &source, const char *description )
{
    const std::vector<int> values = read_dense_array<int>( source, description );
    if( values.size() != 3 ) {
        throw std::invalid_argument( std::string( description ) + " must have three integers" );
    }
    return { values[0], values[1], values[2] };
}

interval_data read_interval( const sol::optional<sol::table> &source,
                             interval_data fallback, const char *description )
{
    if( !source ) {
        return fallback;
    }
    const std::vector<int> values = read_dense_array<int>( *source, description );
    if( values.size() != 2 ) {
        throw std::invalid_argument( std::string( description ) + " must have two integers" );
    }
    int maximum = values[1];
    if( maximum < values[0] ) {
        if( maximum >= 0 ) {
            throw std::invalid_argument(
                std::string( description ) + " must be an ordered interval" );
        }
        maximum = std::numeric_limits<int>::max();
    }
    return { values[0], maximum };
}

integer_distribution_data read_integer_distribution( const sol::object &source,
        const char *description )
{
    integer_distribution_data result;
    if( source.get_type() == sol::type::number ) {
        if( !source.is<lua_Integer>() ) {
            throw std::invalid_argument( std::string( description ) +
                                         " fixed value must be an integer" );
        }
        result.fixed = source.as<int>();
        return result;
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( std::string( description ) +
                                     " must be an integer or distribution table" );
    }
    const sol::table descriptor = source.as<sol::table>();
    const sol::object fixed = descriptor.raw_get<sol::object>( "fixed" );
    const sol::object uniform = descriptor.raw_get<sol::object>( "uniform" );
    const sol::object poisson = descriptor.raw_get<sol::object>( "poisson" );
    const sol::object binomial = descriptor.raw_get<sol::object>( "binomial" );
    const auto present = []( const sol::object & value ) {
        return value.valid() && value.get_type() != sol::type::nil;
    };
    const int alternatives = static_cast<int>( present( fixed ) ) +
                             static_cast<int>( present( uniform ) ) +
                             static_cast<int>( present( poisson ) ) +
                             static_cast<int>( present( binomial ) );
    if( alternatives != 1 ) {
        throw std::invalid_argument( std::string( description ) +
                                     " requires exactly one of fixed, uniform, poisson, or binomial" );
    }
    if( const sol::optional<sol::table> bounds =
            descriptor.get<sol::optional<sol::table>>( "bounds" ) ) {
        result.bounds = read_interval( bounds, result.bounds, description );
    }
    if( present( fixed ) ) {
        if( !fixed.is<lua_Integer>() ) {
            throw std::invalid_argument( std::string( description ) +
                                         " fixed value must be an integer" );
        }
        result.fixed = fixed.as<int>();
    } else if( present( uniform ) ) {
        if( uniform.get_type() != sol::type::table ) {
            throw std::invalid_argument( std::string( description ) +
                                         " uniform value must be a two-integer array" );
        }
        result.type = integer_distribution_data::kind::uniform;
        const sol::optional<sol::table> uniform_values = uniform.as<sol::table>();
        result.bounds = read_interval( uniform_values, result.bounds, description );
    } else if( present( poisson ) ) {
        result.type = integer_distribution_data::kind::poisson;
        result.parameter = poisson.as<double>();
        if( !std::isfinite( result.parameter ) || result.parameter <= 0.0 ) {
            throw std::invalid_argument( std::string( description ) +
                                         " poisson mean must be finite and positive" );
        }
    } else {
        if( binomial.get_type() != sol::type::table ) {
            throw std::invalid_argument( std::string( description ) +
                                         " binomial value must be { trials, probability }" );
        }
        const sol::table values = binomial.as<sol::table>();
        if( values.size() != 2 || !values.raw_get<sol::object>( 1 ).is<lua_Integer>() ) {
            throw std::invalid_argument( std::string( description ) +
                                         " binomial value must be { integer trials, probability }" );
        }
        result.type = integer_distribution_data::kind::binomial;
        result.trials = values.raw_get<int>( 1 );
        result.parameter = values.raw_get<double>( 2 );
        if( result.trials < 0 || !std::isfinite( result.parameter ) ||
            result.parameter < 0.0 || result.parameter > 1.0 ) {
            throw std::invalid_argument( std::string( description ) +
                                         " has invalid binomial parameters" );
        }
    }
    if( result.bounds.minimum < 0 || result.bounds.maximum < result.bounds.minimum ) {
        throw std::invalid_argument( std::string( description ) + " has invalid bounds" );
    }
    return result;
}

int_distribution make_integer_distribution( const integer_distribution_data &source )
{
    switch( source.type ) {
        case integer_distribution_data::kind::fixed:
            return int_distribution( source.fixed );
        case integer_distribution_data::kind::uniform:
            return int_distribution::uniform( source.bounds.minimum, source.bounds.maximum );
        case integer_distribution_data::kind::poisson:
            return int_distribution::poisson( source.parameter, source.bounds.minimum,
                                              source.bounds.maximum );
        case integer_distribution_data::kind::binomial:
            return int_distribution::binomial( source.trials, source.parameter,
                                               source.bounds.minimum, source.bounds.maximum );
    }
    throw std::invalid_argument( "unknown integer distribution type" );
}

cube_direction read_cube_direction( const std::string &value )
{
    static const std::map<std::string, cube_direction> directions = {
        { "north", cube_direction::north }, { "east", cube_direction::east },
        { "south", cube_direction::south }, { "west", cube_direction::west },
        { "above", cube_direction::above }, { "below", cube_direction::below }
    };
    const auto found = directions.find( value );
    if( found == directions.end() ) {
        throw std::invalid_argument( "unknown cube direction '" + value + "'" );
    }
    return found->second;
}

om_direction::type read_rotation( const std::string &value )
{
    static const std::map<std::string, om_direction::type> directions = {
        { "north", om_direction::type::north }, { "east", om_direction::type::east },
        { "south", om_direction::type::south }, { "west", om_direction::type::west }
    };
    const auto found = directions.find( value );
    if( found == directions.end() ) {
        throw std::invalid_argument( "unknown overmap rotation '" + value + "'" );
    }
    return found->second;
}

distribution_data read_distribution_object( const sol::object &source,
        const std::size_t depth )
{
    if( depth > 16 ) {
        throw std::invalid_argument( "distribution nesting exceeds 16 levels" );
    }
    distribution_data result;
    if( !source.valid() || source.get_type() == sol::type::nil ) {
        return result;
    }
    if( source.get_type() == sol::type::number ) {
        result.first = source.as<double>();
        if( !std::isfinite( result.first ) ) {
            throw std::invalid_argument( "distribution constant must be finite" );
        }
        return result;
    }
    if( source.get_type() != sol::type::table ) {
        throw std::invalid_argument( "distribution must be a number or table" );
    }
    const sol::table descriptor = source.as<sol::table>();
    result.add = descriptor.get_or( "add", 0.0 );
    if( !std::isfinite( result.add ) ) {
        throw std::invalid_argument( "distribution add must be finite" );
    }
    int alternatives = 0;
    for( const char *key : {
             "constant", "one_in", "rng", "dice", "sum", "mul"
         } ) {
        const sol::object value = descriptor.raw_get<sol::object>( key );
        alternatives += value.valid() && value.get_type() != sol::type::nil ? 1 : 0;
    }
    if( alternatives != 1 ) {
        throw std::invalid_argument(
            "distribution requires exactly one of constant, one_in, rng, dice, sum, or mul" );
    }
    if( const sol::optional<sol::table> random =
            descriptor.get<sol::optional<sol::table>>( "rng" ) ) {
        const std::vector<int> values = read_dense_array<int>( *random, "distribution rng" );
        if( values.size() != 2 ) {
            throw std::invalid_argument( "distribution rng must have two integers" );
        }
        result.type = distribution_data::kind::random;
        result.first = values[0];
        result.second = values[1];
    } else if( const sol::optional<sol::table> dice =
                   descriptor.get<sol::optional<sol::table>>( "dice" ) ) {
        const std::vector<int> values = read_dense_array<int>( *dice, "distribution dice" );
        if( values.size() != 2 ) {
            throw std::invalid_argument( "distribution dice must have two integers" );
        }
        result.type = distribution_data::kind::dice;
        result.first = values[0];
        result.second = values[1];
    } else if( const sol::optional<double> one_in =
                   descriptor.get<sol::optional<double>>( "one_in" ) ) {
        if( !std::isfinite( *one_in ) || *one_in <= 0.0 ) {
            throw std::invalid_argument( "distribution one_in must be finite and positive" );
        }
        result.type = distribution_data::kind::one_in;
        result.first = *one_in;
    } else if( const sol::optional<sol::table> sum =
                   descriptor.get<sol::optional<sol::table>>( "sum" ) ) {
        result.type = distribution_data::kind::sum;
        const std::size_t count = sum->size();
        if( count == 0 || count > 64 ) {
            throw std::invalid_argument( "distribution sum needs 1 to 64 terms" );
        }
        result.terms.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object term = sum->raw_get<sol::object>( index );
            if( !term.valid() || term.get_type() == sol::type::nil ) {
                throw std::invalid_argument( "distribution sum must be a dense array" );
            }
            result.terms.push_back( read_distribution_object( term, depth + 1 ) );
        }
    } else if( const sol::optional<sol::table> multiply =
                   descriptor.get<sol::optional<sol::table>>( "mul" ) ) {
        result.type = distribution_data::kind::multiply;
        const std::size_t count = multiply->size();
        if( count == 0 || count > 64 ) {
            throw std::invalid_argument( "distribution mul needs 1 to 64 terms" );
        }
        result.terms.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object term = multiply->raw_get<sol::object>( index );
            if( !term.valid() || term.get_type() == sol::type::nil ) {
                throw std::invalid_argument( "distribution mul must be a dense array" );
            }
            result.terms.push_back( read_distribution_object( term, depth + 1 ) );
        }
    } else {
        result.first = descriptor.get<double>( "constant" );
        if( !std::isfinite( result.first ) ) {
            throw std::invalid_argument( "distribution constant must be finite" );
        }
    }
    return result;
}

distribution_data read_distribution_member( const sol::table &source,
        const char *key )
{
    return read_distribution_object( source.raw_get<sol::object>( key ), 0 );
}

distribution make_distribution( const distribution_data &source )
{
    distribution result;
    switch( source.type ) {
        case distribution_data::kind::constant:
            result = distribution::constant( source.first );
            break;
        case distribution_data::kind::random:
            result = distribution::rng_roll( static_cast<int>( source.first ),
                                             static_cast<int>( source.second ) );
            break;
        case distribution_data::kind::dice:
            result = distribution::dice_roll( static_cast<int>( source.first ),
                                              static_cast<int>( source.second ) );
            break;
        case distribution_data::kind::one_in:
            result = distribution::chance( static_cast<float>( source.first ) );
            break;
        case distribution_data::kind::sum:
        case distribution_data::kind::multiply:
            result = make_distribution( source.terms.front() );
            for( auto term = std::next( source.terms.begin() );
                 term != source.terms.end(); ++term ) {
                result = source.type == distribution_data::kind::sum ?
                         result + make_distribution( *term ) :
                         result * make_distribution( *term );
            }
            break;
    }
    return source.add == 0.0 ? result :
           result + distribution::constant( static_cast<float>( source.add ) );
}


std::array<char32_t, 8> read_variant_symbols( const std::string &source,
        const std::string &part_id )
{
    const std::vector<std::string> symbols = utf8_display_split( source );
    std::array<char32_t, 8> result;
    if( symbols.size() == 1 ) {
        result.fill( UTF8_getch( symbols.front() ) );
        return result;
    }
    if( symbols.size() != result.size() ) {
        throw std::runtime_error( "vehicle part '" + part_id +
                                  "' variant symbols need one or eight characters" );
    }
    for( std::size_t index = 0; index < result.size(); ++index ) {
        result[index] = UTF8_getch( symbols[index] );
    }
    return result;
}

bool same_vehicle_part_placement( const vehicle_part_placement_data &lhs,
                                  const vehicle_part_placement_data &rhs )
{
    return lhs.position == rhs.position &&
           lhs.part == rhs.part &&
           lhs.variant == rhs.variant &&
           lhs.direction == rhs.direction &&
           lhs.with_ammo == rhs.with_ammo &&
           lhs.ammo_types == rhs.ammo_types &&
           lhs.ammo_quantity == rhs.ammo_quantity &&
           lhs.fuel == rhs.fuel &&
           lhs.tools == rhs.tools;
}

void set_npc_dialogue_topic( dialogue_chatbin &chat, const std::string &name,
                             const std::string &topic )
{
    static const std::map<std::string, std::string dialogue_chatbin::*> fields = {
        { "talk_radio", &dialogue_chatbin::talk_radio },
        { "talk_leader", &dialogue_chatbin::talk_leader },
        { "talk_friend", &dialogue_chatbin::talk_friend },
        { "talk_stole_item", &dialogue_chatbin::talk_stole_item },
        { "talk_wake_up", &dialogue_chatbin::talk_wake_up },
        { "talk_mug", &dialogue_chatbin::talk_mug },
        { "talk_stranger_aggressive", &dialogue_chatbin::talk_stranger_aggressive },
        { "talk_stranger_scared", &dialogue_chatbin::talk_stranger_scared },
        { "talk_stranger_wary", &dialogue_chatbin::talk_stranger_wary },
        { "talk_stranger_friendly", &dialogue_chatbin::talk_stranger_friendly },
        { "talk_stranger_neutral", &dialogue_chatbin::talk_stranger_neutral },
        { "talk_friend_guard", &dialogue_chatbin::talk_friend_guard },
        { "talk_mission_inquire", &dialogue_chatbin::talk_mission_inquire },
        { "talk_mission_describe_urgent", &dialogue_chatbin::talk_mission_describe_urgent }
    };
    const auto found = fields.find( name );
    if( found == fields.end() ) {
        throw std::runtime_error( "unknown NPC dialogue topic slot '" + name + "'" );
    }
    chat.*found->second = topic;
}

void set_npc_snippet( dialogue_chatbin_snippets &snippets,
                      const std::string &name, const authored_text &text )
{
    static const std::map<std::string, translation dialogue_chatbin_snippets::*> fields = {
        { "<acknowledged>", &dialogue_chatbin_snippets::snip_acknowledged },
        { "<camp_food_thanks>", &dialogue_chatbin_snippets::snip_camp_food_thanks },
        { "<camp_larder_empty>", &dialogue_chatbin_snippets::snip_camp_larder_empty },
        { "<camp_water_thanks>", &dialogue_chatbin_snippets::snip_camp_water_thanks },
        { "<cant_flee>", &dialogue_chatbin_snippets::snip_cant_flee },
        { "<close_distance>", &dialogue_chatbin_snippets::snip_close_distance },
        { "<combat_noise_warning>", &dialogue_chatbin_snippets::snip_combat_noise_warning },
        { "<danger_close_distance>", &dialogue_chatbin_snippets::snip_danger_close_distance },
        { "<done_mugging>", &dialogue_chatbin_snippets::snip_done_mugging },
        { "<far_distance>", &dialogue_chatbin_snippets::snip_far_distance },
        { "<fire_bad>", &dialogue_chatbin_snippets::snip_fire_bad },
        { "<fire_in_the_hole_h>", &dialogue_chatbin_snippets::snip_fire_in_the_hole_h },
        { "<fire_in_the_hole>", &dialogue_chatbin_snippets::snip_fire_in_the_hole },
        { "<general_danger_h>", &dialogue_chatbin_snippets::snip_general_danger_h },
        { "<general_danger>", &dialogue_chatbin_snippets::snip_general_danger },
        { "<heal_self>", &dialogue_chatbin_snippets::snip_heal_self },
        { "<hungry>", &dialogue_chatbin_snippets::snip_hungry },
        { "<im_leaving_you>", &dialogue_chatbin_snippets::snip_im_leaving_you },
        { "<its_safe_h>", &dialogue_chatbin_snippets::snip_its_safe_h },
        { "<its_safe>", &dialogue_chatbin_snippets::snip_its_safe },
        { "<keep_up>", &dialogue_chatbin_snippets::snip_keep_up },
        { "<kill_npc_h>", &dialogue_chatbin_snippets::snip_kill_npc_h },
        { "<kill_npc>", &dialogue_chatbin_snippets::snip_kill_npc },
        { "<kill_player_h>", &dialogue_chatbin_snippets::snip_kill_player_h },
        { "<let_me_pass>", &dialogue_chatbin_snippets::snip_let_me_pass },
        { "<lets_talk>", &dialogue_chatbin_snippets::snip_lets_talk },
        { "<medium_distance>", &dialogue_chatbin_snippets::snip_medium_distance },
        { "<monster_warning_h>", &dialogue_chatbin_snippets::snip_monster_warning_h },
        { "<monster_warning>", &dialogue_chatbin_snippets::snip_monster_warning },
        { "<movement_noise_warning>", &dialogue_chatbin_snippets::snip_movement_noise_warning },
        { "<need_batteries>", &dialogue_chatbin_snippets::snip_need_batteries },
        { "<need_booze>", &dialogue_chatbin_snippets::snip_need_booze },
        { "<need_fuel>", &dialogue_chatbin_snippets::snip_need_fuel },
        { "<no_to_thorazine>", &dialogue_chatbin_snippets::snip_no_to_thorazine },
        { "<run_away>", &dialogue_chatbin_snippets::snip_run_away },
        { "<speech_warning>", &dialogue_chatbin_snippets::snip_speech_warning },
        { "<thirsty>", &dialogue_chatbin_snippets::snip_thirsty },
        { "<wait>", &dialogue_chatbin_snippets::snip_wait },
        { "<warn_sleep>", &dialogue_chatbin_snippets::snip_warn_sleep },
        { "<yawn>", &dialogue_chatbin_snippets::snip_yawn },
        { "<yes_to_lsd>", &dialogue_chatbin_snippets::snip_yes_to_lsd },
        { "snip_pulp_zombie", &dialogue_chatbin_snippets::snip_pulp_zombie },
        { "snip_heal_player", &dialogue_chatbin_snippets::snip_heal_player },
        { "snip_mug_dontmove", &dialogue_chatbin_snippets::snip_mug_dontmove },
        { "snip_wound_infected", &dialogue_chatbin_snippets::snip_wound_infected },
        { "snip_wound_bite", &dialogue_chatbin_snippets::snip_wound_bite },
        { "snip_radiation_sickness", &dialogue_chatbin_snippets::snip_radiation_sickness },
        { "snip_bleeding", &dialogue_chatbin_snippets::snip_bleeding },
        { "snip_bleeding_badly", &dialogue_chatbin_snippets::snip_bleeding_badly },
        { "snip_lost_blood", &dialogue_chatbin_snippets::snip_lost_blood },
        { "snip_bye", &dialogue_chatbin_snippets::snip_bye },
        { "snip_consume_cant_accept", &dialogue_chatbin_snippets::snip_consume_cant_accept },
        { "snip_consume_cant_consume", &dialogue_chatbin_snippets::snip_consume_cant_consume },
        { "snip_consume_rotten", &dialogue_chatbin_snippets::snip_consume_rotten },
        { "snip_consume_eat", &dialogue_chatbin_snippets::snip_consume_eat },
        { "snip_consume_need_item", &dialogue_chatbin_snippets::snip_consume_need_item },
        { "snip_consume_med", &dialogue_chatbin_snippets::snip_consume_med },
        { "snip_consume_nocharge", &dialogue_chatbin_snippets::snip_consume_nocharge },
        { "snip_consume_use_med", &dialogue_chatbin_snippets::snip_consume_use_med },
        { "snip_give_nope", &dialogue_chatbin_snippets::snip_give_nope },
        { "snip_give_to_hallucination", &dialogue_chatbin_snippets::snip_give_to_hallucination },
        { "snip_give_cancel", &dialogue_chatbin_snippets::snip_give_cancel },
        { "snip_give_dangerous", &dialogue_chatbin_snippets::snip_give_dangerous },
        { "snip_give_wield", &dialogue_chatbin_snippets::snip_give_wield },
        { "snip_give_weapon_weak", &dialogue_chatbin_snippets::snip_give_weapon_weak },
        { "snip_give_carry", &dialogue_chatbin_snippets::snip_give_carry },
        { "snip_give_carry_cant", &dialogue_chatbin_snippets::snip_give_carry_cant },
        { "snip_give_carry_cant_few_space", &dialogue_chatbin_snippets::snip_give_carry_cant_few_space },
        { "snip_give_carry_cant_no_space", &dialogue_chatbin_snippets::snip_give_carry_cant_no_space },
        { "snip_give_carry_too_heavy", &dialogue_chatbin_snippets::snip_give_carry_too_heavy },
        { "snip_wear", &dialogue_chatbin_snippets::snip_wear }
    };
    const auto found = fields.find( name );
    if( found == fields.end() ) {
        throw std::runtime_error( "unknown NPC snippet slot '" + name + "'" );
    }
    snippets.*found->second = text.native();
}

} // namespace cata::lua_platform::world_content_detail

#endif // CATA_ENABLE_LUA_PLATFORM
