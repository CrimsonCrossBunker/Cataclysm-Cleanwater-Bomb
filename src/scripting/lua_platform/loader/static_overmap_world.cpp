#include "scripting/lua_platform/loader/static_writers.h"

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/generic_factory.h"
#include "domains/systems/mod_tracker.h"
#include "scripting/lua_platform/loader/static_dialogue_types.h"
#include "domains/combat/weakpoint.h"

namespace cata::lua_platform::loader_detail
{

void load_static_overmap_terrain( const sol::table &options, const std::string &source,
                                  bool patch )
{
    const std::string_view context = "overmap terrain";
    const sol::object id = options.raw_get<sol::object>( patch ? "ids" : "id" );
    const auto abstract = options.get<sol::optional<std::string>>( "abstract" );
    const auto parent = options.get<sol::optional<std::string>>( "copy_from" );
    const bool has_id = id.valid() && id.get_type() != sol::type::nil;
    if( has_id == static_cast<bool>( abstract ) ||
        ( patch && ( abstract || !parent || parent->empty() ) ) ) {
        throw std::runtime_error( patch ? "overmap terrain patch requires ids and a parent" :
                                  "overmap terrain requires exactly one of id or abstract" );
    }

    native_flex_writer json;
    json.start_object();
    json.member( "type", "overmap_terrain" );
    if( abstract ) {
        json.member( "abstract", *abstract );
    } else if( !patch && id.get_type() == sol::type::string ) {
        json.member( "id", id.as<std::string>() );
    } else {
        const auto ids = bounded_string_array( id.as<sol::table>(), "ids", 4096, context );
        if( ids.empty() ) {
            throw std::runtime_error( "overmap terrain ids cannot be empty" );
        }
        json.member( "id", ids );
    }
    if( parent ) {
        json.member( "copy-from", *parent );
    }
    if( const auto on_entry = options.get<sol::optional<std::string>>( "on_entry" ) ) {
        json.member( "__ccb_on_entry", *on_entry );
    }
    write_static_singular_text( json, "name", options.raw_get<sol::object>( "name" ),
                                "overmap terrain name" );
    for( const auto &[key, native_key] : {
             std::pair{ "symbol", "sym" }, std::pair{ "color", "color" },
             std::pair{ "see_cost", "see_cost" }, std::pair{ "vision_levels", "vision_levels" },
             std::pair{ "uniform_terrain", "uniform_terrain" }, std::pair{ "extras", "extras" },
             std::pair{ "travel_cost", "travel_cost_type" }, std::pair{ "land_use_code", "land_use_code" },
             std::pair{ "connect_group", "connect_group" }
         } ) {
        if( const auto value = options.get<sol::optional<std::string>>( key ) ) {
            json.member( native_key, *value );
        }
    }
    const sol::object looks_like = options.raw_get<sol::object>( "looks_like" );
    if( looks_like.get_type() == sol::type::table ) {
        json.member( "looks_like", bounded_string_array( looks_like.as<sol::table>(),
                "looks_like", 256, context ) );
    } else if( looks_like.valid() && looks_like.get_type() != sol::type::nil ) {
        json.member( "looks_like", looks_like.as<std::string>() );
    }
    if( const auto density = options.get<sol::optional<int>>( "monster_density" ) ) {
        json.member( "mondensity", *density );
    }
    for( const char *key : {
             "flags", "post_process_generators"
         } ) {
        if( const auto values = options.get<sol::optional<sol::table>>( key ) ) {
            json.member( key, bounded_string_array( *values, key, 256, context ) );
        }
    }
    for( const char *operation : {
             "extend", "delete"
         } ) {
        if( const auto changes = options.get<sol::optional<sol::table>>( operation ) ) {
            json.member( operation );
            json.start_object();
            for( const char *key : {
                     "flags", "post_process_generators"
                 } ) {
                if( const auto values = changes->get<sol::optional<sol::table>>( key ) ) {
                    json.member( key, bounded_string_array( *values, key, 256, context ) );
                }
            }
            json.end_object();
        }
    }
    if( const auto spawns = options.get<sol::optional<sol::table>>( "spawns" ) ) {
        json.member( "spawns" );
        json.start_object();
        if( const auto group = spawns->get<sol::optional<std::string>>( "group" ) ) {
            json.member( "group", *group );
        }
        if( const auto population = spawns->get<sol::optional<sol::table>>( "population" ) ) {
            if( population->size() != 2 ) {
                throw std::runtime_error( "overmap terrain spawn population requires {minimum, maximum}" );
            }
            json.member( "population", std::array<int, 2> { population->get<int>( 1 ),
                    population->get<int>( 2 )
                                                          } );
        }
        if( const auto chance = spawns->get<sol::optional<int>>( "chance" ) ) {
            json.member( "chance", *chance );
        }
        json.end_object();
    }
    if( const auto mapgen = options.get<sol::optional<sol::table>>( "mapgen" ) ) {
        write_overmap_mapgens( json, "mapgen", *mapgen );
    }
    if( const auto directional = options.get<sol::optional<sol::table>>( "directional_mapgen" ) ) {
        for( const auto &[shape, native_key] : {
                 std::pair{ "straight", "mapgen_straight" }, std::pair{ "curved", "mapgen_curved" },
                 std::pair{ "end_cap", "mapgen_end" }, std::pair{ "tee", "mapgen_tee" },
                 std::pair{ "four_way", "mapgen_four_way" }
             } ) {
            if( const auto mapgen = directional->get<sol::optional<sol::table>>( shape ) ) {
                write_overmap_mapgens( json, native_key, *mapgen );
            }
        }
    }
    json.end_object();

    // The native loader preserves inheritance, deferred parents and mapgen registration order.
    emit_static_fb_record( static_fb_loader::overmap_terrain, json.finish_bytes(), source );
}
void write_static_trait_group_entry( native_flex_writer &json, const sol::table &entry )
{
    json.start_object();
    write_item_fields<std::string>( json, entry, {
        { "trait", "trait" }, { "group", "group" }, { "variant", "variant" }
    } );
    write_placement_member<int>( json, entry, "weight", "prob" );
    for( const char *kind : {
             "collection", "distribution"
         } ) {
        write_static_catalog_array( json, entry, kind, kind, write_static_trait_group_entry );
    }
    json.end_object();
}

void write_static_trait_group( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    const std::string kind = options.get<std::string>( "kind" );
    if( kind != "collection" && kind != "distribution" ) {
        throw std::invalid_argument( "trait group kind must be collection or distribution" );
    }
    json.member( "subtype", kind );
    write_static_catalog_array( json, options, "entries", "traits", write_static_trait_group_entry );
}

namespace
{
template<typename Number>
void write_static_weakpoint_range( native_flex_writer &json, const sol::table &options,
                                   const char *field,
                                   const char *native, bool duration = false )
{
    const sol::object range = options.raw_get<sol::object>( field );
    if( range.get_type() == sol::type::nil ) {
        return;
    }
    const auto write_endpoint = [&]( const sol::object & value ) {
        if( duration && value.get_type() == sol::type::string ) {
            json.write( value.as<std::string>() );
        } else {
            json.write( value.as<Number>() );
        }
    };
    json.member( native );
    if( range.get_type() == sol::type::table ) {
        const sol::table endpoints = range.as<sol::table>();
        if( checked_dense_array_size( endpoints, field, 2 ) != 2 ) {
            throw std::invalid_argument( std::string( field ) + " requires two endpoints" );
        }
        json.start_array();
        write_endpoint( endpoints.raw_get<sol::object>( 1 ) );
        write_endpoint( endpoints.raw_get<sol::object>( 2 ) );
        json.end_array();
    } else {
        write_endpoint( range );
    }
}

void write_static_weakpoint_effect( native_flex_writer &json, const sol::table &entry )
{
    json.start_object();
    write_placement_member<std::string>( json, entry, "effect", "effect" );
    write_placement_member<double>( json, entry, "chance", "chance" );
    write_placement_member<bool>( json, entry, "permanent", "permanent" );
    write_item_text( json, "message", entry.raw_get<sol::object>( "message" ), false );
    write_static_weakpoint_range<int>( json, entry, "duration", "duration", true );
    write_static_weakpoint_range<int>( json, entry, "intensity", "intensity" );
    write_static_weakpoint_range<double>( json, entry, "damage_percent", "damage_required" );
    write_static_weakpoint_range<int>( json, entry, "death_chance", "instant_death_chance" );
    json.end_object();
}

void write_weakpoint_members( native_flex_writer &json, const sol::table &entry )
{
    json.member( "id", entry.get<std::string>( "id" ) );
    write_item_text( json, "name", entry.raw_get<sol::object>( "name" ), false );
    write_placement_member<double>( json, entry, "coverage", "coverage" );
    write_item_fields<bool>( json, entry, { { "good", "is_good" }, { "head", "is_head" } } );
    for( const auto &[field, native] : {
    item_field{ "armor_multiplier", "armor_mult" }, { "armor_penalty", "armor_penalty" },
{ "damage_multiplier", "damage_mult" }, { "critical_multiplier", "crit_mult" },
{ "attack_coverage", "coverage_mult" }, { "difficulty", "difficulty" }
     } ) {
        if( const auto values = entry.get<sol::optional<sol::table>>( field ) ) {
            write_item_keyed_values<double>( json, native, *values );
        }
    }
    write_static_catalog_array( json, entry, "effects", "effects", write_static_weakpoint_effect );
}
} // namespace

void write_inline_monster_weakpoints( native_flex_writer &json, const sol::table &options )
{
    write_static_catalog_array( json, options, "weakpoints", "weakpoints",
    []( native_flex_writer & out, const sol::table & entry ) {
        out.start_object();
        write_weakpoint_members( out, entry );
        write_placement_member<std::string>( out, entry, "target_effect",
                                             "//ccb_lua_weakpoint_target_effect" );
        out.end_object();
    } );
}

namespace
{
weakpoint read_static_weakpoint( const sol::table &entry, const std::string &source,
                                 const std::string &set_id )
{
    native_flex_writer json;
    json.start_object();
    write_weakpoint_members( json, entry );
    json.end_object();
    weakpoint point;
    point.load( json.finish().get_object() );
    if( const auto predicate = entry.get<sol::optional<static_dialogue_predicate>>( "when" ) ) {
        point.condition = predicate->test;
        point.has_condition = true;
    }
    if( const auto effects = entry.get<sol::optional<sol::table>>( "effects" ) ) {
        for( std::size_t i = 0; i < point.effects.size(); ++i ) {
            const sol::table options = effects->raw_get<sol::table>( i + 1 );
            if( const auto handler = options.get<sol::optional<std::string>>( "on_hit" ) ) {
                if( handler->empty() ) {
                    throw std::invalid_argument( "weakpoint on_hit requires a named runtime handler" );
                }
                weakpoint_effect &effect = point.effects[i];
                effect.lua_platform_set_id = set_id;
                effect.lua_platform_weakpoint_id = point.id;
                effect.lua_platform_mod = source;
                effect.lua_platform_handler = *handler;
            }
        }
    }
    return point;
}
} // namespace

void load_static_weakpoint_set( const sol::table &options, const std::string &source )
{
    weakpoints definition;
    definition.id = weakpoints_id( options.get<std::string>( "id" ) );
    mod_tracker::assign_src( definition, source );
    const sol::table entries = options.get<sol::table>( "points" );
    const std::size_t count = checked_dense_array_size( entries, "weakpoints",
        std::numeric_limits<std::size_t>::max() );
    for( std::size_t index = 1; index <= count; ++index ) {
        definition.add_point( read_static_weakpoint( entries.raw_get<sol::table>( index ), source,
            definition.id.str() ) );
    }
    definition.sort_by_coverage();
    detail::weakpoint_set_registry().insert( definition );
}

namespace
{
void write_static_monster_faction_relations( native_flex_writer &json, const sol::table &options )
{
    for( const char *kind : {
             "by_mood", "neutral", "friendly", "hate"
         } ) {
        const sol::object relation = options.raw_get<sol::object>( kind );
        if( relation.get_type() == sol::type::string ) {
            json.member( kind, relation.as<std::string>() );
        } else {
            write_item_ids( json, options, { { kind, kind } } );
        }
    }
}
} // namespace

void write_static_monster_faction( native_flex_writer &json, const sol::table &options )
{
    json.member( "name", options.get<std::string>( "id" ) );
    write_placement_member<std::string>( json, options, "base", "base_faction" );
    write_placement_member<std::string>( json, options, "copy_from", "copy-from" );
    write_static_monster_faction_relations( json, options );
    for( const char *operation : {
             "extend", "delete"
         } ) {
        if( const auto relations = options.get<sol::optional<sol::table>>( operation ) ) {
            json.member( operation );
            json.start_object();
            write_static_monster_faction_relations( json, *relations );
            json.end_object();
        }
    }
}
namespace
{
void write_static_overmap_tile( native_flex_writer &json, const sol::table &tile )
{
    json.start_object();
    write_static_int_triplet( json, tile, "point" );
    write_item_fields<std::string>( json, tile, {
        { "terrain", "overmap" }, { "camp", "camp" }, { "camp_name", "camp_name" }
    } );
    write_item_ids( json, tile, { { "locations", "locations" }, { "flags", "flags" } } );
    json.end_object();
}

void write_static_overmap_connection( native_flex_writer &json, const sol::table &connection )
{
    json.start_object();
    write_static_int_triplet( json, connection, "point" );
    write_static_int_triplet( json, connection, "from" );
    write_item_fields<std::string>( json, connection, {
        { "terrain", "terrain" }, { "connection", "connection" }
    } );
    write_placement_member<bool>( json, connection, "existing", "existing" );
    json.end_object();
}
} // namespace

void write_static_fixed_overmap_layout( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_ids( json, options, { { "locations", "locations" }, { "flags", "flags" } } );
    write_placement_member<bool>( json, options, "rotate", "rotate" );
    write_mapgen_range( json, "city_sizes", options.raw_get<sol::object>( "city_sizes" ) );
    write_static_catalog_array( json, options, "tiles", "overmaps", write_static_overmap_tile );
    write_static_catalog_array( json, options, "connections", "connections",
                                write_static_overmap_connection );
    if( const auto spawns = options.get<sol::optional<sol::table>>( "spawns" ) ) {
        json.member( "spawns" );
        json.start_object();
        json.member( "group", spawns->get<std::string>( "group" ) );
        write_mapgen_range( json, "population", spawns->raw_get<sol::object>( "population" ) );
        write_mapgen_range( json, "radius", spawns->raw_get<sol::object>( "radius" ) );
        json.end_object();
    }
}

void write_static_fixed_overmap_special( native_flex_writer &json, const sol::table &options )
{
    write_static_fixed_overmap_layout( json, options );
    write_mapgen_range( json, "occurrences", options.raw_get<sol::object>( "occurrences" ) );
    write_mapgen_range( json, "city_distance", options.raw_get<sol::object>( "city_distance" ) );
    write_placement_member<int>( json, options, "priority", "priority" );
}

namespace
{
void write_static_mutable_overmap_join_entry( native_flex_writer &json, const sol::object &entry )
{
    if( entry.get_type() == sol::type::string ) {
        json.write( entry.as<std::string>() );
        return;
    }
    const sol::table join = entry.as<sol::table>();
    json.start_object();
    json.member( "id", join.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, join, { { "opposite", "opposite" } } );
    write_item_ids( json, join, { { "into_locations", "into_locations" } } );
    json.end_object();
}

void write_static_mutable_terrain_join( native_flex_writer &json, const char *dir,
                                        const sol::object &entry )
{
    if( entry.get_type() == sol::type::nil ) {
        return;
    }
    if( entry.get_type() == sol::type::string ) {
        json.member( dir, entry.as<std::string>() );
        return;
    }
    const sol::table join = entry.as<sol::table>();
    json.member( dir );
    json.start_object();
    json.member( "id", join.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, join, { { "type", "type" } } );
    write_item_ids( json, join, { { "alternatives", "alternatives" } } );
    json.end_object();
}

void write_static_mutable_phase_max( native_flex_writer &json, const sol::object &value )
{
    if( value.get_type() == sol::type::nil ) {
        return;
    }
    if( value.get_type() == sol::type::number ) {
        json.member( "max", value.as<int>() );
        return;
    }
    const sol::table dist = value.as<sol::table>();
    const sol::object poisson = dist.raw_get<sol::object>( "poisson" );
    const sol::object binomial = dist.raw_get<sol::object>( "binomial" );
    const sol::object bounds = dist.raw_get<sol::object>( "bounds" );
    if( poisson.get_type() == sol::type::nil && binomial.get_type() == sol::type::nil &&
        bounds.get_type() == sol::type::nil ) {
        // 2-element uniform array { lo, hi }
        write_mapgen_range( json, "max", value );
        return;
    }
    json.member( "max" );
    json.start_object();
    if( poisson.get_type() != sol::type::nil ) {
        json.member( "poisson", poisson.as<double>() );
    }
    if( binomial.get_type() == sol::type::table ) {
        const sol::table pair = binomial.as<sol::table>();
        if( checked_dense_array_size( pair, "binomial", 2 ) != 2 ) {
            throw std::invalid_argument( "mutable overmap phase max.binomial requires { n, p }" );
        }
        json.member( "binomial" );
        json.start_array();
        json.write( pair.raw_get<int>( 1 ) );
        json.write( pair.raw_get<double>( 2 ) );
        json.end_array();
    }
    write_mapgen_range( json, "bounds", bounds );
    json.end_object();
}
} // namespace

void write_static_mutable_overmap_special( native_flex_writer &json, const sol::table &options )
{
    json.member( "subtype", "mutable" );
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "root", "root" }
    } );
    write_item_ids( json, options, { { "locations", "locations" }, { "flags", "flags" } } );
    write_mapgen_range( json, "occurrences", options.raw_get<sol::object>( "occurrences" ) );
    write_mapgen_range( json, "city_sizes", options.raw_get<sol::object>( "city_sizes" ) );
    write_mapgen_range( json, "city_distance", options.raw_get<sol::object>( "city_distance" ) );
    write_placement_member<int>( json, options, "priority", "priority" );
    if( const auto spawns = options.get<sol::optional<sol::table>>( "spawns" ) ) {
        json.member( "spawns" );
        json.start_object();
        json.member( "group", spawns->get<std::string>( "group" ) );
        write_mapgen_range( json, "population", spawns->raw_get<sol::object>( "population" ) );
        write_mapgen_range( json, "radius", spawns->raw_get<sol::object>( "radius" ) );
        json.end_object();
    }
    if( const auto checks = options.get<sol::optional<sol::table>>( "check_for_locations" ) ) {
        json.member( "check_for_locations" );
        write_static_values<sol::table>( json, *checks, "check_for_locations",
        []( native_flex_writer & out, const sol::table & entry ) {
            out.start_array();
            const sol::table point = entry.get<sol::table>( "point" );
            if( checked_dense_array_size( point, "point", 3 ) != 3 ) {
                throw std::invalid_argument( "check_for_locations point requires three integers" );
            }
            out.start_array();
            for( int i = 1; i <= 3; ++i ) {
                out.write( point.raw_get<int>( i ) );
            }
            out.end_array();
            out.write( bounded_string_array( entry.get<sol::table>( "locations" ),
                                             "locations", std::numeric_limits<std::size_t>::max(),
                                             "check_for_locations" ) );
            out.end_array();
        } );
    }
    write_static_catalog_array( json, options, "check_for_locations_area",
                                "check_for_locations_area",
    []( native_flex_writer & out, const sol::table & area ) {
        out.start_object();
        write_static_int_triplet( out, area, "from" );
        write_static_int_triplet( out, area, "to" );
        const auto locs = area.get<sol::optional<sol::table>>( "locations" );
        const auto legacy_type = area.get<sol::optional<sol::table>>( "type" );
        if( !locs && !legacy_type ) {
            throw std::invalid_argument( "check_for_locations_area requires locations" );
        }
        const sol::table &targets = locs ? *locs : *legacy_type;
        out.member( "type", bounded_string_array( targets, "locations",
                std::numeric_limits<std::size_t>::max(), "check_for_locations_area" ) );
        out.end_object();
    } );
    if( const auto joins = options.get<sol::optional<sol::table>>( "joins" ) ) {
        json.member( "joins" );
        write_static_values<sol::object>( json, *joins, "joins",
                                          write_static_mutable_overmap_join_entry );
    }
    if( const auto overmaps = options.get<sol::optional<sol::table>>( "overmaps" ) ) {
        std::map<std::string, sol::table> ordered;
        for( const auto &[key, value] : *overmaps ) {
            ordered.emplace( key.as<std::string>(), value.as<sol::table>() );
        }
        json.member( "overmaps" );
        json.start_object();
        for( const auto &[name, tile] : ordered ) {
            json.member( name );
            json.start_object();
            write_item_fields<std::string>( json, tile, {
                { "overmap", "overmap" }, { "camp", "camp" }, { "camp_name", "camp_name" }
            } );
            write_item_ids( json, tile, { { "locations", "locations" } } );
            for( const char *dir : {
                     "north", "south", "east", "west", "above", "below"
                 } ) {
                write_static_mutable_terrain_join( json, dir, tile.raw_get<sol::object>( dir ) );
            }
            if( const auto conns = tile.get<sol::optional<sol::table>>( "connections" ) ) {
                std::map<std::string, sol::table> ordered_conns;
                for( const auto &[ckey, cval] : *conns ) {
                    ordered_conns.emplace( ckey.as<std::string>(), cval.as<sol::table>() );
                }
                json.member( "connections" );
                json.start_object();
                for( const auto &[dir, conn] : ordered_conns ) {
                    json.member( dir );
                    write_static_overmap_connection( json, conn );
                }
                json.end_object();
            }
            json.end_object();
        }
        json.end_object();
    }
    if( const auto phases = options.get<sol::optional<sol::table>>( "phases" ) ) {
        json.member( "phases" );
        write_static_values<sol::table>( json, *phases, "phases",
        []( native_flex_writer & out, const sol::table & phase ) {
            write_static_values<sol::table>( out, phase, "phase",
            []( native_flex_writer & rule_out, const sol::table & rule ) {
                rule_out.start_object();
                write_item_fields<std::string>( rule_out, rule, {
                    { "name", "name" }, { "overmap", "overmap" }
                } );
                write_static_catalog_array( rule_out, rule, "chunk", "chunk",
                []( native_flex_writer & chunk_out, const sol::table & piece ) {
                    chunk_out.start_object();
                    chunk_out.member( "overmap", piece.get<std::string>( "overmap" ) );
                    write_static_int_triplet( chunk_out, piece, "pos" );
                    write_item_fields<std::string>( chunk_out, piece, { { "rot", "rot" } } );
                    chunk_out.end_object();
                } );
                write_placement_member<int>( rule_out, rule, "weight", "weight" );
                write_static_mutable_phase_max( rule_out, rule.raw_get<sol::object>( "max" ) );
                rule_out.end_object();
            } );
        } );
    }
}

