#include "north_america_elevation.h"

#include <cstdlib>
#include <zconf.h>
#include <zlib.h>
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "calendar.h"
#include "cata_path.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "debug.h"
#include "filesystem.h"
#include "lru_cache.h"
#include "map.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "mapgendata.h"
#include "native_file_path.h"
#include "north_america.h"
#include "omdata.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "point.h"
#include "regional_climate.h"
#include "submap.h"
#include "type_id.h"
#include "vehicle.h"
#include "vpart_position.h"

static const oter_type_str_id oter_type_hw_road( "hw_road" );
static const oter_type_str_id oter_type_road_nesw_manhole( "road_nesw_manhole" );

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtfloor_no_roof( "t_dirtfloor_no_roof" );
static const ter_str_id ter_t_railroad_rubble( "t_railroad_rubble" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );

namespace north_america
{
namespace
{
constexpr int grid_width = 5671;
constexpr int grid_height = 2341;
constexpr std::size_t grid_bytes = 2 * grid_width * grid_height;
constexpr double south = 6.0 + 1.0 / 120.0;
constexpr double west = -195.0 + 1.0 / 120.0;
constexpr double samples_per_degree = 30.0;
constexpr double tropopause_m = 11000.0;
constexpr double lapse_rate = 0.0065;

bool read_compressed_grid( std::istream &input, std::vector<std::uint8_t> &bytes )
{
    z_stream stream{};
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
    const int initialized = inflateInit2( &stream, MAX_WBITS | 16 );
#pragma GCC diagnostic pop
    if( initialized != Z_OK ) {
        throw std::runtime_error( "could not initialize gzip elevation reader" );
    }
    const on_out_of_scope cleanup( [&stream]() {
        inflateEnd( &stream );
    } );
    std::array<Bytef, 32768> buffer;
    std::array<char, 8> signature{};
    Bytef extra;
    stream.next_out = reinterpret_cast<Bytef *>( signature.data() );
    stream.avail_out = signature.size();
    while( true ) {
        if( stream.avail_in == 0 ) {
            input.read( reinterpret_cast<char *>( buffer.data() ), buffer.size() );
            stream.next_in = buffer.data();
            stream.avail_in = static_cast<uInt>( input.gcount() );
        }
        const int result = inflate( &stream, Z_NO_FLUSH );
        if( result != Z_OK && result != Z_STREAM_END ) {
            throw std::runtime_error( stream.msg ? stream.msg : "incomplete gzip elevation data" );
        }
        if( stream.total_out > signature.size() + grid_bytes ) {
            return false;
        }
        if( stream.avail_out == 0 ) {
            if( bytes.empty() ) {
                if( std::string_view( signature.data(), signature.size() ) != "CCBDEM1\n" ) {
                    return false;
                }
                bytes.resize( grid_bytes );
                stream.next_out = bytes.data();
                stream.avail_out = static_cast<uInt>( bytes.size() );
            } else {
                // Leave room to consume the gzip trailer and detect excess output.
                stream.next_out = &extra;
                stream.avail_out = 1;
            }
        }
        if( result == Z_STREAM_END ) {
            return stream.total_out == signature.size() + grid_bytes;
        }
    }
}

struct elevation_grid {
    std::vector<std::uint8_t> bytes;

    elevation_grid() {
        const cata_path directory = PATH_INFO::datadir_path() / "raw";
        const cata_path compressed = directory / "north_america.elevation.gz";
        const cata_path path = file_exist( compressed ) ? compressed :
                               directory / "north_america.elevation";
        try {
            std::ifstream input( native_file_path( path.get_unrelative_path() ), std::ios::binary );
            if( !input ) {
                throw std::runtime_error( "opening elevation file failed" );
            }
            std::array<char, 2> header{};
            if( !input.read( header.data(), header.size() ) ) {
                return;
            }
            input.seekg( 0 );
            std::vector<std::uint8_t> data;
            if( header[0] == '\x1f' && header[1] == '\x8b' ) {
                if( read_compressed_grid( input, data ) ) {
                    bytes = std::move( data );
                }
                return;
            }
            std::array<char, 8> signature{};
            if( !input.read( signature.data(), signature.size() ) ||
                std::string_view( signature.data(), signature.size() ) != "CCBDEM1\n" ) {
                return;
            }
            data.resize( grid_bytes );
            if( input.read( reinterpret_cast<char *>( data.data() ), data.size() ) ) {
                bytes = std::move( data );
            }
        } catch( const std::exception &err ) {
            debugmsg( "Failed to read elevation data from \"%s\": %s",
                      path.generic_u8string().c_str(), err.what() );
        }
    }

    int elevation_at( const point &position ) const {
        const std::size_t index = 2 * ( position.y * grid_width + position.x );
        const int raw = bytes[index] | ( bytes[index + 1] << 8 );
        return raw < 32768 ? raw : raw - 65536;
    }

    int land_elevation_at( const point &position ) const {
        const int raw = elevation_at( position );
        if( raw >= 0 ) {
            return raw;
        }
        static thread_local lru_cache<point, int> cache;
        constexpr int uncached = std::numeric_limits<int>::min();
        if( const int cached = cache.get( position, uncached ); cached != uncached ) {
            return cached;
        }
        const auto node_is_ocean = []( const point & p ) {
            return is_ocean_at( position_at( { south + p.y / samples_per_degree,
                                               west + p.x / samples_per_degree } ) );
        };
        if( node_is_ocean( position ) ) {
            cache.insert( 16384, position, 0 );
            return 0;
        }
        constexpr std::size_t max_small_component = 12;
        std::vector<point> comp{ position };
        std::size_t head = 0;
        bool touches_ocean = false;
        bool exceeded = false;
        std::optional<int> min_nonneg;
        while( head < comp.size() && !exceeded ) {
            const point cur = comp[head++];
            for( int dy = -1; dy <= 1 && !exceeded; ++dy ) {
                for( int dx = -1; dx <= 1; ++dx ) {
                    if( dx == 0 && dy == 0 ) {
                        continue;
                    }
                    const point nb = cur + point( dx, dy );
                    if( nb.x < 0 || nb.y < 0 || nb.x >= grid_width || nb.y >= grid_height ) {
                        continue;
                    }
                    const int nb_val = elevation_at( nb );
                    if( nb_val >= 0 ) {
                        min_nonneg = min_nonneg ? std::min( *min_nonneg, nb_val ) : nb_val;
                        continue;
                    }
                    if( node_is_ocean( nb ) ) {
                        touches_ocean = true;
                        continue;
                    }
                    if( std::find( comp.begin(), comp.end(), nb ) == comp.end() ) {
                        comp.push_back( nb );
                        if( comp.size() > max_small_component ) {
                            exceeded = true;
                            break;
                        }
                    }
                }
            }
        }
        if( exceeded || ( !touches_ocean && comp.size() > 6 ) ) {
            for( const point &p : comp ) {
                cache.insert( 16384, p, elevation_at( p ) );
            }
            return raw;
        }
        const int fixed = touches_ocean ? 0 : min_nonneg.value_or( 0 );
        for( const point &p : comp ) {
            cache.insert( 16384, p, fixed );
        }
        return fixed;
    }
};

const elevation_grid &grid()
{
    static const elevation_grid data;
    return data;
}

double interpolate( double a, double b, double fraction )
{
    return a + ( b - a ) * fraction;
}

bool foundation_terrain( ter_id id )
{
    const ter_t &terrain = id.obj();
    static const int wall_group = get_connect_group( "WALL" ).index;
    // Only structural building doors/windows joined to walls anchor leveled foundations;
    // freestanding pasture/yard fence gates follow natural terrain instead.
    const bool structural_opening = ( terrain.has_flag( ter_furn_flag::TFLAG_DOOR ) ||
                                      terrain.has_flag( ter_furn_flag::TFLAG_WINDOW ) ) &&
                                    terrain.connect_to_groups.test( wall_group );
    return !terrain.has_flag( ter_furn_flag::TFLAG_NATURAL_UNDERGROUND ) &&
           !terrain.has_flag( ter_furn_flag::TFLAG_TREE ) &&
           !terrain.has_flag( ter_furn_flag::TFLAG_YOUNG ) &&
           !terrain.has_flag( ter_furn_flag::TFLAG_SHRUB ) &&
           ( terrain.has_flag( ter_furn_flag::TFLAG_INDOORS ) ||
             terrain.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) ||
             structural_opening );
}

bool entrance_terrain( ter_id id )
{
    return foundation_terrain( id ) &&
           ( id->has_flag( ter_furn_flag::TFLAG_DOOR ) ||
             id->has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR ) ||
             ( !id->close.is_null() && id->close.obj().has_flag( ter_furn_flag::TFLAG_DOOR ) ) );
}

