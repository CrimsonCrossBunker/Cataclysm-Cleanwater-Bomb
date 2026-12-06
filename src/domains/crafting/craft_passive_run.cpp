#include "domains/crafting/crafting.h"

#include "domains/items/item_wakeup.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_liquid_handling.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_reservation_search.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/crafting/disassembly.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/finite_water.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/safe_reference.h"
#include "domains/items/item_unload.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_wakeup.h"

using ccb::internal::crafting_split::compose_unattend_message;
using ccb::internal::crafting_split::craft_actualize_alarm;
using ccb::internal::crafting_split::craft_actualize_env;
using ccb::internal::crafting_split::craft_actualize_fail;
using ccb::internal::crafting_split::craft_actualize_ready;
using ccb::internal::crafting_split::craft_check_env_step;
using ccb::internal::crafting_split::craft_enter_env_pause;
using ccb::internal::crafting_split::craft_note_reservation_pause;
using ccb::internal::crafting_split::craft_refresh_reservation_lease;
using ccb::internal::crafting_split::env_check_result;
using ccb::internal::crafting_split::finalize_passive_craft;
using ccb::internal::crafting_split::fire_step_complete_distraction;
using ccb::internal::crafting_split::place_craft_or_disassembly;
using ccb::internal::crafting_split::release_step_resources;
using ccb::internal::crafting_split::reserve_step_resources;
using ccb::internal::crafting_split::resolve_consume_crafter;
using ccb::internal::crafting_split::resolve_crafter;
using ccb::internal::crafting_split::resolve_step_source;
using ccb::internal::crafting_split::step_wants_env_poll;
using ccb::internal::crafting_split::acquire_outcome;

