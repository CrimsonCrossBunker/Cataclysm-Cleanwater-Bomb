#include "domains/worldgen/omdata.h" // IWYU pragma: associated
#include "domains/worldgen/overmap.h" // IWYU pragma: associated
#include "domains/worldgen/overmap_terrain_split_internal.h"

#include "domains/systems/color.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/point.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <cstring>
#include <optional>
#include <ostream>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/generic_factory.h"
#include "domains/worldgen/mapgen.h"
#include "domains/systems/output_text.h"
#include "domains/systems/string_formatter.h"

class pp_generator;

static const oter_str_id oter_road_nesw_manhole( "road_nesw_manhole" );

static const oter_vision_id oter_vision_default( "default" );

static const string_id<map_data_summary> map_data_summary_empty_omt( "empty_omt" );
static const string_id<map_data_summary> map_data_summary_full_omt( "full_omt" );
static const string_id<map_data_summary>
map_data_summary_scattered_obstacles_omt( "scattered_obstacles_omt" );


/*
 * load mapgen functions from an overmap_terrain json entry
 * suffix is for roads/subways/etc which have "_straight", "_curved", "_tee", "_four_way" function mappings
 */
static void load_overmap_terrain_mapgens( const JsonObject &jo, const std::string &id_base,
        const std::string &suffix = "" )
{
    const std::string fmapkey( id_base + suffix );
    const std::string jsonkey( "mapgen" + suffix );
    register_mapgen_function( fmapkey );
    if( jo.has_array( jsonkey ) ) {
        for( JsonObject jio : jo.get_array( jsonkey ) ) {
            // NOLINTNEXTLINE(cata-use-named-point-constants)
            load_and_add_mapgen_function( jio, fmapkey, point_rel_omt::zero, point_rel_omt( 1, 1 ) );
        }
    }
}

std::string oter_type_t::get_symbol() const
{
    return utf32_to_utf8( symbol );
}

double oter_type_t::see_cost_value( oter_type_t::see_costs cost )
{
    switch( cost ) {
        // *INDENT-OFF*
        case oter_type_t::see_costs::all_clear:
        case oter_type_t::see_costs::none: return 0;
        case oter_type_t::see_costs::low: return 1;
        case oter_type_t::see_costs::medium: return 2;
        case oter_type_t::see_costs::spaced_high: return 4;
        case oter_type_t::see_costs::high: return 5;
        case oter_type_t::see_costs::full_high: return 10;
        case oter_type_t::see_costs::opaque: return 999;
        default: break;
        // *INDENT-ON*
    }
    return 0;
}

static string_id<map_data_summary> map_data_for_travel_cost( oter_travel_cost_type type,
        const JsonObject &/*jo*/ )
{
    // With no specific override, set based on travel_cost_type if present.
    switch( type ) {
        case oter_travel_cost_type::impassable:
        // Revisit water and air?
        case oter_travel_cost_type::water:
        case oter_travel_cost_type::air:
            return map_data_summary_full_omt;
        case oter_travel_cost_type::road:
        case oter_travel_cost_type::field:
        case oter_travel_cost_type::dirt_road:
            return map_data_summary_empty_omt;
        case oter_travel_cost_type::crop_field:
        case oter_travel_cost_type::trail:
        case oter_travel_cost_type::forest:
        case oter_travel_cost_type::shore:
        case oter_travel_cost_type::swamp:
            return map_data_summary_scattered_obstacles_omt;
        case oter_travel_cost_type::other:
        default:
            // Should not reach, throw an error.
            //jo.throw_error( string_format( "No inferred or explicit default_map_data for %s", id.str() ) );
            break;
    }
    // Terrible hack, just mark it impssable?
    // There seem to be something like 2,500 entries that need to be annotted for this to work.
    return map_data_summary_full_omt;
}

