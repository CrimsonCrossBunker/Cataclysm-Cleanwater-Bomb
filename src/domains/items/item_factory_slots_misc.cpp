#include "domains/items/item_source.h"
#include "domains/iuse/iuse.h"
#include "domains/creatures/mounted_charge.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <optional>
#include <type_traits>

#include "domains/items/ammo.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_contents.h"
#include "domains/game/init.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/options.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/character/stomach.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/character/vitamin.h"
#include "item_core_internal.h"

static const crafting_category_id crafting_category_CC_FOOD( "CC_FOOD" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

template<typename SlotType>
void Item_factory::load_slot( const JsonObject &jo, bool was_loaded,
                              cata::value_ptr<SlotType> &slotptr, std::string_view src )
{
    //make a slot if one doesn't already exist
    if( !was_loaded || !slotptr ) {
        slotptr = cata::make_value<SlotType>();
    }
    if constexpr( std::is_invocable_v<decltype( &SlotType::deserialize ), SlotType *,
                  const JsonObject &, std::string_view > ) {
        slotptr->deserialize( jo, src );
    } else {
        ( void )src;
        slotptr->deserialize( jo );
    }
    slotptr->was_loaded = true;
}

void itype::load_slots( const JsonObject &jo, bool was_loaded, std::string_view src )
{
    auto subtype_to_slot = [&]( const std::string & subtype ) {
        if( subtype == "ARMOR" ) {
            Item_factory::load_slot( jo, was_loaded, armor, src );
        }
        if( subtype == "TOOL" ) {
            Item_factory::load_slot( jo, was_loaded, tool, src );
        }
        if( subtype == "PET_ARMOR" ) {
            Item_factory::load_slot( jo, was_loaded, pet_armor, src );
        }
        if( subtype == "PET_EQUIPMENT" ) {
            Item_factory::load_slot( jo, was_loaded, pet_equipment, src );
        }
        if( subtype == "GUN" ) {
            Item_factory::load_slot( jo, was_loaded, gun, src );
        }
        if( subtype == "GUNMOD" ) {
            Item_factory::load_slot( jo, was_loaded, gunmod, src );
            Item_factory::load_slot( jo, was_loaded, mod, src );
        }
        if( subtype == "AMMO" ) {
            Item_factory::load_slot( jo, was_loaded, ammo, src );
        }
        if( subtype == "MAGAZINE" ) {
            Item_factory::load_slot( jo, was_loaded, magazine, src );
        }
        if( subtype == "COMESTIBLE" ) {
            Item_factory::load_slot( jo, was_loaded, comestible, src );
        }
        if( subtype == "BOOK" ) {
            Item_factory::load_slot( jo, was_loaded, book, src );
        }
        if( subtype == "BIONIC_ITEM" ) {
            Item_factory::load_slot( jo, was_loaded, bionic, src );
        }
        if( subtype == "TOOLMOD" ) {
            Item_factory::load_slot( jo, was_loaded, mod, src );
        }
        if( subtype == "ENGINE" ) {
            Item_factory::load_slot( jo, was_loaded, engine, src );
        }
        if( subtype == "WHEEL" ) {
            Item_factory::load_slot( jo, was_loaded, wheel, src );
        }
        if( subtype == "SEED" ) {
            Item_factory::load_slot( jo, was_loaded, seed, src );
        }
        if( subtype == "BREWABLE" ) {
            Item_factory::load_slot( jo, was_loaded, brewable, src );
        }
        if( subtype == "COMPOSTABLE" ) {
            Item_factory::load_slot( jo, was_loaded, compostable, src );
        }
        if( subtype == "MILLING" ) {
            Item_factory::load_slot( jo, was_loaded, milling_data, src );
        }
        if( subtype == "ARTIFACT" ) {
            Item_factory::load_slot( jo, was_loaded, relic_data, src );
        }
    };

    std::vector<std::string> subtypes;
    optional( jo, was_loaded, "subtypes", subtypes );
    if( std::find( subtypes.begin(), subtypes.end(), "PET_ARMOR" ) != subtypes.end() &&
        std::find( subtypes.begin(), subtypes.end(), "ARMOR" ) != subtypes.end() ) {
        debugmsg( "PET_ARMOR and ARMOR cannot be simultaneously defined" );
    }
    if( std::find( subtypes.begin(), subtypes.end(), "GUNMOD" ) != subtypes.end() &&
        std::find( subtypes.begin(), subtypes.end(), "TOOLMOD" ) != subtypes.end() ) {
        debugmsg( "GUNMOD is a TOOLMOD; they cannot be simultaneously defined" );
    }

    for( const std::string &subtype : subtypes ) {
        subtype_to_slot( subtype );
    }
}

void islot_milling::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "into", into_ );
    optional( jo, was_loaded, "recipe", recipe_ );
}

