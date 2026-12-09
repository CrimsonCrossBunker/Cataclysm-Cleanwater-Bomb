#include "map_internal.h"
#include "domains/character/player_session_state.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"
#include <algorithm>
#include <array>
#include <string_view>

namespace
{
const std::string broken_reinforced_door_flag( "BARRICADABLE_DOOR_REINFORCED_DAMAGED" );
constexpr std::array<std::string_view, 7> thin_ground_ids = {{
        "t_sewage_pipe", "t_nl_sewage_pipe", "t_nl_sewage_pipe_border",
        "t_LIXA_tube", "t_LIXA_unfolded_tube", "t_LIXA_unfolded_tube_broken",
        "t_gutter"
    }
};
constexpr std::array<std::string_view, 4> thin_roof_ids = {{
        "t_gutter_drop", "t_gutter_downspout",
        "t_vitrified_gutter_drop", "t_vitrified_downspout"
    }
};
constexpr std::array<std::string_view, 2> upright_equipment_ids = {{
        "t_monkey_bars", "t_slide"
    }
};
} // namespace

bool map::has_wall_surface( const tripoint_bub_ms &p ) const
{
    const ter_id id = ter( p );
    if( !id ) {
        return false;
    }
    const ter_t &t = id.obj();
    if( t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
        t.has_flag( "TREE" ) || t.has_flag( "SHRUB" ) ) {
        return false;
    }
    const auto door_or_window = [&t] {
        return t.has_flag( ter_furn_flag::TFLAG_DOOR ) ||
               t.has_flag( ter_furn_flag::TFLAG_WINDOW ) || !t.open.is_null() ||
               t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR ) ||
               t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_DAMAGED ) ||
               t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_REINFORCED ) ||
               ( t.has_flag( ter_furn_flag::TFLAG_LOCKED ) &&
                 !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ) ||
               t.has_flag( broken_reinforced_door_flag );
    };
    const int wall_group = get_connect_group( "WALL" ).index;
    const bool joins_wall_line = t.connect_to_groups.test( wall_group );
    const bool wall_opening = !t.has_flag( ter_furn_flag::TFLAG_WINDOW ) &&
                              !t.has_flag( ter_furn_flag::TFLAG_DOOR ) &&
                              t.movecost > 0 &&
                              !t.has_flag( ter_furn_flag::TFLAG_WALL ) &&
                              !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) &&
                              joins_wall_line &&
                              ( !t.close.is_null() ||
                                ( t.has_flag( ter_furn_flag::TFLAG_FLAT ) &&
                                  t.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) ) );
    if( door_or_window() || wall_opening ) {
        return true;
    }
    const std::string_view terrain_id( t.id.str() );
    if( t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ) {
        const bool flat = std::find( thin_ground_ids.begin(), thin_ground_ids.end(),
                                     terrain_id ) != thin_ground_ids.end() ||
                          ( p.z() > 0 && std::find( thin_roof_ids.begin(), thin_roof_ids.end(),
                                  terrain_id ) != thin_roof_ids.end() );
        return !flat;
    }
    return std::find( upright_equipment_ids.begin(), upright_equipment_ids.end(),
                      terrain_id ) == upright_equipment_ids.end() && t.movecost == 0;
}


