#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/debug.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "domains/systems/math_parser_type.h"
#include "scripting/lua_platform/loader/static_dialogue_types.h"
#include "domains/systems/widget.h"

namespace cata::lua_platform::loader_detail
{

void write_static_ammunition_type( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    json.member( "default", options.get<std::string>( "default_item" ) );
}

void write_static_vehicle_part_location( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "desc", options.raw_get<sol::object>( "description" ), false );
    write_item_fields<int>( json, options, { { "z_order", "z_order" }, { "list_order", "list_order" } } );
}

namespace
{
void write_forest_weights( native_flex_writer &json, const sol::table &options, const char *field )
{
    if( const auto entries = options.get<sol::optional<sol::table>>( field ) ) {
        write_static_weighted_ids<int>( json, field, *entries );
    }
}

void write_region_identity( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_placement_member<std::string>( json, options, "copy_from", "copy-from" );
}

template<typename Value>
void write_region_fields( native_flex_writer &json, const sol::table &options,
                          std::initializer_list<const char *> fields )
{
    for( const char *field : fields ) {
        write_placement_member<Value>( json, options, field, field );
    }
}

void write_region_set_change( native_flex_writer &json, const sol::table &options,
                              const char *field,
                              const char *native, const char *operation )
{
    if( options.get<sol::optional<sol::table>>( field ) ) {
        json.member( operation );
        json.start_object();
        write_mapgen_string_array( json, options, field, native );
        json.end_object();
    }
}
} // namespace

void write_static_region_settings_river( native_flex_writer &json, const sol::table &options )
{
    write_region_identity( json, options );
    write_placement_member<int>( json, options, "river_scale", "river_scale" );
    write_region_fields<double>( json, options, {
        "river_frequency", "river_branch_chance", "river_branch_remerge_chance",
        "river_branch_scale_decrease"
    } );
}

void write_static_region_settings_lake( native_flex_writer &json, const sol::table &options )
{
    write_region_identity( json, options );
    write_placement_member<double>( json, options, "noise_threshold_lake", "noise_threshold_lake" );
    write_region_fields<int>( json, options, {
        "lake_size_min", "lake_depth"
    } );
    write_mapgen_string_array( json, options, "shore_terrains", "shore_extendable_overmap_terrain" );
    write_static_catalog_array( json, options, "shore_aliases",
                                "shore_extendable_overmap_terrain_aliases",
    []( native_flex_writer & out, const sol::table & alias ) {
        out.start_object();
        write_item_fields<std::string>( out, alias, {
            { "terrain", "om_terrain" }, { "match", "om_terrain_match_type" }, { "alias", "alias" }
        } );
        out.end_object();
    } );
}

void write_static_region_settings_ocean( native_flex_writer &json, const sol::table &options )
{
    write_region_identity( json, options );
    write_placement_member<double>( json, options, "noise_threshold_ocean", "noise_threshold_ocean" );
    write_region_fields<int>( json, options, {
        "ocean_size_min", "ocean_depth", "sandy_beach_width"
    } );
    for( const char *field : {
             "ocean_start_north", "ocean_start_east", "ocean_start_west", "ocean_start_south"
         } ) {
        const sol::object value = options.raw_get<sol::object>( field );
        if( value.get_type() == sol::type::boolean && !value.as<bool>() ) {
            json.member( field );
            json.write_null();
        } else if( value.get_type() != sol::type::nil ) {
            json.member( field, value.as<int>() );
        }
    }
}

void write_static_region_settings_ravine( native_flex_writer &json, const sol::table &options )
{
    write_region_identity( json, options );
    write_region_fields<int>( json, options, {
        "num_ravines", "ravine_width", "ravine_range", "ravine_depth"
    } );
    write_placement_member<std::string>( json, options, "bottom_terrain", "ravine_bottom_terrain_id" );
}

void write_static_region_settings_forest( native_flex_writer &json, const sol::table &options )
{
    write_region_identity( json, options );
    write_region_fields<double>( json, options, {
        "noise_threshold_forest", "noise_threshold_forest_thick",
        "noise_threshold_swamp_adjacent_water", "noise_threshold_swamp_isolated",
        "forest_threshold_limit"
    } );
    write_region_fields<int>( json, options, {
        "river_floodplain_buffer_distance_min", "river_floodplain_buffer_distance_max"
    } );
    if( const auto values = options.get<sol::optional<sol::table>>( "forest_threshold_increase" ) ) {
        if( checked_dense_array_size( *values, "forest_threshold_increase", 4 ) != 4 ) {
            throw std::invalid_argument( "forest_threshold_increase requires four cardinal values" );
        }
        json.member( "forest_threshold_increase", std::array<float, 4> {
            values->get<float>( 1 ), values->get<float>( 2 ), values->get<float>( 3 ), values->get<float>( 4 )
        } );
    }
}