namespace ccb::internal::crafting_split
{

static void advance_passive_step( item &craft )
{
    // Before the step index moves, so the next entry re-binds against a freed pool.
    release_step_resources( craft );
    if( ccb::domains::items::get_passive_end_counter( craft ) > craft.item_counter ) {
        craft.item_counter = std::min( 10000000, ccb::domains::items::get_passive_end_counter( craft ) );
    }
    ccb::domains::items::set_passive_started_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_ready_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_alarm_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_fail_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_pause_started_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_saved_ready_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_saved_alarm_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_saved_fail_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_env_check_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_passive_start_counter( craft,  0 );
    ccb::domains::items::set_passive_end_counter( craft,  0 );
    ccb::domains::items::set_current_step( craft,  ccb::domains::items::get_current_step( craft ) + 1 );
    ccb::domains::items::set_step_progress( craft,  0.0 );
}

// Checks the main result and byproducts.
static bool recipe_result_is_liquid( const recipe &rec )
{
    if( item::find_type( rec.result() )->phase == phase_id::LIQUID ) {
        return true;
    }
    for( const std::pair < const itype_id, int > &bp : rec.get_byproducts() ) {
        if( item::find_type( bp.first )->phase == phase_id::LIQUID ) {
            return true;
        }
    }
    return false;
}

// Clear passive timing and wakeups so nothing re-arms the step; the craft holds
// at full progress until the player collects it via an explicit continue/activate.
static void park_craft_for_collection( ccb::sim::WorldRuntime *rt, item &craft )
{
    release_step_resources( rt, craft );
    ccb::domains::items::set_awaiting_collection( craft,  true );
    craft.item_counter = 10000000;
    ccb::domains::items::set_passive_started_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_ready_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_alarm_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_fail_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_pause_started_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_saved_ready_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_saved_alarm_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_saved_fail_at( craft,  calendar::before_time_starts );
    ccb::domains::items::set_env_check_at( craft,  calendar::before_time_starts );
    if( rt != nullptr ) {
        rt->item_wakeups()->cancel_all( craft.uid().get_value() );
    }
}

static void clear_stale_passive_craft_state( ccb::sim::WorldRuntime *rt, item &craft,
        const item_location &loc )
{
    release_step_resources( rt, craft );
    ccb::domains::items::set_passive_started_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_ready_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_alarm_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_fail_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_pause_started_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_saved_ready_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_saved_alarm_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_saved_fail_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_env_check_at( craft, calendar::before_time_starts );
    ccb::domains::items::set_passive_start_counter( craft, 0 );
    ccb::domains::items::set_passive_end_counter( craft, 0 );
    rt->item_wakeups()->rebuild_for_item( loc );
}

void craft_actualize_ready( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                            const item_location &loc )
{
    if( ccb::domains::items::get_ready_at( craft ) == calendar::before_time_starts ) {
        return;
    }
    if( now < ccb::domains::items::get_ready_at( craft ) ) {
        return;
    }
    const recipe &rec = ccb::domains::items::get_making( craft );
    const int step_idx = ccb::domains::items::get_current_step( craft );
    if( step_idx < 0 || step_idx >= static_cast < int >( rec.steps().size() ) ) {
        return;
    }
    const recipe_step &step = rec.steps()[step_idx];
    if( rt == nullptr ) {
        rt = loc.world();
    }
    if( rt == nullptr ) {
        return;
    }
    // Recipe-edit migration: stale passive state on what is now an active step
    // would otherwise advance/finalize the wrong step.  Clear and bail.
    if( step.attention != step_attention::unattended ) {
        // No live unattended step is left to hold anything, so the claims go with it
        // rather than waiting out the lease.
        clear_stale_passive_craft_state( rt, craft, loc );
        return;
    }

    // Fail before ready: queue ordering dispatches ready first, but an
    // overdue fail must short-circuit instead of advancing the step.
    if( ccb::domains::items::get_fail_at( craft ) != calendar::before_time_starts &&
        now >= ccb::domains::items::get_fail_at( craft ) ) {
        craft_actualize_fail( rt, craft, now, loc );
        return;
    }

    // The environment check can clear a tool pause before tools are rechecked.
    const bool was_paused = ccb::domains::items::get_pause_started_at( craft ) != calendar::before_time_starts;
    // The gate treats a bound group as covered, which is only sound once that binding
    // has been checked this tick; otherwise a lost provider completes the step.
    const acquire_outcome ready_reservation = reserve_step_resources( rt, craft, loc, now );
    if( ready_reservation != acquire_outcome::ok ) {
        craft_note_reservation_pause( rt, craft, ready_reservation );
        craft_enter_env_pause( rt, craft, now, loc );
        return;
    }

    const env_check_result env_result = craft_check_env_step( rt, craft, now, loc );
    if( env_result == env_check_result::paused ) {
        return;
    }

    // Verify before debit so a rejected closure does not burn charges first.
    Character *consumer = resolve_consume_crafter( rt, craft, loc );
    if( consumer != nullptr ) {
        const step_source_context src = resolve_step_source( rt, craft, loc );
        if( !ccb::domains::character::verify_step_tools( *(consumer),  craft, step_idx, src.origin, src.radius,
                                          /*pin_to_map=*/src.present_char == nullptr, !was_paused ) ) {
            craft_enter_env_pause( rt, craft, now, loc );
            return;
        }
    }

    // Drain the step's charged tools to current progress (the full allocation at
    // completion); a shortfall re-pauses.  Runs before the restored-but-not-ready
    // return below, since craft_check_env_step only restores on qualities: a pause
    // for missing charges must not clear while the charges are still short.
    if( consumer != nullptr ) {
        if( !ccb::domains::character::craft_consume_passive_step_tools( *(consumer),  craft, now, loc, !was_paused ) ) {
            craft_enter_env_pause( rt, craft, now, loc );
            return;
        }
    }

    if( env_result == env_check_result::restored && now < ccb::domains::items::get_ready_at( craft ) ) {
        // Past every gate, so this tick counts as completed even though the slid
        // deadline puts completion off.
        ccb::domains::items::set_reservation_pause_reason( craft,  0 );
        craft_refresh_reservation_lease( craft, now, loc );
        return;
    }

    const std::string completion_msg = compose_unattend_message( craft, step );
    const std::string flavor_msg = string_format(
                                       _( "You suddenly remember that the %s may have finished %s." ),
                                       rec.result_name(), step.name.translated() );
    const bool was_last_step = step_idx == static_cast < int >( rec.steps().size() ) - 1;

    if( was_last_step ) {
        if( ccb::domains::items::get_craft_results( craft ).owner_selects_destination ) {
            park_craft_for_collection( rt, craft );
            fire_step_complete_distraction( rt, completion_msg, flavor_msg, loc );
            return;
        }
        const bool was_on_craft = activity_targets_loc( rt->u(), loc );
        // A liquid result has no non-interactive home: auto-finalizing pops a pour
        // prompt while the player is away.  Park for explicit collection.  NPCs
        // finalize silently (handle_npc_liquid).
        const bool crafter_is_avatar = ccb::domains::items::get_crafter_id( craft ) ==
                                       rt->u().getID();
        if( crafter_is_avatar && recipe_result_is_liquid( rec ) ) {
            park_craft_for_collection( rt, craft );
            if( !was_on_craft ) {
                fire_step_complete_distraction( rt, completion_msg, flavor_msg, loc );
            }
            return;
        }
        finalize_passive_craft( rt, craft, loc );
        if( !was_on_craft ) {
            fire_step_complete_distraction( rt, completion_msg, flavor_msg, loc );
        }
        return;
    }
    // Stamp consecutive unattended step at the just-consumed ready_at so a
    // chain catches up without losing wall-clock between them.
    const time_point step_end = ccb::domains::items::get_ready_at( craft );
    // Resolve the next step's crafter before advancing: advance_passive_step
    // clears every deadline and counter bound, so advancing into a passive step
    // that cannot be stamped strands the craft with nothing left to wake it.
    const int next_idx = step_idx + 1;
    const bool next_is_passive = next_idx < static_cast < int >( rec.steps().size() ) &&
                                 rec.steps()[next_idx].attention == step_attention::unattended;
    Character *next_crafter = nullptr;
    if( next_is_passive ) {
        next_crafter = resolve_crafter( rt, ccb::domains::items::get_crafter_id( craft ) );
        if( next_crafter == nullptr && !ccb::domains::items::get_crafter_id( craft ).is_valid() ) {
            // A craft with no crafter recorded can only be the local player's.
            next_crafter = &rt->u();
            ccb::domains::items::set_crafter_id( craft,  next_crafter->getID() );
        }
        if( next_crafter == nullptr ) {
            // An NPC crafter outside the bubble: poll until they are reachable.
            ccb::domains::items::set_ready_at( craft,  now + 1_minutes );
            rt->item_wakeups()->rebuild_for_item( loc );
            return;
        }
    }
    advance_passive_step( craft );
    if( next_is_passive ) {
        craft_stamp_passive_entry( craft, *next_crafter, step_end, loc );
    } else {
        rt->item_wakeups()->rebuild_for_item( loc );
        fire_step_complete_distraction( rt, completion_msg, flavor_msg, loc );
    }
}

void craft_actualize_scheduled( ccb::sim::WorldRuntime *rt, item &craft, item_wakeup_kind kind,
                                time_point now, const item_location &loc )
{
    if( !craft.is_craft() ||
        ccb::domains::items::get_craft_results( craft ).stage != craft_completion_stage::not_started ) {
        return;
    }
    switch( kind ) {
        case item_wakeup_kind::alarm:
            craft_actualize_alarm( rt, craft, now, loc );
            return;
        case item_wakeup_kind::env_check:
            craft_actualize_env( rt, craft, now, loc );
            return;
        case item_wakeup_kind::ready_check:
            craft_actualize_ready( rt, craft, now, loc );
            return;
        case item_wakeup_kind::fail_check:
            craft_actualize_fail( rt, craft, now, loc );
            return;
        case item_wakeup_kind::last:
            return;
    }
}

} // namespace ccb::internal::crafting_split

