#include "scripting/lua_platform/loader/static_writers.h"

#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_values.h"

namespace cata::lua_platform::loader_detail
{

void write_static_color_grading_mask(
    native_flex_writer &json, const sol::table &options,
    const char *description, const bool allow_opacity )
{
    const sol::object value = options.raw_get<sol::object>( "color_grading_mask" );
    if( value.get_type() == sol::type::nil ) {
        return;
    }
    if( value.is<script_null_value>() ) {
        json.member( "color_grading_mask" );
        json.write_null();
        return;
    }
    const std::optional<color_grading_mask> mask =
        color_grading_mask_from_lua( value, description );
    if( !mask ) {
        return;
    }
    if( !allow_opacity && mask->opacity != 1.0f ) {
        throw std::invalid_argument(
            std::string( description ) + " does not support transparency" );
    }
    json.member( "color_grading_mask" );
    json.start_object();
    if( mask->color ) {
        json.member( "color", mask->color->to_hex() );
    }
    if( mask->intensity != 1.0f ) {
        json.member( "intensity", mask->intensity );
    }
    if( allow_opacity && mask->opacity != 1.0f ) {
        json.member( "opacity", mask->opacity );
    }
    json.end_object();
}

void write_item_materials( native_flex_writer &json, const sol::table &values, bool armor )
{
    json.member( "material" );
    json.start_array();
    const std::size_t count = values.size();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object entry = values.raw_get<sol::object>( i );
        if( entry.get_type() == sol::type::string ) {
            json.write( entry.as<std::string>() );
            continue;
        }
        const sol::table material = entry.as<sol::table>();
        json.start_object();
        json.member( "type", material.get<std::string>( "id" ) );
        if( armor ) {
            write_item_fields<double>( json, material, { { "thickness", "thickness" } } );
            write_item_fields<int>( json, material, { { "coverage", "covered_by_mat" } } );
            write_item_fields<bool>( json, material, { { "ignore_sheet_thickness", "ignore_sheet_thickness" } } );
        } else {
            write_item_fields<double>( json, material, { { "portions", "portion" } } );
        }
        json.end_object();
    }
    json.end_array();
}

void write_item_armor( native_flex_writer &json, const sol::table &armor )
{
    write_item_fields<double>( json, armor, { { "thickness", "material_thickness" } } );
    write_item_fields<int>( json, armor, {
        { "warmth", "warmth" }, { "environmental_protection", "environmental_protection" },
        { "filtered_protection", "environmental_protection_with_filter" },
    } );
    write_item_fields<bool>( json, armor, { { "sided", "sided" }, { "power_armor", "power_armor" } } );
    write_item_fields<std::string>( json, armor, { { "broken_item", "non_functional" } } );
    write_item_ids( json, armor, { { "covers", "covers" }, { "valid_mods", "valid_mods" } } );
    write_item_text( json, "damage_verb", armor.raw_get<sol::object>( "damage_verb" ), false );
    if( const auto portions = armor.get<sol::optional<sol::table>>( "portions" ) ) {
        json.member( "armor" );
        json.start_array();
        const std::size_t count = portions->size();
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table portion = portions->raw_get<sol::table>( i );
            json.start_object();
            write_item_ids( json, portion, {
                { "covers", "covers" }, { "covers_except", "covers_except" },
                { "subparts", "specifically_covers" }, { "subparts_except", "specifically_covers_except" },
                { "layers", "layers" }, { "encumbrance_modifiers", "encumbrance_modifiers" },
            } );
            write_item_fields<int>( json, portion, {
                { "coverage", "coverage" }, { "melee_coverage", "cover_melee" },
                { "ranged_coverage", "cover_ranged" }, { "vitals_coverage", "cover_vitals" },
                { "environmental_protection", "environmental_protection" },
                { "filtered_protection", "environmental_protection_with_filter" },
            } );
            write_item_fields<bool>( json, portion, { { "covers_all", "covers_all" },
                { "rigid_only", "rigid_layer_only" }
            } );
            write_item_fields<double>( json, portion, { { "thickness", "material_thickness" },
                { "volume_encumbrance", "volume_encumber_modifier" }
            } );
            write_item_fields<std::string>( json, portion, { { "breathability", "breathability" } } );
            write_mapgen_range( json, "encumbrance", portion.raw_get<sol::object>( "encumbrance" ) );
            if( const auto materials = portion.get<sol::optional<sol::table>>( "materials" ) ) {
                write_item_materials( json, *materials, true );
            }
            json.end_object();
        }
        json.end_array();
    }
}

