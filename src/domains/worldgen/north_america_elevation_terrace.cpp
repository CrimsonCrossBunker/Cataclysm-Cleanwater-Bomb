#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_elevation_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "sim/world/world_runtime.h"

static const ter_str_id ter_t_dirtfloor_no_roof( "t_dirtfloor_no_roof" );
static const ter_str_id ter_t_rock( "t_rock" );

namespace north_america
{
namespace grading_detail
{
namespace
{

constexpr int skirt_r = 10;
constexpr int halo_pad = 2 * skirt_r;
constexpr int pad_w = grid_w + 2 * halo_pad;
constexpr int pad_h = grid_h + 2 * halo_pad;

int pad_key( point p )
{
    return ( p.y + halo_pad ) * pad_w + ( p.x + halo_pad );
}

int scan_seam_direction( const grading_context &ctx, point p, point step )
{
    for( point cur = p + step; local_pt( cur ); cur += step ) {
        if( ctx.is_terrace[cell_idx( cur )] ) {
            return ctx.comp_id[cell_idx( cur )];
        }
        const ter_id cid_ter = ctx.here.ter( flat_pt( cur ) );
        if( cid_ter->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
            cid_ter->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
            cid_ter->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) || ctx.is_transport( cur ) ) {
            return -1;
        }
    }
    return -1;
}

bool is_interior_seam_cell( const grading_context &ctx, point p )
{
    const ter_id id = ctx.here.ter( flat_pt( p ) );
    if( ctx.is_terrace[cell_idx( p )] || id->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
        id->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
        id->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) || ctx.is_transport( p ) ) {
        return false;
    }
    if( p.x == 0 || p.x == grid_w - 1 ) {
        const int above = scan_seam_direction( ctx, p, point::north );
        if( above >= 0 && above == scan_seam_direction( ctx, p, point::south ) ) {
            return true;
        }
    }
    if( p.y == 0 || p.y == grid_h - 1 ) {
        const int left = scan_seam_direction( ctx, p, point::west );
        if( left >= 0 && left == scan_seam_direction( ctx, p, point::east ) ) {
            return true;
        }
    }
    return false;
}

void fill_enclosed_pocket( grading_context &ctx, point start,
                           std::array<bool, grid_area> &exterior )
{
    std::vector<point> pocket{ start };
    exterior[cell_idx( start )] = true;
    int enclosing_cid = -1;
    for( std::size_t i = 0; i < pocket.size(); ++i ) {
        for( const point &step : four_cardinal_directions ) {
            const point next = pocket[i] + step;
            if( !local_pt( next ) ) {
                continue;
            }
            if( ctx.is_terrace[cell_idx( next )] ) {
                if( enclosing_cid < 0 && ctx.comp_id[cell_idx( next )] >= 0 ) {
                    enclosing_cid = ctx.comp_id[cell_idx( next )];
                }
                continue;
            }
            const ter_id nid = ctx.here.ter( flat_pt( next ) );
            if( !exterior[cell_idx( next )] && !ctx.here.get_surface_grade( flat_pt( next ) ) &&
                !nid->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                !nid->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) && !ctx.is_transport( next ) ) {
                exterior[cell_idx( next )] = true;
                pocket.push_back( next );
            }
        }
    }
    if( enclosing_cid >= 0 && enclosing_cid < static_cast<int>( ctx.comp_height_m.size() ) ) {
        const double grade_m = ctx.comp_height_m[enclosing_cid];
        stamp_terrace_cells( ctx, pocket, { to_centimetres( grade_m ), 0 }, grade_m,
                             enclosing_cid, false );
    }
}

struct road_border {
    point outward;
    std::array<double, grid_w> edge_h{};
    std::array<int, grid_w> ramp_depth{};
};

double sample_neighbor_road_height( const grading_context &ctx, const tripoint_abs_omt &n_omt,
                                    const point_abs_ms &n_origin, point local_b, point outward,
                                    point n_edge, const std::vector<point> &n_arms )
{
    const tripoint_abs_sm n_sm = project_to<coords::sm>( n_omt ) +
                                 point( n_edge.x / SEEX, n_edge.y / SEEY );
    if( const submap *sm = ctx.here.submaps().get_submap_if_loaded( n_sm ) ) {
        if( const graded_surface *grade = sm->get_grade( point_sm_ms( n_edge.x % SEEX,
                                          n_edge.y % SEEY ) ) ) {
            return grade->centimetres / 100.0;
        }
    }
    if( n_arms.empty() ) {
        return surface_elevation( ctx.world, ctx.origin + local_b + outward );
    }
    const point n_mid( SEEX, SEEY );
    const point off = n_edge - n_mid;
    double best_d2 = std::numeric_limits<double>::max();
    point proj = n_mid;
    for( const point &arm : n_arms ) {
        const int along = std::clamp( arm.x != 0 ? off.x : off.y,
                                      std::min( 0, arm.x + arm.y ), std::max( 0, arm.x + arm.y ) );
        const point cand = n_mid + ( arm.x != 0 ? point( along, 0 ) : point( 0, along ) );
        const point d = cand - n_edge;
        const double sq = d.x * d.x + d.y * d.y;
        if( sq < best_d2 ) {
            best_d2 = sq;
            proj = cand;
        }
    }
    return surface_elevation( ctx.world, n_origin + proj );
}

