#pragma once
#ifndef CATA_SRC_MATH_PARSER_DIAG_SPLIT_INTERNAL_H
#define CATA_SRC_MATH_PARSER_DIAG_SPLIT_INTERNAL_H

#include <array> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <type_traits> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/cata_compiler_support.h" // IWYU pragma: export
#include "domains/systems/json.h" // IWYU pragma: export
#include "domains/systems/math_parser_diag.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/math_parser_type.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

namespace diag_func_detail
{

inline bool is_beta( char scope )
{
    switch( scope ) {
        case 'n':
            return true;
        case 'u':
        default:
            return false;
    }
}

constexpr bool is_true( double dbl )
{
    return dbl >= 1 || float_equals( dbl, 1 );
}

template <typename T>
constexpr std::string_view _str_type_of()
{
    if constexpr( std::is_same_v<T, units::energy> ) {
        return "energy";
    } else if constexpr( std::is_same_v<T, time_duration> ) {
        return "time";
    }
    return "cookies";
}

template <typename T, size_t N>
T _read_from_string( std::string_view s,
                     const std::array<std::pair<std::string_view, T>, N> &units )
{
    // TODO: LAMBDA_NORETURN_CLANG21x1 can be replaced with [[noreturn]] once we switch to C++23 on all compilers
    auto const error = [s]( char const * suffix, size_t /* offset */ ) LAMBDA_NORETURN_CLANG21x1 {
        throw math::runtime_error( R"(Failed to convert "%s" to a %s value: %s)", s,
        _str_type_of<T>(), suffix );
    };
    return detail::read_from_json_string_common<T>( s, units, error );
}

double addiction_intensity_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void addiction_turns_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double addiction_turns_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double armor_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double artifact_resonance_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double attack_speed_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void calories_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double calories_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double characters_nearby_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double charge_count_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double climate_control_str_chill_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double climate_control_str_heat_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double consumption_count_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double consumption_count_total_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double coverage_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void daily_health_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double daily_health_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double damage_level_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void degradation_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double degradation_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double distance_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double effect_duration_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double effect_intensity_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double enchant_val_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double encumbrance_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double energy_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double event_statistic_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double faction_food_supply_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void faction_like_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double faction_like_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void faction_power_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double faction_power_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void faction_respect_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double faction_respect_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void faction_size_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double faction_size_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void faction_trust_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double faction_trust_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void faction_wealth_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double faction_wealth_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double field_strength_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double food_fun_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void gender_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double gender_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double get_daily_calories( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double gun_damage_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void gut_calories_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double gut_calories_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void gut_vitamin_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double gut_vitamin_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double has_flag_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double has_trait_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double has_var_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double has_wielded_with_flag_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void health_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double health_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void hp_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double hp_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double hp_max_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void hunger_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double hunger_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void item_burnt_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double item_burnt_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double item_count_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double item_rad_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void item_rot_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double item_rot_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double knows_proficiency_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double light_level_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double limb_score_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double melee_damage_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double mod_order_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double monster_groups_nearby_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double monster_species_nearby_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double monsters_nearby_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double moon_phase_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void morale_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double morale_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double move_speed_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void npc_anger_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double npc_anger_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void npc_fear_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double npc_fear_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void npc_trust_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double npc_trust_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void npc_value_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double npc_value_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double num_input_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double option_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void oxygen_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double oxygen_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double oxygen_max_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void pain_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double pain_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double price_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double price_postapoc_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void proficiency_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double proficiency_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double quality_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void school_level_adjustment_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double school_level_adjustment_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double school_level_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void sensitive_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double sensitive_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void sensitive_mod_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double sensitive_mod_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void skill_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double skill_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void skill_exp_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double skill_exp_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double spell_count_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double spell_difficulty_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void spell_exp_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double spell_exp_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double spell_exp_for_level_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void spell_level_adjustment_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double spell_level_adjustment_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void spell_level_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void spellcasting_adjustment_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double spell_level_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double spell_sum_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double sum_traits_of_category_char_has_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double sum_traits_of_category_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double test_diag( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double test_str_len( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void time_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double time_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double time_since_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double time_until_eoc_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double time_until_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double u_val( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void u_val_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double ugliness_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double value_or_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double vehicle_prototype_price_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double vehicle_prototype_price_postapoc_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double vehicle_tank_fuel_price_postapoc_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double vision_range_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void vitamin_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double vitamin_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double volume_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double warmth_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
void weather_ass( double val, dialogue &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double weather_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );
double weight_eval( const_dialogue const &d, char scope, std::vector<diag_value> const &params, diag_kwargs const &kwargs );

} // namespace diag_func_detail

#endif // CATA_SRC_MATH_PARSER_DIAG_SPLIT_INTERNAL_H
