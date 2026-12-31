#include "domains/systems/zzip.h"

#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <limits>
#include <new>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <flatbuffers/flexbuffers.h>

#include <zstd/zstd.h>
#include <zstd/common/mem.h>
#include <zstd/common/xxhash.h>

#include "core/compute_budget.h"
#include "domains/systems/flexbuffer_cache.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/mmap_file.h"
#include "sim/world/opaque_sync.h"
#include "domains/systems/zzip_internal.h"

namespace
{
// Cache per-thread zstd compress and decompress contexts, indexed by dictionary path,
// so worker threads (async save, prefetch, sim, UI) never share mutable ZSTD contexts.
struct cached_zstd_context {
    std::vector<char> dictionary_;
    ZSTD_CCtx *cctx = nullptr;
    ZSTD_DCtx *dctx = nullptr;

    cached_zstd_context(
        std::vector<char> &&dictionary,
        ZSTD_CCtx *cctx,
        ZSTD_DCtx *dctx )
        : dictionary_{std::move( dictionary )},
          cctx{ cctx },
          dctx{ dctx } {
    }

    cached_zstd_context( cached_zstd_context const & ) = delete;
    cached_zstd_context( cached_zstd_context &&rhs ) noexcept : dictionary_( std::move(
                    rhs.dictionary_ ) ), cctx( rhs.cctx ), dctx( rhs.dctx ) {
        rhs.cctx = nullptr;
        rhs.dctx = nullptr;
    }

    cached_zstd_context &operator=( cached_zstd_context const & ) = delete;
    cached_zstd_context &operator=( cached_zstd_context &&rhs ) noexcept {
        dictionary_ = std::move( rhs.dictionary_ );
        if( &rhs == this ) {
            return *this;
        }
        if( cctx ) {
            ZSTD_freeCCtx( cctx );
        }
        cctx = rhs.cctx;
        rhs.cctx = nullptr;

        if( dctx ) {
            ZSTD_freeDCtx( dctx );
        }
        dctx = rhs.dctx;
        rhs.dctx = nullptr;
        return *this;
    }