void write_item_vitamins( native_flex_writer &json, const sol::table &values, const char *field )
{
    if( const auto nutrients = values.get<sol::optional<sol::table>>( field ) ) {
        json.member( "vitamins" );
        json.start_array();
        const std::size_t count = nutrients->size();
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table nutrient = nutrients->raw_get<sol::table>( i );
            json.start_array();
            json.write( nutrient.get<std::string>( "id" ) );
            const sol::object amount = nutrient.raw_get<sol::object>( "amount" );
            if( amount.get_type() == sol::type::string ) {
                json.write( amount.as<std::string>() );
            } else {
                json.write( amount.as<int>() );
            }
            json.end_array();
        }
        json.end_array();
    }
}

void write_item_rot_spawn( native_flex_writer &json, const sol::table &values )
{
    if( const auto spawn = values.get<sol::optional<sol::table>>( "rot_spawn" ) ) {
        json.member( "rot_spawn" );
        json.start_object();
        write_item_fields<std::string>( json, *spawn,
        { { "monster", "monster" }, { "group", "group" } } );
        write_placement_member<int>( json, *spawn, "chance", "chance" );
        write_mapgen_range( json, "amount", spawn->raw_get<sol::object>( "amount" ) );
        json.end_object();
    }
}

void write_item_contamination( native_flex_writer &json, const sol::table &entries )
{
    json.member( "contamination" );
    json.start_array();
    const std::size_t count = checked_dense_array_size( entries, "contamination",
                              std::numeric_limits<std::size_t>::max() );
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::table entry = entries.raw_get<sol::table>( i );
        json.start_object();
        json.member( "disease", entry.get<std::string>( "disease" ) );
        json.member( "probability", entry.get<double>( "probability" ) );
        json.end_object();
    }
    json.end_array();
}

void write_item_comestible( native_flex_writer &json, const sol::table &food )
{
    if( const auto addictions = food.get<sol::optional<sol::table>>( "addictions" ) ) {
        if( food.raw_get<sol::object>( "addiction" ).get_type() != sol::type::nil ) {
            throw std::invalid_argument( "comestible requires either addiction or addictions" );
        }
        json.member( "addiction_type" );
        json.start_array();
        for( std::size_t i = 1, count = addictions->size(); i <= count; ++i ) {
            const sol::object entry = addictions->raw_get<sol::object>( i );
            if( entry.get_type() == sol::type::string ) {
                json.write( entry.as<std::string>() );
            } else {
                const sol::table addiction = entry.as<sol::table>();
                json.start_object();
                json.member( "addiction", addiction.get<std::string>( "id" ) );
                json.member( "potential", addiction.get<int>( "potential" ) );
                json.end_object();
            }
        }
        json.end_array();
    }
    write_item_fields<std::string>( json, food, {
        { "kind", "comestible_type" }, { "tool", "tool" }, { "cooks_like", "cooks_like" },
        { "eats_like", "eats_like" }, { "smoking_result", "smoking_result" },
        { "cooked_item", "cook_result" }, { "cooking_energy", "cook_cost_energy" },
        { "addiction", "addiction_type" },
    } );
    write_item_fields<int>( json, food, {
        { "servings", "charges" }, { "calories", "calories" }, { "fun", "fun" },
        { "quench", "quench" }, { "healthy", "healthy" }, { "stimulation", "stim" },
        { "sensitivity", "sensitive" }, { "sleepiness", "sleepiness_mod" },
        { "parasites", "parasites" }, { "addiction_potential", "addiction_potential" },
        { "monotony_penalty", "monotony_penalty" },
    } );
    write_placement_member<double>( json, food, "freezing_point", "freezing_point" );
    const sol::object shelf_life = food.raw_get<sol::object>( "shelf_life" );
    if( shelf_life.get_type() == sol::type::string ) {
        json.member( "spoils_in", shelf_life.as<std::string>() );
    } else if( shelf_life.get_type() == sol::type::number ) {
        json.member( "spoils_in", shelf_life.as<int>() );
    }
    write_item_ids( json, food, { { "pet_food", "petfood" } } );
    write_item_vitamins( json, food, "vitamins" );
    write_item_rot_spawn( json, food );
    if( const auto contamination = food.get<sol::optional<sol::table>>( "contamination" ) ) {
        write_item_contamination( json, *contamination );
    }
    if( const auto handler = food.get<sol::optional<std::string>>( "on_consume" ) ) {
        if( handler->empty() ) {
            throw std::invalid_argument( "item consumption handler id cannot be empty" );
        }
        json.member( "//ccb_lua_consume_handler", *handler );
    }
}

