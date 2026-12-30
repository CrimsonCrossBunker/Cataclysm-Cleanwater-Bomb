#include "session/multiplayer/mp_renet_transport.h"
#include "../../../rust/coop_ecs/include/ccb_coop_ffi.h"

#include <utility>

#include "session/multiplayer/mp_renet_transport_internal.h"

namespace cata_mp
{
namespace
{
static CcbCoopByteSlice byte_slice( const std::string &text )
{
    return CcbCoopByteSlice {
        internal_renet_split::bytes_or_null( text ),
        internal_renet_split::size32( text )
    };
}

static renet_tile_delta_flags to_tile_flags( const CcbCoopTileDeltaFlags &flags )
{
    return renet_tile_delta_flags {
        flags.terrain != 0,
        flags.furniture != 0,
        flags.items != 0,
        flags.fields != 0,
        flags.trap != 0,
        flags.graffiti != 0
    };
}

static renet_vehicle_delta_flags to_vehicle_flags( const CcbCoopVehicleDeltaFlags &flags )
{
    return renet_vehicle_delta_flags {
        flags.motion != 0,
        flags.identity != 0,
        flags.parts != 0,
        flags.cargo != 0,
        flags.snapshot != 0,
        flags.removed != 0
    };
}

static renet_actor_delta_flags to_actor_flags( const CcbCoopActorDeltaFlags &flags )
{
    return renet_actor_delta_flags {
        flags.identity != 0,
        flags.motion != 0,
        flags.status != 0
    };
}

static renet_item_delta_flags to_item_flags( const CcbCoopItemDeltaFlags &flags )
{
    return renet_item_delta_flags {
        flags.count != 0,
        flags.payload != 0,
        flags.rot != 0,
        flags.removed != 0
    };
}

static renet_monster_delta_flags to_monster_flags( const CcbCoopMonsterDeltaFlags &flags )
{
    return renet_monster_delta_flags {
        flags.identity != 0,
        flags.motion != 0,
        flags.status != 0,
        flags.removed != 0
    };
}

static renet_activity_delta_flags to_activity_flags( const CcbCoopActivityDeltaFlags &flags )
{
    return renet_activity_delta_flags {
        flags.activity != 0,
        flags.progress != 0,
        flags.completed != 0
    };
}
} // namespace

namespace internal_renet_split
{
const uint8_t *bytes_or_null( const std::string &text )
{
    return text.empty() ? nullptr : reinterpret_cast<const uint8_t *>( text.data() );
}

uint32_t size32( const std::string &text )
{
    return static_cast<uint32_t>( text.size() );
}

renet_mutation_queue_status to_mutation_status( const CcbCoopMutationQueueStatus &status )
{
    return renet_mutation_queue_status {
        status.available != 0,
        status.blocked != 0,
        status.pending_packets,
        status.pending_bytes,
        status.inflight_seq,
        status.pending_seq,
        status.sent_chunks,
        status.acked_chunks
    };
}

renet_tile_delta_flags submit_tile_ffi( const renet_coop_api &api, CcbCoopTransportRuntime *runtime,
                                        int32_t x, int32_t y, int32_t z, const std::string &terrain, const std::string &furniture,
                                        const std::string &items_sig, const std::string &fields_sig, const std::string &trap_sig,
                                        const std::string &graffiti_sig )
{
    return to_tile_flags( api.tile_submit( runtime, x, y, z,
                                           bytes_or_null( terrain ), size32( terrain ),
                                           bytes_or_null( furniture ), size32( furniture ),
                                           bytes_or_null( items_sig ), size32( items_sig ),
                                           bytes_or_null( fields_sig ), size32( fields_sig ),
                                           bytes_or_null( trap_sig ), size32( trap_sig ),
                                           bytes_or_null( graffiti_sig ), size32( graffiti_sig ) ) );
}

std::vector<renet_tile_delta_flags> submit_tile_batch_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, const std::vector<renet_tile_snapshot> &tiles )
{
    std::vector<CcbCoopTileSnapshotWire> wire;
    wire.reserve( tiles.size() );
    for( const renet_tile_snapshot &tile : tiles ) {
        wire.push_back( CcbCoopTileSnapshotWire {
            tile.x, tile.y, tile.z,
            byte_slice( tile.terrain ), byte_slice( tile.furniture ),
            byte_slice( tile.items_sig ), byte_slice( tile.fields_sig ),
            byte_slice( tile.trap_sig ), byte_slice( tile.graffiti_sig )
        } );
    }
    std::vector<CcbCoopTileDeltaFlags> raw( tiles.size() );
    const uint32_t written = api.tile_submit_batch( runtime, wire.data(),
                             static_cast<uint32_t>( wire.size() ), raw.data() );
    if( written != tiles.size() ) {
        return {};
    }
    std::vector<renet_tile_delta_flags> out;
    out.reserve( raw.size() );
    for( const CcbCoopTileDeltaFlags &flags : raw ) {
        out.push_back( to_tile_flags( flags ) );
    }
    return out;
}

renet_vehicle_delta_flags submit_vehicle_wire_summary_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid, int32_t x, int32_t y, int32_t z,
        int16_t face_deg, int16_t turn_dir_deg, int32_t velocity, int32_t cruise_velocity,
        const std::string &name, uint32_t parts_count, uint32_t snapshot_generation,
        const std::string &parts_sig, const std::string &cargo_sig,
        const std::string &snapshot_sig, uint32_t snapshot_bytes )
{
    return to_vehicle_flags( api.vehicle_submit_wire_summary(
                                 runtime, nid, x, y, z, face_deg, turn_dir_deg,
                                 velocity, cruise_velocity, bytes_or_null( name ), size32( name ),
                                 parts_count, snapshot_generation,
                                 bytes_or_null( parts_sig ), size32( parts_sig ),
                                 bytes_or_null( cargo_sig ), size32( cargo_sig ),
                                 bytes_or_null( snapshot_sig ), size32( snapshot_sig ),
                                 snapshot_bytes ) );
}

