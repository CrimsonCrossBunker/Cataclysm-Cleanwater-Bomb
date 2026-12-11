#include "activities/activity_actor.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "activities/activity_actor_definitions.h"
#include "domains/systems/calendar.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/crafting.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/items/inventory_transaction.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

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

craft_activity_actor::craft_activity_actor( item_location &it, const bool is_long,
        Character *owner, bool resuming ) : craft_item( it ), is_long( is_long ),
    resume_planning( resuming )
{
    cached_crafting_speed = 0;
    cached_assistants = 0;
    cached_base_total_moves = 1;
    cached_cur_total_moves = 1;
    cached_workbench_multiplier = 0;
    use_cached_workbench_multiplier = false;
    if( owner ) {
        server_owned = true;
        owner_id = owner->getID();
        owned_source = capture_item_source( *owner, it );
    }
}

craft_activity_actor craft_activity_actor::client_view()
{
    craft_activity_actor actor;
    actor.view_only = true;
    return actor;
}

bool craft_activity_actor::prepare_owned_turn( Character &who )
{
    if( !server_owned || view_only || who.getID() != owner_id || who.is_dead_state() ) {
        return false;
    }
    if( input_needed == "repeat" ) {
        return true;
    }
    if( !craft_item || !craft_item->is_craft() ||
        resolve_item_source( who, target_map( who ), owned_source ) != craft_item ||
        square_dist( craft_item.pos_abs(), who.pos_abs() ) > 1 ) {
        return false;
    }
    if( craft_has_pending_components( *craft_item ) ) {
        input_needed = "components";
        return true;
    }
    ccb::domains::items::get_craft_results( *(craft_item) ).components_pending = false;
    if( input_needed == "components" ) {
        input_needed.clear();
    }
    if( craft_item->item_counter >= 10000000 ) {
        if( input_needed == "resume" || input_needed == "repair" ) {
            input_needed.clear();
        }
        resume_planning = false;
        return true;
    }
    if( resume_planning ) {
        input_needed = "resume";
        return true;
    }
    if( !ccb::domains::items::get_making( *(craft_item) ).character_has_required_proficiencies( who ) ) {
        return false;
    }
    if( input_needed.empty() && ( !ccb::domains::items::get_continue_reqs( *(craft_item) ).is_empty() ||
                                  !ccb::domains::items::has_tools_to_continue( *(craft_item) ) ) ) {
        input_needed = "repair";
    }
    return true;
}

bool craft_activity_actor::apply_owned_choice( Character &who, const JsonObject &choice )
{
    if( !prepare_owned_turn( who ) || choice.get_string( "decision" ) != input_needed ) {
        return false;
    }
    if( input_needed == "repair" || input_needed == "resume" ) {
        std::optional<std::vector<attention_plan>> plans;
        if( input_needed == "resume" ) {
            if( !who.has_recipe( &ccb::domains::items::get_making( *(craft_item) ) ) ) {
                return false;
            }
            plans = read_craft_plans( who, ccb::domains::items::get_making( *(craft_item) ), ccb::domains::items::get_making_batch_size( *(craft_item) ),
                                      choice.get_array( "plans" ), &*craft_item );
            if( !plans ) {
                return false;
            }
        }
        const auto selected = craft_resume_selection::from_selection( who, *craft_item,
            choice.get_object( "selection" ) );
        if( !selected || !selected->apply( who, *craft_item ) ) {
            return false;
        }
        if( plans ) {
            ccb::domains::items::set_step_plans( *(craft_item),  std::move( *plans ) );
            craft_apply_resume_replan( craft_item );
            resume_planning = false;
        }
        cached_continuation_requirements.reset();
        cost_ctx_ready = false;
        cached_crafting_speed = 0;
        use_cached_workbench_multiplier = false;
    } else if( input_needed == "practice_stop" ) {
        if( choice.get_bool( "stop" ) ) {
            who.cancel_activity();
            return true;
        }
        input_needed.clear();
        check_failure( who );
        return true;
    } else if( input_needed == "practice_continue" ) {
        is_long = choice.get_bool( "repeat" );
        practice_choice_made = true;
    } else {
        return false;
    }
    input_needed.clear();
    return true;
}

