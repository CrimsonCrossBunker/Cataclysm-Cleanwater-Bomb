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

namespace
{
void write_static_harvest_range( native_flex_writer &json, const sol::table &entry,
                                 const char *field,
                                 const char *native )
{
    if( const auto range = entry.get<sol::optional<sol::table>>( field ) ) {
        if( checked_dense_array_size( *range, field, 2 ) != 2 ) {
            throw std::invalid_argument( std::string( field ) + " requires two quantities" );
        }
        json.member( native );
        json.start_array();
        json.write( range->raw_get<double>( 1 ) );
        json.write( range->raw_get<double>( 2 ) );
        json.end_array();
    }
}

void write_static_harvest_drop( native_flex_writer &json, const sol::table &entry )
{
    json.start_object();
    json.member( "drop", entry.get<std::string>( "output" ) );
    write_placement_member<std::string>( json, entry, "category", "type" );
    write_placement_member<double>( json, entry, "mass_ratio", "mass_ratio" );
    write_placement_member<int>( json, entry, "maximum", "max" );
    write_static_harvest_range( json, entry, "base_quantity", "base_num" );
    write_static_harvest_range( json, entry, "skill_quantity", "scale_num" );
    write_item_ids( json, entry, { { "flags", "flags" }, { "faults", "faults" } } );
    json.end_object();
}
} // namespace

void write_static_harvest( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "leftovers", "leftovers" },
        { "butchery_requirements", "butchery_requirements" }
    } );
    write_item_text( json, "message", options.raw_get<sol::object>( "message" ), false );
    write_static_catalog_array( json, options, "drops", "entries", write_static_harvest_drop );
    for( const char *operation : {
             "extend", "delete"
         } ) {
        if( const auto edit = options.get<sol::optional<sol::table>>( operation ) ) {
            json.member( operation );
            json.start_object();
            write_static_catalog_array( json, *edit, "drops", "entries", write_static_harvest_drop );
            json.end_object();
        }
    }
}

void write_static_construction_requirement( native_flex_writer &json, const sol::table &entry )
{
    const std::size_t size = checked_dense_array_size( entry, "construction requirement",
        std::numeric_limits<std::size_t>::max() );
    if( size < 2 ) {
        throw std::invalid_argument( "construction requirement needs an id and quantity" );
    }
    json.start_array();
    json.write( entry.raw_get<std::string>( 1 ) );
    json.write( entry.raw_get<int>( 2 ) );
    for( std::size_t i = 3; i <= size; ++i ) {
        json.write( entry.raw_get<std::string>( i ) );
    }
    json.end_array();
}

void write_static_construction_quality( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<int>( json, options, { { "level", "level" }, { "amount", "amount" } } );
    json.end_object();
}

namespace
{
void write_static_construction_byproduct( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, { { "item", "item" }, { "group", "group" } } );
    for( const char *field : {
             "count", "charges"
         } ) {
        write_mapgen_range( json, field, options.raw_get<sol::object>( field ) );
    }
    json.end_object();
}

void write_static_requirement_groups( native_flex_writer &json, const sol::table &options )
{
    for( const char *field : {
             "components", "tools", "qualities"
         } ) {
        const auto groups = options.get<sol::optional<sol::table>>( field );
        if( !groups ) {
            continue;
        }
        const bool quality = std::string_view( field ) == "qualities";
        json.member( field );
        write_static_values<sol::table>( json, *groups, field,
        [quality, field]( native_flex_writer & out, const sol::table & group ) {
            if( quality && group.raw_get<sol::object>( "id" ).get_type() == sol::type::string ) {
                write_static_construction_quality( out, group );
                return;
            }
            write_static_values<sol::object>( out, group, field,
            [quality]( native_flex_writer & dest, const sol::object & choice ) {
                if( quality ) {
                    write_static_construction_quality( dest, choice.as<sol::table>() );
                } else if( choice.get_type() == sol::type::string ) {
                    dest.write( choice.as<std::string>() );
                } else {
                    write_static_construction_requirement( dest, choice.as<sol::table>() );
                }
            } );
        } );
    }
}

