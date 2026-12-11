#include "domains/systems/output_text.h"
#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

namespace
{
void write_mapgen_glyph_alternatives( native_flex_writer &json, std::string_view member,
                                      const sol::object &value )
{
    if( value.get_type() == sol::type::string ) {
        write_mapgen_value_member( json, member, value );
        return;
    }
    const sol::table choices = value.as<sol::table>();
    const std::size_t count = choices.size();
    if( count == 0 && choices.begin() != choices.end() ) {
        write_mapgen_value_member( json, member, value );
        return;
    }
    json.member( member );
    json.start_array();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::table choice = choices.raw_get<sol::table>( i );
        const sol::object id = choice.raw_get<sol::object>( "id" );
        const auto copies = choice.get<sol::optional<int>>( "copies" );
        if( copies || id.get_type() != sol::type::string ) {
            json.start_array();
            write_mapgen_value( json, id );
            json.write( copies.value_or( 1 ) );
            json.end_array();
        } else {
            write_mapgen_value( json, id );
        }
    }
    json.end_array();
}

void write_mapgen_glyph_mappings( native_flex_writer &json, const sol::table &mappings )
{
    struct mapping_field {
        const char *field;
        const char *native_field;
        placement_writer writer;
    };
    static constexpr mapping_field placements[] = {
        { "item_spawns", "item", write_placement_item },
        { "item_groups", "items", write_placement_item_group },
        { "liquids", "liquids", write_placement_liquid },
        { "fields", "fields", write_placement_field },
        { "npcs", "npcs", write_placement_npc },
        { "toilets", "toilets", write_placement_toilet },
    };
    json.member( "mapping" );
    json.start_object();
    for( const std::string &glyph : sorted_mapgen_glyphs( mappings ) ) {
        const sol::table mapping = mappings.raw_get<sol::table>( glyph );
        json.member( glyph );
        json.start_object();
        for( const char *field : {
                 "terrain", "furniture", "traps"
             } ) {
            const sol::object mapped = mapping.raw_get<sol::object>( field );
            if( mapped.get_type() != sol::type::nil ) {
                write_mapgen_glyph_alternatives( json, field, mapped );
            }
        }
        for( const mapping_field &placement : placements ) {
            if( const auto entry = mapping.get<sol::optional<sol::table>>( placement.field ) ) {
                json.member( placement.native_field );
                write_mapgen_glyph_placement( json, *entry, placement.writer );
            }
        }
        json.end_object();
    }
    json.end_object();
}

void write_mapgen_tile_edits( native_flex_writer &json, const sol::table &edits )
{
    static constexpr std::pair<std::string_view, std::string_view> actions[] = {
        { "terrain", "terrain" }, { "furniture", "furniture" }, { "trap", "trap" },
        { "remove_trap", "trap_remove" }, { "remove_creatures", "creature_remove" },
        { "kill_creatures", "creature_kill" }, { "remove_items", "item_remove" },
        { "remove_fields", "field_remove" }, { "radiation", "radiation" },
        { "bash", "bash" }, { "burn", "burn" }, { "remember_position", "variable" },
    };
    json.member( "set" );
    json.start_array();
    for( std::size_t i = 1, count = edits.size(); i <= count; ++i ) {
        const sol::table edit = edits.raw_get<sol::table>( i );
        const std::string shape = edit.get<std::string>( "shape" );
        if( shape != "point" && shape != "line" && shape != "rectangle" ) {
            throw std::invalid_argument( "mapgen tile edit shape must be point, line or rectangle" );
        }
        const std::string operation = edit.get<std::string>( "operation" );
        const auto action = std::find_if( std::begin( actions ), std::end( actions ),
        [&]( const auto & entry ) {
            return entry.first == operation;
        } );
        if( action == std::end( actions ) ) {
            throw std::invalid_argument( "unknown mapgen tile operation: " + operation );
        }
        if( shape != "point" && ( operation == "bash" || operation == "burn" ||
                                  operation == "remember_position" ) ) {
            throw std::invalid_argument( operation + " requires a point tile edit" );
        }
        json.start_object();
        json.member( shape == "rectangle" ? "square" : shape, action->second );
        for( const char *axis : {
                 "x", "y", "z"
             } ) {
            write_mapgen_range( json, axis, edit.raw_get<sol::object>( axis ) );
        }
        if( shape != "point" ) {
            write_mapgen_range( json, "x2", edit.raw_get<sol::object>( "end_x" ) );
            write_mapgen_range( json, "y2", edit.raw_get<sol::object>( "end_y" ) );
        }
        write_placement_member<std::string>( json, edit, "id", "id" );
        write_mapgen_range( json, "amount", edit.raw_get<sol::object>( "amount" ) );
        write_mapgen_range( json, "repeat", edit.raw_get<sol::object>( "repetitions" ) );
        write_placement_member<int>( json, edit, "one_in", "chance" );
        json.end_object();
    }
    json.end_array();
}