void craft_activity_actor::deliver_owned_results( Character &who,
        const std::vector<unload_liquid_choice> &liquids )
{
    if( !prepare_owned_turn( who ) || !craft_item ) {
        return;
    }
    if( input_needed == "components" ) {
        const safe_reference<Creature> lifetime = who.get_safe_reference();
        const std::uint64_t identity = who.mind().activity.identity_generation();
        item_location workpiece = craft_item;
        const bool ready = unload_craft_components( who, workpiece, liquids );
        if( !lifetime || who.mind().activity.identity_generation() != identity ) {
            return;
        }
        craft_item = workpiece;
        if( !workpiece ) {
            who.cancel_activity();
        } else if( ready ) {
            input_needed.clear();
        }
        return;
    }
    if( craft_item->item_counter < 10000000 ) {
        return;
    }
    const recipe &rec = ccb::domains::items::get_making( *(craft_item) );
    if( !practice_choice_made && rec.is_practice() && !is_long &&
        ccb::domains::items::get_making_batch_size( *(craft_item) ) == 1 ) {
        input_needed = "practice_continue";
        return;
    }
    next_recipe = rec.ident();
    next_batch = ccb::domains::items::get_making_batch_size( *(craft_item) );
    next_location = craft_item.where_recursive() == item_location::type::character ?
                    std::nullopt : std::make_optional( craft_item.pos_abs() );
    const safe_reference<Creature> lifetime = who.get_safe_reference();
    const std::uint64_t identity = who.mind().activity.identity_generation();
    // Completion callbacks can replace the activity. Do not give them a
    // reference to storage owned by this actor, which they may destroy.
    item_location workpiece = craft_item;
    const bool done = deliver_owned_craft( who, workpiece, liquids );
    if( !lifetime || who.mind().activity.identity_generation() != identity ) {
        return;
    }
    craft_item = workpiece;
    who.mind().activity.targets = workpiece ? std::vector<item_location> { workpiece } :
                           std::vector<item_location> {};
    if( done ) {
        if( is_long ) {
            input_needed = "repeat";
        } else {
            who.cancel_activity();
        }
    } else if( workpiece ) {
        owned_source = capture_item_source( who, workpiece );
        input_needed = "results";
    } else {
        who.cancel_activity();
    }
}

bool craft_activity_actor::check_if_craft_okay( item_location &craft_item, Character &crafter )
{
    item *craft = craft_item.get_item();
    if( !craft || square_dist( craft_item.pos_abs(), crafter.pos_abs() ) > 1 ) {
        crafter.add_msg_player_or_npc(
            _( "You no longer have the in progress craft in your possession.  "
               "You stop crafting.  Reactivate the in progress craft to continue crafting." ),
            _( "<npcname> no longer has the in progress craft in their possession.  "
               "<npcname> stops crafting." ) );
        return false;
    }
    if( !craft->is_craft() ) {
        debugmsg( "ACT_CRAFT target '%s' is not a craft.  Aborting ACT_CRAFT.", craft->tname() );
        return false;
    }
    if( server_owned ) {
        return prepare_owned_turn( crafter );
    }
    if( craft_has_pending_components( *craft ) && !unload_craft_components( crafter, craft_item ) ) {
        return false;
    }
    if( !cached_continuation_requirements ) {
        cached_continuation_requirements = ccb::domains::items::get_continue_reqs( *(craft) );
    }
    return ccb::domains::character::can_continue_craft( crafter, *craft, *cached_continuation_requirements );
}

void craft_activity_actor::start( player_activity &act, Character &crafter )
{
    if( view_only ) {
        act.moves_total = act.moves_left = 1;
        return;
    }
    if( !craft_available_to( crafter, craft_item ) || !check_if_craft_okay( craft_item, crafter ) ) {
        act.set_to_null();
        return;
    }
    if( server_owned ) {
        ccb::domains::items::set_crafter_id( *(craft_item),  owner_id );
        ccb::domains::items::get_craft_results( *(craft_item) ).owner_selects_destination = true;
    }
    activity_override = ccb::domains::items::get_making( *(craft_item.get_item()) ).exertion_level();
    cached_crafting_speed = 0;
    cached_workbench_multiplier = 0;
    use_cached_workbench_multiplier = false;
    act.targets.clear();
    act.targets.push_back( craft_item );
}