renet_vehicle_delta_flags submit_vehicle_motion_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid, int32_t x, int32_t y, int32_t z,
        int16_t face_deg, int16_t turn_dir_deg, int32_t velocity, int32_t cruise_velocity )
{
    return to_vehicle_flags( api.vehicle_submit_motion( runtime, nid, x, y, z, face_deg,
                             turn_dir_deg, velocity, cruise_velocity ) );
}

std::vector<bool> submit_vehicle_part_entries_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid,
        const std::vector<std::string> &part_entries, bool force_full )
{
    std::vector<CcbCoopStringSlice> slices;
    slices.reserve( part_entries.size() );
    for( const std::string &entry : part_entries ) {
        slices.push_back( CcbCoopStringSlice { bytes_or_null( entry ), size32( entry ) } );
    }
    std::vector<uint8_t> changed( part_entries.size(), 0 );
    const uint32_t written = api.vehicle_submit_part_entries(
                                 runtime, nid, slices.data(),
                                 static_cast<uint32_t>( slices.size() ),
                                 force_full ? 1 : 0, changed.data() );
    if( written != part_entries.size() ) {
        return {};
    }
    std::vector<bool> out;
    out.reserve( changed.size() );
    for( const uint8_t value : changed ) {
        out.push_back( value != 0 );
    }
    return out;
}

renet_actor_delta_flags submit_actor_basic_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint64_t nid, const std::string &name, bool is_host,
        int32_t x, int32_t y, int32_t z, int8_t facing, uint8_t move_mode, bool in_vehicle,
        bool controlling_vehicle, int32_t moves, const std::string &activity, int32_t activity_pct,
        int32_t activity_moves_total, int32_t light_milli, const std::string &bodyparts_json,
        const std::string &effects_json )
{
    return to_actor_flags( api.actor_submit_basic(
                               runtime, nid, bytes_or_null( name ), size32( name ),
                               is_host ? 1 : 0, x, y, z, facing, move_mode,
                               in_vehicle ? 1 : 0, controlling_vehicle ? 1 : 0, moves,
                               bytes_or_null( activity ), size32( activity ), activity_pct,
                               activity_moves_total, light_milli,
                               bytes_or_null( bodyparts_json ), size32( bodyparts_json ),
                               bytes_or_null( effects_json ), size32( effects_json ) ) );
}

