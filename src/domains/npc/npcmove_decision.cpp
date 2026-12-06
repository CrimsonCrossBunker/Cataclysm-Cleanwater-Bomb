#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_npc_fire_bad( "npc_fire_bad" );
static const efftype_id effect_npc_run_away( "npc_run_away" );

const char *category_name( decision_category cat )
{
    switch( cat ) {
        case decision_category::combat:
            return "combat";
        case decision_category::investigate:
            return "investigate";
        case decision_category::needs:
            return "needs";
        case decision_category::follow:
            return "follow";
        case decision_category::order:
            return "order";
        case decision_category::duty:
            return "duty";
        case decision_category::camp_work:
            return "camp_work";
        case decision_category::camp_travel:
            return "camp_travel";
        case decision_category::free_time:
            return "free_time";
        case decision_category::idle:
            return "idle";
        case decision_category::unmodeled:
            return "unmodeled";
    }
    return "unmodeled";
}

decision_category bt_goal_to_category( const std::string &goal )
{
    if( goal == "fight" || goal == "flee" ) {
        return decision_category::combat;
    }
    if( goal == "investigate_sound" ) {
        return decision_category::investigate;
    }
    if( goal == "drink_water" || goal == "eat_food" || goal == "go_to_sleep" ||
        goal == "start_fire" || goal == "seek_warmth" ) {
        return decision_category::needs;
    }
    if( goal == "follow_player" || goal == "follow_embarked" ) {
        return decision_category::follow;
    }
    if( goal == "goto_ordered_position" ) {
        return decision_category::order;
    }
    if( goal == "return_to_guard_pos" || goal == "hold_position" ) {
        return decision_category::duty;
    }
    if( goal == "camp_work" ) {
        return decision_category::camp_work;
    }
    if( goal == "return_to_camp" ) {
        return decision_category::camp_travel;
    }
    if( goal == "free_time" ) {
        return decision_category::free_time;
    }
    if( goal == "idle" ) {
        return decision_category::idle;
    }
    return decision_category::unmodeled;
}

const char *classify_comparison( decision_category bt, decision_category cascade )
{
    if( bt == decision_category::unmodeled || cascade == decision_category::unmodeled ) {
        return "unmodeled";
    }
    return bt == cascade ? "converged" : "DIVERGED";
}

static bool has_combat_action_window( const npc &who, const npc_short_term_cache &cache,
                                      const Creature &target, int move_cost )
{
    const ccb::sim::WorldRuntime *const rt = who.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    const tripoint_bub_ms here_pos = who.pos_bub( here );
    const int own_speed = who.get_speed();
    const auto safe_from = [&]( const Creature & enemy ) {
        const int distance = rl_dist( who.pos_abs(), enemy.pos_abs() );
        const int enemy_speed = enemy.get_speed();
        if( distance <= 2 || own_speed <= 0 || enemy_speed <= 0 || move_cost <= 0 ) {
            return false;
        }
        const tripoint_bub_ms enemy_pos = enemy.pos_bub( here );
        if( enemy.has_flag( mon_flag_RANGED_ATTACKER ) && here.sees( enemy_pos, here_pos, -1 ) ) {
            return false;
        }
        if( const Character *shooter = enemy.as_character() ) {
            const item_location gun = shooter->get_wielded_item();
            if( gun && gun->is_gun() && ccb::domains::items::ammo_sufficient( *(gun),  shooter ) &&
                here.sees( enemy_pos, here_pos, ccb::domains::items::gun_range( *(gun),  shooter ) ) ) {
                return false;
            }
        }
        // Leave two tiles of separation and enough moves to react on the next turn.
        return static_cast<std::int64_t>( distance - 2 ) * 100 * own_speed >
               ( static_cast<std::int64_t>( move_cost ) + own_speed ) * enemy_speed;
    };
    return safe_from( target ) &&
           std::none_of( cache.hostile_guys.begin(), cache.hostile_guys.end(),
    [&]( const auto & entry ) {
        const auto enemy = entry.lock();
        return enemy && enemy.get() != &target && !enemy->is_dead_state() && !safe_from( *enemy );
    } );
}

