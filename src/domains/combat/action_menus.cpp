#define MP_ENABLED


#include "combat_internal.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/prompts/inventory_prompt_port.h"

#include <coordinates.h>
#include <creature.h>
#include <enums.h>
#include <item_location.h>
#include <item_source.h>
#include <map_scale_constants.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <safe_reference.h>
#include <type_id.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "action.h"
#include "activity_actor_definitions.h"
#include "android_ui_mode.h" // IWYU pragma: keep
#include "auto_note.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bodygraph.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "catacharset.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "construction.h"
#include "creature_tracker.h"
#include "debug.h"
#include "diary.h"
#include "distraction_manager.h"
#include "do_turn.h"
#include "domains/character/character_actions.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "flag.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "gamemode.h"
#include "grab.h"
#include "gun_mode.h"
#include "hauling.h"
#include "help.h"
#include "input_enums.h"
#include "itype.h"
#include "iuse.h"
#include "sim/prompts/combat_prompt_port.h"
#include "level_cache.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "melee.h"
#include "mapsharing.h"
#include "math_parser_diag_value.h"
#include "mdarray.h"
#include "messages.h"
#include "monster.h"
#include "move_mode.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "ret_val.h"
#include "point.h"
#include "profiling.h"
#include "radio_car_control.h"
#include "ranged.h"
#include "rng.h"
#include "safemode_ui.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "walking.h"
#include "sleep.h"
#include "sling.h"
#include "sounds.h"
#include "string_formatter.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "worldfactory.h"

#include "mp_client_conn.h"
#include "mp_equipment.h"
#include "mp_gamestate.h"
#include "mp_melee.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

enum class direction : unsigned int;

static const efftype_id effect_stunned( "stunned" );
static const flag_id json_flag_ALLOWS_REMOTE_USE( "ALLOWS_REMOTE_USE" );
static const flag_id json_flag_NO_UNLOAD( "NO_UNLOAD" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const json_character_flag json_flag_HANDS_CANNOT_USE_FIREARMS( "HANDS_CANNOT_USE_FIREARMS" );
static const json_character_flag json_flag_SUBTLE_SPELL( "SUBTLE_SPELL" );
static const json_character_flag
json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS( "TEMPORARY_SHAPESHIFT_NO_HANDS" );
static const quality_id qual_CUT( "CUT" );
static const trait_id trait_BRAWLER( "BRAWLER" );
static const trait_id trait_GUNSHY( "GUNSHY" );

namespace ccb::internal::combat_split
{

void action_wear()
{
    avatar &player_character = get_avatar();
    item_location loc;
    ccb::sim::prompts::inv_wear_into( player_character, {}, loc );

    if( loc ) {
#ifdef MP_ENABLED
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_equipment( "wear", loc );
            return;
        }
#endif
        player_character.wear( loc );
    } else {
        add_msg( _( "Never mind." ) );
    }
}

void action_takeoff()
{
    avatar &player_character = get_avatar();
    item_location loc;
    ccb::sim::prompts::inv_take_off_into( loc );

    if( loc ) {
#ifdef MP_ENABLED
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_select_equipment( "takeoff", loc );
            return;
        }
#endif
        player_character.takeoff( loc.obtain( player_character ) );
    } else {
        add_msg( _( "Never mind." ) );
    }
}

void action_read()
{
    avatar &player_character = get_avatar();
    // Can read items from inventory or within one tile (including in vehicles)
    item_location loc;
    ccb::sim::prompts::inv_read_into( player_character, loc );

    if( loc ) {
        item the_book = *loc.get_item();
        if( avatar_action::check_stealing( get_player_character(), the_book ) ) {
            item_location parent_loc = loc.parent_item();
            if( loc->type->can_use( "learn_spell" ) ) {
                the_book.get_use( "learn_spell" )->call( &player_character, the_book, player_character.pos_bub() );
            } else if( loc.is_efile() ) {
                // obtain e-storage device if not allowed to use remotely
                if( !parent_loc->has_flag( json_flag_ALLOWS_REMOTE_USE ) ) {
                    parent_loc = parent_loc.obtain( player_character );
                    item *newit = ccb::domains::items::get_item_with( *(parent_loc),  [&]( const item & it ) {
                        return it.typeId() == the_book.typeId();
                    } );
                    loc = item_location( parent_loc, &*newit );
                }
                ccb::domains::character::read_book( player_character, loc, parent_loc );
            } else {
                if( ( parent_loc && parent_loc->has_flag( json_flag_NO_UNLOAD ) ) || loc.is_efile() ) {
                    debugmsg( "tried to get an item you shouldn't obtain." );
                }
                loc = loc.obtain( player_character );
                ccb::domains::character::read_book( player_character, loc );
            }
        }
    } else {
        add_msg( _( "Never mind." ) );
    }
}

} // namespace ccb::internal::combat_split

