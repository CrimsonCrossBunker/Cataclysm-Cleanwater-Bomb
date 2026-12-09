#pragma once
#ifndef CATA_SRC_ITEM_LOCATION_SPLIT_INTERNAL_H
#define CATA_SRC_ITEM_LOCATION_SPLIT_INTERNAL_H

#include <cstdint> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <utility> // IWYU pragma: export

#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/systems/safe_reference.h" // IWYU pragma: export
#include "domains/items/visitable.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

class map;

namespace ccb::internal::item_location_split
{

// Legacy: positional index lookup, used only for serializing idx (kept for old-save compat
// from before #85905) and vehicle base items. Once legacy save support is dropped, this can
// be removed for map/person/container paths. Vehicle base items still need idx=-1 as a sentinel.
template <typename T>
inline int find_index( const T &sel, const item *obj )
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
inline item *retrieve_index( const T &sel, int idx )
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
inline item *retrieve_by_uid( const T &sel, int64_t uid )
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

} // namespace ccb::internal::item_location_split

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

        static void assign_nowhere( item_location &dst );
        static void assign_on_map( item_location &dst, const map_cursor &mc, int idx, int64_t uid );
        static void assign_on_person( item_location &dst, const character_id &who_id, int idx,
                                      int64_t uid, ccb::sim::WorldRuntime *world );
        static void assign_on_vehicle( item_location &dst, const vehicle_cursor &vc, int idx,
                                       int64_t uid );
        static void assign_in_container( item_location &dst, const item_location &parent, int idx,
                                         int64_t uid );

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
        }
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

    protected:
        bool get_unresolved_reference( int &saved_index, int64_t &saved_uid ) const {
            if( !needs_unpacking ) {
                return false;
            }
            saved_index = idx;
            saved_uid = ref_.item_uid;
            return true;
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

#endif // CATA_SRC_ITEM_LOCATION_SPLIT_INTERNAL_H
