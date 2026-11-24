#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

void write_item_gunmod( native_flex_writer &json, const sol::table &mod )
{
    write_item_mod( json, mod );
    write_item_fields<std::string>( json, mod, {
        { "install_time", "install_time" }, { "barrel_length", "barrel_length" },
        { "energy_drain_modifier", "energy_drain_modifier" }
    } );
    write_static_native_text( json, mod, "location", "location" );
    write_item_fields<int>( json, mod, {
        { "loudness_modifier", "loudness_modifier" }, { "to_hit_modifier", "to_hit_mod" },
        { "dispersion_modifier", "dispersion_modifier" }, { "field_of_view", "field_of_view" },
        { "sight_dispersion", "sight_dispersion" }, { "aim_speed", "aim_speed" },
        { "handling_modifier", "handling_modifier" }, { "range_modifier", "range_modifier" },
        { "consume_chance", "consume_chance" }, { "consume_divisor", "consume_divisor" },
        { "ammo_per_shot_modifier", "ammo_to_fire_modifier" },
        { "min_cycle_recoil", "overwrite_min_cycle_recoil" }, { "reload_modifier", "reload_modifier" },
        { "strength_modifier", "min_str_required_mod" }, { "prone_strength_modifier", "min_str_required_mod_if_prone" }
    } );
    write_item_fields<double>( json, mod, {
        { "loudness_multiplier", "loudness_multiplier" }, { "aim_speed_modifier", "aim_speed_modifier" },
        { "range_multiplier", "range_multiplier" }, { "shot_spread_modifier", "shot_spread_multiplier_modifier" },
        { "energy_drain_multiplier", "energy_drain_multiplier" }, { "ammo_per_shot_multiplier", "ammo_to_fire_multiplier" },
        { "weight_multiplier", "weight_multiplier" }, { "overheat_threshold_modifier", "overheat_threshold_modifier" },
        { "overheat_threshold_multiplier", "overheat_threshold_multiplier" },
        { "cooling_modifier", "cooling_value_modifier" }, { "cooling_multiplier", "cooling_value_multiplier" },
        { "heat_per_shot_modifier", "heat_per_shot_modifier" }, { "heat_per_shot_multiplier", "heat_per_shot_multiplier" }
    } );
    write_item_fields<bool>( json, mod, {
        { "bayonet", "is_bayonet" }, { "visible_when_installed", "is_visible_when_installed" }
    } );
    write_item_ids( json, mod, {
        { "effects", "ammo_effects" }, { "hidden_modes", "hide_modes" },
        { "incompatible_mods", "blacklist_mod" }, { "incompatible_slots", "blacklist_slot" }
    } );
    if( const auto targets = mod.get<sol::optional<sol::table>>( "targets" ) ) {
        json.member( "mod_targets" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *targets, "targets",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            json.write( read_item_display_id( targets->raw_get<sol::object>( i ), "gun_type_type" ) );
        }
        json.end_array();
    }
    write_item_counted_ids( json, mod, "added_slots", "add_mod" );
    write_item_damage( json, mod, "damage_modifier", "damage_modifier" );
    if( const auto modes = mod.get<sol::optional<sol::table>>( "modes" ) ) {
        write_item_gun_modes( json, *modes, "mode_modifier" );
    }
}

void write_item_artifact( native_flex_writer &json, const sol::table &artifact )
{
    if( const auto passives = artifact.get<sol::optional<sol::table>>( "enchantments" ) ) {
        json.member( "passive_effects" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *passives, "enchantments",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::object entry = passives->raw_get<sol::object>( i );
            json.start_object();
            if( entry.get_type() == sol::type::string ) {
                json.member( "id", entry.as<std::string>() );
            } else {
                const sol::table passive = entry.as<sol::table>();
                json.member( "id", passive.get<std::string>( "id" ) );
                write_item_fields<std::string>( json, passive, {
                    { "has", "has" }, { "condition", "condition" }
                } );
            }
            json.end_object();
        }
        json.end_array();
    }
    if( const auto charge = artifact.get<sol::optional<sol::table>>( "charge" ) ) {
        json.member( "charge_info" );
        json.start_object();
        write_item_fields<std::string>( json, *charge, {
            { "recharge_type", "recharge_type" }, { "recharge_condition", "recharge_condition" },
            { "interval", "time" }
        } );
        write_item_fields<int>( json, *charge, {
            { "charges", "charges" }, { "charges_per_use", "charges_per_use" },
            { "max_charges", "max_charges" }
        } );
        write_placement_member<bool>( json, *charge, "regenerate_ammo", "regenerate_ammo" );
        json.end_object();
    }
}

