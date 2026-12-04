#include <cata_scope_helpers.h>
#include "sim/prompts/session_prompt_port.h"
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "activity_actor_definitions.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "sim/prompts/iexamine_prompt_port.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_enums.h"
#include "inventory.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "magic_teleporter_list.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "game.h"
#include "sim/world/world_runtime.h"
#include "character.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    return g->runtime().current_map();
}
} // namespace

static const itype_id itype_maple_sap( "maple_sap" );
static const proficiency_id proficiency_prof_disarming( "prof_disarming" );
static const proficiency_id proficiency_prof_traps( "prof_traps" );
static const proficiency_id proficiency_prof_trapsetting( "prof_trapsetting" );
static const quality_id qual_DIG( "DIG" );
static const quality_id qual_DRILL( "DRILL" );
static const quality_id qual_HAMMER( "HAMMER" );
static const quality_id qual_TREE_TAP( "TREE_TAP" );
static const skill_id skill_traps( "traps" );
static const ter_str_id ter_t_tree_maple_tapped( "t_tree_maple_tapped" );
static const trait_id trait_THRESH_MARLOSS( "THRESH_MARLOSS" );
static const trait_id trait_THRESH_MYCUS( "THRESH_MYCUS" );
static const trap_str_id tr_telepad( "tr_telepad" );

using ccb::internal::iexamine_split::query_pick;
using ccb::internal::iexamine_split::submit_farming_choice;

namespace
{
void query_marloss_harvest( Character &who, const tripoint_bub_ms &position )
{
    map &here = target_map( who );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const farming_command choice = capture_farming_command( who, here, here.get_abs( position ),
        farming_action::marloss );
    const bool offering = !who.has_trait( trait_THRESH_MYCUS ) &&
                          who.has_trait( trait_THRESH_MARLOSS );
    const bool automatic = options_manager::get_option<bool>( ( who.world() != nullptr ?
        who.world()->options() : ( g != nullptr ? g->runtime().options() : nullptr ) ),
        "AUTO_FEATURES" ) &&
                           options_manager::get_option<std::string>( ( who.world() != nullptr ? who.world()->options() :
                               ( g != nullptr ? g->runtime().options() : nullptr ) ),  "AUTO_FORAGING" ) != "off";
    if( &who == &( who.world() != nullptr ? *who.world() : g->runtime() ).player() && !offering &&
        !automatic ) {
        const std::string prompt_msg = string_format( _( "Harvest the %s?" ), here.tername( position ) );
        if( !ccb::sim::prompts::confirm_iexamine_yn(
                "iexamine::marloss_harvest", prompt_msg ) ) {
            if( lifetime && context ) {
                iexamine::none( who, position );
            }
            return;
        }
    }
    if( lifetime && context ) {
        submit_farming_choice( who, choice );
    }
}
} // namespace

void iexamine::tree_hickory( Character &you, const tripoint_bub_ms &examp )
{
    const bool automatic = options_manager::get_option<bool>( ( you.world() != nullptr ?
        you.world()->options() : ( g != nullptr ? g->runtime().options() : nullptr ) ),
        "AUTO_FEATURES" ) &&
                           ( options_manager::get_option<std::string>( ( you.world() != nullptr ? you.world()->options() :
                               ( g != nullptr ? g->runtime().options() : nullptr ) ),  "AUTO_FORAGING" ) == "all" ||
                             options_manager::get_option<std::string>( ( you.world() != nullptr ? you.world()->options() :
                                 ( g != nullptr ? g->runtime().options() : nullptr ) ),  "AUTO_FORAGING" ) == "trees" );
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    farming_command choice = capture_farming_command( you, here, here.get_abs( examp ),
        farming_action::gather );
    if( !automatic && &you == &( you.world() != nullptr ? *you.world() : g->runtime() ).player() &&
        you.has_quality( qual_DIG ) ) {
        const std::string prompt_msg = string_format(
                                           _( "Dig up %s?  This kills the tree!" ), here.tername( examp ) );
        if( ccb::sim::prompts::confirm_iexamine_yn(
                "iexamine::tree_hickory_dig", prompt_msg ) ) {
            choice.action = farming_action::hickory_roots;
            if( lifetime && context ) {
                submit_farming_choice( you, choice );
            }
            return;
        }
    }
    if( !lifetime || !context ) {
        return;
    }
    if( !automatic ) {
        you.add_msg_if_player( _( "You could dig this tree up for roots…" ) );
        if( !query_pick( you, examp ) ) {
            return;
        }
    }
    if( lifetime && context ) {
        submit_farming_choice( you, choice );
    }
}

