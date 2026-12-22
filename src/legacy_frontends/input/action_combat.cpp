#define MP_ENABLED


#include "domains/combat/combat_internal.h"
#include "game.h"
#include "legacy_frontends/input/action_dispatch.h"
#include "legacy_frontends/input/avatar_action_ui.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/inventory_action_ui.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"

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
#include "activities/activity_actor_definitions.h"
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
#include "domains/creatures/monster.h"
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
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"

enum class direction : unsigned int;

static const gun_mode_id gun_mode_AUTO( "AUTO" );
static const gun_mode_id gun_mode_BURST( "BURST" );

namespace ccb::internal::combat_split
{

namespace
{

std::optional<bool> handle_action_item_equip_and_mp(
    game &g_inst, action_id &act, avatar &player_character, map &here )
{
    switch( act ) {
        case ACTION_USE: {
#ifdef MP_ENABLED
            const int pre_use_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::input::use_item_interactive( player_character );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_use_moves );
#endif
            break;
        }
        case ACTION_USE_WIELDED: {
#ifdef MP_ENABLED
            const int pre_use_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                ccb::domains::character::use_wielded( player_character );
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_use_moves );
#endif
            break;
        }
        case ACTION_WEAR:
            action_wear();
            break;
        case ACTION_TAKE_OFF:
            action_takeoff();
            break;
        case ACTION_EAT:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                if( !avatar_action::eat_here( player_character ) ) {
                    item_location eat_loc;
                    ccb::sim::prompts::inv_consume_into( {}, nullptr, eat_loc );
                    avatar_action::eat_or_use( player_character, eat_loc );
                }
            } );
            break;
        case ACTION_READ:
            action_read();
            break;
        case ACTION_WIELD: {
            item_location loc;
            ccb::sim::prompts::inv_wield_into( loc );
            if( loc ) {
#ifdef MP_ENABLED
                if( cata_mp::is_client_mode() ) {
                    cata_mp::client_select_equipment( "wield", loc );
                    break;
                }
#endif
                ccb::protocol::WorldCommand cmd;
                cmd.actor = ccb::protocol::ActorRef::from_character(
                    player_character.getID().get_value() );
                cmd.authority = ccb::protocol::command_authority::player;
                cmd.payload = ccb::protocol::WieldItemCmd{
                    loc->typeId().str(),
                    to_protocol_item_source( capture_item_source( player_character, loc ) )
                };
                ccb::legacy_frontends::menus::dispatch_interactive_command(
                    g->runtime(), g->runtime().mutation_log(), std::move( cmd ) );
#ifdef MP_ENABLED
                cata_mp::mp_client_post_action();
#endif
            }
            break;
        }
#ifdef MP_ENABLED
        case ACTION_PASS_ITEM:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                cata_mp::mp_handle_pass_item();
            } );
            break;
        case ACTION_HIGH_FIVE:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                cata_mp::mp_high_five();
            } );
            break;
        case ACTION_COOP_CHAT:
            ccb::sim::prompts::open_mp_chat();
            break;
        case ACTION_COOP_SESSION:
            ccb::sim::prompts::open_mp_session_menu();
            return false;
#endif
        case ACTION_PICK_STYLE:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                ccb::legacy_frontends::menus::pick_martial_style_interactive( player_character );
            } );
            break;
        case ACTION_ACTIVE_TECHNIQUE:
            ccb::legacy_frontends::input::active_technique( player_character, here );
            break;
        case ACTION_INSERT_ITEM: {
#ifdef MP_ENABLED
            const int pre_insert_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                g_inst.insert_item();
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_insert_moves );
#endif
            break;
        }
        default:
            return std::nullopt;
    }
    return true;
}

