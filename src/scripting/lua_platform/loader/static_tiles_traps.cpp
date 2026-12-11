#include "scripting/lua_platform/loader/static_writers.h"

#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

namespace
{
void write_static_tile_practice( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_placement_member<std::string>( json, options, "id", "skill" );
    write_item_fields<int>( json, options, {
        { "minimum", "min" }, { "maximum", "max" }
    } );
    write_placement_member<double>( json, options, "multiplier", "multiplier" );
    json.end_object();
}

void write_static_tile_deconstruct( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "terrain", "ter_set" }, { "furniture", "furn_set" }
    } );
    write_placement_member<bool>( json, options, "deconstruct_above", "deconstruct_above" );
    write_static_tile_drops( json, options, "drops", "items" );
    write_static_tile_object( json, options, "practice", "skill", write_static_tile_practice );
    json.end_object();
}

void write_static_tile_shoot( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_placement_member<int>( json, options, "chance_to_hit", "chance_to_hit" );
    write_placement_member<bool>( json, options, "no_laser_destroy", "no_laser_destroy" );
    write_mapgen_range( json, "reduce_damage", options.raw_get<sol::object>( "reduce_damage" ) );
    write_mapgen_range( json, "reduce_damage_laser",
                        options.raw_get<sol::object>( "reduce_damage_laser" ) );
    write_mapgen_range( json, "destroy_damage", options.raw_get<sol::object>( "destroy_damage" ) );
    json.end_object();
}

void write_static_tile_liquid( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "item", "id" }, { "dries_to", "dries_to" }
    } );
    write_placement_member<double>( json, options, "minimum_temperature", "min_temp" );
    write_mapgen_range( json, "count", options.raw_get<sol::object>( "count" ) );
    json.end_object();
}

void write_static_tile_seasonal_harvest( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_placement_member<std::string>( json, options, "harvest", "id" );
    write_static_string_or_ids( json, options, "seasons", "seasons" );
    json.end_object();
}

void write_static_tile_pry( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<int>( json, options, {
        { "difficulty", "difficulty" }, { "prying_level", "prying_level" }
    } );
    write_item_fields<bool>( json, options, {
        { "prying_nails", "prying_nails" }, { "noisy", "noisy" }, { "alarm", "alarm" },
        { "breakable", "breakable" }
    } );
    write_item_text( json, "failure", options.raw_get<sol::object>( "failure" ), false );
    json.end_object();
}

void write_static_tile_tool_drop( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_placement_member<std::string>( json, options, "item", "item" );
    write_mapgen_range( json, "count", options.raw_get<sol::object>( "count" ) );
    json.end_object();
}

void write_static_tile_tool_action( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "duration", "duration" }, { "result", "result" }
    } );
    write_item_text( json, "message", options.raw_get<sol::object>( "message" ), false );
    write_item_text( json, "sound", options.raw_get<sol::object>( "sound" ), false );
    write_static_catalog_array( json, options, "byproducts", "byproducts",
                                write_static_tile_tool_drop );
    write_static_tile_object( json, options, "prying", "prying_data", write_static_tile_pry );
    json.end_object();
}

void write_static_tile_plant( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "transform", "transform" }, { "base", "base" }
    } );
    if( const auto soil = options.get<sol::optional<std::string>>( "soil_source" ) ) {
        if( *soil != "inherit" && *soil != "terrain" && *soil != "substrate" ) {
            throw std::invalid_argument( "plant soil_source must be inherit, terrain, or substrate" );
        }
        json.member( "soil_source", *soil );
    }
    write_placement_member<int>( json, options, "max_water_storage", "max_water_storage" );
    write_item_fields<double>( json, options, {
        { "growth_multiplier", "growth_multiplier" },
        { "harvest_multiplier", "harvest_multiplier" },
        { "water_consumption_multiplier", "water_consumption_multiplier" }
    } );
    json.end_object();
}
} // namespace

void write_static_tile_workbench( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_placement_member<double>( json, options, "multiplier", "multiplier" );
    write_static_tile_unit( json, options, "mass", "mass" );
    write_static_tile_unit( json, options, "volume", "volume" );
    json.end_object();
}

void write_static_tile_crop_climate( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<int>( json, options, {
        { "growing_days", "growing_days" }, { "vernalization_days", "vernalization_days" }
    } );
    write_item_fields<double>( json, options, {
        { "base_c", "base_c" }, { "optimum_c", "optimum_c" }, { "min_c", "min_c" },
        { "max_c", "max_c" }, { "degree_days", "degree_days" }, { "water_mm", "water_mm" },
        { "water_peak", "water_peak" }, { "root_zone_water_mm", "root_zone_water_mm" },
        { "harvest_yield_g_per_m2", "harvest_yield_g_per_m2" },
        { "photoperiod_sensitivity", "photoperiod_sensitivity" }
    } );
    json.end_object();
}

