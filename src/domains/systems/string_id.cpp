#include "domains/systems/string_id.h"
#include "domains/systems/string_id_utils.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "sim/world/opaque_sync.h"

namespace
{
constexpr std::size_t kInternPageShift = 12U;
constexpr std::size_t kInternPageSize = 1U << kInternPageShift;
constexpr std::size_t kInternPageMask = kInternPageSize - 1U;
constexpr std::size_t kInternMaxPages = 1024U;
constexpr std::size_t kInitialTableCapacity = 16384U;
constexpr std::uint64_t kIdMask = 0xFFFFFFULL;
constexpr std::uint64_t kFingerprintMask = ~kIdMask;

std::uint64_t hash_intern_sv( const std::string_view sv ) noexcept
{
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for( const char c : sv ) {
        h ^= static_cast<unsigned char>( c );
        h *= 0x100000001b3ULL;
    }
    h ^= h >> 30U;
    h *= 0xbf58476d1ce4e5b9ULL;
    h ^= h >> 27U;
    h *= 0x94d049bb133111ebULL;
    h ^= h >> 31U;
    return h;
}

struct InternPage {
    std::array<std::string, kInternPageSize> strings{};
    std::array<std::uint64_t, kInternPageSize> hashes{};
    std::array<std::atomic<const std::string *>, kInternPageSize> entries{};
};

struct InternHashTable {
    std::size_t capacity = 0;
    std::size_t mask = 0;
    std::unique_ptr<std::atomic<std::uint64_t>[]> slots;

    explicit InternHashTable( const std::size_t cap )
        : capacity( cap )
        , mask( cap - 1U )
        , slots( std::make_unique<std::atomic<std::uint64_t>[]>( cap ) ) {
        for( std::size_t i = 0; i < cap; ++i ) {
            slots[i].store( 0ULL, std::memory_order_relaxed );
        }
    }
};

struct InternStore {
    ccb::sim::OpaqueMutex mutex;
    std::atomic<const InternHashTable *> active_table{ nullptr };
    std::unique_ptr<InternHashTable> owned_table;
    std::vector<std::unique_ptr<InternHashTable>> retired_tables;
    std::array<std::atomic<const InternPage *>, kInternMaxPages> published_pages{};
    std::array<std::unique_ptr<InternPage>, kInternMaxPages> owned_pages{};
    int count = 0;
    std::atomic<int> parallel_lookup_depth{ 0 };
};

InternStore &get_intern_store()
{
    static InternStore store;
    return store;
}

const std::string &lookup_published_string( const InternStore &store, const int id ) noexcept
{
    const auto idx = static_cast<std::size_t>( id );
    const std::size_t page_idx = idx >> kInternPageShift;
    const std::size_t slot_idx = idx & kInternPageMask;
    const InternPage *const page =
        store.published_pages[page_idx].load( std::memory_order_acquire );
    return *page->entries[slot_idx].load( std::memory_order_acquire );
}

int try_find_lockfree( const InternStore &store, const std::string_view sv,
                       const std::uint64_t h, const std::uint64_t fp ) noexcept
{
    const InternHashTable *const tbl = store.active_table.load( std::memory_order_acquire );
    if( tbl == nullptr ) {
        return -1;
    }
    std::size_t slot = static_cast<std::size_t>( h ) & tbl->mask;
    for( ;; ) {
        const std::uint64_t word = tbl->slots[slot].load( std::memory_order_acquire );
        if( word == 0ULL ) {
            return -1;
        }
        if( ( word & kFingerprintMask ) == fp ) {
            const int id = static_cast<int>( word & kIdMask ) - 1;
            const std::string &existing = lookup_published_string( store, id );
            if( existing.size() == sv.size() &&
                ( sv.empty() || std::memcmp( existing.data(), sv.data(), sv.size() ) == 0 ) ) {
                return id;
            }
        }
        slot = ( slot + 1U ) & tbl->mask;
    }
}

void insert_into_table_relaxed( InternHashTable &tbl, const std::uint64_t h,
                                const int id ) noexcept
{
    const std::uint64_t word =
        ( h & kFingerprintMask ) | static_cast<std::uint64_t>( id + 1 );
    std::size_t slot = static_cast<std::size_t>( h ) & tbl.mask;
    while( tbl.slots[slot].load( std::memory_order_relaxed ) != 0ULL ) {
        slot = ( slot + 1U ) & tbl.mask;
    }
    tbl.slots[slot].store( word, std::memory_order_relaxed );
}

template<typename StringFactory>
int intern_slow_locked( InternStore &store, const std::string_view sv,
                        const std::uint64_t h, const std::uint64_t fp,
                        StringFactory &&make_string )
{
    ccb::sim::OpaqueLock lk( store.mutex );
    if( !store.owned_table ) {
        auto init_tbl = std::make_unique<InternHashTable>( kInitialTableCapacity );
        InternHashTable *const raw_init = init_tbl.get();
        store.owned_table = std::move( init_tbl );
        store.active_table.store( raw_init, std::memory_order_release );
    }

    InternHashTable &tbl = *store.owned_table;
    std::size_t empty_slot = static_cast<std::size_t>( h ) & tbl.mask;
    for( ;; ) {
        const std::uint64_t word = tbl.slots[empty_slot].load( std::memory_order_relaxed );
        if( word == 0ULL ) {
            break;
        }
        if( ( word & kFingerprintMask ) == fp ) {
            const int id = static_cast<int>( word & kIdMask ) - 1;
            const std::string &existing =
                store.owned_pages[static_cast<std::size_t>( id ) >> kInternPageShift]
                ->strings[static_cast<std::size_t>( id ) & kInternPageMask];
            if( existing.size() == sv.size() &&
                ( sv.empty() || std::memcmp( existing.data(), sv.data(), sv.size() ) == 0 ) ) {
                return id;
            }
        }
        empty_slot = ( empty_slot + 1U ) & tbl.mask;
    }

    const int next_id = store.count;
    const auto idx = static_cast<std::size_t>( next_id );
    const std::size_t page_idx = idx >> kInternPageShift;
    const std::size_t slot_idx = idx & kInternPageMask;
    if( page_idx >= kInternMaxPages ) {
        throw std::length_error( "string_id intern table capacity exceeded" );
    }

    // Pre-allocate everything before mutating store state so std::bad_alloc
    // leaves InternStore untouched (strong exception guarantee).
    std::unique_ptr<InternPage> fresh_page;
    if( !store.owned_pages[page_idx] ) {
        fresh_page = std::make_unique<InternPage>();
    }
    std::unique_ptr<InternHashTable> grown_table;
    if( static_cast<std::size_t>( next_id + 1 ) * 10U > tbl.capacity * 6U ) {
        grown_table = std::make_unique<InternHashTable>( tbl.capacity * 2U );
        store.retired_tables.reserve( store.retired_tables.size() + 1U );
    }
    std::string candidate = std::forward<StringFactory>( make_string )();

    // Commit phase (noexcept).
    InternPage *const page = fresh_page ? fresh_page.get() : store.owned_pages[page_idx].get();
    page->strings[slot_idx] = std::move( candidate );
    page->hashes[slot_idx] = h;
    page->entries[slot_idx].store( &page->strings[slot_idx], std::memory_order_release );
    if( fresh_page ) {
        store.owned_pages[page_idx] = std::move( fresh_page );
        store.published_pages[page_idx].store( page, std::memory_order_release );
    }
    store.count = next_id + 1;

    if( grown_table ) {
        for( int i = 0; i <= next_id; ++i ) {
            const auto ui = static_cast<std::size_t>( i );
            const std::uint64_t entry_hash =
                store.owned_pages[ui >> kInternPageShift]->hashes[ui & kInternPageMask];
            insert_into_table_relaxed( *grown_table, entry_hash, i );
        }
        InternHashTable *const raw_grown = grown_table.get();
        store.retired_tables.push_back( std::move( store.owned_table ) );
        store.owned_table = std::move( grown_table );
        store.active_table.store( raw_grown, std::memory_order_release );
    } else {
        tbl.slots[empty_slot].store(
            fp | static_cast<std::uint64_t>( next_id + 1 ), std::memory_order_release );
    }
    return next_id;
}
} // namespace