std::optional<bool> handle_action_reload_and_throw(
    game &g_inst, action_id &act, avatar &player_character )
{
    switch( act ) {
        case ACTION_RELOAD_ITEM: {
#ifdef MP_ENABLED
            const int pre_reload_moves = player_character.get_moves();
#endif
            ccb::sim::prompts::reload_item_menu();
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_reload_moves );
#endif
            break;
        }
        case ACTION_RELOAD_WEAPON: {
#ifdef MP_ENABLED
            const int pre_reload_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                g_inst.reload_weapon();
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_reload_moves );
#endif
            break;
        }
        case ACTION_RELOAD_WIELDED: {
#ifdef MP_ENABLED
            const int pre_reload_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                g_inst.reload_wielded();
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_reload_moves );
#endif
            break;
        }
        case ACTION_UNLOAD: {
#ifdef MP_ENABLED
            const int pre_unload_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                ccb::legacy_frontends::input::unload( player_character );
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_unload_moves );
#endif
            break;
        }
        case ACTION_MEND: {
#ifdef MP_ENABLED
            const int pre_mend_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                avatar_action::mend( player_character, item_location() );
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_mend_moves );
#endif
            break;
        }
        case ACTION_THROW: {
#ifdef MP_ENABLED
            const int pre_throw_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::input::plthrow_interactive( player_character );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_throw_moves );
#endif
            break;
        }
        case ACTION_THROW_WIELDED: {
#ifdef MP_ENABLED
            const int pre_throw_moves = player_character.get_moves();
#endif
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                avatar_action::plthrow_wielded( player_character );
            } );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_throw_moves );
#endif
            break;
        }
        default:
            return std::nullopt;
    }
    return true;
}

std::optional<bool> handle_action_ranged_and_spell(
    action_id &act, avatar &player_character, item_location weapon, map &here )
{
    switch( act ) {
        case ACTION_FIRE:
        case ACTION_FIRE_SWEEP: {
#ifdef MP_ENABLED
            const int pre_fire_moves = player_character.get_moves();
#endif
            action_fire( act == ACTION_FIRE_SWEEP );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_fire_moves );
#endif
            break;
        }
        case ACTION_CAST_SPELL:
        case ACTION_RECAST_SPELL: {
#ifdef MP_ENABLED
            const int pre_cast_moves = player_character.get_moves();
#endif
            action_cast_spell( act == ACTION_RECAST_SPELL );
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_cast_moves );
#endif
            break;
        }
        case ACTION_FIRE_BURST: {
#ifdef MP_ENABLED
            const int pre_burst_moves = player_character.get_moves();
#endif
            if( weapon && ( ccb::domains::items::gun_set_mode( *( weapon ), gun_mode_BURST ) ||
                            ccb::domains::items::gun_set_mode( *( weapon ), gun_mode_AUTO ) ) ) {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    avatar_action::fire_wielded_weapon( player_character );
                } );
            }
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_burst_moves );
#endif
            break;
        }
        case ACTION_SELECT_FIRE_MODE:
            if( weapon && weapon->is_gun() && !weapon->is_gunmod() ) {
                if( ccb::domains::items::gun_all_modes( *( weapon ) ).size() > 1 ) {
                    ccb::domains::items::gun_cycle_mode( *( weapon ) );
                } else {
                    add_msg( m_info, _( "Your %s has only one firing mode." ), weapon->tname() );
                }
            }
            break;
        case ACTION_RELEASE_BOLT: {
#ifdef MP_ENABLED
            const int pre_bolt_moves = player_character.get_moves();
#endif
            if( !weapon || !weapon->is_gun() || weapon->is_gunmod() ) {
                add_msg( m_info, _( "You are not wielding a firearm." ) );
            } else {
                ccb::internal::combat_split::manual_release_or_cycle_bolt(
                    player_character, here, *weapon );
            }
#ifdef MP_ENABLED
            cata_mp::mp_client_post_action( pre_bolt_moves );
#endif
            break;
        }
        case ACTION_SELECT_DEFAULT_AMMO:
            if( weapon && weapon->is_gun() && !weapon->is_gunmod() &&
                ( weapon->has_flag( flag_RELOAD_ONE ) || weapon->has_flag( flag_RELOAD_AND_SHOOT ) ) ) {
                item::reload_option opt =
                    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                        return player_character.select_ammo( weapon, false );
                    } );
                if( !opt ) {
                    break;
                }
                if( player_character.inventory_state().ammo_location &&
                    opt.ammo == player_character.inventory_state().ammo_location ) {
                    player_character.add_msg_if_player( _( "Cleared ammo preferences for %s." ), weapon->tname() );
                    player_character.inventory_state().ammo_location = item_location();
                } else if( player_character.has_item( *opt.ammo ) ) {
                    player_character.add_msg_if_player( _( "Selected %s as default ammo for %s." ),
                                                        opt.ammo->tname(), weapon->tname() );
                    player_character.inventory_state().ammo_location = opt.ammo;
                } else {
                    player_character.add_msg_if_player(
                        _( "You need to keep that ammo on you to select it as default ammo." ) );
                }
            }
            break;
        default:
            return std::nullopt;
    }
    return true;
}