void write_static_fault_modifier( native_flex_writer &json, const sol::table &entry )
{
    json.start_object();
    json.member( "damage_id", entry.get<std::string>( "damage_type" ) );
    write_placement_member<int>( json, entry, "add", "add" );
    write_placement_member<double>( json, entry, "multiply", "multiply" );
    json.end_object();
}
} // namespace

void write_static_fault( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "fault_type", "fault_type" }, { "severity", "severity" },
        { "color", "color" }
    } );
    for( const char *field : {
             "name", "description", "message", "item_prefix", "item_suffix"
         } ) {
        write_item_text( json, field, options.raw_get<sol::object>( field ), false );
    }
    write_item_ids( json, options, { { "flags", "flags" }, { "blocks", "block_faults" } } );
    write_item_fields<int>( json, options, {
        { "degradation_mod", "degradation_mod" }, { "instant_damage", "instant_damage" },
        { "encumbrance_add", "encumbrance_add" }, { "vehicle_move_penalty_mod", "vehicle_move_penalty_mod" }
    } );
    write_item_fields<double>( json, options, {
        { "price_modifier", "price_modifier" }, { "encumbrance_mult", "encumbrance_mult" },
        { "contact_area_mod", "contact_area_mod" }, { "rolling_resistance_mod", "rolling_resistance_mod" }
    } );
    write_placement_member<bool>( json, options, "affected_by_degradation", "affected_by_degradation" );
    write_static_catalog_array( json, options, "melee_damage", "melee_damage_mod",
                                write_static_fault_modifier );
    write_static_catalog_array( json, options, "armor", "armor_mod", write_static_fault_modifier );
}

namespace
{
void write_static_fault_fix_requirement( native_flex_writer &json, const sol::table &entry )
{
    if( const auto ref = entry.get<sol::optional<std::string>>( "id" ) ) {
        json.start_array();
        json.write( *ref );
        json.write( entry.get<int>( "count" ) );
        json.end_array();
    } else {
        json.start_object();
        write_static_requirement_groups( json, entry );
        json.end_object();
    }
}
} // namespace

void write_static_fault_fix( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "duration", "time" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "success_msg", options.raw_get<sol::object>( "success_message" ), false );
    write_item_ids( json, options, { { "removes", "faults_removed" }, { "adds", "faults_added" } } );
    write_item_fields<int>( json, options, {
        { "mod_damage", "mod_damage" }, { "mod_degradation", "mod_degradation" }
    } );
    if( const auto skills = options.get<sol::optional<sol::table>>( "skills" ) ) {
        write_item_keyed_values<int>( json, "skills", *skills );
    }
    for( const auto &[field, native] : {
    item_field{ "proficiency_time_factors", "time_save_profs" },
{ "flag_time_factors", "time_save_flags" },
{ "multiply_variables", "adjust_variables_multiply" }
     } ) {
        if( const auto values = options.get<sol::optional<sol::table>>( field ) ) {
            write_item_keyed_values<double>( json, native, *values );
        }
    }
    if( const auto variables = options.get<sol::optional<sol::table>>( "set_variables" ) ) {
        json.member( "set_variables" );
        json.start_object();
        for( const auto &[key, value] : *variables ) {
            const std::string name = key.as<std::string>();
            switch( value.get_type() ) {
                case sol::type::boolean:
                    json.member( name, value.as<bool>() );
                    break;
                case sol::type::number:
                    json.member( name, value.as<double>() );
                    break;
                case sol::type::string:
                    json.member( name, value.as<std::string>() );
                    break;
                default:
                    throw std::invalid_argument( "fault fix variable must be a string, number or boolean" );
            }
        }
        json.end_object();
    }
    write_static_catalog_array( json, options, "requirements", "requirements",
                                write_static_fault_fix_requirement );
}

