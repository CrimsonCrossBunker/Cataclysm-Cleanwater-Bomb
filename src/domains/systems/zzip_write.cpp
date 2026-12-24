#include "domains/systems/zzip.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <flatbuffers/flexbuffers.h>

#include <zstd/zstd.h>
#include <zstd/common/mem.h>
#include <zstd/common/xxhash.h>

#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/std_hash_fs_path.h"
#include "domains/systems/zzip_internal.h"

using namespace zzip_detail;

bool zzip::add_file( std::filesystem::path const &zzip_relative_path, std::string_view content )
{
    if( !file_ || !ctx_ || !ctx_->cctx ) {
        return false;
    }
    size_t estimated_size = ZSTD_compressBound( content.length() );

    JsonObject footer_copy = copy_footer();
    footer_copy.allow_omitted_members();
    zzip_footer footer{ footer_copy };

    std::optional<zzip_meta> meta_opt = footer.get_meta();
    size_t old_content_end = 0;
    if( meta_opt.has_value() ) {
        old_content_end = meta_opt->content_end;
    }

    std::string relative_path_string = zzip_relative_path.generic_u8string();

    if( !ensure_capacity_for(
            old_content_end +
            ZSTD_SKIPPABLEHEADERSIZE + relative_path_string.length() +
            kEntryChecksumFrameSize +
            estimated_size +
            kFixedSizeOverhead ) ) {
        return false;
    }

    size_t final_size = write_file_at( relative_path_string, content, old_content_end );

    if( ZSTD_isError( final_size ) ) {
        return false;
    }

    std::vector<compressed_entry> new_entry;
    new_entry.emplace_back( zzip::compressed_entry{
        std::move( relative_path_string ),
        old_content_end,
        final_size
    } );

    if( !update_footer( footer_copy, old_content_end + final_size, new_entry ) ) {
        return false;
    }

    return true;
}


bool zzip::copy_files( std::vector<std::filesystem::path> const &zzip_relative_paths,
                       zzip const &from, bool shrink_to_fit )
{
    if( zzip_relative_paths.empty() ) {
        return true;
    }
    if( !file_ || !from.active_file() ) {
        return false;
    }

    zzip_footer other_footer{ from.footer_ };
    JsonObject original_footer = copy_footer();
    original_footer.allow_omitted_members();
    std::vector<compressed_entry> other_entries = other_footer.get_entries();
    std::unordered_map<std::string, int> entry_index_map;
    int idx = 0;
    for( const compressed_entry &other_entry : other_entries ) {
        entry_index_map.emplace( other_entry.path, idx++ );
    }
    std::vector<compressed_entry> entries_to_copy;
    entries_to_copy.reserve( zzip_relative_paths.size() );
    size_t required_size = 0;
    size_t new_content_end = zzip_footer{ footer_ }.get_meta().content_end;
    for( const std::filesystem::path &zzip_relative_path : zzip_relative_paths ) {
        auto it = entry_index_map.find( zzip_relative_path.u8string() );
        if( it == entry_index_map.end() ) {
            return false;
        }
        entries_to_copy.emplace_back( other_entries[it->second] );
        required_size += entries_to_copy.back().len;
    }
    ensure_capacity_for( new_content_end + required_size + kDefaultFooterSize );
    for( compressed_entry &entry_to_copy : entries_to_copy ) {
        memcpy( file_base_plus( new_content_end ), from.ro_file_base_plus( entry_to_copy.offset ),
                entry_to_copy.len );
        entry_to_copy.offset = new_content_end;
        new_content_end += entry_to_copy.len;
    }
    return update_footer( original_footer, new_content_end, entries_to_copy, shrink_to_fit );
}


namespace
{
size_t round_up_file_size( size_t bytes )
{
    // Round up to a whole page. Drives nowadays are all 4k pages.
    size_t needed_pages = std::max( size_t{ 1 }, ( bytes + kAssumedPageSize - 1 ) / kAssumedPageSize );

    return needed_pages * kAssumedPageSize;
}
} // namespace