uint8_t ccb::domains::maps::get_known_connections( const map &map_self, const tripoint_bub_ms &p,
                                    const std::bitset<NUM_TERCONN> &connect_group,
                                    const std::map<tripoint_bub_ms, ter_id> &override,
                                    const bool include_wall_surfaces )
{
    if( connect_group.none() ) {
        return 0;
    }

    const level_cache &ch = map_self.access_cache( p.z() );
    uint8_t val = 0;
    std::function<bool( const tripoint_bub_ms & )> is_memorized;
    Character *const player_character = map_self.world() != nullptr ?
                                          map_self.world()->primary_avatar() : nullptr;
#ifdef TILES
    if( use_tiles ) {
        is_memorized =
        [&]( const tripoint_bub_ms & q ) {
            return player_character != nullptr &&
                   !ccb::domains::character::get_memorized_tile(
                       *player_character, map_self.get_abs( q ) ).get_ter_id().empty();
        };
    } else {
#endif
        is_memorized =
        [&]( const tripoint_bub_ms & q ) {
            return player_character != nullptr &&
                   ccb::domains::character::get_memorized_tile(
                       *player_character, map_self.get_abs( q ) ).symbol != 0;
        };
#ifdef TILES
    }
#endif

    const bool overridden = override.find( p ) != override.end();
    const bool is_transparent = ch.transparency_cache[p.x()][p.y()] > LIGHT_TRANSPARENCY_SOLID;

    // populate connection information
    for( int i = 0; i < 4; ++i ) {
        tripoint_bub_ms neighbour = p + offsets[i];
        if( !map_self.inbounds( neighbour ) ) {
            continue;
        }
        const auto neighbour_override = override.find( neighbour );
        const bool neighbour_overridden = neighbour_override != override.end();
        // if there's some non-memory terrain to show at the neighboring tile
        const bool may_connect = neighbour_overridden ||
                                 ccb::domains::maps::get_visibility( map_self,  ch.visibility_cache[neighbour.x()][neighbour.y()],
                                     map_self.get_visibility_variables_cache() ) == visibility_type::CLEAR ||
                                 ( include_wall_surfaces &&
                                   ch.floor_blocked_seen_cache[neighbour.x()][neighbour.y()] > 0.0f &&
                                   map_self.has_wall_surface( neighbour ) ) ||
                                 // or if an actual center tile is transparent or next to a memorized tile
                                 ( !overridden && ( is_transparent || is_memorized( neighbour ) ) );
        if( may_connect ) {
            const ter_t &neighbour_terrain = neighbour_overridden ?
                                             neighbour_override->second.obj() : map_self.ter( neighbour ).obj();
            if( neighbour_terrain.in_connect_groups( connect_group ) ) {
                val += 1 << i;
            }
        }
    }

    return val;
}


uint8_t ccb::domains::maps::get_known_rotates_to( const map &map_self,  const tripoint_bub_ms &p,
                                   const std::bitset<NUM_TERCONN> &rotate_to_group,
                                   const std::map<tripoint_bub_ms, ter_id> &override )
{
    if( rotate_to_group.none() ) {
        return CHAR_MAX;
    }

    uint8_t val = 0;

    // populate connection information
    for( int i = 0; i < 4; ++i ) {
        tripoint_bub_ms neighbour = p + offsets[i];
        if( !map_self.inbounds( neighbour ) ) {
            continue;
        }
        const auto neighbour_override = override.find( neighbour );
        const bool neighbour_overridden = neighbour_override != override.end();

        const ter_t &neighbour_terrain = neighbour_overridden ?
                                         neighbour_override->second.obj() : map_self.ter( neighbour ).obj();
        if( neighbour_terrain.in_connect_groups( rotate_to_group ) ) {
            val += 1 << i;
        }
    }

    return val;
}


uint8_t ccb::domains::maps::get_known_connections_f( const map &map_self,  const tripoint_bub_ms &p,
                                      const std::bitset<NUM_TERCONN> &connect_group,
                                      const std::map<tripoint_bub_ms, furn_id> &override )
{
    if( connect_group.none() ) {
        return 0;
    }

    const level_cache &ch = map_self.access_cache( p.z() );
    uint8_t val = 0;
    std::function<bool( const tripoint_bub_ms & )> is_memorized;
    Character *const player_character = map_self.world() != nullptr ?
                                          map_self.world()->primary_avatar() : nullptr;
#ifdef TILES
    if( use_tiles ) {
        is_memorized = [&]( const tripoint_bub_ms & q ) {
            return player_character != nullptr &&
                   !ccb::domains::character::get_memorized_tile(
                       *player_character, map_self.get_abs( q ) ).get_dec_id().empty();
        };
    } else {
#endif
        is_memorized = [&]( const tripoint_bub_ms & q ) {
            return player_character != nullptr &&
                   ccb::domains::character::get_memorized_tile(
                       *player_character, map_self.get_abs( q ) ).symbol != 0;
        };
#ifdef TILES
    }
#endif

    const bool overridden = override.find( p ) != override.end();
    const bool is_transparent = ch.transparency_cache[p.x()][p.y()] > LIGHT_TRANSPARENCY_SOLID;

    // populate connection information
    for( int i = 0; i < 4; ++i ) {
        tripoint_bub_ms pt = p + offsets[i];
        if( !map_self.inbounds( pt ) ) {
            continue;
        }
        const auto neighbour_override = override.find( pt );
        const bool neighbour_overridden = neighbour_override != override.end();
        // if there's some non-memory terrain to show at the neighboring tile
        const bool may_connect = neighbour_overridden ||
                                 ccb::domains::maps::get_visibility( map_self,  ch.visibility_cache[pt.x()][pt.y()],
                                     map_self.get_visibility_variables_cache() ) ==
                                 visibility_type::CLEAR ||
                                 // or if an actual center tile is transparent or
                                 // next to a memorized tile
                                 ( !overridden && ( is_transparent || is_memorized( pt ) ) );
        if( may_connect ) {
            const furn_t &neighbour_furn = neighbour_overridden ?
                                           neighbour_override->second.obj() : map_self.furn( pt ).obj();
            if( neighbour_furn.in_connect_groups( connect_group ) ) {
                val += 1 << i;
            }
        }
    }

    return val;
}


