#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "protocol/command.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/world/choice_session.h"

#include <algorithm>
#include <functional>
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
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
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
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "sim/world/world_session_hooks.h"
#include "domains/worldgen/north_america.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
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
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

namespace
{

bool is_choice_pending( const ccb::sim::WorldRuntime *const wr ) noexcept
{
    const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( wr );
    return session != nullptr && session->has_pending_choice();
}

void collect_map_and_cargo_locs( map &here, const std::vector<tripoint_bub_ms> &tiles,
                                 const std::function<bool( const item_location & )> &pred,
                                 std::vector<item_location> &out_locs,
                                 std::vector<ccb::protocol::ChoiceOption> &out_opts )
{
    for( const tripoint_bub_ms &pt : tiles ) {
        if( ccb::domains::maps::accessible_items( here, pt ) ) {
            for( item &it : here.i_at( pt ) ) {
                item_location loc( map_cursor( here, pt ), &it );
                if( pred( loc ) ) {
                    out_opts.push_back( { std::to_string( out_locs.size() ), it.tname(), true } );
                    out_locs.push_back( std::move( loc ) );
                }
            }
        }
        const optional_vpart_position vp = here.veh_at( pt );
        const std::optional<vpart_reference> cargo = vp ? vp.cargo() : std::nullopt;
        if( !cargo ) {
            continue;
        }
        for( item &it : cargo->items() ) {
            item_location loc( vehicle_cursor( cargo->vehicle(), cargo->part_index() ), &it );
            if( pred( loc ) ) {
                out_opts.push_back( { std::to_string( out_locs.size() ), it.tname(), true } );
                out_locs.push_back( std::move( loc ) );
            }
        }
    }
}

item_location select_one_loc( ccb::sim::WorldRuntime *const wr, const char *const choice_id,
                              const std::string &title,
                              const std::vector<item_location> &candidates,
                              std::vector<ccb::protocol::ChoiceOption> opts )
{
    if( candidates.empty() ) {
        return item_location();
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr, ccb::protocol::ChoiceSpec::select_one( choice_id, title, std::move( opts ) ) );
    if( ans == nullptr || ans->cancelled ) {
        return item_location();
    }
    if( ans->selected_index && *ans->selected_index >= 0 &&
        static_cast<size_t>( *ans->selected_index ) < candidates.size() ) {
        return candidates[*ans->selected_index];
    }
    if( !ans->selected_id.empty() ) {
        for( size_t i = 0; i < candidates.size(); ++i ) {
            if( std::to_string( i ) == ans->selected_id ) {
                return candidates[i];
            }
        }
    }
    return item_location();
}

bool select_many_drops( ccb::sim::WorldRuntime *const wr, const char *const choice_id,
                        const std::string &title,
                        const std::vector<item_location> &candidates,
                        std::vector<ccb::protocol::ChoiceOption> opts,
                        drop_locations &out_drops )
{
    if( candidates.empty() ) {
        return true;
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr, ccb::protocol::ChoiceSpec::select_many( choice_id, title, std::move( opts ) ) );
    if( ans == nullptr ) {
        return false;
    }
    if( !ans->cancelled ) {
        for( const int idx : ans->selected_indices ) {
            if( idx >= 0 && static_cast<size_t>( idx ) < candidates.size() ) {
                const item_location &cand = candidates[idx];
                out_drops.emplace_back( cand, cand->count_by_charges() ? cand->charges : 1 );
            }
        }
    }
    return true;
}

std::vector<tripoint_bub_ms> radius_one_tiles( const map &here, const tripoint_bub_ms &center )
{
    std::vector<tripoint_bub_ms> tiles;
    for( const tripoint_bub_ms &pt : here.points_in_radius( center, 1 ) ) {
        tiles.push_back( pt );
    }
    return tiles;
}

item_location select_container_near_player(
    ccb::sim::WorldRuntime &wr, Character &u, map &here,
    const char *const choice_id, const std::string &title,
    const std::string &none_message,
    const std::function<bool( const item_location & )> &pred )
{
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    for( const item_location &cand : u.all_items_loc() ) {
        if( cand && pred( cand ) ) {
            opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
            candidates.push_back( cand );
        }
    }
    collect_map_and_cargo_locs( here, radius_one_tiles( here, u.pos_bub( here ) ), pred,
                                candidates, opts );
    if( candidates.empty() ) {
        if( !none_message.empty() ) {
            ccb::sim::messages::push( &wr, m_info, "%s", none_message );
        }
        return item_location();
    }
    return select_one_loc( &wr, choice_id, title, candidates, std::move( opts ) );
}

} // namespace

