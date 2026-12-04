#include "gates.h"

#include <type_id.h>
#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "activity_actor_definitions.h"
#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "enums.h"
#include "flexbuffer_json.h"
#include "game.h" // TODO: This is a circular dependency
#include "generic_factory.h"
#include "iexamine.h"
#include "item.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_content.h"
#include "map.h"
#include "mapdata.h"
#include "messages.h"
#include "monster.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "sounds.h"
#include "translation.h"
#include "translations.h"
#include "units.h"
#include "vehicle.h"
#include "viewer.h"
#include "vpart_position.h"

static const fault_id fault_broken_window( "fault_broken_window" );

static const efftype_id effect_incorporeal( "incorporeal" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );

static const material_id material_glass( "glass" );

// Gates namespace

static gate_id get_gate_id( const tripoint_bub_ms &pos )
{
    return gate_id( get_map().ter( pos ).id().str() );
}

generic_factory<gate_data> gates_data( "gate type" );

generic_factory<gate_data> &cata::lua_platform::detail::gate_registry()
{
    return gates_data;
}

/** @relates string_id */
template<>
bool string_id<gate_data>::is_valid() const
{
    return gates_data.is_valid( *this );
}

/** @relates string_id */
template<>
const gate_data &string_id<gate_data>::obj() const
{
    return gates_data.obj( *this );
}

void gate_data::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "door", door );
    mandatory( jo, was_loaded, "floor", floor );
    mandatory( jo, was_loaded, "walls", walls, string_id_reader<ter_t> {} );

    if( !was_loaded || jo.has_member( "messages" ) ) {
        JsonObject messages_obj = jo.get_object( "messages" );

        optional( messages_obj, was_loaded, "pull", pull_message );
        optional( messages_obj, was_loaded, "open", open_message );
        optional( messages_obj, was_loaded, "close", close_message );
        optional( messages_obj, was_loaded, "fail", fail_message );
    }

    optional( jo, was_loaded, "moves", moves, 0 );
    optional( jo, was_loaded, "bashing_damage", bash_dmg, 0 );
}

void gate_data::check() const
{
    const ter_str_id winch_tid( id.str() );

    if( !winch_tid.is_valid() ) {
        debugmsg( "Gates \"%s\" have no terrain of the same name, working as a winch.", id.c_str() );
    } else if( !winch_tid->has_examine( iexamine::controls_gate ) ) {
        debugmsg( "Terrain \"%s\" can't control gates, but gates \"%s\" depend on it.",
                  winch_tid.c_str(), id.c_str() );
    }

    if( !door.is_valid() ) {
        debugmsg( "Invalid door \"%s\" in \"%s\".", door.c_str(), id.c_str() );
    }
    if( !floor.is_valid() ) {
        debugmsg( "Invalid floor \"%s\" in \"%s\".", floor.c_str(), id.c_str() );
    }
    for( const auto &elem : walls ) {
        if( !elem.is_valid() ) {
            debugmsg( "Invalid wall \"%s\" in \"%s\".", elem.c_str(), id.c_str() );
        }
    }

    if( moves < 0 ) {
        debugmsg( "Gates \"%s\" grant moves.", id.c_str() );
    }
}

bool gate_data::is_suitable_wall( const tripoint_bub_ms &pos ) const
{
    const ter_id &wid = get_map().ter( pos );
    if( walls.empty() ) {
        return wid->has_flag( "WALL" );
    }

    const auto iter = std::find_if( walls.begin(), walls.end(), [ wid ]( const ter_str_id & wall ) {
        return wall.id() == wid;
    } );
    return iter != walls.end();
}

void gates::load( const JsonObject &jo, const std::string &src )
{
    gates_data.load( jo, src );
}

void gates::finalize()
{
    gates_data.finalize();
}

void gates::check()
{
    gates_data.check();
}

void gates::reset()
{
    gates_data.reset();
}

// A gate handle is adjacent to a wall section, and next to that wall section on one side or
// another is the gate.  There may be a handle on the other side, but this is optional.
// The gate continues until it reaches a non-floor tile, so they can be arbitrary length.
//
//   |  !|!  -++-++-  !|++++-
//   +   +      !      +
//   +   +   -++-++-   +
//   +   +             +
//   +   +   !|++++-   +
//  !|   |!        !   |
//

