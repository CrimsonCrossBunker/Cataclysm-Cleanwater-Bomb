#include "domains/crafting/butchery.h"
#include "domains/items/item_location.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <functional>
#include <list>
#include <memory>
#include <utility>
#include "activities/activity_helpers.h"
#include "activities/activity_actor_definitions.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/json.h"
#include "sim/world/world_session_hooks.h"
#include "domains/items/item_uid.h"
#include <set>
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/crafting/butchery_split_internal.h"
#include "domains/items/itype.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/output_text.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/units.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/items/inventory_transaction.h"

static const activity_id ACT_BLEED( "ACT_BLEED" );
static const activity_id ACT_BUTCHER( "ACT_BUTCHER" );
static const activity_id ACT_BUTCHER_FULL( "ACT_BUTCHER_FULL" );
static const activity_id ACT_DISMEMBER( "ACT_DISMEMBER" );
static const activity_id ACT_DISSECT( "ACT_DISSECT" );
static const activity_id ACT_FIELD_DRESS( "ACT_FIELD_DRESS" );
static const activity_id ACT_QUARTER( "ACT_QUARTER" );
static const activity_id ACT_SKIN( "ACT_SKIN" );
static const harvest_drop_type_id harvest_drop_offal( "offal" );
static const json_character_flag json_flag_INSENSITIVITY( "INSENSITIVITY" );
static const json_character_flag json_flag_INSTANT_BLEED( "INSTANT_BLEED" );
static const morale_type morale_butcher( "morale_butcher" );
static const proficiency_id proficiency_prof_butchering_adv( "prof_butchering_adv" );
static const proficiency_id proficiency_prof_butchering_basic( "prof_butchering_basic" );
static const proficiency_id proficiency_prof_dissect_humans( "prof_dissect_humans" );
static const proficiency_id proficiency_prof_skinning_basic( "prof_skinning_basic" );
static const quality_id qual_BUTCHER( "BUTCHER" );
static const quality_id qual_CUT_FINE( "CUT_FINE" );
static const species_id species_ZOMBIE( "ZOMBIE" );

namespace io
{
    // *INDENT-OFF*
    template<>
    std::string enum_to_string<butcher_type>( butcher_type data )
    {
        switch( data ) {
        case butcher_type::BLEED: return "BLEED";
        case butcher_type::DISMEMBER: return "DISMEMBER";
        case butcher_type::DISSECT: return "DISSECT";
        case butcher_type::FIELD_DRESS: return "FIELD_DRESS";
        case butcher_type::FULL: return "FULL";
        case butcher_type::QUARTER: return "QUARTER";
        case butcher_type::QUICK: return "QUICK";
        case butcher_type::SKIN: return "SKIN";
        case butcher_type::NUM_TYPES: break;
        }
        cata_fatal( "Invalid valid_target" );
    }
    // *INDENT-ON*

} // namespace io

std::string butcher_progress_var( const butcher_type action )
{
    return io::enum_to_string( action ) + "_progress";
}

std::string butcher_progress_time_var()
{
    return "butchery_progress_time";
}

// How much of `butcher_type` has already been completed, in range [0..1], 0=not started yet, 1=completed.
// used for resuming previously started butchery
double butcher_get_progress( const item &corpse_item, const butcher_type action )
{
    return corpse_item.get_var( butcher_progress_var( action ), 0.0 );
}

butcher_type get_butcher_type( player_activity *act )
{
    butcher_type action = butcher_type::QUICK;
    if( act->id() == ACT_BUTCHER ) {
        action = butcher_type::QUICK;
    } else if( act->id() == ACT_BUTCHER_FULL ) {
        action = butcher_type::FULL;
    } else if( act->id() == ACT_FIELD_DRESS ) {
        action = butcher_type::FIELD_DRESS;
    } else if( act->id() == ACT_QUARTER ) {
        action = butcher_type::QUARTER;
    } else if( act->id() == ACT_DISSECT ) {
        action = butcher_type::DISSECT;
    } else if( act->id() == ACT_BLEED ) {
        action = butcher_type::BLEED;
    } else if( act->id() == ACT_SKIN ) {
        action = butcher_type::SKIN;
    } else if( act->id() == ACT_DISMEMBER ) {
        action = butcher_type::DISMEMBER;
    }
    return action;
}

