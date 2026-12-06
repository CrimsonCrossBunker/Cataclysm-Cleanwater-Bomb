#include "domains/items/item_source.h"
#include "domains/iuse/iuse.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_set>
#include <variant>

#include "domains/items/ammo.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "activities/chopping_activity.h"
#include "domains/systems/color.h"
#include "domains/map/coords_fwd.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_contents.h"
#include "domains/game/init.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "activities/remote_vehicle_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/vitamin.h"
#include "domains/systems/weighted_list.h"
#include "item_core_internal.h"

/*
* Reads an array of toolmod ammo-to-itype maps in the following format:
* [ [ ammotype, [itype1, itype2, ..] ], .. ]
*/
namespace
{
class magazine_adaptor_reader : public generic_typed_reader<magazine_adaptor_reader>
{
    public:
        std::pair<ammotype, std::set<itype_id>> get_next( const JsonValue &val ) const {
            std::pair<ammotype, std::set<itype_id>> ret;
            if( !val.read( ret, false ) ) {
                val.throw_error( "magazine adaptor must be array in the form [ [ ammotype, [itype1, itype2, ..] ], .. ] " );
            }
            return ret;
        }
};
} // namespace

void islot_mod::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "ammo_modifier", ammo_modifier, auto_flags_reader<ammotype> {} );
    optional( jo, was_loaded, "capacity_multiplier", capacity_multiplier, 1.0f );
    optional( jo, was_loaded, "acceptable_ammo", acceptable_ammo, auto_flags_reader<ammotype> {} );
    optional( jo, was_loaded, "magazine_adaptor", magazine_adaptor, magazine_adaptor_reader{} );
    optional( jo, was_loaded, "pocket_mods", add_pockets );
    optional( jo, was_loaded, "consumption_mods", consumption_mods );
    optional( jo, was_loaded, "capacity_mods", capacity_mods );
}

void islot_book::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "max_level", level, 0 );
    optional( jo, was_loaded, "required_level", req, 0 );
    optional( jo, was_loaded, "read_fun", fun, 0 );
    optional( jo, was_loaded, "intelligence", intel, 0 );

    optional( jo, was_loaded, "time", time, 0_turns );

    optional( jo, was_loaded, "read_skill", skill, skill_id::NULL_ID() );
    optional( jo, was_loaded, "martial_art", martial_art, matype_id::NULL_ID() );
    optional( jo, was_loaded, "chapters", chapters, 0 );
    optional( jo, was_loaded, "generic", generic, false );
    optional( jo, was_loaded, "proficiencies", proficiencies );
    optional( jo, was_loaded, "scannable", is_scannable, true );
}

/**
 * Loads vitamin JSON for generic_factory
 * Format must be an array of array-pairs: [[a,b],[c,d]]
 * where a/c are string_id, b/d are int OR vitamin_units::mass string
 */
namespace
{
class vitamins_reader : public generic_typed_reader<vitamins_reader>
{
    public:
        std::pair<vitamin_id, std::variant<int, vitamin_units::mass>> get_next(
            const JsonValue &val ) const {
            if( val.test_array() ) {
                JsonArray arr = val.get_array();
                if( arr.size() == 2 ) {
                    vitamin_id vit( arr[0].get_string() );
                    if( arr[1].test_int() ) {
                        return std::pair( vit, std::variant<int, vitamin_units::mass>( arr[1].get_int() ) );
                    } else {
                        vitamin_units::mass val = read_from_json_string( arr[1], vitamin_units::mass_units );
                        return std::pair( vit, std::variant<int, vitamin_units::mass>( val ) );
                    }
                } else {
                    arr.throw_error( "vitamins reader read array without exactly two entries" );
                }
            }
            val.throw_error( "vitamins reader read non-array" );
        }
};
} // namespace

