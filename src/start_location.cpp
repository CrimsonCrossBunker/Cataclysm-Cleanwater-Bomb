#include "start_location.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <optional>
#include <unordered_map>

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "cata_variant.h"
#include "character.h"
#include "city.h"
#include "clzones.h"
#include "common_types.h"
#include "coordinates.h"
#include "creature.h"
#include "current_map.h"
#include "debug.h"
#include "enum_conversions.h"
#include "enums.h"
#include "field_type.h"
#include "flexbuffer_json.h"
#include "generic_factory.h"
#include "line.h"
#include "lua_platform_content.h"
#include "map.h"
#include "map_extras.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "mapgen_parameter.h"
#include "mapgendata.h"
#include "mdarray.h"
#include "north_america.h"
#include "north_america_ecology.h"
#include "omdata.h"
#include "output.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "point.h"
#include "rng.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"

class item;

static const efftype_id effect_bleed( "bleed" );

static const oter_type_str_id oter_type_shelter( "shelter" );
static const oter_type_str_id oter_type_shelter_under( "shelter_under" );

static const ter_str_id ter_t_curtains( "t_curtains" );
static const ter_str_id ter_t_door_boarded( "t_door_boarded" );
static const ter_str_id ter_t_door_c( "t_door_c" );
static const ter_str_id ter_t_door_c_peep( "t_door_c_peep" );
static const ter_str_id ter_t_door_locked( "t_door_locked" );
static const ter_str_id ter_t_door_o( "t_door_o" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_window( "t_window" );
static const ter_str_id ter_t_window_boarded( "t_window_boarded" );
static const ter_str_id ter_t_window_domestic( "t_window_domestic" );
static const ter_str_id ter_t_window_no_curtains( "t_window_no_curtains" );

static const zone_type_id zone_type_ZONE_START_POINT( "ZONE_START_POINT" );

namespace
{
generic_factory<start_location> all_start_locations( "start locations" );
} // namespace

generic_factory<start_location> &cata::lua_platform::detail::start_location_registry()
{
    return all_start_locations;
}

std::vector<cata::lua_platform::detail::start_location_snapshot_entry>
cata::lua_platform::detail::start_location_snapshot()
{
    std::vector<start_location_snapshot_entry> result;
    for( const start_location &value : all_start_locations.get_all() ) {
        start_location_snapshot_entry entry;
        entry.id = value.id.str();
        entry.name = value.name();
        for( const omt_types_parameters &target : value._locations ) {
            start_location_snapshot_entry::target converted;
            converted.overmap_terrain = target.omt;
            converted.match_type = io::enum_to_string( target.omt_type );
            for( const auto &[key, item] : target.parameters ) {
                converted.parameters.emplace_back( key, item );
            }
            std::sort( converted.parameters.begin(), converted.parameters.end() );
            entry.targets.emplace_back( std::move( converted ) );
        }
        entry.flags.assign( value._flags.begin(), value._flags.end() );
        entry.city_size_min = value.constraints_.city_size.min;
        entry.city_size_max = value.constraints_.city_size.max;
        entry.city_distance_min = value.constraints_.city_distance.min;
        entry.city_distance_max = value.constraints_.city_distance.max;
        entry.z_min = value.constraints_.allowed_z_levels.min;
        entry.z_max = value.constraints_.allowed_z_levels.max;
        entry.owner = value.src.empty() ? mod_id() : value.src.front().second;
        result.emplace_back( std::move( entry ) );
    }
    std::sort( result.begin(), result.end(),
               []( const start_location_snapshot_entry & left,
    const start_location_snapshot_entry & right ) {
        return left.id < right.id;
    } );
    return result;
}

/** @relates string_id */
template<>
const start_location &string_id<start_location>::obj() const
{
    return all_start_locations.obj( *this );
}

/** @relates int_id */
template<>
int_id<start_location> string_id<start_location>::id() const
{
    return all_start_locations.convert( *this, int_id<start_location>( -1 ) );
}

/** @relates string_id */
template<>
bool string_id<start_location>::is_valid() const
{
    return all_start_locations.is_valid( *this );
}

std::string start_location::name() const
{
    return _name.translated();
}

int start_location::targets_count() const
{
    return _locations.size();
}

omt_types_parameters start_location::random_target() const
{
    return random_entry( _locations );
}

bool start_location::requires_city() const
{
    return constraints_.city_size.min > 0 ||
           constraints_.city_distance.max < std::max( OMAPX, OMAPY );
}

bool start_location::requires_campus() const
{
    return id == start_location_id( "sloc_university_dorm" );
}

bool start_location::can_belong_to_city( const tripoint_om_omt &p, const city &cit ) const
{
    if( !requires_city() ) {
        return true;
    }
    if( !cit || !constraints_.city_size.contains( cit.size ) ) {
        return false;
    }
    return constraints_.city_distance.contains( cit.get_distance_from( p ) - ( cit.size ) );
}

const std::set<std::string> &start_location::flags() const
{
    return _flags;
}

void omt_types_parameters::deserialize( const JsonValue &jv )
{
    if( jv.test_string() ) {
        jv.read( omt, true );
        omt_type = ot_match_type::type;
        return;
    }
    JsonObject jo = jv.get_object();
    mandatory( jo, false, "om_terrain", omt );
    optional( jo, false, "om_terrain_match_type", omt_type, ot_match_type::type );
    optional( jo, false, "parameters", parameters );
}

void start_location::load( const JsonObject &jo, const std::string_view )
{
    mandatory( jo, was_loaded, "name", _name );
    optional( jo, was_loaded, "terrain", _locations );
    optional( jo, was_loaded, "city_sizes", constraints_.city_size, { 0, INT_MAX } );
    optional( jo, was_loaded, "city_distance", constraints_.city_distance, { 0, INT_MAX } );
    optional( jo, was_loaded, "allowed_z_levels", constraints_.allowed_z_levels,
    { -OVERMAP_DEPTH, OVERMAP_HEIGHT} );
    optional( jo, was_loaded, "flags", _flags, auto_flags_reader<> {} );
}

void start_location::check() const
{
    if( _locations.empty() ) {
        debugmsg( "start_location %s has no terrain defined", id.c_str() );
    }
    for( const omt_types_parameters &loc : _locations ) {
        if( loc.omt.empty() ) {
            debugmsg( "start_location %s has empty om_terrain string", id.c_str() );
            continue;
        }
        if( loc.omt_type == ot_match_type::exact &&
            !oter_str_id( loc.omt ).is_valid() ) {
            debugmsg( "start_location %s references invalid exact om_terrain \"%s\"",
                      id.c_str(), loc.omt );
        } else if( loc.omt_type == ot_match_type::type &&
                   !oter_type_str_id( loc.omt ).is_valid() ) {
            debugmsg( "start_location %s references invalid om_terrain type \"%s\"",
                      id.c_str(), loc.omt );
        } else if( loc.omt_type == ot_match_type::subtype ||
                   loc.omt_type == ot_match_type::prefix ||
                   loc.omt_type == ot_match_type::contains ) {
            bool found = false;
            for( const oter_t &ter : overmap_terrains::get_all() ) {
                if( is_ot_match( loc.omt, ter.id.id(), loc.omt_type ) ) {
                    found = true;
                    break;
                }
            }
            if( !found ) {
                debugmsg( "start_location %s om_terrain \"%s\" (match_type %s) "
                          "matches no loaded overmap terrain",
                          id.c_str(), loc.omt,
                          io::enum_to_string( loc.omt_type ) );
            }
        }
    }
}

void start_location::finalize()
{
}

// check if tile at p should be boarded with some kind of furniture.
static void add_boardable( const tinymap &m, const tripoint_omt_ms &p,
                           std::vector<tripoint_omt_ms> &vec )
{
    if( m.has_furn( p ) ) {
        // Don't need to board this up, is already occupied
        return;
    }
    if( m.ter( p ) != ter_t_floor ) {
        // Other terrain (door, wall, ...), not boarded either
        return;
    }
    if( m.is_outside( p ) ) {
        // Don't board up the outside
        return;
    }
    if( std::find( vec.begin(), vec.end(), p ) != vec.end() ) {
        // Already registered to be boarded
        return;
    }
    vec.push_back( p );
}

static void board_up( tinymap &m, const tripoint_range<tripoint_omt_ms> &range )
{
    std::vector<tripoint_omt_ms> furnitures1;
    std::vector<tripoint_omt_ms> furnitures2;
    std::vector<tripoint_omt_ms> boardables;
    for( const tripoint_omt_ms &p : range ) {
        bool must_board_around = false;
        const ter_id &t = m.ter( p );
        if( t == ter_t_window_domestic || t == ter_t_window || t == ter_t_window_no_curtains ) {
            // Windows are always to the outside and must be boarded
            must_board_around = true;
            m.ter_set( p, ter_t_window_boarded );
        } else if( t == ter_t_door_c || t == ter_t_door_locked || t == ter_t_door_c_peep ) {
            // Only board up doors that lead to the outside
            if( m.is_outside( p + tripoint::north ) || m.is_outside( p + tripoint::south ) ||
                m.is_outside( p + tripoint::east ) || m.is_outside( p + tripoint::west ) ) {
                m.ter_set( p, ter_t_door_boarded );
                must_board_around = true;
            } else {
                // internal doors are opened instead
                m.ter_set( p, ter_t_door_o );
            }
        }
        if( must_board_around ) {
            // Board up the surroundings of the door/window
            for( const tripoint_omt_ms &neigh : points_in_radius( p, 1 ) ) {
                if( neigh == p ) {
                    continue;
                }
                add_boardable( m, neigh, boardables );
            }
        }
    }
    // Find all furniture that can be used to board up some place
    for( const tripoint_omt_ms &p : range ) {
        if( std::find( boardables.begin(), boardables.end(), p ) != boardables.end() ) {
            continue;
        }
        if( !m.has_furn( p ) ) {
            continue;
        }
        // If the furniture is movable and the character can move it, use it to barricade
        //  is workable here as NPCs by definition are not starting the game.  (Let's hope.)
        ///\EFFECT_STR determines what furniture might be used as a starting area barricade
        const furn_t &fo = m.furn( p ).obj();
        if( fo.is_movable() &&
            fo.move_str_req < get_player_character().get_str() ) {
            if( fo.movecost == 0 ) {
                // Obstacles are better, prefer them
                furnitures1.push_back( p );
            } else {
                furnitures2.push_back( p );
            }
        }
    }
    while( ( !furnitures1.empty() || !furnitures2.empty() ) && !boardables.empty() ) {
        const tripoint_omt_ms fp = random_entry_removed( furnitures1.empty() ? furnitures2 : furnitures1 );
        const tripoint_omt_ms bp = random_entry_removed( boardables );
        m.furn_set( bp, m.furn( fp ) );
        m.furn_set( fp, furn_str_id::NULL_ID() );
        map_stack destination_items = m.i_at( bp );
        for( const item &moved_item : m.i_at( fp ) ) {
            destination_items.insert( moved_item );
        }
        m.i_clear( fp );
    }
}

void start_location::prepare_map( tinymap &m ) const
{
    const int z = m.get_abs_sub().z();
    if( flags().count( "BOARDED" ) > 0 ) {
        m.build_outside_cache( z );
        const tripoint_range <tripoint_omt_ms> temp = m.points_on_zlevel( z );
        board_up( m, { temp.min(), temp.max() } );
    } else {
        m.translate( ter_t_window_domestic, ter_t_curtains );
    }
}

std::pair<tripoint_abs_omt, std::unordered_map<std::string, std::string>>
        start_location::find_atlas_start( const point_abs_om &origin, const city *selected_city,
                bool outskirts ) const
{
    const point_abs_omt anchor = selected_city ?
                                 project_combine( selected_city->pos_om, selected_city->pos ) :
                                 project_combine( origin, point_om_omt( OMAPX / 2, OMAPY / 2 ) );
    const int min_z = std::max( -OVERMAP_DEPTH, constraints_.allowed_z_levels.min );
    const int max_z = std::min( OVERMAP_HEIGHT, constraints_.allowed_z_levels.max );
    std::unordered_map<oter_id, const omt_types_parameters *> matches;
    const auto match = [&]( const oter_id & terrain ) -> const omt_types_parameters * {
        auto [cached, inserted] = matches.try_emplace( terrain, nullptr );
        if( inserted )
        {
            for( const omt_types_parameters &variant : _locations ) {
                const bool regional_house = variant.omt == "house_w_1" &&
                terrain->get_type_id().str().rfind( "house_regional_", 0 ) == 0 &&
                !string_ends_with( terrain->get_type_id().str(), "_roof" );
                const bool atlas_river = variant.omt == "river" && terrain->is_river() &&
                !terrain->is_road() && terrain->is_water();
                if( regional_house || atlas_river || is_ot_match( variant.omt, terrain, variant.omt_type ) ) {
                    cached->second = &variant;
                    break;
                }
            }
        }
        return cached->second;
    };

    const bool campus_start = requires_campus();
    static const overmap_special_id campus( "atlas_public_university" );
    const bool atlas_outskirts = outskirts && !campus_start && north_america::active();
    const int radius = atlas_outskirts ? 32 : 2;
    std::vector<point_abs_om> nearby;
    for( const point_abs_om &omp : closest_points_first( origin, radius ) ) {
        if( atlas_outskirts ) {
            bool rural_land = false;
            for( const int y : {
                     2, OMAPY / 2, OMAPY - 3
                 } ) {
                for( const int x : {
                         2, OMAPX / 2, OMAPX - 3
                     } ) {
                    const point_abs_omt sample = project_combine( omp, point_om_omt( x, y ) );
                    if( !north_america::in_urban_footprint( sample, 11 ) &&
                        north_america::raster( sample, 1, 1 ).front() == north_america::terrain::land ) {
                        rural_land = true;
                        break;
                    }
                }
                if( rural_land ) {
                    break;
                }
            }
            if( !rural_land ) {
                continue;
            }
        }
        nearby.push_back( omp );
        if( atlas_outskirts && nearby.size() >= 12 ) {
            break;
        }
    }
    if( campus_start ) {
        tripoint_abs_omt best = tripoint_abs_omt::invalid;
        int best_distance = INT_MAX;
        const omt_types_parameters *chosen = nullptr;
        // Search known campus maps before the generic fallback can place a new special.
        for( const point_abs_om &omp : nearby ) {
            const overmap *omap = overmap_buffer.get_existing( omp );
            if( !omap && north_america::active() && !north_america::public_campuses_in( omp ).empty() ) {
                omap = &overmap_buffer.get( omp );
            }
            if( !omap ) {
                continue;
            }
            for( int y = 0; y < OMAPY; ++y ) {
                for( int x = 0; x < OMAPX; ++x ) {
                    const tripoint_om_omt p( x, y, 0 );
                    const auto *variant = match( omap->ter( p ) );
                    if( !variant || omap->overmap_special_at( p ) != campus ) {
                        continue;
                    }
                    const tripoint_abs_omt abs = project_combine( omp, p );
                    const int distance = square_dist( anchor.raw(), abs.xy().raw() );
                    if( distance < best_distance ) {
                        best_distance = distance;
                        best = abs;
                        chosen = variant;
                    }
                }
            }
        }
        if( chosen ) {
            return { best, chosen->parameters };
        }
    }

    struct placement {
        const overmap_special *special;
        om_direction::type rotation;
        tripoint_rel_omt target;
    };
    std::optional<std::vector<placement>> placements;
    for( const point_abs_om &omp : nearby ) {
        overmap &omap = overmap_buffer.get( omp );
        const auto allowed_site = [&]( const tripoint_om_omt & p ) {
            return ( campus_start || !outskirts || omap.is_far_from_city( p ) ) &&
                   ( !requires_city() || std::any_of( omap.cities.begin(), omap.cities.end(),
            [&]( const city & candidate ) {
                return can_belong_to_city( p, candidate );
            } ) );
        };
        const auto distance = [&]( const point_om_omt & p ) {
            return square_dist( anchor.raw(), project_combine( omp, p ).raw() );
        };
        int best_distance = INT_MAX;
        tripoint_om_omt best = tripoint_om_omt::invalid;
        const omt_types_parameters *target = nullptr;
        for( int z = min_z; !campus_start && z <= max_z; ++z ) {
            for( int y = 0; y < OMAPY; ++y ) {
                for( int x = 0; x < OMAPX; ++x ) {
                    const tripoint_om_omt p( x, y, z );
                    if( const auto *variant = match( omap.ter( p ) ) ) {
                        const int dist = distance( p.xy() );
                        if( ( dist < best_distance || ( dist == best_distance &&
                                                        std::abs( z ) < std::abs( best.z() ) ) ) && allowed_site( p ) ) {
                            best = p;
                            best_distance = dist;
                            target = variant;
                        }
                    }
                }
            }
        }
        if( target ) {
            return { project_combine( omp, best ), target->parameters };
        }

        if( id == start_location_id( "sloc_desert_island" ) && min_z <= 0 && max_z >= 0 ) {
            // Atlas islands use ordinary ground terrain. Find an entire small landmass
            // without altering the coastline or using the clipped edge of a mainland.
            const point_abs_omt corner = project_to<coords::omt>( omp );
            auto surface = north_america::raster( corner, OMAPX, OMAPY );
            const auto index = []( const point & p ) {
                return p.y * OMAPX + p.x;
            };
            std::vector<point> island;
            for( int y = 0; y < OMAPY; ++y ) {
                for( int x = 0; x < OMAPX; ++x ) {
                    const point first( x, y );
                    if( surface[index( first )] != north_america::terrain::land ) {
                        continue;
                    }
                    island.clear();
                    island.push_back( first );
                    surface[index( first )] = north_america::terrain::ocean;
                    bool crosses_boundary = false;
                    for( std::size_t i = 0; i < island.size(); ++i ) {
                        const point tile = island[i];
                        for( const point &d : four_cardinal_directions ) {
                            const point adjacent = tile + d;
                            if( adjacent.x < 0 || adjacent.x >= OMAPX || adjacent.y < 0 || adjacent.y >= OMAPY ) {
                                crosses_boundary = true;
                            } else if( surface[index( adjacent )] == north_america::terrain::land ) {
                                island.push_back( adjacent );
                                surface[index( adjacent )] = north_america::terrain::ocean;
                            }
                        }
                    }
                    if( crosses_boundary || island.size() > 256 ) {
                        continue;
                    }
                    for( const point &tile : island ) {
                        const tripoint_om_omt candidate( tile.x, tile.y, 0 );
                        const oter_id &terrain = omap.ter( candidate );
                        const int dist = distance( candidate.xy() );
                        if( dist < best_distance && allowed_site( candidate ) &&
                            ( is_ot_match( "field", terrain, ot_match_type::type ) ||
                              is_ot_match( "forest", terrain, ot_match_type::prefix ) ) ) {
                            best = candidate;
                            best_distance = dist;
                        }
                    }
                }
            }
            if( !best.is_invalid() ) {
                return { project_combine( omp, best ), {} };
            }
        }

        if( !placements ) {
            placements.emplace();
            for( const overmap_special &special : overmap_specials::get_all() ) {
                if( ( campus_start && special.id != campus ) || special.has_flag( "BLOB" ) ||
                    special.has_flag( "AUTO_NESTED" ) ) {
                    continue;
                }
                // Mutable layouts can only promise their root; their other rooms are
                // eligible when found in an already generated layout.
                const auto tiles = special.get_subtype() == overmap_special_subtype::fixed ?
                                   special.get_terrains() : special.preview_terrains();
                for( const overmap_special_terrain &tile : tiles ) {
                    if( tile.terrain.is_null() || tile.p.z() < min_z || tile.p.z() > max_z ) {
                        continue;
                    }
                    for( const om_direction::type dir : om_direction::all ) {
                        if( match( tile.terrain->get_rotated( dir ) ) ) {
                            placements->push_back( { &special, dir, om_direction::rotate( tile.p, dir ) } );
                        }
                        if( !special.is_rotatable() ) {
                            break;
                        }
                    }
                }
            }
        }
        if( placements->empty() ) {
            continue;
        }

        // Prefer the nearest legal site on this overmap before generating more of the atlas.
        std::vector<point_om_omt> sites;
        sites.reserve( OMAPX * OMAPY );
        for( int y = 2; y < OMAPY - 2; ++y ) {
            for( int x = 2; x < OMAPX - 2; ++x ) {
                const tripoint_om_omt p( x, y, 0 );
                if( !omap.ter( p )->is_road() && !omap.ter( p )->is_highway_reserved() ) {
                    sites.push_back( p.xy() );
                }
            }
        }
        std::stable_sort( sites.begin(), sites.end(), [&]( const point_om_omt & a,
        const point_om_omt & b ) {
            return distance( a ) < distance( b );
        } );
        for( const point_om_omt &site : sites ) {
            const tripoint_om_omt root( site, 0 );
            if( !allowed_site( root ) ) {
                continue;
            }
            for( const placement &entry : *placements ) {
                const tripoint_om_omt p = root + entry.target;
                if( p.xy() != site && ( !overmap::inbounds( p ) || !allowed_site( p ) ) ) {
                    continue;
                }
                if( !omap.place_atlas_start_special( *entry.special, root, entry.rotation ).empty() ) {
                    if( const auto *variant = match( omap.ter( p ) ) ) {
                        return { project_combine( omp, p ), variant->parameters };
                    }
                }
            }
        }
    }
    return { tripoint_abs_omt::invalid, {} };
}

std::pair<tripoint_abs_omt, std::unordered_map<std::string, std::string>>
        start_location::find_player_initial_location_on_outskirts( const point_abs_om &origin ) const
{
    constexpr int radius = 2;
    const bool check_city_constraints = requires_city();
    // Match all variants of this start location, sharing the terrain lookup across overmaps.
    std::unordered_map<oter_id, const omt_types_parameters *> targets;
    const auto find_target = [&]( const oter_id & terrain ) -> const omt_types_parameters * {
        auto [target, inserted] = targets.try_emplace( terrain, nullptr );
        if( inserted )
        {
            const auto it = std::find_if( _locations.begin(), _locations.end(),
            [&]( const omt_types_parameters & variant ) {
                return is_ot_match( variant.omt, terrain, variant.omt_type );
            } );
            if( it != _locations.end() ) {
                target->second = &*it;
            }
        }
        return target->second;
    };
    const auto shelter_start = [&]() -> std::optional<int> {
        if( check_city_constraints )
        {
            return std::nullopt;
        }
        for( const int z : { 0, -1 } )
        {
            if( !constraints_.allowed_z_levels.contains( z ) ) {
                continue;
            }
            const oter_type_str_id &type = z == 0 ? oter_type_shelter : oter_type_shelter_under;
            if( !type.is_valid() ) {
                continue;
            }
            // A modded exact-rotation start must match the shelter whichever way it faces.
            if( std::all_of( om_direction::all.begin(), om_direction::all.end(),
            [&]( om_direction::type dir ) {
            return find_target( type->get_rotated( dir ) ) != nullptr;
            } ) ) {
                return z;
            }
        }
        return std::nullopt;
    }();
    for( const point_abs_om &omp : closest_points_first( origin, radius ) ) {
        overmap &omap = overmap_buffer.get( omp );
        std::vector<std::pair<tripoint_om_omt, const omt_types_parameters *>> candidates;
        for( int z = std::max( -OVERMAP_DEPTH, constraints_.allowed_z_levels.min );
             z <= std::min( OVERMAP_HEIGHT, constraints_.allowed_z_levels.max ); ++z ) {
            for( int y = 0; y < OMAPY; ++y ) {
                for( int x = 0; x < OMAPX; ++x ) {
                    const tripoint_om_omt p( x, y, z );
                    const omt_types_parameters *target = find_target( omap.ter( p ) );
                    if( !target || !omap.is_far_from_city( p ) ) {
                        continue;
                    }
                    if( !check_city_constraints || std::any_of( omap.cities.begin(), omap.cities.end(),
                    [&]( const city & candidate ) {
                    return can_belong_to_city( p, candidate );
                    } ) ) {
                        candidates.emplace_back( p, target );
                    }
                }
            }
        }
        if( !candidates.empty() ) {
            const auto &chosen = random_entry( candidates );
            return { project_combine( omp, chosen.first ), chosen.second->parameters };
        }
        // Ordinary shelters spawn close to towns. Create the same shelter and
        // preserve the selected scenario parameters when one is needed farther out.
        if( shelter_start ) {
            const tripoint_om_omt site = omap.place_outskirts_shelter();
            if( !site.is_invalid() ) {
                const tripoint_om_omt p( site.xy(), *shelter_start );
                if( const auto *target = find_target( omap.ter( p ) ) ) {
                    return { project_combine( omp, p ), target->parameters };
                }
            }
        }
    }
    return { tripoint_abs_omt::invalid, {} };
}

std::pair<tripoint_abs_omt, std::unordered_map<std::string, std::string>>
        start_location::find_player_initial_location( const point_abs_om &origin ) const
{
    // Spiral out from the world origin, creating overmaps as necessary.
    constexpr int radius = 3;
    const omt_types_parameters chosen_target = random_target();
    for( const point_abs_om &omp : closest_points_first( origin, radius ) ) {
        overmap &omap = overmap_buffer.get( omp );
        const tripoint_om_omt omtstart = omap.find_random_omt( std::make_pair( chosen_target.omt,
                                         chosen_target.omt_type ) );
        if( omtstart.raw() != tripoint::min ) {
            return std::make_pair( project_combine( omp, omtstart ), chosen_target.parameters );
        }
    }
    // Should never happen, if it does we messed up.
    popup( _( "Unable to generate a valid starting location %s [%s] in a radius of %d overmaps, please report this failure." ),
           name(), id.str(), radius );
    return std::make_pair( tripoint_abs_omt::invalid, chosen_target.parameters );
}

std::pair<tripoint_abs_omt, std::unordered_map<std::string, std::string>>
        start_location::find_player_initial_location( const city &origin ) const
{
    overmap &omap = overmap_buffer.get( origin.pos_om );
    std::vector<std::pair<tripoint_om_omt, omt_types_parameters>> valid;
    for( const point_om_omt &omp : closest_points_first( origin.pos, origin.size ) ) {
        for( int k = constraints_.allowed_z_levels.min; k <= constraints_.allowed_z_levels.max; k++ ) {
            tripoint_om_omt p( omp, k );
            if( !can_belong_to_city( p, origin ) ) {
                continue;
            }
            auto target_is_ot_match = [&]( const omt_types_parameters & target ) {
                return is_ot_match( target.omt, omap.ter( p ), target.omt_type );
            };
            auto it = std::find_if( _locations.begin(), _locations.end(),
                                    target_is_ot_match );
            if( it != _locations.end() ) {
                valid.emplace_back( p, *it );
            }
        }
    }
    const std::pair<tripoint_om_omt, omt_types_parameters> random_valid = random_entry( valid,
            std::make_pair( tripoint_om_omt::invalid, omt_types_parameters() ) );
    const tripoint_om_omt omtstart = random_valid.first;
    if( omtstart != tripoint_om_omt::min ) {
        return std::make_pair( project_combine( origin.pos_om, omtstart ), random_valid.second.parameters );
    }
    // Should never happen, if it does we messed up.
    popup( _( "Unable to generate a valid starting location %s [%s] in a city [%s], please report this failure." ),
           name(), id.str(), origin.name );
    return std::make_pair( tripoint_abs_omt::invalid, random_valid.second.parameters );
}

void start_location::set_parameters( const tripoint_abs_omt &omtstart,
                                     const std::unordered_map<std::string, std::string> &parameters_to_set ) const
{
    if( parameters_to_set.empty() ) {
        return;
    }
    overmap_buffer.externally_set_args = true;
    std::optional<mapgen_arguments> *maybe_args = overmap_buffer.mapgen_args( omtstart );
    if( !maybe_args ) {
        debugmsg( "No overmap special args at start location." );
        return;
    }
    std::optional<overmap_special_id> s = overmap_buffer.overmap_special_at( omtstart );
    if( !s ) {
        debugmsg( "No overmap special at start location from which to fetch parameters." );
        return;
    }
    const overmap_special &special = **s;
    const mapgen_parameters &params = special.get_params();
    mapgen_arguments args;
    for( const auto &param_to_set : parameters_to_set ) {
        const std::string &param_name_to_set = param_to_set.first;
        const std::string &value_to_set = param_to_set.second;
        auto param_it = params.map.find( param_name_to_set );
        if( param_it == params.map.end() ) {
            debugmsg( "Parameter %s not found", param_name_to_set );
            continue;
        }
        const mapgen_parameter &param = param_it->second;
        if( param.scope() != mapgen_parameter_scope::overmap_special ) {
            debugmsg( "Parameter %s is not of scope overmap_special", param_name_to_set );
            continue;
        }
        std::vector<std::string> possible_values = param.all_possible_values( params );
        auto value_it = std::find( possible_values.begin(), possible_values.end(), value_to_set );
        if( value_it == possible_values.end() ) {
            debugmsg( "Parameter value %s for parameter %s not found", value_to_set, param_name_to_set );
            continue;
        }
        if( *maybe_args ) {
            maybe_args->value().map[param_name_to_set] =
                cata_variant::from_string( param.type(), std::move( *value_it ) );
        } else {
            mapgen_arguments args;
            args.map[param_name_to_set] =
                cata_variant::from_string( param.type(), std::move( *value_it ) );
            *maybe_args = args;
        }
    }
}

void start_location::prepare_map( const tripoint_abs_omt &omtstart ) const
{
    // Now prepare the initial map (change terrain etc.)
    tinymap player_start;
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *player_start.cast_to_map() );
    player_start.load( omtstart, false );
    prepare_map( player_start );
    player_start.save();
}

