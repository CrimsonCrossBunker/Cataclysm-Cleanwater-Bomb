#include "domains/worldgen/north_america.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/world_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/lru_cache.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"
#include "domains/worldgen/north_america_surface_rock.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

static const furn_str_id furn_f_region_water_plant( "f_region_water_plant" );
static const furn_str_id furn_f_street_light( "f_street_light" );

static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_swater_dp( "t_swater_dp" );
static const ter_str_id ter_t_swater_sh( "t_swater_sh" );
static const ter_str_id ter_t_water_dp( "t_water_dp" );
static const ter_str_id ter_t_water_moving_dp( "t_water_moving_dp" );
static const ter_str_id ter_t_water_moving_sh( "t_water_moving_sh" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );

namespace north_america
{
namespace
{

constexpr int tile_metres = coords::map_squares_per( coords::scale::overmap_terrain );
constexpr int bank_radius = 96;
constexpr int halo_bucket_size = 64;
constexpr int halo_set_count = 128;
constexpr int halo_way_count = 4;

struct shore_square {
    terrain kind = terrain::land;
    terrain water_kind = terrain::land;
    point_abs_ms nearest_water;
    double distance = bank_radius + 1;
    bool shallow = false;
};
struct shore_plan {
    bool near_water = false;
    std::array<shore_square, 4 * SEEX *SEEY> squares{};
};
struct land_bucket {
    point position;
    unsigned long long stamp = 0;
    bool valid = false;
    std::array<unsigned char, halo_bucket_size *halo_bucket_size> dry{};
};
struct shore_world_cache {
    ccb::sim::OpaqueMutex mutex;
    lru_cache<point_abs_omt, std::shared_ptr<const shore_plan>> plans;
    lru_cache<point_abs_omt, int> dry_buildings;
    lru_cache<point_abs_omt, int> dry_roads;
    std::vector<land_bucket> halo_buckets;
    unsigned long long halo_tick = 0;
    shore_world_cache() : halo_buckets( halo_set_count * halo_way_count ) {}
};

shore_world_cache *get_shore_cache( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr ) {
        return nullptr;
    }
    return world->get_or_init_cache_ptr<shore_world_cache>(
               ccb::sim::WorldDomainSlot::na_shore_hydrology,
    []() -> std::shared_ptr<void> {
        return std::make_shared<shore_world_cache>();
    } );
}

std::array<bool, 4> saved_submaps( const mapgendata &dat )
{
    const tripoint_abs_sm origin = project_to<coords::sm>( dat.pos() );
    std::array<bool, 4> saved{};
    for( int i = 0; i < 4; ++i ) {
        saved[i] = dat.m.submaps().submap_exists( origin + point( i % 2, i / 2 ) );
    }
    return saved;
}

terrain nearest_wet_neighbor( const std::vector<terrain> &mask, int width, int x, int y )
{
    int nearest = 9;
    terrain result = terrain::land;
    for( int dy = -2; dy <= 2; ++dy ) {
        for( int dx = -2; dx <= 2; ++dx ) {
            const terrain neighbor = mask[( y + dy ) * width + x + dx];
            if( neighbor != terrain::land && dx * dx + dy * dy < nearest ) {
                nearest = dx * dx + dy * dy;
                result = neighbor;
            }
        }
    }
    return result;
}

void smooth_shore_mask( const std::vector<terrain> &mask, std::vector<terrain> &tiles,
                        int width, int height )
{
    constexpr std::array<int, 5> weights{{ 1, 4, 6, 4, 1 }};
    std::vector<int> wet_rows( width * height );
    for( int y = 0; y < height; ++y ) {
        for( int x = 2; x < width - 2; ++x ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                if( mask[y * width + x + dx] != terrain::land ) {
                    wet_rows[y * width + x] += weights[dx + 2];
                }
            }
        }
    }
    for( int y = 2; y < height - 2; ++y ) {
        for( int x = 2; x < width - 2; ++x ) {
            int wet = 0;
            for( int dy = -2; dy <= 2; ++dy ) {
                wet += weights[dy + 2] * wet_rows[( y + dy ) * width + x];
            }
            terrain &kind = tiles[y * width + x];
            if( wet <= 128 ) {
                kind = terrain::land;
            } else if( kind == terrain::land ) {
                kind = nearest_wet_neighbor( mask, width, x, y );
            }
        }
    }
}