bool character_has_butchery_empathy( const Character &character, const mtype_id &corpse )
{
    return ( corpse == mtype_id::NULL_ID() || !corpse->in_species( species_ZOMBIE ) ) &&
           ccb::domains::character::empathizes_with_monster( character,  corpse );
}

static std::string butchery_empathy_prompt( const Character &you, const mtype_id &monster )
{
    const ccb::sim::WorldRuntime *const wr = you.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    const bool you_empathize = character_has_butchery_empathy( you, monster );
    bool nearby_empathetic_npc = false;
    if( wr->creatures() != nullptr ) {
        for( const npc &guy : wr->creatures()->all_npcs() ) {
            if( guy.getID() != you.getID() && guy.is_active() && guy.sees( here, you ) &&
                character_has_butchery_empathy( guy, monster ) ) {
                nearby_empathetic_npc = true;
                break;
            }
        }
    }
    if( you_empathize && nearby_empathetic_npc ) {
        return _( "Really desecrate the mortal remains of this being by butchering them for meat?  You feel others may take issue with your action." );
    }
    if( you_empathize ) {
        return _( "Really desecrate the mortal remains of this being by butchering them for meat?" );
    }
    if( nearby_empathetic_npc ) {
        return _( "Really take this thing apart?  You feel others may take issue with your action." );
    }
    return {};
}

static bool butchery_needs_empathy_check( const Character &who, butcher_type action )
{
    return action != butcher_type::DISMEMBER &&
           !( action == butcher_type::DISSECT && who.has_proficiency( proficiency_prof_dissect_humans ) );
}

static bool check_anger_empathetic_npcs_with_cannibalism( const Character &you,
        const mtype_id &monster, const std::optional<bool> &consent )
{
    if( !( you.world() != nullptr && you.world()->controls() != nullptr ?
           you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
        return true;
    }
    const std::string prompt = butchery_empathy_prompt( you, monster );
    if( !prompt.empty() ) {
        bool allowed = false;
        if( consent ) {
            allowed = *consent;
        } else {
            const ccb::protocol::ChoiceAnswer *const empathy_ans = ccb::sim::ChoiceSession::query_active(
                        you.world(),
                        ccb::protocol::ChoiceSpec::confirm( "butchery::empathy", prompt ) );
            allowed = empathy_ans != nullptr && !empathy_ans->cancelled && empathy_ans->confirmed;
        }
        if( !allowed ) {
            return false;
        }
    }
    const ccb::sim::WorldRuntime *const wr = you.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr || &you != &wr->u() ) {
        // Per-player NPC relationships are migrated with the dialogue domain;
        // never apply another player's deed to the host's op_of_u in the interim.
        return true;
    }
    cata_assert( wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    if( wr->creatures() != nullptr ) {
        for( npc &guy : wr->creatures()->all_npcs() ) {
            if( guy.is_active() && guy.sees( here, you ) &&
                character_has_butchery_empathy( guy, monster ) ) {
                guy.say( _( "<swear!>?  Are you butchering them?  That's not okay, <name_b>." ) );
                // massive opinion penalty
                guy.op_of_u.trust -= 5;
                guy.op_of_u.value -= 5;
                guy.op_of_u.anger += 5;
                if( guy.turned_hostile() ) {
                    guy.make_angry();
                }
            }
        }
    }

    return true;
}

void butchery_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "corpse", corpse );
    out.member( "type", type );
    out.member( "action", static_cast<int>( action ) );
    out.member( "allow_theft", allow_theft );
    out.member( "allow_desecration", allow_desecration );
    out.end_object();
}

void butchery_selection::deserialize( const JsonObject &data )
{
    data.read( "corpse", corpse, true );
    data.read( "type", type, true );
    action = static_cast<butcher_type>( data.get_int( "action" ) );
    data.read( "allow_theft", allow_theft );
    data.read( "allow_desecration", allow_desecration );
}

