#include "butchery.h"

#include <item_location.h>
#include <type_id.h>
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
#include "activity_actor_definitions.h"
#include "cata_scope_helpers.h"
#include "character_action_guard.h"
#include "json.h"
#include "mp_client_conn.h"
#include "item_uid.h"
#include <set>
#include "avatar.h"
#include "butchery_requirements.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "debug.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "item.h"
#include "itype.h"
#include "map.h"
#include "messages.h"
#include "mtype.h"
#include "npc.h"
#include "npc_opinion.h"
#include "output.h"
#include "player_activity.h"
#include "player_control.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "requirements.h"
#include "rng.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "sim/prompts/crafting_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "sim/world/world_runtime.h"
#include "units.h"
#include "weakpoint.h"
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
static const activity_id ACT_MULTIPLE_BUTCHER( "ACT_MULTIPLE_BUTCHER" );
static const activity_id ACT_QUARTER( "ACT_QUARTER" );
static const activity_id ACT_SKIN( "ACT_SKIN" );

static const harvest_drop_type_id harvest_drop_blood( "blood" );
static const harvest_drop_type_id harvest_drop_bone( "bone" );
static const harvest_drop_type_id harvest_drop_flesh( "flesh" );
static const harvest_drop_type_id harvest_drop_offal( "offal" );
static const harvest_drop_type_id harvest_drop_skin( "skin" );

static const itype_id itype_burnt_out_bionic( "burnt_out_bionic" );
static const itype_id itype_demihuman_flesh( "demihuman_flesh" );
static const itype_id itype_human_flesh( "human_flesh" );
static const itype_id itype_mutant_human_flesh( "mutant_human_flesh" );

static const json_character_flag json_flag_INSENSITIVITY( "INSENSITIVITY" );
static const json_character_flag json_flag_INSTANT_BLEED( "INSTANT_BLEED" );

static const morale_type morale_butcher( "morale_butcher" );

static const proficiency_id proficiency_prof_butchering_adv( "prof_butchering_adv" );
static const proficiency_id proficiency_prof_butchering_basic( "prof_butchering_basic" );
static const proficiency_id proficiency_prof_dissect_humans( "prof_dissect_humans" );
static const proficiency_id proficiency_prof_physiology( "prof_physiology" );
static const proficiency_id proficiency_prof_skinning_adv( "prof_skinning_adv" );
static const proficiency_id proficiency_prof_skinning_basic( "prof_skinning_basic" );

static const quality_id qual_BUTCHER( "BUTCHER" );
static const quality_id qual_CUT_FINE( "CUT_FINE" );

static const skill_id skill_firstaid( "firstaid" );
static const skill_id skill_survival( "survival" );

static const species_id species_HUMAN( "HUMAN" );
static const species_id species_ZOMBIE( "ZOMBIE" );

static bool is_human_autopsy_corpse( const mtype &corpse )
{
    // NO A BUG: don't try to be clever and "fix" it.
    if( corpse.id == mtype_id::NULL_ID() || corpse.in_species( species_HUMAN ) ) {
        for( const harvest_entry &entry : corpse.harvest->entries() ) {
            // It also counts if zombie human can be butchered out human flesh.
            if( entry.type == harvest_drop_flesh &&
                ( entry.drop == itype_human_flesh.str() ||
                  entry.drop == itype_mutant_human_flesh.str() ||
                  entry.drop == itype_demihuman_flesh.str() ) ) {
                return true;
            }
        }
    }
    return false;
}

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

static bool check_butcher_dissect( const int roll, const ccb::sim::WorldRuntime *world )
{
    // Failure rates for dissection rolls
    // 100% at roll 0, 66% at roll 1, 50% at roll 2, 40% @ 3, 33% @ 4, 28% @ 5, ... , 16% @ 10
    // Roll is roughly a rng(0, -3 + 1st_aid + fine_cut_quality + 1/2 electronics + small_dex_bonus)
    // Roll is reduced by corpse damage level, but to no less then 0
    add_msg_debug( debugmode::DF_ACT_BUTCHER, "Roll = %i", roll );
    add_msg_debug( debugmode::DF_ACT_BUTCHER, "Failure chance = %f%%",
                   ( 10.0f / ( 10.0f + roll * 5.0f ) ) * 100.0f );
    const bool failed = ccb::sim::random::ratio( world, 10, ( 10 + roll * 5 ) );
    return !failed;
}

struct butchery_product {
    item value;
    tripoint_bub_ms position;
    bool collect_liquid = false;
    bool direct_placement = false;
};