    ~cached_zstd_context() {
        ZSTD_freeCCtx( cctx );
        ZSTD_freeDCtx( dctx );
    }
};

using zstd_context_cache = std::unordered_map<std::string, cached_zstd_context>;

std::unique_ptr<cached_zstd_context> create_zstd_context(
    std::filesystem::path const &dictionary_path,
    bool &failed_dictionary_out )
{
    failed_dictionary_out = false;
    std::vector<char> dictionary;
    if( !dictionary_path.empty() ) {
        std::shared_ptr<const mmap_file> dictionary_file = mmap_file::map_file( dictionary_path );
        if( !dictionary_file ) {
            failed_dictionary_out = true;
            return nullptr;
        }
        dictionary.resize( dictionary_file->len() );
        memcpy( dictionary.data(), dictionary_file->base(), dictionary_file->len() );
    }
    ZSTD_CCtx *const cctx = ZSTD_createCCtx();
    ZSTD_CCtx_setParameter( cctx, ZSTD_c_compressionLevel, 7 );
    ZSTD_DCtx *const dctx = ZSTD_createDCtx();
    if( !dictionary.empty() ) {
        ZSTD_CCtx_loadDictionary_byReference( cctx, dictionary.data(), dictionary.size() );
        ZSTD_DCtx_loadDictionary_byReference( dctx, dictionary.data(), dictionary.size() );
    }
    return std::make_unique<cached_zstd_context>( std::move( dictionary ), cctx, dctx );
}

std::pair<ZSTD_CCtx *, ZSTD_DCtx *> resolve_zstd_contexts(
    zstd_context_cache &contexts,
    std::filesystem::path const &dictionary_path,
    bool &failed_dictionary_out )
{
    failed_dictionary_out = false;
    const std::string key = dictionary_path.generic_u8string();
    if( auto it = contexts.find( key ); it != contexts.end() ) {
        return { it->second.cctx, it->second.dctx };
    }
    std::unique_ptr<cached_zstd_context> created = create_zstd_context( dictionary_path,
            failed_dictionary_out );
    if( !created ) {
        return { nullptr, nullptr };
    }
    ZSTD_CCtx *const cctx = created->cctx;
    ZSTD_DCtx *const dctx = created->dctx;
    contexts.emplace( key, std::move( *created ) );
    return { cctx, dctx };
}

struct zstd_context_pool {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<std::string, std::vector<std::unique_ptr<cached_zstd_context>>> idle;
};

// Process-wide pool of idle ZSTD contexts; each zzip::load() checks out an exclusive context
// and returns it upon zzip destruction, so concurrent threads never share a mutable ZSTD ctx.
std::shared_ptr<zstd_context_pool> g_zstd_context_pool = std::make_shared<zstd_context_pool>();

std::tuple<ZSTD_CCtx *, ZSTD_DCtx *, std::shared_ptr<void>> checkout_pooled_zstd_context(
            std::filesystem::path const &dictionary_path,
            bool &failed_dictionary_out )
{
    failed_dictionary_out = false;
    const std::string key = dictionary_path.generic_u8string();
    std::shared_ptr<zstd_context_pool> pool = g_zstd_context_pool;
    std::unique_ptr<cached_zstd_context> entry;
    if( pool ) {
        ccb::sim::OpaqueUniqueLock lock( pool->mutex );
        auto it = pool->idle.find( key );
        if( it != pool->idle.end() && !it->second.empty() ) {
            entry = std::move( it->second.back() );
            it->second.pop_back();
        }
    }
    if( !entry ) {
        entry = create_zstd_context( dictionary_path, failed_dictionary_out );
        if( !entry ) {
            return { nullptr, nullptr, {} };
        }
    }
    ZSTD_CCtx *const cctx = entry->cctx;
    ZSTD_DCtx *const dctx = entry->dctx;
    cached_zstd_context *const raw_entry = entry.release();
    std::shared_ptr<void> lease( raw_entry, [pool, key]( void *const ptr ) noexcept {
        std::unique_ptr<cached_zstd_context> returned( static_cast<cached_zstd_context *>( ptr ) );
        if( !pool ) {
            return;
        }
        try {
            ccb::sim::OpaqueUniqueLock lock( pool->mutex );
            auto &bucket = pool->idle[key];
            if( bucket.size() < 64 ) {
                bucket.push_back( std::move( returned ) );
            }
        } catch( ... ) {
            // Let `returned` destroy cleanly if returning to pool throws.
        }
    } );
    return { cctx, dctx, std::move( lease ) };
}

} // namespace

struct zzip::context_cache {
    zstd_context_cache contexts;
};

struct zzip_rw_context::impl {
    zzip::context_cache cache;
};

zzip_rw_context::zzip_rw_context() : impl_( std::make_unique<impl>() ) {}
zzip_rw_context::~zzip_rw_context() noexcept = default;
zzip_rw_context::zzip_rw_context( zzip_rw_context && ) noexcept = default;
zzip_rw_context &zzip_rw_context::operator=( zzip_rw_context && ) noexcept = default;