void craft_resolve_overdue_passive( item &craft, time_point now, item_location &loc )
{
    if( !craft.is_craft() ) {
        return;
    }
    ccb::sim::WorldRuntime *const rt = loc.world() != nullptr ? loc.world() :
                                       const_cast<ccb::sim::WorldRuntime *>( craft.runtime_state().world );
    if( rt == nullptr ) {
        return;
    }
    // Each iteration either advances the step (and the ready handler chains
    // the next unattended step inline) or terminates.  Bounded by step count.
    const int max_iters = static_cast < int >( ccb::domains::items::get_making( craft ).steps().size() ) + 1;
    item *cur = &craft;
    for( int i = 0; i < max_iters; ++i ) {
        if( ccb::domains::items::get_passive_started_at( *(cur) ) == calendar::before_time_starts ) {
            return;
        }
        if( ccb::domains::items::get_ready_at( *(cur) ) == calendar::before_time_starts ) {
            return;
        }
        if( now < ccb::domains::items::get_ready_at( *(cur) ) ) {
            return;
        }
        ccb::internal::crafting_split::craft_actualize_scheduled( rt, *cur, item_wakeup_kind::ready_check,
                now, loc );
        // Terminal step finalization removes the craft via complete_craft.
        cur = loc.get_item();
        if( cur == nullptr ) {
            return;
        }
    }
}