void write_mapgen_terrain_matchers( native_flex_writer &json, const sol::table &matches )
{
    json.start_array();
    const std::size_t count = matches.size();
    for( std::size_t i = 1; i <= count; ++i ) {
        const sol::object value = matches.raw_get<sol::object>( i );
        if( value.get_type() == sol::type::string ) {
            json.write( value.as<std::string>() );
        } else {
            const sol::table matcher = value.as<sol::table>();
            json.start_object();
            json.member( "om_terrain", matcher.get<std::string>( "terrain" ) );
            if( const auto mode = matcher.get<sol::optional<std::string>>( "match" ) ) {
                json.member( "om_terrain_match_type", to_upper_case( *mode ) );
            }
            json.end_object();
        }
    }
    json.end_array();
}

void write_mapgen_nested_placement( native_flex_writer &json, const sol::table &placement )
{
    json.start_object();
    const sol::object id = placement.raw_get<sol::object>( "id" );
    const bool has_id = id.get_type() != sol::type::nil;
    const auto choices = placement.get<sol::optional<sol::table>>( "choices" );
    if( has_id && choices ) {
        throw std::invalid_argument( "nested placement can take an id or a choice list" );
    }
    if( has_id ) {
        json.member( "chunks" );
        json.start_array();
        write_mapgen_value( json, id );
        json.end_array();
    } else if( choices ) {
        write_mapgen_weighted_choices<double>( json, "chunks", *choices );
    }
    if( const auto fallback = placement.get<sol::optional<sol::table>>( "otherwise" ) ) {
        write_mapgen_weighted_choices<double>( json, "else_chunks", *fallback );
    }
    for( const auto &[field, native] : {
             std::pair{ "x", "x" }, std::pair{ "y", "y" }, std::pair{ "z", "z" },
             std::pair{ "repetitions", "repeat" }
         } ) {
        write_mapgen_range( json, native, placement.raw_get<sol::object>( field ) );
    }
    if( const auto neighbors = placement.get<sol::optional<sol::table>>( "neighbors" ) ) {
        json.member( "neighbors" );
        json.start_object();
        for( const auto &[direction, matches] : *neighbors ) {
            const std::string key = direction.as<std::string>();
            if( matches.get_type() == sol::type::string ) {
                json.member( key, matches.as<std::string>() );
            } else {
                json.member( key );
                write_mapgen_terrain_matchers( json, matches.as<sol::table>() );
            }
        }
        json.end_object();
    }
    for( const auto &[field, native] : {
             std::pair{ "joins", "joins" }, std::pair{ "required_flags", "flags" },
             std::pair{ "any_flags", "flags_any" }
         } ) {
        if( const auto directions = placement.get<sol::optional<sol::table>>( field ) ) {
            json.member( native );
            json.start_object();
            for( const auto &[direction, values] : *directions ) {
                const std::string key = direction.as<std::string>();
                if( values.get_type() == sol::type::string ) {
                    json.member( key, values.as<std::string>() );
                } else {
                    json.member( key, bounded_string_array( values.as<sol::table>(), field,
                                                            std::numeric_limits<std::size_t>::max(), "nested mapgen" ) );
                }
            }
            json.end_object();
        }
    }
    if( const auto predecessors = placement.get<sol::optional<sol::table>>( "predecessors" ) ) {
        json.member( "predecessors" );
        write_mapgen_terrain_matchers( json, *predecessors );
    }
    if( const auto levels = placement.get<sol::optional<sol::table>>( "levels" ) ) {
        json.member( "check_z" );
        json.start_array();
        const std::size_t count = levels->size();
        for( std::size_t i = 1; i <= count; ++i ) {
            json.write( levels->raw_get<int>( i ) );
        }
        json.end_array();
    }
    json.end_object();
}

