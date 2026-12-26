#pragma once
#ifndef CATA_SRC_ZZIP_INTERNAL_H
#define CATA_SRC_ZZIP_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <filesystem> // IWYU pragma: export
#include <istream> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include <zstd/zstd.h> // IWYU pragma: export

#include "domains/systems/flexbuffer_cache.h" // IWYU pragma: export
#include "domains/systems/flexbuffer_json.h" // IWYU pragma: export
#include "domains/systems/mmap_file.h" // IWYU pragma: export
#include "domains/systems/zzip.h" // IWYU pragma: export

struct zzip::compressed_entry {
    std::string path;
    size_t offset;
    size_t len;
};

struct zzip::context {
    context( ZSTD_CCtx *cctx, ZSTD_DCtx *dctx, std::shared_ptr<void> lease = {} )
        : cctx{ cctx }, dctx{ dctx }, lease_{ std::move( lease ) }
    {}
    ZSTD_CCtx *cctx;
    ZSTD_DCtx *dctx;
    std::shared_ptr<void> lease_;
};

namespace zzip_detail
{

struct zzip_flexbuffer_storage : flexbuffer_storage {
    std::shared_ptr<const mmap_file> mmap_handle_;

    explicit zzip_flexbuffer_storage( std::shared_ptr<const mmap_file> mmap_handle )
        : mmap_handle_{ std::move( mmap_handle ) } {
    }

    const uint8_t *data() const override {
        return static_cast<const uint8_t *>( mmap_handle_->base() );
    }
    size_t size() const override {
        return mmap_handle_->len();
    }
};

struct zzip_flexbuffer : parsed_flexbuffer {
    explicit zzip_flexbuffer( std::shared_ptr<flexbuffer_storage> storage )
        : parsed_flexbuffer( std::move( storage ) ) {
    }

    bool is_stale() const override {
        return false;
    }

    std::unique_ptr<std::istream> get_source_stream() const noexcept( false ) override {
        return nullptr;
    }

    std::filesystem::path get_source_path() const noexcept override {
        return {};
    }
};

struct zzip_vector_storage : flexbuffer_storage {
    std::vector<std::byte> buffer_;

    explicit zzip_vector_storage( std::vector<std::byte> &&buffer )
        : buffer_{ std::move( buffer ) } {
    }

    const uint8_t *data() const override {
        return reinterpret_cast<const uint8_t *>( buffer_.data() );
    }

    size_t size() const override {
        return buffer_.size();
    }
};

inline constexpr unsigned int kEntryFileNameMagic = 0;
inline constexpr unsigned int kEntryChecksumMagic = 1;
inline constexpr unsigned int kFooterChecksumMagic = 15;

inline constexpr size_t kFooterChecksumContentSize = 2 * sizeof( uint64_t );
inline constexpr size_t kFooterChecksumFrameSize = ZSTD_SKIPPABLEHEADERSIZE +
        kFooterChecksumContentSize;
inline constexpr size_t kEntryChecksumFrameSize = ZSTD_SKIPPABLEHEADERSIZE + sizeof( uint64_t );
inline constexpr size_t kDefaultFooterSize = 1024;

inline constexpr size_t kFixedSizeOverhead = kFooterChecksumFrameSize + kDefaultFooterSize;

inline constexpr uint64_t kCheckumSeed = 0x1337C0DE;
inline constexpr uint64_t kDeletedChecksumTombstone = 0xDE1337ED;

inline constexpr const std::string_view kEntriesKey = "entries";
inline constexpr const std::string_view kEntryOffsetKey = "offset";
inline constexpr const std::string_view kEntryLenKey = "len";

inline constexpr const std::string_view kMetaKey = "meta";
inline constexpr const std::string_view kMetaContentEndKey = "content_end";
inline constexpr const std::string_view kMetaTotalContentSizeKey = "total_content_size";

inline constexpr size_t kAssumedPageSize = 4 * 1024;

struct zzip_file_entry {
    size_t offset = 0;
    size_t len = 0;
};

struct zzip_meta {
    size_t content_end = 0;
    size_t total_content_size = 0;
};


// A helper class for safely and consistently accessing metadata from the footer index.
struct zzip_footer {
    const JsonObject &footer_;

    explicit zzip_footer( const JsonObject &jsobj )
        : footer_( jsobj ) {
    }

    zzip_meta get_meta() const {
        JsonObject meta_obj = footer_.get_object( kMetaKey );
        meta_obj.allow_omitted_members();
        size_t content_end = meta_obj.get_int( kMetaContentEndKey );
        size_t total_content_size = meta_obj.get_int( kMetaTotalContentSizeKey );
        return zzip_meta{ content_end, total_content_size };
    }

    std::optional<zzip_file_entry> get_entry( std::filesystem::path const &path ) const {
        std::optional<zzip_file_entry> entry;

        if( !footer_.has_object( kEntriesKey ) ) {
            return entry;
        }

        JsonObject entries = footer_.get_object( kEntriesKey );
        entries.allow_omitted_members();

        std::string path_str = path.generic_u8string();
        std::optional<JsonValue> entry_opt = entries.get_member_opt( path_str );
        if( entry_opt.has_value() ) {
            JsonObject entry_obj = *entry_opt;
            entry_obj.allow_omitted_members();
            size_t offset = entry_obj.get_int( kEntryOffsetKey );
            size_t len = entry_obj.get_int( kEntryLenKey );
            entry.emplace( zzip_file_entry{ offset, len } );
        }

        return entry;
    }

    std::vector<zzip::compressed_entry> get_entries() const {
        std::vector<zzip::compressed_entry> compressed_entries;

        if( footer_.has_object( kEntriesKey ) ) {
            JsonObject json_entries = footer_.get_object( kEntriesKey );
            compressed_entries.reserve( json_entries.size() );

            for( const JsonMember &entry : json_entries ) {
                JsonObject entry_object = entry.get_object();
                compressed_entries.emplace_back( zzip::compressed_entry{
                    entry.name(),
                    static_cast<size_t>( entry_object.get_int( kEntryOffsetKey ) ),
                    static_cast<size_t>( entry_object.get_int( kEntryLenKey ) )
                } );
            }
        }
        return compressed_entries;
    }
};

std::pair<uint64_t, uint64_t> read_footer_len_and_checksum( const void *base, size_t len );
bool write_footer_len_and_checksum( void *base, uint64_t frame_len, uint64_t footer_len,
                                    uint64_t footer_checksum );
std::pair<const void *, size_t> read_and_skip_entry_metadata(
    const void *entry_base,
    size_t entry_len,
    std::optional<std::string> *filename_out = nullptr,
    std::optional<uint64_t> *checksum_out = nullptr );

} // namespace zzip_detail

#endif // CATA_SRC_ZZIP_INTERNAL_H