void craft_collect_finalized( item_location &loc )
{
    item *craft = loc.get_item();
    if( craft == nullptr || !craft->is_craft() || !ccb::domains::items::is_awaiting_collection( *(craft) ) ) {
        return;
    }
    ccb::domains::items::set_awaiting_collection( *(craft),  false );
    ccb::sim::WorldRuntime *const rt = loc.world() != nullptr ? loc.world() :
                                       const_cast<ccb::sim::WorldRuntime *>( craft->runtime_state().world );
    if( rt == nullptr ) {
        return;
    }
    finalize_passive_craft( rt, *craft, loc );
}

void craft_stamp_passive_entry( item &craft, const Character &crafter, time_point now,
                                const item_location &loc )
{
    if( !craft.is_craft() ) {
        return;
    }
    const recipe &rec = ccb::domains::items::get_making( craft );
    if( !rec.has_steps() ) {
        return;
    }
    const int idx = ccb::domains::items::get_current_step( craft );
    if( idx < 0 || idx >= static_cast < int >( rec.steps().size() ) ) {
        return;
    }
    const recipe_step &cur_step = rec.steps()[idx];
    if( cur_step.attention != step_attention::unattended ) {
        return;
    }
    const std::vector < attention_plan > &plans = ccb::domains::items::get_step_plans( craft );
    const attention_plan plan = idx < static_cast < int >( plans.size() ) ? plans[idx] :
                                attention_plan{};

    const crafting_cost_context passive_ctx{ ccb::domains::character::book_bonuses_nearby( crafter ),
            compute_tool_speeds( rec, crafter ) };
    const int64_t step_moves = static_cast < int64_t >( rec.step_budget_moves(
            crafter, idx, ccb::domains::items::get_making_batch_size( craft ),
            passive_ctx, recipe_time_flag::ignore_proficiencies ) );
    // Carry step_progress as a fraction of the active (prof-aware) budget
    // and back-date entry by that fraction of the passive budget; preserves
    // prior work when an active step becomes unattended via recipe edit.
    time_point entry_time = now;
    if( ccb::domains::items::get_step_progress( craft ) > 0.0 ) {
        const double active_budget = rec.step_budget_moves(
                                         crafter, idx, ccb::domains::items::get_making_batch_size( craft ), passive_ctx );
        if( active_budget > 0.0 && step_moves > 0 ) {
            const double fraction = std::min( 1.0,
                                              ccb::domains::items::get_step_progress( craft ) / active_budget );
            const int64_t elapsed_passive_moves = static_cast < int64_t >(
                    fraction * static_cast < double >( step_moves ) );
            entry_time = now - time_duration::from_moves( elapsed_passive_moves );
        }
    }
    ccb::domains::items::set_passive_started_at( craft,  entry_time );
    ccb::domains::items::set_ready_at( craft,  entry_time + time_duration::from_moves( step_moves ) );
    if( cur_step.max_time.has_value() ) {
        const int batch = ccb::domains::items::get_making_batch_size( craft );
        const time_duration raw_max = *cur_step.max_time;
        const time_duration raw_fail = raw_max + cur_step.grace_period.value_or( 0_turns );
        // Scale max_time+grace by batch like ready_at, ignoring tool/prof
        // speed.  One apply() call: linear setup offset is not distributive.
        const int64_t fail_moves = static_cast < int64_t >( cur_step.batch_info.apply(
                static_cast < double >( to_moves < int64_t >( raw_fail ) ), batch ) );
        const int64_t max_moves = static_cast < int64_t >( cur_step.batch_info.apply(
                static_cast < double >( to_moves < int64_t >( raw_max ) ), batch ) );
        time_point fail_pt = entry_time + time_duration::from_moves( fail_moves );
        // Keep ruin strictly after completion; grace window is the marginal
        // scaled difference, or a floor when there is no grace_period.
        const int64_t grace_moves = fail_moves - max_moves;
        const time_duration min_window = grace_moves > 0
                                         ? time_duration::from_moves( grace_moves )
                                         : 1_turns;
        fail_pt = std::max( fail_pt, ccb::domains::items::get_ready_at( craft ) + min_window );
        ccb::domains::items::set_fail_at( craft,  fail_pt );
    }
    if( plan.choice == step_choice::set_timer && plan.alarm_offset.has_value() ) {
        ccb::domains::items::set_alarm_at( craft,  entry_time + *plan.alarm_offset );
    }
    // Periodic env-check cursor: arm when the step has env requirements or any
    // charged allocation to drain.  Clamp to ready_at so a short step never
    // schedules a poll past completion.
    // Before the entry debit, which is irreversible: a step whose provider was already
    // taken would otherwise spend charges and pause immediately.
    ccb::sim::WorldRuntime *const rt = crafter.world();
    const acquire_outcome reservation_result = reserve_step_resources( rt, craft, loc, now );

    // After acquiring, since the condition reads the bindings.
    if( step_wants_env_poll( craft, cur_step, idx ) ) {
        const time_point next = now + 1_minutes;
        ccb::domains::items::set_env_check_at( craft,  std::min( next, ccb::domains::items::get_ready_at( craft ) ) );
    } else {
        ccb::domains::items::set_env_check_at( craft,  calendar::before_time_starts );
    }
    // Counter bounds derive from prior steps' budgets (default flags) so any
    // active-step overshoot in item_counter does not carry into this passive
    // step.  Matches the active accumulator's batch_time(default) basis.
    double prior_moves = 0.0;
    double base_default = 0.0;
    double step_default = 0.0;
    for( size_t i = 0; i < rec.steps().size(); ++i ) {
        const double budget = rec.step_budget_moves(
                                  crafter, i, ccb::domains::items::get_making_batch_size( craft ), passive_ctx );
        base_default += budget;
        if( static_cast < int >( i ) < idx ) {
            prior_moves += budget;
        } else if( static_cast < int >( i ) == idx ) {
            step_default = budget;
        }
    }
    // Truncate the denominator the same way batch_time() does so passive
    // boundary identity matches the active accumulator's normalization.
    const double base_total = std::max( 1.0,
                                        static_cast < double >( static_cast < int64_t >( base_default ) ) );
    const int start_counter = static_cast < int >( std::round(
            prior_moves / base_total * 10000000.0 ) );
    const int end_counter = std::min( 10000000,
                                      static_cast < int >( std::round(
                                              ( prior_moves + step_default ) / base_total * 10000000.0 ) ) );
    ccb::domains::items::set_passive_start_counter( craft,  start_counter );
    ccb::domains::items::set_passive_end_counter( craft,  end_counter );
    if( reservation_result != acquire_outcome::ok ) {
        craft_note_reservation_pause( rt, craft, reservation_result );
        craft_enter_env_pause( rt, craft, now, loc );
        if( rt != nullptr ) {
            rt->item_wakeups()->rebuild_for_item( loc );
        }
        return;
    }
    // Drain the entry (bucket 0) charges now so a passive step pays its entry
    // debit like an active one.  A shortfall pauses the step.
    if( Character *consumer = resolve_consume_crafter( rt, craft, loc ) ) {
        if( !ccb::domains::character::craft_consume_passive_step_tools( *(consumer),  craft, now, loc ) ) {
            craft_enter_env_pause( rt, craft, now, loc );
        }
    }
    if( rt != nullptr ) {
        rt->item_wakeups()->rebuild_for_item( loc );
    }
}