void oter_type_t::load( const JsonObject &jo, const std::string_view src )
{
    optional( jo, was_loaded, "sym", symbol, unicode_codepoint_from_symbol_reader, NULL_UNICODE );

    optional( jo, was_loaded, "name", name );
    // For some reason an enum can be read as a number??
    if( jo.has_number( "see_cost" ) ) {
        jo.throw_error( string_format( "In %s: See cost uses invalid number format", id.str() ) );
    }
    mandatory( jo, was_loaded, "see_cost", see_cost );
    optional( jo, was_loaded, "extras", extras, "none" );
    optional( jo, was_loaded, "mondensity", mondensity, 0 );
    optional( jo, was_loaded, "entry_eoc", entry_EOC );
    optional( jo, was_loaded, "exit_eoc", exit_EOC );
    // The ordered Lua loader carries this through deferred native inheritance.
    if( jo.has_member( "__ccb_on_entry" ) ) {
        const std::string handler = jo.get_string( "__ccb_on_entry" );
        entry_EOC = effect_on_condition_id::NULL_ID();
        if( handler.empty() ) {
            lua_entry_handler.reset();
        } else {
            lua_entry_handler = oter_lua_handler{ std::string( src ), handler };
        }
    } else if( jo.has_member( "entry_eoc" ) ) {
        lua_entry_handler.reset();
    }
    optional( jo, was_loaded, "spawns", static_spawns );
    optional( jo, was_loaded, "color", color, nc_color_reader{} );
    optional( jo, was_loaded, "land_use_code", land_use_code, overmap_land_use_code_id::NULL_ID() );

    if( jo.has_member( "looks_like" ) ) {
        if( jo.has_array( "looks_like" ) ) {
            mandatory( jo, was_loaded, "looks_like", looks_like );
        } else {
            std::string one_look;
            mandatory( jo, was_loaded, "looks_like", one_look );
            looks_like = { one_look };
        }
    } else if( jo.has_member( "copy-from" ) ) {
        looks_like.insert( looks_like.begin(), jo.get_string( "copy-from" ) );
    }

    const auto flag_reader = typed_flag_reader<oter_flags>( "overmap terrain flag" );
    optional( jo, was_loaded, "flags", flags, flag_reader );

    optional( jo, was_loaded, "connect_group", connect_group, string_reader{} );
    optional( jo, was_loaded, "travel_cost_type", travel_cost_type, oter_travel_cost_type::other );

    optional( jo, was_loaded, "default_map_data", default_map_data,
              map_data_for_travel_cost( travel_cost_type, jo ) );


    optional( jo, was_loaded, "vision_levels", vision_levels, oter_vision_default );
    optional( jo, was_loaded, "post_process_generators", post_process_generators,
              string_id_reader<pp_generator> {} );
    optional( jo, false, "uniform_terrain", uniform_terrain );
    if( uniform_terrain ) {
        return;
    } else if( has_flag( oter_flags::line_drawing ) ) {
        if( has_flag( oter_flags::no_rotate ) ) {
            jo.throw_error( R"(Mutually exclusive flags: "NO_ROTATE" and "LINEAR".)" );
        }

        for( const auto &elem : om_lines::mapgen_suffixes ) {
            load_overmap_terrain_mapgens( jo, id.str(), elem );
        }

        if( symbol == NULL_UNICODE ) {
            // Default the sym for linear terrains to a specific value which
            // has special behaviour when using fallback ASCII tiles so as to
            // cause it to draw using the box drawing characters (see
            // load_ascii_set).
            symbol = LINE_XOXO_C;
        }
    } else {
        if( symbol == NULL_UNICODE && !jo.has_string( "abstract" ) ) {
            DebugLog( D_ERROR, D_MAP_GEN ) << "sym is not defined for overmap_terrain: "
                                           << id.c_str() << " (" << name << ")";
        }
        if( !jo.has_string( "sym" ) && jo.has_number( "sym" ) ) {
            debugmsg( "sym is defined as number instead of string for overmap_terrain %s (%s)", id.c_str(),
                      name );
        }
        load_overmap_terrain_mapgens( jo, id.str() );
    }
}

