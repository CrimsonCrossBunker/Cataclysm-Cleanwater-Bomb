#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <stdexcept>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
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
    const bool automatic = options_manager::get_option<bool>(
                               who.world() != nullptr ? who.world()->options() : nullptr,
                               "AUTO_FEATURES" ) &&
                           options_manager::get_option<std::string>(
                               who.world() != nullptr ? who.world()->options() : nullptr,
                               "AUTO_FORAGING" ) != "off";
    if( who.world() != nullptr && &who == &who.world()->player() && !offering &&
        !automatic ) {
        const std::string prompt_msg = string_format( _( "Harvest the %s?" ), here.tername( position ) );
        const std::optional<bool> harvest_ans = ccb::internal::iexamine_split::query_confirm(
                who.world(), "iexamine::marloss_harvest", prompt_msg );
        if( !harvest_ans ) {
            return;
        }
        if( !*harvest_ans ) {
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
    const bool automatic = options_manager::get_option<bool>(
                               you.world() != nullptr ? you.world()->options() : nullptr,
                               "AUTO_FEATURES" ) &&
                           ( options_manager::get_option<std::string>(
                                 you.world() != nullptr ? you.world()->options() : nullptr,
                                 "AUTO_FORAGING" ) == "all" ||
                             options_manager::get_option<std::string>(
                                 you.world() != nullptr ? you.world()->options() : nullptr,
                                 "AUTO_FORAGING" ) == "trees" );
    map &here = target_map( you );
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    farming_command choice = capture_farming_command( you, here, here.get_abs( examp ),
        farming_action::gather );
    if( !automatic && you.world() != nullptr && &you == &you.world()->player() &&
        you.has_quality( qual_DIG ) ) {
        const std::string prompt_msg = string_format(
                                           _( "Dig up %s?  This kills the tree!" ), here.tername( examp ) );
        const std::optional<bool> dig_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::tree_hickory_dig", prompt_msg );
        if( !dig_ans ) {
            return;
        }
        if( *dig_ans ) {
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
        if( !ccb::internal::iexamine_split::has_choice_answer(
                you.world(), "iexamine::query_pick" ) ) {
            you.add_msg_if_player( _( "You could dig this tree up for roots…" ) );
        }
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
item_location maple_tree_sap_container( Character &you, map &here )
{
    const item maple_sap( itype_maple_sap, calendar::turn_zero );
    return ccb::internal::iexamine_split::query_nearby_or_inv_item(
               you, here, "iexamine::maple_sap_container",
               _( "Use which container to collect sap?" ), pickup_range,
               _( "You don't have a container at hand." ),
    [&]( const item_location & cand ) {
        return ccb::domains::items::get_remaining_capacity_for_liquid( *cand, maple_sap, true ) > 0;
    } );
}

std::optional<farming_command> query_maple_work( Character &who,
        const tripoint_bub_ms &position, bool installing )
{
    if( !( who.world() != nullptr && &who == &who.world()->player() ) ) {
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
        const item_location tap = ccb::internal::iexamine_split::query_nearby_or_inv_item(
                                      who, here, "iexamine::maple_tap_tool",
                                      _( "Use which tapping tool?" ), pickup_range,
                                      _( "You don't have a tapping tool at hand." ),
        [&here]( const item_location & it ) {
            return ccb::domains::items::get_quality_nonrecursive( *( it ), qual_TREE_TAP ) > 0 &&
                   !( here.ter( it.pos_bub( here ) ) == ter_t_tree_maple_tapped );
        } );
        if( !valid() || !tap ) {
            return std::nullopt;
        }
        choice.tap = capture_item_source( who, tap );
        const item_location container = maple_tree_sap_container( who, here );
        const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( who.world() );
        if( !valid() || ( session != nullptr && session->has_pending_choice() ) ) {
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
    std::vector<ccb::protocol::ChoiceOption> options = {
        { "maple_untap", opt_untap, true },
        { "maple_add_container", opt_add_container, !items.container },
        { "maple_sap", opt_sap, static_cast<bool>( items.sap ) },
        { "maple_remove_container", opt_remove_container, static_cast<bool>( items.container ) },
    };
    const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                   who.world(), "iexamine::maple_tree", menu_title, std::move( options ), true );
    if( !valid() ) {
        return std::nullopt;
    }
    if( chosen == "maple_untap" ) {
        choice.action = farming_action::maple_untap;
    } else if( chosen == "maple_add_container" ) {
        choice.action = farming_action::maple_add_container;
    } else if( chosen == "maple_sap" ) {
        choice.action = farming_action::maple_sap;
    } else if( chosen == "maple_remove_container" ) {
        choice.action = farming_action::maple_remove_container;
    } else {
        return std::nullopt;
    }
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
            const item_location container = maple_tree_sap_container( who, here );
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
            choice.sap_destination = query_liquid_destination( who, *items.sap, &*items.container,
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
    if( you.world() != nullptr && &you == &you.world()->player() &&
        ( !here.i_at( examp ).empty() || here.veh_at( examp ) ||
          here.can_see_trap_at( examp, you ) ||
          ( you.world()->creatures() != nullptr &&
            you.world()->creatures()->creature_at( examp ) != nullptr ) ) ) {
        const std::string prompt_msg = string_format( _( "Forage through %s?" ), here.tername( examp ) );
        const std::optional<bool> forage_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::shrub_wildveggies", prompt_msg );
        if( !forage_ans ) {
            return;
        }
        if( !*forage_ans ) {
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

void trap::examine( Character &you, const tripoint_bub_ms &examp ) const
{
    map &here = target_map( you );

    // If the player can't see the trap, they can't interact with it.
    if( !can_see( examp, you ) ) {
        return;
    }

    if( ccb::domains::character::cant_do_mounted( you ) ) {
        return;
    }

    if( can_not_be_disarmed() ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "That %s looks too dangerous to mess with.  Best leave it alone." ), name() );
        return;
    }

    // Some traps are not actual traps. Those should get a different query, no skill checks, and the option to grab it right away.
    // If there is a telepad and we are anchored, there is no risk involved in disarming it also.
    if( easy_take_down() || ( id == tr_telepad &&
                              you.worn_with_flag(
                                  flag_DIMENSIONAL_ANCHOR ) ) ) { // Separated so saying no doesn't trigger the other query.
        const std::string takedown_prompt = string_format( _( "There is a %s there.  Take down?" ),
            name() );
        const std::optional<bool> take_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::trap_takedown", takedown_prompt );
        if( !take_ans || !*take_ans ) {
            return;
        }
        ccb::sim::messages::push( you.world(),  _( "The %s is taken down." ), name() );
        on_disarmed( here, examp );
        return;
    }

    const std::string disarm_prompt = string_format( _( "There is a %s there.  Disarm?" ), name() );
    const std::optional<bool> disarm_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::trap_disarm", disarm_prompt );
    if( disarm_ans && *disarm_ans ) {
        const float traps_skill_level = you.get_skill_level( skill_traps );
        const float traps_knowledge_level = you.get_knowledge_level( skill_traps );
        const float weighted_stat_average = ( 2.0f * you.get_per() + 3.0f *
                                              you.get_dex() +
                                              you.get_int() ) / 6.0f;
        int proficiency_effect = -2;
        // Without at least a basic traps proficiency, your skill level is effectively 2 levels lower.
        if( you.has_proficiency( proficiency_prof_traps ) ) {
            proficiency_effect = 0;
            // If you have the basic traps prof, negate the above penalty
        }
        if( you.has_proficiency( proficiency_prof_disarming ) ) {
            proficiency_effect = 4;
            // If you have the disarming proficiency, your skill level is effectively 4 levels higher.
        }
        if( you.has_proficiency( proficiency_prof_trapsetting ) ) {
            proficiency_effect += 1;
            // Knowing how to set traps does give you a small bonus to disarming them as well, regardless of your other bonuses.
        }
        const float mean_roll = ( ( traps_skill_level + traps_knowledge_level ) / 2 ) +
                                ( weighted_stat_average / 4.0f ) + proficiency_effect;

        int roll = std::round( normal_roll( you.world(),  mean_roll, 3 ) );

        add_msg_debug( debugmode::DF_IEXAMINE, "Rolled %i, mean_roll %g. difficulty %i.", roll,
                       mean_roll, difficulty );

        //Difficulty 0 traps should succeed regardless of proficiencies. (i.e caltrops and nailboards)
        if( roll >= difficulty || difficulty == 0 ) {
            ccb::sim::messages::push( you.world(),  _( "You disarm the trap!" ) );
            on_disarmed( here, examp );
            if( difficulty > 1.25 * traps_skill_level ) { // failure might have set off trap
                you.practice( skill_traps, 1.5 * ( difficulty - traps_skill_level ) );
            }
        } else if( roll >= ( difficulty * .8 ) ) {
            ccb::sim::messages::push( you.world(),  _( "You fail to disarm the trap." ) );
            if( difficulty > 1.25 * traps_skill_level ) {
                you.practice( skill_traps, 1.5 * ( difficulty - traps_skill_level ) );
            }
        } else {
            ccb::sim::messages::push( you.world(),  m_bad,
                                      _( "You fail to disarm the trap, and you set it off!" ) );
            trigger( here, examp, you );
            if( difficulty - roll <= 6 ) {
                // Give xp for failing, but not if we failed terribly (in which
                // case the trap may not be disarmable).
                you.practice( skill_traps, 2 * difficulty );
            }
        }
        //Picking up bubble wrap continuously could powerlevel trap proficiencies, with no risk involved.
        if( difficulty != 0 ) {
            you.practice_proficiency( proficiency_prof_traps, 5_minutes );
            // Disarming a trap gives you a token bonus to learning to set them properly.
            you.practice_proficiency( proficiency_prof_trapsetting, 30_seconds );
            you.practice_proficiency( proficiency_prof_disarming, 5_minutes );
        }

        return;
    }
}