// Exact smoothed-water test matching shore_plan_at() for margin in {0, 3}:
// smooth_shore_mask uses a 5x5 stencil (radius 2), so halo = margin + 2 yields
// identical smoothed tiles over [-margin .. 2*SEEX - 1 + margin].
bool site_clear_of_smoothed_water( point_abs_omt position, int min_dist_px )
{
    const int margin = min_dist_px > 0 ? min_dist_px - 1 : 0;
    constexpr int smooth_pad = 2;
    const int halo = margin + smooth_pad;
    const int width = SEEX * 2 + halo * 2;
    const int height = SEEY * 2 + halo * 2;
    const point origin = project_to<coords::ms>( position ).raw() - point( halo, halo );
    std::vector<terrain> tiles;
    detail::paint_water_mask( origin, width, height, 1, tiles );
    if( std::all_of( tiles.begin(), tiles.end(), []( terrain t ) {
    return t == terrain::land;
} ) ) {
        return true;
    }
    const std::vector<terrain> mask = tiles;
    smooth_shore_mask( mask, tiles, width, height );
    const int lo_x = halo;
    const int hi_x = halo + SEEX * 2 - 1;
    const int lo_y = halo;
    const int hi_y = halo + SEEY * 2 - 1;
    if( min_dist_px <= 0 ) {
        for( int y = lo_y; y <= hi_y; ++y ) {
            const std::size_t row = static_cast<std::size_t>( y ) * width;
            for( int x = lo_x; x <= hi_x; ++x ) {
                if( tiles[row + x] != terrain::land ) {
                    return false;
                }
            }
        }
        return true;
    }
    const int dist_sq_limit = min_dist_px * min_dist_px;
    for( int y = smooth_pad; y < height - smooth_pad; ++y ) {
        const int dy = y < lo_y ? ( lo_y - y ) : ( y > hi_y ? ( y - hi_y ) : 0 );
        const int dy2 = dy * dy;
        if( dy2 >= dist_sq_limit ) {
            continue;
        }
        const std::size_t row = static_cast<std::size_t>( y ) * width;
        for( int x = smooth_pad; x < width - smooth_pad; ++x ) {
            if( tiles[row + x] == terrain::land ) {
                continue;
            }
            const int dx = x < lo_x ? ( lo_x - x ) : ( x > hi_x ? ( x - hi_x ) : 0 );
            if( dx * dx + dy2 < dist_sq_limit ) {
                return false;
            }
        }
    }
    return true;
}

bool is_shallow_cell( const std::vector<terrain> &tiles, int width, point p )
{
    for( int dy = -3; dy <= 3; ++dy ) {
        for( int dx = -3; dx <= 3; ++dx ) {
            if( dx * dx + dy * dy <= 9 && tiles[( p.y + dy ) * width + p.x + dx] == terrain::land ) {
                return true;
            }
        }
    }
    return false;
}

void populate_shore_squares( const std::vector<terrain> &tiles, const std::vector<point> &nearest,
                             int width, int halo, point origin, shore_plan &plan )
{
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const point p( x + halo, y + halo );
            const int index = p.y * width + p.x;
            shore_square &square = plan.squares[y * 2 * SEEX + x];
            square.kind = tiles[index];
            if( nearest[index].x < 0 ) {
                continue;
            }
            const point delta = p - nearest[index];
            square.distance = std::hypot( delta.x, delta.y );
            square.nearest_water = point_abs_ms( origin + nearest[index] );
            square.water_kind = tiles[nearest[index].y * width + nearest[index].x];
            plan.near_water |= square.distance <= bank_radius;
            if( square.kind != terrain::land ) {
                square.shallow = is_shallow_cell( tiles, width, p );
            }
        }
    }
}