// Ensures the zzip file has room to write at least this many bytes.
// Returns the guaranteed size of the file, which is at least bytes large.
size_t zzip::ensure_capacity_for( size_t bytes )
{
    if( !file_ ) {
        return 0;
    }
    // Round up to a whole page. Drives nowadays are all 4k pages.
    size_t new_size = round_up_file_size( bytes );

    if( file_->len() < new_size && !file_->resize_file( new_size ) ) {
        return 0;
    }
    return new_size;
}

// Actually performs the compression and encoding of a file into the zzip.
size_t zzip::write_file_at( std::string_view filename, std::string_view content, size_t offset,
                            std::optional<uint64_t> force_checksum )
{
    // The format of a compressed entry is a series of zstd frames.
    // There are an unbounded number of leading skippable frames of unspecified content.
    // At present, we write two skippable frames per entry:
    //   - A frame for the filename of the entry.
    //   - A frame for a 64 bit XXH checksum of the entire compressed frame.
    //   - The actual compressed frame.
    // Returns the size of the entire file entry, or the return zstd error.
    // (i.e. from the start of the first skippable frame to the end of the compressed data).

    if( file_->len() <= offset ) {
        return 0;
    }

    size_t header_size = ZSTD_writeSkippableFrame(
                             file_base_plus( offset ),
                             file_capacity_at( offset ),
                             filename.data(),
                             filename.length(),
                             kEntryFileNameMagic
                         );
    if( ZSTD_isError( header_size ) ) {
        return header_size;
    }
    offset += header_size;
    // Make room for the checksum frame before the file.
    offset += kEntryChecksumFrameSize;
    size_t file_size = ZSTD_compress2(
                           ctx_->cctx,
                           file_base_plus( offset ),
                           file_capacity_at( offset ),
                           content.data(),
                           content.size()
                       );
    if( ZSTD_isError( file_size ) ) {
        return file_size;
    }
    uint64_t checksum = 0;
    if( force_checksum.has_value() ) {
        checksum = force_checksum.value();
    } else {
        checksum = XXH64( file_base_plus( offset ), file_size, kCheckumSeed );
    }
    uint64_t checksum_le = 0;
    MEM_writeLE64( &checksum_le, checksum );
    size_t checksum_size = ZSTD_writeSkippableFrame(
                               file_base_plus( offset - kEntryChecksumFrameSize ),
                               kEntryChecksumFrameSize,
                               reinterpret_cast<const char *>( &checksum_le ),
                               sizeof( checksum_le ),
                               kEntryChecksumMagic
                           );
    if( ZSTD_isError( checksum_size ) || checksum_size != kEntryChecksumFrameSize ) {
        return checksum_size;
    }
    return header_size + checksum_size + file_size;
}

