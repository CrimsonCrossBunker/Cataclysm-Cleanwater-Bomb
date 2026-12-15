#include "domains/worldgen/omdata.h" // IWYU pragma: associated
#include "domains/worldgen/overmap.h" // IWYU pragma: associated

#include "domains/systems/color.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <cstring>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/worldgen/overmap_terrain_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/generic_factory.h"
#include "domains/worldgen/mapgen.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/string_formatter.h"

using oter_type_id = int_id<oter_type_t>;
using oter_type_str_id = string_id<oter_type_t>;

////////////////
const oter_type_t oter_type_t::null_type{};

namespace
{
generic_factory<oter_vision> oter_vision_factory( "oter_vision" );
} // namespace

template<>
const oter_vision &string_id<oter_vision>::obj() const
{
    return oter_vision_factory.obj( *this );
}

template<>
bool string_id<oter_vision>::is_valid() const
{
    return oter_vision_factory.is_valid( *this );
}

void oter_vision::load_oter_vision( const JsonObject &jo, const std::string &src )
{
    oter_vision_factory.load( jo, src );
}

void oter_vision::finalize_all()
{
    oter_vision_factory.finalize();
}

void oter_vision::reset()
{
    oter_vision_factory.reset();
}

void oter_vision::check_oter_vision()
{
    oter_vision_factory.check();
}

const std::vector<oter_vision> &oter_vision::get_all()
{
    return oter_vision_factory.get_all();
}

namespace
{

generic_factory<overmap_land_use_code> land_use_codes( "overmap land use codes" );
generic_factory<oter_type_t> terrain_types( "overmap terrain type" );
generic_factory<oter_t> terrains( "overmap terrain" );
std::unordered_set<std::string> pending_oter_type_ids;

} // namespace

generic_factory<oter_type_t> &ccb::domains::registries::overmap_terrain_type_registry()
{
    return terrain_types;
}

bool ccb::domains::registries::overmap_terrain_type_is_pending( std::string_view id )
{
    return pending_oter_type_ids.count( std::string( id ) ) != 0;
}

generic_factory<oter_t> &ccb::domains::registries::overmap_terrain_registry()
{
    return terrains;
}

generic_factory<overmap_land_use_code> &
ccb::domains::registries::overmap_land_use_code_registry()
{
    return land_use_codes;
}

generic_factory<oter_vision> &ccb::domains::registries::overmap_vision_registry()
{
    return oter_vision_factory;
}

template<>
const overmap_land_use_code &overmap_land_use_code_id::obj() const
{
    return land_use_codes.obj( *this );
}

template<>
bool overmap_land_use_code_id::is_valid() const
{
    return land_use_codes.is_valid( *this );
}

/** @relates string_id */
template<>
bool string_id<oter_type_t>::is_valid() const
{
    return terrain_types.is_valid( *this );
}

/** @relates int_id */
template<>
const string_id<oter_type_t> &int_id<oter_type_t>::id() const
{
    return terrain_types.convert( *this );
}

/** @relates string_id */
template<>
int_id<oter_type_t> string_id<oter_type_t>::id() const
{
    return terrain_types.convert( *this, int_id<oter_type_t>( 0 ) );
}

/** @relates int_id */
template<>
int_id<oter_type_t>::int_id( const string_id<oter_type_t> &id ) : _id( id.id() ) {}

template<>
const oter_type_t &int_id<oter_type_t>::obj() const
{
    return terrain_types.obj( *this );
}

