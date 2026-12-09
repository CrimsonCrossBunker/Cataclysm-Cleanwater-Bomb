#include "domains/worldgen/north_america_elevation.h"

#include <zconf.h>
#include <zlib.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/lru_cache.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/native_file_path.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/regional_climate.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

namespace north_america
{
namespace
{

constexpr double pi = 3.14159265358979323846;
constexpr double radians = pi / 180.0;
constexpr double bedford_latitude = 42.47 * radians;
constexpr double bedford_longitude = -71.2894;
constexpr double earth_radius = 6371000.0;
constexpr int tile_metres = coords::map_squares_per( coords::scale::overmap_terrain );
constexpr int grid_width = 5671;
constexpr int grid_height = 2341;
constexpr std::size_t grid_bytes = 2 * grid_width * grid_height;
constexpr double south = 6.0 + 1.0 / 120.0;
constexpr double west = -195.0 + 1.0 / 120.0;
constexpr double samples_per_degree = 30.0;
constexpr double tropopause_m = 11000.0;
constexpr double lapse_rate = 0.0065;

struct na_world_slots {
    ccb::sim::OpaqueMutex slot_mutex;
    std::array<std::shared_ptr<void>, 4> slots{};
};

na_world_slots *get_world_slots( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    std::shared_ptr<void> &slot = world->domain_slot( ccb::sim::WorldDomainSlot::na_elevation );
    auto state = std::static_pointer_cast<na_world_slots>( slot );
    if( !state ) {
        state = std::make_shared<na_world_slots>();
        slot = state;
    }
    return state.get();
}

struct dem_world_cache {
    ccb::sim::OpaqueMutex mutex;
    lru_cache<point, int> land_lru;
};

std::shared_ptr<dem_world_cache> get_dem_cache( const ccb::sim::WorldRuntime *world )
{
    std::shared_ptr<void> raw = detail::acquire_world_slot( world, 0, []() -> std::shared_ptr<void> {
        return std::make_shared<dem_world_cache>();
    } );
    return std::static_pointer_cast<dem_world_cache>( raw );
}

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
    std::array<Bytef, 32768> buffer{};
    std::array<char, 8> signature{};
    Bytef extra = 0;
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
};

const elevation_grid &grid()
{
    static const elevation_grid data;
    return data;
}

bool node_is_ocean( const point &p )
{
    return is_ocean_at( position_at( { south + p.y / samples_per_degree,
                                       west + p.x / samples_per_degree } ) );
}

struct depression_result {
    std::vector<point> comp;
    bool touches_ocean = false;
    bool exceeded = false;
    std::optional<int> min_nonneg;
};

void scan_depression_neighbors( const elevation_grid &data, const point &cur,
                                depression_result &res, std::size_t max_small_component )
{
    for( int dy = -1; dy <= 1 && !res.exceeded; ++dy ) {
        for( int dx = -1; dx <= 1; ++dx ) {
            if( dx == 0 && dy == 0 ) {
                continue;
            }
            const point nb = cur + point( dx, dy );
            if( nb.x < 0 || nb.y < 0 || nb.x >= grid_width || nb.y >= grid_height ) {
                continue;
            }
            const int nb_val = data.elevation_at( nb );
            if( nb_val >= 0 ) {
                res.min_nonneg = res.min_nonneg ? std::min( *res.min_nonneg, nb_val ) : nb_val;
            } else if( node_is_ocean( nb ) ) {
                res.touches_ocean = true;
            } else if( std::find( res.comp.begin(), res.comp.end(), nb ) == res.comp.end() ) {
                res.comp.push_back( nb );
                if( res.comp.size() > max_small_component ) {
                    res.exceeded = true;
                    return;
                }
            }
        }
    }
}

int land_elevation_at( const ccb::sim::WorldRuntime *world, const elevation_grid &data,
                       const point &position )
{
    const int raw = data.elevation_at( position );
    if( raw >= 0 ) {
        return raw;
    }
    const std::shared_ptr<dem_world_cache> cache = get_dem_cache( world );
    constexpr int uncached = std::numeric_limits<int>::min();
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        if( const int cached = cache->land_lru.get( position, uncached ); cached != uncached ) {
            return cached;
        }
    }
    if( node_is_ocean( position ) ) {
        if( cache ) {
            ccb::sim::OpaqueLock lock( cache->mutex );
            cache->land_lru.insert( 16384, position, 0 );
        }
        return 0;
    }
    constexpr std::size_t max_small_component = 12;
    depression_result res{ { position }, false, false, std::nullopt };
    for( std::size_t head = 0; head < res.comp.size() && !res.exceeded; ++head ) {
        scan_depression_neighbors( data, res.comp[head], res, max_small_component );
    }
    const bool keep_raw = res.exceeded || ( !res.touches_ocean && res.comp.size() > 6 );
    const int fixed = res.touches_ocean ? 0 : res.min_nonneg.value_or( 0 );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        for( const point &p : res.comp ) {
            cache->land_lru.insert( 16384, p, keep_raw ? data.elevation_at( p ) : fixed );
        }
    }
    return keep_raw ? raw : fixed;
}

