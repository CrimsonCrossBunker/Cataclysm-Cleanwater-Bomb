#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/north_america_transport_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_location.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/world/world_runtime.h"

static const furn_str_id furn_f_street_light( "f_street_light" );

static const oter_str_id oter_atlas_highway_east_west( "atlas_highway_east_west" );
static const oter_str_id oter_atlas_highway_north_south( "atlas_highway_north_south" );

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_road( "road" );

static const overmap_location_id overmap_location_land( "land" );

static const ter_str_id ter_t_atlas_pavement_white( "t_atlas_pavement_white" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pavement_y( "t_pavement_y" );
static const ter_str_id ter_t_railroad_rubble( "t_railroad_rubble" );
static const ter_str_id ter_t_ramp_up_high( "t_ramp_up_high" );
static const ter_str_id ter_t_ramp_up_low( "t_ramp_up_low" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_zebra( "t_zebra" );

namespace north_america
{
namespace transport_detail
{
namespace
{
struct lane_sample {
    unsigned lanes = 0;
    int half_width = 0;
    double distance = 0;
    double perp = 0;
    double raw_along = 0;
    double along = 0;
    bool on_segment = false;
    point_abs_ms center;
    bool controlled_access = false;
    bool ramp = false;
    bool auxiliary = false;
    std::size_t route_index = 0;
};

struct surface_grid {
    std::array<lane_sample, road_span *road_span> surface{};
    std::array<double, road_span *road_span> grade_sum{};
    std::array<double, road_span *road_span> grade_weight{};
    std::vector<active_corridor> corridors;
    std::array<embankment_sample, road_span *road_span> embankments{};
    bool found = false;
    bool has_embankment = false;
};

bool near_natural_highway( const ccb::sim::WorldRuntime *const world, point_abs_omt pos,
                           bool mapped, bool arterials, bool place_roads )
{
    for( int y = -1; y <= 1; ++y ) {
        for( int x = -1; x <= 1; ++x ) {
            if( ( mapped || arterials ) &&
                highway_footprint_at( world, pos + point( x, y ), mapped, arterials, false ) != 0 ) {
                return true;
            }
        }
    }
    if( place_roads ) {
        const std::vector<bool> footprint = mapped_road_footprint( pos - point::south_east, 3, 3, 0 );
        return std::any_of( footprint.begin(), footprint.end(), []( bool road ) {
            return road;
        } );
    }
    return false;
}

bool check_road_end_clean( overmapbuffer *const omb, mapgendata &dat, bool ordinary_road,
                           bool urban, bool near_shore,
                           const std::optional<wide_bridge_query> &bridge_grades )
{
    if( !ordinary_road || !urban ) {
        return false;
    }
    const std::size_t links = dat.terrain_type()->get_line();
    if( links == 0 || ( links & ( links - 1 ) ) != 0 ) {
        return false;
    }
    if( near_shore || ( bridge_grades && !bridge_grades->candidates.empty() ) ) {
        return true;
    }
    if( omb == nullptr ) {
        return false;
    }
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( links, dir ) ) {
            continue;
        }
        const oter_id &neighbor = omb->ter_existing( dat.pos() + om_direction::displace( dir ) );
        if( !neighbor ) {
            continue;
        }
        if( neighbor->is_water() || neighbor->is_road() ||
            neighbor->has_flag( oter_flags::bridge ) ||
            is_avenue_flank( neighbor ) || is_highway_omt( neighbor ) ) {
            return true;
        }
    }
    return false;
}

void sample_surface_route( const ccb::sim::WorldRuntime *const world, point_abs_omt omt_pos,
                           bool grade_surface, const std::optional<wide_bridge_query> &bridge_grades,
                           const wide_route &route, surface_grid &grid )
{
    const highway_stroke stroke = make_highway_stroke( route );
    const point offset = omt_pos.raw() * road_span - route.begin;
    const int corridor = stroke.half_width + highway_shoulder;
    const double sample_radius = corridor + ( grade_surface ? embankment_skirt_width : 0.0 );
    if( highway_distance( stroke, offset.x + SEEX, offset.y + SEEY ) >=
        sample_radius + std::hypot( SEEX, SEEY ) ) {
        return;
    }
    grid.corridors.push_back( { route, stroke } );
    for( int row = 0; row < road_span; ++row ) {
        for( int column = 0; column < road_span; ++column ) {
            const route_projection proj = project_to_corridor( stroke, offset.x + column + 0.5,
                                          offset.y + row + 0.5, route.square_begin, route.square_end );
            if( proj.distance >= sample_radius ) {
                continue;
            }
            const point absolute = omt_pos.raw() * road_span + point( column, row );
            if( bridge_grades && bridge_grades->replaces( route, stroke, absolute ) ) {
                continue;
            }
            const double ramp = bridge_grades ? bridge_grades->ramp_distance( route, absolute ) : -1.0;
            const std::size_t idx = row * road_span + column;
            if( proj.distance >= corridor || ramp >= 2 ) {
                if( grade_surface && grid.embankments[idx].accumulate(
                        world, absolute, route, stroke, proj.distance, corridor, *bridge_grades ) ) {
                    grid.has_embankment = true;
                }
                continue;
            }
            lane_sample &cell = grid.surface[idx];
            const bool paved = proj.distance < stroke.half_width;
            const bool existing_paved = cell.lanes > 0 && cell.distance < cell.half_width;
            const bool preferred = cell.lanes == 0 ||
                                   corridor_preferred( paved, route, proj.distance, proj.perp, true,
                                           existing_paved, grid.corridors[cell.route_index].route,
                                           cell.distance, cell.perp );
            const double along = std::clamp( proj.raw_along, 0.0, stroke.length );
            const point center = route.begin + point(
                                     static_cast<int>( std::lround( along * stroke.east ) ),
                                     static_cast<int>( std::lround( along * stroke.south ) ) );
            if( grade_surface ) {
                const double weight = ( corridor - proj.distance ) * ( corridor - proj.distance );
                grid.grade_sum[idx] += weight * surface_elevation( world, point_abs_ms( center ) );
                grid.grade_weight[idx] += weight;
                grid.embankments[idx].accumulate( world, absolute, route, stroke, proj.distance,
                                                  corridor, *bridge_grades );
            }
            if( preferred ) {
                cell = { route.lanes, stroke.half_width, proj.distance, proj.perp, proj.raw_along,
                         proj.raw_along + route.begin.x *stroke.east + route.begin.y * stroke.south,
                         proj.on_segment, point_abs_ms( center ), route.controlled_access,
                         route.ramp, route.auxiliary, grid.corridors.size() - 1
                       };
            }
            grid.found = true;
        }
    }
}

bool is_verge_open_ground( ter_id ground_ter )
{
    return ground_ter != ter_t_railroad_rubble &&
           !ground_ter->has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) &&
           !ground_ter->has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER ) &&
           !ground_ter->has_flag( ter_furn_flag::TFLAG_WATER_CUBE ) &&
           !ground_ter->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
           !ground_ter->has_flag( ter_furn_flag::TFLAG_RAIL ) &&
           !ground_ter->has_flag( ter_furn_flag::TFLAG_WALL );
}

bool is_natural_verge( ter_id ground_ter )
{
    if( ground_ter == ter_t_grass || ground_ter == ter_t_sidewalk || ground_ter == ter_t_dirt ) {
        return true;
    }
    return is_verge_open_ground( ground_ter ) &&
           ground_ter->has_flag( ter_furn_flag::TFLAG_DIGGABLE );
}

bool is_sidewalk_verge( ter_id ground_ter, bool natural_corridor )
{
    if( is_natural_verge( ground_ter ) ) {
        return true;
    }
    return natural_corridor && is_verge_open_ground( ground_ter ) &&
           ( ground_ter->has_flag( ter_furn_flag::TFLAG_SHRUB ) ||
             ground_ter->has_flag( ter_furn_flag::TFLAG_TREE ) ||
             ground_ter->has_flag( ter_furn_flag::TFLAG_YOUNG ) ||
             ground_ter->has_flag( ter_furn_flag::TFLAG_FLOWER ) );
}

void grade_embankment_only( mapgendata &dat, point origin, bool near_shore,
                            const std::array<terrain, road_span *road_span> &shore_kinds,
                            const surface_grid &grid )
{
    for( int row = 0; row < road_span; ++row ) {
        for( int column = 0; column < road_span; ++column ) {
            const point_bub_ms pos( column, row );
            const std::size_t idx = row * road_span + column;
            if( near_shore && shore_kinds[idx] != terrain::land ) {
                continue;
            }
            const ter_id ground_ter = dat.m.ter( pos );
            if( grid.embankments[idx].weight > 0 && is_natural_verge( ground_ter ) ) {
                const double elevation = grid.embankments[idx].blended_elevation(
                                             dat.m.world(), origin + pos.raw() );
                dat.m.set_surface_grade( tripoint_bub_ms( pos, 0 ), {
                    static_cast<int>( std::lround( elevation * 100.0 ) ), 0
                } );
            } else if( std::abs( grid.embankments[idx].lift_offset() ) > 0.01 &&
                       ( ground_ter->has_flag( ter_furn_flag::TFLAG_ROAD ) ||
                         ground_ter == ter_t_sidewalk ) ) {
                const double elevation = altitude_at( dat.m, tripoint_bub_ms( pos, 0 ) ) +
                                         grid.embankments[idx].lift_offset();
                dat.m.set_surface_grade( tripoint_bub_ms( pos, 0 ), {
                    static_cast<int>( std::lround( elevation * 100.0 ) ), 0
                } );
            }
        }
    }
}

bool handle_shore_and_verge_cleanup( mapgendata &dat, point origin, const point_bub_ms &pos,
                                     const lane_sample &sample, bool clean_vanilla_road,
                                     bool mapped_narrow_road, bool had_mapped_narrow,
                                     bool near_shore, terrain shore_kind, double ramp,
                                     bool grade_surface, const embankment_sample &emb )
{
    if( near_shore && !mapped_narrow_road && !had_mapped_narrow &&
        shore_kind != terrain::land && ramp < 0 ) {
        const ter_id ground = dat.m.ter( pos );
        if( ground == ter_t_pavement || ground == ter_t_pavement_y ||
            ground == ter_t_atlas_pavement_white || ground == ter_t_sidewalk ||
            ground == ter_t_zebra || ground == ter_t_guardrail ) {
            dat.m.ter_set( pos, ter_t_grass.id() );
            if( dat.m.has_furn( pos ) ) {
                dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
            }
        }
        return true;
    }
    if( clean_vanilla_road && ( sample.lanes == 0 || sample.distance >= sample.half_width ) ) {
        const ter_id ground = dat.m.ter( pos );
        if( ground == ter_t_pavement || ground == ter_t_pavement_y ||
            ground == ter_t_atlas_pavement_white || ground == ter_t_sidewalk ||
            ground == ter_t_zebra || ground == ter_t_guardrail ) {
            dat.m.ter_set( pos, ter_t_grass.id() );
        }
        if( sample.lanes == 0 && dat.m.has_furn( pos ) &&
            dat.m.furn( pos ) != furn_f_street_light ) {
            dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
        }
    }
    if( sample.lanes == 0 ) {
        if( grade_surface && emb.weight > 0 && is_natural_verge( dat.m.ter( pos ) ) ) {
            const double elevation = emb.blended_elevation( dat.m.world(), origin + pos.raw() );
            dat.m.set_surface_grade( tripoint_bub_ms( pos, 0 ), {
                static_cast<int>( std::lround( elevation * 100.0 ) ), 0
            } );
        }
        return true;
    }
    return false;
}

void paint_surface_cell( mapgendata &dat, point origin, const point_bub_ms &pos, std::size_t idx,
                         bool mapped, bool arterials, bool urban, bool ordinary_road,
                         bool mapped_narrow_road, bool had_mapped_narrow,
                         bool natural_corridor, bool clean_vanilla_road, bool near_shore,
                         const std::array<terrain, road_span *road_span> &shore_kinds,
                         const std::array<crosswalk_tile, road_span *road_span> &crosswalks,
                         bool grade_surface, const std::optional<wide_bridge_query> &bridge_grades,
                         const surface_grid &grid,
                         const std::function<bool( point )> &inside )
{
    const lane_sample &sample = grid.surface[idx];
    const point absolute = origin + pos.raw();
    const double ramp = ( sample.lanes > 0 && bridge_grades ) ?
                        bridge_grades->ramp_distance( grid.corridors[sample.route_index].route,
                                absolute ) : -1.0;
    if( handle_shore_and_verge_cleanup( dat, origin, pos, sample, clean_vanilla_road,
                                        mapped_narrow_road, had_mapped_narrow, near_shore,
                                        shore_kinds[idx], ramp, grade_surface,
                                        grid.embankments[idx] ) ) {
        return;
    }
    double elevation = ( grid.grade_weight[idx] > 0 ?
                         grid.grade_sum[idx] / grid.grade_weight[idx] :
                         surface_elevation( dat.m.world(), point_abs_ms( absolute ) ) ) +
                       grid.embankments[idx].lift_offset();
    if( ramp >= 0 ) {
        elevation = wide_road_height( dat.m.world(), sample.center, point_abs_ms( absolute ),
                                      mapped, arterials, &grid.corridors[sample.route_index].route,
                                      &*bridge_grades );
    }
    const int stripe = static_cast<int>( sample.distance );
    const tripoint_bub_ms tile( pos, 0 );
    if( ( natural_corridor || ( ordinary_road && had_mapped_narrow ) ) &&
        !dat.m.has_flag_ter( ter_furn_flag::TFLAG_ROAD, pos ) ) {
        dat.m.i_clear( pos );
        dat.m.remove_trap( tile );
        dat.m.clear_fields( tile );
    }
    if( stripe >= sample.half_width && ( sample.controlled_access || sample.ramp ) ) {
        const active_corridor &route_entry = grid.corridors[sample.route_index];
        const int open_sides = count_open_rail_sides( absolute, route_entry.route,
                               route_entry.stroke, inside );
        const bool place_rail = ( open_sides >= 1 ) &&
                                !( sample.auxiliary && open_sides == 1 && stripe == sample.half_width );
        dat.m.ter_set( pos, ( place_rail ? ter_t_guardrail : ter_t_pavement ).id() );
        if( dat.m.has_furn( pos ) ) {
            dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
        }
        if( grade_surface ) {
            dat.m.set_surface_grade( tile, { static_cast<int>( std::lround( elevation * 100.0 ) ), 0 } );
        }
        return;
    }
    if( stripe >= sample.half_width ) {
        ter_id ground = dat.m.ter( pos );
        if( natural_corridor && is_sidewalk_verge( ground, natural_corridor ) ) {
            dat.m.ter_set( pos, ter_t_grass.id() );
            dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
            ground = ter_t_grass.id();
        }
        const bool verge = urban ? is_sidewalk_verge( ground, natural_corridor ) :
                           is_natural_verge( ground );
        if( urban && verge ) {
            dat.m.ter_set( pos, ter_t_sidewalk.id() );
            if( ( clean_vanilla_road || natural_corridor ) && dat.m.has_furn( pos ) &&
                dat.m.furn( pos ) != furn_f_street_light ) {
                dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
            }
        }
        if( grade_surface && ( verge || urban ) ) {
            dat.m.set_surface_grade( tile, { static_cast<int>( std::lround( elevation * 100.0 ) ), 0 } );
        }
        const int marker = static_cast<int>( std::floor( sample.along ) );
        const int period = urban ? road_span : 2 * road_span;
        if( !sample.ramp && stripe == sample.half_width + ( urban ? 1 : 0 ) && marker % period == 0 &&
            verge && !dat.m.has_furn( pos ) ) {
            dat.m.furn_set( pos, furn_f_street_light.id() );
        }
        return;
    }
    const bool dashed = static_cast<int>( std::abs( sample.along ) ) % 6 < 3;
    const crosswalk_tile crossing = sample.controlled_access ? crosswalk_tile::none : crosswalks[idx];
    const route_projection chosen_proj{ sample.raw_along, sample.distance, sample.perp,
                                        sample.on_segment };
    const marking_adjustment mark = resolve_corridor_markings( grid.corridors, sample.route_index,
                                    absolute, chosen_proj,
                                    bridge_grades ? &*bridge_grades : nullptr, 0 );
    const int paint_stripe = static_cast<int>( mark.stripe_distance );
    ter_id pavement = crossing == crosswalk_tile::zebra ? ter_t_zebra.id() :
                      crossing == crosswalk_tile::stop_line ? ter_t_atlas_pavement_white.id() :
                      crossing != crosswalk_tile::none ? ter_t_pavement.id() :
                      highway_lane_surface( sample.lanes, paint_stripe, dashed,
                                            sample.controlled_access, false, sample.half_width,
                                            sample.ramp, sample.auxiliary, mark.stripe_distance,
                                            mark.step_major, mark.suppress_stripes,
                                            mark.clear_median );
    if( ramp >= 0 && ramp < 2 && !( sample.controlled_access && paint_stripe < 2 ) ) {
        pavement = ( ramp < 1 ? ter_t_ramp_up_low : ter_t_ramp_up_high ).id();
    }
    if( ( sample.controlled_access || clean_vanilla_road || natural_corridor ) ?
        dat.m.has_furn( pos ) : dat.m.furn( pos ) == furn_f_street_light ) {
        dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
    }
    dat.m.ter_set( pos, pavement );
    if( grade_surface ) {
        dat.m.set_surface_grade( tile, { static_cast<int>( std::lround( elevation * 100.0 ) ), 0 } );
    }
}
void paint_surface_grid( mapgendata &dat, point origin, bool mapped, bool arterials,
                         bool urban, bool ordinary_road, bool mapped_narrow_road,
                         bool had_mapped_narrow, bool natural_corridor, bool clean_vanilla_road,
                         bool near_shore,
                         const std::array<terrain, road_span *road_span> &shore_kinds,
                         bool grade_surface, const std::optional<wide_bridge_query> &bridge_grades,
                         const surface_grid &grid )
{
    const bool needs_crosswalks = urban && std::any_of( grid.surface.begin(), grid.surface.end(),
    []( const lane_sample & sample ) {
        return sample.lanes > 0 && !sample.controlled_access && !sample.ramp &&
               sample.distance < sample.half_width;
    } );
    const auto crosswalks = needs_crosswalks ?
                            wide_urban_crosswalks( dat.m.world(), dat.pos(), mapped, arterials ) :
                            std::array<crosswalk_tile, road_span *road_span> {};
    const auto inside = [&]( point p ) {
        return std::any_of( grid.corridors.begin(), grid.corridors.end(),
        [&]( const active_corridor & entry ) {
            if( ( !entry.route.controlled_access && !entry.route.ramp && !entry.route.auxiliary ) ||
                ( bridge_grades && ( bridge_grades->replaces( entry.route, entry.stroke, p ) ||
                                     bridge_grades->ramp_distance( entry.route, p ) >= 2 ) ) ) {
                return false;
            }
            const point offset = p - entry.route.begin;
            return project_to_corridor(
                       entry.stroke, offset.x + 0.5, offset.y + 0.5,
                       entry.route.square_begin, entry.route.square_end ).distance <
                   entry.stroke.half_width + highway_shoulder;
        } );
    };
    for( int row = 0; row < road_span; ++row ) {
        for( int column = 0; column < road_span; ++column ) {
            paint_surface_cell(
                dat, origin, point_bub_ms( column, row ),
                row * road_span + column, mapped, arterials, urban, ordinary_road,
                mapped_narrow_road, had_mapped_narrow, natural_corridor, clean_vanilla_road,
                near_shore, shore_kinds, crosswalks, grade_surface, bridge_grades, grid, inside );
        }
    }
}

void sample_mapped_narrow_surface_sources(
    mapgendata &dat, point origin, bool ordinary_road, bool street_underpass,
    bool grade_surface, const std::optional<wide_bridge_query> &bridge_grades,
    surface_grid &grid, bool &had_mapped_narrow, std::optional<point> &mapped_junction )
{
    if( !dat.region.place_roads ) {
        return;
    }
    const point halo( wide_highway_halo, wide_highway_halo );
    double junction_distance = std::numeric_limits<double>::max();
    visit_mapped_narrow_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
    [&]( const wide_route & route ) {
        const std::size_t before = grid.corridors.size();
        sample_surface_route( dat.m.world(), dat.pos().xy(), grade_surface, bridge_grades,
                              route, grid );
        had_mapped_narrow |= grid.corridors.size() != before;
        if( ordinary_road && !street_underpass ) {
            const highway_stroke stroke = make_highway_stroke( route );
            const point center = origin + point( SEEX, SEEY );
            const point offset = center - route.begin;
            const double along = std::clamp( offset.x * stroke.east + offset.y * stroke.south,
                                             0.0, stroke.length );
            const point junction = route.begin + point( std::lround( along * stroke.east ),
                                   std::lround( along * stroke.south ) );
            const double distance = std::hypot( center.x - junction.x, center.y - junction.y );
            if( distance < junction_distance ) {
                mapped_junction = junction;
                junction_distance = distance;
            }
        }
    } );
}