void craft_apply_resume_replan( item_location &loc )
{
    item *craft = loc.get_item();
    if( craft == nullptr || !craft->is_craft() ) {
        return;
    }
    if( ccb::domains::items::get_passive_started_at( *(craft) ) == calendar::before_time_starts ) {
        return;
    }
    const recipe &rec = ccb::domains::items::get_making( *(craft) );
    const int idx = ccb::domains::items::get_current_step( *(craft) );
    if( idx < 0 || idx >= static_cast < int >( rec.steps().size() ) ) {
        return;
    }
    if( rec.steps()[idx].attention != step_attention::unattended ) {
        return;
    }
    // A provider copied to a new uid can never match its old identity, so an explicit
    // resume must re-resolve rather than revalidate.
    release_step_resources( *craft );
    const std::vector < attention_plan > &plans = ccb::domains::items::get_step_plans( *(craft) );
    const attention_plan plan = idx < static_cast < int >( plans.size() ) ? plans[idx] :
                                attention_plan{};
    // While env-paused, alarm_at is zeroed and saved_alarm_at carries the
    // authoritative deadline restored on unpause.  Edit whichever is live so
    // the replan survives the restore.
    const bool paused = ccb::domains::items::get_saved_ready_at( *(craft) ) != calendar::before_time_starts;
    if( plan.choice == step_choice::set_timer && plan.alarm_offset.has_value() ) {
        const time_point alarm_at = ccb::domains::items::get_passive_started_at( *(craft) ) + *plan.alarm_offset;
        if( paused ) {
            ccb::domains::items::set_saved_alarm_at( *(craft),  alarm_at );
        } else {
            ccb::domains::items::set_alarm_at( *(craft),  alarm_at );
        }
    } else {
        ccb::domains::items::set_alarm_at( *(craft),  calendar::before_time_starts );
        ccb::domains::items::set_saved_alarm_at( *(craft),  calendar::before_time_starts );
    }
    ccb::sim::WorldRuntime *const rt = loc.world() != nullptr ? loc.world() :
                                       const_cast<ccb::sim::WorldRuntime *>( craft->runtime_state().world );
    if( rt == nullptr ) {
        return;
    }
    if( rt != nullptr ) {
        rt->item_wakeups()->rebuild_for_item( loc );
    }
}

