#include "activities/activity_actor.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_tools_medical.h"

#include <list>
#include <stdexcept>

#include "domains/character/avatar_action.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/items/game_inventory.h"
#include "domains/items/item_healing.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/skill.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/character/wound.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/world_ui_session.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

bool select_wound_fix_requirements(
    player_activity &act,
    Character &who,
    const bodypart_id &part_id,
    const requirement_data &reqs,
    std::vector<comp_selection<item_comp>> &sel_items,
    std::vector<comp_selection<tool_comp>> &sel_tools )
{
    const temp_crafting_inventory &inv = who.crafting_inventory();
    if( !reqs.can_make_with_inventory( &who, inv, is_crafting_component ) ) {
        ccb::sim::messages::push( who.world(),  m_info, _( "You are currently unable to heal the %s." ),
                                  part_id->name.translated() );
        act.set_to_null();
        return false;
    }
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( who.pos_bub(), pickup_range, &who );
    sel_items.reserve( reqs.get_components().size() );
    for( const auto &e : reqs.get_components() ) {
        comp_selection<item_comp> sel =
            ccb::domains::character::select_item_component( who, e, 1, map_inv );
        if( sel.use_from == usage_from::cancel ) {
            const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( who.world() );
            if( cs == nullptr || !cs->has_pending_choice() ) {
                act.set_to_null();
            }
            return false;
        }
        sel_items.push_back( std::move( sel ) );
    }
    sel_tools.reserve( reqs.get_tools().size() );
    for( const auto &e : reqs.get_tools() ) {
        comp_selection<tool_comp> sel =
            ccb::domains::character::select_tool_component( who, e, 1, map_inv );
        if( sel.use_from == usage_from::cancel ) {
            const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( who.world() );
            if( cs == nullptr || !cs->has_pending_choice() ) {
                act.set_to_null();
            }
            return false;
        }
        sel_tools.push_back( std::move( sel ) );
    }
    return true;
}
} // namespace

static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_infected( "infected" );
static const proficiency_id proficiency_prof_wound_care( "prof_wound_care" );
static const proficiency_id proficiency_prof_wound_care_expert( "prof_wound_care_expert" );
static const skill_id skill_firstaid( "firstaid" );

firstaid_activity_actor firstaid_activity_actor::client_view( bool reopen )
{
    firstaid_activity_actor actor;
    actor.view_only = true;
    actor.reprompt = reopen;
    return actor;
}

void firstaid_activity_actor::set_owned_target( const item_source &source, const itype_id &type,
        const bodypart_str_id &part, bool theft )
{
    server_owned = true;
    owned_source = source;
    source_type = type;
    selected_part = part;
    allow_theft = theft;
}

bool firstaid_activity_actor::prepare_owned_turn( Character &who )
{
    item_location source = resolve_item_source( who, target_map( who ), owned_source );
    Character *patient = find_healing_patient( who, patientID );
    if( !source || source->typeId() != source_type || !patient || !selected_part.is_valid() ||
        !healing_allowed( who, *patient, source, selected_part.id(), allow_theft ) ) {
        return false;
    }
    who.mind().activity.targets = { source };
    who.mind().activity.str_values = { selected_part.str() };
    return true;
}

void firstaid_activity_actor::start( player_activity &act, Character &who )
{
    if( view_only ) {
        act.moves_total = act.moves_left = 1;
        return;
    }
    if( server_owned && !prepare_owned_turn( who ) ) {
        act.set_to_null();
        return;
    }
    act.moves_total = moves;
    act.moves_left = moves;
    act.name = name;
}

void firstaid_activity_actor::do_turn( player_activity &, Character &who )
{
    if( view_only && who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
        who.world()->mp_hooks()->client_step_inventory_activity( *who.world() );
    }
}