namespace
{

void migrate_legacy_craft_step_progress( item &craft, const recipe &rec, Character &crafter )
{
    if( !rec.has_steps() || ccb::domains::items::get_current_step( craft ) != 0 ||
        ccb::domains::items::get_step_progress( craft ) != 0.0 || craft.item_counter <= 0 ) {
        return;
    }
    const crafting_cost_context migration_ctx{
        ccb::domains::character::book_bonuses_nearby( crafter ), compute_tool_speeds( rec, crafter ) };
    const double migration_base = std::max( 1.0, static_cast<double>( rec.batch_time(
        crafter, ccb::domains::items::get_making_batch_size( craft ), 1.0f, 0, migration_ctx ) ) );
    double accumulated = craft.item_counter * migration_base / 10000000.0;
    for( size_t i = 0; i < rec.steps().size(); ++i ) {
        const double budget = rec.step_budget_moves(
            crafter, i, ccb::domains::items::get_making_batch_size( craft ), migration_ctx );
        if( accumulated < budget || i == rec.steps().size() - 1 ) {
            ccb::domains::items::set_current_step( craft, static_cast<int>( i ) );
            ccb::domains::items::set_step_progress( craft, accumulated );
            break;
        }
        accumulated -= budget;
    }
}

craft_activity_actor::mode derive_craft_mode( const item &craft, const recipe &rec )
{
    if( !rec.has_steps() ) {
        return craft_activity_actor::mode::active;
    }
    const int idx = ccb::domains::items::get_current_step( craft );
    const recipe_step &s = rec.steps()[idx];
    if( s.attention != step_attention::unattended ||
        ccb::domains::items::get_passive_started_at( craft ) == calendar::before_time_starts ) {
        return craft_activity_actor::mode::active;
    }
    const std::vector<attention_plan> &plans = ccb::domains::items::get_step_plans( craft );
    if( idx >= static_cast<int>( plans.size() ) ) {
        return craft_activity_actor::mode::waiting;
    }
    return plans[idx].choice == step_choice::do_wait
           ? craft_activity_actor::mode::waiting
           : craft_activity_actor::mode::active;
}

bool handle_unattended_craft_step(
    player_activity &act, Character &crafter, item_location &craft_item,
    item &craft, const recipe &rec, craft_activity_actor::mode &mode_out )
{
    if( !rec.has_steps() ) {
        return false;
    }
    const int idx = ccb::domains::items::get_current_step( craft );
    if( rec.steps()[idx].attention != step_attention::unattended ) {
        return false;
    }
    if( ccb::domains::items::is_awaiting_collection( craft ) ) {
        act.set_to_null();
        crafter.set_moves( 0 );
        return true;
    }
    const std::vector<attention_plan> &plans = ccb::domains::items::get_step_plans( craft );
    const attention_plan plan = idx < static_cast<int>( plans.size() ) ? plans[idx] : attention_plan{};

    const time_point now = calendar::now( crafter.world() );
    if( ccb::domains::items::get_passive_started_at( craft ) != calendar::before_time_starts &&
        ccb::domains::items::get_ready_at( craft ) != calendar::before_time_starts &&
        now >= ccb::domains::items::get_ready_at( craft ) ) {
        ccb::internal::crafting_split::craft_actualize_scheduled(
            crafter.world(), craft, item_wakeup_kind::ready_check, now, craft_item );
        return true;
    }

    if( ccb::domains::items::get_passive_started_at( craft ) == calendar::before_time_starts ) {
        if( !ccb::domains::character::craft_consume_character_resources( crafter, craft, 10000000 ) ) {
            craft.erase_var( "crafter" );
            crafter.cancel_activity();
            return true;
        }
        craft_stamp_passive_entry( craft, crafter, now, craft_item );
        mode_out = derive_craft_mode( craft, rec );
        if( ccb::domains::items::get_alarm_at( craft ) != calendar::before_time_starts &&
            now >= ccb::domains::items::get_alarm_at( craft ) ) {
            ccb::internal::crafting_split::craft_actualize_scheduled(
                crafter.world(), craft, item_wakeup_kind::alarm, now, craft_item );
        }
        if( ccb::domains::items::get_ready_at( craft ) != calendar::before_time_starts &&
            now >= ccb::domains::items::get_ready_at( craft ) ) {
            ccb::internal::crafting_split::craft_actualize_scheduled(
                crafter.world(), craft, item_wakeup_kind::ready_check, now, craft_item );
            return true;
        }
    }

    if( plan.choice == step_choice::do_wait ) {
        const time_point env_at = ccb::domains::items::get_env_check_at( craft );
        if( env_at != calendar::before_time_starts && now >= env_at ) {
            ccb::internal::crafting_split::craft_actualize_scheduled(
                crafter.world(), craft, item_wakeup_kind::env_check, now, craft_item );
        }
        crafter.set_moves( 0 );
        return true;
    }
    act.set_to_null();
    crafter.set_moves( 0 );
    return true;
}

bool commit_craft_turn_transaction(
    Character &crafter, item &craft, const recipe &rec,
    const crafting_cost_context &cost_ctx,
    const ccb::sim::items::CraftProgressDelta &progress )
{
    const int old_counter = craft.item_counter;
    const int old_moves = crafter.get_moves();
    const int old_step = rec.has_steps() ? ccb::domains::items::get_current_step( craft ) : 0;
    const double old_step_progress = rec.has_steps() ? ccb::domains::items::get_step_progress( craft ) : 0.0;

    ccb::sim::items::InventoryTransaction tx;
    tx.add_reservation(
    { "craft_turn_progress", craft.uid().get_value(), 1 },
    [&]() {
        craft.item_counter = progress.next_counter;
        crafter.set_moves( 0 );
        return true;
    },
    [&]() {
        if( rec.has_steps() ) {
            ccb::domains::items::set_current_step( craft, old_step );
            ccb::domains::items::set_step_progress( craft, old_step_progress );
        }
        craft.item_counter = old_counter;
        crafter.set_moves( old_moves );
        craft.erase_var( "crafter" );
        crafter.cancel_activity();
    } );

    tx.add_commit_step( "advance_steps_and_verify_tools", [&]() {
        if( rec.has_steps() ) {
            ccb::domains::items::mod_step_progress( craft, progress.delta_moves );
            const int last_step_idx = static_cast<int>( rec.steps().size() ) - 1;
            while( ccb::domains::items::get_current_step( craft ) < last_step_idx ) {
                const double budget = rec.step_budget_moves(
                                          crafter, ccb::domains::items::get_current_step( craft ),
                                          ccb::domains::items::get_making_batch_size( craft ), cost_ctx );
                if( ccb::domains::items::get_step_progress( craft ) < budget ) {
                    break;
                }
                if( !ccb::domains::character::verify_step_tools(
                        crafter, craft, ccb::domains::items::get_current_step( craft ),
                        crafter.pos_bub(), pickup_range, /*pin_to_map=*/false ) ) {
                    return false;
                }
                ccb::domains::items::set_step_progress(
                    craft, ccb::domains::items::get_step_progress( craft ) - budget );
                ccb::domains::items::set_current_step(
                    craft, ccb::domains::items::get_current_step( craft ) + 1 );
            }
        }
        if( craft.item_counter >= 10000000 ) {
            const int closing_step = rec.has_steps() ? static_cast<int>( rec.steps().size() ) - 1 : 0;
            if( !ccb::domains::character::verify_step_tools(
                    crafter, craft, closing_step, crafter.pos_bub(), pickup_range, false ) ) {
                return false;
            }
        }
        return true;
    }, [&]() {
        if( rec.has_steps() ) {
            ccb::domains::items::set_current_step( craft, old_step );
            ccb::domains::items::set_step_progress( craft, old_step_progress );
        }
    } );

    tx.add_commit_step( "precheck_character_resources", [&]() {
        return ccb::domains::character::craft_consume_character_resources( crafter, craft, craft.item_counter, false );
    }, nullptr );
    tx.add_commit_step( "consume_step_tools", [&]() {
        return ccb::domains::character::craft_consume_step_tools( crafter, craft, &cost_ctx );
    }, nullptr );
    tx.add_commit_step( "debit_character_resources", [&]() {
        return ccb::domains::character::craft_consume_character_resources( crafter, craft, craft.item_counter );
    }, nullptr );
    return tx.commit().ok;
}

// Returns true when craft_activity_actor::do_turn should return immediately.
bool handle_practice_stop_choice( Character &crafter, bool &pending_flag )
{
    if( crafter.world() == nullptr || &crafter != crafter.world()->primary_character() ) {
        pending_flag = false;
        crafter.cancel_activity();
        return true;
    }
    const std::optional<ccb::protocol::ChoiceAnswer> ans =
        ccb::sim::ChoiceSession::consume_active( crafter.world(),
            ccb::protocol::ChoiceSpec::confirm(
                "activity::stop_practicing", _( "Your proficiency has increased.  Stop practicing?" ) ) );
    ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( crafter.world() );
    if( !ans && session != nullptr && session->has_pending_choice() ) {
        pending_flag = true;
        return true;
    }
    pending_flag = false;
    if( ans && ans->confirmed && !ans->cancelled ) {
        crafter.cancel_activity();
        return true;
    }
    return false;
}

void complete_local_craft_turn(
    Character &crafter, item_location &craft_item, item &craft, const recipe &rec,
    const std::optional<tripoint_bub_ms> &location, bool &is_long,
    bool &pending_keep_practicing_query )
{
    if( rec.is_practice() && !is_long && ccb::domains::items::get_making_batch_size( craft ) == 1 &&
        crafter.world() != nullptr && &crafter == crafter.world()->primary_character() ) {
        const auto ans = ccb::sim::ChoiceSession::consume_active(
            crafter.world(), ccb::protocol::ChoiceSpec::confirm(
                "activity::keep_practicing", _( "Keep practicing until proficiency increases?" ) ) );
        ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( crafter.world() );
        if( !ans && session != nullptr && session->has_pending_choice() ) {
            pending_keep_practicing_query = true;
            return;
        }
        pending_keep_practicing_query = false;
        if( ans && ans->confirmed && !ans->cancelled ) {
            is_long = true;
            *( crafter.inventory_state().last_craft ) = craft_command(
                &ccb::domains::items::get_making( craft ), 1, is_long, &crafter, location );
        }
    }
    pending_keep_practicing_query = false;
    item craft_copy = craft;
    craft_item.remove_item();
    const bool will_continue = is_long;
    crafter.cancel_activity();
    ccb::domains::character::complete_craft( crafter, craft_copy, location );
    if( will_continue && ccb::domains::character::making_would_work(
            crafter, crafter.inventory_state().lastrecipe,
            ccb::domains::items::get_making_batch_size( craft_copy ) ) ) {
        crafter.inventory_state().last_craft->execute( location );
    }
}

std::optional<tripoint_bub_ms> resolve_craft_location( const item_location &craft_item, const map &here )
{
    return craft_item.where() == item_location::type::character
           ? std::optional<tripoint_bub_ms>() : std::optional<tripoint_bub_ms>( craft_item.pos_bub( here ) );
}

float update_craft_timing_cache(
    Character &crafter, const item &craft, const recipe &rec,
    const std::optional<tripoint_bub_ms> &location,
    bool &use_cached_workbench_multiplier, float &cached_workbench_multiplier,
    bool &cost_ctx_ready, crafting_cost_context &cached_cost_ctx,
    float &cached_crafting_speed, int &cached_assistants,
    double &cached_base_total_moves, double &cached_cur_total_moves )
{
    if( !use_cached_workbench_multiplier ) {
        cached_workbench_multiplier = ccb::domains::character::workbench_crafting_speed_multiplier(
                                          crafter, craft, location );
        use_cached_workbench_multiplier = true;
    }
    const float crafting_speed = ccb::domains::character::crafting_speed_multiplier(
                                     crafter, craft, location,
                                     use_cached_workbench_multiplier, cached_workbench_multiplier );
    if( crafting_speed <= 0.0f ) {
        return crafting_speed;
    }
    const int assistants = ccb::domains::character::available_assistant_count( crafter, rec );
    if( !cost_ctx_ready ) {
        cached_cost_ctx = { ccb::domains::character::book_bonuses_nearby( crafter ),
                            compute_tool_speeds( rec, crafter ) };
        cost_ctx_ready = true;
    }
    if( cached_crafting_speed != crafting_speed || cached_assistants != assistants ) {
        cached_crafting_speed = crafting_speed;
        cached_assistants = assistants;
        const int batch_sz = ccb::domains::items::get_making_batch_size( craft );
        cached_base_total_moves = std::max<int64_t>(
            1, rec.batch_time( crafter, batch_sz, 1.0f, 0, cached_cost_ctx ) );
        cached_cur_total_moves = std::max<int64_t>(
            1, rec.batch_time( crafter, batch_sz, crafting_speed, assistants, cached_cost_ctx ) );
    }
    return crafting_speed;
}
} // namespace

