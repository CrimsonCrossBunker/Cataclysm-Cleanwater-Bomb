#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_item_handling.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "butchery.h"
#include "cata_utility.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "computer.h"
#include "condition.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "current_map.h"
#include "damage.h"
#include "enums.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "flag.h"
#include "flexbuffer_json-inl.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "gates.h"
#include "iexamine.h"
#include "sim/world/world_runtime.h"
#include "inventory.h"
#include "item_activation.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_disposition.h"
#include "item_insert.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_search.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "messages.h"
#include "mission.h"
#include "monster.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "north_america.h"
#include "npctrade.h"
#include "omdata.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "power_network.h"
#include "profession.h"
#include "recipe.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "uistate.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "weakpoint.h"
#include "weather.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/gameplay_bridge_port.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#include "domains/game/sim_world.h"
#endif

void game::pickup()
{
    map &here = runtime().current_map();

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
    sim_world().u.pick_up( picked );
}

void game::pickup_all()
{
    // Pick up items from current and all adjacent tiles
    drop_locations picked;
    ccb::sim::prompts::inv_pickup_into( {}, {}, nullptr, [&picked]( const item_location & loc, const int qty ) { picked.emplace_back( loc, qty ); } );
    sim_world().u.pick_up( picked );
}

void game::pickup( const tripoint_bub_ms &p )
{
    // Pick up items only from the selected tile (frontend highlights p during selection).
    drop_locations picked;
    ccb::sim::prompts::inv_pickup_into(
        { { p.x(), p.y(), p.z() } }, {}, nullptr,
    [&picked]( const item_location & loc, const int qty ) {
        picked.emplace_back( loc, qty );
    }, true );
    sim_world().u.pick_up( picked );
}
void game::insert_item( drop_locations &targets )
{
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
               ccb::internal::game_split::rate_action_insert( sim_world().u, it ) == hint_rating::good;
    }, title, 1, _( "You have no container to insert items." ), item_loc );

    if( !item_loc ) {
        ccb::sim::messages::push( &runtime(),  _( "Never mind." ) );
        return;
    }

    start_item_insert( sim_world().u, item_loc, targets, true );
}

void game::insert_item()
{
    item_location item_loc;
    ccb::sim::prompts::inv_map_splice_loc_into( [&]( const item_location & it ) {
        return it->is_container() && !it->is_corpse() &&
               ccb::internal::game_split::rate_action_insert( sim_world().u, it ) == hint_rating::good;
    }, _( "Insert item" ), 1, _( "You have no container to insert items." ), item_loc );

    if( !item_loc ) {
        ccb::sim::messages::push( &runtime(),  _( "Never mind." ) );
        return;
    }

    ccb::sim::prompts::inv_insert_items( item_loc );
}

void game::unload_container( const std::optional<tripoint_bub_ms> &p )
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
        sim_world().u.drop( dropped, *pnt );
    }
}

