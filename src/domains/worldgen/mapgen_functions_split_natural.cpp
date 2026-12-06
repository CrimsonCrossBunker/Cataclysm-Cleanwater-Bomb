#include "domains/worldgen/mapgen_functions.h"

#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/flood_fill.h"
#include "domains/worldgen/mapgen_functions_split_internal.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/mapgenformat.h"
#include "domains/systems/math_defines.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/rng.h"
#include "domains/map/submap.h"
#include "domains/map/trap.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/systems/weighted_list.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"

class Creature;

static const oter_str_id oter_river_c_not_ne( "river_c_not_ne" );
static const oter_str_id oter_river_c_not_nw( "river_c_not_nw" );
static const oter_str_id oter_river_c_not_se( "river_c_not_se" );
static const oter_str_id oter_river_c_not_sw( "river_c_not_sw" );
static const oter_str_id oter_river_east( "river_east" );
static const oter_str_id oter_river_nw( "river_nw" );
static const oter_str_id oter_river_se( "river_se" );
static const oter_str_id oter_river_south( "river_south" );
static const oter_str_id oter_river_sw( "river_sw" );
static const oter_str_id oter_river_west( "river_west" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_water_moving_dp( "t_water_moving_dp" );
static const ter_str_id ter_t_water_moving_sh( "t_water_moving_sh" );

static void mapgen_river_curved_not_corner( map *const m, int corner )
{
    // Rotate the map backwards so the corner to carve is the north-east one, where
    // the carve below is laid out, and rotate the result back afterwards.
    ccb::domains::maps::rotate( *(m),  4 - corner );
    // Deep water everywhere except that corner: land right at the corner
    // (circle_edge <= 8), a shallow water ring around it (<= 36) and occasionally
    // clay or sand where the two meet (circle_edge == 9).
    const int north_edge = ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  16, 18 );
    const int east_edge = ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  4, 8 );

    for( int x = north_edge; x < SEEX * 2; x++ ) {
        for( int y = 0; y < east_edge; y++ ) {
            const int circle_edge = ( ( SEEX * 2 - x ) * ( SEEX * 2 - x ) ) + ( y * y );
            if( circle_edge <= 8 ) {
                m->ter_set( point_bub_ms( x, y ), grass_or_dirt( ( m != nullptr ? m->world() : nullptr ) ) );
            } else if( circle_edge == 9 &&
                       ccb::sim::random::chance( ( m != nullptr ? m->world() : nullptr ),  25 ) ) {
                // Has to stay chained to the land branch above: as a standalone `if`
                // it captured the `else` below, so every land tile of the corner was
                // immediately overwritten with shallow water.
                m->ter_set( point_bub_ms( x, y ), clay_or_sand( ( m != nullptr ? m->world() : nullptr ) ) );
            } else if( circle_edge <= 36 ) {
                m->ter_set( point_bub_ms( x, y ), ter_t_water_moving_sh );
            }
        }
    }

    ccb::domains::maps::rotate( *(m),  corner );
}

void mapgen_river_curved_not( mapgendata &dat )
{
    map *const m = &dat.m;

    // A narrow river can be pinched hard enough that the corners of both banks fall
    // into the same overmap tile, but the tile's id only stands for one of them (see
    // overmap::build_river_shores).  Carve the corner the id stands for, as before,
    // and additionally every corner whose diagonal neighbour is land, so that neither
    // bank loses its corner.  Corner order matches the rotation used below and
    // overmap::build_river_shores: 0 = NE, 1 = SE, 2 = SW, 3 = NW.
    // dat.t_nesw[4..7] are the NE/SE/SW/NW neighbours (see src/mapgendata.cpp).
    int corners = 0;
    if( dat.terrain_type() == oter_river_c_not_ne ) {
        corners |= 1 << 0;
    } else if( dat.terrain_type() == oter_river_c_not_se ) {
        corners |= 1 << 1;
    } else if( dat.terrain_type() == oter_river_c_not_sw ) {
        corners |= 1 << 2;
    } else if( dat.terrain_type() == oter_river_c_not_nw ) {
        corners |= 1 << 3;
    }
    for( int i = 0; i < 4; i++ ) {
        if( !is_water_body( dat.t_nesw[4 + i] ) ) {
            corners |= 1 << i;
        }
    }

    fill_background( m, ter_t_water_moving_dp );
    for( int i = 0; i < 4; i++ ) {
        if( corners & ( 1 << i ) ) {
            mapgen_river_curved_not_corner( m, i );
        }
    }
}