uint8_t ccb::domains::maps::get_known_rotates_to_f( const map &map_self,  const tripoint_bub_ms &p,
                                     const std::bitset<NUM_TERCONN> &rotate_to_group,
                                     const std::map<tripoint_bub_ms, ter_id> &override,
                                     const std::map<tripoint_bub_ms, furn_id> &override_f )
{
    if( rotate_to_group.none() ) {
        return CHAR_MAX;
    }

    uint8_t val = 0;

    // populate connection information
    for( int i = 0; i < 4; ++i ) {
        tripoint_bub_ms pt = p + offsets[i];
        if( !map_self.inbounds( pt ) ) {
            continue;
        }
        const auto neighbour_override = override.find( pt );
        const bool neighbour_overridden = neighbour_override != override.end();

        const auto neighbour_override_f = override_f.find( pt );
        const bool neighbour_overridden_f = neighbour_override_f != override_f.end();

        const ter_t &neighbour = neighbour_overridden ?
                                 neighbour_override->second.obj() : map_self.ter( pt ).obj();

        const furn_t &neighbour_f = neighbour_overridden_f ?
                                    neighbour_override_f->second.obj() : map_self.furn( pt ).obj();

        if( neighbour.in_connect_groups( rotate_to_group ) ||
            neighbour_f.in_connect_groups( rotate_to_group ) ) {
            val += 1 << i;
        }
    }

    return val;
}


// ---------------------------------------------------------------------------
// Sim-side tile orientation helpers — Stage 1 of sim/render decoupling.
// Verbatim logic extracted from cata_tiles.cpp.  The three map-querying
// functions (get_connect_values, get_furn_connect_values,
// get_terrain_orientation) call get_map() just as the cata_tiles originals
// did; static members have no implicit this, so get_map() is the right call.
// The four pure-math helpers (get_rotation_and_subtile + 3 rotation helpers)
// have no map dependency and could live anywhere — they are map:: members
// only to give them a natural home without a new header.
// ---------------------------------------------------------------------------

void ccb::domains::maps::get_rotation_and_subtile(  const char val, const char rot_to, int &rotation,
                                    int &subtile )
{
    const bool no_rotation = rot_to == CHAR_MAX;
    switch( val ) {
        case 0:
            subtile = unconnected;
            if( no_rotation ) {
                rotation = 0;
                break;
            }
            rotation = ccb::domains::maps::get_rotation_unconnected( rot_to );
            break;
        case 15:
            subtile = center;
            rotation = 0;
            break;
        case 8:
            subtile = end_piece;
            if( no_rotation ) {
                rotation = 2;
                break;
            }
            rotation = 2 + 4 * ccb::domains::maps::get_rotation_edge_ns( rot_to );
            break;
        case 4:
            subtile = end_piece;
            if( no_rotation ) {
                rotation = 1;
                break;
            }
            rotation = 1 + 4 * ccb::domains::maps::get_rotation_edge_ew( rot_to );
            break;
        case 2:
            subtile = end_piece;
            if( no_rotation ) {
                rotation = 3;
                break;
            }
            rotation = 3 + 4 * ccb::domains::maps::get_rotation_edge_ew( rot_to );
            break;
        case 1:
            subtile = end_piece;
            if( no_rotation ) {
                rotation = 0;
                break;
            }
            rotation = 4 * ccb::domains::maps::get_rotation_edge_ns( rot_to );
            break;
        case 9:
            subtile = edge;
            if( no_rotation ) {
                rotation = 0;
                break;
            }
            rotation = 2 * ccb::domains::maps::get_rotation_edge_ns( rot_to );
            break;
        case 6:
            subtile = edge;
            if( no_rotation ) {
                rotation = 1;
                break;
            }
            rotation = 1 + 2 * ccb::domains::maps::get_rotation_edge_ew( rot_to );
            break;
        case 12:
            subtile = corner;
            rotation = 2;
            break;
        case 10:
            subtile = corner;
            rotation = 3;
            break;
        case 3:
            subtile = corner;
            rotation = 0;
            break;
        case 5:
            subtile = corner;
            rotation = 1;
            break;
        case 14:
            subtile = t_connection;
            rotation = 2;
            break;
        case 11:
            subtile = t_connection;
            rotation = 3;
            break;
        case 7:
            subtile = t_connection;
            rotation = 0;
            break;
        case 13:
            subtile = t_connection;
            rotation = 1;
            break;
    }
}