namespace
{
void write_item_damage_unit( native_flex_writer &json, const sol::table &unit )
{
    json.start_object();
    json.member( "damage_type", unit.get<std::string>( "type" ) );
    write_item_fields<double>( json, unit, {
        { "amount", "amount" }, { "penetration", "armor_penetration" },
        { "damage_multiplier", "damage_multiplier" }, { "armor_multiplier", "armor_multiplier" },
        { "constant_damage_multiplier", "constant_damage_multiplier" },
        { "constant_armor_multiplier", "constant_armor_multiplier" },
    } );
    if( const auto barrels = unit.get<sol::optional<sol::table>>( "barrels" ) ) {
        json.member( "barrels" );
        json.start_array();
        for( std::size_t i = 1, count = barrels->size(); i <= count; ++i ) {
            const sol::table barrel = barrels->raw_get<sol::table>( i );
            json.start_object();
            json.member( "barrel_length", barrel.get<std::string>( "length" ) );
            json.member( "amount", barrel.get<double>( "amount" ) );
            json.end_object();
        }
        json.end_array();
    }
    json.end_object();
}
} // namespace

void write_item_damage( native_flex_writer &json, const sol::table &options,
                        const char *field, const char *native )
{
    if( const auto damage = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native );
        if( damage->raw_get<sol::object>( "type" ).get_type() != sol::type::nil ) {
            write_item_damage_unit( json, *damage );
            return;
        }
        json.start_array();
        for( std::size_t i = 1, count = damage->size(); i <= count; ++i ) {
            write_item_damage_unit( json, damage->raw_get<sol::table>( i ) );
        }
        json.end_array();
    }
}

void write_item_ammunition( native_flex_writer &json, const sol::table &ammo )
{
    write_item_fields<std::string>( json, ammo, {
        { "type", "ammo_type" }, { "casing", "casing" }, { "drop", "drop" },
    } );
    write_item_fields<int>( json, ammo, {
        { "range", "range" }, { "dispersion", "dispersion" }, { "recoil", "recoil" },
        { "recovery_chance", "recovery_chance" }, { "count", "count" }, { "loudness", "loudness" },
        { "projectile_count", "projectile_count" }, { "shot_spread", "shot_spread" },
    } );
    write_item_fields<double>( json, ammo, {
        { "drop_chance", "drop_chance" }, { "range_multiplier", "range_multiplier" },
        { "critical_multiplier", "critical_multiplier" },
    } );
    write_item_fields<bool>( json, ammo, {
        { "drop_active", "drop_active" }, { "show_stats", "show_stats" },
    } );
    write_item_ids( json, ammo, { { "effects", "effects" } } );
    write_item_damage( json, ammo, "damage", "damage" );
    write_item_damage( json, ammo, "shot_damage", "shot_damage" );
    if( const auto spread = ammo.get<sol::optional<sol::table>>( "barrel_dispersion" ) ) {
        json.member( "dispersion_modifier" );
        json.start_array();
        for( std::size_t i = 1, count = spread->size(); i <= count; ++i ) {
            const sol::table barrel = spread->raw_get<sol::table>( i );
            json.start_object();
            json.member( "barrel_length", barrel.get<std::string>( "length" ) );
            json.member( "dispersion", barrel.get<int>( "dispersion" ) );
            json.end_object();
        }
        json.end_array();
    }
}

