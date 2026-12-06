#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_item_handling.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/condition.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_insert.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/level_cache.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/worldgen/north_america.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/map/power_network.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/gameplay_bridge_port.h"
#include "domains/game/sim_world.h"

namespace ccb::domains::game
{

void pickup( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    // Prompt for which adjacent/current tile to pick up items from
    const std::optional<ccb::protocol::world_coord> where_ =
        ccb::sim::prompts::choose_adjacent_highlight_action(
            here, _( "Pick up items where?" ),
            _( "There is nothing to pick up nearby." ),
            ACTION_PICKUP, false );
    if( !where_ ) {
        return;
    }
    // Pick up items only from the selected tile
    const tripoint_bub_ms wp( where_->x, where_->y, where_->z );
    drop_locations picked;
    ccb::sim::prompts::inv_pickup_into( { { wp.x(), wp.y(), wp.z() } }, {}, nullptr, [&picked]( const item_location & loc, const int qty ) { picked.emplace_back( loc, qty ); } );
    sw.u.pick_up( picked );
}

void pickup_all( ccb::sim::WorldRuntime &wr )
{
    // Pick up items from current and all adjacent tiles
    drop_locations picked;
    ccb::sim::prompts::inv_pickup_into( {}, {}, nullptr, [&picked]( const item_location & loc, const int qty ) { picked.emplace_back( loc, qty ); } );
    ccb::internal::game_split::sim_world_ref( wr ).u.pick_up( picked );
}

void pickup( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    // Pick up items only from the selected tile (frontend highlights p during selection).
    drop_locations picked;
    ccb::sim::prompts::inv_pickup_into(
        { { p.x(), p.y(), p.z() } }, {}, nullptr,
    [&picked]( const item_location & loc, const int qty ) {
        picked.emplace_back( loc, qty );
    }, true );
    ccb::internal::game_split::sim_world_ref( wr ).u.pick_up( picked );
}
void insert_item( ccb::sim::WorldRuntime &wr, drop_locations &targets )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( targets.empty() || !targets.front().first ) {
        return;
    }
    std::string title = string_format( _( "%s: %s and %d items" ), _( "Insert item" ),
                                       targets.front().first->tname(), targets.size() - 1 );
    item_location item_loc;
    ccb::sim::prompts::inv_map_splice_loc_into( [ &, targets]( const item_location & it ) {
        if( targets.front().first.parent_item() == it ) {
            return false;
        }
        return it->is_container() && !it->is_corpse() &&
               ccb::internal::game_split::rate_action_insert( sw.u, it ) == hint_rating::good;
    }, title, 1, _( "You have no container to insert items." ), item_loc );

    if( !item_loc ) {
        ccb::sim::messages::push( &wr,  _( "Never mind." ) );
        return;
    }

    start_item_insert( sw.u, item_loc, targets, true );
}

void insert_item( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    item_location item_loc;
    ccb::sim::prompts::inv_map_splice_loc_into( [&]( const item_location & it ) {
        return it->is_container() && !it->is_corpse() &&
               ccb::internal::game_split::rate_action_insert( sw.u, it ) == hint_rating::good;
    }, _( "Insert item" ), 1, _( "You have no container to insert items." ), item_loc );

    if( !item_loc ) {
        ccb::sim::messages::push( &wr,  _( "Never mind." ) );
        return;
    }

    ccb::sim::prompts::inv_insert_items( item_loc );
}

void unload_container( ccb::sim::WorldRuntime &wr, const std::optional<tripoint_bub_ms> &p )
{
    std::optional<tripoint_bub_ms> pnt = p;
    if( !pnt ) {
        if( const std::optional<ccb::protocol::world_coord> wc =
                ccb::sim::prompts::choose_adjacent_tile( _( "Unload where?" ) ) ) {
            pnt = tripoint_bub_ms( wc->x, wc->y, wc->z );
        }
    }
    if( pnt ) {
        drop_locations dropped;
        ccb::sim::prompts::inv_unload_container_into( [&dropped]( const item_location & loc, const int qty ) { dropped.emplace_back( loc, qty ); } );
        ccb::internal::game_split::sim_world_ref( wr ).u.drop( dropped, *pnt );
    }
}

void drop_in_direction( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &pnt )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    drop_locations dropped;
    ccb::sim::prompts::inv_multidrop_into( sw.u, [&dropped]( const item_location & loc, const int qty ) { dropped.emplace_back( loc, qty ); } );
    sw.u.drop( dropped, pnt );
}

} // namespace ccb::domains::game

