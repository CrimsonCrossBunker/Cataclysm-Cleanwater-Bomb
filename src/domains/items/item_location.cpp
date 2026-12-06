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

void item_location::impl::assign_nowhere( item_location &dst )
{
    dst.ptr = std::make_shared<nowhere>();
}

const item_location item_location::nowhere;

item_location::item_location()
    : ptr( new impl::nowhere() ) {}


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
        world != nullptr ? world : obj.world();
    if( resolved_world != nullptr && obj.world() == nullptr ) {
        obj.bind_world( resolved_world );
    }
    map *here = ( resolved_world != nullptr && resolved_world->active_map_context() != nullptr )
                ? &resolved_world->current_map() : nullptr;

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
        if( here != nullptr ) {
            position = here->get_abs( pos_ );
        }
    }

    if( type == "character" ) {
        character_id who_id;
        if( obj.has_member( "character" ) ) {
            obj.read( "character", who_id );
        } else {
            // This is for migrating saves before npc item locations were supported and all
            // character item locations were assumed to be on player
            if( resolved_world != nullptr && resolved_world->primary_character() != nullptr ) {
                who_id = resolved_world->player().getID();
            }
        }
        impl::assign_on_person( *this, who_id, idx, uid, resolved_world );

    } else if( type == "map" ) {
        impl::assign_on_map( *this, map_cursor( resolved_world, position ), idx, uid );

    } else if( type == "vehicle" ) {
        impl::assign_nowhere( *this );
        int64_t vehicle_id = 0;
        int64_t part_id = 0;
        const bool identified = obj.has_member( "vehicle_uid" );
        obj.read( "vehicle_uid", vehicle_id );
        obj.read( "part_uid", part_id );
        if( here != nullptr ) {
            vehicle *const veh = identified ? vehicle::find_vehicle_by_uid( *here, vehicle_id ) :
                                 veh_pointer_or_null( here->veh_at( position ) );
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
                impl::assign_on_vehicle( *this, vehicle_cursor( *veh, part ), idx, uid );
            }
        }
    } else if( type == "in_container" ) {
        item_location parent;
        obj.read( "parent", parent );
        // The parent can belong to an NPC which has not yet been registered with the game
        // while its activities are being deserialized.  Resolve both parent and child lazily.
        impl::assign_in_container( *this, parent, idx, uid );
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