void write_item_variants( native_flex_writer &json, const sol::table &options )
{
    if( const auto variants = options.get<sol::optional<sol::table>>( "variants" ) ) {
        json.member( "variants" );
        json.start_array();
        const std::size_t count = variants->size();
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table variant = variants->raw_get<sol::table>( i );
            json.start_object();
            json.member( "id", variant.get<std::string>( "id" ) );
            write_item_text( json, "name", variant.raw_get<sol::object>( "name" ), true, true );
            write_item_text( json, "description", variant.raw_get<sol::object>( "description" ), false );
            write_item_fields<std::string>( json, variant, {
                { "symbol", "symbol" }, { "color", "color" }, { "ascii_picture", "ascii_picture" },
            } );
            write_item_fields<bool>( json, variant, { { "append", "append" },
                { "expand_snippets", "expand_snippets" }
            } );
            write_placement_member<int>( json, variant, "weight", "weight" );
            json.end_object();
        }
        json.end_array();
    }
}

void write_item_conditional_names( native_flex_writer &json, const sol::table &names )
{
    json.member( "conditional_names" );
    json.start_array();
    const std::size_t count = names.size();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::table name = names.raw_get<sol::table>( i );
        json.start_object();
        write_item_fields<std::string>( json, name,
        { { "kind", "type" }, { "key", "condition" }, { "value", "value" } } );
        write_item_text( json, "name", name.raw_get<sol::object>( "name" ), true, true );
        json.end_object();
    }
    json.end_array();
}

void write_item_faults( native_flex_writer &json, const sol::table &faults )
{
    json.member( "faults" );
    json.start_array();
    const std::size_t count = faults.size();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::table fault = faults.raw_get<sol::table>( i );
        json.start_object();
        write_item_fields<std::string>( json, fault, { { "fault", "fault" }, { "group", "fault_group" } } );
        write_item_fields<double>( json, fault, { { "weight", "weight" },
            { "weight_multiplier", "weight_mult" }
        } );
        write_item_fields<int>( json, fault, { { "weight_override", "weight_override" },
            { "weight_add", "weight_add" }
        } );
        json.end_object();
    }
    json.end_array();
}

void write_item_qualities( native_flex_writer &json, const sol::table &qualities,
                           const char *field = "qualities" )
{
    json.member( field );
    json.start_array();
    const std::size_t count = qualities.size();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::table quality = qualities.raw_get<sol::table>( i );
        if( const auto speed = quality.get<sol::optional<double>>( "speed" ) ) {
            json.start_object();
            json.member( "id", quality.get<std::string>( "id" ) );
            json.member( "level", quality.get<int>( "level" ) );
            json.member( "speed", *speed );
            json.end_object();
        } else {
            json.start_array();
            json.write( quality.get<std::string>( "id" ) );
            json.write( quality.get<int>( "level" ) );
            json.end_array();
        }
    }
    json.end_array();
}

