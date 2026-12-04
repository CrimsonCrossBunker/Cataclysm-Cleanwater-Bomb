#include "item_location.h"

#include <veh_type.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <variant>
#include <vector>

#include "cached_options.h"
#include "character.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "crafting.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "enums.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "inventory.h"
#include "item.h"
#include "item_pocket.h"
#include "item_uid.h"
#include "vehicle_uid.h"
#include "item_wakeup.h"
#include "itype.h"
#include "json.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "map_simulation_regions.h"
#include "mp_world_session.h"
#include "npc.h"
#include "pimpl.h"
#include "point.h"
#include "ret_val.h"
#include "safe_reference.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "talker.h"
#include "talker_item.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"

// Legacy: positional index lookup, used only for serializing idx (kept for old-save compat
// from before #85905) and vehicle base items. Once legacy save support is dropped, this can
// be removed for map/person/container paths. Vehicle base items still need idx=-1 as a sentinel.
template <typename T>
static int find_index( const T &sel, const item *obj )
{
    int idx = -1;
    bool found = false;
    sel.visit_items( [&idx, &obj, &found]( const item * e, item * ) {
        idx++;
        if( e == obj ) {
            found = true;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return found ? idx : -1;
}

// Legacy: positional index retrieval, counterpart to find_index. Same deprecation applies (#85905).
template <typename T>
static item *retrieve_index( const T &sel, int idx )
{
    item *obj = nullptr;
    sel.visit_items( [&idx, &obj]( const item * e, item * ) {
        if( idx-- == 0 ) {
            obj = const_cast<item *>( e );
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return obj;
}

template <typename T>
static item *retrieve_by_uid( const T &sel, int64_t uid )
{
    item *obj = nullptr;
    sel.visit_items( [&uid, &obj]( const item * e, item * ) {
        if( e->uid().get_value() == uid ) {
            obj = const_cast<item *>( e );
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return obj;
}

class item_location::impl
{
    public:
        class item_in_container;
        class item_on_map;
        class item_on_person;
        class item_on_vehicle;
        class nowhere;

        impl() = default;
        impl( ccb::sim::items::ItemRef ref, item *i ) :
            what( i ? i->get_safe_reference() : safe_reference<item>() ),
            ref_( std::move( ref ) ) {
            if( i && i->uid().is_valid() ) {
                ref_.item_uid = i->uid().get_value();
            }
        }
        impl( int idx, ccb::sim::items::ItemRef ref ) :
            idx( idx ), ref_( std::move( ref ) ), needs_unpacking( true ) {}

        virtual ~impl() = default;

        virtual type where() const = 0;
        virtual ccb::sim::items::ItemRef to_ref() const {
            ccb::sim::items::ItemRef result = ref_;
            if( const item *t = what.get() ) {
                if( t->uid().is_valid() ) {
                    result.item_uid = t->uid().get_value();
                }
            }
            return result;
        }
        virtual type where_recursive() const {
            return where();
        }
        virtual item_location parent_item() const {
            return item_location();
        }
        virtual item_pocket *parent_pocket() const {
            return nullptr;
        }
        virtual tripoint_bub_ms pos_bub( const map &here ) const = 0;
        virtual tripoint_abs_ms pos_abs() const = 0;
        virtual Character *carrier() const = 0;
        virtual ccb::sim::WorldRuntime *world() const = 0;
        virtual const vehicle_cursor *veh_cursor() const {
            return nullptr;
        };
        virtual std::string describe( const Character * ) const = 0;
        virtual item_location obtain( Character &, int ) = 0;
        virtual item_location split_stack( int ) = 0;
        virtual units::volume volume_capacity() const = 0;
        virtual units::mass weight_capacity() const = 0;
        virtual bool check_parent_capacity_recursive() const = 0;
        virtual int obtain_cost( const Character &, int ) const = 0;
        virtual void remove_item() = 0;
        virtual void on_contents_changed() = 0;
        virtual void make_active( item_location & ) {}
        virtual void serialize( JsonOut &js ) const = 0;
        // Legacy: idx-based item lookup for old-save compat and vehicle base items (#85905)
        virtual item *unpack( int ) const = 0;
        virtual item *unpack_by_uid( int64_t ) const {
            return nullptr;
        }

        item *target() const {
            ensure_unpacked();
            return what.get();
        }

        virtual bool valid() const {
            ensure_unpacked();
            return !!what;
        }

    private:
        void ensure_unpacked() const {
            if( needs_unpacking ) {
                item *i = nullptr;
                if( ref_.item_uid > 0 ) {
                    i = unpack_by_uid( ref_.item_uid );
                }
                if( !i && ref_.item_uid <= 0 ) {
                    // Legacy save or vehicle base item (no valid uid): use index
                    i = unpack( idx );
                }
                if( i ) {
                    what = i->get_safe_reference();
                    if( i->uid().is_valid() ) {
                        ref_.item_uid = i->uid().get_value();
                    }
                } else {
                    debugmsg( "item_location lost its target item during a save/load cycle" );
                }
                needs_unpacking = false;
            }
        }
        mutable safe_reference<item> what;
        mutable int idx = -1; // legacy, see #85905
        mutable ccb::sim::items::ItemRef ref_;
        mutable bool needs_unpacking = false;

    public:
        //Flag that controls whether functions like obtain() should stack the obtained item
        //with similar existing items in the inventory or create a new stack for the item
        bool should_stack = true;
};

class item_location::impl::nowhere : public item_location::impl
{
    public:
        type where() const override {
            return type::invalid;
        }

        tripoint_bub_ms pos_bub( const map & ) const override {
            debugmsg( "invalid use of nowhere item_location" );
            return tripoint_bub_ms::min;
        }

        tripoint_abs_ms pos_abs() const override {
            debugmsg( "invalid use of nowhere item_location" );
            return tripoint_abs_ms::min;
        }

        Character *carrier() const override {
            return nullptr;
        }

        ccb::sim::WorldRuntime *world() const override {
            return nullptr;
        }

        std::string describe( const Character * ) const override {
            debugmsg( "invalid use of nowhere item_location" );
            return "";
        }

        item_location obtain( Character &, int ) override {
            debugmsg( "invalid use of nowhere item_location" );
            return item_location();
        }

        item_location split_stack( int ) override {
            debugmsg( "invalid use of nowhere item_location" );
            return item_location();
        }

        int obtain_cost( const Character &, int ) const override {
            debugmsg( "invalid use of nowhere item_location" );
            return 0;
        }

        void remove_item() override {
            debugmsg( "invalid use of nowhere item_location" );
        }

        void on_contents_changed() override {
            debugmsg( "invalid use of nowhere item_location" );
        }

        item *unpack( int ) const override {
            return nullptr;
        }

        void serialize( JsonOut &js ) const override {
            js.start_object();
            js.member( "type", "null" );
            js.end_object();
        }

        units::volume volume_capacity() const override {
            return units::volume();
        }

        units::mass weight_capacity() const override {
            return units::mass();
        }

        bool check_parent_capacity_recursive() const override {
            return false;
        }
};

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
            if( !target() ) {
                item_location::nowhere.serialize( js );
                return;
            }
            int idx = find_index( cur, target() );
            if( idx < 0 ) {
                item_location::nowhere.serialize( js );
                return;
            }
            js.start_object();
            js.member( "type", "map" );
            js.member( "position", pos_abs() );
            js.member( "idx", idx );
            if( target()->uid().is_valid() ) {
                js.member( "uid", target()->uid().get_value() );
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
            map &here = ( w != nullptr && w->active_map_context() != nullptr )
                        ? w->current_map()
                        // STEP3-LEGACY-WRAPPER (LF-ONLY)
                        : g->runtime().current_map();
            std::string res = here.name( cur.pos_bub() );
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
            map &here = ( cur.world() != nullptr && cur.world()->active_map_context() != nullptr )
                        ? cur.world()->current_map()
                        // STEP3-LEGACY-WRAPPER (LF-ONLY)
                        : g->runtime().current_map();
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
            map &here = ( cur.world() != nullptr && cur.world()->active_map_context() != nullptr )
                        ? cur.world()->current_map()
                        // STEP3-LEGACY-WRAPPER (LF-ONLY)
                        : g->runtime().current_map();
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
                    // STEP3-LEGACY-WRAPPER (LF-ONLY)
                } else if( g != nullptr ) {
                    who = g->critter_by_id<Character>( who_id );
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
            if( &ccb::domains::character::i_at( ch,  ccb::domains::character::get_item_position( ch,  target() ) ) == target() ) {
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
                mv = ccb::domains::character::item_handling_cost( *(who),  *obj, false, 0, qty );
            } else {
                // then we are wearing it
                mv = ccb::domains::character::item_handling_cost( *(who),  *obj, true, INVENTORY_HANDLING_PENALTY / 2, qty );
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
            impl( make_vehicle_ref( cur, 0, which == &cur.veh.part( cur.part ).base ), which ),
            cur( cur ) {}
        item_on_vehicle( const vehicle_cursor &cur, int idx ) :
            impl( idx, make_vehicle_ref( cur, 0, idx < 0 ) ), cur( cur ) {}
        item_on_vehicle( const vehicle_cursor &cur, int idx, int64_t uid ) :
            impl( idx, make_vehicle_ref( cur, uid, idx < 0 ) ), cur( cur ) {}

        void serialize( JsonOut &js ) const override {
            map &here = ( cur.veh.world() != nullptr &&
                          cur.veh.world()->active_map_context() != nullptr )
                        ? cur.veh.world()->current_map()
                        // STEP3-LEGACY-WRAPPER (LF-ONLY)
                        : g->runtime().current_map();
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
            if( const std::optional<vpart_reference> cargo_part = part_pos.cargo() ) {
                res += cargo_part->part().name();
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
            map &here = ( w != nullptr && w->active_map_context() != nullptr )
                        ? w->current_map()
                        // STEP3-LEGACY-WRAPPER (LF-ONLY)
                        : g->runtime().current_map();
            item *obj = target();
            int mv = ccb::domains::character::item_handling_cost( ch,  *obj, true, VEHICLE_HANDLING_PENALTY, qty );
            mv += 100 * rl_dist( ch.pos_bub( here ), cur.veh.bub_part_pos( here, cur.part ) );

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

class item_location::impl::item_in_container : public item_location::impl
{
    private:
        item_location container;
        mutable item_pocket *container_pkt = nullptr; // NOLINT(cata-serialize)

        // Legacy: positional index for old-save compat (#85905). UID is now preferred.
        int calc_index() const {
            if( !container ) {
                return -1;
            }
            int idx = 0;
            for( const item *it : ccb::domains::items::all_items_container_top( *(container) ) ) {
                if( target() == it ) {
                    return idx;
                }
                idx++;
            }
            return -1;
        }
    public:
        item_location parent_item() const override {
            return container;
        }

        item_pocket *parent_pocket() const override {
            if( container_pkt == nullptr ) {
                std::vector<item_pocket *> const pkts = ccb::domains::items::get_standard_pockets( *(parent_item()) );
                if( pkts.size() == 1 ) {
                    container_pkt = pkts.front();
                } else {
                    container_pkt = ccb::domains::items::contained_where( *(parent_item()),  *target() );
                }
            }
            return container_pkt;
        }

        item_in_container( const item_location &container, item *which ) :
            impl( ccb::sim::items::ItemRef::in_container( container.to_ref().item_uid, 0 ), which ),
            container( container ) {}
        item_in_container( const item_location &container, int idx, int64_t uid ) :
            impl( idx, ccb::sim::items::ItemRef::in_container( container.to_ref().item_uid, uid ) ),
            container( container ) {}

        ccb::sim::items::ItemRef to_ref() const override {
            ccb::sim::items::ItemRef result = item_location::impl::to_ref();
            if( auto *co = std::get_if<ccb::sim::items::ContainerOwner>( &result.owner ) ) {
                if( co->parent_item_uid <= 0 ) {
                    co->parent_item_uid = container.to_ref().item_uid;
                }
            }
            return result;
        }

        void serialize( JsonOut &js ) const override {
            if( !target() ) {
                item_location::nowhere.serialize( js );
                return;
            }
            int idx = calc_index();
            if( idx < 0 ) {
                item_location::nowhere.serialize( js );
                return;
            }
            js.start_object();
            js.member( "idx", idx );
            js.member( "type", "in_container" );
            js.member( "parent", container );
            if( target()->uid().is_valid() ) {
                js.member( "uid", target()->uid().get_value() );
            }
            js.end_object();
        }

        item *unpack( int idx ) const override {
            if( !container ) {
                return nullptr;
            }
            std::list<const item *> all_items = ccb::domains::items::all_items_container_top( *(container) );
            if( idx < 0 || static_cast<size_t>( idx ) >= all_items.size() ) {
                return nullptr;
            }
            auto iter = all_items.begin();
            std::advance( iter, idx );
            if( iter != all_items.end() ) {
                return const_cast<item *>( *iter );
            }
            return nullptr;
        }

        item *unpack_by_uid( int64_t uid ) const override {
            if( !container || uid <= 0 ) {
                return nullptr;
            }
            for( const item *it : ccb::domains::items::all_items_container_top( *(container) ) ) {
                if( it->uid().get_value() == uid ) {
                    return const_cast<item *>( it );
                }
            }
            return nullptr;
        }

        Character *carrier() const override {
            return container.carrier();
        }

        ccb::sim::WorldRuntime *world() const override {
            return container.world();
        }

        std::string describe( const Character * ) const override {
            if( !target() ) {
                return std::string();
            }
            return string_format( _( "inside %s" ), container->tname() );
        }

        type where() const override {
            return type::container;
        }

        type where_recursive() const override {
            return container.where_recursive();
        }

        tripoint_bub_ms pos_bub( const map &here ) const override {
            return container.pos_bub( here );
        }

        tripoint_abs_ms pos_abs() const override {
            return container.pos_abs();
        }

        void remove_item() override {
            container->remove_item( *target() );
            container->on_contents_changed();
        }

        void on_contents_changed() override {
            target()->on_contents_changed();
            container->on_contents_changed();
        }

        item_location obtain( Character &ch, const int qty ) override {
            ch.mod_moves( -obtain_cost( ch, qty ) );

            on_contents_changed();
            if( container.held_by( ch ) ) {
                // we don't need to move it in this case, it's in a pocket
                // we just charge the obtain cost and leave it in place. otherwise
                // it's liable to end up back in the same pocket, where shenanigans ensue
                return item_location( container, target() );
            }
            if( target()->made_of( phase_id::LIQUID ) && ccb::domains::items::num_item_stacks( *(container) ) == 1 ) {
                item_location inv =
                    ch.i_add( *container, should_stack, nullptr, &*container, false );
                if( inv == item_location::nowhere ) {
                    DebugLog( D_INFO, DC_ALL )
                            << "failed to add item " << target()->tname()
                            << " to character inventory while obtaining from container";
                    return {};
                }
                container.remove_item();
                return item_location{ inv, &inv->only_item() };
            }

            const item obj = target()->split( qty );
            if( !obj.is_null() ) {
                return ch.i_add( obj, should_stack,/*avoid=*/nullptr, nullptr,/*allow_drop=*/false );
            } else {
                item_location inv = ch.i_add( *target(), should_stack,/*avoid=*/nullptr,
                                              target(), /*allow_drop=*/false );
                if( inv == item_location::nowhere ) {
                    DebugLog( D_INFO, DC_ALL )
                            << "failed to add item " << target()->tname()
                            << " to character inventory while obtaining from container";
                    return {};
                }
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
            item_pocket *pocket = parent_pocket();
            if( pocket == nullptr ) {
                target()->charges += qty;
                return item_location();
            }
            ret_val<item *> result = pocket->insert_item( obj, false, false );
            if( !result.success() ) {
                target()->charges += qty;
                return item_location();
            }
            return item_location( container, result.value() );
        }

        int obtain_cost( const Character &ch, int qty ) const override {
            if( !target() ) {
                return 0;
            }

            const int container_mv = parent_pocket()->moves();
            if( container_mv == 0 ) {
                debugmsg( "ERROR: %s does not contain %s", container->tname(), target()->tname() );
                return 0;
            }

            int primary_cost = ccb::domains::character::item_handling_cost( ch,  *target(), true, container_mv, qty );
            primary_cost = ch.enchantment_cache->modify_value( enchant_vals::mod::OBTAIN_COST_MULTIPLIER,
                           primary_cost );
            int parent_obtain_cost = container.obtain_cost( ch, qty );
            if( container->get_use( "holster" ) ) {
                if( ch.is_worn( *container ) ) {
                    primary_cost = ccb::domains::character::item_retrieve_cost( ch,  *target(), *container, false, container_mv );
                } else {
                    primary_cost = ccb::domains::character::item_retrieve_cost( ch,  *target(), *container );
                }
                // for holsters, we should not include the cost of wielding the holster itself
                parent_obtain_cost = 0;
            } else if( container.where() != item_location::type::container ) {
                // Worn items don't need to be retrieved, just accessed.
                parent_obtain_cost = 0;
            }
            return primary_cost + parent_obtain_cost;
        }

        units::volume volume_capacity() const override {
            return parent_pocket()->remaining_volume();
        }

        units::mass weight_capacity() const override {
            return parent_pocket()->remaining_weight();
        }

        bool check_parent_capacity_recursive() const override {
            return volume_capacity() >= 0_ml && weight_capacity() >= 0_gram &&
                   container.check_parent_capacity_recursive();
        }
};

const item_location item_location::nowhere;

item_location::item_location()
    : ptr( new impl::nowhere() ) {}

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

item_location::item_location( const item_location &container, item *which )
    : ptr( new impl::item_in_container( container, which ) ) {}

bool item_location::operator==( const item_location &rhs ) const
{
    return ptr->target() == rhs.ptr->target();
}

bool item_location::operator!=( const item_location &rhs ) const
{
    return ptr->target() != rhs.ptr->target();
}

item_location::operator bool() const
{
    return ptr->valid();
}

item &item_location::operator*()
{
    return *ptr->target();
}

const item &item_location::operator*() const
{
    return *ptr->target();
}

item *item_location::operator->()
{
    return ptr->target();
}

const item *item_location::operator->() const
{
    return ptr->target();
}

void item_location::serialize( JsonOut &js ) const
{
    ptr->serialize( js );
}

void item_location::deserialize( const JsonObject &obj )
{
    deserialize( obj, obj.world() );
}

void item_location::deserialize( const JsonObject &obj, ccb::sim::WorldRuntime *world )
{
    ccb::sim::WorldRuntime *const resolved_world =
        world != nullptr ? world
        // STEP3-LEGACY-WRAPPER (LF-ONLY)
        : ( obj.world() != nullptr ? obj.world() : ( g != nullptr ? &g->runtime() : nullptr ) );
    if( resolved_world != nullptr && obj.world() == nullptr ) {
        obj.bind_world( resolved_world );
    }
    map &here = ( resolved_world != nullptr && resolved_world->active_map_context() != nullptr )
                // STEP3-LEGACY-WRAPPER (LF-ONLY)
                ? resolved_world->current_map() : g->runtime().current_map();

    std::string type = obj.get_string( "type" );

    int idx = -1;
    int64_t uid = 0;
    tripoint_bub_ms pos_ = tripoint_bub_ms::invalid;
    tripoint_abs_ms position = tripoint_abs_ms::invalid;

    obj.read( "idx", idx );
    obj.read( "uid", uid );
    if( !obj.read( "position", position ) ) {
        // Save compatibility for change made 2025-02-19
        obj.read( "pos", pos_ );
        position = here.get_abs( pos_ );
    }

    if( type == "character" ) {
        character_id who_id;
        if( obj.has_member( "character" ) ) {
            obj.read( "character", who_id );
        } else {
            // This is for migrating saves before npc item locations were supported and all
            // character item locations were assumed to be on player
            who_id = ( resolved_world != nullptr && resolved_world->primary_character() != nullptr )
                     ? resolved_world->player().getID()
                     // STEP3-LEGACY-WRAPPER (LF-ONLY)
                     : g->runtime().player().getID();
        }
        ptr = std::make_shared<impl::item_on_person>( who_id, idx, uid, resolved_world );

    } else if( type == "map" ) {
        ptr = std::make_shared<impl::item_on_map>( map_cursor( resolved_world, position ), idx, uid );

    } else if( type == "vehicle" ) {
        ptr = std::make_shared<impl::nowhere>();
        int64_t vehicle_id = 0;
        int64_t part_id = 0;
        const bool identified = obj.has_member( "vehicle_uid" );
        obj.read( "vehicle_uid", vehicle_id );
        obj.read( "part_uid", part_id );
        vehicle *const veh = identified ? vehicle::find_vehicle_by_uid( here, vehicle_id ) :
                             veh_pointer_or_null( here.veh_at( position ) );
        int part = obj.get_int( "part" );
        if( identified ) {
            part = -1;
            if( veh && part_id > 0 ) {
                for( int candidate = 0; candidate < veh->part_count(); ++candidate ) {
                    if( !veh->part( candidate ).removed &&
                        veh->part( candidate ).get_base().uid().get_value() == part_id ) {
                        part = candidate;
                        break;
                    }
                }
            }
        }
        if( veh && part >= 0 && part < veh->part_count() && !veh->part( part ).removed ) {
            ptr = std::make_shared<impl::item_on_vehicle>( vehicle_cursor( *veh, part ), idx, uid );
        }
    } else if( type == "in_container" ) {
        item_location parent;
        obj.read( "parent", parent );
        // The parent can belong to an NPC which has not yet been registered with the game
        // while its activities are being deserialized.  Resolve both parent and child lazily.
        ptr = std::make_shared<impl::item_in_container>( parent, idx, uid );
    }
}

item_location item_location::parent_item() const
{
    if( where() == type::container ) {
        return ptr->parent_item();
    }
    return item_location::nowhere;
}

item_pocket *item_location::parent_pocket() const
{
    if( where() == type::container ) {
        return ptr->parent_pocket();
    }
    return nullptr;
}

bool item_location::has_parent() const
{
    if( where() == type::container ) {
        return !!ptr->parent_item();
    }
    return false;
}

bool item_location::is_efile() const
{
    return parent_item() && ccb::domains::items::is_estorage( *(parent_item()) );
}

bool item_location::is_invisible_installed_gunmod() const
{
    const item_location current_location = *this;
    if( current_location->is_gunmod() ) {
        item_location parent = parent_item();
        const bool installed = parent && parent->is_gun();
        if( installed && !current_location->type->gunmod->is_visible_when_installed ) {
            return true;
        }
    }
    return false;
}

pocket_constraint item_location::get_pocket_constraints_recursive( const item_pocket *pocket ) const
{
    pocket_constraint ret = pocket_constraint( pocket );

    item_pocket *parent_pocket;
    item_location current_location = *this;

    while( current_location.has_parent() ) {
        parent_pocket = current_location.parent_pocket();
        ret.constrain_by( parent_pocket );

        current_location = current_location.parent_item();
    }

    return ret;
}

/**
 * Return length of the longest nesting chain.
 * For A > B > C, return 2.
 */
static int DFS_nesting( const item *it )
{
    int max_nest = 0;
    for( const item *son : it->all_items_top() ) {
        max_nest = std::max( max_nest, 1 + DFS_nesting( son ) );
    }
    return max_nest;
}

ret_val<void> item_location::parents_can_contain_recursive( item *it ) const
{
    item_pocket *parent_pocket;
    units::mass it_weight = it->weight();
    units::volume it_volume = it->volume();
    units::length it_length = it->length();
    item_location current_location = *this;
    //item_location class cannot return current pocket so use first pocket for innermost container
    //Only used for weight and volume multipliers
    const item_pocket *current_pocket = ccb::domains::items::get_standard_pockets( *(get_item()) ).front();
    const pocket_data *current_pocket_data = current_pocket->get_pocket_data();

    int recursion_depth = DFS_nesting( it );
    //Repeat until top-most container reached
    while( current_location.has_parent() ) {
        ++recursion_depth;
        parent_pocket = current_location.parent_pocket();

        //Ignore volume and length after innermost rigid container
        if( current_pocket->rigid() ) {
            it_volume = 0_ml;
            it_length = 0_mm;
        }

        //Multiply weight and volume multipliers for each container
        it_weight = it_weight * current_pocket_data->weight_multiplier;
        it_volume = it_volume * current_pocket_data->volume_multiplier;
        it_length = it_length * std::cbrt( current_pocket_data->volume_multiplier );

        if( it_weight > parent_pocket->remaining_weight() ) {
            return ret_val<void>::make_failure( _( "item is too heavy for a parent pocket" ) );
        } else if( it_volume > parent_pocket->remaining_volume() ) {
            return ret_val<void>::make_failure( _( "item is too big for a parent pocket" ) );
        } else if( it_length > parent_pocket->get_pocket_data()->max_item_length ) {
            return ret_val<void>::make_failure( _( "item is too long for a parent pocket" ) );
        }

        //Move up one level of containers
        current_pocket = parent_pocket;
        current_pocket_data = current_pocket->get_pocket_data();
        current_location = current_location.parent_item();
    }
    // Deep nesting would lead to stack overflow error on loading
    if( recursion_depth > 10 ) {
        return ret_val<void>::make_failure( _( "containers are nested too deeply" ) );
    }
    return ret_val<void>::make_success();
}

ret_val<int> item_location::max_charges_by_parent_recursive( const item &it ) const
{
    if( !has_parent() ) {
        return ret_val<int>::make_success( item::INFINITE_CHARGES );
    }

    float weight_multiplier = 1.0f;
    float volume_multiplier = 1.0f;
    units::mass max_weight = 1000_kilogram;
    units::volume max_volume = default_tile_volume;
    item_location current_location = *this;
    //item_location class cannot return current pocket so use first pocket for innermost container
    //Only used for weight and volume multipliers
    const item_pocket *current_pocket = ccb::domains::items::get_standard_pockets( *(get_item()) ).front();
    const pocket_data *current_pocket_data = current_pocket->get_pocket_data();

    //Repeat until top-most container reached
    while( current_location.has_parent() ) {
        //Multiply weight and volume multipliers for each container
        weight_multiplier = weight_multiplier * current_pocket_data->weight_multiplier;
        volume_multiplier = volume_multiplier * current_pocket_data->volume_multiplier;
        //Inserting into rigid pockets will not affect parent volume so stop keeping track
        if( current_pocket->rigid() ) {
            volume_multiplier = 0.0f;
        };

        //Weight multiplier of zero means parent containers are no longer affected so stop keeping track
        if( weight_multiplier > 0 ) {
            //Calculate effective remaining weight for current parent
            units::mass temp_weight = weight_capacity() / weight_multiplier;
            //Find the most restrictive weight to determine maximum charges
            max_weight = std::min( max_weight, temp_weight );
        }
        //Volume multiplier of zero means parent containers are no longer affected so stop keeping track
        if( volume_multiplier > 0 ) {
            //Calculate effective remaining volume for current parent
            units::volume temp_volume = volume_capacity() / volume_multiplier;
            //Find the most restrictive volume to determine maximum charges
            max_volume = std::min( max_volume, temp_volume );
        }

        //Move up one level of containers
        current_pocket = current_location.parent_pocket();
        current_pocket_data = current_pocket->get_pocket_data();
        current_location = current_location.parent_item();
    }

    int charges_weight = ccb::domains::items::charges_per_weight( it,  max_weight, true );
    if( charges_weight == 0 ) {
        return ret_val<int>::make_failure( 0, _( "item is too heavy for a parent pocket" ) );
    }
    int charges_volume = ccb::domains::items::charges_per_volume( it,  max_volume, true );
    if( charges_volume == 0 ) {
        return ret_val<int>::make_failure( 0, _( "item is too big for a parent pocket" ) );
    }

    return ret_val<int>::make_success( std::min( charges_weight, charges_volume ) );
}

bool item_location::eventually_contains( item_location loc ) const
{
    while( loc.has_parent() ) {
        if( ( loc = loc.parent_item() ) == *this ) {
            return true;
        }
    }
    return false;
}

void item_location::overflow( map &here )
{
    ccb::domains::items::overflow( *(get_item()),  here, pos_bub( here ), *this );
}

item_location::type item_location::where() const
{
    return ptr->where();
}

ccb::sim::items::ItemRef item_location::to_ref() const
{
    return ptr->to_ref();
}

item_location::type item_location::where_recursive() const
{
    return ptr->where_recursive();
}

tripoint_bub_ms item_location::pos_bub( const map &here ) const
{
    return ptr->pos_bub( here );
}

tripoint_abs_ms item_location::pos_abs() const
{
    return ptr->pos_abs();
}

std::string item_location::describe( const Character *ch ) const
{
    return ptr->describe( ch );
}

item_location item_location::obtain( Character &ch, int qty )
{
    if( !ptr->valid() ) {
        debugmsg( "item location does not point to valid item" );
        return item_location();
    }
    const item_location landed = ptr->obtain( ch, qty );
    // Every backend copies through i_add, which re-uids the whole tree.
    craft_relocated( landed );
    return landed;
}

item_location item_location::split_stack( const int qty )
{
    if( !ptr->valid() ) {
        debugmsg( "item location does not point to valid item" );
        return item_location();
    }
    return ptr->split_stack( qty );
}

int item_location::obtain_cost( const Character &ch, int qty ) const
{
    return ptr->obtain_cost( ch, qty );
}

void item_location::remove_item()
{
    if( !ptr->valid() ) {
        debugmsg( "item location does not point to valid item" );
        return;
    }
    ptr->remove_item();
    ptr = std::make_shared<impl::nowhere>( );
}

void item_location::on_contents_changed()
{
    if( !ptr->valid() ) {
        debugmsg( "item location does not point to valid item" );
        return;
    }
    ptr->on_contents_changed();
}

void item_location::make_active()
{
    if( !ptr->valid() ) {
        debugmsg( "item location does not point to valid item" );
        return;
    }
    switch( where() ) {
        case type::container: {
            parent_item().make_active();
            break;
        }
        case type::map: {
            if( ccb::sim::WorldRuntime *const w = world();
                w != nullptr && w->active_map_context() != nullptr ) {
                ccb::domains::maps::make_active( w->current_map(), *this );
            }
            break;
        }
        case type::vehicle: {
            ptr->make_active( *this );
            break;
        }
        case type::invalid:
        case type::character: {
            // NOOP: characters don't cache active items
            break;
        }
    }
}

item *item_location::get_item()
{
    return ptr->target();
}

const item *item_location::get_item() const
{
    return ptr->target();
}

void item_location::set_should_stack( bool should_stack ) const
{
    ptr->should_stack = should_stack;
}

Character *item_location::carrier() const
{
    return ptr->carrier();
}

ccb::sim::WorldRuntime *item_location::world() const
{
    return ptr->world();
}

const vehicle_cursor *item_location::veh_cursor() const
{
    return ptr->veh_cursor();
}

float item_location::spoil_multiplier() const
{
    float multiplier = 1.0f;
    item_location parent = *this;
    while( parent.has_parent() ) {
        if( item_pocket *const pocket = parent.parent_pocket() ) {
            multiplier *= pocket->spoil_multiplier();
        }
        parent = parent.parent_item();
    }
    if( const vehicle_cursor *const cur = parent.veh_cursor() ) {
        multiplier *= cur->veh.part( cur->part ).info().cargo_spoil_multiplier / 100.0f;
    }
    return multiplier;
}

bool item_location::held_by( Character const &who ) const
{
    return carrier() == &who;
}

units::volume item_location::volume_capacity() const
{
    return ptr->volume_capacity();
}

units::mass item_location::weight_capacity() const
{
    return ptr->weight_capacity();
}

bool item_location::check_parent_capacity_recursive() const
{
    return ptr->check_parent_capacity_recursive();
}

bool item_location::protected_from_liquids() const
{
    // check if inside a watertight which is not an open_container
    if( has_parent() ) {
        item_location parent = parent_item();

        // parent can protect the item against water
        if( ccb::domains::items::is_watertight_container( *(parent) ) && !ccb::domains::items::will_spill( *(parent) ) ) {
            return true;
        }

        // check the parent's parent
        return parent.protected_from_liquids();
    }

    // we recursively checked all containers
    // none are closed watertight containers
    return false;
}

std::unique_ptr<talker> talker::create( item_location &it )
{
    return std::make_unique<talker_item>( &it );
}
std::unique_ptr<const_talker> get_const_talker_for( const item_location &it )
{
    return std::make_unique<talker_item_const>( &it );
}
std::unique_ptr<talker> talker::create( item_location *it )
{
    return std::make_unique<talker_item>( it );
}

bool item_location::can_reload_with( const item_location &ammo, bool now ) const
{
    const item_location reloadable = *this;
    if( reloadable->is_gun() && !reloadable->ammo_default() ) {
        return false;
    } else if( reloadable->is_magazine() ) {
        if( reloadable.has_parent() ) {
            if( reloadable.parent_item()->is_gun() && !reloadable.parent_item()->ammo_default() ) {
                return false;
            }
        }
    }
    return ccb::domains::items::can_reload_with( *(reloadable),  *ammo, now );
}

int item_location::get_quality( const std::string &quality, bool strict_boiling ) const
{
    const item_location tool = *this;
    quality_id qualityid( quality );
    return ccb::domains::items::get_quality_nonrecursive( *(tool),  qualityid, strict_boiling,
            tool.world() != nullptr ? tool.world() : tool->runtime_state().world );
}

void item_location::favorite_settings_menu()
{
    ccb::domains::items::favorite_settings_menu( *(( *this )),  *this );
}

namespace
{

item_location find_uid_on_character( Character *c, int64_t uid )
{
    if( c == nullptr ) {
        return item_location::nowhere;
    }
    item *found = retrieve_by_uid( *c, uid );
    if( found == nullptr ) {
        return item_location::nowhere;
    }
    return item_location( *c, found );
}

item_location find_uid_in_vehicle_hint( map &terrain, const vehicle_hint &vh, int64_t uid )
{
    const optional_vpart_position vp = terrain.veh_at( vh.cargo_square );
    if( !vp ) {
        return item_location::nowhere;
    }
    vehicle &veh = vp->vehicle();
    // Try in order: stored part_index (if in range), then
    // mount_offset lookup, then the cargo-square part.
    std::vector<int> candidates;
    if( vh.part_index >= 0 && vh.part_index < veh.part_count() ) {
        candidates.push_back( vh.part_index );
    }
    const std::vector<int> at_mount = veh.parts_at_relative(
                                          tripoint_rel_ms( vh.mount_offset, vp->mount_pos3().z() ),
                                          true, false );
    for( int p : at_mount ) {
        if( p != vh.part_index ) {
            candidates.push_back( p );
        }
    }
    const int square_part = static_cast<int>( vp->part_index() );
    if( std::find( candidates.begin(), candidates.end(), square_part ) == candidates.end() ) {
        candidates.push_back( square_part );
    }
    for( int part : candidates ) {
        if( part < 0 || part >= veh.part_count() ) {
            continue;
        }
        vehicle_cursor vc( veh, part );
        item *found = retrieve_by_uid( vc, uid );
        if( found != nullptr ) {
            return item_location( vc, found );
        }
    }
    return item_location::nowhere;
}

item_location scan_map_view_for_uid( map &here, map &terrain,
                                     const map_simulation_regions *regions, int64_t uid )
{
    std::optional<swap_map> context;
    if( &terrain != &here ) {
        context.emplace( terrain );
    }
    for( const wrapped_vehicle &wv : terrain.get_vehicles() ) {
        if( wv.v == nullptr ||
            ( regions && !regions->owns( terrain, wv.v->sm_pos ) ) ) {
            continue;
        }
        for( const vpart_reference &vpr : wv.v->get_all_parts() ) {
            vehicle_cursor vc( *wv.v, vpr.part_index() );
            item *found = retrieve_by_uid( vc, uid );
            if( found != nullptr ) {
                return item_location( vc, found );
            }
        }
    }
    for( const tripoint_bub_ms &p : terrain.points_on_zlevel() ) {
        if( ( regions && !regions->owns( terrain, project_to<coords::sm>( terrain.get_abs( p ) ) ) ) ||
            !terrain.has_items( p ) ) {
            continue;
        }
        map_cursor mc( terrain, terrain.get_abs( p ) );
        item *found = retrieve_by_uid( mc, uid );
        if( found != nullptr ) {
            return item_location( mc, found );
        }
    }
    return item_location::nowhere;
}

} // namespace

// Hint-driven uid resolution with bounded fallback.  No world-wide scan.
// Returns invalid for items in monster stomachs, portals, or off-bubble.
item_location find_item_by_uid( int64_t uid, const item_locator_hint &hint )
{
    // STEP3-LEGACY-WRAPPER (LF-ONLY)
    return find_item_by_uid( g != nullptr ? &g->runtime() : nullptr, uid, hint );
}

item_location find_item_by_uid( const ccb::sim::WorldRuntime *world, int64_t uid,
                                const item_locator_hint &hint )
{
    if( uid <= 0 || world == nullptr || world->active_map_context() == nullptr ||
        world->primary_map() == nullptr || world->primary_character() == nullptr ||
        world->multiplayer_session() == nullptr || world->creatures() == nullptr ) {
        return item_location::nowhere;
    }

    map &here = world->current_map();
    const auto &session = *world->multiplayer_session();
    map &primary = here.world() ? here.bubble_map() : *world->primary_map();
    const bool regional = session.has_regions();
    const auto map_at = [&]( const tripoint_abs_ms & position ) -> map & {
        return regional ? session.map_for( primary, project_to<coords::sm>( position ) ) : here;
    };

    // Off-bubble would wrap a pointer into a temporary tinymap; gate to
    // in-bounds.  Owners must call rebuild_for_item once back in range.
    auto try_map_at = [world, uid, &map_at, &here]( const tripoint_abs_ms & abs ) -> item_location {
        map &terrain = map_at( abs );
        if( !terrain.has_loaded_submap( terrain.get_bub( abs ) ) ) {
            return item_location::nowhere;
        }
        std::optional<swap_map> context;
        if( &terrain != &here ) {
            context.emplace( terrain );
        }
        map_cursor mc( world, abs );
        item *found = retrieve_by_uid( mc, uid );
        if( found == nullptr ) {
            return item_location::nowhere;
        }
        return item_location( mc, found );
    };

    switch( hint.where ) {
        case item_locator_hint::place::character: {
            const character_id *cid = std::get_if<character_id>( &hint.location );
            if( cid != nullptr && cid->is_valid() ) {
                Character &u = world->player();
                if( u.getID() == *cid ) {
                    if( item_location loc = find_uid_on_character( &u, uid ) ) {
                        return loc;
                    }
                }
                if( npc *n = world->creatures()->find_npc( *cid ) ) {
                    if( item_location loc = find_uid_on_character( n, uid ) ) {
                        return loc;
                    }
                }
            }
            break;
        }
        case item_locator_hint::place::map: {
            const tripoint_abs_ms *p = std::get_if<tripoint_abs_ms>( &hint.location );
            if( p != nullptr ) {
                if( item_location loc = try_map_at( *p ) ) {
                    return loc;
                }
            }
            break;
        }
        case item_locator_hint::place::vehicle: {
            const vehicle_hint *vh = std::get_if<vehicle_hint>( &hint.location );
            if( vh != nullptr ) {
                if( item_location loc = find_uid_in_vehicle_hint( map_at( vh->cargo_square ), *vh, uid ) ) {
                    return loc;
                }
            }
            break;
        }
        case item_locator_hint::place::unknown:
            break;
    }

    // Bounded fallback: avatar + nearby NPCs + loaded vehicles + map tiles.
    // No world-wide scan.
    if( item_location loc = find_uid_on_character( &world->player(), uid ) ) {
        return loc;
    }
    for( npc &n : world->creatures()->all_npcs() ) {
        if( item_location l2 = find_uid_on_character( &n, uid ) ) {
            return l2;
        }
    }
    if( !regional ) {
        return scan_map_view_for_uid( here, here, nullptr, uid );
    }
    const map_simulation_regions regions = session.simulation_regions( primary );
    for( map &terrain : session.active_maps( primary ) ) {
        if( item_location result = scan_map_view_for_uid( here, terrain, &regions, uid ) ) {
            return result;
        }
    }

    return item_location::nowhere;
}