static npc_action choose_combat_self_care( npc &who, npc_short_term_cache &cache,
        const Creature &target )
{
    if( who.get_attitude() != NPCATT_FOLLOW || !who.is_player_ally() ||
        who.has_native_player_control() || who.is_hallucination() || who.mind().activity ||
        who.body_state().in_vehicle || who.is_mounted() || who.is_underwater() ||
        who.has_effect( effect_npc_fire_bad ) || !cache.dangerous_explosives.empty() ) {
        return npc_undecided;
    }
    const ccb::sim::WorldRuntime *const rt = who.world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( here.dangerous_field_at( who.pos_bub() ) || rl_dist( who.pos_abs(), target.pos_abs() ) <= 2 ) {
        return npc_undecided;
    }

    healing_options urgent;
    urgent.bleed = who.has_effect( effect_bleed );
    urgent.bandage = !urgent.bleed && who.hp_percentage() < 35 &&
                     who.patient_assessment( who ).bandage;
    if( urgent.any_true() ) {
        const item &medicine = who.get_healing_item( urgent );
        const use_function *use = medicine.is_null() ? nullptr : medicine.get_use( "heal" );
        const iuse_actor *healing = use ? use->get_actor_ptr() : nullptr;
        if( healing && healing->is_healing_actor() && !medicine.is_filthy() &&
            craft_reservation::usable_by_automation( who.world(), medicine ) &&
            ccb::domains::items::ammo_sufficient( medicine,  &who ) &&
            ( !urgent.bleed || healing->healing_stopbleed_level( who ) > 0 ) &&
            has_combat_action_window( who, cache, target, healing->healing_action_cost( who ) ) ) {
            cache.can_heal = urgent;
            return npc_heal;
        }
    }

    if( !who.rules.has_flag( ally_rule::use_guns ) ||
        who.rules.has_flag( ally_rule::forbid_engage ) ||
        who.rules.engagement == combat_engagement::NONE ) {
        return npc_undecided;
    }
    const item_location weapon = who.get_wielded_item();
    if( !weapon || !weapon->is_gun() || weapon->ammo_remaining() != 0 ||
        ccb::domains::items::ammo_sufficient( *(weapon),  &who ) ||
        ( who.rules.has_flag( ally_rule::use_silent ) && !ccb::domains::items::is_silent( *(weapon) ) ) ||
        !craft_reservation::usable_by_automation( who.world(), *weapon ) ||
        !ccb::domains::character::can_reload( who,  *weapon ) ) {
        return npc_undecided;
    }

    const item::reload_option reload = who.select_ammo( weapon );
    if( !reload || !reload.ammo.held_by( who ) ) {
        return npc_undecided;
    }
    const int move_cost = std::max( reload.moves(),
                                    ccb::domains::character::item_reload_cost( who,  *weapon, *reload.ammo, reload.qty() ) );
    return has_combat_action_window( who, cache, target, move_cost ) ? npc_reload : npc_undecided;
}

npc_action npc::method_of_fleeing()
{
    if( body_state_.in_vehicle ) {
        return npc_undecided;
    }
    return npc_flee;
}

static npc_action choose_separated_follower_needs_action(
    npc &who, const Character *leader, const map *here, npc_short_term_cache &cache )
{
    std::vector<std::pair<float, std::string>> choices;
    behavior::character_oracle_t oracle( &who );
    if( ccb::domains::character::needs_food( who ) &&
        who.get_thirst() > ccb::internal::npc_split::NPC_THIRST_CONSUME ) {
        choices.emplace_back( who.current_need_urgency( npc::need_goal_id::drink_water ), "drink" );
    }
    if( ccb::domains::character::needs_food( who ) &&
        ( who.get_hunger() > ccb::internal::npc_split::NPC_HUNGER_CONSUME ||
          oracle.needs_food_badly( "" ) == behavior::status_t::running ) ) {
        choices.emplace_back( who.current_need_urgency( npc::need_goal_id::eat_food ), "eat" );
    }
    if( oracle.needs_warmth_badly( "" ) == behavior::status_t::running ) {
        choices.emplace_back( who.current_need_urgency( npc::need_goal_id::seek_warmth ), "warmth" );
    }
    const healing_options treatment = who.has_healing_options( who.patient_assessment( who ) );
    if( treatment.any_true() ) {
        const item &medical = who.get_healing_item( treatment );
        if( !medical.is_null() && !medical.is_filthy() &&
            medical.is_owned_by( who, true ) &&
            craft_reservation::usable_by_automation( who.world(), medical ) &&
            ccb::domains::items::ammo_sufficient( medical, &who ) ) {
            choices.emplace_back( who.autonomous_care_priority( who ) / 1000.0f, "heal" );
        }
    }
    std::stable_sort( choices.begin(), choices.end(), []( const auto & a, const auto & b ) {
        return a.first > b.first;
    } );
    for( const auto &choice : choices ) {
        if( choice.second == "heal" ) {
            cache.can_heal = treatment;
            who.autonomy.reason = _( "Treating my injuries before rejoining the team." );
            return npc_heal;
        }
        if( ( choice.second == "drink" && who.consume_food( npc::consume_filter::drink_only ) ) ||
            ( choice.second == "eat" && who.consume_food( npc::consume_filter::food_only ) ) ||
            ( choice.second == "warmth" && who.wear_warmest_item() ) ) {
            who.autonomy.reason = _( "Using carried supplies before rejoining the team." );
            return npc_noop;
        }
    }
    if( leader && !who.rules.has_flag( ally_rule::hold_the_line ) &&
        who.rules.engagement != combat_engagement::NO_MOVE &&
        who.rules.engagement != combat_engagement::FREE_FIRE ) {
        who.autonomy.reason = _( "Rejoining the team before searching for more supplies." );
        if( !who.sees( *here, *leader ) ) {
            return npc_look_for_player;
        }
        return leader->body_state().in_vehicle ? npc_follow_embarked : npc_follow_player;
    }
    return npc_undecided;
}

