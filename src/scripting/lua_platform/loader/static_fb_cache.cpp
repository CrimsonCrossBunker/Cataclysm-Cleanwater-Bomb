#include "scripting/lua_platform/loader/loader_internal.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/get_version.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/native_file_path.h"
#include "domains/systems/path_info.h"

namespace fs = std::filesystem;

namespace cata::lua_platform::loader_detail
{

struct static_fb_pack_header {
    char magic[8];
    std::uint32_t format_version;
    std::uint32_t loader_count;
    std::uint32_t ptr_size;
    std::uint32_t entry_count;
    std::uint64_t build_fingerprint;
};
static_assert( sizeof( static_fb_pack_header ) == 32, "unexpected static fb pack header padding" );

struct static_fb_pack_entry_header {
    std::uint64_t src_size;
    std::int64_t src_mtime_ms;
    std::uint32_t key_len;
    std::uint32_t payload_len;
    std::uint32_t record_count;
    std::uint32_t reserved;
};
static_assert( sizeof( static_fb_pack_entry_header ) == 32,
               "unexpected static fb entry header padding" );

struct static_fb_record_header {
    std::uint16_t loader_kind;
    std::uint16_t reserved;
    std::uint32_t fb_len;
};
static_assert( sizeof( static_fb_record_header ) == 8,
               "unexpected static fb record header padding" );

constexpr std::array<char, 8> static_fb_pack_magic = { 'C', 'C', 'B', 'F', 'B', '0', '1', '\0' };

struct cached_static_fb_entry {
    std::uint64_t size = 0;
    std::int64_t mtime_ms = 0;
    std::shared_ptr<const std::string> owner;
    std::size_t payload_offset = 0;
    std::uint32_t payload_len = 0;
    std::uint32_t record_count = 0;
};

struct static_fb_cache_store {
    std::mutex mutex;
    std::unordered_map<std::string, cached_static_fb_entry> entries;
    fs::path loaded_pack_path;
    bool dirty = false;
};

namespace
{
static_fb_cache_store &lua_static_fb_cache()
{
    static static_fb_cache_store store;
    return store;
}
} // namespace

struct static_fb_capture_scope::state {
    bool cacheable = true;
    std::string serialized_records;
    std::uint32_t record_count = 0;
};

namespace
{
struct capture_scope_registry {
    std::mutex mutex;
    std::unordered_map<std::thread::id, static_fb_capture_scope::state *> by_thread;
};

capture_scope_registry &active_capture_registry()
{
    static capture_scope_registry registry;
    return registry;
}
} // namespace

static_fb_capture_scope::state *static_fb_capture_scope::active_capture()
{
    capture_scope_registry &registry = active_capture_registry();
    std::lock_guard<std::mutex> lock( registry.mutex );
    const auto it = registry.by_thread.find( std::this_thread::get_id() );
    return it != registry.by_thread.end() ? it->second : nullptr;
}

static_fb_capture_scope::state *static_fb_capture_scope::swap_active_capture( state *next )
{
    capture_scope_registry &registry = active_capture_registry();
    const std::thread::id tid = std::this_thread::get_id();
    std::lock_guard<std::mutex> lock( registry.mutex );
    const auto it = registry.by_thread.find( tid );
    state *const prev = it != registry.by_thread.end() ? it->second : nullptr;
    if( next != nullptr ) {
        registry.by_thread[tid] = next;
    } else if( it != registry.by_thread.end() ) {
        registry.by_thread.erase( it );
    }
    return prev;
}

static std::string make_static_fb_key( std::string_view source_id, std::string_view path_key )
{
    std::string key;
    key.reserve( source_id.size() + 1 + path_key.size() );
    key.append( source_id );
    key.push_back( '\0' );
    key.append( path_key );
    return key;
}

static_fb_capture_scope::static_fb_capture_scope() :
    state_( std::make_unique<state>() ),
    previous_( swap_active_capture( state_.get() ) )
{
}

static_fb_capture_scope::~static_fb_capture_scope()
{
    swap_active_capture( previous_ );
}

void static_fb_capture_scope::commit_if_cacheable(
    const std::string &source_id, const std::string &path_key,
    const std::uint64_t src_size, const std::int64_t src_mtime_ms )
{
    if( state_->cacheable && state_->record_count > 0 &&
        state_->serialized_records.size() <= std::numeric_limits<std::uint32_t>::max() ) {
        const std::string full_key = make_static_fb_key( source_id, path_key );
        const std::uint32_t payload_len = static_cast<std::uint32_t>(
                                              state_->serialized_records.size() );
        auto shared_payload = std::make_shared<const std::string>(
                                  std::move( state_->serialized_records ) );
        static_fb_cache_store &store = lua_static_fb_cache();
        std::lock_guard<std::mutex> lock( store.mutex );
        store.entries.insert_or_assign( full_key, cached_static_fb_entry{
            src_size, src_mtime_ms, std::move( shared_payload ), 0, payload_len,
            state_->record_count
        } );
        store.dirty = true;
    }
}

void taint_static_fb_capture()
{
    if( static_fb_capture_scope::state *const active = static_fb_capture_scope::active_capture() ) {
        active->cacheable = false;
    }
}

namespace
{
std::uint64_t static_fb_build_fingerprint()
{
    std::uint64_t h = 0xcbf29ce484222325ULL;
    const auto mix = [&h]( std::string_view sv ) {
        for( const unsigned char ch : sv ) {
            h ^= ch;
            h *= 0x100000001b3ULL;
        }
        h ^= 0xffULL;
        h *= 0x100000001b3ULL;
    };
    const char *ver = getVersionString();
    mix( ver != nullptr ? std::string_view( ver ) : std::string_view( "" ) );
    mix( __DATE__ );
    mix( __TIME__ );
    return h;
}

fs::path static_fb_pack_path()
{
    const fs::path user_dir = PATH_INFO::user_dir_path().get_unrelative_path();
    if( user_dir.empty() ) {
        return {};
    }
    return user_dir / fs::u8path( "cache" ) / fs::u8path( "lua_static_fb.pack" );
}

void ensure_disk_static_fb_pack_loaded()
{
    const fs::path pack_path = static_fb_pack_path();
    if( pack_path.empty() ) {
        return;
    }
    static_fb_cache_store &store = lua_static_fb_cache();
    {
        std::lock_guard<std::mutex> lock( store.mutex );
        if( store.loaded_pack_path == pack_path ) {
            return;
        }
        store.loaded_pack_path = pack_path;
    }
    const fs::path disk_pack = native_file_path( pack_path );
    std::ifstream in( disk_pack, std::ios::binary | std::ios::ate );
    if( !in ) {
        return;
    }
    const std::ifstream::pos_type end_pos = in.tellg();
    if( end_pos <= 0 || static_cast<std::size_t>( end_pos ) < sizeof( static_fb_pack_header ) ) {
        return;
    }
    auto raw = std::make_shared<std::string>( static_cast<std::size_t>( end_pos ), '\0' );
    in.seekg( 0, std::ios::beg );
    in.read( raw->data(), static_cast<std::streamsize>( raw->size() ) );
    if( !in || static_cast<std::size_t>( in.gcount() ) != raw->size() ) {
        return;
    }
    static_fb_pack_header hdr{};
    std::memcpy( &hdr, raw->data(), sizeof( hdr ) );
    if( std::memcmp( hdr.magic, static_fb_pack_magic.data(), static_fb_pack_magic.size() ) != 0 ||
        hdr.format_version != 1U ||
        hdr.loader_count != static_cast<std::uint32_t>( static_fb_loader::count ) ||
        hdr.ptr_size != static_cast<std::uint32_t>( sizeof( void * ) ) ||
        hdr.build_fingerprint != static_fb_build_fingerprint() ) {
        return;
    }
    std::vector<std::pair<std::string, cached_static_fb_entry>> parsed;
    parsed.reserve( std::min<std::size_t>( hdr.entry_count, 16384U ) );
    std::size_t pos = sizeof( static_fb_pack_header );
    for( std::uint32_t i = 0; i < hdr.entry_count; ++i ) {
        if( raw->size() - pos < sizeof( static_fb_pack_entry_header ) ) {
            break;
        }
        static_fb_pack_entry_header eh{};
        std::memcpy( &eh, raw->data() + pos, sizeof( eh ) );
        pos += sizeof( eh );
        if( eh.key_len == 0 || eh.payload_len == 0 || eh.record_count == 0 ) {
            break;
        }
        const std::size_t payload = static_cast<std::size_t>( eh.key_len ) +
                                    static_cast<std::size_t>( eh.payload_len );
        if( raw->size() - pos < payload ) {
            break;
        }
        std::string entry_key( raw->data() + pos, eh.key_len );
        pos += eh.key_len;
        const std::size_t payload_offset = pos;
        pos += eh.payload_len;
        parsed.emplace_back( std::move( entry_key ), cached_static_fb_entry{
            eh.src_size, eh.src_mtime_ms, raw, payload_offset, eh.payload_len, eh.record_count
        } );
    }
    std::lock_guard<std::mutex> lock( store.mutex );
    for( auto &item : parsed ) {
        store.entries.try_emplace( std::move( item.first ), std::move( item.second ) );
    }
}
} // namespace

void flush_disk_static_fb_pack()
{
    const fs::path pack_path = static_fb_pack_path();
    if( pack_path.empty() ) {
        return;
    }
    std::vector<std::pair<std::string, cached_static_fb_entry>> snapshot;
    {
        static_fb_cache_store &store = lua_static_fb_cache();
        std::lock_guard<std::mutex> lock( store.mutex );
        if( !store.dirty || store.entries.empty() ) {
            store.dirty = false;
            return;
        }
        snapshot.reserve( store.entries.size() );
        for( const auto &[key, entry] : store.entries ) {
            if( entry.owner && entry.payload_len > 0 && entry.record_count > 0 &&
                entry.payload_offset <= entry.owner->size() &&
                entry.payload_len <= entry.owner->size() - entry.payload_offset &&
                key.size() <= std::numeric_limits<std::uint32_t>::max() &&
                snapshot.size() < std::numeric_limits<std::uint32_t>::max() ) {
                snapshot.emplace_back( key, entry );
            }
        }
        store.dirty = false;
        store.loaded_pack_path = pack_path;
    }
    if( snapshot.empty() ) {
        return;
    }
    std::error_code ec;
    fs::create_directories( native_file_path( pack_path.parent_path() ), ec );
    if( ec ) {
        return;
    }
    const fs::path disk_pack = native_file_path( pack_path );
    fs::path tmp_path = disk_pack;
    tmp_path += fs::u8path( ".tmp" );
    static_fb_pack_header hdr{};
    std::memcpy( hdr.magic, static_fb_pack_magic.data(), static_fb_pack_magic.size() );
    hdr.format_version = 1U;
    hdr.loader_count = static_cast<std::uint32_t>( static_fb_loader::count );
    hdr.ptr_size = static_cast<std::uint32_t>( sizeof( void * ) );
    hdr.entry_count = static_cast<std::uint32_t>( snapshot.size() );
    hdr.build_fingerprint = static_fb_build_fingerprint();

    std::ofstream out( tmp_path, std::ios::binary | std::ios::trunc );
    if( !out ) {
        return;
    }
    out.write( reinterpret_cast<const char *>( &hdr ), sizeof( hdr ) );
    for( const auto &[key, entry] : snapshot ) {
        static_fb_pack_entry_header eh{};
        eh.src_size = entry.size;
        eh.src_mtime_ms = entry.mtime_ms;
        eh.key_len = static_cast<std::uint32_t>( key.size() );
        eh.payload_len = entry.payload_len;
        eh.record_count = entry.record_count;
        eh.reserved = 0;
        out.write( reinterpret_cast<const char *>( &eh ), sizeof( eh ) );
        out.write( key.data(), static_cast<std::streamsize>( key.size() ) );
        out.write( entry.owner->data() + entry.payload_offset,
                   static_cast<std::streamsize>( entry.payload_len ) );
    }
    out.close();
    if( !out ) {
        fs::remove( tmp_path, ec );
        return;
    }
    fs::rename( tmp_path, disk_pack, ec );
    if( ec ) {
        fs::remove( tmp_path, ec );
    }
}

void emit_static_fb_record( static_fb_loader kind, std::vector<std::uint8_t> bytes,
                            const std::string &source )
{
    if( static_fb_capture_scope::state *const active = static_fb_capture_scope::active_capture();
        active != nullptr && active->cacheable ) {
        if( bytes.size() <= std::numeric_limits<std::uint32_t>::max() ) {
            static_fb_record_header rh{};
            rh.loader_kind = static_cast<std::uint16_t>( kind );
            rh.reserved = 0;
            rh.fb_len = static_cast<std::uint32_t>( bytes.size() );
            active->serialized_records.append(
                reinterpret_cast<const char *>( &rh ), sizeof( rh ) );
            active->serialized_records.append(
                reinterpret_cast<const char *>( bytes.data() ), bytes.size() );
            ++active->record_count;
        } else {
            active->cacheable = false;
        }
    }
    const JsonValue parsed = json_loader::from_flexbuffer( std::move( bytes ) );
    dispatch_static_fb_loader( kind, parsed.get_object(), source );
}

bool try_replay_static_fb( const std::string &source_id, const std::string &path_key,
                           std::uint64_t src_size, std::int64_t src_mtime_ms )
{
    ensure_disk_static_fb_pack_loaded();
    const std::string full_key = make_static_fb_key( source_id, path_key );
    cached_static_fb_entry entry;
    {
        static_fb_cache_store &store = lua_static_fb_cache();
        std::lock_guard<std::mutex> lock( store.mutex );
        const auto it = store.entries.find( full_key );
        if( it == store.entries.end() || it->second.size != src_size ||
            it->second.mtime_ms != src_mtime_ms ) {
            return false;
        }
        entry = it->second;
    }
    if( !entry.owner || entry.payload_offset > entry.owner->size() ||
        entry.payload_len > entry.owner->size() - entry.payload_offset ) {
        static_fb_cache_store &store = lua_static_fb_cache();
        std::lock_guard<std::mutex> lock( store.mutex );
        store.entries.erase( full_key );
        store.dirty = true;
        return false;
    }
    // Pre-validate every record header in the payload before mutating any native registry.
    std::size_t scan_pos = entry.payload_offset;
    const std::size_t payload_end = entry.payload_offset + entry.payload_len;
    for( std::uint32_t i = 0; i < entry.record_count; ++i ) {
        if( payload_end - scan_pos < sizeof( static_fb_record_header ) ) {
            scan_pos = payload_end + 1;
            break;
        }
        static_fb_record_header rh{};
        std::memcpy( &rh, entry.owner->data() + scan_pos, sizeof( rh ) );
        scan_pos += sizeof( rh );
        if( rh.loader_kind >= static_cast<std::uint16_t>( static_fb_loader::count ) ||
            rh.fb_len == 0 || payload_end - scan_pos < rh.fb_len ) {
            scan_pos = payload_end + 1;
            break;
        }
        scan_pos += rh.fb_len;
    }
    if( scan_pos != payload_end ) {
        static_fb_cache_store &store = lua_static_fb_cache();
        std::lock_guard<std::mutex> lock( store.mutex );
        store.entries.erase( full_key );
        store.dirty = true;
        return false;
    }
    std::size_t pos = entry.payload_offset;
    for( std::uint32_t i = 0; i < entry.record_count; ++i ) {
        static_fb_record_header rh{};
        std::memcpy( &rh, entry.owner->data() + pos, sizeof( rh ) );
        pos += sizeof( rh );
        const JsonValue val = json_loader::from_flexbuffer_slice( entry.owner, pos, rh.fb_len );
        pos += rh.fb_len;
        dispatch_static_fb_loader( static_cast<static_fb_loader>( rh.loader_kind ), val.get_object(),
                                   source_id );
    }
    return true;
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