int string_identity_static::string_id_intern( const std::string_view s )
{
    InternStore &store = get_intern_store();
    const std::uint64_t h = hash_intern_sv( s );
    const std::uint64_t fp = h & kFingerprintMask;
    if( const int existing = try_find_lockfree( store, s, h, fp ); existing >= 0 ) {
        return existing;
    }
    return intern_slow_locked( store, s, h, fp, [s]() {
        return std::string( s );
    } );
}

int string_identity_static::string_id_intern( const char *s )
{
    return string_id_intern( s != nullptr ? std::string_view( s ) : std::string_view{} );
}

int string_identity_static::string_id_intern( const std::string &s )
{
    return string_id_intern( std::string_view( s ) );
}

int string_identity_static::string_id_intern( std::string &s )
{
    return string_id_intern( std::string_view( s ) );
}

int string_identity_static::string_id_intern( std::string &&s )
{
    InternStore &store = get_intern_store();
    const std::string_view sv( s );
    const std::uint64_t h = hash_intern_sv( sv );
    const std::uint64_t fp = h & kFingerprintMask;
    if( const int existing = try_find_lockfree( store, sv, h, fp ); existing >= 0 ) {
        return existing;
    }
    return intern_slow_locked( store, sv, h, fp, [&s]() {
        return std::move( s );
    } );
}

const std::string &string_identity_static::get_interned_string( const int id )
{
    return lookup_published_string( get_intern_store(), id );
}

int string_identity_static::empty_interned_string()
{
    static const int empty_string_id = string_id_intern( std::string_view{} );
    return empty_string_id;
}

namespace ccb::systems
{

void enter_parallel_string_id_lookup() noexcept
{
    get_intern_store().parallel_lookup_depth.fetch_add( 1, std::memory_order_acq_rel );
}

void leave_parallel_string_id_lookup() noexcept
{
    get_intern_store().parallel_lookup_depth.fetch_sub( 1, std::memory_order_acq_rel );
}

bool is_parallel_string_id_lookup_active() noexcept
{
    return get_intern_store().parallel_lookup_depth.load( std::memory_order_acquire ) > 0;
}

} // namespace ccb::systems
