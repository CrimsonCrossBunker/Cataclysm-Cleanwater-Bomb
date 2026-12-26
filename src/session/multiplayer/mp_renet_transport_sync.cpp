#include "session/multiplayer/mp_renet_transport.h"
#include "../../../rust/coop_ecs/include/ccb_coop_ffi.h"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <filesystem>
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
#include "session/multiplayer/mp_renet_transport_internal.h"

namespace cata_mp
{
namespace
{
static size_t skip_json_ws( const std::string &json, size_t pos )
{
    while( pos < json.size() && ( json[pos] == ' ' || json[pos] == '\n' ||
                                  json[pos] == '\r' || json[pos] == '\t' ) ) {
        ++pos;
    }
    return pos;
}

static bool read_json_string( const std::string &json, size_t &pos, std::string &out )
{
    out.clear();
    while( pos < json.size() ) {
        const char ch = json[pos++];
        if( ch == '"' ) {
            return true;
        }
        if( ch == '\\' ) {
            if( pos >= json.size() ) {
                return false;
            }
            const char escaped = json[pos++];
            switch( escaped ) {
                case '"':
                case '\\':
                case '/':
                    out.push_back( escaped );
                    break;
                case 'b':
                    out.push_back( '\b' );
                    break;
                case 'f':
                    out.push_back( '\f' );
                    break;
                case 'n':
                    out.push_back( '\n' );
                    break;
                case 'r':
                    out.push_back( '\r' );
                    break;
                case 't':
                    out.push_back( '\t' );
                    break;
                case 'u':
                    // Message type keys are ASCII; skip Unicode escape digits.
                    pos = std::min( json.size(), pos + 4 );
                    break;
                default:
                    out.push_back( escaped );
                    break;
            }
        } else {
            out.push_back( ch );
        }
    }
    return false;
}

static std::string json_get_str( const std::string &json, const std::string &key )
{
    size_t pos = 0;
    int depth = 0;

    while( pos < json.size() ) {
        const char ch = json[pos];
        if( ch == '"' ) {
            ++pos;
            std::string name;
            if( !read_json_string( json, pos, name ) ) {
                return std::string();
            }
            if( depth != 1 || name != key ) {
                continue;
            }
            pos = skip_json_ws( json, pos );
            if( pos >= json.size() || json[pos] != ':' ) {
                continue;
            }
            pos = skip_json_ws( json, pos + 1 );
            if( pos >= json.size() || json[pos] != '"' ) {
                return std::string();
            }
            ++pos;
            std::string value;
            if( !read_json_string( json, pos, value ) ) {
                return std::string();
            }
            return value;
        }
        if( ch == '{' || ch == '[' ) {
            ++depth;
        } else if( ch == '}' || ch == ']' ) {
            --depth;
        }
        ++pos;
    }
    return std::string();
}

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

template<typename Fn>
bool bind_symbol( internal_renet_split::library_handle library, Fn &fn, const char *name,
                  std::string &last_error_cache )
{
#if defined(_WIN32)
    const FARPROC raw_proc = GetProcAddress( library, name );
    static_assert( sizeof( fn ) == sizeof( raw_proc ),
                   "Function pointer size mismatch" );
    std::memcpy( &fn, &raw_proc, sizeof( fn ) );
#else
    fn = reinterpret_cast<Fn>( dlsym( library, name ) );
#endif
    if( fn == nullptr ) {
        last_error_cache = std::string( "missing Rust transport symbol: " ) + name;
        return false;
    }
    return true;
}

template<typename Fn>
bool bind_optional_symbol( internal_renet_split::library_handle library, Fn &fn,
                           const char *name )
{
#if defined(_WIN32)
    const FARPROC raw_proc = GetProcAddress( library, name );
    static_assert( sizeof( fn ) == sizeof( raw_proc ),
                   "Function pointer size mismatch" );
    std::memcpy( &fn, &raw_proc, sizeof( fn ) );
#else
    fn = reinterpret_cast<Fn>( dlsym( library, name ) );
#endif
    return true;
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

bool load_coop_library( library_handle &library, std::string &last_error_cache )
{
#if defined(_WIN32)
    wchar_t path[32768];
    const DWORD size = GetModuleFileNameW( nullptr, path, 32768 );
    if( size == 0 || size >= 32768 ) {
        last_error_cache = "could not locate executable for co-op runtime";
        return false;
    }
    const auto library_path = std::filesystem::path( path ).parent_path() /
                              L"ccb_bevy_ecs_coop.dll";
    library = LoadLibraryW( library_path.c_str() );
    if( library == nullptr ) {
        last_error_cache = "failed to load adjacent ccb_bevy_ecs_coop.dll";
        return false;
    }
#else
    std::filesystem::path executable;
#if defined(__linux__) && !defined(__ANDROID__)
    char path[4096];
    const ssize_t size = readlink( "/proc/self/exe", path, sizeof( path ) );
    if( size > 0 && static_cast<size_t>( size ) < sizeof( path ) ) {
        executable = std::string( path, size );
    }
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath( nullptr, &size );
    std::vector<char> path( size );
    if( _NSGetExecutablePath( path.data(), &size ) == 0 ) {
        executable = path.data();
    }
#endif
#if defined(__APPLE__)
    const char *name = "libccb_bevy_ecs_coop.dylib";
#else
    const char *name = "libccb_bevy_ecs_coop.so";
#endif
    const std::string library_path = executable.empty() ? name :
                                     ( executable.parent_path() / name ).string();
    library = dlopen( library_path.c_str(), RTLD_NOW | RTLD_LOCAL );
    if( library == nullptr ) {
        const char *err = dlerror();
        last_error_cache = err != nullptr ? err : "failed to load co-op runtime";
        return false;
    }
#endif
    return true;
}

bool load_coop_symbols( library_handle library, renet_coop_api &api, std::string &last_error_cache )
{
    if( !bind_symbol( library, api.abi_version, "ccb_coop_abi_version", last_error_cache ) ) {
        return false;
    }
    if( api.abi_version() != 2 ) {
        last_error_cache = "incompatible CCB co-op ABI (expected 2)";
        return false;
    }
    return bind_symbol( library, api.peers_json, "ccb_coop_transport_peers_json", last_error_cache ) &&
           bind_symbol( library, api.disconnect_peer, "ccb_coop_transport_disconnect_peer",
                        last_error_cache ) &&
           bind_symbol( library, api.create, "ccb_coop_transport_create", last_error_cache ) &&
           bind_symbol( library, api.destroy, "ccb_coop_transport_destroy", last_error_cache ) &&
           bind_symbol( library, api.start_host, "ccb_coop_transport_start_host", last_error_cache ) &&
           bind_symbol( library, api.start_client, "ccb_coop_transport_start_client", last_error_cache ) &&
           bind_symbol( library, api.stop, "ccb_coop_transport_stop", last_error_cache ) &&
           bind_symbol( library, api.pump, "ccb_coop_transport_pump", last_error_cache ) &&
           bind_symbol( library, api.status, "ccb_coop_transport_status", last_error_cache ) &&
           bind_symbol( library, api.send, "ccb_coop_transport_send", last_error_cache ) &&
           bind_optional_symbol( library, api.mutation_enqueue_batch, "ccb_coop_mutation_enqueue_batch" ) &&
           bind_optional_symbol( library, api.mutation_ack, "ccb_coop_mutation_ack" ) &&
           bind_optional_symbol( library, api.mutation_status, "ccb_coop_mutation_status" ) &&
           bind_symbol( library, api.drain, "ccb_coop_transport_drain", last_error_cache ) &&
           bind_symbol( library, api.free_batch, "ccb_coop_transport_free_batch", last_error_cache ) &&
           bind_symbol( library, api.last_error, "ccb_coop_transport_last_error", last_error_cache ) &&
           bind_symbol( library, api.stats_json, "ccb_coop_transport_stats_json", last_error_cache ) &&
           bind_symbol( library, api.free_bytes, "ccb_coop_transport_free_bytes", last_error_cache ) &&
           bind_optional_symbol( library, api.delta_packetize_object_array,
                                 "ccb_coop_delta_packetize_object_array" ) &&
           bind_optional_symbol( library, api.state_reset, "ccb_coop_state_reset" ) &&
           bind_optional_symbol( library, api.tile_submit, "ccb_coop_tile_submit" ) &&
           bind_optional_symbol( library, api.tile_submit_batch, "ccb_coop_tile_submit_batch" ) &&
           bind_optional_symbol( library, api.tile_count, "ccb_coop_tile_count" ) &&
           bind_optional_symbol( library, api.vehicle_submit_wire_summary,
                                 "ccb_coop_vehicle_submit_wire_summary" ) &&
           bind_optional_symbol( library, api.vehicle_submit_motion, "ccb_coop_vehicle_submit_motion" ) &&
           bind_optional_symbol( library, api.vehicle_submit_part_entries,
                                 "ccb_coop_vehicle_submit_part_entries" ) &&
           bind_optional_symbol( library, api.vehicle_needs_snapshot, "ccb_coop_vehicle_needs_snapshot" ) &&
           bind_optional_symbol( library, api.vehicle_count, "ccb_coop_vehicle_count" ) &&
           bind_optional_symbol( library, api.vehicle_query_json, "ccb_coop_vehicle_query_json" ) &&
           bind_optional_symbol( library, api.actor_submit_basic, "ccb_coop_actor_submit_basic" ) &&
           bind_optional_symbol( library, api.actor_count, "ccb_coop_actor_count" ) &&
           bind_optional_symbol( library, api.actor_query_json, "ccb_coop_actor_query_json" ) &&
           bind_optional_symbol( library, api.item_submit_location, "ccb_coop_item_submit_location" ) &&
           bind_optional_symbol( library, api.item_submit_slot_entries,
                                 "ccb_coop_item_submit_slot_entries" ) &&
           bind_optional_symbol( library, api.item_count, "ccb_coop_item_count" ) &&
           bind_optional_symbol( library, api.monster_submit_basic, "ccb_coop_monster_submit_basic" ) &&
           bind_optional_symbol( library, api.monster_remove, "ccb_coop_monster_remove" ) &&
           bind_optional_symbol( library, api.monster_count, "ccb_coop_monster_count" ) &&
           bind_optional_symbol( library, api.activity_submit, "ccb_coop_activity_submit" ) &&
           bind_optional_symbol( library, api.activity_count, "ccb_coop_activity_count" );
}

std::vector<uint64_t> parse_u64_json_list( const std::string &json )
{
    std::vector<uint64_t> peers;
    const char *pos = json.data();
    const char *end = pos + json.size();
    while( pos < end ) {
        uint64_t peer = 0;
        const auto result = std::from_chars( pos, end, peer );
        if( result.ec == std::errc() ) {
            peers.push_back( peer );
            pos = result.ptr;
        } else {
            ++pos;
        }
    }
    return peers;
}

std::vector<std::string> split_newline_packets( const std::string &joined )
{
    std::vector<std::string> out;
    size_t start = 0;
    while( start < joined.size() ) {
        const size_t end = joined.find( '\n', start );
        std::string packet = joined.substr(
                                 start, end == std::string::npos ? std::string::npos : end - start );
        if( !packet.empty() ) {
            out.push_back( std::move( packet ) );
        }
        if( end == std::string::npos ) {
            break;
        }
        start = end + 1;
    }
    return out;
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

renet_channel renet_channel_for_payload( const std::string &payload )
{
    const std::string type = json_get_str( payload, "type" );
    const std::string action = json_get_str( payload, "action" );
    if( type == "chat" ||
        type == "visual_event" ||
        type == "sfx" ||
        type == "activity_progress" ||
        type == "debug" ||
        type == "stats" ||
        action == "chat" ||
        action == "visual_event" ||
        action == "sfx" ||
        action == "shout" ||
        action == "high_five" ) {
        return renet_channel::reliable_unordered;
    }

    // Conservative default. Most current co-op JSON affects world, actor,
    // map, inventory, or lockstep ordering, so it must not cross channels.
    return renet_channel::reliable_ordered;
}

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
    const std::string type = json_get_str( payload, "type" );
    const std::string action = json_get_str( payload, "action" );
    std::string label;
    if( !type.empty() ) {
        label = "type=" + type;
    } else if( !action.empty() ) {
        label = "action=" + action;
    } else {
        return "type=(unknown)";
    }
    if( type == "action" ) {
        if( !action.empty() ) {
            label += " action=" + action;
        }
    }
    return label;
}

} // namespace cata_mp
