#include "legacy_frontends/input/avatar_action_ui.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/movement/grappling.h"
#include "domains/movement/movement_system.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_location.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output_ui.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_melee.h"
#include "session/multiplayer/mp_unload.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "domains/combat/ranged.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/character/char_movement_ops.h"

namespace ccb::legacy_frontends::input
{
namespace
{

const json_character_flag json_flag_WATERWALKING( "WATERWALKING" );

} // namespace

std::optional<walk_move_choices> query_walk( avatar &you, map &m, const tripoint_rel_ms &d )
{
    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const character_action_guard lifetime( you );
    if( !lifetime || !g->check_safe_mode_allowed() || d.z() != 0 ||
        std::abs( d.x() ) > 1 || std::abs( d.y() ) > 1 || d == tripoint_rel_ms::zero ) {
        return std::nullopt;
    }
    const tripoint_abs_ms origin = you.pos_abs();
    tripoint_bub_ms destination = you.pos_bub( m ) + d;
    if( !m.inbounds( destination ) ) {
        return std::nullopt;
    }
    if( m.has_flag( ter_furn_flag::TFLAG_RAMP_UP, destination ) ) {
        destination.z() += 1;
    } else if( m.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, destination ) ) {
        destination.z() -= 1;
    }
    if( !m.inbounds( destination ) ) {
        return std::nullopt;
    }
    walk_move_choices choices;
    choices.destination = m.get_abs( destination );
    const ter_id terrain = m.ter( destination );
    const furn_id furniture = m.furn( destination );
    const auto unchanged = [&]() {
        return lifetime && you.pos_abs() == origin && m.inbounds( *choices.destination ) &&
               m.ter( m.get_bub( *choices.destination ) ) == terrain &&
               m.furn( m.get_bub( *choices.destination ) ) == furniture;
    };
    const std::vector<tripoint_abs_ms> targets = {
        *choices.destination,
        m.get_abs( you.pos_bub( m ) + you.body_state().grab_point )
    };
    for( const auto &target : targets ) {
        const optional_vpart_position vp = m.veh_at( m.get_bub( target ) );
        if( !vp || !vp->vehicle().has_owner() || vp->vehicle().is_owned_by( you ) ||
            choices.permits_theft( vp->vehicle() ) ) {
            continue;
        }
        const int64_t identity = vp->vehicle().uid().get_value();
        const std::string owner = vp->vehicle().get_owner_name();
        const std::string theft_msg = string_format(
                                          _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                                          owner );
        if( !menus::confirm_yn( "avatar_action::query_walk_theft", theft_msg ) || !unchanged() ) {
            return std::nullopt;
        }
        const optional_vpart_position current = m.veh_at( m.get_bub( target ) );
        if( !current || current->vehicle().uid().get_value() != identity ) {
            return std::nullopt;
        }
        choices.allow_theft = true;
        choices.theft_vehicles.push_back( identity );
    }
    const optional_vpart_position from = m.veh_at( you.pos_bub( m ) );
    const bool dive_from_vehicle = from && std::abs( from->vehicle().velocity ) > 100 &&
                                   !m.veh_at( destination );
    if( dive_from_vehicle ) {
        choices.allow_dismount = menus::confirm_yn(
                                     "avatar_action::query_walk_dismount",
                                     _( "Dive from moving vehicle?" ) );
        if( !choices.allow_dismount || !unchanged() ) {
            return std::nullopt;
        }
    }
    const bool swimming = m.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, destination ) &&
                          m.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, destination ) &&
                          !m.has_flag_furn( "BRIDGE", destination ) && !m.veh_at( destination ) &&
                          !you.has_flag( json_flag_WATERWALKING );
    if( swimming ) {
        const bool already_swimming = !from &&
                                      m.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, you.pos_bub( m ) ) &&
                                      m.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, you.pos_bub( m ) );
        choices.allow_swimming = already_swimming ||
                                 menus::run_with_interactive_choices(
        g->runtime(), [&]() {
            return ccb::domains::movement::confirm_water_affect_items_for( you );
        } );
        if( !choices.allow_swimming || !unchanged() ) {
            return std::nullopt;
        }
    } else {
        auto dangers = g->get_dangerous_tile( you, destination );
        if( !dangers.empty() ) {
            const std::string policy = get_option<std::string>( "DANGEROUS_TERRAIN_WARNING_PROMPT" );
            const move_mode_id mode = ccb::domains::character::can_switch_to( you,
                                      ccb::domains::character::get_desired_move_mode( you ) ) ?
                                      ccb::domains::character::get_desired_move_mode( you ) : you.current_movement_mode();
            if( ( ( policy == "RUNNING" || policy == "NEVER" ) &&
                  mode->type() != move_mode_type::RUNNING ) ||
                ( policy == "CROUCHING" && mode->type() != move_mode_type::CROUCHING ) ) {
                you.add_msg_if_player( m_warning,
                                       _( "Change movement mode before entering dangerous terrain." ) );
                return std::nullopt;
            }
            choices.allow_danger = policy == "NEVER" ||
            menus::run_with_interactive_choices( g->runtime(), [&]() {
                return g->prompt_dangerous_tile( you, destination, &dangers );
            } );
            if( !choices.allow_danger ) {
                return std::nullopt;
            }
        }
    }
    return unchanged() ? std::optional<walk_move_choices>( choices ) : std::nullopt;
}

