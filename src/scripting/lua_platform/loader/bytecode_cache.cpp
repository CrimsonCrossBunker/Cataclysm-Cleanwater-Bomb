#include "scripting/lua_platform/loader/loader_internal.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <unordered_map>
#include <utility>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#if !defined(_WIN32)
    #include <sys/stat.h>
#endif

#ifdef __clang__
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wold-style-cast"
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
extern "C" {
#include <lua.h>
}
#ifdef __clang__
    #pragma clang diagnostic pop
#endif
#if defined(__GNUC__) && !defined(__clang__)
    #pragma GCC diagnostic pop
#endif

#include "domains/game/init.h"
#include "domains/systems/native_file_path.h"
#include "domains/systems/path_info.h"
#include "scripting/lua_platform/lua_error_reporter.h"

namespace fs = std::filesystem;

namespace cata::lua_platform::loader_detail
{

struct cached_bytecode_entry {
    std::uint64_t size = 0;
    std::int64_t mtime_ms = 0;
    std::shared_ptr<const std::string> owner;
    std::size_t offset = 0;
    std::uint32_t len = 0;

    bool valid() const {
        return owner && len > 0 && offset <= owner->size() &&
               len <= owner->size() - offset;
    }

    const char *data() const {
        return owner->data() + offset;
    }
};

struct bytecode_cache_store {
    std::mutex mutex;
    std::unordered_map<std::string, cached_bytecode_entry> entries;
    fs::path loaded_pack_path;
    bool dirty = false;
};

namespace
{
bytecode_cache_store &lua_bytecode_cache()
{
    loader_detail::loader_session_state &state = loader_detail::session_state();
    return *static_cast<bytecode_cache_store *>( state.bytecode_cache.get() );
}

struct bytecode_pack_header {
    char magic[8];
    std::uint32_t lua_ver;
    std::uint32_t ptr_size;
    std::uint32_t lua_int_size;
    std::uint32_t lua_num_size;
    std::uint32_t entry_count;
    std::uint32_t reserved;
};
static_assert( sizeof( bytecode_pack_header ) == 32, "unexpected bytecode pack header padding" );

struct bytecode_pack_entry_header {
    std::uint64_t src_size;
    std::int64_t src_mtime_ms;
    std::uint32_t path_len;
    std::uint32_t bytecode_len;
};
static_assert( sizeof( bytecode_pack_entry_header ) == 24,
               "unexpected bytecode pack entry padding" );

constexpr std::array<char, 8> bytecode_pack_magic = { 'C', 'C', 'B', 'L', 'P', '0', '1', '\0' };
fs::path bytecode_pack_path()
{
    const fs::path user_dir = PATH_INFO::user_dir_path().get_unrelative_path();
    if( user_dir.empty() ) {
        return {};
    }
    return user_dir / fs::u8path( "cache" ) / fs::u8path( "lua_bytecode.pack" );
}
} // namespace

bool stat_lua_file( const fs::path &disk_path, std::uint64_t &size_out,
                    std::int64_t &mtime_ms_out, bool &is_regular_out )
{
#if !defined(_WIN32)
    struct stat st {};
    if( ::stat( disk_path.c_str(), &st ) != 0 ) {
        return false;
    }
    is_regular_out = S_ISREG( st.st_mode );
    size_out = static_cast<std::uint64_t>( st.st_size );
#if defined(__APPLE__)
    const std::int64_t sec = static_cast<std::int64_t>( st.st_mtimespec.tv_sec );
    const std::int64_t nsec = static_cast<std::int64_t>( st.st_mtimespec.tv_nsec );
#else
    const std::int64_t sec = static_cast<std::int64_t>( st.st_mtim.tv_sec );
    const std::int64_t nsec = static_cast<std::int64_t>( st.st_mtim.tv_nsec );
#endif
    mtime_ms_out = sec * 1000LL + nsec / 1000000LL;
    return true;
#else
    std::error_code stat_ec;
    is_regular_out = fs::is_regular_file( disk_path, stat_ec );
    if( stat_ec || !is_regular_out ) {
        return !stat_ec;
    }
    const std::uintmax_t raw_size = fs::file_size( disk_path, stat_ec );
    const fs::file_time_type raw_mtime = stat_ec ? fs::file_time_type {} :
                                         fs::last_write_time( disk_path, stat_ec );
    if( stat_ec ) {
        return false;
    }
    size_out = static_cast<std::uint64_t>( raw_size );
    mtime_ms_out = static_cast<std::int64_t>(
                       std::chrono::duration_cast<std::chrono::milliseconds>(
                           raw_mtime.time_since_epoch() ).count() );
    return true;
#endif
}

namespace
{
void ensure_disk_bytecode_pack_loaded()
{
    const fs::path pack_path = bytecode_pack_path();
    if( pack_path.empty() ) {
        return;
    }
    bytecode_cache_store &store = lua_bytecode_cache();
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
    if( end_pos <= 0 || static_cast<std::size_t>( end_pos ) < sizeof( bytecode_pack_header ) ) {
        return;
    }
    auto pack_buf = std::make_shared<std::string>( static_cast<std::size_t>( end_pos ), '\0' );
    in.seekg( 0, std::ios::beg );
    in.read( pack_buf->data(), static_cast<std::streamsize>( pack_buf->size() ) );
    if( !in || static_cast<std::size_t>( in.gcount() ) != pack_buf->size() ) {
        return;
    }
    const std::string &raw = *pack_buf;
    std::shared_ptr<const std::string> pack_owner = pack_buf;
    bytecode_pack_header hdr{};
    std::memcpy( &hdr, raw.data(), sizeof( hdr ) );
    if( std::memcmp( hdr.magic, bytecode_pack_magic.data(), bytecode_pack_magic.size() ) != 0 ||
        hdr.lua_ver != static_cast<std::uint32_t>( LUA_VERSION_NUM ) ||
        hdr.ptr_size != static_cast<std::uint32_t>( sizeof( void * ) ) ||
        hdr.lua_int_size != static_cast<std::uint32_t>( sizeof( lua_Integer ) ) ||
        hdr.lua_num_size != static_cast<std::uint32_t>( sizeof( lua_Number ) ) ) {
        return;
    }
    std::vector<std::pair<std::string, cached_bytecode_entry>> parsed;
    parsed.reserve( std::min<std::size_t>( hdr.entry_count, 16384U ) );
    std::size_t pos = sizeof( bytecode_pack_header );
    for( std::uint32_t i = 0; i < hdr.entry_count; ++i ) {
        if( raw.size() - pos < sizeof( bytecode_pack_entry_header ) ) {
            break;
        }
        bytecode_pack_entry_header eh{};
        std::memcpy( &eh, raw.data() + pos, sizeof( eh ) );
        pos += sizeof( eh );
        if( eh.path_len == 0 || eh.bytecode_len == 0 ) {
            break;
        }
        const std::size_t payload = static_cast<std::size_t>( eh.path_len ) +
                                    static_cast<std::size_t>( eh.bytecode_len );
        if( raw.size() - pos < payload ) {
            break;
        }
        std::string entry_key( raw.data() + pos, eh.path_len );
        pos += eh.path_len;
        const std::size_t bc_offset = pos;
        pos += eh.bytecode_len;
        parsed.emplace_back( std::move( entry_key ),
                             cached_bytecode_entry{ eh.src_size, eh.src_mtime_ms, pack_owner, bc_offset, eh.bytecode_len } );
    }
    std::lock_guard<std::mutex> lock( store.mutex );
    for( auto &item : parsed ) {
        store.entries.try_emplace( std::move( item.first ), std::move( item.second ) );
    }
}
} // namespace

void flush_disk_bytecode_pack()
{
    const fs::path pack_path = bytecode_pack_path();
    if( pack_path.empty() ) {
        return;
    }
    std::vector<std::pair<std::string, cached_bytecode_entry>> snapshot;
    {
        bytecode_cache_store &store = lua_bytecode_cache();
        std::lock_guard<std::mutex> lock( store.mutex );
        if( !store.dirty || store.entries.empty() ) {
            store.dirty = false;
            return;
        }
        snapshot.reserve( store.entries.size() );
        for( const auto &[key, entry] : store.entries ) {
            if( entry.valid() &&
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
    bytecode_pack_header hdr{};
    std::memcpy( hdr.magic, bytecode_pack_magic.data(), bytecode_pack_magic.size() );
    hdr.lua_ver = static_cast<std::uint32_t>( LUA_VERSION_NUM );
    hdr.ptr_size = static_cast<std::uint32_t>( sizeof( void * ) );
    hdr.lua_int_size = static_cast<std::uint32_t>( sizeof( lua_Integer ) );
    hdr.lua_num_size = static_cast<std::uint32_t>( sizeof( lua_Number ) );
    hdr.entry_count = static_cast<std::uint32_t>( snapshot.size() );
    hdr.reserved = 0;

    std::ofstream out( tmp_path, std::ios::binary | std::ios::trunc );
    if( !out ) {
        return;
    }
    out.write( reinterpret_cast<const char *>( &hdr ), sizeof( hdr ) );
    for( const auto &[key, entry] : snapshot ) {
        bytecode_pack_entry_header eh{};
        eh.src_size = entry.size;
        eh.src_mtime_ms = entry.mtime_ms;
        eh.path_len = static_cast<std::uint32_t>( key.size() );
        eh.bytecode_len = entry.len;
        out.write( reinterpret_cast<const char *>( &eh ), sizeof( eh ) );
        out.write( key.data(), static_cast<std::streamsize>( key.size() ) );
        out.write( entry.data(), static_cast<std::streamsize>( entry.len ) );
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

sol::load_result load_platform_file( sol::state &lua, const fs::path &path,
                                     bool record_in_content_fingerprint )
{
    const fs::path disk_path = native_file_path( path );
    const std::string path_key = path.generic_u8string();
    const std::string chunk_name = "@" + path_key;

    std::uint64_t src_size = 0;
    std::int64_t src_mtime_ms = 0;
    bool is_regular = false;
    const bool have_stat = stat_lua_file( disk_path, src_size, src_mtime_ms, is_regular ) && is_regular;
    if( have_stat && record_in_content_fingerprint ) {
        DynamicDataLoader::get_instance().record_loaded_content_file(
            "lua_platform", disk_path, src_size, src_mtime_ms );
    }

    if( have_stat ) {
        ensure_disk_bytecode_pack_loaded();
        std::shared_ptr<const std::string> mem_owner;
        std::size_t mem_offset = 0;
        std::uint32_t mem_len = 0;
        {
            bytecode_cache_store &store = lua_bytecode_cache();
            std::lock_guard<std::mutex> lock( store.mutex );
            const auto it = store.entries.find( path_key );
            if( it != store.entries.end() && it->second.size == src_size &&
                it->second.mtime_ms == src_mtime_ms && it->second.valid() ) {
                mem_owner = it->second.owner;
                mem_offset = it->second.offset;
                mem_len = it->second.len;
            }
        }
        if( mem_owner ) {
            sol::load_result loaded = lua.load_buffer( mem_owner->data() + mem_offset, mem_len,
                                      chunk_name, sol::load_mode::binary );
            if( loaded.valid() ) {
                return loaded;
            }
            bytecode_cache_store &store = lua_bytecode_cache();
            std::lock_guard<std::mutex> lock( store.mutex );
            store.entries.erase( path_key );
            store.dirty = true;
        }
    }

    std::ifstream input( disk_path, std::ios::binary | std::ios::ate );
    if( !input ) {
        throw std::runtime_error( "Cannot open Lua file: " + path_key );
    }
    std::string source;
    const std::ifstream::pos_type end_pos = input.tellg();
    if( end_pos > 0 ) {
        source.resize( static_cast<std::size_t>( end_pos ) );
        input.seekg( 0, std::ios::beg );
        input.read( source.data(), static_cast<std::streamsize>( source.size() ) );
        source.resize( static_cast<std::size_t>( input.gcount() ) );
    } else if( end_pos < 0 ) {
        input.clear();
        input.seekg( 0, std::ios::beg );
        source.assign( std::istreambuf_iterator<char> { input }, std::istreambuf_iterator<char> {} );
    }
    if( input.bad() ) {
        throw std::runtime_error( "Cannot read Lua file: " + path_key );
    }
    if( source.compare( 0, 3, "\xef\xbb\xbf" ) == 0 ) {
        source.erase( 0, 3 );
    }
    if( !source.empty() && source.front() == '#' ) {
        const size_t newline = source.find( '\n' );
        source.erase( 0, newline == std::string::npos ? source.size() : newline + 1 );
        if( source.empty() || source.front() != '\x1b' ) {
            source.insert( source.begin(), '\n' );
        }
    }
    sol::load_result loaded = lua.load( source, chunk_name );
    if( loaded.valid() && have_stat && path_key.size() <= std::numeric_limits<std::uint32_t>::max() ) {
        lua_State *L = lua.lua_state();
        lua_pushvalue( L, loaded.stack_index() );
        std::string dumped;
        const auto writer = []( lua_State *, const void *data, const size_t size, void *ud ) -> int {
            static_cast<std::string *>( ud )->append( static_cast<const char *>( data ), size );
            return 0;
        };
        const int dump_status = lua_dump( L, writer, &dumped, 0 );
        lua_pop( L, 1 );
        if( dump_status == 0 && !dumped.empty() &&
            dumped.size() <= std::numeric_limits<std::uint32_t>::max() ) {
            const std::uint32_t dumped_len = static_cast<std::uint32_t>( dumped.size() );
            auto shared_dumped = std::make_shared<const std::string>( std::move( dumped ) );
            bytecode_cache_store &store = lua_bytecode_cache();
            std::lock_guard<std::mutex> lock( store.mutex );
            store.entries.insert_or_assign( path_key, cached_bytecode_entry{
                src_size, src_mtime_ms, std::move( shared_dumped ), 0, dumped_len
            } );
            store.dirty = true;
        }
    }
    return loaded;
}

file_execution_result execute_file( sol::state &lua, const fs::path &path,
                                    const std::string &context )
{
    sol::load_result loaded = load_platform_file( lua, path );
    if( !loaded.valid() ) {
        const sol::error error = loaded;
        throw std::runtime_error( context + " [" + path.generic_u8string() + "]: " + error.what() );
    }
    sol::protected_function script = loaded;
    sol::protected_function_result result = detail::call_protected_with_traceback( script );
    if( !result.valid() ) {
        const sol::error error = result;
        throw std::runtime_error( context + " [" + path.generic_u8string() + "]: " + error.what() );
    }
    file_execution_result snapshot;
    snapshot.return_count = result.return_count();
    if( snapshot.return_count > 0 ) {
        // protected_function_result owns stack slots that cannot safely cross
        // this helper boundary.  Preserve the first return in the registry.
        snapshot.first = result.get<sol::object>();
    }
    return snapshot;
}

std::shared_ptr<void> make_bytecode_cache_store()
{
    return std::make_shared<bytecode_cache_store>();
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