// Writes a new footer at the end of the zzip, copying old entries from the given
// original JsonObject and inserting the given new entries.
// If shrink_to_fit is true, will shrink the file as needed to eliminate padding bytes
// between the content and the footer.
bool zzip::update_footer( JsonObject const &original_footer,
                          size_t content_end,
                          const std::vector<compressed_entry> &entries, bool shrink_to_fit )
{
    std::unordered_set<std::string> processed_files;
    flexbuffers::Builder builder;
    size_t root_start = builder.StartMap();
    size_t total_content_size = 0;
    // The k*Key constants are constexpr string_views built from string literals, so
    // their underlying buffer is null-terminated and safe for the const char* APIs.
    // NOLINTBEGIN(bugprone-suspicious-stringview-data-usage)
    {
        size_t entries_start = builder.StartMap( kEntriesKey.data() );
        // NOLINTNEXTLINE(cata-almost-never-auto)
        for( const auto& [zzip_relative_path, offset, len] : entries ) {
            std::string new_filename = zzip_relative_path;
            {
                size_t new_entry_map = builder.StartMap( new_filename.c_str() );
                builder.UInt( kEntryOffsetKey.data(), offset );
                builder.UInt( kEntryLenKey.data(), len );
                builder.EndMap( new_entry_map );
                content_end = std::max( content_end, offset + len );
                total_content_size += len;
                processed_files.insert( new_filename );
            }
        }
        for( JsonMember entry : original_footer.get_object( kEntriesKey ) ) {
            std::string old_filename = entry.name();
            if( !processed_files.count( old_filename ) ) {
                size_t entry_map = builder.StartMap( old_filename.c_str() );
                JsonObject old_data = entry.get_object();
                size_t offset = old_data.get_int( kEntryOffsetKey );
                size_t len = old_data.get_int( kEntryLenKey );
                builder.UInt( kEntryOffsetKey.data(), offset );
                builder.UInt( kEntryLenKey.data(), len );
                content_end = std::max( content_end, offset + len );
                total_content_size += len;
                builder.EndMap( entry_map );
            }
        }
        builder.EndMap( entries_start );
    }
    {
        size_t meta_start = builder.StartMap( kMetaKey.data() );
        builder.UInt( kMetaContentEndKey.data(), content_end );
        builder.UInt( kMetaTotalContentSizeKey.data(), total_content_size );
        builder.EndMap( meta_start );
    }
    // NOLINTEND(bugprone-suspicious-stringview-data-usage)
    builder.EndMap( root_start );
    builder.Finish();
    auto buf = builder.GetBuffer();

    if( shrink_to_fit ) {
        if( !file_->resize_file( content_end + buf.size() ) ) {
            return false;
        }
    } else {
        size_t guaranteed_capacity = round_up_file_size( content_end + buf.size() );
        if( guaranteed_capacity == 0 || !file_->resize_file( guaranteed_capacity ) ) {
            return false;
        }
    }

    memcpy( file_base_plus( file_->len() - buf.size() ), buf.data(), buf.size() );
    uint64_t footer_checksum = XXH64( buf.data(), buf.size(), kCheckumSeed );

    if( !write_footer_len_and_checksum( file_->base(), kFooterChecksumFrameSize, buf.size(),
                                        footer_checksum ) ) {
        return false;
    }

    std::shared_ptr<flexbuffer_storage> new_storage = std::make_shared<zzip_flexbuffer_storage>
            ( file_ );
    flexbuffers::Reference new_root = flexbuffer_root_from_storage( new_storage );
    std::shared_ptr<parsed_flexbuffer> new_flexbuffer = std::make_shared<zzip_flexbuffer>(
                std::move( new_storage )
            );

    footer_ = JsonValue( std::move( new_flexbuffer ), new_root, nullptr, 0 );
    return true;
}