bool accessible_butchery_corpse( Character &who, const item_location &corpse )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    return corpse && corpse->is_corpse() &&
           !activity_helpers::activity_item_reserved_for_other( *corpse, who ) &&
           resolve_item_source( who, here, capture_item_source( who, corpse ) ) == corpse &&
           ( corpse.held_by( who ) || ( ccb::domains::maps::accessible_items( here,  corpse.pos_bub( here ) ) &&
                                        here.clear_path( who.pos_bub(), corpse.pos_bub( here ), 1, 1, 100 ) ) );
}

bool query_butchery_selection( Character &who, const std::vector<item_location> &corpses,
                               butcher_type action, std::vector<butchery_selection> &selected )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    const character_action_guard lifetime( who );
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const auto context = here.get_context_reference();
    const auto origin = who.pos_abs();
    selected.clear();
    if( action < butcher_type::BLEED || action >= butcher_type::NUM_TYPES || corpses.empty() ) {
        return false;
    }
    const bool controlled = who.world() != nullptr && who.world()->controls() != nullptr ?
                            who.world()->controls()->controlled( who ) : who.has_native_player_control();
    std::set<mtype_id> confirmed;
    size_t corpse_idx = 0;
    for( const item_location &corpse : corpses ) {
        const size_t current_idx = corpse_idx++;
        if( !accessible_butchery_corpse( who, corpse ) ||
            !butcher_action_applicable( who, *corpse, action ) ) {
            continue;
        }
        butchery_selection selection;
        selection.corpse = capture_item_source( who, corpse );
        selection.type = ccb::domains::items::get_mtype( *(corpse) )->id;
        selection.action = action;
        selection.allow_theft = !corpse->is_owned_by( who, true );
        if( selection.allow_theft ) {
            if( !controlled ) {
                return false;
            }
            const ccb::protocol::ChoiceAnswer *const theft_ans = ccb::sim::ChoiceSession::query_active(
                        who.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "butchery::theft#" + std::to_string( current_idx ),
                            string_format( _( "Butchering the %s may anger the people who own it, continue?" ),
                                           corpse->tname() ) ) );
            if( !theft_ans || theft_ans->cancelled || !theft_ans->confirmed ) {
                return false;
            }
        }
        if( !lifetime || !context || who.pos_abs() != origin || !corpse ) {
            return false;
        }
        if( butchery_needs_empathy_check( who, action ) && confirmed.insert( selection.type ).second ) {
            const std::string prompt = butchery_empathy_prompt( who, selection.type );
            if( !prompt.empty() ) {
                if( !controlled ) {
                    return false;
                }
                const ccb::protocol::ChoiceAnswer *const empathy_ans = ccb::sim::ChoiceSession::query_active(
                            who.world(),
                            ccb::protocol::ChoiceSpec::confirm(
                                "butchery::empathy#" + selection.type.str(), prompt ) );
                if( !empathy_ans || empathy_ans->cancelled || !empathy_ans->confirmed ) {
                    return false;
                }
            }
        }
        if( !lifetime || !context || who.pos_abs() != origin || !corpse ||
            !corpse->is_corpse() || ccb::domains::items::get_mtype( *(corpse) )->id != selection.type ||
            resolve_item_source( who, here, selection.corpse ) != corpse ) {
            return false;
        }
        selection.allow_desecration = true;
        selected.push_back( selection );
    }
    return !selected.empty();
}