void gates::open_gate( const tripoint_bub_ms &pos )
{
    const gate_id gid = get_gate_id( pos );

    if( !gates_data.is_valid( gid ) ) {
        return;
    }

    const gate_data &gate = gates_data.obj( gid );

    bool open = false;
    bool close = false;
    bool fail = false;

    map &here = get_map();
    for( const point &wall_offset : four_adjacent_offsets ) {
        const tripoint_bub_ms wall_pos = pos + wall_offset;

        if( !gate.is_suitable_wall( wall_pos ) ) {
            continue;
        }

        for( const point &gate_offset : four_adjacent_offsets ) {
            const tripoint_bub_ms gate_pos = wall_pos + gate_offset;

            if( gate_pos == pos ) {
                continue; // Never comes back
            }

            if( !open ) { // Closing the gate...
                tripoint_bub_ms cur_pos = gate_pos;
                std::vector<tripoint_bub_ms> all_gate_tiles;
                while( here.ter( cur_pos ) == gate.floor.id() ) {
                    all_gate_tiles.emplace_back( cur_pos );
                    cur_pos += gate_offset;
                }
                cur_pos = gate_pos;
                while( here.ter( cur_pos ) == gate.floor.id() ) {
                    fail = !doors::forced_door_closing( cur_pos, all_gate_tiles, gate.door.id(), gate.bash_dmg ) ||
                           fail;
                    close = !fail;
                    cur_pos += gate_offset;
                }
            }

            if( !close ) { // Opening the gate...
                tripoint_bub_ms cur_pos = gate_pos;
                while( true ) {
                    const ter_id &ter = here.ter( cur_pos );

                    if( ter == gate.door.id() ) {
                        here.ter_set( cur_pos, gate.floor.id() );
                        open = !fail;
                    } else if( ter != gate.floor.id() ) {
                        break;
                    }
                    cur_pos += gate_offset;
                }
            }
        }
    }

    if( get_player_view().sees( here, pos ) ) {
        if( open ) {
            add_msg( gate.open_message );
        } else if( close ) {
            add_msg( gate.close_message );
        } else if( fail ) {
            add_msg( gate.fail_message );
        } else {
            add_msg( _( "Nothing happens." ) );
        }
    }
}

void gates::open_gate( const tripoint_bub_ms &pos, Character &p )
{
    const gate_id gid = get_gate_id( pos );

    if( !gates_data.is_valid( gid ) ) {
        p.add_msg_if_player( _( "Nothing happens." ) );
        return;
    }

    const gate_data &gate = gates_data.obj( gid );

    p.add_msg_if_player( gate.pull_message );
    p.assign_activity( open_gate_activity_actor( gate.moves, pos ) );
}

// Doors namespace
// TODO: move door functions from maps namespace here, or vice versa.

namespace
{
bool can_reach_open_target( map &here, const Character &who,
                            const tripoint_bub_ms &target )
{
    const tripoint_bub_ms position = who.pos_bub( here );
    return !who.is_dead_state() && here.inbounds( who.pos_abs() ) && here.inbounds( target ) &&
           position.z() == target.z() && square_dist( position.xy(), target.xy() ) <= 1 &&
           !who.has_effect( effect_incorporeal ) &&
           !who.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) &&
           !here.impassable_field_at( target );
}
} // namespace

int doors::opening_moves()
{
    return to_moves<int>( 1_seconds );
}

