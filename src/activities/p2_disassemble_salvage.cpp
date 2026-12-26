#include "activities/activity_actor.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_tools_medical.h"
#include "activities/actor_defs_zone_multi.h"

#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_disposition.h"
#include <climits>
#include <cmath>
#include <stdexcept>

#include "activities/activity_liquid_handling.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/systems/json.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_selector.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/skill.h"
#include "domains/systems/translations.h"
#include "domains/items/item_category.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/map/map.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

static const activity_id ACT_MEND_ITEM( "ACT_MEND_ITEM" );
static const item_category_id item_category_veh_parts( "veh_parts" );
static const itype_id itype_disassembly( "disassembly" );

disassemble_activity_actor::disassemble_activity_actor(
    std::vector<disassembly_selection> selected, bool repeat ) :
    moves_total( 0 ), pending( std::move( selected ) ), recursive( repeat )
{
    // Native bulk order: the first original, then the remaining originals from the back.
    if( pending.size() > 1 ) {
        std::rotate( pending.begin(), pending.begin() + 1, pending.end() );
    }
}

bool disassemble_activity_actor::owns_work( Character &who )
{
    if( !operator_id.is_valid() ) {
        operator_id = who.getID();
        origin = who.pos_abs();
        if( target && pending.empty() ) {
            // Old saves kept later originals on player_activity, outside the actor.
            for( const item_location &location : who.mind().activity.targets ) {
                if( accessible_disassembly( who, location ) &&
                    ccb::domains::items::is_disassemblable( *( location ) ) ) {
                    disassembly_selection selected = capture_disassembly( who, location,
                                                     who.mind().activity.get_value( 0 ) ? location->count() : 1 );
                    selected.allow_favorite = selected.allow_worn = selected.allow_theft = true;
                    pending.push_back( std::move( selected ) );
                }
            }
            recursive = who.mind().activity.index;
            who.mind().activity.targets.clear();
        }
    }
    return operator_id == who.getID() && origin == who.pos_abs();
}

void disassemble_activity_actor::reserve_next( Character &who )
{
    if( !pending.empty() ) {
        const item_location next = resolve_disassembly( who, pending.back() );
        if( next ) {
            activity_helpers::reserve_activity_item( who, next );
            reserved_original = next;
        }
    }
}

void disassemble_activity_actor::queue_recursive( Character &who )
{
    if( !recursive || !pending.empty() ) {
        return;
    }
    // Each recursive pass is a fresh native same-tile snapshot. It cannot extend
    // the initial consent to newly arrived favorite, worn or foreign-owned items.
    map &here = target_map( who );
    for( item *value : ccb::domains::maps::items_at( here, who.pos_bub() ) ) {
        item_location location( map_cursor( here, who.pos_abs() ), value );
        if( !ccb::domains::items::is_disassemblable( *value ) || value->typeId() == itype_disassembly ||
            !accessible_disassembly( who, location ) ||
            !ccb::domains::character::can_disassemble( who, *value, who.crafting_inventory() ).success() ) {
            continue;
        }
        disassembly_selection selected = capture_disassembly( who, location, value->count() );
        if( resolve_disassembly( who, selected ) ) {
            pending.push_back( std::move( selected ) );
        }
    }
    if( pending.size() > 1 ) {
        std::rotate( pending.begin(), pending.begin() + 1, pending.end() );
    }
}

void disassemble_activity_actor::start( player_activity &act, Character &who )
{
    if( !owns_work( who ) ) {
        act.set_to_null();
        return;
    }
    // The zone dispatcher and old native callers provide the original targets
    // through player_activity. Bind them once to the same typed queue.
    if( pending.empty() && !target ) {
        for( const item_location &location : act.targets ) {
            if( accessible_disassembly( who, location ) &&
                ccb::domains::items::is_disassemblable( *( location ) ) ) {
                disassembly_selection selected = capture_disassembly( who, location, std::max( 1, act.position ) );
                selected.allow_favorite = selected.allow_worn = selected.allow_theft = true;
                pending.push_back( std::move( selected ) );
            }
        }
        recursive = act.index;
        act.targets.clear();
    }
    reserve_next( who );
    act.moves_left = pending.empty() && !target ? 0 : 1;
}

