#pragma once

#include <cstdint> // IWYU pragma: export
#include <mutex> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "../../../rust/coop_ecs/include/ccb_coop_ffi.h" // IWYU pragma: export
#include "session/multiplayer/mp_renet_transport.h" // IWYU pragma: export

#if defined(_WIN32)
    #include "domains/systems/platform_win.h" // IWYU pragma: export
#endif

namespace cata_mp::internal_renet_split
{
#if defined(_WIN32)
    using library_handle = HMODULE;
#else
    using library_handle = void *;
#endif

using create_fn = CcbCoopTransportRuntime * ( * )();
using destroy_fn = void ( * )( CcbCoopTransportRuntime * );
using start_host_fn = uint8_t ( * )( CcbCoopTransportRuntime *, const char * );
using start_client_fn = uint8_t ( * )( CcbCoopTransportRuntime *, const char *, uint64_t );
using stop_fn = void ( * )( CcbCoopTransportRuntime * );
using pump_fn = void ( * )( CcbCoopTransportRuntime * );
using status_fn = CcbCoopTransportStatus( * )( const CcbCoopTransportRuntime * );
using send_fn = uint8_t ( * )( CcbCoopTransportRuntime *, uint64_t, uint8_t, const uint8_t *,
                               uint32_t );
using mutation_enqueue_batch_fn = CcbCoopMutationQueueStatus( * )( CcbCoopTransportRuntime *,
                                  uint32_t, uint32_t, const CcbCoopStringSlice *, uint32_t );
using mutation_ack_fn = CcbCoopMutationQueueStatus( * )( CcbCoopTransportRuntime *, uint32_t );
using mutation_status_fn = CcbCoopMutationQueueStatus( * )( const CcbCoopTransportRuntime * );
using drain_fn = CcbCoopIncomingBatch( * )( CcbCoopTransportRuntime *, uint32_t );
using free_batch_fn = void ( * )( CcbCoopIncomingBatch );
using last_error_fn = CcbCoopByteBuffer( * )( const CcbCoopTransportRuntime * );
using stats_json_fn = CcbCoopByteBuffer( * )( const CcbCoopTransportRuntime * );
using delta_packetize_object_array_fn = CcbCoopByteBuffer( * )(
        const uint8_t *, uint32_t, const uint8_t *, uint32_t, const uint8_t *, uint32_t,
        const uint8_t *, uint32_t, const uint8_t *, uint32_t, uint32_t );
using free_bytes_fn = void ( * )( CcbCoopByteBuffer );
using state_reset_fn = void ( * )( CcbCoopTransportRuntime * );
using tile_submit_fn = CcbCoopTileDeltaFlags( * )( CcbCoopTransportRuntime *, int32_t, int32_t,
                       int32_t, const uint8_t *, uint32_t, const uint8_t *, uint32_t,
                       const uint8_t *, uint32_t, const uint8_t *, uint32_t,
                       const uint8_t *, uint32_t, const uint8_t *, uint32_t );
using tile_submit_batch_fn = uint32_t ( * )( CcbCoopTransportRuntime *,
                             const CcbCoopTileSnapshotWire *, uint32_t,
                             CcbCoopTileDeltaFlags * );
using tile_count_fn = uint32_t ( * )( const CcbCoopTransportRuntime * );
using vehicle_submit_wire_summary_fn = CcbCoopVehicleDeltaFlags( * )(
        CcbCoopTransportRuntime *, uint32_t, int32_t, int32_t, int32_t, int16_t, int16_t,
        int32_t, int32_t, const uint8_t *, uint32_t, uint32_t, uint32_t,
        const uint8_t *, uint32_t, const uint8_t *, uint32_t, const uint8_t *, uint32_t,
        uint32_t );
using vehicle_submit_motion_fn = CcbCoopVehicleDeltaFlags( * )( CcbCoopTransportRuntime *,
                                 uint32_t, int32_t, int32_t, int32_t, int16_t, int16_t,
                                 int32_t, int32_t );
using vehicle_submit_part_entries_fn = uint32_t ( * )( CcbCoopTransportRuntime *, uint32_t,
                                       const CcbCoopStringSlice *, uint32_t, uint8_t,
                                       uint8_t * );
using vehicle_needs_snapshot_fn = uint8_t ( * )( const CcbCoopTransportRuntime *, uint32_t,
                                  const uint8_t *, uint32_t );
using vehicle_count_fn = uint32_t ( * )( const CcbCoopTransportRuntime * );
using vehicle_query_json_fn = CcbCoopByteBuffer( * )( const CcbCoopTransportRuntime *, uint32_t );
using actor_submit_basic_fn = CcbCoopActorDeltaFlags( * )( CcbCoopTransportRuntime *, uint64_t,
                              const uint8_t *, uint32_t, uint8_t, int32_t, int32_t, int32_t,
                              int8_t, uint8_t, uint8_t, uint8_t, int32_t, const uint8_t *,
                              uint32_t, int32_t, int32_t, int32_t, const uint8_t *, uint32_t,
                              const uint8_t *, uint32_t );
using actor_count_fn = uint32_t ( * )( const CcbCoopTransportRuntime * );
using actor_query_json_fn = CcbCoopByteBuffer( * )( const CcbCoopTransportRuntime *, uint64_t );
using item_submit_location_fn = CcbCoopItemDeltaFlags( * )( CcbCoopTransportRuntime *,
                                uint8_t, int32_t, int32_t, int32_t, const uint8_t *, uint32_t,
                                uint32_t, uint32_t, const uint8_t *, uint32_t, const uint8_t *,
                                uint32_t );
using item_submit_slot_entries_fn = uint32_t ( * )( CcbCoopTransportRuntime *, uint8_t,
                                    int32_t, int32_t, int32_t, const uint8_t *, uint32_t,
                                    const CcbCoopStringSlice *, uint32_t, uint8_t,
                                    uint8_t * );
using item_count_fn = uint32_t ( * )( const CcbCoopTransportRuntime * );
using monster_submit_basic_fn = CcbCoopMonsterDeltaFlags( * )( CcbCoopTransportRuntime *,
                                uint32_t, const uint8_t *, uint32_t, int32_t, int32_t, int32_t,
                                int8_t, int32_t, int32_t, int8_t, const uint8_t *, uint32_t );
using monster_remove_fn = CcbCoopMonsterDeltaFlags( * )( CcbCoopTransportRuntime *, uint32_t );
using monster_count_fn = uint32_t ( * )( const CcbCoopTransportRuntime * );
using activity_submit_fn = CcbCoopActivityDeltaFlags( * )( CcbCoopTransportRuntime *,
                           uint64_t, const uint8_t *, uint32_t, int32_t, int32_t, int32_t,
                           int32_t );
using activity_count_fn = uint32_t ( * )( const CcbCoopTransportRuntime * );

struct renet_coop_api {
    decltype( &ccb_coop_abi_version ) abi_version = nullptr;
    decltype( &ccb_coop_transport_peers_json ) peers_json = nullptr;
    decltype( &ccb_coop_transport_disconnect_peer ) disconnect_peer = nullptr;
    create_fn create = nullptr;
    destroy_fn destroy = nullptr;
    start_host_fn start_host = nullptr;
    start_client_fn start_client = nullptr;
    stop_fn stop = nullptr;
    pump_fn pump = nullptr;
    status_fn status = nullptr;
    send_fn send = nullptr;
    mutation_enqueue_batch_fn mutation_enqueue_batch = nullptr;
    mutation_ack_fn mutation_ack = nullptr;
    mutation_status_fn mutation_status = nullptr;
    drain_fn drain = nullptr;
    free_batch_fn free_batch = nullptr;
    last_error_fn last_error = nullptr;
    stats_json_fn stats_json = nullptr;
    delta_packetize_object_array_fn delta_packetize_object_array = nullptr;
    free_bytes_fn free_bytes = nullptr;
    state_reset_fn state_reset = nullptr;
    tile_submit_fn tile_submit = nullptr;
    tile_submit_batch_fn tile_submit_batch = nullptr;
    tile_count_fn tile_count = nullptr;
    vehicle_submit_wire_summary_fn vehicle_submit_wire_summary = nullptr;
    vehicle_submit_motion_fn vehicle_submit_motion = nullptr;
    vehicle_submit_part_entries_fn vehicle_submit_part_entries = nullptr;
    vehicle_needs_snapshot_fn vehicle_needs_snapshot = nullptr;
    vehicle_count_fn vehicle_count = nullptr;
    vehicle_query_json_fn vehicle_query_json = nullptr;
    actor_submit_basic_fn actor_submit_basic = nullptr;
    actor_count_fn actor_count = nullptr;
    actor_query_json_fn actor_query_json = nullptr;
    item_submit_location_fn item_submit_location = nullptr;
    item_submit_slot_entries_fn item_submit_slot_entries = nullptr;
    item_count_fn item_count = nullptr;
    monster_submit_basic_fn monster_submit_basic = nullptr;
    monster_remove_fn monster_remove = nullptr;
    monster_count_fn monster_count = nullptr;
    activity_submit_fn activity_submit = nullptr;
    activity_count_fn activity_count = nullptr;
};

const uint8_t *bytes_or_null( const std::string &text );
uint32_t size32( const std::string &text );
renet_mutation_queue_status to_mutation_status( const CcbCoopMutationQueueStatus &status );
bool load_coop_library( library_handle &library, std::string &last_error_cache );
void unload_coop_library( library_handle &library );
bool load_coop_symbols( library_handle library, renet_coop_api &api,
                        std::string &last_error_cache );
std::vector<uint64_t> parse_u64_json_list( const std::string &json );
std::vector<std::string> split_newline_packets( const std::string &joined );
std::string json_get_str( const std::string &json, const std::string &key );
renet_tile_delta_flags submit_tile_ffi( const renet_coop_api &api, CcbCoopTransportRuntime *runtime,
                                        int32_t x, int32_t y, int32_t z, const std::string &terrain, const std::string &furniture,
                                        const std::string &items_sig, const std::string &fields_sig, const std::string &trap_sig,
                                        const std::string &graffiti_sig );
std::vector<renet_tile_delta_flags> submit_tile_batch_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, const std::vector<renet_tile_snapshot> &tiles );
renet_vehicle_delta_flags submit_vehicle_wire_summary_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid, int32_t x, int32_t y, int32_t z,
        int16_t face_deg, int16_t turn_dir_deg, int32_t velocity, int32_t cruise_velocity,
        const std::string &name, uint32_t parts_count, uint32_t snapshot_generation,
        const std::string &parts_sig, const std::string &cargo_sig,
        const std::string &snapshot_sig, uint32_t snapshot_bytes );
