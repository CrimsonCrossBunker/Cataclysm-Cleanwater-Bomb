#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/game/world_ops.h"
#include "sim/creatures/ai_planner.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_sleep( "sleep" );
static const bionic_id bio_soporific( "bio_soporific" );

npc::need_result npc::execute_go_to_sleep()
{
    // Actually asleep: goal accomplished.
    if( has_effect( effect_sleep ) ) {
        return need_result::satisfied;
    }

    // Lying down but not asleep yet. Return holding so same-category
    // preemption can interrupt if food/water becomes critical.
    // Note: in_sleep_state() includes effect_lying_down, so we must
    // check effect_sleep specifically above.
    if( has_effect( effect_lying_down ) ) {
        return need_result::holding;
    }

    const bool low_danger = ai_cache.danger <= NPC_DANGER_VERY_LOW;
    need_plan &plan = ai_cache.sleep_plan;
    std::set<tripoint_abs_ms> &failed = ai_cache.sleep_failed_targets;
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    map &here = rt->current_map();

    // Validate existing target. Own position is always valid;
    // other tiles must still be empty and reachable.
    if( plan.active() ) {
        const tripoint_bub_ms t = here.get_bub( plan.target );
        if( t != pos_bub() ) {
            const Character &leader = rt->player();
            const bool outside_team = is_player_ally() && attitude == NPCATT_FOLLOW &&
                                      !leader.body_state().in_vehicle &&
                                      ( t.z() != leader.posz() || rl_dist( t, leader.pos_bub() ) > 6 );
            if( outside_team || !is_valid_sleep_candidate( t ) ||
                !ccb::domains::game::is_empty( *rt, t ) ) {
                plan.clear();
            }
        }
    }

    // Acquire target from candidates.
    if( !plan.active() ) {
        const auto candidates = find_sleep_candidates();
        for( const need_candidate &c : candidates ) {
            if( failed.count( c.target ) == 0 ) {
                plan.goal = "go_to_sleep";
                plan.source_kind = c.source_kind;
                plan.target = c.target;
                plan.last_result = need_result::idle;
                plan.no_progress_turns = 0;
                break;
            }
        }
        if( !plan.active() ) {
            failed.clear();
        }
    }
    if( !plan.active() ) {
        plan.last_result = need_result::impossible;
        return need_result::impossible;
    }

    const tripoint_bub_ms target_bub = here.get_bub( plan.target );
    const Character &player_character = rt->player();

    if( !low_danger ) {
        plan.last_result = need_result::deferred;
        return need_result::deferred;
    }

    // At target: perform the sleep action.
    if( pos_bub() == target_bub ) {
        autonomous_announce( "sleep", _( "I need to rest here for a while." ) );
        move_pause();
        if( is_walking_with() ) {
            complain_about( "napping", 30_minutes,
                            chat_snippets().snip_warn_sleep.translated() );
        }
        activate_bionic_by_id( bio_soporific );
        if( !( world() != nullptr && world()->controls() != nullptr ?
               world()->controls()->controlled( *this ) : has_native_player_control() ) &&
            ccb::domains::character::can_sleep( *this ) ) {
            if( !player_character.in_sleep_state() ) {
                add_msg_if_player_sees( *this, _( "%s lies down to sleep." ),
                                        get_name() );
            }
            fall_asleep();
            plan.last_result = need_result::progressed;
            plan.no_progress_turns = 0;
            return need_result::progressed;
        } else {
            if( !player_character.in_sleep_state() ) {
                add_msg_if_player_sees( *this, _( "%s lies down to sleep." ),
                                        get_name() );
            }
            add_effect( effect_lying_down, 30_minutes, false, 1 );
            // holding, not progressed: allows preemption by urgent needs.
            plan.last_result = need_result::holding;
            return need_result::holding;
        }
    }

    // Not at target: move toward it.
    if( move_to_and_verify( target_bub, true ) ) {
        plan.last_result = need_result::progressed;
        plan.no_progress_turns = 0;
        return need_result::progressed;
    }

    // No progress this turn.
    plan.no_progress_turns++;
    if( plan.no_progress_turns >= 5 ) {
        failed.insert( plan.target );
        plan.clear();
        plan.last_result = need_result::impossible;
        return need_result::impossible;
    }
    plan.last_result = need_result::blocked;
    return need_result::blocked;
}