namespace
{
item_location maple_tree_sap_container()
{
    const item maple_sap( itype_maple_sap, calendar::turn_zero );
    item_location selected;
    ccb::sim::prompts::inv_map_splice_item_into( [&]( const item & it ) {
        return ccb::domains::items::get_remaining_capacity_for_liquid( it, maple_sap, true ) > 0;
    }, _( "Use which container to collect sap?" ), pickup_range,
    _( "You don't have a container at hand." ), selected );
    return selected;
}

std::optional<farming_command> query_maple_work( Character &who,
        const tripoint_bub_ms &position, bool installing )
{
    if( !( &who == &( who.world() != nullptr ? *who.world() : g->runtime() ).player() ) ) {
        return std::nullopt;
    }
    // All previews and menus are display work; the caller executes only after
    // this scope has restored gameplay RNG.
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const character_action_guard lifetime( who );
    map &here = target_map( who );
    const auto context = here.get_context_reference();
    const auto origin = who.pos_abs();
    const auto generation = who.mind().activity.identity_generation();
    farming_command choice = capture_farming_command( who, here, here.get_abs( position ),
        farming_action::maple_tap );
    const auto valid = [&]() {
        return lifetime && context && who.pos_abs() == origin &&
               who.mind().activity.identity_generation() == generation && choice.target.matches( here );
    };
    if( installing ) {
        if( !who.crafting_inventory().has_quality( qual_DRILL ) ) {
            who.add_msg_if_player( m_info, _( "You need a tool to drill the crust to tap this maple tree." ) );
            return std::nullopt;
        }
        if( !who.crafting_inventory().has_quality( qual_HAMMER ) ) {
            who.add_msg_if_player( m_info,
                                   _( "You need a tool to hammer the spile into the crust to tap this maple tree." ) );
            return std::nullopt;
        }
        item_location tap;
        ccb::sim::prompts::inv_map_splice_loc_into( [&here]( const item_location & it ) {
            return ccb::domains::items::get_quality_nonrecursive( *( it ), qual_TREE_TAP ) > 0 &&
                   !( here.ter( it.pos_bub( here ) ) == ter_t_tree_maple_tapped );
        }, _( "Use which tapping tool?" ), pickup_range,
        _( "You don't have a tapping tool at hand." ), tap );
        if( !valid() || !tap ) {
            return std::nullopt;
        }
        choice.tap = capture_item_source( who, tap );
        const item_location container = maple_tree_sap_container();
        if( !valid() ) {
            return std::nullopt;
        }
        if( container ) {
            choice.container = capture_item_source( who, container );
        }
        return choice;
    }
    const maple_tree_items items = inspect_maple_tree( here, choice.target.position );
    if( !items.tap ) {
        return std::nullopt;
    }
    choice.tap = capture_item_source( who, items.tap );
    if( items.container ) {
        choice.container = capture_item_source( who, items.container );
    }
    const std::string sap_name = item::nname( itype_maple_sap );
    const std::string menu_title = _( "Select an action" );
    const std::string opt_untap = _( "Remove tap" );
    const std::string opt_add_container = string_format(
            _( "Add a container to receive the %s" ), sap_name );
    const std::string opt_sap = string_format(
                                    _( "Harvest current %s (%d)" ), sap_name, items.sap ? items.sap->charges : 0 );
    const std::string opt_remove_container = _( "Remove container" );
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { static_cast<int>( farming_action::maple_untap ), "maple_untap", opt_untap, true },
        {
            static_cast<int>( farming_action::maple_add_container ), "maple_add_container",
            opt_add_container, !items.container
        },
        {
            static_cast<int>( farming_action::maple_sap ), "maple_sap",
            opt_sap, static_cast<bool>( items.sap )
        },
        {
            static_cast<int>( farming_action::maple_remove_container ), "maple_remove_container",
            opt_remove_container, static_cast<bool>( items.container )
        },
    };
    ccb::sim::prompts::PromptMenuConfig menu_cfg;
    menu_cfg.text = menu_title;
    const int ret = ccb::sim::prompts::choose_iexamine_menu(
                        "iexamine::maple_tree", menu_cfg, options );
    if( !valid() ) {
        return std::nullopt;
    }
    choice.action = static_cast<farming_action>( ret );
    switch( choice.action ) {
        case farming_action::maple_untap:
            if( !items.tap ) {
                return std::nullopt;
            }
            if( !who.crafting_inventory().has_quality( qual_HAMMER ) ) {
                who.add_msg_if_player( m_info, _( "You need a hammer to remove the spile." ) );
                return std::nullopt;
            }
            break;
        case farming_action::maple_add_container: {
            const item_location container = maple_tree_sap_container();
            if( !valid() || !container ) {
                return std::nullopt;
            }
            choice.container = capture_item_source( who, container );
            break;
        }
        case farming_action::maple_remove_container:
            if( !items.container ) {
                return std::nullopt;
            }
            break;
        case farming_action::maple_sap:
            if( !items.sap || !items.container ||
                !liquid_handler::can_handle_liquid( *items.sap, who.world() ) ) {
                return std::nullopt;
            }
            choice.sap_destination = query_liquid_destination( *items.sap, &*items.container,
                items.sap->uid().get_value(), true );
            if( !valid() || choice.sap_destination->kind == LD_NULL ) {
                return std::nullopt;
            }
            break;
        default:
            return std::nullopt;
    }
    return choice;
}