void write_item_magazine( native_flex_writer &json, const sol::table &magazine )
{
    write_item_ids( json, magazine, { { "ammunition", "ammo_type" } } );
    write_item_fields<std::string>( json, magazine, {
        { "default_ammo", "default_ammo" }, { "linkage", "linkage" },
    } );
    write_item_fields<int>( json, magazine, {
        { "capacity", "capacity" }, { "count", "count" }, { "reload_time", "reload_time" },
    } );
    write_placement_member<double>( json, magazine, "jam_multiplier", "mag_jam_mult" );
}

void write_item_gun_modes( native_flex_writer &json, const sol::table &modes,
                           const char *field )
{
    json.member( field );
    json.start_array();
    for( std::size_t i = 1, count = modes.size(); i <= count; ++i ) {
        const sol::table mode = modes.raw_get<sol::table>( i );
        const auto id = mode.get<sol::optional<std::string>>( "id" );
        const auto rpm = mode.get<sol::optional<int>>( "rpm" );
        const auto quantity = mode.get<sol::optional<int>>( "quantity" );
        if( id ? rpm.has_value() == quantity.has_value() : !rpm || !quantity ) {
            throw std::invalid_argument( "firing modes require one of rpm or quantity, or both for a fixed burst" );
        }
        json.start_array();
        if( !id ) {
            json.write( "brust-rpm" );
            json.write( std::to_string( *rpm ) );
            json.write( *quantity );
        } else {
            json.write( *id );
            write_item_text_value( json, "firing mode label", mode.raw_get<sol::object>( "label" ), false );
            if( rpm ) {
                json.write( std::to_string( *rpm ) );
            } else {
                json.write( *quantity );
            }
        }
        if( const auto flags = mode.get<sol::optional<sol::table>>( "flags" ) ) {
            json.write( bounded_string_array( *flags, "flags",
                                              std::numeric_limits<std::size_t>::max(), "firing mode" ) );
        }
        json.end_array();
    }
    json.end_array();
}

std::string read_item_display_id( const sol::object &value, std::string_view context )
{
    if( value.get_type() == sol::type::string ) {
        return value.as<std::string>();
    }
    const detail::localized_text &text = value.as<const detail::localized_text &>();
    if( text.plural || ( text.context && *text.context != context ) ) {
        throw std::invalid_argument( "invalid translation context for item identifier" );
    }
    return text.singular;
}

void write_item_counted_ids( native_flex_writer &json, const sol::table &options, const char *field,
                             const char *native )
{
    if( const auto entries = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *entries, field,
                                  std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table entry = entries->raw_get<sol::table>( i );
            json.start_array();
            json.write( read_item_display_id( entry.raw_get<sol::object>( "id" ) ) );
            json.write( entry.get<int>( "count" ) );
            json.end_array();
        }
        json.end_array();
    }
}