renet_vehicle_delta_flags submit_vehicle_motion_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid, int32_t x, int32_t y, int32_t z,
        int16_t face_deg, int16_t turn_dir_deg, int32_t velocity, int32_t cruise_velocity );
std::vector<bool> submit_vehicle_part_entries_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid,
        const std::vector<std::string> &part_entries, bool force_full );
renet_actor_delta_flags submit_actor_basic_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint64_t nid, const std::string &name, bool is_host,
        int32_t x, int32_t y, int32_t z, int8_t facing, uint8_t move_mode, bool in_vehicle,
        bool controlling_vehicle, int32_t moves, const std::string &activity, int32_t activity_pct,
        int32_t activity_moves_total, int32_t light_milli, const std::string &bodyparts_json,
        const std::string &effects_json );
renet_item_delta_flags submit_item_location_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint8_t location_kind, int32_t x, int32_t y, int32_t z,
        const std::string &slot, uint32_t item_count, uint32_t encoded_bytes,
        const std::string &items_sig, const std::string &rot_sig );
std::vector<bool> submit_item_slot_entries_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint8_t location_kind, int32_t x, int32_t y, int32_t z,
        const std::string &slot, const std::vector<std::string> &entries, bool force_full );
renet_monster_delta_flags submit_monster_basic_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid, const std::string &species, int32_t x,
        int32_t y, int32_t z, int8_t facing, int32_t hp, int32_t speed, int8_t attitude,
        const std::string &effects_sig );