doors::opening doors::begin_open( map &here, Character &who, const tripoint_bub_ms &target )
{
    if( !can_reach_open_target( here, who, target ) ) {
        return {};
    }

    if( const optional_vpart_position vp = here.veh_at( target ) ) {
        vehicle &veh = vp->vehicle();
        // Keep the existing ownership/consent interaction at activity start,
        // never at completion where it could be applied a second time.
        if( !veh.handle_potential_theft( who ) ) {
            return {};
        }
        int part = veh.next_part_to_open( vp->part_index() );
        if( part < 0 ) {
            if( Character *const ch = who.as_character() ) {
                const std::vector<vehicle_part *> doors_here = veh.get_parts_at( &here, target, "LOCKABLE_DOOR",
                        part_status_flag::available );
                const bool has_locked_closed = std::any_of( doors_here.begin(), doors_here.end(),
                []( const vehicle_part * d ) {
                    return !d->open && d->locked;
                } );
                if( has_locked_closed && veh.try_unlock_with_key( *ch, &target ) ) {
                    part = veh.next_part_to_open( vp->part_index() );
                }
            }
        }
        if( part >= 0 ) {
            const bool outside = veh_pointer_or_null( here.veh_at( who.pos_bub( here ) ) ) != &veh;
            if( !outside ) {
                return { open_tile_result::OPEN_VEHICLE_SINGLE, part };
            }
            if( veh.next_part_to_open( vp->part_index(), true ) >= 0 ) {
                return { open_tile_result::OPEN_VEHICLE_ALL, part };
            }
            who.add_msg_if_player( m_info, _( "That %s can only be opened from the inside." ),
                                   veh.part( part ).name() );
        } else {
            const std::vector<vehicle_part *> openables = veh.get_parts_at( &here, target, "OPENABLE",
                    part_status_flag::available );
            const vehicle_part *locked_vp = nullptr;
            for( const vehicle_part *ovp : openables ) {
                if( !ovp->open && ovp->locked ) {
                    locked_vp = ovp;
                    break;
                }
            }
            if( locked_vp != nullptr ) {
                const int locked_idx = veh.index_of_part( locked_vp );
                if( veh.part_has_electronic_lock( locked_idx ) ) {
                    who.add_msg_if_player( m_info,
                                           _( "That %s is electronically locked.  Use a paired car key fob or an electrohack." ),
                                           locked_vp->name() );
                } else {
                    who.add_msg_if_player( m_info, _( "That %s is locked." ), locked_vp->name() );
                }
            } else if( const std::optional<vpart_reference> openable = vp.part_with_feature( "OPENABLE",
                       true ) ) {
                const std::string name = openable->info().name();
                if( veh.part( openable->part_index() ).locked ) {
                    who.add_msg_if_player( m_info, _( "That %s is locked." ), name );
                } else {
                    who.add_msg_if_player( m_info, _( "That %s is already open." ), name );
                }
            }
        }
        return {};
    }

    if( const optional_vpart_position vp_who = here.veh_at( who.pos_bub( here ) ) ) {
        vehicle &veh = vp_who->vehicle();
        if( veh.is_subtile() ) {
            const int dir_door = veh.find_directional_door_part(
                                     who, target.xy() - who.pos_bub( here ).xy(), true );
            if( dir_door >= 0 ) {
                if( !veh.handle_potential_theft( who ) ) {
                    return {};
                }
                return { open_tile_result::OPEN_VEHICLE_SINGLE, dir_door };
            }
        }
    }

    if( here.open_door( who, target, !here.is_outside( who.pos_bub( here ) ), true ) ) {
        return { open_tile_result::OPEN_DOOR, -1 };
    }
    if( here.has_flag( ter_furn_flag::TFLAG_LOCKED, target ) ) {
        who.add_msg_if_player( m_info, _( "The door is locked!" ) );
    } else if( here.ter( target ).obj().close ) {
        who.add_msg_if_player( m_info, _( "The door is already open." ) );
    } else {
        who.add_msg_if_player( m_info, _( "No door there." ) );
    }
    return {};
}