static void butcher_dissect_item( const ccb::sim::WorldRuntime *const world, const item &what,
                                  const tripoint_bub_ms &pos, const time_point &age, const int roll,
                                  std::vector<butchery_product> &products )
{
    if( roll < 0 ) {
        return;
    }
    const bool success = check_butcher_dissect( roll, world );
    if( ccb::domains::items::is_bionic( what ) && !success ) {
        item burnt_out_cbm( itype_burnt_out_bionic, age );
        ccb::sim::messages::push( world, m_good, _( "You discover a %s!" ), burnt_out_cbm.tname() );
        products.push_back( { std::move( burnt_out_cbm ), pos, false, true } );
    } else if( success ) {
        ccb::sim::messages::push( world, m_good, _( "You discover a %s!" ), what.tname() );
        products.push_back( { what, pos, false, true } );
    }
}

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
    if( !prompt.empty() && !( consent ? *consent :
                              ccb::sim::prompts::confirm_actor_yn_or_decline(
                                  you, "butchery::empathy", prompt ) ) ) {
        return false;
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
    std::set<mtype_id> confirmed;
    for( const item_location &corpse : corpses ) {
        if( !accessible_butchery_corpse( who, corpse ) ||
            !butcher_action_applicable( who, *corpse, action ) ) {
            continue;
        }
        butchery_selection selection;
        selection.corpse = capture_item_source( who, corpse );
        selection.type = ccb::domains::items::get_mtype( *(corpse) )->id;
        selection.action = action;
        selection.allow_theft = !corpse->is_owned_by( who, true );
        if( selection.allow_theft && !ccb::sim::prompts::confirm_actor_yn_or_decline(
                who, "butchery::theft",
                string_format( _( "Butchering the %s may anger the people who own it, continue?" ),
                               corpse->tname() ) ) ) {
            return false;
        }
        if( !lifetime || !context || who.pos_abs() != origin || !corpse ) {
            return false;
        }
        if( butchery_needs_empathy_check( who, action ) && confirmed.insert( selection.type ).second ) {
            const std::string prompt = butchery_empathy_prompt( who, selection.type );
            if( !prompt.empty() && !ccb::sim::prompts::confirm_actor_yn_or_decline(
                    who, "butchery::empathy", prompt ) ) {
                return false;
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
    if( ( wr->multiplayer_session() != nullptr &&
          cata_mp::is_client_mode( *wr->multiplayer_session() ) ) ||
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
        } else if( factor < 10 && ccb::sim::random::chance( you.world(),  3 ) ) {
            you.add_msg_if_player( m_bad,
                                   _( "You don't trust the quality of your tools, but carry on anyway." ) );
        }
    }

    if( bd.b_type == butcher_type::DISSECT ) {
        switch( factor ) {
            case 0:
                you.add_msg_if_player( m_info, _( "None of your tools are sharp and precise enough to do that." ) );
                return false;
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
            ccb::sim::prompts::notify_crafting_popup( "butchery::missing_tools", popup_output );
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

    return check_butchery_empathy_and_morale( you, corpse, action, bd.allow_desecration );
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

// this function modifies the input weight by its damage level, depending on the bodypart
static int corpse_damage_effect( int weight, const harvest_drop_type_id &entry_type,
                                 int damage_level )
{
    const float slight_damage = 0.9f;
    const float damage = 0.75f;
    const float high_damage = 0.5f;
    const int destroyed = 0;

    switch( damage_level ) {
        case 2:
            // "damaged"
            if( entry_type == harvest_drop_offal ) {
                return std::round( weight * damage );
            }
            if( entry_type == harvest_drop_skin ) {
                return std::round( weight * damage );
            }
            if( entry_type == harvest_drop_flesh ) {
                return std::round( weight * slight_damage );
            }
            break;
        case 3:
            // "mangled"
            if( entry_type == harvest_drop_offal ) {
                return destroyed;
            }
            if( entry_type == harvest_drop_skin ) {
                return std::round( weight * high_damage );
            }
            if( entry_type == harvest_drop_bone ) {
                return std::round( weight * slight_damage );
            }
            if( entry_type == harvest_drop_flesh ) {
                return std::round( weight * damage );
            }
            break;
        case 4:
            // "pulped"
            if( entry_type == harvest_drop_offal ) {
                return destroyed;
            }
            if( entry_type == harvest_drop_skin ) {
                return destroyed;
            }
            if( entry_type == harvest_drop_bone ) {
                return std::round( weight * damage );
            }
            if( entry_type == harvest_drop_flesh ) {
                return std::round( weight * high_damage );
            }
            break;
        default:
            // "bruised" modifier is almost impossible to avoid; also includes no modifier (zero damage)
            break;
    }
    return weight;
}

static int butchery_dissect_skill_level( Character &you, int tool_quality,
        const harvest_drop_type_id &htype )
{
    // DISSECT has special case factor calculation and results.
    if( htype.is_valid() ) {
        float sk_total = 0;
        int sk_count = 0;
        for( const skill_id &sk : htype->get_harvest_skills() ) {
            sk_total += ccb::domains::character::get_average_skill_level( you,  sk );
            sk_count++;
        }
        return round( ( sk_total + tool_quality ) / ( sk_count > 0 ? sk_count : 1 ) );
    }
    return round( ccb::domains::character::get_average_skill_level( you,  skill_survival ) );
}

int roll_butchery_dissect( int skill_level, int dex, int tool_quality,
                           const ccb::sim::WorldRuntime *world )
{
    double skill_shift = 0.0;
    ///\EFFECT_SURVIVAL randomly increases butcher rolls
    skill_shift += rng_float( world,  0, skill_level - 3 );
    ///\EFFECT_DEX >8 randomly increases butcher rolls, slightly, <8 decreases
    skill_shift += rng_float( world,  0, dex - 8 ) / 4.0;

    if( tool_quality < 0 ) {
        skill_shift -= rng_float( world,  0, -tool_quality / 5.0 );
    } else {
        skill_shift += std::min( tool_quality, 4 );
    }

    return static_cast<int>( std::round( skill_shift ) );
}

// A number between 0 and 1 that represents how much usable material can be harvested
// as a fraction of the maximum possible amount.
static double butchery_dissect_yield_mult( int skill_level, int dex, int tool_quality )
{
    const double skill_score = skill_level / 10.0;
    const double tool_score = ( tool_quality + 50.0 ) / 100.0;
    const double dex_score = dex / 20.0;
    return 0.5 * clamp( skill_score, 0.0, 1.0 ) +
           0.3 * clamp( tool_score, 0.0, 1.0 ) +
           0.2 * clamp( dex_score, 0.0, 1.0 );
}

static std::vector<item> create_charge_items( const itype *drop, int count,
        const harvest_entry &entry, const item *corpse_item, const Character &you )
{
    std::vector<item> objs;
    while( count > 0 ) {
        item obj( drop, calendar::now( you.world() ), 1 );
        obj.charges = std::min( count, default_tile_volume / obj.volume() );
        count -= obj.charges;

        if( ccb::domains::items::has_temperature( obj ) ) {
            ccb::domains::items::set_item_temperature( obj,  corpse_item->temperature );
            if( ccb::domains::items::goes_bad( obj ) ) {
                ccb::domains::items::set_rot( obj,  ccb::domains::items::get_rot( *(corpse_item) ) );
            }
        }
        for( const flag_id &flg : entry.flags ) {
            obj.set_flag( flg );
        }
        for( const fault_id &flt : entry.faults ) {
            ccb::domains::items::set_fault( obj,  flt, false, nullptr, true );
        }
        if( !you.mind().backlog.empty() && you.mind().backlog.front().id() == ACT_MULTIPLE_BUTCHER ) {
            activity_helpers::mark_activity_item( obj, you );

        }
        objs.push_back( obj );
    }
    return objs;
}

static bool apply_harvest_entry_action_modifiers(
    const butcher_type action, const item &corpse_item, const mtype &mt,
    const harvest_entry &entry, int &roll, const ccb::sim::WorldRuntime *world )
{
    if( action == butcher_type::QUICK ) {
        if( entry.type == harvest_drop_flesh ) {
            roll /= 4;
        } else if( entry.type == harvest_drop_bone ) { // NOLINT(bugprone-branch-clone)
            roll /= 2;
        } else if( mt.size >= creature_size::medium && entry.type == harvest_drop_skin ) {
            roll /= 2;
        } else if( entry.type == harvest_drop_offal ) {
            roll /= 5;
        } else {
            return false;
        }
    }
    if( action == butcher_type::DISMEMBER ) {
        roll = 0;
    }
    if( action == butcher_type::FIELD_DRESS ) {
        if( entry.type == harvest_drop_bone ) {
            roll = ccb::sim::random::range( world,  0, roll / 2 );
        }
        if( entry.type == harvest_drop_flesh || entry.type == harvest_drop_skin ) {
            return false;
        }
    }
    if( action == butcher_type::BLEED && entry.type != harvest_drop_blood ) {
        return false;
    }
    if( action == butcher_type::SKIN ) {
        if( entry.type != harvest_drop_skin ) {
            return false;
        }
        if( corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) {
            roll = ccb::sim::random::range( world,  0, roll );
        }
    }
    if( ( action == butcher_type::FULL || action == butcher_type::QUICK ) &&
        corpse_item.has_flag( flag_FIELD_DRESS ) ) {
        if( entry.type == harvest_drop_offal ) {
            return false;
        }
        if( entry.type == harvest_drop_bone ) {
            roll = ( roll / 2 ) + ccb::sim::random::range( world,  roll / 2, roll );
        }
    }
    if( ( action == butcher_type::FULL || action == butcher_type::QUICK ) &&
        corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) {
        if( entry.type == harvest_drop_offal ) {
            return false;
        }
        if( entry.type == harvest_drop_bone ) {
            roll = ( roll / 2 ) + ccb::sim::random::range( world,  roll / 2, roll );
        }
        if( entry.type == harvest_drop_flesh || entry.type == harvest_drop_skin ) {
            roll = ccb::sim::random::range( world,  0, roll );
        }
    }
    if( corpse_item.has_flag( flag_QUARTERED ) ) {
        roll /= 4;
    }
    return true;
}

static void emit_harvest_drop_products(
    const butcher_type action, const item &corpse_item, const mtype &mt,
    const harvest_entry &entry, const itype *drop, int roll,
    const tripoint_bub_ms &corpse_loc, Character &you,
    std::vector<butchery_product> &products )
{
    const translation msg = action == butcher_type::FIELD_DRESS ?
                            entry.type->field_dress_msg( roll > 0 ) :
                            action == butcher_type::QUICK || action == butcher_type::FULL ||
                            action == butcher_type::DISMEMBER ? entry.type->butcher_msg( roll > 0 ) : translation();
    if( !msg.empty() ) {
        you.add_msg_if_player( m_bad, msg.translated() );
    }
    if( roll <= 0 ) {
        you.add_msg_if_player( m_bad, _( "You fail to harvest: %s" ), drop->nname( 1 ) );
        return;
    }
    if( drop->phase == phase_id::LIQUID ) {
        item obj( drop, calendar::now( you.world() ), roll );
        if( ccb::domains::items::has_temperature( obj ) ) {
            ccb::domains::items::set_item_temperature( obj, corpse_item.temperature );
            if( ccb::domains::items::goes_bad( obj ) ) {
                ccb::domains::items::set_rot( obj, ccb::domains::items::get_rot( corpse_item ) );
            }
        }
        for( const flag_id &flg : entry.flags ) {
            obj.set_flag( flg );
        }
        for( const fault_id &flt : entry.faults ) {
            ccb::domains::items::remove_fault( obj, flt );
        }
        if( action != butcher_type::BLEED ) {
            if( !corpse_item.has_flag( flag_BLED ) ) {
                products.push_back( { std::move( obj ), corpse_loc } );
            }
        } else {
            products.push_back( { std::move( obj ), corpse_loc, true } );
        }
    } else if( drop->count_by_charges() ) {
        std::vector<item> objs = create_charge_items( drop, roll, entry, &corpse_item, you );
        for( item &obj : objs ) {
            products.push_back( { obj, corpse_loc } );
        }
    } else {
        item obj( drop, calendar::now( you.world() ) );
        ccb::domains::items::set_mtype( obj, &mt );
        if( ccb::domains::items::has_temperature( obj ) ) {
            ccb::domains::items::set_item_temperature( obj, corpse_item.temperature );
            if( ccb::domains::items::goes_bad( obj ) ) {
                ccb::domains::items::set_rot( obj, ccb::domains::items::get_rot( corpse_item ) );
            }
        }
        for( const flag_id &flg : entry.flags ) {
            obj.set_flag( flg );
        }
        for( const fault_id &flt : entry.faults ) {
            ccb::domains::items::remove_fault( obj, flt );
        }
        if( !you.mind().backlog.empty() && you.mind().backlog.front().id() == ACT_MULTIPLE_BUTCHER ) {
            activity_helpers::mark_activity_item( obj, you );
        }
        for( int i = 0; i != roll; ++i ) {
            products.push_back( { obj, corpse_loc } );
        }
    }
    if( drop->phase != phase_id::LIQUID || action == butcher_type::BLEED ) {
        you.add_msg_if_player( m_good, _( "You harvest: %s" ), drop->nname( roll ) );
    }
}

static bool train_butchery_proficiencies(
    const butcher_type action, const mtype &mt, const int practice, const int tool_quality,
    const time_duration &moves_total, Character &you, const std::function<bool()> &continuing )
{
    if( action == butcher_type::DISSECT ) {
        you.practice( skill_firstaid, std::max( 0, practice ), mt.size + std::min( tool_quality, 3 ) + 2 );
        if( !continuing() ) {
            return false;
        }
        mt.families.practice_dissect( you );
        if( !continuing() ) {
            return false;
        }
        if( is_human_autopsy_corpse( mt ) ) {
            if( you.has_proficiency( proficiency_prof_physiology ) ) {
                const time_duration dur = mt.in_species( species_ZOMBIE ) ? moves_total * 0.15 : moves_total;
                you.practice_proficiency( proficiency_prof_dissect_humans, dur );
            } else {
                you.practice_proficiency( proficiency_prof_physiology, moves_total * 0.15 );
            }
            if( !continuing() ) {
                return false;
            }
        }
    } else {
        you.practice( skill_survival, std::max( 0, practice ), std::max( mt.size - creature_size::medium,
                0 ) + 4 );
        if( !continuing() ) {
            return false;
        }
    }

    const bool has_meat_or_offal = mt.harvest->has_entry_type( harvest_drop_flesh ) ||
                                   mt.harvest->has_entry_type( harvest_drop_offal );
    const bool has_skin = mt.harvest->has_entry_type( harvest_drop_skin );
    struct prof_step {
        butcher_type type;
        bool condition;
        const proficiency_id *basic;
        const proficiency_id *adv;
        double weight;
    };
    const std::array<prof_step, 6> steps = {{
        { butcher_type::FULL, has_meat_or_offal, &proficiency_prof_butchering_basic, &proficiency_prof_butchering_adv, 0.4 },
        { butcher_type::FULL, has_skin, &proficiency_prof_skinning_basic, &proficiency_prof_skinning_adv, 0.4 },
        { butcher_type::QUICK, has_meat_or_offal, &proficiency_prof_butchering_basic, &proficiency_prof_butchering_adv, 0.7 },
        { butcher_type::QUICK, has_skin, &proficiency_prof_skinning_basic, &proficiency_prof_skinning_adv, 0.15 },
        { butcher_type::FIELD_DRESS, has_meat_or_offal, &proficiency_prof_butchering_basic, &proficiency_prof_butchering_adv, 1.0 },
        { butcher_type::SKIN, has_skin, &proficiency_prof_skinning_basic, &proficiency_prof_skinning_adv, 1.0 }
    }};
    for( const prof_step &s : steps ) {
        if( action == s.type && s.condition ) {
            const proficiency_id &target_prof = you.has_proficiency( *s.basic ) ? *s.adv : *s.basic;
            you.practice_proficiency( target_prof, s.weight == 1.0 ? moves_total : moves_total * s.weight );
            if( !continuing() ) {
                return false;
            }
        }
    }
    return true;
}

static void collect_butchery_leftovers(
    const butcher_type action, const item &corpse_item, const mtype &mt,
    const int monster_weight, int monster_weight_remaining,
    const tripoint_bub_ms &corpse_loc, Character &you,
    std::vector<butchery_product> &products )
{
    monster_weight_remaining -= monster_weight / 5;
    if( monster_weight_remaining <= 0 || action == butcher_type::BLEED ) {
        return;
    }
    monster_weight_remaining = ccb::sim::items::apply_butchery_unusable_deduction(
                                   monster_weight_remaining, monster_weight,
                                   action == butcher_type::FIELD_DRESS, action == butcher_type::SKIN,
                                   corpse_item.has_flag( flag_FIELD_DRESS ) ||
                                   corpse_item.has_flag( flag_FIELD_DRESS_FAILED ),
                                   corpse_item.has_flag( flag_QUARTERED ),
                                   corpse_item.has_flag( flag_SKINNED ) );
    const itype_id &leftover_id = mt.harvest->leftovers;
    const int item_charges = monster_weight_remaining / to_gram( item::find_type( leftover_id )->weight );
    if( item_charges <= 0 ) {
        return;
    }
    item ruined_parts( leftover_id, calendar::now( you.world() ) );
    ccb::domains::items::set_mtype( ruined_parts, &mt );
    ccb::domains::items::set_item_temperature( ruined_parts, corpse_item.temperature );
    ccb::domains::items::set_rot( ruined_parts, ccb::domains::items::get_rot( corpse_item ) );
    if( !you.mind().backlog.empty() && you.mind().backlog.front().id() == ACT_MULTIPLE_BUTCHER ) {
        activity_helpers::mark_activity_item( ruined_parts, you );
    }
    for( int i = 0; i < item_charges; ++i ) {
        products.push_back( { ruined_parts, corpse_loc } );
    }
}

static void collect_butchery_hidden_items(
    const butcher_type action, item &corpse_item, const int tool_quality,
    Character &you, std::vector<butchery_product> &products )
{
    if( action == butcher_type::FIELD_DRESS || action == butcher_type::SKIN ||
        action == butcher_type::BLEED || action == butcher_type::DISMEMBER ) {
        return;
    }
    for( item *content : corpse_item.all_items_top( pocket_type::CONTAINER ) ) {
        if( ( roll_butchery_dissect( round( ccb::domains::character::get_average_skill_level( you, skill_survival ) ),
                                     you.get_dex(), tool_quality ) + 10 ) * 5 > ccb::sim::random::range( you.world(),  0, 100 ) ) {
            you.add_msg_if_player( m_good, _( "You discover a %1$s in the %2$s!" ), content->tname(),
                                   ccb::domains::items::get_mtype( corpse_item )->nname() );
            products.push_back( { *content, you.pos_bub() } );
        } else if( ccb::domains::items::is_bionic( *content ) ) {
            products.push_back( { item( itype_burnt_out_bionic, calendar::now( you.world() ) ), you.pos_bub() } );
        }
    }
}

static std::optional<bool> collect_butchery_products( const butchery_data &bt, Character &you,
        std::vector<butchery_product> &products )
{
    const character_action_guard lifetime( you );
    ccb::sim::WorldRuntime *const wr = you.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const auto context = here.get_context_reference();
    const auto generation = you.mind().activity.identity_generation();
    const auto origin = you.pos_abs();
    const auto continuing = [&]() {
        return lifetime && context && you.mind().activity.identity_generation() == generation &&
               you.pos_abs() == origin && bt.corpse;
    };
    const butcher_type action = bt.b_type;
    item corpse_item = *bt.corpse.get_item();
    const mtype &mt = *ccb::domains::items::get_mtype( corpse_item );
    const int tool_quality = you.max_quality( action == butcher_type::DISSECT ? qual_CUT_FINE :
        qual_BUTCHER, pickup_range );

    if( action != butcher_type::DISSECT &&
        roll_butchery_dissect( round( ccb::domains::character::get_average_skill_level( you, skill_survival ) ),
                               you.get_dex(), tool_quality ) <= ( -15 ) && ccb::sim::random::chance( you.world(),  2 ) ) {
        return false;
    }

    you.add_msg_if_player( m_neutral, mt.harvest->message() );
    int monster_weight = to_gram( mt.weight );
    monster_weight += std::round( monster_weight * rng_float( you.world(),  -0.1, 0.1 ) );
    if( corpse_item.has_flag( flag_QUARTERED ) ) {
        monster_weight *= 0.95;
    }
    if( corpse_item.has_flag( flag_GIBBED ) ) {
        monster_weight = std::round( 0.85 * monster_weight );
        if( action != butcher_type::FIELD_DRESS ) {
            you.add_msg_if_player( m_bad,
                                   _( "You salvage what you can from the corpse, but it is badly damaged." ) );
        }
    }
    if( corpse_item.has_flag( flag_SKINNED ) ) {
        monster_weight = std::round( 0.85 * monster_weight );
    }
    if( mt.harvest.is_null() ) {
        debugmsg( "ERROR: %s has no harvest entry.", mt.id.c_str() );
        return false;
    }

    const int entry_count = ( action == butcher_type::DISSECT &&
                              !mt.dissect.is_empty() ) ? mt.dissect->entries().size() : mt.harvest->entries().size();
    int monster_weight_remaining = monster_weight;
    int practice = 0;

    if( action == butcher_type::DISSECT ) {
        int dissectable_practice = 0;
        int dissectable_num = 0;
        for( item *it : corpse_item.all_items_top( pocket_type::CORPSE ) ) {
            dissectable_num++;
            const int skill_level = butchery_dissect_skill_level( you, tool_quality,
                                    it->runtime_state().dropped_from_id() );
            const int butchery = roll_butchery_dissect( skill_level, you.get_dex(), tool_quality );
            dissectable_practice += ( 4 + butchery );
            const int roll = std::max( 0, butchery - corpse_item.damage_level() );
            add_msg_debug( debugmode::DF_ACT_BUTCHER, "Roll penalty for corpse damage = %s",
                           0 - corpse_item.damage_level() );
            butcher_dissect_item( you.world(), *it, you.pos_bub(), calendar::now( you.world() ), roll,
                                  products );
        }
        if( dissectable_num > 0 ) {
            practice += dissectable_practice / dissectable_num;
        }
    }

    const tripoint_bub_ms corpse_loc = bt.corpse.pos_bub( here );
    const double butch_basic = you.get_proficiency_practice( proficiency_prof_butchering_basic );
    const double skin_basic = you.get_proficiency_practice( proficiency_prof_skinning_basic );
    const double skin_adv = you.get_proficiency_practice( proficiency_prof_skinning_adv );

    for( const harvest_entry &entry : ( action == butcher_type::DISSECT &&
                                        !mt.dissect.is_empty() ) ? *mt.dissect : *mt.harvest ) {
        const int skill_level = butchery_dissect_skill_level( you, tool_quality, entry.type );
        const int butchery = roll_butchery_dissect( skill_level, you.get_dex(), tool_quality );
        practice += ( 4 + butchery ) / entry_count;
        const float min_num = entry.base_num.first + butchery * entry.scale_num.first;
        const float max_num = entry.base_num.second + butchery * entry.scale_num.second;

        int roll = 0;
        if( entry.mass_ratio != 0.00f ) {
            roll = static_cast<int>( std::round( entry.mass_ratio * monster_weight ) );
            roll = corpse_damage_effect( roll, entry.type, corpse_item.damage_level() );
        } else {
            roll = std::min<int>( entry.max, std::round( rng_float( you.world(),  min_num, max_num ) ) );
            roll = std::max<int>( corpse_damage_effect( roll, entry.type, corpse_item.damage_level() ),
                                  entry.base_num.first );
        }
        const itype *drop = entry.type->is_itype() ? item::find_type( itype_id( entry.drop ) ) : nullptr;
        if( corpse_item.has_flag( flag_GIBBED ) && ( entry.type == harvest_drop_flesh ||
                entry.type == harvest_drop_bone ) ) {
            roll /= 2;
        }
        if( ( corpse_item.has_flag( flag_SKINNED ) || corpse_item.has_flag( flag_QUARTERED ) ) &&
            entry.type == harvest_drop_skin ) {
            continue;
        }
        if( entry.type == harvest_drop_flesh || entry.type == harvest_drop_offal ) {
            roll /= 1 + ( 0.15 * ( 1 - butch_basic ) );
        }
        if( entry.type == harvest_drop_skin ) {
            roll /= 1 + ( 2 * ( 1 - skin_basic ) );
            roll /= 1 + ( 0.15 * ( 1 - skin_adv ) );
        }
        if( !apply_harvest_entry_action_modifiers( action, corpse_item, mt, entry, roll, you.world() ) ) {
            continue;
        }
        if( drop != nullptr ) {
            if( entry.mass_ratio != 0.00f ) {
                roll *= butchery_dissect_yield_mult( skill_level, you.get_dex(), tool_quality );
                monster_weight_remaining -= roll;
                roll = std::ceil( static_cast<double>( roll ) * 1000.0 / to_milligram( drop->weight ) );
            } else {
                monster_weight_remaining -= roll * to_gram( drop->weight );
            }
            emit_harvest_drop_products( action, corpse_item, mt, entry, drop, roll, corpse_loc, you, products );
        }
        practice++;
    }

    collect_butchery_leftovers( action, corpse_item, mt, monster_weight, monster_weight_remaining,
                                corpse_loc, you, products );
    if( !train_butchery_proficiencies( action, mt, practice, tool_quality, bt.time_to_butcher, you, continuing ) ) {
        return std::nullopt;
    }
    collect_butchery_hidden_items( action, corpse_item, tool_quality, you, products );
    you.invalidate_crafting_inventory();
    return true;
}

static void finish_butchery_splatter_and_report(
    map &here, Character &you, const mtype *corpse, const tripoint_bub_ms &corpse_pos,
    const butcher_type action, const bool harvest_ok, const bool field_dress_success,
    const std::function<bool()> &continuing )
{
    const field_type_id type_blood = corpse->bloodType();
    const field_type_id type_gib = corpse->gibType();
    if( action == butcher_type::DISMEMBER ) {
        ccb::domains::maps::add_splatter( here, type_gib, corpse_pos,
                                          ccb::sim::random::range( you.world(),  corpse->size + 2, ( corpse->size + 1 ) * 2 ) );
        if( !continuing() ) {
            return;
        }
    }
    if( !harvest_ok || action == butcher_type::FIELD_DRESS ) {
        ccb::domains::maps::add_splatter( here, type_gib, corpse_pos,
                                          ccb::sim::random::range( you.world(),  corpse->size + 2, ( corpse->size + 1 ) * 2 ) );
        if( !continuing() ) {
            return;
        }
        ccb::domains::maps::add_splatter( here, type_blood, corpse_pos,
                                          ccb::sim::random::range( you.world(),  corpse->size + 2, ( corpse->size + 1 ) * 2 ) );
        for( int i = 1; continuing() && i <= corpse->size; ++i ) {
            ccb::domains::maps::add_splatter_trail( here, type_gib, corpse_pos,
                                                    random_entry( you.world(),  here.points_in_radius( corpse_pos, corpse->size + 1 ) ) );
            if( !continuing() ) {
                return;
            }
            ccb::domains::maps::add_splatter_trail( here, type_blood, corpse_pos,
                                                    random_entry( you.world(),  here.points_in_radius( corpse_pos, corpse->size + 1 ) ) );
        }
    }
    if( !continuing() ) {
        return;
    }
    if( !harvest_ok ) {
        you.add_msg_if_player( m_warning, SNIPPET.random_from_category(
                                   "harvest_drop_default_dissect_failed", you.world() ).value_or( translation() ).translated() );
        return;
    }
    if( action == butcher_type::QUARTER ) {
        you.add_msg_if_player( m_good,
                               _( "You roughly slice the corpse of %s into four parts and set them aside." ),
                               corpse->nname() );
        return;
    }
    const char *message = action == butcher_type::QUICK ? "harvest_drop_default_quick_butcher" :
                          action == butcher_type::FULL ? "harvest_drop_default_full_butcher" :
                          action == butcher_type::FIELD_DRESS ? ( field_dress_success ?
                              "harvest_drop_default_field_dress_success" : "harvest_drop_default_field_dress_failed" ) :
                          action == butcher_type::SKIN ? "harvest_drop_default_skinning" :
                          action == butcher_type::BLEED ? "harvest_drop_default_bleed" :
                          action == butcher_type::DISMEMBER ? "harvest_drop_default_dismember" :
                          "harvest_drop_default_dissect_success";
    you.add_msg_if_player( action == butcher_type::FIELD_DRESS &&
                           !field_dress_success ? m_warning : m_good,
                           SNIPPET.random_from_category( message, you.world() ).value_or( translation() ).translated() );
    if( action == butcher_type::DISSECT &&
        ( corpse->id == mtype_id::NULL_ID() || corpse->in_species( species_HUMAN ) ) ) {
        ccb::domains::character::record_mental_metric_human_dissection( you );
    }
    if( continuing() ) {
        you.body_state().recoil = MAX_RECOIL;
        ccb::sim::WorldRuntime *const wr = you.world() != nullptr ? you.world() : here.world();
        if( wr != nullptr && wr->events() != nullptr ) {
            wr->events()->send<event_type::character_butchered_corpse>( you.getID(),
                    corpse->id, "ACT_" + io::enum_to_string<butcher_type>( action ) );
        }
    }
}

struct placed_butchery_product {
    item_location location;
    bool direct = false;
};

static bool transfer_placed_butchery_products(
    map &here, Character &you, const character_action_guard &lifetime,
    const character_id &owner, const std::function<bool()> &continuing,
    std::vector<placed_butchery_product> &placed,
    std::vector<item_location> &claimed )
{
    for( placed_butchery_product &product : placed ) {
        if( !continuing() ) {
            return false;
        }
        item_location &location = product.location;
        if( !location ) {
            continue;
        }
        if( product.direct ) {
            if( ccb::domains::items::has_temperature( *location ) && !location->is_corpse() ) {
                ccb::domains::items::process( *location, here, nullptr, location.pos_bub( here ) );
            }
        } else {
            item_location destination;
            ccb::domains::maps::transfer_item_or_charges(
                here, location.pos_bub( here ), location, item( *location ), you, 1, true, &destination );
            if( destination && activity_helpers::activity_item_owned_by( *destination, owner ) ) {
                claimed.push_back( destination );
                if( lifetime ) {
                    you.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( destination );
                }
            }
        }
        if( !continuing() ) {
            return false;
        }
        if( location && activity_helpers::activity_item_owned_by( *location, you ) ) {
            you.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( location );
        }
    }
    return true;
}

std::vector<item_location> destroy_the_carcass( const butchery_data &bd, Character &you )
{
    ccb::sim::WorldRuntime *const wr = you.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const auto generation = you.mind().activity.identity_generation();
    const auto origin = you.pos_abs();
    item_location target = bd.corpse;
    if( !lifetime || !accessible_butchery_corpse( you, target ) ||
        !butcher_action_applicable( you, *target, bd.b_type ) ) {
        return {};
    }
    const item original( *target );
    const std::string original_state = serialize( *target );
    const item_source source = capture_item_source( you, target );
    const auto corpse_pos = target.pos_bub( here );
    const butcher_type action = bd.b_type;
    const mtype *corpse = ccb::domains::items::get_mtype( original );
    const auto continuing = [&]() {
        return lifetime && context && you.mind().activity.identity_generation() == generation &&
               you.pos_abs() == origin;
    };

    std::vector<butchery_product> products;
    std::optional<bool> result = true;
    bool field_dress_success = false;
    std::vector<item_location> claimed;
    const character_id owner = you.getID();
    const on_out_of_scope retire_claims( [&]() {
        if( !lifetime ) {
            for( item_location &location : claimed ) {
                if( location && activity_helpers::activity_item_owned_by( *location, owner ) ) {
                    activity_helpers::clear_activity_item( *location );
                }
            }
        }
    } );
    std::vector<placed_butchery_product> placed;
    std::vector<item_location> blood;

    ccb::sim::items::InventoryTransaction tx;
    tx.add_reservation(
    { "carcass_harvest", target->uid().get_value(), 1 },
    [&]() {
        if( action == butcher_type::QUARTER ) {
            item quarter( original );
            quarter.set_flag( flag_QUARTERED );
            quarter.set_flag( flag_SKINNED );
            activity_helpers::clear_activity_item( quarter );
            quarter.erase_var( butcher_progress_var( action ) );
            quarter.erase_var( butcher_progress_time_var() );
            for( int i = 0; i < 3; ++i ) {
                products.push_back( { quarter, you.pos_bub() } );
            }
        } else {
            result = collect_butchery_products( bd, you, products );
        }
        return result && continuing() && target && resolve_item_source( you, here, source ) == target &&
               serialize( *target ) == original_state;
    },
    nullptr );

    tx.add_commit_step( "commit_carcass_and_products", [&]() {
        if( *result && action == butcher_type::FIELD_DRESS ) {
            field_dress_success = roll_butchery_dissect(
                                      round( ccb::domains::character::get_average_skill_level( you, skill_survival ) ),
                                      you.get_dex(), you.max_quality( qual_BUTCHER, pickup_range ) ) > 0;
        }
        target->erase_var( butcher_progress_var( action ) );
        target->erase_var( butcher_progress_time_var() );
        bool remove_corpse = !*result;
        if( *result ) {
            switch( action ) {
                case butcher_type::QUARTER:
                    target->set_flag( flag_QUARTERED );
                    target->set_flag( flag_SKINNED );
                    break;
                case butcher_type::FIELD_DRESS:
                    target->set_flag( field_dress_success ? flag_FIELD_DRESS : flag_FIELD_DRESS_FAILED );
                    break;
                case butcher_type::SKIN:
                    target->set_flag( flag_SKINNED );
                    break;
                case butcher_type::BLEED:
                    target->set_flag( flag_BLED );
                    break;
                default:
                    remove_corpse = true;
                    break;
            }
        }
        for( butchery_product &product : products ) {
            item &value = ccb::domains::maps::add_item_unprocessed(
                              here, product.position, std::move( product.value ), product.collect_liquid );
            if( value.is_null() ) {
                continue;
            }
            item_location location( map_cursor( here, product.position ), &value );
            if( activity_helpers::activity_item_owned_by( *location, owner ) ) {
                claimed.push_back( location );
                you.inventory_state().may_activity_occupancy_after_end_items_loc.push_back( location );
            }
            if( product.collect_liquid ) {
                blood.push_back( location );
            } else {
                placed.push_back( { location, product.direct_placement } );
            }
        }
        if( remove_corpse ) {
            target.remove_item();
        }
        return true;
    }, nullptr );

    if( !tx.commit().ok ) {
        return {};
    }
    if( !continuing() ||
        !transfer_placed_butchery_products( here, you, lifetime, owner, continuing, placed, claimed ) ) {
        return blood;
    }
    finish_butchery_splatter_and_report(
        here, you, corpse, corpse_pos, action, *result, field_dress_success, continuing );
    return blood;
}

bool butcher_action_applicable( Character &you, const item &corpse_item,
                                const butcher_type action )
{
    const mtype *corpse = ccb::domains::items::get_mtype( corpse_item );
    if( !corpse || action < butcher_type::BLEED || action >= butcher_type::NUM_TYPES ) {
        return false;
    }
    const bool field_dressed = corpse_item.has_flag( flag_FIELD_DRESS ) ||
                               corpse_item.has_flag( flag_FIELD_DRESS_FAILED );
    const bool quartered = corpse_item.has_flag( flag_QUARTERED );
    switch( action ) {
        case butcher_type::FIELD_DRESS:
            if( field_dressed || quartered || !corpse->harvest->has_entry_type( harvest_drop_offal ) ) {
                return false;
            }
            break;
        case butcher_type::SKIN:
            if( corpse_item.has_flag( flag_SKINNED ) ||
                !corpse->harvest->has_entry_type( harvest_drop_skin ) ) {
                return false;
            }
            break;
        case butcher_type::BLEED:
            if( field_dressed || quartered || corpse_item.has_flag( flag_BLED ) ||
                corpse->bleed_rate <= 0 || !corpse->harvest->has_entry_type( harvest_drop_blood ) ) {
                return false;
            }
            break;
        case butcher_type::QUARTER:
            if( quartered || corpse->size == creature_size::tiny ||
                ( !field_dressed && corpse->harvest->has_entry_type( harvest_drop_offal ) ) ) {
                return false;
            }
            break;
        case butcher_type::DISSECT:
            if( quartered || corpse_item.has_flag( flag_FIELD_DRESS_FAILED ) ) {
                return false;
            }
            break;
        case butcher_type::DISMEMBER:
            return true;
        default:
            break;
    }
    for( int i = 0; i < static_cast<int>( butcher_type::NUM_TYPES ); ++i ) {
        const butcher_type other = static_cast<butcher_type>( i );
        if( butcher_get_progress( corpse_item, other ) > 0 &&
            butcher_time_to_cut( you, corpse_item, other ) <
            butcher_time_to_cut( you, corpse_item, action ) ) {
            return false;
        }
    }
    return true;
}

struct butcher_menu_descriptor {
    butcher_type type;
    const char *id;
    const char *title;
    char hotkey;
    const char *desc;
    bool use_fine_tool;
};

static const std::array<butcher_menu_descriptor, 8> &butcher_menu_descriptors()
{
    static const std::array<butcher_menu_descriptor, 8> table = {{
        {
            butcher_type::QUICK, "quick", translate_marker( "Quick butchery" ), 'B',
            translate_marker( "This technique is used when you are in a hurry, "
                              "but still want to harvest something from the corpse. "
                              " Yields are lower as you don't try to be precise, "
                              "but it's useful if you don't want to set up a workshop.  "
                              "Prevents zombies from raising." ),
            false
        },
        {
            butcher_type::FULL, "full", translate_marker( "Full butchery" ), 'b',
            translate_marker( "This technique is used to properly butcher a corpse, "
                              "and requires a rope & a tree or a butchering rack, "
                              "a flat surface (for ex. a table, a leather tarp, etc.) "
                              "and good tools.  Yields are plentiful and varied, "
                              "but it is time consuming." ),
            false
        },
        {
            butcher_type::FIELD_DRESS, "field_dress", translate_marker( "Field dress corpse" ), 'f',
            translate_marker( "Technique that involves removing internal organs and "
                              "viscera to protect the corpse from rotting from inside.  "
                              "Yields internal organs.  Carcass will be lighter and will "
                              "stay fresh longer.  Can be combined with other methods for "
                              "better effects." ),
            false
        },
        {
            butcher_type::SKIN, "skin", translate_marker( "Skin corpse" ), 's',
            translate_marker( "Skinning a corpse is an involved and careful process that "
                              "usually takes some time.  You need skill and an appropriately "
                              "sharp and precise knife to do a good job.  Some corpses are "
                              "too small to yield a full-sized hide and will instead produce "
                              "scraps that can be used in other ways." ),
            false
        },
        {
            butcher_type::BLEED, "bleed", translate_marker( "Bleed corpse" ), 'e',
            translate_marker( "Bleeding involves severing the carotid arteries and jugular "
                              "veins, or the blood vessels from which they arise.  "
                              "You need skill and an appropriately sharp and precise knife "
                              "to do a good job." ),
            false
        },
        {
            butcher_type::QUARTER, "quarter", translate_marker( "Quarter corpse" ), 'q',
            translate_marker( "By quartering a previously field dressed corpse you will "
                              "acquire four parts with reduced weight and volume.  It "
                              "may help in transporting large game.  This action destroys "
                              "skin, hide, pelt, etc., so don't use it if you want to "
                              "harvest them later." ),
            false
        },
        {
            butcher_type::DISMEMBER, "dismember", translate_marker( "Dismember corpse" ), 'm',
            translate_marker( "If you're aiming to just destroy a body outright and don't "
                              "care about harvesting it, dismembering it will hack it apart "
                              "in a very short amount of time but yields little to no usable flesh." ),
            false
        },
        {
            butcher_type::DISSECT, "dissect", translate_marker( "Dissect corpse" ), 'd',
            translate_marker( "By careful dissection of the corpse, you will examine it for "
                              "possible bionic implants, or discrete organs and harvest them "
                              "if possible.  Requires scalpel-grade cutting tools, ruins "
                              "corpse, and consumes a lot of time.  Your medical knowledge "
                              "is most useful here." ),
            true
        }
    }};
    return table;
}

// Butchery sub-menu and time calculation
std::optional<butcher_type> butcher_submenu( const std::vector<map_stack::iterator> &corpses,
        int index )
{
    // WAVE2-CROSS-SHARD
    return butcher_submenu( g->runtime().u(), corpses, index );
}

std::optional<butcher_type> butcher_submenu( avatar &player_character,
        const std::vector<map_stack::iterator> &corpses, int index )
{
    constexpr int num_butcher_types = static_cast<int>( butcher_type::NUM_TYPES );

    std::array<time_duration, num_butcher_types> cut_times;
    std::array<int, num_butcher_types> eligible_counts = {};
    for( int bt_i = 0; bt_i < num_butcher_types; bt_i++ ) {
        const butcher_type bt = static_cast<butcher_type>( bt_i );
        int time_to_cut = 0;
        for( std::size_t i = 0; i < corpses.size(); ++i ) {
            if( index != -1 && i != static_cast<std::size_t>( index ) ) {
                continue;
            }
            const map_stack::iterator &it = corpses[i];
            if( butcher_action_applicable( player_character, *it, bt ) ) {
                ++eligible_counts[bt_i];
                const mtype &corpse = *ccb::domains::items::get_mtype( *it );
                const float factor = corpse.harvest->get_butchery_requirements().get_fastest_requirements(
                                         &player_character, player_character.crafting_inventory(),
                                         corpse.size, bt ).first;
                time_to_cut += butcher_time_to_cut( player_character, *it, bt ) * factor *
                               ( 1.0 - butcher_get_progress( *it, bt ) );
            }
        }
        cut_times[bt_i] = time_duration::from_moves( time_to_cut );
    }
    const auto cut_time = [&]( butcher_type bt ) {
        const int bt_i = static_cast<int>( bt );
        const std::string duration = to_string_clipped( cut_times[bt_i] );
        if( index != -1 ) {
            return duration;
        }
        return string_format( n_gettext( "%d corpse, %s", "%d corpses, %s", eligible_counts[bt_i] ),
                              eligible_counts[bt_i], duration );
    };
    const auto progress_str = [&]( butcher_type bt ) {
        std::string result;
        if( index != -1 ) {
            const double progress = butcher_get_progress( *corpses[index], bt );
            if( progress > 0 ) {
                result = string_format( _( "%d%% complete" ), static_cast<int>( 100 * progress ) );
            }
        } else {
            for( const map_stack::iterator &it : corpses ) {
                if( butcher_get_progress( *it, bt ) > 0 && butcher_action_applicable( player_character, *it, bt ) ) {
                    result = _( "partially complete" );
                }
            }
        }
        return result.empty() ? "" : ( " " + colorize( result, c_dark_gray ) );
    };
    const bool enough_light = player_character.fine_detail_vision_mod() <= 4;
    const int factor = player_character.max_quality( qual_BUTCHER, pickup_range );
    const std::string msgFactor = factor > INT_MIN
                                  ? string_format( _( "Your best tool has <color_cyan>%d butchering</color>." ), factor )
                                  : _( "You have no butchering tool." );
    const int factorD = player_character.max_quality( qual_CUT_FINE, pickup_range );
    const std::string msgFactorD = factorD > INT_MIN
                                   ? string_format( _( "Your best tool has <color_cyan>%d fine cutting</color>." ), factorD )
                                   : _( "You have no fine cutting tool." );

    std::string dissect_wp_hint;
    if( index != -1 ) {
        if( const mtype *dead_mon = ccb::domains::items::get_mtype( *corpses[index] );
            dead_mon && !dead_mon->families.families.empty() ) {
            dissect_wp_hint += std::string( "\n\n" ) + _( "Dissecting may yield knowledge of:" );
            for( const weakpoint_family &wf : dead_mon->families.families ) {
                std::string prof_status;
                if( !player_character.has_prof_prereqs( wf.proficiency ) ) {
                    prof_status += colorize( string_format( " (%s)", _( "missing proficiencies" ) ), c_red );
                } else if( player_character.has_proficiency( wf.proficiency ) ) {
                    prof_status += colorize( string_format( " (%s)", _( "already known" ) ), c_dark_gray );
                }
                dissect_wp_hint += string_format( "\n  %s%s", wf.proficiency->name(), prof_status );
            }
        }
    }

    const std::string cannot_see = colorize( _( "can't see!" ), c_red );
    const auto time_or_disabled = [&]( butcher_type bt ) {
        if( bt == butcher_type::DISMEMBER ) {
            return cut_time( bt );
        } else if( !enough_light ) {
            return cannot_see;
        } else if( eligible_counts[static_cast<int>( bt )] == 0 ) {
            return colorize( _( "no eligible corpses" ), c_red );
        }
        return cut_time( bt );
    };

    ccb::sim::prompts::PromptMenuConfig menu_cfg;
    menu_cfg.desc_enabled = true;
    menu_cfg.title = _( "Choose type of butchery:" );

    std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
    menu_opts.reserve( butcher_menu_descriptors().size() );
    for( const butcher_menu_descriptor &d : butcher_menu_descriptors() ) {
        const bool enabled = eligible_counts[static_cast<int>( d.type )] > 0 &&
                             ( d.type == butcher_type::DISMEMBER || enough_light );
        const std::string desc_text = d.use_fine_tool
                                      ? wrap60( string_format( "%s  %s%s", _( d.desc ), msgFactorD, dissect_wp_hint ) )
                                      : wrap60( string_format( "%s  %s", _( d.desc ), msgFactor ) );
        menu_opts.push_back( {
            static_cast<int>( d.type ), d.id, _( d.title ) + progress_str( d.type ),
            enabled, d.hotkey, desc_text, time_or_disabled( d.type )
        } );
    }

    const int smenu_ret = ccb::sim::prompts::choose_crafting_menu(
                              "butchery::choose_type", menu_cfg, menu_opts );
    for( const butcher_menu_descriptor &d : butcher_menu_descriptors() ) {
        if( smenu_ret == static_cast<int>( d.type ) ) {
            return d.type;
        }
    }
    return std::nullopt;
}
