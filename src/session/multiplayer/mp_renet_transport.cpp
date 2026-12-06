#include "session/multiplayer/mp_renet_transport.h"
#include "../../../rust/coop_ecs/include/ccb_coop_ffi.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <limits>
#include <mutex>
#include <utility>

#if defined(_WIN32)
    #include "domains/systems/platform_win.h"
#else
    #include <dlfcn.h>
    #if defined(__linux__)
        #include <unistd.h>
    #elif defined(__APPLE__)
        #include <mach-o/dyld.h>
    #endif
#endif
#include "session/multiplayer/mp_renet_transport_split_internal.h"

namespace cata_mp
{

struct renet_context::impl {
    public:
        ~impl() {
            if( runtime_ != nullptr && api_.destroy != nullptr ) {
                api_.destroy( runtime_ );
            }
#if defined(_WIN32)
            if( library_ != nullptr ) {
                FreeLibrary( library_ );
            }
#else
            if( library_ != nullptr ) {
                dlclose( library_ );
            }
#endif
        }

        void reset() {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ != nullptr && api_.destroy != nullptr ) {
                api_.destroy( runtime_ );
                runtime_ = nullptr;
            }
            last_error_cache_.clear();
        }

        bool available() {
            std::lock_guard<std::mutex> lock( mutex_ );
            return ensure_loaded_locked();
        }

