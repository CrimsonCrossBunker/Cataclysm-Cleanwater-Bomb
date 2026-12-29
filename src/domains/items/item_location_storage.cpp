#include "domains/items/item_location.h"

#include "domains/vehicles/veh_type.h"
#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_item.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

#include "domains/items/item_location_internal.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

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
            int mv = ccb::domains::character::item_handling_cost( ch,  *obj, true, MAP_HANDLING_PENALTY, qty );
            mv += 100 * rl_dist( ch.pos_bub(), cur.pos_bub() );

            // TODO: handle unpacking costs

            return mv;
        }

        void remove_item() override {
            on_contents_changed();
            cur.remove_item( *what );
        }

        void on_contents_changed() override {
            target()->on_contents_changed();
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

class item_location::impl::item_on_person : public item_location::impl
{
    private:
        character_id who_id;
        mutable Character *who;
        ccb::sim::WorldBinding world_;

        bool ensure_who_unpacked() const {
            if( !who ) {
                if( world_.get() != nullptr && world_->creatures() != nullptr ) {
                    who = world_->creatures()->critter_by_id<Character>( who_id );
                }
                if( !who ) {
                    // If we failed to find it throw a debug message cause we're probably going to crash soon
                    debugmsg( "Failed to find item_location owner with character_id %d", who_id.get_value() );
                    return false;
                }
            }
            return true;
        }

    public:
        item_on_person( Character &who, item *which ) :
            impl( ccb::sim::items::ItemRef::on_character( who.getID().get_value(), 0 ), which ) {
            who_id = who.getID();
            this->who = &who;
            world_.bind( who.world() );
        }

        item_on_person( character_id who_id, int idx ) :
            impl( idx, ccb::sim::items::ItemRef::on_character( who_id.get_value(), 0 ) ),
            who_id( who_id ), who( nullptr ) {}
        item_on_person( character_id who_id, int idx, int64_t uid,
                        ccb::sim::WorldRuntime *world = nullptr ) :
            impl( idx, ccb::sim::items::ItemRef::on_character( who_id.get_value(), uid ) ),
            who_id( who_id ), who( nullptr ), world_( world ) {}

        void serialize( JsonOut &js ) const override {
            if( !ensure_who_unpacked() ) {
                item_location::nowhere.serialize( js );
                return;
            }
            if( !target() ) {
                item_location::nowhere.serialize( js );
                return;
            }
            int idx = find_index( *who, target() );
            if( idx < 0 ) {
                item_location::nowhere.serialize( js );
                return;
            }
            js.start_object();
            js.member( "type", "character" );
            js.member( "character", who_id );
            js.member( "idx", idx );
            if( target()->uid().is_valid() ) {
                js.member( "uid", target()->uid().get_value() );
            }
            js.end_object();
        }

        item *unpack( int idx ) const override {
            if( !ensure_who_unpacked() ) {
                return nullptr;
            }
            return retrieve_index( *who, idx );
        }

        item *unpack_by_uid( int64_t uid ) const override {
            if( !ensure_who_unpacked() ) {
                return nullptr;
            }
            return retrieve_by_uid( *who, uid );
        }

        type where() const override {
            return type::character;
        }

        tripoint_bub_ms pos_bub( const map &here ) const override {
            if( !ensure_who_unpacked() ) {
                return tripoint_bub_ms::zero;
            }
            return who->pos_bub( here );
        }

        tripoint_abs_ms pos_abs() const override {
            if( !ensure_who_unpacked() ) {
                return tripoint_abs_ms::invalid;
            }
            return who->pos_abs();
        }

        Character *carrier() const override {
            if( !ensure_who_unpacked() ) {
                return nullptr;
            }
            return who;
        }

        ccb::sim::WorldRuntime *world() const override {
            return who != nullptr ? who->world() : world_.get();
        }

        std::string describe( const Character *ch ) const override {
            if( !target() || !ensure_who_unpacked() ) {
                return std::string();
            }

            if( ch == who ) {
                auto parents = who->parents( *target() );
                if( !parents.empty() && who->is_worn( *parents.back() ) ) {
                    return parents.back()->type_name();

                } else if( who->is_worn( *target() ) ) {
                    return pgettext( "item location", "worn" );

                } else {
                    return _( "inventory" );
                }

            } else {
                return who->get_name();
            }
        }

        item_location obtain( Character &ch, int qty ) override {
            ch.mod_moves( -obtain_cost( ch, qty ) );

            on_contents_changed();
            if( &ccb::domains::character::i_at( ch,  ccb::domains::character::get_item_position( ch,
                                                target() ) ) == target() ) {
                // item already in target characters inventory at base of stack
                return item_location( ch, target() );
            }

            item obj = target()->split( qty );
            if( !obj.is_null() ) {
                return ch.i_add( obj, should_stack );
            } else {
                item_location inv = ch.i_add( *target(), should_stack, nullptr, target() );
                remove_item();  // This also takes off the item from whoever wears it.
                return inv;
            }
        }

        item_location split_stack( const int qty ) override {
            if( !ensure_who_unpacked() ) {
                return item_location();
            }
            on_contents_changed();
            item obj = target()->split( qty );
            if( obj.is_null() ) {
                return item_location();
            }
            item &split = who->inventory_state().inv->add_item( std::move( obj ), false, false, false );
            return item_location( *who, &split );
        }

        int obtain_cost( const Character &ch, int qty ) const override {
            if( !target() || !ensure_who_unpacked() ) {
                return 0;
            }

            int mv = 0;
            item *obj = target();
            if( who->is_wielding( *obj ) ) {
                mv = ccb::domains::character::item_handling_cost( *( who ),  *obj, false, 0, qty );
            } else {
                // then we are wearing it
                mv = ccb::domains::character::item_handling_cost( *( who ),  *obj, true,
                        INVENTORY_HANDLING_PENALTY / 2, qty );
                mv += 250;
            }

            if( &ch != who ) {
                // TODO: implement movement cost for transferring item between characters
            }

            return mv;
        }

        void remove_item() override {
            if( !ensure_who_unpacked() ) {
                return;
            }
            on_contents_changed();
            who->remove_item( *what );
        }

        void on_contents_changed() override {
            target()->on_contents_changed();
        }

        bool valid() const override {
            ensure_who_unpacked();
            ensure_unpacked();
            return !!what && !!who;
        }

        units::volume volume_capacity() const override {
            return units::volume::max();
        }

        units::mass weight_capacity() const override {
            return units::mass::max();
        }

        bool check_parent_capacity_recursive() const override {
            return true;
        }
};

class item_location::impl::item_on_vehicle : public item_location::impl
{
    private:
        vehicle_cursor cur;

        static ccb::sim::items::ItemRef make_vehicle_ref( const vehicle_cursor &c,
                const int64_t uid, const bool is_base ) {
            return ccb::sim::items::ItemRef::on_vehicle(
                       c.veh.uid().get_value(),
                       c.veh.part( c.part ).get_base().uid().get_value(),
                       c.part,
                       uid,
                       is_base );
        }

    public:
        item_on_vehicle( const vehicle_cursor &cur, item *which ) :
            impl( make_vehicle_ref( cur, 0, which == & cur.veh.part( cur.part ).base ), which ),
            cur( cur ) {}
        item_on_vehicle( const vehicle_cursor &cur, int idx ) :
            impl( idx, make_vehicle_ref( cur, 0, idx < 0 ) ), cur( cur ) {}
        item_on_vehicle( const vehicle_cursor &cur, int idx, int64_t uid ) :
            impl( idx, make_vehicle_ref( cur, uid, idx < 0 ) ), cur( cur ) {}

        void serialize( JsonOut &js ) const override {
            if( cur.veh.world() == nullptr || cur.veh.world()->active_map_context() == nullptr ) {
                debugmsg( "Could not find world context for item_location on vehicle" );
                item_location::nowhere.serialize( js );
                return;
            }
            map &here = cur.veh.world()->current_map();
            const std::vector<wrapped_vehicle> &vehicles = here.get_vehicles();
            const auto same_veh = [this]( const wrapped_vehicle & wv ) {
                return wv.v == &cur.veh;
            };
            if( std::find_if( vehicles.begin(), vehicles.end(), same_veh ) == vehicles.end() ) {
                debugmsg( "Could not find vehicle for item_location on vehicle" );
                item_location::nowhere.serialize( js );
                return;
            }
            if( !target() ) {
                item_location::nowhere.serialize( js );
                return;
            }
            bool is_base_item = target() == &cur.veh.part( cur.part ).base;
            int idx = -1;
            if( !is_base_item ) {
                idx = find_index( cur, target() );
                if( idx < 0 ) {
                    item_location::nowhere.serialize( js );
                    return;
                }
            }
            js.start_object();
            js.member( "type", "vehicle" );
            js.member( "vehicle_uid", cur.veh.uid().get_value() );
            js.member( "part_uid", cur.veh.part( cur.part ).get_base().uid().get_value() );
            js.member( "position", pos_abs() );
            js.member( "part", cur.part );
            if( !is_base_item ) {
                js.member( "idx", idx );
                if( target()->uid().is_valid() ) {
                    js.member( "uid", target()->uid().get_value() );
                }
            }
            js.end_object();
        }

        item *unpack( int idx ) const override {
            return idx >= 0 ? retrieve_index( cur, idx ) : &cur.veh.part( cur.part ).base;
        }

        item *unpack_by_uid( int64_t uid ) const override {
            item &base = cur.veh.part( cur.part ).base;
            if( uid > 0 && base.uid().is_valid() && base.uid().get_value() == uid ) {
                return &base;
            }
            return retrieve_by_uid( cur, uid );
        }

        type where() const override {
            return type::vehicle;
        }

        tripoint_bub_ms pos_bub( const map &here ) const override {
            return cur.veh.bub_part_pos( here, cur.part );
        }

        tripoint_abs_ms pos_abs() const override {
            return cur.veh.abs_part_pos( cur.part );
        }

        Character *carrier() const override {
            return nullptr;
        }

        ccb::sim::WorldRuntime *world() const override {
            return cur.veh.world();
        }

        const vehicle_cursor *veh_cursor() const override {
            return &cur;
        }

        std::string describe( const Character *ch ) const override {
            const vpart_position part_pos( cur.veh, cur.part );
            std::string res;
            if( const std::optional<std::string> label = part_pos.get_label() ) {
                res = colorize( *label, c_light_blue ) + " ";
            }
            const vehicle_part &vp = cur.veh.part( cur.part );
            if( !vp.removed && !vp.is_fake && !vp.is_broken() &&
                vp.info().has_flag( VPFLAG_CARGO ) ) {
                res += vp.name();
            } else if( const int cargo_idx = part_pos.vehicle().part_with_feature(
                                                 cur.part, VPFLAG_CARGO, true ); cargo_idx >= 0 ) {
                res += cur.veh.part( cargo_idx ).name();
            } else {
                debugmsg( "item in vehicle part without cargo storage" );
            }
            if( ch ) {
                res += " " + direction_suffix( ch->pos_abs(), part_pos.pos_abs() );
            }
            return res;
        }

        item_location obtain( Character &ch, int qty ) override {
            ch.mod_moves( -obtain_cost( ch, qty ) );

            on_contents_changed();
            item obj = target()->split( qty );
            if( !obj.is_null() ) {
                return ch.i_add( obj, should_stack );
            } else {
                item_location inv = ch.i_add( *target(), should_stack, nullptr, target() );
                remove_item();
                return inv;
            }
        }

        item_location split_stack( const int qty ) override {
            on_contents_changed();
            item obj = target()->split( qty );
            if( obj.is_null() ) {
                return item_location();
            }
            vehicle_part &vp = cur.veh.part( cur.part );
            ccb::domains::items::preserve_location( obj,  cur.veh.pos_abs() );
            auto split = vp.items.insert( obj );
            ccb::domains::vehicles::kinematics::invalidate_mass( cur.veh );
            return item_location( cur, &( *split ) );
        }

        int obtain_cost( const Character &ch, int qty ) const override {
            if( !target() ) {
                return 0;
            }

            const ccb::sim::WorldRuntime *const w =
                ( ch.world() != nullptr && ch.world()->active_map_context() != nullptr )
                ? ch.world() : cur.veh.world();
            map *here = ( w != nullptr && w->active_map_context() != nullptr )
                        ? &w->current_map()
                        : nullptr;
            item *obj = target();
            int mv = ccb::domains::character::item_handling_cost( ch,  *obj, true, VEHICLE_HANDLING_PENALTY,
                     qty );
            if( here != nullptr ) {
                mv += 100 * rl_dist( ch.pos_bub( *here ), cur.veh.bub_part_pos( *here, cur.part ) );
            } else {
                mv += 100 * rl_dist( ch.pos_abs(), cur.veh.abs_part_pos( cur.part ) );
            }

            // TODO: handle unpacking costs

            return mv;
        }

        void remove_item() override {
            on_contents_changed();
            vehicle_part &vp = cur.veh.part( cur.part );
            item &base = vp.base;
            if( &base == target() ) {
                ccb::domains::vehicles::topology::remove_part( cur.veh,  vp ); // vehicle_part::base
            } else {
                cur.remove_item( *target() ); // item within CARGO
            }
        }

        void on_contents_changed() override {
            target()->on_contents_changed();
            ccb::domains::vehicles::kinematics::invalidate_mass( cur.veh );
        }

        void make_active( item_location &head ) override {
            cur.veh.make_active( head );
        }

        units::volume volume_capacity() const override {
            return vpart_reference( cur.veh, cur.part ).items().free_volume();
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

void item_location::impl::assign_on_person( item_location &dst, const character_id &who_id,
        int idx, int64_t uid, ccb::sim::WorldRuntime *world )
{
    dst.ptr = std::make_shared<item_on_person>( who_id, idx, uid, world );
}

void item_location::impl::assign_on_vehicle( item_location &dst, const vehicle_cursor &vc,
        int idx, int64_t uid )
{
    dst.ptr = std::make_shared<item_on_vehicle>( vc, idx, uid );
}

item_location::item_location( const map_cursor &mc, item *which )
    : ptr( new impl::item_on_map( mc, which ) ) {}

item_location::item_location( Character &ch, item *which )
    : ptr( new impl::item_on_person( ch, which ) ) {}

item_location::item_location( const vehicle_cursor &vc, item *which )
    : ptr( new impl::item_on_vehicle( vc, which ) ) {}

item_location item_location::from_vehicle_part( const vehicle_cursor &vc )
{
    item_location result;
    result.ptr.reset( new impl::item_on_vehicle( vc, -1 ) );
    return result;
}