void mapgen_river_straight( mapgendata &dat )
{
    map *const m = &dat.m;
    int rot = 0;

    if( dat.terrain_type() == oter_river_east ) {
        rot = 1;
    } else if( dat.terrain_type() == oter_river_south ) {
        rot = 2;
    } else if( dat.terrain_type() == oter_river_west ) {
        rot = 3;
    }

    // Rotate the map backwards so things can can be placed in their 'normal' orientation.
    ccb::domains::maps::rotate( *(m),  4 - rot );

    fill_background( m, ter_t_water_moving_dp );

    for( int x = 0; x < SEEX * 2; x++ ) {
        int ground_edge = ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  1, 3 );
        int shallow_edge = ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  4, 6 );
        line( m, grass_or_dirt( ( m != nullptr ? m->world() : nullptr ) ), point_bub_ms( x, 0 ),
              point_bub_ms( x, ground_edge ), dat.zlevel() );
        if( ccb::sim::random::chance( ( m != nullptr ? m->world() : nullptr ),  25 ) ) {
            m->ter_set( point_bub_ms( x, ++ground_edge ),
                        clay_or_sand( ( m != nullptr ? m->world() : nullptr ) ) );
        }
        line( m, ter_t_water_moving_sh, point_bub_ms( x, ++ground_edge ), point_bub_ms( x, shallow_edge ),
              dat.zlevel() );
    }

    // finally, unrotate the map back to its normal orientation, resulting in the new addition being rotated.
    ccb::domains::maps::rotate( *(m),  rot );
}

void mapgen_river_curved( mapgendata &dat )
{
    map *const m = &dat.m;
    int rot = 0;

    if( dat.terrain_type() == oter_river_se ) {
        rot = 1;
    } else if( dat.terrain_type() == oter_river_sw ) {
        rot = 2;
    } else if( dat.terrain_type() == oter_river_nw ) {
        rot = 3;
    }

    // Rotate the map backwards so things can can be placed in their 'normal' orientation.
    ccb::domains::maps::rotate( *(m),  4 - rot );

    fill_background( m, ter_t_water_moving_dp );
    // NE corner deep, other corners are shallow.  do 2 passes: one x, one y
    for( int x = 0; x < SEEX * 2; x++ ) {
        int ground_edge = ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  1, 3 );
        int shallow_edge = ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  4, 6 );
        line( m, grass_or_dirt( ( m != nullptr ? m->world() : nullptr ) ), point_bub_ms( x, 0 ),
              point_bub_ms( x, ground_edge ), dat.zlevel() );
        if( ccb::sim::random::chance( ( m != nullptr ? m->world() : nullptr ),  25 ) ) {
            m->ter_set( point_bub_ms( x, ++ground_edge ),
                        clay_or_sand( ( m != nullptr ? m->world() : nullptr ) ) );
        }
        line( m, ter_t_water_moving_sh, point_bub_ms( x, ++ground_edge ), point_bub_ms( x, shallow_edge ),
              dat.zlevel() );
    }
    for( int y = 0; y < SEEY * 2; y++ ) {
        int ground_edge = ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  19, 21 );
        int shallow_edge = ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  16, 18 );
        line( m, grass_or_dirt( ( m != nullptr ? m->world() : nullptr ) ), point_bub_ms( ground_edge, y ),
              point_bub_ms( SEEX * 2 - 1, y ),
              dat.zlevel() );
        if( ccb::sim::random::chance( ( m != nullptr ? m->world() : nullptr ),  25 ) ) {
            m->ter_set( point_bub_ms( --ground_edge, y ),
                        clay_or_sand( ( m != nullptr ? m->world() : nullptr ) ) );
        }
        line( m, ter_t_water_moving_sh, point_bub_ms( shallow_edge, y ), point_bub_ms( --ground_edge, y ),
              dat.zlevel() );
    }

    // finally, unrotate the map back to its normal orientation, resulting in the new addition being rotated.
    ccb::domains::maps::rotate( *(m),  rot );
}

