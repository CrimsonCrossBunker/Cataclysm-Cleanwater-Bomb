#include "activities/activity_actor.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/character/world_ui_session.h"
#include "domains/systems/cata_scope_helpers.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <list>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "activities/activity_item_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/gun_mode.h"
#include "domains/items/gunmod_ui.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_factory.h"
#include "domains/iuse/iuse_actor_transform_tools.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/character/martialarts.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/combat/ranged.h"
#include "domains/combat/ranged_actions.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather_type.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

static const flag_id json_flag_ALWAYS_AIMED( "ALWAYS_AIMED" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );
static const std::string gun_mechanical_simple( "gun_mechanical_simple" );

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

bool actor_is_client_mode( const Character &who )
{
    return who.world() != nullptr && who.world()->mp_hooks() != nullptr &&
           who.world()->mp_hooks()->is_client_mode( *who.world() );
}

ccb::sim::session::FirearmViewPhase actor_client_firearm_phase( const Character &who )
{
    if( who.world() == nullptr || who.world()->mp_hooks() == nullptr ) {
        return ccb::sim::session::FirearmViewPhase::inactive;
    }
    return who.world()->mp_hooks()->client_firearm_phase( *who.world() );
}

bool has_pending_choice( const ccb::sim::WorldRuntime *const rt ) noexcept
{
    const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( rt );
    return cs != nullptr && cs->has_pending_choice();
}

void restore_view_offset( Character &who, const tripoint_rel_ms &initial_offset )
{
    Character *const player_character = who.world() != nullptr ? who.world()->primary_avatar() :
                                        nullptr;
    if( player_character == nullptr || &who != player_character ) {
        return;
    }
    const bool changed_z = player_character->mind().view_offset.z() != initial_offset.z();
    player_character->mind().view_offset = initial_offset;
    if( changed_z ) {
        map &bubble_map = target_map( *player_character );
        bubble_map.invalidate_map_cache( player_character->mind().view_offset.z() );
        ccb::sim::session::invalidate_main_ui();
    }
}

bool handle_remote_firearm_turn( player_activity &act, Character &who, ccb::sim::WorldRuntime *rt )
{
    const ccb::sim::session::FirearmViewPhase remote_phase = actor_client_firearm_phase( who );
    if( !actor_is_client_mode( who ) ||
        remote_phase == ccb::sim::session::FirearmViewPhase::inactive ) {
        return false;
    }
    if( remote_phase == ccb::sim::session::FirearmViewPhase::preparing ) {
        if( rt != nullptr && rt->mp_hooks() != nullptr ) {
            const tripoint_bub_ms pos = who.pos_bub();
            rt->mp_hooks()->client_request_firearm(
                *rt, ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() }, "prepare" );
        }
        return true;
    }
    if( remote_phase == ccb::sim::session::FirearmViewPhase::pending ) {
        who.set_moves( 0 );
        return true;
    }
    if( remote_phase == ccb::sim::session::FirearmViewPhase::finished ||
        remote_phase == ccb::sim::session::FirearmViewPhase::rejected ) {
        act.moves_left = 0;
        return true;
    }
    return false;
}
} // namespace

aim_activity_actor aim_activity_actor::use_wielded( bool sweeping )
{
    aim_activity_actor actor;
    actor.sweeping = sweeping;
    return actor;
}

aim_activity_actor aim_activity_actor::reaim_turret( int64_t vehicle_id, int64_t gun_id )
{
    aim_activity_actor actor;
    actor.turret_vehicle_id = vehicle_id;
    actor.turret_gun_id = gun_id;
    return actor;
}

aim_activity_actor aim_activity_actor::use_bionic( const item &fake_gun, unsigned int uid )
{
    aim_activity_actor act = aim_activity_actor();
    act.fake_weapon = fake_gun;
    act.bionic_uid = uid;
    act.bionic_weapon_source = fake_gun.uid().get_value();
    return act;
}

aim_activity_actor aim_activity_actor::use_mutation( const item &fake_gun )
{
    aim_activity_actor act = aim_activity_actor();
    act.fake_weapon = fake_gun;
    return act;
}