/** Helper for place_player
 * Flood-fills the area from a given point, then returns the area it found.
 * Considers unpassable tiles passable if they can be bashed down or opened.
 * Will return INT_MAX if it reaches upstairs or map edge.
 * We can't really use map::route here, because it expects a destination
 * Maybe TODO: Allow "picking up" items or parts of bashable furniture
 *             and using them to help with bash attempts.
 */
static int rate_location( map &m, const tripoint_bub_ms &p,
                          const bool must_be_inside, const bool accommodate_npc,
                          const int bash_str, const int attempt,
                          cata::mdarray<int, point_bub_ms> &checked )
{
    const auto invalid_char_pos = [&]( const tripoint_bub_ms & tp ) -> bool {
        return ( must_be_inside && m.is_outside( tp ) ) ||
        m.impassable( tp ) || m.is_divable( tp ) ||
        m.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, tp );
    };

    if( checked[p.x()][p.y()] > 0 || invalid_char_pos( p ) ||
        ( accommodate_npc && invalid_char_pos( p + point::north_west ) ) ) {
        return 0;
    }

    // Vector that will be used as a stack
    std::vector<tripoint_bub_ms> st;
    st.reserve( MAPSIZE_X * MAPSIZE_Y );
    st.push_back( p );

    // If not checked yet and either can be moved into, can be bashed down or opened,
    // add it on the top of the stack.
    const auto maybe_add = [&]( const point_bub_ms & add_p, const tripoint_bub_ms & from ) {
        if( checked[add_p.x()][add_p.y()] >= attempt ) {
            return;
        }

        const tripoint_bub_ms pt( add_p, p.z() );
        if( m.passable_through( pt ) ||
            m.bash_resistance( pt ) <= bash_str ||
            m.open_door( get_avatar(), pt, !m.is_outside( from ), true ) ) {
            st.push_back( pt );
        }
    };

    int area = 0;
    while( !st.empty() ) {
        area++;
        const tripoint_bub_ms cur = st.back();
        st.pop_back();

        checked[cur.x()][cur.y()] = attempt;
        if( cur.x() == 0 || cur.x() == MAPSIZE_X - 1 ||
            cur.y() == 0 || cur.y() == MAPSIZE_Y - 1 ||
            m.has_flag( ter_furn_flag::TFLAG_GOES_UP, cur ) ) {
            return INT_MAX;
        }

        maybe_add( cur.xy() + point::west, cur );
        maybe_add( cur.xy() + point::north, cur );
        maybe_add( cur.xy() + point::east, cur );
        maybe_add( cur.xy() + point::south, cur );
        maybe_add( cur.xy() + point::north_west, cur );
        maybe_add( cur.xy() + point::north_east, cur );
        maybe_add( cur.xy() + point::south_west, cur );
        maybe_add( cur.xy() + point::south_east, cur );
    }

    return area;
}

