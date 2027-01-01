#include "domains/systems/flexbuffer_cache.h"

#include "domains/systems/json_loader_buffer.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <flatbuffers/flexbuffers.h>

#if !defined(_WIN32)
    #include <sys/stat.h>
#endif

#include "domains/systems/cata_utility.h"
#include "domains/systems/fast_flexbuffer_parser.h"
#include "domains/systems/filesystem.h"
#include "domains/game/init.h"
#include "domains/systems/json.h"
#include "domains/systems/mmap_file.h"
#ifndef NO_STALE_DATA_WARN
    #include "domains/systems/debug.h" // IWYU pragma: keep
    #include "domains/systems/options.h" // IWYU pragma: keep
#endif
namespace
{

bool stat_source_file_fast( const std::filesystem::path &disk_path,
                            std::uint64_t &size_out,
                            std::int64_t &mtime_ms_out )
{
#if !defined(_WIN32)
    struct stat st {};
    if( ::stat( disk_path.c_str(), &st ) != 0 || !S_ISREG( st.st_mode ) ) {
        return false;
    }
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
    std::error_code ec;
    if( !std::filesystem::is_regular_file( disk_path, ec ) || ec ) {
        return false;
    }
    const std::uintmax_t raw_size = std::filesystem::file_size( disk_path, ec );
    const std::filesystem::file_time_type raw_mtime =
        ec ? std::filesystem::file_time_type{} :
        std::filesystem::last_write_time( disk_path, ec );
    if( ec ) {
        return false;
    }
    size_out = static_cast<std::uint64_t>( raw_size );
    mtime_ms_out = static_cast<std::int64_t>(
                       std::chrono::duration_cast<std::chrono::milliseconds>(
                           raw_mtime.time_since_epoch() ).count() );
    return true;
#endif
}

std::filesystem::file_time_type get_file_mtime_millis( const std::filesystem::path &path,
        std::error_code &ec )
{
    std::filesystem::file_time_type ret = std::filesystem::last_write_time( path, ec );
    if( ec ) {
        return ret;
    }
    // Truncate to nearest millisecond.
    ret = std::filesystem::file_time_type( std::chrono::milliseconds(
            std::chrono::duration_cast<std::chrono::milliseconds>( ret.time_since_epoch() ).count() ) );
    return ret;
}

} // namespace

namespace
{
struct flexbuffer_vector_storage : flexbuffer_storage {
    std::vector<uint8_t> buffer_;

    explicit flexbuffer_vector_storage( std::vector<uint8_t> &&buffer ) : buffer_{ std::move( buffer ) } {}

    const uint8_t *data() const override {
        return buffer_.data();
    }

    size_t size() const override {
        return buffer_.size();
    }
};

struct flexbuffer_mmap_storage : flexbuffer_storage {
    std::shared_ptr<const mmap_file> mmap_handle_;

    explicit flexbuffer_mmap_storage( std::shared_ptr<const mmap_file> mmap_handle ) : mmap_handle_{ std::move( mmap_handle ) } {}

    const uint8_t *data() const override {
        return static_cast<const uint8_t *>( mmap_handle_->base() );
    }
    size_t size() const override {
        return mmap_handle_->len();
    }
};

struct flexbuffer_slice_storage : flexbuffer_storage {
    std::shared_ptr<const std::string> owner_;
    size_t offset_ = 0;
    size_t size_ = 0;

    flexbuffer_slice_storage( std::shared_ptr<const std::string> owner, size_t offset,
                              size_t size ) noexcept
        : owner_( std::move( owner ) ), offset_( offset ), size_( size ) {}

    const uint8_t *data() const override {
        return reinterpret_cast<const uint8_t *>( owner_->data() + offset_ );
    }

    size_t size() const override {
        return size_;
    }
};
} // namespace

parsed_flexbuffer::parsed_flexbuffer( std::shared_ptr<flexbuffer_storage> storage )
    : storage_{ std::move( storage ) }
{
    // TODO assert?
}