void aim_activity_actor::start( player_activity &act, Character &who )
{
    if( !initial_view_offset_captured ) {
        initial_view_offset = who.mind().view_offset;
        initial_view_offset_captured = true;
    }
    // Time spent on aiming is determined on the go by the player.
    act.moves_total = 1;
    act.moves_left = 1;
    if( turret_vehicle_id != 0 ) {
        return;
    }
    item_location weapon = get_weapon( who );
    if( !weapon ) {
        aborted = true;
        act.set_to_null();
        return;
    }
    item &it = *weapon.get_item();

    if( sweeping && actor_is_client_mode( who ) ) {
        aborted = true;
        act.set_to_null();
        return;
    }
    ccb::sim::WorldRuntime *const rt = who.world();
    if( rt != nullptr && rt->mp_hooks() != nullptr &&
        rt->mp_hooks()->client_uses_firearm_intents( *rt, it ) ) {
        rt->mp_hooks()->client_start_firearm_activity( *rt, bionic_uid );
        const tripoint_bub_ms pos = who.pos_bub();
        rt->mp_hooks()->client_request_firearm(
            *rt, ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() }, "prepare" );
    } else if( !check_gun_ability_to_shoot( who, it ) ) {
        aborted = true;
        finish( act, who );
    }
}

bool aim_activity_actor::check_gun_ability_to_shoot( Character &who, item &it )
{
    return prepare_gun_to_fire( who, it );
}

void aim_activity_actor::do_turn( player_activity &act, Character &who )
{
    map &here = target_map( who );

    if( who.world() == nullptr || &who != who.world()->primary_avatar() ) {
        debugmsg( "ACT_AIM not implemented for NPCs" );
        aborted = true;
        act.moves_left = 0;
        return;
    }
    if( sweeping && actor_is_client_mode( who ) ) {
        aborted = true;
        act.moves_left = 0;
        return;
    }
    ccb::sim::WorldRuntime *const rt = who.world();
    Character &you = *rt->primary_avatar();

    if( turret_vehicle_id != 0 ) {
        // Direct fire uses the verified vehicle-control command, which requires no active activity.
        act.set_to_null();
        const tripoint_abs_ms position = who.pos_abs();
        const optional_vpart_position at = here.veh_at( position );
        if( at && at->vehicle().uid().get_value() == turret_vehicle_id &&
            options_manager::get_option<bool>( rt->options(), "AIM_AFTER_FIRING" ) &&
            !actor_is_client_mode( who ) ) {
            vehicle &veh = at->vehicle();
            const turret_data turret = ccb::domains::vehicles::interaction::turret_query( veh,  position );
            if( turret && turret.base()->uid().get_value() == turret_gun_id ) {
                use_vehicle_turrets( who, here, veh, position, "fire_direct", false, false, true );
            }
        }
        return;
    }

    if( handle_remote_firearm_turn( act, who, rt ) ) {
        return;
    }
    if( rt != nullptr && rt->mp_hooks() != nullptr ) {
        rt->mp_hooks()->client_apply_firearm_preview( *rt, *this );
    }
    item_location weapon = get_weapon( who );
    if( !weapon || !avatar_action::can_fire_weapon( you, here, *weapon ) ) {
        aborted = true;
        act.moves_left = 0;
        return;
    }

    gun_mode gun = ccb::domains::items::gun_current_mode( *( weapon ) );
    // We need to make sure RAS weapon is loaded/reloaded in case the aim activity was temp. suspended
    // therefore the order of evaluation matters here
    if( gun->has_flag( flag_RELOAD_AND_SHOOT ) && !gun->ammo_remaining( ) && !reload_loc ) {
        if( !load_RAS_weapon( you ) ) {
            if( has_pending_choice( rt ) ) {
                return;
            }
            aborted = true;
            act.moves_left = 0;
            return;
        }
    }

    if( gun->has_flag( json_flag_ALWAYS_AIMED ) ) {
        you.body_state().recoil = 0;
    }

    ccb::sim::session::temp_exit_fullscreen();
    target_handler::trajectory trajectory = target_handler::mode_fire( you, *this );
    ccb::sim::session::reenter_fullscreen();

    if( aborted ) {
        act.moves_left = 0;
    } else {
        if( !trajectory.empty() ) {
            fin_trajectory = trajectory;
            act.moves_left = 0;
        }

        // Allow interrupting activity only during 'aim and fire'.
        // Prevents '.' key for 'aim for 10 turns' from conflicting with '.' key for 'interrupt activity'
        // in case of high input lag (curses, sdl sometimes...), but allows to interrupt aiming
        // if a bug happens / stars align to cause an endless aiming loop.
        act.interruptable_with_kb = action != "AIM";
    }
}