void collect_road_border( const grading_context &ctx, point outward, const oter_id &neighbor,
                          const tripoint_abs_omt &n_omt, road_border &rb )
{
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
    for( int across = 0; across < grid_w; ++across ) {
        const point local_b = outward.x != 0 ?
                              point( outward.x < 0 ? 0 : grid_w - 1, across ) :
                              point( across, outward.y < 0 ? 0 : grid_h - 1 );
        const point n_edge = outward.x != 0 ?
                             point( outward.x > 0 ? 0 : grid_w - 1, across ) :
                             point( across, outward.y > 0 ? 0 : grid_h - 1 );
        const double r_h = sample_neighbor_road_height( ctx, n_omt, n_origin, local_b, outward,
                           n_edge, n_arms );
        rb.edge_h[across] = r_h;
        double lot_ref_h = r_h;
        int foundation_stop = 10;
        for( int d = 0; d < 10; ++d ) {
            const point p = outward.x != 0 ?
                            point( outward.x < 0 ? d : grid_w - 1 - d, across ) :
                            point( across, outward.y < 0 ? d : grid_h - 1 - d );
            if( foundation_terrain( ctx.here.ter( flat_pt( p ) ) ) ) {
                foundation_stop = std::max( 1, d );
                break;
            }
            if( ctx.is_lot_leveled[cell_idx( p )] ) {
                lot_ref_h = ctx.terrace_height_m[cell_idx( p )];
            }
        }
        rb.ramp_depth[across] = std::clamp(
                                    static_cast<int>( std::ceil( std::abs( lot_ref_h - r_h ) * 2.2 ) ),
                                    4, std::max( 4, foundation_stop ) );
    }
}

bool is_neighbor_terrace_ter( const ter_id &id, bool non_road_omt )
{
    if( foundation_terrain( id ) ) {
        return true;
    }
    if( non_road_omt && ( id == ter_t_dirtfloor_no_roof.id() ||
                          ( id->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
                            !id->has_flag( ter_furn_flag::TFLAG_RAIL ) ) ) ) {
        return true;
    }
    return !natural_surface( id ) && !id->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
           !id->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) &&
           !id->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
           !id->has_flag( ter_furn_flag::TFLAG_RAIL );
}

std::optional<double> compute_skirt_grade( const grading_context &ctx,
        const std::array<bool, pad_w *pad_h> &skirt_terrace,
        const std::array<double, pad_w *pad_h> &skirt_height, point p )
{
    if( skirt_terrace[pad_key( p )] ) {
        return skirt_height[pad_key( p )];
    }
    double min_d = static_cast<double>( skirt_r + 1 );
    double weighted_h = 0.0;
    double weight_sum = 0.0;
    for( int dy = -skirt_r; dy <= skirt_r; ++dy ) {
        for( int dx = -skirt_r; dx <= skirt_r; ++dx ) {
            const int pkey = pad_key( point( p.x + dx, p.y + dy ) );
            if( !skirt_terrace[pkey] ) {
                continue;
            }
            const double dist = std::hypot( static_cast<double>( dx ), static_cast<double>( dy ) );
            if( dist > static_cast<double>( skirt_r ) + 0.5 ) {
                continue;
            }
            min_d = std::min( min_d, dist );
            const double w = 1.0 / ( dist * dist );
            weighted_h += w * skirt_height[pkey];
            weight_sum += w;
        }
    }
    if( weight_sum <= 0.0 ) {
        return std::nullopt;
    }
    const double blend = smoothstep01( 1.0 - ( min_d - 0.5 ) /
                                       ( static_cast<double>( skirt_r ) + 0.5 ) );
    return interpolate( surface_elevation( ctx.world, ctx.origin + p ),
                        weighted_h / weight_sum, blend );
}

