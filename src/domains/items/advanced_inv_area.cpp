#include "domains/items/advanced_inv_area.h"

#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <utility>

#include "domains/systems/cached_options.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mdarray.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_world_ops.h"

int advanced_inv_area::get_item_count( const Character &player_character ) const
{
    if( id == AIM_INVENTORY ) {
        return player_character.inventory_state().inv->size();
    } else if( id == AIM_WORN ) {
        return player_character.inventory_state().worn.size();
    } else if( id == AIM_ALL ) {
        return 0;
    } else if( id == AIM_DRAGGED ) {
        if( !can_store_in_vehicle() ) {
            return 0;
        }
        int total = 0;
        for( const int part_idx : vstor_parts ) {
            total += veh->get_items( veh->part( part_idx ) ).size();
        }
        return total;
    } else {
        ccb::sim::WorldRuntime *const rt = player_character.world();
        if( rt == nullptr || rt->active_map_context() == nullptr ) {
            return 0;
        }
        map &here = rt->current_map();
        return here.i_at( pos ).size();
    }
}

advanced_inv_area::advanced_inv_area( aim_location id, const point &h, tripoint off,
                                      const std::string &name, const std::string &shortname,
                                      std::string minimapname, std::string actionname,
                                      aim_location relative_location ) :
    id( id ), hscreen( h ),
    off( off ), name( name ), shortname( shortname ),
    vstor( -1 ), volume( 0_ml ),
    weight( 0_gram ), minimapname( std::move( minimapname ) ), actionname( std::move( actionname ) ),
    relative_location( relative_location )
{
}

static void populate_vehicle_cargo( const Character &player_character, const map &here,
                                    const tripoint_bub_ms &pos,
                                    vehicle *&veh, int &vstor, std::vector<int> &vstor_parts )
{
    veh = nullptr;
    vstor = -1;
    vstor_parts.clear();
    const optional_vpart_position target_vp = here.veh_at( pos );
    if( !target_vp ||
        target_vp->vehicle().is_tile_cargo_locked_from( here, pos, &player_character ) ) {
        return;
    }
    const std::vector<vpart_reference> cargo = target_vp.cargo_parts( true, true );
    if( cargo.empty() ) {
        return;
    }
    veh = &cargo.front().vehicle();
    vstor = static_cast<int>( cargo.front().part_index() );
    if( veh->part( vstor ).is_cleaner_on() ) {
        return;
    }
    vstor_parts.reserve( cargo.size() );
    for( const vpart_reference &vpr : cargo ) {
        if( !vpr.part().is_cleaner_on() ) {
            vstor_parts.push_back( static_cast<int>( vpr.part_index() ) );
        }
    }
}

