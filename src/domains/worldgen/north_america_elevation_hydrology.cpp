#include "domains/worldgen/north_america_elevation.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

static const oter_str_id oter_deep_rock( "deep_rock" );

namespace north_america
{
namespace
{

constexpr int tile_metres = coords::map_squares_per( coords::scale::overmap_terrain );

template<typename Key, typename Value, std::size_t Capacity>
struct hydro_ring_cache {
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

struct hydrology_world_cache {
    ccb::sim::OpaqueMutex mutex;
    hydro_ring_cache<point_abs_ms, std::optional<water_level>, 65536> water_live;
    hydro_ring_cache<point_abs_ms, std::optional<water_level>, 65536> water_ref;
    hydro_ring_cache<point_abs_omt, terrain, 65536> water_kinds;
    hydro_ring_cache<point_abs_omt, std::optional<int>, 65536> water_beds;
    hydro_ring_cache<point_abs_omt, std::optional<int>, 65536> ocean_beds;
    std::unordered_map<const detail::feature *, double> lake_heights;
};

hydrology_world_cache *get_hydro_cache( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    return world->get_or_init_cache_ptr<hydrology_world_cache>(
               ccb::sim::WorldDomainSlot::na_elevation_hydrology,
    []() -> std::shared_ptr<void> {
        return std::make_shared<hydrology_world_cache>();
    } );
}

template<typename CacheMemberFn>
auto hydro_find( hydrology_world_cache *cache, CacheMemberFn &&fn )
-> decltype( fn( *cache ) )
{
    if( cache == nullptr ) {
        return {};
    }
    ccb::sim::OpaqueLock lock( cache->mutex );
    return fn( *cache );
}

template<typename CacheStoreFn>
void hydro_store( hydrology_world_cache *cache, CacheStoreFn &&fn )
{
    if( cache == nullptr ) {
        return;
    }
    ccb::sim::OpaqueLock lock( cache->mutex );
    fn( *cache );
}

struct lake_reference {
    double elevation;
    double mean_depth;
    double maximum_depth;
};

const std::unordered_map<const detail::feature *, lake_reference> &lake_references()
{
    static const auto references = [] {
        std::unordered_map<const detail::feature *, lake_reference> result;
        const cata_path path = PATH_INFO::datadir_path() / "raw" / "north_america.hydrology";
        if( !file_exist( path ) )
        {
            return result;
        }
        read_from_file_json( path, [&]( const JsonValue & value )
        {
            const JsonObject root = value.get_object();
            if( root.get_int( "version" ) != 1 ) {
                root.throw_error( "Unknown North America hydrology version" );
            }
            for( const char *member : {
                     "source_date", "atlas_sha256", "source_sha256",
                     "elevation_source", "vertical_datum", "depth_source", "wbd_source", "watersheds"
                 } ) {
                static_cast<void>( root.get_member_opt( member ) );
            }
            const std::size_t lake_count = detail::atlas_lake_count();
            for( const JsonValue entry : root.get_array( "lakes" ) ) {
                const JsonArray row = entry.get_array();
                const int index = row.get_int( 0 );
                const JsonArray anchor = row.get_array( 1 );
                if( index >= 0 && static_cast<std::size_t>( index ) < lake_count ) {
                    const detail::feature &lake = detail::atlas_lake_at( static_cast<std::size_t>( index ) );
                    if( detail::feature_paths( lake ).front().front() ==
                        point( anchor.get_int( 0 ), anchor.get_int( 1 ) ) ) {
                        result.emplace( &lake, lake_reference{ row.get_float( 2 ),
                                                               row.get_float( 3 ), row.get_float( 4 ) } );
                    }
                }
            }
        } );
        return result;
    }();
    return references;
}

double shore_distance( const detail::feature &lake, point p )
{
    double nearest = std::numeric_limits<double>::max();
    for( const auto &ring : detail::feature_paths( lake ) ) {
        for( std::size_t i = 1; i < ring.size(); ++i ) {
            const double dx = ring[i].x - ring[i - 1].x;
            const double dy = ring[i].y - ring[i - 1].y;
            const double length = dx * dx + dy * dy;
            if( length == 0 ) {
                continue;
            }
            const double px = p.x - ring[i - 1].x;
            const double py = p.y - ring[i - 1].y;
            const double t = std::clamp( ( px * dx + py * dy ) / length, 0.0, 1.0 );
            nearest = std::min( nearest, std::hypot( px - t * dx, py - t * dy ) );
        }
    }
    return nearest;
}

double lake_height( const ccb::sim::WorldRuntime *world, const detail::feature &lake,
                    bool reference )
{
    if( reference ) {
        const auto &references = lake_references();
        if( const auto known = references.find( &lake ); known != references.end() ) {
            return known->second.elevation;
        }
    }
    hydrology_world_cache *const cache = get_hydro_cache( world );
    if( const auto cached = hydro_find( cache, [&lake]( const hydrology_world_cache & c )
    -> std::optional<double> {
    const auto it = c.lake_heights.find( &lake );
        return it != c.lake_heights.end() ? std::optional<double>( it->second ) : std::nullopt;
    } ) ) {
        return *cached;
    }
    std::optional<double> lowest;
    for( const point &vertex : detail::feature_paths( lake ).front() ) {
        if( const auto elevation = land_elevation( world, point_abs_ms( vertex ) ) ) {
            lowest = lowest ? std::min( *lowest, *elevation ) : *elevation;
        }
    }
    const double height = lowest.value_or( 0.0 );
    hydro_store( cache, [&lake, height]( hydrology_world_cache & c ) {
        c.lake_heights.emplace( &lake, height );
    } );
    return height;
}

struct river_segment {
    point from;
    point to;
    double upstream;
    double downstream;
    std::array<const detail::feature *, 2> lakes{};
    std::array<bool, 2> sea{};
    std::array<point, 2> endpoints{};
};

void find_river_endpoint( point p, const detail::feature *&out_lake, bool &out_sea )
{
    double nearest = 2 * tile_metres;
    const point padding( 2 * tile_metres, 2 * tile_metres );
    detail::for_each_lake_near( p, padding, [&]( const detail::feature & lake ) {
        const auto [bmin, bmax] = detail::feature_bounds( lake );
        if( p.x < bmin.x - padding.x || p.x > bmax.x + padding.x ||
            p.y < bmin.y - padding.y || p.y > bmax.y + padding.y ) {
            return true;
        }
        const double dist = detail::feature_contains( lake, p ) ? 0.0 : shore_distance( lake, p );
        if( dist < nearest ) {
            nearest = dist;
            out_lake = &lake;
        }
        return true;
    } );
    out_sea = out_lake == nullptr && !detail::atlas_contains_land( p );
}

std::vector<double> compute_river_levels( const std::vector<point> &path )
{
    std::vector<std::pair<double, std::size_t>> profile;
    for( const point &vertex : path ) {
        const double h = land_elevation( nullptr, point_abs_ms( vertex ) ).value_or( 0.0 );
        profile.emplace_back( h, 1 );
        while( profile.size() > 1 ) {
            const auto tail = profile.back();
            auto &earlier = profile[profile.size() - 2];
            if( earlier.first / earlier.second >= tail.first / tail.second ) {
                break;
            }
            earlier.first += tail.first;
            earlier.second += tail.second;
            profile.pop_back();
        }
    }
    std::vector<double> levels;
    for( const auto &[sum, count] : profile ) {
        levels.insert( levels.end(), count, sum / count );
    }
    return levels;
}

void add_river_segment_buckets( point a, point b, double upstream, double downstream,
                                const std::array<const detail::feature *, 2> &lakes,
                                const std::array<bool, 2> &sea,
                                const std::array<point, 2> &endpoints,
                                int river_radius,
                                std::unordered_map<point, std::vector<river_segment>> &result )
{
    const point lo = detail::water_bucket_cell(
    { std::min( a.x, b.x ) - river_radius, std::min( a.y, b.y ) - river_radius } );
    const point hi = detail::water_bucket_cell(
    { std::max( a.x, b.x ) + river_radius, std::max( a.y, b.y ) + river_radius } );
    for( int y = lo.y; y <= hi.y; ++y ) {
        for( int x = lo.x; x <= hi.x; ++x ) {
            result[point( x, y )].push_back( { a, b, upstream, downstream, lakes, sea, endpoints } );
        }
    }
}

const std::unordered_map<point, std::vector<river_segment>> &river_segments()
{
    static const auto rivers = [] {
        constexpr int river_radius = 3 * tile_metres / 2;
        std::unordered_map<point, std::vector<river_segment>> result;
        for( std::size_t river_idx = 0, river_end = detail::atlas_river_count();
             river_idx < river_end; ++river_idx )
        {
            const detail::feature &river = detail::atlas_river_at( river_idx );
            auto path = detail::feature_paths( river ).front();
            const double front_h = land_elevation( nullptr, point_abs_ms( path.front() ) ).value_or( 0.0 );
            const double back_h = land_elevation( nullptr, point_abs_ms( path.back() ) ).value_or( 0.0 );
            if( front_h < back_h ) {
                std::reverse( path.begin(), path.end() );
            }
            const std::array<point, 2> endpoints{{ path.front(), path.back() }};
            std::array<const detail::feature *, 2> lakes{};
            std::array<bool, 2> sea{};
            for( std::size_t end = 0; end < endpoints.size(); ++end ) {
                find_river_endpoint( endpoints[end], lakes[end], sea[end] );
            }
            const std::vector<double> levels = compute_river_levels( path );
            for( std::size_t i = 1; i < path.size(); ++i ) {
                add_river_segment_buckets( path[i - 1], path[i], levels[i - 1], levels[i],
                                           lakes, sea, endpoints, river_radius, result );
            }
        }
        return result;
    }();
    return rivers;
}

double adjust_river_mouth_height( const ccb::sim::WorldRuntime *world, const river_segment &seg,
                                  point center, double height )
{
    double distance = 128.0;
    std::optional<double> mouth_height;
    for( std::size_t end = 0; end < seg.endpoints.size(); ++end ) {
        if( const detail::feature *lake = seg.lakes[end] ) {
            const auto [bmin, bmax] = detail::feature_bounds( *lake );
            if( center.x >= bmin.x - 128 && center.x <= bmax.x + 128 &&
                center.y >= bmin.y - 128 && center.y <= bmax.y + 128 ) {
                const double shore = detail::feature_contains( *lake, center ) ? 0.0 :
                                     shore_distance( *lake, center );
                if( shore < distance ) {
                    distance = shore;
                    mouth_height = lake_height( world, *lake, true );
                }
            }
        } else if( seg.sea[end] ) {
            const point d = center - seg.endpoints[end];
            const double shore = std::hypot( d.x, d.y );
            if( shore < distance ) {
                distance = shore;
                mouth_height = 0.0;
            }
        }
    }
    if( !mouth_height ) {
        return height;
    }
    const double t = distance / 128.0;
    const double blend = t * t * ( 3.0 - 2.0 * t );
    return *mouth_height + blend * ( height - *mouth_height );
}

std::optional<water_level> query_river_water( const ccb::sim::WorldRuntime *world, point p,
        bool use_reference )
{
    constexpr int river_radius = 3 * tile_metres / 2;
    const auto &rivers = river_segments();
    const auto bucket = rivers.find( detail::water_bucket_cell( p ) );
    if( bucket == rivers.end() ) {
        return std::nullopt;
    }
    const double nearest_limit = river_radius * river_radius;
    double nearest = nearest_limit + ( use_reference ? 0.01 : 0.0 );
    std::optional<double> level;
    for( const river_segment &segment : bucket->second ) {
        const point offset = p - segment.from;
        const point delta = segment.to - segment.from;
        const double dx = delta.x;
        const double dy = delta.y;
        const double length_sq = dx * dx + dy * dy;
        if( length_sq == 0 ) {
            continue;
        }
        const double t = std::clamp( ( offset.x * dx + offset.y * dy ) / length_sq, 0.0, 1.0 );
        const double x = offset.x - t * dx;
        const double y = offset.y - t * dy;
        const double dist = x * x + y * y;
        if( dist > nearest_limit || ( level.has_value() && dist >= nearest ) ) {
            continue;
        }
        nearest = dist;
        double height = segment.upstream + t * ( segment.downstream - segment.upstream );
        const double length = std::sqrt( length_sq );
        const point center( std::lround( segment.from.x + t * dx ),
                            std::lround( segment.from.y + t * dy ) );
        for( const int side : {
                 -1, 1
                 } ) {
            const point bank = center + point( std::lround( -dy / length * 2 * river_radius * side ),
                                               std::lround( dx / length * 2 * river_radius * side ) );
            if( const auto elev = land_elevation( world, point_abs_ms( bank ) ) ) {
                height = std::min( height, *elev - 0.25 );
            }
        }
        level = use_reference ? adjust_river_mouth_height( world, segment, center, height ) : height;
    }
    if( !level ) {
        return std::nullopt;
    }
    const double depth = std::max( 0.5, 4.0 * ( 1.0 - nearest / ( river_radius * river_radius ) ) );
    return water_level{ *level, false, *level - depth };
}

std::optional<water_level> uncached_water_surface_elevation( const ccb::sim::WorldRuntime *world,
        point_abs_ms position, bool use_reference )
{
    const point p = position.raw();
    std::optional<water_level> lake_hit;
    detail::for_each_lake_at( p, [&]( const detail::feature & lake ) {
        if( !detail::feature_contains( lake, p ) ) {
            return true;
        }
        if( use_reference ) {
            const auto &references = lake_references();
            if( const auto known = references.find( &lake ); known != references.end() ) {
                const lake_reference &reference = known->second;
                std::optional<double> bed;
                if( reference.maximum_depth > 0 ) {
                    const auto [bmin, bmax] = detail::feature_bounds( lake );
                    const double radius = std::max( 1.0, std::min( bmax.x - bmin.x, bmax.y - bmin.y ) / 2.0 );
                    const double depth = std::min( reference.maximum_depth,
                                                   3.0 * reference.mean_depth * shore_distance( lake, p ) / radius );
                    bed = reference.elevation - std::max( 0.5, depth );
                }
                lake_hit = water_level{ reference.elevation, true, bed };
                return false;
            }
        }
        lake_hit = water_level{ lake_height( world, lake, false ), true };
        return false;
    } );
    if( lake_hit ) {
        return lake_hit;
    }
    if( const auto river_hit = query_river_water( world, p, use_reference ) ) {
        return river_hit;
    }
    if( const auto bed = dem_elevation( position ); bed && *bed < 0 &&
        !detail::atlas_contains_land( p ) ) {
        return water_level{ 0.0, true, bed };
    }
    return std::nullopt;
}

template<bool Reference>
std::optional<water_level> cached_water_surface( const ccb::sim::WorldRuntime *world,
        point_abs_ms position )
{
    hydrology_world_cache *const cache = get_hydro_cache( world );
    if( const auto cached = hydro_find( cache, [position]( const hydrology_world_cache & c ) {
    return Reference ? c.water_ref.find( position ) : c.water_live.find( position );
    } ) ) {
        return *cached;
    }
    const std::optional<water_level> level = uncached_water_surface_elevation(
                world, position, Reference );
    hydro_store( cache, [position, level]( hydrology_world_cache & c ) {
        if( Reference ) {
            c.water_ref.store( position, level );
        } else {
            c.water_live.store( position, level );
        }
    } );
    return level;
}

int bed_layer_from_metres( double bed_metres, double surface_metres )
{
    const double bed = std::max( -altitude_limit_m, bed_metres );
    return std::min( -1, static_cast<int>( std::floor( ( bed - surface_metres ) / floor_height_m ) ) );
}

} // namespace

namespace detail
{
terrain water_kind_at( const ccb::sim::WorldRuntime *world, point_abs_omt position )
{
    hydrology_world_cache *const cache = get_hydro_cache( world );
    if( const auto cached = hydro_find( cache, [position]( const hydrology_world_cache & c ) {
    return c.water_kinds.find( position );
    } ) ) {
        return *cached;
    }
    const terrain kind = raster( position, 1, 1 ).front();
    hydro_store( cache, [position, kind]( hydrology_world_cache & c ) {
        c.water_kinds.store( position, kind );
    } );
    return kind;
}
} // namespace detail

std::optional<water_level> water_surface_elevation( const ccb::sim::WorldRuntime *world,
        point_abs_ms position )
{
    return cached_water_surface<false>( world, position );
}

std::optional<water_level> generated_water_surface( const ccb::sim::WorldRuntime *world,
        point_abs_ms position )
{
    return cached_water_surface<true>( world, position );
}

std::optional<int> water_bed_layer( const ccb::sim::WorldRuntime *world, point_abs_omt position )
{
    hydrology_world_cache *const cache = get_hydro_cache( world );
    if( const auto cached = hydro_find( cache, [position]( const hydrology_world_cache & c ) {
    return c.water_beds.find( position );
    } ) ) {
        return *cached;
    }
    const auto level = generated_water_surface(
                           world, project_to<coords::ms>( position ) + point( SEEX, SEEY ) );
    std::optional<int> layer;
    if( level && level->bed_metres && detail::water_kind_at( world, position ) != terrain::land ) {
        layer = bed_layer_from_metres( *level->bed_metres, level->metres );
    }
    hydro_store( cache, [position, layer]( hydrology_world_cache & c ) {
        c.water_beds.store( position, layer );
    } );
    return layer;
}

std::optional<int> ocean_bed_layer( const ccb::sim::WorldRuntime *world, point_abs_omt position )
{
    hydrology_world_cache *const cache = get_hydro_cache( world );
    if( const auto cached = hydro_find( cache, [position]( const hydrology_world_cache & c ) {
    return c.ocean_beds.find( position );
    } ) ) {
        return *cached;
    }
    const point_abs_ms center = project_to<coords::ms>( position ) + point( SEEX, SEEY );
    std::optional<int> layer;
    if( detail::river_near( center.raw(), 3 * tile_metres / 2 ) ) {
        layer = water_bed_layer( world, position );
    } else if( const auto bed = dem_elevation( center ); bed && *bed < 0 ) {
        layer = bed_layer_from_metres( *bed, 0.0 );
    }
    hydro_store( cache, [position, layer]( hydrology_world_cache & c ) {
        c.ocean_beds.store( position, layer );
    } );
    return layer;
}

std::optional<int> ocean_bed_layer( point_abs_omt position )
{
    return ocean_bed_layer( nullptr, position );
}

std::optional<oter_id> underwater_terrain( const ccb::sim::WorldRuntime *world,
        const tripoint_abs_omt &position )
{
    if( position.z() >= 0 || !elevation_active( world ) ) {
        return std::nullopt;
    }
    const auto bed = water_bed_layer( world, position.xy() );
    if( !bed ) {
        return std::nullopt;
    }
    const terrain kind = detail::water_kind_at( world, position.xy() );
    if( kind == terrain::land ) {
        return std::nullopt;
    }
    if( position.z() < *bed ) {
        return oter_deep_rock.id();
    }
    const bool ocean = kind == terrain::ocean;
    return oter_str_id( position.z() == *bed ? ( ocean ? "ocean_bed" : "lake_bed" ) :
                        ( ocean ? "ocean_water_cube" : "lake_water_cube" ) ).id();
}

} // namespace north_america