void aim_activity_actor::finish( player_activity &act, Character &who )
{
    map &here = target_map( who );

    ccb::sim::WorldRuntime *const rt = who.world();
    const bool remote = actor_is_client_mode( who ) &&
                        actor_client_firearm_phase( who ) !=
                        ccb::sim::session::FirearmViewPhase::inactive;
    if( remote &&
        actor_client_firearm_phase( who ) == ccb::sim::session::FirearmViewPhase::rejected ) {
        aborted = true;
    }
    if( remote && rt != nullptr && rt->mp_hooks() != nullptr && aborted ) {
        rt->mp_hooks()->client_cancel_firearm_activity( *rt, should_unload_RAS );
    }
    on_out_of_scope finish_client_view( [&]() {
        if( remote && rt != nullptr && rt->mp_hooks() != nullptr ) {
            rt->mp_hooks()->client_finish_firearm_activity( *rt );
        }
    } );
    item_location weapon = get_weapon( who );
    if( !weapon ) {
        act.set_to_null();
        if( remote && rt != nullptr && rt->mp_hooks() != nullptr && bionic_uid && !aborted ) {
            rt->mp_hooks()->client_cancel_firearm_activity( *rt, false );
        }
        restore_view( who );
        return;
    }
    if( aborted ) {
        if( !remote ) {
            unload_RAS_weapon( who );
        }
        if( reload_requested && rt != nullptr ) {
            // Reload the gun / select different arrows; keep ACT_AIM alive while
            // a non-blocking ChoiceSession ammo prompt is pending.
            const tripoint_rel_ms saved_view_offset = initial_view_offset;
            const std::size_t backlog_before = who.mind().backlog.size();
            const activity_id prev_id = act.id();
            ccb::domains::game::reload_wielded( *rt, true );
            if( has_pending_choice( rt ) ) {
                finish_client_view.cancel();
                return;
            }
            const bool replaced = who.mind().activity && who.mind().activity.id() != prev_id;
            if( replaced && who.mind().backlog.size() > backlog_before ) {
                who.mind().backlog.pop_front();
            } else if( !replaced ) {
                act.set_to_null();
            }
            restore_view_offset( who, saved_view_offset );
            return;
        }
        act.set_to_null();
        restore_view( who );
        return;
    }
    act.set_to_null();

    gun_mode gun = ccb::domains::items::gun_current_mode( *( weapon ) );
    if( !remote ) {
        if( sweeping && sweep_end && !fin_trajectory.empty() ) {
            ccb::domains::character::fire_gun_sweep( who,  here, { fin_trajectory.back(), here.get_bub( *sweep_end ), sweep_speed },
                    gun, std::numeric_limits<int>::max(), false );
        } else if( !sweeping ) {
            who.fire_gun( here, fin_trajectory.back(), gun, reload_loc, burst_rounds );
        }
    }

    if( sweeping ||
        !options_manager::get_option<bool>( who.world() != nullptr ? who.world()->options() : nullptr,
                                            "AIM_AFTER_FIRING" ) ||
        ccb::domains::items::has_fault_of_type( *( weapon.get_item() ),  gun_mechanical_simple ) ) {
        if( remote && rt != nullptr && rt->mp_hooks() != nullptr && bionic_uid ) {
            rt->mp_hooks()->client_cancel_firearm_activity( *rt, false );
        }
        restore_view( who );
        return;
    }

    // re-enter aiming UI with same parameters
    aim_activity_actor aim_actor;
    aim_actor.abort_if_no_targets = true;
    aim_actor.fake_weapon = this->fake_weapon;
    aim_actor.bionic_uid = bionic_uid;
    aim_actor.bionic_weapon_source = bionic_weapon_source;
    aim_actor.initial_view_offset = this->initial_view_offset;
    aim_actor.initial_view_offset_captured = this->initial_view_offset_captured;

    // if invalid target or it's dead - reset it so a new one is acquired
    shared_ptr_fast<Creature> last_target = who.mind().last_target.lock();
    if( !last_target || last_target->is_dead_state() ) {
        who.mind().last_target.reset();
    }
    if( remote && rt != nullptr && rt->mp_hooks() != nullptr ) {
        rt->mp_hooks()->client_finish_firearm_activity( *rt );
        finish_client_view.cancel();
    }
    who.assign_activity( aim_actor );
}

