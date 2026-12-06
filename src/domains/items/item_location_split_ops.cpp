#include "domains/items/item_location.h"

#include "domains/vehicles/veh_type.h"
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

#include "domains/systems/cached_options.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/crafting.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/dialogue/talker_item.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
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

#include "domains/items/item_location_split_internal.h"

using ccb::internal::item_location_split::retrieve_by_uid;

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

void item_location::impl::assign_in_container( item_location &dst, const item_location &parent,
        int idx, int64_t uid )
{
    dst.ptr = std::make_shared<item_in_container>( parent, idx, uid );
}

item_location::item_location( const item_location &container, item *which )
    : ptr( new impl::item_in_container( container, which ) ) {}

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
item_location find_item_by_uid( const ccb::sim::WorldRuntime *world, int64_t uid,
                                const item_locator_hint &hint )
{
    if( uid <= 0 || world == nullptr || world->active_map_context() == nullptr ||
        world->primary_map() == nullptr || world->primary_character() == nullptr ||
        world->creatures() == nullptr ) {
        return item_location::nowhere;
    }

    map &here = world->current_map();
    const ccb::sim::session::IMpSessionHooks *const mp_hooks = world->mp_hooks();
    map &primary = here.world() ? here.bubble_map() : *world->primary_map();
    const bool regional = mp_hooks != nullptr && mp_hooks->has_regions( *world );
    const auto map_at = [&]( const tripoint_abs_ms & position ) -> map & {
        if( !regional ) {
            return here;
        }
        const tripoint_abs_sm sm = project_to<coords::sm>( position );
        return mp_hooks->map_for_sm( *world, primary,
                                     ccb::protocol::world_coord{ sm.x(), sm.y(), sm.z() } );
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
    item_location result = item_location::nowhere;
    mp_hooks->with_simulation_regions( *world, primary, [&]( const map_simulation_regions *const regions ) {
        mp_hooks->for_each_active_map( *world, primary, [&]( map &terrain ) {
            if( !result ) {
                result = scan_map_view_for_uid( here, terrain, regions, uid );
            }
        } );
    } );
    if( result ) {
        return result;
    }

    return item_location::nowhere;
}