namespace
{
void write_static_tile_growth( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "transform", "transform" }, { "growth_time", "growth_time" }
    } );
    write_placement_member<double>( json, options, "growth_multiplier", "growth_multiplier" );
    write_static_string_or_ids( json, options, "fertilize_seasons", "fertilize_seasons" );
    json.end_object();
}

void write_static_tile_fruit_climate( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_placement_member<std::string>( json, options, "harvest", "harvest" );
    write_placement_member<int>( json, options, "bearing_days", "bearing_days" );
    write_static_tile_object( json, options, "growth", "growth", write_static_tile_crop_climate );
    json.end_object();
}

void write_static_tile_extends( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_ids( json, options, {
        { "flags", "flags" }
    } );
    write_static_string_or_ids( json, options, "connect_groups", "connect_groups" );
    write_static_string_or_ids( json, options, "connects_to", "connects_to" );
    write_static_string_or_ids( json, options, "rotates_to", "rotates_to" );
    json.end_object();
}

void write_static_tile_appliance( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    json.member( "type", "appliance_convert" );
    write_item_fields<std::string>( json, options, {
        { "item", "item" }, { "furniture", "furn_set" }, { "terrain", "ter_set" }
    } );
    json.end_object();
}

void write_static_tile_card_reader( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    json.member( "type", "cardreader" );
    write_placement_member<std::string>( json, options, "mapgen_id", "mapgen_id" );
    write_item_fields<int>( json, options, {
        { "radius", "radius" }, { "omt_allowed_radius", "omt_allowed_radius" }
    } );
    write_item_fields<bool>( json, options, {
        { "consume_card", "consume_card" }, { "allow_hacking", "allow_hacking" },
        { "despawn_monsters", "despawn_monsters" }, { "query", "query" }
    } );
    write_item_ids( json, options, {
        { "flags", "flags" }
    } );
    write_static_native_text( json, options, "query_message", "query_msg" );
    write_static_native_text( json, options, "success_message", "success_msg" );
    write_static_native_text( json, options, "redundant_message", "redundant_msg" );
    if( const auto value = options.get<sol::optional<sol::table>>( "terrain_changes" ) ) {
        write_item_keyed_values<std::string>( json, "terrain_changes", *value );
    }
    if( const auto value = options.get<sol::optional<sol::table>>( "furniture_changes" ) ) {
        write_item_keyed_values<std::string>( json, "furn_changes", *value );
    }
    json.end_object();
}

void write_static_tile_mortar( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    json.member( "type", "mortar" );
    write_item_ids( json, options, { { "ammo", "ammo" } } );
    write_placement_member<int>( json, options, "range", "range" );
    const sol::object flight = options.raw_get<sol::object>( "flight_time" );
    if( flight.get_type() == sol::type::string ) {
        json.member( "flight_time", flight.as<std::string>() );
    } else if( flight.get_type() == sol::type::number ) {
        json.member( "flight_time", flight.as<int>() );
    }
    write_static_native_text( json, options, "condition_fail_msg", "condition_fail_msg" );
    const sol::object aim_dur = options.raw_get<sol::object>( "aim_duration" );
    if( aim_dur.get_type() == sol::type::string ) {
        json.member( "aim_duration", aim_dur.as<std::string>() );
    } else if( aim_dur.get_type() == sol::type::number ) {
        json.member( "aim_duration", aim_dur.as<int>() );
    }
    write_placement_member<double>( json, options, "aim_deviation", "aim_deviation" );
    const auto cond_h = options.get<sol::optional<std::string>>( "condition_handler" );
    const auto dur_h = options.get<sol::optional<std::string>>( "aim_duration_handler" );
    const auto dev_h = options.get<sol::optional<std::string>>( "aim_deviation_handler" );
    if( cond_h || dur_h || dev_h ) {
        json.member( "//ccb_lua_mortar" );
        json.start_object();
        if( cond_h ) {
            json.member( "condition", *cond_h );
        }
        if( dur_h ) {
            json.member( "aim_duration", *dur_h );
        }
        if( dev_h ) {
            json.member( "aim_deviation", *dev_h );
        }
        json.end_object();
    }
    json.member( "effect_on_conditions" );
    json.start_array();
    json.end_array();
    json.end_object();
}