void write_static_construction( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    json.member( "group", options.get<std::string>( "group" ) );
    write_item_fields<std::string>( json, options, {
        { "duration", "time" }, { "category", "category" }, { "skill", "skill" },
        { "post_terrain", "post_terrain" }, { "activity_level", "activity_level" },
        { "turn_action", "do_turn_special" }, { "explain_failure", "explain_failure" }
    } );
    write_placement_member<int>( json, options, "difficulty", "difficulty" );
    write_item_fields<bool>( json, options, {
        { "on_display", "on_display" }, { "dark_craftable", "dark_craftable" },
        { "vehicle_start", "vehicle_start" }, { "strict", "strict" }
    } );
    write_item_ids( json, options, { { "post_flags", "post_flags" } } );
    write_static_string_or_ids( json, options, "pre_terrain", "pre_terrain" );
    write_static_string_or_ids( json, options, "pre_checks", "pre_special" );
    write_static_string_or_ids( json, options, "completion_actions", "post_special" );
    write_item_text( json, "pre_note", options.raw_get<sol::object>( "pre_note" ), false );

    if( const sol::object flags = options.raw_get<sol::object>( "pre_flags" );
        flags.get_type() == sol::type::table && flags.as<sol::table>().raw_get<sol::object>(
            "flag" ).get_type() == sol::type::string ) {
        const sol::table flag = flags.as<sol::table>();
        json.member( "pre_flags" );
        json.start_object();
        json.member( "flag", flag.get<std::string>( "flag" ) );
        write_placement_member<bool>( json, flag, "force_terrain", "force_terrain" );
        json.end_object();
    } else {
        write_static_string_or_ids( json, options, "pre_flags", "pre_flags" );
    }

    const sol::object using_requirements = options.raw_get<sol::object>( "using_requirements" );
    if( using_requirements.get_type() == sol::type::string ) {
        json.member( "using", using_requirements.as<std::string>() );
    } else {
        write_static_catalog_array( json, options, "using_requirements", "using",
                                    write_static_construction_requirement );
    }
    write_static_catalog_array( json, options, "required_skills", "required_skills",
                                write_static_construction_requirement );

    if( const sol::object byproducts = options.raw_get<sol::object>( "byproducts" );
        byproducts.get_type() == sol::type::string ) {
        json.member( "byproducts", byproducts.as<std::string>() );
    } else {
        write_static_catalog_array( json, options, "byproducts", "byproducts",
                                    write_static_construction_byproduct );
    }

    write_static_requirement_groups( json, options );
}
void write_static_tile_unit( native_flex_writer &json, const sol::table &options, const char *field,
                             const char *native )
{
    if( const sol::object value = options.raw_get<sol::object>( field );
        value.get_type() == sol::type::number ) {
        json.member( native, value.as<int>() );
    } else {
        write_placement_member<std::string>( json, options, field, native );
    }
}

namespace
{
void write_static_tile_field( native_flex_writer &json, const sol::table &options,
                              const char *field,
                              const char *native )
{
    if( const auto value = options.get<sol::optional<sol::table>>( field ) ) {
        if( checked_dense_array_size( *value, field, 2 ) != 2 ) {
            throw std::invalid_argument( std::string( field ) + " requires a field ID and intensity" );
        }
        json.member( native );
        json.start_array();
        json.write( value->raw_get<std::string>( 1 ) );
        json.write( value->raw_get<int>( 2 ) );
        json.end_array();
    }
}
} // namespace

void write_static_tile_temperatures( native_flex_writer &json, const sol::table &options,
                                     const char *field,
                                     const char *native )
{
    if( const auto values = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native );
        write_static_values<sol::object>( json, *values, field,
        []( native_flex_writer & out, const sol::object & value ) {
            if( value.get_type() == sol::type::string ) {
                out.write( value.as<std::string>() );
            } else {
                out.write( value.as<double>() );
            }
        } );
    }
}

namespace
{
void write_static_tile_drop( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "item", "item" }, { "group", "group" }, { "contents_group", "contents-group" },
        { "variant", "variant" }
    } );
    write_placement_member<int>( json, options, "chance", "prob" );
    write_mapgen_range( json, "count", options.raw_get<sol::object>( "count" ) );
    write_mapgen_range( json, "charges", options.raw_get<sol::object>( "charges" ) );
    write_mapgen_range( json, "damage", options.raw_get<sol::object>( "damage" ) );
    write_static_catalog_array( json, options, "distribution", "distribution", write_static_tile_drop );
    write_static_catalog_array( json, options, "collection", "collection", write_static_tile_drop );
    json.end_object();
}
} // namespace

void write_static_tile_drops( native_flex_writer &json, const sol::table &options,
                              const char *field,
                              const char *native )
{
    if( const sol::object value = options.raw_get<sol::object>( field );
        value.get_type() == sol::type::string ) {
        json.member( native, value.as<std::string>() );
    } else {
        write_static_catalog_array( json, options, field, native, write_static_tile_drop );
    }
}