void memory_card_info::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "data_chance", data_chance, 1.0f );
    optional( jo, was_loaded, "recipes_chance", recipes_chance );
    optional( jo, was_loaded, "recipes_amount", recipes_amount );
    optional( jo, was_loaded, "recipes_level_min", recipes_level_min );
    optional( jo, was_loaded, "recipes_level_max", recipes_level_max, 10 );
    optional( jo, was_loaded, "recipes_categories", recipes_categories,
              auto_flags_reader<crafting_category_id> {}, { crafting_category_CC_FOOD } );
    optional( jo, was_loaded, "secret_recipes", secret_recipes );
}

void islot_ammo::deserialize( const JsonObject &jo )
{
    numeric_bound_reader not_negative{ 0 };
    numeric_bound_reader positive{ 1 };
    numeric_bound_reader positive_float{ 1.0f };

    mandatory( jo, was_loaded, "ammo_type", type );
    optional( jo, was_loaded, "casing", casing, std::nullopt );
    optional( jo, was_loaded, "drop", drop, itype_id::NULL_ID() );
    optional( jo, was_loaded, "drop_chance", drop_chance, numeric_bound_reader{ 0.0f, 1.0f }, 1.0f );
    optional( jo, was_loaded, "stack_size", stack_size, positive );
    optional( jo, was_loaded, "drop_active", drop_active, true );
    optional( jo, was_loaded, "projectile_count", count, 1 );
    optional( jo, was_loaded, "shot_spread", shot_spread, not_negative );
    optional( jo, was_loaded, "shot_damage", shot_damage );
    optional( jo, was_loaded, "damage", damage );
    optional( jo, was_loaded, "range", range, not_negative );
    optional( jo, was_loaded, "range_multiplier", range_multiplier, positive_float,
              1.0f );
    optional( jo, was_loaded, "dispersion", dispersion, not_negative );
    optional( jo, was_loaded, "dispersion_modifier", disp_mod_by_barrels, {} );
    optional( jo, was_loaded, "recoil", recoil, not_negative );
    optional( jo, was_loaded, "recovery_chance", recovery_chance, not_negative );
    optional( jo, was_loaded, "count", def_charges, positive, 1 );
    optional( jo, was_loaded, "loudness", loudness, not_negative, -1 );
    optional( jo, was_loaded, "effects", ammo_effects, auto_flags_reader<ammo_effect_str_id> {} );
    optional( jo, was_loaded, "critical_multiplier", critical_multiplier, positive_float, 2.0f );
    optional( jo, was_loaded, "show_stats", force_stat_display, false );
}

void islot_engine::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "displacement", displacement );
}

void islot_wheel::deserialize( const JsonObject &jo )
{
    optional( jo, was_loaded, "diameter", diameter );
    optional( jo, was_loaded, "width", width );
}

void itype_variant_data::deserialize( const JsonObject &jo )
{
    load( jo );
}

void itype_variant_data::load( const JsonObject &jo )
{
    alt_name.make_plural();
    mandatory( jo, false, "id", id );
    optional( jo, false, "name", alt_name );
    optional( jo, false, "description", alt_description );
    optional( jo, false, "symbol", alt_sym, std::nullopt );
    if( jo.has_string( "color" ) ) {
        alt_color = color_from_string( jo.get_string( "color" ) );
    }
    optional( jo, false, "ascii_picture", art );
    optional( jo, false, "weight", weight, 1 );
    optional( jo, false, "append", append );
    optional( jo, false, "expand_snippets", expand_snippets );
}

void pocket_consumption_entry::deserialize( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "pocket", pocket );
    mandatory( jo, was_loaded, "qty", qty );
    if( qty < 1 ) {
        jo.throw_error_at( "qty",
                           "pocket_consumption_entry qty must be >= 1 (zero or negative would divide by zero in feasibility math)" );
    }
}