int ccb::domains::maps::get_rotation_edge_ns(  const char rot_to )
{
    if( ( rot_to & static_cast<int>( NEIGHBOUR::EAST ) ) == static_cast<int>( NEIGHBOUR::EAST ) ) {
        if( ( rot_to & static_cast<int>( NEIGHBOUR::WEST ) ) == static_cast<int>( NEIGHBOUR::WEST ) ) {
            return 2;
        } else {
            return 1;
        }
    } else {
        if( ( rot_to & static_cast<int>( NEIGHBOUR::WEST ) ) == static_cast<int>( NEIGHBOUR::WEST ) ) {
            return 0;
        } else {
            return 3;
        }
    }
}


int ccb::domains::maps::get_rotation_edge_ew(  const char rot_to )
{
    if( ( rot_to & static_cast<int>( NEIGHBOUR::NORTH ) ) == static_cast<int>( NEIGHBOUR::NORTH ) ) {
        if( ( rot_to & static_cast<int>( NEIGHBOUR::SOUTH ) ) == static_cast<int>( NEIGHBOUR::SOUTH ) ) {
            return 2;
        } else {
            return 1;
        }
    } else {
        if( ( rot_to & static_cast<int>( NEIGHBOUR::SOUTH ) ) == static_cast<int>( NEIGHBOUR::SOUTH ) ) {
            return 0;
        } else {
            return 3;
        }
    }
}


int ccb::domains::maps::get_rotation_unconnected(  const char rot_to )
{
    int rotation = 0;
    switch( rot_to ) {
        case 0:
            rotation = 15;
            break;
        case 15:
            rotation = 12;
            break;
        case static_cast<int>( NEIGHBOUR::NORTH ):
            rotation = 2;
            break;
        case static_cast<int>( NEIGHBOUR::EAST ):
            rotation = 1;
            break;
        case static_cast<int>( NEIGHBOUR::SOUTH ):
            rotation = 0;
            break;
        case static_cast<int>( NEIGHBOUR::WEST ):
            rotation = 3;
            break;
        case 10:
            rotation = 6;
            break;
        case 3:
            rotation = 5;
            break;
        case 5:
            rotation = 4;
            break;
        case 12:
            rotation = 7;
            break;
        case 14:
            rotation = 10;
            break;
        case 11:
            rotation = 9;
            break;
        case 7:
            rotation = 8;
            break;
        case 13:
            rotation = 11;
            break;
        case 9:
            rotation = 14;
            break;
        case 6:
            rotation = 13;
            break;
    }
    return rotation;
}


void ccb::domains::maps::get_connect_values( const map &here, const tripoint_bub_ms &p, int &subtile,
        int &rotation,
        const std::bitset<NUM_TERCONN> &connect_group,
        const std::bitset<NUM_TERCONN> &rotate_to_group,
        const std::map<tripoint_bub_ms, ter_id> &ter_override,
        const bool include_wall_surfaces )
{
    uint8_t connections = ccb::domains::maps::get_known_connections(
                              here, p, connect_group, ter_override, include_wall_surfaces );
    uint8_t rotation_targets = ccb::domains::maps::get_known_rotates_to( here,  p, rotate_to_group, ter_override );
    ccb::domains::maps::get_rotation_and_subtile( connections, rotation_targets, rotation, subtile );
}