bool transport_terrain( ter_id id )
{
    return ( id->has_flag( ter_furn_flag::TFLAG_ROAD ) && !foundation_terrain( id ) ) ||
           id->has_flag( ter_furn_flag::TFLAG_RAIL );
}

bool natural_surface( ter_id id )
{
    return id->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
           id->has_flag( ter_furn_flag::TFLAG_TREE ) ||
           id->has_flag( ter_furn_flag::TFLAG_YOUNG ) ||
           id->has_flag( ter_furn_flag::TFLAG_SHRUB );
}

int to_centimetres( double metres )
{
    return static_cast<int>( std::lround( metres * 100.0 ) );
}

double smoothstep01( double t )
{
    const double clamped = std::clamp( t, 0.0, 1.0 );
    return clamped * clamped * ( 3.0 - 2.0 * clamped );
}
} // namespace

bool is_dirt_road_omt( const oter_id &omt )
{
    if( !omt || omt->has_flag( oter_flags::bridge ) ) {
        return false;
    }
    const std::string &tid = omt->get_type_id().str();
    if( tid.find( "subway" ) != std::string::npos ) {
        return false;
    }
    const oter_travel_cost_type cost = omt->get_travel_cost_type();
    if( omt->is_linear() && ( cost == oter_travel_cost_type::dirt_road ||
                              cost == oter_travel_cost_type::trail ||
                              tid.find( "rural_road" ) != std::string::npos ||
                              tid.find( "dirt_road" ) != std::string::npos ||
                              tid.find( "forest_trail" ) != std::string::npos ) ) {
        return true;
    }
    return tid == "dirt_road_farm_parking" || tid == "godco_enter";
}

template<typename SampleFn>
static std::optional<double> interpolate_grid( regional_climate::coordinates location,
        SampleFn &&sample )
{
    const elevation_grid &data = grid();
    if( data.bytes.empty() || !std::isfinite( location.latitude ) ||
        !std::isfinite( location.longitude ) ) {
        return std::nullopt;
    }
    // The western section includes the Aleutians on the other side of the date line.
    const double longitude = location.longitude > 0.0 ? location.longitude - 360.0 : location.longitude;
    const double x = ( longitude - west ) * samples_per_degree;
    const double y = ( location.latitude - south ) * samples_per_degree;
    if( x < 0 || y < 0 || x > grid_width - 1 || y > grid_height - 1 ) {
        return std::nullopt;
    }
    const int column = std::min( static_cast<int>( x ), grid_width - 2 );
    const int row = std::min( static_cast<int>( y ), grid_height - 2 );
    const double a = interpolate( sample( data, point( column, row ) ),
                                  sample( data, point( column + 1, row ) ), x - column );
    const double b = interpolate( sample( data, point( column, row + 1 ) ),
                                  sample( data, point( column + 1, row + 1 ) ), x - column );
    return interpolate( a, b, y - row );
}

std::optional<double> dem_elevation( regional_climate::coordinates location )
{
    return interpolate_grid( location, []( const elevation_grid & data, const point & p ) {
        return data.elevation_at( p );
    } );
}

std::optional<double> dem_elevation( point_abs_ms position )
{
    return dem_elevation( location( position ) );
}

std::optional<double> land_elevation( regional_climate::coordinates location )
{
    return interpolate_grid( location, []( const elevation_grid & data, const point & p ) {
        return data.land_elevation_at( p );
    } );
}

std::optional<double> land_elevation( point_abs_ms position )
{
    return land_elevation( location( position ) );
}

bool elevation_active()
{
    return active() && !grid().bytes.empty();
}

static terrain water_terrain_at( point_abs_omt tile )
{
    constexpr int width = 32;
    constexpr int set_count = 32;
    constexpr int way_count = 4;
    struct chunk_slot {
        point key;
        std::vector<terrain> tiles;
        std::uint64_t stamp = 0;
        bool valid = false;
    };
    static thread_local std::array<chunk_slot, set_count *way_count> cache;
    static thread_local std::uint64_t tick = 0;
    static thread_local chunk_slot *last_chunk = nullptr;

    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), width ) * width;
    const point offset = tile.raw() - bucket;
    if( last_chunk != nullptr && last_chunk->valid && last_chunk->key == bucket ) {
        return last_chunk->tiles[offset.y * width + offset.x];
    }
    const std::size_t set_idx =
        ( static_cast<unsigned int>( bucket.x ) * 73856093u ^
          static_cast<unsigned int>( bucket.y ) * 19349663u ) & ( set_count - 1 );
    const std::size_t base = set_idx * way_count;
    chunk_slot *target = &cache[base];
    for( int w = 0; w < way_count; ++w ) {
        chunk_slot &slot = cache[base + w];
        if( slot.valid && slot.key == bucket ) {
            slot.stamp = ++tick;
            last_chunk = &slot;
            return slot.tiles[offset.y * width + offset.x];
        }
        if( !slot.valid || ( target->valid && slot.stamp < target->stamp ) ) {
            target = &slot;
        }
    }
    target->key = bucket;
    target->tiles = raster( point_abs_omt( bucket ), width, width );
    target->stamp = ++tick;
    target->valid = true;
    last_chunk = target;
    return target->tiles[offset.y * width + offset.x];
}

static double surface_corner( point_abs_omt corner )
{
    struct corner_sample {
        point_abs_omt key;
        double height = 0;
        bool initialized = false;
    };
    static thread_local std::array<corner_sample, 65536> cache;
    corner_sample &sample = cache[std::hash<point_abs_omt> {}( corner ) % cache.size()];
    if( sample.initialized && sample.key == corner ) {
        return sample.height;
    }
    const point_abs_ms position = project_to<coords::ms>( corner );
    std::optional<water_level> water;
    std::optional<water_level> river;
    bool sampled_river = false;
    for( int y = -1; y <= 0; ++y ) {
        for( int x = -1; x <= 0; ++x ) {
            const point_abs_omt adjacent = corner + point( x, y );
            const terrain kind = water_terrain_at( adjacent );
            if( kind == terrain::land ) {
                continue;
            }
            const point_abs_ms center = project_to<coords::ms>( adjacent ) + point( SEEX, SEEY );
            std::optional<water_level> level;
            if( kind == terrain::ocean ) {
                level = water_level{ 0.0, true };
            } else if( kind == terrain::river ) {
                if( !sampled_river ) {
                    river = water_surface_elevation( position );
                    sampled_river = true;
                }
                level = river ? river : water_surface_elevation( center );
            } else {
                level = water_surface_elevation( center );
            }
            if( level && ( !water || level->metres < water->metres ) ) {
                water = level;
            }
        }
    }
    sample = { corner, water ? water->metres : land_elevation( position ).value_or( 0.0 ), true };
    return sample.height;
}

