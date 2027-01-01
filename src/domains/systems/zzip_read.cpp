#include "domains/systems/zzip.h"

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#include <flatbuffers/flexbuffers.h>

#include <zstd/zstd.h>
#include <zstd/zstd_errors.h>
#include <zstd/common/xxhash.h>

#include "domains/systems/filesystem.h"
#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/mmap_file.h"
#include "domains/systems/native_file_path.h"
#include "domains/systems/zzip_internal.h"

using namespace zzip_detail;

namespace
{
bool find_flex_map_value( const flexbuffers::Map &map, const std::string_view key,
                          flexbuffers::Reference &out_val ) noexcept
{
    const flexbuffers::TypedVector keys = map.Keys();
    std::make_signed_t<size_t> low = 0;
    std::make_signed_t<size_t> high = static_cast<std::make_signed_t<size_t>>( keys.size() ) - 1;
    const char *const key_data = key.data();
    const size_t key_len = key.size();
    while( low <= high ) {
        const std::make_signed_t<size_t> mid = ( high - low ) / 2 + low;
        const char *const test_key = keys[mid].AsKey();
        int res = key_len == 0 ? static_cast<unsigned char>( test_key[0] )
                  : std::strncmp( test_key, key_data, key_len );
        if( res == 0 && test_key[key_len] != '\0' ) {
            res = 1;
        }
        if( res == 0 ) {
            out_val = map.Values()[static_cast<size_t>( mid )];
            return true;
        }
        if( res < 0 ) {
            low = mid + 1;
        } else {
            high = mid - 1;
        }
    }
    return false;
}
} // namespace

std::optional<zzip::entry_range> zzip::find_entry_range(
    const std::string_view entry_name ) const noexcept
{
    const mmap_file *const mf = active_file();
    if( !mf || mf->len() < kFooterChecksumFrameSize + 4U ) {
        return std::nullopt;
    }
    const flexbuffers::Reference root =
        flexbuffers::GetRoot( static_cast<const uint8_t *>( mf->base() ), mf->len() );
    if( !root.IsMap() ) {
        return std::nullopt;
    }
    flexbuffers::Reference entries_ref;
    if( !find_flex_map_value( root.AsMap(), kEntriesKey, entries_ref ) || !entries_ref.IsMap() ) {
        return std::nullopt;
    }
    flexbuffers::Reference entry_ref;
    if( !find_flex_map_value( entries_ref.AsMap(), entry_name, entry_ref ) || !entry_ref.IsMap() ) {
        return std::nullopt;
    }
    const flexbuffers::Map entry_map = entry_ref.AsMap();
    flexbuffers::Reference off_ref;
    flexbuffers::Reference len_ref;
    if( !find_flex_map_value( entry_map, kEntryOffsetKey, off_ref ) ||
        !find_flex_map_value( entry_map, kEntryLenKey, len_ref ) ||
        !off_ref.IsIntOrUint() || !len_ref.IsIntOrUint() ) {
        return std::nullopt;
    }
    return entry_range{
        static_cast<size_t>( off_ref.AsInt64() ),
        static_cast<size_t>( len_ref.AsInt64() )
    };
}

bool zzip::extract_entry_range_to_string_with_dctx(
    const entry_range range, std::string &out, void *const dctx_void ) const
{
    ZSTD_DCtx *const dctx = static_cast<ZSTD_DCtx *>( dctx_void );
    const mmap_file *const mf = active_file();
    if( !dctx || !mf || range.offset >= mf->len() ||
        range.len > file_capacity_at( range.offset ) ) {
        return false;
    }
    const void *file_base = ro_file_base_plus( range.offset );
    size_t file_len = range.len;
    std::optional<uint64_t> checksum_opt;
    std::tie( file_base, file_len ) = read_and_skip_entry_metadata(
                                          file_base, file_len, nullptr, &checksum_opt );
    if( !file_base || file_len == 0 || !checksum_opt.has_value() ) {
        return false;
    }
    if( XXH64( file_base, file_len, kCheckumSeed ) != *checksum_opt ) {
        return false;
    }
    unsigned long long content_size = ZSTD_getFrameContentSize( file_base, file_len );
    if( content_size == ZSTD_CONTENTSIZE_ERROR ) {
        return false;
    }
    if( content_size == ZSTD_CONTENTSIZE_UNKNOWN ) {
        content_size = ZSTD_decompressBound( file_base, file_len );
        if( ZSTD_isError( content_size ) ) {
            return false;
        }
    }
    out.resize( static_cast<size_t>( content_size ) );
    if( content_size == 0 ) {
        return true;
    }
    const size_t actual = ZSTD_decompressDCtx(
                              dctx, out.data(), out.size(), file_base, file_len );
    if( ZSTD_isError( actual ) ) {
        out.clear();
        return false;
    }
    out.resize( actual );
    return true;
}