/** @relates string_id */
template<>
const oter_type_t &string_id<oter_type_t>::obj() const
{
    return terrain_types.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<oter_t>::is_valid() const
{
    return terrains.is_valid( *this );
}

/** @relates string_id */
template<>
const oter_t &string_id<oter_t>::obj() const
{
    return terrains.obj( *this );
}

namespace
{
oter_id resolve_ot_null()
{
    return terrains.convert( oter_str_id::NULL_ID(), oter_id( 0 ), false );
}
} // namespace

/** @relates string_id */
template<>
int_id<oter_t> string_id<oter_t>::id() const
{
    const int_id<oter_t> invalid_sentinel( -1 );
    const int_id<oter_t> found = terrains.convert( *this, invalid_sentinel, false );
    if( found != invalid_sentinel ) {
        return found;
    }
    return terrains.convert( *this, resolve_ot_null(), true );
}

/** @relates int_id */
template<>
int_id<oter_t>::int_id( const string_id<oter_t> &id ) : _id( id.id() ) {}

/** @relates int_id */
template<>
bool int_id<oter_t>::is_valid() const
{
    return terrains.is_valid( *this );
}

/** @relates int_id */
template<>
const oter_t &int_id<oter_t>::obj() const
{
    return terrains.obj( *this );
}

/** @relates int_id */
template<>
const string_id<oter_t> &int_id<oter_t>::id() const
{
    return terrains.convert( *this );
}

std::string overmap_land_use_code::get_symbol() const
{
    return utf32_to_utf8( symbol );
}

void overmap_land_use_code::load( const JsonObject &jo, const std::string_view )
{
    optional( jo, was_loaded, "land_use_code", land_use_code );
    optional( jo, was_loaded, "name", name );
    optional( jo, was_loaded, "detailed_definition", detailed_definition );

    optional( jo, was_loaded, "sym", symbol, unicode_codepoint_from_symbol_reader, NULL_UNICODE );
    if( symbol == NULL_UNICODE ) {
        DebugLog( D_ERROR, D_GAME ) << "`sym` node is not defined properly for `land_use_code`: "
                                    << id.c_str() << " (" << name << ")";
    }

    optional( jo, was_loaded, "color", color, nc_color_reader{}, c_black );
}

void overmap_land_use_code::finalize()
{

}

void overmap_land_use_code::check() const
{

}

void overmap_land_use_codes::load( const JsonObject &jo, const std::string &src )
{
    land_use_codes.load( jo, src );
}

void overmap_land_use_codes::finalize()
{
    land_use_codes.finalize();
}

void overmap_land_use_codes::check_consistency()
{
    land_use_codes.check();
}

void overmap_land_use_codes::reset()
{
    land_use_codes.reset();
}

const std::vector<overmap_land_use_code> &overmap_land_use_codes::get_all()
{
    return land_use_codes.get_all();
}

bool is_river( const oter_id &ter )
{
    return ter->is_river();
}

bool is_lake_or_river( const oter_id &ter )
{
    return ter->is_river() || ter->is_lake() || ter->is_lake_shore();
}

bool is_water_body( const oter_id &ter )
{
    return ter->is_river() || ter->is_lake() || ter->is_lake_shore() || ter->is_ocean() ||
           ter->is_ocean_shore();
}

bool is_water_body_not_shore( const oter_id &ter )
{
    return ter->is_river() || ter->is_lake() || ter->is_ocean();
}

bool is_ocean( const oter_id &ter )
{
    return ter->is_ocean() || ter->is_ocean_shore();
}

bool is_road( const oter_id &ter )
{
    return ter->is_road();
}

bool is_highway( const oter_id &ter )
{
    return ter->is_highway();
}

bool is_highway_reserved( const oter_id &ter )
{
    return ter->is_highway_reserved();
}

bool is_highway_special( const oter_id &ter )
{
    return ter->is_highway_special();
}

bool is_ot_match( const std::string &name, const oter_id &oter,
                  const ot_match_type match_type )
{
    static const auto is_ot = []( const std::string & otype, const oter_id & oter ) {
        return otype == oter.id().str();
    };

    static const auto is_ot_type = []( const std::string & otype, const oter_id & oter ) {
        // Is a match if the base type is the same which will allow for handling rotations/linear features
        // but won't incorrectly match other locations that happen to contain the substring.
        return otype == oter->get_type_id().str();
    };

    static const auto is_ot_subtype = []( const std::string & otype, const oter_id & oter ) {
        // Is a match if the base type and linear subtype (end/straight/curved/tee/four_way) are the same which will allow for handling rotations of linear features
        // but won't incorrectly match other locations that happen to contain the substring.
        return otype == oter->get_mapgen_id();
    };

    static const auto is_ot_prefix = []( const std::string & otype, const oter_id & oter ) {
        const size_t oter_size = oter.id().str().size();
        const size_t compare_size = otype.size();
        if( compare_size > oter_size ) {
            return false;
        }

        const auto &oter_str = oter.id();
        if( oter_str.str().compare( 0, compare_size, otype ) != 0 ) {
            return false;
        }

        // check if it's a full match
        if( compare_size == oter_size ) {
            return true;
        }

        // only okay for partial if next char is an underscore
        return oter_str.str()[compare_size] == '_';
    };

    static const auto is_ot_contains = []( const std::string & otype, const oter_id & oter ) {
        // Checks for any partial match.
        return strstr( oter.id().c_str(), otype.c_str() );
    };

    switch( match_type ) {
        case ot_match_type::exact:
            return is_ot( name, oter );
        case ot_match_type::type:
            return is_ot_type( name, oter );
        case ot_match_type::subtype:
            return is_ot_subtype( name, oter );
        case ot_match_type::prefix:
            return is_ot_prefix( name, oter );
        case ot_match_type::contains:
            return is_ot_contains( name, oter );
        default:
            return false;
    }
}

namespace io
{
template<>
std::string enum_to_string<oter_flags>( oter_flags data )
{
    switch( data ) {
        // *INDENT-OFF*
        case oter_flags::known_down: return "KNOWN_DOWN";
        case oter_flags::known_up: return "KNOWN_UP";
        case oter_flags::river_tile: return "RIVER";
        case oter_flags::bridge: return "BRIDGE";
        case oter_flags::has_sidewalk: return "SIDEWALK";
        case oter_flags::road: return "ROAD";
        case oter_flags::highway: return "HIGHWAY";
        case oter_flags::highway_reserved: return "HIGHWAY_RESERVED";
        case oter_flags::highway_special: return "HIGHWAY_SPECIAL";
        case oter_flags::no_rotate: return "NO_ROTATE";
        case oter_flags::should_not_spawn: return "SHOULD_NOT_SPAWN";
        case oter_flags::ignore_rotation_for_adjacency: return "IGNORE_ROTATION_FOR_ADJACENCY";
        case oter_flags::line_drawing: return "LINEAR";
        case oter_flags::subway_connection: return "SUBWAY";
        case oter_flags::requires_predecessor: return "REQUIRES_PREDECESSOR";
        case oter_flags::water: return "WATER";
        case oter_flags::lake: return "LAKE";
        case oter_flags::lake_shore: return "LAKE_SHORE";
        case oter_flags::ocean: return "OCEAN";
        case oter_flags::ocean_shore: return "OCEAN_SHORE";
        case oter_flags::stream: return "STREAM";
        case oter_flags::ravine: return "RAVINE";
        case oter_flags::ravine_edge: return "RAVINE_EDGE";
        case oter_flags::pp_generate_riot_damage: return "PP_GENERATE_RIOT_DAMAGE";
        case oter_flags::pp_generate_ruined: return "PP_GENERATE_RUINED";
        case oter_flags::generic_loot: return "GENERIC_LOOT";
        case oter_flags::risk_extreme: return "RISK_EXTREME";
        case oter_flags::risk_high: return "RISK_HIGH";
        case oter_flags::risk_low: return "RISK_LOW";
        case oter_flags::source_ammo: return "SOURCE_AMMO";
        case oter_flags::source_animals: return "SOURCE_ANIMALS";
        case oter_flags::source_books: return "SOURCE_BOOKS";
        case oter_flags::source_chemistry: return "SOURCE_CHEMISTRY";
        case oter_flags::source_clothing: return "SOURCE_CLOTHING";
        case oter_flags::source_construction: return "SOURCE_CONSTRUCTION";
        case oter_flags::source_cooking: return "SOURCE_COOKING";
        case oter_flags::source_drink: return "SOURCE_DRINK";
        case oter_flags::source_electronics: return "SOURCE_ELECTRONICS";
        case oter_flags::source_fabrication: return "SOURCE_FABRICATION";
        case oter_flags::source_farming: return "SOURCE_FARMING";
        case oter_flags::source_food: return "SOURCE_FOOD";
        case oter_flags::source_forage: return "SOURCE_FORAGE";
        case oter_flags::source_fuel: return "SOURCE_FUEL";
        case oter_flags::source_gun: return "SOURCE_GUN";
        case oter_flags::source_luxury: return "SOURCE_LUXURY";
        case oter_flags::source_medicine: return "SOURCE_MEDICINE";
        case oter_flags::source_people: return "SOURCE_PEOPLE";
        case oter_flags::source_safety: return "SOURCE_SAFETY";
        case oter_flags::source_tailoring: return "SOURCE_TAILORING";
        case oter_flags::source_vehicles: return "SOURCE_VEHICLES";
        case oter_flags::source_weapon: return "SOURCE_WEAPON";
        // *INDENT-ON*
        case oter_flags::num_oter_flags:
            break;
    }
    cata_fatal( "Invalid oter_flags" );
}

} // namespace io

namespace io
{
template<>
std::string enum_to_string<oter_travel_cost_type>( oter_travel_cost_type data )
{
    switch( data ) {
        // *INDENT-OFF*
        case oter_travel_cost_type::other: return "other";
        case oter_travel_cost_type::highway: return "highway";
        case oter_travel_cost_type::road: return "road";
        case oter_travel_cost_type::field: return "field";
        case oter_travel_cost_type::crop_field: return "crop_field";
        case oter_travel_cost_type::dirt_road: return "dirt_road";
        case oter_travel_cost_type::trail: return "trail";
        case oter_travel_cost_type::forest: return "forest";
        case oter_travel_cost_type::shore: return "shore";
        case oter_travel_cost_type::swamp: return "swamp";
        case oter_travel_cost_type::water: return "water";
        case oter_travel_cost_type::air: return "air";
        case oter_travel_cost_type::structure: return "structure";
        case oter_travel_cost_type::roof: return "roof";
        case oter_travel_cost_type::basement: return "basement";
        case oter_travel_cost_type::tunnel: return "tunnel";
        case oter_travel_cost_type::impassable: return "impassable";
        // *INDENT-ON*
        case oter_travel_cost_type::last:
            break;
    }
    cata_fatal( "Invalid oter_travel_cost_type" );
}
} // namespace io

void oter_vision::level::deserialize( const JsonObject &jo )
{
    optional( jo, false, "blends_adjacent", blends_adjacent, false );
    if( blends_adjacent ) {
        return;
    }
    mandatory( jo, false, "name", name );
    mandatory( jo, false, "sym", symbol, unicode_codepoint_from_symbol_reader );
    mandatory( jo, false, "color", color, nc_color_reader{} );
    optional( jo, false, "looks_like", looks_like );
}

oter_vision_id oter_vision::get_id() const
{
    return id;
}

void oter_vision::load( const JsonObject &jo, std::string_view )
{
    if( id.str().find( '$' ) != std::string::npos ) {
        jo.throw_error( string_format( "id for vision level %s contains a '$'", id.str() ) );
    }
    mandatory( jo, was_loaded, "levels", levels );
}

const oter_vision::level *oter_vision::viewed( om_vision_level vision ) const
{
    size_t idx = -1;
    switch( vision ) {
        case om_vision_level::vague:
            idx = 0;
            break;
        case om_vision_level::outlines:
            idx = 1;
            break;
        case om_vision_level::details:
            idx = 2;
            break;
        default:
            return nullptr;
    }
    if( idx >= levels.size() ) {
        return nullptr;
    }
    return &levels[idx];
}

void oter_vision::check() const
{
    if( levels.size() > 3 ) {
        debugmsg( "Too many vision levels assigned!" );
    }
}

namespace overmap_terrain_internal
{
oter_id ot_null_id()
{
    return resolve_ot_null();
}
oter_id insert_terrain( const oter_t &peer )
{
    return terrains.insert( peer ).id.id();
}
} // namespace overmap_terrain_internal

void overmap_terrains::load( const JsonObject &jo, const std::string &src )
{
    terrain_types.load( jo, src );
    if( jo.has_string( "id" ) ) {
        const std::string id = jo.get_string( "id" );
        if( !terrain_types.is_valid( oter_type_str_id( id ) ) ) {
            pending_oter_type_ids.insert( id );
        }
    } else if( jo.has_array( "id" ) ) {
        for( JsonValue e : jo.get_array( "id" ) ) {
            const std::string id = e.get_string();
            if( !terrain_types.is_valid( oter_type_str_id( id ) ) ) {
                pending_oter_type_ids.insert( id );
            }
        }
    }
}

void overmap_terrains::check_consistency()
{
    for( const oter_type_t &elem : terrain_types.get_all() ) {
        elem.check();
        if( elem.static_spawns.group && !elem.static_spawns.group.is_valid() ) {
            debugmsg( "Invalid monster group \"%s\" in spawns of \"%s\".", elem.static_spawns.group.c_str(),
                      elem.id.c_str() );
        }
    }

    for( const oter_t &elem : terrains.get_all() ) {
        const std::string mid = elem.get_mapgen_id();

        if( mid.empty() ) {
            continue;
        }

        if( has_mapgen_for( mid ) ) {
            if( test_mode ) {
                if( elem.has_uniform_terrain() ) {
                    debugmsg( "Mapgen terrain \"%s\" specifies a uniform_terrain which is incompatible with additional JSON mapgen.",
                              mid.c_str() );
                }
            }
            check_mapgen_consistent_with( mid, elem );
        } else if( !elem.has_uniform_terrain() &&
                   !ccb::sim::scripting::active_domain_script_port().has_primary_mapgen_for( elem.id.str() ) ) {
            debugmsg( "No mapgen terrain exists for \"%s\".", mid.c_str() );
        }
    }
}

void overmap_terrains::finalize()
{
    terrain_types.finalize();
    pending_oter_type_ids.clear();
}

void overmap_terrains::reset()
{
    terrain_types.reset();
    terrains.reset();
    pending_oter_type_ids.clear();
}

const std::vector<oter_t> &overmap_terrains::get_all()
{
    return terrains.get_all();
}

namespace io
{
template<>
std::string enum_to_string<ot_match_type>( ot_match_type data )
{
    switch( data ) {
        // *INDENT-OFF*
        case ot_match_type::exact: return "EXACT";
        case ot_match_type::type: return "TYPE";
        case ot_match_type::subtype: return "SUBTYPE";
        case ot_match_type::prefix: return "PREFIX";
        case ot_match_type::contains: return "CONTAINS";
        // *INDENT-ON*
        case ot_match_type::num_ot_match_type:
            break;
    }
    cata_fatal( "Invalid ot_match_type" );
}

template<>
std::string enum_to_string<om_vision_level>( om_vision_level data )
{
    switch( data ) {
        // *INDENT-OFF*
        case om_vision_level::unseen: return "unseen";
        case om_vision_level::vague: return "vague";
        case om_vision_level::outlines: return "outlines";
        case om_vision_level::details: return "details";
        case om_vision_level::full: return "full";
        // *INDENT-ON*
        default:
            break;
    }
    debugmsg( "Unknown om_vision_level %d", static_cast<int>( data ) );
    return "unseen";
}

template<>
std::string enum_to_string<oter_type_t::see_costs>( oter_type_t::see_costs data )
{
    switch( data ) {
        // *INDENT-OFF*
        case oter_type_t::see_costs::all_clear: return "all_clear";
        case oter_type_t::see_costs::none: return "none";
        case oter_type_t::see_costs::low: return "low";
        case oter_type_t::see_costs::medium: return "medium";
        case oter_type_t::see_costs::spaced_high: return "spaced_high";
        case oter_type_t::see_costs::high: return "high";
        case oter_type_t::see_costs::full_high: return "full_high";
        case oter_type_t::see_costs::opaque: return "opaque";
        // *INDENT-ON*
        default:
            break;
    }
    debugmsg( "Unknown see_cost %d", static_cast<int>( data ) );
    return "none";
}
} // namespace io

static const std::array<std::string, 4> suffixes = {{ "_north", "_west", "_south", "_east" }};

std::string_view oter_no_dir( const oter_id &oter )
{
    std::string_view base_oter_id = oter.id().str();
    for( const std::string &suffix : suffixes ) {
        if( string_ends_with( base_oter_id, suffix ) ) {
            base_oter_id = base_oter_id.substr( 0, base_oter_id.size() - suffix.size() );
        }
    }
    return base_oter_id;
}

std::string_view oter_no_dir_or_connections( const oter_id &oter )
{
    std::string_view base_oter_id = oter_no_dir( oter );
    for( const std::string &suffix : om_lines::mapgen_suffixes ) {
        if( string_ends_with( base_oter_id, suffix ) ) {
            base_oter_id = base_oter_id.substr( 0, base_oter_id.size() - suffix.size() );
        }
    }
    for( const auto &connection_type : om_lines::all ) {
        if( string_ends_with( base_oter_id, connection_type.suffix ) ) {
            base_oter_id = base_oter_id.substr( 0, base_oter_id.size() - connection_type.suffix.size() );
        }
    }
    return base_oter_id;
}

int oter_get_rotation( const oter_id &oter )
{
    std::string base_oter_id = oter.id().c_str();
    for( size_t i = 0; i < suffixes.size(); ++i ) {
        if( string_ends_with( base_oter_id, suffixes[i] ) ) {
            return i;
        }
    }
    return 0;
}

std::string oter_get_rotation_string( const oter_id &oter )
{
    std::string base_oter_id = oter.id().c_str();
    for( const std::string &suffix : suffixes ) {
        if( string_ends_with( base_oter_id, suffix ) ) {
            return suffix;
        }
    }
    return "";
}
