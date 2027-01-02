#include "domains/items/item_location.h"

#include <cstdint>
#include <memory>
#include <string>

#include "domains/character/char_inventory_ops.h"
#include "domains/character/character.h"
#include "domains/items/item_location_internal.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/json.h"
#include "domains/systems/units.h"
#include "item.h"
#include "sim/world/world_runtime.h"

using ccb::internal::item_location_split::find_index;
using ccb::internal::item_location_split::retrieve_by_uid;
using ccb::internal::item_location_split::retrieve_index;

class item_location::impl::item_on_map : public item_location::impl
{
    private:
        map_cursor cur;

        static ccb::sim::items::ItemRef make_map_ref( const map_cursor &c, const int64_t uid ) {
            const tripoint_abs_ms p = c.pos_abs();
            return ccb::sim::items::ItemRef::on_map( { p.x(), p.y(), p.z() }, uid );
        }

    public:
        item_on_map( const map_cursor &cur, item *which ) :
            impl( make_map_ref( cur, 0 ), which ), cur( cur ) {}
        item_on_map( const map_cursor &cur, int idx ) :
            impl( idx, make_map_ref( cur, 0 ) ), cur( cur ) {}
        item_on_map( const map_cursor &cur, int idx, int64_t uid ) :
            impl( idx, make_map_ref( cur, uid ) ), cur( cur ) {}

        void serialize( JsonOut &js ) const override {
            int saved_index = -1;
            int64_t saved_uid = 0;
            if( !get_unresolved_reference( saved_index, saved_uid ) ) {
                const item *target_item = target();
                if( !target_item ) {
                    item_location::nowhere.serialize( js );
                    return;
                }
                saved_uid = target_item->uid().get_value();
                saved_index = find_index( cur, target_item );
                if( saved_index < 0 ) {
                    item_location::nowhere.serialize( js );
                    return;
                }
            }
            js.start_object();
            js.member( "type", "map" );
            js.member( "position", pos_abs() );
            js.member( "idx", saved_index );
            if( saved_uid != 0 ) {
                js.member( "uid", saved_uid );
            }
            js.end_object();
        }

        item *unpack( int idx ) const override {
            return retrieve_index( cur, idx );
        }

        item *unpack_by_uid( int64_t uid ) const override {
            return retrieve_by_uid( cur, uid );
        }

        type where() const override {
            return type::map;
        }

        tripoint_bub_ms pos_bub( const map &here ) const override {
            return cur.pos_bub( here );
        }

        tripoint_abs_ms pos_abs() const override {
            return cur.pos_abs();
        }

        Character *carrier() const override {
            return nullptr;
        }

        ccb::sim::WorldRuntime *world() const override {
            return cur.world();
        }

        std::string describe( const Character *ch ) const override {
            const ccb::sim::WorldRuntime *const w =
                cur.world() != nullptr ? cur.world() : ( ch != nullptr ? ch->world() : nullptr );
            map *here = ( w != nullptr && w->active_map_context() != nullptr )
                        ? &w->current_map()
                        : nullptr;
            if( here == nullptr ) {
                return std::string();
            }
            std::string res = here->name( cur.pos_bub() );
            if( ch ) {
                res += std::string( " " ) += direction_suffix( ch->pos_bub(), cur.pos_bub() );
            }
            return res;
        }

        item_location obtain( Character &ch, int qty ) override {
            ch.mod_moves( -obtain_cost( ch, qty ) );

            on_contents_changed();
            item obj = target()->split( qty );
            const auto get_local_location = []( Character & ch, item_location it ) {
                if( ch.has_item( *it ) ) {
                    return item_location( ch, &*it );
                } else {
                    return item_location{};
                }
            };
            if( !obj.is_null() ) {
                return get_local_location( ch, ch.i_add( obj, should_stack ) );
            } else {
                item_location inv = ch.i_add( *target(), should_stack, nullptr, target() );
                remove_item();
                return get_local_location( ch, inv );
            }
        }

        item_location split_stack( const int qty ) override {
            on_contents_changed();
            item obj = target()->split( qty );
            if( obj.is_null() ) {
                return item_location();
            }
            if( cur.world() == nullptr || cur.world()->active_map_context() == nullptr ) {
                return item_location();
            }
            map &here = cur.world()->current_map();
            item &split = here.add_item( cur.pos_bub(), std::move( obj ) );
            if( split.is_null() ) {
                target()->charges += qty;
                return item_location();
            }
            return item_location( cur, &split );
        }

        int obtain_cost( const Character &ch, int qty ) const override {
            if( !target() ) {
                return 0;
            }

            item *obj = target();
            int mv = ccb::domains::character::item_handling_cost(
                         ch, *obj, true, MAP_HANDLING_PENALTY, qty );
            mv += 100 * rl_dist( ch.pos_bub(), cur.pos_bub() );
            return mv;
        }

        void remove_item() override {
            on_contents_changed();
            cur.remove_item( *what );
        }

        void on_contents_changed() override {
            target()->on_contents_changed();
            cur.mark_items_dirty();
        }

        units::volume volume_capacity() const override {
            if( cur.world() == nullptr || cur.world()->active_map_context() == nullptr ) {
                return units::volume::max();
            }
            map &here = cur.world()->current_map();
            map_stack stack = here.i_at( cur.pos_bub() );
            return stack.free_volume();
        }

        units::mass weight_capacity() const override {
            return units::mass::max();
        }

        bool check_parent_capacity_recursive() const override {
            return volume_capacity() >= 0_ml && weight_capacity() >= 0_gram;
        }
};

void item_location::impl::assign_on_map( item_location &dst, const map_cursor &mc, int idx,
        int64_t uid )
{
    dst.ptr = std::make_shared<item_on_map>( mc, idx, uid );
}

item_location::item_location( const map_cursor &mc, item *which )
    : ptr( new impl::item_on_map( mc, which ) ) {}