void write_static_region_settings_forest_trail( native_flex_writer &json,
        const sol::table &options )
{
    write_region_identity( json, options );
    write_region_fields<int>( json, options, {
        "chance", "border_point_chance", "minimum_forest_size", "random_point_min",
        "random_point_max", "random_point_size_scalar", "trailhead_chance",
        "trailhead_road_distance"
    } );
    if( const auto choices = options.get<sol::optional<sol::table>>( "trailheads" ) ) {
        write_static_weighted_ids<int>( json, "trailheads", *choices );
    }
}

void write_static_region_settings_forest_mapgen( native_flex_writer &json,
        const sol::table &options )
{
    write_region_identity( json, options );
    write_mapgen_string_array( json, options, "biomes", "biomes" );
    write_region_set_change( json, options, "add_biomes", "biomes", "extend" );
}

void write_static_region_settings_terrain_furniture( native_flex_writer &json,
        const sol::table &options )
{
    write_region_identity( json, options );
    write_mapgen_string_array( json, options, "replacements", "ter_furn" );
}

void write_static_region_terrain_furniture( native_flex_writer &json, const sol::table &options )
{
    write_region_identity( json, options );
    write_placement_member<std::string>( json, options, "terrain", "ter_id" );
    write_placement_member<std::string>( json, options, "furniture", "furn_id" );
    if( const auto choices = options.get<sol::optional<sol::table>>( "terrain_choices" ) ) {
        write_static_weighted_ids<int>( json, "replace_with_terrain", *choices );
    }
    if( const auto choices = options.get<sol::optional<sol::table>>( "furniture_choices" ) ) {
        write_static_weighted_ids<int>( json, "replace_with_furniture", *choices );
    }
    const auto terrain = options.get<sol::optional<sol::table>>( "add_terrain_choices" );
    const auto furniture = options.get<sol::optional<sol::table>>( "add_furniture_choices" );
    if( terrain || furniture ) {
        json.member( "extend" );
        json.start_object();
        if( terrain ) {
            write_static_weighted_ids<int>( json, "replace_with_terrain", *terrain );
        }
        if( furniture ) {
            write_static_weighted_ids<int>( json, "replace_with_furniture", *furniture );
        }
        json.end_object();
    }
}

void write_static_region_settings_map_extras( native_flex_writer &json, const sol::table &options )
{
    write_region_identity( json, options );
    write_mapgen_string_array( json, options, "extras", "extras" );
    write_region_set_change( json, options, "add_extras", "extras", "extend" );
    write_region_set_change( json, options, "remove_extras", "extras", "delete" );
}

void write_static_forest_biome_component( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_placement_member<std::string>( json, options, "copy_from", "copy-from" );
    write_item_fields<int>( json, options, { { "chance", "chance" }, { "sequence", "sequence" } } );
    write_forest_weights( json, options, "types" );
}

void write_static_forest_biome_mapgen( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "item_group", "item_group" }
    } );
    write_item_fields<int>( json, options, {
        { "sparseness_adjacency_factor", "sparseness_adjacency_factor" },
        { "item_group_chance", "item_group_chance" }, { "item_spawn_iterations", "item_spawn_iterations" }
    } );
    write_mapgen_string_array( json, options, "terrains", "terrains" );
    write_mapgen_string_array( json, options, "components", "components" );
    write_forest_weights( json, options, "groundcover" );
    if( const auto placements = options.get<sol::optional<sol::table>>( "terrain_furniture" ) ) {
        json.member( "terrain_furniture" );
        json.start_object();
        for( const auto &entry : *placements ) {
            json.member( entry.first.as<std::string>() );
            json.start_object();
            const auto placement = entry.second.as<sol::table>();
            write_placement_member<int>( json, placement, "chance", "chance" );
            write_forest_weights( json, placement, "furniture" );
            json.end_object();
        }
        json.end_object();
    }
    if( options.get<sol::optional<sol::table>>( "extend_terrains" ) ) {
        json.member( "extend" );
        json.start_object();
        write_mapgen_string_array( json, options, "extend_terrains", "terrains" );
        json.end_object();
    }
}