void aim_activity_actor::canceled( player_activity &/*act*/, Character &who )
{
    if( turret_vehicle_id != 0 ) {
        return;
    }
    ccb::sim::WorldRuntime *const rt = who.world();
    const bool client_mode = actor_is_client_mode( who );
    if( client_mode && rt != nullptr && rt->mp_hooks() != nullptr ) {
        if( actor_client_firearm_phase( who ) != ccb::sim::session::FirearmViewPhase::inactive ) {
            rt->mp_hooks()->client_cancel_firearm_activity( *rt, should_unload_RAS );
        }
        rt->mp_hooks()->client_finish_firearm_activity( *rt );
    }
    if( !client_mode ) {
        unload_RAS_weapon( who );
    }
    restore_view( who );
}

void aim_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "fake_weapon", fake_weapon );
    if( turret_vehicle_id != 0 ) {
        jsout.member( "turret_vehicle_id", turret_vehicle_id );
        jsout.member( "turret_gun_id", turret_gun_id );
    }
    jsout.member( "bionic_uid", bionic_uid );
    jsout.member( "bionic_weapon_source", bionic_weapon_source );
    jsout.member( "fin_trajectory", fin_trajectory );
    if( burst_rounds != 0 ) {
        jsout.member( "burst_rounds", burst_rounds );
    }
    if( sweeping ) {
        jsout.member( "sweeping", sweeping );
        jsout.member( "sweep_end", sweep_end );
        jsout.member( "sweep_speed", sweep_speed );
    }
    jsout.member( "action", action );
    jsout.member( "aif_duration", aif_duration );
    jsout.member( "aiming_at_critter", aiming_at_critter );
    jsout.member( "snap_to_target", snap_to_target );
    jsout.member( "reload_loc", reload_loc );
    jsout.member( "shifting_view", shifting_view );
    jsout.member( "initial_view_offset", initial_view_offset );
    jsout.member( "aborted", aborted );
    jsout.member( "reload_requested", reload_requested );
    jsout.member( "abort_if_no_targets", abort_if_no_targets );
    jsout.member( "should_unload_RAS", should_unload_RAS );

    jsout.end_object();
}

std::unique_ptr<activity_actor> aim_activity_actor::deserialize( JsonValue &jsin )
{
    aim_activity_actor actor = aim_activity_actor();

    JsonObject data = jsin.get_object();

    data.read( "fake_weapon", actor.fake_weapon );
    data.read( "turret_vehicle_id", actor.turret_vehicle_id );
    data.read( "turret_gun_id", actor.turret_gun_id );
    data.read( "bionic_uid", actor.bionic_uid );
    actor.bionic_weapon_source = data.has_member( "bionic_weapon_source" ) ?
                                 data.get_int64( "bionic_weapon_source" ) :
                                 actor.fake_weapon ? actor.fake_weapon->uid().get_value() : 0;
    data.read( "fin_trajectory", actor.fin_trajectory );
    actor.burst_rounds = data.get_int( "burst_rounds", 0 );
    data.read( "sweeping", actor.sweeping );
    data.read( "sweep_end", actor.sweep_end );
    data.read( "sweep_speed", actor.sweep_speed );
    data.read( "action", actor.action );
    data.read( "aif_duration", actor.aif_duration );
    data.read( "aiming_at_critter", actor.aiming_at_critter );
    data.read( "snap_to_target", actor.snap_to_target );
    data.read( "reload_loc", actor.reload_loc );
    data.read( "shifting_view", actor.shifting_view );
    data.read( "initial_view_offset", actor.initial_view_offset );
    actor.initial_view_offset_captured = true;
    data.read( "aborted", actor.aborted );
    data.read( "reload_requested", actor.reload_requested );
    data.read( "abort_if_no_targets", actor.abort_if_no_targets );
    data.read( "should_unload_RAS", actor.should_unload_RAS );

    return actor.clone();
}