void advanced_inv_area::init( Character &player_character )
{
    pos = player_character.pos_bub() + off;
    veh = nullptr;
    vstor = -1;
    vstor_parts.clear();
    // must update in main function
    volume = 0_ml;
    volume_veh = 0_ml;
    // must update in main function
    weight = 0_gram;
    weight_veh = 0_gram;
    ccb::sim::WorldRuntime *const rt = player_character.world();
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        canputitemsloc = ( id == AIM_INVENTORY || id == AIM_WORN || id == AIM_ALL );
        return;
    }
    map &here = rt->current_map();
    switch( id ) {
        case AIM_INVENTORY:
        case AIM_WORN:
            canputitemsloc = true;
            break;
        case AIM_DRAGGED:
            if( player_character.get_grab_type() != object_type::VEHICLE ) {
                canputitemsloc = false;
                desc[0] = _( "Not dragging any vehicle!" );
                break;
            }
            // offset for dragged vehicles is not statically initialized, so get it
            off = player_character.body_state().grab_point;
            // Reset position because offset changed
            pos = player_character.pos_bub() + off;
            populate_vehicle_cargo( player_character, here, pos, veh, vstor, vstor_parts );
            if( veh != nullptr && vstor >= 0 ) {
                desc[0] = veh->name;
                canputitemsloc = true;
                max_size = max_item_in_square;
            } else {
                canputitemsloc = false;
                desc[0] = _( "No dragged vehicle!" );
            }
            break;
        case AIM_CONTAINER:
            // set container position based on location
            set_container_position( player_character );
            // location always valid, actual check is done in canputitems()
            // and depends on selected item in pane (if it is valid container)
            canputitemsloc = true;
            // write "invalid container" by default, in case it
            // doesn't get overwritten in advanced_inv_pane.add_items_from_area()
            desc[0] = _( "Invalid container!" );
            break;
        case AIM_ALL:
            desc[0] = _( "All 9 squares" );
            canputitemsloc = true;
            break;
        case AIM_SOUTHWEST:
        case AIM_SOUTH:
        case AIM_SOUTHEAST:
        case AIM_WEST:
        case AIM_CENTER:
        case AIM_EAST:
        case AIM_NORTHWEST:
        case AIM_NORTH:
        case AIM_NORTHEAST: {
            populate_vehicle_cargo( player_character, here, pos, veh, vstor, vstor_parts );
            canputitemsloc = can_store_in_vehicle() || here.can_put_items_ter_furn( pos );
            max_size = max_item_in_square;
            if( can_store_in_vehicle() ) {
                const vpart_reference vp( *veh, vstor );
                std::string part_name = vp.info().name();
                desc[1] = vp.get_label().value_or( part_name );
            }
            // get graffiti or terrain name
            desc[0] = ccb::domains::maps::has_graffiti_at( here,  pos ) ?
                      ccb::domains::maps::graffiti_at( here,  pos ) : here.name( pos );
        }
        break;
        default:
            break;
    }

    /* assemble a list of interesting traits of the target square */
    // fields? with a special case for fire
    bool danger_field = false;
    const field &tmpfld = here.field_at( pos );
    for( const auto &fld : tmpfld ) {
        const field_entry &cur = fld.second;
        if( fld.first.obj().has_fire ) {
            flags.append( _( " <color_white_red>FIRE</color>" ) );
        } else {
            if( cur.is_dangerous() ) {
                danger_field = true;
            }
        }
    }
    if( danger_field ) {
        flags.append( _( " DANGER" ) );
    }

    // trap?
    const trap &tr = here.tr_at( pos );
    if( tr.can_see( pos, player_character ) && !tr.is_benign() ) {
        flags.append( _( " TRAP" ) );
    }

    // water?
    if( here.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, pos ) ||
        here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, pos ) ) {
        flags.append( _( " WATER" ) );
    }

    // remove leading space
    if( !flags.empty() && flags[0] == ' ' ) {
        flags.erase( 0, 1 );
    }
}

bool advanced_inv_area::is_same( const advanced_inv_area &other ) const
{
    // All locations (sans the below) are compared by the coordinates,
    // e.g. dragged vehicle (to the south) and AIM_SOUTH are the same.
    if( id != AIM_INVENTORY && other.id != AIM_INVENTORY &&
        id != AIM_WORN && other.id != AIM_WORN &&
        id != AIM_CONTAINER && other.id != AIM_CONTAINER ) {
        //     have a vehicle?...     ...do the cargo index and pos match?...    ...at least pos?
        return veh == other.veh ? pos == other.pos && vstor == other.vstor : pos == other.pos;
    }
    //      ...is the id?
    return id == other.id;
}

bool advanced_inv_area::canputitems( const item_location &container ) const
{
    return id != AIM_CONTAINER ? canputitemsloc : container && container.get_item()->is_container();
}