namespace
{
struct file_flexbuffer : parsed_flexbuffer {
        file_flexbuffer(
            std::shared_ptr<flexbuffer_storage> &&storage,
            std::filesystem::path &&source_file_path,
            std::filesystem::file_time_type mtime,
            size_t offset )
            : parsed_flexbuffer( std::move( storage ) ),
              source_file_path_{ std::move( source_file_path ) },
              mtime_{ mtime },
              offset_{ static_cast<std::streampos>( offset ) } {}

        ~file_flexbuffer() override = default;

        bool is_stale() const override {
            std::error_code ec;
            std::filesystem::file_time_type mtime = get_file_mtime_millis( source_file_path_, ec );
            if( ec ) {
                // Assume yes out of date.
                return true;
            }
            return mtime != mtime_;
        }

        std::unique_ptr<std::istream> get_source_stream() const noexcept( false ) override {
            std::unique_ptr<std::istream> ifs = read_maybe_compressed_file( source_file_path_ );
            if( !ifs || !ifs->good() ) {
                return nullptr;
            }
            ifs->seekg( offset_ );
            return ifs;
        }

        std::filesystem::path get_source_path() const noexcept override {
            return source_file_path_;
        }

    private:
        std::filesystem::path source_file_path_;
        std::filesystem::file_time_type mtime_;
        std::streampos offset_;
};
} // namespace

namespace
{
struct string_flexbuffer : parsed_flexbuffer {
        string_flexbuffer( std::shared_ptr<flexbuffer_storage> &&storage, std::string &&source,
                           size_t offset = 0 )
            : parsed_flexbuffer{ std::move( storage ) },
              source_{ std::move( source ) },
              offset_{ offset } {}

        ~string_flexbuffer() override = default;

        bool is_stale() const override {
            return false;
        }

        std::unique_ptr<std::istream> get_source_stream() const override {
            // This makes a copy but it should only be called in error conditions, and
            // strings parsed to json at runtime tend to be short anyway.
            auto stream = std::make_unique<std::istringstream>( source_ );
            if( offset_ > 0 ) {
                stream->seekg( static_cast<std::streamoff>( offset_ ) );
            }
            return stream;
        }

        std::filesystem::path get_source_path() const noexcept override {
            return {};
        }

    private:
        std::string source_;
        size_t offset_ = 0;
};

struct owned_buffer_flexbuffer : parsed_flexbuffer {
    owned_buffer_flexbuffer( std::shared_ptr<flexbuffer_storage> storage,
                             std::shared_ptr<const char[]> source ) :
        parsed_flexbuffer( std::move( storage ) ), source_( std::move( source ) ) {}

    bool is_stale() const override {
        return false;
    }
    std::filesystem::path get_source_path() const noexcept override {
        return {};
    }
    std::unique_ptr<std::istream> get_source_stream() const override {
        // Copy only for error reporting; normal map loading keeps the original
        // allocation and its resource reservation until parsing has finished.
        return std::make_unique<std::istringstream>( std::string( source_.get() ) );
    }

    std::shared_ptr<const char[]> source_;
};

struct direct_flexbuffer : parsed_flexbuffer {
    explicit direct_flexbuffer( std::shared_ptr<flexbuffer_storage> storage ) :
        parsed_flexbuffer( std::move( storage ) ) {}

    bool is_stale() const override {
        return false;
    }

    std::unique_ptr<std::istream> get_source_stream() const override {
        return nullptr;
    }

    std::filesystem::path get_source_path() const noexcept override {
        return {};
    }
};
} // namespace