double surface_elevation( point_abs_ms position )
{
    // A shoreline vertex has one height shared by the land and water cells.
    constexpr int span = SEEX * 2;
    struct terrain_cell {
        point_abs_omt key;
        std::array<double, 4> heights{};
        bool initialized = false;
    };
    static thread_local std::array<terrain_cell, 65536> cache;
    const point_abs_omt tile = project_to<coords::omt>( position );
    terrain_cell &entry = cache[std::hash<point_abs_omt> {}( tile ) % cache.size()];
    const point_abs_ms start = project_to<coords::ms>( tile );
    if( !entry.initialized || entry.key != tile ) {
        entry.key = tile;
        entry.initialized = true;
        entry.heights = {{
                surface_corner( tile ), surface_corner( tile + point::east ),
                surface_corner( tile + point::south ), surface_corner( tile + point::south_east )
            }
        };
    }
    const point offset = position.raw() - start.raw();
    const double x = static_cast<double>( offset.x ) / span;
    const double y = static_cast<double>( offset.y ) / span;
    return interpolate( interpolate( entry.heights[0], entry.heights[1], x ),
                        interpolate( entry.heights[2], entry.heights[3], x ), y );
}

double altitude_at( const tripoint_abs_ms &position )
{
    return surface_elevation( position.xy() ) + position.z() * floor_height_m;
}

double road_edge_grade( point_abs_omt from, point_abs_omt to )
{
    const point_abs_ms start = project_to<coords::ms>( from ) + point( SEEX, SEEY );
    const point delta = project_to<coords::ms>( to ).raw() -
                        project_to<coords::ms>( from ).raw();
    const double run = std::hypot( delta.x, delta.y );
    if( run == 0.0 ) {
        return 0.0;
    }
    // A cardinal edge crosses two linear halves of the bilinear atlas cells.
    const int samples = delta.x == 0 || delta.y == 0 ? 2 : 8;
    double previous = surface_elevation( start );
    double steepest = 0.0;
    for( int i = 1; i <= samples; ++i ) {
        const double t = static_cast<double>( i ) / samples;
        const point offset( std::lround( delta.x * t ), std::lround( delta.y * t ) );
        const double height = surface_elevation( start + offset );
        steepest = std::max( steepest, std::abs( height - previous ) * samples / run );
        previous = height;
    }
    return steepest;
}

static point_abs_ms overmap_tile_center( point_abs_omt location )
{
    return project_to<coords::ms>( location ) + point( SEEX, SEEY );
}

double altitude_at( const tripoint_abs_omt &position )
{
    return altitude_at( tripoint_abs_ms( overmap_tile_center( position.xy() ), position.z() ) );
}

static std::optional<point_abs_ms> special_foundation_center( const tripoint_abs_omt &origin )
{
    // All OMTs of a placed special share the same argument slot, even if the
    // special has no arguments. Adjacent copies of a building have separate slots.
    auto *const instance = overmap_buffer.mapgen_args( origin );
    if( !instance ) {
        return std::nullopt;
    }
    const overmap_with_local_coords owner = overmap_buffer.get_existing_om_global( origin );
    if( !owner ) {
        return std::nullopt;
    }
    std::vector<tripoint_om_omt> pending{ owner.local };
    std::set<tripoint_om_omt> seen{ owner.local };
    const bool building = owner.om->ter( owner.local )->get_travel_cost_type() ==
                          oter_travel_cost_type::structure;
    point lo = owner.local.xy().raw();
    point hi = lo;
    for( std::size_t i = 0; i < pending.size(); ++i ) {
        const tripoint_om_omt p = pending[i];
        lo.x = std::min( lo.x, p.x() );
        lo.y = std::min( lo.y, p.y() );
        hi.x = std::max( hi.x, p.x() );
        hi.y = std::max( hi.y, p.y() );
        for( const point &step : four_cardinal_directions ) {
            const tripoint_om_omt next = p + step;
            // A farm's fields share its argument slot, but not the farmhouse's foundation.
            if( owner.om->mapgen_args( next ) == instance &&
                ( !building || owner.om->ter( next )->get_travel_cost_type() ==
                  oter_travel_cost_type::structure ) && seen.insert( next ).second ) {
                pending.push_back( next );
            }
        }
    }
    if( pending.size() == 1 ) {
        return std::nullopt;
    }
    const point middle = ( lo + hi - owner.local.xy().raw() * 2 ) * SEEX;
    return overmap_tile_center( origin.xy() ) + middle;
}