void write_static_external_option( native_flex_writer &json, const sol::table &options )
{
    json.member( "name", options.get<std::string>( "id" ) );
    const std::string kind = options.get<std::string>( "kind" );
    json.member( "stype", kind );
    if( kind == "int" ) {
        json.member( "value", options.get<int>( "value" ) );
    } else if( kind == "float" ) {
        json.member( "value", options.get<double>( "value" ) );
    } else if( kind == "bool" ) {
        json.member( "value", options.get<bool>( "value" ) );
    } else if( kind == "string" || kind == "string_input" ) {
        json.member( "value", options.get<std::string>( "value" ) );
    } else {
        throw std::runtime_error( "Unknown external option kind: " + kind );
    }
}
namespace
{
void write_modifier_operation( native_flex_writer &json, const char *field,
                               const std::string &operation )
{
    if( operation == "multiply" ) {
        json.member( field, "MULT" );
    } else if( operation == "add" ) {
        json.member( field, "ADD" );
    } else if( operation == "none" ) {
        json.member( field, "" );
    } else {
        throw std::invalid_argument( "modifier operation must be add, multiply or none" );
    }
}
} // namespace

void write_static_character_modifier( native_flex_writer &json, const sol::table &options )
{
    json.member( "id", options.get<std::string>( "id" ) );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_modifier_operation( json, "mod_type", options.get<std::string>( "operation" ) );
    json.member( "value" );
    json.start_object();
    if( const auto builtin = options.get<sol::optional<std::string>>( "builtin" ) ) {
        json.member( "builtin", *builtin );
    } else {
        const sol::object scores = options.raw_get<sol::object>( "scores" );
        if( scores.get_type() == sol::type::string ) {
            json.member( "limb_score", scores.as<std::string>() );
        } else {
            write_static_weighted_ids<double>( json, "limb_score", scores.as<sol::table>() );
        }
        if( const auto combine = options.get<sol::optional<std::string>>( "combine" ) ) {
            write_modifier_operation( json, "limb_score_op", *combine );
        }
        write_placement_member<std::string>( json, options, "limb_type", "limb_type" );
        write_item_fields<bool>( json, options, {
            { "override_encumbrance", "override_encumb" }, { "override_wounds", "override_wounds" }
        } );
        write_item_fields<double>( json, options, {
            { "numerator", "nominator" }, { "denominator", "denominator" }, { "subtract", "subtract" }
        } );
        for( const char *bound : {
                 "min", "max"
             } ) {
            const sol::object value = options.raw_get<sol::object>( bound );
            if( value.get_type() == sol::type::string ) {
                json.member( bound, value.as<std::string>() );
            } else if( value.get_type() != sol::type::nil ) {
                json.member( bound, value.as<double>() );
            }
        }
    }
    json.end_object();
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