// NOLINTNEXTLINE(misc-use-internal-linkage): forward-declared in flexbuffer_cache.h
class flexbuffer_disk_cache
{
    public:
        static std::unique_ptr<flexbuffer_disk_cache> init_from_folder( const std::filesystem::path
                &cache_path,
                const std::filesystem::path &root_path ) {
            // Private constructor, make_unique doesn't have access.
            std::unique_ptr<flexbuffer_disk_cache> cache{ new flexbuffer_disk_cache( cache_path, root_path ) };

            std::string cache_path_string = cache_path.u8string();
            std::vector<std::string> all_cached_flexbuffers = get_files_from_path(
                        ".fb",
                        cache_path_string,
                        true,
                        true );

            for( const std::string &cached_flexbuffer : all_cached_flexbuffers ) {
                // The file path format is <input file>.<mtime>.fb
                // So find the second-to-last-dot
                std::filesystem::path cached_flexbuffer_path = std::filesystem::u8path( cached_flexbuffer );
                std::filesystem::path json_with_mtime = cached_flexbuffer_path.stem();
                std::string mtime_str = json_with_mtime.extension().u8string();
                std::filesystem::path original_json_file_name = json_with_mtime.stem();
                if( mtime_str.empty() || original_json_file_name.empty() ) {
                    // Not a recognized flexbuffer filename.
                    remove_file( cached_flexbuffer );
                    continue;
                }

                // Explicit constructor from milliseconds to file_time_type.
                std::filesystem::file_time_type cached_mtime = std::filesystem::file_time_type(
                            std::chrono::milliseconds( std::strtoull(
                                    // extension() returns a string with the leading .
                                    mtime_str.c_str() + 1,
                                    nullptr, 0 ) ) );

                std::filesystem::path root_relative_json_path =
                    cached_flexbuffer_path.parent_path().lexically_relative(
                        cache_path ) / original_json_file_name;
                std::string root_relative_json_path_string = root_relative_json_path.u8string();

                // Don't just blindly insert, we may end up in a situation with multiple flexbuffers for the same input json
                auto old_entry = cache->cached_flexbuffers_.find( root_relative_json_path_string );
                if( old_entry != cache->cached_flexbuffers_.end() ) {
                    if( old_entry->second.mtime < cached_mtime ) {
                        // Lets only keep the newest.
                        remove_file( old_entry->second.flexbuffer_path.u8string() );
                        old_entry->second = disk_cache_entry{ cached_flexbuffer_path, cached_mtime };
                    } else {
                        // The file we're iterating is older than the cached entry.
                        remove_file( cached_flexbuffer );
                    }

                } else {
                    cache->cached_flexbuffers_.emplace( root_relative_json_path_string, disk_cache_entry{ cached_flexbuffer_path, cached_mtime } );
                }
            }
            return cache;
        }

        bool has_cached_flexbuffer_for_json( const std::filesystem::path &json_source_path ) {
            return cached_flexbuffers_.count( json_source_path.u8string() ) > 0;
        }

        std::filesystem::file_time_type cached_mtime_for_json( const std::filesystem::path
                &json_source_path ) {
            auto it = cached_flexbuffers_.find( json_source_path.u8string() );
            if( it != cached_flexbuffers_.end() ) {
                return it->second.mtime;
            }
            return {};
        }