std::shared_ptr<const shore_plan> shore_plan_at( const ccb::sim::WorldRuntime *world,
        point_abs_omt position )
{
    shore_world_cache *const cache = get_shore_cache( world );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        if( auto found = cache->plans.get( position, nullptr ) ) {
            return found;
        }
    }
    constexpr int radius = ( bank_radius + tile_metres - 1 ) / tile_metres + 1;
    const auto coarse = cached_terrain_rect( world, position - point( radius, radius ),
                        radius * 2 + 1, radius * 2 + 1 );
    if( std::all_of( coarse.begin(), coarse.end(), []( terrain t ) {
    return t == terrain::land;
} ) ) {
        static const std::shared_ptr<const shore_plan> empty_land_plan = std::make_shared<shore_plan>();
        if( cache ) {
            ccb::sim::OpaqueLock lock( cache->mutex );
            cache->plans.insert( 256, position, empty_land_plan );
        }
        return empty_land_plan;
    }
    auto plan = std::make_shared<shore_plan>();
    constexpr int halo = bank_radius + 2;
    constexpr int width = SEEX * 2 + halo * 2;
    constexpr int height = SEEY * 2 + halo * 2;
    const point origin = project_to<coords::ms>( position ).raw() - point( halo, halo );
    std::vector<terrain> tiles;
    detail::paint_water_mask( origin, width, height, 1, tiles );
    const std::vector<terrain> mask = tiles;
    smooth_shore_mask( mask, tiles, width, height );
    populate_shore_squares( tiles, detail::nearest_water_cells( tiles, width, height ),
                            width, halo, origin, *plan );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        cache->plans.insert( 256, position, plan );
    }
    return plan;
}

std::optional<water_level> shore_water_level( const ccb::sim::WorldRuntime *world,
        point_abs_ms position, terrain kind )
{
    if( kind == terrain::ocean ) {
        return water_level{ 0.0, true };
    }
    auto level = generated_water_surface( world, position );
    for( int dy = -2; dy <= 2 && !level; ++dy ) {
        for( int dx = -2; dx <= 2 && !level; ++dx ) {
            level = generated_water_surface( world, position + point( dx, dy ) );
        }
    }
    return level;
}

bool natural_shore_furniture( const furn_id &id )
{
    if( !id ) {
        return false;
    }
    const furn_t &furniture = id.obj();
    if( !furniture.base_item.is_null() ) {
        return false;
    }
    const std::string &name = id.id().str();
    const bool harvestable = std::any_of( furniture.harvest_by_season.begin(),
    furniture.harvest_by_season.end(), []( const harvest_id & h ) {
        return !h.is_null();
    } );
    return furniture.has_flag( ter_furn_flag::TFLAG_FLOWER ) ||
           ( furniture.has_flag( ter_furn_flag::TFLAG_ORGANIC ) &&
             furniture.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ) ||
           ( furniture.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) && harvestable ) ||
           name.compare( 0, 10, "f_boulder_" ) == 0 || name.compare( 0, 7, "f_rock_" ) == 0;
}
std::uint32_t shore_plant_seed( const ccb::sim::WorldRuntime *world, point_abs_ms position )
{
    const std::uint32_t world_seed = world != nullptr ? ccb::domains::game::get_seed( *world ) : 0U;
    std::uint32_t seed = static_cast<std::uint32_t>( position.x() ) * 3619419497U ^
                         static_cast<std::uint32_t>( position.y() ) * 19349663U ^ world_seed;
    seed ^= seed >> 16;
    seed *= 0x7feb352dU;
    return seed ^ ( seed >> 15 );
}
std::array<unsigned char, halo_bucket_size *halo_bucket_size> build_land_halo_bucket(
    const ccb::sim::WorldRuntime *world, const point &bucket, int margin )
{
    const int grid_side = halo_bucket_size + margin * 2;
    const std::vector<terrain> grid = cached_terrain_rect(
                                          world, point_abs_omt( bucket * halo_bucket_size ) - point( margin, margin ),
                                          grid_side, grid_side );
    std::array<unsigned char, halo_bucket_size *halo_bucket_size> dry{};
    for( int gy = 0; gy < halo_bucket_size; ++gy ) {
        for( int gx = 0; gx < halo_bucket_size; ++gx ) {
            bool all_dry = true;
            for( int dy = 0; dy <= margin * 2 && all_dry; ++dy ) {
                const std::size_t row = ( gy + dy ) * grid_side + gx;
                for( int dx = 0; dx <= margin * 2 && all_dry; ++dx ) {
                    all_dry = grid[row + dx] == terrain::land;
                }
            }
            dry[gy * halo_bucket_size + gx] = all_dry ? 1 : 0;
        }
    }
    return dry;
}