void craft_actualize_scheduled( item &craft, item_wakeup_kind kind, time_point now,
                                const item_location &loc )
{
    ccb::sim::WorldRuntime *const rt = loc.world() != nullptr ? loc.world() :
                                       const_cast<ccb::sim::WorldRuntime *>( craft.runtime_state().world );
    if( rt == nullptr ) {
        return;
    }
    ccb::internal::crafting_split::craft_actualize_scheduled( rt, craft, kind, now, loc );
}

void ccb::domains::character::start_craft( Character &char_self,  craft_command &command, const std::optional < tripoint_bub_ms > &loc,
                             std::vector < attention_plan > plans )
{
    if( command.empty() ) {
        debugmsg( "Attempted to start craft with empty command" );
        return;
    }

    item craft = command.create_in_progress_craft();
    if( craft.is_null() ) {
        return;
    }
    const recipe &making = ccb::domains::items::get_making( craft );
    if( static_cast < int >( char_self.get_skill_level( command.get_skill_id() ) ) > making.get_skill_cap() ) {
        ccb::domains::character::handle_skill_warning( char_self,  command.get_skill_id(), true );
    }

    if( making.has_attention_steps() ) {
        ccb::domains::items::set_crafter_id( craft,  char_self.getID() );
    }
    if( !plans.empty() ) {
        ccb::domains::items::set_step_plans( craft,  std::move( plans ) );
    }

    // In case we were wearing something just consumed
    if( !craft.components.empty() ) {
        char_self.calc_encumbrance();
    }

    item_location craft_in_world = place_craft_or_disassembly( char_self, craft, loc,
        command.always_start_on_ground(), command.selected_placement() );

    if( !craft_in_world ) {
        return;
    }

    if( ( char_self.world() != nullptr && &char_self == &char_self.world()->player() ) ||
        command.is_owned_start() ) {
        char_self.assign_activity( craft_activity_actor( craft_in_world, command.is_long(),
                                               command.is_owned_start() ? (&char_self) : nullptr ) );
    } else {
        // set flag to craft
        craft_in_world.get_item()->set_var( "crafter", char_self.identity().name );
        char_self.assign_activity( multi_craft_activity_actor() );
    }

    // Morale penalties happen on start, to penalize crafting speed during the craft.
    making.apply_negative_morale_mods( char_self );

    char_self.add_msg_player_or_npc(
        pgettext( "in progress craft", "You start working on the %s." ),
        pgettext( "in progress craft", "<npcname> starts working on the %s." ),
        craft.tname() );
}