void oter_type_t::check() const
{
    if( !vision_levels.is_valid() ) {
        debugmsg( "Invalid vision_levels '%s' for '%s'", vision_levels.str(), id.str() );
    }
    if( uniform_terrain && !uniform_terrain->is_valid() ) {
        debugmsg( "Invalid uniform_terrain id '%s' for '%s'", uniform_terrain->c_str(), id.str() );
    }
    for( const pp_generator_id &gen : post_process_generators ) {
        if( !gen.is_valid() ) {
            debugmsg( "Invalid post_process_generators id '%s' for '%s'", gen.str(), id.str() );
        }
    }
    if( !post_process_generators.empty() && has_flag( oter_flags::road ) ) {
        debugmsg( "'%s' has post_process_generators but road flag; "
                  "road OMTs use hardcoded dispatch and the field will be ignored",
                  id.str() );
    }
    if( has_flag( oter_flags::pp_generate_riot_damage ) && post_process_generators.empty() ) {
        DebugLog( D_WARNING, D_MAP_GEN ) <<
                                         "oter_type " << id.str() << " uses deprecated PP_GENERATE_RIOT_DAMAGE flag; "
                                         "use \"post_process_generators\": [\"riot_damage\"] instead";
    }
    /* find omts without vision_levels assigned
    if( vision_levels == oter_vision_default && !has_flag( oter_flags::should_not_spawn ) ) {
        fprintf( stderr, "%s (%s)\n", id.c_str(), name.translated().c_str() );
    }
    */
}

void oter_type_t::finalize()
{
    directional_peers.clear();  // In case of a second finalization.

    if( is_rotatable() ) {
        for( om_direction::type dir : om_direction::all ) {
            register_terrain( oter_t( *this, dir ), static_cast<size_t>( dir ), om_direction::size );
        }
    } else if( has_flag( oter_flags::line_drawing ) ) {
        for( size_t i = 0; i < om_lines::size; ++i ) {
            register_terrain( oter_t( *this, i ), i, om_lines::size );
        }
    } else {
        register_terrain( oter_t( *this ), 0, 1 );
    }
}

void oter_type_t::register_terrain( const oter_t &peer, size_t n, size_t max_n )
{
    cata_assert( n < max_n );
    cata_assert( peer.type_is( *this ) );

    directional_peers.resize( max_n );

    if( peer.id.is_valid() ) {
        directional_peers[n] = peer.id.id();
        debugmsg( "Can't register the new overmap terrain \"%s\". It already exists.", peer.id.c_str() );
    } else {
        directional_peers[n] = overmap_terrain_internal::insert_terrain( peer );
    }
}

oter_id oter_type_t::get_first() const
{
    cata_assert( !directional_peers.empty() );
    return directional_peers.front();
}

oter_id oter_type_t::get_rotated( om_direction::type dir ) const
{
    if( dir == om_direction::type::invalid ) {
        debugmsg( "Invalid rotation was asked from overmap terrain \"%s\".", id.c_str() );
        return overmap_terrain_internal::ot_null_id();
    } else if( dir == om_direction::type::none || !is_rotatable() ) {
        return directional_peers.front();
    }
    cata_assert( directional_peers.size() == om_direction::size );
    return directional_peers[static_cast<size_t>( dir )];
}

oter_id oter_type_t::get_linear( size_t n ) const
{
    if( !has_flag( oter_flags::line_drawing ) ) {
        debugmsg( "Overmap terrain \"%s \" isn't drawn with lines.", id.c_str() );
        return overmap_terrain_internal::ot_null_id();
    }
    if( n >= om_lines::size ) {
        debugmsg( "Invalid overmap line (%d) was asked from overmap terrain \"%s\".", n, id.c_str() );
        return overmap_terrain_internal::ot_null_id();
    }
    cata_assert( directional_peers.size() == om_lines::size );
    return directional_peers[n];
}

oter_t::oter_t() : oter_t( oter_type_t::null_type ) {}

oter_t::oter_t( const oter_type_t &type ) :
    type( &type ),
    id( type.id.str() ),
    symbol( type.symbol ),
    symbol_alt( type.land_use_code ? type.land_use_code->symbol : symbol ) {}