namespace
{

constexpr int forest_perimeter_size = SEEX * 4 + SEEY * 4;
constexpr int forest_average_depth = 5 * SEEX / 12;
constexpr int forest_average_extra_critical_points = 1;
constexpr int forest_biome_transition_abruptness = 1;
constexpr int forest_border_deviation = 3;
constexpr float forest_border_curviness = 2;
constexpr float forest_depth_deviation = 1;
constexpr int forest_groundcover_margin = forest_average_depth / 2;
constexpr float forest_self_scalar = 3.0f;

struct forest_feather_context {
    int max_factor = 0;
    int factor = 0;
    forest_biome_mapgen self_biome;
    std::array<const forest_biome_mapgen *, 8> adjacent_biomes{};
    std::array<int, forest_perimeter_size> perimeter_depth{};
};

int forest_sparseness_adjacency_factor( const region_settings_forest_mapgen &settings_forest_comp,
                                        const oter_id &ot )
{
    const auto biome = settings_forest_comp.oter_to_biomes.find( ot->get_type_id() );
    if( biome == settings_forest_comp.oter_to_biomes.end() ) {
        return 0;
    }
    const forest_biome_mapgen_id &found_biome = biome->second;
    return found_biome->sparseness_adjacency_factor;
}

std::array<int, forest_perimeter_size> compute_forest_perimeter_depth( const map *m )
{
    // Keep track of the "true perimeter" of the biome. It has a curve to make it seem natural.
    std::array<int, 8> border_depth{};
    for( int bd_x = 0; bd_x < 2; bd_x++ ) {
        for( int bd_y = 0; bd_y < 2; bd_y++ ) {
            // Use the corners of the overmap tiles as hash seeds.
            point_abs_ms global_corner = m->get_abs( tripoint_bub_ms( bd_x * SEEX * 2, bd_y * SEEY * 2,
                                         m->get_abs_sub().z() ) ).xy();
            uint32_t net_hash = std::hash<uint32_t> {}( global_corner.x() ) ^
                                ( std::hash<int> {}( global_corner.y() ) << 1 );
            uint32_t h_hash = net_hash;
            uint32_t v_hash = std::hash<uint32_t> {}( net_hash );
            float h_unit_hash = static_cast<float>( h_hash ) / static_cast<float>( UINT32_MAX );
            float v_unit_hash = static_cast<float>( v_hash ) / static_cast<float>( UINT32_MAX );
            float mag = forest_depth_deviation * std::sqrt( -2. * log( h_unit_hash ) );
            int h_norm_transform = static_cast<int>( clamp( std::round( mag * std::cos(
                                       2 * M_PI * v_unit_hash ) + forest_average_depth ), static_cast<double>( INT32_MIN ),
                                   static_cast<double>( INT32_MAX ) ) );
            int v_norm_transform = static_cast<int>( clamp( std::round( mag * std::sin(
                                       2 * M_PI * v_unit_hash ) + forest_average_depth ), static_cast<double>( INT32_MIN ),
                                   static_cast<double>( INT32_MAX ) ) );

            int corner_index = bd_x ? 1 + bd_y : 3 * bd_y; // Counterclockwise labeling.
            border_depth[corner_index] = std::abs( h_norm_transform );
            border_depth[corner_index + 4] = std::abs( v_norm_transform );
        }
    }

    static constexpr std::array<int, 8> edge_corner_mappings = { 0, 5, 3, 4, 1, 6, 2, 7 };
    std::array<int, forest_perimeter_size> perimeter_depth{};
    for( int edge = 0; edge < 4; edge++ ) {
        int perimeter_depth_offset = ( SEEX * 2 ) * ( ( edge + 1 ) / 2 ) + ( SEEY * 2 ) * ( edge / 2 );
        int edge_length = edge % 2 == 0 ? SEEX * 2 : SEEY * 2;
        int interediary_crit_point_count = std::round(
                                               rng_normal( ( m != nullptr ? m->world() : nullptr ),  0,
                                                       forest_average_extra_critical_points * 2 ) );
        std::vector<int> critical_point_displacements( interediary_crit_point_count + 2 );
        std::vector<int> critical_point_depths( interediary_crit_point_count + 2 );
        critical_point_displacements[0] = 0;
        critical_point_displacements[interediary_crit_point_count + 1] = edge_length;
        critical_point_depths[0] = border_depth[edge_corner_mappings[edge]];
        critical_point_depths[interediary_crit_point_count + 1] =
            border_depth[edge_corner_mappings[edge + 4]];
        for( int ci = 1; ci < interediary_crit_point_count + 1; ci++ ) {
            critical_point_displacements[ci] = clamp<int>( std::abs( static_cast<int>( std::round(
                                                   normal_roll( ( m != nullptr ? m->world() : nullptr ),
                                                           static_cast<double>( edge_length * ( ci - 1 ) ) /
                                                           ( interediary_crit_point_count + 2 ), forest_border_deviation ) ) ) ),
                                               1, edge_length - 2 );
            critical_point_depths[ci] = static_cast<int>( std::round( std::abs( normal_roll( (
                                            m != nullptr ? m->world() : nullptr ),
                                        forest_average_depth, forest_depth_deviation ) ) ) );
            if( critical_point_displacements[ci] < critical_point_displacements[ci - 1] ) {
                std::swap( critical_point_displacements[ci], critical_point_displacements[ci - 1] );
            }
        }

        int ubidx = 1;
        for( int step = 0; step < edge_length; step++ ) {
            while( step > critical_point_displacements[ubidx] ) {
                if( ++ubidx > interediary_crit_point_count + 1 ) {
                    ubidx = interediary_crit_point_count + 1;
                    break;
                }
            }
            float w_left = std::pow( std::abs( critical_point_displacements[ubidx - 1] - step ) + 1,
                                     -forest_border_curviness );
            float w_right = std::pow( std::abs( critical_point_displacements[ubidx] - step ) + 1,
                                      -forest_border_curviness );
            perimeter_depth[perimeter_depth_offset + step] = std::round(
                        ( w_left * critical_point_depths[ubidx - 1] +
                          w_right * critical_point_depths[ubidx] ) / ( w_left + w_right ) );
            if( perimeter_depth[perimeter_depth_offset + step] < 1 ) {
                perimeter_depth[perimeter_depth_offset + step] = 1;
            }
        }
    }
    return perimeter_depth;
}

void unify_continuous_forest_border( const forest_biome_mapgen *self_biome_ptr,
                                     const forest_biome_mapgen *ccw,
                                     const forest_biome_mapgen *corner,
                                     const forest_biome_mapgen *cw,
                                     float *ccw_weight, float *cw_weight, float *self_weight )
{
    if( ccw != cw ) {
        if( ccw == corner && cw == self_biome_ptr ) {
            *cw_weight = *cw_weight / ( *self_weight + *cw_weight );
            *self_weight = *self_weight - *cw_weight;
        } else if( cw == corner && ccw == self_biome_ptr ) {
            *ccw_weight = *ccw_weight / ( *self_weight + *ccw_weight );
            *self_weight = *self_weight - *cw_weight;
        }
    }
}

void unify_all_forest_borders( const forest_feather_context &ctx,
                               std::array<float, 4> &cardinal_four_weights,
                               float *self_weight, const point &p )
{
    const auto &adjacent_biomes = ctx.adjacent_biomes;
    const forest_biome_mapgen *self_ptr = &ctx.self_biome;
    if( p.x < SEEX ) {
        if( p.y < SEEY ) {
            unify_continuous_forest_border( self_ptr, adjacent_biomes[3], adjacent_biomes[7],
                                            adjacent_biomes[0],
                                            // NOLINTNEXTLINE(readability-container-data-pointer)
                                            &cardinal_four_weights[3], &cardinal_four_weights[0], self_weight );
        } else {
            // NOLINTNEXTLINE(readability-container-data-pointer)
            unify_continuous_forest_border( self_ptr, adjacent_biomes[0], adjacent_biomes[4],
                                            adjacent_biomes[1],
                                            &cardinal_four_weights[0], &cardinal_four_weights[1], self_weight );
        }
    } else {
        if( p.y < SEEY ) {
            unify_continuous_forest_border( self_ptr, adjacent_biomes[1], adjacent_biomes[5],
                                            adjacent_biomes[2],
                                            &cardinal_four_weights[1], &cardinal_four_weights[2], self_weight );
        } else {
            unify_continuous_forest_border( self_ptr, adjacent_biomes[2], adjacent_biomes[6],
                                            adjacent_biomes[3],
                                            &cardinal_four_weights[2], &cardinal_four_weights[3], self_weight );
        }
    }
}

float forest_nesw_weights( const forest_feather_context &ctx, const point &p,
                           float scaling_factor, std::array<float, 4> &weights,
                           float root_depth_offset = 0.0f )
{
    float net_weight = 0.0f;
    std::array<float, 4> perimeter_depths;
    std::array<int, 4> point_depths;
    point_depths[0] = p.y;
    point_depths[1] = SEEX * 2 - p.x - 1;
    point_depths[2] = SEEY * 2 - p.y - 1;
    point_depths[3] = p.x;
    perimeter_depths[0] = std::max<int>( ctx.perimeter_depth[p.x] + root_depth_offset, 1 );
    perimeter_depths[1] = std::max<int>( ctx.perimeter_depth[SEEX * 2 + p.y] + root_depth_offset, 1 );
    perimeter_depths[2] = std::max<int>(
                              ctx.perimeter_depth[SEEX * 2 + SEEY * 2 + p.x] + root_depth_offset, 1 );
    perimeter_depths[3] = std::max<int>(
                              ctx.perimeter_depth[SEEX * 4 + SEEY * 2 + p.y] + root_depth_offset, 1 );
    for( int wi = 0; wi < 4; wi++ ) {
        if( ctx.adjacent_biomes[wi] == nullptr ) {
            weights[wi] = std::pow( static_cast<float>( perimeter_depths[wi] ) / ( point_depths[wi] + 1 ),
                                    forest_biome_transition_abruptness ) * scaling_factor;
        } else {
            weights[wi] = std::pow( static_cast<float>( perimeter_depths[wi] ) / ( point_depths[wi] + 1 ),
                                    forest_biome_transition_abruptness ) * scaling_factor /
                          std::pow( static_cast<float>( perimeter_depths[wi] ),
                                    forest_biome_transition_abruptness );
        }
        net_weight += weights[wi];
    }
    return net_weight;
}

int pick_forest_feather_direction( const forest_feather_context &ctx, const mapgendata &dat,
                                   const point &p, float root_depth_offset )
{
    std::array<float, 4> adj_weights;
    float net_weight = forest_nesw_weights( ctx, p, ctx.factor, adj_weights, root_depth_offset );
    float self_weight = forest_self_scalar;
    unify_all_forest_borders( ctx, adj_weights, &self_weight, p );
    static constexpr int no_dir = -1;
    static constexpr int empty = -2;
    weighted_float_list<const int> direction_pool;
    direction_pool.add( 0, adj_weights[0] );
    direction_pool.add( 1, adj_weights[1] );
    direction_pool.add( 2, adj_weights[2] );
    direction_pool.add( 3, adj_weights[3] );
    direction_pool.add( no_dir, self_weight );
    direction_pool.add( empty, ( net_weight + self_weight ) * ctx.max_factor -
                        ( adj_weights[0] * dat.n_fac + adj_weights[1] * dat.e_fac +
                          adj_weights[2] * dat.s_fac + adj_weights[3] * dat.w_fac +
                          self_weight * ctx.factor ) );
    return *direction_pool.pick( ccb::sim::random::bits( dat.m.world() ) );
}

ter_id pick_feathered_groundcover( const forest_feather_context &ctx, const mapgendata &dat,
                                   const point &p )
{
    const int feather_selection = pick_forest_feather_direction(
                                      ctx, dat, p, -forest_groundcover_margin );
    switch( feather_selection ) {
        case -1:
            return *ctx.self_biome.groundcover.pick( ccb::sim::random::bits( dat.m.world() ) );
        case -2:
            return *dat.region.default_groundcover.pick( ccb::sim::random::bits( dat.m.world() ) );
        default:
            if( ctx.adjacent_biomes[feather_selection] != nullptr ) {
                const ter_id *cover = ctx.adjacent_biomes[feather_selection]->groundcover.pick(
                                          ccb::sim::random::bits( dat.m.world() ) );
                if( cover ) {
                    return *cover;
                }
            }
            return *dat.region.default_groundcover.pick( ccb::sim::random::bits( dat.m.world() ) );
    }
}

ter_furn_id pick_feathered_feature( const forest_feather_context &ctx, const mapgendata &dat,
                                    const point &p )
{
    const ter_furn_id no_ter_furn = ter_furn_id();
    const int feather_selection = pick_forest_feather_direction( ctx, dat, p, 0.0f );
    switch( feather_selection ) {
        case -1:
            return ctx.self_biome.pick( dat.m.world() );
        case -2:
            return no_ter_furn;
        default:
            if( ctx.adjacent_biomes[feather_selection] != nullptr ) {
                return ctx.adjacent_biomes[feather_selection]->pick( dat.m.world() );
            }
            return no_ter_furn;
    }
}

void set_forest_terrain_dependent_furniture( const forest_biome_mapgen &self_biome, map *m,
        const ter_id &tid, const point_bub_ms &p )
{
    const auto terrain_dependent_furniture_it = self_biome.terrain_dependent_furniture.find( tid );
    if( terrain_dependent_furniture_it == self_biome.terrain_dependent_furniture.end() ) {
        return;
    }
    const forest_biome_terrain_dependent_furniture_new tdf = terrain_dependent_furniture_it->second;
    if( tdf.furniture.get_weight() <= 0 ) {
        return;
    }
    if( ccb::sim::random::chance( ( m != nullptr ? m->world() : nullptr ),  tdf.chance ) ) {
        const furn_id *fid = tdf.furniture.pick( ccb::sim::random::bits( ( m != nullptr ? m->world() :
                             nullptr ) ) );
        m->furn_set( p, *fid );
    }
}

} // namespace