        bool start_host( const std::string &bind_addr ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() ) {
                return false;
            }
            if( api_.start_host( runtime_, bind_addr.c_str() ) == 0 ) {
                last_error_cache_ = fetch_last_error_locked();
                return false;
            }
            return true;
        }

        bool start_client( const std::string &server_addr, uint64_t client_id ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() ) {
                return false;
            }
            if( api_.start_client( runtime_, server_addr.c_str(), client_id ) == 0 ) {
                last_error_cache_ = fetch_last_error_locked();
                return false;
            }
            return true;
        }

        void stop() {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ != nullptr && api_.stop != nullptr ) {
                api_.stop( runtime_ );
            }
        }

        void pump() {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ != nullptr && api_.pump != nullptr ) {
                api_.pump( runtime_ );
            }
        }

        renet_status status() {
            std::lock_guard<std::mutex> lock( mutex_ );
            renet_status out;
            if( runtime_ == nullptr || api_.status == nullptr ) {
                return out;
            }
            const CcbCoopTransportStatus raw = api_.status( runtime_ );
            out.mode = raw.mode;
            out.running = raw.running != 0;
            out.connected = raw.connected != 0;
            out.peer_count = raw.peer_count;
            return out;
        }

        bool send( uint64_t peer_id, renet_channel channel, const std::string &payload ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( payload.size() > std::numeric_limits<uint32_t>::max() || !ensure_loaded_locked() ) {
                return false;
            }
            const auto *data = reinterpret_cast<const uint8_t *>( payload.data() );
            const uint8_t ok = api_.send( runtime_, peer_id, static_cast<uint8_t>( channel ), data,
                                          static_cast<uint32_t>( payload.size() ) );
            if( ok == 0 ) {
                last_error_cache_ = fetch_last_error_locked();
            }
            return ok != 0;
        }

        renet_mutation_queue_status mutation_enqueue_batch( uint32_t seq, uint32_t grant_seq,
                const std::vector<std::string> &packets ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( packets.empty() || !ensure_loaded_locked() || api_.mutation_enqueue_batch == nullptr ) {
                return {};
            }
            std::vector<CcbCoopStringSlice> slices;
            slices.reserve( packets.size() );
            for( const std::string &packet : packets ) {
                slices.push_back( CcbCoopStringSlice {
                    internal_renet_split::bytes_or_null( packet ),
                    internal_renet_split::size32( packet )
                } );
            }
            return internal_renet_split::to_mutation_status( api_.mutation_enqueue_batch(
                        runtime_, seq, grant_seq, slices.data(),
                        static_cast<uint32_t>( slices.size() ) ) );
        }

        renet_mutation_queue_status mutation_ack( uint32_t seq ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.mutation_ack == nullptr ) {
                return {};
            }
            return internal_renet_split::to_mutation_status( api_.mutation_ack( runtime_, seq ) );
        }

        renet_mutation_queue_status mutation_status() {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ == nullptr || api_.mutation_status == nullptr ) {
                return {};
            }
            return internal_renet_split::to_mutation_status( api_.mutation_status( runtime_ ) );
        }

        std::vector<renet_packet> drain( uint32_t max_packets ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            std::vector<renet_packet> out;
            if( runtime_ == nullptr || api_.drain == nullptr || api_.free_batch == nullptr ) {
                return out;
            }
            CcbCoopIncomingBatch batch = api_.drain( runtime_, max_packets );
            out.reserve( batch.count );
            for( uint32_t i = 0; i < batch.count; ++i ) {
                const CcbCoopIncomingPacket &packet = batch.packets[i];
                renet_packet converted;
                converted.peer_id = packet.peer_id;
                converted.channel = to_channel( packet.channel );
                if( packet.data != nullptr && packet.len != 0 ) {
                    converted.payload.assign( reinterpret_cast<const char *>( packet.data ),
                                              packet.len );
                }
                out.push_back( std::move( converted ) );
            }
            api_.free_batch( batch );
            return out;
        }

        std::string last_error() {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ == nullptr || api_.last_error == nullptr || api_.free_bytes == nullptr ) {
                return last_error_cache_;
            }
            last_error_cache_ = fetch_last_error_locked();
            return last_error_cache_;
        }

        std::vector<uint64_t> connected_peers() {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ == nullptr ) {
                return {};
            }
            return internal_renet_split::parse_u64_json_list(
                       consume_bytes_locked( api_.peers_json( runtime_ ) ) );
        }

        void disconnect_peer( uint64_t peer ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ != nullptr ) {
                api_.disconnect_peer( runtime_, peer );
            }
        }

        std::string stats_json() {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ == nullptr || api_.stats_json == nullptr || api_.free_bytes == nullptr ) {
                return std::string();
            }
            return consume_bytes_locked( api_.stats_json( runtime_ ) );
        }

        std::vector<std::string> delta_packetize_object_array(
            const std::string &type, const std::string &array_member,
            const std::string &array_json, const std::string &common_fields,
            const std::string &extra_fields, uint32_t max_packet_bytes ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.delta_packetize_object_array == nullptr ||
                api_.free_bytes == nullptr ) {
                return {};
            }
            CcbCoopByteBuffer bytes = api_.delta_packetize_object_array(
                                          internal_renet_split::bytes_or_null( type ), internal_renet_split::size32( type ),
                                          internal_renet_split::bytes_or_null( array_member ), internal_renet_split::size32( array_member ),
                                          internal_renet_split::bytes_or_null( array_json ), internal_renet_split::size32( array_json ),
                                          internal_renet_split::bytes_or_null( common_fields ), internal_renet_split::size32( common_fields ),
                                          internal_renet_split::bytes_or_null( extra_fields ), internal_renet_split::size32( extra_fields ),
                                          max_packet_bytes );
            return internal_renet_split::split_newline_packets( consume_bytes_locked( bytes ) );
        }

        void state_reset() {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( ensure_loaded_locked() && api_.state_reset != nullptr ) {
                api_.state_reset( runtime_ );
            }
        }

        renet_tile_delta_flags tile_submit( int32_t x, int32_t y, int32_t z,
                                            const std::string &terrain, const std::string &furniture,
                                            const std::string &items_sig, const std::string &fields_sig,
                                            const std::string &trap_sig, const std::string &graffiti_sig ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.tile_submit == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_tile_ffi( api_, runtime_, x, y, z, terrain, furniture,
                    items_sig, fields_sig, trap_sig, graffiti_sig );
        }

        std::vector<renet_tile_delta_flags> tile_submit_batch(
            const std::vector<renet_tile_snapshot> &tiles ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( tiles.empty() || !ensure_loaded_locked() || api_.tile_submit_batch == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_tile_batch_ffi( api_, runtime_, tiles );
        }

        uint32_t tile_count() {
            std::lock_guard<std::mutex> lock( mutex_ );
            return ( runtime_ != nullptr && api_.tile_count != nullptr ) ? api_.tile_count( runtime_ ) : 0;
        }

        renet_vehicle_delta_flags vehicle_submit_wire_summary( uint32_t nid,
                int32_t x, int32_t y, int32_t z, int16_t face_deg, int16_t turn_dir_deg,
                int32_t velocity, int32_t cruise_velocity, const std::string &name,
                uint32_t parts_count, uint32_t snapshot_generation,
                const std::string &parts_sig, const std::string &cargo_sig,
                const std::string &snapshot_sig, uint32_t snapshot_bytes ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.vehicle_submit_wire_summary == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_vehicle_wire_summary_ffi(
                       api_, runtime_, nid, x, y, z, face_deg, turn_dir_deg, velocity,
                       cruise_velocity, name, parts_count, snapshot_generation, parts_sig,
                       cargo_sig, snapshot_sig, snapshot_bytes );
        }

        renet_vehicle_delta_flags vehicle_submit_motion( uint32_t nid,
                int32_t x, int32_t y, int32_t z, int16_t face_deg, int16_t turn_dir_deg,
                int32_t velocity, int32_t cruise_velocity ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.vehicle_submit_motion == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_vehicle_motion_ffi(
                       api_, runtime_, nid, x, y, z, face_deg, turn_dir_deg, velocity, cruise_velocity );
        }

        std::vector<bool> vehicle_submit_part_entries( uint32_t nid,
                const std::vector<std::string> &part_entries, bool force_full ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( part_entries.empty() || !ensure_loaded_locked() ||
                api_.vehicle_submit_part_entries == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_vehicle_part_entries_ffi(
                       api_, runtime_, nid, part_entries, force_full );
        }

        bool vehicle_needs_snapshot( uint32_t nid, const std::string &snapshot_sig,
                                     bool *available ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.vehicle_needs_snapshot == nullptr ) {
                if( available != nullptr ) {
                    *available = false;
                }
                return true;
            }
            if( available != nullptr ) {
                *available = true;
            }
            return api_.vehicle_needs_snapshot( runtime_, nid,
                    internal_renet_split::bytes_or_null( snapshot_sig ),
                    internal_renet_split::size32( snapshot_sig ) ) != 0;
        }

        uint32_t vehicle_count() {
            std::lock_guard<std::mutex> lock( mutex_ );
            return ( runtime_ != nullptr && api_.vehicle_count != nullptr ) ? api_.vehicle_count( runtime_ ) : 0;
        }

        std::string vehicle_query_json( uint32_t nid ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ == nullptr || api_.vehicle_query_json == nullptr || api_.free_bytes == nullptr ) {
                return std::string();
            }
            return consume_bytes_locked( api_.vehicle_query_json( runtime_, nid ) );
        }

        renet_actor_delta_flags actor_submit_basic( uint64_t nid, const std::string &name,
                bool is_host, int32_t x, int32_t y, int32_t z, int8_t facing, uint8_t move_mode,
                bool in_vehicle, bool controlling_vehicle, int32_t moves,
                const std::string &activity, int32_t activity_pct, int32_t activity_moves_total,
                int32_t light_milli, const std::string &bodyparts_json,
                const std::string &effects_json ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.actor_submit_basic == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_actor_basic_ffi(
                       api_, runtime_, nid, name, is_host, x, y, z, facing, move_mode,
                       in_vehicle, controlling_vehicle, moves, activity, activity_pct,
                       activity_moves_total, light_milli, bodyparts_json, effects_json );
        }

        uint32_t actor_count() {
            std::lock_guard<std::mutex> lock( mutex_ );
            return ( runtime_ != nullptr && api_.actor_count != nullptr ) ? api_.actor_count( runtime_ ) : 0;
        }

        std::string actor_query_json( uint64_t nid ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( runtime_ == nullptr || api_.actor_query_json == nullptr || api_.free_bytes == nullptr ) {
                return std::string();
            }
            return consume_bytes_locked( api_.actor_query_json( runtime_, nid ) );
        }

        renet_item_delta_flags item_submit_location( uint8_t location_kind,
                int32_t x, int32_t y, int32_t z, const std::string &slot,
                uint32_t item_count, uint32_t encoded_bytes, const std::string &items_sig,
                const std::string &rot_sig ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.item_submit_location == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_item_location_ffi(
                       api_, runtime_, location_kind, x, y, z, slot, item_count,
                       encoded_bytes, items_sig, rot_sig );
        }

        std::vector<bool> item_submit_slot_entries( uint8_t location_kind,
                int32_t x, int32_t y, int32_t z, const std::string &slot,
                const std::vector<std::string> &entries, bool force_full ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( entries.empty() || !ensure_loaded_locked() || api_.item_submit_slot_entries == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_item_slot_entries_ffi(
                       api_, runtime_, location_kind, x, y, z, slot, entries, force_full );
        }

        uint32_t item_count() {
            std::lock_guard<std::mutex> lock( mutex_ );
            return ( runtime_ != nullptr && api_.item_count != nullptr ) ? api_.item_count( runtime_ ) : 0;
        }

        renet_monster_delta_flags monster_submit_basic( uint32_t nid,
                const std::string &species, int32_t x, int32_t y, int32_t z, int8_t facing,
                int32_t hp, int32_t speed, int8_t attitude, const std::string &effects_sig ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.monster_submit_basic == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_monster_basic_ffi(
                       api_, runtime_, nid, species, x, y, z, facing, hp, speed, attitude, effects_sig );
        }

        uint32_t monster_count() {
            std::lock_guard<std::mutex> lock( mutex_ );
            return ( runtime_ != nullptr && api_.monster_count != nullptr ) ? api_.monster_count( runtime_ ) : 0;
        }

        renet_monster_delta_flags monster_remove( uint32_t nid ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.monster_remove == nullptr ) {
                return {};
            }
            return internal_renet_split::remove_monster_ffi( api_, runtime_, nid );
        }

        renet_activity_delta_flags activity_submit( uint64_t actor_id,
                const std::string &activity, int32_t pct, int32_t moves_left,
                int32_t moves_total, int32_t calendar_turn ) {
            std::lock_guard<std::mutex> lock( mutex_ );
            if( !ensure_loaded_locked() || api_.activity_submit == nullptr ) {
                return {};
            }
            return internal_renet_split::submit_activity_ffi(
                       api_, runtime_, actor_id, activity, pct, moves_left, moves_total, calendar_turn );
        }

        uint32_t activity_count() {
            std::lock_guard<std::mutex> lock( mutex_ );
            return ( runtime_ != nullptr && api_.activity_count != nullptr ) ? api_.activity_count( runtime_ ) : 0;
        }

    private:
        bool ensure_loaded_locked() {
            if( runtime_ != nullptr ) {
                return true;
            }
            if( library_ == nullptr &&
                !internal_renet_split::load_coop_library( library_, last_error_cache_ ) ) {
                return false;
            }

            if( !internal_renet_split::load_coop_symbols( library_, api_, last_error_cache_ ) ) {
                return false;
            }
            runtime_ = api_.create();
            if( runtime_ == nullptr ) {
                last_error_cache_ = "ccb_coop_transport_create returned null";
                return false;
            }
            return true;
        }

        std::string consume_bytes_locked( CcbCoopByteBuffer bytes ) {
            std::string out;
            if( bytes.data != nullptr && bytes.len != 0 ) {
                out.assign( reinterpret_cast<const char *>( bytes.data ), bytes.len );
            }
            api_.free_bytes( bytes );
            return out;
        }

        std::string fetch_last_error_locked() {
            if( runtime_ == nullptr || api_.last_error == nullptr || api_.free_bytes == nullptr ) {
                return last_error_cache_;
            }
            std::string out = consume_bytes_locked( api_.last_error( runtime_ ) );
            return out.empty() ? last_error_cache_ : out;
        }

        static renet_channel to_channel( uint8_t channel ) {
            switch( channel ) {
                case 0:
                    return renet_channel::unreliable;
                case 1:
                    return renet_channel::reliable_unordered;
                case 3:
                    return renet_channel::reliable_bulk;
                case 2:
                default:
                    return renet_channel::reliable_ordered;
            }
        }

        std::mutex mutex_;
        internal_renet_split::library_handle library_ = nullptr;
        CcbCoopTransportRuntime *runtime_ = nullptr;
        std::string last_error_cache_;
        internal_renet_split::renet_coop_api api_;
};