void game::drop_in_direction( const tripoint_bub_ms &pnt )
{
    drop_locations dropped;
    ccb::sim::prompts::inv_multidrop_into( sim_world().u, [&dropped]( const item_location & loc, const int qty ) { dropped.emplace_back( loc, qty ); } );
    sim_world().u.drop( dropped, pnt );
}
static item::reload_option favorite_ammo_or_select( avatar &u, item_location &loc, bool empty,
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

void game::reload( item_location &loc, bool prompt, bool empty )
{
    // bows etc. do not need to reload. select favorite ammo for them instead
    if( loc->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        item::reload_option opt = sim_world().u.select_ammo( loc, prompt );
        if( !opt ) {
            return;
        } else if( sim_world().u.inventory_state().ammo_location && opt.ammo == sim_world().u.inventory_state().ammo_location ) {
            sim_world().u.add_msg_if_player( _( "Cleared ammo preferences for %s." ), loc->tname() );
            sim_world().u.inventory_state().ammo_location = item_location();
        } else if( sim_world().u.has_item( *opt.ammo ) ) {
            sim_world().u.add_msg_if_player( _( "Selected %s as default ammo for %s." ), opt.ammo->tname(), loc->tname() );
            sim_world().u.inventory_state().ammo_location = opt.ammo;
        } else {
            sim_world().u.add_msg_if_player( _( "You need to keep that ammo on you to select it as default ammo." ) );
        }
        return;
    }

    switch( ccb::domains::character::rate_action_reload( sim_world().u,  *loc ) ) {
        case hint_rating::iffy:
            // TODO(multimag): remaining_ammo_capacity() is a first-loaded-mag
            // fallback; multi-well items will report "already fully loaded"
            // when only the first well is full.
            if( ( ccb::domains::items::is_ammo_container( *( loc ) ) || loc->is_magazine() ) &&
                loc->ammo_remaining( ) > 0 &&
                ccb::domains::items::remaining_ammo_capacity( *( loc ) ) == 0 ) {
                ccb::sim::messages::push( &runtime(),  m_info, _( "The %s is already fully loaded!" ),
                                          loc->tname() );
                return;
            }
            if( ccb::domains::items::is_ammo_belt( *(loc) ) ) {
                const auto &linkage = loc->type->magazine->linkage;
                if( linkage && !sim_world().u.has_charges( *linkage, 1 ) ) {
                    ccb::sim::messages::push( &runtime(),  m_info, _( "You need at least one %s to reload the %s!" ),
                             item::nname( *linkage, 1 ), loc->tname() );
                    return;
                }
            }
            if( ccb::domains::items::is_watertight_container( *(loc) ) && ccb::domains::items::is_container_full( *(loc) ) ) {
                ccb::sim::messages::push( &runtime(),  m_info, _( "The %s is already full!" ), loc->tname() );
                return;
            }

            [[fallthrough]];

        case hint_rating::cant:
            ccb::sim::messages::push( &runtime(),  m_info, _( "You can't reload a %s!" ), loc->tname() );
            return;

        case hint_rating::good:
            break;
    }

    const item_location selected = loc;
    const bool external = !sim_world().u.has_item( *loc ) && !loc->has_flag( flag_ALLOWS_REMOTE_USE );
    if( external ) {
        if( !avatar_action::check_stealing( sim_world().u, *loc.get_item() ) ) {
            return;
        }
        if( !cata_mp::is_client_mode( multiplayer_session() ) ) {
            loc = loc.obtain( sim_world().u );
        }
        if( !loc ) {
            ccb::sim::messages::push( &runtime(),  _( "Never mind." ) );
            return;
        }
    }

    // for holsters and ammo pouches try to reload any contained item
    if( loc->type->can_use( "holster" ) && ccb::domains::items::num_item_stacks( *(loc) ) == 1 ) {
        loc = item_location( loc, &loc->only_item() );
    }

    item::reload_option opt = favorite_ammo_or_select( sim_world().u, loc, empty, prompt );

    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        if( opt && ( !ccb::domains::items::is_frozen_liquid( *(opt.ammo) ) || query_crush_frozen_liquid( sim_world().u, opt.ammo ) ) ) {
            cata_mp::client_start_reload( runtime(), selected, opt.target, opt.ammo, opt.qty(),
                                          opt.pocket_index, external, true );
        }
        return;
    }

    if( opt.ammo.get_item() == nullptr || ( ccb::domains::items::is_frozen_liquid( *(opt.ammo.get_item()) ) &&
                                            !ccb::domains::character::crush_frozen_liquid( sim_world().u,  opt.ammo ) ) ) {
        return;
    }

    if( opt ) {
        const int extra_moves = loc->get_var( "dirt", 0 ) > 7800 ? 2500 : 0;
        if( extra_moves > 0 ) {
            ccb::sim::messages::push( &runtime(),  m_warning, _( "You struggle to reload the fouled %s." ),
                                      loc->tname() );
        }
        sim_world().u.assign_activity( reload_activity_actor( std::move( opt ), extra_moves ) );
    }
}


void game::reload_wielded( bool prompt )
{
    item_location weapon = sim_world().u.get_wielded_item();
    if( !weapon || !ccb::domains::items::is_reloadable( *(weapon) ) ) {
        ccb::sim::messages::push( &runtime(),  _( "You aren't holding something you can reload." ) );
        return;
    }
    reload( weapon, prompt );
}

void game::reload_weapon( bool try_everything )
{
    map &here = runtime().current_map();

    // As a special streamlined activity, hitting reload repeatedly should:
    // Reload wielded gun
    // First reload a magazine if necessary.
    // Then load said magazine into gun.
    // Reload magazines that are compatible with the current gun.
    // Reload other guns in inventory.
    // Reload misc magazines in inventory.
    std::vector<item_location> reloadables = ccb::domains::character::find_reloadables( sim_world().u );
    std::sort( reloadables.begin(), reloadables.end(),
    [this]( const item_location & a, const item_location & b ) {
        // Non gun/magazines are sorted last and later ignored.
        if( !a->is_magazine() && !a->is_gun() ) {
            return false;
        }
        // Current wielded weapon comes first.
        if( this->sim_world().u.is_wielding( *b ) ) {
            return false;
        }
        if( this->sim_world().u.is_wielding( *a ) ) {
            return true;
        }
        // Second sort by affiliation with wielded gun
        item_location weapon = sim_world().u.get_wielded_item();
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
        sim_world().u.list_ammo( candidate, ammo_list, false );
        if( !ammo_list.empty() ) {
            reload( candidate, false, false );
            return;
        }
    }
    // Just for testing, bail out here to avoid unwanted side effects.
    if( !try_everything ) {
        return;
    }
    // If we make it here and haven't found anything to reload, start looking elsewhere.
    const optional_vpart_position ovp = here.veh_at( sim_world().u.pos_abs() );
    if( ovp ) {
        const turret_data turret = ccb::domains::vehicles::interaction::turret_query( ovp->vehicle(),  ovp->pos_abs( ) );
        if( turret.can_reload() ) {
            item::reload_option opt = sim_world().u.select_ammo( turret.base(), true );
            if( opt ) {
                sim_world().u.assign_activity( reload_activity_actor( std::move( opt ) ) );
            }
        }
        return;
    }

    ccb::sim::prompts::reload_item_menu();
}