namespace
{
void write_static_bash_fields( native_flex_writer &json, const sol::table &options )
{
    write_item_fields<std::string>( json, options, {
        { "profile", "profile" }, { "terrain", "ter_set" },
        { "terrain_from_above", "ter_set_bashed_from_above" }, { "furniture", "furn_set" }
    } );
    write_item_fields<int>( json, options, {
        { "minimum_strength", "str_min" }, { "maximum_strength", "str_max" },
        { "minimum_strength_blocked", "str_min_blocked" },
        { "maximum_strength_blocked", "str_max_blocked" },
        { "minimum_strength_supported", "str_min_supported" },
        { "maximum_strength_supported", "str_max_supported" }, { "explosive", "explosive" },
        { "volume", "sound_vol" }, { "failure_volume", "sound_fail_vol" },
        { "collapse_radius", "collapse_radius" }
    } );
    write_item_fields<bool>( json, options, {
        { "destroy_only", "destroy_only" }, { "bash_below", "bash_below" }
    } );
    write_item_ids( json, options, {
        { "tent_centers", "tent_centers" }
    } );
    write_item_text( json, "sound", options.raw_get<sol::object>( "sound" ), false );
    write_item_text( json, "sound_fail", options.raw_get<sol::object>( "failure_sound" ), false );
    write_static_tile_field( json, options, "hit_field", "hit_field" );
    write_static_tile_field( json, options, "destroyed_field", "destroyed_field" );
    write_static_tile_drops( json, options, "drops", "items" );
}
} // namespace

void write_static_tile_bash( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_static_bash_fields( json, options );
    json.end_object();
}

namespace
{
void write_static_field_immunity( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_ids( json, options, { { "flags", "flags" } } );
    write_static_catalog_array( json, options, "resistances", "body_part_env_resistance",
    []( native_flex_writer & out, const sol::table & entry ) {
        out.start_array();
        out.write( entry.get<std::string>( "part" ) );
        out.write( entry.get<int>( "minimum" ) );
        out.end_array();
    } );
    for( const auto &[field, native] : {
    item_field{ "worn_flags", "immunity_flags_worn" },
{ "any_worn_flags", "immunity_flags_worn_any" }
     } ) {
        write_static_catalog_array( json, options, field, native,
        []( native_flex_writer & out, const sol::table & entry ) {
            out.start_array();
            out.write( entry.get<std::string>( "part" ) );
            out.write( entry.get<std::string>( "flag" ) );
            out.end_array();
        } );
    }
    json.end_object();
}

void write_static_field_effect( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "effect", "effect_id" }, { "body_part", "body_part" }, { "message_type", "message_type" }
    } );
    write_item_fields<int>( json, options, {
        { "intensity", "intensity" }, { "chance_in_vehicle", "chance_in_vehicle" },
        { "chance_inside_vehicle", "chance_inside_vehicle" },
        { "chance_outside_vehicle", "chance_outside_vehicle" }
    } );
    write_item_fields<bool>( json, options, {
        { "environmental", "is_environmental" }, { "immune_in_vehicle", "immune_in_vehicle" },
        { "immune_inside_vehicle", "immune_inside_vehicle" },
        { "immune_outside_vehicle", "immune_outside_vehicle" }
    } );
    write_static_tile_unit( json, options, "min_duration", "min_duration" );
    write_static_tile_unit( json, options, "max_duration", "max_duration" );
    write_item_text( json, "message", options.raw_get<sol::object>( "message" ), false );
    write_item_text( json, "message_npc", options.raw_get<sol::object>( "npc_message" ), false );
    write_static_tile_object( json, options, "immunity", "immunity_data", write_static_field_immunity );
    json.end_object();
}