void islot_comestible::deserialize( const JsonObject &jo, std::string_view source )
{
    std::string src = "ccb";

    mandatory( jo, was_loaded, "comestible_type", comesttype );
    optional( jo, was_loaded, "tool", tool, itype_id::NULL_ID() );
    optional( jo, was_loaded, "charges", def_charges, numeric_bound_reader<int> {1}, 0 );
    optional( jo, was_loaded, "stack_size", stack_size );
    optional( jo, was_loaded, "quench", quench );
    optional( jo, was_loaded, "fun", fun );
    optional( jo, was_loaded, "stim", stim );
    optional( jo, was_loaded, "sensitive", sensitive );
    optional( jo, was_loaded, "sleepiness_mod", sleepiness_mod );
    optional( jo, was_loaded, "healthy", healthy );
    optional( jo, was_loaded, "parasites", parasites, numeric_bound_reader<int> {0} );
    optional( jo, was_loaded, "freezing_point", freeze_point );
    optional( jo, was_loaded, "spoils_in", spoils, time_bound_reader{0_seconds} );
    optional( jo, was_loaded, "cooks_like", cooks_like );
    optional( jo, was_loaded, "eats_like", eats_like );
    optional( jo, was_loaded, "smoking_result", smoking_result, itype_id::NULL_ID() );
    optional( jo, was_loaded, "cook_result", cook_result, itype_id::NULL_ID() );
    optional( jo, was_loaded, "cook_cost_energy", cook_cost_energy,
              units_bound_reader<units::energy> {0_kJ} );
    optional( jo, was_loaded, "petfood", petfood, string_reader{} );
    optional( jo, was_loaded, "monotony_penalty", monotony_penalty, -1 );
    optional( jo, was_loaded, "calories", default_nutrition.calories );

    optional( jo, was_loaded, "contamination", contamination,
              weighted_string_id_reader<diseasetype_id, float> { 1.0f } );
    optional( jo, was_loaded, "vitamins", default_nutrition.vitamins_,
              vitamins_reader {} );
    optional( jo, was_loaded, "addiction_potential", default_addict_potential );

    optional( jo, was_loaded, "addiction_type", addictions,
              weighted_string_id_reader<addiction_id, int> {default_addict_potential} );

    if( jo.has_member( "consumption_effect_on_conditions" ) ) {
        static_cast<void>( jo.get_member( "consumption_effect_on_conditions" ) );
    }
    if( const auto handler = jo.get_member_opt( "//ccb_lua_consume_handler" ) ) {
        if( handler->has_source_file() ) {
            handler->throw_error( "item consumption handler metadata is reserved for ordered Lua definitions" );
        }
        lua_platform_mod = std::string( source );
        lua_platform_consume_handler = handler->get_string();
    }
    optional( jo, was_loaded, "rot_spawn", rot_spawn );

    if( smoking_result != itype_id::NULL_ID() && comesttype == "INVALID" ) {
        jo.throw_error( "comestible_type INVALID cannot have smoking_result" );
    }
    if( cook_result != itype_id::NULL_ID() && comesttype == "INVALID" ) {
        jo.throw_error( "comestible_type INVALID cannot have cook_result" );
    }
}

namespace
{
struct generic_result_reader : generic_typed_reader < generic_result_reader > {
    static constexpr bool read_objects = true;
    std::pair < std::pair < itype_id, std::string>, int > get_next( const JsonValue &jv ) const {
        std::pair < std::pair < itype_id, std::string>, int > ret;
        // "yeast": 2,
        if( const JsonMember *jm = jv.as_json_member() ) {
            ret.first.first = itype_id( jm->name() );
            jm->read( ret.second );
            return ret;
        }
        // "yeast"
        if( jv.test_string() ) {
            jv.read( ret.first.first );
            ret.second = 1;
            return ret;
        }
        // { "item": "yeast", "count": 2, "variant": "foo" }
        JsonObject jo = jv.get_object();
        mandatory( jo, false, "item", ret.first.first );
        optional( jo, false, "variant", ret.first.second, "" );
        optional( jo, false, "count", ret.second, 1 );
        return ret;
    }
};
} // namespace

void islot_brewable::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "brew_time", time, 1_turns );
    mandatory( jo, was_loaded, "brew_results", results, generic_result_reader{} );
}

void islot_compostable::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "compost_time", time, 1_turns );
    mandatory( jo, was_loaded, "compost_results", results, generic_result_reader{} );
}