bool doors::finish_open( map &here, Character &who, const tripoint_bub_ms &target,
                         const opening &started )
{
    if( !can_reach_open_target( here, who, target ) ) {
        return false;
    }
    if( started.result == open_tile_result::OPEN_DOOR ) {
        const bool inside = !here.is_outside( who.pos_bub( here ) );
        // Another actor may have changed the target while this activity ran.
        if( here.veh_at( target ) || !here.open_door( who, target, inside, true ) ) {
            return false;
        }
        who.add_msg_if_player( _( "You open the %s." ), here.name( target ) );
        return here.open_door( who, target, inside );
    }
    if( started.result != open_tile_result::OPEN_VEHICLE_SINGLE &&
        started.result != open_tile_result::OPEN_VEHICLE_ALL ) {
        return false;
    }
    optional_vpart_position vp = here.veh_at( target );
    const optional_vpart_position vp_who = here.veh_at( who.pos_bub( here ) );
    if( vp_who && vp_who->vehicle().is_subtile() &&
        started.result == open_tile_result::OPEN_VEHICLE_SINGLE &&
        ( !vp || &vp->vehicle() == &vp_who->vehicle() ) &&
        started.vehicle_part >= 0 && started.vehicle_part < vp_who->vehicle().part_count() ) {
        vehicle &veh = vp_who->vehicle();
        const vehicle_part &door_vp = veh.part( started.vehicle_part );
        if( !door_vp.removed && !door_vp.is_fake && door_vp.is_available() &&
            door_vp.info().has_flag( VPFLAG_OPENABLE ) && door_vp.open == 0 &&
            !door_vp.locked ) {
            who.add_msg_if_player( _( "You open the %1$s's %2$s." ), veh.name, door_vp.name() );
            veh.open( here, started.vehicle_part );
            return true;
        }
        return false;
    }
    if( !vp ) {
        return false;
    }
    vehicle &veh = vp->vehicle();
    const bool outside = veh_pointer_or_null( here.veh_at( who.pos_bub( here ) ) ) != &veh;
    const int current_part = veh.next_part_to_open( vp->part_index() );
    // Never dereference a saved part index before proving it still names the
    // live openable part at this target. Removed/reordered/locked parts fail.
    if( current_part < 0 || current_part != started.vehicle_part ||
        outside != ( started.result == open_tile_result::OPEN_VEHICLE_ALL ) ||
        ( outside && veh.next_part_to_open( vp->part_index(), true ) < 0 ) ) {
        return false;
    }
    who.add_msg_if_player( _( "You open the %1$s's %2$s." ), veh.name,
                           veh.part( current_part ).name() );
    if( outside ) {
        veh.open_all_at( here, current_part );
    } else {
        veh.open( here, current_part );
    }
    return true;
}

bool doors::open_immediately( map &here, Character &who, const tripoint_bub_ms &target )
{
    const opening started = begin_open( here, who, target );
    if( !finish_open( here, who, target, started ) ) {
        return false;
    }
    who.mod_moves( -opening_moves() );
    return true;
}

bool doors::check_mon_blocking_door( const Creature &who, const tripoint_abs_ms &p )
{
    const Creature *const mon = get_creature_tracker().creature_at( p );
    if( mon ) {
        if( mon->is_avatar() ) {
            who.add_msg_if_player( m_info, _( "There's some buffoon in the way!" ) );
        } else if( mon->is_monster() ) {
            // TODO: Houseflies, mosquitoes, etc shouldn't count
            who.add_msg_if_player( m_info, _( "The %s is in the way!" ), mon->get_name() );
        } else {
            who.add_msg_if_player( m_info, _( "%s is in the way!" ), mon->disp_name() );
        }
        return true;
    }
    return false;
}

