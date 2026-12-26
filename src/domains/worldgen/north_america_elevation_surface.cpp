#include "domains/worldgen/north_america_elevation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/worldgen/north_america.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

namespace north_america
{
namespace
{

template<typename Key, typename Value, std::size_t Capacity>
struct hash_ring_cache {
    struct entry {
        Key key{};
        Value value{};
        bool valid = false;
    };
    std::array<entry, Capacity> entries{};

    std::optional<Value> find( const Key &k ) const {
        const entry &slot = entries[std::hash<Key> {}( k ) % Capacity];
        return slot.valid && slot.key == k ? std::optional<Value>( slot.value ) : std::nullopt;
    }

    void store( const Key &k, const Value &v ) {
        entries[std::hash<Key> {}( k ) % Capacity] = { k, v, true };
    }
};

struct chunk_cache_slot {
    point key;
    std::vector<terrain> tiles;
    std::uint64_t stamp = 0;
    bool valid = false;
};

struct surface_world_cache {
    ccb::sim::OpaqueMutex mutex;
    std::array<chunk_cache_slot, 32 * 4> water_chunks{};
    std::uint64_t water_tick = 0;
    hash_ring_cache<point_abs_omt, double, 65536> corners;
    hash_ring_cache<point_abs_omt, std::array<double, 4>, 65536> cells;
    hash_ring_cache<point_abs_ms, point, 32768> slopes;
};

surface_world_cache *get_surface_cache( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    return world->get_or_init_cache_ptr<surface_world_cache>(
               ccb::sim::WorldDomainSlot::na_elevation_surface,
    []() -> std::shared_ptr<void> {
        return std::make_shared<surface_world_cache>();
    } );
}

template<typename CacheMemberFn>
auto locked_find( surface_world_cache *cache, CacheMemberFn &&fn )
-> decltype( fn( *cache ) )
{
    if( cache == nullptr ) {
        return {};
    }
    ccb::sim::OpaqueLock lock( cache->mutex );
    return fn( *cache );
}

template<typename CacheStoreFn>
void locked_store( surface_world_cache *cache, CacheStoreFn &&fn )
{
    if( cache == nullptr ) {
        return;
    }
    ccb::sim::OpaqueLock lock( cache->mutex );
    fn( *cache );
}

double interpolate( double a, double b, double fraction )
{
    return a + ( b - a ) * fraction;
}

terrain water_terrain_at( const ccb::sim::WorldRuntime * /*world*/,
                          surface_world_cache *cache, point_abs_omt tile )
{
    constexpr int width = 64;
    constexpr int set_count = 32;
    constexpr int way_count = 4;
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), width ) * width;
    const point offset = tile.raw() - bucket;
    const std::size_t set_idx =
        ( static_cast<unsigned int>( bucket.x ) * 73856093u ^
          static_cast<unsigned int>( bucket.y ) * 19349663u ) & ( set_count - 1 );
    const std::size_t base = set_idx * way_count;
    if( const auto hit = locked_find( cache, [base, bucket, offset]( surface_world_cache & c )
    -> std::optional<terrain> {
    for( int w = 0; w < way_count; ++w )
        {
            chunk_cache_slot &slot = c.water_chunks[base + w];
            if( slot.valid && slot.key == bucket ) {
                slot.stamp = ++c.water_tick;
                return slot.tiles[offset.y * width + offset.x];
            }
        }
        return std::nullopt;
    } ) ) {
        return *hit;
    }
    std::vector<terrain> tiles = raster( point_abs_omt( bucket ), width, width );
    const terrain result = tiles[offset.y * width + offset.x];
    locked_store( cache, [base, bucket, tiles = std::move( tiles )]( surface_world_cache & c ) mutable {
        chunk_cache_slot *target = &c.water_chunks[base];
        for( int w = 0; w < way_count; ++w )
        {
            chunk_cache_slot &slot = c.water_chunks[base + w];
            if( !slot.valid || ( target->valid && slot.stamp < target->stamp ) ) {
                target = &slot;
            }
        }
        target->key = bucket;
        target->tiles = std::move( tiles );
        target->stamp = ++c.water_tick;
        target->valid = true;
    } );
    return result;
}