bool zzip::get_file_string_with_dctx( const std::string_view entry_name,
                                      std::string &out, void *const dctx ) const
{
    const std::optional<entry_range> range = find_entry_range( entry_name );
    return range.has_value() && extract_entry_range_to_string_with_dctx( *range, out, dctx );
}

bool zzip::get_file_string( const std::string_view entry_name, std::string &out ) const
{
    return ctx_ != nullptr && get_file_string_with_dctx( entry_name, out, ctx_->dctx );
}

bool zzip::has_file( std::filesystem::path const &zzip_relative_path ) const
{
    return find_entry_range( zzip_relative_path.generic_u8string() ).has_value();
}

size_t zzip::get_file_size( std::filesystem::path const &zzip_relative_path ) const
{
    const std::optional<entry_range> fparams =
        find_entry_range( zzip_relative_path.generic_u8string() );
    const mmap_file *const mf = active_file();
    if( !mf || !fparams.has_value() || fparams->offset >= mf->len() ||
        fparams->len > file_capacity_at( fparams->offset ) ) {
        return 0;
    }
    const void *base = ro_file_base_plus( fparams->offset );
    size_t len = fparams->len;
    std::tie( base, len ) = read_and_skip_entry_metadata( base, len );
    if( !base || len == 0 ) {
        return 0;
    }
    size_t size = ZSTD_decompressBound( base, len );
    if( ZSTD_isError( size ) ) {
        return 0;
    }
    return size;
}

size_t zzip::get_entry_size( std::filesystem::path const &zzip_relative_path ) const
{
    const std::optional<entry_range> fparams =
        find_entry_range( zzip_relative_path.generic_u8string() );
    return fparams.has_value() ? fparams->len : 0;
}

std::vector<std::byte> zzip::get_file( std::filesystem::path const &zzip_relative_path ) const
{
    std::vector<std::byte> buf{};
    size_t size = get_file_size( zzip_relative_path );
    buf.resize( size );
    size_t final_size = get_file_to( zzip_relative_path, buf.data(), size );
    // get_file_to returns 0 on error so we return an empty array.
    buf.resize( final_size );
    return buf;
}

size_t zzip::get_file_to_with_dctx( std::filesystem::path const &zzip_relative_path,
                                    std::byte *dest, size_t dest_len, void *dctx_void ) const
{
    ZSTD_DCtx *dctx = static_cast<ZSTD_DCtx *>( dctx_void );
    const std::optional<entry_range> fparams =
        find_entry_range( zzip_relative_path.generic_u8string() );
    const mmap_file *const mf = active_file();
    if( !dctx || !mf || !fparams.has_value() || fparams->offset >= mf->len() ) {
        return 0;
    }
    size_t file_len = fparams->len;
    const void *file_base = ro_file_base_plus( fparams->offset );
    if( file_len > file_capacity_at( fparams->offset ) ) {
        return 0;
    }

    std::optional<uint64_t> checksum_opt;
    std::tie( file_base, file_len ) = read_and_skip_entry_metadata(
                                          file_base,
                                          file_len,
                                          nullptr,
                                          &checksum_opt );
    if( !checksum_opt.has_value() ) {
        return 0;
    }
    uint64_t checksum = XXH64( file_base, file_len, kCheckumSeed );
    if( checksum != *checksum_opt ) {
        return 0;
    }
    unsigned long long file_size = ZSTD_decompressBound( file_base, file_len );
    if( dest_len < file_size ) {
        return 0;
    }
    size_t actual = ZSTD_decompressDCtx( dctx, dest, dest_len, file_base, file_len );
    if( ZSTD_isError( actual ) ) {
        return 0;
    }
    return actual;
}