void write_static_map_extra( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "color", "color" }, { "symbol", "sym" }, { "visibility", "autonote_visibility" }
    } );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    if( const auto generator = options.get<sol::optional<sol::table>>( "generator" ) ) {
        json.member( "generator" );
        json.start_object();
        json.member( "generator_method", generator->get<std::string>( "method" ) );
        json.member( "generator_id", generator->get<std::string>( "id" ) );
        json.end_object();
    }
    write_mapgen_range( json, "min_max_zlevel", options.raw_get<sol::object>( "z_levels" ) );
    write_item_ids( json, options, { { "flags", "flags" } } );
    if( options.raw_get<sol::object>( "add_flags" ).get_type() != sol::type::nil ) {
        json.member( "extend" );
        json.start_object();
        write_item_ids( json, options, { { "add_flags", "flags" } } );
        json.end_object();
    }
}

void write_static_map_extra_collection( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_placement_member<std::string>( json, options, "copy_from", "copy-from" );
    write_placement_member<int>( json, options, "chance", "chance" );
    const auto write_entry = []( native_flex_writer & out, const sol::table & entry ) {
        out.start_array();
        out.write( entry.get<std::string>( "extra" ) );
        out.write( entry.get<int>( "weight" ) );
        out.end_array();
    };
    write_static_catalog_array( json, options, "extras", "extras", write_entry );
    if( options.raw_get<sol::object>( "add_extras" ).get_type() != sol::type::nil ) {
        json.member( "extend" );
        json.start_object();
        write_static_catalog_array( json, options, "add_extras", "extras", write_entry );
        json.end_object();
    }
}

void write_static_trait_migration( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "trait", "trait" }, { "variant", "variant" }, { "proficiency", "proficiency" }
    } );
    write_placement_member<bool>( json, options, "remove", "remove" );
}

void write_static_camp_migration( native_flex_writer &json, const sol::table &options )
{
    json.member( "camp_migrations" );
    json.start_object();
    write_static_native_text( json, options, "name", "name" );
    json.member( "overmap_terrain", options.get<std::string>( "terrain" ) );
    json.member( "faction", options.get<std::string>( "faction" ) );
    json.end_object();
}

void write_static_mod_migration( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_placement_member<std::string>( json, options, "replace_with", "new_id" );
    write_item_text( json, "removal_reason", options.raw_get<sol::object>( "removal_reason" ), false );
}

void write_static_climate_station( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    json.member( "name", options.get<std::string>( "name" ) );
    json.member( "source_station", options.get<std::string>( "source_station" ) );
    json.member( "latitude", options.get<double>( "latitude" ) );
    json.member( "longitude", options.get<double>( "longitude" ) );
    write_static_catalog_array( json, options, "months", "months",
    []( native_flex_writer & out, const sol::table & month ) {
        if( checked_dense_array_size( month, "climate monthly normal", 5 ) != 5 ) {
            throw std::runtime_error( "A climate monthly normal requires five entries" );
        }
        out.start_array();
        for( int i = 1; i <= 4; ++i ) {
            out.write( month.get<double>( i ) );
        }
        out.write( month.get<std::string>( 5 ) );
        out.end_array();
    } );
}

void write_static_ascii_art( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_ids( json, options, { { "lines", "picture" } } );
}

void write_static_vehicle_group( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_static_catalog_array( json, options, "vehicles", "vehicles",
    []( native_flex_writer & out, const sol::table & entry ) {
        out.start_array();
        out.write( entry.get<std::string>( "id" ) );
        out.write( entry.get<int>( "weight" ) );
        out.end_array();
    } );
}

void write_static_mutation_type( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
}
void install_static_widget_conditions( sol::state &lua, sol::table &content )
{
    sol::table predicates = lua.create_table();
    const auto compare = []( const std::string & name, const std::string & op, double threshold,
    const sol::optional<std::string> &arg ) {
        using comparison = bool ( * )( double, double );
        static const std::map<std::string, comparison> comparisons = {
            {
                "==", []( double a, double b )
                {
                    return a == b;
                }
            },
            {
                "!=", []( double a, double b )
                {
                    return a != b;
                }
            },
            {
                ">", []( double a, double b )
                {
                    return a > b;
                }
            },
            {
                ">=", []( double a, double b )
                {
                    return a >= b;
                }
            },
            {
                "<", []( double a, double b )
                {
                    return a < b;
                }
            },
            {
                "<=", []( double a, double b )
                {
                    return a <= b;
                }
            },
        };
        const auto it = comparisons.find( op );
        if( it == comparisons.end() ) {
            throw std::invalid_argument( "unknown widget comparison '" + op + "'" );
        }
        const auto read = widget::make_reading( name,
                                                arg ? std::optional<std::string>( *arg ) : std::nullopt );
        return static_dialogue_predicate{ [read, test = it->second, threshold]( const const_dialogue & d )
        {
            try {
                return test( read( d ), threshold );
            } catch( const math::exception &error ) {
                debugmsg( "Cannot read sidebar widget value: %s", error.what() );
                return false;
            }
        } };
    };
    predicates.set_function( "compare", compare );
    predicates.set_function( "test", [compare]( const std::string & name,
    sol::optional<std::string> arg ) {
        return compare( name, "!=", 0, arg );
    } );
    content["widget_conditions"] = std::move( predicates );
}

