#include "mapgen_functions.h"

#include <type_id.h>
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

#include "calendar.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "flood_fill.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "mapgen.h"
#include "mapgendata.h"
#include "mapgenformat.h"
#include "math_defines.h"
#include "omdata.h"
#include "overmap.h"
#include "point.h"
#include "regional_settings.h"
#include "rng.h"
#include "submap.h"
#include "trap.h"
#include "vehicle_group.h"
#include "weighted_list.h"
#include "domains/map/map_world_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"

class Creature;

static const oter_str_id oter_river_c_not_ne( "river_c_not_ne" );
static const oter_str_id oter_river_c_not_nw( "river_c_not_nw" );
static const oter_str_id oter_river_c_not_se( "river_c_not_se" );
static const oter_str_id oter_river_c_not_sw( "river_c_not_sw" );
static const oter_str_id oter_river_center( "river_center" );
static const oter_str_id oter_river_east( "river_east" );
static const oter_str_id oter_river_nw( "river_nw" );
static const oter_str_id oter_river_se( "river_se" );
static const oter_str_id oter_river_south( "river_south" );
static const oter_str_id oter_river_sw( "river_sw" );
static const oter_str_id oter_river_west( "river_west" );

static const ter_str_id ter_t_buffer_stop( "t_buffer_stop" );
static const ter_str_id ter_t_clay( "t_clay" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_railroad_rubble( "t_railroad_rubble" );
static const ter_str_id ter_t_railroad_tie( "t_railroad_tie" );
static const ter_str_id ter_t_railroad_tie_d( "t_railroad_tie_d" );
static const ter_str_id ter_t_railroad_track( "t_railroad_track" );
static const ter_str_id ter_t_railroad_track_d( "t_railroad_track_d" );
static const ter_str_id ter_t_railroad_track_on_tie( "t_railroad_track_on_tie" );
static const ter_str_id ter_t_rock( "t_rock" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const ter_str_id ter_t_sand( "t_sand" );
static const ter_str_id ter_t_swater_dp( "t_swater_dp" );
static const ter_str_id ter_t_swater_sh( "t_swater_sh" );
static const ter_str_id ter_t_swater_surf( "t_swater_surf" );
static const ter_str_id ter_t_water_dp( "t_water_dp" );
static const ter_str_id ter_t_water_moving_dp( "t_water_moving_dp" );
static const ter_str_id ter_t_water_moving_sh( "t_water_moving_sh" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );

static const vspawn_id VehicleSpawn_default_subway_deadend( "default_subway_deadend" );

building_gen_pointer get_mapgen_cfunction( const std::string &ident )
{
    static const std::map<std::string, building_gen_pointer> pointers = { {
            { "forest",           &mapgen_forest },
            { "river_curved_not", &mapgen_river_curved_not },
            { "river_straight",   &mapgen_river_straight },
            { "river_curved",     &mapgen_river_curved },
            { "subway_straight",    &mapgen_subway },
            { "subway_curved",      &mapgen_subway },
            // TODO: Add a dedicated dead-end function. For now it copies the straight section above.
            { "subway_end",         &mapgen_subway },
            { "subway_tee",         &mapgen_subway },
            { "subway_four_way",    &mapgen_subway },
            { "lake_shore", &mapgen_lake_shore },
            { "ocean_shore", &mapgen_ocean_shore },
            { "ravine_edge", &mapgen_ravine_edge },
        }
    };
    const auto iter = pointers.find( ident );
    return iter == pointers.end() ? nullptr : iter->second;
}

ter_str_id grass_or_dirt( const ccb::sim::WorldRuntime *world )
{
    if( ccb::sim::random::chance( world,  4 ) ) {
        return ter_t_grass;
    }
    return ter_t_dirt;
}

ter_str_id clay_or_sand( const ccb::sim::WorldRuntime *world )
{
    if( ccb::sim::random::chance( world,  16 ) ) {
        return ter_t_sand;
    }
    return ter_t_clay;
}

int terrain_type_to_nesw_array( oter_id terrain_type, std::array<bool, 4> &array )
{
    // count and mark which directions the road goes
    const oter_t &oter( *terrain_type );
    int num_dirs = 0;
    for( const om_direction::type dir : om_direction::all ) {
        num_dirs += ( array[static_cast<int>( dir )] = oter.has_connection( dir ) );
    }
    return num_dirs;
}

// perform dist counterclockwise rotations on a nesw or neswx array
template<typename T, size_t N>
static void nesw_array_rotate( std::array<T, N> &array, size_t dist )
{
    static_assert( N == 8 || N == 4, "Only arrays of size 4 and 8 are supported" );
    if( N == 4 ) {
        while( dist-- ) {
            T temp = array[0];
            array[0] = array[1];
            array[1] = array[2];
            array[2] = array[3];
            array[3] = temp;
        }
    } else {
        while( dist-- ) {
            // N E S W NE SE SW NW
            T temp = array[0];
            array[0] = array[4];
            array[4] = array[1];
            array[1] = array[5];
            array[5] = array[2];
            array[2] = array[6];
            array[6] = array[3];
            array[3] = array[7];
            array[7] = temp;
        }
    }
}

/////////////////////////////////////////////////////////////////////////////////////////////////
///// builtin terrain-specific mapgen functions.

namespace
{

void resolve_subway_rotation( int num_dirs, const std::array<bool, 4> &subway_nesw, int &rot,
                              bool &diag )
{
    rot = 0;
    diag = false;
    switch( num_dirs ) {
        case 4:
            // 4-way intersection
            break;
        case 3:
            // tee
            if( !subway_nesw[0] ) {
                rot = 2;
            } else if( !subway_nesw[1] ) {
                rot = 3;
            } else if( !subway_nesw[3] ) {
                rot = 1;
            }
            break;
        case 2:
            // straight or diagonal
            if( subway_nesw[1] && subway_nesw[3] ) {
                rot = 1;
            } else if( subway_nesw[1] && subway_nesw[2] ) {
                rot = 1;
                diag = true;
            } else if( subway_nesw[2] && subway_nesw[3] ) {
                rot = 2;
                diag = true;
            } else if( subway_nesw[3] && subway_nesw[0] ) {
                rot = 3;
                diag = true;
            } else if( subway_nesw[0] && subway_nesw[1] ) {
                diag = true;
            }
            break;
        case 1:
            // dead end
            if( subway_nesw[1] ) {
                rot = 1;
            } else if( subway_nesw[2] ) {
                rot = 2;
            } else if( subway_nesw[3] ) {
                rot = 3;
            }
            break;
    }
}

void place_subway_four_way( map *m )
{
    mapf::formatted_set_simple( m, point_bub_ms::zero,
                                "..^/D^^/D^....^D/^^D/^..\n"
                                ".^/DX^/DX......XD/^XD/^.\n"
                                "^/D^X/D^X......X^D/X^D/^\n"
                                "/D^^XD^.X......X.^DX^^D/\n"
                                "DXXDDXXXXXXXXXXXXXXDDXXD\n"
                                "^^/DX^^^X^^^^^^X^^^XD/^^\n"
                                "^/D^X^^^X^^^^^^X^^^X^D/^\n"
                                "/D^^X^^^X^^^^^^X^^^X^^D/\n"
                                "DXXXXXXXXXXXXXXXXXXXXXXD\n"
                                "^^^^X^^^X^^^^^^X^^^X^^^^\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "^^^^X^^^X^^^^^^X^^^X^^^^\n"
                                "DXXXXXXXXXXXXXXXXXXXXXXD\n"
                                "/D^^X^^^X^^^^^^X^^^X^^D/\n"
                                "^/D^X^^^X^^^^^^X^^^X^D/^\n"
                                "^^/DX^^^X^^^^^^X^^^XD/^^\n"
                                "DXXDDXXXXXXXXXXXXXXDDDDD\n"
                                "/D^^XD^.X......X.^DX^^D/\n"
                                "^/D^X/D^X......X^D/X^D/^\n"
                                ".^/DX^/DX......XD/^XD/^.\n"
                                "..^/D^^/D^....^D/^^D/^..",
                                mapf::ter_bind( ". # ^ / D X",
                                        ter_t_rock_floor,
                                        ter_t_rock,
                                        ter_t_railroad_rubble,
                                        ter_t_railroad_tie_d,
                                        ter_t_railroad_track_d,
                                        ter_t_railroad_track ),
                                mapf::furn_bind( ". # ^ / D X",
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID() ) );
}

void place_subway_tee( map *m )
{
    mapf::formatted_set_simple( m, point_bub_ms::zero,
                                "..^/D^^/D^...^/D^^/D^...\n"
                                ".^/D^^/D^...^/D^^/D^....\n"
                                "^/D^^/D^...^/D^^/D^.....\n"
                                "/D^^/D^^^^^/D^^/D^^^^^^^\n"
                                "DXXXDXXXXXXDXXXDXXXXXXXX\n"
                                "^^/D^^^^^^^^^/D^^^^^^^^^\n"
                                "^/D^^^^^^^^^/D^^^^^^^^^^\n"
                                "/D^^^^^^^^^/D^^^^^^^^^^^\n"
                                "DXXXXXXDXXXDXXXXXXXXXXXX\n"
                                "^^^^^/D^^/D^^^^^^^^^^^^^\n"
                                "...^/D^^/D^.............\n"
                                "..^/D^^/D^..............\n"
                                ".^/D^^/D^...............\n"
                                "^/D^^/D^................\n"
                                "/D^^/D^^^^|^^|^^|^^|^^|^\n"
                                "DXXXDXXXXXxXXxXXxXXxXXxX\n"
                                "^^/D^^^^^^|^^|^^|^^|^^|^\n"
                                "^/D^^^^^^^|^^|^^|^^|^^|^\n"
                                "/D^^^^^^^^|^^|^^|^^|^^|^\n"
                                "DXXXXXXXXXxXXxXXxXXxXXxX\n"
                                "^^^^^^^^^^|^^|^^|^^|^^|^\n"
                                "........................\n"
                                "........................\n"
                                "........................",
                                mapf::ter_bind( ". # ^ | X x / D",
                                        ter_t_rock_floor,
                                        ter_t_rock,
                                        ter_t_railroad_rubble,
                                        ter_t_railroad_tie,
                                        ter_t_railroad_track,
                                        ter_t_railroad_track_on_tie,
                                        ter_t_railroad_tie_d,
                                        ter_t_railroad_track_d ),
                                mapf::furn_bind( ". # ^ | X x / D",
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID() ) );
}

void place_subway_two_way( map *m, bool diag )
{
    if( diag ) {
        mapf::formatted_set_simple( m, point_bub_ms::zero,
                                    "...^DD^^DD^...^DD^^DD^..\n"
                                    "....^DD^^DD^...^DD^^DD^.\n"
                                    ".....^DD^^DD^...^DD^^DD^\n"
                                    "......^DD^^DD^...^DD^^DD\n"
                                    ".......^DD^^DD^...^DD^^D\n"
                                    "#.......^DD^^DD^...^DD^^\n"
                                    "##.......^DD^^DD^...^DD^\n"
                                    "###.......^DD^^DD^...^DD\n"
                                    "####.......^DD^^DD^...^D\n"
                                    "#####.......^DD^^DD^...^\n"
                                    "######.......^DD^^DD^...\n"
                                    "#######.......^DD^^DD^..\n"
                                    "########.......^DD^^DD^.\n"
                                    "#########.......^DD^^DD^\n"
                                    "##########.......^DD^^DD\n"
                                    "###########.......^DD^^D\n"
                                    "############.......^DD^^\n"
                                    "#############.......^DD^\n"
                                    "##############.......^DD\n"
                                    "###############.......^D\n"
                                    "################.......^\n"
                                    "#################.......\n"
                                    "##################......\n"
                                    "###################.....",
                                    mapf::ter_bind( ". # ^ D",
                                            ter_t_rock_floor,
                                            ter_t_rock,
                                            ter_t_railroad_rubble,
                                            ter_t_railroad_track_d ),
                                    mapf::furn_bind( ". # ^ D",
                                            furn_str_id::NULL_ID(),
                                            furn_str_id::NULL_ID(),
                                            furn_str_id::NULL_ID(),
                                            furn_str_id::NULL_ID() ) );
    } else {
        mapf::formatted_set_simple( m, point_bub_ms::zero,
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...-x---x-....-x---x-...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...-x---x-....-x---x-...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...-x---x-....-x---x-...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...-x---x-....-x---x-...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...-x---x-....-x---x-...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...-x---x-....-x---x-...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...-x---x-....-x---x-...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...^X^^^X^....^X^^^X^...\n"
                                    "...-x---x-....-x---x-...\n"
                                    "...^X^^^X^....^X^^^X^...",
                                    mapf::ter_bind( ". # ^ - X x",
                                            ter_t_rock_floor,
                                            ter_t_rock,
                                            ter_t_railroad_rubble,
                                            ter_t_railroad_tie,
                                            ter_t_railroad_track,
                                            ter_t_railroad_track_on_tie ),
                                    mapf::furn_bind( ". # ^ - X x",
                                            furn_str_id::NULL_ID(),
                                            furn_str_id::NULL_ID(),
                                            furn_str_id::NULL_ID(),
                                            furn_str_id::NULL_ID(),
                                            furn_str_id::NULL_ID(),
                                            furn_str_id::NULL_ID() ) );
    }
}

void place_subway_deadend( map *m )
{
    mapf::formatted_set_simple( m, point_bub_ms::zero,
                                "...^X^^^X^..../D^^/D^...\n"
                                "...-x---x-.../DX^/DX^...\n"
                                "...^X^^^X^../D^X/D^X^...\n"
                                "...^X^^^X^./D.^XD^^X^...\n"
                                "...^X^^^X^/D../D^^^X^...\n"
                                "...^X^^^X/D../DX^^^X^...\n"
                                "...^X^^^XD../D^X^^^X^...\n"
                                "...^X^^/D^./D.-x---x-...\n"
                                "...^X^/DX^/D..^X^^^X^...\n"
                                "...^X/D^X/D...^X^^^X^...\n"
                                "...^XD^^XD....-x---x-...\n"
                                "...^D^^^D^....^X^^^X^...\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "...-x---x-....-x---x-...\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "...-x---x-....-x---x-...\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "...^X^^^X^....^X^^^X^...\n"
                                "...^S^^^S^....^S^^^S^...\n"
                                "...^^^^^^^....^^^^^^^...\n"
                                "#......................#\n"
                                "##....................##\n"
                                "########################",
                                mapf::ter_bind( ". # S ^ - / D X x",
                                        ter_t_rock_floor,
                                        ter_t_rock,
                                        ter_t_buffer_stop,
                                        ter_t_railroad_rubble,
                                        ter_t_railroad_tie,
                                        ter_t_railroad_tie_d,
                                        ter_t_railroad_track_d,
                                        ter_t_railroad_track,
                                        ter_t_railroad_track_on_tie ),
                                mapf::furn_bind( ". # S ^ - / D X x",
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID(),
                                        furn_str_id::NULL_ID() ) );
    VehicleSpawn::apply( VehicleSpawn_default_subway_deadend, *m, "subway" );
}

} // namespace

void mapgen_subway( mapgendata &dat )
{
    map *const m = &dat.m;
    // start by filling the whole map with grass/dirt/etc
    dat.fill_groundcover();

    // which of the cardinal directions get subway?
    std::array<bool, 4> subway_nesw = {};
    int num_dirs = terrain_type_to_nesw_array( dat.terrain_type(), subway_nesw );

    // N E S W
    for( int dir = 0; dir < 4; dir++ ) {
        if( dat.t_nesw[dir]->has_flag( oter_flags::subway_connection ) && !subway_nesw[dir] ) {
            num_dirs++;
            subway_nesw[dir] = true;
        }
    }

    // which way should our subway curve, based on neighbor subway?
    std::array<int, 4> curvedir_nesw = {};
    // N E S W
    for( int dir = 0; dir < 4; dir++ ) {
        if( !subway_nesw[dir] ) {
            continue;
        }
        if( dat.t_nesw[dir]->get_type_id().str() != "subway" &&
            !dat.t_nesw[dir]->has_flag( oter_flags::subway_connection ) ) {
            continue;
        }
        std::array<bool, 4> n_subway_nesw = {};
        int n_num_dirs = terrain_type_to_nesw_array( dat.t_nesw[dir], n_subway_nesw );
        for( int ndir = 0; ndir < 4; ndir++ ) {
            if( dat.t_nesw[ndir]->has_flag( oter_flags::subway_connection ) && !n_subway_nesw[ndir] ) {
                n_num_dirs++;
                n_subway_nesw[ndir] = true;
            }
        }
        if( n_num_dirs == 2 && n_subway_nesw[( dir + 2 ) % 4] ) {
            if( n_subway_nesw[( dir - 1 + 4 ) % 4] ) {
                curvedir_nesw[dir]--;
            }
            if( n_subway_nesw[( dir + 1 ) % 4] ) {
                curvedir_nesw[dir]++;
            }
        }
    }

    int rot = 0;
    bool diag = false;
    resolve_subway_rotation( num_dirs, subway_nesw, rot, diag );

    // Rotate the map backwards so things can be placed in their 'normal' orientation.
    ccb::domains::maps::rotate( *( m ), 4 - rot );
    nesw_array_rotate( subway_nesw, rot );
    nesw_array_rotate( curvedir_nesw, rot );

    switch( num_dirs ) {
        case 4:
            place_subway_four_way( m );
            break;
        case 3:
            place_subway_tee( m );
            break;
        case 2:
            place_subway_two_way( m, diag );
            break;
        case 1:
            place_subway_deadend( m );
            break;
    }

    // finally, unrotate the map back to its normal orientation, resulting in the new addition being rotated.
    ccb::domains::maps::rotate( *( m ), rot );
}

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

void mremove_trap( map *m, const tripoint_bub_ms &p, trap_id type )
{
    const trap_id trap_at_loc = m->maptile_at( p ).get_trap().id();
    if( type == tr_null || trap_at_loc == type ) {
        m->remove_trap( p );
    }
}

void mtrap_set( map *m, const tripoint_bub_ms &p, trap_id type, bool avoid_creatures )
{
    if( avoid_creatures ) {
        ccb::sim::WorldRuntime *const wr = m->world();
        Creature *c = ( wr != nullptr && wr->creatures() != nullptr ) ?
                      wr->creatures()->creature_at( m->get_abs( p ), true ) : nullptr;
        if( c ) {
            return;
        }
    }
    m->trap_set( p, type );
}

void mtrap_set( tinymap *m, const point_omt_ms &p, trap_id type, bool avoid_creatures )
{
    if( avoid_creatures ) {
        ccb::sim::WorldRuntime *const wr = m->world();
        Creature *c = ( wr != nullptr && wr->creatures() != nullptr ) ?
                      wr->creatures()->creature_at(
                          m->get_abs( tripoint_omt_ms( p, m->get_abs_sub().z() ) ), true ) : nullptr;
        if( c ) {
            return;
        }
    }
    tripoint_omt_ms actual_location( point_omt_ms( p ), m->get_abs_sub().z() );
    m->trap_set( actual_location, type );
}

void madd_field( map *m, const point_bub_ms &p, field_type_id type, int intensity )
{
    tripoint_bub_ms actual_location( p, m->get_abs_sub().z() );
    m->add_field( actual_location, type, intensity, 0_turns );
}

void mremove_fields( map *m, const tripoint_bub_ms &p )
{
    m->clear_fields( p );
}

void resolve_regional_terrain_and_furniture( const mapgendata &dat, int z_offset /*= 0*/ )
{
    if( dat.region.id.is_valid() ) {
        const region_settings_terrain_furniture &settings_terfurn =
            dat.region.get_settings_terrain_furniture();
        for( const tripoint_bub_ms &p : dat.m.points_on_zlevel( dat.m.get_abs_sub().z() + z_offset ) ) {
            const ter_id &tid_before = dat.m.ter( p );
            if( !tid_before.id().is_null() && tid_before->has_flag( ter_furn_flag::TFLAG_REGION_PSEUDO ) ) {
                const ter_id &tid_after = settings_terfurn.resolve( tid_before, dat.m.world() );
                if( tid_after != tid_before ) {
                    dat.m.ter_set( p, tid_after );
                }
            }
            const furn_id &fid_before = dat.m.furn( p );
            if( !fid_before.id().is_null() && fid_before->has_flag( ter_furn_flag::TFLAG_REGION_PSEUDO ) ) {
                const furn_id &fid_after = settings_terfurn.resolve( fid_before, dat.m.world() );
                if( fid_after != fid_before ) {
                    dat.m.furn_set( p, fid_after );
                }
            }
        }
    }
}