void start_location::place_player( avatar &you, const tripoint_abs_omt &omtstart ) const
{
    // Need the "real" map with it's inside/outside cache and the like.
    map &here = get_map();
    // Start us off somewhere in the center of the map
    you.set_pos_abs_only( midpoint( project_bounds<coords::ms>( omtstart ) ) );
    here.invalidate_map_cache( here.get_abs_sub().z() );
    here.build_map_cache( here.get_abs_sub().z() );
    const bool must_be_inside = flags().count( "ALLOW_OUTSIDE" ) == 0;
    const bool accommodate_npc = flags().count( "LONE_START" ) == 0;
    ///\EFFECT_STR allows player to start behind less-bashable furniture and terrain
    // TODO: Allow using items here
    const int bash = you.get_str();

    // Remember biggest found location
    // Sometimes it may be impossible to automatically found an ideal location
    // but the player may be more creative than this algorithm and do away with just "good"
    int best_rate = 0;
    tripoint_bub_ms best_spot = you.pos_bub();
    // In which attempt did this area get checked?
    // We can overwrite earlier attempts, but not start in them
    cata::mdarray<int, point_bub_ms> checked = {};

    bool found_good_spot = false;

    //Check if a start_point zone exists first
    const zone_manager &mgr = zone_manager::get_manager();
    for( const auto &i : mgr.get_zones() ) {
        const zone_data &zone = i.get();
        if( zone.get_type() == zone_type_ZONE_START_POINT ) {
            if( here.inbounds( zone.get_center_point() ) ) {
                found_good_spot = true;
                best_spot = here.get_bub( zone.get_center_point() );
                break;
            }
        }
    }

    // Otherwise, find a random starting spot

    int tries = 0;
    const auto check_spot = [&]( const tripoint_bub_ms & pt ) {
        ++tries;
        const int rate = rate_location( here, pt, must_be_inside, accommodate_npc, bash, tries,
                                        checked );
        if( best_rate < rate ) {
            best_rate = rate;
            best_spot = pt;
            if( rate == INT_MAX ) {
                return true;
            }
        }
        return false;
    };

    while( !found_good_spot && tries < 100 ) {
        tripoint_bub_ms rand_point( HALF_MAPSIZE_X + rng( 0, SEEX * 2 - 1 ),
                                    HALF_MAPSIZE_Y + rng( 0, SEEY * 2 - 1 ),
                                    you.posz() );
        found_good_spot = check_spot( rand_point );
    }
    // If we haven't got a good location by now, screw it and brute force it
    // This only happens in exotic locations (deep of a science lab), but it does happen
    if( !found_good_spot ) {
        tripoint_bub_ms tmp = you.pos_bub();
        int &x = tmp.x();
        int &y = tmp.y();
        for( x = 0; x < MAPSIZE_X; x++ ) {
            for( y = 0; y < MAPSIZE_Y && !found_good_spot; y++ ) {
                found_good_spot = check_spot( tmp );
            }
        }
    }

    you.setpos( here, best_spot );

    if( !found_good_spot ) {
        debugmsg( "Could not find a good starting place for character" );
    }
}