// Perform a reach attack
static void reach_attack( avatar &you )
{
    ccb::sim::session::temp_exit_fullscreen();

    target_handler::trajectory traj;
    if( you.get_wielded_item() ) {
        traj = target_handler::mode_reach( you, you.get_wielded_item() );
    } else {
        traj = target_handler::mode_unarmed_reach( you );
    }

    if( !traj.empty() ) {
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_request_melee( traj.back(), cata_mp::melee_action::reach );
        } else {
            ccb::domains::character::reach_attack( you,  traj.back() );
        }
    }
    ccb::sim::session::reenter_fullscreen();
}

namespace ccb::internal::combat_split
{

void action_fire( bool sweeping )
{
    avatar &you = get_avatar();
    map &here = get_map();

    if( you.has_flag( json_flag_CANNOT_ATTACK ) ) {
        add_msg( m_info, _( "You are incapable of attacking!" ) );
        return;
    }

    item_location weapon = you.get_wielded_item();
    if( sweeping && cata_mp::is_client_mode() ) {
        add_msg( m_info, _( "Sweeping fire is unavailable for multiplayer clients." ) );
        return;
    }
    const bool reach = weapon ? !weapon->is_gun() && ccb::domains::items::current_reach_range( *(weapon),  you ).first > 1 :
                       static_cast<int>( you.calculate_by_enchantment( 1,
                           enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) > 1;
    const bool remote_attack = ( cata_mp::is_client_mode() &&
                                 ( reach || ( weapon && is_sling_launcher( *weapon ) ) ) ) ||
                               ( weapon && cata_mp::client_uses_firearm_intents( *weapon ) );
    if( !remote_attack &&
        !ccb::domains::character::try_break_relax_gas( you,  _( "Your willpower asserts itself, and so do you!" ),
                                  _( "You're too pacified to strike anything…" ) ) ) {
        return;
    }

    // try reach weapon
    // used_weapon() returns null location if force unarmed is selected
    if( weapon && !you.used_weapon() && !weapon->is_gun() ) {
        add_msg( m_info, _( "You can't use reach attacks while forcing yourself to fight unarmed." ) );
        return;
    }
    if( reach && !sweeping ) {
        reach_attack( you );
        return;
    }
    if( you.has_trait( trait_BRAWLER ) ) {
        add_msg( m_bad, _( "You refuse to use ranged weapons." ) );
        return;
    }
    if( you.has_trait( trait_GUNSHY ) && weapon && ccb::domains::items::is_firearm( *(weapon) ) ) {
        add_msg( m_bad, _( "You refuse to use firearms." ) );
        return;
    }
    if( you.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
        add_msg( m_bad, _( "You have no hands and cannot use ranged weapons!" ) );
        return;
    }
    if( you.has_flag( json_flag_HANDS_CANNOT_USE_FIREARMS ) && weapon && ccb::domains::items::is_firearm( *(weapon) ) ) {
        add_msg( m_bad, _( "Your hands aren't suited for using firearms!" ) );
        return;
    }
    if( sweeping && weapon && weapon->is_gun() && select_full_auto_mode( *weapon ) ) {
        avatar_action::fire_wielded_weapon( you, true );
        return;
    }
    if( !sweeping && weapon && is_sling_launcher( *weapon ) ) {
        avatar_action::fire_wielded_weapon( you );
        return;
    }
    // try firing gun
    if( !sweeping && weapon && weapon->is_gun() && !ccb::domains::items::gun_current_mode( *(weapon) ).melee() ) {
        avatar_action::fire_wielded_weapon( you );
        return;
    }
    // try firing turrets
    if( const optional_vpart_position ovp = here.veh_at( you.pos_abs() ) ) {
        if( turret_data turret_here = ccb::domains::vehicles::interaction::turret_query( ovp->vehicle(),  you.pos_abs() ) ) {
            if( avatar_action::fire_turret_manual( you, here, turret_here, sweeping ) ) {
                return;
            }
        } else if( !sweeping && ovp.part_with_feature( VPFLAG_CONTROLS, true ) ) {
            if( ccb::domains::vehicles::interaction::turrets_aim_and_fire_all_manual( ovp->vehicle() ) ) {
                return;
            }
        }
    }
    if( sweeping ) {
        add_msg( m_info, _( "You need a full-auto weapon to sweep." ) );
        return;
    }
    // offer to draw a gun from worn holster
    std::vector<std::string> options;
    std::vector<std::function<void()>> actions;
    you.inventory_state().worn.fire_options( you, options, actions );
    if( !options.empty() ) {
        const int sel = ccb::sim::prompts::choose_combat_label(
                            "handle_action", _( "Draw what?" ), options, true );
        if( sel >= 0 && static_cast<size_t>( sel ) < actions.size() ) {
            actions[sel]();
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action();
#endif
            return;
        }
    }
}

void action_open_movement_mode_menu()
{
    avatar &player_character = get_avatar();
    const std::vector<move_mode_id> &modes = move_modes_by_speed();
    const int cycle = 1027;
    const std::string prompt_text = _( "Change to which movement mode?" );

    std::vector<ccb::sim::prompts::PromptMenuOption> menu_options;
    menu_options.reserve( modes.size() + 1 );
    for( size_t i = 0; i < modes.size(); ++i ) {
        const move_mode_id &curr = modes[i];
        std::string label = curr->name();
        const float required_moves = player_character.move_mode_switch_cost(
                                         player_character.current_movement_mode(), curr );
        const float required_seconds = required_moves / player_character.get_speed();
        if( required_seconds > 0 ) {
            label += string_format( _( " (%.2f s)" ), required_seconds );
        }
        menu_options.emplace_back( static_cast<int>( i ), curr.str(), label,
                                   player_character.can_switch_to( curr ),
                                   static_cast<int>( curr->letter() ) );
    }
    menu_options.emplace_back(
        cycle, "cycle", _( "Cycle move mode" ), true, -1 );
    menu_options.back().action_hotkey = static_cast<int>( ACTION_OPEN_MOVEMENT );

    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = prompt_text;
    cfg.allow_cancel = true;
    cfg.initial_selected = static_cast<int>( std::floor( modes.size() / 2 ) );
    const int selected_ret = ccb::sim::prompts::choose_combat_menu(
                                 "handle_action", cfg, menu_options );

    if( selected_ret != ccb::sim::prompts::PROMPT_CANCEL ) {
        if( selected_ret == cycle ) {
            ccb::domains::character::cycle_desired_move_mode( player_character );
        } else if( selected_ret >= 0 && static_cast<size_t>( selected_ret ) < modes.size() ) {
            ccb::domains::character::set_desired_movement_mode( player_character,  modes[selected_ret] );
        }
    }
}

void action_cast_spell( bool recast_spell )
{
    if( cata_mp::client_query_spellbook( recast_spell ) ) {
        return;
    }
    Character &player_character = get_player_character();
    player_character.progression().magic->clear_opens_spellbook_data();
    get_event_bus().send<event_type::opens_spellbook>( player_character.getID() ); // trigger EoC
    player_character.progression().magic->evaluate_opens_spellbook_data( player_character );
    std::vector<spell_id> spells = player_character.progression().magic->spells();

    if( player_character.has_flag( json_flag_CANNOT_ATTACK ) ) {
        add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You cannot cast spells at this moment." ) );
        return;
    }
    if( spells.empty() ) {
        add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You don't know any spells to cast." ) );
        return;
    }

    std::map<magic_type_id, bool> success_tracker = {};
    if( !player_character.progression().magic->can_cast_any_spell( player_character, success_tracker ) ) {
        for( auto const& [m_type, any_success] : success_tracker ) {
            if( !any_success && m_type->cannot_cast_message.has_value() ) {
                add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                         m_type->cannot_cast_message.value() );
            }
        }
    }

    if( recast_spell && player_character.progression().magic->last_spell.is_null() ) {
        ccb::sim::prompts::notify_combat_popup( "handle_action", _( "Cast a spell first" ) );
        return;
    }

    spell *selected_sp = recast_spell
                         ? &player_character.progression().magic->get_spell(
                             player_character.progression().magic->last_spell )
                         : ccb::sim::prompts::select_known_spell_ptr(
                             *player_character.progression().magic, player_character );
    // if no spell was selected
    if( selected_sp == nullptr || selected_sp->id().is_null() ) {
        return;
    }
    spell &sp = *selected_sp;
    player_character.progression().magic->last_spell = sp.id();
    player_character.cast_spell( sp, false, std::nullopt );
}

} // namespace ccb::internal::combat_split