void scan_neighbor_submap_skirt( const grading_context &ctx, int sm_x, int sm_y,
                                 std::array<bool, pad_w *pad_h> &skirt_terrace,
                                 std::array<double, pad_w *pad_h> &skirt_height,
                                 bool &has_neighbor_terrace_near_self )
{
    const submap *sm = ctx.here.submaps().get_submap_if_loaded( tripoint_abs_sm( sm_x, sm_y, 0 ) );
    if( !sm ) {
        return;
    }
    const point_abs_omt sm_omt_xy = project_to<coords::omt>( point_abs_sm( sm_x, sm_y ) );
    const oter_id &sm_oter = ctx.here.overmaps().ter_existing( tripoint_abs_omt( sm_omt_xy, 0 ) );
    const bool non_road_omt = sm_oter && !is_road_like_omt( sm_oter );
    const point sm_origin = point( sm_x * SEEX, sm_y * SEEY ) - ctx.origin.raw();
    for( int ly = 0; ly < SEEY; ++ly ) {
        const int py = sm_origin.y + ly;
        if( py < -halo_pad || py >= grid_h + halo_pad ) {
            continue;
        }
        for( int lx = 0; lx < SEEX; ++lx ) {
            const int px = sm_origin.x + lx;
            if( px < -halo_pad || px >= grid_w + halo_pad || local_pt( point( px, py ) ) ) {
                continue;
            }
            const point_sm_ms lp( lx, ly );
            const graded_surface *grade = sm->get_grade( lp );
            if( grade && is_neighbor_terrace_ter( sm->get_ter( lp ), non_road_omt ) ) {
                const int index = pad_key( point( px, py ) );
                skirt_terrace[index] = true;
                skirt_height[index] = grade->centimetres / 100.0;
                if( px >= -skirt_r && px < grid_w + skirt_r &&
                    py >= -skirt_r && py < grid_h + skirt_r ) {
                    has_neighbor_terrace_near_self = true;
                }
            }
        }
    }
}

void merge_joined_foundations( map &here, const tripoint_bub_ms &p,
                               std::vector<tripoint_bub_ms> &pending, graded_surface &grade )
{
    const auto earlier = []( const graded_surface & a, const graded_surface & b ) {
        return a.built_at < b.built_at || ( a.built_at == b.built_at && a.centimetres < b.centimetres );
    };
    bool needs_join = false;
    for( const point &step : four_cardinal_directions ) {
        const graded_surface *other = here.get_surface_grade( p + step );
        if( other && other->built_at > 0 && foundation_terrain( here.ter( p + step ) ) &&
            ( other->built_at != grade.built_at || other->centimetres != grade.centimetres ) ) {
            needs_join = true;
        }
    }
    if( !needs_join ) {
        return;
    }
    std::set<tripoint_bub_ms> seen{ p };
    for( std::size_t i = 0; i < pending.size(); ++i ) {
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
}

} // namespace

void level_enclosed_pockets( grading_context &ctx )
{
    std::array<bool, grid_area> exterior{};
    std::vector<point> ext_queue;
    for( int y = 0; y < grid_h; ++y ) {
        for( int x = 0; x < grid_w; ++x ) {
            if( x != 0 && x != grid_w - 1 && y != 0 && y != grid_h - 1 ) {
                continue;
            }
            const point p( x, y );
            if( !ctx.is_terrace[cell_idx( p )] && !exterior[cell_idx( p )] &&
                !is_interior_seam_cell( ctx, p ) ) {
                exterior[cell_idx( p )] = true;
                ext_queue.push_back( p );
            }
        }
    }
    for( std::size_t i = 0; i < ext_queue.size(); ++i ) {
        for( const point &step : four_cardinal_directions ) {
            const point next = ext_queue[i] + step;
            if( local_pt( next ) && !ctx.is_terrace[cell_idx( next )] && !exterior[cell_idx( next )] ) {
                exterior[cell_idx( next )] = true;
                ext_queue.push_back( next );
            }
        }
    }
    for( int y = 0; y < grid_h; ++y ) {
        for( int x = 0; x < grid_w; ++x ) {
            const point start( x, y );
            if( ctx.is_terrace[cell_idx( start )] || exterior[cell_idx( start )] ||
                ctx.here.get_surface_grade( flat_pt( start ) ) ) {
                continue;
            }
            const ter_id start_id = ctx.here.ter( flat_pt( start ) );
            if( !start_id->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                !start_id->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) && !ctx.is_transport( start ) ) {
                fill_enclosed_pocket( ctx, start, exterior );
            }
        }
    }
}

