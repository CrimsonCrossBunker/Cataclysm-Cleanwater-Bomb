#include "legacy_frontends/menus/inventory_ui.h"

#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "item.h"
#include "domains/items/item_category.h"
#include "domains/items/item_location.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/output.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace
{
const itype_id itype_water_faucet( "water_faucet" );
const quality_id qual_HOSE( "HOSE" );
} // namespace

void inventory_selector::add_vehicle_items( const tripoint_bub_ms &target, bool add_efiles,
        std::set<std::pair<const vehicle *, int>> *seen_parts )
{
    map &here = get_map();
    const optional_vpart_position target_vp = here.veh_at( target );
    if( !target_vp || target_vp->vehicle().is_tile_cargo_locked_from( here, target, &u ) ) {
        return;
    }
    for( const vpart_reference &ovp : target_vp.cargo_parts( true, true ) ) {
        if( seen_parts &&
            !seen_parts->emplace( &ovp.vehicle(), static_cast<int>( ovp.part_index() ) ).second ) {
            continue;
        }
        vehicle_part &vp = ovp.part();
        vehicle_stack items = ovp.items();
        const std::string name = to_upper_case( remove_color_tags( vp.name() ) );
        const item_category vehicle_cat( name, no_translation( name ), translation(), 200 );
        const vehicle_cursor cursor( ovp.vehicle(), ovp.part_index() );
        _add_map_items( target, vehicle_cat, items, [&cursor]( item & it ) {
            return item_location( cursor, &it );
        }, add_efiles );
    }
}

void inventory_selector::add_vehicle_tank_items()
{
    map &here = get_map();
    const tripoint_bub_ms origin = u.pos_bub();
    const optional_vpart_position current_vp = here.veh_at( origin );
    vehicle *const current_vehicle = current_vp ? &current_vp->vehicle() : nullptr;

    const auto add_tank = [this]( vehicle & veh, int part_index ) {
        item_location base_loc = veh.part_base( part_index );
        add_entry( map_column, std::vector<item_location>( 1, item_location( base_loc,
                   &base_loc->only_item() ) ) );
    };

    if( current_vehicle ) {
        const bool has_hose = u.crafting_inventory().has_quality( qual_HOSE );
        bool has_faucet = false;
        if( !has_hose ) {
            for( const tripoint_bub_ms &pos : closest_points_first( origin, 1 ) ) {
                const optional_vpart_position vp = here.veh_at( pos );
                if( vp && &vp->vehicle() == current_vehicle &&
                    vp.part_with_tool( here, itype_water_faucet ) ) {
                    has_faucet = true;
                    break;
                }
            }
        }
        if( has_hose || has_faucet ) {
            for( const vpart_reference &vpr : current_vehicle->get_all_parts() ) {
                if( vpr.part().contains_liquid() ) {
                    add_tank( *current_vehicle, vpr.part_index() );
                }
            }
        }
    }

    std::vector<std::pair<vehicle *, int>> nearby_tanks;
    std::unordered_set<vehicle *> vehicles_with_faucet;
    for( const tripoint_bub_ms &pos : closest_points_first( origin, pickup_range ) ) {
        if( pos != origin &&
            !here.clear_path( origin, pos, rl_dist( origin, pos ), 1, 100 ) ) {
            continue;
        }
        const optional_vpart_position vp = here.veh_at( pos );
        if( !vp || &vp->vehicle() == current_vehicle ) {
            continue;
        }
        vehicle &veh = vp->vehicle();
        if( vp.part_with_tool( here, itype_water_faucet ) ) {
            vehicles_with_faucet.insert( &veh );
        }
        for( const int part_index : veh.parts_at_relative( vp->mount_pos3(), false ) ) {
            if( veh.part( part_index ).contains_liquid() ) {
                nearby_tanks.emplace_back( &veh, part_index );
            }
        }
    }

    for( const auto &[veh, part_index] : nearby_tanks ) {
        if( vehicles_with_faucet.count( veh ) != 0 ) {
            add_tank( *veh, part_index );
        }
    }
}

void inventory_selector::add_nearby_items( int radius, bool add_efiles )
{
    if( radius < 0 ) {
        return;
    }
    map &here = get_map();
    std::set<std::pair<const vehicle *, int>> seen_parts;
    for( const tripoint_bub_ms &pos : closest_points_first( u.pos_bub(), radius ) ) {
        if( u.pos_bub() != pos &&
            !here.clear_path( u.pos_bub(), pos, rl_dist( u.pos_bub(), pos ), 1, 100 ) ) {
            continue;
        }
        add_map_items( pos, add_efiles );
        add_vehicle_items( pos, add_efiles, &seen_parts );
    }
}
