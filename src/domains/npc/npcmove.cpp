#include "domains/npc/npc_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/npc/npc_perception_cache.h"
#include "sim/creatures/ai_planner.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_npc_flee_player( "npc_flee_player" );
static const efftype_id effect_sleep( "sleep" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const activity_id ACT_FORAGE( "ACT_FORAGE" );
static const activity_id ACT_HARVEST( "ACT_HARVEST" );
static const activity_id ACT_OPERATION( "ACT_OPERATION" );
static const activity_id ACT_SPELLCASTING( "ACT_SPELLCASTING" );
static const efftype_id effect_asthma( "asthma" );
static const efftype_id effect_npc_fire_bad( "npc_fire_bad" );
static const efftype_id effect_npc_run_away( "npc_run_away" );
static const itype_id itype_inhaler( "inhaler" );
static const itype_id itype_oxygen_tank( "oxygen_tank" );
static const itype_id itype_smoxygen_tank( "smoxygen_tank" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );
static const string_id<behavior::node_t> behavior_node_t_npc_decision( "npc_decision" );
static const string_id<behavior::node_t> behavior_node_t_npc_needs( "npc_needs" );
static const trait_id trait_IGNORE_SOUND( "IGNORE_SOUND" );
static const trait_id trait_NPC_STASIS( "NPC_STASIS" );

static const int avoidance_vehicles_radius = 5;

static decision_category cascade_action_to_category( npc_action action )
{
    switch( action ) {
        case npc_melee:
        case npc_shoot:
        case npc_do_attack:
        case npc_reach_attack:
        case npc_aim:
        case npc_flee:
        case npc_avoid_friendly_fire:
            return decision_category::combat;
        case npc_investigate_sound:
            return decision_category::investigate;
        case npc_sleep:
            return decision_category::needs;
        case npc_follow_player:
        case npc_follow_embarked:
            return decision_category::follow;
        case npc_goto_to_this_pos:
            return decision_category::order;
        case npc_return_to_guard_pos:
            return decision_category::duty;
        case npc_undecided:
        case npc_pause:
            return decision_category::idle;
        default:
            return decision_category::unmodeled;
    }
}

static bool compare_sound_alert( const dangerous_sound &sound_a, const dangerous_sound &sound_b )
{
    if( sound_a.type != sound_b.type ) {
        return sound_a.type < sound_b.type;
    }
    return sound_a.volume < sound_b.volume;
}

static ccb::sim::creatures::NpcNeedResult to_l1_need_result( const npc::need_result r ) noexcept
{
    using L1 = ccb::sim::creatures::NpcNeedResult;
    switch( r ) {
        case npc::need_result::idle:
            return L1::idle;
        case npc::need_result::progressed:
            return L1::progressed;
        case npc::need_result::satisfied:
            return L1::satisfied;
        case npc::need_result::holding:
            return L1::holding;
        case npc::need_result::blocked:
            return L1::blocked;
        case npc::need_result::deferred:
            return L1::deferred;
        case npc::need_result::impossible:
            return L1::impossible;
    }
    return L1::idle;
}

static bool dispose_armed_explosive( npc &who, item_location &held )
{
    npc_attack_throw emergency_throw( *held, nullptr, who.speed_rating() );
    const npc_attack_rating destination = emergency_throw.evaluate( who, who.current_target() );
    if( destination.value() ) {
        emergency_throw.use( who, destination.target() );
        return true;
    }
    const ccb::protocol::WorldCommand drop_cmd = ccb::sim::creatures::make_ai_drop_command(
                ccb::protocol::ActorRef::from_character( who.getID().get_value() ),
                held->typeId().str(), 1 );
    static_cast<void>( drop_cmd );
    const character_action_guard lifetime( who );
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = who.pos_abs();
    who.mod_moves( -100 );
    item dropped = who.remove_weapon();
    if( context && context->inbounds( origin ) ) {
        context->add_item_or_charges( context->get_bub( origin ), std::move( dropped ) );
    }
    return true;
}

static void debug_log_npc_needs_bt( npc &who )
{
    if( !debug_mode || !debugmode::enabled_filters.count( debugmode::DF_NPC_NEEDS ) ) {
        return;
    }
    behavior::character_oracle_t oracle( &who );
    behavior::tree bt;
    bt.add( &behavior_node_t_npc_needs.obj() );
    const std::string bt_goal = bt.tick( &oracle );
    const auto saved_needs = who.needs;
    who.decide_needs();
    const std::string legacy_top = who.needs.empty()
                                   ? "need_none" : npc::get_need_str_id( who.needs[0] );
    who.needs = saved_needs;
    add_msg_debug_world( who.world(), debugmode::DF_NPC_NEEDS,
                         "NPC %s: BT needs goal = %s, legacy = %s",
                         who.get_name(), bt_goal, legacy_top );
}

static npc_action resolve_npc_sound_alert( npc &who, npc_short_term_cache &ai_cache )
{
    const tripoint_abs_ms cur_s_abs_pos = ai_cache.s_abs_pos;
    if( !ai_cache.guard_pos ) {
        ai_cache.guard_pos = who.pos_abs();
    }
    if( ai_cache.sound_alerts.size() > 1 ) {
        std::sort( ai_cache.sound_alerts.begin(), ai_cache.sound_alerts.end(),
                   compare_sound_alert );
        if( ai_cache.sound_alerts.size() > 10 ) {
            ai_cache.sound_alerts.resize( 10 );
        }
    }
    npc_action action = npc_investigate_sound;
    if( ai_cache.sound_alerts.front().abs_pos != cur_s_abs_pos ) {
        ai_cache.stuck = 0;
        ai_cache.s_abs_pos = ai_cache.sound_alerts.front().abs_pos;
    } else if( ai_cache.stuck > 10 ) {
        ai_cache.stuck = 0;
        if( ai_cache.sound_alerts.size() == 1 ) {
            ai_cache.sound_alerts.clear();
            action = npc_return_to_guard_pos;
        } else {
            ai_cache.s_abs_pos = ai_cache.sound_alerts.at( 1 ).abs_pos;
        }
    }
    if( action == npc_investigate_sound ) {
        add_msg_debug( debugmode::DF_NPC, "NPC %s: investigating sound at x(%d) y(%d)",
                       who.get_name(), ai_cache.s_abs_pos.x(), ai_cache.s_abs_pos.y() );
    }
    return action;
}

static bool is_committed_goal_completed( npc &who, const std::string &committed,
        const std::string &new_goal, const Character *leader )
{
    if( committed == "return_to_guard_pos" ) {
        const std::optional<tripoint_abs_ms> gp = who.get_effective_guard_pos();
        return gp && who.pos_abs() == *gp;
    }
    if( committed == "hold_position" || committed == "follow_embarked" ||
        committed == "camp_work" || committed == "return_to_camp" || committed == "free_time" ||
        committed == "fight" || committed == "flee" || committed == "investigate_sound" ) {
        return new_goal != committed;
    }
    if( committed == "follow_player" ) {
        const bool done = !leader ||
                          ( rl_dist( who.pos_bub(), leader->pos_bub() ) <= who.follow_distance() &&
                            who.posz() == leader->posz() );
        return done || new_goal != "follow_player";
    }
    if( committed == "goto_ordered_position" ) {
        const bool done = !who.goto_to_this_pos || who.pos_abs() == *who.goto_to_this_pos;
        return done || new_goal != "goto_ordered_position";
    }
    if( auto gid = npc::goal_id_for( committed ); gid ) {
        behavior::character_oracle_t oracle( &who );
        bool satisfied = false;
        switch( *gid ) {
            case npc::need_goal_id::eat_food:
                satisfied = oracle.needs_food_badly( "" ) != behavior::status_t::running;
                break;
            case npc::need_goal_id::drink_water:
                satisfied = oracle.needs_water_badly( "" ) != behavior::status_t::running;
                break;
            case npc::need_goal_id::seek_warmth:
                satisfied = oracle.needs_warmth_badly( "" ) != behavior::status_t::running;
                break;
            case npc::need_goal_id::go_to_sleep:
                satisfied = who.has_effect( effect_sleep ) ||
                            oracle.needs_sleep_badly( "" ) != behavior::status_t::running;
                if( !satisfied && new_goal != committed &&
                    bt_goal_to_category( new_goal ) != bt_goal_to_category( committed ) ) {
                    satisfied = true;
                }
                break;
        }
        const bool exec_impossible =
            who.plan_for( *gid ).last_result == npc::need_result::impossible;
        const bool completed = satisfied || exec_impossible;
        if( completed ) {
            who.clear_need_state( *gid );
            if( *gid == npc::need_goal_id::go_to_sleep ) {
                who.remove_effect( effect_lying_down );
            }
        }
        return completed;
    }
    if( committed == "start_fire" ) {
        behavior::character_oracle_t oracle( &who );
        const bool satisfied = oracle.needs_warmth_badly( "" ) != behavior::status_t::running;
        return satisfied || new_goal != committed;
    }
    return false;
}

static void reconcile_npc_goal_commitment( npc &who, npc_short_term_cache &ai_cache,
        std::string &new_goal, const float new_score, const Character *leader )
{
    std::string &committed = ai_cache.committed_goal;
    if( committed.empty() ) {
        if( new_goal != "idle" ) {
            committed = new_goal;
        }
        return;
    }
    if( is_committed_goal_completed( who, committed, new_goal, leader ) ) {
        committed.clear();
        return;
    }
    const decision_category new_cat = bt_goal_to_category( new_goal );
    const decision_category old_cat = bt_goal_to_category( committed );
    if( new_cat < old_cat ) {
        if( auto old_gid = npc::goal_id_for( committed ); old_gid ) {
            who.clear_need_state( *old_gid );
        }
        committed = new_goal;
        return;
    }
    if( new_cat == old_cat && new_cat == decision_category::needs ) {
        const auto committed_gid = npc::goal_id_for( committed );
        const auto new_gid = npc::goal_id_for( new_goal );
        if( committed_gid && new_gid && *committed_gid != *new_gid &&
            ccb::sim::creatures::should_preempt_npc_need(
                to_l1_need_result( who.plan_for( *committed_gid ).last_result ),
                who.current_need_urgency( *committed_gid ), new_score ) ) {
            who.clear_need_state( *committed_gid );
            if( *committed_gid == npc::need_goal_id::go_to_sleep ) {
                who.remove_effect( effect_lying_down );
            }
            committed = new_goal;
            return;
        }
    }
    new_goal = committed;
}

static npc_action dispatch_npc_bt_decision( npc &who, npc_short_term_cache &ai_cache,
        const Character *leader )
{
    const npc_attitude saved_att = who.get_attitude();
    const npc_mission saved_mis = who.mission;

    behavior::character_oracle_t oracle( &who );
    behavior::tree decision_tree;
    decision_tree.add( &behavior_node_t_npc_decision.obj() );
    auto [new_goal, new_score] = decision_tree.tick_full( &oracle );
    const auto failed_goal = who.autonomy.failed_actions.find( new_goal );
    if( who.is_player_ally() && failed_goal != who.autonomy.failed_actions.end() &&
        failed_goal->second > calendar::now( who.world() ) ) {
        if( ai_cache.committed_goal == new_goal ) {
            who.clear_committed_goal();
        }
        new_goal = "idle";
        new_score = 0.0f;
    }

    reconcile_npc_goal_commitment( who, ai_cache, new_goal, new_score, leader );

    npc_action action = npc_undecided;
    if( new_goal == "return_to_guard_pos" ) {
        if( !ai_cache.guard_pos ) {
            ai_cache.guard_pos = who.get_effective_guard_pos();
        }
        action = npc_return_to_guard_pos;
    } else if( new_goal == "follow_player" ) {
        action = npc_follow_player;
    } else if( new_goal == "follow_embarked" ) {
        action = npc_follow_embarked;
        who.path.clear();
    } else if( new_goal == "goto_ordered_position" ) {
        action = npc_goto_to_this_pos;
    } else if( new_goal == "hold_position" ) {
        action = who.address_needs( NPC_DANGER_VERY_LOW + 1 );
        if( action == npc_undecided ) {
            action = npc_pause;
        }
    } else if( new_goal == "camp_work" ) {
        who.last_job_scan = calendar::now( who.world() );
        action = who.find_job_to_perform() ? npc_player_activity : npc_worker_downtime;
    } else if( new_goal == "return_to_camp" ) {
        if( who.assigned_camp &&
            ( who.goal != *who.assigned_camp || who.mind().omt_path.empty() ) ) {
            who.goal = *who.assigned_camp;
            tripoint_abs_omt surface = who.pos_abs_omt();
            surface.z() = 0;
            ccb::sim::WorldRuntime *const wr = who.world();
            cata_assert( wr != nullptr && wr->overmaps() != nullptr );
            overmapbuffer &omb = *wr->overmaps();
            who.mind().omt_path = omb.get_travel_path(
                                      surface, *who.assigned_camp,
                                      overmap_path_params::for_npc() ).points;
            if( who.mind().omt_path.empty() ) {
                who.autonomy.failed_actions[new_goal] = calendar::now( wr ) + 1_minutes;
            }
        }
        action = npc_goto_destination;
    } else if( new_goal == "free_time" ) {
        action = who.address_needs();
        if( action == npc_undecided ) {
            action = npc_worker_downtime;
        }
    } else if( new_goal == "idle" ) {
        if( who.guard_pos && who.is_guarding() ) {
            action = who.address_needs( NPC_DANGER_VERY_LOW + 1 );
            if( action == npc_undecided ) {
                action = npc_pause;
            }
        } else if( ai_cache.guard_pos && !who.guard_pos ) {
            action = npc_return_to_guard_pos;
        } else {
            action = who.address_needs();
        }
    } else if( npc::is_executor_goal( new_goal ) ) {
        const npc::need_result result = who.execute_need_goal( new_goal );
        if( result == npc::need_result::progressed && who.mind().activity ) {
            who.set_attitude( saved_att );
            who.mission = saved_mis;
            action = npc_player_activity;
        } else if( result == npc::need_result::progressed ||
                   result == npc::need_result::satisfied ) {
            action = npc_noop;
        } else if( result == npc::need_result::impossible ) {
            if( auto gid = npc::goal_id_for( new_goal ); gid ) {
                who.plan_for( *gid ).clear();
            }
            ai_cache.committed_goal.clear();
            action = npc_undecided;
        } else {
            action = npc_pause;
        }
    } else {
        action = who.address_needs();
    }

    if( auto dbg_gid = npc::goal_id_for( new_goal ); dbg_gid ) {
        const npc::need_plan &np = who.plan_for( *dbg_gid );
        static constexpr std::array<const char *, 7> result_names = {{
                "idle", "progressed", "satisfied", "holding",
                "blocked", "deferred", "impossible"
            }
        };
        add_msg_debug( debugmode::DF_NPC_NEEDS,
                       "NPC %s: %s target=%s result=%s no_progress=%d",
                       who.get_name(), new_goal,
                       np.active() ? np.target.to_string_writable().c_str() : "none",
                       result_names[static_cast<int>( np.last_result )],
                       np.no_progress_turns );
    }
    return action;
}

static bool handle_npc_activity_resume( npc &who, const map &here, npc_action &action )
{
    if( ccb::domains::character::has_stashed_activity( who ) ) {
        if( !ccb::domains::character::check_outbounds_activity(
                who, ccb::domains::character::get_stashed_activity( who ), true ) ) {
            add_msg_debug( debugmode::DF_NPC, "npc %s restored stashed activity, moves=%d",
                           who.get_name(), who.get_moves() );
            ccb::domains::character::assign_stashed_activity( who );
        } else {
            add_msg_debug( debugmode::DF_NPC, "npc %s stashed activity still out of bounds",
                           who.get_name() );
            who.set_moves( 0 );
        }
        return true;
    }
    const std::vector<tripoint_bub_ms> activity_route =
        ccb::domains::character::get_auto_move_route( who );
    if( !activity_route.empty() && !ccb::domains::character::has_destination_activity( who ) ) {
        const tripoint_bub_ms final_destination = who.mind().destination_point
                ? here.get_bub( *who.mind().destination_point )
                : activity_route.back();
        who.update_path( final_destination );
        if( !who.path.empty() ) {
            who.move_to_next();
            return true;
        }
    }
    if( ccb::domains::character::has_destination_activity( who ) ) {
        ccb::domains::character::start_destination_activity( who );
        action = npc_player_activity;
    } else if( who.has_player_activity() ) {
        action = npc_player_activity;
    }
    return false;
}

static bool select_npc_idle_or_loot_action( npc &who, const Character &player_character,
        npc_action &action )
{
    if( who.get_attitude() == NPCATT_ACTIVITY && !who.mind().activity ) {
        who.revert_after_activity();
        if( who.is_ally( player_character ) && !who.assigned_camp ) {
            who.set_attitude( NPCATT_FOLLOW );
            who.mission = NPC_MISSION_NULL;
        }
    }
    if( who.assigned_camp && who.mission != NPC_MISSION_CAMP_RESIDENT &&
        !who.guard_pos && who.get_attitude() != NPCATT_ACTIVITY ) {
        if( who.has_job() && calendar::once_every( who.world(), 10_minutes ) &&
            who.find_job_to_perform() ) {
            action = npc_player_activity;
        } else {
            action = npc_worker_downtime;
            who.goal = who.pos_abs_omt();
        }
    }
    if( who.is_stationary( true ) && !who.assigned_camp &&
        !who.has_flag( json_flag_CANNOT_MOVE ) ) {
        if( who.body_state().in_vehicle ) {
            action = npc_pause;
            who.goal = who.pos_abs_omt();
        } else {
            action = who.goal == who.pos_abs_omt() ? npc_pause : npc_goto_destination;
        }
    } else if( who.has_new_items && who.scan_new_items() ) {
        return true;
    } else if( !who.fetching_item ) {
        who.find_item();
        ccb::internal::npc_split::print_action( "find_item %s", action );
    } else if( who.assigned_camp ) {
        action = npc_pause;
    }

    if( who.fetching_item ) {
        action = npc_pickup;
    }
    if( action == npc_undecided ) {
        action = who.long_term_goal_action();
        ccb::internal::npc_split::print_action( "long_term_goal_action %s", action );
    }
    return false;
}

static void maybe_override_follower_combat( npc &who, const map &here,
        const Character *leader, const Creature *target, const float danger, npc_action &action )
{
    const bool is_passive = action == npc_undecided || action == npc_pause ||
                            action == npc_noop || action == npc_follow_player ||
                            action == npc_follow_embarked;
    if( !leader || danger <= 0 || target == nullptr || !is_passive ||
        who.has_flag( json_flag_CANNOT_ATTACK ) ) {
        return;
    }
    bool engage = false;
    if( leader->body_state().in_vehicle && who.body_state().in_vehicle && who.is_walking_with() ) {
        const optional_vpart_position pvp = here.veh_at( leader->pos_bub() );
        const optional_vpart_position nvp = here.veh_at( who.pos_bub() );
        engage = pvp && nvp && &pvp->vehicle() == &nvp->vehicle();
    } else if( !leader->body_state().in_vehicle && who.is_following() ) {
        engage = rl_dist( who.pos_bub(), leader->pos_bub() ) <= who.follow_distance() ||
                 who.posz() != leader->posz();
    }
    if( engage ) {
        action = who.method_of_attack();
    }
}

static ccb::sim::creatures::NpcPerceptionSnapshot build_npc_threat_snapshot(
    const npc &who, const npc_short_term_cache &ai_cache, const Creature *target,
    const Character &player_character, const bool dangerous_field_here )
{
    ccb::sim::creatures::NpcPerceptionSnapshot snap;
    snap.actor_id = who.getID().get_value();
    snap.self_pos = { who.pos_abs().x(), who.pos_abs().y(), who.pos_abs().z() };
    snap.in_vehicle = who.body_state().in_vehicle;
    snap.cannot_move = who.has_flag( json_flag_CANNOT_MOVE );
    snap.cannot_attack = who.has_flag( json_flag_CANNOT_ATTACK );
    snap.standing_in_dangerous_field = dangerous_field_here;
    snap.has_fire_bad_effect = who.has_effect( effect_npc_fire_bad );
    snap.has_dangerous_explosives = !ai_cache.dangerous_explosives.empty();
    snap.is_enemy_with_vehicle_danger =
        !snap.has_dangerous_explosives && who.is_enemy() &&
        who.vehicle_danger( avoidance_vehicles_radius ) >= 0;
    snap.fleeing_target_or_running =
        ( target == &player_character && who.get_attitude() == NPCATT_FLEE_TEMP ) ||
        who.has_effect( effect_npc_run_away );
    snap.hp_percentage = who.hp_percentage();
    snap.has_target = target != nullptr;
    snap.target_dist = target != nullptr ? rl_dist( who.pos_bub(), target->pos_bub() ) : -1;
    snap.danger = ai_cache.danger;
    snap.has_asthma_with_inhaler = who.has_effect( effect_asthma ) &&
                                   ( who.has_charges( itype_inhaler, 1 ) ||
                                     who.has_charges( itype_oxygen_tank, 1 ) ||
                                     who.has_charges( itype_smoxygen_tank, 1 ) );
    snap.has_hostiles = !ai_cache.hostile_guys.empty();
    snap.has_sound_alerts = !ai_cache.sound_alerts.empty();
    snap.is_walking_with_leader = who.is_walking_with();
    snap.ignores_sound = who.has_trait( trait_IGNORE_SOUND );
    return snap;
}

static npc_action apply_npc_threat_plan(
    npc &who, npc_short_term_cache &ai_cache,
    const ccb::sim::creatures::NpcPerceptionSnapshot &snap,
    const Creature *target, Character &player_character )
{
    const auto threat = ccb::sim::creatures::plan_npc_reflex_and_threat( snap );
    switch( threat.directive ) {
        case ccb::sim::creatures::NpcPlanDirective::escape_explosion:
            return npc_escape_explosion;
        case ccb::sim::creatures::NpcPlanDirective::flee_vehicle_danger: {
            ccb::sim::WorldRuntime *const wr = who.world();
            if( wr != nullptr && wr->creatures() != nullptr ) {
                ai_cache.target = wr->creatures()->shared_from( player_character );
            } else {
                ai_cache.target.reset();
            }
            return who.method_of_fleeing();
        }
        case ccb::sim::creatures::NpcPlanDirective::attack_adjacent_while_fleeing:
        case ccb::sim::creatures::NpcPlanDirective::attack_target:
            return who.method_of_attack();
        case ccb::sim::creatures::NpcPlanDirective::flee_danger:
            return who.method_of_fleeing();
        case ccb::sim::creatures::NpcPlanDirective::heal_asthma:
            return npc_heal;
        case ccb::sim::creatures::NpcPlanDirective::evaluate_combat: {
            npc_action action = who.autonomous_combat_action();
            if( action != npc_undecided ) {
                return action;
            }
            if( target != nullptr && ai_cache.danger > 0 ) {
                return who.method_of_attack();
            }
            if( snap.has_sound_alerts && !snap.is_walking_with_leader && !snap.cannot_move ) {
                if( snap.ignores_sound ) {
                    ai_cache.sound_alerts.clear();
                } else {
                    return resolve_npc_sound_alert( who, ai_cache );
                }
            }
            return npc_undecided;
        }
        case ccb::sim::creatures::NpcPlanDirective::discard_sound_alerts:
            ai_cache.sound_alerts.clear();
            return npc_undecided;
        case ccb::sim::creatures::NpcPlanDirective::investigate_sound:
            return resolve_npc_sound_alert( who, ai_cache );
        default:
            return npc_undecided;
    }
}

static bool handle_npc_field_escape( npc &who, const map &here, const bool dangerous_field_here,
                                     ccb::sim::creatures::NpcPerceptionSnapshot &snap )
{
    if( ccb::sim::creatures::plan_npc_reflex_and_threat( snap ).directive !=
        ccb::sim::creatures::NpcPlanDirective::escape_field_or_fire ) {
        return false;
    }
    if( dangerous_field_here ) {
        who.path.clear();
    }
    const tripoint_bub_ms escape_dir = who.good_escape_direction( dangerous_field_here );
    if( escape_dir != who.pos_bub() ) {
        const ccb::protocol::WorldCommand move_cmd = ccb::sim::creatures::make_ai_walk_command(
                    ccb::protocol::ActorRef::from_character( who.getID().get_value() ),
        snap.self_pos, {
            here.get_abs( escape_dir ).x(), here.get_abs( escape_dir ).y(),
            here.get_abs( escape_dir ).z()
        } );
        static_cast<void>( move_cmd );
        who.move_to( escape_dir );
        return true;
    }
    snap.standing_in_dangerous_field = false;
    snap.has_fire_bad_effect = false;
    return false;
}

namespace
{

ccb::sim::creatures::NpcPerceptionSnapshot make_early_npc_snapshot(
    const npc &who, const item_location &held )
{
    ccb::sim::creatures::NpcPerceptionSnapshot snap;
    snap.actor_id = who.getID().get_value();
    snap.self_pos = { who.pos_abs().x(), who.pos_abs().y(), who.pos_abs().z() };
    snap.activity_uninterruptible =
        who.mind().activity.id() == ACT_OPERATION || who.mind().activity.id() == ACT_SPELLCASTING;
    snap.in_stasis = who.has_trait( trait_NPC_STASIS );
    snap.holding_armed_explosive = held && held->has_flag( flag_NPC_THROW_NOW );
    snap.is_hallucination = who.is_hallucination();
    return snap;
}

void note_npc_turn_world_mutation(
    const ccb::sim::WorldRuntime *const wr, npc *const invalidate_actor = nullptr )
{
    if( ccb::domains::npcs::NpcTurnPerceptionCache *const pc =
            ccb::domains::npcs::get_active_npc_perception_cache( wr ) ) {
        pc->mark_world_mutation_possible();
        if( invalidate_actor != nullptr ) {
            pc->invalidate_character( invalidate_actor );
        }
    }
}

bool try_handle_npc_early_move_plan( npc &who, item_location &held,
                                     ccb::sim::creatures::NpcPerceptionSnapshot &early_snap )
{
    const auto early_plan = ccb::sim::creatures::plan_npc_early_turn( early_snap );
    if( early_plan.directive == ccb::sim::creatures::NpcPlanDirective::continue_activity ) {
        note_npc_turn_world_mutation( who.world() );
        who.execute_action( npc_player_activity );
        return true;
    }
    if( early_plan.directive == ccb::sim::creatures::NpcPlanDirective::wait_stasis ) {
        who.move_pause();
        return true;
    }
    if( early_plan.directive == ccb::sim::creatures::NpcPlanDirective::dispose_armed_explosive ) {
        note_npc_turn_world_mutation( who.world() );
        dispose_armed_explosive( who, held );
        return true;
    }
    who.act_on_danger_assessment();
    early_snap.activity_yieldable_forage =
        who.mind().activity.id() == ACT_FORAGE || who.mind().activity.id() == ACT_HARVEST;
    early_snap.danger = who.get_ai_danger();
    early_snap.danger_very_low_threshold = NPC_DANGER_VERY_LOW;
    early_snap.holding_armed_explosive = false;
    const auto post_danger_plan = ccb::sim::creatures::plan_npc_early_turn( early_snap );
    if( post_danger_plan.directive == ccb::sim::creatures::NpcPlanDirective::continue_activity ) {
        note_npc_turn_world_mutation( who.world() );
        who.execute_action( npc_player_activity );
        return true;
    }
    if( post_danger_plan.directive ==
        ccb::sim::creatures::NpcPlanDirective::yield_activity_and_replan ) {
        who.cancel_activity();
    }
    return false;
}

} // namespace

void npc::move()
{
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    if( attitude == NPCATT_FLEE ) {
        set_attitude( NPCATT_FLEE_TEMP );
    } else if( attitude == NPCATT_FLEE_TEMP && !has_effect( effect_npc_flee_player ) ) {
        set_attitude( NPCATT_NULL );
    }
    regen_ai_cache();

    item_location held = get_wielded_item();
    ccb::sim::creatures::NpcPerceptionSnapshot early_snap = make_early_npc_snapshot( *this, held );
    if( try_handle_npc_early_move_plan( *this, held, early_snap ) ) {
        return;
    }

    static const std::string no_target_str = "none";
    const Creature *target = current_target();
    if( !confident_range_cache ) {
        invalidate_range_cache();
    }
    add_msg_debug( debugmode::DF_NPC, "NPC %s: target = %s, danger = %.1f, range = %d",
                   get_name(), target != nullptr ? target->disp_name() : no_target_str,
                   ai_cache.danger, *confident_range_cache );
    debug_log_npc_needs_bt( *this );

    cata_assert( wr->primary_character() != nullptr );
    Character &player_character = wr->player();
    const Character *leader = is_walking_with() ? follower_leader() : &player_character;
    if( !is_enemy() && guaranteed_hostile() &&
        ccb::domains::npcs::cached_npc_sees_player( *this, here, player_character ) ) {
        note_npc_turn_world_mutation( wr );
        if( is_player_ally() ) {
            mutiny();
        }
        add_msg_debug( debugmode::DF_NPC, "NPC %s turning hostile because is guaranteed_hostile()",
                       get_name() );
        set_attitude( op_of_u.fear > 10 + personality.aggression + personality.bravery
                      ? NPCATT_FLEE_TEMP : NPCATT_KILL );
        regen_ai_cache();
    }

    std::string bt_decision_goal;
    decision_category bt_decision_cat = decision_category::unmodeled;
    if( debug_mode && debugmode::enabled_filters.count( debugmode::DF_NPC_NEEDS ) ) {
        behavior::character_oracle_t decision_oracle( this );
        behavior::tree decision_tree;
        decision_tree.add( &behavior_node_t_npc_decision.obj() );
        bt_decision_goal = decision_tree.tick( &decision_oracle );
        bt_decision_cat = bt_goal_to_category( bt_decision_goal );
    }

    const bool dangerous_field_here = sees_dangerous_field( pos_bub() );
    ccb::sim::creatures::NpcPerceptionSnapshot snap =
        build_npc_threat_snapshot( *this, ai_cache, target, player_character, dangerous_field_here );

    if( handle_npc_field_escape( *this, here, dangerous_field_here, snap ) ) {
        note_npc_turn_world_mutation( wr );
        return;
    }

    npc_action action = apply_npc_threat_plan( *this, ai_cache, snap, target, player_character );
    if( action == npc_undecided ) {
        cleanup_on_no_danger();
        action = autonomous_needs_action();
        if( action == npc_undecided && attitude == NPCATT_FOLLOW && !leader ) {
            action = npc_pause;
        }
    }
    if( action == npc_undecided ) {
        action = dispatch_npc_bt_decision( *this, ai_cache, leader );
        ccb::internal::npc_split::print_action( "address_needs %s", action );
        if( action == npc_undecided ) {
            action = address_player();
            ccb::internal::npc_split::print_action( "address_player %s", action );
        }
    }
    if( action == npc_undecided && attitude == NPCATT_ACTIVITY && !snap.cannot_move &&
        handle_npc_activity_resume( *this, here, action ) ) {
        note_npc_turn_world_mutation( wr );
        return;
    }
    if( action == npc_undecided && select_npc_idle_or_loot_action( *this, player_character, action ) ) {
        note_npc_turn_world_mutation( wr );
        return;
    }
    maybe_override_follower_combat( *this, here, leader, target, ai_cache.danger, action );

    add_msg_debug( debugmode::DF_NPC, "%s chose action %s.", get_name(),
                   ccb::internal::npc_split::npc_action_name( action ) );
    if( !bt_decision_goal.empty() ) {
        const decision_category cascade_cat = cascade_action_to_category( action );
        add_msg_debug( debugmode::DF_NPC_NEEDS,
                       "NPC %s: BT=%s(%s) cascade=%s(%s) %s", get_name(),
                       category_name( bt_decision_cat ), bt_decision_goal,
                       category_name( cascade_cat ), ccb::internal::npc_split::npc_action_name( action ),
                       classify_comparison( bt_decision_cat, cascade_cat ) );
    }
    if( ( action == npc_look_for_player || action == npc_pause ) &&
        autonomous_follow_maintenance() ) {
        note_npc_turn_world_mutation( wr );
        return;
    }
    execute_action( action );
    if( action != npc_pause ) {
        note_npc_turn_world_mutation( wr, this );
    }
}
