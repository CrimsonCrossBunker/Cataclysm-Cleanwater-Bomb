#include "activity_actor.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "activity_actor_definitions.h"
#include "calendar.h"
#include "sim/world/choice_session.h"
#include "craft_command.h"
#include "crafting.h"
#include "debug.h"
#include "flexbuffer_json.h"
#include "json.h"
#include "messages.h"
#include "mp_inventory_activity.h"
#include "output.h"
#include "overmapbuffer.h"
#include "player_activity.h"
#include "recipe.h"
#include "translations.h"
#include "units.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/items/item_crafting_ops.h"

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
        resolve_item_source( who, get_map(), owned_source ) != craft_item ||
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

    // item_location::get_item() will return nullptr if the item is lost
    if( !craft || square_dist( craft_item.pos_abs(), crafter.pos_abs() ) > 1 ) {
        crafter.add_msg_player_or_npc(
            _( "You no longer have the in progress craft in your possession.  "
               "You stop crafting.  "
               "Reactivate the in progress craft to continue crafting." ),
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
    return ccb::domains::character::can_continue_craft( crafter,  *craft, *cached_continuation_requirements );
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

void craft_activity_actor::do_turn( player_activity &act, Character &crafter )
{
    if( view_only ) {
        cata_mp::client_step_inventory_activity();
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
    map &here = get_map();

    if( !check_if_craft_okay( craft_item, crafter ) ) {
        act.set_to_null();
        return;
    }

    // We already checked if this is nullptr above
    item &craft = *craft_item.get_item();

    const std::optional<tripoint_bub_ms> location = craft_item.where() == item_location::type::character
        ? std::optional<tripoint_bub_ms>() : std::optional<tripoint_bub_ms>( craft_item.pos_bub( here ) );
    const recipe &rec = ccb::domains::items::get_making( craft );

    // Legacy migration: older saves have step recipes with item_counter but no
    // current_step/step_progress. Derive step state once, before any work or
    // exertion computation. Guard ensures this runs at most once.
    if( rec.has_steps() && ccb::domains::items::get_current_step( craft ) == 0 &&
        ccb::domains::items::get_step_progress( craft ) == 0.0 && craft.item_counter > 0 ) {
        // Need base_total_moves for conversion; compute it fresh here.
        const crafting_cost_context migration_ctx{ ccb::domains::character::book_bonuses_nearby( crafter ),
                compute_tool_speeds( rec, crafter ) };
        const double migration_base = std::max( 1.0,
                                                static_cast<double>( rec.batch_time( crafter, ccb::domains::items::get_making_batch_size( craft ), 1.0f, 0,
                                                    migration_ctx ) ) );
        double accumulated = craft.item_counter * migration_base / 10000000.0;
        for( size_t i = 0; i < rec.steps().size(); ++i ) {
            double budget = rec.step_budget_moves( crafter, i,
                                                   ccb::domains::items::get_making_batch_size( craft ), migration_ctx );
            if( accumulated < budget || i == rec.steps().size() - 1 ) {
                ccb::domains::items::set_current_step( craft,  static_cast<int>( i ) );
                ccb::domains::items::set_step_progress( craft,  accumulated );
                break;
            }
            accumulated -= budget;
        }
    }

    // Mode is derived from craft state every turn so wakeup handlers that
    // advance current_step do not need to reach into the live actor.
    auto derive_mode = [&]() -> mode {
        if( !rec.has_steps() )
    {
        return mode::active;
    }
    const recipe_step &s = rec.steps()[ccb::domains::items::get_current_step( craft )];
    if( s.attention != step_attention::unattended )
    {
        return mode::active;
    }
    if( ccb::domains::items::get_passive_started_at( craft ) == calendar::before_time_starts )
    {
        return mode::active;
    }
    const std::vector<attention_plan> &plans = ccb::domains::items::get_step_plans( craft );
    const int idx = ccb::domains::items::get_current_step( craft );
    if( idx >= static_cast<int>( plans.size() ) )
        {
            return mode::waiting;
        }
        return plans[idx].choice == step_choice::do_wait ? mode::waiting : mode::active;
    };
    mode_ = derive_mode();

    if( rec.has_steps() ) {
        const recipe_step &cur_step = rec.steps()[ccb::domains::items::get_current_step( craft )];
        if( cur_step.attention == step_attention::unattended ) {
            // Parked awaiting collection: stop the actor instead of re-stamping a
            // fresh passive entry.  The player collects via an explicit activate.
            if( ccb::domains::items::is_awaiting_collection( craft ) ) {
                act.set_to_null();
                crafter.set_moves( 0 );
                return;
            }
            const std::vector<attention_plan> &plans = ccb::domains::items::get_step_plans( craft );
            const int idx = ccb::domains::items::get_current_step( craft );
            const attention_plan plan = idx < static_cast<int>( plans.size() ) ? plans[idx] :
                                        attention_plan{};

            // Past-due wakeup (off-bubble drop or same-turn race): advance inline.
            if( ccb::domains::items::get_passive_started_at( craft ) != calendar::before_time_starts &&
                ccb::domains::items::get_ready_at( craft ) != calendar::before_time_starts &&
                calendar::turn >= ccb::domains::items::get_ready_at( craft ) ) {
                craft_actualize_scheduled( craft, item_wakeup_kind::ready_check,
                                           calendar::turn, craft_item );
                return;
            }

            if( ccb::domains::items::get_passive_started_at( craft ) == calendar::before_time_starts ) {
                // Unattended steps cannot draw resources from the crafter over time, so consume
                // the remaining character resource cost before the passive work begins.
                if( !ccb::domains::character::craft_consume_character_resources( crafter,  craft, 10000000 ) ) {
                    craft.erase_var( "crafter" );
                    crafter.cancel_activity();
                    return;
                }

                craft_stamp_passive_entry( craft, crafter, calendar::turn, craft_item );
                mode_ = derive_mode();
                // Back-dated entry can leave alarm and/or ready already due.
                // Alarm runs first; the alarm handler elides itself if ready
                // also fires same turn.
                if( ccb::domains::items::get_alarm_at( craft ) != calendar::before_time_starts &&
                    calendar::turn >= ccb::domains::items::get_alarm_at( craft ) ) {
                    craft_actualize_scheduled( craft, item_wakeup_kind::alarm,
                                               calendar::turn, craft_item );
                }
                if( ccb::domains::items::get_ready_at( craft ) != calendar::before_time_starts &&
                    calendar::turn >= ccb::domains::items::get_ready_at( craft ) ) {
                    craft_actualize_scheduled( craft, item_wakeup_kind::ready_check,
                                               calendar::turn, craft_item );
                    return;
                }
            }

            if( plan.choice == step_choice::do_wait ) {
                // Env check fast-path, throttled to the env_check_at cursor.
                // craft_check_env_step re-arms the cursor to now+1min after each
                // check, so honoring it here keeps the per-minute cadence instead
                // of rebuilding the (expensive) nearby inventory every single turn
                // -- the latter caused severe stutter while waiting on a craft.
                // do_something / set_timer rely on the periodic env_check wakeup
                // for the same cadence since no actor runs for those modes.
                const time_point env_at = ccb::domains::items::get_env_check_at( craft );
                if( env_at != calendar::before_time_starts && calendar::turn >= env_at ) {
                    craft_actualize_scheduled( craft, item_wakeup_kind::env_check,
                                               calendar::turn, craft_item );
                }
                crafter.set_moves( 0 );
                return;
            }
            // do_something / set_timer: end activity without backlog.
            act.set_to_null();
            crafter.set_moves( 0 );
            return;
        }
    }

    if( !use_cached_workbench_multiplier ) {
        cached_workbench_multiplier = ccb::domains::character::workbench_crafting_speed_multiplier( crafter,  craft, location );
        use_cached_workbench_multiplier = true;
    }
    const float crafting_speed = ccb::domains::character::crafting_speed_multiplier( crafter,  craft, location,
        use_cached_workbench_multiplier,
        cached_workbench_multiplier );
    const int assistants = ccb::domains::character::available_assistant_count( crafter,  ccb::domains::items::get_making( craft ) );

    if( crafting_speed <= 0.0f ) {
        craft.erase_var( "crafter" );
        crafter.cancel_activity();
        return;
    }

    // Book bonuses and tool speeds come from the nearby inventory, not the
    // crafter's proficiency, so they survive the per-5% proficiency invalidation.
    // batch_time still applies the live proficiency malus on top of this context,
    // so the move totals stay current without rebuilding it each step.
    if( !cost_ctx_ready ) {
        cached_cost_ctx = { ccb::domains::character::book_bonuses_nearby( crafter ), compute_tool_speeds( rec, crafter ) };
        cost_ctx_ready = true;
    }

    if( cached_crafting_speed != crafting_speed || cached_assistants != assistants ) {
        cached_crafting_speed = crafting_speed;
        cached_assistants = assistants;
        // Base moves for batch size with no speed modifier or assistants
        // Must ensure >= 1 so we don't divide by 0;
        cached_base_total_moves = std::max( static_cast<int64_t>( 1 ),
                                            rec.batch_time( crafter, ccb::domains::items::get_making_batch_size( craft ), 1.0f, 0,
                                                cached_cost_ctx ) );
        // Current expected total moves, includes crafting speed modifiers and assistants
        cached_cur_total_moves = std::max( static_cast<int64_t>( 1 ),
                                           rec.batch_time( crafter, ccb::domains::items::get_making_batch_size( craft ), crafting_speed,
                                               assistants, cached_cost_ctx ) );
    }
    const double base_total_moves = cached_base_total_moves;
    const double cur_total_moves = cached_cur_total_moves;

    // item_counter represents the percent progress relative to the base batch time
    // stored precise to 5 decimal places ( e.g. 67.32 percent would be stored as 6732000 )
    const int old_counter = craft.item_counter;
    const int old_moves = crafter.get_moves();

    // Delta progress in moves adjusted for current crafting speed /
    //crafter.exertion_adjusted_move_multiplier( exertion_level() )
    int spent_moves = crafter.get_moves() * ccb::domains::character::exertion_adjusted_move_multiplier( crafter, 
                          exertion_level() );
    const double delta_progress = spent_moves * base_total_moves / cur_total_moves;
    // Current progress in moves
    const double current_progress = craft.item_counter * base_total_moves / 10000000.0 +
                                    delta_progress;
    // Current progress as a percent of base_total_moves to 2 decimal places
    craft.item_counter = std::round( current_progress / base_total_moves * 10000000.0 );
    crafter.set_moves( 0 );

    // This is to ensure we don't over count skill steps
    craft.item_counter = std::min( craft.item_counter, 10000000 );

    // Step transitions: accumulate work and advance through step boundaries.
    // Each closing step gets a final non-charged tool sweep before its index
    // is incremented; a missing tool rewinds the whole turn.
    int old_step = 0;
    double old_step_progress = 0.0;
    const auto rewind_turn = [&]() {
        if( rec.has_steps() ) {
            ccb::domains::items::set_current_step( craft,  old_step );
            ccb::domains::items::set_step_progress( craft,  old_step_progress );
        }
        craft.item_counter = old_counter;
        crafter.set_moves( old_moves );
        craft.erase_var( "crafter" );
        crafter.cancel_activity();
    };
    if( rec.has_steps() ) {
        old_step = ccb::domains::items::get_current_step( craft );
        old_step_progress = ccb::domains::items::get_step_progress( craft );
        ccb::domains::items::mod_step_progress( craft,  delta_progress );
        const int last_step_idx = static_cast<int>( rec.steps().size() ) - 1;
        while( ccb::domains::items::get_current_step( craft ) < last_step_idx ) {
            const double budget = rec.step_budget_moves( crafter,
                ccb::domains::items::get_current_step( craft ), ccb::domains::items::get_making_batch_size( craft ),
                cached_cost_ctx );
            if( ccb::domains::items::get_step_progress( craft ) < budget ) {
                break;
            }
            if( !ccb::domains::character::verify_step_tools( crafter,  craft, ccb::domains::items::get_current_step( craft ),
                                            crafter.pos_bub(), pickup_range, /*pin_to_map=*/false ) ) {
                rewind_turn();
                return;
            }
            ccb::domains::items::set_step_progress( craft,  ccb::domains::items::get_step_progress( craft ) - budget );
            ccb::domains::items::set_current_step( craft,  ccb::domains::items::get_current_step( craft ) + 1 );
        }
    }
    // Verify before debit so a rejected closure does not burn charges first.
    if( craft.item_counter >= 10000000 ) {
        const int closing_step = rec.has_steps()
                                 ? static_cast<int>( rec.steps().size() ) - 1 : 0;
        if( !ccb::domains::character::verify_step_tools( crafter,  craft, closing_step,
                                        crafter.pos_bub(), pickup_range, /*pin_to_map=*/false ) ) {
            rewind_turn();
            return;
        }
    }

    // Check `character_resources` before charging tools, then apply the validated debit.
    if( !ccb::domains::character::craft_consume_character_resources( crafter,  craft, craft.item_counter, false ) ) {
        rewind_turn();
        return;
    }

    // Charge shortfall rewinds the turn before any skill gain.
    if( !ccb::domains::character::craft_consume_step_tools( crafter,  craft, &cached_cost_ctx ) ) {
        rewind_turn();
        return;
    }

    if( !ccb::domains::character::craft_consume_character_resources( crafter,  craft, craft.item_counter ) ) {
        rewind_turn();
        return;
    }

    // This nominal craft time is also how many practice ticks to perform
    // spread out evenly across the actual duration.
    const double total_practice_ticks = rec.time_to_craft_moves( crafter, {},
        recipe_time_flag::ignore_proficiencies ) / 100.0;

    const int ticks_per_practice = 10000000.0 / total_practice_ticks;
    int num_practice_ticks = craft.item_counter / ticks_per_practice -
                             old_counter / ticks_per_practice;
    bool level_up = false;
    if( num_practice_ticks > 0 ) {
        level_up |= ccb::domains::character::craft_skill_gain( crafter,  craft, num_practice_ticks );
    }
    // Proficiencies and tools are gained/consumed after every 5% progress
    int five_percent_steps = craft.item_counter / 500000 - old_counter / 500000;
    if( five_percent_steps > 0 ) {
        // Divide by 100 for seconds, 20 for 5%
        const time_duration pct_time = time_duration::from_seconds( base_total_moves / 2000 );
        level_up |= ccb::domains::character::craft_proficiency_gain( crafter,  craft, pct_time * five_percent_steps );
        // Invalidate the crafting time cache because proficiencies may have changed
        cached_crafting_speed = 0;
        // Also reset the multiplier
        use_cached_workbench_multiplier = false;
    }


    // if item_counter has reached 100% or more
    if( craft.item_counter >= 10000000 ) {
        if( server_owned ) {
            deliver_owned_results( crafter );
            return;
        }
        if( rec.is_practice() && !is_long && ccb::domains::items::get_making_batch_size( craft ) == 1 ) {
            if( crafter.capabilities().requires_prompts ) {
                const std::string prompt_msg = _( "Keep practicing until proficiency increases?" );
                const std::optional<ccb::protocol::ChoiceAnswer> ans =
                    ccb::sim::ChoiceSession::consume_active(
                        ccb::protocol::ChoiceSpec::confirm(
                            "activity::keep_practicing", prompt_msg ) );
                if( !ans && ccb::sim::active_choice_session() != nullptr &&
                    ccb::sim::active_choice_session()->has_pending_choice() ) {
                    return;
                }
                if( ans && ans->confirmed && !ans->cancelled ) {
                    is_long = true;
                    *( crafter.inventory_state().last_craft ) = craft_command( &ccb::domains::items::get_making( craft ), 1, is_long, &crafter, location );
                }
            }
        }
        item craft_copy = craft;
        craft_item.remove_item();
        // We need to cache this before we cancel the activity else we risk Use After Free
        const bool will_continue = is_long;
        crafter.cancel_activity();
        ccb::domains::character::complete_craft( crafter,  craft_copy, location );
        if( will_continue ) {
            if( ccb::domains::character::making_would_work( crafter,  crafter.inventory_state().lastrecipe, ccb::domains::items::get_making_batch_size( craft_copy ) ) ) {
                crafter.inventory_state().last_craft->execute( location );
            }
        }
    } else {
        if( level_up && ccb::domains::items::get_making( craft ).is_practice() ) {
            if( server_owned ) {
                input_needed = "practice_stop";
                return;
            } else if( crafter.capabilities().requires_prompts ) {
                const std::string prompt_msg = _( "Your proficiency has increased.  Stop practicing?" );
                const std::optional<ccb::protocol::ChoiceAnswer> ans =
                    ccb::sim::ChoiceSession::consume_active(
                        ccb::protocol::ChoiceSpec::confirm(
                            "activity::stop_practicing", prompt_msg ) );
                if( ans && ans->confirmed && !ans->cancelled ) {
                    crafter.cancel_activity();
                    return;
                }
            } else if( !crafter.capabilities().requires_prompts ) {
                crafter.cancel_activity();
                return;
            }
        }

        check_failure( crafter );
    }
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
    const bool destroy = ccb::domains::items::handle_craft_failure( *(target),  crafter, !server_owned );
    if( lifetime && destroy && target ) {
        crafter.add_msg_player_or_npc( _( "There is nothing left of the %s to craft from." ),
                                       _( "There is nothing left of the %s <npcname> was crafting." ), target->tname() );
        target.remove_item();
        crafter.cancel_activity();
    }
}

void craft_activity_actor::finish( player_activity &act, Character & )
{
    if( view_only || server_owned ) {
        return;
    }
    act.set_to_null();
}

void craft_activity_actor::canceled( player_activity &/*act*/, Character &/*who*/ )
{
    if( view_only ) {
        cata_mp::client_cancel_inventory_activity();
        return;
    }
    item *craft = craft_item.get_item();
    // item_location::get_item() will return nullptr if the item is lost
    if( !craft ) {
        return;
    }
    const recipe item_recipe = ccb::domains::items::get_making( *(craft) );
    // recipe items with no components and results/result_eocs can be safely removed
    if( ccb::domains::items::get_craft_results( *(craft) ).stage == craft_completion_stage::not_started &&
        item_recipe.result() == itype_id::NULL_ID() && item_recipe.result_eocs.empty() &&
        craft->components.empty() ) {
        craft_item.remove_item();
    }
}

std::string craft_activity_actor::get_progress_message( const player_activity & ) const
{
    if( view_only ) {
        return view_progress;
    }
    if( !craft_item ) {
        //We have somehow lost the craft item.  This will be handled in do_turn in the check_if_craft_is_ok call.
        return "";
    }
    const item *it = craft_item.get_item();
    const recipe &making = ccb::domains::items::get_making( *(it) );
    if( making.has_steps() ) {
        int step_idx = ccb::domains::items::get_current_step( *(it) );
        step_idx = std::clamp( step_idx, 0,
                               static_cast<int>( making.steps().size() ) - 1 );
        const recipe_step &step = making.steps()[step_idx];
        return string_format( "%s - %s", it->tname(), step.name.translated() );
    }
    return it->tname();
}

float craft_activity_actor::exertion_level() const
{
    if( craft_item ) {
        const item *it = craft_item.get_item();
        if( it ) {
            const recipe &rec = ccb::domains::items::get_making( *(it) );
            if( rec.has_steps() ) {
                int step = ccb::domains::items::get_current_step( *(it) );
                step = std::clamp( step, 0,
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