void write_static_tile_examine( native_flex_writer &json, const sol::table &options )
{
    const sol::object builtin = options.raw_get<sol::object>( "builtin_examine" );
    const auto appliance = options.get<sol::optional<sol::table>>( "appliance_conversion" );
    const auto card_reader = options.get<sol::optional<sol::table>>( "card_reader" );
    const auto mortar = options.get<sol::optional<sol::table>>( "mortar" );
    const auto handler = options.get<sol::optional<std::string>>( "examine_handler" );
    const int kinds = ( builtin.get_type() != sol::type::nil ) + appliance.has_value() +
                      card_reader.has_value() + mortar.has_value() + handler.has_value();
    if( kinds > 1 ) {
        throw std::invalid_argument( "tile examine requires one interaction kind" );
    }
    if( handler ) {
        if( handler->empty() || handler->find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument( "tile examine requires a registered handler name" );
        }
        json.member( "//ccb_lua_examine_handler", *handler );
    } else if( appliance ) {
        json.member( "examine_action" );
        write_static_tile_appliance( json, *appliance );
    } else if( card_reader ) {
        json.member( "examine_action" );
        write_static_tile_card_reader( json, *card_reader );
    } else if( mortar ) {
        json.member( "examine_action" );
        write_static_tile_mortar( json, *mortar );
    } else {
        write_static_string_or_ids( json, options, "builtin_examine", "examine_action" );
    }
}

void write_static_tile_shared( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "abstract", "abstract" }, { "copy_from", "copy-from" },
        { "looks_like", "looks_like" }, { "curtain_transform", "curtain_transform" },
        { "base_item", "item" }, { "lockpick_result", "lockpick_result" }, { "open", "open" },
        { "close", "close" }
    } );
    write_item_fields<int>( json, options, {
        { "coverage", "coverage" }, { "comfort", "comfort" },
        { "floor_bedding_warmth", "floor_bedding_warmth" }, { "light_emitted", "light_emitted" }
    } );
    write_item_ids( json, options, {
        { "flags", "flags" }, { "emissions", "emissions" }
    } );
    write_static_tile_unit( json, options, "max_volume", "max_volume" );
    write_static_string_or_ids( json, options, "symbol", "symbol" );
    write_static_string_or_ids( json, options, "color", "color" );
    write_static_string_or_ids( json, options, "background_color", "bgcolor" );
    write_static_string_or_ids( json, options, "connect_groups", "connect_groups" );
    write_static_string_or_ids( json, options, "connects_to", "connects_to" );
    write_static_string_or_ids( json, options, "rotates_to", "rotates_to" );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_item_text( json, "lockpick_message", options.raw_get<sol::object>( "lockpick_message" ),
                     false );
    write_static_int_triplet( json, options, "light_color" );
    write_static_tile_object( json, options, "bash", "bash", write_static_tile_bash );
    write_static_tile_object( json, options, "deconstruct", "deconstruct",
                              write_static_tile_deconstruct );
    write_static_tile_object( json, options, "shoot", "shoot", write_static_tile_shoot );
    write_static_tile_object( json, options, "liquid_source", "liquid_source",
                              write_static_tile_liquid );
    write_static_catalog_array( json, options, "harvest_by_season", "harvest_by_season",
                                write_static_tile_seasonal_harvest );
    write_static_tile_object( json, options, "plant", "plant_data", write_static_tile_plant );
    write_static_tile_object( json, options, "boltcut", "boltcut", write_static_tile_tool_action );
    write_static_tile_object( json, options, "hacksaw", "hacksaw", write_static_tile_tool_action );
    write_static_tile_object( json, options, "oxytorch", "oxytorch", write_static_tile_tool_action );
    write_static_tile_object( json, options, "prying", "prying", write_static_tile_tool_action );
    write_static_tile_object( json, options, "extend", "extend", write_static_tile_extends );
    write_static_tile_object( json, options, "delete", "delete", write_static_tile_extends );
    write_static_tile_examine( json, options );
}
} // namespace

void write_static_tile_terrain( native_flex_writer &json, const sol::table &options )
{
    write_static_tile_shared( json, options );
    write_static_color_grading_mask( json, options, "Terrain color_grading_mask", false );
    write_item_fields<std::string>( json, options, {
        { "transforms_into", "transforms_into" }, { "roof", "roof" }, { "trap", "trap" },
        { "phase_method", "phase_method" }
    } );
    write_item_fields<int>( json, options, {
        { "move_cost", "move_cost" }, { "heat_radiation", "heat_radiation" }
    } );
    write_item_ids( json, options, {
        { "phase_targets", "phase_targets" }, { "allowed_template_ids", "allowed_template_ids" }
    } );
    write_static_tile_temperatures( json, options, "phase_temperatures", "phase_temps" );
    write_static_tile_object( json, options, "growth", "terrain_growth", write_static_tile_growth );
    write_static_tile_object( json, options, "fruit_climate", "fruit_climate",
                              write_static_tile_fruit_climate );
}

