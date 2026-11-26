#pragma once
#ifndef CATA_SRC_SIM_CREATURES_AI_ORDERS_H
#define CATA_SRC_SIM_CREATURES_AI_ORDERS_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "protocol/handles.h"
#include "protocol/zeus_commands.h"

namespace ccb::sim::creatures
{

struct ai_order_entry {
    protocol::entity_ref entity;
    protocol::ai_order_kind order = protocol::ai_order_kind::idle;
    protocol::world_coord destination;
    int radius = 6;
    std::string faction_id;
};

class ai_order_registry
{
    public:
        void set_order( ai_order_entry entry );
        std::optional<ai_order_entry> get_order( const protocol::entity_ref &entity ) const;
        bool clear_order( const protocol::entity_ref &entity );
        std::vector<ai_order_entry> list_orders() const;
        std::size_t size() const noexcept;

    private:
        using order_key = std::pair<std::uint8_t, std::uint64_t>;

        static order_key make_key( const protocol::entity_ref &entity ) noexcept;

        std::map<order_key, ai_order_entry> orders_;
};

} // namespace ccb::sim::creatures

#endif // CATA_SRC_SIM_CREATURES_AI_ORDERS_H