void grade_generated_surface( mapgendata &dat )
{
    if( dat.zlevel() != 0 || !elevation_active() ) {
        return;
    }
    map &here = dat.m;
    constexpr int width = 2 * SEEX;
    constexpr int height = 2 * SEEY;
    const oter_id terrain = dat.terrain_type();
    const bool dirt_road_omt = is_dirt_road_omt( terrain );
    const auto transport = [&]( const tripoint_bub_ms & p ) {
        const ter_id id = here.ter( p );
        if( transport_terrain( id ) ) {
            return true;
        }
        return dirt_road_omt && ( id == ter_t_dirt.id() ||
                                  id == ter_t_dirtfloor_no_roof.id() ||
                                  id == ter_t_railroad_rubble.id() );
    };
    if( terrain->has_flag( oter_flags::bridge ) || terrain->is_highway_special() ) {
        return; // Elevated decks and abutments keep their existing structural levels.
    }

    const point middle( SEEX, SEEY );
    std::vector<point> arms;
    if( terrain->is_linear() || terrain->get_type_id() == oter_type_road_nesw_manhole ) {
        for( const om_direction::type direction : om_direction::all ) {
            if( !terrain->is_linear() || om_lines::has_segment( terrain->get_line(), direction ) ) {
                const point step = om_direction::displace( direction ).raw();
                arms.emplace_back( step.x * SEEX, step.y * SEEY );
            }
        }
    }

    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const point_abs_omt tile_pos = dat.pos().xy();
    const auto exact_tile_elevation = [tile_pos]( double lx, double ly ) {
        const double x0 = std::floor( lx );
        const double y0 = std::floor( ly );
        const double fx = lx - x0;
        const double fy = ly - y0;
        const point_abs_ms p00 = project_to<coords::ms>( tile_pos ) + point( static_cast<int>( x0 ),
                                 static_cast<int>( y0 ) );
        if( fx == 0.0 && fy == 0.0 ) {
            return surface_elevation( p00 );
        }
        const double h00 = surface_elevation( p00 );
        const double h10 = surface_elevation( p00 + point::east );
        const double h01 = surface_elevation( p00 + point::south );
        const double h11 = surface_elevation( p00 + point::south_east );
        return interpolate( interpolate( h00, h10, fx ), interpolate( h01, h11, fx ), fy );
    };
    const auto is_lot_terrace_ter = [&]( ter_id id ) {
        return ( !foundation_terrain( id ) && id->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
                 !id->has_flag( ter_furn_flag::TFLAG_RAIL ) ) ||
               id == ter_t_dirtfloor_no_roof.id();
    };
    const auto is_road_like_omt = []( const oter_id & omt ) {
        if( !omt || omt->has_flag( oter_flags::bridge ) ) {
            return false;
        }
        return omt->is_road() || is_dirt_road_omt( omt ) ||
               omt->get_type_id().str().find( "atlas_avenue_flank" ) != std::string::npos;
    };
    const std::string &terrain_name = terrain->get_type_id().str();
    const std::string &terrain_mapgen = terrain->get_mapgen_id();
    const bool is_commercial_or_lot = [&]() {
        static constexpr std::array<std::string_view, 18> keys = {{
                "parking", "s_lot", "s_gas", "restaurant", "diner", "store",
                "supermarket", "megastore", "mall", "shopping", "plaza",
                "cardealer", "garage", "motel", "bank", "warehouse",
                "factory", "hospital"
            }
        };
        return std::any_of( keys.begin(), keys.end(), [&]( std::string_view k ) {
            return terrain_name.find( k ) != std::string::npos ||
                   terrain_mapgen.find( k ) != std::string::npos;
        } );
    }
    ();
    const bool divided = terrain->get_type_id() == oter_type_hw_road;
    const point median_offset = divided ? om_direction::displace( terrain->get_dir() ).raw() :
                                point::zero;
    const bool airfield = string_starts_with( terrain_name, "helipad" ) ||
                          string_starts_with( terrain_name, "runway" );
    const std::optional<point_abs_ms> pad_center = airfield ?
            special_foundation_center( dat.pos() ) : std::nullopt;
    const int pad_height = airfield ? to_centimetres( surface_elevation(
                               pad_center.value_or( origin + middle ) ) ) : 0;
    constexpr int area = width * height;
    std::array<bool, area> covered{};
    std::array<bool, area> is_terrace{};
    std::array<bool, area> is_lot_leveled{};
    std::array<double, area> terrace_height_m{};
    std::array<int, area> comp_id{};
    comp_id.fill( -1 );
    std::vector<double> comp_height_m;
    const auto local = []( point p ) {
        return p.x >= 0 && p.x < width && p.y >= 0 && p.y < height;
    };
    const auto key = []( point p ) {
        return p.y * width + p.x;
    };
    const auto at = []( point p ) {
        return tripoint_bub_ms( p.x, p.y, 0 );
    };
    std::optional<point_abs_ms> special_center;
    bool checked_special = false;
    const bool allow_lot_terrace = arms.empty() && !divided && !airfield &&
                                   !is_road_like_omt( terrain );
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const point start( x, y );
            if( covered[key( start )] || here.get_surface_grade( at( start ) ) ) {
                continue;
            }

            if( airfield && transport( at( start ) ) ) {
                here.set_surface_grade( at( start ), { pad_height, 0 } );
                continue;
            }
            if( divided && transport( at( start ) ) ) {
                const point centerline( median_offset.y == 0 ? SEEX + median_offset.x *SEEX : x,
                                        median_offset.x == 0 ? SEEY + median_offset.y *SEEY : y );
                const int elevation = to_centimetres( surface_elevation( origin + centerline ) );
                here.set_surface_grade( at( start ), { elevation, 0 } );
                continue;
            }
            if( !arms.empty() && transport( at( start ) ) ) {
                const point offset = start - middle;
                const auto arm_candidate = [&]( const point & arm ) {
                    const int along = std::clamp( arm.x != 0 ? offset.x : offset.y,
                                                  std::min( 0, arm.x + arm.y ),
                                                  std::max( 0, arm.x + arm.y ) );
                    return middle + ( arm.x != 0 ? point( along, 0 ) : point( 0, along ) );
                };
                if( arms.size() == 2 && arms[0] + arms[1] != point::zero ) {
                    // Blend smoothly across inner/outer 90-degree corners while preserving exact OMT mouth seams.
                    const point u0( arms[0].x / SEEX, arms[0].y / SEEX );
                    const point u1( arms[1].x / SEEX, arms[1].y / SEEX );
                    const int along0 = std::clamp( offset.x * u0.x + offset.y * u0.y, 0, SEEX );
                    const int along1 = std::clamp( offset.x * u1.x + offset.y * u1.y, 0, SEEX );
                    const point c0 = middle + u0 * along0;
                    const point c1 = middle + u1 * along1;
                    const double h0 = exact_tile_elevation( c0.x, c0.y );
                    const double h1 = exact_tile_elevation( c1.x, c1.y );
                    const double w0 = smoothstep01( static_cast<double>( along0 - along1 ) / 8.0 + 0.5 );
                    here.set_surface_grade( at( start ), { to_centimetres( interpolate( h1, h0, w0 ) ), 0 } );
                    continue;
                }
                if( arms.size() >= 3 ) {
                    double weighted_h = 0.0;
                    double total_w = 0.0;
                    for( const point &arm : arms ) {
                        const point cand = arm_candidate( arm );
                        const point d = cand - start;
                        const double d2 = static_cast<double>( d.x * d.x + d.y * d.y );
                        const double w = 1.0 / ( d2 * d2 + 0.25 );
                        weighted_h += w * surface_elevation( origin + cand );
                        total_w += w;
                    }
                    const int elevation = to_centimetres( weighted_h / total_w );
                    here.set_surface_grade( at( start ), { elevation, 0 } );
                    continue;
                }
                double distance = std::numeric_limits<double>::max();
                point projected = middle;
                for( const point &arm : arms ) {
                    const point candidate = arm_candidate( arm );
                    const point d = candidate - start;
                    const double sq = d.x * d.x + d.y * d.y;
                    if( sq < distance ) {
                        distance = sq;
                        projected = candidate;
                    }
                }
                const int elevation = to_centimetres( surface_elevation( origin + projected ) );
                here.set_surface_grade( at( start ), { elevation, 0 } );
                continue;
            }

            const ter_id start_ter = here.ter( at( start ) );
            const bool start_found = foundation_terrain( start_ter );
            const bool start_lot = allow_lot_terrace && is_lot_terrace_ter( start_ter );
            if( !start_found && !start_lot ) {
                continue;
            }
            if( !checked_special ) {
                special_center = special_foundation_center( dat.pos() );
                checked_special = true;
            }
            std::vector<point> footprint{ start };
            std::vector<point> foundation_cells;
            std::vector<point> lot_cells;
            covered[key( start )] = true;
            point lo = start;
            point hi = start;
            point bldg_lo( width, height );
            point bldg_hi = point::north_west;
            std::vector<point> landings;
            std::optional<point> entrance;
            int entrances = 0;
            int paved_non_sidewalk = 0;
            for( std::size_t i = 0; i < footprint.size(); ++i ) {
                const point p = footprint[i];
                const ter_id p_ter = here.ter( at( p ) );
                const bool p_found = foundation_terrain( p_ter );
                if( p_found ) {
                    foundation_cells.push_back( p );
                    bldg_lo.x = std::min( bldg_lo.x, p.x );
                    bldg_lo.y = std::min( bldg_lo.y, p.y );
                    bldg_hi.x = std::max( bldg_hi.x, p.x );
                    bldg_hi.y = std::max( bldg_hi.y, p.y );
                } else {
                    lot_cells.push_back( p );
                    if( p_ter != ter_t_sidewalk.id() ) {
                        ++paved_non_sidewalk;
                    }
                }
                lo.x = std::min( lo.x, p.x );
                lo.y = std::min( lo.y, p.y );
                hi.x = std::max( hi.x, p.x );
                hi.y = std::max( hi.y, p.y );
                bool has_landing = false;
                for( const point &step : four_cardinal_directions ) {
                    const point next = p + step;
                    if( !local( next ) ) {
                        continue;
                    }
                    const ter_id ground = here.ter( at( next ) );
                    const bool next_found = foundation_terrain( ground );
                    const bool next_lot = allow_lot_terrace && is_lot_terrace_ter( ground );
                    if( next_found || next_lot ) {
                        if( !covered[key( next )] ) {
                            covered[key( next )] = true;
                            footprint.push_back( next );
                        }
                        continue;
                    }
                    // Keep stepping-stone paths (e.g. outdoor planks separated by 1-2 tiles of dirt)
                    // and adjoining yard gate thresholds leveled continuously with the walkway.
                    if( ground == ter_t_dirt.id() && here.passable_ter_furn( at( next ) ) &&
                        allow_lot_terrace ) {
                        for( int gap = 1; gap <= 2; ++gap ) {
                            const point beyond = p + step * ( gap + 1 );
                            if( !local( beyond ) ) {
                                break;
                            }
                            const ter_id beyond_ter = here.ter( at( beyond ) );
                            if( foundation_terrain( beyond_ter ) || is_lot_terrace_ter( beyond_ter ) ) {
                                for( int d = 1; d <= gap; ++d ) {
                                    const point gap_p = p + step * d;
                                    if( !covered[key( gap_p )] ) {
                                        covered[key( gap_p )] = true;
                                        lot_cells.push_back( gap_p );
                                    }
                                }
                                if( !covered[key( beyond )] ) {
                                    covered[key( beyond )] = true;
                                    footprint.push_back( beyond );
                                }
                                break;
                            }
                            if( beyond_ter != ter_t_dirt.id() || !here.passable_ter_furn( at( beyond ) ) ) {
                                break;
                            }
                        }
                    }
                    if( ground->has_flag( ter_furn_flag::TFLAG_DOOR ) && !transport( at( next ) ) &&
                        !ground->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                        !ground->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
                        landings.push_back( next );
                    } else if( p_found && entrance_terrain( p_ter ) &&
                               here.passable_ter_furn( at( next ) ) &&
                               !ground->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                               !ground->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
                        has_landing = true;
                        landings.push_back( next );
                    }
                }
                if( has_landing ) {
                    entrance = p;
                    ++entrances;
                }
            }
            if( foundation_cells.empty() && !special_center && !is_commercial_or_lot &&
                paved_non_sidewalk < 12 ) {
                // Detached roadside sidewalk strip without a parking lot follows natural/street slope.
                continue;
            }
            const bool level_lot = !lot_cells.empty() &&
                                   ( foundation_cells.empty() || special_center || is_commercial_or_lot ||
                                     paved_non_sidewalk >= 12 );
            const bool touches_omt_edge = lo.x == 0 || hi.x == width - 1 ||
                                          lo.y == 0 || hi.y == height - 1;
            const point local_ref = entrances == 1 ? *entrance :
                                    ( !foundation_cells.empty() && !level_lot ) ? ( bldg_lo + bldg_hi ) / 2 :
                                    ( lo + hi ) / 2;
            const point_abs_ms reference = ( touches_omt_edge && special_center ) ?
                                           *special_center : ( origin + local_ref );
            const double grade_m = surface_elevation( reference );
            const graded_surface grade{ to_centimetres( grade_m ), 0 };
            const int cid = static_cast<int>( comp_height_m.size() );
            comp_height_m.push_back( grade_m );
            for( const point &p : foundation_cells ) {
                here.set_surface_grade( at( p ), grade );
                is_terrace[key( p )] = true;
                comp_id[key( p )] = cid;
                terrace_height_m[key( p )] = grade_m;
            }
            if( level_lot ) {
                for( const point &p : lot_cells ) {
                    here.set_surface_grade( at( p ), grade );
                    is_terrace[key( p )] = true;
                    is_lot_leveled[key( p )] = true;
                    comp_id[key( p )] = cid;
                    terrace_height_m[key( p )] = grade_m;
                }
            }
            for( const point &p : landings ) {
                if( !here.get_surface_grade( at( p ) ) && !transport( at( p ) ) ) {
                    here.set_surface_grade( at( p ), grade );
                    is_terrace[key( p )] = true;
                    comp_id[key( p )] = cid;
                    terrace_height_m[key( p )] = grade_m;
                }
            }
        }
    }

    // Level non-foundation pockets enclosed within buildings (e.g. barn drain grates)
    // to match the surrounding floor, including interior strips straddling an OMT seam.
    std::array<bool, area> exterior{};
    std::vector<point> ext_queue;
    const auto is_interior_seam_cell = [&]( point p ) {
        const ter_id id = here.ter( at( p ) );
        if( is_terrace[key( p )] || id->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
            id->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
            id->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) || transport( at( p ) ) ) {
            return false;
        }
        const auto scan_along_edge = [&]( point step ) -> int {
            point cur = p + step;
            while( local( cur ) )
            {
                if( is_terrace[key( cur )] ) {
                    return comp_id[key( cur )];
                }
                const ter_id cid_ter = here.ter( at( cur ) );
                if( cid_ter->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
                    cid_ter->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
                    cid_ter->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) || transport( at( cur ) ) ) {
                    return -1;
                }
                cur += step;
            }
            return -1;
        };
        if( p.x == 0 || p.x == width - 1 ) {
            const int above = scan_along_edge( point::north );
            const int below = scan_along_edge( point::south );
            if( above >= 0 && above == below ) {
                return true;
            }
        }
        if( p.y == 0 || p.y == height - 1 ) {
            const int left = scan_along_edge( point::west );
            const int right = scan_along_edge( point::east );
            if( left >= 0 && left == right ) {
                return true;
            }
        }
        return false;
    };
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            if( x != 0 && x != width - 1 && y != 0 && y != height - 1 ) {
                continue;
            }
            const point p( x, y );
            if( !is_terrace[key( p )] && !exterior[key( p )] && !is_interior_seam_cell( p ) ) {
                exterior[key( p )] = true;
                ext_queue.push_back( p );
            }
        }
    }
    for( std::size_t i = 0; i < ext_queue.size(); ++i ) {
        const point p = ext_queue[i];
        for( const point &step : four_cardinal_directions ) {
            const point next = p + step;
            if( local( next ) && !is_terrace[key( next )] && !exterior[key( next )] ) {
                exterior[key( next )] = true;
                ext_queue.push_back( next );
            }
        }
    }
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const point start( x, y );
            if( is_terrace[key( start )] || exterior[key( start )] || here.get_surface_grade( at( start ) ) ) {
                continue;
            }
            const ter_id start_id = here.ter( at( start ) );
            if( start_id->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
                start_id->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) || transport( at( start ) ) ) {
                continue;
            }
            std::vector<point> pocket{ start };
            exterior[key( start )] = true;
            int enclosing_cid = -1;
            for( std::size_t i = 0; i < pocket.size(); ++i ) {
                const point p = pocket[i];
                for( const point &step : four_cardinal_directions ) {
                    const point next = p + step;
                    if( !local( next ) ) {
                        continue;
                    }
                    if( is_terrace[key( next )] ) {
                        if( enclosing_cid < 0 && comp_id[key( next )] >= 0 ) {
                            enclosing_cid = comp_id[key( next )];
                        }
                        continue;
                    }
                    const ter_id nid = here.ter( at( next ) );
                    if( !exterior[key( next )] && !here.get_surface_grade( at( next ) ) &&
                        !nid->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                        !nid->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) && !transport( at( next ) ) ) {
                        exterior[key( next )] = true;
                        pocket.push_back( next );
                    }
                }
            }
            if( enclosing_cid >= 0 && enclosing_cid < static_cast<int>( comp_height_m.size() ) ) {
                const double grade_m = comp_height_m[enclosing_cid];
                const graded_surface grade{ to_centimetres( grade_m ), 0 };
                for( const point &p : pocket ) {
                    here.set_surface_grade( at( p ), grade );
                    is_terrace[key( p )] = true;
                    comp_id[key( p )] = enclosing_cid;
                    terrace_height_m[key( p )] = grade_m;
                }
            }
        }
    }

    if( allow_lot_terrace ) {
        // Blend road-facing apron strips of leveled parking lots smoothly to adjacent sloped roads.
        struct road_border {
            point outward;
            std::array<double, width> edge_h{};
            std::array<int, width> ramp_depth{};
        };
        std::vector<road_border> borders;
        for( const om_direction::type dir : om_direction::all ) {
            const point outward = om_direction::displace( dir ).raw();
            const tripoint_abs_omt n_omt( dat.pos().xy() + outward, 0 );
            const oter_id &neighbor = overmap_buffer.ter_existing( n_omt );
            if( !is_road_like_omt( neighbor ) ) {
                continue;
            }
            road_border rb{ outward, {}, {} };
            const point n_mid( SEEX, SEEY );
            std::vector<point> n_arms;
            if( neighbor->is_linear() ) {
                for( const om_direction::type nd : om_direction::all ) {
                    if( om_lines::has_segment( neighbor->get_line(), nd ) ) {
                        const point step = om_direction::displace( nd ).raw();
                        n_arms.emplace_back( step.x * SEEX, step.y * SEEY );
                    }
                }
            }
            const point_abs_ms n_origin = project_to<coords::ms>( n_omt.xy() );
            for( int across = 0; across < width; ++across ) {
                const point local_b = outward.x != 0 ?
                                      point( outward.x < 0 ? 0 : width - 1, across ) :
                                      point( across, outward.y < 0 ? 0 : height - 1 );
                const point n_edge = outward.x != 0 ?
                                     point( outward.x > 0 ? 0 : width - 1, across ) :
                                     point( across, outward.y > 0 ? 0 : height - 1 );
                double r_h = surface_elevation( origin + local_b + outward );
                bool from_loaded = false;
                const tripoint_abs_sm n_sm = project_to<coords::sm>( n_omt ) +
                                             point( n_edge.x / SEEX, n_edge.y / SEEY );
                if( const submap *sm = MAPBUFFER.get_submap_if_loaded( n_sm ) ) {
                    if( const graded_surface *g = sm->get_grade( point_sm_ms( n_edge.x % SEEX, n_edge.y % SEEY ) ) ) {
                        r_h = g->centimetres / 100.0;
                        from_loaded = true;
                    }
                }
                if( !from_loaded && !n_arms.empty() ) {
                    double best_d2 = std::numeric_limits<double>::max();
                    point proj = n_mid;
                    const point off = n_edge - n_mid;
                    for( const point &arm : n_arms ) {
                        const int along = std::clamp( arm.x != 0 ? off.x : off.y,
                                                      std::min( 0, arm.x + arm.y ),
                                                      std::max( 0, arm.x + arm.y ) );
                        const point cand = n_mid + ( arm.x != 0 ? point( along, 0 ) : point( 0, along ) );
                        const point d = cand - n_edge;
                        const double sq = d.x * d.x + d.y * d.y;
                        if( sq < best_d2 ) {
                            best_d2 = sq;
                            proj = cand;
                        }
                    }
                    r_h = surface_elevation( n_origin + proj );
                }
                rb.edge_h[across] = r_h;
                double lot_ref_h = r_h;
                int foundation_stop = 10;
                for( int d = 0; d < 10; ++d ) {
                    const point p = outward.x != 0 ?
                                    point( outward.x < 0 ? d : width - 1 - d, across ) :
                                    point( across, outward.y < 0 ? d : height - 1 - d );
                    if( foundation_terrain( here.ter( at( p ) ) ) ) {
                        foundation_stop = std::max( 1, d );
                        break;
                    }
                    if( is_lot_leveled[key( p )] ) {
                        lot_ref_h = terrace_height_m[key( p )];
                    }
                }
                rb.ramp_depth[across] = std::clamp(
                                            static_cast<int>( std::ceil( std::abs( lot_ref_h - r_h ) * 2.2 ) ),
                                            4, std::max( 4, foundation_stop ) );
            }
            borders.push_back( rb );
        }
        if( !borders.empty() ) {
            for( int y = 0; y < height; ++y ) {
                for( int x = 0; x < width; ++x ) {
                    const point p( x, y );
                    if( !is_lot_leveled[key( p )] ) {
                        continue;
                    }
                    double sum_w = 0.0;
                    double prod_one_minus = 1.0;
                    double weighted_road = 0.0;
                    for( const road_border &rb : borders ) {
                        const int depth = rb.outward.x != 0 ?
                                          ( rb.outward.x < 0 ? p.x : width - 1 - p.x ) :
                                          ( rb.outward.y < 0 ? p.y : height - 1 - p.y );
                        const int across = rb.outward.x != 0 ? p.y : p.x;
                        const int rlen = rb.ramp_depth[across];
                        if( depth >= rlen ) {
                            continue;
                        }
                        const double w = 1.0 - smoothstep01( static_cast<double>( depth + 1 ) /
                                                             ( rlen + 1 ) );
                        if( w > 0.0 ) {
                            sum_w += w;
                            prod_one_minus *= ( 1.0 - w );
                            weighted_road += w * rb.edge_h[across];
                        }
                    }
                    if( sum_w > 0.0 ) {
                        const double w_road = std::clamp( 1.0 - prod_one_minus, 0.0, 1.0 );
                        const double road_target = weighted_road / sum_w;
                        const double final_m = interpolate( terrace_height_m[key( p )], road_target, w_road );
                        terrace_height_m[key( p )] = final_m;
                        here.set_surface_grade( at( p ), { to_centimetres( final_m ), 0 } );
                    }
                }
            }
        }
    }

    // Vegetation shares the ground skirt. Read neighboring pads without rewriting saved chunks.
    constexpr int skirt_r = 10;
    constexpr int halo_pad = 2 * skirt_r;
    constexpr int pad_w = width + 2 * halo_pad;
    constexpr int pad_h = height + 2 * halo_pad;
    const auto is_neighbor_terrace_ter = []( const ter_id & id, bool non_road_omt ) {
        if( foundation_terrain( id ) ) {
            return true;
        }
        if( non_road_omt && ( id == ter_t_dirtfloor_no_roof.id() ||
                              ( id->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
                                !id->has_flag( ter_furn_flag::TFLAG_RAIL ) ) ) ) {
            return true;
        }
        return !natural_surface( id ) &&
               !id->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
               !id->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) &&
               !id->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
               !id->has_flag( ter_furn_flag::TFLAG_RAIL );
    };
    std::array<bool, pad_w *pad_h> skirt_terrace{};
    std::array<double, pad_w *pad_h> skirt_height{};
    const auto pad_key = []( const point & p ) {
        return ( p.y + halo_pad ) * pad_w + ( p.x + halo_pad );
    };
    bool any_local_skirt_source = !comp_height_m.empty();
    bool has_neighbor_terrace_near_self = false;
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const point p( x, y );
            if( is_terrace[key( p )] ) {
                skirt_terrace[pad_key( p )] = true;
                skirt_height[pad_key( p )] = terrace_height_m[key( p )];
                any_local_skirt_source = true;
            }
        }
    }
    const point sm_min = divide_xy_round_to_minus_infinity( origin.raw() - point( halo_pad, halo_pad ),
                         SEEX );
    const point sm_max = divide_xy_round_to_minus_infinity( origin.raw() + point( width + halo_pad - 1,
                         height + halo_pad - 1 ), SEEX );
    for( int sm_y = sm_min.y; sm_y <= sm_max.y; ++sm_y ) {
        for( int sm_x = sm_min.x; sm_x <= sm_max.x; ++sm_x ) {
            const submap *sm = MAPBUFFER.get_submap_if_loaded( tripoint_abs_sm( sm_x, sm_y, 0 ) );
            if( !sm ) {
                continue;
            }
            const point_abs_omt sm_omt_xy = project_to<coords::omt>( point_abs_sm( sm_x, sm_y ) );
            const oter_id &sm_oter = overmap_buffer.ter_existing( tripoint_abs_omt( sm_omt_xy, 0 ) );
            const bool non_road_omt = sm_oter && !is_road_like_omt( sm_oter );
            const point sm_origin = point( sm_x * SEEX, sm_y * SEEY ) - origin.raw();
            for( int ly = 0; ly < SEEY; ++ly ) {
                const int py = sm_origin.y + ly;
                if( py < -halo_pad || py >= height + halo_pad ) {
                    continue;
                }
                for( int lx = 0; lx < SEEX; ++lx ) {
                    const int px = sm_origin.x + lx;
                    if( px < -halo_pad || px >= width + halo_pad || local( point( px, py ) ) ) {
                        continue;
                    }
                    const point_sm_ms lp( lx, ly );
                    const graded_surface *g = sm->get_grade( lp );
                    if( g && is_neighbor_terrace_ter( sm->get_ter( lp ), non_road_omt ) ) {
                        const int index = pad_key( point( px, py ) );
                        skirt_terrace[index] = true;
                        skirt_height[index] = g->centimetres / 100.0;
                        if( px >= -skirt_r && px < width + skirt_r &&
                            py >= -skirt_r && py < height + skirt_r ) {
                            has_neighbor_terrace_near_self = true;
                        }
                    }
                }
            }
        }
    }
    const auto compute_skirt_grade = [&]( point p ) -> std::optional<double> {
        // Reproduce a terrace's own height without a zero-distance interpolation weight.
        if( skirt_terrace[pad_key( p )] )
        {
            return skirt_height[pad_key( p )];
        }
        double min_d = static_cast<double>( skirt_r + 1 );
        double weighted_h = 0.0;
        double weight_sum = 0.0;
        for( int dy = -skirt_r; dy <= skirt_r; ++dy )
        {
            const int qy = p.y + dy;
            for( int dx = -skirt_r; dx <= skirt_r; ++dx ) {
                const int qx = p.x + dx;
                const int pkey = pad_key( point( qx, qy ) );
                if( !skirt_terrace[pkey] ) {
                    continue;
                }
                const double dist = std::hypot( static_cast<double>( dx ),
                                                static_cast<double>( dy ) );
                if( dist > static_cast<double>( skirt_r ) + 0.5 ) {
                    continue;
                }
                min_d = std::min( min_d, dist );
                const double w = 1.0 / ( dist * dist );
                weighted_h += w * skirt_height[pkey];
                weight_sum += w;
            }
        }
        if( weight_sum <= 0.0 )
        {
            return std::nullopt;
        }
        const double blend = smoothstep01( 1.0 - ( min_d - 0.5 ) /
                                           ( static_cast<double>( skirt_r ) + 0.5 ) );
        const double nat_m = surface_elevation( origin + p );
        const double target_m = weighted_h / weight_sum;
        return interpolate( nat_m, target_m, blend );
    };

    if( any_local_skirt_source || has_neighbor_terrace_near_self ) {
        for( int y = 0; y < height; ++y ) {
            for( int x = 0; x < width; ++x ) {
                const point p( x, y );
                if( is_terrace[key( p )] || here.get_surface_grade( at( p ) ) ||
                    !natural_surface( here.ter( at( p ) ) ) ) {
                    continue;
                }
                if( const std::optional<double> skirt_h = compute_skirt_grade( p ) ) {
                    here.set_surface_grade( at( p ), { to_centimetres( *skirt_h ), 0 } );
                }
            }
        }
    }

    // Neighbor grades are sampled above, but saved chunks are never reshaped here.
}