void write_static_tile_furniture( native_flex_writer &json, const sol::table &options )
{
    write_static_tile_shared( json, options );
    write_static_color_grading_mask( json, options, "Furniture color_grading_mask", false );
    write_item_fields<std::string>( json, options, {
        { "crafting_pseudo_item", "crafting_pseudo_item" }, { "deployed_item", "deployed_item" }
    } );
    write_item_fields<int>( json, options, {
        { "move_cost_mod", "move_cost_mod" }, { "required_strength", "required_str" },
        { "fall_damage_reduction", "fall_damage_reduction" },
        { "bonus_fire_warmth_feet", "bonus_fire_warmth_feet" }
    } );
    write_placement_member<double>( json, options, "surgery_skill_multiplier",
                                    "surgery_skill_multiplier" );
    write_static_tile_unit( json, options, "mass", "mass" );
    write_static_tile_unit( json, options, "keg_capacity", "keg_capacity" );
    write_static_tile_object( json, options, "workbench", "workbench", write_static_tile_workbench );
}

namespace
{
void write_static_trap_vehicle( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<bool>( json, options, {
        { "explosion", "do_explosion" }, { "falling", "is_falling" }, { "remove_trap", "remove_trap" }
    } );
    write_item_fields<int>( json, options, {
        { "chance", "chance" }, { "damage", "damage" }, { "shrapnel", "shrapnel" },
        { "sound_volume", "sound_volume" }
    } );
    write_item_fields<std::string>( json, options, {
        { "sound_type", "sound_type" }, { "sound_variant", "sound_variant" }, { "set_trap", "set_trap" }
    } );
    write_item_text( json, "sound", options.raw_get<sol::object>( "sound" ), false );
    if( const auto items = options.get<sol::optional<sol::table>>( "spawn_items" ) ) {
        json.member( "spawn_items" );
        write_static_values<sol::object>( json, *items, "spawn_items",
        []( native_flex_writer & out, const sol::object & value ) {
            if( value.get_type() == sol::type::string ) {
                out.write( value.as<std::string>() );
                return;
            }
            const sol::table item = value.as<sol::table>();
            out.start_object();
            out.member( "id", item.get<std::string>( "id" ) );
            write_placement_member<double>( out, item, "chance", "chance" );
            out.end_object();
        } );
    }
    json.end_object();
}
} // namespace

void write_static_trap( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "copy_from", "copy-from" }, { "color", "color" },
        { "symbol", "symbol" }, { "action", "action" }, { "map_regen", "map_regen" }
    } );
    write_item_fields<int>( json, options, {
        { "visibility", "visibility" }, { "avoidance", "avoidance" },
        { "difficulty", "difficulty" }, { "trap_radius", "trap_radius" }
    } );
    write_item_fields<int>( json, options, {
        { "comfort", "comfort" }, { "floor_bedding_warmth", "floor_bedding_warmth" },
        { "funnel_radius_mm", "funnel_radius" }
    } );
    write_static_tile_unit( json, options, "trigger_weight", "trigger_weight" );
    for( const auto &[field, native] : {
    item_field{ "memorial_male", "memorial_male" }, { "memorial_female", "memorial_female" },
{ "avatar_message", "trigger_message_u" }, { "npc_message", "trigger_message_npc" }
     } ) {
        write_item_text( json, native, options.raw_get<sol::object>( field ), false );
    }
    if( const auto drops = options.get<sol::optional<sol::table>>( "drops" ) ) {
        json.member( "drops" );
        write_static_values<sol::object>( json, *drops, "trap drops",
        []( native_flex_writer & out, const sol::object & value ) {
            if( value.get_type() == sol::type::string ) {
                out.write( value.as<std::string>() );
                return;
            }
            const sol::table drop = value.as<sol::table>();
            out.start_object();
            out.member( "item", drop.get<std::string>( "item" ) );
            write_item_fields<int>( out, drop, { { "quantity", "quantity" }, { "charges", "charges" } } );
            out.end_object();
        } );
    }
    write_static_tile_object( json, options, "vehicle", "vehicle_data", write_static_trap_vehicle );
    write_item_fields<bool>( json, options, {
        { "always_invisible", "always_invisible" }, { "benign", "benign" }
    } );
    write_item_ids( json, options, { { "flags", "flags" } } );
    if( const auto flags = options.get<sol::optional<sol::table>>( "extend_flags" ) ) {
        json.member( "extend" );
        json.start_object();
        json.member( "flags", bounded_string_array( *flags, "extend_flags",
                std::numeric_limits<std::size_t>::max(), "trap" ) );
        json.end_object();
    }
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    if( const auto handler = options.get<sol::optional<std::string>>( "trigger_handler" ) ) {
        if( handler->empty() || handler->find( '\0' ) != std::string::npos ) {
            throw std::invalid_argument( "trap requires a registered trigger handler name" );
        }
        json.member( "//ccb_lua_trap_handler", *handler );
    }
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