static std::optional<npc::need_result> execute_eat_plan_step( npc &who, map &here,
        const bool low_danger, const npc::consume_filter cf, npc::need_plan &plan,
        std::set<tripoint_abs_ms> &failed, const tripoint_bub_ms &target_bub )
{
    using need_source = npc_short_term_cache::need_source;
    if( plan.source_kind == need_source::ground_item ) {
        if( square_dist( who.pos_bub(), target_bub ) <= 1 ) {
            for( npc::scored_item &c : who.find_nearby_food( cf ) ) {
                if( here.get_abs( c.loc.pos_bub( here ) ) == plan.target &&
                    who.consume_food_at( c.loc ) ) {
                    plan.clear();
                    failed.clear();
                    return npc::need_result::satisfied;
                }
            }
        } else if( low_danger && who.move_to_and_verify( target_bub, true ) ) {
            plan.last_result = npc::need_result::progressed;
            plan.no_progress_turns = 0;
            return npc::need_result::progressed;
        }
    } else if( plan.source_kind == need_source::harvestable ) {
        if( square_dist( who.pos_bub(), target_bub ) <= 1 ) {
            ccb::domains::maps::examine( here, who, target_bub );
            if( who.mind().activity ) {
                plan.last_result = npc::need_result::progressed;
                plan.no_progress_turns = 0;
                return npc::need_result::progressed;
            }
        } else if( low_danger && who.move_to_and_verify( target_bub, true ) ) {
            plan.last_result = npc::need_result::progressed;
            plan.no_progress_turns = 0;
            return npc::need_result::progressed;
        }
    }
    return std::nullopt;
}

npc::need_result npc::execute_eat_food()
{
    // Mirror the legacy danger gate: non-adjacent food seeking is
    // only safe at low danger (same threshold as address_needs).
    const bool low_danger = ai_cache.danger <= NPC_DANGER_VERY_LOW;
    const consume_filter cf = consume_filter::food_only;

    need_plan &plan = ai_cache.food_plan;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    std::set<tripoint_abs_ms> &failed = ai_cache.food_failed_targets;

    // 1. Try camp food (calories only, skip the water path),
    //    inventory food, then adjacent ground food.
    if( consume_food_from_camp( cf ) ) {
        plan.clear();
        failed.clear();
        return need_result::satisfied;
    }
    if( consume_food( cf ) ) {
        plan.clear();
        failed.clear();
        return need_result::satisfied;
    }
    {
        for( scored_item &c : find_nearby_food( cf ) ) {
            if( square_dist( pos_bub(), c.loc.pos_bub( here ) ) <= 1 ) {
                if( consume_food_at( c.loc ) ) {
                    plan.clear();
                    failed.clear();
                    return need_result::satisfied;
                }
            }
        }
    }

    using need_source = npc_short_term_cache::need_source;

    const auto candidates = find_food_candidates();

    // 2. Validate existing target against the candidate scan.
    if( plan.active() ) {
        bool still_valid = false;
        for( const need_candidate &c : candidates ) {
            if( c.target == plan.target && c.source_kind == plan.source_kind ) {
                still_valid = true;
                break;
            }
        }
        if( !still_valid ) {
            plan.clear();
        }
    }

    // 3. Acquire target from scored candidates, skipping any that
    //    previously hit the no-progress timeout.  Camp sources are
    //    immediate-only (handled in step 1) and must not become sticky
    //    plan targets -- they have no stable spatial identity.
    if( !plan.active() && !candidates.empty() ) {
        for( const need_candidate &c : candidates ) {
            if( c.source_kind == need_source::camp_food ||
                c.source_kind == need_source::camp_water ) {
                continue;
            }
            if( failed.count( c.target ) == 0 ) {
                plan.goal = "eat_food";
                plan.source_kind = c.source_kind;
                plan.target = c.target;
                plan.last_result = need_result::idle;
                plan.no_progress_turns = 0;
                break;
            }
        }
        if( !plan.active() ) {
            // All candidates exhausted this generation. Clear the
            // blacklist so the next attempt retries everything fresh.
            failed.clear();
        }
    }
    if( !plan.active() ) {
        plan.clear();
        plan.last_result = need_result::impossible;
        return need_result::impossible;
    }

    // 4. Execute based on source kind.
    const tripoint_bub_ms target_bub = here.get_bub( plan.target );

    if( const std::optional<need_result> step_result = execute_eat_plan_step(
                *this, here, low_danger, cf, plan, failed, target_bub ) ) {
        return *step_result;
    }

    // 5. No progress this turn.
    // If the target is distant and danger blocked movement, that's a policy
    // deferral, not an executor failure. Don't count toward no_progress_turns.
    if( !low_danger && square_dist( pos_bub(), target_bub ) > 1 ) {
        plan.last_result = need_result::deferred;
        return need_result::deferred;
    }
    plan.no_progress_turns++;
    if( plan.no_progress_turns >= 5 ) {
        failed.insert( plan.target );
        plan.clear();
        plan.last_result = need_result::impossible;
        return need_result::impossible;
    }
    plan.last_result = need_result::blocked;
    return need_result::blocked;
}