void sample_wide_surface_sources( mapgendata &dat, point origin, bool ordinary_road, bool mapped,
                                  bool arterials, bool grade_surface,
                                  const std::optional<wide_bridge_query> &bridge_grades,
                                  surface_grid &grid, bool &had_wide_route, bool &had_ramp_outlet )
{
    const point halo( wide_highway_halo, wide_highway_halo );
    const auto sample_route = [&]( const wide_route & route ) {
        sample_surface_route( dat.m.world(), dat.pos().xy(), grade_surface, bridge_grades, route, grid );
    };
    visit_wide_routes( dat.m.world(), dat.pos().xy() - halo, 2 * halo.x + 1,
                       2 * halo.y + 1, mapped, arterials, true, sample_route );
    had_wide_route = grid.found;
    if( ordinary_road && mapped && !in_urban_footprint( dat.pos().xy(), 2 ) ) {
        const point tile_center = origin + point( SEEX, SEEY );
        for( const highway_ramp_outlet &outlet :
             highway_ramp_outlets( dat.m.world(), dat.pos().xy(), 1, 1, arterials ) ) {
            if( outlet.tile == dat.pos().xy() && outlet.terminal.raw() != tile_center ) {
                sample_route( { outlet.terminal.raw(), tile_center, 2, false, 8 } );
                had_ramp_outlet = true;
            }
        }
    }
    if( bridge_grades ) {
        for( const wide_bridge_span *span : bridge_grades->candidates ) {
            if( !span->overpass ) {
                for( const wide_route &route : span->connections ) {
                    sample_route( route );
                }
            }
        }
    }
}
} // namespace
} // namespace transport_detail