void islot_seed::deserialize( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "plant_name", plant_name );
    mandatory( jo, was_loaded, "fruit", fruit_id );
    mandatory( jo, was_loaded, "growth_stages", growth_stages,
               pair_reader < flag_id, time_duration > {} );
    optional( jo, was_loaded, "growth_temp", growth_temp, 10_C );
    optional( jo, was_loaded, "seeds", spawn_seeds, true );
    optional( jo, was_loaded, "byproducts", byproducts );
    optional( jo, was_loaded, "required_terrain_flag", required_terrain_flag,
              ter_furn_flag::TFLAG_PLANTABLE );
    optional( jo, was_loaded, "water_consumption", water_consumption,
              irrigation::DEFAULT_SEED_WATER_CONSUMPTION );

    if( jo.has_object( "crop_climate" ) ) {
        climate = crop_climate_profile::load( jo.get_object( "crop_climate" ) );
    }

    for( const char *key : {
             "eoc_on_plant", "eoc_on_grow", "eoc_on_mature", "eoc_on_overgrow",
             "eoc_on_harvest", "eoc_on_fertilize", "eoc_on_water"
         } ) {
        if( jo.has_member( key ) ) {
            static_cast<void>( jo.get_member( key ) );
        }
    }
}

void throw_correction_data::deserialize( const JsonObject &jo )
{
    if( jo.has_member( "required_flag" ) ) {
        const JsonValue required = jo.get_member( "required_flag" );
        required_flags.clear();
        if( required.test_string() ) {
            required_flags.push_back( { flag_id( required.get_string() ) } );
        } else if( required.test_array() ) {
            const JsonArray alternatives = required.get_array();
            if( alternatives.empty() ) {
                required.throw_error( "required_flag must contain at least one flag clause" );
            }
            for( const JsonValue alternative : alternatives ) {
                if( alternative.test_string() ) {
                    required_flags.push_back( { flag_id( alternative.get_string() ) } );
                } else if( alternative.test_array() ) {
                    const JsonArray conjunction = alternative.get_array();
                    if( conjunction.empty() ) {
                        alternative.throw_error( "required_flag AND clauses must not be empty" );
                    }
                    std::vector<flag_id> clause;
                    for( const JsonValue flag : conjunction ) {
                        if( !flag.test_string() ) {
                            flag.throw_error( "required_flag AND clauses must contain only "
                                              "strings" );
                        }
                        clause.emplace_back( flag.get_string() );
                    }
                    required_flags.push_back( std::move( clause ) );
                } else {
                    alternative.throw_error( "required_flag alternatives must be strings or arrays "
                                             "of strings" );
                }
            }
        } else if( !required.test_null() ) {
            required.throw_error( "required_flag must be a string, an array, or null" );
        }
    }
    optional( jo, was_loaded, "allow_ammotype", allowed_ammo, auto_flags_reader<ammotype> {} );

    const auto load_optional_bound = [&jo]( const char *member, auto & target, const auto & reader ) {
        if( !jo.has_member( member ) ) {
            return;
        }
        const JsonValue value = jo.get_member( member );
        if( value.test_null() ) {
            target.reset();
        } else {
            target = reader.get_next( value );
        }
    };
    load_optional_bound( "min_weight", min_weight, units_bound_reader<units::mass> { 0_gram } );
    load_optional_bound( "max_weight", max_weight, units_bound_reader<units::mass> { 0_gram } );
    load_optional_bound( "max_volume", max_volume, units_bound_reader<units::volume> { 0_ml } );
    load_optional_bound( "max_length", max_length, units_bound_reader<units::length> { 0_mm } );
    load_optional_bound( "full_bonus_skill", full_bonus_skill, numeric_bound_reader{ 0 } );
    if( min_weight && max_weight && *min_weight > *max_weight ) {
        try {
            jo.throw_error_at( "min_weight",
                               "throw_correction_data: min_weight exceeds max_weight" );
        } catch( const JsonError &err ) {
            debugmsg( "Warning: %s", err.what() );
        }
    }

    optional( jo, was_loaded, "throw_damage_multiplier", damage_multiplier, 1.0f );
    optional( jo, was_loaded, "throw_range_multiplier", range_multiplier, 1.0f );
    optional( jo, was_loaded, "throw_stamina_multiplier", stamina_multiplier, 1.0f );
    optional( jo, was_loaded, "throw_dispersion_multiplier", dispersion_multiplier, 1.0f );
    optional( jo, was_loaded, "throw_speed_multiplier", speed_multiplier, 1.0f );
    optional( jo, was_loaded, "throw_weight_multiplier", weight_multiplier, 1.0f );
    was_loaded = true;
}