renet_item_delta_flags submit_item_location_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint8_t location_kind, int32_t x, int32_t y, int32_t z,
        const std::string &slot, uint32_t item_count, uint32_t encoded_bytes,
        const std::string &items_sig, const std::string &rot_sig )
{
    return to_item_flags( api.item_submit_location(
                              runtime, location_kind, x, y, z,
                              bytes_or_null( slot ), size32( slot ),
                              item_count, encoded_bytes,
                              bytes_or_null( items_sig ), size32( items_sig ),
                              bytes_or_null( rot_sig ), size32( rot_sig ) ) );
}

std::vector<bool> submit_item_slot_entries_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint8_t location_kind, int32_t x, int32_t y, int32_t z,
        const std::string &slot, const std::vector<std::string> &entries, bool force_full )
{
    std::vector<CcbCoopStringSlice> slices;
    slices.reserve( entries.size() );
    for( const std::string &entry : entries ) {
        slices.push_back( CcbCoopStringSlice { bytes_or_null( entry ), size32( entry ) } );
    }
    std::vector<uint8_t> changed( entries.size(), 0 );
    const uint32_t written = api.item_submit_slot_entries(
                                 runtime, location_kind, x, y, z,
                                 bytes_or_null( slot ), size32( slot ),
                                 slices.data(), static_cast<uint32_t>( slices.size() ),
                                 force_full ? 1 : 0, changed.data() );
    if( written != entries.size() ) {
        return {};
    }
    std::vector<bool> out;
    out.reserve( changed.size() );
    for( const uint8_t value : changed ) {
        out.push_back( value != 0 );
    }
    return out;
}

renet_monster_delta_flags submit_monster_basic_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid, const std::string &species, int32_t x,
        int32_t y, int32_t z, int8_t facing, int32_t hp, int32_t speed, int8_t attitude,
        const std::string &effects_sig )
{
    return to_monster_flags( api.monster_submit_basic(
                                 runtime, nid, bytes_or_null( species ), size32( species ),
                                 x, y, z, facing, hp, speed, attitude,
                                 bytes_or_null( effects_sig ), size32( effects_sig ) ) );
}

renet_monster_delta_flags remove_monster_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid )
{
    return to_monster_flags( api.monster_remove( runtime, nid ) );
}

renet_activity_delta_flags submit_activity_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint64_t actor_id, const std::string &activity,
        int32_t pct, int32_t moves_left, int32_t moves_total, int32_t calendar_turn )
{
    return to_activity_flags( api.activity_submit(
                                  runtime, actor_id, bytes_or_null( activity ),
                                  size32( activity ), pct, moves_left, moves_total,
                                  calendar_turn ) );
}
} // namespace internal_renet_split

const char *renet_channel_name( renet_channel channel )
{
    switch( channel ) {
        case renet_channel::unreliable:
            return "Unreliable";
        case renet_channel::reliable_unordered:
            return "ReliableUnordered";
        case renet_channel::reliable_bulk:
            return "ReliableBulk";
        case renet_channel::reliable_ordered:
        default:
            return "ReliableOrdered";
    }
}

std::string renet_payload_route_label( const std::string &payload )
{
    const std::string type = internal_renet_split::json_get_str( payload, "type" );
    const std::string action = internal_renet_split::json_get_str( payload, "action" );
    if( type.empty() && action.empty() ) {
        return "type=(unknown)";
    }
    std::string label = !type.empty() ? ( "type=" + type ) : ( "action=" + action );
    if( type == "action" && !action.empty() ) {
        label += " action=" + action;
    }
    return label;
}