namespace
{
template<typename SampleFn>
void sample_ordinary_local_routes(
    const point &center, const bool had_mapped_narrow, const std::size_t local_links,
    const std::size_t mapped_narrow_connections, const std::size_t arterial_connections,
    const bool had_ramp_outlet, const point *mapped_junction,
    const SampleFn &sample_route )
{
    const std::size_t local_arms = had_mapped_narrow ?
                                   local_links & ~mapped_narrow_connections : local_links;
    if( local_arms != 0 && had_mapped_narrow && mapped_junction != nullptr &&
        *mapped_junction != center ) {
        sample_route( transport_detail::wide_route{ std::min( center, *mapped_junction ),
                      std::max( center, *mapped_junction ),
                      2, false, 8 } );
    }
    int local_count = 0;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( local_arms, dir ) ) {
            ++local_count;
        }
    }
    const bool dead_end = local_count == 1 && arterial_connections == 0 && !had_ramp_outlet;
    for( const om_direction::type dir : om_direction::all ) {
        if( om_lines::has_segment( local_arms, dir ) ) {
            const point edge = center + om_direction::displace( dir ).raw() * SEEX;
            sample_route( { std::min( center, edge ), std::max( center, edge ), 2, false, 8,
                            false, false, false, dead_end &&center < edge,
                            dead_end &&edge < center } );
        }
    }
}
void sample_local_surface_sources( mapgendata &dat, bool mapped, bool arterials,
                                   bool grade_surface, const road_cell &road,
                                   std::size_t local_links, bool had_mapped_narrow,
                                   bool had_ramp_outlet, const std::optional<point> &mapped_junction,
                                   const std::optional<transport_detail::wide_bridge_query> &bridge_grades,
                                   transport_detail::surface_grid &grid )
{
    const auto sample_route = [&]( const transport_detail::wide_route & route ) {
        transport_detail::sample_surface_route( dat.m.world(), dat.pos().xy(), grade_surface,
                bridge_grades, route, grid );
    };
    const point halo( transport_detail::wide_highway_halo, transport_detail::wide_highway_halo );
    transport_detail::visit_local_road_routes( dat.m.world(), dat.pos().xy() - halo, 2 * halo.x + 1,
            2 * halo.y + 1, mapped, arterials, true, sample_route );
    if( local_links != 0 ) {
        const point center = project_to<coords::ms>( dat.pos().xy() ).raw() + point( SEEX, SEEY );
        sample_ordinary_local_routes( center, had_mapped_narrow, local_links,
                                      road.mapped_narrow_connections, road.arterial_connections,
                                      had_ramp_outlet, mapped_junction ? &*mapped_junction : nullptr,
                                      sample_route );
    }
}

