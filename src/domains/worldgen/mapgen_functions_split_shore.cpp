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

static const oter_str_id oter_river_center( "river_center" );
static const ter_str_id ter_t_sand( "t_sand" );
static const ter_str_id ter_t_swater_dp( "t_swater_dp" );
static const ter_str_id ter_t_swater_sh( "t_swater_sh" );
static const ter_str_id ter_t_swater_surf( "t_swater_surf" );
static const ter_str_id ter_t_water_dp( "t_water_dp" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );

namespace
{

constexpr point_bub_ms shore_nw_corner{};
constexpr point_bub_ms shore_ne_corner( SEEX * 2 - 1, 0 );
constexpr point_bub_ms shore_se_corner( SEEX * 2 - 1, SEEY * 2 - 1 );
constexpr point_bub_ms shore_sw_corner( 0, SEEY * 2 - 1 );
constexpr inclusive_rectangle<point_bub_ms> shore_map_boundaries( shore_nw_corner, shore_se_corner );

struct shore_neighbors {
    bool n_water = false;
    bool e_water = false;
    bool s_water = false;
    bool w_water = false;
    bool nw_water = false;
    bool ne_water = false;
    bool se_water = false;
    bool sw_water = false;
    bool n_shore = false;
    bool e_shore = false;
    bool s_shore = false;
    bool w_shore = false;
    bool n_river_bank = false;
    bool e_river_bank = false;
    bool s_river_bank = false;
    bool w_river_bank = false;