item_location aim_activity_actor::get_weapon( Character &who )
{
    if( fake_weapon ) {
        if( bionic_uid ) {
            const item *installed = who.world() != nullptr && who.world()->mp_hooks() != nullptr
                                    ? who.world()->mp_hooks()->bionic_firearm_source( who, bionic_uid )
                                    : nullptr;
            if( !installed || installed->uid().get_value() != bionic_weapon_source ) {
                return item_location();
            }
        }
        return item_location( who, &*fake_weapon );
    }
    return who.get_wielded_item();
}

void aim_activity_actor::update_bionic_weapon( unsigned int uid, const item &weapon )
{
    if( bionic_uid == uid && fake_weapon ) {
        fake_weapon = weapon;
    }
}

void aim_activity_actor::restore_view( Character &who ) const
{
    restore_view_offset( who, initial_view_offset );
}

bool aim_activity_actor::load_RAS_weapon( Character &you )
{
    // TODO: use activity for fetching ammo and loading weapon
    item_location weapon = get_weapon( you );
    gun_mode gun = ccb::domains::items::gun_current_mode( *( weapon ) );
    // selected gun_mode might come from a gunmod
    item_location used_gun = &*gun != &*weapon ? item_location( weapon, &*gun ) : weapon;
    const auto ammo_location_is_valid = [&]() -> bool {
        if( !you.inventory_state().ammo_location )
        {
            return false;
        }
        if( !ccb::domains::items::can_reload_with( *( gun ),  *you.inventory_state().ammo_location.get_item(), false ) )
        {
            return false;
        }
        if( square_dist( you.pos_abs(), you.inventory_state().ammo_location.pos_abs() ) > 1 )
        {
            return false;
        }
        return true;
    };
    item::reload_option opt = ammo_location_is_valid() ? item::reload_option( &you, weapon,
                              you.inventory_state().ammo_location,
                              item::reload_option::POCKET_FALLBACK ) : you.select_ammo( used_gun );
    if( !opt ) {
        // Menu canceled
        return false;
    }


    reload_loc = opt.ammo;
    return true;
}

void aim_activity_actor::unload_RAS_weapon( Character &you )
{
    item_location weapon = get_weapon( you );
    if( !weapon || !should_unload_RAS ) {
        return;
    }

    gun_mode gun = ccb::domains::items::gun_current_mode( *( weapon ) );
    if( gun->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        if( gun->ammo_remaining( ) ) {
            unload_ready_ranged_ammo( you, *gun );
        }
    }
}

void gunmod_remove_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves_total;
    act.moves_left = moves_total;
}

static bool transfer_gun_attachment( Character &who, const item_location &gun,
                                     item_location attachment )
{
    if( !gun || !attachment ) {
        return false;
    }
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return false;
    }
    if( ccb::domains::character::can_pickWeight( who, *attachment, false ) &&
        ccb::domains::character::try_add_impl( who, *attachment, gun.get_item(),
                attachment.get_item(), !who.has_wield_conflicts( *attachment ), false, &attachment ) ) {
        return true;
    }
    if( !lifetime || !attachment ) {
        return !attachment;
    }
    map &here = target_map( who );
    const tripoint_bub_ms tile = who.pos_bub( here );
    if( !ccb::domains::maps::is_safe_item_drop_tile( here, tile ) ) {
        return false;
    }
    const int quantity = attachment->count();
    return ccb::domains::maps::transfer_item_or_charges( here, tile, attachment, *attachment, who ) ==
           quantity;
}