renet_context::renet_context() : impl_( std::make_unique<impl>() ) {}
renet_context::~renet_context() = default;

renet_context::impl &renet_context::state()
{
    return *impl_;
}

void renet_context::reset()
{
    impl_->reset();
}

bool renet_context::available()
{
    return state().available();
}

std::vector<uint64_t> renet_context::connected_peers()
{
    return state().connected_peers();
}

void renet_context::disconnect_peer( uint64_t peer )
{
    state().disconnect_peer( peer );
}

bool renet_context::start_host( const std::string &bind_addr )
{
    return state().start_host( bind_addr );
}

bool renet_context::start_client( const std::string &server_addr, uint64_t client_id )
{
    return state().start_client( server_addr, client_id );
}

void renet_context::stop()
{
    state().stop();
}

void renet_context::pump()
{
    state().pump();
}

renet_status renet_context::status()
{
    return state().status();
}

bool renet_context::send( uint64_t peer_id, renet_channel channel, const std::string &payload )
{
    return state().send( peer_id, channel, payload );
}

renet_mutation_queue_status renet_context::mutation_enqueue_batch( uint32_t seq, uint32_t grant_seq,
        const std::vector<std::string> &packets )
{
    return state().mutation_enqueue_batch( seq, grant_seq, packets );
}