void craft_activity_actor::do_turn( player_activity &act, Character &crafter )
{
    if( view_only ) {
        if( crafter.world() != nullptr && crafter.world()->mp_hooks() != nullptr ) {
            crafter.world()->mp_hooks()->client_step_inventory_activity( *crafter.world() );
        }
        return;
    }
    if( server_owned ) {
        if( !prepare_owned_turn( crafter ) ) {
            crafter.cancel_activity();
            return;
        }
        if( !input_needed.empty() ) {
            return;
        }
        if( craft_item->item_counter >= 10000000 ) {
            deliver_owned_results( crafter );
            return;
        }
    }
    map &here = target_map( crafter );
    if( !check_if_craft_okay( craft_item, crafter ) ) {
        act.set_to_null();
        return;
    }

    if( pending_practice_stop_query_ ) {
        if( !handle_practice_stop_choice( crafter, pending_practice_stop_query_ ) ) {
            check_failure( crafter );
        }
        return;
    }

    item &craft = *craft_item.get_item();
    const std::optional<tripoint_bub_ms> location = resolve_craft_location( craft_item, here );
    const recipe &rec = ccb::domains::items::get_making( craft );
    if( pending_keep_practicing_query_ ) {
        complete_local_craft_turn( crafter, craft_item, craft, rec, location, is_long,
                                   pending_keep_practicing_query_ );
        return;
    }

    migrate_legacy_craft_step_progress( craft, rec, crafter );
    mode_ = derive_craft_mode( craft, rec );
    if( handle_unattended_craft_step( act, crafter, craft_item, craft, rec, mode_ ) ) {
        return;
    }

    const float crafting_speed = update_craft_timing_cache(
        crafter, craft, rec, location, use_cached_workbench_multiplier,
        cached_workbench_multiplier, cost_ctx_ready, cached_cost_ctx,
        cached_crafting_speed, cached_assistants, cached_base_total_moves,
        cached_cur_total_moves );
    if( crafting_speed <= 0.0f ) {
        craft.erase_var( "crafter" );
        crafter.cancel_activity();
        return;
    }

    const int spent_moves = crafter.get_moves() *
        ccb::domains::character::exertion_adjusted_move_multiplier( crafter, exertion_level() );
    const double total_practice_ticks = rec.time_to_craft_moves(
        crafter, {}, recipe_time_flag::ignore_proficiencies ) / 100.0;
    const ccb::sim::items::CraftProgressDelta progress = ccb::sim::items::compute_craft_turn_progress(
        craft.item_counter, spent_moves, cached_base_total_moves, cached_cur_total_moves,
        total_practice_ticks );

    if( !commit_craft_turn_transaction( crafter, craft, rec, cached_cost_ctx, progress ) ) {
        return;
    }

    bool level_up = false;
    if( progress.practice_ticks > 0 ) {
        level_up |= ccb::domains::character::craft_skill_gain( crafter, craft, progress.practice_ticks );
    }
    if( progress.five_percent_steps > 0 ) {
        const time_duration pct_time = time_duration::from_seconds( cached_base_total_moves / 2000 );
        level_up |= ccb::domains::character::craft_proficiency_gain(
                        crafter, craft, pct_time * progress.five_percent_steps );
        cached_crafting_speed = 0;
        use_cached_workbench_multiplier = false;
    }

    if( progress.reached_completion ) {
        if( server_owned ) {
            deliver_owned_results( crafter );
            return;
        }
        complete_local_craft_turn( crafter, craft_item, craft, rec, location, is_long,
                                   pending_keep_practicing_query_ );
        return;
    }

    if( level_up && rec.is_practice() ) {
        if( server_owned ) {
            input_needed = "practice_stop";
            return;
        }
        if( handle_practice_stop_choice( crafter, pending_practice_stop_query_ ) ) {
            return;
        }
    }
    check_failure( crafter );
}