// Scans the zzip to read what data we can validate and write a fresh footer.
bool zzip::rewrite_footer( bool shrink_to_fit )
{
    if( !file_ ) {
        return false;
    }
    const size_t zzip_len = file_->len();
    size_t scan_offset = 0;

    // Check for the footer checksum data
    std::array<uint64_t, 2> footer_checksums{ 0, 0 };
    unsigned int footer_magic = -1;
    size_t footer_checksum_size = ZSTD_readSkippableFrame(
                                      footer_checksums.data(),
                                      2 * sizeof( uint64_t ),
                                      &footer_magic,
                                      file_->base(),
                                      zzip_len );
    bool needs_footer_frame = ZSTD_isError( footer_checksum_size ) ||
                              footer_magic != kFooterChecksumMagic ||
                              footer_checksum_size != kFooterChecksumContentSize;

    if( needs_footer_frame ) {
        // Either it's a completely fresh file or it's hopelessly corrupted.
        size_t new_file_size = ensure_capacity_for( kFooterChecksumFrameSize + kDefaultFooterSize );
        if( new_file_size < kFooterChecksumContentSize ) {
            return false;
        }
        // This is a glorified memcpy, assume it works.
        size_t footer_frame_size = ZSTD_writeSkippableFrame(
                                       file_->base(),
                                       new_file_size,
                                       footer_checksums.data(),
                                       kFooterChecksumContentSize,
                                       kFooterChecksumMagic );
        if( footer_frame_size != kFooterChecksumFrameSize ) {
            return false;
        }
    }

    scan_offset += kFooterChecksumFrameSize;

    std::unordered_map<std::string, compressed_entry> entries_map;

    // Try to recover as many files as we can
    while( scan_offset < zzip_len ) {
        // Scan the headers for the filename and checksum fields.
        // The checksum is for the _compressed_ content, to make sure it is
        // okay to decompress. Not sure if zstd does sensible things when asked
        // to decompress garbage (it almost certainly does, but still).
        const size_t entry_offset = scan_offset;
        size_t file_offset = 0;

        std::optional<std::string> filename_opt;
        std::optional<uint64_t> checksum_opt;

        size_t zzip_remaining = zzip_len - scan_offset;

        // For each entry we expect at least a filename and checksum header.
        const void *file_ptr = nullptr;
        std::tie( file_ptr, zzip_remaining ) = read_and_skip_entry_metadata(
                file_base_plus( scan_offset ),
                zzip_remaining,
                &filename_opt,
                &checksum_opt );
        if( file_ptr == nullptr || zzip_remaining == 0 ) {
            break;
        }

        file_offset = zzip_len - zzip_remaining;

        if( !filename_opt.has_value() || !checksum_opt.has_value() ) {
            // Missing required metadata.
            break;
        }

        size_t file_frame_size = ZSTD_findFrameCompressedSize( file_ptr, zzip_remaining );
        if( ZSTD_isError( file_frame_size ) ) {
            break;
        }

        if( checksum_opt == kDeletedChecksumTombstone &&
            ZSTD_findDecompressedSize( file_ptr, file_frame_size ) == 0 ) {
            entries_map.erase( *filename_opt );
            scan_offset = file_offset + file_frame_size;
            continue;
        }

        uint64_t checksum = XXH64( file_ptr, file_frame_size, kCheckumSeed );
        if( checksum != checksum_opt ) {
            // Corruption in the compressed frame. Don't try to recover it, assume
            // everything after is lost.
            break;
        }
        scan_offset = file_offset + file_frame_size;
        compressed_entry &entry = entries_map.try_emplace( *filename_opt ).first->second;
        entry = compressed_entry{ *filename_opt, entry_offset, scan_offset - entry_offset };
    }

    std::vector<compressed_entry> entries;
    entries.reserve( entries_map.size() );
    for( auto &[path, entry] : entries_map ) {
        entries.emplace_back( std::move( entry ) );
    }

    return update_footer( JsonObject{}, scan_offset, entries, shrink_to_fit );
}

bool zzip::delete_files( std::unordered_set<std::filesystem::path, std_fs_path_hash> const
                         &zzip_relative_paths )
{
    if( !file_ ) {
        return false;
    }
    size_t empty_estimated_size = ZSTD_compressBound( 0 );

    JsonObject footer_copy = copy_footer();
    footer_copy.allow_omitted_members();
    zzip_footer footer{ footer_copy };

    std::optional<zzip_meta> meta_opt = footer.get_meta();
    size_t content_end = 0;
    if( meta_opt.has_value() ) {
        content_end = meta_opt->content_end;
    }

    size_t filename_lengths = 0;
    for( const std::filesystem::path &f : zzip_relative_paths ) {
        filename_lengths += f.generic_u8string().size();
    }

    if( !ensure_capacity_for(
            content_end +
            filename_lengths +
            zzip_relative_paths.size() * ( ZSTD_SKIPPABLEHEADERSIZE +
                                           kEntryChecksumFrameSize +
                                           empty_estimated_size ) +
            kFixedSizeOverhead ) ) {
        return false;
    }

    bool errored = false;
    std::vector<compressed_entry> compressed_entries = footer.get_entries();
    compressed_entries.erase(
        std::remove_if(
            compressed_entries.begin(),
            compressed_entries.end(),
    [&]( const compressed_entry & entry ) {
        if( !errored && zzip_relative_paths.count( std::filesystem::u8path( entry.path ) ) != 0 ) {
            size_t tombstone_size = write_file_at( entry.path, "", content_end, kDeletedChecksumTombstone );

            if( ZSTD_isError( tombstone_size ) ) {
                errored = true;
            } else {
                content_end += tombstone_size;
            }
            return !errored;
        }
        return false;
    } ),
    compressed_entries.end() );

    // If we errored partway through we should still update the footer with what we did erase.
    if( !update_footer( JsonObject{}, content_end, compressed_entries ) ) {
        return false;
    }

    return !errored;
}