        std::shared_ptr<flexbuffer_mmap_storage> load_flexbuffer_if_not_stale(
            const std::filesystem::path &lexically_normal_json_source_path ) {
            std::shared_ptr<flexbuffer_mmap_storage> storage;

            std::filesystem::path root_relative_source_path =
                lexically_normal_json_source_path.lexically_relative(
                    root_path_ ).lexically_normal();

            // Is there even a potential cached flexbuffer for this file.
            auto disk_entry = cached_flexbuffers_.find( root_relative_source_path.u8string() );
            if( disk_entry == cached_flexbuffers_.end() ) {
                return storage;
            }

            std::error_code ec;
            std::filesystem::file_time_type source_mtime = get_file_mtime_millis(
                        lexically_normal_json_source_path, ec );
            if( ec ) {
                return storage;
            }

            // Does the source file's mtime match what we cached previously
            if( source_mtime != disk_entry->second.mtime ) {
#ifndef NO_STALE_DATA_WARN
                std::string filepath_and_name = disk_entry->first;
                // we use this as an exclusion condition. Configuration options can be changed all the time, we don't want to warn over those. Same for achievements.
                bool stale_game_data = *root_relative_source_path.begin() != std::filesystem::u8path( "config" ) &&
                                       *root_relative_source_path.begin() != std::filesystem::u8path( "achievements" ) &&
                                       *root_relative_source_path.begin() != std::filesystem::u8path( "templates" );
                if( stale_game_data ) {
                    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                                           "WARN_ON_MODIFIED" ) ) {
                        debugmsg( "Stale game data detected at %s, did you overwrite old files?  When updating the game you must install to a fresh folder, overwriting old files will cause errors.",
                                  filepath_and_name );
                    } else {
                        // we still log the modification warning even if the option is disabled, for sifting bug reports
                        DebugLog( D_WARNING, D_MAIN ) << "Stale game data detected (error disabled by user): " <<
                                                      filepath_and_name;
                    }
                }
#endif
                // Cached flexbuffer on disk is out of date, remove it.
                remove_file( disk_entry->second.flexbuffer_path.u8string() );
                cached_flexbuffers_.erase( disk_entry );
                return storage;
            }

            // Try to mmap the cached flexbuffer
            std::shared_ptr<const mmap_file> mmap_handle = mmap_file::map_file(
                        disk_entry->second.flexbuffer_path );
            if( !mmap_handle ) {
                return storage;
            }

            storage = std::make_shared<flexbuffer_mmap_storage>( mmap_handle );

            return storage;
        }

        bool save_to_disk( const std::filesystem::path &lexically_normal_json_source_path,
                           const std::vector<uint8_t> &flexbuffer_binary ) {
            std::error_code ec;
            std::string json_source_path_string = lexically_normal_json_source_path.u8string();
            std::filesystem::file_time_type mtime = get_file_mtime_millis( lexically_normal_json_source_path,
                                                    ec );
            if( ec ) {
                return false;
            }

            int64_t mtime_ms = std::chrono::duration_cast<std::chrono::milliseconds>
                               ( mtime.time_since_epoch() ).count();

            // Doing some variable reuse to avoid copies.
            std::filesystem::path flexbuffer_path = ( cache_path_ /
                                                    lexically_normal_json_source_path.lexically_relative(
                                                            root_path_ ) ).remove_filename();

            assure_dir_exist( flexbuffer_path );

            std::filesystem::path flexbuffer_filename = lexically_normal_json_source_path.filename();
            flexbuffer_filename += std::filesystem::u8path( "." + std::to_string( mtime_ms ) + ".fb" );
            flexbuffer_path /= flexbuffer_filename;
            std::ofstream fb( flexbuffer_path, std::ofstream::binary );
            if( !fb.good() ) {
                return false;
            }

            fb.write( reinterpret_cast<const char *>( flexbuffer_binary.data() ), flexbuffer_binary.size() );
            if( !fb.good() ) {
                return false;
            }

            fb.close();
            cached_flexbuffers_[lexically_normal_json_source_path.lexically_relative(
                                    root_path_ ).lexically_normal().u8string()] =
                                        disk_cache_entry{ flexbuffer_path, mtime };

            return true;
        }

        void prepare_parallel_item( flexbuffer_parallel_item &item ) const {
            const std::filesystem::path rel_path =
                item.lexically_normal_json_path.lexically_relative( root_path_ ).lexically_normal();
            item.root_relative_key = rel_path.u8string();
            item.cache_parent_dir = ( cache_path_ / rel_path ).remove_filename();
            const auto it = cached_flexbuffers_.find( item.root_relative_key );
            if( it != cached_flexbuffers_.end() ) {
                item.has_existing = true;
                item.existing_fb_path = it->second.flexbuffer_path;
                item.existing_mtime_ms =
                    std::chrono::duration_cast<std::chrono::milliseconds>(
                        it->second.mtime.time_since_epoch() ).count();
            }
        }

        void commit_parallel_item( const flexbuffer_parallel_item &item ) {
            if( item.stale_cache_entry ) {
                const auto disk_entry = cached_flexbuffers_.find( item.root_relative_key );
                if( disk_entry != cached_flexbuffers_.end() ) {
#ifndef NO_STALE_DATA_WARN
                    const std::filesystem::path rel_path =
                        std::filesystem::u8path( item.root_relative_key );
                    const bool stale_game_data =
                        !rel_path.empty() &&
                        *rel_path.begin() != std::filesystem::u8path( "config" ) &&
                        *rel_path.begin() != std::filesystem::u8path( "achievements" ) &&
                        *rel_path.begin() != std::filesystem::u8path( "templates" );
                    if( stale_game_data ) {
                        if( options_manager::get_option<bool>(
                                DynamicDataLoader::get_instance().options(),
                                "WARN_ON_MODIFIED" ) ) {
                            debugmsg( "Stale game data detected at %s, did you overwrite old files?  When updating the game you must install to a fresh folder, overwriting old files will cause errors.",
                                      disk_entry->first );
                        } else {
                            DebugLog( D_WARNING, D_MAIN )
                                    << "Stale game data detected (error disabled by user): "
                                    << disk_entry->first;
                        }
                    }
#endif
                    remove_file( disk_entry->second.flexbuffer_path.u8string() );
                    cached_flexbuffers_.erase( disk_entry );
                }
            }
            if( item.wrote_new_fb ) {
                const std::filesystem::file_time_type mtime(
                    std::chrono::milliseconds( item.existing_mtime_ms ) );
                cached_flexbuffers_[item.root_relative_key] =
                    disk_cache_entry{ item.new_fb_write_path, mtime };
            }
        }

    private:
        explicit flexbuffer_disk_cache( std::filesystem::path cache_path,
                                        std::filesystem::path root_path ) : cache_path_{ std::move( cache_path ) },
            root_path_{ std::move( root_path ) } {}

        std::filesystem::path cache_path_;
        std::filesystem::path root_path_;

        struct disk_cache_entry {
            std::filesystem::path flexbuffer_path;
            std::filesystem::file_time_type mtime;
        };
        // Maps game root relative json source path to the most recent cached flexbuffer we have on disk for it.
        std::unordered_map<std::string, disk_cache_entry> cached_flexbuffers_;
};

