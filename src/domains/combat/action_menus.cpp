#define MP_ENABLED

#include "game.h"

#include "combat_internal.h"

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
#include "advanced_inv.h"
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
#include "character.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "color.h"
#include "construction.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "debug.h"
#include "debug_menu.h"
#include "diary.h"
#include "distraction_manager.h"
#include "do_turn.h"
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
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory_ui.h"
#include "item.h"
#include "itype.h"
#include "iuse.h"
#include "level_cache.h"
#include "live_view.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map.h"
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
#include "panels.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "ret_val.h"
#include "point.h"
#include "popup.h"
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
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "worldfactory.h"

#include "mp_client_conn.h"
#include "mp_equipment.h"
#include "mp_gamestate.h"
#include "mp_melee.h"
#include "npc.h"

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

using ccb::internal::combat_split::resolve_headless_choice;

namespace ccb::internal::combat_split
{

void action_wear()
{
    avatar &player_character = get_avatar();
    item_location loc = game_menus::inv::wear( player_character );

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
    item_location loc = game_menus::inv::take_off();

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
    item_location loc = game_menus::inv::read( player_character );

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
                    item *newit = parent_loc->get_item_with( [&]( const item & it ) {
                        return it.typeId() == the_book.typeId();
                    } );
                    loc = item_location( parent_loc, &*newit );
                }
                player_character.read( loc, parent_loc );
            } else {
                if( ( parent_loc && parent_loc->has_flag( json_flag_NO_UNLOAD ) ) || loc.is_efile() ) {
                    debugmsg( "tried to get an item you shouldn't obtain." );
                }
                loc = loc.obtain( player_character );
                player_character.read( loc );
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
    g->temp_exit_fullscreen();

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
            you.reach_attack( traj.back() );
        }
    }
    g->reenter_fullscreen();
}