static std::optional<npc::need_result> execute_drink_plan_step( npc &who, map &here,
        const bool low_danger, const npc::consume_filter cf, npc::need_plan &plan,
        std::set<tripoint_abs_ms> &failed )
{
    using need_source = npc_short_term_cache::need_source;
    const tripoint_bub_ms target_bub = here.get_bub( plan.target );
    if( plan.source_kind == need_source::ground_item ) {
        if( square_dist( who.pos_bub(), target_bub ) <= 1 ) {
            for( npc::scored_item &c : who.find_nearby_food( cf ) ) {
                if( here.get_abs( c.loc.pos_bub( here ) ) == plan.target && who.consume_food_at( c.loc ) ) {
                    plan.clear();
                    failed.clear();
                    return npc::need_result::satisfied;
                }
            }
        } else if( low_danger && who.move_to_and_verify( target_bub, true ) ) {
            plan.last_result = npc::need_result::progressed;
            plan.no_progress_turns = 0;
            return npc::need_result::progressed;
        }
    } else if( plan.source_kind == need_source::water_terrain ) {
        if( square_dist( who.pos_bub(), target_bub ) <= 1 ) {
            if( who.drink_from_water_source( target_bub ) ) {
                plan.clear();
                failed.clear();
                return npc::need_result::satisfied;
            }
        } else if( low_danger && who.move_to_and_verify( target_bub, true ) ) {
            plan.last_result = npc::need_result::progressed;
            plan.no_progress_turns = 0;
            return npc::need_result::progressed;
        }
    } else if( plan.source_kind == need_source::harvestable ) {
        if( square_dist( who.pos_bub(), target_bub ) <= 1 ) {
            ccb::domains::maps::examine( here, who, target_bub );
            if( who.mind().activity ) {
                plan.last_result = npc::need_result::progressed;
                plan.no_progress_turns = 0;
                return npc::need_result::progressed;
            }
        } else if( low_danger && who.move_to_and_verify( target_bub, true ) ) {
            plan.last_result = npc::need_result::progressed;
            plan.no_progress_turns = 0;
            return npc::need_result::progressed;
        }
    }
    return std::nullopt;
}

npc::need_result npc::execute_drink_water()
{
    const bool low_danger = ai_cache.danger <= NPC_DANGER_VERY_LOW;
    const consume_filter cf = consume_filter::drink_only;
    need_plan &plan = ai_cache.water_plan;
    std::set<tripoint_abs_ms> &failed = ai_cache.water_failed_targets;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    if( consume_food_from_camp( cf ) || consume_food( cf ) ) {
        plan.clear();
        failed.clear();
        return need_result::satisfied;
    }
    for( scored_item &c : find_nearby_food( cf ) ) {
        if( square_dist( pos_bub(), c.loc.pos_bub( here ) ) <= 1 && consume_food_at( c.loc ) ) {
            plan.clear();
            failed.clear();
            return need_result::satisfied;
        }
    }
    for( scored_water_source &ws : find_nearby_water_sources() ) {
        if( square_dist( pos_bub(), ws.pos ) <= 1 && drink_from_water_source( ws.pos ) ) {
            plan.clear();
            failed.clear();
            return need_result::satisfied;
        }
    }

    using need_source = npc_short_term_cache::need_source;
    const auto candidates = find_water_candidates();
    if( plan.active() ) {
        const bool still_valid = std::any_of( candidates.begin(), candidates.end(),
        [&plan]( const need_candidate & c ) {
            return c.target == plan.target && c.source_kind == plan.source_kind;
        } );
        if( !still_valid ) {
            plan.clear();
        }
    }
    if( !plan.active() && !candidates.empty() ) {
        for( const need_candidate &c : candidates ) {
            if( c.source_kind == need_source::camp_food ||
                c.source_kind == need_source::camp_water ) {
                continue;
            }
            if( failed.count( c.target ) == 0 ) {
                plan.goal = "drink_water";
                plan.source_kind = c.source_kind;
                plan.target = c.target;
                plan.last_result = need_result::idle;
                plan.no_progress_turns = 0;
                break;
            }
        }
        if( !plan.active() ) {
            failed.clear();
        }
    }
    if( !plan.active() ) {
        plan.clear();
        plan.last_result = need_result::impossible;
        return need_result::impossible;
    }

    if( const std::optional<need_result> res =
            execute_drink_plan_step( *this, here, low_danger, cf, plan, failed ) ) {
        return *res;
    }
    const tripoint_bub_ms target_bub = here.get_bub( plan.target );
    switch( ccb::sim::creatures::evaluate_need_no_progress(
                low_danger, square_dist( pos_bub(), target_bub ), plan.no_progress_turns ) ) {
        case ccb::sim::creatures::NeedTimeoutOutcome::deferred:
            plan.last_result = need_result::deferred;
            return need_result::deferred;
        case ccb::sim::creatures::NeedTimeoutOutcome::impossible:
            failed.insert( plan.target );
            plan.clear();
            plan.last_result = need_result::impossible;
            return need_result::impossible;
        case ccb::sim::creatures::NeedTimeoutOutcome::blocked:
            plan.last_result = need_result::blocked;
            return need_result::blocked;
    }
    plan.last_result = need_result::blocked;
    return need_result::blocked;
}