bool start_owned_butchery( Character &who, const std::vector<butchery_selection> &selected )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( ( wr->mp_hooks() != nullptr &&
          wr->mp_hooks()->is_client_mode( *wr ) ) ||
        who.mind().activity || who.get_moves() <= 0 || who.is_dead_state() ||
        !who.has_morale_to_craft() || selected.empty() ) {
        return false;
    }
    std::set<int64_t> seen;
    std::vector<butchery_data> corpses;
    for( const butchery_selection &selection : selected ) {
        item_location corpse = resolve_item_source( who, here, selection.corpse );
        if( selection.corpse.kind != "map" || selection.corpse.path.size() != 1 ||
            selection.action < butcher_type::BLEED || selection.action >= butcher_type::NUM_TYPES ||
            !accessible_butchery_corpse( who, corpse ) || ccb::domains::items::get_mtype( *(corpse) )->id != selection.type ||
            !seen.insert( corpse->uid().get_value() ).second ||
            !butcher_action_applicable( who, *corpse, selection.action ) ||
            ( !selection.allow_theft && !corpse->is_owned_by( who, true ) ) ||
            ( butchery_needs_empathy_check( who, selection.action ) && !selection.allow_desecration &&
              !butchery_empathy_prompt( who, selection.type ).empty() ) ) {
            return false;
        }
        butchery_data work( corpse, selection.action );
        work.corpse_type = selection.type;
        work.allow_desecration = selection.allow_desecration;
        work.allow_theft = selection.allow_theft;
        corpses.push_back( work );
    }
    who.assign_activity( butchery_activity_actor( std::move( corpses ) ) );
    return true;
}

static bool check_butchery_empathy_and_morale(
    Character &you, const mtype &corpse, const butcher_type action,
    const std::optional<bool> &allow_desecration )
{
    if( action == butcher_type::DISSECT ) {
        if( you.has_proficiency( proficiency_prof_dissect_humans ) ) {
            if( character_has_butchery_empathy( you, corpse.id ) ) {
                you.add_msg_if_player( m_good, SNIPPET.random_from_category(
                                           "msg_human_dissection_with_prof", you.world() ).value_or( translation() ).translated() );
            }
            return true;
        }
        if( !check_anger_empathetic_npcs_with_cannibalism( you, corpse.id, allow_desecration ) ) {
            you.add_msg_if_player( m_good, _( "It needs a coffin, not a knife." ) );
            return false;
        }
        if( character_has_butchery_empathy( you, corpse.id ) ) {
            you.add_msg_if_player( m_good, SNIPPET.random_from_category(
                                       "msg_human_dissection_no_prof", you.world() ).value_or( translation() ).translated() );
            const int penalty = you.has_flag( json_flag_INSENSITIVITY ) ? -20 : -40;
            you.add_morale( morale_butcher, penalty, 0, 1_days, 2_hours );
        }
        return true;
    }
    if( action == butcher_type::DISMEMBER ) {
        return true;
    }
    if( !check_anger_empathetic_npcs_with_cannibalism( you, corpse.id, allow_desecration ) ) {
        you.add_msg_if_player( m_good, you.has_proficiency( proficiency_prof_dissect_humans )
                               ? _( "You were trained for autopsies, not butchery." )
                               : _( "It needs a coffin, not a knife." ) );
        return false;
    }
    if( character_has_butchery_empathy( you, corpse.id ) ) {
        you.add_msg_if_player( m_good, SNIPPET.random_from_category(
                                   "msg_human_butchery", you.world() ).value_or( translation() ).translated() );
        const int penalty = you.has_flag( json_flag_INSENSITIVITY ) ? -25 : -50;
        you.add_morale( morale_butcher, penalty, 0, 2_days, 3_hours );
    }
    return true;
}