std::optional<disassembly_selection> disassemble_activity_actor::pending_preparation(
    Character &who ) const
{
    if( who.getID() != operator_id || who.pos_abs() != origin || preparation ||
        pending_liquid( who ) ) {
        return std::nullopt;
    }
    if( target ) {
        if( !accessible_disassembly( who, target ) || target->typeId() != itype_disassembly ) {
            return std::nullopt;
        }
        disassembly_selection selected = capture_disassembly( who, target,
                                         ccb::domains::items::get_making_batch_size( *( target ) ) );
        selected.allow_favorite = selected.allow_worn = selected.allow_theft = true;
        return selected;
    }
    return pending.empty() ? std::nullopt : std::make_optional( pending.back() );
}

bool disassemble_activity_actor::apply_preparation( Character &who, disassembly_preparation choice )
{
    const auto selected = pending_preparation( who );
    if( !selected || !validate_disassembly_preparation( who, *selected, choice ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    map &here = target_map( who );
    const auto context = ccb::domains::maps::get_context_reference( here );
    const std::uint64_t generation = who.mind().activity.identity_generation();
    const auto continuing = [&]() {
        return lifetime && context && who.mind().activity.identity_generation() == generation &&
               who.mind().activity.actor.get() == this && who.pos_abs() == origin;
    };
    item_location original = resolve_disassembly( who, *selected );
    if( !original->is_owned_by( who, true ) && original->get_owner() ) {
        ccb::domains::game::on_witness_theft( *who.world(), *original, who );
        if( !continuing() || !validate_disassembly_preparation( who, *selected, choice ) ) {
            return false;
        }
    }
    if( choice.disposition ) {
        const item_location weapon = resolve_item_source( who, here, choice.weapon );
        if( !execute_item_disposition( who, weapon, *choice.disposition ) || !continuing() ) {
            return false;
        }
        original = resolve_disassembly( who, *selected );
        if( !original ) {
            return false;
        }
    }
    const recipe &rec = original->typeId() == itype_disassembly ? ccb::domains::items::get_making( *
                        ( original ) ) :
                        recipe_dictionary::get_uncraft( original->typeId() );
    const int64_t duration = rec.time_to_craft_moves( who, {}, recipe_time_flag::ignore_proficiencies );
    if( duration < 0 || ( duration > 0 && selected->quantity > INT_MAX / duration ) ) {
        return false;
    }
    const bool resume = static_cast<bool>( target );
    who.mind().activity.position = selected->quantity;
    const character_id owner = operator_id;
    item_location original_claim = original;
    const on_out_of_scope release_claim( [&]() {
        if( original_claim && activity_helpers::activity_item_owned_by( *original_claim, owner ) ) {
            activity_helpers::clear_activity_item( *original_claim );
        }
    } );
    std::vector<item_location> liquids;
    item_location workpiece = ccb::domains::character::create_in_progress_disassembly( who,  original,
                              &choice, &liquids );
    if( !continuing() ) {
        return false;
    }
    if( !workpiece ) {
        who.cancel_activity();
        return false;
    }
    if( !resume ) {
        pending.pop_back();
    }
    target = workpiece;
    pending_liquids = std::move( liquids );
    reserved_original = item_location::nowhere;
    expected_recipe = rec.ident();
    preparation = std::move( choice );
    moves_total = duration * selected->quantity;
    who.mind().activity.moves_total = moves_total;
    who.mind().activity.moves_left = std::max( 1, moves_total );
    activity_helpers::reserve_activity_item( who, target );
    activity_override = rec.exertion_level();
    cached_workbench_multiplier = 0;
    use_cached_workbench_multiplier = false;
    rec.apply_negative_morale_mods( who );
    return true;
}

const item *disassemble_activity_actor::pending_liquid( Character &who ) const
{
    return who.getID() == operator_id && who.pos_abs() == origin ?
           activity_liquid_handling::pending_activity_liquid( who, pending_liquids ) : nullptr;
}

bool disassemble_activity_actor::apply_liquid_choice( Character &who,
        const unload_liquid_choice &choice, bool allow_consequences )
{
    return pending_liquid( who ) &&
           activity_liquid_handling::apply_activity_liquid_choice( who, pending_liquids, choice,
                   allow_consequences );
}

void disassemble_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( !owns_work( who ) ) {
        canceled( act, who );
        act.set_to_null();
        return;
    }
    if( !pending_liquids.empty() ) {
        act.moves_left = std::max( 1, act.moves_left );
        if( activity_liquid_handling::process_activity_liquids( who, pending_liquids ) ) {
            return;
        }
    }
    if( advance_after_results ) {
        advance_after_results = false;
        queue_recursive( who );
        reserve_next( who );
        act.moves_left = pending.empty() ? 0 : 1;
    }
    if( !target && preparation ) {
        who.cancel_activity();
        return;
    }
    if( const auto selected = pending_preparation( who ) ) {
        if( !resolve_disassembly( who, *selected ) ) {
            who.cancel_activity();
        } else if( who.allows_local_disassembly_prep() ) {
            const auto choice = query_disassembly_preparation( who, *selected );
            if( choice ) {
                apply_preparation( who, *choice );
            } else {
                const ccb::sim::ChoiceSession *const cs =
                    ccb::sim::active_choice_session( who.world() );
                if( cs == nullptr || !cs->has_pending_choice() ) {
                    who.cancel_activity();
                }
            }
        }
        return;
    }
    if( !target ) {
        act.moves_left = 0;
        return;
    }
    if( !accessible_disassembly( who, target ) || target->typeId() != itype_disassembly ||
        ( !expected_recipe.is_null() &&
          ccb::domains::items::get_making( *( target ) ).ident() != expected_recipe ) ) {
        who.cancel_activity();
        return;
    }
    map &here = target_map( who );
    item &craft = *target;
    const std::optional<tripoint_bub_ms> location = target.where() == item_location::type::character
            ? std::optional<tripoint_bub_ms>() : std::optional<tripoint_bub_ms>( target.pos_bub( here ) );
    if( !use_cached_workbench_multiplier ) {
        cached_workbench_multiplier = ccb::domains::character::workbench_crafting_speed_multiplier( who,
                                      craft, location );
        use_cached_workbench_multiplier = true;
    }
    const float crafting_speed = ccb::domains::character::crafting_speed_multiplier( who,  craft,
                                 location,
                                 use_cached_workbench_multiplier, cached_workbench_multiplier );
    if( crafting_speed <= 0.0f ) {
        who.cancel_activity();
        return;
    }
    if( moves_total == 0 ) {
        craft.item_counter = 10000000;
    } else {
        const int spent_moves = who.get_moves() *
                                ccb::domains::character::exertion_adjusted_move_multiplier( who,  exertion_level() );
        craft.item_counter += std::round( spent_moves * crafting_speed * 10000000.0 / moves_total );
        craft.item_counter = std::min( craft.item_counter, 10000000 );
        who.set_moves( 0 );
    }
    if( craft.item_counter >= 10000000 ) {
        const character_action_guard lifetime( who );
        const auto context = ccb::domains::maps::get_context_reference( here );
        const std::uint64_t generation = act.identity_generation();
        const auto tools = preparation ? preparation->tools : std::vector<comp_selection<tool_comp>>();
        item_location completed = target;
        const recipe &rec = ccb::domains::items::get_making( craft );
        // Native completion is independent of the queue and successor activity.
        auto liquids = ccb::domains::character::complete_disassemble( who,  completed, rec, &tools );
        if( !lifetime || !context || act.identity_generation() != generation || act.actor.get() != this ) {
            return;
        }
        if( completed ) {
            // A changed tool budget leaves the real workpiece available to resume.
            preparation.reset();
            act.moves_left = 1;
            return;
        }
        target = item_location::nowhere;
        preparation.reset();
        pending_liquids = std::move( liquids );
        advance_after_results = !pending_liquids.empty();
        if( !advance_after_results ) {
            queue_recursive( who );
            reserve_next( who );
        }
        act.moves_left = pending.empty() && pending_liquids.empty() ? 0 : 1;
    }
}

void disassemble_activity_actor::finish( player_activity &act, Character &who )
{
    canceled( act, who );
    act.set_to_null();
}

void disassemble_activity_actor::canceled( player_activity &, Character &who )
{
    if( operator_id != who.getID() ) {
        return;
    }
    if( target && activity_helpers::activity_item_owned_by( *target, who ) ) {
        activity_helpers::clear_activity_item( *target );
    }
    if( reserved_original && activity_helpers::activity_item_owned_by( *reserved_original, who ) ) {
        activity_helpers::clear_activity_item( *reserved_original );
    }
}

float disassemble_activity_actor::exertion_level() const
{
    return activity_override;
}

std::string disassemble_activity_actor::get_progress_message( const player_activity &,
        const Character & ) const
{
    if( !target ) {
        // The next owned turn validates or cancels the missing workpiece.
        return "";
    }
    return target->tname();
}

void disassemble_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "moves_total", moves_total );
    jsout.member( "target", target );
    jsout.member( "activity_override", activity_override );
    jsout.member( "operator_id", operator_id );
    jsout.member( "origin", origin );
    jsout.member( "pending", pending );
    jsout.member( "reserved_original", reserved_original );
    jsout.member( "preparation", preparation );
    jsout.member( "expected_recipe", expected_recipe );
    jsout.member( "recursive", recursive );
    jsout.member( "pending_liquids", pending_liquids );
    jsout.member( "advance_after_results", advance_after_results );
    jsout.end_object();
}