void write_mapgen_parameters( native_flex_writer &json, const sol::table &parameters )
{
    static constexpr std::pair<std::string_view, std::string_view> value_types[] = {
        { "palette", "palette_id" }, { "terrain", "ter_str_id" }, { "furniture", "furn_str_id" },
        { "string", "string" },
        { "nested_mapgen", "nested_mapgen_id" }, { "monster_group", "mongroup_id" }, { "boolean", "bool" },
    };
    static constexpr std::pair<std::string_view, std::string_view> scopes[] = {
        { "overmap_special", "overmap_special" }, { "map_stack", "omt_stack" },
        { "map_tile", "omt" }, { "nested", "nest" },
    };
    const auto native_name = []( const auto & entries, const std::string & name ) {
        const auto entry = std::find_if( std::begin( entries ), std::end( entries ),
        [&]( const auto & candidate ) {
            return candidate.first == name;
        } );
        if( entry == std::end( entries ) ) {
            throw std::invalid_argument( "unknown mapgen parameter type or scope: " + name );
        }
        return entry->second;
    };
    json.member( "parameters" );
    json.start_object();
    for( const auto &[name, value] : parameters ) {
        const sol::table parameter = value.as<sol::table>();
        json.member( name.as<std::string>() );
        json.start_object();
        json.member( "type", native_name( value_types, parameter.get<std::string>( "value_type" ) ) );
        if( const auto scope = parameter.get<sol::optional<std::string>>( "scope" ) ) {
            json.member( "scope", native_name( scopes, *scope ) );
        }
        write_mapgen_value_member( json, "default", parameter.raw_get<sol::object>( "default" ) );
        json.end_object();
    }
    json.end_object();
}

void write_mapgen_palette_fields( native_flex_writer &json, const sol::table &layout,
                                  bool include_positions )
{
    if( const auto parameters = layout.get<sol::optional<sol::table>>( "parameters" ) ) {
        write_mapgen_parameters( json, *parameters );
    }
    if( const auto palettes = layout.get<sol::optional<sol::table>>( "palettes" ) ) {
        const std::size_t count = checked_dense_array_size( *palettes, "mapgen layout palettes",
            std::numeric_limits<std::size_t>::max() );
        json.member( "palettes" );
        json.start_array();
        for( std::size_t i = 1; i <= count; ++i ) {
            write_mapgen_value( json, palettes->raw_get<sol::object>( i ) );
        }
        json.end_array();
    }
    for( const char *field : {
             "terrain", "furniture", "traps"
         } ) {
        if( const auto glyphs = layout.get<sol::optional<sol::table>>( field ) ) {
            json.member( field );
            json.start_object();
            for( const auto &[glyph, value] : *glyphs ) {
                write_mapgen_glyph_alternatives( json, glyph.as<std::string>(), value );
            }
            json.end_object();
        }
    }
    if( const auto mappings = layout.get<sol::optional<sol::table>>( "glyph_mappings" ) ) {
        write_mapgen_glyph_mappings( json, *mappings );
    }
    write_static_mapgen_placements( json, layout, include_positions );
    if( const auto glyphs = layout.get<sol::optional<sol::table>>( "nested_glyphs" ) ) {
        json.member( "nested" );
        json.start_object();
        for( const auto &[glyph, value] : *glyphs ) {
            json.member( glyph.as<std::string>() );
            const sol::table placements = value.as<sol::table>();
            const std::size_t count = placements.size();
            if( count == 0 ) {
                write_mapgen_nested_placement( json, placements );
            } else {
                json.start_array();
                for( std::size_t i = 1; i <= count; ++i ) {
                    write_mapgen_nested_placement( json, placements.raw_get<sol::table>( i ) );
                }
                json.end_array();
            }
        }
        json.end_object();
    }
    if( const auto toilets = layout.get<sol::optional<sol::table>>( "toilets" ) ) {
        if( toilets->size() == 0 ) {
            write_mapgen_glyph_placements( json, "toilets", *toilets, write_placement_toilet );
        } else {
            json.member( "toilets" );
            json.start_object();
            for( const std::string &glyph : bounded_string_array( *toilets, "toilets", 256,
                    "overmap mapgen layout" ) ) {
                json.member( glyph );
                json.start_object();
                json.end_object();
            }
            json.end_object();
        }
    }
}
} // namespace