size_t zzip::get_file_to( std::filesystem::path const &zzip_relative_path, std::byte *dest,
                          size_t dest_len ) const
{
    return get_file_to_with_dctx( zzip_relative_path, dest, dest_len, ctx_->dctx );
}

std::vector<std::byte> zzip::get_file_with_dctx( std::filesystem::path const &zzip_relative_path,
        void *dctx ) const
{
    std::vector<std::byte> buf{};
    size_t size = get_file_size( zzip_relative_path );
    buf.resize( size );
    size_t final_size = get_file_to_with_dctx( zzip_relative_path, buf.data(), size, dctx );
    // get_file_to returns 0 on error so we return an empty array.
    buf.resize( final_size );
    return buf;
}

size_t zzip::get_content_size() const
{
    return zzip_footer{ footer_ }.get_meta().content_end;
}

size_t zzip::get_zzip_size() const
{
    const mmap_file *const mf = active_file();
    return mf ? mf->len() : 0;
}

std::vector<std::filesystem::path> zzip::get_entries() const
{
    zzip_footer footer{ footer_ };
    std::vector<compressed_entry> entries = footer.get_entries();
    std::vector<std::filesystem::path> entry_paths;
    entry_paths.reserve( entries.size() );
    for( const compressed_entry &entry : entries ) {
        entry_paths.emplace_back( std::filesystem::u8path( entry.path ) );
    }
    return entry_paths;
}

std::vector<zzip::entry_layout> zzip::get_layout() const
{
    zzip_footer footer{ footer_ };
    std::vector<compressed_entry> entries = footer.get_entries();
    std::vector<entry_layout> layout;
    layout.reserve( entries.size() );
    for( const compressed_entry &entry : entries ) {
        layout.emplace_back( entry_layout{ std::filesystem::u8path( entry.path ), entry.offset, entry.len } );
    }
    return layout;
}

// Returns a copy of the footer json as a fresh independent object, not backed by the zzip.
JsonObject zzip::copy_footer() const
{
    const mmap_file *const mf = active_file();
    if( !mf ) {
        return footer_;
    } else {
        zzip_footer footer{ footer_ };
        std::optional<zzip_meta> meta_opt = footer.get_meta();
        size_t old_content_end = 0;
        if( meta_opt.has_value() ) {
            old_content_end = meta_opt->content_end;
        }
        if( mf->len() <= old_content_end ) {
            // This should really be impossible.
            return JsonObject{};
        }
        size_t footer_size = mf->len() - old_content_end;
        std::vector<std::byte> footer_buf;
        footer_buf.resize( footer_size );
        memcpy( footer_buf.data(), ro_file_base_plus( old_content_end ), footer_size );
        std::shared_ptr<flexbuffer_storage> footer_storage = std::make_shared<zzip_vector_storage>(
                    std::move( footer_buf )
                );
        flexbuffers::Reference root = flexbuffer_root_from_storage( footer_storage );
        std::shared_ptr<parsed_flexbuffer> footer_flexbuffer = std::make_shared<zzip_flexbuffer>(
                    std::move( footer_storage )
                );
        return JsonValue( std::move( footer_flexbuffer ), root, nullptr, 0 );
    }
}

std::optional<zzip> zzip::create_from_folder( std::filesystem::path const &path,
        std::filesystem::path const &folder,
        std::filesystem::path const &dictionary )
{
    uint64_t total_file_size = 0;
    std::unordered_set<std::string> files_to_insert;
    std::vector<compressed_entry> new_entries;
    for( const std::filesystem::directory_entry &entry : std::filesystem::recursive_directory_iterator(
             folder ) ) {
        if( !entry.is_regular_file() ) {
            continue;
        }
        size_t size = entry.file_size();
        if( size == 0 ) {
            // Skip empty files, not supported.
            continue;
        }
        total_file_size += entry.file_size();
        files_to_insert.emplace( entry.path().generic_u8string() );
    }
    std::vector<std::filesystem::path> file_paths_to_insert;
    file_paths_to_insert.reserve( files_to_insert.size() );
    for( const std::string &file : files_to_insert ) {
        file_paths_to_insert.push_back( std::filesystem::u8path( file ) );
    }

    return create_from_folder_with_files( path,
                                          folder,
                                          file_paths_to_insert,
                                          total_file_size,
                                          dictionary );
}