void ccb::domains::maps::get_furn_connect_values( const map &here, const tripoint_bub_ms &p, int &subtile,
        int &rotation,
        const std::bitset<NUM_TERCONN> &connect_group,
        const std::bitset<NUM_TERCONN> &rotate_to_group,
        const std::map<tripoint_bub_ms, furn_id> &furn_override )
{
    uint8_t connections = ccb::domains::maps::get_known_connections_f( here,  p, connect_group, furn_override );
    uint8_t rotation_targets = ccb::domains::maps::get_known_rotates_to_f( here,  p, rotate_to_group, {}, {} );
    ccb::domains::maps::get_rotation_and_subtile( connections, rotation_targets, rotation, subtile );
}


void ccb::domains::maps::get_terrain_orientation( const map &here, const tripoint_bub_ms &p, int &rota,
        int &subtile,
        const std::map<tripoint_bub_ms, ter_id> &ter_override,
        const std::array<bool, 5> &invisible,
        const std::bitset<NUM_TERCONN> &rotate_group )
{
    const bool overridden = ter_override.find( p ) != ter_override.end();
    const auto ter = [&]( const tripoint_bub_ms & q, const bool invis ) -> ter_str_id {
        const auto override_it = ter_override.find( q );
        return override_it != ter_override.end() ? override_it->second.id() :
                                          ( !overridden || !invis ) ? here.ter( q ).id() : ter_str_id::NULL_ID();
    };

    const ter_id &tid = ter( p, invisible[0] );
    if( tid == ter_str_id::NULL_ID() ) {
        subtile = 0;
        rota = 0;
        return;
    }

    const std::array<ter_id, 4> neighborhood = {
        ter( p + point::south, invisible[1] ),
        ter( p + point::east,  invisible[2] ),
        ter( p + point::west,  invisible[3] ),
        ter( p + point::north, invisible[4] )
    };

    char val = 0;
    for( int i = 0; i < 4; ++i ) {
        if( neighborhood[i] == tid ) {
            val += 1 << i;
        }
    }

    uint8_t rotation_targets = ccb::domains::maps::get_known_rotates_to( here,  p, rotate_group, {} );
    ccb::domains::maps::get_rotation_and_subtile( val, rotation_targets, rota, subtile );
}


void ccb::domains::maps::get_tile_values(  const int t, const std::array<int, 4> &tn, int &subtile,
                           int &rotation, const char rotation_targets )
{
    std::array<bool, 4> connects;
    char val = 0;
    for( int i = 0; i < 4; ++i ) {
        connects[i] = ( tn[i] == t );
        if( connects[i] ) {
            val += 1 << i;
        }
    }
    ccb::domains::maps::get_rotation_and_subtile( val, rotation_targets, rotation, subtile );
}


