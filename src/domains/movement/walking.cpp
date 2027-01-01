#include "domains/movement/walking.h"

#include <algorithm>
#include <cstdlib>

#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/int_id.h"
#include "domains/items/item_uid.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "activities/player_activity.h"
#include "domains/systems/safe_reference.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/character/char_movement_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

static bool is_near_subtile_vehicle( const map &here, const vehicle &v,
                                     const tripoint_bub_ms &a, const tripoint_bub_ms &b )
{
    if( !v.is_subtile() ) {
        return false;
    }
    const tripoint_bub_ms orig = v.pos_bub( here );
    const int scale = std::max( 1, v.grid_scale );
    const int rad_x = std::max( std::abs( v.mount_min.x() ), std::abs( v.mount_max.x() ) );
    const int rad_y = std::max( std::abs( v.mount_min.y() ), std::abs( v.mount_max.y() ) );
    const int max_rad = ( rad_x + rad_y ) / scale + 4;
    return std::max( std::abs( a.x() - orig.x() ), std::abs( a.y() - orig.y() ) ) <= max_rad ||
           std::max( std::abs( b.x() - orig.x() ), std::abs( b.y() - orig.y() ) ) <= max_rad;
}

static void mix_subtile_hash( uint64_t &hash, const uint64_t val )
{
    hash ^= val + 0x9e3779b97f4a7c15ULL + ( hash << 6 ) + ( hash >> 2 );
}

static bool scan_subtile_openables_on_z( const map &here, const int z, const bool require_multi_z,
        const tripoint_bub_ms &who_pos, const tripoint_bub_ms &target, uint64_t &subtile_hash )
{
    const level_cache *const zcache = here.get_cache_lazy( z );
    if( zcache == nullptr ) {
        return false;
    }
    bool found = false;
    for( const vehicle *const v : zcache->vehicle_list ) {
        if( v == nullptr || ( require_multi_z && !v->has_multi_z_parts ) ||
            !is_near_subtile_vehicle( here, *v, who_pos, target ) ) {
            continue;
        }
        found = true;
        mix_subtile_hash( subtile_hash, static_cast<uint64_t>( v->uid().get_value() ) );
        mix_subtile_hash( subtile_hash, v->map_cache_revision );
        uint64_t open_count = 0;
        uint64_t locked_count = 0;
        for( int idx = 0; idx < v->part_count(); ++idx ) {
            const vehicle_part &vp = v->part( idx );
            if( vp.removed || vp.is_fake || !vp.is_available() ||
                !vp.info().has_flag( VPFLAG_OPENABLE ) ) {
                continue;
            }
            if( vp.open != 0 ) {
                ++open_count;
                mix_subtile_hash( subtile_hash, static_cast<uint64_t>( idx ) * 3ULL + 1ULL );
            }
            if( vp.locked ) {
                ++locked_count;
                mix_subtile_hash( subtile_hash, static_cast<uint64_t>( idx ) * 3ULL + 2ULL );
            }
        }
        mix_subtile_hash( subtile_hash, ( open_count << 32 ) | locked_count );
    }
    return found;
}

static std::pair<int64_t, int64_t> openable_vehicle_door( map &here, const Character &who,
        const tripoint_bub_ms &target )
{
    const tripoint_bub_ms who_pos = who.pos_bub( here );
    int64_t veh_uid = 0;
    int64_t part_uid = 0;
    if( const optional_vpart_position vp = here.veh_at( target ) ) {
        vehicle &veh = vp->vehicle();
        const bool outside = veh.is_subtile()
                             ? ( veh.find_passenger_part( who ) < 0 )
                             : ( veh_pointer_or_null( here.veh_at( who_pos ) ) != &veh );
        const int part = ccb::domains::vehicles::interaction::next_part_to_open(
                             veh, vp->part_index(), outside, false );
        veh_uid = veh.uid().get_value();
        part_uid = part < 0 ? 0 : veh.part( part ).get_base().uid().get_value();
    }

    uint64_t subtile_hash = 0;
    bool has_nearby_subtile = false;
    const int z_min = std::max( -OVERMAP_DEPTH, std::min( target.z(), who_pos.z() ) - 1 );
    const int z_max = std::min( OVERMAP_HEIGHT, std::max( target.z(), who_pos.z() ) + 1 );
    for( int z = z_min; z <= z_max; ++z ) {
        const bool require_multi_z = ( z != target.z() && z != who_pos.z() );
        has_nearby_subtile |= scan_subtile_openables_on_z(
                                  here, z, require_multi_z, who_pos, target, subtile_hash );
    }
    if( has_nearby_subtile ) {
        mix_subtile_hash( subtile_hash, static_cast<uint64_t>( part_uid ) );
        return { veh_uid != 0 ? veh_uid : -1, static_cast<int64_t>( subtile_hash ) };
    }
    return { veh_uid, part_uid };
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
    return automove_step{
        who.getID(), ccb::domains::character::destination_generation( who ),
        who.pos_abs(), target, here.get_context_reference(),
        here.ter( target_pos ), here.furn( target_pos ),
        openable_vehicle_door( here, who, target_pos ),
        current_subtile_part( here, who )
    };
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
    if( who.mind().activity && who.has_destination() &&
        ccb::domains::character::get_auto_move_route( who ).front() == target_pos ) {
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
                         openable_vehicle_door( here, who, target_pos ) != vehicle_door;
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