namespace ccb::domains::game
{

void pickup( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    std::vector<tripoint_bub_ms> tile_candidates;
    std::vector<ccb::protocol::ChoiceOption> hints;
    for( const tripoint_bub_ms &cand : here.points_in_radius( sw.u.pos_bub( here ), 1 ) ) {
        if( can_interact_at( ACTION_PICKUP, here, cand ) ) {
            tile_candidates.push_back( cand );
            const tripoint_abs_ms abs_c = here.get_abs( cand );
            const std::string cid = string_format( "%d,%d,%d", abs_c.x(), abs_c.y(), abs_c.z() );
            hints.push_back( { cid, cid, true } );
        }
    }
    if( tile_candidates.empty() ) {
        ccb::sim::messages::push( &wr, m_info, "%s", _( "There is nothing to pick up nearby." ) );
        return;
    }

    tripoint_bub_ms wp = tile_candidates.front();
    if( tile_candidates.size() > 1 ||
        !options_manager::get_option<bool>( wr.options(), "AUTOSELECT_SINGLE_VALID_TARGET" ) ) {
        const ccb::protocol::ChoiceAnswer *const where_ans = ccb::sim::ChoiceSession::query_active(
                    &wr,
                    ccb::protocol::ChoiceSpec::target_coord(
                        "game::pickup_where", _( "Pick up items where?" ), std::move( hints ) ) );
        if( where_ans == nullptr || where_ans->cancelled || !where_ans->target_coord ) {
            return;
        }
        wp = here.get_bub( tripoint_abs_ms(
                               where_ans->target_coord->x, where_ans->target_coord->y,
                               where_ans->target_coord->z ) );
    }

    pickup( wr, wp );
}

void pickup_all( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    collect_map_and_cargo_locs(
        here, radius_one_tiles( here, sw.u.pos_bub( here ) ),
    []( const item_location & loc ) {
        return static_cast<bool>( loc );
    },
    candidates, opts );
    drop_locations picked;
    if( !select_many_drops( &wr, "game::pickup_all_items", _( "Pick up what?" ),
                            candidates, std::move( opts ), picked ) ) {
        return;
    }
    if( !picked.empty() ) {
        sw.u.pick_up( picked );
    }
}

void pickup( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    collect_map_and_cargo_locs(
        here, { p },
    []( const item_location & loc ) {
        return static_cast<bool>( loc );
    },
    candidates, opts );
    drop_locations picked;
    if( !select_many_drops( &wr, "game::pickup_items", _( "Pick up what?" ),
                            candidates, std::move( opts ), picked ) ) {
        return;
    }
    if( !picked.empty() ) {
        sw.u.pick_up( picked );
    }
}
void insert_item( ccb::sim::WorldRuntime &wr, drop_locations &targets )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( targets.empty() || !targets.front().first ) {
        return;
    }
    std::string title = string_format( _( "%s: %s and %d items" ), _( "Insert item" ),
                                       targets.front().first->tname(), targets.size() - 1 );
    item_location item_loc = select_container_near_player(
                                 wr, sw.u, wr.current_map(), "game::insert_container_for_targets", title,
                                 _( "You have no container to insert items." ),
    [ &, targets]( const item_location & it ) {
        if( targets.front().first.parent_item() == it ) {
            return false;
        }
        return it->is_container() && !it->is_corpse() &&
               ccb::internal::game_split::rate_action_insert( sw.u, it ) == hint_rating::good;
    } );

    if( !item_loc ) {
        if( !is_choice_pending( &wr ) ) {
            ccb::sim::messages::push( &wr,  _( "Never mind." ) );
        }
        return;
    }

    start_item_insert( sw.u, item_loc, targets, true );
}

void insert_item( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    item_location item_loc = select_container_near_player(
                                 wr, sw.u, here, "game::insert_container", _( "Insert item" ),
                                 _( "You have no container to insert items." ),
    [&]( const item_location & it ) {
        return it->is_container() && !it->is_corpse() &&
               ccb::internal::game_split::rate_action_insert( sw.u, it ) == hint_rating::good;
    } );

    if( !item_loc ) {
        if( !is_choice_pending( &wr ) ) {
            ccb::sim::messages::push( &wr,  _( "Never mind." ) );
        }
        return;
    }

    const auto insert_pred = [&]( const item_location & cand ) {
        return cand && cand != item_loc && valid_insert_item( sw.u, item_loc, cand );
    };
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    for( const item_location &cand : sw.u.all_items_loc() ) {
        if( insert_pred( cand ) ) {
            opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
            candidates.push_back( cand );
        }
    }
    collect_map_and_cargo_locs( here, radius_one_tiles( here, sw.u.pos_bub( here ) ),
                                insert_pred, candidates, opts );
    drop_locations selected;
    if( !select_many_drops( &wr, "game::insert_items",
                            string_format( _( "Insert into %s:" ), item_loc->tname() ),
                            candidates, std::move( opts ), selected ) ) {
        return;
    }
    if( !selected.empty() ) {
        start_item_insert( sw.u, item_loc, selected, false );
    }
}