std::unique_ptr<activity_actor> disassemble_activity_actor::deserialize( JsonValue &jsin )
{
    disassemble_activity_actor actor( 0 );
    const JsonObject data = jsin.get_object();
    data.read( "target", actor.target );
    data.read( "moves_total", actor.moves_total );
    data.read( "activity_override", actor.activity_override );
    data.read( "operator_id", actor.operator_id );
    data.read( "origin", actor.origin );
    data.read( "pending", actor.pending );
    data.read( "reserved_original", actor.reserved_original );
    data.read( "preparation", actor.preparation );
    data.read( "expected_recipe", actor.expected_recipe );
    data.read( "recursive", actor.recursive );
    data.read( "pending_liquids", actor.pending_liquids );
    data.read( "advance_after_results", actor.advance_after_results );
    return actor.clone();
}

std::unique_ptr<activity_actor> multi_disassemble_activity_actor::deserialize( JsonValue &jsin )
{
    multi_disassemble_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

mend_item_activity_actor::mend_item_activity_actor( time_duration duration,
        item_repair::mending_selection selection, character_id operator_id ) :
    initial_moves( duration ), mended_fault( selection.fault ), mending_method( selection.fix ),
    owned_mend( std::move( selection ) ), operator_id( operator_id )
{
}

void mend_item_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
}