    bool has_any_water() const {
        return n_water || e_water || s_water || w_water ||
               nw_water || ne_water || se_water || sw_water;
    }
};

struct shore_polygon {
    point_bub_ms nw = shore_nw_corner;
    point_bub_ms ne = shore_ne_corner;
    point_bub_ms se = shore_se_corner;
    point_bub_ms sw = shore_sw_corner;
    std::vector<std::vector<point_bub_ms>> line_segments;
    int ns_direction_adjust = 0;
    int ew_direction_adjust = 0;
};

void extend_shore_adjacent_terrain( mapgendata &dat, const region_settings_lake &settings_lake )
{
    map *const m = &dat.m;
    bool did_extend_adjacent_terrain = false;
    if( !settings_lake.shore_extendable_overmap_terrain.empty() ) {
        std::map<oter_id, int> adjacent_type_count;
        for( oter_id &adjacent : dat.t_nesw ) {
            oter_id match = adjacent;
            for( const shore_extendable_overmap_terrain_alias &alias :
                 settings_lake.shore_extendable_overmap_terrain_aliases ) {
                if( is_ot_match( alias.overmap_terrain, adjacent, alias.match_type ) ) {
                    match = alias.alias;
                    break;
                }
            }
            const oter_str_id &match_copy = match.id();
            if( std::find( settings_lake.shore_extendable_overmap_terrain.begin(),
                           settings_lake.shore_extendable_overmap_terrain.end(),
                           match_copy ) != settings_lake.shore_extendable_overmap_terrain.end() ) {
                adjacent_type_count[match] += 1;
            }
        }

        if( !adjacent_type_count.empty() ) {
            const auto most_common_adjacent = std::max_element(
                                                  std::begin( adjacent_type_count ), std::end( adjacent_type_count ),
            []( const std::pair<oter_id, int> &p1, const std::pair<oter_id, int> &p2 ) {
                return p1.second < p2.second;
            } );

            mapgendata forest_mapgen_dat( dat, most_common_adjacent->first );
            mapgen_forest( forest_mapgen_dat );
            did_extend_adjacent_terrain = run_mapgen_func( most_common_adjacent->first.id().str(),
                                          forest_mapgen_dat );
            if( did_extend_adjacent_terrain ) {
                for( int x = 0; x < SEEX * 2; x++ ) {
                    for( int y = 0; y < SEEY * 2; y++ ) {
                        m->i_clear( point_bub_ms( x, y ) );
                    }
                }
            }
        }
    }

    if( !did_extend_adjacent_terrain ) {
        dat.fill_groundcover();
    }
}

shore_neighbors classify_shore_neighbors( const mapgendata &dat, bool ocean )
{
    const oter_id river_center = oter_river_center.id();
    const auto is_water = [&]( const oter_id & id ) {
        return ( ocean ? id.obj().is_ocean() : id.obj().is_lake() ) || id == river_center;
    };
    const auto is_shore = [&]( const oter_id & id ) {
        return ocean ? id.obj().is_ocean_shore() : id.obj().is_lake_shore();
    };
    const auto is_river_bank = [&]( const oter_id & id ) {
        return id != river_center && id.obj().is_river();
    };

    shore_neighbors nb;
    nb.n_water = is_water( dat.north() );
    nb.e_water = is_water( dat.east() );
    nb.s_water = is_water( dat.south() );
    nb.w_water = is_water( dat.west() );
    nb.nw_water = is_water( dat.nwest() );
    nb.ne_water = is_water( dat.neast() );
    nb.se_water = is_water( dat.seast() );
    nb.sw_water = is_water( dat.swest() );
    nb.n_shore = is_shore( dat.north() );
    nb.e_shore = is_shore( dat.east() );
    nb.s_shore = is_shore( dat.south() );
    nb.w_shore = is_shore( dat.west() );
    nb.n_river_bank = is_river_bank( dat.north() );
    nb.e_river_bank = is_river_bank( dat.east() );
    nb.s_river_bank = is_river_bank( dat.south() );
    nb.w_river_bank = is_river_bank( dat.west() );
    return nb;
}

void adjust_shore_cardinal_edges( const shore_neighbors &nb, int sector_length, shore_polygon &poly )
{
    if( nb.n_water ) {
        poly.nw.y() += sector_length;
        poly.ne.y() += sector_length;
    }
    if( nb.s_water ) {
        poly.sw.y() -= sector_length;
        poly.se.y() -= sector_length;
    }
    if( nb.w_water ) {
        poly.nw.x() += sector_length;
        poly.sw.x() += sector_length;
    }
    if( nb.e_water ) {
        poly.ne.x() -= sector_length;
        poly.se.x() -= sector_length;
    }

    if( nb.n_river_bank ) {
        if( nb.w_water && nb.nw_water ) {
            poly.nw.x() += sector_length;
        }
        if( nb.e_water && nb.ne_water ) {
            poly.ne.x() -= sector_length;
        }
    }
    if( nb.e_river_bank ) {
        if( nb.s_water && nb.se_water ) {
            poly.se.y() -= sector_length;
        }
        if( nb.n_water && nb.ne_water ) {
            poly.ne.y() += sector_length;
        }
    }
    if( nb.s_river_bank ) {
        if( nb.w_water && nb.sw_water ) {
            poly.sw.x() += sector_length;
        }
        if( nb.e_water && nb.se_water ) {
            poly.se.x() -= sector_length;
        }
    }
    if( nb.w_river_bank ) {
        if( nb.s_water && nb.sw_water ) {
            poly.sw.y() -= sector_length;
        }
        if( nb.n_water && nb.nw_water ) {
            poly.nw.y() += sector_length;
        }
    }
}

void add_north_shore_corners( const shore_neighbors &nb, int sector_length, int sand_margin,
                              shore_polygon &poly )
{
    if( nb.nw_water ) {
        if( nb.n_water && nb.w_water ) {
            poly.nw.x() += sector_length / 2;
            poly.nw.y() += sector_length / 2;
        } else if( ( nb.n_shore || nb.n_river_bank ) && ( nb.w_shore || nb.w_river_bank ) ) {
            point_bub_ms n = shore_nw_corner;
            point_bub_ms w = shore_nw_corner;
            n.x() += sector_length * ( nb.n_river_bank ? 2 : 1 );
            w.y() += sector_length * ( nb.w_river_bank ? 2 : 1 );
            n.y() += nb.n_river_bank ? sector_length / 2 : 0;
            w.x() += nb.w_river_bank ? sector_length / 2 : 0;
            if( nb.w_river_bank ) {
                poly.line_segments.push_back( { poly.sw, w } );
                poly.ns_direction_adjust += sand_margin;
                poly.ew_direction_adjust -= sand_margin;
            }
            if( nb.n_river_bank ) {
                poly.line_segments.push_back( { n, poly.ne } );
                poly.ns_direction_adjust -= sand_margin;
                poly.ew_direction_adjust += sand_margin;
            }
            poly.line_segments.push_back( { n, w } );
            poly.ns_direction_adjust -= sand_margin;
            poly.ew_direction_adjust -= sand_margin;
        }
    }

    if( nb.ne_water ) {
        if( nb.n_water && nb.e_water ) {
            poly.ne.x() -= sector_length / 2;
            poly.ne.y() += sector_length / 2;
        } else if( ( nb.n_shore || nb.n_river_bank ) && ( nb.e_shore || nb.e_river_bank ) ) {
            point_bub_ms n = shore_ne_corner;
            point_bub_ms e = shore_ne_corner;
            n.x() -= sector_length * ( nb.n_river_bank ? 2 : 1 );
            e.y() += sector_length * ( nb.e_river_bank ? 2 : 1 );
            n.y() += nb.n_river_bank ? sector_length / 2 : 0;
            e.x() -= nb.e_river_bank ? sector_length / 2 : 0;
            if( nb.e_river_bank ) {
                poly.line_segments.push_back( { poly.se, e } );
                poly.ns_direction_adjust += sand_margin;
                poly.ew_direction_adjust += sand_margin;
            }
            if( nb.n_river_bank ) {
                poly.line_segments.push_back( { n, poly.nw } );
                poly.ns_direction_adjust -= sand_margin;
                poly.ew_direction_adjust -= sand_margin;
            }
            poly.line_segments.push_back( { n, e } );
            poly.ns_direction_adjust -= sand_margin;
            poly.ew_direction_adjust += sand_margin;
        }
    }
}

void add_south_shore_corners( const shore_neighbors &nb, int sector_length, int sand_margin,
                              shore_polygon &poly )
{
    if( nb.sw_water ) {
        if( nb.s_water && nb.w_water ) {
            poly.sw.x() += sector_length / 2;
            poly.sw.y() -= sector_length / 2;
        } else if( ( nb.s_shore || nb.s_river_bank ) && ( nb.w_shore || nb.w_river_bank ) ) {
            point_bub_ms s = shore_sw_corner;
            point_bub_ms w = shore_sw_corner;
            s.x() += sector_length * ( nb.s_river_bank ? 2 : 1 );
            w.y() -= sector_length * ( nb.w_river_bank ? 2 : 1 );
            s.y() -= nb.s_river_bank ? sector_length / 2 : 0;
            w.x() += nb.w_river_bank ? sector_length / 2 : 0;
            if( nb.w_river_bank ) {
                poly.line_segments.push_back( { poly.nw, w } );
                poly.ns_direction_adjust -= sand_margin;
                poly.ew_direction_adjust -= sand_margin;
            }
            if( nb.s_river_bank ) {
                poly.line_segments.push_back( { s, poly.se } );
                poly.ns_direction_adjust += sand_margin;
                poly.ew_direction_adjust += sand_margin;
            }
            poly.line_segments.push_back( { s, w } );
            poly.ns_direction_adjust += sand_margin;
            poly.ew_direction_adjust -= sand_margin;
        }
    }

    if( nb.se_water ) {
        if( nb.s_water && nb.e_water ) {
            poly.se.x() -= sector_length / 2;
            poly.se.y() -= sector_length / 2;
        } else if( ( nb.s_shore || nb.s_river_bank ) && ( nb.e_shore || nb.e_river_bank ) ) {
            point_bub_ms s = shore_se_corner;
            point_bub_ms e = shore_se_corner;
            s.x() -= sector_length * ( nb.s_river_bank ? 2 : 1 );
            e.y() -= sector_length * ( nb.e_river_bank ? 2 : 1 );
            s.y() -= nb.s_river_bank ? sector_length / 2 : 0;
            e.x() -= nb.e_river_bank ? sector_length / 2 : 0;
            if( nb.e_river_bank ) {
                poly.line_segments.push_back( { poly.ne, e } );
                poly.ns_direction_adjust -= sand_margin;
                poly.ew_direction_adjust += sand_margin;
            }
            if( nb.s_river_bank ) {
                poly.line_segments.push_back( { s, poly.sw } );
                poly.ns_direction_adjust += sand_margin;
                poly.ew_direction_adjust -= sand_margin;
            }
            poly.line_segments.push_back( { s, e } );
            poly.ns_direction_adjust += sand_margin;
            poly.ew_direction_adjust += sand_margin;
        }
    }
}

shore_polygon build_shore_polygon( const shore_neighbors &nb, int sector_length, int sand_margin )
{
    shore_polygon poly;
    adjust_shore_cardinal_edges( nb, sector_length, poly );
    add_north_shore_corners( nb, sector_length, sand_margin, poly );
    add_south_shore_corners( nb, sector_length, sand_margin, poly );

    if( poly.nw.y() != shore_nw_corner.y() || poly.ne.y() != shore_ne_corner.y() ) {
        poly.ns_direction_adjust -= sand_margin * 2;
        poly.line_segments.push_back( { poly.nw, poly.ne } );
    }
    if( poly.ne.x() != shore_ne_corner.x() || poly.se.x() != shore_se_corner.x() ) {
        poly.ew_direction_adjust += sand_margin * 2;
        poly.line_segments.push_back( { poly.ne, poly.se } );
    }
    if( poly.se.y() != shore_se_corner.y() || poly.sw.y() != shore_sw_corner.y() ) {
        poly.ns_direction_adjust += sand_margin * 2;
        poly.line_segments.push_back( { poly.se, poly.sw } );
    }
    if( poly.sw.x() != shore_sw_corner.x() || poly.nw.x() != shore_nw_corner.x() ) {
        poly.ew_direction_adjust -= sand_margin * 2;
        poly.line_segments.push_back( { poly.sw, poly.nw } );
    }
    return poly;
}

point_bub_ms shore_jittered_midpoint( const point_bub_ms &from, const point_bub_ms &to,
                                      int jitter_divisor,
                                      const ccb::sim::WorldRuntime *world = nullptr )
{
    const int jitter = rl_dist( from, to ) / jitter_divisor;
    return point_bub_ms( ( from.x() + to.x() ) / 2 + ccb::sim::random::range( world,  -jitter, jitter ),
                         ( from.y() + to.y() ) / 2 + ccb::sim::random::range( world,  -jitter, jitter ) );
}

void draw_lake_shore_water( map *m, const shore_neighbors &nb, const shore_polygon &poly )
{
    const auto draw_shallow_water = [&]( const point_bub_ms & from, const point_bub_ms & to ) {
        std::vector<point_bub_ms> points = line_to( from, to );
        for( point_bub_ms &p : points ) {
            for( const point_bub_ms &bp : closest_points_first( p, 1 ) ) {
                if( !shore_map_boundaries.contains( bp ) ) {
                    continue;
                }
                m->ter_set( bp, ter_str_id::NULL_ID() );
                m->furn_set( bp, furn_str_id::NULL_ID() );
            }
        }
    };

    for( const auto &ls : poly.line_segments ) {
        const point_bub_ms mp1 = shore_jittered_midpoint( ls[0], ls[1], 4, m->world() );
        const point_bub_ms mp2 = shore_jittered_midpoint( ls[0], mp1, 4, m->world() );
        const point_bub_ms mp3 = shore_jittered_midpoint( mp1, ls[1], 4, m->world() );
        draw_shallow_water( ls[0], mp2 );
        draw_shallow_water( mp2, mp1 );
        draw_shallow_water( mp1, mp3 );
        draw_shallow_water( mp3, ls[1] );
    }

    std::unordered_set<point_bub_ms> visited;
    const auto should_fill = [&]( const point_bub_ms & p ) {
        return shore_map_boundaries.contains( p ) && m->ter( p ) != ter_str_id::NULL_ID();
    };
    const auto fill_deep_water = [&]( const point_bub_ms & starting_point ) {
        std::vector<point_bub_ms> water_points =
            ff::point_flood_fill_4_connected<std::vector>( starting_point, visited, should_fill );
        for( const point_bub_ms &wp : water_points ) {
            m->ter_set( wp, ter_t_water_dp );
            m->furn_set( wp, furn_str_id::NULL_ID() );
        }
    };

    if( nb.n_water || nb.nw_water || nb.w_water ) {
        fill_deep_water( shore_nw_corner );
    }
    if( nb.s_water || nb.sw_water || nb.w_water ) {
        fill_deep_water( shore_sw_corner );
    }
    if( nb.n_water || nb.ne_water || nb.e_water ) {
        fill_deep_water( shore_ne_corner );
    }
    if( nb.s_water || nb.se_water || nb.e_water ) {
        fill_deep_water( shore_se_corner );
    }

    ccb::domains::maps::translate( *( m ), ter_str_id::NULL_ID(), ter_t_water_sh );
}

void draw_ocean_shore_water( map *m, const shore_neighbors &nb, const shore_polygon &poly,
                             int sand_margin )
{
    const auto draw_shallow_water = [&]( const point_bub_ms & from, const point_bub_ms & to ) {
        point_bub_ms from_mod = from;
        point_bub_ms to_mod = to;
        if( from.x() != 0 && from.x() != SEEX * 2 - 1 ) {
            from_mod.x() += poly.ew_direction_adjust;
        }
        if( from.y() != 0 && from.y() != SEEX * 2 - 1 ) {
            from_mod.y() += poly.ns_direction_adjust;
        }
        if( to.x() != 0 && to.x() != SEEX * 2 - 1 ) {
            to_mod.x() += poly.ew_direction_adjust;
        }
        if( to.y() != 0 && to.y() != SEEX * 2 - 1 ) {
            to_mod.y() += poly.ns_direction_adjust;
        }
        std::vector<point_bub_ms> points = line_to( from_mod, to_mod );
        for( point_bub_ms &p : points ) {
            for( const point_bub_ms &bp : closest_points_first( p, sand_margin ) ) {
                if( !shore_map_boundaries.contains( bp ) ) {
                    continue;
                }
                m->ter_set( bp, ter_t_swater_sh );
                m->furn_set( bp, furn_str_id::NULL_ID() );
            }
        }
    };
    const auto draw_sand = [&]( const point_bub_ms & from, const point_bub_ms & to ) {
        std::vector<point_bub_ms> points = line_to( from, to );
        for( point_bub_ms &p : points ) {
            for( const point_bub_ms &bp : closest_points_first( p, sand_margin ) ) {
                if( !shore_map_boundaries.contains( bp ) ) {
                    continue;
                }
                m->ter_set( bp, ter_str_id::NULL_ID() );
                m->furn_set( bp, furn_str_id::NULL_ID() );
            }
            for( const point_bub_ms &bp : closest_points_first( p, sand_margin + 1 ) ) {
                if( !shore_map_boundaries.contains( bp ) ) {
                    continue;
                }
                if( m->ter( bp ) == ter_t_swater_sh ) {
                    m->ter_set( bp, ter_t_swater_surf );
                }
            }
        }
    };

    for( const auto &ls : poly.line_segments ) {
        const point_bub_ms mp1 = shore_jittered_midpoint( ls[0], ls[1], 5, m->world() );
        const point_bub_ms mp2 = shore_jittered_midpoint( ls[0], mp1, 5, m->world() );
        const point_bub_ms mp3 = shore_jittered_midpoint( mp1, ls[1], 5, m->world() );
        draw_shallow_water( ls[0], mp2 );
        draw_shallow_water( mp2, mp1 );
        draw_shallow_water( mp1, mp3 );
        draw_shallow_water( mp3, ls[1] );
        draw_sand( ls[0], mp2 );
        draw_sand( mp2, mp1 );
        draw_sand( mp1, mp3 );
        draw_sand( mp3, ls[1] );
    }

    std::unordered_set<point_bub_ms> visited;
    const auto should_fill = [&]( const point_bub_ms & p ) {
        if( !shore_map_boundaries.contains( p ) ) {
            return false;
        }
        return m->ter( p ) != ter_str_id::NULL_ID() && m->ter( p ) != ter_t_swater_sh &&
               m->ter( p ) != ter_t_swater_surf;
    };
    const auto fill_deep_water = [&]( const point_bub_ms & starting_point ) {
        std::vector<point_bub_ms> water_points =
            ff::point_flood_fill_4_connected<std::vector>( starting_point, visited, should_fill );
        for( const point_bub_ms &wp : water_points ) {
            m->ter_set( wp, ter_t_swater_dp );
            m->furn_set( wp, furn_str_id::NULL_ID() );
        }
    };

    if( nb.n_water || nb.nw_water || nb.w_water ) {
        fill_deep_water( shore_nw_corner );
    }
    if( nb.s_water || nb.sw_water || nb.w_water ) {
        fill_deep_water( shore_sw_corner );
    }
    if( nb.n_water || nb.ne_water || nb.e_water ) {
        fill_deep_water( shore_ne_corner );
    }
    if( nb.s_water || nb.se_water || nb.e_water ) {
        fill_deep_water( shore_se_corner );
    }

    ccb::domains::maps::translate( *( m ), ter_str_id::NULL_ID(), ter_t_sand );
}

} // namespace

void mapgen_lake_shore( mapgendata &dat )
{
    const region_settings_lake &settings_lake = dat.region.get_settings_lake();
    extend_shore_adjacent_terrain( dat, settings_lake );

    const shore_neighbors nb = classify_shore_neighbors( dat, false );
    if( !nb.has_any_water() ) {
        return;
    }

    const shore_polygon poly = build_shore_polygon( nb, SEEX * 2 / 3, 0 );
    draw_lake_shore_water( &dat.m, nb, poly );
}

void mapgen_ocean_shore( mapgendata &dat )
{
    const region_settings_lake &settings_lake = dat.region.get_settings_lake();
    const region_settings_ocean &settings_ocean = dat.region.get_settings_ocean();
    extend_shore_adjacent_terrain( dat, settings_lake );

    const shore_neighbors nb = classify_shore_neighbors( dat, true );
    if( !nb.has_any_water() ) {
        return;
    }

    const int sand_margin = settings_ocean.sandy_beach_width / 2;
    const shore_polygon poly = build_shore_polygon( nb, SEEX - 1, sand_margin );
    draw_ocean_shore_water( &dat.m, nb, poly, sand_margin );
}