bool all_land_halo( const ccb::sim::WorldRuntime *world, point_abs_omt position )
{
    constexpr int margin = 2;
    const auto bucket_coord = []( int v ) {
        return v >= 0 ? v / halo_bucket_size : ( v - halo_bucket_size + 1 ) / halo_bucket_size;
    };
    const point bucket( bucket_coord( position.x() ), bucket_coord( position.y() ) );
    const point local = position.raw() - bucket * halo_bucket_size;
    const int index = local.y * halo_bucket_size + local.x;
    const std::size_t base = ( ( static_cast<unsigned int>( bucket.x ) * 73856093u ^
                                 static_cast<unsigned int>( bucket.y ) * 19349663u ) &
                               ( halo_set_count - 1 ) ) * halo_way_count;
    shore_world_cache *const cache = get_shore_cache( world );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        for( int w = 0; w < halo_way_count; ++w ) {
            land_bucket &slot = cache->halo_buckets[base + w];
            if( slot.valid && slot.position == bucket ) {
                slot.stamp = ++cache->halo_tick;
                return slot.dry[index] != 0;
            }
        }
    }
    // Check a 5x5 OMT halo so smoothed river/lake corners inside shore_plan_at never slip between
    // 24 m OMT center samples.
    const auto dry = build_land_halo_bucket( world, bucket, margin );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        land_bucket *target = &cache->halo_buckets[base];
        for( int w = 0; w < halo_way_count; ++w ) {
            land_bucket &slot = cache->halo_buckets[base + w];
            if( slot.valid && slot.position == bucket ) {
                return slot.dry[index] != 0;
            }
            if( !slot.valid || ( target->valid && slot.stamp < target->stamp ) ) {
                target = &slot;
            }
        }
        target->dry = dry;
        target->position = bucket;
        target->stamp = ++cache->halo_tick;
        target->valid = true;
    }
    return dry[index] != 0;
}

void clear_reclaimed_road_vehicles( mapgendata &dat, const shore_plan &plan,
                                    const std::array<bool, 4> &saved )
{
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            if( saved[y / SEEY * 2 + x / SEEX] ||
                plan.squares[y * 2 * SEEX + x].kind == terrain::land ) {
                continue;
            }
            if( const optional_vpart_position vp = dat.m.veh_at( tripoint_bub_ms( x, y, 0 ) ) ) {
                if( !vp->vehicle().is_watercraft() ) {
                    dat.m.destroy_vehicle( &vp->vehicle() );
                }
            }
        }
    }
}

const weighted_int_list<furn_id> *find_water_plants( const mapgendata &dat )
{
    for( const auto &mapping : dat.region.get_settings_terrain_furniture().ter_furn ) {
        if( mapping->replaced_furn_id == furn_f_region_water_plant.id() ) {
            return &mapping->furniture;
        }
    }
    return nullptr;
}

