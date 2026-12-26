#include "activities/activity_actor.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_zone_multi.h"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>

#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/map/gates.h"
#include "domains/map/map.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/world_runtime.h"

namespace
{

map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

const furn_str_id furn_f_crate_o( "f_crate_o" );
const furn_str_id furn_f_safe_o( "f_safe_o" );

bool try_start_close_vehicle_part( player_activity &act, Character &who, map & /*here*/,
                                   const tripoint_bub_ms &closep, const optional_vpart_position &vp,
                                   const optional_vpart_position &vp_who, int &closed_vehicle_part,
                                   close_tile_result &close_success, int64_t &vehicle_uid,
                                   int64_t &part_uid )
{
    vehicle *const veh = vp ? &vp->vehicle() : &vp_who->vehicle();
    const int vpart = vp ? vp->part_index() : vp_who->part_index();
    const bool outside = veh_pointer_or_null( vp_who ) != veh;
    if( !outside && veh->is_subtile() ) {
        closed_vehicle_part = veh->find_directional_door_part( who, closep.xy() - who.pos_bub().xy(),
                              false );
    }
    if( closed_vehicle_part < 0 && vp ) {
        closed_vehicle_part = ccb::domains::vehicles::interaction::next_part_to_close( *veh, vpart,
                              outside );
    }
    const int inside_closable = ccb::domains::vehicles::interaction::next_part_to_close( *veh, vpart );
    const int openable = ccb::domains::vehicles::interaction::next_part_to_open( *veh, vpart );
    if( closed_vehicle_part >= 0 ) {
        if( !veh->handle_potential_theft( who ) ) {
            act.set_to_null();
            return false;
        }
        if( ccb::domains::vehicles::interaction::can_close( *veh, closed_vehicle_part, who ) ) {
            vehicle_uid = veh->uid().get_value();
            part_uid = veh->part( veh->get_non_fake_part( closed_vehicle_part ) ).get_base().uid().get_value();
            close_success = close_tile_result::CLOSE_VEHICLE;
            act.moves_left = act.moves_total;
            return true;
        }
    } else if( inside_closable >= 0 ) {
        who.add_msg_if_player( m_info, _( "That %s can only be closed from the inside." ),
                               veh->part( inside_closable ).name() );
    } else if( openable >= 0 ) {
        who.add_msg_if_player( m_info, _( "That %s is already closed." ), veh->part( openable ).name() );
    } else {
        who.add_msg_if_player( m_info, _( "You cannot close the %s." ), veh->part( vpart ).name() );
    }
    act.set_to_null();
    return false;
}

void finish_close_vehicle_part( player_activity &act, Character &who, map &here,
                                const tripoint_bub_ms &closep, const int64_t vehicle_uid,
                                const int64_t part_uid )
{
    optional_vpart_position vp = here.veh_at( closep );
    if( !vp || vp->vehicle().uid().get_value() != vehicle_uid ) {
        vp = here.veh_at( who.pos_bub() );
    }
    if( !vp || vehicle_uid <= 0 || part_uid <= 0 || vp->vehicle().uid().get_value() != vehicle_uid ) {
        act.set_to_null();
        return;
    }
    vehicle *const veh = &vp->vehicle();
    int target_part = -1;
    for( int index = 0; index < veh->part_count(); ++index ) {
        const vehicle_part &part = veh->part( index );
        if( !part.removed && !part.is_fake && part.get_base().uid().get_value() == part_uid ) {
            target_part = index;
            break;
        }
    }
    const bool outside = veh_pointer_or_null( here.veh_at( who.pos_bub() ) ) != veh;
    const int closing_part = veh->is_subtile() ? target_part
                             : ccb::domains::vehicles::interaction::next_part_to_close( *veh, vp->part_index(), outside );
    if( target_part < 0 || closing_part < 0 || veh->get_non_fake_part( closing_part ) != target_part ||
        !ccb::domains::vehicles::interaction::can_close( *veh, closing_part, who ) ) {
        act.set_to_null();
        return;
    }
    who.add_msg_if_player( _( "You close the %1$s's %2$s." ), veh->name,
                           veh->part( closing_part ).name() );
    ccb::domains::vehicles::interaction::close( *veh, here, closing_part );
}

} // namespace

bool close_tile_activity_actor::close_immediately( Character &who, const tripoint_bub_ms &target )
{
    close_tile_activity_actor door( target );
    player_activity pending( door );
    door.start( pending, who );
    if( pending.is_null() ) {
        return false;
    }
    who.mod_moves( -pending.moves_total );
    door.finish( pending, who );
    return true;
}