bool mend_item_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const mend_item_activity_actor &next = static_cast<const mend_item_activity_actor &>( other );
    if( mended_fault != next.mended_fault || mending_method != next.mending_method ||
        owned_mend.has_value() != next.owned_mend.has_value() ) {
        return false;
    }
    if( owned_mend ) {
        return operator_id == who.getID() && next.operator_id == who.getID() &&
               owned_mend->debug_toggle == next.owned_mend->debug_toggle &&
               owned_mend->target.matches( next.owned_mend->target.source );
    }
    return mended_item == next.mended_item;
}

void mend_item_activity_actor::set_resume_values_internal( const activity_actor &other,
        const Character & )
{
    const mend_item_activity_actor &next = static_cast<const mend_item_activity_actor &>( other );
    owned_mend = next.owned_mend;
    mended_item = next.mended_item;
}

namespace
{
bool select_mend_requirements( Character &who, const requirement_data &reqs,
                               std::vector<comp_selection<item_comp>> &sel_items,
                               std::vector<comp_selection<tool_comp>> &sel_tools )
{
    temp_crafting_inventory map_inv;
    map_inv.form_from_map( who.pos_bub(), pickup_range, &who );
    sel_items.reserve( reqs.get_components().size() );
    for( const auto &e : reqs.get_components() ) {
        comp_selection<item_comp> sel =
            ccb::domains::character::select_item_component( who, e, 1, map_inv );
        if( sel.use_from == usage_from::cancel ) {
            return false;
        }
        sel_items.push_back( std::move( sel ) );
    }
    sel_tools.reserve( reqs.get_tools().size() );
    for( const auto &e : reqs.get_tools() ) {
        comp_selection<tool_comp> sel =
            ccb::domains::character::select_tool_component( who, e, 1, map_inv );
        if( sel.use_from == usage_from::cancel ) {
            return false;
        }
        sel_tools.push_back( std::move( sel ) );
    }
    return true;
}
std::string apply_mend_fix_effects( item &target, const fault_fix &fix )
{
    int num_faults_removed = 0;
    bool repaired_mechanical_damage = false;
    for( const ::fault_id &id : fix.faults_removed ) {
        if( ccb::domains::items::remove_fault( target, id ) ) {
            num_faults_removed++;
            repaired_mechanical_damage |= id->type() == "mechanical_damage";
        }
    }
    for( const ::fault_id &id : fix.faults_added ) {
        ccb::domains::items::set_fault( target, id, true, nullptr, true );
    }
    for( const auto &[var_name, var_value] : fix.set_variables ) {
        target.set_var( var_name, var_value );
    }
    for( const auto &[var_name, var_value] : fix.adjust_variables_multiply ) {
        const double var_oldvalue = target.get_var( var_name, 0.0 );
        target.set_var( var_name, std::round( var_oldvalue * var_value ) );
    }

    const std::string start_durability = ccb::domains::items::durability_indicator( target, true );
    if( fix.mod_damage ) {
        ccb::domains::items::mod_damage( target, fix.mod_damage * num_faults_removed );
    }
    if( fix.mod_degradation ) {
        target.set_degradation( target.degradation() + ( fix.mod_degradation * num_faults_removed ) );
    }

    // Wear is not one-to-one with faults: fault-rate modifiers can skip faults,
    // and severe faults can replace several smaller ones.  Once the last
    // mechanical fault is repaired, do not leave that wear for a second repair
    // tool.  Vehicle parts retain their separate damage/degradation repairs.
    if( repaired_mechanical_damage && fix.mod_damage < 0 &&
        ccb::domains::items::get_category_shallow( target ).get_id() != item_category_veh_parts &&
    std::none_of( target.faults.begin(), target.faults.end(), []( const fault_id & id ) {
    return id->type() == "mechanical_damage";
    } ) ) {
        ccb::domains::items::mod_damage( target, -std::max( 0, target.damage() - target.degradation() ) );
    }
    return start_durability;
}
} // namespace

