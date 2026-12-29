#include "domains/vehicles/vehicle_use_internal.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <vector>

#include "domains/character/avatar_action.h"
#include "domains/character/character.h"
#include "domains/iexamine/iexamine.h"
#include "domains/map/gates.h"
#include "domains/map/map.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/line.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

namespace
{

bool collect_hood_panel_lock( const vehicle &veh_self, int index, std::set<int> &listed_hoods )
{
    bool locked = veh_self.part( index ).locked &&
                  ccb::domains::vehicles::interaction::part_has_lock( veh_self, index );
    for( const std::vector<int> &panels :
         ccb::domains::vehicles::topology::find_lines_of_parts( veh_self, index, "OPENABLE" ) ) {
        for( const int panel : panels ) {
            listed_hoods.insert( panel );
            locked |= veh_self.part( panel ).locked &&
                      ccb::domains::vehicles::interaction::part_has_lock( veh_self, panel );
        }
    }
    return locked;
}

struct tile_door_lock_state {
    vehicle_part *locked_door_vp = nullptr;
    vehicle_part *closed_unlocked_door_vp = nullptr;
    bool tile_has_elock = false;
};

tile_door_lock_state inspect_tile_door_locks( vehicle &veh_self, map *here,
        const tripoint_bub_ms &p )
{
    tile_door_lock_state state;
    const std::vector<vehicle_part *> doors_here = veh_self.get_parts_at(
                here, p, "LOCKABLE_DOOR", part_status_flag::available );
    for( vehicle_part *d : doors_here ) {
        if( d->open ) {
            continue;
        }
        const int d_idx = veh_self.index_of_part( d );
        if( d->locked ) {
            if( state.locked_door_vp == nullptr ) {
                state.locked_door_vp = d;
            }
            if( veh_self.part_has_electronic_lock( d_idx ) ) {
                state.tile_has_elock = true;
            }
        } else if( ccb::domains::vehicles::interaction::part_has_lock( veh_self, d_idx ) &&
                   state.closed_unlocked_door_vp == nullptr ) {
            state.closed_unlocked_door_vp = d;
        }
    }
    return state;
}

} // namespace

namespace ccb::internal::vehicle_use_split
{

void add_vehicle_board_seat_menu( vehicle &veh_self, veh_menu &menu, map *here,
                                  const vpart_position &vp, const tripoint_bub_ms &vppos,
                                  Character &player_character, bool player_inside )
{
    if( veh_self.is_appliance() || player_inside || here == nullptr ||
        std::abs( veh_self.velocity ) > 100 || !vp.part_with_feature( VPFLAG_BOARDABLE, true ) ||
        square_dist( player_character.pos_bub( *here ).xy(), vppos.xy() ) > 1 ||
        vppos.z() != player_character.posz() ) {
        return;
    }
    menu.add( _( "Board seat" ) )
    .skip_theft_check()
    .skip_locked_check()
    .on_submit( [&player_character, here, vppos] {
        if( vppos != player_character.pos_bub( *here ) )
        {
            avatar_action::move( player_character, *here, vppos - player_character.pos_bub( *here ) );
        } else
        {
            ccb::domains::maps::board_vehicle( *here, vppos, &player_character );
        }
    } );
}

void add_vehicle_hood_menu( vehicle &veh_self, veh_menu &menu, map *here,
                            Character &player_character )
{
    if( menu.remote_controller != nullptr || here == nullptr ) {
        return;
    }
    std::set<int> listed_hoods;
    for( const vpart_reference &entry : veh_self.get_avail_parts( "ENGINE_HOOD" ) ) {
        const int index = static_cast<int>( entry.part_index() );
        const vehicle_part &hood = entry.part();
        const point size = veh_self.effective_sub_size( hood );
        const int reach = 1 + ( veh_self.is_subtile() ? ( std::max( size.x, size.y ) + 15 ) / 16 : 0 );
        if( hood.is_fake || listed_hoods.count( index ) > 0 ||
            entry.pos_abs().z() != player_character.pos_abs().z() ||
            rl_dist( entry.pos_abs(), player_character.pos_abs() ) > reach ) {
            continue;
        }
        const bool locked = collect_hood_panel_lock( veh_self, index, listed_hoods );
        menu.add( string_format( hood.open ? _( "Close %s" ) : _( "Open %s" ), hood.name() ) )
        .skip_theft_check()
        .skip_locked_check()
        .enable( hood.open || !locked )
        .on_submit( [&veh_self, here, index, &player_character] {
            const auto request = query_vehicle_hood( player_character, *here, veh_self, index );
            ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            ( player_character.world() != nullptr ?
              player_character.world() : here->world() );
            if( request && ( wr == nullptr || wr->mp_hooks() == nullptr ||
                             !wr->mp_hooks()->client_vehicle_control( *wr, *request ) ) )
            {
                execute_vehicle_control( player_character, *here, *request );
            }
        } );
    }
}

void add_vehicle_door_locks_menu( vehicle &veh_self, veh_menu &menu, map *here,
                                  const tripoint_bub_ms &p, Character &player_character )
{
    if( here == nullptr ) {
        return;
    }
    const tile_door_lock_state state = inspect_tile_door_locks( veh_self, here, p );
    if( state.locked_door_vp != nullptr ) {
        if( veh_self.character_has_matching_key( player_character ) ) {
            menu.add( string_format( _( "Unlock %s with key fob" ), state.locked_door_vp->name() ) )
            .hotkey( "UNLOCK_DOOR" )
            .on_submit( [&veh_self, p, &player_character] {
                veh_self.try_unlock_with_key( player_character, &p );
            } );
        } else if( doors::can_unlock_door( *here, player_character, p ) ) {
            menu.add( string_format( _( "Unlock %s" ), state.locked_door_vp->name() ) )
            .hotkey( "UNLOCK_DOOR" )
            .on_submit( [p, here, &player_character] {
                doors::unlock_door( *here, player_character, p );
            } );
        } else if( state.tile_has_elock ) {
            menu.add( string_format( _( "Bypass electronic lock on %s" ), state.locked_door_vp->name() ) )
            .hotkey( "LOCKPICK" )
            .on_submit( [p, &player_character] {
                iexamine::locked_object( player_character, p );
            } );
        } else {
            menu.add( string_format( _( "Check the lock on %s" ), state.locked_door_vp->name() ) )
            .hotkey( "LOCKPICK" )
            .on_submit( [p, &player_character] {
                iexamine::locked_object( player_character, p );
            } );
        }
    } else if( state.closed_unlocked_door_vp != nullptr ) {
        if( veh_self.character_has_matching_key( player_character ) ) {
            menu.add( string_format( _( "Lock %s with key fob" ), state.closed_unlocked_door_vp->name() ) )
            .hotkey( "LOCK_DOOR" )
            .on_submit( [&veh_self, p, &player_character] {
                ccb::domains::vehicles::interaction::try_lock_with_key( veh_self, player_character, &p );
            } );
        } else if( doors::can_lock_door( *here, player_character, p ) ) {
            menu.add( string_format( _( "Lock %s" ), state.closed_unlocked_door_vp->name() ) )
            .hotkey( "LOCK_DOOR" )
            .on_submit( [p, here, &player_character] {
                doors::lock_door( *here, player_character, p );
            } );
        }
    }
}

} // namespace ccb::internal::vehicle_use_split
