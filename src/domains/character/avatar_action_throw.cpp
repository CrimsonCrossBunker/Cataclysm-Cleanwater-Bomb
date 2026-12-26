#include "domains/character/avatar_action_item_choices.h"
#include "domains/movement/grappling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/character.h"
#include "domains/systems/coordinates.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_uid.h"
#include "domains/systems/memory_fast.h"
#include "domains/creatures/monster_uid.h"
#include "activities/player_activity.h"
#include "domains/systems/translation.h"
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "domains/game/action.h"
#include "domains/character/player_session_state.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/movement/movement_system.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/gun_mode.h"
#include "domains/items/gunmod_ui.h"
#include "domains/items/inventory.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_healing.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/combat/sling.h"
#include "domains/systems/sounds.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/character/world_ui_session.h"
#include "domains/movement/walking.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"

using ccb::domains::character::action_has_pending_choice;
using ccb::domains::character::select_throw_item_choice;

static const efftype_id effect_incorporeal( "incorporeal" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const trait_id trait_SHELL2( "SHELL2" );
static const trait_id trait_SHELL3( "SHELL3" );

namespace
{

void plthrow_client_mode( Character &you, map &here, item_location &loc, bool in_mech,
                          const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    ccb::sim::WorldRuntime *const rt = you.world() != nullptr ? you.world() : here.world();
    const auto *const mp_hooks = rt != nullptr ? rt->mp_hooks() : nullptr;
    if( mp_hooks == nullptr || !mp_hooks->can_prepare_throw( you, loc ) ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You can't throw that item right now." ) );
        return;
    }
    ccb::protocol::ThrowCmd cmd = mp_hooks->make_throw_cmd( you, loc );
    if( !in_mech && !mp_hooks->throw_keeps_wielded( you, loc ) && !you.is_wielding( *loc ) ) {
        if( !avatar_action::check_stealing( you, *loc ) ) {
            return;
        }
        cmd.allow_theft = !loc->is_owned_by( you, true );
    }
    if( !in_mech && !mp_hooks->throw_keeps_wielded( you, loc ) &&
        !you.is_wielding( *loc ) && you.has_wield_conflicts( *loc ) &&
        !you.get_wielded_item()->has_flag( flag_NO_UNWIELD ) ) {
        const std::optional<item_disposition> disp =
            query_item_disposition( you, you.get_wielded_item() );
        if( !disp ) {
            return;
        }
        cmd.disposition_action = disp->action;
        cmd.disposition_container = disp->container;
        cmd.disposition_pocket = disp->pocket;
    }
    if( blind_throw_from_pos ) {
        const tripoint_abs_ms blind_abs = here.get_abs( *blind_throw_from_pos );
        cmd.blind_from = ccb::protocol::world_coord{ blind_abs.x(), blind_abs.y(), blind_abs.z() };
    }
    ccb::sim::session::temp_exit_fullscreen();
    const on_out_of_scope restore_view( [&]() {
        ccb::sim::session::reenter_fullscreen();
    } );
    item preview = *loc;
    const auto peek = mp_hooks->client_peek_authorization( *rt );
    if( cmd.blind_from ) {
        if( !peek || peek->origin != cmd.origin || peek->viewpoint != *cmd.blind_from ) {
            return;
        }
        cmd.peek_request = peek->request;
    }
    const int z_range = peek && cmd.blind_from && peek->origin == cmd.origin &&
                        peek->viewpoint == *cmd.blind_from ? peek->z_range : -1;
    const target_handler::trajectory trajectory = target_handler::mode_throw( you, preview,
            blind_throw_from_pos, z_range );
    if( !trajectory.empty() ) {
        const tripoint_abs_ms target_abs = here.get_abs( trajectory.back() );
        cmd.target = ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() };
    }
    mp_hooks->client_request_throw( *rt, cmd );
}



void finish_plthrow_consume_and_throw( Character &you, item_location &loc, item_location &weapon,
                                       item *orig, item &thrown, bool in_mech, bool keep_wielded,
                                       const tripoint_bub_ms &dest,
                                       const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    if( keep_wielded ) {
        you.mod_moves( -loc.obtain_cost( you ) );
        if( orig->count_by_charges() && orig->charges > 1 ) {
            ccb::domains::items::mod_charges( *( orig ), -1 );
            thrown.charges = 1;
        } else {
            loc.remove_item();
        }
    } else if( weapon->count_by_charges() && weapon->charges > 1 ) {
        ccb::domains::items::mod_charges( *( weapon ), -1 );
        thrown.charges = 1;
    } else if( in_mech ) {
        loc.remove_item();
    } else {
        you.remove_weapon();
    }
    you.throw_item( dest, thrown, blind_throw_from_pos );
}

} // namespace