namespace zzip_detail
{
std::pair<uint64_t, uint64_t> read_footer_len_and_checksum( const void *base, size_t len )
{
    std::array<uint64_t, 2> buf;

    unsigned int magic = -1;
    size_t bytes_read = ZSTD_readSkippableFrame(
                            buf.data(),
                            kFooterChecksumContentSize,
                            &magic,
                            base,
                            len );

    if( ZSTD_isError( bytes_read ) || magic != kFooterChecksumMagic ||
        bytes_read != kFooterChecksumContentSize ) {
        return { 0, 0 };
    }

    uint64_t footer_len = MEM_readLE64( &buf[0] );
    uint64_t footer_checksum = MEM_readLE64( &buf[1] );

    return { footer_len, footer_checksum };
}

bool write_footer_len_and_checksum( void *base, uint64_t frame_len, uint64_t footer_len,
                                    uint64_t footer_checksum )
{
    std::array<uint64_t, 2> buf;

    MEM_writeLE64( &buf[0], footer_len );
    MEM_writeLE64( &buf[1], footer_checksum );

    size_t footer_frame_size = ZSTD_writeSkippableFrame(
                                   base,
                                   frame_len,
                                   buf.data(),
                                   kFooterChecksumContentSize,
                                   kFooterChecksumMagic );
    if( footer_frame_size != kFooterChecksumFrameSize ) {
        return false;
    }

    return true;
}

// Given a pointer and length of an encoded entry, reads or skips the metadata
// and returns a pointer to the beginning of any content after the metadata frames.
// Returns { nullptr, 0 } on any detected errors.
std::pair<const void *, size_t> read_and_skip_entry_metadata(
    const void *entry_base,
    size_t entry_len,
    std::optional<std::string> *filename_out,
    std::optional<uint64_t> *checksum_out )
{
    const char *base = static_cast<const char *>( entry_base );
    while( entry_len > 0 && ZSTD_isSkippableFrame( base, entry_len ) ) {
        ZSTD_FrameHeader header;
        if( ZSTD_getFrameHeader( &header, base, entry_len ) == 0 ) {
            if( filename_out && header.dictID == kEntryFileNameMagic ) {
                std::string filename;
                filename.resize( header.frameContentSize );
                size_t ec = ZSTD_readSkippableFrame( filename.data(), filename.size(), nullptr, base, entry_len );
                if( ZSTD_isError( ec ) || ec != header.frameContentSize ) {
                    return { nullptr, 0 };
                }
                filename_out->emplace( std::move( filename ) );
            }
            if( checksum_out && header.dictID == kEntryChecksumMagic ) {
                uint64_t checksum;
                size_t ec = ZSTD_readSkippableFrame( &checksum, sizeof( checksum ), nullptr, base, entry_len );
                if( ZSTD_isError( ec ) || ec != sizeof( uint64_t ) ) {
                    return { nullptr, 0 };
                }
                checksum_out->emplace( MEM_readLE64( &checksum ) );
            }
        } else {
            return { nullptr, 0 };
        }

        size_t skip_offset = ZSTD_findFrameCompressedSize( base, entry_len );
        if( skip_offset > entry_len ) {
            return { nullptr, 0 };
        }
        base += skip_offset;
        entry_len -= skip_offset;
    }
    return { base, entry_len };
}
} // namespace zzip_detail

using namespace zzip_detail;

zzip::zzip( std::shared_ptr<mmap_file> file, JsonObject footer )
    : file_{ std::move( file ) },
      footer_{ std::move( footer ) }
{}

zzip::zzip( std::shared_ptr<const mmap_file> ro_file, JsonObject footer )
    : ro_file_{ std::move( ro_file ) },
      footer_{ std::move( footer ) }
{}

zzip::~zzip() noexcept
{
    footer_.allow_omitted_members();
}

zzip::zzip( zzip && ) noexcept = default;
zzip &zzip::operator=( zzip && ) noexcept = default;

namespace
{
std::shared_ptr<mmap_file> open_writable_with_retry( std::filesystem::path const &path )
{
    std::shared_ptr<mmap_file> file = mmap_file::map_writeable_file( path );
    int retries = 0;

    while( !file && ++retries < 3 ) {
        // It's the caller's responsibility to ensure this is a writeable path, but maybe
        // OneDrive or antivirus is interfering. Wait a couple time slices to see if it resolves.
        ccb::sim::sleep_for_ms( 32 );
        file = mmap_file::map_writeable_file( path );
    }
    return file;
}

} // namespace