namespace
{

struct npc_pre_heal_snapshot {
    int pre_hp = 0;
    int pre_pain = 0;
    bool pre_bleed = false;
    bool pre_bite = false;
    bool pre_infected = false;
};

void consume_firstaid_tool( Character &who, map &here, item_location &it, item *used_tool,
                            int charges_consumed )
{
    std::list<item> used;
    if( used_tool->has_flag( flag_SINGLE_USE ) ) {
        // A stackable single-use dressing spends one unit, not its stack.
        if( used_tool->count_by_charges() && used_tool->charges > 1 ) {
            used_tool->charges -= 1;
        } else {
            it.remove_item();
        }
    } else if( used_tool->is_medication() ) {
        if( !it->count_by_charges() ||
            it->use_charges( it->typeId(), charges_consumed, used, it.pos_bub( here ) ) ) {
            it.remove_item();
        }
    } else if( used_tool->is_tool() && ccb::domains::items::needs_charges_to_use( *used_tool ) ) {
        ccb::domains::items::activation_consume( *it, charges_consumed, it.pos_bub( here ), &who );
    }
    if( it ) {
        it.on_contents_changed();
    }
    who.invalidate_weight_carried_cache();
}

void update_healed_npc_opinion( Character &who, Character &patient, npc &patient_npc,
                                const bodypart_id &healed, const npc_pre_heal_snapshot &pre )
{
    const int hp_healed = patient.get_part_hp_cur( healed ) - pre.pre_hp;
    const int pain_reduced = pre.pre_pain - patient.get_pain();
    const bool post_bleed = patient.has_effect( effect_bleed, healed );
    const bool post_bite = patient.has_effect( effect_bite, healed );
    const bool post_infected = patient.has_effect( effect_infected, healed );

    int trust_gain = 1;
    int value_gain = 1;

    // Direct HP recovery.
    trust_gain += hp_healed / 10;
    value_gain += hp_healed / 10;

    // Pain relief.
    trust_gain += pain_reduced / 20;
    value_gain += pain_reduced / 20;

    // Treating serious conditions.
    if( pre.pre_bleed && !post_bleed ) {
        trust_gain += 2;
        value_gain += 1;
    }
    if( pre.pre_bite && !post_bite ) {
        trust_gain += 1;
        value_gain += 1;
    }
    if( pre.pre_infected && !post_infected ) {
        trust_gain += 3;
        value_gain += 2;
    }

    // Bonus when the patient was in critical condition.
    const int max_hp = patient.get_part_hp_max( healed );
    if( max_hp > 0 ) {
        const float hp_ratio = static_cast<float>( pre.pre_hp ) / max_hp;
        if( hp_ratio < 0.25f ) {
            trust_gain += 2;
            value_gain += 2;
        } else if( hp_ratio < 0.5f ) {
            trust_gain += 1;
            value_gain += 1;
        }
    }

    // Competence makes the help feel more reliable.
    trust_gain += who.get_skill_level( skill_firstaid ) / 3;
    if( who.has_proficiency( proficiency_prof_wound_care ) ) {
        value_gain += 1;
    }
    if( who.has_proficiency( proficiency_prof_wound_care_expert ) ) {
        value_gain += 1;
    }

    trust_gain = std::clamp( trust_gain, 0, 5 );
    value_gain = std::clamp( value_gain, 0, 5 );

    if( trust_gain > 0 || value_gain > 0 ) {
        patient_npc.op_of_u.trust += trust_gain;
        patient_npc.op_of_u.value += value_gain;
        ccb::sim::messages::push( who.world(),  m_good, _( "%s appreciates your medical help." ),
                                  patient.disp_name() );
    }
}

} // namespace