renet_mutation_queue_status renet_context::mutation_ack( uint32_t seq )
{
    return state().mutation_ack( seq );
}

renet_mutation_queue_status renet_context::mutation_status()
{
    return state().mutation_status();
}

std::vector<renet_packet> renet_context::drain( uint32_t max_packets )
{
    return state().drain( max_packets );
}

std::string renet_context::last_error()
{
    return state().last_error();
}

std::string renet_context::stats_json()
{
    return state().stats_json();
}

std::vector<std::string> renet_context::delta_packetize_object_array( const std::string &type,
        const std::string &array_member, const std::string &array_json,
        const std::string &common_fields, const std::string &extra_fields,
        uint32_t max_packet_bytes )
{
    return state().delta_packetize_object_array( type, array_member, array_json,
            common_fields, extra_fields, max_packet_bytes );
}

void renet_context::state_reset()
{
    state().state_reset();
}

renet_tile_delta_flags renet_context::tile_submit( int32_t x, int32_t y, int32_t z,
        const std::string &terrain, const std::string &furniture,
        const std::string &items_sig, const std::string &fields_sig,
        const std::string &trap_sig, const std::string &graffiti_sig )
{
    return state().tile_submit( x, y, z, terrain, furniture, items_sig, fields_sig,
                                trap_sig, graffiti_sig );
}

