#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_elevation_internal.h"
#include "domains/worldgen/north_america_surface_rock.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mapgendata.h"
#include "domains/map/submap.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"

static const oter_type_str_id oter_type_hw_road( "hw_road" );
static const oter_type_str_id oter_type_road_nesw_manhole( "road_nesw_manhole" );

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtfloor_no_roof( "t_dirtfloor_no_roof" );
static const ter_str_id ter_t_railroad_rubble( "t_railroad_rubble" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );

namespace north_america
{
namespace grading_detail
{
namespace
{

std::optional<point_abs_ms> special_foundation_center( overmapbuffer &omb,
        const tripoint_abs_omt &origin )
{
    auto *const instance = omb.mapgen_args( origin );
    if( !instance ) {
        return std::nullopt;
    }
    const overmap_with_local_coords owner = omb.get_existing_om_global( origin );
    if( !owner ) {
        return std::nullopt;
    }
    std::vector<tripoint_abs_omt> pending{ origin };
    std::set<tripoint_abs_omt> seen{ origin };
    const oter_travel_cost_type origin_cost = owner.om->ter( owner.local )->get_travel_cost_type();
    if( origin_cost == oter_travel_cost_type::crop_field ) {
        return std::nullopt;
    }
    const bool building = origin_cost == oter_travel_cost_type::structure;
    point lo = origin.xy().raw();
    point hi = lo;
    for( std::size_t i = 0; i < pending.size(); ++i ) {
        const tripoint_abs_omt p = pending[i];
        lo.x = std::min( lo.x, p.x() );
        lo.y = std::min( lo.y, p.y() );
        hi.x = std::max( hi.x, p.x() );
        hi.y = std::max( hi.y, p.y() );
        for( const point &step : four_cardinal_directions ) {
            const tripoint_abs_omt next = p + step;
            const overmap_with_local_coords next_om = omb.get_existing_om_global( next );
            if( !next_om ) {
                continue;
            }
            const oter_travel_cost_type next_cost = next_om.om->ter( next_om.local )->get_travel_cost_type();
            if( next_om.om->mapgen_args( next_om.local ) == instance &&
                next_cost != oter_travel_cost_type::crop_field &&
                ( !building || next_cost == oter_travel_cost_type::structure ) &&
                seen.insert( next ).second ) {
                pending.push_back( next );
            }
        }
    }
    if( pending.size() == 1 ) {
        return std::nullopt;
    }
    const point middle = ( lo + hi - origin.xy().raw() * 2 ) * SEEX;
    return project_to<coords::ms>( origin.xy() ) + point( SEEX, SEEY ) + middle;
}

void grade_transport_tile( grading_context &ctx, point start )
{
    if( ctx.airfield ) {
        ctx.here.set_surface_grade( flat_pt( start ), { ctx.pad_height, 0 } );
        return;
    }
    if( ctx.divided ) {
        const point centerline( ctx.median_offset.y == 0 ? SEEX + ctx.median_offset.x *SEEX : start.x,
                                ctx.median_offset.x == 0 ? SEEY + ctx.median_offset.y *SEEY : start.y );
        ctx.here.set_surface_grade( flat_pt( start ),
        { to_centimetres( surface_elevation( ctx.world, ctx.origin + centerline ) ), 0 } );
        return;
    }
    const point middle( SEEX, SEEY );
    const point offset = start - middle;
    const auto arm_candidate = [&]( const point & arm ) {
        const int along = std::clamp( arm.x != 0 ? offset.x : offset.y,
                                      std::min( 0, arm.x + arm.y ), std::max( 0, arm.x + arm.y ) );
        return middle + ( arm.x != 0 ? point( along, 0 ) : point( 0, along ) );
    };
    if( ctx.arms.size() == 2 && ctx.arms[0] + ctx.arms[1] != point::zero ) {
        const point u0( ctx.arms[0].x / SEEX, ctx.arms[0].y / SEEX );
        const point u1( ctx.arms[1].x / SEEX, ctx.arms[1].y / SEEX );
        const int along0 = std::clamp( offset.x * u0.x + offset.y * u0.y, 0, SEEX );
        const int along1 = std::clamp( offset.x * u1.x + offset.y * u1.y, 0, SEEX );
        const point c0 = middle + u0 * along0;
        const point c1 = middle + u1 * along1;
        const double h0 = ctx.exact_tile_elevation( c0.x, c0.y );
        const double h1 = ctx.exact_tile_elevation( c1.x, c1.y );
        const double w0 = smoothstep01( static_cast<double>( along0 - along1 ) / 8.0 + 0.5 );
        ctx.here.set_surface_grade( flat_pt( start ), { to_centimetres( interpolate( h1, h0, w0 ) ), 0 } );
        return;
    }
    if( ctx.arms.size() >= 3 ) {
        double weighted_h = 0.0;
        double total_w = 0.0;
        for( const point &arm : ctx.arms ) {
            const point cand = arm_candidate( arm );
            const point d = cand - start;
            const double d2 = static_cast<double>( d.x * d.x + d.y * d.y );
            const double w = 1.0 / ( d2 * d2 + 0.25 );
            weighted_h += w * surface_elevation( ctx.world, ctx.origin + cand );
            total_w += w;
        }
        ctx.here.set_surface_grade( flat_pt( start ), { to_centimetres( weighted_h / total_w ), 0 } );
        return;
    }
    double distance = std::numeric_limits<double>::max();
    point projected = middle;
    for( const point &arm : ctx.arms ) {
        const point candidate = arm_candidate( arm );
        const point d = candidate - start;
        const double sq = d.x * d.x + d.y * d.y;
        if( sq < distance ) {
            distance = sq;
            projected = candidate;
        }
    }
    ctx.here.set_surface_grade( flat_pt( start ),
    { to_centimetres( surface_elevation( ctx.world, ctx.origin + projected ) ), 0 } );
}

void try_bridge_stepping_stones( grading_context &ctx, point p, point step,
                                 std::vector<point> &footprint, std::vector<point> &lot_cells )
{
    for( int gap = 1; gap <= 2; ++gap ) {
        const point beyond = p + step * ( gap + 1 );
        if( !local_pt( beyond ) ) {
            return;
        }
        const ter_id beyond_ter = ctx.here.ter( flat_pt( beyond ) );
        if( foundation_terrain( beyond_ter ) || is_lot_terrace_ter( beyond_ter ) ) {
            for( int d = 1; d <= gap; ++d ) {
                const point gap_p = p + step * d;
                if( !ctx.covered[cell_idx( gap_p )] ) {
                    ctx.covered[cell_idx( gap_p )] = true;
                    lot_cells.push_back( gap_p );
                }
            }
            if( !ctx.covered[cell_idx( beyond )] ) {
                ctx.covered[cell_idx( beyond )] = true;
                footprint.push_back( beyond );
            }
            return;
        }
        if( beyond_ter != ter_t_dirt.id() || !ctx.here.passable_ter_furn( flat_pt( beyond ) ) ) {
            return;
        }
    }
}

void flood_building_footprint( grading_context &ctx, point start )
{
    if( !ctx.checked_special ) {
        ctx.special_center = special_foundation_center( ctx.here.overmaps(),
                             tripoint_abs_omt( ctx.tile_pos, 0 ) );
        ctx.checked_special = true;
    }
    std::vector<point> footprint{ start };
    std::vector<point> foundation_cells;
    std::vector<point> lot_cells;
    ctx.covered[cell_idx( start )] = true;
    point lo = start;
    point hi = start;
    point bldg_lo( grid_w, grid_h );
    point bldg_hi = point::north_west;
    std::vector<point> landings;
    std::optional<point> entrance;
    int entrances = 0;
    int paved_non_sidewalk = 0;
    for( std::size_t i = 0; i < footprint.size(); ++i ) {
        const point p = footprint[i];
        const ter_id p_ter = ctx.here.ter( flat_pt( p ) );
        const bool p_found = foundation_terrain( p_ter );
        if( p_found ) {
            foundation_cells.push_back( p );
            bldg_lo = { std::min( bldg_lo.x, p.x ), std::min( bldg_lo.y, p.y ) };
            bldg_hi = { std::max( bldg_hi.x, p.x ), std::max( bldg_hi.y, p.y ) };
        } else {
            lot_cells.push_back( p );
            if( p_ter != ter_t_sidewalk.id() ) {
                ++paved_non_sidewalk;
            }
        }
        lo = { std::min( lo.x, p.x ), std::min( lo.y, p.y ) };
        hi = { std::max( hi.x, p.x ), std::max( hi.y, p.y ) };
        bool has_landing = false;
        for( const point &step : four_cardinal_directions ) {
            const point next = p + step;
            if( !local_pt( next ) ) {
                continue;
            }
            const ter_id ground = ctx.here.ter( flat_pt( next ) );
            if( foundation_terrain( ground ) || ( ctx.allow_lot_terrace && is_lot_terrace_ter( ground ) ) ) {
                if( !ctx.covered[cell_idx( next )] ) {
                    ctx.covered[cell_idx( next )] = true;
                    footprint.push_back( next );
                }
                continue;
            }
            if( ground == ter_t_dirt.id() && ctx.here.passable_ter_furn( flat_pt( next ) ) &&
                ctx.allow_lot_terrace ) {
                try_bridge_stepping_stones( ctx, p, step, footprint, lot_cells );
            }
            const bool ground_solid = !ground->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                                      !ground->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
            if( ground->has_flag( ter_furn_flag::TFLAG_DOOR ) && !ctx.is_transport( next ) && ground_solid ) {
                landings.push_back( next );
            } else if( p_found && entrance_terrain( p_ter ) && ctx.here.passable_ter_furn( flat_pt( next ) ) &&
                       ground_solid ) {
                has_landing = true;
                landings.push_back( next );
            }
        }
        if( has_landing ) {
            entrance = p;
            ++entrances;
        }
    }
    if( foundation_cells.empty() && !ctx.special_center && !ctx.is_commercial_or_lot &&
        paved_non_sidewalk < 12 ) {
        return;
    }
    const bool level_lot = !lot_cells.empty() &&
                           ( foundation_cells.empty() || ctx.special_center || ctx.is_commercial_or_lot ||
                             paved_non_sidewalk >= 12 );
    const bool touches_omt_edge = lo.x == 0 || hi.x == grid_w - 1 || lo.y == 0 || hi.y == grid_h - 1;
    const point local_ref = entrances == 1 ? *entrance :
                            ( !foundation_cells.empty() && !level_lot ) ? ( bldg_lo + bldg_hi ) / 2 :
                            ( lo + hi ) / 2;
    const point_abs_ms reference = ( touches_omt_edge && ctx.special_center ) ?
                                   *ctx.special_center : ( ctx.origin + local_ref );
    const double grade_m = surface_elevation( ctx.world, reference );
    const graded_surface grade{ to_centimetres( grade_m ), 0 };
    const int cid = static_cast<int>( ctx.comp_height_m.size() );
    ctx.comp_height_m.push_back( grade_m );
    stamp_terrace_cells( ctx, foundation_cells, grade, grade_m, cid, false );
    if( level_lot ) {
        stamp_terrace_cells( ctx, lot_cells, grade, grade_m, cid, true );
    }
    for( const point &p : landings ) {
        if( !ctx.here.get_surface_grade( flat_pt( p ) ) && !ctx.is_transport( p ) ) {
            stamp_terrace_cells( ctx, { p }, grade, grade_m, cid, false );
        }
    }
}

bool check_commercial_or_lot( const std::string &terrain_name, const std::string &terrain_mapgen )
{
    static constexpr std::array<std::string_view, 18> keys = {{
            "parking", "s_lot", "s_gas", "restaurant", "diner", "store",
            "supermarket", "megastore", "mall", "shopping", "plaza",
            "cardealer", "garage", "motel", "bank", "warehouse", "factory", "hospital"
        }
    };
    return std::any_of( keys.begin(), keys.end(), [&]( std::string_view k ) {
        return terrain_name.find( k ) != std::string::npos ||
               terrain_mapgen.find( k ) != std::string::npos;
    } );
}

} // namespace

bool foundation_terrain( ter_id id )
{
    const ter_t &terrain = id.obj();
    static const int wall_group = get_connect_group( "WALL" ).index;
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
    return natural_rock_surface( id ) || id->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
           id->has_flag( ter_furn_flag::TFLAG_TREE ) ||
           id->has_flag( ter_furn_flag::TFLAG_YOUNG ) ||
           id->has_flag( ter_furn_flag::TFLAG_SHRUB );
}

bool is_lot_terrace_ter( ter_id id )
{
    return ( !foundation_terrain( id ) && id->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
             !id->has_flag( ter_furn_flag::TFLAG_RAIL ) ) ||
           id == ter_t_dirtfloor_no_roof.id();
}

bool is_road_like_omt( const oter_id &omt )
{
    if( !omt || omt->has_flag( oter_flags::bridge ) ) {
        return false;
    }
    return omt->is_road() || is_dirt_road_omt( omt ) ||
           omt->get_type_id().str().find( "atlas_avenue_flank" ) != std::string::npos;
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

double interpolate( double a, double b, double fraction )
{
    return a + ( b - a ) * fraction;
}

bool local_pt( point p )
{
    return p.x >= 0 && p.x < grid_w && p.y >= 0 && p.y < grid_h;
}

int cell_idx( point p )
{
    return p.y * grid_w + p.x;
}

tripoint_bub_ms flat_pt( point p )
{
    return tripoint_bub_ms( p.x, p.y, 0 );
}

bool grading_context::is_transport( point p ) const
{
    const ter_id id = here.ter( flat_pt( p ) );
    return transport_terrain( id ) ||
           ( dirt_road_omt && ( id == ter_t_dirt.id() ||
                                id == ter_t_dirtfloor_no_roof.id() ||
                                id == ter_t_railroad_rubble.id() ) );
}

double grading_context::exact_tile_elevation( double lx, double ly ) const
{
    const double x0 = std::floor( lx );
    const double y0 = std::floor( ly );
    const double fx = lx - x0;
    const double fy = ly - y0;
    const point_abs_ms p00 = origin + point( static_cast<int>( x0 ), static_cast<int>( y0 ) );
    if( fx == 0.0 && fy == 0.0 ) {
        return surface_elevation( world, p00 );
    }
    const double h00 = surface_elevation( world, p00 );
    const double h10 = surface_elevation( world, p00 + point::east );
    const double h01 = surface_elevation( world, p00 + point::south );
    const double h11 = surface_elevation( world, p00 + point::south_east );
    return interpolate( interpolate( h00, h10, fx ), interpolate( h01, h11, fx ), fy );
}

void stamp_terrace_cells( grading_context &ctx, const std::vector<point> &cells,
                          graded_surface grade, double grade_m, int cid, bool lot_leveled )
{
    for( const point &p : cells ) {
        ctx.here.set_surface_grade( flat_pt( p ), grade );
        ctx.is_terrace[cell_idx( p )] = true;
        if( lot_leveled ) {
            ctx.is_lot_leveled[cell_idx( p )] = true;
        }
        ctx.comp_id[cell_idx( p )] = cid;
        ctx.terrace_height_m[cell_idx( p )] = grade_m;
    }
}

} // namespace grading_detail

void grade_generated_surface( mapgendata &dat )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    if( dat.zlevel() != 0 || !elevation_active( world ) ) {
        return;
    }
    const oter_id terrain = dat.terrain_type();
    if( terrain->has_flag( oter_flags::bridge ) || terrain->is_highway_special() ) {
        return;
    }
    auto ctx_ptr = std::make_unique<grading_detail::grading_context>(
                       grading_detail::grading_context{ dat.m, world,
                               project_to<coords::ms>( dat.pos().xy() ), dat.pos().xy() } );
    grading_detail::grading_context &ctx = *ctx_ptr;
    ctx.dirt_road_omt = is_dirt_road_omt( terrain );
    ctx.comp_id.fill( -1 );
    if( terrain->is_linear() || terrain->get_type_id() == oter_type_road_nesw_manhole ) {
        for( const om_direction::type direction : om_direction::all ) {
            if( !terrain->is_linear() || om_lines::has_segment( terrain->get_line(), direction ) ) {
                const point step = om_direction::displace( direction ).raw();
                ctx.arms.emplace_back( step.x * SEEX, step.y * SEEY );
            }
        }
    }
    const std::string &terrain_name = terrain->get_type_id().str();
    ctx.is_commercial_or_lot = grading_detail::check_commercial_or_lot(
                                   terrain_name, terrain->get_mapgen_id() );
    ctx.divided = terrain->get_type_id() == oter_type_hw_road;
    ctx.median_offset = ctx.divided ? om_direction::displace( terrain->get_dir() ).raw() : point::zero;
    ctx.airfield = string_starts_with( terrain_name, "helipad" ) ||
                   string_starts_with( terrain_name, "runway" );
    if( ctx.airfield ) {
        const auto pad_center = grading_detail::special_foundation_center(
                                    ctx.here.overmaps(), dat.pos() );
        ctx.pad_height = grading_detail::to_centimetres( surface_elevation(
                             world, pad_center.value_or( ctx.origin + point( SEEX, SEEY ) ) ) );
    }
    ctx.allow_lot_terrace = ctx.arms.empty() && !ctx.divided && !ctx.airfield &&
                            !grading_detail::is_road_like_omt( terrain );
    for( int y = 0; y < grading_detail::grid_h; ++y ) {
        for( int x = 0; x < grading_detail::grid_w; ++x ) {
            const point start( x, y );
            if( ctx.covered[grading_detail::cell_idx( start )] ||
                ctx.here.get_surface_grade( grading_detail::flat_pt( start ) ) ) {
                continue;
            }
            if( ctx.is_transport( start ) && ( ctx.airfield || ctx.divided || !ctx.arms.empty() ) ) {
                grading_detail::grade_transport_tile( ctx, start );
                continue;
            }
            const ter_id start_ter = ctx.here.ter( grading_detail::flat_pt( start ) );
            if( grading_detail::foundation_terrain( start_ter ) ||
                ( ctx.allow_lot_terrace && grading_detail::is_lot_terrace_ter( start_ter ) ) ) {
                grading_detail::flood_building_footprint( ctx, start );
            }
        }
    }
    grading_detail::level_enclosed_pockets( ctx );
    grading_detail::blend_lot_road_aprons( ctx );
    grading_detail::apply_vegetation_skirt( ctx );
}

} // namespace north_america