void extend_foundation( map &here, const tripoint_bub_ms &p, double previous_altitude )
{
    const ter_id terrain = here.ter( p );
    if( !foundation_terrain( terrain ) ) {
        return;
    }
    const int now = std::max( 1, to_turn<int>( calendar::turn ) );
    graded_surface grade{ to_centimetres( previous_altitude - p.z() * floor_height_m ), now };
    const auto earlier = []( const graded_surface & a, const graded_surface & b ) {
        return a.built_at < b.built_at || ( a.built_at == b.built_at && a.centimetres < b.centimetres );
    };
    for( const point &step : four_cardinal_directions ) {
        const tripoint_bub_ms next = p + step;
        if( !here.inbounds( next ) || !foundation_terrain( here.ter( next ) ) ) {
            continue;
        }
        if( const graded_surface *nearby = here.get_surface_grade( next );
            nearby && earlier( *nearby, grade ) ) {
            grade = *nearby;
        } else if( !nearby && p.z() != 0 ) {
            if( const graded_surface *below = here.get_surface_grade( next + tripoint::below );
                below && earlier( *below, grade ) ) {
                grade = *below;
            }
        }
    }
    if( const graded_surface *below = here.get_surface_grade( p + tripoint::below );
        below && earlier( *below, grade ) ) {
        grade = *below;
    }

    // A newly joined section inherits the oldest foundation in the connected
    // player structure. Keep the original pad of any pre-existing building.
    std::vector<tripoint_bub_ms> pending{ p };
    std::set<tripoint_bub_ms> seen{ p };
    bool needs_join = false;
    for( const point &step : four_cardinal_directions ) {
        const tripoint_bub_ms next = p + step;
        if( const graded_surface *other = here.get_surface_grade( next );
            other && other->built_at > 0 && foundation_terrain( here.ter( next ) ) &&
            ( other->built_at != grade.built_at || other->centimetres != grade.centimetres ) ) {
            needs_join = true;
        }
    }
    for( std::size_t i = 0; needs_join && i < pending.size(); ++i ) {
        for( const point &step : four_cardinal_directions ) {
            const tripoint_bub_ms next = pending[i] + step;
            const graded_surface *other = here.get_surface_grade( next );
            if( other && other->built_at > 0 && foundation_terrain( here.ter( next ) ) &&
                seen.insert( next ).second ) {
                pending.push_back( next );
                if( earlier( *other, grade ) ) {
                    grade = *other;
                }
            }
        }
    }
    grade.built_at = std::max( 1, grade.built_at );
    for( const tripoint_bub_ms &tile : pending ) {
        here.set_surface_grade( tile, grade );
    }
    if( entrance_terrain( terrain ) ) {
        for( const point &step : four_cardinal_directions ) {
            const tripoint_bub_ms next = p + step;
            if( here.inbounds( next ) && !here.get_surface_grade( next ) &&
                here.has_flag_ter( ter_furn_flag::TFLAG_DIGGABLE, next ) ) {
                here.set_surface_grade( next, grade );
            }
        }
    }
}