std::optional<zzip> zzip::load_internal(
    std::shared_ptr<mmap_file> file,
    std::filesystem::path const &dictionary_path,
    context_cache *cache )
{
    flexbuffers::Reference root;
    std::shared_ptr<parsed_flexbuffer> flexbuffer;
    JsonObject footer;
    bool needs_footer = false;

    uint64_t footer_len = 0;
    uint64_t footer_checksum = 0;
    std::tie( footer_len, footer_checksum ) = read_footer_len_and_checksum( file->base(), file->len() );
    if( footer_len == 0 || footer_len > file->len() ) {
        needs_footer = true;
    } else {
        char *base = reinterpret_cast<char *>( file->base() );
        uint64_t hash = XXH64( base + file->len() - footer_len, footer_len, kCheckumSeed );
        if( hash != footer_checksum ) {
            needs_footer = true;
        } else {
            try {
                std::shared_ptr<zzip_flexbuffer_storage> storage{ std::make_shared<zzip_flexbuffer_storage>( file ) };

                root = flexbuffer_root_from_storage( storage );
                flexbuffer = std::make_shared<zzip_flexbuffer>( std::move( storage ) );
                footer = JsonValue( std::move( flexbuffer ), root, nullptr, 0 );
            } catch( std::exception &e ) {
                // Something went wrong. Try to recover the file.
                needs_footer = true;
            }
        }
    }

    bool dict_failed = false;
    std::unique_ptr<zzip::context> zzip_ctx;
    if( cache != nullptr ) {
        const auto [cctx, dctx] = resolve_zstd_contexts( cache->contexts, dictionary_path, dict_failed );
        if( !dict_failed ) {
            zzip_ctx = std::make_unique<zzip::context>( cctx, dctx );
        }
    } else {
        auto [cctx, dctx, lease] = checkout_pooled_zstd_context( dictionary_path, dict_failed );
        if( !dict_failed && cctx != nullptr && dctx != nullptr ) {
            zzip_ctx = std::make_unique<zzip::context>( cctx, dctx, std::move( lease ) );
        }
    }
    if( dict_failed || !zzip_ctx ) {
        return std::nullopt;
    }

    std::optional<zzip> ret{ std::in_place, zzip{std::move( file ), std::move( footer )} };
    zzip &zip = ret.value();
    // Set ctx_ before rewrite_footer() in case recovery calls write_file_at().
    zip.ctx_ = std::move( zzip_ctx );
    if( needs_footer && !zip.rewrite_footer() ) {
        ret.reset();
        return ret;
    }

    return ret;
}

std::optional<zzip> zzip::load( std::filesystem::path const &path,
                                std::filesystem::path const &dictionary_path )
{
    std::shared_ptr<mmap_file> file = open_writable_with_retry( path );
    if( !file ) {
        return {};
    }

    return load( std::move( file ), dictionary_path );
}

std::optional<zzip> zzip::load(
    std::shared_ptr<mmap_file> file,
    std::filesystem::path const &dictionary_path )
{
    return zzip::load_internal( std::move( file ), dictionary_path, nullptr );
}

std::optional<zzip> zzip::load_with_context( std::filesystem::path const &path,
        std::filesystem::path const &dictionary,
        zzip_rw_context &rw_ctx )
{
    std::shared_ptr<mmap_file> file = open_writable_with_retry( path );
    if( !file ) {
        return {};
    }
    return load_with_context( std::move( file ), dictionary, rw_ctx );
}

std::optional<zzip> zzip::load_with_context( std::shared_ptr<mmap_file> file,
        std::filesystem::path const &dictionary,
        zzip_rw_context &rw_ctx )
{
    return zzip::load_internal( std::move( file ), dictionary, &rw_ctx.impl_->cache );
}

std::optional<zzip> zzip::load_readonly_unshared( std::filesystem::path const &path )
{
    // Background-thread read path. Opens truly read-only (O_RDONLY) so concurrent
    // async writers never race on O_RDWR / footer recovery, and leaves ctx_ null.
    std::shared_ptr<const mmap_file> file = mmap_file::map_file( path );
    if( !file ) {
        return {};
    }

    uint64_t footer_len = 0;
    uint64_t footer_checksum = 0;
    std::tie( footer_len, footer_checksum ) = read_footer_len_and_checksum( file->base(), file->len() );
    if( footer_len == 0 || footer_len > file->len() ) {
        return {};
    }
    const char *base = reinterpret_cast<const char *>( file->base() );
    uint64_t hash = XXH64( base + file->len() - footer_len, footer_len, kCheckumSeed );
    if( hash != footer_checksum ) {
        return {};
    }
    JsonObject footer;
    try {
        std::shared_ptr<zzip_flexbuffer_storage> storage{ std::make_shared<zzip_flexbuffer_storage>( file ) };
        flexbuffers::Reference root = flexbuffer_root_from_storage( storage );
        std::shared_ptr<parsed_flexbuffer> flexbuffer = std::make_shared<zzip_flexbuffer>( std::move(
                    storage ) );
        footer = JsonValue( std::move( flexbuffer ), root, nullptr, 0 );
    } catch( std::exception & ) {
        return {};
    }

    // ctx_ deliberately left null: this archive must only be read via *_with_dctx.
    return std::optional<zzip> { std::in_place, zzip{ std::move( file ), std::move( footer ) } };
}