static item::reload_option favorite_ammo_or_select( Character &u, item_location &loc, bool empty,
        bool prompt )
{
    // TODO(multimag): favorite-ammo fast path uses list_ammo() with the
    // legacy first-compatible-well fallback. A second well that accepts the
    // same ammo type is not offered without an explicit menu step.
    if( u.inventory_state().ammo_location ) {
        std::vector<item::reload_option> ammo_list;
        if( u.list_ammo( loc, ammo_list, false ) ) {
            const auto is_favorite_and_compatible = [&loc, &u]( const item::reload_option & opt ) {
                return opt.ammo == u.inventory_state().ammo_location && loc.can_reload_with( u.inventory_state().ammo_location, false );
            };
            auto it = std::find_if( ammo_list.begin(), ammo_list.end(), is_favorite_and_compatible );
            if( it != ammo_list.end() ) {
                return *it;
            }
        }
    } else {
        const_cast<item_location &>( u.inventory_state().ammo_location ) = item_location();
    }
    return u.select_ammo( loc, prompt, empty );
}

namespace ccb::domains::game
{

void reload( ccb::sim::WorldRuntime &wr, item_location &loc, bool prompt, bool empty )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    // bows etc. do not need to reload. select favorite ammo for them instead
    if( loc->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        item::reload_option opt = sw.u.select_ammo( loc, prompt );
        if( !opt ) {
            return;
        } else if( sw.u.inventory_state().ammo_location && opt.ammo == sw.u.inventory_state().ammo_location ) {
            sw.u.add_msg_if_player( _( "Cleared ammo preferences for %s." ), loc->tname() );
            sw.u.inventory_state().ammo_location = item_location();
        } else if( sw.u.has_item( *opt.ammo ) ) {
            sw.u.add_msg_if_player( _( "Selected %s as default ammo for %s." ), opt.ammo->tname(), loc->tname() );
            sw.u.inventory_state().ammo_location = opt.ammo;
        } else {
            sw.u.add_msg_if_player( _( "You need to keep that ammo on you to select it as default ammo." ) );
        }
        return;
    }

    switch( ccb::domains::character::rate_action_reload( sw.u,  *loc ) ) {
        case hint_rating::iffy:
            // TODO(multimag): remaining_ammo_capacity() is a first-loaded-mag
            // fallback; multi-well items will report "already fully loaded"
            // when only the first well is full.
            if( ( ccb::domains::items::is_ammo_container( *( loc ) ) || loc->is_magazine() ) &&
                loc->ammo_remaining( ) > 0 &&
                ccb::domains::items::remaining_ammo_capacity( *( loc ) ) == 0 ) {
                ccb::sim::messages::push( &wr,  m_info, _( "The %s is already fully loaded!" ),
                                          loc->tname() );
                return;
            }
            if( ccb::domains::items::is_ammo_belt( *(loc) ) ) {
                const auto &linkage = loc->type->magazine->linkage;
                if( linkage && !sw.u.has_charges( *linkage, 1 ) ) {
                    ccb::sim::messages::push( &wr,  m_info, _( "You need at least one %s to reload the %s!" ),
                             item::nname( *linkage, 1 ), loc->tname() );
                    return;
                }
            }
            if( ccb::domains::items::is_watertight_container( *(loc) ) && ccb::domains::items::is_container_full( *(loc) ) ) {
                ccb::sim::messages::push( &wr,  m_info, _( "The %s is already full!" ), loc->tname() );
                return;
            }

            [[fallthrough]];

        case hint_rating::cant:
            ccb::sim::messages::push( &wr,  m_info, _( "You can't reload a %s!" ), loc->tname() );
            return;

        case hint_rating::good:
            break;
    }

    const item_location selected = loc;
    const bool client_mode = wr.mp_hooks() != nullptr &&
                             wr.mp_hooks()->is_client_mode( wr );
    const bool external = !sw.u.has_item( *loc ) && !loc->has_flag( flag_ALLOWS_REMOTE_USE );
    if( external ) {
        if( !avatar_action::check_stealing( sw.u, *loc.get_item() ) ) {
            return;
        }
        if( !client_mode ) {
            loc = loc.obtain( sw.u );
        }
        if( !loc ) {
            ccb::sim::messages::push( &wr,  _( "Never mind." ) );
            return;
        }
    }

    // for holsters and ammo pouches try to reload any contained item
    if( loc->type->can_use( "holster" ) && ccb::domains::items::num_item_stacks( *(loc) ) == 1 ) {
        loc = item_location( loc, &loc->only_item() );
    }

    item::reload_option opt = favorite_ammo_or_select( sw.u, loc, empty, prompt );

