#include "domains/movement/walking.h"

#include <algorithm>

#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/int_id.h"
#include "domains/items/item_uid.h"
#include "domains/map/map.h"
#include "activities/player_activity.h"
#include "domains/systems/safe_reference.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/character/char_movement_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

static std::pair<int64_t, int64_t> openable_vehicle_door( map &here,
        const tripoint_bub_ms &target )
{
    if( const optional_vpart_position vp = here.veh_at( target ) ) {
        vehicle &veh = vp->vehicle();
        const int part = ccb::domains::vehicles::interaction::next_part_to_open(
                             veh, vp->part_index(), true, false );
        return { veh.uid().get_value(), part < 0 ? 0 : veh.part( part ).get_base().uid().get_value() };
    }
    return {};
}

static std::pair<int64_t, int> current_subtile_part( map &here, const Character &who )
{
    if( const optional_vpart_position vp = here.veh_at( who.pos_bub( here ) ) ) {
        const vehicle &veh = vp->vehicle();
        if( veh.is_subtile() ) {
            return { veh.uid().get_value(), veh.find_passenger_part( who ) };
        }
    }
    return { 0, -1 };
}

std::optional<automove_step> capture_automove_step( Character &who, map &here,
        const tripoint_abs_ms &target, bool allow_unrouted )
{
    if( ( !allow_unrouted && !who.is_auto_moving() ) || !here.inbounds( target ) ) {
        return std::nullopt;
    }
    const tripoint_bub_ms target_pos = here.get_bub( target );
    return automove_step{ who.getID(), ccb::domains::character::destination_generation( who ), who.pos_abs(), target,
                          here.get_context_reference(), here.ter( target_pos ), here.furn( target_pos ),
                          openable_vehicle_door( here, target_pos ), current_subtile_part( here, who ) };
}

void automove_step::finish( Character &who, map &here, bool cancelled ) const
{
    if( who.getID() != owner || ccb::domains::character::destination_generation( who ) != generation ) {
        return;
    }
    if( cancelled ) {
        ccb::domains::character::abort_automove( who );
        return;
    }
    if( who.pos_abs() != origin ) {
        return; // The next native route step checks displacement/ramp changes.
    }
    if( !context || context.get() != &here || !here.inbounds( target ) ) {
        ccb::domains::character::abort_automove( who );
        return;
    }
    const tripoint_bub_ms target_pos = here.get_bub( target );
    if( who.mind().activity && who.has_destination() && ccb::domains::character::get_auto_move_route( who ).front() == target_pos ) {
        return; // Native auto-mining explicitly deferred movement until its activity finishes.
    }
    if( subtile_part.first != 0 && subtile_part.second >= 0 &&
        current_subtile_part( here, who ) != subtile_part ) {
        // Sub-tile movement advanced within the same world tile; continue toward target_pos.
        if( !ccb::domains::character::defer_move( who, target_pos ) ) {
            ccb::domains::character::abort_automove( who );
        }
        return;
    }
    const bool changed = here.ter( target_pos ) != terrain || here.furn( target_pos ) != furniture ||
                         openable_vehicle_door( here, target_pos ) != vehicle_door;
    if( !changed || !ccb::domains::character::defer_move( who,  target_pos ) ) {
        ccb::domains::character::abort_automove( who );
    }
}

bool walk_move_choices::permits_theft( const vehicle &target ) const
{
    return allow_theft && std::find( theft_vehicles.begin(), theft_vehicles.end(),
                                     target.uid().get_value() ) != theft_vehicles.end();
}

bool walk_move_choices::confirms( const tripoint_abs_ms &target ) const
{
    return !destination || *destination == target;
}

void walk_move_choices::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "allow_danger", allow_danger );
    out.member( "allow_theft", allow_theft );
    out.member( "allow_swimming", allow_swimming );
    out.member( "allow_dismount", allow_dismount );
    out.member( "destination", destination );
    out.member( "theft_vehicles", theft_vehicles );
    out.end_object();
}

void walk_move_choices::deserialize( const JsonObject &data )
{
    data.read( "allow_danger", allow_danger );
    data.read( "allow_theft", allow_theft );
    data.read( "allow_swimming", allow_swimming );
    data.read( "allow_dismount", allow_dismount );
    data.read( "destination", destination );
    data.read( "theft_vehicles", theft_vehicles );
}