renet_monster_delta_flags remove_monster_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint32_t nid );
renet_activity_delta_flags submit_activity_ffi( const renet_coop_api &api,
        CcbCoopTransportRuntime *runtime, uint64_t actor_id, const std::string &activity,
        int32_t pct, int32_t moves_left, int32_t moves_total, int32_t calendar_turn );
} // namespace cata_mp::internal_renet_split

namespace cata_mp
{
struct renet_context::impl {
    public:
        ~impl();
        void reset();
        bool available();
        bool start_host( const std::string &bind_addr );
        bool start_client( const std::string &server_addr, uint64_t client_id );
        void stop();
        void pump();
        renet_status status();
        bool send( uint64_t peer_id, renet_channel channel, const std::string &payload );
        renet_mutation_queue_status mutation_enqueue_batch( uint32_t seq, uint32_t grant_seq,
                const std::vector<std::string> &packets );
        renet_mutation_queue_status mutation_ack( uint32_t seq );
        renet_mutation_queue_status mutation_status();
        std::vector<renet_packet> drain( uint32_t max_packets );
        std::string last_error();
        std::vector<uint64_t> connected_peers();
        void disconnect_peer( uint64_t peer );
        std::string stats_json();
        std::vector<std::string> delta_packetize_object_array(
            const std::string &type, const std::string &array_member,
            const std::string &array_json, const std::string &common_fields,
            const std::string &extra_fields, uint32_t max_packet_bytes );

    private:
        friend class renet_context;
        bool ensure_loaded_locked();
        std::string consume_bytes_locked( CcbCoopByteBuffer bytes );
        std::string fetch_last_error_locked();
        static renet_channel to_channel( uint8_t channel );

        std::mutex mutex_;
        internal_renet_split::library_handle library_ = nullptr;
        CcbCoopTransportRuntime *runtime_ = nullptr;
        std::string last_error_cache_;
        internal_renet_split::renet_coop_api api_;
};
} // namespace cata_mp