bool zzip::write_entry_to_zzip_with_resize( zzip &zip, const std::string &file_relative_path,
        const mmap_file &file, size_t content_end,
        uint64_t total_file_size, size_t input_consumed,
        size_t bytes_written, size_t kFixedSizeOverhead,
        size_t &compressed_size )
{
    size_t needed = 0;
    do {
        compressed_size = zip.write_file_at(
                              file_relative_path,
                              std::string_view{ static_cast<const char *>( file.base() ), file.len() },
                              content_end
                          );
        if( !ZSTD_isError( compressed_size ) ) {
            return true;
        }
        if( ZSTD_getErrorCode( compressed_size ) != ZSTD_error_dstSize_tooSmall ) {
            return false;
        }
        needed += total_file_size * ( input_consumed > 0 ? ( static_cast<double>
                                      ( bytes_written ) / input_consumed ) : 1 );
        if( !zip.ensure_capacity_for( content_end + needed + kFixedSizeOverhead ) ) {
            return false;
        }
    } while( true );
}

std::optional<zzip> zzip::create_from_folder_with_files( std::filesystem::path const &path,
        std::filesystem::path const &folder,
        const std::vector<std::filesystem::path> &files,
        uint64_t total_file_size,
        std::filesystem::path const &dictionary )
{
    std::optional<zzip> zip = zzip::load( path, dictionary );
    if( !zip.has_value() ) {
        return std::nullopt;
    }
    JsonObject original_footer = zip->copy_footer();
    original_footer.allow_omitted_members();
    zzip_footer footer{ original_footer };
    std::optional<zzip_meta> meta_opt = footer.get_meta();
    size_t content_end = 0;
    if( meta_opt.has_value() ) {
        content_end = meta_opt->content_end;
    }
    std::vector<compressed_entry> new_entries;

    if( total_file_size == 0 ) {
        std::error_code ec;
        for( std::filesystem::path const &file : files ) {
            uint64_t file_size = std::filesystem::file_size( file, ec );
            if( !ec ) {
                total_file_size += file_size;
            }
        }
    }

    // Conservatively estimate 10x compression ratio
    size_t input_consumed = 0;
    size_t bytes_written = 0;
    if( !zip->ensure_capacity_for( ( total_file_size / 10 ) + kFixedSizeOverhead ) ) {
        return std::nullopt;
    }

    for( std::filesystem::path const &file_path : files ) {
        std::shared_ptr<const mmap_file> file = mmap_file::map_file( file_path );
        if( !file ) {
            return std::nullopt;
        }
        std::string file_relative_path = file_path.lexically_relative( folder ).generic_u8string();
        size_t compressed_size = 0;
        if( !write_entry_to_zzip_with_resize( *zip, file_relative_path, *file, content_end,
                                              total_file_size, input_consumed, bytes_written,
                                              kFixedSizeOverhead, compressed_size ) ) {
            return std::nullopt;
        }

        new_entries.emplace_back( compressed_entry{ std::move( file_relative_path ), content_end, compressed_size } );
        bytes_written += compressed_size;
        input_consumed += file->len();
        content_end += compressed_size;
        total_file_size -= file->len();
    }
    if( !zip->update_footer( original_footer, content_end, new_entries, /* shrink_to_fit = */ true ) ) {
        return std::nullopt;
    }
    return zip;
}

bool zzip::extract_to_folder( std::filesystem::path const &path,
                              std::filesystem::path const &folder,
                              std::filesystem::path const &dictionary )
{
    std::optional<zzip> zip = zzip::load( path, dictionary );

    if( !zip ) {
        return false;
    }

    return zip->extract_to_folder( folder );
}

bool zzip::extract_to_folder( std::filesystem::path const &folder )
{
    for( const JsonMember &entry : footer_.get_object( kEntriesKey ) ) {
        if( entry.name().empty() ) {
            continue;
        }
        std::filesystem::path filename = std::filesystem::u8path( entry.name() );
        size_t len = get_file_size( filename );
        std::filesystem::path destination_file_path = folder / filename;
        if( !assure_dir_exist( destination_file_path.parent_path() ) ) {
            return false;
        }
        std::shared_ptr<mmap_file> file = mmap_file::map_writeable_file( destination_file_path );
        if( !file || !file->resize_file( len ) ) {
            return false;
        }
        if( get_file_to( filename, static_cast<std::byte *>( file->base() ), file->len() ) != len ) {
            return false;
        }
    }
    return true;
}