void write_item_gun( native_flex_writer &json, const sol::table &gun )
{
    const sol::object skill = gun.raw_get<sol::object>( "skill" );
    if( skill.get_type() != sol::type::nil ) {
        json.member( "skill", read_item_display_id( skill, "gun_type_type" ) );
    }
    write_item_fields<std::string>( json, gun, {
        { "barrel_volume", "barrel_volume" },
        { "barrel_length", "barrel_length" }, { "energy_drain", "energy_drain" },
        { "bolt_cycle_sound", "bolt_cycle_sound" },
        { "bolt_release_sound", "bolt_release_sound" },
        { "hammer_cock_sound", "hammer_cock_sound" },
        { "clip_eject", "clip_eject" },
        { "clip_eject_sound", "clip_eject_sound" },
    } );
    write_item_fields<bool>( json, gun, {
        { "open_bolt", "open_bolt" },
        { "open_bolt_auto", "open_bolt_auto" },
        { "reload_fills_chamber", "reload_fills_chamber" },
        { "bolt_hold_open", "bolt_hold_open" },
    } );
    write_item_fields<int>( json, gun, {
        { "range", "range" }, { "dispersion", "dispersion" }, { "sight_dispersion", "sight_dispersion" },
        { "recoil", "recoil" }, { "handling", "handling" }, { "durability", "durability" },
        { "loudness", "loudness" }, { "clip_size", "clip_size" }, { "reload_time", "reload" },
        { "reload_noise_volume", "reload_noise_volume" }, { "blackpowder_tolerance", "blackpowder_tolerance" },
        { "min_cycle_recoil", "min_cycle_recoil" }, { "ammo_per_shot", "ammo_to_fire" },
        { "chamber_capacity", "chamber_capacity" }, { "bolt_cycle_time", "bolt_cycle_time" },
        { "bolt_cycle_noise_volume", "bolt_cycle_noise_volume" },
        { "hammer_cock_time", "hammer_cock_time" },
        { "hammer_cock_noise_volume", "hammer_cock_noise_volume" },
        { "da_dispersion_penalty", "da_dispersion_penalty" },
        { "clip_eject_noise_volume", "clip_eject_noise_volume" },
    } );
    write_item_fields<double>( json, gun, {
        { "heat_per_shot", "heat_per_shot" }, { "cooling", "cooling_value" },
        { "overheat_threshold", "overheat_threshold" }, { "jam_multiplier", "gun_jam_mult" },
    } );
    write_item_ids( json, gun, {
        { "ammunition", "ammo" }, { "built_in_mods", "built_in_mods" },
        { "default_mods", "default_mods" }, { "effects", "ammo_effects" },
    } );
    write_item_text( json, "reload_noise", gun.raw_get<sol::object>( "reload_noise" ), false );
    write_item_text( json, "bolt_cycle_noise", gun.raw_get<sol::object>( "bolt_cycle_noise" ), false );
    write_item_text( json, "hammer_cock_noise", gun.raw_get<sol::object>( "hammer_cock_noise" ),
                     false );
    write_item_text( json, "clip_eject_noise", gun.raw_get<sol::object>( "clip_eject_noise" ), false );
    write_item_damage( json, gun, "damage", "ranged_damage" );
    if( const auto modes = gun.get<sol::optional<sol::table>>( "modes" ) ) {
        write_item_gun_modes( json, *modes );
    }
    write_item_counted_ids( json, gun, "mod_locations", "valid_mod_locations" );
    if( const auto injury = gun.get<sol::optional<sol::table>>( "injuries" ) ) {
        write_item_keyed_values<int>( json, "hurt_part_when_fired", *injury );
    }
    if( const auto modes = gun.get<sol::optional<sol::table>>( "firing_requirements" ) ) {
        json.member( "firing_requirements" );
        json.start_object();
        for( const auto &[id, value] : *modes ) {
            const sol::table requirements = value.as<sol::table>();
            json.member( id.as<std::string>() );
            json.start_array();
            for( std::size_t i = 1, count = requirements.size(); i <= count; ++i ) {
                const sol::table req = requirements.raw_get<sol::table>( i );
                json.start_object();
                json.member( "pocket", req.get<std::string>( "pocket" ) );
                json.member( "qty", req.get<int>( "count" ) );
                json.end_object();
            }
            json.end_array();
        }
        json.end_object();
    }
}