void blend_lot_road_aprons( grading_context &ctx )
{
    if( !ctx.allow_lot_terrace ) {
        return;
    }
    std::vector<road_border> borders;
    for( const om_direction::type dir : om_direction::all ) {
        const point outward = om_direction::displace( dir ).raw();
        const tripoint_abs_omt n_omt( ctx.tile_pos + outward, 0 );
        const oter_id &neighbor = ctx.here.overmaps().ter_existing( n_omt );
        if( is_road_like_omt( neighbor ) ) {
            borders.push_back( road_border{ outward, {}, {} } );
            collect_road_border( ctx, outward, neighbor, n_omt, borders.back() );
        }
    }
    if( borders.empty() ) {
        return;
    }
    for( int y = 0; y < grid_h; ++y ) {
        for( int x = 0; x < grid_w; ++x ) {
            const point p( x, y );
            if( !ctx.is_lot_leveled[cell_idx( p )] ) {
                continue;
            }
            double sum_w = 0.0;
            double prod_one_minus = 1.0;
            double weighted_road = 0.0;
            for( const road_border &rb : borders ) {
                const int depth = rb.outward.x != 0 ?
                                  ( rb.outward.x < 0 ? p.x : grid_w - 1 - p.x ) :
                                  ( rb.outward.y < 0 ? p.y : grid_h - 1 - p.y );
                const int across = rb.outward.x != 0 ? p.y : p.x;
                const int rlen = rb.ramp_depth[across];
                if( depth >= rlen ) {
                    continue;
                }
                const double w = 1.0 - smoothstep01( static_cast<double>( depth + 1 ) / ( rlen + 1 ) );
                if( w > 0.0 ) {
                    sum_w += w;
                    prod_one_minus *= ( 1.0 - w );
                    weighted_road += w * rb.edge_h[across];
                }
            }
            if( sum_w > 0.0 ) {
                const double w_road = std::clamp( 1.0 - prod_one_minus, 0.0, 1.0 );
                const double final_m = interpolate( ctx.terrace_height_m[cell_idx( p )],
                                                    weighted_road / sum_w, w_road );
                ctx.terrace_height_m[cell_idx( p )] = final_m;
                ctx.here.set_surface_grade( flat_pt( p ), { to_centimetres( final_m ), 0 } );
            }
        }
    }
}

void apply_vegetation_skirt( grading_context &ctx )
{
    auto skirt_terrace = std::make_unique<std::array<bool, pad_w *pad_h>>();
    auto skirt_height = std::make_unique<std::array<double, pad_w *pad_h>>();
    bool any_local_skirt_source = !ctx.comp_height_m.empty();
    bool has_neighbor_terrace_near_self = false;
    for( int y = 0; y < grid_h; ++y ) {
        for( int x = 0; x < grid_w; ++x ) {
            const point p( x, y );
            if( ctx.is_terrace[cell_idx( p )] ) {
                ( *skirt_terrace )[pad_key( p )] = true;
                ( *skirt_height )[pad_key( p )] = ctx.terrace_height_m[cell_idx( p )];
                any_local_skirt_source = true;
            }
        }
    }
    const point sm_min = divide_xy_round_to_minus_infinity(
                             ctx.origin.raw() - point( halo_pad, halo_pad ), SEEX );
    const point sm_max = divide_xy_round_to_minus_infinity(
                             ctx.origin.raw() + point( grid_w + halo_pad - 1, grid_h + halo_pad - 1 ), SEEX );
    for( int sm_y = sm_min.y; sm_y <= sm_max.y; ++sm_y ) {
        for( int sm_x = sm_min.x; sm_x <= sm_max.x; ++sm_x ) {
            scan_neighbor_submap_skirt( ctx, sm_x, sm_y, *skirt_terrace, *skirt_height,
                                        has_neighbor_terrace_near_self );
        }
    }
    if( !any_local_skirt_source && !has_neighbor_terrace_near_self ) {
        return;
    }
    for( int y = 0; y < grid_h; ++y ) {
        for( int x = 0; x < grid_w; ++x ) {
            const point p( x, y );
            if( ctx.is_terrace[cell_idx( p )] || ctx.here.get_surface_grade( flat_pt( p ) ) ||
                !natural_surface( ctx.here.ter( flat_pt( p ) ) ) ) {
                continue;
            }
            if( const auto skirt_h = compute_skirt_grade( ctx, *skirt_terrace, *skirt_height, p ) ) {
                ctx.here.set_surface_grade( flat_pt( p ), { to_centimetres( *skirt_h ), 0 } );
            }
        }
    }
}

} // namespace grading_detail

