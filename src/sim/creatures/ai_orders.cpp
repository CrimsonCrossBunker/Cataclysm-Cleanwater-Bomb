#include "sim/creatures/ai_orders.h"

#include <utility>

namespace ccb::sim::creatures
{

ai_order_registry::order_key ai_order_registry::make_key(
    const protocol::entity_handle &entity ) noexcept
{
    return std::make_tuple(
               static_cast<std::uint8_t>( entity.kind ),
               entity.id,
               entity.generation );
}

void ai_order_registry::set_order( ai_order_entry entry )
{
    if( !entry.entity.is_valid() ) {
        return;
    }
    const order_key key = make_key( entry.entity );
    orders_.insert_or_assign( key, std::move( entry ) );
}

std::optional<ai_order_entry> ai_order_registry::get_order(
    const protocol::entity_handle &entity ) const
{
    if( !entity.is_valid() ) {
        return std::nullopt;
    }
    const auto it = orders_.find( make_key( entity ) );
    if( it == orders_.end() ) {
        return std::nullopt;
    }
    return it->second;
}

bool ai_order_registry::clear_order( const protocol::entity_handle &entity )
{
    if( !entity.is_valid() ) {
        return false;
    }
    return orders_.erase( make_key( entity ) ) > 0;
}

std::vector<ai_order_entry> ai_order_registry::list_orders() const
{
    std::vector<ai_order_entry> result;
    result.reserve( orders_.size() );
    for( const auto &kv : orders_ ) {
        result.push_back( kv.second );
    }
    return result;
}

std::size_t ai_order_registry::size() const noexcept
{
    return orders_.size();
}

} // namespace ccb::sim::creatures