flexbuffer_cache::flexbuffer_cache( const std::filesystem::path &cache_directory,
                                    const std::filesystem::path &root_directory )
{
    if( !cache_directory.empty() ) {
        disk_cache_ = flexbuffer_disk_cache::init_from_folder( cache_directory, root_directory );
    }
}

flexbuffer_cache::~flexbuffer_cache() = default;

std::shared_ptr<parsed_flexbuffer> flexbuffer_cache::parse( std::filesystem::path json_source_path,
        size_t offset )
{
    std::string json_source_path_string = json_source_path.generic_u8string();
    std::shared_ptr<const mmap_file> json_source = mmap_file::map_file( json_source_path );
    if( !json_source ) {
        throw std::runtime_error( "Failed to mmap " + json_source_path_string );
    }

    if( offset >= json_source->len() ) {
        throw std::runtime_error( "JSON offset is outside " + json_source_path_string );
    }
    const char *json_text = reinterpret_cast<const char *>( json_source->base() ) + offset;
    const size_t json_len = json_source->len() - offset;
    std::vector<uint8_t> fb = ccb::systems::parse_json_slice_to_flexbuffer(
                                  json_text, json_len, nullptr, json_source_path_string.c_str() );

    auto storage = std::make_shared<flexbuffer_vector_storage>( std::move( fb ) );

    std::error_code ec;
    // If we got this far we can get the mtime.
    std::filesystem::file_time_type mtime = get_file_mtime_millis( json_source_path, ec );
    ( void )ec;

    return std::make_shared<file_flexbuffer>(
               std::move( storage ),
               std::move( json_source_path ),
               mtime,
               offset );
}