int minimum_overmap_z( point_abs_omt location )
{
    return static_cast<int>( std::ceil( ( -altitude_limit_m -
                                          surface_elevation( overmap_tile_center( location ) ) ) / floor_height_m ) );
}

int maximum_overmap_z( point_abs_omt location )
{
    return static_cast<int>( std::floor( ( altitude_limit_m -
                                           surface_elevation( overmap_tile_center( location ) ) ) / floor_height_m ) );
}

std::optional<tripoint_abs_omt> overmap_at_altitude( point_abs_omt location, double metres )
{
    if( !within_altitude_limits( metres ) ) {
        return std::nullopt;
    }
    const double surface = surface_elevation( overmap_tile_center( location ) );
    const int z = static_cast<int>( std::lround( ( metres - surface ) / floor_height_m ) );
    return tripoint_abs_omt( location, std::clamp( z, minimum_overmap_z( location ),
                             maximum_overmap_z( location ) ) );
}

double altitude_at( const map &here, const tripoint_bub_ms &position )
{
    const tripoint_abs_ms absolute = here.get_abs( position );
    const double height = position.z() * floor_height_m;
    if( const graded_surface *grade = here.get_surface_grade( position ) ) {
        return grade->centimetres / 100.0 + height;
    }
    const tripoint_bub_ms surface( position.xy(), 0 );
    if( position.z() != 0 ) {
        if( const graded_surface *grade = here.get_surface_grade( surface ) ) {
            return grade->centimetres / 100.0 + height;
        }
    }
    // Older chunks have no stored foundation.
    if( here.inbounds( surface ) &&
        ( here.has_flag_ter( ter_furn_flag::TFLAG_INDOORS, surface ) ||
          here.has_flag_ter( ter_furn_flag::TFLAG_WALL, surface ) ) ) {
        return surface_elevation( overmap_tile_center( project_to<coords::omt>( absolute.xy() ) ) ) +
               height;
    }
    return surface_elevation( absolute.xy() ) + height;
}

