#pragma once
#ifndef CATA_SRC_SIM_ITEMS_ITEM_REF_H
#define CATA_SRC_SIM_ITEMS_ITEM_REF_H

#include <cstdint>
#include <variant>

#include "protocol/handles.h"

namespace ccb::sim::items
{

enum class ItemOwnerKind : std::uint8_t {
    invalid = 0,
    character = 1,
    map = 2,
    vehicle = 3,
    container = 4
};

struct CharacterOwner {
    std::int64_t character_id = -1;

    constexpr bool operator==( const CharacterOwner &other ) const noexcept {
        return character_id == other.character_id;
    }

    constexpr bool operator!=( const CharacterOwner &other ) const noexcept {
        return !( *this == other );
    }
};

struct MapOwner {
    ccb::protocol::world_coord abs_pos;

    constexpr bool operator==( const MapOwner &other ) const noexcept {
        return abs_pos == other.abs_pos;
    }

    constexpr bool operator!=( const MapOwner &other ) const noexcept {
        return !( *this == other );
    }
};

struct VehicleOwner {
    std::int64_t vehicle_uid = 0;
    std::int64_t part_uid = 0;
    int part_index = -1;
    bool is_base_item = false;

    constexpr bool operator==( const VehicleOwner &other ) const noexcept {
        return vehicle_uid == other.vehicle_uid &&
               part_uid == other.part_uid &&
               part_index == other.part_index &&
               is_base_item == other.is_base_item;
    }

    constexpr bool operator!=( const VehicleOwner &other ) const noexcept {
        return !( *this == other );
    }
};

struct ContainerOwner {
    std::int64_t parent_item_uid = 0;

    constexpr bool operator==( const ContainerOwner &other ) const noexcept {
        return parent_item_uid == other.parent_item_uid;
    }

    constexpr bool operator!=( const ContainerOwner &other ) const noexcept {
        return !( *this == other );
    }
};

using ItemOwner = std::variant<
    std::monostate,
    CharacterOwner,
    MapOwner,
    VehicleOwner,
    ContainerOwner>;

struct ItemRef {
    ItemOwner owner;
    std::int64_t item_uid = 0;

    constexpr ItemOwnerKind kind() const noexcept {
        switch( owner.index() ) {
            case 1:
                return ItemOwnerKind::character;
            case 2:
                return ItemOwnerKind::map;
            case 3:
                return ItemOwnerKind::vehicle;
            case 4:
                return ItemOwnerKind::container;
            default:
                return ItemOwnerKind::invalid;
        }
    }

    constexpr bool has_uid() const noexcept {
        return item_uid > 0;
    }

    constexpr bool is_valid() const noexcept {
        if( kind() == ItemOwnerKind::invalid ) {
            return false;
        }
        if( item_uid > 0 ) {
            return true;
        }
        if( const VehicleOwner *veh = std::get_if<VehicleOwner>( &owner ) ) {
            return veh->is_base_item;
        }
        return false;
    }

    bool operator==( const ItemRef &other ) const noexcept {
        return owner == other.owner && item_uid == other.item_uid;
    }

    bool operator!=( const ItemRef &other ) const noexcept {
        return !( *this == other );
    }

    static constexpr ItemRef on_character( const std::int64_t char_id,
                                           const std::int64_t uid ) noexcept {
        return ItemRef{ CharacterOwner{ char_id }, uid };
    }

    static constexpr ItemRef on_map( const ccb::protocol::world_coord &abs_pos,
                                     const std::int64_t uid ) noexcept {
        return ItemRef{ MapOwner{ abs_pos }, uid };
    }

    static constexpr ItemRef on_vehicle( const std::int64_t veh_uid,
                                         const std::int64_t part_uid,
                                         const int part_index,
                                         const std::int64_t uid,
                                         const bool is_base = false ) noexcept {
        return ItemRef{ VehicleOwner{ veh_uid, part_uid, part_index, is_base }, uid };
    }

    static constexpr ItemRef in_container( const std::int64_t parent_uid,
                                           const std::int64_t uid ) noexcept {
        return ItemRef{ ContainerOwner{ parent_uid }, uid };
    }
};

} // namespace ccb::sim::items

#endif // CATA_SRC_SIM_ITEMS_ITEM_REF_H