void ccb::domains::maps::get_tile_values_with_ter(
    const map &here,
    const tripoint_bub_ms &p, const int t, const std::array<int, 4> &tn, int &subtile, int &rotation,
    const std::bitset<NUM_TERCONN> &rotate_to_group )
{
    uint8_t rotation_targets = ccb::domains::maps::get_known_rotates_to_f( here,  p, rotate_to_group, {} );
    //check if furniture should connect to itself
    if( here.has_flag( ter_furn_flag::TFLAG_NO_SELF_CONNECT, p ) ||
        here.has_flag( ter_furn_flag::TFLAG_ALIGN_WORKBENCH, p ) ) {
        //if we don't ever connect to ourself just return unconnected to be used further
        ccb::domains::maps::get_rotation_and_subtile( 0, rotation_targets, rotation, subtile );
    } else {
        //if we do connect to ourself (tables, counters etc.) calculate based on neighbours
        ccb::domains::maps::get_tile_values( t, tn, subtile, rotation, rotation_targets );
    }
    // calculate rotation for unconnected tiles based on surrounding walls
    // if not any rotates_to neighbours
    if( subtile == unconnected && ( rotation_targets == 0 || rotation_targets == CHAR_MAX ) ) {
        int val = 0;
        bool use_furniture = false;

        if( here.has_flag( ter_furn_flag::TFLAG_ALIGN_WORKBENCH, p ) ) {
            for( int i = 0; i < 4; ++i ) {
                // align to furniture that has the workbench quality
                const tripoint_bub_ms &pt = p + four_adjacent_offsets[i];
                if( here.has_furn( pt ) && here.furn( pt ).obj().workbench ) {
                    val += 1 << i;
                    use_furniture = true;
                }
            }
        }
        // if still unaligned, try aligning to walls
        if( val == 0 ) {
            for( int i = 0; i < 4; ++i ) {
                const tripoint_bub_ms &pt = p + four_adjacent_offsets[i];
                if( here.has_flag( ter_furn_flag::TFLAG_WALL, pt ) ||
                    here.has_flag( ter_furn_flag::TFLAG_WINDOW, pt ) ||
                    here.has_flag( ter_furn_flag::TFLAG_DOOR, pt ) ) {
                    val += 1 << i;
                }
            }
        }

        switch( val ) {
            case 4:    // south wall
            case 14:   // north opening T
                rotation = 2;
                break;
            case 2:    // east wall
            case 6:    // southeast corner
            case 5:    // E/W corridor
            case 7:    // east opening T
                rotation = 1;
                break;
            case 8:    // west wall
            case 12:   // southwest corner
            case 13:   // west opening T
                rotation = 3;
                break;
            case 0:    // no walls
            case 1:    // north wall
            case 3:    // northeast corner
            case 9:    // northwest corner
            case 10:   // N/S corridor
            case 11:   // south opening T
            case 15:   // surrounded
            default:   // just in case
                rotation = rotate_to_group.none() ? 0 : 15;
                break;
        }

        //
        if( use_furniture ) {
            rotation = ( rotation + 2 ) % 4;
        }
    }
}


int ccb::domains::maps::determine_wall_corner( const map &map_self,  const tripoint_bub_ms &p )
{
    const std::bitset<NUM_TERCONN> &test_connect_group = map_self.ter( p ).obj().connect_to_groups;
    uint8_t connections = ccb::domains::maps::get_known_connections( map_self,  p, test_connect_group );
    // The bits in connections are SEWN, whereas the characters in LINE_
    // constants are NESW, so we want values in 8 | 2 | 1 | 4 order.
    switch( connections ) {
        case 8 | 2 | 1 | 4:
            return LINE_XXXX;
        case 0 | 2 | 1 | 4:
            return LINE_OXXX;

        case 8 | 0 | 1 | 4:
            return LINE_XOXX;
        case 0 | 0 | 1 | 4: // NOLINT(misc-redundant-expression)
            return LINE_OOXX;

        case 8 | 2 | 0 | 4:
            return LINE_XXOX;
        case 0 | 2 | 0 | 4: // NOLINT(misc-redundant-expression)
            return LINE_OXOX;
        case 8 | 0 | 0 | 4: // NOLINT(misc-redundant-expression)
            return LINE_XOOX;
        case 0 | 0 | 0 | 4: // NOLINT(misc-redundant-expression)
            return LINE_OXOX; // LINE_OOOX would be better

        case 8 | 2 | 1 | 0:
            return LINE_XXXO;
        case 0 | 2 | 1 | 0: // NOLINT(misc-redundant-expression)
            return LINE_OXXO;
        case 8 | 0 | 1 | 0: // NOLINT(bugprone-branch-clone,misc-redundant-expression)
            return LINE_XOXO;
        case 0 | 0 | 1 | 0: // NOLINT(misc-redundant-expression)
            return LINE_XOXO; // LINE_OOXO would be better
        case 8 | 2 | 0 | 0: // NOLINT(misc-redundant-expression)
            return LINE_XXOO;
        case 0 | 2 | 0 | 0: // NOLINT(misc-redundant-expression)
            return LINE_OXOX; // LINE_OXOO would be better
        case 8 | 0 | 0 | 0: // NOLINT(misc-redundant-expression)
            return LINE_XOXO; // LINE_XOOO would be better

        case 0 | 0 | 0 | 0: // NOLINT(misc-redundant-expression)
            return map_self.ter( p ).obj().symbol( calendar::now(
                    map_self.world() ), map_self.world() ); // technically just a column

        default:
            // cata_assert( false );
            // this shall not happen
            return '?';
    }
}

