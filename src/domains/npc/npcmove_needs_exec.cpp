#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "sim/creatures/ai_planner.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const efftype_id effect_lying_down( "lying_down" );
static const activity_id ACT_FORAGE( "ACT_FORAGE" );
static const activity_id ACT_HARVEST( "ACT_HARVEST" );
static const activity_id ACT_START_FIRE( "ACT_START_FIRE" );
static const flag_id json_flag_FIRESTARTER( "FIRESTARTER" );

// Shared helper: is this item a usable firestarter for the NPC right now?
// Delegates core validation (charges, sunlight, underwater, qualities)
// to firestarter_actor::can_use(), then checks tinder availability in
// the same scope as npc_start_fire() (inventory + adjacent ground).
static bool is_usable_npc_firestarter( const npc &who, const item &it )
{
    if( !it.has_flag( json_flag_FIRESTARTER ) ) {
        return false;
    }
    const use_function *usef = it.type->get_use( "firestarter" );
    const iuse_actor *actor = usef ? usef->get_actor_ptr() : nullptr;
    if( !actor || !actor->is_firestarter() ) {
        return false;
    }
    // Delegate to real validation: ammo, sunlight, underwater, qualities.
    const ccb::sim::WorldRuntime *const rt = who.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( !actor->can_use( who, it, &here, who.pos_bub() ).success() ) {
        return false;
    }
    // Tinder: inventory + adjacent ground (same scope as npc_start_fire).
    if( it.has_flag( flag_REQUIRES_TINDER ) ) {
        bool has_tinder = who.has_item_with( []( const item & candidate ) {
            return candidate.has_flag( flag_TINDER );
        } );
        if( !has_tinder ) {
            for( const tripoint_bub_ms &adj : here.points_in_radius( who.pos_bub(), 1 ) ) {
                for( const item &ground_item : here.i_at( adj ) ) {
                    if( ground_item.has_flag( flag_TINDER ) ) {
                        has_tinder = true;
                        break;
                    }
                }
                if( has_tinder ) {
                    break;
                }
            }
        }
        if( !has_tinder ) {
            return false;
        }
    }
    return true;
}