void close_tile_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = 90; // TODO: Vary this? Based on strength, broken legs, and so on.
    map &here = target_map( who );
    const bool inside = !here.is_outside( who.pos_bub() );
    const tripoint_bub_ms closep = tile_location;
    target_location = here.get_abs( closep );
    if( !here.inbounds( closep ) || !here.inbounds( who.pos_abs() ) ||
        who.pos_bub().z() != closep.z() ||
        square_dist( who.pos_bub().xy(), closep.xy() ) > 1 || who.is_dead_state() ) {
        act.set_to_null();
        return;
    }
    const optional_vpart_position vp = here.veh_at( closep );
    const optional_vpart_position vp_who = here.veh_at( who.pos_bub() );
    if( vp || ( vp_who && vp_who->vehicle().is_subtile() &&
                vp_who->vehicle().find_directional_door_part( who, closep.xy() - who.pos_bub().xy(),
                        false ) >= 0 ) ) {
        try_start_close_vehicle_part( act, who, here, closep, vp, vp_who, closed_vehicle_part,
                                      close_success,
                                      vehicle_uid, part_uid );
        return;
    }
    if( doors::check_mon_blocking_door( who, here.get_abs( closep ) ) ) {
        act.set_to_null();
        return;
    }
    if( here.furn( closep ) == furn_f_crate_o ) {
        who.add_msg_if_player( m_info, _( "You'll need to construct a seal to close the crate!" ) );
        act.set_to_null();
        return;
    }
    if( !here.close_door( closep, inside, true ) ) {
        who.add_msg_if_player( m_info,
                               here.close_door( closep, true, true )
                               ? _( "You cannot close the %s from outside.  You must be inside the building." )
                               : _( "You cannot close the %s." ),
                               here.name( closep ) );
        act.set_to_null();
        return;
    }
    map_stack items_in_way = here.i_at( closep );
    // Scoot up to 25 liters of items out of the way
    if( here.furn( closep ) != furn_f_safe_o && !items_in_way.empty() ) {
        const units::volume max_nudge = 25_liter;
        const auto toobig = std::find_if( items_in_way.begin(), items_in_way.end(),
        [&max_nudge]( const item & it ) {
            return it.volume() > max_nudge;
        } );
        if( toobig != items_in_way.end() ) {
            who.add_msg_if_player( m_info, _( "The %s is too big to just nudge out of the way." ),
                                   toobig->tname() );
            act.set_to_null();
            return;
        } else if( items_in_way.stored_volume() > max_nudge ) {
            who.add_msg_if_player( m_info, _( "There is too much stuff in the way." ) );
            act.set_to_null();
            return;
        }
        act.moves_total += std::min( items_in_way.stored_volume() / ( max_nudge / 50 ), 100 );
    }
    close_success = close_tile_result::CLOSE_DOOR;
    act.moves_left = act.moves_total;
}

void close_tile_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );
    const tripoint_bub_ms closep = target_location ? here.get_bub( *target_location ) : tile_location;
    if( !here.inbounds( closep ) || !here.inbounds( who.pos_abs() ) ||
        who.pos_bub().z() != closep.z() ||
        square_dist( who.pos_bub().xy(), closep.xy() ) > 1 || who.is_dead_state() ) {
        act.set_to_null();
        return;
    }
    const bool inside = !here.is_outside( who.pos_bub() );
    map_stack items_in_way = here.i_at( closep );

    if( close_success == close_tile_result::CLOSE_FAIL ) {
        debugmsg( "invalid close_tile_activity_actor finish state" );
        act.set_to_null();
        return;
    }
    if( close_success == close_tile_result::CLOSE_VEHICLE ) {
        finish_close_vehicle_part( act, who, here, closep, vehicle_uid, part_uid );
    } else if( close_success == close_tile_result::CLOSE_DOOR ) {
        const std::string door_name = ccb::domains::maps::obstacle_name( here, closep );
        who.add_msg_if_player( _( "You close the %s." ), door_name );
        here.close_door( closep, inside, false );
        if( !items_in_way.empty() ) {
            who.add_msg_if_player( m_info, _( "You push the %s out of the way." ),
                                   items_in_way.size() == 1 ? items_in_way.only_item().tname() : _( "stuff" ) );
            if( here.has_flag( ter_furn_flag::TFLAG_NOITEM, closep ) ) {
                for( item &elem : items_in_way ) {
                    here.add_item_or_charges( closep, elem );
                }
                here.i_clear( closep );
            }
        }
    }
    act.set_to_null();
}

void close_tile_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "tile_location", tile_location );
    jsout.member( "close_success", close_success );
    jsout.member( "closed_vehicle_part", closed_vehicle_part );
    jsout.member( "target_location", target_location );
    jsout.member( "vehicle_uid", vehicle_uid );
    jsout.member( "part_uid", part_uid );
    jsout.end_object();
}

std::unique_ptr<activity_actor> close_tile_activity_actor::deserialize( JsonValue &jsin )
{
    close_tile_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "tile_location", actor.tile_location );
    data.read( "close_success", actor.close_success );
    data.read( "closed_vehicle_part", actor.closed_vehicle_part );
    data.read( "target_location", actor.target_location );
    data.read( "vehicle_uid", actor.vehicle_uid );
    data.read( "part_uid", actor.part_uid );
    return actor.clone();
}