static std::vector<item_location> displaced_attachment_contents( item_location &gun,
        const item &mod )
{
    std::vector<item_location> contents;
    if( !mod.type->mod || mod.type->mod->add_pockets.empty() ) {
        return contents;
    }
    const std::vector<item *> mods = ccb::domains::items::gunmods( *gun );
    const size_t remaining_copies = static_cast<size_t>( std::count_if( mods.begin(), mods.end(),
    [&mod]( const item * installed ) {
        return installed != &mod && installed->type == mod.type;
    } ) );
    for( const pocket_data &data : mod.type->mod->add_pockets ) {
        const std::vector<item_pocket *> pockets = ccb::domains::items::get_pockets( *gun,
        [&data]( const item_pocket & pocket ) {
            return pocket.get_pocket_data() == &data;
        } );
        for( size_t index = remaining_copies; index < pockets.size(); ++index ) {
            for( item *stored : pockets[index]->all_items_top() ) {
                contents.emplace_back( gun, stored );
            }
        }
    }
    return contents;
}

static void remove_gun_attachment( Character &who, item_location gun, item_location mod )
{
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return;
    }
    if( !mod->has_flag( flag_BRASS_CATCHER ) && mod->ammo_remaining() > 0 &&
        ( !ccb::domains::character::unload( who, mod, true ) || !lifetime || !gun || !mod ||
          mod->ammo_remaining() > 0 ) ) {
        return;
    }
    for( const item_location &stored : displaced_attachment_contents( gun, *mod ) ) {
        if( !transfer_gun_attachment( who, gun, stored ) || !lifetime || !gun || !mod ) {
            return;
        }
    }
    const std::string mod_name = mod->tname();
    if( !transfer_gun_attachment( who, gun, mod ) ) {
        if( lifetime ) {
            who.add_msg_if_player( m_warning, _( "There is no room for the removed %s." ), mod_name );
        }
        return;
    }
    if( lifetime && gun ) {
        ccb::domains::items::gun_set_mode( *gun, gun_mode_DEFAULT );
        gun->on_contents_changed();
        who.add_msg_if_player( _( "You remove your %1$s from your %2$s." ), mod_name, gun->tname() );
    }
}

void gunmod_remove_activity_actor::finish( player_activity &act, Character &who )
{
    const bool show_menu = reopen_menu;
    const std::int64_t uid = gunmod_uid;
    item_location gun_location = gun;
    const character_action_guard lifetime( who );
    act.set_to_null();
    if( !lifetime || !gun_location ) {
        return;
    }
    const std::vector<item *> mods = ccb::domains::items::gunmods( *gun_location );
    const auto selected = std::find_if( mods.begin(), mods.end(), [uid]( const item * mod ) {
        return uid > 0 && mod->uid().get_value() == uid;
    } );
    if( uid <= 0 ) {
        who.add_msg_if_player( m_info, _( "Please select the gun modification to remove again." ) );
    } else if( selected == mods.end() ) {
        who.add_msg_if_player( m_info, _( "The selected gun modification is no longer available." ) );
    } else {
        const std::string denial = gunmod_ui::removal_denial( *gun_location, **selected );
        if( denial.empty() ) {
            remove_gun_attachment( who, gun_location, item_location( gun_location, *selected ) );
        } else {
            who.add_msg_if_player( m_info, "%s", denial );
        }
    }
    if( lifetime && show_menu && gun_location && who.world() != nullptr ) {
        ccb::domains::character::WorldUiSessionState &ui = ccb::domains::character::world_ui_session(
                    *who.world() );
        ui.reopen_gunmod_loc = gun_location;
        ui.reopen_gunmod_wait = true;
    }
}

void gunmod_remove_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves_total", moves_total );
    jsout.member( "gun", gun );
    jsout.member( "gunmod_uid", gunmod_uid );
    jsout.member( "reopen_menu", reopen_menu );

    jsout.end_object();
}

std::unique_ptr<activity_actor> gunmod_remove_activity_actor::deserialize( JsonValue &jsin )
{
    gunmod_remove_activity_actor actor( 0, item_location(), 0 );

    JsonObject data = jsin.get_object();

    data.read( "moves_total", actor.moves_total );
    data.read( "gun", actor.gun );
    data.read( "gunmod_uid", actor.gunmod_uid );
    static_cast<void>( data.get_member_opt( "gunmod" ) );
    data.read( "reopen_menu", actor.reopen_menu );

    return actor.clone();
}