namespace ccb::internal::combat_split
{

void action_fire( bool sweeping = false )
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
    const bool reach = weapon ? !weapon->is_gun() && weapon->current_reach_range( you ).first > 1 :
                       static_cast<int>( you.calculate_by_enchantment( 1,
                           enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) > 1;
    const bool remote_attack = ( cata_mp::is_client_mode() &&
                                 ( reach || ( weapon && is_sling_launcher( *weapon ) ) ) ) ||
                               ( weapon && cata_mp::client_uses_firearm_intents( *weapon ) );
    if( !remote_attack &&
        !you.try_break_relax_gas( _( "Your willpower asserts itself, and so do you!" ),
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
    if( you.has_trait( trait_GUNSHY ) && weapon && weapon->is_firearm() ) {
        add_msg( m_bad, _( "You refuse to use firearms." ) );
        return;
    }
    if( you.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
        add_msg( m_bad, _( "You have no hands and cannot use ranged weapons!" ) );
        return;
    }
    if( you.has_flag( json_flag_HANDS_CANNOT_USE_FIREARMS ) && weapon && weapon->is_firearm() ) {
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
    if( !sweeping && weapon && weapon->is_gun() && !weapon->gun_current_mode().melee() ) {
        avatar_action::fire_wielded_weapon( you );
        return;
    }
    // try firing turrets
    if( const optional_vpart_position ovp = here.veh_at( you.pos_abs() ) ) {
        if( turret_data turret_here = ovp->vehicle().turret_query( you.pos_abs() ) ) {
            if( avatar_action::fire_turret_manual( you, here, turret_here, sweeping ) ) {
                return;
            }
        } else if( !sweeping && ovp.part_with_feature( VPFLAG_CONTROLS, true ) ) {
            if( ovp->vehicle().turrets_aim_and_fire_all_manual() ) {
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
    you.worn.fire_options( you, options, actions );
    if( !options.empty() ) {
        int sel = UILIST_CANCEL;
        const std::string prompt_title = _( "Draw what?" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> prompt_options;
            prompt_options.reserve( options.size() );
            for( size_t i = 0; i < options.size(); ++i ) {
                prompt_options.push_back( {
                    static_cast<int>( i ),
                    std::to_string( i ),
                    options[i],
                    true
                } );
            }
            sel = resolve_headless_choice(
                      ccb::core::try_headless_choose( "handle_action", prompt_title, prompt_options, true ),
                      prompt_options );
        } else {
            sel = uilist( prompt_title, options );
        }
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

    int selected_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> prompt_options;
        prompt_options.reserve( modes.size() + 1 );
        for( size_t i = 0; i < modes.size(); ++i ) {
            const move_mode_id &curr = modes[i];
            std::string label = curr->name();
            const float required_moves = player_character.move_mode_switch_cost(
                                             player_character.current_movement_mode(), curr );
            const float required_seconds = required_moves / player_character.get_speed();
            if( required_seconds > 0 ) {
                label += string_format( _( " (%.2f s)" ), required_seconds );
            }
            prompt_options.push_back( {
                static_cast<int>( i ),
                curr.str(),
                label,
                player_character.can_switch_to( curr )
            } );
        }
        prompt_options.push_back( { cycle, "cycle", _( "Cycle move mode" ), true } );
        selected_ret = resolve_headless_choice(
                           ccb::core::try_headless_choose( "handle_action", prompt_text, prompt_options, true ),
                           prompt_options );
    } else {
        uilist as_m;

        as_m.text = prompt_text;

        for( size_t i = 0; i < modes.size(); ++i ) {
            const move_mode_id &curr = modes[i];
            std::string label = curr->name();
            const float required_moves = player_character.move_mode_switch_cost(
                                             player_character.current_movement_mode(), curr );
            const float required_seconds = required_moves / player_character.get_speed();

            if( required_seconds > 0 ) {
                label += string_format( _( " (%.2f s)" ), required_seconds );
            }

            as_m.entries.emplace_back( static_cast<int>( i ), player_character.can_switch_to( curr ),
                                       curr->letter(),
                                       label );
        }
        as_m.entries.emplace_back( cycle,
                                   true, // cycling movement is controlled in relevant functions, always allow
                                   hotkey_for_action( ACTION_OPEN_MOVEMENT, /*maximum_modifier_count=*/1 ),
                                   _( "Cycle move mode" ) );
        // This should select the middle move mode
        as_m.selected = std::floor( modes.size() / 2 );
        as_m.query();
        selected_ret = as_m.ret;
    }

    if( selected_ret != UILIST_CANCEL ) {
        if( selected_ret == cycle ) {
            player_character.cycle_desired_move_mode();
        } else if( selected_ret >= 0 && static_cast<size_t>( selected_ret ) < modes.size() ) {
            player_character.set_desired_movement_mode( modes[selected_ret] );
        }
    }
}

void action_cast_spell( bool recast_spell = false )
{
    if( cata_mp::client_query_spellbook( recast_spell ) ) {
        return;
    }
    Character &player_character = get_player_character();
    player_character.magic->clear_opens_spellbook_data();
    get_event_bus().send<event_type::opens_spellbook>( player_character.getID() ); // trigger EoC
    player_character.magic->evaluate_opens_spellbook_data( player_character );
    std::vector<spell_id> spells = player_character.magic->spells();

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
    if( !player_character.magic->can_cast_any_spell( player_character, success_tracker ) ) {
        for( auto const& [m_type, any_success] : success_tracker ) {
            if( !any_success && m_type->cannot_cast_message.has_value() ) {
                add_msg( game_message_params{ m_bad, gmf_bypass_cooldown },
                         m_type->cannot_cast_message.value() );
            }
        }
    }

    if( recast_spell && player_character.magic->last_spell.is_null() ) {
        const std::string msg = _( "Cast a spell first" );
        if( ccb::core::try_headless_notify_popup( "handle_action", msg ) ) {
            add_msg( m_info, "%s", msg );
        } else {
            popup( msg );
        }
        return;
    }

    spell &sp = recast_spell
                ? player_character.magic->get_spell( player_character.magic->last_spell )
                : player_character.magic->select_spell( player_character );
    // if no spell was selected
    if( sp.id().is_null() ) {
        return;
    }
    player_character.magic->last_spell = sp.id();
    player_character.cast_spell( sp, false, std::nullopt );
}

} // namespace ccb::internal::combat_split

// returns true if the spell was assigned
bool Character::cast_spell( spell &sp, bool fake_spell,
                            const std::optional<tripoint_bub_ms> &target = std::nullopt )
{
    if( is_avatar() && !fake_spell ) {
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

    if( !magic->has_enough_energy( *this, sp ) ) {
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
    if( ( !caster.is_avatar() && caster.activity.execution() != activity_execution::authoritative ) ||
        !id->spell_on_activate ) {
        // the return value tells us if the spell fails. if it has no spell it can't fail
        return true;
    }
    spell sp = id->spell_on_activate->get_spell( caster );
    return caster.cast_spell( sp, true );
}

void game::open_consume_item_menu()
{
    const std::string prompt_text = _( "What do you want to consume?" );
    int query_returned_index = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "FOOD", _( "Food" ), true },
            { 1, "DRINK", _( "Drink" ), true },
            { 2, "MED", _( "Medication" ), true },
        };
        query_returned_index = resolve_headless_choice(
                                   ccb::core::try_headless_choose( "handle_action", prompt_text, options, true ),
                                   options );
    } else {
        uilist as_m;

        as_m.text = prompt_text;

        as_m.entries.emplace_back( 0, true, 'f', _( "Food" ) );
        as_m.entries.emplace_back( 1, true, 'd', _( "Drink" ) );
        as_m.entries.emplace_back( 2, true, 'm', _( "Medication" ) );
        as_m.query();

        query_returned_index = as_m.ret;
    }
    if( query_returned_index >= 0 && query_returned_index < 3 ) {
        const std::array<std::string, 3> comestype_strings = { "FOOD", "DRINK", "MED" };
        const std::string &selected_comestype = comestype_strings[query_returned_index];
        uistate.open_menu = [selected_comestype = selected_comestype]() {
            avatar_action::eat_or_use( get_avatar(), game_menus::inv::consume( selected_comestype ) );
        };
    }
}