bool doors::forced_door_closing( const tripoint_bub_ms &p,
                                 std::vector<tripoint_bub_ms> affected_tiles, const ter_id &door_type, int bash_dmg )
{
    map &m = get_map();
    avatar &u = get_avatar();
    const int &x = p.x();
    const int &y = p.y();
    const std::string &door_name = door_type.obj().name();
    const auto valid_location = [&]( const tripoint_bub_ms & pvl ) {
        return ( g->is_empty( pvl ) && pvl != p &&
                 std::find( affected_tiles.cbegin(), affected_tiles.cend(), pvl ) == std::end( affected_tiles ) );
    };
    const std::optional<tripoint_bub_ms> pos = random_point( m.points_in_radius( p, 2 ),
            valid_location );
    if( !pos.has_value() ) {
        // can't pushback any creatures anywhere, that means the door can't close.
        return false;
    }
    const tripoint_bub_ms displace = pos.value();
    //knockback trajectory requires the line be flipped
    const tripoint_bub_ms kbp( -displace.x() + x * 2, -displace.y() + y * 2, displace.z() );
    const bool can_see = u.sees( m, kbp );
    creature_tracker &creatures = get_creature_tracker();
    Character *npc_or_player = creatures.creature_at<Character>( p, false );
    if( npc_or_player != nullptr ) {
        if( bash_dmg <= 0 ) {
            return false;
        }
        if( npc_or_player->is_npc() && can_see ) {
            add_msg( _( "The %1$s hits the %2$s." ), door_name, npc_or_player->get_name() );
        } else if( npc_or_player->is_avatar() ) {
            add_msg( m_bad, _( "The %s hits you." ), door_name );
        }
        if( npc_or_player->activity ) {
            npc_or_player->cancel_activity();
        }
        // TODO: make the npc angry?
        npc_or_player->hitall( bash_dmg, 0, nullptr );
        g->knockback( kbp, p, std::max( 1, bash_dmg / 10 ), -1, 1 );
        // TODO: perhaps damage/destroy the gate
        // if the npc was really big?
        if( creatures.creature_at<Character>( p, false ) != nullptr ) {
            return false;
        }
    }
    if( monster *const mon_ptr = creatures.creature_at<monster>( p ) ) {
        monster &critter = *mon_ptr;
        if( bash_dmg <= 0 ) {
            return false;
        }
        if( can_see ) {
            add_msg( _( "The %1$s hits the %2$s." ), door_name, critter.name() );
        }
        if( critter.get_size() <= creature_size::small ) {
            critter.die_in_explosion( nullptr );
        } else {
            critter.apply_damage( nullptr, bodypart_id( "torso" ), bash_dmg );
            critter.check_dead_state( &m );
        }
        if( !critter.is_dead() && critter.get_size() >= creature_size::huge ) {
            // big critters simply prevent the gate from closing
            // TODO: perhaps damage/destroy the gate
            // if the critter was really big?
            return false;
        }
        if( !critter.is_dead() ) {
            // Still alive? Move the critter away so the door can close
            g->knockback( kbp, p, std::max( 1, bash_dmg / 10 ), -1, 1 );
            if( creatures.creature_at( p ) ) {
                return false;
            }
        }
    }
    if( const optional_vpart_position vp = m.veh_at( p ) ) {
        if( bash_dmg <= 0 ) {
            return false;
        }
        vp->vehicle().damage( m, vp->part_index(), bash_dmg );
        if( m.veh_at( p ) ) {
            // Check again in case all parts at the door tile
            // have been destroyed, if there is still a vehicle
            // there, the door can not be closed
            return false;
        }
    }
    if( bash_dmg < 0 && !m.i_at( point_bub_ms( x, y ) ).empty() ) {
        return false;
    }
    if( bash_dmg == 0 ) {
        for( item &elem : m.i_at( point_bub_ms( x, y ) ) ) {
            if( elem.made_of( phase_id::LIQUID ) ) {
                // Liquids are OK, will be destroyed later
                continue;
            }
            if( elem.volume() < 250_ml ) {
                // Dito for small items, will be moved away
                continue;
            }
            // Everything else prevents the door from closing
            return false;
        }
    }

    m.ter_set( point_bub_ms( x, y ), door_type );
    if( m.has_flag( ter_furn_flag::TFLAG_NOITEM, point_bub_ms( x, y ) ) ) {
        map_stack items = m.i_at( point_bub_ms( x, y ) );
        for( map_stack::iterator it = items.begin(); it != items.end(); ) {
            if( it->made_of( phase_id::LIQUID ) ) {
                it = items.erase( it );
                continue;
            }
            const int glass_portion = it->made_of( material_glass );
            const float glass_fraction = glass_portion / static_cast<float>( it->type->mat_portion_total );
            if( glass_portion && rng_float( 0.0f, 1.0f ) < glass_fraction * 0.5f ) {
                if( can_see ) {
                    add_msg( m_warning, _( "A %s shatters!" ), it->tname() );
                } else {
                    add_msg( m_warning, _( "Something shatters!" ) );
                }
                it = items.erase( it );
                continue;
            }
            m.add_item_or_charges( kbp, *it );
            it = items.erase( it );
        }
    }
    return true;
}