std::vector<renet_tile_delta_flags> renet_context::tile_submit_batch(
    const std::vector<renet_tile_snapshot> &tiles )
{
    return state().tile_submit_batch( tiles );
}

uint32_t renet_context::tile_count()
{
    return state().tile_count();
}

renet_vehicle_delta_flags renet_context::vehicle_submit_wire_summary( uint32_t nid,
        int32_t x, int32_t y, int32_t z, int16_t face_deg, int16_t turn_dir_deg,
        int32_t velocity, int32_t cruise_velocity, const std::string &name,
        uint32_t parts_count, uint32_t snapshot_generation,
        const std::string &parts_sig, const std::string &cargo_sig,
        const std::string &snapshot_sig, uint32_t snapshot_bytes )
{
    return state().vehicle_submit_wire_summary( nid, x, y, z, face_deg, turn_dir_deg,
            velocity, cruise_velocity, name, parts_count, snapshot_generation,
            parts_sig, cargo_sig, snapshot_sig, snapshot_bytes );
}

renet_vehicle_delta_flags renet_context::vehicle_submit_motion( uint32_t nid,
        int32_t x, int32_t y, int32_t z, int16_t face_deg, int16_t turn_dir_deg,
        int32_t velocity, int32_t cruise_velocity )
{
    return state().vehicle_submit_motion( nid, x, y, z, face_deg, turn_dir_deg,
                                          velocity, cruise_velocity );
}