template<typename TerrainFn>
double compute_surface_corner_with( const ccb::sim::WorldRuntime *world, point_abs_omt corner,
                                    TerrainFn &&terrain_fn )
{
    const point_abs_ms position = project_to<coords::ms>( corner );
    std::optional<water_level> water;
    std::optional<water_level> river;
    bool sampled_river = false;
    for( int y = -1; y <= 0; ++y ) {
        for( int x = -1; x <= 0; ++x ) {
            const point_abs_omt adjacent = corner + point( x, y );
            const terrain kind = terrain_fn( adjacent );
            if( kind == terrain::land ) {
                continue;
            }
            const point_abs_ms center = project_to<coords::ms>( adjacent ) + point( SEEX, SEEY );
            std::optional<water_level> level;
            if( kind == terrain::ocean ) {
                level = water_level{ 0.0, true };
            } else if( kind == terrain::river ) {
                if( !sampled_river ) {
                    river = water_surface_elevation( world, position );
                    sampled_river = true;
                }
                level = river ? river : water_surface_elevation( world, center );
            } else {
                level = water_surface_elevation( world, center );
            }
            if( level && ( !water || level->metres < water->metres ) ) {
                water = level;
            }
        }
    }
    return water ? water->metres : land_elevation( world, position ).value_or( 0.0 );
}

double compute_surface_corner_uncached( const ccb::sim::WorldRuntime *world,
                                        surface_world_cache *cache, point_abs_omt corner )
{
    return compute_surface_corner_with( world, corner, [world, cache]( point_abs_omt adjacent ) {
        return water_terrain_at( world, cache, adjacent );
    } );
}

double surface_corner( const ccb::sim::WorldRuntime *world, surface_world_cache *cache,
                       point_abs_omt corner )
{
    if( const auto cached = locked_find( cache, [corner]( const surface_world_cache & c ) {
    return c.corners.find( corner );
    } ) ) {
        return *cached;
    }
    const double height = compute_surface_corner_uncached( world, cache, corner );
    locked_store( cache, [corner, height]( surface_world_cache & c ) {
        c.corners.store( corner, height );
    } );
    return height;
}

double surface_elevation_with_cache( const ccb::sim::WorldRuntime *world,
                                     surface_world_cache *cache, point_abs_ms position )
{
    constexpr int span = SEEX * 2;
    const point_abs_omt tile = project_to<coords::omt>( position );
    const point_abs_ms start = project_to<coords::ms>( tile );
    std::optional<std::array<double, 4>> heights = locked_find(
    cache, [tile]( const surface_world_cache & c ) {
        return c.cells.find( tile );
    } );
    if( !heights ) {
        heights = std::array<double, 4> {{
                surface_corner( world, cache, tile ),
                surface_corner( world, cache, tile + point::east ),
                surface_corner( world, cache, tile + point::south ),
                surface_corner( world, cache, tile + point::south_east )
            }
        };
        locked_store( cache, [tile, h = *heights]( surface_world_cache & c ) {
            c.cells.store( tile, h );
        } );
    }
    const point offset = position.raw() - start.raw();
    const double x = static_cast<double>( offset.x ) / span;
    const double y = static_cast<double>( offset.y ) / span;
    return interpolate( interpolate( ( *heights )[0], ( *heights )[1], x ),
                        interpolate( ( *heights )[2], ( *heights )[3], x ), y );
}

point_abs_ms overmap_tile_center( point_abs_omt location )
{
    return project_to<coords::ms>( location ) + point( SEEX, SEEY );
}