void write_static_mapgen_layout_fields( native_flex_writer &json, const sol::table &layout,
                                        std::size_t max_rows )
{
    const sol::object fill = layout.raw_get<sol::object>( "fill_terrain" );
    if( fill.get_type() != sol::type::nil ) {
        write_mapgen_value_member( json, "fill_ter", fill );
    }
    if( const auto rows = layout.get<sol::optional<sol::table>>( "rows" ) ) {
        write_bounded_string_array( json, "rows", *rows, "rows", max_rows, "mapgen layout" );
    }
    if( const auto size = layout.get<sol::optional<sol::table>>( "size" ) ) {
        json.member( "mapgensize", std::array<int, 2> { size->get<int>( "width" ),
            size->get<int>( "height" )
                                                      } );
    }
    const auto layout_flags = layout.get<sol::optional<sol::table>>( "flags" );
    const bool erase = layout.get_or( "erase_before_terrain", false );
    if( layout_flags || erase ) {
        std::vector<std::string> flags = layout_flags ?
                                         bounded_string_array( *layout_flags, "flags", std::numeric_limits<std::size_t>::max(),
                                             "mapgen layout" ) : std::vector<std::string> {};
        if( erase &&
            std::find( flags.begin(), flags.end(), "ERASE_ALL_BEFORE_PLACING_TERRAIN" ) == flags.end() ) {
            flags.emplace_back( "ERASE_ALL_BEFORE_PLACING_TERRAIN" );
        }
        json.member( "flags", flags );
    }
    write_mapgen_range( json, "rotation", layout.raw_get<sol::object>( "rotation" ) );
    for( const char *field : {
             "predecessor_mapgen", "fallback_predecessor_mapgen"
         } ) {
        if( const auto predecessor = layout.get<sol::optional<std::string>>( field ) ) {
            json.member( field, *predecessor );
        }
    }
    write_mapgen_palette_fields( json, layout, true );
    if( const auto edits = layout.get<sol::optional<sol::table>>( "tile_edits" ) ) {
        write_mapgen_tile_edits( json, *edits );
    }
    if( const auto placements = layout.get<sol::optional<sol::table>>( "nested" ) ) {
        const std::size_t count = placements->size();
        json.member( "place_nested" );
        json.start_array();
        for( std::size_t i = 1; i <= count; ++i ) {
            write_mapgen_nested_placement( json, placements->raw_get<sol::table>( i ) );
        }
        json.end_array();
    }
}

namespace
{
void write_static_mapgen_layout( native_flex_writer &json, const sol::table &layout,
                                 std::size_t max_rows )
{
    json.member( "object" );
    json.start_object();
    write_static_mapgen_layout_fields( json, layout, max_rows );
    json.end_object();
}
} // namespace

