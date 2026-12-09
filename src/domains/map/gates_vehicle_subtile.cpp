#include "domains/map/gates_internal.h"

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vpart_position.h"

namespace ccb::internal::gates_subtile
{

int try_unlock_door_part_with_key( map &here, Character &who, const tripoint_bub_ms &target,
                                   vehicle &veh, const int part_index )
{
    Character *const ch = who.as_character();
    if( ch == nullptr ) {
        return -1;
    }
    const std::vector<vehicle_part *> doors_here = veh.get_parts_at( &here, target, "LOCKABLE_DOOR",
            part_status_flag::available );
    const bool has_locked_closed = std::any_of( doors_here.begin(), doors_here.end(),
    []( const vehicle_part * d ) {
        return !d->open && d->locked;
    } );
    if( has_locked_closed && veh.try_unlock_with_key( *ch, &target ) ) {
        return ccb::domains::vehicles::interaction::next_part_to_open( veh, part_index );
    }
    return -1;
}

void report_locked_or_open_vehicle_part( map &here, Character &who, const tripoint_bub_ms &target,
        vehicle &veh, const vpart_position &vp )
{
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
        return;
    }
    if( const std::optional<vpart_reference> openable = vp.part_with_feature( "OPENABLE", true ) ) {
        const std::string name = openable->info().name();
        if( veh.part( openable->part_index() ).locked ) {
            who.add_msg_if_player( m_info, _( "That %s is locked." ), name );
        } else {
            who.add_msg_if_player( m_info, _( "That %s is already open." ), name );
        }
    }
}

bool try_begin_open_subtile_door( map &here, Character &who, const tripoint_bub_ms &target,
                                  doors::opening &out_opening )
{
    const optional_vpart_position vp_who = here.veh_at( who.pos_bub( here ) );
    if( !vp_who ) {
        return false;
    }
    vehicle &veh = vp_who->vehicle();
    if( !veh.is_subtile() ) {
        return false;
    }
    const int dir_door = veh.find_directional_door_part(
                             who, target.xy() - who.pos_bub( here ).xy(), true );
    if( dir_door < 0 ) {
        return false;
    }
    if( !veh.handle_potential_theft( who ) ) {
        out_opening = {};
        return true;
    }
    out_opening = { open_tile_result::OPEN_VEHICLE_SINGLE, dir_door };
    return true;
}

bool try_finish_open_subtile_door( map &here, Character &who, const tripoint_bub_ms &target,
                                   const doors::opening &started, bool &out_result )
{
    const optional_vpart_position vp = here.veh_at( target );
    const optional_vpart_position vp_who = here.veh_at( who.pos_bub( here ) );
    if( !vp_who || !vp_who->vehicle().is_subtile() ||
        started.result != open_tile_result::OPEN_VEHICLE_SINGLE ||
        ( vp && &vp->vehicle() != &vp_who->vehicle() ) ||
        started.vehicle_part < 0 || started.vehicle_part >= vp_who->vehicle().part_count() ) {
        return false;
    }
    vehicle &veh = vp_who->vehicle();
    const vehicle_part &door_vp = veh.part( started.vehicle_part );
    if( !door_vp.removed && !door_vp.is_fake && door_vp.is_available() &&
        door_vp.info().has_flag( VPFLAG_OPENABLE ) && door_vp.open == 0 &&
        !door_vp.locked ) {
        who.add_msg_if_player( _( "You open the %1$s's %2$s." ), veh.name, door_vp.name() );
        ccb::domains::vehicles::interaction::open( veh, here, started.vehicle_part );
        out_result = true;
    } else {
        out_result = false;
    }
    return true;
}

const vehicle_part *find_locked_door_at( map &m, vehicle &veh, const tripoint_bub_ms &lockp )
{
    const std::vector<vehicle_part *> doors_here = veh.get_parts_at( &m, lockp, "LOCKABLE_DOOR",
            part_status_flag::available );
    for( const vehicle_part *door_vp : doors_here ) {
        if( !door_vp->open && door_vp->locked ) {
            return door_vp;
        }
    }
    return nullptr;
}

bool try_unlock_vehicle_door_with_key( map &m, Creature &who, vehicle &veh,
                                       const tripoint_bub_ms &lockp,
                                       const vehicle_part *locked_door_vp )
{
    if( locked_door_vp == nullptr ) {
        return false;
    }
    Character *const ch = who.as_character();
    if( ch != nullptr && veh.try_unlock_with_key( *ch, &lockp ) ) {
        who.mod_moves( -90 );
        return true;
    }
    ( void )m;
    return false;
}

bool has_key_unlockable_door_at( const map &m, const vehicle &veh, const tripoint_bub_ms &lockp,
                                 const Creature &who )
{
    const Character *const ch = who.as_character();
    if( ch == nullptr || !veh.character_has_matching_key( *ch ) ) {
        return false;
    }
    const tripoint_rel_ms rel = lockp - veh.pos_bub( m );
    const std::vector<int> &parts_here = veh.is_subtile()
                                         ? veh.parts_at_world_tile( rel )
                                         : veh.parts_at_relative( rel, true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &door_vp = veh.part( elem );
        if( !door_vp.removed && !door_vp.is_fake && door_vp.is_available() &&
            door_vp.info().has_flag( "LOCKABLE_DOOR" ) && !door_vp.open && door_vp.locked ) {
            return true;
        }
    }
    return false;
}

} // namespace ccb::internal::gates_subtile