double bank_elevation( const ccb::sim::WorldRuntime *world, const shore_square &square,
                       point_abs_ms absolute, double natural_height )
{
    if( square.kind != terrain::land || square.distance > bank_radius || square.distance <= 0 ) {
        return natural_height;
    }
    const auto level = shore_water_level( world, square.nearest_water, square.water_kind );
    if( !level ) {
        return natural_height;
    }
    const point normal = absolute.raw() - square.nearest_water.raw();
    const point inland( std::lround( normal.x * bank_radius / square.distance ),
                        std::lround( normal.y * bank_radius / square.distance ) );
    const double reference = surface_elevation( world, square.nearest_water + inland );
    const double bank_width = std::clamp( 1.5 * std::abs( reference - level->metres ) / 0.15,
                                          24.0, static_cast<double>( bank_radius ) );
    if( square.distance >= bank_width ) {
        return natural_height;
    }
    double blend = std::clamp( ( square.distance - 1.0 ) / ( bank_width - 1.0 ), 0.0, 1.0 );
    blend = blend * blend * ( 3.0 - 2.0 * blend );
    return level->metres + 0.25 + blend * ( natural_height - level->metres - 0.25 );
}

void shape_shore_land_tile( mapgendata &dat, const shore_square &square,
                            const point_abs_ms &origin, const tripoint_bub_ms &p, bool water )
{
    if( water ) {
        dat.m.ter_set( p, ter_t_grass );
        dat.m.furn_set( p, furn_str_id::NULL_ID() );
    }
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    if( square.distance > bank_radius || !elevation_active( world ) ) {
        return;
    }
    const point_abs_ms absolute = origin + p.xy().raw();
    const double natural_height = surface_elevation( world, absolute );
    const double height = bank_elevation( world, square, absolute, natural_height );
    if( std::abs( height - natural_height ) >= 0.005 ) {
        dat.m.set_surface_grade( p, { static_cast<int>( std::lround( height * 100 ) ), 0 } );
    }
}

void shape_shore_water_tile( mapgendata &dat, const shore_square &square,
                             const point_abs_ms &origin,
                             const tripoint_bub_ms &p, const graded_surface *grade,
                             const weighted_int_list<furn_id> *water_plants )
{
    const terrain target = square.kind;
    const bool shallow = square.shallow;
    const ter_str_id &id = target == terrain::ocean ? ( shallow ? ter_t_swater_sh : ter_t_swater_dp ) :
                           target == terrain::river ? ( shallow ? ter_t_water_moving_sh : ter_t_water_moving_dp ) :
                           ( shallow ? ter_t_water_sh : ter_t_water_dp );
    dat.m.ter_set( p, id );
    dat.m.furn_set( p, furn_str_id::NULL_ID() );
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    const point_abs_ms absolute = origin + p.xy().raw();
    if( shallow && target != terrain::ocean && water_plants ) {
        const std::uint32_t seed = shore_plant_seed( world, absolute );
        const double px = absolute.x(), py = absolute.y();
        const double patch = std::sin( px / 19.0 ) * std::cos( py / 23.0 ) +
                             0.5 * std::sin( ( px + py ) / 37.0 );
        if( patch > 0.0 && seed % 4 == 0 ) {
            if( const furn_id *plant = water_plants->pick( seed >> 2 ) ) {
                dat.m.furn_set( p, *plant );
            }
        }
    }
    if( elevation_active( world ) ) {
        const auto level = shore_water_level( world, absolute, target );
        if( level && ( grade ||
                       std::abs( level->metres - surface_elevation( world, absolute ) ) >= 0.005 ) ) {
            // Store the waterline itself, never the interpolated bank or riverbed.
            dat.m.set_surface_grade( p, { static_cast<int>( std::lround( level->metres * 100 ) ), 0 } );
        }
    }
}