void write_overmap_mapgens( native_flex_writer &json, const char *key, const sol::table &variants )
{
    json.member( key );
    json.start_array();
    for( std::size_t i = 1; i <= variants.size(); ++i ) {
        const sol::table mapgen = variants.get<sol::table>( i );
        const auto builtin = mapgen.get<sol::optional<std::string>>( "builtin" );
        const auto layout = mapgen.get<sol::optional<sol::table>>( "layout" );
        if( static_cast<bool>( builtin ) == static_cast<bool>( layout ) ) {
            throw std::runtime_error( "overmap mapgen requires either a builtin or a layout" );
        }
        json.start_object();
        if( const auto weight = mapgen.get<sol::optional<int>>( "weight" ) ) {
            json.member( "weight", *weight );
        }
        if( builtin ) {
            json.member( "builtin", *builtin );
        } else {
            write_static_mapgen_layout( json, *layout, 24 );
        }
        json.end_object();
    }
    json.end_array();
}

namespace
{
void write_static_mapgen_targets( native_flex_writer &json, const sol::object &id )
{
    if( id.get_type() != sol::type::table ) {
        json.member( "om_terrain", id.as<std::string>() );
        return;
    }
    const sol::table targets = id.as<sol::table>();
    const std::size_t limit = std::numeric_limits<std::size_t>::max();
    if( targets.raw_get<sol::object>( 1 ).get_type() != sol::type::table ) {
        write_bounded_string_array( json, "om_terrain", targets, "id", limit, "overmap mapgen" );
        return;
    }
    std::vector<std::vector<std::string>> grid;
    const std::size_t rows = targets.size();
    grid.reserve( rows );
    for( std::size_t i = 1; i <= rows; ++i ) {
        grid.push_back( bounded_string_array( targets.raw_get<sol::table>( i ), "id row", limit,
                                              "overmap mapgen" ) );
    }
    json.member( "om_terrain", grid );
}
} // namespace

void load_static_mapgen( const sol::table &options )
{
    const std::string kind = options.get<std::string>( "kind" );
    const sol::object id = options.raw_get<sol::object>( "id" );
    native_flex_writer json;
    json.start_object();
    if( kind == "overmap" ) {
        write_static_mapgen_targets( json, id );
    } else if( kind == "nested" ) {
        json.member( "nested_mapgen_id", id.as<std::string>() );
    } else if( kind == "update" ) {
        json.member( "update_mapgen_id", id.as<std::string>() );
    } else {
        throw std::runtime_error( "mapgen kind must be overmap, nested or update" );
    }
    const sol::object weight = options.raw_get<sol::object>( "weight" );
    if( weight.get_type() == sol::type::number ) {
        json.member( "weight", weight.as<int>() );
    } else if( weight.get_type() == sol::type::table ) {
        const sol::table dynamic_weight = weight.as<sol::table>();
        json.member( "weight" );
        json.start_object();
        json.member( "global_val", dynamic_weight.get<std::string>( "global" ) );
        write_placement_member<double>( json, dynamic_weight, "fallback", "default" );
        json.end_object();
    } else if( weight.get_type() != sol::type::nil ) {
        throw std::invalid_argument( "mapgen weight must be an integer or global weight specification" );
    }
    write_static_mapgen_layout( json, options.get<sol::table>( "layout" ),
                                std::numeric_limits<std::size_t>::max() );
    json.end_object();
    emit_static_fb_record( static_fb_loader::mapgen, json.finish_bytes(), std::string() );
}

void load_static_mapgen_palette( const sol::table &options, const std::string &source )
{
    native_flex_writer json;
    json.start_object();
    json.member( "id", options.get<std::string>( "id" ) );
    write_placement_member<bool>( json, options, "extend", "extending" );
    write_mapgen_palette_fields( json, options.get<sol::table>( "layout" ), false );
    json.end_object();
    emit_static_fb_record( static_fb_loader::mapgen_palette, json.finish_bytes(), source );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