// If you update this, look at doors::can_lock_door too.
bool doors::lock_door( map &m, Creature &who, const tripoint_bub_ms &lockp )
{
    bool didit = false;

    if( const optional_vpart_position &vp = m.veh_at( lockp ) ) {
        vehicle *const veh = &vp->vehicle();
        const int vpart = vp->part_index();
        const optional_vpart_position &veh_here = m.veh_at( who.pos_bub() );
        const bool inside_vehicle = veh_here &&
                                    &vp->vehicle() == &veh_here->vehicle();
        const int lockable = veh->next_part_to_lock( vpart, !inside_vehicle );
        const int inside_lockable = veh->next_part_to_lock( vpart );
        const int already_locked_part = veh->next_part_to_unlock( vpart );

        if( lockable >= 0 ) {
            if( const Character *const ch = who.as_character() ) {
                if( !veh->handle_potential_theft( *ch ) ) {
                    return false;
                }
                veh->lock( lockable );
                who.add_msg_if_player( _( "You lock the %1$s's %2$s." ), veh->name, veh->part( lockable ).name() );
                didit = true;
            }
        } else if( inside_lockable >= 0 ) {
            if( const Character *const ch = who.as_character();
                ch != nullptr && veh->character_has_matching_key( *ch ) ) {
                if( !veh->handle_potential_theft( *ch ) ) {
                    return false;
                }
                veh->lock_all_closed();
                who.add_msg_if_player( _( "You lock the %s with your paired car key fob." ), veh->name );
                didit = true;
            } else {
                who.add_msg_if_player( m_info, _( "That %s can only be locked from the inside." ),
                                       veh->part( inside_lockable ).name() );
            }
        } else if( already_locked_part >= 0 ) {
            who.add_msg_if_player( m_info, _( "That %s is already locked." ),
                                   veh->part( already_locked_part ).name() );
        } else {
            who.add_msg_if_player( m_info, _( "You cannot lock the %s." ), veh->part( vpart ).name() );
        }
    }
    if( didit ) {
        sounds::sound( lockp, 1, sounds::sound_t::activity, _( "a soft chk." ) );
        who.mod_moves( -90 );
    }
    return didit;
}

bool doors::can_lock_door( const map &m, const Creature &who, const tripoint_bub_ms &lockp )
{
    int lockable = -1;
    if( const optional_vpart_position vp = m.veh_at( lockp ) ) {
        const vehicle *const veh = &vp->vehicle();
        const optional_vpart_position &vp_here = m.veh_at( who.pos_bub() );
        const bool inside_vehicle = vp_here &&
                                    &vp->vehicle() == &vp_here->vehicle();
        const int vpart = vp->part_index();
        lockable = veh->next_part_to_lock( vpart, !inside_vehicle );
        if( lockable < 0 && who.as_character() != nullptr &&
            veh->character_has_matching_key( *who.as_character() ) ) {
            lockable = veh->next_part_to_lock( vpart );
        }
    }
    return lockable >= 0;
}