void mend_item_activity_actor::finish( player_activity &act, Character &who )
{
    const auto selected = owned_mend;
    item_location location = mended_item;
    if( selected ) {
        location = who.getID() == operator_id ?
                   item_repair::resolve_target( who, target_map( who ), selected->target ) : item_location();
    }
    if( selected && ( !location || !mended_fault.is_valid() ||
                      !ccb::domains::items::has_fault( *( location ), mended_fault ) ||
                      !mending_method.is_valid() || !mended_fault->get_fixes().count( mending_method ) ) ) {
        act.set_to_null();
        who.add_msg_if_player( m_info, _( "The item or fault you were mending is no longer available." ) );
        return;
    }
    if( !location ) {
        act.set_to_null();
        debugmsg( "lost item location for ACT_MEND_ITEM" );
        return;
    }
    item &target = *location;
    if( target.faults.count( mended_fault ) == 0 ) {
        act.set_to_null();
        debugmsg( "item %s does not have fault %s", target.tname(), mended_fault.str() );
        return;
    }
    if( mending_method.is_empty() ) {
        act.set_to_null();
        debugmsg( "missing fault_fix_id for ACT_MEND_ITEM." );
        return;
    }
    if( !mending_method.is_valid() ) {
        act.set_to_null();
        debugmsg( "invalid fault_fix_id '%s' for ACT_MEND_ITEM.", mending_method.str() );
        return;
    }
    const fault_fix &fix = *mending_method;
    const requirement_data &reqs = fix.get_requirements();
    if( selected ) {
        who.invalidate_crafting_inventory();
    }
    if( selected ? !item_repair::can_mend_fault( who, fix ) :
        !reqs.can_make_with_inventory( &who, who.crafting_inventory(), is_crafting_component ) ) {
        act.set_to_null();
        who.add_msg_if_player( m_info, _( "You are currently unable to mend the %s." ), target.tname() );
        return;
    }

    const character_action_guard lifetime( who );
    const auto context = target_map( who ).get_context_reference();
    const auto retained_target = target.get_safe_reference();
    std::vector<comp_selection<item_comp>> sel_items;
    std::vector<comp_selection<tool_comp>> sel_tools;
    if( !select_mend_requirements( who, reqs, sel_items, sel_tools ) ) {
        const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( who.world() );
        if( cs == nullptr || !cs->has_pending_choice() ) {
            act.set_to_null();
        }
        return;
    }
    act.set_to_null();
    const auto generation = act.identity_generation();
    const auto can_finish = [&]() {
        return lifetime && context && retained_target && act.identity_generation() == generation;
    };
    for( const comp_selection<item_comp> &sel : sel_items ) {
        who.consume_items( sel, 1 );
        if( !can_finish() ) {
            return;
        }
    }
    for( const comp_selection<tool_comp> &sel : sel_tools ) {
        ccb::domains::character::consume_tools( who, sel, 1 );
        if( !can_finish() ) {
            return;
        }
    }
    who.invalidate_crafting_inventory();
    if( selected ) {
        location = item_repair::resolve_target( who, *context, selected->target );
        if( !location || location.get_item() != retained_target.get() ||
            !ccb::domains::items::has_fault( *( location ),  selected->fault ) ) {
            return;
        }
    }

    const std::string start_durability = apply_mend_fix_effects( target, fix );
    if( selected ) {
        location.on_contents_changed();
    }
    for( const auto &[skill_id, level] : fix.skills ) {
        who.practice( skill_id, 10, static_cast<int>( level * 1.25 ) );
        if( !can_finish() ) {
            return;
        }
    }

    for( const auto &[proficiency_id, mult] : fix.time_save_profs ) {
        who.practice_proficiency( proficiency_id, fix.time );
        if( !can_finish() ) {
            return;
        }
    }

    who.add_msg_if_player( m_good, fix.success_msg.translated(), target.tname( 1, false ),
                           start_durability, ccb::domains::items::durability_indicator( target,  true ) );
}