void write_item_inheritance( native_flex_writer &json, const sol::table &options )
{
    if( const auto additions = options.get<sol::optional<sol::table>>( "add" ) ) {
        json.member( "extend" );
        json.start_object();
        write_item_ids( json, *additions, {
            { "flags", "flags" }, { "pet_food", "petfood" }, { "materials", "material" },
            { "techniques", "techniques" }, { "weapon_categories", "weapon_category" },
            { "projectile_effects", "effects" }, { "firing_effects", "ammo_effects" },
        } );
        write_item_vitamins( json, *additions, "vitamins" );
        write_item_rot_spawn( json, *additions );
        write_item_variants( json, *additions );
        if( const auto qualities = additions->get<sol::optional<sol::table>>( "qualities" ) ) {
            write_item_qualities( json, *qualities, "qualities" );
        }
        if( const auto contamination = additions->get<sol::optional<sol::table>>( "contamination" ) ) {
            write_item_contamination( json, *contamination );
        }
        json.end_object();
    }
    if( const auto removals = options.get<sol::optional<sol::table>>( "remove" ) ) {
        json.member( "delete" );
        json.start_object();
        const sol::object flags = removals->raw_get<sol::object>( "flags" );
        if( flags.get_type() == sol::type::string ) {
            json.member( "flags", flags.as<std::string>() );
        } else {
            write_item_ids( json, *removals, { { "flags", "flags" } } );
        }
        write_item_ids( json, *removals, {
            { "materials", "material" },
            { "projectile_effects", "effects" }, { "firing_effects", "ammo_effects" }
        } );
        if( const auto qualities = removals->get<sol::optional<sol::table>>( "qualities" ) ) {
            if( qualities->size() > 0 &&
                qualities->raw_get<sol::object>( 1 ).get_type() == sol::type::string ) {
                json.member( "qualities", bounded_string_array( *qualities, "qualities",
                    std::numeric_limits<std::size_t>::max(), "item delete" ) );
            } else {
                write_item_qualities( json, *qualities, "qualities" );
            }
        }
        write_item_vitamins( json, *removals, "vitamins" );
        json.end_object();
    }
    if( const auto scale = options.get<sol::optional<sol::table>>( "scale" ) ) {
        json.member( "proportional" );
        json.start_object();
        write_item_fields<double>( json, *scale, {
            { "mass", "weight" }, { "volume", "volume" }, { "length", "longest_side" },
            { "price", "price" },
            { "survival_price", "price_postapoc" }, { "warmth", "warmth" },
            { "calories", "calories" }, { "healthy", "healthy" },
            { "encumbrance", "encumbrance" },
            { "fun", "fun" }, { "quench", "quench" }, { "parasites", "parasites" },
            { "dispersion", "dispersion" }, { "sight_dispersion", "sight_dispersion" },
            { "recoil", "recoil" }, { "range", "range" },
            { "shot_spread", "shot_spread" }, { "loudness", "loudness" },
            { "count", "count" }, { "reload_time", "reload" },
        } );
        write_item_damage( json, *scale, "damage", "damage" );
        write_item_damage( json, *scale, "shot_damage", "shot_damage" );
        write_item_damage( json, *scale, "ranged_damage", "ranged_damage" );
        if( const auto damage = scale->get<sol::optional<sol::table>>( "melee_damage" ) ) {
            write_item_keyed_values<double>( json, "melee_damage", *damage );
        }
        json.end_object();
    }
    if( const auto offset = options.get<sol::optional<sol::table>>( "offset" ) ) {
        json.member( "relative" );
        json.start_object();
        write_item_fields<std::string>( json, *offset, {
            { "mass", "weight" }, { "volume", "volume" },
            { "price", "price" }, { "survival_price", "price_postapoc" },
            { "barrel_volume", "barrel_volume" }
        } );
        write_item_fields<int>( json, *offset, { { "warmth", "warmth" }, { "fun", "fun" },
            { "quench", "quench" }, { "range", "range" }, { "dispersion", "dispersion" },
            { "recoil", "recoil" }, { "accuracy", "to_hit" }
        } );
        write_item_damage( json, *offset, "damage", "damage" );
        write_item_damage( json, *offset, "ranged_damage", "ranged_damage" );
        if( const auto damage = offset->get<sol::optional<sol::table>>( "melee_damage" ) ) {
            write_item_keyed_values<double>( json, "melee_damage", *damage );
        }
        if( const auto qualities = offset->get<sol::optional<sol::table>>( "qualities" ) ) {
            write_item_qualities( json, *qualities, "qualities" );
        }
        json.end_object();
    }
}

void write_item_tool( native_flex_writer &json, const sol::table &tool )
{
    write_item_fields<int>( json, tool, {
        { "max_charges", "max_charges" }, { "initial_charges", "initial_charges" },
        { "charges_per_use", "charges_per_use" }, { "charge_factor", "charge_factor" },
        { "turns_per_charge", "turns_per_charge" }
    } );
    write_placement_member<double>( json, tool, "fuel_efficiency", "fuel_efficiency" );
    write_item_fields<std::string>( json, tool, {
        { "power_draw", "power_draw" }, { "crafting_subtype", "sub" }, { "transfer_rate", "etransfer_rate" }
    } );
    const sol::object ammo = tool.raw_get<sol::object>( "ammo_types" );
    if( ammo.get_type() == sol::type::string ) {
        json.member( "tool_ammo", ammo.as<std::string>() );
    } else {
        write_item_ids( json, tool, { { "ammo_types", "tool_ammo" } } );
    }
    write_item_text( json, "revert_msg", tool.raw_get<sol::object>( "revert_message" ), false );
    if( const auto reqs = tool.get<sol::optional<sol::table>>( "consumption_per_use" ) ) {
        json.member( "consumption_per_use" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *reqs, "consumption_per_use",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::table req = reqs->raw_get<sol::table>( i );
            json.start_object();
            json.member( "pocket", req.get<std::string>( "pocket" ) );
            json.member( "qty", req.get<int>( "count" ) );
            json.end_object();
        }
        json.end_array();
    }
}

void write_item_bionic( native_flex_writer &json, const sol::table &bionic )
{
    write_placement_member<int>( json, bionic, "difficulty", "difficulty" );
    write_placement_member<bool>( json, bionic, "upgrade", "is_upgrade" );
    write_placement_member<std::string>( json, bionic, "installation", "installation_data" );
}