void firstaid_activity_actor::finish( player_activity &act, Character &who )
{
    if( view_only ) {
        return;
    }
    if( server_owned && !prepare_owned_turn( who ) ) {
        who.cancel_activity();
        return;
    }
    if( act.targets.empty() || act.str_values.empty() ) {
        act.set_to_null();
        return;
    }
    const bool owned = server_owned;
    const std::uint64_t identity = act.identity_generation();
    const safe_reference<Creature> healer_lifetime = who.get_safe_reference();
    map &here = target_map( who );

    static const std::string iuse_name_string( "heal" );

    item_location it = act.targets.front();
    if( !it ) {
        debugmsg( "Lost tool used for healing" );
        act.set_to_null();
        return;
    }
    item *used_tool = ccb::domains::items::get_usable_item( *it, iuse_name_string );
    if( used_tool == nullptr ) {
        debugmsg( "Lost tool used for healing" );
        act.set_to_null();
        return;
    }

    const use_function *use_fun = used_tool->get_use( iuse_name_string );
    const iuse_actor *actor = use_fun ? use_fun->get_actor_ptr() : nullptr;
    if( actor == nullptr || !actor->is_healing_actor() ) {
        debugmsg( "iuse_actor type descriptor and actual type mismatch" );
        act.set_to_null();
        return;
    }

    Character *patient = find_healing_patient( who, patientID );
    if( !patient ) {
        debugmsg( "Your patient can no longer be found so you stop using the %s.", name );
        act.set_to_null();
        act.values.clear();
        return;
    }
    const bodypart_str_id selected( act.str_values[0] );
    if( !selected.is_valid() || !patient->has_part( selected.id() ) ) {
        act.set_to_null();
        return;
    }
    const bodypart_id healed = selected.id();
    const safe_reference<Creature> patient_lifetime = patient->get_safe_reference();
    const safe_reference<item> tool_lifetime = used_tool->get_safe_reference();

    // Capture pre-heal state so we can reward the player for helping NPCs.
    npc *patient_npc = ( who.world() != nullptr && &who == who.world()->primary_avatar() ) ?
                       patient->as_npc() : nullptr;
    npc_pre_heal_snapshot pre;
    if( patient_npc ) {
        pre.pre_hp = patient->get_part_hp_cur( healed );
        pre.pre_pain = patient->get_pain();
        pre.pre_bleed = patient->has_effect( effect_bleed, healed );
        pre.pre_bite = patient->has_effect( effect_bite, healed );
        pre.pre_infected = patient->has_effect( effect_infected, healed );
    }

    int charges_consumed = actor->finish_healing( who, *patient, *used_tool, healed );
    if( !healer_lifetime || !patient_lifetime ) {
        return;
    }
    if( tool_lifetime && it ) {
        consume_firstaid_tool( who, here, it, used_tool, charges_consumed );
    }

    // Update NPC opinion when the player heals an NPC.
    if( patient_npc ) {
        update_healed_npc_opinion( who, *patient, *patient_npc, healed, pre );
    }

    // A native healing callback may have installed a replacement activity.
    if( who.mind().activity.identity_generation() != identity ) {
        return;
    }
    who.mind().activity.set_to_null();
    who.mind().activity.values.clear();

    if( !owned && patient == &who &&
        who.world() != nullptr && &who == who.world()->primary_avatar() ) {
        ccb::domains::character::world_ui_session( *who.world() ).open_consume_menu_requested = true;
    }
}

void firstaid_activity_actor::canceled( player_activity &, Character &who )
{
    if( view_only && who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
        who.world()->mp_hooks()->client_cancel_inventory_activity( *who.world() );
    }
    if( who.world() != nullptr && &who == who.world()->primary_avatar() ) {
        ccb::domains::character::world_ui_session( *who.world() ).clear_consume_menu();
    }
}

void firstaid_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves );
    jsout.member( "name", name );
    jsout.member( "patientID", patientID );
    jsout.member( "server_owned", server_owned );
    jsout.member( "view_only", view_only );
    jsout.member( "reprompt", reprompt );
    jsout.member( "allow_theft", allow_theft );
    if( server_owned ) {
        jsout.member( "owned_source", owned_source );
        jsout.member( "source_type", source_type );
        jsout.member( "selected_part", selected_part );
    }

    jsout.end_object();
}

std::unique_ptr<activity_actor> firstaid_activity_actor::deserialize( JsonValue &input )
{
    firstaid_activity_actor actor( {},  {}, {} );

    JsonObject data = input.get_object();

    data.read( "moves", actor.moves );
    data.read( "name", actor.name );
    data.read( "patientID", actor.patientID );
    data.read( "server_owned", actor.server_owned );
    data.read( "view_only", actor.view_only );
    data.read( "reprompt", actor.reprompt );
    data.read( "allow_theft", actor.allow_theft );
    data.read( "owned_source", actor.owned_source );
    data.read( "source_type", actor.source_type );
    data.read( "selected_part", actor.selected_part );

    return actor.clone();
}