void mend_item_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "mended_item", mended_item );
    jsout.member( "mended_fault", mended_fault );
    jsout.member( "mending_method", mending_method );
    if( owned_mend ) {
        jsout.member( "owned_mend", *owned_mend );
        jsout.member( "operator", operator_id );
    }

    jsout.end_object();
}

std::unique_ptr<activity_actor> mend_item_activity_actor::deserialize( JsonValue &jsin )
{
    mend_item_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "mended_item", actor.mended_item );
    data.read( "mended_fault", actor.mended_fault );
    data.read( "mending_method", actor.mending_method );
    data.read( "owned_mend", actor.owned_mend );
    data.read( "operator", actor.operator_id );

    return actor.clone();
}

longsalvage_activity_actor::longsalvage_activity_actor( Character &who, const item_location &source,
        const std::vector<salvage_selection> &targets ) :
    operator_id( who.getID() ), origin( who.pos_abs() ), tool( capture_item_source( who, source ) ),
    tool_type( source->typeId() ), pending( targets.rbegin(), targets.rend() )
{
}

item_location longsalvage_activity_actor::resolve_tool( Character &who ) const
{
    if( !operator_id.is_valid() || operator_id != who.getID() || who.pos_abs() != origin ||
        !ccb::domains::character::has_morale_to_craft( who ) ) {
        return {};
    }
    item_location source = resolve_item_source( who, target_map( who ), tool );
    if( !source || !source.held_by( who ) || source->typeId() != tool_type || source->is_broken() ||
        !ccb::domains::items::get_usable_item( *( source ),  "salvage" ) ||
        !ccb::domains::items::ammo_sufficient( *( source ),  &who, "salvage" ) ) {
        return {};
    }
    return source;
}