void examine_maple( Character &who, const tripoint_bub_ms &position, bool installing )
{
    const auto choice = query_maple_work( who, position, installing );
    if( !choice ) {
        return;
    }
    if( choice->sap_destination && choice->sap_destination->kind == LD_CONSUME ) {
        // Drinking sap uses the existing owned consumption command/activity.
        // The farming transfer command never executes an unconfirmed meal.
        const maple_tree_items current = inspect_maple_tree( target_map( who ), choice->target.position );
        if( current.sap && current.sap->uid().get_value() == choice->sap_destination->source ) {
            start_item_consumption( who, current.sap );
        }
    } else {
        submit_farming_choice( who, *choice );
    }
}
} // namespace

void iexamine::tree_maple( Character &you, const tripoint_bub_ms &examp )
{
    examine_maple( you, examp, true );
}

void iexamine::tree_maple_tapped( Character &you, const tripoint_bub_ms &examp )
{
    examine_maple( you, examp, false );
}

void iexamine::shrub_marloss( Character &you, const tripoint_bub_ms &examp )
{
    query_marloss_harvest( you, examp );
}

void iexamine::tree_marloss( Character &you, const tripoint_bub_ms &examp )
{
    query_marloss_harvest( you, examp );
}

void iexamine::shrub_wildveggies( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const farming_command choice = capture_farming_command( you, here,
        here.get_abs( examp ), farming_action::forage );
    // NPCs already chose to forage via address_needs; the local frontend owns prompts.
    if( &you == &( you.world() != nullptr ? *you.world() : g->runtime() ).player() &&
        ( !here.i_at( examp ).empty() || here.veh_at( examp ) ||
          here.can_see_trap_at( examp, you ) || ( *( you.world() != nullptr &&
                  you.world()->creatures() != nullptr ? you.world()->creatures() :
                  g->runtime().creatures() ) ).creature_at( examp ) ) ) {
        const std::string prompt_msg = string_format( _( "Forage through %s?" ), here.tername( examp ) );
        if( !ccb::sim::prompts::confirm_iexamine_yn(
                "iexamine::shrub_wildveggies", prompt_msg ) ) {
            none( you, examp );
            return;
        }
    }
    if( !lifetime || !context ) {
        return;
    }
    you.add_msg_if_player( _( "You forage through the %s." ), here.tername( examp ) );
    you.add_msg_if_npc( _( "<npcname> forages through the %s." ), here.tername( examp ) );
    submit_farming_choice( you, choice );
}