void fix_wound_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

void fix_wound_activity_actor::finish( player_activity &act, Character &who )
{
    const bodypart_id part_id = healed_bp;
    const wound_type_id wound_id = mended_wound;
    const wound_fix_id method = mending_method;
    if( !who.has_part( part_id ) ) {
        act.set_to_null();
        return;
    }
    bodypart *bp = who.get_part( part_id );

    if( !bp->has_wound( wound_id ) ) {
        // wound naturally disappeared while we tried to treat it
        act.set_to_null();
        return;
    }
    if( method.is_empty() ) {
        debugmsg( "missing wound fix for ACT_TREAT_WOUND." );
        act.set_to_null();
        return;
    }
    if( !method.is_valid() ) {
        debugmsg( "invalid wound fix '%s' for ACT_TREAT_WOUND.", method.str() );
        act.set_to_null();
        return;
    }
    const wound_fix &fix = *method;
    const requirement_data &reqs = fix.get_requirements();
    std::vector<comp_selection<item_comp>> sel_items;
    std::vector<comp_selection<tool_comp>> sel_tools;
    if( !select_wound_fix_requirements( act, who, part_id, reqs, sel_items, sel_tools ) ) {
        return;
    }
    act.set_to_null();
    const character_action_guard lifetime( who );
    const std::uint64_t activity_identity = act.identity_generation();
    const std::uint64_t limb_identity = bp->identity_generation();
    const auto can_finish = [&]() {
        return lifetime && act.identity_generation() == activity_identity;
    };
    const auto find_limb = [&]() -> bodypart * {
        if( !can_finish() || !who.has_part( part_id ) )
        {
            return nullptr;
        }
        bodypart *current = who.get_part( part_id );
        return current->identity_generation() == limb_identity ? current : nullptr;
    };
    for( const comp_selection<item_comp> &sel : sel_items ) {
        who.consume_items( sel, 1 );
        if( !find_limb() ) {
            return;
        }
    }
    for( const comp_selection<tool_comp> &sel : sel_tools ) {
        ccb::domains::character::consume_tools( who, sel, 1 );
        if( !find_limb() ) {
            return;
        }
    }
    who.invalidate_crafting_inventory();
    bp = find_limb();
    if( bp == nullptr || !bp->has_wound( wound_id ) ) {
        return;
    }
    bool removed_burn = false;

    for( const wound_type_id &id : fix.wounds_removed ) {
        removed_burn |= bodypart::is_thermal_wound( id ) && bp->has_wound( id );
        bp->remove_wound( id );
    }

    for( const wound_type_id &id : fix.wounds_added ) {
        if( bodypart::is_thermal_wound( id ) ) {
            ccb::domains::character::apply_wound( who,  part_id, id );
            bp = find_limb();
            if( bp == nullptr ) {
                return;
            }
        } else {
            bp->add_wound( id );
        }
    }

    if( fix.mod_hp ) {
        bp->mod_hp_cur( fix.mod_hp );
    }
    if( removed_burn ) {
        who.on_stat_change( "perceived_pain", who.get_perceived_pain() );
        if( !can_finish() ) {
            return;
        }
    }

    for( const auto& [skill_id, level] : fix.skills ) {
        who.practice( skill_id, 10, static_cast<int>( level * 1.25 ) );
        if( !can_finish() ) {
            return;
        }
    }

    for( const wound_proficiency &wound_prof : fix.proficiencies ) {
        who.practice_proficiency( wound_prof.prof, fix.time );
        if( !can_finish() ) {
            return;
        }
    }

    ccb::sim::messages::push( who.world(), m_good, fix.success_msg.translated() );
}

void fix_wound_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "healed_bp", healed_bp );
    jsout.member( "mended_wound", mended_wound );
    jsout.member( "mending_method", mending_method );

    jsout.end_object();
}

std::unique_ptr<activity_actor> fix_wound_activity_actor::deserialize( JsonValue &jsin )
{
    fix_wound_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "healed_bp", actor.healed_bp );
    data.read( "mended_wound", actor.mended_wound );
    data.read( "mending_method", actor.mending_method );

    return actor.clone();
}