void renet_context::state_reset()
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( st.ensure_loaded_locked() && st.api_.state_reset != nullptr ) {
        st.api_.state_reset( st.runtime_ );
    }
}

renet_tile_delta_flags renet_context::tile_submit( int32_t x, int32_t y, int32_t z,
        const std::string &terrain, const std::string &furniture,
        const std::string &items_sig, const std::string &fields_sig,
        const std::string &trap_sig, const std::string &graffiti_sig )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.tile_submit == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_tile_ffi( st.api_, st.runtime_, x, y, z, terrain,
            furniture, items_sig, fields_sig, trap_sig, graffiti_sig );
}

std::vector<renet_tile_delta_flags> renet_context::tile_submit_batch(
    const std::vector<renet_tile_snapshot> &tiles )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( tiles.empty() || !st.ensure_loaded_locked() || st.api_.tile_submit_batch == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_tile_batch_ffi( st.api_, st.runtime_, tiles );
}

uint32_t renet_context::tile_count()
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    return ( st.runtime_ != nullptr && st.api_.tile_count != nullptr ) ?
           st.api_.tile_count( st.runtime_ ) : 0;
}

renet_vehicle_delta_flags renet_context::vehicle_submit_wire_summary( uint32_t nid,
        int32_t x, int32_t y, int32_t z, int16_t face_deg, int16_t turn_dir_deg,
        int32_t velocity, int32_t cruise_velocity, const std::string &name,
        uint32_t parts_count, uint32_t snapshot_generation,
        const std::string &parts_sig, const std::string &cargo_sig,
        const std::string &snapshot_sig, uint32_t snapshot_bytes )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.vehicle_submit_wire_summary == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_vehicle_wire_summary_ffi(
               st.api_, st.runtime_, nid, x, y, z, face_deg, turn_dir_deg, velocity,
               cruise_velocity, name, parts_count, snapshot_generation, parts_sig,
               cargo_sig, snapshot_sig, snapshot_bytes );
}

renet_vehicle_delta_flags renet_context::vehicle_submit_motion( uint32_t nid,
        int32_t x, int32_t y, int32_t z, int16_t face_deg, int16_t turn_dir_deg,
        int32_t velocity, int32_t cruise_velocity )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.vehicle_submit_motion == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_vehicle_motion_ffi(
               st.api_, st.runtime_, nid, x, y, z, face_deg, turn_dir_deg, velocity,
               cruise_velocity );
}

std::vector<bool> renet_context::vehicle_submit_part_entries( uint32_t nid,
        const std::vector<std::string> &part_entries, bool force_full )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( part_entries.empty() || !st.ensure_loaded_locked() ||
        st.api_.vehicle_submit_part_entries == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_vehicle_part_entries_ffi(
               st.api_, st.runtime_, nid, part_entries, force_full );
}

bool renet_context::vehicle_needs_snapshot( uint32_t nid, const std::string &snapshot_sig,
        bool *available )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.vehicle_needs_snapshot == nullptr ) {
        if( available != nullptr ) {
            *available = false;
        }
        return true;
    }
    if( available != nullptr ) {
        *available = true;
    }
    return st.api_.vehicle_needs_snapshot( st.runtime_, nid,
                                           internal_renet_split::bytes_or_null( snapshot_sig ),
                                           internal_renet_split::size32( snapshot_sig ) ) != 0;
}

uint32_t renet_context::vehicle_count()
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    return ( st.runtime_ != nullptr && st.api_.vehicle_count != nullptr ) ?
           st.api_.vehicle_count( st.runtime_ ) : 0;
}

std::string renet_context::vehicle_query_json( uint32_t nid )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( st.runtime_ == nullptr || st.api_.vehicle_query_json == nullptr ||
        st.api_.free_bytes == nullptr ) {
        return std::string();
    }
    return st.consume_bytes_locked( st.api_.vehicle_query_json( st.runtime_, nid ) );
}