void shape_shore_cell( mapgendata &dat, const shore_square &square,
                       const point_abs_ms &origin, const tripoint_bub_ms &p,
                       bool bridgehead, bool bank_only,
                       const weighted_int_list<furn_id> *water_plants,
                       const transport_detail::wide_bridge_query *bridge_q )
{
    const ter_id current = dat.m.ter( p );
    const bool water = current->has_flag( ter_furn_flag::TFLAG_SWIMMABLE );
    const bool natural = water || natural_rock_surface( current ) ||
                         current->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
                         current->has_flag( ter_furn_flag::TFLAG_TREE ) ||
                         current->has_flag( ter_furn_flag::TFLAG_YOUNG ) ||
                         current->has_flag( ter_furn_flag::TFLAG_SHRUB );
    bool on_bridge_approach = false;
    if( bridge_q != nullptr ) {
        const point abs_p = origin.raw() + p.xy().raw();
        for( const transport_detail::wide_bridge_span *span : bridge_q->candidates ) {
            if( span->ramp_distance( abs_p ) >= 0.0 ) {
                on_bridge_approach = true;
                break;
            }
        }
    }
    const bool road_apron = !bridgehead && !on_bridge_approach &&
                            ( current->has_flag( ter_furn_flag::TFLAG_ROAD ) ||
                              current == ter_t_sidewalk.id() || current == ter_t_guardrail.id() );
    const terrain target = square.kind;
    const graded_surface *grade = dat.m.get_surface_grade( p );
    const furn_id furniture = dat.m.furn( p );
    const bool clear_furn = !furniture || natural_shore_furniture( furniture ) ||
                            ( road_apron && furniture == furn_f_street_light.id() );
    const bool reclaim_water = !bank_only && target != terrain::land && ( natural || road_apron );
    const bool shape_bank = target == terrain::land && natural && ( !bank_only || !water );
    // Ground furniture follows a dry natural bank without being removed.
    const bool changes_terrain = reclaim_water || ( shape_bank && water );
    if( ( !reclaim_water && !shape_bank ) ||
        ( !road_apron && current->has_flag( ter_furn_flag::TFLAG_ROAD ) ) ||
        current->has_flag( ter_furn_flag::TFLAG_RAMP ) ||
        current->has_flag( ter_furn_flag::TFLAG_RAMP_UP ) ||
        current->has_flag( ter_furn_flag::TFLAG_RAMP_DOWN ) ||
        current->has_flag( ter_furn_flag::TFLAG_RAIL ) ||
        current->has_flag( ter_furn_flag::TFLAG_INDOORS ) ||
        current->has_flag( ter_furn_flag::TFLAG_WALL ) ||
        ( grade && ( grade->built_at > 0 || target == terrain::land ) ) ||
        dat.m.veh_at( p ) || ( changes_terrain && !clear_furn ) ) {
        return;
    }
    if( target == terrain::land ) {
        shape_shore_land_tile( dat, square, origin, p, water );
    } else {
        shape_shore_water_tile( dat, square, origin, p, grade, water_plants );
    }
}

} // namespace

detail::rock_surface detail::shore_rock_surface( const ccb::sim::WorldRuntime *world,
        const point_abs_ms &position, const ter_id rock )
{
    const point_abs_omt omt = project_to<coords::omt>( position );
    const auto plan = shore_plan_at( world, omt );
    const point local = position.raw() - project_to<coords::ms>( omt ).raw();
    const shore_square &square = plan->squares[local.y * 2 * SEEX + local.x];
    if( square.kind != terrain::land ) {
        if( const auto level = shore_water_level( world, position, square.kind ) ) {
            const ter_str_id &water = square.kind == terrain::ocean ?
                                      ( square.shallow ? ter_t_swater_sh : ter_t_swater_dp ) :
                                      square.kind == terrain::river ?
                                      ( square.shallow ? ter_t_water_moving_sh : ter_t_water_moving_dp ) :
                                      ( square.shallow ? ter_t_water_sh : ter_t_water_dp );
            return { water.id(), static_cast<int>( std::lround( level->metres * 100 ) ) };
        }
    }
    const double height = bank_elevation( world, square, position,
                                          surface_elevation( world, position ) );
    return { rock, static_cast<int>( std::lround( height * 100 ) ) };
}

double shore_bank_elevation( const ccb::sim::WorldRuntime *world, point_abs_ms position,
                             double natural_height )
{
    const point_abs_omt omt = project_to<coords::omt>( position );
    const auto plan = shore_plan_at( world, omt );
    const point local = position.raw() - project_to<coords::ms>( omt ).raw();
    return bank_elevation( world, plan->squares[local.y * 2 * SEEX + local.x], position,
                           natural_height );
}