// returns true if the spell was assigned
bool Character::cast_spell( spell &sp, bool fake_spell,
                            const std::optional<tripoint_bub_ms> &target = std::nullopt )
{
    if( capabilities().requires_prompts && !fake_spell ) {
        const auto handled = cata_mp::client_cast_spell( sp.id(),
            target ? std::make_optional( get_map().get_abs( *target ) ) : std::nullopt );
        if( handled ) {
            return *handled;
        }
    }

    if( is_armed() && !sp.no_hands() && !has_flag( json_flag_SUBTLE_SPELL ) &&
        !get_wielded_item()->has_flag( flag_MAGIC_FOCUS ) && !sp.check_if_component_in_hand( *this ) ) {
        add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You need your hands free to cast this spell!" ) );
        return false;
    }

    if( !sp.valid_caster_condition( *this ) ) {
        add_msg( game_message_params{ m_bad, gmf_bypass_cooldown }, sp.failed_caster_condition_message() );
        return false;
    }

    if( !progression_.magic->has_enough_energy( *this, sp ) ) {
        add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You don't have enough %s to cast the spell." ),
                 sp.energy_string() );
        return false;
    }

    if( !sp.no_hands() && !has_flag( json_flag_SUBTLE_SPELL ) &&
        has_effect( effect_stunned ) ) {
        add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You can't focus enough to cast spell." ) );
        return false;
    }

    if( sp.energy_source() == magic_energy_type::hp && !has_quality( qual_CUT ) ) {
        add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                 _( "You cannot cast Blood Magic without a cutting implement." ) );
        return false;
    }

    // The spell menu disables powers that cannot currently be cast, but other
    // entry points (notably recasting the last spell) bypass that menu.
    if( sp.has_components() ) {
        invalidate_crafting_inventory();
    }
    if( !sp.can_cast( *this ) ) {
        if( !sp.has_required_components( *this ) ) {
            add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                     _( "You don't have the components to cast %s." ), sp.name() );
        } else {
            add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                     _( "You cannot cast %s right now." ), sp.name() );
        }
        return false;
    }

    std::optional<int> fake_spell_level;
    if( fake_spell ) {
        fake_spell_level = sp.get_level();
    }
    std::optional<tripoint_abs_ms> abs_target;
    if( target ) {
        abs_target = get_map().get_abs( *target );
    }

    assign_activity( spellcasting_activity_actor(
                         time_duration::from_moves<int>( sp.casting_time( *this ) ),
                         sp.id(), abs_target, fake_spell_level ) );
    return true;
}

