#include "scripting/lua_platform/loader/static_writers.h"

#include <array>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

namespace
{
void write_static_vehicle_part_variant( native_flex_writer &json, const sol::table &variant )
{
    json.start_object();
    write_item_fields<std::string>( json, variant, {
        { "id", "id" }, { "label", "label" },
        { "symbols", "symbols" }, { "broken_symbols", "symbols_broken" }
    } );
    json.end_object();
}

void write_static_vehicle_part_requirement( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_placement_member<std::string>( json, options, "duration", "time" );
    const sol::object using_requirements = options.raw_get<sol::object>( "using_requirements" );
    if( using_requirements.get_type() == sol::type::string ) {
        json.member( "using", using_requirements.as<std::string>() );
    } else {
        write_static_catalog_array( json, options, "using_requirements", "using",
                                    write_static_construction_requirement );
    }
    write_static_catalog_array( json, options, "skills", "skills",
                                write_static_construction_requirement );
    write_static_catalog_array( json, options, "qualities", "qualities",
                                write_static_construction_quality );
    write_static_catalog_array( json, options, "components", "components",
    []( native_flex_writer & out, const sol::table & alternatives ) {
        write_static_values<sol::table>( out, alternatives, "component choices",
                                         write_static_construction_requirement );
    } );
    json.end_object();
}

void write_static_vehicle_part_requirements( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    for( const char *operation : {
             "install", "removal", "repair"
         } ) {
        write_static_tile_object( json, options, operation, operation,
                                  write_static_vehicle_part_requirement );
    }
    json.end_object();
}

void write_static_vehicle_part_controls( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    for( const char *kind : {
             "air", "land"
         } ) {
        write_static_tile_object( json, options, kind, kind, []( native_flex_writer & out,
        const sol::table & controls ) {
            out.start_object();
            write_item_ids( out, controls, { { "proficiencies", "proficiencies" } } );
            write_static_catalog_array( out, controls, "skills", "skills",
                                        write_static_construction_requirement );
            out.end_object();
        } );
    }
    json.end_object();
}
} // namespace