namespace
{

void execute_targeted_active_technique( avatar &you, map &m, const matec_id &technique )
{
    const auto eligible_target = [&you, &m, &technique]( const tripoint_bub_ms & p ) {
        Creature *const target = get_creature_tracker().creature_at( p, true );
        return target && target != &you && !target->is_dead_state() && you.sees( m, *target ) &&
               technique->activation_allowed( you, "target", target );
    };
    const int range = ccb::domains::character::active_technique_range( you, technique );
    if( range <= 1 ) {
        const auto pts = m.points_in_radius( you.pos_bub( m ), 1 );
        const bool has_target = std::any_of( pts.begin(), pts.end(), eligible_target );
        if( !has_target ) {
            add_msg( m_info, _( "No eligible creature is adjacent." ) );
            return;
        }
    }
    std::optional<tripoint_bub_ms> target_pos;
    if( range > 1 ) {
        const target_handler::trajectory trajectory = menus::run_with_interactive_choices(
        g->runtime(), [&]() {
            return target_handler::mode_select_only( you, range );
        } );
        if( !trajectory.empty() ) {
            target_pos = trajectory.back();
        }
    } else {
        target_pos = ::choose_adjacent_highlight(
                         m, _( "Use the technique on whom?" ), _( "No eligible creature is adjacent." ),
                         eligible_target, false, false );
    }
    if( !target_pos || !eligible_target( *target_pos ) ) {
        return;
    }
    Creature *const target = get_creature_tracker().creature_at( *target_pos, true );
    if( !target ) {
        return;
    }
    if( const monster *const creature = target->as_monster() ) {
        const bool ok = menus::run_with_interactive_choices( g->runtime(), [&]() {
            return avatar_action::confirm_non_hostile_melee_attack( you, *creature );
        } );
        if( !ok ) {
            return;
        }
    }
    if( const npc *const person = target->as_npc();
        person && !person->is_enemy() &&
        !menus::confirm_yn(
            "avatar_action::use_active_technique_npc",
            string_format( _( "Really use %1$s on the non-hostile %2$s?" ),
                           technique->name.translated(), person->disp_name() ) ) ) {
        return;
    }
    if( cata_mp::is_client_mode() ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            cata_mp::client_request_melee( *target_pos, cata_mp::melee_action::technique, technique );
        } );
        return;
    }
    if( !ccb::domains::character::try_break_relax_gas(
            you, _( "Your willpower asserts itself, and so do you!" ),
            _( "You're too pacified to strike anything." ) ) ) {
        return;
    }
    const bool used = menus::run_with_interactive_choices( g->runtime(), [&]() {
        return ccb::domains::character::use_active_technique( you, *target, technique );
    } );
    if( !used ) {
        add_msg( m_info, _( "You cannot use that technique on this target right now." ) );
    }
}

} // namespace