double occupant_altitude( const map &here, const tripoint_bub_ms &position )
{
    if( elevation_active() ) {
        if( const optional_vpart_position part = here.veh_at( position ) ) {
            const vehicle &aircraft = part->vehicle();
            if( const auto altitude = aircraft.flight_altitude() ) {
                return *altitude + ( position.z() - aircraft.pos_abs().z() ) * floor_height_m;
            }
        }
    }
    return altitude_at( here, position );
}

bool within_altitude_limits( double metres )
{
    return std::abs( metres ) <= altitude_limit_m;
}

double grade_move_multiplier( double grade )
{
    // Minor grades have no gameplay cost. Above those, an asymmetric
    // piecewise fit reflects the measured increase in uphill effort and
    // the added braking work on steep descents (Minetti et al., 2002).
    const double height = std::max( 0.0, std::abs( grade ) - 0.04 );
    if( grade >= 0.0 ) {
        return 1.0 + std::min( 2.5, height * ( 1.8 + 1.5 * height ) );
    }
    return 1.0 + std::min( 1.0, std::max( 0.0, height - 0.10 ) * 1.8 );
}

double grade_between( const map &here, const tripoint_bub_ms &from,
                      const tripoint_bub_ms &to )
{
    const point distance = to.xy().raw() - from.xy().raw();
    const double run = std::hypot( distance.x, distance.y );
    if( from.z() != to.z() || run == 0 || !here.inbounds( from ) || !here.inbounds( to ) ) {
        return 0;
    }
    return ( altitude_at( here, to ) - altitude_at( here, from ) ) / run;
}