void write_item_pet_armor( native_flex_writer &json, const sol::table &armor )
{
    write_placement_member<double>( json, armor, "thickness", "material_thickness" );
    write_item_fields<int>( json, armor, {
        { "environmental_protection", "environmental_protection" },
        { "protection_with_filter", "environmental_protection_with_filter" }
    } );
    write_item_fields<std::string>( json, armor, {
        { "max_pet_volume", "max_pet_vol" }, { "min_pet_volume", "min_pet_vol" },
        { "body_type", "pet_bodytype" }
    } );
    write_placement_member<bool>( json, armor, "power_armor", "power_armor" );
}

void write_item_pet_equipment( native_flex_writer &json, const sol::table &gear )
{
    write_item_ids( json, gear, {
        { "slots", "pet_slots" }, { "passive_effects", "pet_passive_effects" }
    } );
    if( const auto qualities = gear.get<sol::optional<sol::table>>( "install_qualities" ) ) {
        write_item_qualities( json, *qualities, "pet_install_qualities" );
    }
    write_placement_member<int>( json, gear, "mount_threshold_delta", "pet_mount_threshold_delta" );
    write_item_fields<double>( json, gear, {
        { "melee_hit_multiplier", "pet_melee_hit_multiplier" },
        { "melee_damage_multiplier", "pet_melee_damage_multiplier" },
        { "fear_multiplier", "pet_fear_multiplier" }, { "spook_multiplier", "pet_spook_multiplier" },
        { "mounted_move_cost_multiplier", "pet_mounted_move_cost_multiplier" }
    } );
}

void write_item_fermentation( native_flex_writer &json, const sol::table &recipe,
                              const char *time_field,
                              const char *result_field )
{
    const sol::object duration = recipe.raw_get<sol::object>( "duration" );
    if( duration.get_type() == sol::type::number ) {
        json.member( time_field, duration.as<int>() );
    } else {
        write_placement_member<std::string>( json, recipe, "duration", time_field );
    }
    if( const auto products = recipe.get<sol::optional<sol::table>>( "products" ) ) {
        const std::size_t count = checked_dense_array_size( *products, "fermentation products",
            std::numeric_limits<std::size_t>::max() );
        json.member( result_field );
        json.start_array();
        for( std::size_t i = 1; i <= count; ++i ) {
            const sol::object product = products->raw_get<sol::object>( i );
            if( product.get_type() == sol::type::string ) {
                json.write( product.as<std::string>() );
            } else {
                const sol::table entry = product.as<sol::table>();
                json.start_object();
                json.member( "item", entry.get<std::string>( "item" ) );
                write_placement_member<std::string>( json, entry, "variant", "variant" );
                write_placement_member<int>( json, entry, "count", "count" );
                json.end_object();
            }
        }
        json.end_array();
    }
}

void write_item_milling( native_flex_writer &json, const sol::table &milling )
{
    write_item_fields<std::string>( json, milling, { { "result", "into" }, { "recipe", "recipe" } } );
}

void write_item_wheel( native_flex_writer &json, const sol::table &wheel )
{
    write_item_fields<int>( json, wheel, { { "diameter", "diameter" }, { "width", "width" } } );
}

void write_item_seed( native_flex_writer &json, const sol::table &seed )
{
    write_item_text( json, "plant_name", seed.raw_get<sol::object>( "plant_name" ), false );
    write_item_fields<std::string>( json, seed, {
        { "fruit", "fruit" }, { "growth_temperature", "growth_temp" },
        { "required_terrain_flag", "required_terrain_flag" }
    } );
    write_placement_member<bool>( json, seed, "drop_seeds", "seeds" );
    write_placement_member<int>( json, seed, "water_consumption", "water_consumption" );
    write_item_ids( json, seed, { { "byproducts", "byproducts" } } );
    if( const auto stages = seed.get<sol::optional<sol::table>>( "growth_stages" ) ) {
        json.member( "growth_stages" );
        json.start_array();
        const std::size_t count = checked_dense_array_size( *stages, "growth_stages",
            std::numeric_limits<std::size_t>::max() );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::table stage = stages->raw_get<sol::table>( index );
            json.start_object();
            json.member( stage.get<std::string>( "stage" ), stage.get<std::string>( "duration" ) );
            json.end_object();
        }
        json.end_array();
    }
    if( const auto climate = seed.get<sol::optional<sol::table>>( "climate" ) ) {
        json.member( "crop_climate" );
        json.start_object();
        write_item_fields<double>( json, *climate, {
            { "base_c", "base_c" }, { "optimum_c", "optimum_c" }, { "min_c", "min_c" },
            { "max_c", "max_c" }, { "degree_days", "degree_days" },
            { "water_mm", "water_mm" }, { "water_peak", "water_peak" }
        } );
        write_placement_member<int>( json, *climate, "growing_days", "growing_days" );
        json.end_object();
    }
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