renet_actor_delta_flags renet_context::actor_submit_basic( uint64_t nid,
        const std::string &name, bool is_host, int32_t x, int32_t y, int32_t z,
        int8_t facing, uint8_t move_mode, bool in_vehicle, bool controlling_vehicle,
        int32_t moves, const std::string &activity, int32_t activity_pct,
        int32_t activity_moves_total, int32_t light_milli,
        const std::string &bodyparts_json, const std::string &effects_json )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.actor_submit_basic == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_actor_basic_ffi(
               st.api_, st.runtime_, nid, name, is_host, x, y, z, facing, move_mode,
               in_vehicle, controlling_vehicle, moves, activity, activity_pct,
               activity_moves_total, light_milli, bodyparts_json, effects_json );
}

uint32_t renet_context::actor_count()
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    return ( st.runtime_ != nullptr && st.api_.actor_count != nullptr ) ?
           st.api_.actor_count( st.runtime_ ) : 0;
}

std::string renet_context::actor_query_json( uint64_t nid )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( st.runtime_ == nullptr || st.api_.actor_query_json == nullptr ||
        st.api_.free_bytes == nullptr ) {
        return std::string();
    }
    return st.consume_bytes_locked( st.api_.actor_query_json( st.runtime_, nid ) );
}

renet_item_delta_flags renet_context::item_submit_location( uint8_t location_kind,
        int32_t x, int32_t y, int32_t z, const std::string &slot,
        uint32_t item_count, uint32_t encoded_bytes, const std::string &items_sig,
        const std::string &rot_sig )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.item_submit_location == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_item_location_ffi(
               st.api_, st.runtime_, location_kind, x, y, z, slot, item_count,
               encoded_bytes, items_sig, rot_sig );
}

std::vector<bool> renet_context::item_submit_slot_entries( uint8_t location_kind,
        int32_t x, int32_t y, int32_t z, const std::string &slot,
        const std::vector<std::string> &entries, bool force_full )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( entries.empty() || !st.ensure_loaded_locked() ||
        st.api_.item_submit_slot_entries == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_item_slot_entries_ffi(
               st.api_, st.runtime_, location_kind, x, y, z, slot, entries, force_full );
}

uint32_t renet_context::item_count()
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    return ( st.runtime_ != nullptr && st.api_.item_count != nullptr ) ?
           st.api_.item_count( st.runtime_ ) : 0;
}

renet_monster_delta_flags renet_context::monster_submit_basic( uint32_t nid,
        const std::string &species, int32_t x, int32_t y, int32_t z, int8_t facing,
        int32_t hp, int32_t speed, int8_t attitude, const std::string &effects_sig )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.monster_submit_basic == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_monster_basic_ffi(
               st.api_, st.runtime_, nid, species, x, y, z, facing, hp, speed, attitude,
               effects_sig );
}

renet_monster_delta_flags renet_context::monster_remove( uint32_t nid )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.monster_remove == nullptr ) {
        return {};
    }
    return internal_renet_split::remove_monster_ffi( st.api_, st.runtime_, nid );
}

uint32_t renet_context::monster_count()
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    return ( st.runtime_ != nullptr && st.api_.monster_count != nullptr ) ?
           st.api_.monster_count( st.runtime_ ) : 0;
}

renet_activity_delta_flags renet_context::activity_submit( uint64_t actor_id,
        const std::string &activity, int32_t pct, int32_t moves_left,
        int32_t moves_total, int32_t calendar_turn )
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    if( !st.ensure_loaded_locked() || st.api_.activity_submit == nullptr ) {
        return {};
    }
    return internal_renet_split::submit_activity_ffi(
               st.api_, st.runtime_, actor_id, activity, pct, moves_left, moves_total,
               calendar_turn );
}

uint32_t renet_context::activity_count()
{
    impl &st = state();
    std::lock_guard<std::mutex> lock( st.mutex_ );
    return ( st.runtime_ != nullptr && st.api_.activity_count != nullptr ) ?
           st.api_.activity_count( st.runtime_ ) : 0;
}

} // namespace cata_mp