static tripoint_rel_ms aim_vector( aim_location id )
{
    switch( id ) {
        case AIM_SOUTHWEST:
            return tripoint_rel_ms::south_west;
        case AIM_SOUTH:
            return tripoint_rel_ms::south;
        case AIM_SOUTHEAST:
            return tripoint_rel_ms::south_east;
        case AIM_WEST:
            return tripoint_rel_ms::west;
        case AIM_EAST:
            return tripoint_rel_ms::east;
        case AIM_NORTHWEST:
            return tripoint_rel_ms::north_west;
        case AIM_NORTH:
            return tripoint_rel_ms::north;
        case AIM_NORTHEAST:
            return tripoint_rel_ms::north_east;
        default:
            return tripoint_rel_ms::zero;
    }
}

void advanced_inv_area::set_container_position( Character &player_character )
{
    ccb::sim::WorldRuntime *const rt = player_character.world();
    const int container_loc = rt != nullptr ? rt->activity_ui().adv_inv_container_location : -1;
    // update the offset of the container based on location
    if( container_loc == AIM_DRAGGED ) {
        off = player_character.body_state().grab_point;
    } else {
        off = aim_vector( static_cast<aim_location>( container_loc ) );
    }
    // update the absolute position
    pos = player_character.pos_bub() + off;
    // update vehicle information
    if( rt == nullptr || rt->active_map_context() == nullptr ) {
        veh = nullptr;
        vstor = -1;
        vstor_parts.clear();
        return;
    }
    const map &here = rt->current_map();
    populate_vehicle_cargo( player_character, here, pos, veh, vstor, vstor_parts );
}

aim_location advanced_inv_area::offset_to_location() const
{
    static constexpr cata::mdarray<aim_location, point_rel_ms, 3, 3> loc_array = {
        {AIM_NORTHWEST,     AIM_NORTH,      AIM_NORTHEAST},
        {AIM_WEST,          AIM_CENTER,     AIM_EAST},
        {AIM_SOUTHWEST,     AIM_SOUTH,      AIM_SOUTHEAST}
    };
    return loc_array[off.xy() + point_rel_ms::south_east];
}

bool advanced_inv_area::can_store_in_vehicle() const
{
    // disallow for non-valid vehicle locations
    if( id > AIM_DRAGGED || id < AIM_SOUTHWEST ) {
        return false;
    }
    // Prevent AIM access to activated dishwasher, washing machine, or autoclave.
    if( veh != nullptr && vstor >= 0 ) {
        return !veh->part( vstor ).is_cleaner_on();
    } else {
        return false;
    }
}

vehicle_stack advanced_inv_area::get_vehicle_stack() const
{
    if( !can_store_in_vehicle() ) {
        debugmsg( "advanced_inv_area::get_vehicle_stack when can_store_in_vehicle is false" );
    }
    return veh->get_items( veh->part( vstor ) );
}

static bool try_add_to_existing_stack( advanced_inv_area::itemstack &stacks,
                                       const std::set<int> &indices, item &elem )
{
    for( const int &idx : indices ) {
        for( item *&it : stacks[idx] ) {
            if( ccb::domains::items::display_stacked_with( *it, elem ) ) {
                stacks[idx].push_back( &elem );
                return true;
            }
        }
    }
    return false;
}

template <typename T>
advanced_inv_area::itemstack advanced_inv_area::i_stacked( T items )
{
    //create a new container for our stacked items
    advanced_inv_area::itemstack stacks;
    // used to recall indices we stored `itype_id' item at in itemstack
    std::unordered_map<itype_id, std::set<int>> cache;
    // iterate through and create stacks
    for( item &elem : items ) {
        const itype_id id = elem.typeId();
        auto iter = cache.find( id );
        const bool got_stacked = iter != cache.end() &&
                                 try_add_to_existing_stack( stacks, iter->second, elem );
        if( !got_stacked ) {
            cache[id].insert( stacks.size() );
            stacks.push_back( { &elem } );
        }
    }
    return stacks;
}

// instantiate the template
template
advanced_inv_area::itemstack advanced_inv_area::i_stacked<vehicle_stack>( vehicle_stack items );

template
advanced_inv_area::itemstack advanced_inv_area::i_stacked<map_stack>( map_stack items );
