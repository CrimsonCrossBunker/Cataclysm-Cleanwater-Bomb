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
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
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
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

#include "domains/crafting/crafting_internal.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_wakeup.h"

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const activity_id ACT_CRAFT_WAIT( "ACT_CRAFT_WAIT" );

namespace ccb::internal::crafting_split
{

// The unattended gate verifies only qualities; the passive debit enforces the
// chosen tool option and its remaining charges, so checking tools here too would
// pause on a generic-OR match or a start-only reduced charge the debit still covers.
static bool env_qualities_satisfied_for_step( ccb::sim::WorldRuntime *rt, const recipe_step &step,
        const item &craft, const item_location &loc )
{
    const requirement_data::alter_quali_req_vector &quals = step.requirements.get_qualities();
    if( quals.empty() ) {
        return true;
    }
    const step_source_context src = resolve_step_source( rt, craft, loc );

    temp_crafting_inventory inv;
    if( src.present_char != nullptr ) {
        inv = src.present_char->crafting_inventory( src.origin, src.radius );
    } else if( rt != nullptr && rt->active_map_context() != nullptr ) {
        inv.form_from_map( &rt->current_map(), src.origin, src.radius, /*pl=*/nullptr );
    }
    // A reserved provider is invisible to every inventory query including its owner's,
    // so bound groups are validated through their bindings instead.
    std::set < int > bound_groups;
    for( const craft_reservation::binding &b : ccb::domains::items::get_reservations( craft ) ) {
        if( b.established() && b.req == craft_reservation::requirement_kind::quality ) {
            bound_groups.insert( b.group_index );
        }
    }

    for( size_t g = 0; g < quals.size(); ++g ) {
        if( bound_groups.count( static_cast < int >( g ) ) > 0 ) {
            continue;
        }
        bool group_ok = false;
        for( const quality_requirement &q : quals[g] ) {
            if( q.has( src.present_char, inv, return_true < item > ) ) {
                group_ok = true;
                break;
            }
        }
        if( !group_ok ) {
            return false;
        }
    }
    return true;
}

void end_live_wait_for( ccb::sim::WorldRuntime *rt, const item_location &loc )
{
    if( rt == nullptr ) {
        return;
    }
    Character &u = rt->u();
    if( activity_targets_loc( u, loc ) ) {
        u.mind().activity.set_to_null();
    }
    if( rt->creatures() != nullptr ) {
        for( npc &n : rt->creatures()->all_npcs() ) {
            if( activity_targets_loc( n, loc ) ) {
                n.mind().activity.set_to_null();
            }
        }
    }
}

void craft_actualize_fail( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                           const item_location &loc )
{
    if( ccb::domains::items::get_fail_at( craft ) == calendar::before_time_starts ) {
        return;
    }
    if( now < ccb::domains::items::get_fail_at( craft ) ) {
        return;
    }
    release_step_resources( craft );
    end_live_wait_for( rt, loc );
    if( rt != nullptr ) {
        rt->item_wakeups()->cancel_all( craft.uid().get_value() );
    }
    item_location mut_loc = loc;
    mut_loc.remove_item();
}

void finalize_passive_craft( ccb::sim::WorldRuntime *rt, item &craft, const item_location &loc )
{
    Character *crafter = resolve_crafter( rt, ccb::domains::items::get_crafter_id( craft ) );
    if( crafter == nullptr ) {
        debugmsg( "crafter %d gone before terminal unattended step finalized; "
                  "destroying craft for recipe %s",
                  ccb::domains::items::get_crafter_id( craft ).get_value(),
                  ccb::domains::items::get_making( craft ).ident().str() );
        release_step_resources( craft );
        if( rt != nullptr ) {
            rt->item_wakeups()->cancel_all( craft.uid().get_value() );
        }
        item_location mut_loc = loc;
        mut_loc.remove_item();
        return;
    }
    release_step_resources( craft );
    end_live_wait_for( rt, loc );
    item craft_copy = craft;
    const std::optional < tripoint_bub_ms > finalize_loc = craft_loc_for_complete( rt, loc );
    if( rt != nullptr ) {
        rt->item_wakeups()->cancel_all( craft.uid().get_value() );
    }
    item_location mut_loc = loc;
    mut_loc.remove_item();
    ccb::domains::character::complete_craft( *(crafter),  craft_copy, finalize_loc );
}

// Park the in-flight deadlines and turn ready_at into a 1-minute polling cursor
// so a paused step keeps re-checking until its requirements return.
void craft_enter_env_pause( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                            const item_location &loc )
{
    if( ccb::domains::items::get_pause_started_at( craft ) == calendar::before_time_starts ) {
        ccb::domains::items::set_pause_started_at( craft,  now );
        ccb::domains::items::set_saved_ready_at( craft,  ccb::domains::items::get_ready_at( craft ) );
        ccb::domains::items::set_saved_alarm_at( craft,  ccb::domains::items::get_alarm_at( craft ) );
        ccb::domains::items::set_saved_fail_at( craft,  ccb::domains::items::get_fail_at( craft ) );
        ccb::domains::items::set_alarm_at( craft,  calendar::before_time_starts );
        ccb::domains::items::set_fail_at( craft,  calendar::before_time_starts );
    }
    ccb::domains::items::set_ready_at( craft,  now + 1_minutes );
    ccb::domains::items::set_env_check_at( craft,  calendar::before_time_starts );
    if( rt != nullptr ) {
        rt->item_wakeups()->rebuild_for_item( loc );
    }
}

// Shared env-pause / env-restore helper.  Owns env_check_at re-arm
// cadence and rebuilds wakeups in all paths.
env_check_result craft_check_env_step( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                                       const item_location &loc )
{
    const recipe &rec = ccb::domains::items::get_making( craft );
    const int step_idx = ccb::domains::items::get_current_step( craft );
    if( step_idx < 0 || step_idx >= static_cast < int >( rec.steps().size() ) ) {
        return env_check_result::ok;
    }
    const recipe_step &step = rec.steps()[step_idx];

    if( !env_qualities_satisfied_for_step( rt, step, craft, loc ) ) {
        craft_enter_env_pause( rt, craft, now, loc );
        return env_check_result::paused;
    }

    if( ccb::domains::items::get_pause_started_at( craft ) != calendar::before_time_starts ) {
        const time_duration paused_for = now - ccb::domains::items::get_pause_started_at( craft );
        // Restored fail_at is always in the future: pause entry is gated by
        // the top-of-handler fail guard, so saved_fail_at > pause_started_at.
        ccb::domains::items::set_ready_at( craft,  ccb::domains::items::get_saved_ready_at( craft ) + paused_for );
        if( ccb::domains::items::get_saved_alarm_at( craft ) != calendar::before_time_starts ) {
            ccb::domains::items::set_alarm_at( craft,  ccb::domains::items::get_saved_alarm_at( craft ) + paused_for );
        }
        if( ccb::domains::items::get_saved_fail_at( craft ) != calendar::before_time_starts ) {
            ccb::domains::items::set_fail_at( craft,  ccb::domains::items::get_saved_fail_at( craft ) + paused_for );
        }
        // Slide the step entry with the deadline so paused wall-clock is not
        // counted as progress when the passive debit derives its fraction from
        // now - passive_started_at over the (slid) step duration.
        if( ccb::domains::items::get_passive_started_at( craft ) != calendar::before_time_starts ) {
            ccb::domains::items::set_passive_started_at( craft,  ccb::domains::items::get_passive_started_at( craft ) + paused_for );
        }
        ccb::domains::items::set_pause_started_at( craft,  calendar::before_time_starts );
        ccb::domains::items::set_saved_ready_at( craft,  calendar::before_time_starts );
        ccb::domains::items::set_saved_alarm_at( craft,  calendar::before_time_starts );
        ccb::domains::items::set_saved_fail_at( craft,  calendar::before_time_starts );
        // Already-due alarm fires inline, not one queue tick late.
        if( ccb::domains::items::get_alarm_at( craft ) != calendar::before_time_starts &&
            now >= ccb::domains::items::get_alarm_at( craft ) ) {
            craft_actualize_alarm( rt, craft, now, loc );
        }
        // Re-arm env_check cursor, clamped to ready_at so a near-end-of-step
        // restore does not arm a poll past completion.
        if( step_wants_env_poll( craft, step, step_idx ) ) {
            const time_point next = now + 1_minutes;
            ccb::domains::items::set_env_check_at( craft,  std::min( next, ccb::domains::items::get_ready_at( craft ) ) );
        } else {
            ccb::domains::items::set_env_check_at( craft,  calendar::before_time_starts );
        }
        if( rt != nullptr ) {
            rt->item_wakeups()->rebuild_for_item( loc );
        }
        return env_check_result::restored;
    }

    // Normal mid-step env check (no pause entered or exited).  Re-arm the
    // cursor for the next minute; clamp to ready_at so a poll never fires
    // after step completion.
    if( step_wants_env_poll( craft, step, step_idx ) ) {
        const time_point next = now + 1_minutes;
        ccb::domains::items::set_env_check_at( craft,  std::min( next, ccb::domains::items::get_ready_at( craft ) ) );
    } else {
        ccb::domains::items::set_env_check_at( craft,  calendar::before_time_starts );
    }
    if( rt != nullptr ) {
        rt->item_wakeups()->rebuild_for_item( loc );
    }
    return env_check_result::ok;
}

void craft_actualize_env( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                          const item_location &loc )
{
    if( !craft.is_craft() ) {
        return;
    }
    if( rt == nullptr ) {
        rt = loc.world();
    }
    if( rt == nullptr ) {
        return;
    }
    if( ccb::domains::items::get_passive_started_at( craft ) == calendar::before_time_starts ) {
        // No unattended step in flight; clear the cursor and bail.
        ccb::domains::items::set_env_check_at( craft,  calendar::before_time_starts );
        rt->item_wakeups()->rebuild_for_item( loc );
        return;
    }
    // Overdue for failure: fail_check will handle it on its tick; do not
    // pause a craft that is past its grace period.
    if( ccb::domains::items::get_fail_at( craft ) != calendar::before_time_starts &&
        now >= ccb::domains::items::get_fail_at( craft ) ) {
        return;
    }
    // The environment check can clear a tool pause before tools are rechecked.
    // Warn only when the shortage first pauses this craft.
    const bool was_paused = ccb::domains::items::get_pause_started_at( craft ) != calendar::before_time_starts;
    // Also on the restore branch, so a craft paused for a lost provider recovers itself.
    const acquire_outcome reservation_result = reserve_step_resources( rt, craft, loc, now );
    if( reservation_result != acquire_outcome::ok ) {
        craft_note_reservation_pause( rt, craft, reservation_result );
        craft_enter_env_pause( rt, craft, now, loc );
        return;
    }
    if( craft_check_env_step( rt, craft, now, loc ) == env_check_result::paused ) {
        return;
    }
    // Drain the step's charged tools to match wall-clock progress; a shortfall
    // pauses the step until the tools are recharged.
    if( Character *consumer = resolve_consume_crafter( rt, craft, loc ) ) {
        if( !ccb::domains::character::craft_consume_passive_step_tools( *(consumer),  craft, now, loc, !was_paused ) ) {
            craft_enter_env_pause( rt, craft, now, loc );
            return;
        }
    }
    ccb::domains::items::set_reservation_pause_reason( craft,  0 );
    craft_refresh_reservation_lease( craft, now, loc );
}

void fire_step_complete_distraction( ccb::sim::WorldRuntime *rt, const std::string &interrupt_msg,
                                     const std::string &no_watch_msg, const item_location &loc )
{
    if( rt == nullptr ) {
        return;
    }
    Character &u = rt->u();
    if( loc && loc->is_craft() && ccb::domains::items::get_craft_results( *(loc) ).owner_selects_destination &&
        ccb::domains::items::get_crafter_id( *(loc) ) != u.getID() ) {
        if( Character *owner = resolve_crafter( rt, ccb::domains::items::get_crafter_id( *(loc) ) ) ) {
            const bool already_working = !owner->mind().activity.targets.empty() &&
                                         owner->mind().activity.targets.back() == loc;
            if( !already_working && rt->mp_hooks() != nullptr ) {
                rt->mp_hooks()->notify_craft_owner(
                    *rt, owner->getID().get_value(),
                    owner->has_watch() || owner->has_alarm_clock() ? interrupt_msg : no_watch_msg,
                    false );
            }
        }
        return;
    }
    const bool activity_is_crafting = u.mind().activity.id() == ACT_CRAFT || u.mind().activity.id() == ACT_CRAFT_WAIT;
    const bool we_already_craft_it = !u.mind().activity.targets.empty() && u.mind().activity.targets.back() == loc;

    if( activity_is_crafting && we_already_craft_it ) {
        return;
    }
    if( !u.has_watch() && !u.has_alarm_clock() ) {
        ccb::sim::messages::push( u.world(),  m_info, no_watch_msg );
        return;
    }
    if( !rt->distractions().distraction_craft_step_complete ) {
        ccb::sim::messages::push( u.world(),  m_info, interrupt_msg );
        return;
    }
    const bool interrupted =
        ccb::domains::game::cancel_activity_or_ignore_query( *rt, distraction_type::craft_step_complete,
                interrupt_msg );
    if( !interrupted && u.mind().activity.id().is_null() && !u.has_destination() ) {
        ccb::sim::messages::push( u.world(),  m_info, interrupt_msg );
    }
}

} // namespace ccb::internal::crafting_split

std::vector<desired_wakeup> craft_enumerate_scheduled_wakeups(
    const item &craft, const item_location & /*loc*/ )
{
    std::vector<desired_wakeup> result;
    if( !craft.is_craft() ) {
        return result;
    }
    const time_point ready_at = ccb::domains::items::get_ready_at( craft );
    const time_point alarm_at = ccb::domains::items::get_alarm_at( craft );
    const time_point fail_at = ccb::domains::items::get_fail_at( craft );
    const time_point env_check_at = ccb::domains::items::get_env_check_at( craft );
    if( ready_at != calendar::before_time_starts ) {
        result.push_back( desired_wakeup{ item_wakeup_kind::ready_check, ready_at } );
    }
    if( alarm_at != calendar::before_time_starts ) {
        result.push_back( desired_wakeup{ item_wakeup_kind::alarm, alarm_at } );
    }
    if( fail_at != calendar::before_time_starts ) {
        result.push_back( desired_wakeup{ item_wakeup_kind::fail_check, fail_at } );
    }
    if( env_check_at != calendar::before_time_starts ) {
        result.push_back( desired_wakeup{ item_wakeup_kind::env_check, env_check_at } );
    }
    return result;
}
