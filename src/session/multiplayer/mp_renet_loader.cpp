#include "session/multiplayer/mp_renet_transport_internal.h"

#include <charconv>
#include <cstring>
#include <filesystem>
#include <vector>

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

namespace cata_mp
{
namespace
{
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

bool load_required_coop_symbols( internal_renet_split::library_handle library,
                                 internal_renet_split::renet_coop_api &api,
                                 std::string &last_error_cache )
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
           bind_symbol( library, api.drain, "ccb_coop_transport_drain", last_error_cache ) &&
           bind_symbol( library, api.free_batch, "ccb_coop_transport_free_batch", last_error_cache ) &&
           bind_symbol( library, api.last_error, "ccb_coop_transport_last_error", last_error_cache ) &&
           bind_symbol( library, api.stats_json, "ccb_coop_transport_stats_json", last_error_cache ) &&
           bind_symbol( library, api.free_bytes, "ccb_coop_transport_free_bytes", last_error_cache );
}

void load_optional_coop_symbols( internal_renet_split::library_handle library,
                                 internal_renet_split::renet_coop_api &api )
{
    bind_optional_symbol( library, api.mutation_enqueue_batch, "ccb_coop_mutation_enqueue_batch" );
    bind_optional_symbol( library, api.mutation_ack, "ccb_coop_mutation_ack" );
    bind_optional_symbol( library, api.mutation_status, "ccb_coop_mutation_status" );
    bind_optional_symbol( library, api.delta_packetize_object_array,
                          "ccb_coop_delta_packetize_object_array" );
    bind_optional_symbol( library, api.state_reset, "ccb_coop_state_reset" );
    bind_optional_symbol( library, api.tile_submit, "ccb_coop_tile_submit" );
    bind_optional_symbol( library, api.tile_submit_batch, "ccb_coop_tile_submit_batch" );
    bind_optional_symbol( library, api.tile_count, "ccb_coop_tile_count" );
    bind_optional_symbol( library, api.vehicle_submit_wire_summary,
                          "ccb_coop_vehicle_submit_wire_summary" );
    bind_optional_symbol( library, api.vehicle_submit_motion, "ccb_coop_vehicle_submit_motion" );
    bind_optional_symbol( library, api.vehicle_submit_part_entries,
                          "ccb_coop_vehicle_submit_part_entries" );
    bind_optional_symbol( library, api.vehicle_needs_snapshot, "ccb_coop_vehicle_needs_snapshot" );
    bind_optional_symbol( library, api.vehicle_count, "ccb_coop_vehicle_count" );
    bind_optional_symbol( library, api.vehicle_query_json, "ccb_coop_vehicle_query_json" );
    bind_optional_symbol( library, api.actor_submit_basic, "ccb_coop_actor_submit_basic" );
    bind_optional_symbol( library, api.actor_count, "ccb_coop_actor_count" );
    bind_optional_symbol( library, api.actor_query_json, "ccb_coop_actor_query_json" );
    bind_optional_symbol( library, api.item_submit_location, "ccb_coop_item_submit_location" );
    bind_optional_symbol( library, api.item_submit_slot_entries, "ccb_coop_item_submit_slot_entries" );
    bind_optional_symbol( library, api.item_count, "ccb_coop_item_count" );
    bind_optional_symbol( library, api.monster_submit_basic, "ccb_coop_monster_submit_basic" );
    bind_optional_symbol( library, api.monster_remove, "ccb_coop_monster_remove" );
    bind_optional_symbol( library, api.monster_count, "ccb_coop_monster_count" );
    bind_optional_symbol( library, api.activity_submit, "ccb_coop_activity_submit" );
    bind_optional_symbol( library, api.activity_count, "ccb_coop_activity_count" );
}
} // namespace

namespace internal_renet_split
{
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

void unload_coop_library( library_handle &library )
{
    if( library == nullptr ) {
        return;
    }
#if defined(_WIN32)
    FreeLibrary( library );
#else
    dlclose( library );
#endif
    library = nullptr;
}

bool load_coop_symbols( library_handle library, renet_coop_api &api, std::string &last_error_cache )
{
    if( !load_required_coop_symbols( library, api, last_error_cache ) ) {
        return false;
    }
    load_optional_coop_symbols( library, api );
    return true;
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
} // namespace internal_renet_split

renet_context::impl::~impl()
{
    if( runtime_ != nullptr && api_.destroy != nullptr ) {
        api_.destroy( runtime_ );
        runtime_ = nullptr;
    }
    internal_renet_split::unload_coop_library( library_ );
}

void renet_context::impl::reset()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    if( runtime_ != nullptr && api_.destroy != nullptr ) {
        api_.destroy( runtime_ );
        runtime_ = nullptr;
    }
    last_error_cache_.clear();
}

bool renet_context::impl::available()
{
    std::lock_guard<std::mutex> lock( mutex_ );
    return ensure_loaded_locked();
}

bool renet_context::impl::ensure_loaded_locked()
{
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

std::string normalize_bind_ip( const std::string &bind_ip )
{
    size_t start = 0;
    while( start < bind_ip.size() && ( bind_ip[start] == ' ' || bind_ip[start] == '\t' ) ) {
        ++start;
    }
    size_t end = bind_ip.size();
    while( end > start && ( bind_ip[end - 1] == ' ' || bind_ip[end - 1] == '\t' ) ) {
        --end;
    }
    std::string trimmed = bind_ip.substr( start, end - start );
    if( trimmed.empty() ) {
        return "0.0.0.0";
    }
    if( trimmed.size() >= 2 && trimmed.front() == '[' && trimmed.back() == ']' ) {
        trimmed = trimmed.substr( 1, trimmed.size() - 2 );
    }
    return trimmed;
}

std::string format_socket_endpoint( const std::string &ip, uint16_t port )
{
    const std::string normalized = normalize_bind_ip( ip );
    if( normalized.find( ':' ) != std::string::npos ) {
        return "[" + normalized + "]:" + std::to_string( port );
    }
    return normalized + ":" + std::to_string( port );
}

} // namespace cata_mp
