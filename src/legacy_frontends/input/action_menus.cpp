#define MP_ENABLED


#include "domains/combat/combat_internal.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/prompts/inventory_prompt_port.h"

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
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

#include "domains/game/action.h"
#include "core/android_ui_mode.h" // IWYU pragma: keep
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodygraph.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/diary.h"
#include "domains/systems/distraction_manager.h"
#include "domains/game/do_turn.h"
#include "domains/character/character_actions.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/game/gamemode.h"
#include "domains/movement/grab.h"
#include "domains/items/gun_mode.h"
#include "domains/items/hauling.h"
#include "domains/systems/help.h"
#include "domains/systems/input_enums.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/prompts/combat_prompt_port.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/level_cache.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/combat/melee.h"
#include "domains/map/mapsharing.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/messages.h"
#include "domains/movement/move_mode.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "domains/vehicles/radio_car_control.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/movement/walking.h"
#include "domains/character/sleep.h"
#include "domains/combat/sling.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"

#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_melee.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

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
        ccb::protocol::WorldCommand cmd;
        cmd.actor = ccb::protocol::ActorRef::from_character(
                        player_character.getID().get_value() );
        cmd.authority = ccb::protocol::command_authority::player;
        cmd.payload = ccb::protocol::EquipItemCmd{
            loc->typeId().str(), true, {},
            to_protocol_item_source( capture_item_source( player_character, loc ) )
        };
        ccb::legacy_frontends::menus::dispatch_interactive_command(
            g->runtime(), g->runtime().mutation_log(), std::move( cmd ) );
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
        ccb::protocol::WorldCommand cmd;
        cmd.actor = ccb::protocol::ActorRef::from_character(
                        player_character.getID().get_value() );
        cmd.authority = ccb::protocol::command_authority::player;
        cmd.payload = ccb::protocol::EquipItemCmd{
            loc->typeId().str(), false, {},
            to_protocol_item_source( capture_item_source( player_character, loc ) )
        };
        ccb::legacy_frontends::menus::dispatch_interactive_command(
            g->runtime(), g->runtime().mutation_log(), std::move( cmd ) );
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
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            item the_book = *loc.get_item();
            if( avatar_action::check_stealing( get_player_character(), the_book ) ) {
                item_location parent_loc = loc.parent_item();
                if( loc->type->can_use( "learn_spell" ) ) {
                    the_book.get_use( "learn_spell" )->call( &player_character, the_book, player_character.pos_bub() );
                } else if( loc.is_efile() ) {
                    // obtain e-storage device if not allowed to use remotely
                    if( !parent_loc->has_flag( json_flag_ALLOWS_REMOTE_USE ) ) {
                        parent_loc = parent_loc.obtain( player_character );
                        item *newit = ccb::domains::items::get_item_with( *( parent_loc ),  [&]( const item & it ) {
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
        } );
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
    const bool reach = weapon ? !weapon->is_gun() &&
                       ccb::domains::items::current_reach_range( *( weapon ),  you ).first > 1 :
                       static_cast<int>( you.calculate_by_enchantment( 1,
                                         enchant_vals::mod::MELEE_RANGE_MODIFIER ) ) > 1;
    const bool remote_attack = ( cata_mp::is_client_mode() &&
                                 ( reach || ( weapon && is_sling_launcher( *weapon ) ) ) ) ||
                               ( weapon && cata_mp::client_uses_firearm_intents( *weapon ) );
    if( !remote_attack &&
        !ccb::domains::character::try_break_relax_gas( you,
                _( "Your willpower asserts itself, and so do you!" ),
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
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            reach_attack( you );
        } );
        return;
    }
    if( you.has_trait( trait_BRAWLER ) ) {
        add_msg( m_bad, _( "You refuse to use ranged weapons." ) );
        return;
    }
    if( you.has_trait( trait_GUNSHY ) && weapon && ccb::domains::items::is_firearm( *( weapon ) ) ) {
        add_msg( m_bad, _( "You refuse to use firearms." ) );
        return;
    }
    if( you.has_flag( json_flag_TEMPORARY_SHAPESHIFT_NO_HANDS ) ) {
        add_msg( m_bad, _( "You have no hands and cannot use ranged weapons!" ) );
        return;
    }
    if( you.has_flag( json_flag_HANDS_CANNOT_USE_FIREARMS ) && weapon &&
        ccb::domains::items::is_firearm( *( weapon ) ) ) {
        add_msg( m_bad, _( "Your hands aren't suited for using firearms!" ) );
        return;
    }
    if( sweeping && weapon && weapon->is_gun() && select_full_auto_mode( *weapon ) ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            avatar_action::fire_wielded_weapon( you, true );
        } );
        return;
    }
    if( !sweeping && weapon && is_sling_launcher( *weapon ) ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            avatar_action::fire_wielded_weapon( you );
        } );
        return;
    }
    // try firing gun
    if( !sweeping && weapon && weapon->is_gun() &&
        !ccb::domains::items::gun_current_mode( *( weapon ) ).melee() ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            avatar_action::fire_wielded_weapon( you );
        } );
        return;
    }
    // try firing turrets
    if( const optional_vpart_position ovp = here.veh_at( you.pos_abs() ) ) {
        if( turret_data turret_here = ccb::domains::vehicles::interaction::turret_query( ovp->vehicle(),
                                      you.pos_abs() ) ) {
            if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return avatar_action::fire_turret_manual( you, here, turret_here, sweeping );
            } ) ) {
                return;
            }
        } else if( !sweeping && ovp.part_with_feature( VPFLAG_CONTROLS, true ) ) {
            if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            return ccb::domains::vehicles::interaction::turrets_aim_and_fire_all_manual( ovp->vehicle() );
            } ) ) {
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
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                actions[sel]();
            } );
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
        const float required_moves = ccb::domains::character::move_mode_switch_cost( player_character,
                                     player_character.current_movement_mode(), curr );
        const float required_seconds = required_moves / player_character.get_speed();
        if( required_seconds > 0 ) {
            label += string_format( _( " (%.2f s)" ), required_seconds );
        }
        menu_options.emplace_back( static_cast<int>( i ), curr.str(), label,
                                   ccb::domains::character::can_switch_to( player_character,  curr ),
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
    if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
    return cata_mp::client_query_spellbook( recast_spell );
    } ) ) {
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
    if( !player_character.progression().magic->can_cast_any_spell( player_character,
            success_tracker ) ) {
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
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        player_character.cast_spell( sp, false, std::nullopt );
    } );
}

} // namespace ccb::internal::combat_split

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
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                avatar_action::eat_or_use( get_avatar(), eat_loc );
            } );
        };
    }
}
