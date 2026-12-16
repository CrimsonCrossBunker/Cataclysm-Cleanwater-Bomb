#include "domains/systems/object_identity.h"

#include <atomic>
#include <exception>
#include <limits>

namespace ccb::domains::systems
{

namespace
{
std::atomic<std::uint64_t> next_identity_generation{ 1 };
} // namespace

std::uint64_t next_object_identity_generation() noexcept
{
    const std::uint64_t result =
        next_identity_generation.fetch_add( 1, std::memory_order_relaxed );
    if( result == 0 || result == std::numeric_limits<std::uint64_t>::max() ) {
        std::terminate();
    }
    return result;
}

} // namespace ccb::domains::systems
