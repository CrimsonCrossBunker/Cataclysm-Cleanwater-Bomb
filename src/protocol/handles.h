#pragma once
#ifndef CATA_SRC_PROTOCOL_HANDLES_H
#define CATA_SRC_PROTOCOL_HANDLES_H

#include <cstdint>
#include <limits>
#include <optional>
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

// Tagged value wrapper around native entity IDs without synthetic generation counters.
struct entity_ref {
        constexpr entity_ref() noexcept = default;
        constexpr entity_ref( const entity_kind kind, const std::uint64_t raw_id ) noexcept
            : kind_( kind ), raw_id_( raw_id ) {}

        static constexpr entity_ref from_character( const int char_id ) noexcept {
            if( char_id <= 0 ) {
                return entity_ref{};
            }
            return entity_ref( entity_kind::character, static_cast<std::uint64_t>( char_id ) );
        }

        static constexpr entity_ref from_monster( const std::uint64_t uid ) noexcept {
            if( uid == 0 || uid > static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
                return entity_ref{};
            }
            return entity_ref( entity_kind::monster, uid );
        }

        static constexpr entity_ref from_item( const std::uint64_t uid ) noexcept {
            if( uid == 0 || uid > static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
                return entity_ref{};
            }
            return entity_ref( entity_kind::item_stack, uid );
        }

        static constexpr entity_ref from_vehicle( const std::uint64_t uid ) noexcept {
            if( uid == 0 || uid > static_cast<std::uint64_t>( std::numeric_limits<std::int64_t>::max() ) ) {
                return entity_ref{};
            }
            return entity_ref( entity_kind::vehicle, uid );
        }

        static constexpr entity_ref from_raw( const entity_kind kind,
                                              const std::uint64_t raw_id ) noexcept {
            if( kind == entity_kind::none || raw_id == 0 ) {
                return entity_ref{};
            }
            return entity_ref( kind, raw_id );
        }

        constexpr entity_kind kind() const noexcept {
            return kind_;
        }

        constexpr std::uint64_t raw_id() const noexcept {
            return raw_id_;
        }

        constexpr std::optional<int> as_character_id() const noexcept {
            if( kind_ != entity_kind::character || raw_id_ == 0 ||
                raw_id_ > static_cast<std::uint64_t>( std::numeric_limits<int>::max() ) ) {
                return std::nullopt;
            }
            return static_cast<int>( raw_id_ );
        }

        constexpr std::optional<std::uint64_t> as_monster_uid() const noexcept {
            if( kind_ != entity_kind::monster || raw_id_ == 0 ) {
                return std::nullopt;
            }
            return raw_id_;
        }

        constexpr std::optional<std::uint64_t> as_item_uid() const noexcept {
            if( kind_ != entity_kind::item_stack || raw_id_ == 0 ) {
                return std::nullopt;
            }
            return raw_id_;
        }

        constexpr std::optional<std::uint64_t> as_vehicle_uid() const noexcept {
            if( kind_ != entity_kind::vehicle || raw_id_ == 0 ) {
                return std::nullopt;
            }
            return raw_id_;
        }

        constexpr bool is_valid() const noexcept {
            return kind_ != entity_kind::none && raw_id_ != 0;
        }

        constexpr bool operator==( const entity_ref &other ) const noexcept {
            return kind_ == other.kind_ && raw_id_ == other.raw_id_;
        }

        constexpr bool operator!=( const entity_ref &other ) const noexcept {
            return !( *this == other );
        }

    private:
        entity_kind kind_ = entity_kind::none;
        std::uint64_t raw_id_ = 0;
};

using world_target = std::variant<std::monostate, actor_handle, entity_ref, world_coord>;

} // namespace ccb::protocol

#endif // CATA_SRC_PROTOCOL_HANDLES_H