std::optional<tripoint_bub_ms> npc::find_fire_spot()
{
    // Check that the NPC has a usable firestarter tool.
    bool found_tool = false;
    visit_items( [this, &found_tool]( item * it, item * ) -> VisitResponse {
        if( craft_reservation::usable_by_automation( world(), *it ) &&
            is_usable_npc_firestarter( *this, *it ) )
        {
            found_tool = true;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    if( !found_tool ) {
        return std::nullopt;
    }

    // Scan adjacent tiles for a valid fire location.
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    map &here = rt->current_map();
    std::optional<tripoint_bub_ms> best_flammable;
    std::optional<tripoint_bub_ms> fallback;
    // Exclude the wielded weapon from fuel consideration so the NPC
    // doesn't drop its own weapon into the fire.
    const item *wielded_ptr = get_wielded_item().get_item();
    bool has_firewood = false;
    visit_items( [this, &has_firewood, wielded_ptr]( item * it, item * ) -> VisitResponse {
        if( it == wielded_ptr )
        {
            return VisitResponse::NEXT;
        }
        if( craft_reservation::contains_reserved( world(), *it ) )
        {
            return VisitResponse::SKIP;
        }
        if( it->has_flag( flag_FIREWOOD ) )
        {
            has_firewood = true;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );

    for( const tripoint_bub_ms &adj : here.points_in_radius( pos_bub(), 1 ) ) {
        if( adj == pos_bub() ) {
            continue;
        }
        if( here.move_cost( adj ) == 0 ) {
            continue;
        }
        if( here.has_flag_ter( ter_furn_flag::TFLAG_DEEP_WATER, adj ) ||
            here.has_flag_ter( ter_furn_flag::TFLAG_SHALLOW_WATER, adj ) ) {
            continue;
        }
        if( here.get_field( adj, fd_fire ) ) {
            continue;
        }
        if( rt->creatures()->creature_at( adj ) ) {
            continue;
        }
        if( is_no_go_position( here.get_abs( adj ) ) ) {
            continue;
        }
        if( here.veh_at( adj ) ) {
            continue;
        }
        if( ccb::domains::maps::is_flammable( here,  adj ) ) {
            // Tile already has fuel (flammable terrain/items). No need
            // for inventory firewood.
            if( !best_flammable ) {
                best_flammable = adj;
            }
        } else if( has_firewood && !fallback ) {
            // Tile not flammable but NPC can drop firewood to make it so.
            fallback = adj;
        }
    }

    return best_flammable ? best_flammable : fallback;
}

static npc::need_result record_warmth_progress( npc &who, npc::need_plan &plan,
        std::set<tripoint_abs_ms> &failed, int &indoor_hold_turns )
{
    plan.last_result = npc::need_result::progressed;
    plan.no_progress_turns = 0;
    behavior::character_oracle_t oracle( &who );
    if( oracle.needs_warmth_badly( "" ) != behavior::status_t::running ) {
        plan.clear();
        failed.clear();
        indoor_hold_turns = 0;
        return npc::need_result::satisfied;
    }
    return npc::need_result::progressed;
}

static npc::need_result execute_warmth_fire_spot( npc &who, map &here,
        const tripoint_bub_ms &target_bub, npc::need_plan &plan,
        std::set<tripoint_abs_ms> &failed )
{
    item *fire_tool = nullptr;
    const iuse_actor *actor = nullptr;
    who.visit_items( [&who, &fire_tool, &actor]( item * it, item * ) -> VisitResponse {
        if( !craft_reservation::usable_by_automation( who.world(), *it ) ||
            !is_usable_npc_firestarter( who, *it ) )
        {
            return VisitResponse::NEXT;
        }
        fire_tool = it;
        actor = it->type->get_use( "firestarter" )->get_actor_ptr();
        return VisitResponse::ABORT;
    } );
    if( !fire_tool || !actor ) {
        plan.clear();
        return npc::need_result::blocked;
    }
    if( !ccb::domains::maps::is_flammable( here, target_bub ) ) {
        item *fuel = nullptr;
        const item *wielded_ptr = who.get_wielded_item().get_item();
        who.visit_items( [&who, &fuel, wielded_ptr]( item * it, item * ) -> VisitResponse {
            if( it == wielded_ptr )
            {
                return VisitResponse::NEXT;
            }
            if( craft_reservation::contains_reserved( who.world(), *it ) )
            {
                return VisitResponse::SKIP;
            }
            if( it->has_flag( flag_FIREWOOD ) )
            {
                fuel = it;
                return VisitResponse::ABORT;
            }
            return VisitResponse::NEXT;
        } );
        if( !fuel ) {
            plan.clear();
            return npc::need_result::impossible;
        }
        here.add_item_or_charges( target_bub, who.i_rem( fuel ) );
    }
    if( actor->npc_start_fire( who, *fire_tool, target_bub ) ) {
        plan.last_result = npc::need_result::progressed;
        plan.no_progress_turns = 0;
        return npc::need_result::progressed;
    }
    plan.no_progress_turns++;
    if( plan.no_progress_turns >= 5 ) {
        failed.insert( plan.target );
        plan.clear();
        plan.last_result = npc::need_result::impossible;
        return npc::need_result::impossible;
    }
    plan.last_result = npc::need_result::blocked;
    return npc::need_result::blocked;
}

static std::optional<npc::need_result> execute_warmth_plan_step( npc &who, map &here,
        const bool low_danger, npc::need_plan &plan, std::set<tripoint_abs_ms> &failed,
        int &indoor_hold_turns )
{
    using need_source = npc_short_term_cache::need_source;
    const tripoint_bub_ms target_bub = here.get_bub( plan.target );

    if( plan.source_kind == need_source::ground_clothing ) {
        if( square_dist( who.pos_bub(), target_bub ) <= 1 ) {
            for( npc::scored_item &c : who.find_nearby_warm_clothing() ) {
                if( here.get_abs( c.loc.pos_bub( here ) ) == plan.target && who.wear_item_at( c.loc ) ) {
                    return record_warmth_progress( who, plan, failed, indoor_hold_turns );
                }
            }
        } else if( low_danger && who.move_to_and_verify( target_bub, true ) ) {
            plan.last_result = npc::need_result::progressed;
            plan.no_progress_turns = 0;
            return npc::need_result::progressed;
        }
    } else if( plan.source_kind == need_source::shelter ) {
        if( !low_danger ) {
            plan.last_result = npc::need_result::deferred;
            return npc::need_result::deferred;
        }
        if( square_dist( who.pos_bub(), target_bub ) <= 1 ) {
            who.move_to( target_bub );
            if( who.pos_bub() == target_bub ) {
                return record_warmth_progress( who, plan, failed, indoor_hold_turns );
            }
        } else if( who.move_to_and_verify( target_bub, true ) ) {
            plan.last_result = npc::need_result::progressed;
            plan.no_progress_turns = 0;
            return npc::need_result::progressed;
        }
    } else if( plan.source_kind == need_source::fire_spot ) {
        return execute_warmth_fire_spot( who, here, target_bub, plan, failed );
    }
    return std::nullopt;
}

npc::need_result npc::execute_seek_warmth()
{
    const bool low_danger = ai_cache.danger <= NPC_DANGER_VERY_LOW;
    need_plan &plan = ai_cache.warmth_plan;
    std::set<tripoint_abs_ms> &failed = ai_cache.warmth_failed_targets;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    const auto warmth_resolved = [this]() -> bool {
        behavior::character_oracle_t oracle( this );
        return oracle.needs_warmth_badly( "" ) != behavior::status_t::running;
    };

    if( wear_warmest_item() ) {
        return record_warmth_progress( *this, plan, failed, ai_cache.warmth_indoor_hold_turns );
    }
    for( scored_item &c : find_nearby_warm_clothing() ) {
        if( square_dist( pos_bub(), c.loc.pos_bub( here ) ) <= 1 && wear_item_at( c.loc ) ) {
            return record_warmth_progress( *this, plan, failed, ai_cache.warmth_indoor_hold_turns );
        }
    }
    if( mind_.activity && mind_.activity.id() == ACT_START_FIRE ) {
        plan.last_result = need_result::progressed;
        plan.no_progress_turns = 0;
        return need_result::progressed;
    }
    if( has_adjacent_fire() ) {
        if( warmth_resolved() ) {
            plan.clear();
            failed.clear();
            ai_cache.warmth_indoor_hold_turns = 0;
            return need_result::satisfied;
        }
        plan.last_result = need_result::holding;
        return need_result::holding;
    }

    const auto candidates = find_warmth_candidates();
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
            if( failed.count( c.target ) == 0 ) {
                plan.goal = "seek_warmth";
                plan.source_kind = c.source_kind;
                plan.target = c.target;
                plan.last_result = need_result::idle;
                plan.no_progress_turns = 0;
                ai_cache.warmth_indoor_hold_turns = 0;
                break;
            }
        }
        if( !plan.active() ) {
            failed.clear();
        }
    }
    if( !plan.active() ) {
        if( here.has_flag( ter_furn_flag::TFLAG_INDOORS, pos_bub() ) && !warmth_resolved() ) {
            ai_cache.warmth_indoor_hold_turns++;
            if( ai_cache.warmth_indoor_hold_turns >= 60 ) {
                return need_result::impossible;
            }
            plan.last_result = need_result::holding;
            return need_result::holding;
        }
        plan.clear();
        plan.last_result = need_result::impossible;
        return need_result::impossible;
    }

    if( const std::optional<need_result> res = execute_warmth_plan_step(
                *this, here, low_danger, plan, failed, ai_cache.warmth_indoor_hold_turns ) ) {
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

std::optional<npc::need_goal_id> npc::goal_id_for( std::string_view goal )
{
    if( goal == "eat_food" ) {
        return need_goal_id::eat_food;
    }
    if( goal == "drink_water" ) {
        return need_goal_id::drink_water;
    }
    if( goal == "seek_warmth" ) {
        return need_goal_id::seek_warmth;
    }
    if( goal == "go_to_sleep" ) {
        return need_goal_id::go_to_sleep;
    }
    return std::nullopt;
}

bool npc::is_executor_goal( std::string_view goal )
{
    return goal_id_for( goal ).has_value();
}

npc::need_plan &npc::plan_for( need_goal_id id )
{
    switch( id ) {
        case need_goal_id::eat_food:
            return ai_cache.food_plan;
        case need_goal_id::drink_water:
            return ai_cache.water_plan;
        case need_goal_id::seek_warmth:
            return ai_cache.warmth_plan;
        case need_goal_id::go_to_sleep:
            return ai_cache.sleep_plan;
    }
    // unreachable, but satisfies compiler
    return ai_cache.food_plan;
}

std::set<tripoint_abs_ms> &npc::failed_targets_for( need_goal_id id )
{
    switch( id ) {
        case need_goal_id::eat_food:
            return ai_cache.food_failed_targets;
        case need_goal_id::drink_water:
            return ai_cache.water_failed_targets;
        case need_goal_id::seek_warmth:
            return ai_cache.warmth_failed_targets;
        case need_goal_id::go_to_sleep:
            return ai_cache.sleep_failed_targets;
    }
    return ai_cache.food_failed_targets;
}

void npc::clear_need_state( need_goal_id id )
{
    plan_for( id ).clear();
    failed_targets_for( id ).clear();
}

void npc::clear_committed_goal()
{
    if( auto gid = goal_id_for( ai_cache.committed_goal ); gid ) {
        clear_need_state( *gid );
        if( *gid == need_goal_id::go_to_sleep ) {
            remove_effect( effect_lying_down );
        }
    }
    // Cancel self-care activities that bypass BT re-evaluation
    // (forage/harvest early return in move(), fire-starting activity).
    if( mind_.activity ) {
        const activity_id &act = mind_.activity.id();
        if( act == ACT_FORAGE || act == ACT_HARVEST || act == ACT_START_FIRE ) {
            cancel_activity();
        }
    }
    ai_cache.committed_goal.clear();
}

float npc::current_need_urgency( need_goal_id id ) const
{
    // TODO: this comparison assumes BT need scores are identity urgency
    // values (direct pass-through with no parent-level override on
    // npc_needs).  If BT scoring later adds weighting or normalization,
    // the tick_full score and this recomputed urgency will diverge and
    // the preemption margin becomes meaningless.
    behavior::character_oracle_t oracle( this );
    switch( id ) {
        case need_goal_id::eat_food:
            return oracle.hunger_urgency( "" );
        case need_goal_id::drink_water:
            return oracle.thirst_urgency( "" );
        case need_goal_id::seek_warmth:
            return oracle.warmth_urgency( "" );
        case need_goal_id::go_to_sleep:
            return oracle.sleepiness_urgency( "" );
    }
    return 0.0f;
}

npc::need_result npc::execute_need_goal( const std::string_view goal )
{
    const std::optional<need_goal_id> gid = goal_id_for( goal );
    if( !gid ) {
        return need_result::idle;
    }
    switch( *gid ) {
        case need_goal_id::eat_food:
            return execute_eat_food();
        case need_goal_id::drink_water:
            return execute_drink_water();
        case need_goal_id::seek_warmth:
            return execute_seek_warmth();
        case need_goal_id::go_to_sleep:
            return execute_go_to_sleep();
    }
    return need_result::idle;
}

std::vector<npc::need_candidate> npc::find_sleep_candidates()
{
    std::vector<need_candidate> candidates;
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    const Character *leader = is_walking_with() ? follower_leader() : nullptr;

    // The NPC's own position is always a sleep candidate (they can
    // sleep where they stand). is_empty excludes tiles occupied
    // by creatures, so the NPC's own tile must be added explicitly.
    if( is_valid_sleep_candidate( pos_bub() ) ) {
        candidates.push_back( {
            need_source::sleep_spot,
            pos_abs(),
            static_cast<float>( evaluate_sleep_spot( pos_bub() ) )
        } );
    }

    std::vector<tripoint_bub_ms> search_positions;
    if( leader && leader->body_state().in_vehicle ) {
        const optional_vpart_position player_part_pos =
            here.veh_at( leader->pos_bub() );
        if( player_part_pos ) {
            vehicle *player_vehicle = &player_part_pos->vehicle();
            if( leader->in_sleep_state() || player_vehicle->velocity != 0 ) {
                for( const vpart_reference &part :
                     player_vehicle->get_avail_parts( VPFLAG_BOARDABLE ) ) {
                    search_positions.push_back(
                        player_vehicle->bub_part_pos( here, part.part() ) );
                }
            }
        }
    }
    if( search_positions.empty() ) {
        search_positions = closest_points_first( pos_bub(),
                           is_player_ally() && attitude == NPCATT_FOLLOW ? 6 : MAX_VIEW_DISTANCE );
    }

    int best_sleepy = candidates.empty() ? INT_MIN :
                      static_cast<int>( candidates.front().score );
    for( const tripoint_bub_ms &p : search_positions ) {
        if( p == pos_bub() ) {
            continue;
        }
        if( is_player_ally() && attitude == NPCATT_FOLLOW &&
            ( !leader || ( !leader->body_state().in_vehicle &&
                           ( p.z() != leader->posz() || rl_dist( p, leader->pos_bub() ) > 6 ) ) ) ) {
            continue;
        }
        if( !could_move_onto( p ) || !ccb::domains::game::is_empty( *rt, p ) ) {
            continue;
        }
        if( best_sleepy >= comfort_data::COMFORT_VERY_COMFORTABLE - 1 ) {
            break;
        }
        const int sleepy = evaluate_sleep_spot( p );
        if( sleepy > best_sleepy && is_valid_sleep_candidate( p ) ) {
            best_sleepy = sleepy;
            candidates.push_back( {
                need_source::sleep_spot,
                here.get_abs( p ),
                static_cast<float>( sleepy )
            } );
        }
    }

    std::sort( candidates.begin(), candidates.end(),
    []( const need_candidate & a, const need_candidate & b ) {
        return a.score > b.score;
    } );

    return candidates;
}