void write_static_vehicle_part( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" },
        { "item", "item" }, { "location", "location" }, { "remove_as", "remove_as" },
        { "color", "color" }, { "broken_color", "broken_color" },
        { "looks_like", "looks_like" }, { "fuel_type", "fuel_type" }, { "default_ammo", "default_ammo" },
        { "default_tint_color", "default_tint_color" }, { "size", "size" },
        { "folded_volume", "folded_volume" }, { "cargo_passable_size", "cargo_passable_size" },
        { "folding_time", "folding_time" }, { "unfolding_time", "unfolding_time" },
        { "energy_consumption", "energy_consumption" }, { "power", "power" }, { "epower", "epower" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_item_fields<int>( json, options, {
        { "durability", "durability" }, { "damage_modifier", "damage_modifier" },
        { "bonus", "bonus" }, { "comfort", "comfort" }, { "backfire_frequency", "backfire_freq" },
        { "noise_factor", "noise_factor" }, { "m2c", "m2c" }, { "muscle_power_factor", "muscle_power_factor" },
        { "contact_area", "contact_area" }, { "propeller_diameter", "propeller_diameter" },
        { "rotor_diameter", "rotor_diameter" }, { "ladder_length", "length" }
    } );
    write_item_fields<double>( json, options, {
        { "balloon_height", "height" }, { "backfire_threshold", "backfire_threshold" },
        { "damaged_power_factor", "damaged_power_factor" }, { "rolling_resistance", "rolling_resistance" },
        { "wheel_offroad_rating", "wheel_offroad_rating" }
    } );
    write_static_tile_unit( json, options, "floor_bedding_warmth", "floor_bedding_warmth" );
    write_static_int_triplet( json, options, "light_color" );
    write_item_ids( json, options, {
        { "categories", "categories" }, { "flags", "flags" }, { "emissions", "emissions" },
        { "exhaust", "exhaust" }, { "engine_exclusions", "exclusions" }, { "fuel_options", "fuel_options" },
        { "folding_tools", "folding_tools" }, { "unfolding_tools", "unfolding_tools" },
        { "allowed_tools", "allowed_tools" }
    } );
    for( const char *field : {
             "extend", "delete"
         } ) {
        write_static_tile_object( json, options, field, field, []( native_flex_writer & out,
        const sol::table & edit ) {
            out.start_object();
            write_item_ids( out, edit, {
                { "flags", "flags" }, { "categories", "categories" }, { "allowed_tools", "allowed_tools" }
            } );
            out.end_object();
        } );
    }
    write_static_tile_object( json, options, "proportional", "proportional",
    []( native_flex_writer & out, const sol::table & scale ) {
        out.start_object();
        write_item_fields<double>( out, scale, {
            { "durability", "durability" }, { "damage_modifier", "damage_modifier" },
            { "size", "size" }, { "epower", "epower" }
        } );
        out.end_object();
    } );
    write_static_catalog_array( json, options, "variants", "variants",
                                write_static_vehicle_part_variant );
    write_static_catalog_array( json, options, "variant_bases", "variants_bases",
                                write_static_vehicle_part_variant );
    write_static_catalog_array( json, options, "qualities", "qualities",
                                write_static_construction_requirement );
    write_static_catalog_array( json, options, "pseudo_tools", "pseudo_tools",
    []( native_flex_writer & out, const sol::table & tool ) {
        out.start_object();
        out.member( "id", tool.get<std::string>( "id" ) );
        write_placement_member<std::string>( out, tool, "hotkey", "hotkey" );
        out.end_object();
    } );
    write_static_tile_object( json, options, "requirements", "requirements",
                              write_static_vehicle_part_requirements );
    write_static_tile_object( json, options, "control", "control_requirements",
                              write_static_vehicle_part_controls );
    write_static_tile_object( json, options, "workbench", "workbench", write_static_tile_workbench );
    write_static_tile_object( json, options, "transform_terrain", "transform_terrain",
    []( native_flex_writer & out, const sol::table & transform ) {
        out.start_object();
        write_item_ids( out, transform, { { "pre_flags", "pre_flags" } } );
        write_item_fields<std::string>( out, transform, {
            { "post_terrain", "post_terrain" }, { "post_furniture", "post_furniture" }
        } );
        out.end_object();
    } );
    write_static_tile_object( json, options, "damage_reduction", "damage_reduction",
    []( native_flex_writer & out, const sol::table & damage ) {
        out.start_object();
        for( const auto &[type, amount] : damage ) {
            out.member( type.as<std::string>(), amount.as<double>() );
        }
        out.end_object();
    } );
    write_static_tile_object( json, options, "wheel_terrain_modifiers", "wheel_terrain_modifiers",
    []( native_flex_writer & out, const sol::table & modifiers ) {
        const std::size_t size = checked_dense_array_size( modifiers, "wheel_terrain_modifiers",
            std::numeric_limits<std::size_t>::max() );
        out.start_object();
        for( std::size_t i = 1; i <= size; ++i ) {
            const sol::table modifier = modifiers.raw_get<sol::table>( i );
            out.member( modifier.get<std::string>( "flag" ),
                        std::array<int, 2> { modifier.get<int>( "move_override" ), modifier.get<int>( "move_penalty" ) } );
        }
        out.end_object();
    } );
    const sol::object drops = options.raw_get<sol::object>( "breaks_into" );
    if( drops.get_type() == sol::type::string ) {
        json.member( "breaks_into", drops.as<std::string>() );
    } else if( drops.get_type() == sol::type::table ) {
        json.member( "breaks_into" );
        write_static_values<sol::object>( json, drops.as<sol::table>(), "breaks_into",
                                          write_static_spawn_entry );
    }
    write_static_vehicle_part_powertrain( json, options );
}

namespace
{
void write_static_vehicle_part_placement( native_flex_writer &json, const sol::object &placement )
{
    if( placement.get_type() == sol::type::string ) {
        json.write( placement.as<std::string>() );
        return;
    }
    const sol::table part = placement.as<sol::table>();
    json.start_object();
    json.member( "part", part.get<std::string>( "part" ) );
    write_placement_member<double>( json, part, "direction", "direction" );
    write_placement_member<int>( json, part, "ammo_chance", "ammo" );
    write_placement_member<std::string>( json, part, "fuel", "fuel" );
    write_static_string_or_ids( json, part, "ammo_types", "ammo_types" );
    write_static_string_or_ids( json, part, "tools", "tools" );
    write_mapgen_range( json, "ammo_qty", part.raw_get<sol::object>( "ammo_quantity" ) );
    json.end_object();
}

void write_static_vehicle_mount( native_flex_writer &json, const sol::table &mount )
{
    json.start_object();
    write_item_fields<int>( json, mount, { { "x", "x" }, { "y", "y" }, { "z", "z" } } );
    json.member( "parts" );
    write_static_values<sol::object>( json, mount.get<sol::table>( "parts" ), "mounted parts",
                                      write_static_vehicle_part_placement );
    json.end_object();
}

void write_static_vehicle_item_spawn( native_flex_writer &json, const sol::table &spawn )
{
    json.start_object();
    write_item_fields<int>( json, spawn, {
        { "x", "x" }, { "y", "y" }, { "z", "z" }, { "chance", "chance" },
        { "magazine_chance", "magazine" }, { "ammo_chance", "ammo" }
    } );
    write_static_string_or_ids( json, spawn, "item_groups", "item_groups" );
    const sol::object items = spawn.raw_get<sol::object>( "items" );
    if( items.get_type() == sol::type::string ) {
        json.member( "items", items.as<std::string>() );
    } else if( items.get_type() == sol::type::table ) {
        json.member( "items" );
        write_static_values<sol::object>( json, items.as<sol::table>(), "vehicle spawn items",
        []( native_flex_writer & out, const sol::object & value ) {
            if( value.get_type() == sol::type::string ) {
                out.write( value.as<std::string>() );
                return;
            }
            const sol::table item = value.as<sol::table>();
            out.start_object();
            out.member( "id", item.get<std::string>( "id" ) );
            write_placement_member<std::string>( out, item, "variant", "variant" );
            out.end_object();
        } );
    }
    json.end_object();
}

void write_static_vehicle_zone( native_flex_writer &json, const sol::table &zone )
{
    json.start_object();
    json.member( "type", zone.get<std::string>( "type" ) );
    write_item_fields<int>( json, zone, { { "x", "x" }, { "y", "y" }, { "z", "z" } } );
    write_item_fields<std::string>( json, zone, { { "name", "name" }, { "filter", "filter" } } );
    json.end_object();
}
} // namespace

void write_static_vehicle( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" },
        { "color_palette", "color_palette" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    if( const auto blueprint = options.get<sol::optional<sol::table>>( "blueprint" ) ) {
        json.member( "blueprint" );
        write_static_values<sol::object>( json, *blueprint, "blueprint",
        []( native_flex_writer & out, const sol::object & row ) {
            if( row.get_type() == sol::type::string ) {
                out.write( row.as<std::string>() );
            } else {
                out.write( bounded_string_array( row.as<sol::table>(), "row",
                                                 std::numeric_limits<std::size_t>::max(), "vehicle blueprint" ) );
            }
        } );
    }
    write_static_catalog_array( json, options, "mounts", "parts", write_static_vehicle_mount );
    write_static_catalog_array( json, options, "item_spawns", "items",
                                write_static_vehicle_item_spawn );
    write_static_catalog_array( json, options, "zones", "zones", write_static_vehicle_zone );
    write_static_vehicle_powertrain( json, options );
}

void write_static_npc( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_text( json, "name_unique", options.raw_get<sol::object>( "unique_name" ), false );
    write_item_text( json, "name_suffix", options.raw_get<sol::object>( "suffix" ), false );
    write_item_text( json, "snip_bye", options.raw_get<sol::object>( "farewell" ), false );
    write_item_fields<std::string>( json, options, {
        { "gender", "gender" }, { "faction", "faction" }, { "class", "class" },
        { "mission", "mission" }, { "chat", "chat" }, { "temporary_suffix", "temp_suffix" },
        { "friend_chat", "talk_friend" }, { "friend_guard_chat", "talk_friend_guard" }
    } );
    write_item_fields<int>( json, options, {
        { "attitude", "attitude" }, { "age", "age" }, { "height", "height" },
        { "strength", "str" }, { "dexterity", "dex" }, { "intelligence", "int" }, { "perception", "per" }
    } );
    write_static_string_or_ids( json, options, "missions_offered", "mission_offered" );
    if( const auto handler = options.get<sol::optional<std::string>>( "on_death" ) ) {
        if( handler->empty() || handler->find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument( "NPC death requires a registered Lua handler name" );
        }
        json.member( "//ccb_lua_npc_death_handler", *handler );
    }
    write_static_tile_object( json, options, "personality", "personality",
    []( native_flex_writer & out, const sol::table & value ) {
        out.start_object();
        for( const char *field : {
                 "aggression", "bravery", "collector", "altruism"
             } ) {
            out.member( field, value.get<int>( field ) );
        }
        out.end_object();
    } );
}

namespace
{
void write_static_npc_distribution( native_flex_writer &json, const sol::object &value )
{
    if( value.get_type() == sol::type::number ) {
        json.write( value.as<double>() );
        return;
    }
    const sol::table expression = value.as<sol::table>();
    json.start_object();
    write_item_fields<double>( json, expression, { { "constant", "constant" }, { "one_in", "one_in" } } );
    write_mapgen_range( json, "dice", expression.raw_get<sol::object>( "dice" ) );
    write_mapgen_range( json, "rng", expression.raw_get<sol::object>( "rng" ) );
    for( const char *field : {
             "sum", "mul"
         } ) {
        if( const auto terms = expression.get<sol::optional<sol::table>>( field ) ) {
            json.member( field );
            write_static_values<sol::object>( json, *terms, field, write_static_npc_distribution );
        }
    }
    json.end_object();
}

void write_static_npc_distribution_field( native_flex_writer &json, const sol::table &options,
        const char *field,
        const char *native )
{
    const sol::object value = options.raw_get<sol::object>( field );
    if( value.get_type() != sol::type::nil ) {
        json.member( native );
        write_static_npc_distribution( json, value );
    }
}

void write_static_shop_condition( native_flex_writer &json, const sol::table &options,
                                  const std::string &mod, const std::string &class_id )
{
    if( const auto handler = options.get<sol::optional<std::string>>( "condition_handler" ) ) {
        if( handler->empty() || handler->find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument( "shop condition requires a registered Lua handler name" );
        }
        json.member( "//ccb_lua_shop_condition" );
        json.start_object();
        json.member( "mod", mod );
        json.member( "owner", class_id );
        json.member( "handler", *handler );
        json.end_object();
    }
}

void write_static_npc_shop_group( native_flex_writer &json, const sol::table &group,
                                  const std::string &mod, const std::string &class_id )
{
    json.start_object();
    json.member( "group", group.get<std::string>( "id" ) );
    write_placement_member<int>( json, group, "trust", "trust" );
    write_item_fields<bool>( json, group, { { "strict", "strict" }, { "rigid", "rigid" } } );
    write_item_text( json, "refusal", group.raw_get<sol::object>( "refusal" ), false );
    write_static_shop_condition( json, group, mod, class_id );
    json.end_object();
}

void write_static_npc_price_rule( native_flex_writer &json, const sol::table &rule,
                                  const std::string &mod, const std::string &class_id )
{
    json.start_object();
    write_item_fields<std::string>( json, rule, {
        { "item", "item" }, { "group", "group" }, { "category", "category" }
    } );
    write_item_fields<double>( json, rule, {
        { "markup", "markup" }, { "premium", "premium" }, { "fixed_adjustment", "fixed_adj" }
    } );
    write_placement_member<int>( json, rule, "price", "price" );
    write_static_shop_condition( json, rule, mod, class_id );
    json.end_object();
}
} // namespace

void write_static_npc_class( native_flex_writer &json, const sol::table &options,
                             const std::string &mod )
{
    write_static_named_definition( json, options );
    write_item_text( json, "job_description", options.raw_get<sol::object>( "job_description" ),
                     false );
    write_placement_member<std::string>( json, options, "copy_from", "copy-from" );
    write_item_fields<bool>( json, options, { { "common", "common" }, { "sells_belongings", "sells_belongings" } } );
    write_placement_member<double>( json, options, "spawn_weight", "common_spawn_weight" );
    for( const auto &[field, native] : {
             std::pair{ "strength", "bonus_str" }, std::pair{ "dexterity", "bonus_dex" },
             std::pair{ "intelligence", "bonus_int" }, std::pair{ "perception", "bonus_per" },
             std::pair{ "aggression", "bonus_aggression" }, std::pair{ "bravery", "bonus_bravery" },
             std::pair{ "collector", "bonus_collector" }, std::pair{ "altruism", "bonus_altruism" }
         } ) {
        write_static_npc_distribution_field( json, options, field, native );
    }
    write_item_fields<std::string>( json, options, {
        { "worn", "worn_override" }, { "carry", "carry_override" }, { "weapon", "weapon_override" },
        { "bye_message", "bye_message_override" }, { "restock_interval", "restock_interval" },
        { "consumption_rates", "shopkeeper_consumption_rates" },
        { "blacklist", "shopkeeper_blacklist" }, { "whitelist", "shopkeeper_whitelist" }
    } );
    write_mapgen_range( json, "work_hours", options.raw_get<sol::object>( "work_hours" ) );
    write_item_ids( json, options, { { "proficiencies", "proficiencies" } } );
    const std::string class_id = options.get<std::string>( "id" );
    const sol::object shop_groups = options.raw_get<sol::object>( "shop_groups" );
    if( shop_groups.get_type() == sol::type::string ) {
        json.member( "shopkeeper_item_group", shop_groups.as<std::string>() );
    } else {
        write_static_catalog_array( json, options, "shop_groups", "shopkeeper_item_group",
        [&mod, &class_id]( native_flex_writer & out, const sol::table & group ) {
            write_static_npc_shop_group( out, group, mod, class_id );
        } );
    }
    write_static_catalog_array( json, options, "price_rules", "shopkeeper_price_rules",
    [&mod, &class_id]( native_flex_writer & out, const sol::table & rule ) {
        write_static_npc_price_rule( out, rule, mod, class_id );
    } );
    const sol::object traits = options.raw_get<sol::object>( "traits" );
    if( traits.get_type() == sol::type::string ) {
        json.member( "traits", traits.as<std::string>() );
    } else {
        write_static_catalog_array( json, options, "traits", "traits",
        []( native_flex_writer & out, const sol::table & entry ) {
            if( entry.raw_get<sol::object>( 1 ).get_type() == sol::type::string ) {
                write_static_construction_requirement( out, entry );
            } else {
                write_static_trait_group_entry( out, entry );
            }
        } );
    }
    write_static_catalog_array( json, options, "skills", "skills",
    []( native_flex_writer & out, const sol::table & row ) {
        out.start_object();
        write_static_string_or_ids( out, row, "skill", "skill" );
        write_static_npc_distribution_field( out, row, "level", "level" );
        write_static_npc_distribution_field( out, row, "bonus", "bonus" );
        out.end_object();
    } );
    write_static_catalog_array( json, options, "spells", "spells",
    []( native_flex_writer & out, const sol::table & spell ) {
        out.start_object();
        out.member( "id", spell.get<std::string>( "id" ) );
        out.member( "level", spell.get<int>( "level" ) );
        out.end_object();
    } );
    write_static_catalog_array( json, options, "bionics", "bionics",
    []( native_flex_writer & out, const sol::table & bionic ) {
        out.start_object();
        write_static_string_or_ids( out, bionic, "id", "id" );
        out.member( "chance", bionic.get<int>( "chance" ) );
        out.end_object();
    } );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