bool set_up_butchery( Character &you, const butchery_data &bd )
{
    const int factor = you.max_quality( bd.b_type == butcher_type::DISSECT ? qual_CUT_FINE :
                                        qual_BUTCHER, pickup_range );

    const butcher_type action = bd.b_type;
    const item &corpse_item = *bd.corpse;
    const mtype &corpse = *ccb::domains::items::get_mtype( corpse_item );

    if( bd.b_type != butcher_type::DISSECT ) {
        if( factor == INT_MIN ) {
            you.add_msg_if_player( m_info,
                                   _( "None of your cutting tools are suitable for butchering." ) );
            return false;
        }
    }

    if( bd.b_type == butcher_type::DISSECT && factor == 0 ) {
        you.add_msg_if_player( m_info, _( "None of your tools are sharp and precise enough to do that." ) );
        return false;
    }

    const requirement_id butchery_requirement = bd.req;
    if( !butchery_requirement->can_make_with_inventory(
            &you, you.crafting_inventory( you.pos_bub(), pickup_range ), is_crafting_component ) ) {
        std::string popup_output = _( "You can't butcher this; you are missing some tools.\n" );
        for( const std::string &str : butchery_requirement->get_folded_components_list(
                 &you, 45, c_light_gray, you.crafting_inventory( you.pos_bub(), pickup_range ),
                 is_crafting_component ) ) {
            popup_output += str + '\n';
        }
        for( const std::string &str : butchery_requirement->get_folded_tools_list(
                 &you, 45, c_light_gray, you.crafting_inventory( you.pos_bub(), pickup_range ) ) ) {
            popup_output += str + '\n';
        }
        const ccb::sim::WorldRuntime *const wr = you.world();
        if( wr != nullptr && wr->primary_avatar() != nullptr && &you == &wr->u() ) {
            ccb::sim::messages::push( wr, m_info, "%s", popup_output );
        } else {
            you.add_msg_if_player( m_info, "%s", popup_output );
        }
        return false;
    }

    if( bd.b_type == butcher_type::BLEED && ( corpse_item.has_flag( flag_BLED ) ||
            corpse_item.has_flag( flag_QUARTERED ) || corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ||
            corpse_item.has_flag( flag_FIELD_DRESS ) ) ) {
        you.add_msg_if_player( m_info, _( "This corpse has already been bled." ) );
        return false;
    }
    if( action == butcher_type::DISSECT && ( corpse_item.has_flag( flag_QUARTERED ) ||
            corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) ) {
        you.add_msg_if_player( m_info,
                               _( "It would be futile to dissect this badly damaged corpse." ) );
        return false;
    }
    if( action == butcher_type::FIELD_DRESS && ( corpse_item.has_flag( flag_FIELD_DRESS ) ||
            corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) ) {
        you.add_msg_if_player( m_info, _( "This corpse is already field dressed." ) );
        return false;
    }
    if( action == butcher_type::SKIN && corpse_item.has_flag( flag_SKINNED ) ) {
        you.add_msg_if_player( m_info, _( "This corpse is already skinned." ) );
        return false;
    }
    if( action == butcher_type::QUARTER ) {
        if( corpse.size == creature_size::tiny ) {
            you.add_msg_if_player( m_bad, _( "This corpse is too small to quarter without damaging." ),
                                   corpse.nname() );
            return false;
        }
        if( corpse_item.has_flag( flag_QUARTERED ) ) {
            you.add_msg_if_player( m_bad, _( "This is already quartered." ), corpse.nname() );
            return false;
        }
        if( !( corpse_item.has_flag( flag_FIELD_DRESS ) ||
               corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) &&
            ccb::domains::items::get_mtype( corpse_item )->harvest->has_entry_type( harvest_drop_offal ) ) {
            you.add_msg_if_player( m_bad, _( "You need to perform field dressing before quartering." ),
                                   corpse.nname() );
            return false;
        }
    }

    if( !check_butchery_empathy_and_morale( you, corpse, action, bd.allow_desecration ) ) {
        return false;
    }

    if( bd.b_type != butcher_type::DISSECT && factor < 10 &&
        ccb::sim::random::chance( you.world(), 3 ) ) {
        you.add_msg_if_player( m_bad,
                               _( "You don't trust the quality of your tools, but carry on anyway." ) );
    } else if( bd.b_type == butcher_type::DISSECT ) {
        switch( factor ) {
            case 1:
                you.add_msg_if_player( m_info, _( "You could use a better tool, but this will do." ) );
                break;
            case 2:
                you.add_msg_if_player( m_info, _( "This tool is great, but you still would like a scalpel." ) );
                break;
            case 3:
                you.add_msg_if_player( m_info, _( "You dissect the corpse with a trusty scalpel." ) );
                break;
            case 5:
                you.add_msg_if_player( m_info,
                                       _( "You dissect the corpse with a sophisticated system of surgical grade scalpels." ) );
                break;
        }
    }

    return true;
}