void collect_missing_corners( surface_world_cache *cache, point_abs_omt origin,
                              int width, int height,
                              const std::vector<std::uint8_t> *needed_mask,
                              std::vector<double> &out, std::vector<std::size_t> &missing )
{
    const std::size_t total = static_cast<std::size_t>( width ) * height;
    const bool use_mask = needed_mask != nullptr && needed_mask->size() == total;
    if( cache == nullptr ) {
        for( std::size_t i = 0; i < total; ++i ) {
            if( !use_mask || ( *needed_mask )[i] != 0 ) {
                missing.push_back( i );
            }
        }
        return;
    }
    ccb::sim::OpaqueLock lock( cache->mutex );
    for( std::size_t idx = 0; idx < total; ++idx ) {
        if( use_mask && ( *needed_mask )[idx] == 0 ) {
            continue;
        }
        const int x = static_cast<int>( idx % width );
        const int y = static_cast<int>( idx / width );
        if( const auto hit = cache->corners.find( origin + point( x, y ) ) ) {
            out[idx] = *hit;
        } else {
            missing.push_back( idx );
        }
    }
}

void store_computed_corners( surface_world_cache *cache, point_abs_omt origin, int width,
                             const std::vector<std::size_t> &indices,
                             const std::vector<double> &values )
{
    if( cache == nullptr ) {
        return;
    }
    ccb::sim::OpaqueLock lock( cache->mutex );
    for( const std::size_t idx : indices ) {
        const int x = static_cast<int>( idx % width );
        const int y = static_cast<int>( idx / width );
        cache->corners.store( origin + point( x, y ), values[idx] );
    }
}

} // namespace

double surface_elevation( const ccb::sim::WorldRuntime *world, point_abs_ms position )
{
    return surface_elevation_with_cache( world, get_surface_cache( world ), position );
}

double altitude_at( const ccb::sim::WorldRuntime *world, const tripoint_abs_ms &position )
{
    return surface_elevation( world, position.xy() ) + position.z() * floor_height_m;
}

double altitude_at( const ccb::sim::WorldRuntime *world, const tripoint_abs_omt &position )
{
    return altitude_at( world, tripoint_abs_ms( overmap_tile_center( position.xy() ), position.z() ) );
}

double road_edge_grade( const ccb::sim::WorldRuntime *world, point_abs_omt from, point_abs_omt to )
{
    const point_abs_ms start = project_to<coords::ms>( from ) + point( SEEX, SEEY );
    const point delta = project_to<coords::ms>( to ).raw() - project_to<coords::ms>( from ).raw();
    const double run = std::hypot( delta.x, delta.y );
    if( run == 0.0 ) {
        return 0.0;
    }
    const int samples = delta.x == 0 || delta.y == 0 ? 2 : 8;
    surface_world_cache *const cache = get_surface_cache( world );
    double previous = surface_elevation_with_cache( world, cache, start );
    double steepest = 0.0;
    for( int i = 1; i <= samples; ++i ) {
        const double t = static_cast<double>( i ) / samples;
        const point offset( std::lround( delta.x * t ), std::lround( delta.y * t ) );
        const double height = surface_elevation_with_cache( world, cache, start + offset );
        steepest = std::max( steepest, std::abs( height - previous ) * samples / run );
        previous = height;
    }
    return steepest;
}