namespace
{
void write_static_widget_clause( native_flex_writer &json, const sol::table &options )
{
    json.start_object();
    write_item_fields<std::string>( json, options, {
        { "id", "id" }, { "symbol", "sym" }, { "color", "color" }
    } );
    write_item_text( json, "text", options.raw_get<sol::object>( "text" ), false );
    write_placement_member<int>( json, options, "value", "value" );
    write_placement_member<bool>( json, options, "parse_tags", "parse_tags" );
    const sol::object when = options.raw_get<sol::object>( "when" );
    if( when.is<static_dialogue_predicate>() ) {
        json.member( "//ccb_lua_widget_when", widget_clause::stage_condition(
                         when.as<const static_dialogue_predicate &>().test ) );
    } else if( when.get_type() == sol::type::string ) {
        const std::string handler = when.as<std::string>();
        if( handler.empty() ) {
            throw std::invalid_argument( "widget condition handler must have a name" );
        }
        json.member( "//ccb_lua_widget_when", handler );
    } else if( when.get_type() != sol::type::nil ) {
        throw std::invalid_argument( "widget clause requires a predicate or named callback" );
    }
    write_static_string_or_ids( json, options, "widgets", "widgets" );
    json.end_object();
}
} // namespace

void write_static_widget( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "style", "style" }, { "arrange", "arrange" },
        { "symbols", "symbols" }, { "fill", "fill" }, { "body_graph", "body_graph" },
        { "direction", "direction" }, { "text_align", "text_align" },
        { "label_align", "label_align" }, { "separator", "separator" },
        { "variable", "var" }, { "bodypart", "bodypart" }
    } );
    write_item_fields<int>( json, options, {
        { "width", "width" }, { "height", "height" }, { "padding", "padding" }
    } );
    write_placement_member<bool>( json, options, "pad_labels", "pad_labels" );
    write_item_ids( json, options, {
        { "flags", "flags" }, { "colors", "colors" }, { "bodyparts", "bodyparts" }
    } );
    write_static_string_or_ids( json, options, "widgets", "widgets" );
    if( const auto breaks = options.get<sol::optional<sol::table>>( "breaks" ) ) {
        json.member( "breaks" );
        write_static_values<int>( json, *breaks, "breaks", []( native_flex_writer & out, int value ) {
            out.write( value );
        } );
    }
    write_item_text( json, "label", options.raw_get<sol::object>( "label" ), false );
    write_item_text( json, "string", options.raw_get<sol::object>( "text" ), false );
    const sol::object description = options.raw_get<sol::object>( "description" );
    if( description.is<detail::localized_text>() ) {
        // Native widget descriptions are untranslated source strings.
        json.member( "description", description.as<const detail::localized_text &>().singular );
    } else {
        write_placement_member<std::string>( json, options, "description", "description" );
    }
    if( const auto handler = options.get<sol::optional<std::string>>( "custom_handler" ) ) {
        if( handler->empty() ) {
            throw std::invalid_argument( "widget custom handler must have a name" );
        }
        const auto variable = options.get<sol::optional<std::string>>( "variable" );
        if( variable && *variable != "custom" ) {
            throw std::invalid_argument( "widget custom_handler requires a custom variable" );
        }
        if( !variable ) {
            json.member( "var", "custom" );
        }
        json.member( "//ccb_lua_widget_custom", *handler );
    }
    write_static_catalog_array( json, options, "clauses", "clauses", write_static_widget_clause );
    if( const auto fallback = options.get<sol::optional<sol::table>>( "default_clause" ) ) {
        json.member( "default_clause" );
        write_static_widget_clause( json, *fallback );
    }
    for( const char *operation : {
             "extend", "delete"
         } ) {
        if( const auto edit = options.get<sol::optional<sol::table>>( operation ) ) {
            json.member( operation );
            json.start_object();
            write_static_string_or_ids( json, *edit, "widgets", "widgets" );
            json.end_object();
        }
    }
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