bool dry_building_site( const ccb::sim::WorldRuntime *world, point_abs_omt position )
{
    if( all_land_halo( world, position ) ) {
        return true;
    }
    shore_world_cache *const cache = get_shore_cache( world );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        const int found = cache->dry_buildings.get( position, -1 );
        if( found >= 0 ) {
            return found != 0;
        }
    }
    const bool dry = site_clear_of_smoothed_water( position, 4 );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        cache->dry_buildings.insert( 16384, position, dry ? 1 : 0 );
    }
    return dry;
}

bool dry_building_site( point_abs_omt position )
{
    return dry_building_site( nullptr, position );
}

bool dry_road_site( const ccb::sim::WorldRuntime *const world, point_abs_omt position )
{
    if( all_land_halo( world, position ) ) {
        return true;
    }
    if( transport_detail::atlas_terrain_at( world, position ) != terrain::land ) {
        return false;
    }
    shore_world_cache *const cache = get_shore_cache( world );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        const int found = cache->dry_roads.get( position, -1 );
        if( found >= 0 ) {
            return found != 0;
        }
    }
    const bool dry = site_clear_of_smoothed_water( position, 0 );
    if( cache ) {
        ccb::sim::OpaqueLock lock( cache->mutex );
        cache->dry_roads.insert( 16384, position, dry ? 1 : 0 );
    }
    return dry;
}

bool shoreline_water_tiles( const ccb::sim::WorldRuntime *world, point_abs_omt position,
                            std::array<terrain, 2 * SEEX * 2 * SEEY> &kinds,
                            std::array<double, 2 * SEEX * 2 * SEEY> *distances )
{
    const auto plan = shore_plan_at( world, position );
    if( !plan->near_water ) {
        return false;
    }
    for( std::size_t i = 0; i < plan->squares.size(); ++i ) {
        kinds[i] = plan->squares[i].kind;
        if( distances ) {
            ( *distances )[i] = plan->squares[i].distance;
        }
    }
    return true;
}

bool shoreline_water_tiles( point_abs_omt position,
                            std::array<terrain, 2 * SEEX * 2 * SEEY> &kinds,
                            std::array<double, 2 * SEEX * 2 * SEEY> *distances )
{
    return shoreline_water_tiles( nullptr, position, kinds, distances );
}

void shape_shoreline( mapgendata &dat )
{
    const bool bridgehead = dat.terrain_type()->get_type_id().str() == "bridgehead_ground";
    if( dat.zlevel() != 0 || !active( dat.m.world() ) ||
        dat.terrain_type()->is_highway_special() ) {
        return;
    }
    const bool bank_only = dat.terrain_type()->has_flag( oter_flags::bridge ) && !bridgehead;
    const auto plan = shore_plan_at( dat.m.world(), dat.pos().xy() );
    if( !plan->near_water ) {
        return;
    }
    const auto saved = saved_submaps( dat );
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const weighted_int_list<furn_id> *const water_plants = bank_only ? nullptr : find_water_plants(
                dat );
    if( !bank_only && !bridgehead && dat.terrain_type()->is_road() ) {
        // Road mapgen runs before shoreline smoothing and can spawn cars on tiles
        // whose bank is reclaimed as water; clear non-watercraft wrecks before flooding.
        clear_reclaimed_road_vehicles( dat, *plan, saved );
    }
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    const std::optional<transport_detail::wide_bridge_query> bridge_q =
        ( !bank_only && !bridgehead && mapped )
        ? std::optional<transport_detail::wide_bridge_query>(
            std::in_place, dat.m.world(), dat.pos().xy(), mapped, arterials )
        : std::nullopt;
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            if( saved[y / SEEY * 2 + x / SEEX] ) {
                continue;
            }
            shape_shore_cell( dat, plan->squares[y * 2 * SEEX + x], origin,
                              tripoint_bub_ms( x, y, 0 ), bridgehead, bank_only, water_plants,
                              bridge_q ? &*bridge_q : nullptr );
        }
    }
}

} // namespace north_america