void fill_surface_corners( const ccb::sim::WorldRuntime *world, point_abs_omt origin,
                           int width, int height, std::vector<double> &out,
                           const std::vector<std::uint8_t> *needed_mask )
{
    if( width <= 0 || height <= 0 ) {
        out.clear();
        return;
    }
    const std::size_t total = static_cast<std::size_t>( width ) * height;
    out.resize( total );
    surface_world_cache *const cache = get_surface_cache( world );
    std::vector<std::size_t> missing;
    missing.reserve( total / 4 );
    collect_missing_corners( cache, origin, width, height, needed_mask, out, missing );
    if( missing.empty() ) {
        return;
    }
    int min_x = width;
    int max_x = -1;
    int min_y = height;
    int max_y = -1;
    for( const std::size_t idx : missing ) {
        const int x = static_cast<int>( idx % width );
        const int y = static_cast<int>( idx / width );
        min_x = std::min( min_x, x );
        max_x = std::max( max_x, x );
        min_y = std::min( min_y, y );
        max_y = std::max( max_y, y );
    }
    const point_abs_omt tile_origin = origin + point( min_x - 1, min_y - 1 );
    const int tile_stride = max_x - min_x + 2;
    const std::vector<terrain> terrain_grid =
        cached_terrain_rect( world, tile_origin, tile_stride, max_y - min_y + 2 );
    const auto grid_terrain = [&terrain_grid, tile_origin, tile_stride]( point_abs_omt pos ) {
        const point d = pos.raw() - tile_origin.raw();
        return terrain_grid[d.y * tile_stride + d.x];
    };
    constexpr std::size_t kParallelCornersThreshold = 1024U;
    if( missing.size() >= kParallelCornersThreshold ) {
        ccb::sim::parallel_for_compute_indices(
            static_cast<int>( missing.size() ),
        [&]( const int i ) {
            const std::size_t idx = missing[static_cast<std::size_t>( i )];
            const int x = static_cast<int>( idx % width );
            const int y = static_cast<int>( idx / width );
            out[idx] = compute_surface_corner_with( world, origin + point( x, y ), grid_terrain );
        } );
    } else {
        for( const std::size_t idx : missing ) {
            const int x = static_cast<int>( idx % width );
            const int y = static_cast<int>( idx / width );
            out[idx] = compute_surface_corner_with( world, origin + point( x, y ), grid_terrain );
        }
    }
    store_computed_corners( cache, origin, width, missing, out );
}

double surface_elevation_from_corners( const double *corners, int stride, point local_tile )
{
    const double c00 = corners[local_tile.y * stride + local_tile.x];
    const double c10 = corners[local_tile.y * stride + local_tile.x + 1];
    const double c01 = corners[( local_tile.y + 1 ) * stride + local_tile.x];
    const double c11 = corners[( local_tile.y + 1 ) * stride + local_tile.x + 1];
    return interpolate( interpolate( c00, c10, 0.5 ), interpolate( c01, c11, 0.5 ), 0.5 );
}

double cardinal_edge_grade_from_corners( const double *corners, int stride, point p, point q )
{
    const auto cell_corners = [corners, stride]( int cx, int cy ) {
        return std::array<double, 4> {{
                corners[cy * stride + cx],
                corners[cy * stride + cx + 1],
                corners[( cy + 1 ) * stride + cx],
                corners[( cy + 1 ) * stride + cx + 1]
            }
        };
    };
    const auto c_from = cell_corners( p.x, p.y );
    const double h0 = interpolate( interpolate( c_from[0], c_from[1], 0.5 ),
                                   interpolate( c_from[2], c_from[3], 0.5 ), 0.5 );
    const auto c_to = cell_corners( q.x, q.y );
    double h1 = 0.0;
    if( q.x > p.x ) {
        h1 = interpolate( interpolate( c_to[0], c_to[1], 0.0 ),
                          interpolate( c_to[2], c_to[3], 0.0 ), 0.5 );
    } else if( q.x < p.x ) {
        h1 = interpolate( interpolate( c_from[0], c_from[1], 0.0 ),
                          interpolate( c_from[2], c_from[3], 0.0 ), 0.5 );
    } else if( q.y > p.y ) {
        h1 = interpolate( interpolate( c_to[0], c_to[1], 0.5 ),
                          interpolate( c_to[2], c_to[3], 0.5 ), 0.0 );
    } else {
        h1 = interpolate( interpolate( c_from[0], c_from[1], 0.5 ),
                          interpolate( c_from[2], c_from[3], 0.5 ), 0.0 );
    }
    const double h2 = interpolate( interpolate( c_to[0], c_to[1], 0.5 ),
                                   interpolate( c_to[2], c_to[3], 0.5 ), 0.5 );
    const double run = static_cast<double>( 2 * SEEX );
    return std::max( std::abs( h1 - h0 ) * 2.0 / run, std::abs( h2 - h1 ) * 2.0 / run );
}