void paint_highway_surface( mapgendata &dat, std::size_t lane_links )
{
    const oter_id terrain = dat.terrain_type();
    overmapbuffer *const omb = dat.m.world() != nullptr ? dat.m.world()->overmaps() : nullptr;
    const bool ordinary_road = terrain->get_type_id() == oter_type_road;
    const oter_id above = ( ordinary_road && omb != nullptr ) ?
                          omb->ter_existing( dat.pos() + tripoint::above ) : oter_id();
    const bool street_underpass = ordinary_road && above &&
                                  above->get_type_id() == oter_type_atlas_raised_bridge_deck;
    const bool highway_flank = terrain == oter_atlas_highway_north_south ||
                               terrain == oter_atlas_highway_east_west;
    const bool natural_corridor = !ordinary_road && !highway_flank && !terrain->is_water() &&
                                  ( omb == nullptr || !omb->overmap_special_at( dat.pos() ) ) &&
                                  ( overmap_location_land->test( terrain ) ||
                                    terrain->get_type_id().str().compare( 0, 9, "na_biome_" ) == 0 );
    if( !ordinary_road && !highway_flank && !natural_corridor ) {
        return;
    }
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    if( natural_corridor &&
        !transport_detail::near_natural_highway( dat.m.world(), dat.pos().xy(), mapped, arterials,
                dat.region.place_roads ) ) {
        return;
    }
    const road_cell road = ordinary_road ?
                           road_network( dat.m.world(), dat.pos().xy(), 1, 1 ).front() : road_cell{};
    const bool mapped_narrow_road = mapped && road.mapped_narrow_connections != 0;
    const std::size_t wide_links = ( arterials ? road.arterial_connections : 0 ) |
                                   ( mapped ? road.mapped_wide_connections : 0 );
    const std::size_t street_links = terrain->get_line() & ~lane_links;
    const bool only_wide_links = wide_links != 0 && ( street_links & ~wide_links ) == 0;
    const bool urban = terrain->has_flag( oter_flags::has_sidewalk ) ||
                       in_urban_footprint( dat.pos().xy() ) ||
                       ( omb != nullptr && omb->is_in_city( dat.pos() ) ) ||
                       road.street != urban_road::none;
    const bool grade_surface = elevation_active( dat.m.world() );
    std::optional<transport_detail::wide_bridge_query> bridge_grades;
    if( grade_surface ) {
        bridge_grades.emplace( dat.m.world(), dat.pos().xy(), mapped, arterials );
    }
    std::array<north_america::terrain,
        transport_detail::road_span *transport_detail::road_span> shore_kinds{};
    const bool near_shore = shoreline_water_tiles( dat.m.world(), dat.pos().xy(), shore_kinds );
    const bool road_end_clean = transport_detail::check_road_end_clean(
                                    omb, dat, ordinary_road, urban, near_shore, bridge_grades );
    transport_detail::surface_grid grid;
    const point origin = project_to<coords::ms>( dat.pos().xy() ).raw();
    bool had_wide_route = false;
    bool had_ramp_outlet = false;
    transport_detail::sample_wide_surface_sources(
        dat, origin, ordinary_road, mapped, arterials, grade_surface, bridge_grades,
        grid, had_wide_route, had_ramp_outlet );
    const std::size_t raw_local_links = ordinary_road ? ( street_links & ~wide_links ) : 0;
    const std::size_t local_links = ( ordinary_road && mapped && bridge_grades ) ?
                                    transport_detail::masked_diagonal_bridge_links(
                                        dat.pos().xy(), raw_local_links, road, bridge_grades->candidates ) :
                                    raw_local_links;
    const bool superseded_corner = ordinary_road && raw_local_links != 0 && local_links == 0 &&
                                   wide_links == 0;
    const bool had_bridge_connection = ( grid.found && !had_wide_route ) || had_ramp_outlet;
    bool had_mapped_narrow = false;
    std::optional<point> mapped_junction;
    transport_detail::sample_mapped_narrow_surface_sources(
        dat, origin, ordinary_road, street_underpass, grade_surface, bridge_grades,
        grid, had_mapped_narrow, mapped_junction );
    if( !grid.found && !grid.has_embankment && !road_end_clean && !superseded_corner &&
        ( ordinary_road || natural_corridor ) &&
        !( bridge_grades && !bridge_grades->candidates.empty() ) ) {
        return;
    }
    if( !had_wide_route && !had_bridge_connection && !had_mapped_narrow &&
        !road_end_clean && !superseded_corner &&
        ( ordinary_road || natural_corridor ) ) {
        if( street_underpass && bridge_grades && !bridge_grades->candidates.empty() ) {
            return;
        }
        if( grade_surface && ( grid.has_embankment || grid.found ) ) {
            transport_detail::grade_embankment_only( dat, origin, near_shore, shore_kinds, grid );
        }
        return;
    }
    sample_local_surface_sources( dat, mapped, arterials, grade_surface, road, local_links,
                                  had_mapped_narrow, had_ramp_outlet, mapped_junction,
                                  bridge_grades, grid );
    if( !grid.found && !grid.has_embankment && !superseded_corner ) {
        return;
    }
    const bool clean_vanilla_road = ordinary_road && ( only_wide_links || had_wide_route ||
                                    had_bridge_connection || had_mapped_narrow ||
                                    road_end_clean || superseded_corner );
    transport_detail::paint_surface_grid(
        dat, origin, mapped, arterials, urban, ordinary_road, mapped_narrow_road,
        had_mapped_narrow, natural_corridor, clean_vanilla_road, near_shore, shore_kinds,
        grade_surface, bridge_grades, grid );
}
} // namespace

void place_wide_highway_surface( mapgendata &dat )
{
    if( !active( dat.m.world() ) || dat.zlevel() != 0 ) {
        return;
    }
    const std::size_t lane_links = transport_detail::service_lane_links( dat );
    paint_highway_surface( dat, lane_links );
    if( lane_links != 0 ) {
        transport_detail::paint_service_lane_mouths( dat, lane_links );
    }
    transport_detail::paint_service_lane_frontages( dat );
}

} // namespace north_america