void pocket_consumption_mod::deserialize( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "pocket", pocket );
    if( jo.has_member( "set" ) ) {
        set = jo.get_int( "set" );
        if( *set < 1 ) {
            jo.throw_error_at( "set", "consumption_mods set must be >= 1" );
        }
    }
    optional( jo, was_loaded, "multiply", multiply, 1.0f );
    if( multiply <= 0.0f ) {
        jo.throw_error_at( "multiply", "consumption_mods multiply must be > 0" );
    }
}

void pocket_capacity_mod::deserialize( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "pocket", pocket );
    optional( jo, was_loaded, "multiply", multiply, 1.0f );
    if( multiply <= 0.0f ) {
        jo.throw_error_at( "multiply", "capacity_mods multiply must be > 0" );
    }
}

static std::vector<pocket_consumption_entry> read_consumption_entries(
    const JsonValue &val )
{
    std::vector<pocket_consumption_entry> entries;
    if( !val.test_array() ) {
        val.throw_error( "consumption entry list must be a JSON array" );
    }
    for( const JsonValue &element : val.get_array() ) {
        if( !element.test_object() ) {
            element.throw_error( "consumption entry must be an object" );
        }
        pocket_consumption_entry entry;
        JsonObject jo = element.get_object();
        entry.deserialize( jo );
        jo.allow_omitted_members();
        entries.push_back( std::move( entry ) );
    }
    if( entries.empty() ) {
        val.throw_error( "consumption entry list must not be empty" );
    }
    return entries;
}

void firing_requirement_set::deserialize_firing_requirements(
    const JsonObject &jo, std::string_view member )
{
    JsonObject sub = jo.get_object( member );
    if( !sub.has_member( "//" ) && sub.size() == 0 ) {
        sub.throw_error( "firing_requirements must contain at least one mode entry" );
    }
    for( const JsonMember m : sub ) {
        if( m.name() == "//" || m.name().substr( 0, 2 ) == "//" ) {
            continue;
        }
        per_mode[gun_mode_id( m.name() )] = read_consumption_entries( m );
    }
    sub.allow_omitted_members();
    if( per_mode.empty() ) {
        jo.throw_error_at( member,
                           "firing_requirements must contain at least one non-comment mode entry" );
    }
    was_loaded = true;
}

void firing_requirement_set::deserialize_consumption_per_use(
    const JsonObject &jo, std::string_view member )
{
    per_mode[gun_mode_DEFAULT] = read_consumption_entries( jo.get_member( member ) );
    was_loaded = true;
}