oter_t::oter_t( const oter_type_t &type, om_direction::type dir ) :
    type( &type ),
    id( type.id.str() + "_" + io::enum_to_string( dir ) ),
    dir( dir ),
    symbol( om_direction::rotate_symbol( type.symbol, dir ) ),
    symbol_alt( om_direction::rotate_symbol( type.land_use_code ? type.land_use_code->symbol :
                type.symbol, dir ) ),
    line( om_lines::from_dir( dir ) ) {}

oter_t::oter_t( const oter_type_t &type, size_t line ) :
    type( &type ),
    id( type.id.str() + om_lines::all[line].suffix ),
    symbol( om_lines::all[line].symbol ),
    symbol_alt( om_lines::all[line].symbol ),
    line( line ) {}

std::string oter_t::get_mapgen_id() const
{
    return type->has_flag( oter_flags::line_drawing )
           ? type->id.str() + om_lines::mapgen_suffixes[om_lines::all[line].mapgen]
           : type->id.str();
}

oter_id oter_t::get_rotated( om_direction::type dir ) const
{
    return type->has_flag( oter_flags::line_drawing )
           ? type->get_linear( om_lines::rotate( this->line, dir ) )
           : type->get_rotated( om_direction::add( this->dir, dir ) );
}

bool oter_t::blends_adjacent( om_vision_level vision ) const
{
    if( const oter_vision::level *seen = type->vision_levels->viewed( vision ) ) {
        return seen->blends_adjacent;
    }
    return false;
}

std::string oter_t::get_name( om_vision_level vision ) const
{
    if( const oter_vision::level *seen = type->vision_levels->viewed( vision ) ) {
        return seen->name.translated();
    }
    return type->name.translated();
}

std::string oter_t::get_symbol( om_vision_level vision, const bool from_land_use_code ) const
{
    if( from_land_use_code ) {
        return utf32_to_utf8( symbol_alt );
    }
    if( const oter_vision::level *seen = type->vision_levels->viewed( vision ) ) {
        return utf32_to_utf8( seen->symbol );
    }
    return utf32_to_utf8( symbol );
}

uint32_t oter_t::get_uint32_symbol() const
{
    return symbol;
}

nc_color oter_t::get_color( om_vision_level vision, const bool from_land_use_code ) const
{
    if( from_land_use_code ) {
        return type->land_use_code->color;
    }
    if( const oter_vision::level *seen = type->vision_levels->viewed( vision ) ) {
        return seen->color;
    }
    return type->color;
}

std::string oter_t::get_tileset_id( om_vision_level vision ) const
{
    // If this changes, be sure to change the debug display on the overmap ui to not strip the prefix!
    if( type->vision_levels->viewed( vision ) != nullptr ) {
        return string_format( "vl#%s$%s", type->vision_levels.str(), io::enum_to_string( vision ) );
    }
    return "om#" + type->id.str();
}

void oter_t::get_rotation_and_subtile( int &rotation, int &subtile ) const
{
    if( is_linear() ) {
        const om_lines::type &t = om_lines::all[line];
        rotation = ( 4 - t.rotation ) % 4;;
        subtile = t.subtile;
    } else if( is_rotatable() ) {
        rotation = static_cast<int>( get_dir() );
        subtile = -1;
    } else {
        rotation = 0;
        subtile = -1;
    }
}

int oter_t::get_rotation() const
{
    if( is_linear() ) {
        const om_lines::type &t = om_lines::all[line];
        // It turns out the rotation used for linear things is the opposite of
        // the rotation used for other things.  Sigh.
        return ( 4 - t.rotation ) % 4;
    }
    if( is_rotatable() ) {
        return static_cast<int>( get_dir() );
    }
    return 0;
}

bool oter_t::type_is( const int_id<oter_type_t> &type_id ) const
{
    return type->id.id() == type_id;
}

bool oter_t::type_is( const oter_type_t &type ) const
{
    return this->type == &type;
}

bool oter_t::has_connection( om_direction::type dir ) const
{
    // TODO: It's a DAMN UGLY hack. Remove it as soon as possible.
    if( id == oter_road_nesw_manhole ) {
        return true;
    }
    return om_lines::has_segment( line, dir );
}