std::shared_ptr<parsed_flexbuffer> flexbuffer_cache::parse_and_cache(
    std::filesystem::path lexically_normal_json_source_path, size_t offset )
{

    // Is our cache potentially stale?
    if( disk_cache_ && offset == 0 ) {
        std::shared_ptr<flexbuffer_mmap_storage> cached_storage = disk_cache_->load_flexbuffer_if_not_stale(
                    lexically_normal_json_source_path );
        if( cached_storage ) {
            std::error_code ec;
            std::filesystem::file_time_type mtime = get_file_mtime_millis( lexically_normal_json_source_path,
                                                    ec );
            ( void )ec;

            return std::make_shared<file_flexbuffer>( std::move( cached_storage ),
                    std::move( lexically_normal_json_source_path ), mtime, offset );
        }
    }

    std::string json_source_path_string = lexically_normal_json_source_path.generic_u8string();
    std::vector<uint8_t> fb;
    if( std::shared_ptr<const mmap_file> mapped = mmap_file::map_file(
                lexically_normal_json_source_path ) ) {
        if( offset >= mapped->len() ) {
            throw std::runtime_error( "JSON offset is outside " + json_source_path_string );
        }
        const char *json_text = reinterpret_cast<const char *>( mapped->base() ) + offset;
        fb = ccb::systems::parse_json_slice_to_flexbuffer(
                 json_text, mapped->len() - offset, nullptr, json_source_path_string.c_str() );
    } else {
        std::optional<std::string> json_file_contents = read_whole_file(
                    lexically_normal_json_source_path );
        if( !json_file_contents.has_value() || json_file_contents->empty() ) {
            throw std::runtime_error( "Failed to read " + json_source_path_string );
        }
        std::string &json_source = *json_file_contents;
        if( offset >= json_source.size() ) {
            throw std::runtime_error( "JSON offset is outside " + json_source_path_string );
        }
        const char *json_text = json_source.c_str() + offset;
        fb = ccb::systems::parse_json_slice_to_flexbuffer(
                 json_text, json_source.size() - offset, json_text,
                 json_source_path_string.c_str() );
    }

    if( disk_cache_ && offset == 0 ) {
        disk_cache_->save_to_disk( lexically_normal_json_source_path, fb );
    }

    auto storage = std::make_shared<flexbuffer_vector_storage>( std::move( fb ) );

    std::error_code ec;
    std::filesystem::file_time_type mtime = std::filesystem::last_write_time(
            lexically_normal_json_source_path, ec );
    if( ec ) {
        // Whatever.
    }

    return std::make_shared<file_flexbuffer>( std::move( storage ),
            std::move( lexically_normal_json_source_path ),
            mtime, offset );
}

void flexbuffer_cache::prepare_parallel_item( flexbuffer_parallel_item &item ) const
{
    if( disk_cache_ ) {
        disk_cache_->prepare_parallel_item( item );
    }
}

void flexbuffer_cache::execute_parallel_item( flexbuffer_parallel_item &item ) noexcept
{
    try {
        item.stat_ok = stat_source_file_fast( item.disk_path, item.file_size, item.file_mtime_ms );
        if( !item.stat_ok ) {
            throw JsonError( item.lexically_normal_json_path.generic_u8string() +
                             " does not exist." );
        }
        std::error_code mtime_ec;
        const std::filesystem::file_time_type mtime =
            get_file_mtime_millis( item.disk_path, mtime_ec );
        const std::int64_t fs_mtime_ms =
            mtime_ec ? item.file_mtime_ms :
            static_cast<std::int64_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    mtime.time_since_epoch() ).count() );
        if( item.has_existing ) {
            if( !mtime_ec && item.existing_mtime_ms == fs_mtime_ms ) {
                if( std::shared_ptr<const mmap_file> mmap_handle =
                        mmap_file::map_file( item.existing_fb_path ) ) {
                    auto storage = std::make_shared<flexbuffer_mmap_storage>( mmap_handle );
                    item.parsed = std::make_shared<file_flexbuffer>(
                                      std::move( storage ),
                                      std::filesystem::path( item.lexically_normal_json_path ),
                                      mtime, 0 );
                    return;
                }
            } else {
                item.stale_cache_entry = true;
            }
        }

        const std::string src_str = item.lexically_normal_json_path.generic_u8string();
        std::vector<uint8_t> fb;
        if( std::shared_ptr<const mmap_file> mapped =
                mmap_file::map_file( item.disk_path ) ) {
            const char *json_text = reinterpret_cast<const char *>( mapped->base() );
            fb = ccb::systems::parse_json_slice_to_flexbuffer(
                     json_text, mapped->len(), nullptr, src_str.c_str() );
        } else {
            std::optional<std::string> contents = read_whole_file( item.disk_path );
            if( !contents.has_value() || contents->empty() ) {
                throw std::runtime_error( "Failed to read " + src_str );
            }
            fb = ccb::systems::parse_json_slice_to_flexbuffer(
                     contents->c_str(), contents->size(), contents->c_str(), src_str.c_str() );
        }

        if( !mtime_ec && !item.cache_parent_dir.empty() ) {
            std::filesystem::path fb_filename = item.lexically_normal_json_path.filename();
            fb_filename += std::filesystem::u8path(
                               "." + std::to_string( fs_mtime_ms ) + ".fb" );
            std::filesystem::path fb_out_path = item.cache_parent_dir / fb_filename;
            std::ofstream out( fb_out_path, std::ofstream::binary );
            if( out.good() ) {
                out.write( reinterpret_cast<const char *>( fb.data() ),
                           static_cast<std::streamsize>( fb.size() ) );
                if( out.good() ) {
                    out.close();
                    item.existing_mtime_ms = fs_mtime_ms;
                    item.new_fb_write_path = std::move( fb_out_path );
                    item.wrote_new_fb = true;
                }
            }
        }

        auto storage = std::make_shared<flexbuffer_vector_storage>( std::move( fb ) );
        item.parsed = std::make_shared<file_flexbuffer>(
                          std::move( storage ),
                          std::filesystem::path( item.lexically_normal_json_path ),
                          mtime, 0 );
    } catch( ... ) {
        item.error = std::current_exception();
    }
}