float throw_correction_data::skill_adjusted_bonus( float value, float throwing_skill,
        bool lower_is_better, float neutral ) const
{
    if( !full_bonus_skill || *full_bonus_skill == 0 || throwing_skill >= *full_bonus_skill ||
        ( lower_is_better ? value >= neutral : value <= neutral ) ) {
        return value;
    }
    const float proficiency = std::max( 0.0f, throwing_skill ) / *full_bonus_skill;
    return neutral + ( value - neutral ) * proficiency;
}

bool throw_correction_data::applies_to( const item &thrown ) const
{
    const bool unrestricted = required_flags.empty() && allowed_ammo.empty();
    const bool ammo_match = thrown.is_ammo() && allowed_ammo.count( thrown.ammo_type() ) > 0;
    const bool flags_match = std::any_of( required_flags.begin(), required_flags.end(),
    [&thrown]( const std::vector<flag_id> &clause ) {
        return std::all_of( clause.begin(), clause.end(), [&thrown]( const flag_id & flag ) {
            return thrown.has_flag( flag );
        } );
    } );
    if( !unrestricted && !flags_match && !ammo_match ) {
        return false;
    }

    units::mass weight = thrown.weight();
    units::volume volume = thrown.volume();
    if( thrown.count_by_charges() && thrown.charges > 1 ) {
        weight /= thrown.charges;
        volume /= thrown.charges;
    }
    return ( !min_weight || weight >= *min_weight ) &&
           ( !max_weight || weight <= *max_weight ) &&
           ( !max_volume || volume <= *max_volume ) &&
           ( !max_length || thrown.length() <= *max_length );
}