int butcher_time_to_cut( Character &you, const item &corpse_item, const butcher_type action )
{
    const mtype &corpse = *ccb::domains::items::get_mtype( corpse_item );
    const int factor = you.max_quality( action == butcher_type::DISSECT ? qual_CUT_FINE : qual_BUTCHER,
                                        pickup_range );
    // in moves
    int time_to_cut;
    switch( corpse.size ) {
        // Time (roughly) in turns to cut up the corpse
        case creature_size::tiny:
            time_to_cut = 150;
            break;
        case creature_size::small:
            time_to_cut = 300;
            break;
        case creature_size::medium:
            time_to_cut = 450;
            break;
        case creature_size::large:
            time_to_cut = 600;
            break;
        case creature_size::huge:
            time_to_cut = 1800;
            break;
        default:
            debugmsg( "ERROR: Invalid creature_size on %s", corpse.nname() );
            time_to_cut = 450; // default to medium
            break;
    }

    // At factor 0, base 100 time_to_cut remains 100. At factor 50, it's 50 , at factor 75 it's 25
    time_to_cut *= std::max( 25, 100 - factor );

    switch( action ) {
        case butcher_type::QUICK:
            break;
        case butcher_type::BLEED:
            if( you.has_flag( json_flag_INSTANT_BLEED ) ) {
                time_to_cut = 1;
            }
            break;
        case butcher_type::FULL:
            if( !corpse_item.has_flag( flag_FIELD_DRESS ) || corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) {
                time_to_cut *= 6;
            } else {
                time_to_cut *= 4;
            }
            break;
        case butcher_type::FIELD_DRESS:
        case butcher_type::SKIN:
            time_to_cut *= 2;
            break;
        case butcher_type::QUARTER:
            time_to_cut /= 4;
            if( time_to_cut < 1200 ) {
                time_to_cut = 1200;
            }
            break;
        case butcher_type::DISMEMBER:
            time_to_cut /= 10;
            if( time_to_cut < 600 ) {
                time_to_cut = 600;
            }
            break;
        case butcher_type::DISSECT:
            time_to_cut *= 6;
            break;
        case butcher_type::NUM_TYPES:
            debugmsg( "ERROR: Invalid butcher_type" );
            break;
    }

    if( corpse_item.has_flag( flag_QUARTERED ) ) {
        time_to_cut /= 4;
    }

    double butch_basic = you.get_proficiency_practice( proficiency_prof_butchering_basic );
    double butch_adv = you.get_proficiency_practice( proficiency_prof_butchering_adv );
    double skin_basic = you.get_proficiency_practice( proficiency_prof_skinning_basic );
    double penalty_small = 0.5;
    double penalty_big = 1.5;

    int prof_butch_penalty = penalty_big * ( 1 - butch_basic ) + penalty_small * ( 1 - butch_adv );
    int prof_skin_penalty = penalty_small * ( 1 - skin_basic );

    // there supposed to be a code for book mitigation, but we don't have any book fitting for this

    if( action == butcher_type::FULL ) {
        // 40% of butchering and gutting, 40% of skinning, 20% another activities
        time_to_cut *= 0.4 * ( 1 + prof_butch_penalty ) + 0.4 * ( 1 + prof_skin_penalty ) + 0.2;
    }

    if( action == butcher_type::QUICK ) {
        // 70% of butchery, 15% skinning, 15% another activities
        time_to_cut *= 0.7 * ( 1 + prof_butch_penalty ) + 0.15 * ( 1 + prof_skin_penalty ) + 0.15;
    }

    if( action == butcher_type::FIELD_DRESS ) {
        time_to_cut *= 1 + prof_butch_penalty;
    }

    if( action == butcher_type::SKIN ) {
        time_to_cut *= 1 + prof_skin_penalty;
    }

    time_to_cut *= ( 1.0f - ( ccb::domains::character::get_num_crafting_helpers( you,  3 ) / 10.0f ) );
    return time_to_cut;
}