void craft_activity_actor::check_failure( Character &crafter )
{
    item_location target = craft_item;
    if( !target || target->item_counter < ccb::domains::items::get_next_failure_point( *(target) ) ) {
        return;
    }
    cached_continuation_requirements.reset();
    const safe_reference<Creature> lifetime = crafter.get_safe_reference();
    // The local continuation prompt may cancel and destroy this actor.
    const bool destroy = ccb::domains::items::handle_craft_failure( *(target), crafter, !server_owned );
    if( lifetime && destroy && target ) {
        crafter.add_msg_player_or_npc( _( "There is nothing left of the %s to craft from." ),
                                       _( "There is nothing left of the %s <npcname> was crafting." ), target->tname() );
        target.remove_item();
        crafter.cancel_activity();
    }
}

void craft_activity_actor::finish( player_activity &act, Character & )
{
    if( !view_only && !server_owned ) {
        act.set_to_null();
    }
}

void craft_activity_actor::canceled( player_activity &, Character &who )
{
    if( view_only ) {
        if( who.world() != nullptr && who.world()->mp_hooks() != nullptr ) {
            who.world()->mp_hooks()->client_cancel_inventory_activity( *who.world() );
        }
        return;
    }
    item *craft = craft_item.get_item();
    if( !craft ) {
        return;
    }
    const recipe item_recipe = ccb::domains::items::get_making( *(craft) );
    if( ccb::domains::items::get_craft_results( *(craft) ).stage == craft_completion_stage::not_started &&
        item_recipe.result() == itype_id::NULL_ID() && item_recipe.result_eocs.empty() &&
        craft->components.empty() ) {
        craft_item.remove_item();
    }
}

