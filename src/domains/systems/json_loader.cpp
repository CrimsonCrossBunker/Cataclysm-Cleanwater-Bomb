#include "domains/systems/json_loader.h"

#include <filesystem>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/native_file_path.h"
#include "domains/systems/path_info.h"
#include "sim/world/opaque_sync.h"

namespace
{
std::unique_ptr<flexbuffer_cache> base_cache_ptr;
std::unique_ptr<flexbuffer_cache> config_cache_ptr;
std::unique_ptr<flexbuffer_cache> data_cache_ptr;
std::filesystem::path memorial_cache_root;
std::unique_ptr<flexbuffer_cache> memorial_cache_ptr;
std::filesystem::path user_cache_root;
std::unique_ptr<flexbuffer_cache> user_cache_ptr;

flexbuffer_cache &base_cache()
{
    if( !base_cache_ptr ) {
        base_cache_ptr = std::make_unique<flexbuffer_cache>(
                             ( PATH_INFO::base_path() / std::filesystem::u8path( "cache" ) ).get_unrelative_path(),
                             PATH_INFO::base_path().get_unrelative_path() );
    }
    return *base_cache_ptr;
}

flexbuffer_cache &config_cache()
{
    if( !config_cache_ptr ) {
        config_cache_ptr = std::make_unique<flexbuffer_cache>(
                               ( PATH_INFO::config_dir_path() / std::filesystem::u8path( "cache" ) ).get_unrelative_path(),
                               PATH_INFO::config_dir_path().get_unrelative_path() );
    }
    return *config_cache_ptr;
}

flexbuffer_cache &data_cache()
{
    if( !data_cache_ptr ) {
        data_cache_ptr = std::make_unique<flexbuffer_cache>(
                             ( PATH_INFO::datadir_path() / std::filesystem::u8path( "cache" ) ).get_unrelative_path(),
                             PATH_INFO::datadir_path().get_unrelative_path() );
    }
    return *data_cache_ptr;
}

flexbuffer_cache &memorial_cache()
{
    const std::filesystem::path root = PATH_INFO::memorialdir_path().get_unrelative_path();
    if( !memorial_cache_ptr || memorial_cache_root != root ) {
        memorial_cache_ptr = std::make_unique<flexbuffer_cache>(
                                 root / std::filesystem::u8path( "cache" ), root );
        memorial_cache_root = root;
    }
    return *memorial_cache_ptr;
}

flexbuffer_cache &user_cache()
{
    const std::filesystem::path root = PATH_INFO::user_dir_path().get_unrelative_path();
    if( !user_cache_ptr || user_cache_root != root ) {
        user_cache_ptr = std::make_unique<flexbuffer_cache>(
                             root / std::filesystem::u8path( "cache" ), root );
        user_cache_root = root;
    }
    return *user_cache_ptr;
}

std::unordered_map<std::string, std::unique_ptr<flexbuffer_cache>> save_caches;

// There's no measurable need to persist flatbuffers for save data, so just create a per-world 'cache' which parses
// but doesn't disk-cache the parsed flatbuffer.
flexbuffer_cache &cache_for_save( const cata_path &path )
{
    // Assume lexically normal path; first path element is the world name
    const std::filesystem::path &rel_path = path.get_relative_path();
    const auto path_it = rel_path.begin();
    const std::filesystem::path worldname_path =
        path_it != rel_path.end() ? *path_it : std::filesystem::path{};
    const std::string worldname_str = worldname_path.u8string();

    auto it = save_caches.find( worldname_str );
    if( it == save_caches.end() ) {
        it = save_caches.emplace( worldname_str,
                                  std::make_unique<flexbuffer_cache>( std::filesystem::path(),
                                          std::filesystem::u8path( PATH_INFO::savedir() ) / worldname_path ) ).first;
    }

    return *it->second;
}

flexbuffer_cache &cache_for_lexically_normal_path( const cata_path &path )
{
    switch( path.get_logical_root() ) {
        case cata_path::root_path::base:
            return base_cache();
        case cata_path::root_path::config:
            return config_cache();
        case cata_path::root_path::data:
            return data_cache();
        case cata_path::root_path::memorial:
            return memorial_cache();
        case cata_path::root_path::save:
            // Saves we store data one per save.
            // But also... per character per save.
            return cache_for_save( path );
        case cata_path::root_path::user:
            return user_cache();
        case cata_path::root_path::unknown:
        default:
            cata_fatal( "Cannot create cache for unknown path %s",
                        path.generic_u8string() );
    }
}

// The file pointed to by source_file must exist.
std::optional<JsonValue> from_path_at_offset_opt_impl( const cata_path &source_file,
        size_t offset )
{
    cata_path lexically_normal_path = source_file.lexically_normal();
    std::shared_ptr<parsed_flexbuffer> buffer;
    if( lexically_normal_path.get_logical_root() != cata_path::root_path::unknown ) {
        flexbuffer_cache &cache = cache_for_lexically_normal_path( lexically_normal_path );
        buffer = cache.parse_and_cache(
                     lexically_normal_path.get_unrelative_path(), offset );
    } else {
        buffer = flexbuffer_cache::parse( lexically_normal_path.get_unrelative_path(), offset );
    }
    if( !buffer ) {
        return std::nullopt;
    }

    flexbuffers::Reference buffer_root = flexbuffer_root_from_storage( buffer->get_storage() );
    return JsonValue( std::move( buffer ), buffer_root, nullptr, 0 );
}

} // namespace

