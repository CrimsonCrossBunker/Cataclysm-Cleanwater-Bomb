#include "sim/world/content_database.h"

namespace ccb::sim
{

void ContentDatabase::freeze( const std::uint64_t generation ) noexcept
{
    content_generation = generation;
    frozen = true;
}

bool ContentDatabase::is_ready() const noexcept
{
    return frozen;
}

const ContentDatabase &ContentDatabase::empty() noexcept
{
    static const ContentDatabase instance{};
    return instance;
}

} // namespace ccb::sim