double interpolate( double a, double b, double fraction )
{
    return a + ( b - a ) * fraction;
}

template<typename SampleFn>
std::optional<double> interpolate_grid( regional_climate::coordinates location, SampleFn &&sample )
{
    const elevation_grid &data = grid();
    if( data.bytes.empty() || !std::isfinite( location.latitude ) ||
        !std::isfinite( location.longitude ) ) {
        return std::nullopt;
    }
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

} // namespace

namespace detail
{
std::shared_ptr<void> acquire_world_slot( const ccb::sim::WorldRuntime *world, int slot_index,
        std::shared_ptr<void>( *create )() )
{
    if( world == nullptr || slot_index < 0 || slot_index >= 4 ) {
        return nullptr;
    }
    na_world_slots *const container = get_world_slots( world );
    if( container == nullptr ) {
        return nullptr;
    }
    ccb::sim::OpaqueLock lock( container->slot_mutex );
    std::shared_ptr<void> &entry = container->slots[slot_index];
    if( !entry && create != nullptr ) {
        entry = create();
    }
    return entry;
}
} // namespace detail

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

std::optional<double> land_elevation( const ccb::sim::WorldRuntime *world,
                                      regional_climate::coordinates location )
{
    return interpolate_grid( location, [world]( const elevation_grid & data, const point & p ) {
        return land_elevation_at( world, data, p );
    } );
}

std::optional<double> land_elevation( const ccb::sim::WorldRuntime *world,
                                      point_abs_ms position )
{
    return land_elevation( world, location( position ) );
}

std::optional<double> land_elevation( regional_climate::coordinates location )
{
    return land_elevation( nullptr, location );
}

std::optional<double> land_elevation( point_abs_ms position )
{
    return land_elevation( nullptr, position );
}

bool elevation_active( const ccb::sim::WorldRuntime *world )
{
    return active( world ) && !grid().bytes.empty();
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

regional_climate::coordinates location( point_abs_ms position )
{
    const double east = position.x();
    const double north = -static_cast<double>( position.y() );
    const double distance = std::hypot( east, north );
    if( distance == 0 ) {
        return { bedford_latitude / radians, bedford_longitude };
    }
    const double arc = distance / earth_radius;
    const double sin_arc = std::sin( arc );
    const double cos_arc = std::cos( arc );
    const double sin_lat = std::sin( bedford_latitude );
    const double cos_lat = std::cos( bedford_latitude );
    const double latitude = std::asin( std::clamp( cos_arc * sin_lat +
                                       ( north / distance ) * sin_arc * cos_lat, -1.0, 1.0 ) );
    const double longitude = std::atan2( east * sin_arc,
                                         distance * cos_lat * cos_arc - north * sin_lat * sin_arc );
    return { latitude / radians, std::remainder( bedford_longitude + longitude / radians, 360.0 ) };
}

point_abs_ms position_at( regional_climate::coordinates geo )
{
    const double lat = geo.latitude * radians;
    const double lon = std::remainder( geo.longitude - bedford_longitude, 360.0 ) * radians;
    const double east = std::cos( lat ) * std::sin( lon );
    const double north = std::cos( bedford_latitude ) * std::sin( lat ) -
                         std::sin( bedford_latitude ) * std::cos( lat ) * std::cos( lon );
    const double horizontal = std::hypot( east, north );
    if( horizontal < 1e-12 ) {
        return point_abs_ms( 0, 0 );
    }
    const double dot = std::sin( bedford_latitude ) * std::sin( lat ) +
                       std::cos( bedford_latitude ) * std::cos( lat ) * std::cos( lon );
    const double factor = earth_radius * std::atan2( horizontal, dot ) / horizontal;
    return point_abs_ms( static_cast<int>( std::lround( east * factor ) ),
                         static_cast<int>( std::lround( -north * factor ) ) );
}

bool is_ocean_at( point_abs_ms position )
{
    return detail::atlas_loaded() && !detail::atlas_contains_land( position.raw() );
}

} // namespace north_america