void unload_container( ccb::sim::WorldRuntime &wr, const std::optional<tripoint_bub_ms> &p )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    std::optional<tripoint_bub_ms> pnt = p;
    if( !pnt ) {
        const ccb::protocol::ChoiceAnswer *const where_ans = ccb::sim::ChoiceSession::query_active(
                    &wr, ccb::protocol::ChoiceSpec::target_coord(
                        "game::unload_where", _( "Unload where?" ) ) );
        if( where_ans == nullptr || where_ans->cancelled || !where_ans->target_coord ) {
            return;
        }
        pnt = here.get_bub( tripoint_abs_ms(
                                where_ans->target_coord->x, where_ans->target_coord->y,
                                where_ans->target_coord->z ) );
    }
    if( pnt ) {
        std::vector<item_location> candidates;
        std::vector<ccb::protocol::ChoiceOption> opts;
        for( const item_location &cand : sw.u.all_items_loc() ) {
            if( cand && cand->is_container() && !cand->has_flag( flag_NO_UNLOAD ) &&
                !ccb::domains::items::empty_container( *cand ) &&
                !ccb::domains::items::contains_no_solids( *cand ) ) {
                opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
                candidates.push_back( cand );
            }
        }
        drop_locations selected_containers;
        if( !select_many_drops( &wr, "game::unload_container", _( "Unload which containers?" ),
                                candidates, std::move( opts ), selected_containers ) ) {
            return;
        }
        drop_locations dropped;
        for( drop_location &droplc : selected_containers ) {
            if( !droplc.first ) {
                continue;
            }
            for( item *it : droplc.first->all_items_top( pocket_type::CONTAINER, true ) ) {
                if( ( !it->made_of( phase_id::LIQUID ) ||
                      ccb::domains::items::is_frozen_liquid( *it ) ) && !it->is_favorite ) {
                    dropped.emplace_back( item_location( droplc.first, it ), it->count() );
                }
            }
        }
        if( !dropped.empty() ) {
            sw.u.drop( dropped, *pnt );
        }
    }
}

void drop_in_direction( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &pnt )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    std::vector<item_location> candidates;
    std::vector<ccb::protocol::ChoiceOption> opts;
    for( const item_location &cand : sw.u.all_items_loc() ) {
        if( cand ) {
            opts.push_back( { std::to_string( candidates.size() ), cand->tname(), true } );
            candidates.push_back( cand );
        }
    }
    drop_locations dropped;
    if( !select_many_drops( &wr, "game::drop_in_direction", _( "Drop what?" ),
                            candidates, std::move( opts ), dropped ) ) {
        return;
    }
    if( !dropped.empty() ) {
        sw.u.drop( dropped, pnt );
    }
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
                return opt.ammo == u.inventory_state().ammo_location &&
                       loc.can_reload_with( u.inventory_state().ammo_location, false );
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
        } else if( sw.u.inventory_state().ammo_location &&
                   opt.ammo == sw.u.inventory_state().ammo_location ) {
            sw.u.add_msg_if_player( _( "Cleared ammo preferences for %s." ), loc->tname() );
            sw.u.inventory_state().ammo_location = item_location();
        } else if( sw.u.has_item( *opt.ammo ) ) {
            sw.u.add_msg_if_player( _( "Selected %s as default ammo for %s." ), opt.ammo->tname(),
                                    loc->tname() );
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
            if( ccb::domains::items::is_ammo_belt( *( loc ) ) ) {
                const auto &linkage = loc->type->magazine->linkage;
                if( linkage && !sw.u.has_charges( *linkage, 1 ) ) {
                    ccb::sim::messages::push( &wr,  m_info, _( "You need at least one %s to reload the %s!" ),
                                              item::nname( *linkage, 1 ), loc->tname() );
                    return;
                }
            }
            if( ccb::domains::items::is_watertight_container( *( loc ) ) &&
                ccb::domains::items::is_container_full( *( loc ) ) ) {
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
    if( loc->type->can_use( "holster" ) && ccb::domains::items::num_item_stacks( *( loc ) ) == 1 ) {
        loc = item_location( loc, &loc->only_item() );
    }

    item::reload_option opt = favorite_ammo_or_select( sw.u, loc, empty, prompt );

    if( client_mode ) {
        if( opt && ( !ccb::domains::items::is_frozen_liquid( *( opt.ammo ) ) ||
                     query_crush_frozen_liquid( sw.u, opt.ammo ) ) ) {
            wr.mp_hooks()->client_start_reload(
                wr, selected, opt.target, opt.ammo, opt.qty(),
                opt.pocket_index, external, true );
        }
        return;
    }

    if( opt.ammo.get_item() == nullptr ||
        ( ccb::domains::items::is_frozen_liquid( *( opt.ammo.get_item() ) ) &&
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
    if( !weapon || !ccb::domains::items::is_reloadable( *( weapon ) ) ) {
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
            const bool mag_a = ccb::domains::items::is_compatible( *( weapon ),  *a ).success();
            const bool mag_b = ccb::domains::items::is_compatible( *( weapon ),  *b ).success();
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
        return ( ccb::domains::items::get_reload_time( *( a ) ) *
                 ccb::domains::items::remaining_ammo_capacity( *( a ) ) ) <
               ( ccb::domains::items::get_reload_time( *( b ) ) * ccb::domains::items::remaining_ammo_capacity( *
                       ( b ) ) );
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
        const turret_data turret = ccb::domains::vehicles::interaction::turret_query( ovp->vehicle(),
                                   ovp->pos_abs( ) );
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