void longsalvage_activity_actor::start( player_activity &act, Character &who )
{
    // Native salvage debits its actual material-processing moves, including
    // yield losses. Do not charge the menu's estimated duration as well.
    act.moves_left = 0;
    if( pending.empty() || !resolve_tool( who ) ) {
        act.set_to_null();
    }
}

void longsalvage_activity_actor::do_turn( player_activity &act, Character &who )
{
    if( act.moves_left > 0 || who.get_moves() <= 0 ) {
        return;
    }
    item_location source = resolve_tool( who );
    if( !source || pending.empty() ) {
        act.set_to_null();
        return;
    }
    const salvage_selection selected = pending.back();
    if( selected.target.kind != "map" || selected.target.path.size() != 1 ||
        selected.target.position != origin ) {
        act.set_to_null();
        return;
    }
    map &here = target_map( who );
    item_location target = resolve_item_source( who, here, selected.target, 0 );
    if( !target || target->typeId() != selected.type ) {
        act.set_to_null();
        return;
    }
    const character_action_guard lifetime( who );
    const auto context = ccb::domains::maps::get_context_reference( here );
    const std::uint64_t generation = act.identity_generation();
    // Pop before callbacks: a saved/replaced activity must never repeat this cut.
    pending.pop_back();
    item_activation_choices choices;
    choices.salvage = selected;
    who.invoke_item( source.get_item(), "salvage", who.pos_bub(), who.get_moves(), &choices );
    if( !lifetime || !context || act.identity_generation() != generation || act.actor.get() != this ) {
        return;
    }
    // A rejected cut leaves its source and all unprocessed items in the world.
    if( target ) {
        act.set_to_null();
    }
}

void longsalvage_activity_actor::finish( player_activity &act, Character &who )
{
    who.add_msg_if_player( _( "You finish salvaging." ) );
    act.set_to_null();
}

void longsalvage_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "operator_id", operator_id );
    jsout.member( "origin", origin );
    jsout.member( "tool", tool );
    jsout.member( "tool_type", tool_type );
    jsout.member( "pending", pending );
    jsout.end_object();
}

std::unique_ptr<activity_actor> longsalvage_activity_actor::deserialize( JsonValue &jsin )
{
    longsalvage_activity_actor actor;
    JsonObject data = jsin.get_object();
    data.read( "operator_id", actor.operator_id );
    data.read( "origin", actor.origin );
    data.read( "tool", actor.tool );
    data.read( "tool_type", actor.tool_type );
    data.read( "pending", actor.pending );
    static_cast<void>( data.get_int( "index", -1 ) );
    // Index-only old activities cannot identify their tool. They cancel on
    // continuation without touching inventory or ground items.
    int legacy_tool_index = -1;
    data.read( "index", legacy_tool_index );
    return actor.clone();
}