namespace
{
bool needs_compaction( JsonObject const &footer_json, const double bloat_factor,
                       const size_t file_len )
{
    zzip_footer footer{ footer_json };
    std::optional<zzip_meta> meta_opt = footer.get_meta();
    if( !meta_opt.has_value() ) {
        return false;
    }

    const zzip_meta &meta = *meta_opt;
    if( bloat_factor > 0 ) {
        const size_t max_allowed_size =
            static_cast<size_t>( meta.total_content_size * bloat_factor ) + kFixedSizeOverhead;
        if( file_len < max_allowed_size ) {
            return false;
        }
        const size_t delta = file_len - ( meta.total_content_size + kFixedSizeOverhead );
        if( delta < kAssumedPageSize ) {
            return false;
        }
    }
    return true;
}

bool compact_into_loaded( zzip const &src, std::optional<zzip> &new_zip,
                          std::shared_ptr<mmap_file> const &dest )
{
    if( !new_zip ) {
        return false;
    }
    const bool success = new_zip->copy_files( src.get_entries(), src, /* shrink_to_fit = */ true );
    dest->flush();
    return success;
}
} // namespace

bool zzip::compact_to( std::filesystem::path const &dest, double bloat_factor )
{
    if( !needs_compaction( footer_, bloat_factor, file_->len() ) ) {
        return false;
    }
    std::shared_ptr<mmap_file> compacted_file = mmap_file::map_writeable_file( dest );
    if( !compacted_file ) {
        return false;
    }
    return compact_to( compacted_file );
}

bool zzip::compact_to( std::shared_ptr<mmap_file> const &dest ) const
{
    std::optional<zzip> new_zip = zzip::load( dest );
    return compact_into_loaded( *this, new_zip, dest );
}

zzip::compact_status zzip::compact_to_with_context_status( std::filesystem::path const &dest,
        double bloat_factor,
        zzip_rw_context &rw_ctx )
{
    if( !needs_compaction( footer_, bloat_factor, file_->len() ) ) {
        return compact_status::not_needed;
    }
    std::shared_ptr<mmap_file> compacted_file = mmap_file::map_writeable_file( dest );
    if( !compacted_file ) {
        return compact_status::failed;
    }
    if( !compact_to_with_context( compacted_file, rw_ctx ) ) {
        compacted_file.reset();
        std::error_code ec;
        std::filesystem::remove( native_file_path( dest ), ec );
        return compact_status::failed;
    }
    return compact_status::compacted;
}

bool zzip::compact_to_with_context( std::filesystem::path const &dest, double bloat_factor,
                                    zzip_rw_context &rw_ctx )
{
    return compact_to_with_context_status( dest, bloat_factor, rw_ctx ) ==
           compact_status::compacted;
}

bool zzip::compact_to_with_context( std::shared_ptr<mmap_file> const &dest,
                                    zzip_rw_context &rw_ctx ) const
{
    std::optional<zzip> new_zip = zzip::load_with_context( dest, {}, rw_ctx );
    return compact_into_loaded( *this, new_zip, dest );
}

bool zzip::clear()
{
    if( !file_ ) {
        return false;
    }
    return file_->resize_file( 0 ) && rewrite_footer( /* shrink_to_fit = */ true );
}

const mmap_file *zzip::active_file() const noexcept
{
    return file_ ? file_.get() : ro_file_.get();
}

// Can't directly increment void*, have to cast to char* first.
void *zzip::file_base_plus( size_t offset ) const
{
    return static_cast<char *>( file_->base() ) + offset;
}

const void *zzip::ro_file_base_plus( size_t offset ) const
{
    const mmap_file *const mf = active_file();
    return static_cast<const char *>( mf->base() ) + offset;
}

// A helper to handle underflow. I wouldn't write it if I didn't hit it.
size_t zzip::file_capacity_at( size_t offset ) const
{
    const mmap_file *const mf = active_file();
    if( !mf || mf->len() < offset ) {
        return 0;
    }
    return mf->len() - offset;
}