int minimum_overmap_z( const ccb::sim::WorldRuntime *world, point_abs_omt location )
{
    return static_cast<int>( std::ceil( ( -altitude_limit_m -
                                          surface_elevation( world, overmap_tile_center( location ) ) ) /
                                        floor_height_m ) );
}

int maximum_overmap_z( const ccb::sim::WorldRuntime *world, point_abs_omt location )
{
    return static_cast<int>( std::floor( ( altitude_limit_m -
                                           surface_elevation( world, overmap_tile_center( location ) ) ) /
                                         floor_height_m ) );
}

std::optional<tripoint_abs_omt> overmap_at_altitude( const ccb::sim::WorldRuntime *world,
        point_abs_omt location, double metres )
{
    if( !within_altitude_limits( metres ) ) {
        return std::nullopt;
    }
    const double surface = surface_elevation( world, overmap_tile_center( location ) );
    const int z = static_cast<int>( std::lround( ( metres - surface ) / floor_height_m ) );
    return tripoint_abs_omt( location, std::clamp( z, minimum_overmap_z( world, location ),
                             maximum_overmap_z( world, location ) ) );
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
    if( here.inbounds( surface ) &&
        ( here.has_flag_ter( ter_furn_flag::TFLAG_INDOORS, surface ) ||
          here.has_flag_ter( ter_furn_flag::TFLAG_WALL, surface ) ) ) {
        return surface_elevation( here.world(),
                                  overmap_tile_center( project_to<coords::omt>( absolute.xy() ) ) ) +
               height;
    }
    return surface_elevation( here.world(), absolute.xy() ) + height;
}

double occupant_altitude( const map &here, const tripoint_bub_ms &position )
{
    if( elevation_active( here.world() ) ) {
        if( const optional_vpart_position part = here.veh_at( position ) ) {
            const vehicle &aircraft = part->vehicle();
            if( const auto altitude = aircraft.flight_altitude() ) {
                return *altitude + ( position.z() - aircraft.pos_abs().z() ) * floor_height_m;
            }
        }
    }
    return altitude_at( here, position );
}

double grade_between( const map &here, const tripoint_bub_ms &from, const tripoint_bub_ms &to )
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
           elevation_active( here.world() ) &&
           !here.has_flag_ter( ter_furn_flag::TFLAG_SWIMMABLE, from ) &&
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
    surface_world_cache *const cache = get_surface_cache( here.world() );
    if( const auto cached = locked_find( cache, [p]( const surface_world_cache & c ) {
    return c.slopes.find( p );
    } ) ) {
        return *cached;
    }
    const double x = ( surface_elevation_with_cache( here.world(), cache, p + point::east ) -
                       surface_elevation_with_cache( here.world(), cache, p - point::east ) ) / 2.0;
    const double y = ( surface_elevation_with_cache( here.world(), cache, p + point::south ) -
                       surface_elevation_with_cache( here.world(), cache, p - point::south ) ) / 2.0;
    const point slope( static_cast<int>( std::clamp( std::lround( x * 100 ), -100L, 100L ) ),
                       static_cast<int>( std::clamp( std::lround( y * 100 ), -100L, 100L ) ) );
    locked_store( cache, [p, slope]( surface_world_cache & c ) {
        c.slopes.store( p, slope );
    } );
    return slope;
}

int surface_relief_shade( point slope )
{
    const int grade_squared = slope.x * slope.x + slope.y * slope.y;
    if( grade_squared < 49 ) {
        return 0;
    }
    const double normal = std::sqrt( 10000.0 + grade_squared );
    const double light = ( 100.0 + 0.72 * slope.x + 0.36 * slope.y ) / normal - 1.0;
    return std::clamp( static_cast<int>( std::lround( light * 95 ) ), -55, 55 );
}

} // namespace north_america