void grade_water_column( mapgendata &dat )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    if( dat.zlevel() >= 0 || !elevation_active( world ) ) {
        return;
    }
    const std::string &type = dat.terrain_type()->get_type_id().str();
    if( type != "lake_water_cube" && type != "ocean_water_cube" && type != "lake_bed" &&
        type != "ocean_bed" && type != "deep_rock" && type != "rock" ) {
        return;
    }
    if( !water_bed_layer( world, dat.pos().xy() ) ) {
        return;
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const bool salt = detail::water_kind_at( world, dat.pos().xy() ) == terrain::ocean;
    const tripoint_abs_sm sm_origin = project_to<coords::sm>( dat.pos() );
    std::array<bool, 4> saved{};
    for( int i = 0; i < 4; ++i ) {
        saved[i] = dat.m.submaps().submap_exists( sm_origin + point( i % 2, i / 2 ) );
    }
    for( int y = 0; y < grading_detail::grid_h; ++y ) {
        for( int x = 0; x < grading_detail::grid_w; ++x ) {
            const tripoint_bub_ms p( x, y, dat.zlevel() );
            const ter_id current = dat.m.ter( p );
            if( saved[y / SEEY * 2 + x / SEEX] || dat.m.get_surface_grade( p ) || dat.m.veh_at( p ) ||
                ( !current->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                  !current->has_flag( ter_furn_flag::TFLAG_NATURAL_UNDERGROUND ) ) ) {
                continue;
            }
            const auto level = generated_water_surface( world, origin + point( x, y ) );
            if( !level || !level->bed_metres ) {
                continue;
            }
            const double bed = std::max( -altitude_limit_m, *level->bed_metres );
            const int bed_layer = std::min( -1, static_cast<int>(
                                                std::floor( ( bed - level->metres ) / floor_height_m ) ) );
            if( dat.zlevel() < bed_layer ) {
                dat.m.ter_set( p, ter_t_rock );
                continue;
            }
            const bool bottom = dat.zlevel() == bed_layer;
            dat.m.ter_set( p, ter_str_id( bottom ? ( salt ? "t_ocean_bed" : "t_lake_bed" ) :
                                          ( salt ? "t_saltwater_cube" : "t_water_cube" ) ) );
            const double grade = bottom ? bed - dat.zlevel() * floor_height_m : level->metres;
            if( std::abs( grade - surface_elevation( world, origin + point( x, y ) ) ) >= 0.005 ) {
                dat.m.set_surface_grade( p, { static_cast<int>( std::lround( grade * 100 ) ), 0 } );
            }
        }
    }
}

void extend_foundation( map &here, const tripoint_bub_ms &p, double previous_altitude )
{
    const ter_id terrain = here.ter( p );
    if( !grading_detail::foundation_terrain( terrain ) ) {
        return;
    }
    const int now = std::max( 1, to_turn<int>( calendar::now( here.world() ) ) );
    graded_surface grade{ grading_detail::to_centimetres( previous_altitude - p.z() * floor_height_m ), now };
    const auto earlier = []( const graded_surface & a, const graded_surface & b ) {
        return a.built_at < b.built_at || ( a.built_at == b.built_at && a.centimetres < b.centimetres );
    };
    for( const point &step : four_cardinal_directions ) {
        const tripoint_bub_ms next = p + step;
        if( !here.inbounds( next ) || !grading_detail::foundation_terrain( here.ter( next ) ) ) {
            continue;
        }
        if( const graded_surface *nearby = here.get_surface_grade( next );
            nearby && earlier( *nearby, grade ) ) {
            grade = *nearby;
        } else if( !nearby && p.z() != 0 ) {
            if( const graded_surface *below = here.get_surface_grade( next + tripoint::below );
                below && below->built_at > 0 && earlier( *below, grade ) ) {
                grade = *below;
            }
        }
    }
    if( const graded_surface *below = here.get_surface_grade( p + tripoint::below );
        below && below->built_at > 0 && earlier( *below, grade ) ) {
        grade = *below;
    }
    std::vector<tripoint_bub_ms> pending{ p };
    grading_detail::merge_joined_foundations( here, p, pending, grade );
    grade.built_at = std::max( 1, grade.built_at );
    for( const tripoint_bub_ms &tile : pending ) {
        here.set_surface_grade( tile, grade );
    }
    if( grading_detail::entrance_terrain( terrain ) ) {
        for( const point &step : four_cardinal_directions ) {
            const tripoint_bub_ms next = p + step;
            if( here.inbounds( next ) && !here.get_surface_grade( next ) &&
                here.has_flag_ter( ter_furn_flag::TFLAG_DIGGABLE, next ) ) {
                here.set_surface_grade( next, grade );
            }
        }
    }
}

} // namespace north_america
