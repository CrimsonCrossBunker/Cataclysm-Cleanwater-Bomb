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

static const ter_str_id ter_t_buffer_stop( "t_buffer_stop" );
static const ter_str_id ter_t_clay( "t_clay" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_railroad_rubble( "t_railroad_rubble" );
static const ter_str_id ter_t_railroad_tie( "t_railroad_tie" );
static const ter_str_id ter_t_railroad_tie_d( "t_railroad_tie_d" );
static const ter_str_id ter_t_railroad_track( "t_railroad_track" );
static const ter_str_id ter_t_railroad_track_d( "t_railroad_track_d" );
static const ter_str_id ter_t_railroad_track_on_tie( "t_railroad_track_on_tie" );
static const ter_str_id ter_t_rock( "t_rock" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const ter_str_id ter_t_sand( "t_sand" );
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
