#pragma once
#ifndef CATA_SRC_PROTOCOL_HANDLES_H
#define CATA_SRC_PROTOCOL_HANDLES_H

#include <cstdint>
#include <variant>

namespace ccb::protocol
{

struct world_coord {
    // NOLINTNEXTLINE(cata-xy)
    int x = 0;
    // NOLINTNEXTLINE(cata-xy)
    int y = 0;
    int z = 0;

    constexpr bool operator==( const world_coord &other ) const noexcept {
        return x == other.x && y == other.y && z == other.z;
    }

    constexpr bool operator!=( const world_coord &other ) const noexcept {
        return !( *this == other );
    }
};

struct actor_handle {
    std::int64_t value = -1;

    constexpr bool is_valid() const noexcept {
        return value >= 0;
    }

    constexpr bool operator==( const actor_handle &other ) const noexcept {
        return value == other.value;
    }

    constexpr bool operator!=( const actor_handle &other ) const noexcept {
        return value != other.value;
    }
};

enum class entity_kind : std::uint8_t {
    none = 0,
    character,
    monster,
    vehicle,
    item_stack,
    terrain,
    furniture,
    field,
    trap
};

struct entity_handle {
    entity_kind kind = entity_kind::none;
    std::uint64_t id = 0;
    std::uint32_t generation = 0;

    constexpr bool is_valid() const noexcept {
        return kind != entity_kind::none && id != 0;
    }

    constexpr bool operator==( const entity_handle &other ) const noexcept {
        return kind == other.kind && id == other.id && generation == other.generation;
    }

    constexpr bool operator!=( const entity_handle &other ) const noexcept {
        return !( *this == other );
    }
};

using world_target = std::variant<std::monostate, actor_handle, entity_handle, world_coord>;

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_HANDLES_H