void start_location::burn( const tripoint_abs_omt &omtstart, const size_t count,
                           const int rad ) const
{
    tinymap m;
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *m.cast_to_map() );
    m.load( omtstart, false );
    m.build_outside_cache( m.get_abs_sub().z() );
    point_bub_ms player_pos = get_player_character().pos_bub().xy();
    const point_bub_ms u( player_pos.x() % HALF_MAPSIZE_X, player_pos.y() % HALF_MAPSIZE_Y );
    std::vector<tripoint_omt_ms> valid;
    for( const tripoint_omt_ms &p : m.points_on_zlevel() ) {
        if( !( m.has_flag_ter( ter_furn_flag::TFLAG_DOOR, p ) ||
               m.has_flag_ter( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, p ) ||
               m.is_outside( p ) ||
               ( p.x() >= u.x() - rad && p.x() <= u.x() + rad && p.y() >= u.y() - rad &&
                 p.y() <= u.y() + rad ) ) ) {
            if( m.has_flag( ter_furn_flag::TFLAG_FLAMMABLE, p ) ||
                m.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, p ) ) {
                valid.push_back( p );
            }
        }
    }
    std::shuffle( valid.begin(), valid.end(), rng_get_engine() );
    for( size_t i = 0; i < std::min( count, valid.size() ); i++ ) {
        m.add_field( valid[i], fd_fire, 3 );
    }
    m.save();
}