void trap::examine( const tripoint_bub_ms &examp ) const
{
    avatar &player_character = g->runtime().u();
    map &here = target_map( player_character );

    // If the player can't see the trap, they can't interact with it.
    if( !can_see( examp, player_character ) ) {
        return;
    }

    if( ccb::domains::character::cant_do_mounted( player_character ) ) {
        return;
    }

    if( can_not_be_disarmed() ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "That %s looks too dangerous to mess with.  Best leave it alone." ), name() );
        return;
    }

    // Some traps are not actual traps. Those should get a different query, no skill checks, and the option to grab it right away.
    // If there is a telepad and we are anchored, there is no risk involved in disarming it also.
    if( easy_take_down() || ( id == tr_telepad &&
                              player_character.worn_with_flag(
                                  flag_DIMENSIONAL_ANCHOR ) ) ) { // Separated so saying no doesn't trigger the other query.
        const std::string takedown_prompt = string_format( _( "There is a %s there.  Take down?" ),
            name() );
        if( !ccb::sim::prompts::confirm_iexamine_yn(
                "iexamine::trap_takedown", takedown_prompt ) ) {
            return;
        }
        ccb::sim::messages::push( player_character.world(),  _( "The %s is taken down." ), name() );
        on_disarmed( here, examp );
        return;
    }

    const std::string disarm_prompt = string_format( _( "There is a %s there.  Disarm?" ), name() );
    if( ccb::sim::prompts::confirm_iexamine_yn(
            "iexamine::trap_disarm", disarm_prompt ) ) {
        const float traps_skill_level = player_character.get_skill_level( skill_traps );
        const float traps_knowledge_level = player_character.get_knowledge_level( skill_traps );
        const float weighted_stat_average = ( 2.0f * player_character.get_per() + 3.0f *
                                              player_character.get_dex() +
                                              player_character.get_int() ) / 6.0f;
        int proficiency_effect = -2;
        // Without at least a basic traps proficiency, your skill level is effectively 2 levels lower.
        if( player_character.has_proficiency( proficiency_prof_traps ) ) {
            proficiency_effect = 0;
            // If you have the basic traps prof, negate the above penalty
        }
        if( player_character.has_proficiency( proficiency_prof_disarming ) ) {
            proficiency_effect = 4;
            // If you have the disarming proficiency, your skill level is effectively 4 levels higher.
        }
        if( player_character.has_proficiency( proficiency_prof_trapsetting ) ) {
            proficiency_effect += 1;
            // Knowing how to set traps does give you a small bonus to disarming them as well, regardless of your other bonuses.
        }
        const float mean_roll = ( ( traps_skill_level + traps_knowledge_level ) / 2 ) +
                                ( weighted_stat_average / 4.0f ) + proficiency_effect;

        int roll = std::round( normal_roll( player_character.world(),  mean_roll, 3 ) );

        add_msg_debug( debugmode::DF_IEXAMINE, "Rolled %i, mean_roll %g. difficulty %i.", roll,
                       mean_roll, difficulty );

        //Difficulty 0 traps should succeed regardless of proficiencies. (i.e caltrops and nailboards)
        if( roll >= difficulty || difficulty == 0 ) {
            ccb::sim::messages::push( player_character.world(),  _( "You disarm the trap!" ) );
            on_disarmed( here, examp );
            if( difficulty > 1.25 * traps_skill_level ) { // failure might have set off trap
                player_character.practice( skill_traps, 1.5 * ( difficulty - traps_skill_level ) );
            }
        } else if( roll >= ( difficulty * .8 ) ) {
            ccb::sim::messages::push( player_character.world(),  _( "You fail to disarm the trap." ) );
            if( difficulty > 1.25 * traps_skill_level ) {
                player_character.practice( skill_traps, 1.5 * ( difficulty - traps_skill_level ) );
            }
        } else {
            ccb::sim::messages::push( player_character.world(),  m_bad,
                                      _( "You fail to disarm the trap, and you set it off!" ) );
            trigger( examp, player_character );
            if( difficulty - roll <= 6 ) {
                // Give xp for failing, but not if we failed terribly (in which
                // case the trap may not be disarmable).
                player_character.practice( skill_traps, 2 * difficulty );
            }
        }
        //Picking up bubble wrap continuously could powerlevel trap proficiencies, with no risk involved.
        if( difficulty != 0 ) {
            player_character.practice_proficiency( proficiency_prof_traps, 5_minutes );
            // Disarming a trap gives you a token bonus to learning to set them properly.
            player_character.practice_proficiency( proficiency_prof_trapsetting, 30_seconds );
            player_character.practice_proficiency( proficiency_prof_disarming, 5_minutes );
        }

        return;
    }
}