void write_item_pockets( native_flex_writer &json, const sol::table &pockets,
                         const char *field )
{
    json.member( field );
    json.start_array();
    const std::size_t count = pockets.size();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::table pocket = pockets.raw_get<sol::table>( i );
        json.start_object();
        write_item_fields<std::string>( json, pocket, {
            { "kind", "pocket_type" }, { "id", "id" }, { "capacity", "max_contains_volume" },
            { "mass_limit", "max_contains_weight" }, { "max_item_length", "max_item_length" },
            { "min_item_length", "min_item_length" }, { "min_item_volume", "min_item_volume" },
            { "max_item_volume", "max_item_volume" }, { "magazine_well", "magazine_well" },
            { "default_magazine", "default_magazine" },
            { "memory_capacity", "ememory_max" },
        } );
        write_item_text( json, "name", pocket.raw_get<sol::object>( "name" ), false );
        write_item_text( json, "description", pocket.raw_get<sol::object>( "description" ), false );
        write_item_fields<int>( json, pocket, {
            { "moves", "moves" }, { "ripoff", "ripoff" }, { "extra_encumbrance", "extra_encumbrance" },
        } );
        write_item_fields<double>( json, pocket, {
            { "volume_encumbrance", "volume_encumber_modifier" }, { "weight_multiplier", "weight_multiplier" },
            { "volume_multiplier", "volume_multiplier" }, { "spoil_multiplier", "spoil_multiplier" },
        } );
        write_item_fields<bool>( json, pocket, {
            { "holster", "holster" }, { "ablative", "ablative" }, { "transparent", "transparent" },
            { "rigid", "rigid" }, { "watertight", "watertight" }, { "airtight", "airtight" },
            { "inherits_flags", "inherits_flags" }, { "fire_protection", "fire_protection" },
            { "open_container", "open_container" }, { "forbidden", "forbidden" },
        } );
        write_item_ids( json, pocket, {
            { "allowed_flags", "flag_restriction" }, { "allowed_items", "item_restriction" },
            { "allowed_materials", "material_restriction" }, { "allowed_speedloaders", "allowed_speedloaders" },
        } );
        if( const auto noise = pocket.get<sol::optional<sol::table>>( "activity_noise" ) ) {
            json.member( "activity_noise" );
            json.start_object();
            write_item_fields<int>( json, *noise, { { "volume", "volume" }, { "chance", "chance" } } );
            json.end_object();
        }
        if( const auto sealed_data = pocket.get<sol::optional<sol::table>>( "sealed_data" ) ) {
            json.member( "sealed_data" );
            json.start_object();
            write_placement_member<double>( json, *sealed_data, "spoil_multiplier", "spoil_multiplier" );
            json.end_object();
        }
        if( const auto ammo = pocket.get<sol::optional<sol::table>>( "ammunition" ) ) {
            write_item_keyed_values<int>( json, "ammo_restriction", *ammo );
        }
        json.end_object();
    }
    json.end_array();
}

void write_item_mod( native_flex_writer &json, const sol::table &mod )
{
    write_item_ids( json, mod, {
        { "ammo_types", "ammo_modifier" }, { "compatible_ammo", "acceptable_ammo" }
    } );
    write_placement_member<double>( json, mod, "capacity_multiplier", "capacity_multiplier" );
    if( const auto pockets = mod.get<sol::optional<sol::table>>( "added_pockets" ) ) {
        write_item_pockets( json, *pockets, "pocket_mods" );
    }
    if( const auto adapters = mod.get<sol::optional<sol::table>>( "magazine_adapters" ) ) {
        json.member( "magazine_adaptor" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *adapters, "magazine_adapters",
                                  std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table adapter = adapters->raw_get<sol::table>( i );
            json.start_array();
            json.write( adapter.get<std::string>( "ammo_type" ) );
            json.write( bounded_string_array( adapter.get<sol::table>( "magazines" ), "magazines",
                                              std::numeric_limits<std::size_t>::max(), "magazine adapter" ) );
            json.end_array();
        }
        json.end_array();
    }
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
