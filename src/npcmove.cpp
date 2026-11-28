#include "domains/npc/npc_internal.h"
#include "domains/character/char_movement_ops.h"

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

void npc::move()
{
    const map &here = get_map();

    // don't just return from this function without doing something
    // that will eventually subtract moves, or change the NPC to a different type of action.
    // because this will result in an infinite loop
    if( attitude == NPCATT_FLEE ) {
        set_attitude( NPCATT_FLEE_TEMP );  // Only run for so many hours
    } else if( attitude == NPCATT_FLEE_TEMP && !has_effect( effect_npc_flee_player ) ) {
        set_attitude( NPCATT_NULL );
    }
    regen_ai_cache();
    // Surgery and spellcasting must complete without re-evaluation
    // (they have their own internal state machines).
    if( mind_.activity.id() == ACT_OPERATION || mind_.activity.id() == ACT_SPELLCASTING ) {
        execute_action( npc_player_activity );
        return;
    }
    // Stasis NPCs are completely inert until activated via dialogue.
    if( has_trait( trait_NPC_STASIS ) ) {
        move_pause();
        return;
    }
    item_location held = get_wielded_item();
    if( held && held->has_flag( flag_NPC_THROW_NOW ) && !is_hallucination() ) {
        // Disposing of an already armed explosive cannot depend on having a
        // combat target or on the combat/needs decision chosen this turn.
        npc_attack_throw emergency_throw( *held, nullptr, speed_rating() );
        const npc_attack_rating destination = emergency_throw.evaluate( *this, current_target() );
        if( destination.value() ) {
            emergency_throw.use( *this, destination.target() );
        } else {
            // No unobstructed throw exists. Leave the live item on the map,
            // where the existing explosion-avoidance code can flee from it.
            const character_action_guard lifetime( *this );
            const auto context = get_map().get_context_reference();
            const tripoint_abs_ms origin = pos_abs();
            mod_moves( -100 );
            item dropped = remove_weapon();
            if( context && context->inbounds( origin ) ) {
                context->add_item_or_charges( context->get_bub( origin ), std::move( dropped ) );
            }
        }
        return;
    }
    act_on_danger_assessment();
    // Forage/harvest activities skip BT re-evaluation to prevent backlog
    // flooding, but must yield to danger so the NPC can fight or flee.
    if( mind_.activity.id() == ACT_FORAGE || mind_.activity.id() == ACT_HARVEST ) {
        if( ai_cache.danger <= NPC_DANGER_VERY_LOW ) {
            execute_action( npc_player_activity );
            return;
        }
        cancel_activity();
    }
    npc_action action = npc_undecided;

    const item_location weapon = get_wielded_item();
    static const std::string no_target_str = "none";
    const Creature *target = current_target();
    const std::string &target_name = target != nullptr ? target->disp_name() : no_target_str;
    if( !confident_range_cache ) {
        invalidate_range_cache();
    }
    add_msg_debug( debugmode::DF_NPC, "NPC %s: target = %s, danger = %.1f, range = %d",
                   get_name(), target_name, ai_cache.danger, *confident_range_cache );

    if( debug_mode && debugmode::enabled_filters.count( debugmode::DF_NPC_NEEDS ) ) {
        behavior::character_oracle_t oracle( this );
        behavior::tree bt;
        bt.add( &behavior_node_t_npc_needs.obj() );
        const std::string bt_goal = bt.tick( &oracle );
        const auto saved_needs = needs;
        decide_needs();
        const std::string legacy_top = needs.empty()
                                       ? "need_none" : get_need_str_id( needs[0] );
        needs = saved_needs;
        add_msg_debug( debugmode::DF_NPC_NEEDS,
                       "NPC %s: BT needs goal = %s, legacy = %s",
                       get_name(), bt_goal, legacy_top );
    }

    Character &player_character = get_player_character();
    const Character *leader = is_walking_with() ? follower_leader() : &player_character;
    //faction opinion determines if it should consider you hostile
    if( !is_enemy() && guaranteed_hostile() && sees( here, player_character ) ) {
        if( is_player_ally() ) {
            mutiny();
        }
        add_msg_debug( debugmode::DF_NPC, "NPC %s turning hostile because is guaranteed_hostile()",
                       get_name() );
        if( op_of_u.fear > 10 + personality.aggression + personality.bravery ) {
            set_attitude( NPCATT_FLEE_TEMP );    // We don't want to take u on!
        } else {
            set_attitude( NPCATT_KILL );    // Yeah, we think we could take you!
        }
        // Rebuild cache so danger/target reflect the new attitude.
        regen_ai_cache();
    }

    // Top-level decision BT: evaluate before side-effecting cascade for convergence
    // diagnostic. Placed after regen_ai_cache, act_on_danger_assessment, and
    // guaranteed_hostile attitude mutation so the oracle sees final state.
    std::string bt_decision_goal;
    decision_category bt_decision_cat = decision_category::unmodeled;
    if( debug_mode && debugmode::enabled_filters.count( debugmode::DF_NPC_NEEDS ) ) {
        behavior::character_oracle_t decision_oracle( this );
        behavior::tree decision_tree;
        decision_tree.add( &behavior_node_t_npc_decision.obj() );
        bt_decision_goal = decision_tree.tick( &decision_oracle );
        bt_decision_cat = bt_goal_to_category( bt_decision_goal );
    }

    /* This bypasses the logic to determine the npc action, but this all needs to be rewritten
     * anyway.
     * NPC won't avoid dangerous terrain while accompanying the player inside a vehicle to keep
     * them from inadvertently getting themselves run over and/or cause vehicle related errors.
     * NPCs flee from uncontained fires within 3 tiles
     */
    if( !body_state_.in_vehicle && ( sees_dangerous_field( pos_bub() ) || has_effect( effect_npc_fire_bad ) ) &&
        !has_flag( json_flag_CANNOT_MOVE ) ) {
        if( sees_dangerous_field( pos_bub() ) ) {
            path.clear();
        }
        const tripoint_bub_ms escape_dir = good_escape_direction( sees_dangerous_field( pos_bub() ) );
        if( escape_dir != pos_bub() ) {
            move_to( escape_dir );
            return;
        }
    }

    // TODO: Place player-aiding actions here, with a weight

    /* NPCs are fairly suicidal so at this point we will do a quick check to see if
     * something nasty is going to happen.
     */

    if( !ai_cache.dangerous_explosives.empty() && !has_flag( json_flag_CANNOT_MOVE ) ) {
        action = npc_escape_explosion;
    } else if( is_enemy() && vehicle_danger( avoidance_vehicles_radius ) >= 0 &&
               !has_flag( json_flag_CANNOT_MOVE ) ) {
        // TODO: Think about how this actually needs to work, for now assume flee from player
        ai_cache.target = g->shared_from( player_character );
        action = method_of_fleeing();
    } else if( ( target == &player_character && attitude == NPCATT_FLEE_TEMP ) ||
               has_effect( effect_npc_run_away ) ) {
        if( hp_percentage() > 30 && target && rl_dist( pos_bub(), target->pos_bub() ) <= 1 &&
            !has_flag( json_flag_CANNOT_ATTACK ) ) {
            action = method_of_attack();
        } else if( !has_flag( json_flag_CANNOT_MOVE ) ) {
            action = method_of_fleeing();
        }
    } else if( has_effect( effect_asthma ) && ( has_charges( itype_inhaler, 1 ) ||
            has_charges( itype_oxygen_tank, 1 ) ||
            has_charges( itype_smoxygen_tank, 1 ) ) ) {
        action = npc_heal;
    } else if( !has_flag( json_flag_CANNOT_ATTACK ) &&
               ( target || !ai_cache.hostile_guys.empty() ) &&
               ( action = autonomous_combat_action() ) != npc_undecided ) {
        // Combat support has already spent moves or selected a native activity.
    } else if( target != nullptr && ai_cache.danger > 0 && !has_flag( json_flag_CANNOT_ATTACK ) ) {
        action = method_of_attack();
    } else if( !ai_cache.sound_alerts.empty() && !is_walking_with() &&
               !has_flag( json_flag_CANNOT_MOVE ) ) {
        if( has_trait( trait_IGNORE_SOUND ) ) {
            // Discard alerts and fall through to BT/needs below.
            // Hard-coding npc_return_to_guard_pos here would fight the
            // BT sleep goal when ambient sounds keep refilling the queue.
            ai_cache.sound_alerts.clear();
        } else {
            tripoint_abs_ms cur_s_abs_pos = ai_cache.s_abs_pos;
            if( !ai_cache.guard_pos ) {
                ai_cache.guard_pos = pos_abs();
            }
            if( ai_cache.sound_alerts.size() > 1 ) {
                std::sort( ai_cache.sound_alerts.begin(), ai_cache.sound_alerts.end(),
                           compare_sound_alert );
                if( ai_cache.sound_alerts.size() > 10 ) {
                    ai_cache.sound_alerts.resize( 10 );
                }
            }
            action = npc_investigate_sound;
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
                add_msg_debug( debugmode::DF_NPC, "NPC %s: investigating sound at x(%d) y(%d)", get_name(),
                               ai_cache.s_abs_pos.x(), ai_cache.s_abs_pos.y() );
            }
        }
    }
    if( action == npc_undecided ) {
        // No present danger
        cleanup_on_no_danger();
        action = autonomous_needs_action();
        if( action == npc_undecided && attitude == NPCATT_FOLLOW && !leader ) {
            action = npc_pause;
        }
    }
    if( action == npc_undecided ) {
        // BT evaluates every turn for all NPCs. Committed goals persist
        // until completed or overridden by a higher-priority category
        // (combat > investigation > needs > follow > duty > idle).
        {
            // Save for self-initiated activities that should not change
            // the NPC's attitude/mission (see self_activity in address_needs).
            const npc_attitude saved_att = attitude;
            const npc_mission saved_mis = mission;

            behavior::character_oracle_t oracle( this );
            behavior::tree decision_tree;
            decision_tree.add( &behavior_node_t_npc_decision.obj() );
            auto [new_goal, new_score] = decision_tree.tick_full( &oracle );
            const auto failed_goal = autonomy.failed_actions.find( new_goal );
            if( is_player_ally() && failed_goal != autonomy.failed_actions.end() &&
                failed_goal->second > calendar::turn ) {
                if( ai_cache.committed_goal == new_goal ) {
                    clear_committed_goal();
                }
                new_goal = "idle";
                new_score = 0.0f;
            }

            // Goal commitment: prevent flip-flopping between goals.
            std::string &committed = ai_cache.committed_goal;
            if( !committed.empty() ) {
                // Check if committed goal is completed.
                bool completed_goal = false;
                if( committed == "return_to_guard_pos" ) {
                    std::optional<tripoint_abs_ms> gp = get_effective_guard_pos();
                    completed_goal = gp && pos_abs() == *gp;
                } else if( committed == "hold_position" ) {
                    // Persists only while BT keeps returning hold_position.
                    // Off-shift (BT returns idle) or displaced (return_to_guard_pos):
                    // the commitment clears and the fresh goal takes over.
                    completed_goal = ( new_goal != "hold_position" );
                } else if( committed == "follow_player" ) {
                    completed_goal = !leader ||
                                     ( rl_dist( pos_bub(), leader->pos_bub() ) <= follow_distance() &&
                                       posz() == leader->posz() );
                    if( !completed_goal ) {
                        completed_goal = ( new_goal != "follow_player" );
                    }
                } else if( committed == "follow_embarked" ) {
                    completed_goal = ( new_goal != "follow_embarked" );
                } else if( committed == "goto_ordered_position" ) {
                    completed_goal = !goto_to_this_pos || pos_abs() == *goto_to_this_pos;
                    if( !completed_goal ) {
                        completed_goal = ( new_goal != "goto_ordered_position" );
                    }
                } else if( auto gid = goal_id_for( committed ); gid ) {
                    behavior::character_oracle_t oracle( this );
                    bool satisfied = false;
                    switch( *gid ) {
                        case need_goal_id::eat_food:
                            satisfied = oracle.needs_food_badly( "" ) != behavior::status_t::running;
                            break;
                        case need_goal_id::drink_water:
                            satisfied = oracle.needs_water_badly( "" ) != behavior::status_t::running;
                            break;
                        case need_goal_id::seek_warmth:
                            satisfied = oracle.needs_warmth_badly( "" ) != behavior::status_t::running;
                            break;
                        case need_goal_id::go_to_sleep:
                            // Sleep completes when actually asleep, sleepiness
                            // drops below threshold, or a DIFFERENT category
                            // goal takes priority (e.g., duty at shift start).
                            // Same-category changes use executor preemption
                            // (holding state), not completion.
                            satisfied = has_effect( effect_sleep ) ||
                                        oracle.needs_sleep_badly( "" ) != behavior::status_t::running;
                            if( !satisfied && new_goal != committed ) {
                                decision_category nc = bt_goal_to_category( new_goal );
                                decision_category oc = bt_goal_to_category( committed );
                                if( nc != oc ) {
                                    satisfied = true;
                                }
                            }
                            break;
                    }
                    bool exec_impossible = plan_for( *gid ).last_result == need_result::impossible;
                    completed_goal = satisfied || exec_impossible;
                    if( completed_goal ) {
                        clear_need_state( *gid );
                        if( *gid == need_goal_id::go_to_sleep ) {
                            remove_effect( effect_lying_down );
                        }
                    }
                } else if( committed == "start_fire" ) {
                    // Legacy warmth fallback: no executor, completes via
                    // BT-fallthrough (fire lit and warmth resolves, or
                    // predicate fails and BT picks something else).
                    behavior::character_oracle_t oracle( this );
                    bool satisfied = oracle.needs_warmth_badly( "" ) != behavior::status_t::running;
                    completed_goal = satisfied || ( new_goal != committed );
                } else if( committed == "camp_work" ) {
                    completed_goal = ( new_goal != "camp_work" );
                } else if( committed == "return_to_camp" ) {
                    completed_goal = ( new_goal != "return_to_camp" );
                } else if( committed == "free_time" ) {
                    completed_goal = ( new_goal != "free_time" );
                }
                if( completed_goal ) {
                    committed.clear();
                } else {
                    // Override only if new goal is strictly higher priority.
                    decision_category new_cat = bt_goal_to_category( new_goal );
                    decision_category old_cat = bt_goal_to_category( committed );
                    if( new_cat < old_cat ) {
                        // Clear stale plan when overridden by higher priority.
                        if( auto old_gid = goal_id_for( committed ); old_gid ) {
                            clear_need_state( *old_gid );
                        }
                        committed = new_goal;
                    } else if( new_cat == old_cat && new_cat == decision_category::needs ) {
                        // Same-category preemption for executor needs.
                        auto committed_gid = goal_id_for( committed );
                        auto new_gid = goal_id_for( new_goal );
                        if( committed_gid && new_gid && *committed_gid != *new_gid ) {
                            const need_result committed_state =
                                plan_for( *committed_gid ).last_result;
                            const float committed_urgency =
                                current_need_urgency( *committed_gid );
                            static constexpr float preempt_margin = 0.15f;
                            static constexpr float critical_threshold = 0.75f;
                            bool allow = false;
                            if( committed_state == need_result::holding ) {
                                allow = ( new_score > committed_urgency + preempt_margin );
                            } else if( committed_state == need_result::blocked ||
                                       committed_state == need_result::deferred ) {
                                allow = ( new_score > committed_urgency + preempt_margin * 2 ) ||
                                        ( new_score > critical_threshold &&
                                          new_score > committed_urgency );
                            } else if( committed_state == need_result::progressed ) {
                                // Hardest to preempt: the plan is actively working.
                                // Allow with a large margin, or when the new need
                                // crosses a critical survival threshold.
                                allow = ( new_score > committed_urgency + preempt_margin * 3 ) ||
                                        ( new_score > critical_threshold &&
                                          new_score > committed_urgency );
                            }
                            if( allow ) {
                                clear_need_state( *committed_gid );
                                // If preempting go_to_sleep, cancel lying_down
                                // so process_one_effect doesn't re-trigger
                                // can_sleep() -> fall_asleep() each turn.
                                if( *committed_gid == need_goal_id::go_to_sleep ) {
                                    remove_effect( effect_lying_down );
                                }
                                committed = new_goal;
                            } else {
                                new_goal = committed;
                            }
                        } else {
                            new_goal = committed;
                        }
                    } else {
                        new_goal = committed;
                    }
                }
            } else if( new_goal != "idle" ) {
                committed = new_goal;
            }

            // Dispatch based on the (possibly committed) goal.
            if( new_goal == "return_to_guard_pos" ) {
                if( !ai_cache.guard_pos ) {
                    ai_cache.guard_pos = get_effective_guard_pos();
                }
                action = npc_return_to_guard_pos;
            } else if( new_goal == "follow_player" ) {
                action = npc_follow_player;
            } else if( new_goal == "follow_embarked" ) {
                action = npc_follow_embarked;
                path.clear();
            } else if( new_goal == "goto_ordered_position" ) {
                action = npc_goto_to_this_pos;
            } else if( new_goal == "hold_position" ) {
                action = address_needs( NPC_DANGER_VERY_LOW + 1 );
                if( action == npc_undecided ) {
                    // Otherwise legacy cascade overrides BT's duty decision.
                    action = npc_pause;
                }
            } else if( new_goal == "camp_work" ) {
                last_job_scan = calendar::turn;
                if( find_job_to_perform() ) {
                    action = npc_player_activity;
                } else {
                    action = npc_worker_downtime;
                }
            } else if( new_goal == "return_to_camp" ) {
                if( assigned_camp ) {
                    goal = *assigned_camp;
                    tripoint_abs_omt surface = pos_abs_omt();
                    surface.z() = 0;
                    mind_.omt_path = overmap_buffer.get_travel_path( surface, *assigned_camp,
                        overmap_path_params::for_npc() ).points;
                }
                action = npc_goto_destination;
            } else if( new_goal == "free_time" ) {
                action = address_needs();
                if( action == npc_undecided ) {
                    action = npc_worker_downtime;
                }
            } else if( new_goal == "idle" ) {
                if( guard_pos && is_guarding() ) {
                    // Persistent duty post: stay put, tend minor needs.
                    // Only for NPCs actively on guard mission, not NPCs
                    // with stale guard_pos from a previous assignment.
                    action = address_needs( NPC_DANGER_VERY_LOW + 1 );
                    if( action == npc_undecided ) {
                        action = npc_pause;
                    }
                } else if( ai_cache.guard_pos && !guard_pos ) {
                    // Temp anchor (sound investigation): return to origin.
                    // Excluded when guard_pos is set -- that means
                    // ai_cache was filled from a stale persistent post.
                    action = npc_return_to_guard_pos;
                } else {
                    // No anchor. Run address_needs so the legacy sleep/eat/drink
                    // paths still work (the BT may have returned idle because a
                    // predicate like can_sleep failed, but address_needs has its
                    // own fallback logic like lying_down on meth).
                    action = address_needs();
                }
            } else if( is_executor_goal( new_goal ) ) {
                const need_result result = execute_need_goal( new_goal );
                if( result == need_result::progressed && mind_.activity ) {
                    // Undo attitude/mission change from assign_activity.
                    attitude = saved_att;
                    mission = saved_mis;
                    action = npc_player_activity;
                } else if( result == need_result::progressed ||
                           result == need_result::satisfied ) {
                    action = npc_noop;
                } else if( result == need_result::impossible ) {
                    // Clear the plan but preserve failed-target history
                    // so the same bad target is not reacquired next tick.
                    // Failed targets clear naturally on satisfaction or
                    // when all candidates are exhausted.
                    if( auto gid = goal_id_for( new_goal ); gid ) {
                        plan_for( *gid ).clear();
                    }
                    committed.clear();
                    action = npc_undecided;
                } else {
                    // blocked/deferred: pause this turn, don't yield to follow/goto
                    // which would pull the NPC away and cause oscillation
                    action = npc_pause;
                }
            } else {
                // Non-executor needs goal. Legacy address_needs fallback.
                action = address_needs();
            }

            // Debug: executor state for needs goals.
            if( auto dbg_gid = goal_id_for( new_goal ); dbg_gid ) {
                const need_plan &np = plan_for( *dbg_gid );
                static const std::array<const char *, 7> result_names = {{
                        "idle", "progressed", "satisfied", "holding",
                        "blocked", "deferred", "impossible"
                    }
                };
                add_msg_debug( debugmode::DF_NPC_NEEDS,
                               "NPC %s: %s target=%s result=%s no_progress=%d",
                               get_name(), new_goal,
                               np.active() ? np.target.to_string_writable().c_str() : "none",
                               result_names[static_cast<int>( np.last_result )],
                               np.no_progress_turns );
            }
        }
        ccb::internal::npc_split::print_action( "address_needs %s", action );

        if( action == npc_undecided ) {
            action = address_player();
            ccb::internal::npc_split::print_action( "address_player %s", action );
        }
    }

    if( action == npc_undecided && attitude == NPCATT_ACTIVITY && !has_flag( json_flag_CANNOT_MOVE ) ) {
        if( ccb::domains::character::has_stashed_activity( *this ) ) {
            if( !ccb::domains::character::check_outbounds_activity( *this,  ccb::domains::character::get_stashed_activity( *this ), true ) ) {
                add_msg_debug( debugmode::DF_NPC, "npc %s restored stashed activity, moves=%d",
                               get_name(), get_moves() );
                ccb::domains::character::assign_stashed_activity( *this );
            } else {
                add_msg_debug( debugmode::DF_NPC, "npc %s stashed activity still out of bounds",
                               get_name() );
                // wait a turn, because next turn, the object of our activity
                // may have been loaded in.
                set_moves( 0 );
            }
            return;
        }
        std::vector<tripoint_bub_ms> activity_route = ccb::domains::character::get_auto_move_route( *this );
        if( !activity_route.empty() && !has_destination_activity() ) {
            tripoint_bub_ms final_destination;
            if( mind_.destination_point ) {
                final_destination = here.get_bub( *mind_.destination_point );
            } else {
                final_destination = activity_route.back();
            }
            update_path( final_destination );
            if( !path.empty() ) {
                move_to_next();
                return;
            }
        }
        if( has_destination_activity() ) {
            ccb::domains::character::start_destination_activity( *this );
            action = npc_player_activity;
        } else if( has_player_activity() ) {
            action = npc_player_activity;
        }
    }
    if( action == npc_undecided ) {
        // an interrupted activity can cause this situation. stops allied NPCs zooming off
        // like random NPCs
        if( attitude == NPCATT_ACTIVITY && !mind_.activity ) {
            revert_after_activity();
            if( is_ally( player_character ) && !assigned_camp ) {
                attitude = NPCATT_FOLLOW;
                mission = NPC_MISSION_NULL;
            }
        }
        if( assigned_camp && mission != NPC_MISSION_CAMP_RESIDENT &&
            !guard_pos && attitude != NPCATT_ACTIVITY ) {
            if( has_job() && calendar::once_every( 10_minutes ) && find_job_to_perform() ) {
                action = npc_player_activity;
            } else {
                action = npc_worker_downtime;
                goal = pos_abs_omt();
            }
        }
        if( is_stationary( true ) && !assigned_camp && !has_flag( json_flag_CANNOT_MOVE ) ) {
            // if we're in a vehicle, stay in the vehicle
            if( body_state_.in_vehicle ) {
                action = npc_pause;
                goal = pos_abs_omt();
            } else {
                action = goal == pos_abs_omt() ?  npc_pause : npc_goto_destination;
            }
        } else if( has_new_items && scan_new_items() ) {
            return;
        } else if( !fetching_item ) {
            find_item();
            ccb::internal::npc_split::print_action( "find_item %s", action );
        } else if( assigned_camp ) {
            // this should be covered above, but justincase to stop them zooming away.
            action = npc_pause;
        }

        if( fetching_item ) {
            // Set to true if find_item() found something
            action = npc_pickup;
        }
        // Friendly NPCs who are followers/ doing tasks for the player should never get here.
        // This will revert them to a dynamic NPC state.
        if( action == npc_undecided ) {
            // Do our long-term action
            action = long_term_goal_action();
            ccb::internal::npc_split::print_action( "long_term_goal_action %s", action );
        }
    }

    /* Idle follower (close-follow standing still, or riding shotgun in the
     * player's vehicle) should engage nearby targets instead of standing
     * around. Gate on passive actions so flee / heal / escape decisions
     * taken earlier this turn are not overridden.
     */
    const auto is_passive_follow_action = []( npc_action a ) {
        switch( a ) {
            case npc_undecided:
            case npc_pause:
            case npc_noop:
            case npc_follow_player:
            case npc_follow_embarked:
                return true;
            default:
                return false;
        }
    };
    if( leader && ai_cache.danger > 0 && target != nullptr &&
        is_passive_follow_action( action ) && !has_flag( json_flag_CANNOT_ATTACK ) ) {
        bool engage = false;
        if( leader->body_state().in_vehicle && body_state_.in_vehicle && is_walking_with() ) {
            // Both must occupy the same vehicle; player in a different vehicle
            // does not justify forcing combat.
            const optional_vpart_position pvp = here.veh_at( leader->pos_bub() );
            const optional_vpart_position nvp = here.veh_at( pos_bub() );
            engage = pvp && nvp && &pvp->vehicle() == &nvp->vehicle();
        } else if( !leader->body_state().in_vehicle && is_following() ) {
            // is_following() excludes LEAD: leaders do not get pulled into
            // close-follow combat. follow_distance() is the rule-driven radius.
            engage = rl_dist( pos_bub(), leader->pos_bub() ) <= follow_distance() ||
                     posz() != leader->posz();
        }
        if( engage ) {
            action = method_of_attack();
        }
    }

    add_msg_debug( debugmode::DF_NPC, "%s chose action %s.", get_name(),
                   ccb::internal::npc_split::npc_action_name( action ) );

    if( !bt_decision_goal.empty() ) {
        decision_category cascade_cat = cascade_action_to_category( action );
        add_msg_debug( debugmode::DF_NPC_NEEDS,
                       "NPC %s: BT=%s(%s) cascade=%s(%s) %s",
                       get_name(),
                       category_name( bt_decision_cat ), bt_decision_goal,
                       category_name( cascade_cat ), ccb::internal::npc_split::npc_action_name( action ),
                       classify_comparison( bt_decision_cat, cascade_cat ) );
    }

    if( ( action == npc_look_for_player || action == npc_pause ) &&
        autonomous_follow_maintenance() ) {
        return;
    }
    execute_action( action );
}