void mapgen_forest( mapgendata &dat )
{
    map *const m = &dat.m;
    const region_settings_forest_mapgen &settings_forest_comp =
        dat.region.get_settings_forest_composition();
    const std::set<forest_biome_mapgen_id> &biomes = settings_forest_comp.biomes;

    forest_feather_context ctx;
    if( !biomes.empty() ) {
        std::vector<int> factors;
        factors.reserve( biomes.size() );
        for( const auto &b : biomes ) {
            factors.push_back( b->sparseness_adjacency_factor );
        }
        ctx.max_factor = *std::max_element( std::begin( factors ), std::end( factors ) );
    }

    ctx.factor = forest_sparseness_adjacency_factor( settings_forest_comp, dat.terrain_type() );
    for( int i = 0; i < 4; i++ ) {
        dat.dir( i ) = forest_sparseness_adjacency_factor( settings_forest_comp, dat.t_nesw[i] );
    }

    for( int d = 0; d <= 7; d++ ) {
        auto lookup = settings_forest_comp.oter_to_biomes.find( dat.t_nesw[d]->get_type_id() );
        if( lookup != settings_forest_comp.oter_to_biomes.end() ) {
            const forest_biome_mapgen_id &found_biome = lookup->second;
            ctx.adjacent_biomes[d] = &( *found_biome );
        } else {
            ctx.adjacent_biomes[d] = nullptr;
        }
    }

    ctx.perimeter_depth = compute_forest_perimeter_depth( m );

    const auto current_biome_def_it = settings_forest_comp.oter_to_biomes.find(
                                          dat.terrain_type()->get_type_id() );
    if( current_biome_def_it == settings_forest_comp.oter_to_biomes.end() ) {
        dat.fill_groundcover();
        return;
    }
    ctx.self_biome = *current_biome_def_it->second;

    for( int x = 0; x < SEEX * 2; x++ ) {
        for( int y = 0; y < SEEY * 2; y++ ) {
            const point pos_raw( x, y );
            const point_bub_ms pos( x, y );

            ter_furn_id feature = pick_feathered_feature( ctx, dat, pos_raw );
            ter_id groundcover = pick_feathered_groundcover( ctx, dat, pos_raw );

            const ter_id *is_ter = std::get_if<ter_id>( &feature.ter_furn );
            const furn_id *is_furniture = std::get_if<furn_id>( &feature.ter_furn );
            ter_id resolved_ter = is_ter == nullptr ? groundcover : *is_ter;
            const furn_id resolved_furn = is_furniture == nullptr ? furn_str_id::NULL_ID().id() : *is_furniture;

            if( resolved_ter == ter_str_id::NULL_ID().id() ) {
                resolved_ter = groundcover;
            }

            m->ter_set( pos, resolved_ter );
            m->furn_set( pos, resolved_furn );
            set_forest_terrain_dependent_furniture( ctx.self_biome, m, resolved_ter, pos );
        }
    }

    // Place items on this terrain as defined in the biome.
    for( int i = 0; i < ctx.self_biome.item_spawn_iterations; i++ ) {
        m->place_items( ctx.self_biome.item_group, ctx.self_biome.item_group_chance,
                        point_bub_ms::zero, point_bub_ms( SEEX * 2 - 1, SEEY * 2 - 1 ), dat.zlevel(), true, dat.when() );
    }
}