bool sheer_slope( const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to )
{
    const auto is_ramp_ter = [&]( const tripoint_bub_ms & pos ) {
        return here.has_flag_ter( ter_furn_flag::TFLAG_RAMP, pos ) ||
               here.has_flag_ter( ter_furn_flag::TFLAG_RAMP_UP, pos ) ||
               here.has_flag_ter( ter_furn_flag::TFLAG_RAMP_DOWN, pos );
    };
    return from.z() == 0 && to.z() == 0 && here.inbounds( from ) && here.inbounds( to ) &&
           std::abs( from.x() - to.x() ) <= 1 && std::abs( from.y() - to.y() ) <= 1 &&
           elevation_active() && !here.has_flag_ter( ter_furn_flag::TFLAG_SWIMMABLE, from ) &&
           !here.has_flag_ter( ter_furn_flag::TFLAG_SWIMMABLE, to ) &&
           !is_ramp_ter( from ) && !is_ramp_ter( to ) &&
           std::abs( grade_between( here, from, to ) ) > walking_grade_limit;
}

point surface_slope( const map &here, const tripoint_bub_ms &position )
{
    if( position.z() != 0 || !here.inbounds( position ) || here.get_surface_grade( position ) ||
        here.has_flag_ter( ter_furn_flag::TFLAG_INDOORS, position ) ||
        here.has_flag_ter( ter_furn_flag::TFLAG_WALL, position ) ||
        here.has_flag_ter( ter_furn_flag::TFLAG_SWIMMABLE, position ) ) {
        return point::zero;
    }
    const point_abs_ms p = here.get_abs( position ).xy();
    struct relief_sample {
        point_abs_ms position;
        point slope;
        bool initialized = false;
    };
    // Relief is immutable atlas data. Terrain and constructed grades above are checked live.
    static thread_local std::array<relief_sample, 32768> cache;
    relief_sample &sample = cache[std::hash<point_abs_ms> {}( p ) % cache.size()];
    if( sample.initialized && sample.position == p ) {
        return sample.slope;
    }
    const double x = ( surface_elevation( p + point::east ) -
                       surface_elevation( p - point::east ) ) / 2.0;
    const double y = ( surface_elevation( p + point::south ) -
                       surface_elevation( p - point::south ) ) / 2.0;
    const point slope( static_cast<int>( std::clamp( std::lround( x * 100 ), -100L, 100L ) ),
                       static_cast<int>( std::clamp( std::lround( y * 100 ), -100L, 100L ) ) );
    sample = { p, slope, true };
    return slope;
}

int surface_relief_shade( point slope )
{
    const int grade_squared = slope.x * slope.x + slope.y * slope.y;
    if( grade_squared < 49 ) {
        return 0;
    }
    // Oblique light and the reduced vertical component of a sloping surface.
    const double normal = std::sqrt( 10000.0 + grade_squared );
    const double light = ( 100.0 + 0.72 * slope.x + 0.36 * slope.y ) / normal - 1.0;
    const int tone = static_cast<int>( std::lround( light * 95 ) );
    return std::clamp( tone, -55, 55 );
}

double temperature_delta_at_height( double altitude_m, double reference_m )
{
    return ( std::min( reference_m, tropopause_m ) - std::min( altitude_m, tropopause_m ) ) *
           lapse_rate;
}

double pressure_ratio_at_height( double altitude_m )
{
    constexpr double standard_temperature_k = 288.15;
    constexpr double pressure_exponent = 5.25588;
    constexpr double gravity_over_air_constant = 0.0341632;
    const double lower = std::min( altitude_m, tropopause_m );
    const double temperature = standard_temperature_k - lapse_rate * lower;
    const double pressure_ratio = std::pow( temperature / standard_temperature_k, pressure_exponent );
    return pressure_ratio * std::exp( -gravity_over_air_constant *
                                      ( altitude_m - lower ) / temperature );
}

double air_density_ratio_at_height( double altitude_m )
{
    constexpr double standard_temperature_k = 288.15;
    const double temperature = standard_temperature_k - lapse_rate * std::min( altitude_m,
                               tropopause_m );
    return pressure_ratio_at_height( altitude_m ) * standard_temperature_k / temperature;
}

double wind_speed_factor( double altitude_m, double surface_m )
{
    const double height = std::clamp( altitude_m - surface_m + 10.0, 2.0, 250.0 );
    const double exposure = 1.0 + std::clamp( surface_m / 18000.0, 0.0, 0.45 );
    return std::pow( height / 10.0, 1.0 / 7.0 ) * exposure;
}
} // namespace north_america