npc_action npc::autonomous_needs_action()
{
    if( !is_player_ally() || attitude != NPCATT_FOLLOW || mind_.activity || in_sleep_state() ||
        body_state_.in_vehicle || !is_safe() || is_hallucination() ||
        sees_dangerous_field( pos_bub() ) || !ai_cache.dangerous_explosives.empty() ) {
        return npc_undecided;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr );
    const Character *leader = follower_leader();
    const map *here = nullptr;
    if( leader != nullptr ) {
        cata_assert( rt->active_map_context() != nullptr );
        here = &rt->current_map();
    }
    const bool together = leader && leader->posz() == posz() && sees( *here, *leader ) &&
                          rl_dist( pos_bub(), leader->pos_bub() ) <= 6;
    // Separated followers may care for themselves, but must not start an external scavenging trip.
    if( !together ) {
        return choose_separated_follower_needs_action( *this, leader, here, ai_cache );
    }
    behavior::character_oracle_t oracle( this );
    std::vector<std::pair<float, std::string>> choices;
    const auto add_need = [&]( const char *goal, need_goal_id id, bool needed ) {
        if( needed ) {
            choices.emplace_back( autonomous_decision_score( goal, current_need_urgency( id ) ), goal );
        }
    };
    add_need( "drink_water", need_goal_id::drink_water,
              ccb::domains::character::needs_food( *this ) && get_thirst() > ccb::internal::npc_split::NPC_THIRST_CONSUME );
    add_need( "eat_food", need_goal_id::eat_food, ccb::domains::character::needs_food( *this ) &&
              ( get_hunger() > ccb::internal::npc_split::NPC_HUNGER_CONSUME ||
                oracle.needs_food_badly( "" ) == behavior::status_t::running ) );
    add_need( "seek_warmth", need_goal_id::seek_warmth,
              oracle.needs_warmth_badly( "" ) == behavior::status_t::running );
    const bool may_sleep = rules.has_flag( ally_rule::allow_sleep ) ||
                           leader->in_sleep_state() ||
                           get_sleepiness() > sleepiness_levels::MASSIVE_SLEEPINESS;
    add_need( "go_to_sleep", need_goal_id::go_to_sleep, may_sleep &&
              oracle.can_sleep( "" ) == behavior::status_t::running );
    Character *patient = autonomous_triage_patient();
    if( patient ) {
        choices.emplace_back( autonomous_decision_score( "treat_injury",
                autonomous_care_priority( *patient ) / 1000.0 ), "treat_injury" );
    }
    std::stable_sort( choices.begin(), choices.end(), []( const auto & a, const auto & b ) {
        return a.first > b.first;
    } );
    bool holding = false;
    for( const auto &choice : choices ) {
        const std::string &goal = choice.second;
        if( choice.first < 0 ) {
            continue;
        }
        if( goal == "treat_injury" ) {
            autonomous_decision_result( goal, true );
            fetching_item = false;
            wanted_item = {};
            autonomy.reason = patient == this ? _( "Treating my injuries before routine duties." ) :
                              _( "Helping the teammate with the most urgent treatable injuries." );
            if( patient == this ) {
                return npc_heal;
            }
            cata_assert( rt->creatures() != nullptr );
            ai_cache.ally = rt->creatures()->shared_from<Creature>( *patient );
            autonomy.rescue_patient = patient->getID();
            autonomy.rescue_until = calendar::now( world() ) + 5_seconds;
            return npc_heal_player;
        }
        const npc_attitude saved_attitude = attitude;
        const npc_mission saved_mission = mission;
        const int before_moves = get_moves();
        const tripoint_bub_ms before_position = pos_bub();
        const need_result result = execute_need_goal( goal );
        // Self-initiated survival activities must not become player-assigned jobs.
        attitude = saved_attitude;
        mission = saved_mission;
        const bool acted = get_moves() < before_moves || pos_bub() != before_position ||
                           mind_.activity || in_sleep_state();
        if( result == need_result::progressed || result == need_result::satisfied || acted ) {
            autonomous_decision_result( goal, true );
            if( result == need_result::satisfied ) {
                autonomy.decision.clear();
            }
            fetching_item = false;
            wanted_item = {};
            ai_cache.committed_goal = result == need_result::satisfied ? "" : goal;
            if( goal == "drink_water" ) {
                autonomy.reason = _( "Finding safe drinking water and staying hydrated." );
            } else if( goal == "eat_food" ) {
                autonomy.reason = _( "Finding food before returning to routine duties." );
            } else if( goal == "seek_warmth" ) {
                autonomy.reason = _( "Getting warm clothing or shelter before continuing." );
            } else {
                autonomy.reason = _( "Resting in a suitable nearby place." );
            }
            if( mind_.activity ) {
                return npc_player_activity;
            }
            return get_moves() < before_moves || pos_bub() != before_position ? npc_noop : npc_pause;
        }
        if( result == need_result::holding ) {
            holding = true;
        }
        if( result == need_result::blocked || result == need_result::impossible ||
            result == need_result::idle ) {
            autonomous_decision_result( goal, false );
        }
        // A missing or blocked resource must not starve other independent needs.
    }
    return holding ? npc_pause : npc_undecided;
}