std::optional<zzip> zzip::load_readonly( std::filesystem::path const &path,
        std::filesystem::path const &dictionary_path )
{
    std::optional<zzip> ret = load_readonly_unshared( path );
    if( !ret ) {
        return {};
    }
    bool dict_failed = false;
    auto [cctx, dctx, lease] = checkout_pooled_zstd_context( dictionary_path, dict_failed );
    if( dict_failed || cctx == nullptr || dctx == nullptr ) {
        return {};
    }
    ret->ctx_ = std::make_unique<zzip::context>( cctx, dctx, std::move( lease ) );
    return ret;
}

namespace
{
struct alignas( std::max_align_t ) budget_allocation {
    std::size_t bytes;
};

void *budget_zstd_allocate( void *opaque, std::size_t size ) noexcept
{
    auto &budget = *static_cast<byte_budget *>( opaque );
    if( size > std::numeric_limits<std::size_t>::max() - sizeof( budget_allocation ) ) {
        return nullptr;
    }
    const std::size_t bytes = size + sizeof( budget_allocation );
    if( !budget.acquire( bytes ) ) {
        return nullptr;
    }
    void *raw = std::malloc( bytes );
    if( !raw ) {
        budget.release( bytes );
        return nullptr;
    }
    auto *header = new( raw ) budget_allocation{ bytes };
    return header + 1;
}

void budget_zstd_free( void *opaque, void *allocation ) noexcept
{
    if( allocation ) {
        auto &budget = *static_cast<byte_budget *>( opaque );
        auto *header = static_cast<budget_allocation *>( allocation ) - 1;
        const std::size_t bytes = header->bytes;
        std::free( header );
        budget.release( bytes );
    }
}
} // namespace

zzip::pooled_dctx zzip::checkout_dctx( std::filesystem::path const &dictionary )
{
    bool dict_failed = false;
    auto [cctx, dctx, lease] = checkout_pooled_zstd_context( dictionary, dict_failed );
    ( void )cctx;
    if( dict_failed || dctx == nullptr ) {
        return {};
    }
    return pooled_dctx( dctx, std::move( lease ) );
}

void *zzip::create_private_dctx( std::filesystem::path const &dictionary, byte_budget *budget )
{
    std::unique_ptr<ZSTD_DCtx, decltype( &ZSTD_freeDCtx )> dctx(
        budget ? ZSTD_createDCtx_advanced( ZSTD_customMem{ budget_zstd_allocate, budget_zstd_free, budget } ) :
        ZSTD_createDCtx(), ZSTD_freeDCtx );
    if( !dctx ) {
        return nullptr;
    }
    if( !dictionary.empty() ) {
        std::shared_ptr<const mmap_file> dictionary_file = mmap_file::map_file( dictionary );
        if( dictionary_file ) {
            // ZSTD_DCtx_loadDictionary takes a COPY of the dictionary into the DCtx,
            // so the mmap can be released right after this call (unlike the
            // _byReference variant used by the shared-context path).
            if( ( budget && dictionary_file->len() > budget->limit() ) ||
                ZSTD_isError( ZSTD_DCtx_loadDictionary( dctx.get(), dictionary_file->base(),
                              dictionary_file->len() ) ) ) {
                return nullptr;
            }
        }
    }
    return dctx.release();
}

void zzip::destroy_private_dctx( void *dctx )
{
    if( dctx ) {
        ZSTD_freeDCtx( static_cast<ZSTD_DCtx *>( dctx ) );
    }
}