void flexbuffer_cache::commit_parallel_item( flexbuffer_parallel_item &item )
{
    if( disk_cache_ ) {
        disk_cache_->commit_parallel_item( item );
    }
}

std::shared_ptr<parsed_flexbuffer> flexbuffer_cache::parse_buffer( std::string buffer )
{
    return parse_buffer_at_offset( std::move( buffer ), 0 );
}

std::shared_ptr<parsed_flexbuffer> flexbuffer_cache::parse_buffer_at_offset(
    std::string buffer, const size_t offset )
{
    if( offset > buffer.size() ) {
        throw std::runtime_error( "JSON offset is outside in-memory buffer" );
    }
    const char *json_text = buffer.c_str() + offset;
    std::vector<uint8_t> fb = ccb::systems::parse_json_slice_to_flexbuffer(
                                  json_text, buffer.size() - offset, json_text, nullptr );
    auto storage = std::make_shared<flexbuffer_vector_storage>( std::move( fb ) );
    return std::make_shared<string_flexbuffer>( std::move( storage ), std::move( buffer ),
            offset );
}

std::shared_ptr<parsed_flexbuffer> flexbuffer_cache::wrap_flexbuffer( std::vector<uint8_t> buffer )
noexcept
{
    auto storage = std::make_shared<flexbuffer_vector_storage>( std::move( buffer ) );
    return std::make_shared<direct_flexbuffer>( std::move( storage ) );
}

std::shared_ptr<parsed_flexbuffer> flexbuffer_cache::wrap_flexbuffer_slice(
    std::shared_ptr<const std::string> owner, size_t offset, size_t size ) noexcept
{
    if( !owner || size == 0 || offset > owner->size() || size > owner->size() - offset ) {
        return nullptr;
    }
    auto storage = std::make_shared<flexbuffer_slice_storage>( std::move( owner ), offset, size );
    return std::make_shared<direct_flexbuffer>( std::move( storage ) );
}

JsonValue json_from_owned_buffer( std::shared_ptr<const char[]> buffer )
{
    if( !buffer ) {
        throw JsonError( "Cannot parse a null source buffer" );
    }
    const char *raw = buffer.get();
    std::vector<uint8_t> fb = ccb::systems::parse_json_slice_to_flexbuffer(
                                  raw, std::strlen( raw ), raw, nullptr );
    auto storage = std::make_shared<flexbuffer_vector_storage>( std::move( fb ) );
    auto parsed = std::make_shared<owned_buffer_flexbuffer>( std::move( storage ),
                  std::move( buffer ) );
    flexbuffers::Reference root = flexbuffer_root_from_storage( parsed->get_storage() );
    return JsonValue( std::move( parsed ), root, nullptr, 0 );
}