    if( client_mode ) {
        if( opt && ( !ccb::domains::items::is_frozen_liquid( *(opt.ammo) ) || query_crush_frozen_liquid( sw.u, opt.ammo ) ) ) {
            wr.mp_hooks()->client_start_reload(
                wr, selected, opt.target, opt.ammo, opt.qty(),
                opt.pocket_index, external, true );
        }
        return;
    }

    if( opt.ammo.get_item() == nullptr || ( ccb::domains::items::is_frozen_liquid( *(opt.ammo.get_item()) ) &&
                                            !ccb::domains::character::crush_frozen_liquid( sw.u,  opt.ammo ) ) ) {
        return;
    }

    if( opt ) {
        const int extra_moves = loc->get_var( "dirt", 0 ) > 7800 ? 2500 : 0;
        if( extra_moves > 0 ) {
            ccb::sim::messages::push( &wr,  m_warning, _( "You struggle to reload the fouled %s." ),
                                      loc->tname() );
        }
        sw.u.assign_activity( reload_activity_actor( std::move( opt ), extra_moves ) );
    }
}

void reload_wielded( ccb::sim::WorldRuntime &wr, bool prompt )
{
    item_location weapon = ccb::internal::game_split::sim_world_ref( wr ).u.get_wielded_item();
    if( !weapon || !ccb::domains::items::is_reloadable( *(weapon) ) ) {
        ccb::sim::messages::push( &wr,  _( "You aren't holding something you can reload." ) );
        return;
    }
    reload( wr, weapon, prompt );
}

void reload_weapon( ccb::sim::WorldRuntime &wr, bool try_everything )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    // As a special streamlined activity, hitting reload repeatedly should:
    // Reload wielded gun
    // First reload a magazine if necessary.
    // Then load said magazine into gun.
    // Reload magazines that are compatible with the current gun.
    // Reload other guns in inventory.
    // Reload misc magazines in inventory.
    std::vector<item_location> reloadables = ccb::domains::character::find_reloadables( sw.u );
    std::sort( reloadables.begin(), reloadables.end(),
    [&sw]( const item_location & a, const item_location & b ) {
        // Non gun/magazines are sorted last and later ignored.
        if( !a->is_magazine() && !a->is_gun() ) {
            return false;
        }
        // Current wielded weapon comes first.
        if( sw.u.is_wielding( *b ) ) {
            return false;
        }
        if( sw.u.is_wielding( *a ) ) {
            return true;
        }
        // Second sort by affiliation with wielded gun
        item_location weapon = sw.u.get_wielded_item();
        if( weapon ) {
            const bool mag_a = ccb::domains::items::is_compatible( *(weapon),  *a ).success();
            const bool mag_b = ccb::domains::items::is_compatible( *(weapon),  *b ).success();
            if( mag_a != mag_b ) {
                return mag_a;
            }
        }
        // Third sort by gun vs magazine,
        if( a->is_gun() != b->is_gun() ) {
            return a->is_gun();
        }
        // Finally sort by speed to reload.
        // TODO(multimag): aggregate remaining_ammo_capacity() falls back to
        // the first MAGAZINE_WELL; multi-well items rank by first-well only.
        return ( ccb::domains::items::get_reload_time( *(a) ) * ccb::domains::items::remaining_ammo_capacity( *(a) ) ) <
               ( ccb::domains::items::get_reload_time( *(b) ) * ccb::domains::items::remaining_ammo_capacity( *(b) ) );
    } );
    for( item_location &candidate : reloadables ) {
        if( !candidate->is_magazine() && !candidate->is_gun() ) {
            continue;
        }
        std::vector<item::reload_option> ammo_list;
        sw.u.list_ammo( candidate, ammo_list, false );
        if( !ammo_list.empty() ) {
            reload( wr, candidate, false, false );
            return;
        }
    }
    // Just for testing, bail out here to avoid unwanted side effects.
    if( !try_everything ) {
        return;
    }
    // If we make it here and haven't found anything to reload, start looking elsewhere.
    const optional_vpart_position ovp = here.veh_at( sw.u.pos_abs() );
    if( ovp ) {
        const turret_data turret = ccb::domains::vehicles::interaction::turret_query( ovp->vehicle(),  ovp->pos_abs( ) );
        if( turret.can_reload() ) {
            item::reload_option opt = sw.u.select_ammo( turret.base(), true );
            if( opt ) {
                sw.u.assign_activity( reload_activity_actor( std::move( opt ) ) );
            }
        }
        return;
    }

    ccb::sim::prompts::reload_item_menu();
}

} // namespace ccb::domains::game