void islot_gunmod::deserialize( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "install_time", install_time );
    mandatory( jo, was_loaded, "mod_targets", usable, auto_flags_reader < gun_type_type > {} );
    optional( jo, was_loaded, "damage_modifier", damage );
    optional( jo, was_loaded, "loudness_modifier", loudness );
    optional( jo, was_loaded, "loudness_multiplier", loudness_multiplier, 1 );
    optional( jo, was_loaded, "to_hit_mod", to_hit_mod, 0 );
    optional( jo, was_loaded, "location", location );
    optional( jo, was_loaded, "dispersion_modifier", dispersion );
    optional( jo, was_loaded, "field_of_view", field_of_view, -1 );
    optional( jo, was_loaded, "sight_dispersion", sight_dispersion, -1 );
    optional( jo, was_loaded, "aim_speed_modifier", aim_speed_modifier, 0.0 );
    optional( jo, was_loaded, "aim_speed", aim_speed, numeric_bound_reader{ -1 }, -1 );
    optional( jo, was_loaded, "handling_modifier", handling );
    optional( jo, was_loaded, "range_modifier", range );
    optional( jo, was_loaded, "range_multiplier", range_multiplier, 1.0 );
    optional( jo, was_loaded, "consume_chance", consume_chance, 10000 );
    optional( jo, was_loaded, "consume_divisor", consume_divisor, 1 );
    optional( jo, was_loaded, "shot_spread_multiplier_modifier", shot_spread_multiplier_modifier );
    optional( jo, was_loaded, "ammo_effects", ammo_effects );
    optional( jo, was_loaded, "energy_drain_multiplier", energy_drain_multiplier, 1.0f );
    optional( jo, was_loaded, "energy_drain_modifier", energy_drain_modifier );
    optional( jo, was_loaded, "ammo_to_fire_multiplier", ammo_to_fire_multiplier, 1.0f );
    optional( jo, was_loaded, "ammo_to_fire_modifier", ammo_to_fire_modifier );
    optional( jo, was_loaded, "weight_multiplier", weight_multiplier, 1.0f );
    optional( jo, was_loaded, "overwrite_min_cycle_recoil", overwrite_min_cycle_recoil, -1 );
    optional( jo, was_loaded, "overheat_threshold_modifier", overheat_threshold_modifier );
    optional( jo, was_loaded, "overheat_threshold_multiplier", overheat_threshold_multiplier, 1.0f );
    optional( jo, was_loaded, "cooling_value_modifier", cooling_value_modifier );
    optional( jo, was_loaded, "cooling_value_multiplier", cooling_value_multiplier, 1.0f );
    optional( jo, was_loaded, "heat_per_shot_modifier", heat_per_shot_modifier );
    optional( jo, was_loaded, "heat_per_shot_multiplier", heat_per_shot_multiplier, 1.0f );
    optional( jo, was_loaded, "mode_modifier", mode_modifier,
              ccb::internal::item_core_split::gun_modes_reader {} );
    // Distinct key so it never collides with itype-level firing_requirements.
    if( jo.has_member( "mode_firing_requirements" ) ) {
        firing_requirements.deserialize_firing_requirements( jo, "mode_firing_requirements" );
    }
    optional( jo, was_loaded, "hide_modes", hide_modes );
    optional( jo, was_loaded, "reload_modifier", reload_modifier );
    optional( jo, was_loaded, "min_str_required_mod", min_str_required_mod );
    optional( jo, was_loaded, "min_str_required_mod_if_prone", min_str_required_mod_if_prone );
    optional( jo, was_loaded, "is_bayonet", is_bayonet );
    optional( jo, was_loaded, "is_visible_when_installed", is_visible_when_installed );
    optional( jo, was_loaded, "blacklist_mod", blacklist_mod, auto_flags_reader < itype_id > {} );
    optional( jo, was_loaded, "blacklist_slot", blacklist_slot, auto_flags_reader < gunmod_location > {} );
    optional( jo, was_loaded, "barrel_length", barrel_length );
    optional( jo, was_loaded, "add_mod", add_mod, weighted_string_id_reader < gunmod_location, int > {1} );
    ccb::internal::item_core_split::load_throw_correction( jo, throw_correction );
    //Throw-related additive bonuses
    optional( jo, was_loaded, "throw_damage_add", throw_damage_add, 0.0f );
    optional( jo, was_loaded, "throw_range_add", throw_range_add, 0.0f );
    optional( jo, was_loaded, "throw_stamina_add", throw_stamina_add, 0.0f );
    optional( jo, was_loaded, "throw_dispersion_add", throw_dispersion_add, 0.0f );
    optional( jo, was_loaded, "throw_speed_add", throw_speed_add, 0.0f );
    optional( jo, was_loaded, "throw_weight_add", throw_weight_add, 0.0f );
}

void islot_magazine::deserialize( const JsonObject &jo )
{
    numeric_bound_reader not_negative{ 0 };

    optional( jo, was_loaded, "ammo_type", type, auto_flags_reader < ammotype > {} );
    optional( jo, was_loaded, "capacity", capacity, not_negative );
    optional( jo, was_loaded, "count", count, not_negative );
    optional( jo, was_loaded, "default_ammo", default_ammo, itype_id::NULL_ID() );
    optional( jo, was_loaded, "reload_time", reload_time, not_negative, 100 );
    optional( jo, was_loaded, "mag_jam_mult", mag_jam_mult, numeric_bound_reader{1.0}, 1.0 );
    optional( jo, was_loaded, "linkage", linkage );
}

void islot_battery::deserialize( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "max_capacity", max_capacity );
}

void islot_bionic::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "difficulty", difficulty, numeric_bound_reader{0} );
    optional( jo, was_loaded, "is_upgrade", is_upgrade );
    optional( jo, was_loaded, "installation_data", installation_data );
}