// this is here because it shares some things in common with cast_spell
bool bionic::activate_spell( Character &caster ) const
{
    if( ( !caster.capabilities().requires_prompts && caster.mind().activity.execution() != activity_execution::authoritative ) ||
        !id->spell_on_activate ) {
        // the return value tells us if the spell fails. if it has no spell it can't fail
        return true;
    }
    spell sp = id->spell_on_activate->get_spell( caster );
    return caster.cast_spell( sp, true );
}

void game::open_consume_item_menu()
{
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { 0, "FOOD", _( "Food" ), true, 'f' },
        { 1, "DRINK", _( "Drink" ), true, 'd' },
        { 2, "MED", _( "Medication" ), true, 'm' },
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = _( "What do you want to consume?" );
    cfg.allow_cancel = true;
    const int query_returned_index = ccb::sim::prompts::choose_combat_menu(
                                         "handle_action", cfg, options );
    if( query_returned_index >= 0 && query_returned_index < 3 ) {
        const std::array<std::string, 3> comestype_strings = { "FOOD", "DRINK", "MED" };
        const std::string &selected_comestype = comestype_strings[query_returned_index];
        uistate.open_menu = [selected_comestype = selected_comestype]() {
            item_location eat_loc;
            ccb::sim::prompts::inv_consume_into( selected_comestype, nullptr, eat_loc );
            avatar_action::eat_or_use( get_avatar(), eat_loc );
        };
    }
}
