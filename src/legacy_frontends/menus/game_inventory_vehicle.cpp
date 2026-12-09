#include "legacy_frontends/menus/game_inventory_internal.h"
#include "domains/items/game_inventory.h"

#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/character_actions.h"
#include "domains/items/flag.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_sub_internal.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/items/pickup.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "item.h"

namespace ccb::legacy_frontends::menus::game_inv_detail
{

pickup_inventory_preset::pickup_inventory_preset( const Character &you,
        bool skip_wield_check, bool ignore_liquidcont ) :
    you( you ), skip_wield_check( skip_wield_check ), ignore_liquidcont( ignore_liquidcont )
{
    save_state = &pickup_sel_default_state;
    _pk_type = { pocket_type::LAST };
}

std::string pickup_inventory_preset::get_denial( const item_location &loc ) const
{
    if( you.has_item( *loc ) ) {
        return std::string();
    }
    if( loc->made_of_from_type( phase_id::GAS ) ) {
        return _( "Can't pick up gasses." );
    }
    if( loc->made_of_from_type( phase_id::LIQUID ) &&
        !ccb::domains::items::is_frozen_liquid( *loc ) ) {
        if( loc.has_parent() ) {
            return _( "Can't pick up liquids." );
        }
        return _( "Can't pick up spilt liquids." );
    }
    if( ccb::domains::items::is_frozen_liquid( *loc ) ) {
        ret_val<crush_tool_type> can_crush =
            ccb::domains::character::can_crush_frozen_liquid( you, loc );
        if( ccb::domains::character::can_pickVolume_partial(
                you, *loc, false, nullptr, false, true ) ) {
            if( loc->has_flag( flag_SHREDDED ) ) { // NOLINT(bugprone-branch-clone)
                return std::string();
            }
            if( !can_crush.success() ) {
                return can_crush.str();
            }
            return std::string();
        }
        item item_copy( *loc );
        item_copy.charges = 1;
        item_copy.set_flag( flag_SHREDDED );
        std::pair<item_location, item_pocket *> pocke =
            ccb::domains::character::best_pocket(
                const_cast<Character &>( you ), item_copy, nullptr, false );
        item_pocket *ip = pocke.second;
        if( ip == nullptr ||
            !ip->can_contain( item_copy ).success() ||
            ( !ip->empty() &&
              ( !ccb::domains::items::can_combine( ip->front(), item_copy ) ||
                item_copy.typeId() != ip->front().typeId() ) ) ) {
            return _( "Does not have any pocket for frozen liquids!" );
        }
        return std::string();
    }
    if( !ccb::domains::character::can_pickVolume_partial(
            you, *loc, false, nullptr, false, true ) &&
        ( skip_wield_check || you.has_wield_conflicts( *loc ) ) ) {
        return _( "Does not fit in any pocket!" );
    }
    if( !ccb::domains::character::can_pickWeight_partial( you, *loc, false ) ) {
        return _( "Too heavy to pick up!" );
    }
    return std::string();
}

bool pickup_inventory_preset::is_shown( const item_location &loc ) const
{
    if( ignore_liquidcont && loc.where() == item_location::type::map &&
        !loc->made_of( phase_id::SOLID ) ) {
        map &here = get_map();
        if( here.has_flag( ter_furn_flag::TFLAG_LIQUIDCONT, loc.pos_bub( here ) ) ) {
            return false;
        }
    }
    return !( loc.has_parent() && ccb::domains::items::is_ammo_belt( *loc.parent_item() ) );
}

} // namespace ccb::legacy_frontends::menus::game_inv_detail

drop_locations game_menus::inv::pickup( const std::set<tripoint_bub_ms> &targets )
{
    return pickup( targets, {} );
}

drop_locations game_menus::inv::pickup( const std::set<tripoint_bub_ms> &targets,
                                        const std::vector<drop_location> &selection )
{
    Pickup::pick_info pickup_info = Pickup::pick_info();
    return pickup( targets, selection, pickup_info );
}

drop_locations game_menus::inv::pickup( const std::set<tripoint_bub_ms> &targets,
                                        const std::vector<drop_location> &selection,
                                        Pickup::pick_info &info )
{
    using ccb::legacy_frontends::menus::game_inv_detail::pickup_inventory_preset;
    avatar &you = get_avatar();
    pickup_inventory_preset preset( you, /*skip_wield_check=*/true, /*ignore_liquidcont=*/true );
    preset.save_state = &pickup_ui_default_state;

    pickup_selector pick_s( you, preset, _( "ITEMS TO PICK UP" ), targets );

    // Add items from the selected tile, or from current and all surrounding tiles
    if( !targets.empty() ) {
        std::set<std::pair<const vehicle *, int>> seen_parts;
        for( tripoint_bub_ms target : targets ) {
            pick_s.add_vehicle_items( target, false, &seen_parts );
            pick_s.add_map_items( target );
        }
    } else {
        pick_s.add_nearby_items();
    }
    pick_s.set_title( _( "Pickup" ) );

    if( pick_s.empty() ) {
        if( !targets.empty() ) {
            add_msg( _( "There is nothing to pick up." ) );
        } else {
            add_msg( _( "There is nothing to pick up nearby." ) );
        }
        return drop_locations();
    }

    if( !selection.empty() ) {
        pick_s.apply_selection( selection );
    }

    if( info.max_volume != -1_ml ) {
        pick_s.overriden_volume = info.max_volume;
    }
    if( info.max_mass != -1_gram ) {
        pick_s.overriden_mass = info.max_mass;
    }

    if( info.highlight ) {
        // Use `highlight_one_of` instead of `highlight` because
        // `highlight` doesn't `prepare_layout`, which causes items
        // to change visual positions after the highlight.
        pick_s.highlight_one_of( { info.highlight } );
    }

    return pick_s.execute();
}