void mapgen_ravine_edge( mapgendata &dat )
{
    map *const m = &dat.m;
    const region_settings_ravine &settings_ravine = dat.region.get_settings_ravine();
    // A solid chunk of z layer appropriate wall or floor is first generated to carve the cliffside off from
    if( dat.zlevel() == 0 ) {
        dat.fill_groundcover();
    } else {
        const std::optional<ter_str_id> uniform_ter = dat.region.default_oter[ OVERMAP_DEPTH +
                              dat.zlevel() ].id()->get_uniform_terrain();
        if( uniform_ter ) {
            ccb::domains::maps::draw_fill_background( *(m),  *uniform_ter );
        } else {
            run_mapgen_func( dat.region.default_oter[ OVERMAP_DEPTH + dat.zlevel() ].id()->get_mapgen_id(),
                             dat );
        }
    }

    const auto is_ravine = [&]( const oter_id & id ) {
        return id.obj().is_ravine();
    };

    const auto is_ravine_edge = [&]( const oter_id & id ) {
        return id.obj().is_ravine_edge();
    };
    // Since this terrain is directionless, we look at its immediate neighbors to determine whether a straight
    // or curved ravine edge should be generated. And to then apply the correct rotation.
    const bool n_ravine  = is_ravine( dat.north() );
    const bool e_ravine  = is_ravine( dat.east() );
    const bool s_ravine  = is_ravine( dat.south() );
    const bool w_ravine  = is_ravine( dat.west() );
    const bool nw_ravine = is_ravine( dat.nwest() );
    const bool ne_ravine = is_ravine( dat.neast() );
    const bool se_ravine = is_ravine( dat.seast() );

    const bool n_ravine_edge = is_ravine_edge( dat.north() );
    const bool e_ravine_edge = is_ravine_edge( dat.east() );
    const bool s_ravine_edge = is_ravine_edge( dat.south() );
    const bool w_ravine_edge = is_ravine_edge( dat.west() );

    const auto any_orthogonal_ravine = [&]() {
        return n_ravine || s_ravine || w_ravine || e_ravine;
    };

    const bool straight = ( ( n_ravine_edge && s_ravine_edge ) || ( e_ravine_edge &&
                            w_ravine_edge ) ) && any_orthogonal_ravine();
    const bool interior_corner = !straight && !any_orthogonal_ravine();
    const bool exterior_corner = !straight && any_orthogonal_ravine();

    //With that done, we generate the maps.
    if( straight ) {
        int rot = 0;

        if( w_ravine ) {
            rot += 1;
        }
        if( n_ravine ) {
            rot += 2;
        }
        if( e_ravine ) {
            rot += 3;
        }

        rot %= 4;

        // Rotate the map 'backwards' to allow the new addition to be placed at its normal orientation.
        ccb::domains::maps::rotate( *(m),  4 - rot );

        for( int x = 0; x < SEEX * 2; x++ ) {
            int ground_edge = 12 + ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  1, 3 );
            line( m, ter_str_id::NULL_ID(), point_bub_ms( x, ++ground_edge ), point_bub_ms( x, SEEY * 2 ),
                  dat.zlevel() );
        }

        // Rotate the map back to its normal rotation, resulting in the new contents becoming rotated.
        ccb::domains::maps::rotate( *(m),  rot );

    } else if( interior_corner ) {
        int rot = 0;

        if( nw_ravine ) {
            rot += 1;
        }
        if( ne_ravine ) {
            rot += 2;
        }
        if( se_ravine ) {
            rot += 3;
        }

        rot %= 4;

        // Rotate the map 'backwards' to allow the new addition to be placed at its normal orientation.
        ccb::domains::maps::rotate( *(m),  4 - rot );

        for( int x = 0; x < SEEX * 2; x++ ) {
            int ground_edge = 12 + ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  1,
                              3 ) + x;
            line( m, ter_str_id::NULL_ID(), point_bub_ms( x, ++ground_edge ), point_bub_ms( x, SEEY * 2 ),
                  dat.zlevel() );
        }

        // Rotate the map back to its normal rotation, resulting in the new contents becoming rotated.
        ccb::domains::maps::rotate( *(m),  rot );

    } else if( exterior_corner ) {
        int rot = 0;

        if( w_ravine && s_ravine ) {
            rot += 1;
        }
        if( w_ravine && n_ravine ) {
            rot += 2;
        }
        if( e_ravine && n_ravine ) {
            rot += 3;
        }

        rot %= 4;

        // Rotate the map 'backwards' to allow the new addition to be placed at its normal orientation.
        ccb::domains::maps::rotate( *(m),  4 - rot );

        for( int x = 0; x < SEEX * 2; x++ ) {
            int ground_edge =  12  + ccb::sim::random::range( ( m != nullptr ? m->world() : nullptr ),  1,
                               3 ) - x;
            line( m, ter_str_id::NULL_ID(), point_bub_ms( x, --ground_edge ), point_bub_ms( x, SEEY * 2 - 1 ),
                  dat.zlevel() );
        }
        // Rotate the map back to its normal rotation, resulting in the new contents becoming rotated.
        ccb::domains::maps::rotate( *(m),  rot );
    }
    // The placed t_null terrains are converted into the regional groundcover in the ravine's bottom level,
    // in the other levels they are converted into open air to generate the cliffside.
    if( dat.zlevel() == settings_ravine.ravine_depth ) {
        ccb::domains::maps::translate( *(m),  ter_str_id::NULL_ID(), dat.groundcover() );
    } else {
        ccb::domains::maps::translate( *(m),  ter_str_id::NULL_ID(), ter_t_open_air );
    }
}