std::optional<JsonValue> json_loader::from_path_at_offset_opt( const cata_path &source_file,
        size_t offset ) noexcept( false )
{
    if( !file_exist( source_file.get_unrelative_path() ) ) {
        return std::nullopt;
    }
    return from_path_at_offset_opt_impl( source_file, offset );
}

std::optional<JsonValue> json_loader::from_path_opt( const cata_path &source_file ) noexcept(
    false )
{
    return from_path_at_offset_opt( source_file, 0 );
}

JsonValue json_loader::from_path_at_offset( const cata_path &source_file,
        size_t offset ) noexcept( false )
{
    std::filesystem::path unrelative_path = source_file.get_unrelative_path();
    if( !file_exist( unrelative_path ) ) {
        throw JsonError( unrelative_path.generic_u8string() + " does not exist." );
    }
    auto obj = from_path_at_offset_opt_impl( source_file, offset );

    if( !obj ) {
        throw JsonError( "Json file " + unrelative_path.generic_u8string() +
                         " did not contain valid json" );
    }
    return std::move( *obj );
}

JsonValue json_loader::from_path( const cata_path &source_file ) noexcept( false )
{
    return from_path_at_offset( source_file, 0 );
}

void json_loader::preload_paths_batch( const std::vector<cata_path> &source_files,
                                       const std::size_t begin_idx, const std::size_t end_idx,
                                       std::vector<preloaded_json_file> &out )
{
    out.clear();
    if( begin_idx >= end_idx || end_idx > source_files.size() ) {
        return;
    }
    const std::size_t count = end_idx - begin_idx;
    std::vector<flexbuffer_parallel_item> items( count );
    std::vector<flexbuffer_cache *> caches( count, nullptr );
    std::unordered_set<std::string> ensured_dirs;

    for( std::size_t k = 0; k < count; ++k ) {
        const cata_path norm = source_files[begin_idx + k].lexically_normal();
        flexbuffer_parallel_item &item = items[k];
        item.lexically_normal_json_path = norm.get_unrelative_path();
        item.disk_path = native_file_path( item.lexically_normal_json_path );
        if( norm.get_logical_root() != cata_path::root_path::unknown ) {
            flexbuffer_cache &cache = cache_for_lexically_normal_path( norm );
            caches[k] = &cache;
            cache.prepare_parallel_item( item );
            if( !item.cache_parent_dir.empty() ) {
                const std::string dir_key = item.cache_parent_dir.generic_u8string();
                if( ensured_dirs.insert( dir_key ).second ) {
                    assure_dir_exist( item.cache_parent_dir );
                }
            }
        }
    }

    if( count == 1U ) {
        flexbuffer_cache::execute_parallel_item( items[0] );
    } else {
        ccb::sim::parallel_for_compute_dynamic(
            static_cast<int>( count ),
        [&items]( const int idx ) {
            flexbuffer_cache::execute_parallel_item( items[static_cast<std::size_t>( idx )] );
        } );
    }

    out.resize( count );
    for( std::size_t k = 0; k < count; ++k ) {
        flexbuffer_parallel_item &item = items[k];
        if( caches[k] != nullptr ) {
            caches[k]->commit_parallel_item( item );
        }
        preloaded_json_file &dst = out[k];
        dst.disk_path = std::move( item.disk_path );
        dst.file_size = item.file_size;
        dst.file_mtime_ms = item.file_mtime_ms;
        dst.stat_ok = item.stat_ok;
        dst.error = item.error;
        if( !dst.error && item.parsed ) {
            flexbuffers::Reference root =
                flexbuffer_root_from_storage( item.parsed->get_storage() );
            dst.value.emplace( std::move( item.parsed ), root, nullptr, 0 );
        }
    }
}