// If you update this, look at doors::can_unlock_door too.
bool doors::unlock_door( map &m, Creature &who, const tripoint_bub_ms &lockp )
{
    bool didit = false;

    if( const optional_vpart_position &vp = m.veh_at( lockp ) ) {
        if( !who.as_character() ) {
            return false;
        }

        vehicle *const veh = &vp->vehicle();
        const int vpart = vp->part_index();
        const optional_vpart_position &vp_here = m.veh_at( who.pos_bub() );
        const bool inside_vehicle = vp_here &&
                                    &vp->vehicle() == &vp_here->vehicle();
        const std::vector<vehicle_part *> doors_here = veh->get_parts_at( &m, lockp, "LOCKABLE_DOOR",
                part_status_flag::available );
        const vehicle_part *locked_door_vp = nullptr;
        for( const vehicle_part *door_vp : doors_here ) {
            if( !door_vp->open && door_vp->locked ) {
                locked_door_vp = door_vp;
                break;
            }
        }
        if( locked_door_vp != nullptr ) {
            if( Character *const ch = who.as_character();
                ch != nullptr && veh->try_unlock_with_key( *ch, &lockp ) ) {
                who.mod_moves( -90 );
                return true;
            }
        }
        const int already_unlocked_part = veh->next_part_to_lock( vpart );
        const int inside_unlockable = veh->next_part_to_unlock( vpart );
        const int unlockable = veh->next_part_to_unlock( vpart, !inside_vehicle );

        if( unlockable >= 0 ) {
            if( who.as_character() && !veh->handle_potential_theft( *who.as_character() ) ) {
                return false;
            }
            // For various... reasons, we are forced to manually check if a broken window was responsible for letting us unlock the door.
            // TODO: Separate this out into a function or something not awful.
            // It's a lambda right now so we don't have to check it unless we need it.
            auto has_broken_window = [&]() {
                return veh->has_broken_window_for_part( unlockable );
            };
            const bool reaches_in = !inside_vehicle && has_broken_window();
            veh->unlock( unlockable );
            if( reaches_in ) {
                if( who.as_avatar() ) {
                    add_msg( _( "You reach in through the broken glass and unlock the %1$s's %2$s." ), veh->name,
                             veh->part( unlockable ).name() );
                } else {
                    add_msg( _( "%1$s reaches in through the broken glass and unlocks the %2$s's %3$s." ),
                             who.disp_name(), veh->name, veh->part( unlockable ).name() );
                }
            } else {
                if( who.as_avatar() ) {
                    add_msg( _( "You unlock the %1$s's %2$s." ), veh->name, veh->part( unlockable ).name() );
                } else {
                    add_msg( _( "%1$s unlocks the %2$s's %3$s." ), who.disp_name(), veh->name,
                             veh->part( unlockable ).name() );
                }
            }
            didit = true;
        } else if( inside_unlockable >= 0 ) {
            who.add_msg_if_player( m_info, _( "That %s can only be unlocked from the inside." ),
                                   veh->part( inside_unlockable ).name() );
        } else if( veh->has_locked_electronic_part_at( m, lockp ) ) {
            const std::string lock_name = locked_door_vp != nullptr ? locked_door_vp->name() :
                                          veh->part( vpart ).name();
            who.add_msg_if_player( m_info,
                                   _( "That %s has an electronic lock; you need its paired car key fob or an electrohack." ),
                                   lock_name );
        } else if( already_unlocked_part >= 0 ) {
            who.add_msg_if_player( m_info, _( "That %s is already unlocked." ),
                                   veh->part( already_unlocked_part ).name() );
        } else {
            who.add_msg_if_player( m_info, _( "You cannot unlock the %s." ), veh->part( vpart ).name() );
        }
    }
    if( didit ) {
        sounds::sound( lockp, 1, sounds::sound_t::activity, _( "a soft click." ) );
        who.mod_moves( -90 );
    }
    return didit;
}

bool doors::can_unlock_door( const map &m, const Creature &who, const tripoint_bub_ms &lockp )
{
    int unlockable = -1;
    if( const optional_vpart_position vp = m.veh_at( lockp ) ) {
        if( !who.as_character() ) {
            return false;
        }

        const vehicle *const veh = &vp->vehicle();
        const optional_vpart_position &vp_here = m.veh_at( who.pos_bub() );
        const bool inside_vehicle = vp_here &&
                                    &vp->vehicle() == &vp_here->vehicle();
        const int vpart = vp->part_index();
        unlockable = veh->next_part_to_unlock( vpart, !inside_vehicle );
        if( unlockable < 0 && who.as_character() != nullptr &&
            veh->character_has_matching_key( *who.as_character() ) ) {
            const tripoint_rel_ms rel = lockp - veh->pos_bub( m );
            const std::vector<int> &parts_here = veh->is_subtile()
                                                 ? veh->parts_at_world_tile( rel )
                                                 : veh->parts_at_relative( rel, true, true );
            for( const int elem : parts_here ) {
                const vehicle_part &door_vp = veh->part( elem );
                if( !door_vp.removed && !door_vp.is_fake && door_vp.is_available() &&
                    door_vp.info().has_flag( "LOCKABLE_DOOR" ) && !door_vp.open && door_vp.locked ) {
                    return true;
                }
            }
        }
    }

    return unlockable >= 0;
}