std::vector<bool> renet_context::vehicle_submit_part_entries( uint32_t nid,
        const std::vector<std::string> &part_entries, bool force_full )
{
    return state().vehicle_submit_part_entries( nid, part_entries, force_full );
}

bool renet_context::vehicle_needs_snapshot( uint32_t nid, const std::string &snapshot_sig,
        bool *available )
{
    return state().vehicle_needs_snapshot( nid, snapshot_sig, available );
}

uint32_t renet_context::vehicle_count()
{
    return state().vehicle_count();
}

std::string renet_context::vehicle_query_json( uint32_t nid )
{
    return state().vehicle_query_json( nid );
}

renet_actor_delta_flags renet_context::actor_submit_basic( uint64_t nid,
        const std::string &name, bool is_host, int32_t x, int32_t y, int32_t z,
        int8_t facing, uint8_t move_mode, bool in_vehicle, bool controlling_vehicle,
        int32_t moves, const std::string &activity, int32_t activity_pct,
        int32_t activity_moves_total, int32_t light_milli,
        const std::string &bodyparts_json, const std::string &effects_json )
{
    return state().actor_submit_basic( nid, name, is_host, x, y, z, facing, move_mode,
                                       in_vehicle, controlling_vehicle, moves, activity,
                                       activity_pct, activity_moves_total, light_milli,
                                       bodyparts_json, effects_json );
}

uint32_t renet_context::actor_count()
{
    return state().actor_count();
}

std::string renet_context::actor_query_json( uint64_t nid )
{
    return state().actor_query_json( nid );
}

renet_item_delta_flags renet_context::item_submit_location( uint8_t location_kind,
        int32_t x, int32_t y, int32_t z, const std::string &slot,
        uint32_t item_count, uint32_t encoded_bytes, const std::string &items_sig,
        const std::string &rot_sig )
{
    return state().item_submit_location( location_kind, x, y, z, slot, item_count,
                                         encoded_bytes, items_sig, rot_sig );
}

std::vector<bool> renet_context::item_submit_slot_entries( uint8_t location_kind,
        int32_t x, int32_t y, int32_t z, const std::string &slot,
        const std::vector<std::string> &entries, bool force_full )
{
    return state().item_submit_slot_entries( location_kind, x, y, z, slot, entries,
            force_full );
}

uint32_t renet_context::item_count()
{
    return state().item_count();
}

renet_monster_delta_flags renet_context::monster_submit_basic( uint32_t nid,
        const std::string &species, int32_t x, int32_t y, int32_t z, int8_t facing,
        int32_t hp, int32_t speed, int8_t attitude, const std::string &effects_sig )
{
    return state().monster_submit_basic( nid, species, x, y, z, facing, hp, speed,
                                         attitude, effects_sig );
}

renet_monster_delta_flags renet_context::monster_remove( uint32_t nid )
{
    return state().monster_remove( nid );
}

uint32_t renet_context::monster_count()
{
    return state().monster_count();
}

renet_activity_delta_flags renet_context::activity_submit( uint64_t actor_id,
        const std::string &activity, int32_t pct, int32_t moves_left,
        int32_t moves_total, int32_t calendar_turn )
{
    return state().activity_submit( actor_id, activity, pct, moves_left, moves_total,
                                    calendar_turn );
}

uint32_t renet_context::activity_count()
{
    return state().activity_count();
}

} // namespace cata_mp