npc_action npc::autonomous_combat_action()
{
    if( !is_player_ally() || has_native_player_control() || is_hallucination() ||
        body_state_.in_vehicle || is_mounted() || is_underwater() || mind_.activity ||
        has_effect( effect_npc_fire_bad ) || !ai_cache.dangerous_explosives.empty() ||
        sees_dangerous_field( pos_bub() ) || ( !current_target() && ai_cache.hostile_guys.empty() ) ) {
        return npc_undecided;
    }
    shared_ptr_fast<Creature> nearest_threat;
    const Creature *threat = current_target();
    if( !threat ) {
        for( const auto &enemy : ai_cache.hostile_guys ) {
            const auto candidate = enemy.lock();
            if( candidate && !candidate->is_dead_state() &&
                ( !nearest_threat || rl_dist( pos_abs(), candidate->pos_abs() ) <
                  rl_dist( pos_abs(), nearest_threat->pos_abs() ) ) ) {
                nearest_threat = candidate;
            }
        }
        threat = nearest_threat.get();
    }
    if( !threat ) {
        return npc_undecided;
    }
    const npc_action recovery = choose_combat_self_care( *this, ai_cache, *threat );
    if( recovery != npc_undecided ) {
        return recovery;
    }
    const auto treatment_window = [this]( int approach_moves, int approach_tiles = 0 ) {
        item &medical = get_healing_item( ai_cache.can_heal );
        if( medical.is_null() || medical.is_filthy() ||
            !craft_reservation::usable_by_automation( world(), medical ) ||
            !ccb::domains::items::ammo_sufficient( medical,  this ) ) {
            return false;
        }
        const use_function *use = medical.get_use( "heal" );
        const iuse_actor *healing = use ? use->get_actor_ptr() : nullptr;
        return healing && healing->is_healing_actor() &&
               autonomous_action_window( healing->healing_action_cost( *this ) + approach_moves, approach_tiles );
    };
    shared_ptr_fast<Creature> rescue;
    character_id rescue_id;
    healing_options rescue_options;
    rescue_options.clear_all();
    int rescue_score = 0;
    const ccb::sim::WorldRuntime *const rt = world();
    const map *here = nullptr;
    if( !ai_cache.friends.empty() ) {
        cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
        here = &rt->current_map();
    }
    for( const auto &friend_ref : ai_cache.friends ) {
        const auto friend_ptr = friend_ref.lock();
        Character *patient = friend_ptr ? dynamic_cast<Character *>( friend_ptr.get() ) : nullptr;
        if( !patient || patient == this || !is_autonomy_teammate( *patient ) || patient->is_dead_state() ||
            patient->body_state().in_vehicle || patient->posz() != posz() || !sees( *here, *patient ) ||
            rl_dist( pos_bub(), patient->pos_bub() ) > 3 ||
            is_no_go_position( patient->pos_abs() ) || sees_dangerous_field( patient->pos_bub() ) ) {
            continue;
        }
        const healing_options need = patient_assessment( *patient );
        const int priority = autonomous_care_priority( *patient );
        if( priority < 750 || priority * 10 <= rescue_score ) {
            continue;
        }
        if( autonomous_patient_reserved( *patient ) ) {
            continue;
        }
        ai_cache.can_heal = has_healing_options( need );
        if( !ai_cache.can_heal.any_true() ) {
            continue;
        }
        const auto previous_path = path;
        const bool reachable = autonomous_patient_route( *patient );
        const int approach = reachable ? static_cast<int>( path.size() ) : 0;
        path = previous_path;
        if( !reachable ) {
            continue;
        }
        const int approach_moves = approach * 200;
        const int score = priority * 10 - approach;
        if( treatment_window( approach_moves, approach ) && score > rescue_score ) {
            rescue = friend_ptr;
            rescue_id = patient->getID();
            rescue_options = ai_cache.can_heal;
            rescue_score = score;
        }
    }
    if( rescue ) {
        ai_cache.ally = rescue;
        ai_cache.can_heal = rescue_options;
        autonomy.rescue_patient = rescue_id;
        const time_point now = calendar::now( world() );
        autonomy.rescue_until = now + 5_seconds;
        autonomy.recovering_until = now + 10_seconds;
        autonomy.reason = _( "Treating a critically injured teammate while there is time." );
        return npc_heal_player;
    }
    if( autonomous_carried_weapon_step() || autonomous_reload_step() ||
        autonomous_weapon_step() ) {
        return npc_noop;
    }
    return npc_undecided;
}