std::optional<bool> handle_action_char_craft_and_vehicle(
    game &g_inst, action_id &act, avatar &player_character, map &here )
{
    switch( act ) {
        case ACTION_BIONICS:
            ccb::sim::prompts::show_power_bionics( player_character );
            break;
        case ACTION_MUTATIONS:
            ccb::sim::prompts::show_power_mutations( player_character );
            break;
        case ACTION_SORT_ARMOR:
            ccb::sim::prompts::sort_armor_ui( player_character );
            break;
        case ACTION_WAIT:
            action_wait();
            break;
        case ACTION_CRAFT:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                ccb::domains::character::craft( player_character );
            } );
            break;
        case ACTION_RECRAFT:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                ccb::domains::character::recraft( player_character );
            } );
            break;
        case ACTION_LONGCRAFT:
            ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                ccb::domains::character::long_craft( player_character );
            } );
            break;
        case ACTION_DISASSEMBLE:
            if( player_character.body_state().controlling_vehicle ) {
                add_msg( m_info, _( "You can't disassemble items while driving." ) );
            } else {
                ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
                    ccb::legacy_frontends::menus::disassemble_interactive( player_character );
                } );
            }
            break;
        case ACTION_CONSTRUCT:
            if( player_character.body_state().in_vehicle ) {
                add_msg( m_info, _( "You can't construct while in a vehicle." ) );
            } else {
                ccb::sim::prompts::construction_menu_ui( false );
            }
            break;
        case ACTION_SLEEP:
            action_sleep();
            break;
        case ACTION_VEHICLE_TURNING_ASSIST:
            g_inst.vehicle_turning_assist();
            break;
        case ACTION_VEHICLE_SHIFT_UP:
        case ACTION_VEHICLE_SHIFT_DOWN:
            shift_vehicle_transmission( player_character, here,
                                        act == ACTION_VEHICLE_SHIFT_UP ? 1 : -1 );
            break;
        case ACTION_VEHICLE_GUIDANCE:
            g_inst.vehicle_guidance = !g_inst.vehicle_guidance;
            add_msg( m_info, g_inst.vehicle_guidance ? _( "Driving guidance ON." ) :
                     _( "Driving guidance OFF." ) );
            break;
        case ACTION_CONTROL_VEHICLE:
            return std::nullopt;
        default:
            return std::nullopt;
    }
    return true;
}

} // namespace

std::optional<bool> do_regular_action_items_and_combat( game &g_inst, action_id &act,
        avatar &player_character, item_location weapon, map &here )
{
    if( const std::optional<bool> r =
            handle_action_item_equip_and_mp( g_inst, act, player_character, here ) ) {
        return *r;
    }
    if( const std::optional<bool> r =
            handle_action_reload_and_throw( g_inst, act, player_character ) ) {
        return *r;
    }
    if( const std::optional<bool> r =
            handle_action_ranged_and_spell( act, player_character, weapon, here ) ) {
        return *r;
    }
    return handle_action_char_craft_and_vehicle( g_inst, act, player_character, here );
}

} // namespace ccb::internal::combat_split