std::string craft_activity_actor::get_progress_message( const player_activity &,
        const Character & ) const
{
    if( view_only ) {
        return view_progress;
    }
    if( !craft_item ) {
        return "";
    }
    const item *it = craft_item.get_item();
    const recipe &making = ccb::domains::items::get_making( *(it) );
    if( making.has_steps() ) {
        const int step_idx = std::clamp( ccb::domains::items::get_current_step( *(it) ), 0,
                                         static_cast<int>( making.steps().size() ) - 1 );
        return string_format( "%s - %s", it->tname(), making.steps()[step_idx].name.translated() );
    }
    return it->tname();
}

float craft_activity_actor::exertion_level() const
{
    if( craft_item ) {
        if( const item *it = craft_item.get_item() ) {
            const recipe &rec = ccb::domains::items::get_making( *(it) );
            if( rec.has_steps() ) {
                const int step = std::clamp( ccb::domains::items::get_current_step( *(it) ), 0,
                                             static_cast<int>( rec.steps().size() ) - 1 );
                return rec.steps()[step].exertion;
            }
        }
    }
    return activity_override;
}

void craft_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "craft_loc", craft_item );
    jsout.member( "long", is_long );
    jsout.member( "activity_override", activity_override );
    jsout.member( "server_owned", server_owned );
    jsout.member( "view_only", view_only );
    jsout.member( "owner_id", owner_id );
    jsout.member( "owned_source", owned_source );
    jsout.member( "input_needed", input_needed );
    jsout.member( "practice_choice_made", practice_choice_made );
    jsout.member( "resume_planning", resume_planning );
    jsout.member( "view_progress", view_progress );
    jsout.member( "next_recipe", next_recipe );
    jsout.member( "next_batch", next_batch );
    jsout.member( "next_location", next_location );
    if( mode_ == mode::waiting ) {
        jsout.member( "mode", "waiting" );
    }
    jsout.end_object();
}

std::unique_ptr<activity_actor> craft_activity_actor::deserialize( JsonValue &jsin )
{
    JsonObject data = jsin.get_object();
    craft_activity_actor actor = craft_activity_actor();
    data.read( "craft_loc", actor.craft_item );
    data.read( "long", actor.is_long );
    data.read( "activity_override", actor.activity_override );
    data.read( "server_owned", actor.server_owned );
    data.read( "view_only", actor.view_only );
    data.read( "owner_id", actor.owner_id );
    data.read( "owned_source", actor.owned_source );
    data.read( "input_needed", actor.input_needed );
    data.read( "practice_choice_made", actor.practice_choice_made );
    data.read( "resume_planning", actor.resume_planning );
    data.read( "view_progress", actor.view_progress );
    data.read( "next_recipe", actor.next_recipe );
    data.read( "next_batch", actor.next_batch );
    data.read( "next_location", actor.next_location );
    std::string mode_str;
    if( data.read( "mode", mode_str ) && mode_str == "waiting" ) {
        actor.mode_ = mode::waiting;
    }
    return actor.clone();
}

std::unique_ptr<activity_actor> multi_craft_activity_actor::deserialize( JsonValue &jsin )
{
    multi_craft_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