void start_location::add_map_extra( const tripoint_abs_omt &omtstart,
                                    const map_extra_id &map_extra ) const
{
    tinymap m;
    m.load( omtstart, false );

    MapExtras::apply_function( map_extra, m, omtstart );

    m.save();
}

void start_location::handle_heli_crash( avatar &you ) const
{
    for( const bodypart_id &bp : you.get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( bp == bodypart_id( "head" ) || bp == bodypart_id( "torso" ) ) {
            continue;// Skip head + torso for balance reasons.
        }
        const int roll = static_cast<int>( rng( 1, 8 ) );
        switch( roll ) {
            // Damage + Bleed
            case 1:
            case 2:
                you.add_effect( effect_bleed, 6_minutes, bp );
                [[fallthrough]];
            case 3:
            case 4:
            // Just damage
            case 5: {
                const int maxHp = you.get_hp_max( bp );
                // Body part health will range from 33% to 66% with occasional bleed
                const int dmg = static_cast<int>( rng( maxHp / 3, maxHp * 2 / 3 ) );
                you.apply_damage( nullptr, bp, dmg );
                break;
            }
            // No damage
            default:
                break;
        }
    }
}

static void add_monsters( const tripoint_abs_omt &omtstart, const mongroup_id &type,
                          float expected_points )
{
    tinymap m;
    m.load( omtstart, false );
    // map::place_spawns internally multiplies density by rng(10, 50)
    const float density = expected_points / ( ( 10 + 50 ) / 2.0 );
    m.place_spawns( type, 1, point_omt_ms::zero, point_omt_ms( SEEX * 2 - 1, SEEY * 2 - 1 ),
                    omtstart.z(),
                    density );
    m.save();
}

void start_location::surround_with_monsters(
    const tripoint_abs_omt &omtstart, const mongroup_id &type, float expected_points ) const
{
    for( const tripoint_abs_omt &p : points_in_radius( omtstart, 1 ) ) {
        if( p != omtstart ) {
            add_monsters( p, type, roll_remainder( expected_points / 8.0f ) );
        }
    }
}

void start_locations::load( const JsonObject &jo, const std::string &src )
{
    all_start_locations.load( jo, src );
}

void start_locations::finalize_all()
{
    all_start_locations.finalize();
}

void start_locations::check_consistency()
{
    all_start_locations.check();
}

void start_locations::reset()
{
    all_start_locations.reset();
}

const std::vector<start_location> &start_locations::get_all()
{
    return all_start_locations.get_all();
}
