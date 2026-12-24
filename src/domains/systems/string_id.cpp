#include "domains/systems/string_id.h"
#include "domains/systems/string_id_utils.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

#include "sim/world/opaque_sync.h"

namespace
{
constexpr std::size_t kInternPageShift = 12U;
constexpr std::size_t kInternPageSize = 1U << kInternPageShift;
constexpr std::size_t kInternPageMask = kInternPageSize - 1U;
constexpr std::size_t kInternMaxPages = 1024U;

struct InternPage {
    std::array<std::atomic<const std::string *>, kInternPageSize> entries{};
};

struct InternStore {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<std::string, int> map;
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
} // namespace

template<typename S>
static int universal_string_id_intern( S &&s )
{
    InternStore &store = get_intern_store();
    ccb::sim::OpaqueLock lk( store.mutex );
    const int next_id = store.count;
    const auto [it, inserted] = store.map.emplace( std::forward<S>( s ), next_id );
    if( !inserted ) {
        return it->second;
    }
    const std::size_t idx = static_cast<std::size_t>( next_id );
    const std::size_t page_idx = idx >> kInternPageShift;
    const std::size_t slot_idx = idx & kInternPageMask;
    if( page_idx >= kInternMaxPages ) {
        store.map.erase( it );
        throw std::length_error( "string_id intern table capacity exceeded" );
    }
    if( !store.owned_pages[page_idx] ) {
        auto page = std::make_unique<InternPage>();
        InternPage *const raw = page.get();
        raw->entries[slot_idx].store( &it->first, std::memory_order_release );
        store.owned_pages[page_idx] = std::move( page );
        store.published_pages[page_idx].store( raw, std::memory_order_release );
    } else {
        store.owned_pages[page_idx]->entries[slot_idx].store(
            &it->first, std::memory_order_release );
    }
    ++store.count;
    return next_id;
}

int string_identity_static::string_id_intern( const std::string &s )
{
    return universal_string_id_intern( s );
}

int string_identity_static::string_id_intern( std::string &s )
{
    return universal_string_id_intern( s );
}

int string_identity_static::string_id_intern( std::string &&s )
{
    return universal_string_id_intern( std::move( s ) );
}

const std::string &string_identity_static::get_interned_string( int id )
{
    const std::size_t idx = static_cast<std::size_t>( id );
    const std::size_t page_idx = idx >> kInternPageShift;
    const std::size_t slot_idx = idx & kInternPageMask;
    const InternPage *const page =
        get_intern_store().published_pages[page_idx].load( std::memory_order_acquire );
    return *page->entries[slot_idx].load( std::memory_order_acquire );
}

int string_identity_static::empty_interned_string()
{
    static const int empty_string_id = string_id_intern( "" );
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