JsonValue json_loader::from_path_uncached( const std::filesystem::path &source_file,
        const size_t offset ) noexcept( false )
{
    std::shared_ptr<parsed_flexbuffer> buffer = flexbuffer_cache::parse( source_file, offset );
    if( !buffer ) {
        throw JsonError( "Json file " + source_file.generic_u8string() +
                         " did not contain valid json" );
    }
    flexbuffers::Reference buffer_root = flexbuffer_root_from_storage( buffer->get_storage() );
    return JsonValue( std::move( buffer ), buffer_root, nullptr, 0 );
}

JsonValue json_loader::from_string( std::string data ) noexcept( false )
{
    return from_string_at_offset( std::move( data ), 0 );
}

JsonValue json_loader::from_string_at_offset( std::string data,
        const size_t offset ) noexcept( false )
{
    std::shared_ptr<parsed_flexbuffer> buffer =
        flexbuffer_cache::parse_buffer_at_offset( std::move( data ), offset );
    if( !buffer ) {
        throw JsonError( "Failed to parse string into json" );
    }

    flexbuffers::Reference buffer_root = flexbuffer_root_from_storage( buffer->get_storage() );
    return JsonValue( std::move( buffer ), buffer_root, nullptr, 0 );
}

std::optional<JsonValue> json_loader::from_string_opt( std::string const &data ) noexcept( false )
{
    std::optional<JsonValue> ret;
    try {
        ret = from_string( data );
    } catch( JsonError &e ) {
        ret = std::nullopt;
    }
    return ret;
}

JsonValue json_loader::from_flexbuffer( std::vector<uint8_t> buffer ) noexcept( false )
{
    std::shared_ptr<parsed_flexbuffer> parsed =
        flexbuffer_cache::wrap_flexbuffer( std::move( buffer ) );
    if( !parsed ) {
        throw JsonError( "Failed to wrap direct flexbuffer" );
    }
    flexbuffers::Reference buffer_root = flexbuffer_root_from_storage( parsed->get_storage() );
    return JsonValue( std::move( parsed ), buffer_root, nullptr, 0 );
}

JsonValue json_loader::from_flexbuffer_slice( std::shared_ptr<const std::string> owner,
        size_t offset, size_t size ) noexcept( false )
{
    std::shared_ptr<parsed_flexbuffer> parsed =
        flexbuffer_cache::wrap_flexbuffer_slice( std::move( owner ), offset, size );
    if( !parsed ) {
        throw JsonError( "Failed to wrap direct flexbuffer slice" );
    }
    flexbuffers::Reference buffer_root = flexbuffer_root_from_storage( parsed->get_storage() );
    return JsonValue( std::move( parsed ), buffer_root, nullptr, 0 );
}

void json_loader::clear_caches()
{
    save_caches.clear();
    user_cache_ptr.reset();
    user_cache_root.clear();
    memorial_cache_ptr.reset();
    memorial_cache_root.clear();
    data_cache_ptr.reset();
    config_cache_ptr.reset();
    base_cache_ptr.reset();
}