void write_static_field_level( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "symbol", "sym" }, { "color", "color" }, { "monster_spawn_group", "monster_spawn_group" }
    } );
    write_item_fields<int>( json, options, {
        { "move_cost", "move_cost" }, { "extra_radiation_min", "extra_radiation_min" },
        { "extra_radiation_max", "extra_radiation_max" },
        { "radiation_hurt_damage_min", "radiation_hurt_damage_min" },
        { "radiation_hurt_damage_max", "radiation_hurt_damage_max" },
        { "intensity_upgrade_chance", "intensity_upgrade_chance" },
        { "monster_spawn_chance", "monster_spawn_chance" },
        { "monster_spawn_count", "monster_spawn_count" },
        { "monster_spawn_radius", "monster_spawn_radius" }, { "concentration", "concentration" },
        { "convection_temperature_mod", "convection_temperature_mod" },
        { "scent_neutralization", "scent_neutralization" }
    } );
    write_item_fields<double>( json, options, {
        { "light_emitted", "light_emitted" }, { "light_override", "light_override" },
        { "translucency", "translucency" }
    } );
    write_item_fields<bool>( json, options, {
        { "transparent", "transparent" }, { "dangerous", "dangerous" }
    } );
    write_static_tile_unit( json, options, "intensity_upgrade_duration", "intensity_upgrade_duration" );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "radiation_hurt_message",
                     options.raw_get<sol::object>( "radiation_hurt_message" ), false );
    write_static_int_triplet( json, options, "light_color" );
    write_static_catalog_array( json, options, "effects", "effects", write_static_field_effect );
    json.end_object();
}

void write_static_field_complaint( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "issue", "issue" }
    } );
    write_item_fields<int>( json, options, {
        { "chance", "chance" }
    } );
    write_static_tile_unit( json, options, "duration", "duration" );
    write_item_text( json, "speech", options.raw_get<sol::object>( "speech" ), false );
    json.end_object();
}

void write_static_field_fire_reaction( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<int>( json, options, {
        { "degrade_at", "degrade_at" }, { "clear_at", "clear_at" }
    } );
    write_static_tile_unit( json, options, "interval", "interval" );
    json.end_object();
}

void write_static_field_bash( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_static_bash_fields( json, options );
    write_item_text( json, "msg_success", options.raw_get<sol::object>( "success_message" ), false );
    json.end_object();
}
} // namespace

void write_static_field_type( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "looks_like", "looks_like" }, { "phase", "phase" },
        { "description_affix", "description_affix" }, { "wandering_field", "wandering_field" }
    } );
    write_item_fields<int>( json, options, {
        { "legacy_enum_id", "legacy_enum_id" }, { "decay_amount_factor", "decay_amount_factor" },
        { "percent_spread", "percent_spread" }, { "apply_slime_factor", "apply_slime_factor" },
        { "priority", "priority" }
    } );
    write_item_fields<bool>( json, options, {
        { "splattering", "is_splattering" }, { "dirty_transparency_cache", "dirty_transparency_cache" },
        { "has_fire", "has_fire" }, { "has_acid", "has_acid" }, { "has_elec", "has_elec" },
        { "has_fume", "has_fume" }, { "moppable", "moppable" },
        { "linear_half_life", "linear_half_life" }, { "indestructible", "indestructible" },
        { "accelerated_decay", "accelerated_decay" }, { "display_items", "display_items" },
        { "display_field", "display_field" }, { "legacy_make_rubble", "legacy_make_rubble" },
        { "mopsafe", "mopsafe" }, { "decrease_intensity_on_contact", "decrease_intensity_on_contact" }
    } );
    write_static_tile_unit( json, options, "half_life", "half_life" );
    write_static_tile_unit( json, options, "underwater_age_speedup", "underwater_age_speedup" );
    write_static_tile_unit( json, options, "outdoor_age_speedup", "outdoor_age_speedup" );
    write_static_tile_unit( json, options, "gas_absorption_factor", "gas_absorption_factor" );
    write_item_ids( json, options, {
        { "immune_monsters", "immune_mtypes" }, { "blocked_monsters", "block_mtypes" }
    } );
    write_static_catalog_array( json, options, "levels", "intensity_levels", write_static_field_level );
    write_static_tile_object( json, options, "immunity", "immunity_data", write_static_field_immunity );
    write_static_tile_object( json, options, "complaint", "npc_complain",
                              write_static_field_complaint );
    write_static_tile_object( json, options, "fire_reaction", "fire_reaction",
                              write_static_field_fire_reaction );
    write_static_tile_object( json, options, "bash", "bash", write_static_field_bash );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