void active_technique( avatar &you, map &m )
{
    if( you.is_mounted() && you.body_state().mounted_creature &&
        you.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
        add_msg( m_info, _( "You cannot use an active technique while piloting a mech." ) );
        return;
    }
    const std::vector<matec_id> available = ccb::domains::character::active_techniques( you, true );
    if( available.empty() ) {
        add_msg( m_info,
                 _( "You have no active techniques available with your current style and weapon." ) );
        return;
    }

    uilist menu;
    menu.title = _( "Use which active technique?" );
    menu.desc_enabled = true;
    menu.hilight_disabled = true;
    for( size_t i = 0; i < available.size(); ++i ) {
        const matec_id technique = available[i];
        const ret_val<void> status = ccb::domains::character::active_technique_availability( you,
                                     technique );
        const bool is_charge = technique == tec_mounted_charge || technique == tec_wild_charge;
        bool enabled = status.success() && ( !is_charge ||
                                             ( !cata_mp::is_client_mode() &&
                                               avatar_action::mounted_charge_available(
                                                       you, technique == tec_wild_charge ) ) );
        const std::string state = status.success() ? _( "Ready" ) : status.str();
        std::string description = technique->get_description( &you );
        while( !description.empty() && description.back() == '\n' ) {
            description.pop_back();
        }
        if( !description.empty() ) {
            description += '\n';
        }
        description += state;
        if( !technique->grapple_action.empty() ) {
            enabled = enabled && technique->activation_allowed( you, "start" );
            if( you.has_effect( technique->grapple_cooldown_effect() ) ) {
                const effect &cooldown = you.get_effect( technique->grapple_cooldown_effect() );
                description += string_format( _( "\nRecovering: %s remaining.\n" ),
                                              to_string( cooldown.get_duration() ) );
            }
        }
        menu.addentry_desc( static_cast<int>( i ), enabled, MENU_AUTOASSIGN,
                            technique->name.translated() + "  [" + state + "]", description );
    }
    menu.query();
    if( menu.ret < 0 || static_cast<size_t>( menu.ret ) >= available.size() ) {
        return;
    }
    const matec_id technique = available[menu.ret];
    if( technique == tec_mounted_charge || technique == tec_wild_charge ) {
        const bool body_charge = technique == tec_wild_charge;
        menus::run_with_interactive_choices( g->runtime(), [&]() {
            avatar_action::mounted_charge( you, body_charge );
        } );
        return;
    }
    if( technique->targets_position() ) {
        if( cata_mp::is_client_mode() ) {
            add_msg( m_info, _( "Position techniques are not available to remote players yet." ) );
            return;
        }
        const auto eligible_position = [&you, &technique]( const tripoint_bub_ms & position ) {
            return ccb::domains::character::can_use_active_technique_at( you, position, technique );
        };
        const std::optional<tripoint_bub_ms> position = ::choose_adjacent_highlight(
                    m, _( "Use the technique where?" ), _( "No eligible position is adjacent." ),
                    eligible_position, false, false );
        if( position && eligible_position( *position ) &&
            ccb::domains::character::try_break_relax_gas(
                you, _( "Your willpower asserts itself, and so do you!" ),
                _( "You're too pacified to strike anything." ) ) &&
        !menus::run_with_interactive_choices( g->runtime(), [&]() {
        return ccb::domains::character::use_active_technique( you, *position, technique );
        } ) ) {
            add_msg( m_info, _( "You cannot use that technique at this position right now." ) );
        }
        return;
    }
    execute_targeted_active_technique( you, m, technique );
}

void unload( avatar &you )
{
    std::pair<item_location, bool> ret = game_menus::inv::unload( you );
    if( !ret.first ) {
        add_msg( _( "Never mind." ) );
        return;
    }

    if( ret.second || !ret.first->is_container() ) {
        if( cata_mp::is_client_mode() ) {
            menus::run_with_interactive_choices( g->runtime(), [&]() {
                cata_mp::client_select_unload( ret.first );
            } );
        } else {
            menus::run_with_interactive_choices( g->runtime(), [&]() {
                ccb::domains::character::unload( you, ret.first );
            } );
        }
    } else {
        item_location new_container = g->inv_map_splice(
        [&you]( const item_location & it ) {
            return it->is_container() && !it->is_corpse() &&
                   ccb::domains::character::rate_action_insert( you, it ) == hint_rating::good;
        }, _( "Insert item" ), 1, _( "You have no container to insert items." ) );

        if( !new_container ) {
            add_msg( _( "Never mind." ) );
            return;
        }
        if( cata_mp::is_client_mode() ) {
            menus::run_with_interactive_choices( g->runtime(), [&]() {
                cata_mp::client_select_unload( ret.first, new_container );
            } );
        } else {
            menus::run_with_interactive_choices( g->runtime(), [&]() {
                ccb::domains::character::unload( you, ret.first, false, new_container );
            } );
        }
    }
}

void use_item_interactive( Character &you )
{
    item_location loc = game_menus::inv::use();
    if( !loc ) {
        add_msg( _( "Never mind." ) );
        return;
    }
    menus::run_with_interactive_choices( g->runtime(), [&]() {
        avatar_action::use_item( you, loc );
    } );
}

void plthrow_interactive( avatar &you )
{
    if( ccb::domains::grappling::holding( you ) ) {
        menus::run_with_interactive_choices( g->runtime(), [&]() {
            avatar_action::plthrow( you, item_location() );
        } );
        return;
    }
    item_location loc = game_menus::inv::titled_menu(
                            you, _( "Throw item" ), _( "You don't have any items to throw." ) );
    if( !loc ) {
        add_msg( _( "Never mind." ) );
        return;
    }
    menus::run_with_interactive_choices( g->runtime(), [&]() {
        avatar_action::plthrow( you, loc );
    } );
}

} // namespace ccb::legacy_frontends::input
