#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_EXPLORED_ITEM_MEMORY_H
#define CATA_SRC_DOMAINS_ITEMS_EXPLORED_ITEM_MEMORY_H

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"

class Character;
class JsonObject;
class JsonOut;
class map;

namespace ccb::domains::items
{

struct remembered_item_count {
    itype_id type;
    int count = 1;

    bool operator==( const remembered_item_count &rhs ) const noexcept {
        return type == rhs.type && count == rhs.count;
    }
};

struct remembered_tile_entry {
    tripoint_abs_ms pos;
    std::vector<remembered_item_count> items;
};

struct overmap_item_search_hit {
    tripoint_abs_omt omt;
    std::vector<remembered_item_count> matched_items;
};

class ExploredItemMemory
{
    public:
        static constexpr int kOmtSide = 24;
        static constexpr int kTilesPerOmt = kOmtSide * kOmtSide;
        static constexpr int kBitmapWords = ( kTilesPerOmt + 63 ) / 64;

        struct omt_bucket {
            std::array<std::uint64_t, kBitmapWords> tile_bitmap = {};
            std::map<std::uint16_t, std::vector<remembered_item_count>> tiles;

            bool has_tile_bit( std::uint16_t idx ) const noexcept {
                return ( tile_bitmap[idx >> 6] & ( std::uint64_t{ 1 } << ( idx & 63 ) ) ) != 0;
            }
            void set_tile_bit( std::uint16_t idx ) noexcept {
                tile_bitmap[idx >> 6] |= ( std::uint64_t{ 1 } << ( idx & 63 ) );
            }
            void clear_tile_bit( std::uint16_t idx ) noexcept {
                tile_bitmap[idx >> 6] &= ~( std::uint64_t{ 1 } << ( idx & 63 ) );
            }
        };

        bool empty() const noexcept {
            return buckets_.empty();
        }
        std::size_t omt_count() const noexcept {
            return buckets_.size();
        }
        void clear() noexcept {
            buckets_.clear();
        }

        bool has_tile( const tripoint_abs_ms &abs_pos ) const;
        void erase_tile( const tripoint_abs_ms &abs_pos );
        void set_tile_items( const tripoint_abs_ms &abs_pos,
                             std::vector<remembered_item_count> items );
        void set_tile_items_view( const tripoint_abs_ms &abs_pos,
                                  const remembered_item_count *items,
                                  std::size_t count );

        const std::unordered_map<tripoint_abs_omt, omt_bucket> &buckets() const noexcept {
            return buckets_;
        }

        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &data );

    private:
        std::unordered_map<tripoint_abs_omt, omt_bucket> buckets_;
};

bool is_explored_item_search_enabled( const Character &who );

void observe_explored_items_at( Character &who, const map &here, const tripoint_bub_ms &p );
void observe_explored_items_unchecked( Character &who, const map &here, const tripoint_bub_ms &p );
void refresh_visible_explored_items( Character &who, map &here );
void clear_explored_item_memory( Character &who );

bool has_explored_items_at( const Character &who, const tripoint_abs_ms &abs_pos );

std::vector<remembered_tile_entry> query_explored_items_in_radius(
    const Character &who, const tripoint_abs_ms &center_abs, int radius );

std::vector<overmap_item_search_hit> search_explored_items_overmap(
    const Character &who, const tripoint_abs_omt &origin,
    const std::string &term, int radius );

std::vector<remembered_item_count> matching_explored_items_at_omt(
    const Character &who, const tripoint_abs_omt &omt, const std::string &term );

} // namespace ccb::domains::items

#endif // CATA_SRC_DOMAINS_ITEMS_EXPLORED_ITEM_MEMORY_H