void islot_gun::deserialize( const JsonObject &jo )
{
    numeric_bound_reader<int> not_negative = numeric_bound_reader<int> { 0 };
    numeric_bound_reader<double> not_negative_float = numeric_bound_reader<double> { 0 };

    optional( jo, was_loaded, "skill", skill_used, skill_id::NULL_ID() );
    optional( jo, was_loaded, "ammo", ammo, auto_flags_reader<ammotype> {} );
    optional( jo, was_loaded, "range", range );
    // Damage instance optional reader handles pierce
    optional( jo, was_loaded, "ranged_damage", damage );
    optional( jo, was_loaded, "dispersion", dispersion );
    optional( jo, was_loaded, "sight_dispersion", sight_dispersion, 30 );
    optional( jo, was_loaded, "recoil", recoil, not_negative );
    optional( jo, was_loaded, "handling", handling, -1 );
    optional( jo, was_loaded, "durability", durability, numeric_bound_reader<int> {0, 10} );
    optional( jo, was_loaded, "loudness", loudness );
    optional( jo, was_loaded, "clip_size", clip, not_negative );
    optional( jo, was_loaded, "reload", reload_time, not_negative, 100 );
    optional( jo, was_loaded, "reload_noise", reload_noise, to_translation( "click." ) );
    optional( jo, was_loaded, "reload_noise_volume", reload_noise_volume, not_negative );
    optional( jo, was_loaded, "barrel_volume", barrel_volume, units_bound_reader<units::volume> {0_ml} );
    optional( jo, was_loaded, "barrel_length", barrel_length, units_bound_reader<units::length> {0_mm} );
    optional( jo, was_loaded, "built_in_mods", built_in_mods, auto_flags_reader<itype_id> {} );
    optional( jo, was_loaded, "default_mods", default_mods, auto_flags_reader<itype_id> {} );
    optional( jo, was_loaded, "energy_drain", energy_drain, units_bound_reader<units::energy> {0_kJ} );
    optional( jo, was_loaded, "blackpowder_tolerance", blackpowder_tolerance, not_negative, 8 );
    optional( jo, was_loaded, "min_cycle_recoil", min_cycle_recoil, not_negative );
    optional( jo, was_loaded, "ammo_effects", ammo_effects, auto_flags_reader<ammo_effect_str_id> {} );
    optional( jo, was_loaded, "ammo_to_fire", ammo_to_fire, not_negative, 1 );
    optional( jo, was_loaded, "heat_per_shot", heat_per_shot, not_negative_float );
    optional( jo, was_loaded, "cooling_value", cooling_value, not_negative_float,
              100.0 );
    optional( jo, was_loaded, "overheat_threshold", overheat_threshold, numeric_bound_reader<double> {-1.0},
              -1.0 );
    optional( jo, was_loaded, "gun_jam_mult", gun_jam_mult, not_negative_float, 1.0 );
    optional( jo, was_loaded, "open_bolt", open_bolt, false );
    optional( jo, was_loaded, "open_bolt_auto", open_bolt_auto, false );
    optional( jo, was_loaded, "chamber_capacity", chamber_capacity,
              numeric_bound_reader<int> { -1, 1 }, -1 );
    optional( jo, was_loaded, "reload_fills_chamber", reload_fills_chamber, false );
    optional( jo, was_loaded, "clip_eject", clip_eject, std::string( "on_empty" ) );
    if( clip_eject != "on_empty" && clip_eject != "on_last_shot" ) {
        jo.throw_error( "Invalid clip_eject value; expected \"on_empty\" or \"on_last_shot\"." );
    }
    optional( jo, was_loaded, "clip_eject_noise", clip_eject_noise, translation() );
    optional( jo, was_loaded, "clip_eject_noise_volume", clip_eject_noise_volume,
              not_negative, 0 );
    optional( jo, was_loaded, "clip_eject_sound", clip_eject_sound, std::string() );
    optional( jo, was_loaded, "bolt_hold_open", bolt_hold_open, false );
    optional( jo, was_loaded, "bolt_cycle_time", bolt_cycle_time, not_negative, 0 );
    optional( jo, was_loaded, "bolt_cycle_noise", bolt_cycle_noise,
              to_translation( "chk-clack." ) );
    optional( jo, was_loaded, "bolt_cycle_noise_volume", bolt_cycle_noise_volume,
              not_negative, 8 );
    optional( jo, was_loaded, "bolt_cycle_sound", bolt_cycle_sound, std::string( "bolt_cycle" ) );
    optional( jo, was_loaded, "bolt_release_sound", bolt_release_sound,
              std::string( "bolt_release" ) );
    optional( jo, was_loaded, "hammer_cock_time", hammer_cock_time, not_negative, 0 );
    optional( jo, was_loaded, "hammer_cock_noise", hammer_cock_noise, to_translation( "click." ) );
    optional( jo, was_loaded, "hammer_cock_noise_volume", hammer_cock_noise_volume,
              not_negative, 4 );
    optional( jo, was_loaded, "hammer_cock_sound", hammer_cock_sound,
              std::string( "hammer_cock" ) );
    optional( jo, was_loaded, "da_dispersion_penalty", da_dispersion_penalty, not_negative, 0 );
    optional( jo, was_loaded, "valid_mod_locations", valid_mod_locations,
              weighted_string_id_reader<gunmod_location, int> {0} );
    optional( jo, was_loaded, "modes", modes, ccb::internal::item_core_split::gun_modes_reader {} );
    optional( jo, was_loaded, "hurt_part_when_fired", hurt_part_when_fired );
}

namespace io
{
template<>
std::string enum_to_string<layer_level>( layer_level data )
{
    switch( data ) {
        case layer_level::PERSONAL:
            return "PERSONAL";
        case layer_level::SKINTIGHT:
            return "SKINTIGHT";
        case layer_level::NORMAL:
            return "NORMAL";
        case layer_level::WAIST:
            return "WAIST";
        case layer_level::OUTER:
            return "OUTER";
        case layer_level::BELTED:
            return "BELTED";
        case layer_level::AURA:
            return "AURA";
        case layer_level::NUM_LAYER_LEVELS:
            break;
    }
    cata_fatal( "Invalid layer_level" );
}
} // namespace io