npc_action npc::method_of_attack()
{
    Creature *critter = current_target();
    if( critter == nullptr ) {
        // This function shouldn't be called...
        debugmsg( "Ran npc::method_of_attack without a target!" );
        return npc_pause;
    }

    if( is_player_ally() ) {
        autonomy.reason = _( "Engaging the current threat." );
    }
    if( !has_effect( effect_npc_run_away ) && autonomous_tactical_step() ) {
        return npc_noop;
    }
    // if there's enough of a threat to be here, power up the combat CBMs and any combat items.
    prepare_for_combat();

    evaluate_best_attack( critter );

    std::optional<int> potential = ai_cache.current_attack_evaluation.value();
    if( potential && *potential > 0 ) {
        return npc_do_attack;
    } else {
        add_msg_debug( debugmode::debug_filter::DF_NPC, "%s can't figure out what to do", disp_name() );
        return npc_undecided;
    }
}

void npc::evaluate_best_attack( const Creature *target )
{
    std::shared_ptr<npc_attack> best_attack;
    npc_attack_rating best_evaluated_attack;
    // item's name is only built when the debug message is logged
    const auto compare = [&best_attack, &best_evaluated_attack, this, &target]
    ( const std::shared_ptr<npc_attack> &potential_attack, const char *kind, const item * it ) {
        const npc_attack_rating evaluated = potential_attack->evaluate( *this, target );
        if( evaluated.value() ) {
            add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s: Item %s%s has effectiveness %d",
                           this->get_name(), kind, it ? it->display_name() : std::string(),
                           *evaluated.value() );
            if( evaluated > best_evaluated_attack ) {
                best_attack = potential_attack;
                best_evaluated_attack = evaluated;
            }
        }
    };

    // punching things is always available
    compare( std::make_shared<npc_attack_melee>( null_item_reference() ), "barehanded", nullptr );
    // evaluate_best_weapon walks the whole inventory, so per-candidate call would be quadratic
    const item *best_weapon = evaluate_best_weapon();
    const float own_speed_rating = speed_rating();
    // identical items rate the same, so only the first of each is scored
    std::unordered_map<itype_id, std::vector<const item *>> scored;
    visit_items( [&compare, this, best_weapon, own_speed_rating, &scored]( item * it, item * ) {
        if( craft_reservation::contains_reserved( world(), *it ) ) {
            return VisitResponse::SKIP;
        }
        // wielding changes the ratings, and best weapon mustn't be swapped for a copy
        if( it != best_weapon && !is_wielding( *it ) ) {
            std::vector<const item *> &same_type = scored[it->typeId()];
            for( const item *other : same_type ) {
                if( it->stacks_with( *other ) ) {
                    return VisitResponse::NEXT;
                }
            }
            same_type.push_back( it );
        }
        if( can_wield( *it ).success() ) {
            // you can theoretically melee with anything.
            compare( std::make_shared<npc_attack_melee>( *it ), "(as MELEE) ", it );
            if( !is_wielding( *it ) || !it->has_flag( flag_NO_UNWIELD ) ) {
                compare( std::make_shared<npc_attack_throw>( *it, best_weapon, own_speed_rating ),
                         "(as THROWN) ", it );
            }
            if( !it->type->use_methods.empty() ) {
                compare( std::make_shared<npc_attack_activate_item>( *it ), "(as ACTIVATED) ", it );
            }
            if( rules.has_flag( ally_rule::use_guns ) ) {
                for( const std::pair<const gun_mode_id, gun_mode> &mode : ccb::domains::items::gun_all_modes( *(it) ) ) {
                    if( !mode.second.melee() && !mode.second.flags.count( "NPC_AVOID" ) &&
                        ccb::domains::items::ammo_sufficient( *(mode.second),  this ) && can_use( *mode.second.target ) &&
                        ( !is_player_ally() || !rules.has_flag( ally_rule::use_silent ) ||
                          ccb::domains::items::is_silent( *(mode.second) ) ) ) {
                        compare( std::make_shared<npc_attack_gun>( *it, mode.first, mode.second ), "(as FIRED) ", it );
                    }
                }
            }
        }
        return VisitResponse::NEXT;
    } );
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr );
    if( progression_.magic->spells().empty() ) {
        progression_.magic->clear_opens_spellbook_data();
        if( rt->events() != nullptr ) {
            rt->events()->send<event_type::opens_spellbook>( getID() );
        }
        progression_.magic->evaluate_opens_spellbook_data( *this );
    }
    for( const spell_id &sp : progression_.magic->spells() ) {
        compare( std::make_shared<npc_attack_spell>( sp ), sp.c_str(), nullptr );
    }

    ai_cache.current_attack = best_attack;
    ai_cache.current_attack_evaluation = best_evaluated_attack;
    autonomy.attack_target.reset();
    autonomy.committed_damage = 0;
    if( best_evaluated_attack > 0 ) {
        cata_assert( rt->creatures() != nullptr );
        const Creature *chosen = rt->creatures()->creature_at( best_evaluated_attack.target() );
        if( chosen && best_evaluated_attack.expected_damage() > 0 ) {
            autonomous_reserve_attack( *chosen, best_evaluated_attack.expected_damage() );
        }
    }
}

npc_action npc::address_needs()
{
    return address_needs( ai_cache.danger );
}

int npc::evaluate_sleep_spot( tripoint_bub_ms p )
{
    // Base evaluation is based on ability to actually fall sleep there
    int sleep_eval = ccb::domains::character::get_comfort_at( *this,  p ).comfort;
    // Only evaluate further if the possible bed isn't already considered very comfortable.
    // This opt-out is necessary to allow mutant NPCs to find desired non-bed sleeping spaces
    if( sleep_eval < comfort_data::COMFORT_VERY_COMFORTABLE - 1 ) {
        const ccb::sim::WorldRuntime *const rt = world();
        if( rt != nullptr && rt->active_map_context() != nullptr ) {
            const units::temperature_delta ideal_bed_value = 2_C_delta;
            const units::temperature_delta sleep_spot_value =
                ccb::domains::character::floor_bedding_warmth( rt->current_map(), p );
            if( sleep_spot_value < ideal_bed_value ) {
                double bed_similarity = sleep_spot_value / ideal_bed_value;
                // bed_similarity^2, exponentially diminishing the value of non-bed sleeping spots the more not-bed-like they are
                sleep_eval *= pow( bed_similarity, 2 );
            }
        }
    }
    return sleep_eval;
}