bool ccb::domains::character::action_has_pending_choice( const ccb::sim::WorldRuntime *const rt )
noexcept
{
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( rt );
    return cs != nullptr && cs->has_pending_choice();
}

item_location ccb::domains::character::select_throw_item_choice( Character &you, map &here )
{
    std::vector<item_location> candidates;
    const auto add_candidate = [&]( const item_location & cand ) {
        if( !cand || cand->made_of_from_type( phase_id::LIQUID ) ) {
            return;
        }
        if( ccb::domains::character::throw_range( you, *cand ) <= 0 ) {
            return;
        }
        if( you.is_wielding( *cand ) && cand->has_flag( flag_NO_UNWIELD ) ) {
            return;
        }
        candidates.push_back( cand );
    };
    for( const item_location &loc : you.all_items_loc() ) {
        add_candidate( loc );
    }
    const tripoint_bub_ms origin = you.pos_bub( here );
    for( const tripoint_bub_ms &pos : closest_points_first( origin, 1 ) ) {
        if( ccb::domains::maps::accessible_items( here, pos ) ) {
            for( item *it : ccb::domains::maps::items_at( here, pos ) ) {
                add_candidate( item_location( map_cursor( here, pos ), it ) );
            }
        }
        if( const std::optional<vpart_reference> cargo = here.veh_at( pos ).cargo() ) {
            for( item &it : cargo->items() ) {
                add_candidate( item_location( vehicle_cursor( cargo->vehicle(), cargo->part_index() ), &it ) );
            }
        }
    }
    if( candidates.empty() ) {
        ccb::sim::messages::push( you.world(), m_info, _( "You don't have any items to throw." ) );
        return item_location();
    }
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( candidates.size() );
    for( size_t i = 0; i < candidates.size(); ++i ) {
        opts.push_back( { std::to_string( i ), candidates[i]->display_name(), true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                you.world(),
                ccb::protocol::ChoiceSpec::select_one(
                    "avatar::select_throw_item", _( "Throw item" ), std::move( opts ), true ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= candidates.size() ) {
        return item_location();
    }
    return candidates[*ans->selected_index];
}


static bool validate_plthrow_preconditions( Character &you, bool &in_mech )
{
    const bool in_shell = you.has_active_mutation( trait_SHELL2 ) ||
                          you.has_active_mutation( trait_SHELL3 );
    if( in_shell ) {
        ccb::sim::messages::push( you.world(), m_info,
                                  _( "You can't effectively throw while you're in your shell." ) );
        return false;
    }
    if( you.has_effect( effect_incorporeal ) ) {
        ccb::sim::messages::push( you.world(), m_info, _( "You lack the substance to affect anything." ) );
        return false;
    }
    if( you.has_flag( json_flag_CANNOT_ATTACK ) ) {
        ccb::sim::messages::push( you.world(), m_info, _( "You are incapable of throwing anything!" ) );
        return false;
    }
    if( you.is_mounted() ) {
        monster *mons = you.body_state().mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            if( !ccb::domains::creatures::check_mech_powered( *mons ) ) {
                ccb::sim::messages::push( you.world(), m_bad,
                                          _( "Your %s refuses to move as its batteries have been drained." ),
                                          mons->get_name() );
                return false;
            }
            in_mech = true;
        }
    }
    return true;
}

void avatar_action::plthrow( Character &you, item_location loc,
                             const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    map &here = you.active_map();

    bool in_mech = false;
    if( !validate_plthrow_preconditions( you, in_mech ) ) {
        return;
    }

    if( ccb::domains::grappling::holding( you ) ) {
        const auto choice = ccb::domains::grappling::query_throw( you, here );
        if( choice ) {
            auto *const world = you.world();
            if( !world || !world->mp_hooks() ||
                !world->mp_hooks()->client_creature_throw( *world, *choice ) ) {
                execute_grab( you, here, *choice );
            }
        }
        return;
    }
    if( !loc ) {
        loc = select_throw_item_choice( you, here );
        if( !loc ) {
            return;
        }
    }

    ccb::sim::WorldRuntime *const rt = you.world();
    if( rt != nullptr && rt->mp_hooks() != nullptr &&
        rt->mp_hooks()->is_client_mode( *rt ) ) {
        plthrow_client_mode( you, here, loc, in_mech, blind_throw_from_pos );
        return;
    }

    item *orig = loc.get_item();
    item thrown = *orig;

    // Throwing aids such as slings can stay wielded while hurling another item.
    const item_location wielded_item = you.get_wielded_item();
    const bool keep_wielded = !in_mech && wielded_item &&
                              !you.is_wielding( *orig ) && !you.is_worn( *orig ) &&
                              wielded_item->has_flag( flag_THROW_KEEP_WIELDED );

    if( !in_mech && !keep_wielded ) {
        const ret_val<void> ret = you.can_wield( *loc );
        if( !ret.success() ) {
            ccb::sim::messages::push( you.world(),  m_info, "%s", ret.c_str() );
            return;
        }
    }

    const int range = ccb::domains::character::throw_range( you, thrown );
    if( range < 0 ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You don't have that item." ) );
        return;
    } else if( range == 0 ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "That is too heavy to throw." ) );
        return;
    }

    if( you.is_wielding( *orig ) && orig->has_flag( flag_NO_UNWIELD ) ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "That's part of your body, you can't throw that!" ) );
        return;
    }

    if( you.is_worn( *orig ) ) {
        ret_val<void> ret = you.can_takeoff( *orig );
        if( !ret.success() ) {
            ccb::sim::messages::push( you.world(),  m_info, "%s", ret.c_str() );
            return;
        }
    }

    ccb::sim::session::temp_exit_fullscreen();
    const on_out_of_scope restore_view( [&]() {
        ccb::sim::session::reenter_fullscreen();
    } );
    const tripoint_abs_ms throw_origin = you.pos_abs();
    item &relevant = thrown;
    const target_handler::trajectory trajectory = target_handler::mode_throw( you, relevant,
            blind_throw_from_pos );

    if( trajectory.empty() || you.pos_abs() != throw_origin || !loc ) {
        return;
    }

    if( !ccb::domains::character::try_break_relax_gas( you,
            _( "You concentrate mightily, and your body obeys!" ),
            _( "You can't muster up the effort to throw anything…" ) ) ) {
        return;
    }

    orig = loc.get_item();
    if( orig == nullptr ) {
        return;
    }
    if( !in_mech && !keep_wielded && !you.is_wielding( *orig ) && !you.wield( loc ) ) {
        return;
    }

    item_location weapon = in_mech ? loc : you.get_wielded_item();
    if( !weapon || ( keep_wielded && !loc ) ) {
        return;
    }
    orig = keep_wielded ? loc.get_item() : weapon.get_item();
    if( orig == nullptr ) {
        return;
    }

    finish_plthrow_consume_and_throw( you, loc, weapon, orig, thrown, in_mech, keep_wielded,
                                      trajectory.back(), blind_throw_from_pos );
}

void avatar_action::plthrow_wielded( Character &you,
                                     const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    item_location weapon = you.get_wielded_item();
    if( !weapon ) {
        ccb::sim::messages::push( you.world(),  _( "You aren't holding something you can throw." ) );
        return;
    }
    avatar_action::plthrow( you, weapon, blind_throw_from_pos );
}
