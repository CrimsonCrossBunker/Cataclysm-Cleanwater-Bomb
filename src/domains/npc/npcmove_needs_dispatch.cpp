#include "npc_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/map/map_world_ops.h"

static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const bionic_id bio_nanobots( "bio_nanobots" );
static const bionic_id bio_painkiller( "bio_painkiller" );
static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_catch_up( "catch_up" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_infected( "infected" );
static const skill_id skill_firstaid( "firstaid" );

healing_options npc::patient_assessment( const Character &c )
{
    healing_options try_to_fix;
    try_to_fix.clear_all();

    for( bodypart_id part_id : c.get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( c.has_effect( effect_bleed, part_id ) ) {
            try_to_fix.bleed = true;
        }
        if( c.has_effect( effect_bite, part_id ) ) {
            try_to_fix.bite = true;
        }
        if( c.has_effect( effect_infected, part_id ) ) {
            try_to_fix.infect = true;
        }

        int part_threshold = 75;
        if( part_id.id() == body_part_head ) {
            part_threshold += 20;
        } else if( part_id.id() == body_part_torso ) {
            part_threshold += 10;
        }
        part_threshold = std::min( 80, part_threshold );
        part_threshold = part_threshold * c.get_part_hp_max( part_id ) / 100;

        if( c.get_part_hp_cur( part_id ) <= part_threshold ) {
            if( !c.has_effect( effect_bandaged, part_id ) ) {
                try_to_fix.bandage = true;
            }
            if( !c.has_effect( effect_disinfected, part_id ) ) {
                try_to_fix.disinfect = true;
            }
        }
    }
    return try_to_fix;
}

npc_action npc::address_needs( float danger )
{
    // Activities assigned here are self-initiated (the NPC addressing its own
    // needs), not player-assigned tasks. assign_activity() unconditionally sets
    // NPCATT_ACTIVITY, which causes "completed the assigned task" spam and
    // disrupts the BT. Save and restore around any activity we pick up.
    const npc_attitude saved_attitude = attitude;
    const npc_mission saved_mission = mission;
    const auto self_activity = [&]() -> npc_action {
        attitude = saved_attitude;
        this->mission = saved_mission;
        return npc_player_activity;
    };

    // Check if NPC needs warmth via the oracle predicate directly.
    // The full BT subtree is too narrow for gating -- it only knows about
    // inventory items and indoor tiles, not ground items. The predicate
    // just checks bodypart temperature.
    bool needs_warmth = false;
    {
        behavior::character_oracle_t oracle( this );
        needs_warmth = oracle.needs_warmth_badly( "" ) == behavior::status_t::running;
        if( needs_warmth ) {
            add_msg_debug( debugmode::DF_NPC_NEEDS,
                           "NPC %s: needs warmth (trying wear, ground wear, shelter)",
                           get_name() );
        }
    }

    map &here = get_map();

    // rng because NPCs are not meant to be hypervigilant hawks that notice everything
    // and swing into action with alarming alacrity.
    // no sometimes they are just looking the other way, sometimes they hestitate.
    // ( also we can get huge performance boosts )
    if( is_player_ally() || one_in( 3 ) ) {
        healing_options try_to_fix_me = patient_assessment( *this );
        if( try_to_fix_me.any_true() ) {
            if( !use_bionic_by_id( bio_nanobots ) ) {
                ai_cache.can_heal = has_healing_options( try_to_fix_me );
                if( ai_cache.can_heal.any_true() ) {
                    return npc_heal;
                }
            }
        } else {
            deactivate_bionic_by_id( bio_nanobots );
        }
        if( static_cast<int>( get_skill_level( skill_firstaid ) ) > 0 ) {
            const bool player_ally = is_player_ally();
            if( const Character *leader = player_ally ? follower_leader() : nullptr ) {
                healing_options try_to_fix_other = patient_assessment( *leader );
                if( try_to_fix_other.any_true() && !autonomous_patient_reserved( *leader ) ) {
                    ai_cache.can_heal = has_healing_options( try_to_fix_other );
                    if( ai_cache.can_heal.any_true() ) {
                        ai_cache.ally = g->shared_from( *leader );
                        return npc_heal_player;
                    }
                }
            }
            for( const npc &guy : g->all_npcs() ) {
                if( &guy == this || !guy.is_ally( *this ) || guy.posz() != posz() ||
                    ( player_ally && !is_autonomy_teammate( guy ) ) ||
                    !sees( here, guy ) || autonomous_patient_reserved( guy ) ) {
                    continue;
                }
                healing_options try_to_fix_other = patient_assessment( guy );
                if( try_to_fix_other.any_true() ) {
                    ai_cache.can_heal = has_healing_options( try_to_fix_other );
                    if( ai_cache.can_heal.any_true() ) {
                        ai_cache.ally = g->shared_from( guy );
                        return npc_heal_player;
                    }
                }
            }
        }
    }

    if( one_in( 3 ) ) {
        if( get_perceived_pain() >= 15 ) {
            if( !activate_bionic_by_id( bio_painkiller ) && has_painkiller() && !took_painkiller() ) {
                return npc_use_painkiller;
            }
        } else {
            deactivate_bionic_by_id( bio_painkiller );
        }
    }

    if( ( is_player_ally() || one_in( 3 ) ) && can_reload_current() ) {
        return npc_reload;
    }

    if( one_in( 3 ) ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s decided to look into reloading items.", identity_.name );
        item_location reloadable = find_reloadable();
        if( reloadable ) {
            do_reload( reloadable );
            return npc_noop;
        }
    }

    // TODO: remove warmth from address_needs once hold_position and idle
    // route through the executor path.  Currently kept as a safety net for
    // NPCs that reach address_needs through hold_position / idle dispatch.
    // Warmth: wearing clothes costs a turn but hypothermia is life-threatening.
    // Before danger gate, like extreme food.
    if( needs_warmth && wear_warmest_item() ) {
        return npc_noop;
    }
    // Warmth: adjacent ground clothing, instant (no movement).
    if( needs_warmth ) {
        for( scored_item &c : find_nearby_warm_clothing() ) {
            if( square_dist( pos_bub(), c.loc.pos_bub( here ) ) <= 1 ) {
                if( wear_item_at( c.loc ) ) {
                    return npc_noop;
                }
            }
        }
    }

    // Extreme thirst or hunger, bypass safety check.
    if( ccb::domains::character::needs_food( *this ) && ( get_thirst() > 80 ||
                          get_stored_kcal() + metabolism_.stomach.get_calories() < get_healthy_kcal() * 0.75 ) ) {
        if( consume_food_from_camp() ) {
            return npc_noop;
        }
        if( consume_food() ) {
            return npc_noop;
        }
        // Adjacent ground food, instant.
        for( scored_item &c : find_nearby_food() ) {
            if( square_dist( pos_bub(), c.loc.pos_bub( here ) ) <= 1 ) {
                if( consume_food_at( c.loc ) ) {
                    return npc_noop;
                }
            }
        }
        // Adjacent water terrain, instant.
        for( scored_water_source &ws : find_nearby_water_sources() ) {
            if( square_dist( pos_bub(), ws.pos ) <= 1 ) {
                if( drink_from_water_source( ws.pos ) ) {
                    return npc_noop;
                }
            }
        }
    }
    //Hallucinations have a chance of disappearing each turn
    if( is_hallucination() && one_in( 25 ) ) {
        die( &here, nullptr );
    }

    if( danger > NPC_DANGER_VERY_LOW ) {
        return npc_undecided;
    }

    // Warmth: shelter requires movement, only safe at low danger.
    if( needs_warmth && take_shelter_nearby() ) {
        return npc_noop;
    }
    // Warmth: path to distant ground clothing.
    if( needs_warmth ) {
        for( scored_item &c : find_nearby_warm_clothing() ) {
            if( move_to_and_verify( c.loc.pos_bub( here ) ) ) {
                return npc_noop;
            }
        }
    }

    // Extreme food/water pathing: the pre-gate block only consumed adjacent
    // resources. If extreme need persists and we passed the danger gate,
    // path to distant ground food or water deterministically.
    if( ccb::domains::character::needs_food( *this ) && ( get_thirst() > 80 ||
                          get_stored_kcal() + metabolism_.stomach.get_calories() < get_healthy_kcal() * 0.75 ) ) {
        for( scored_item &c : find_nearby_food() ) {
            if( square_dist( pos_bub(), c.loc.pos_bub( here ) ) <= 1 ) {
                if( consume_food_at( c.loc ) ) {
                    return npc_noop;
                }
            } else {
                if( move_to_and_verify( c.loc.pos_bub( here ) ) ) {
                    return npc_noop;
                }
            }
        }
        for( scored_water_source &ws : find_nearby_water_sources() ) {
            if( square_dist( pos_bub(), ws.pos ) <= 1 ) {
                if( drink_from_water_source( ws.pos ) ) {
                    return npc_noop;
                }
            } else {
                if( move_to_and_verify( ws.pos ) ) {
                    return npc_noop;
                }
            }
        }
        // Last resort: harvest scavenging (forage underbrush, harvest plants).
        for( const scored_water_source &h : find_nearby_harvestable( true ) ) {
            if( square_dist( pos_bub(), h.pos ) <= 1 ) {
                ccb::domains::maps::examine( here,  *this, h.pos );
                return mind_.activity ? self_activity() : npc_noop;
            } else if( move_to_and_verify( h.pos ) ) {
                return npc_noop;
            }
        }
    }

    // Normal food/drink: camp -> inventory -> ground food -> terrain water.
    // All under the same random gate so ground never outranks camp/inventory.
    if( ccb::domains::character::needs_food( *this ) && one_in( 3 ) && ( get_thirst() > ccb::internal::npc_split::NPC_THIRST_CONSUME ||
                                         get_hunger() > ccb::internal::npc_split::NPC_HUNGER_CONSUME ) ) {
        if( consume_food_from_camp() ) {
            return npc_noop;
        }
        if( consume_food() ) {
            return npc_noop;
        }
        for( scored_item &c : find_nearby_food() ) {
            if( square_dist( pos_bub(), c.loc.pos_bub( here ) ) <= 1 ) {
                if( consume_food_at( c.loc ) ) {
                    return npc_noop;
                }
            } else {
                if( move_to_and_verify( c.loc.pos_bub( here ) ) ) {
                    return npc_noop;
                }
            }
        }
        for( scored_water_source &ws : find_nearby_water_sources() ) {
            if( square_dist( pos_bub(), ws.pos ) <= 1 ) {
                if( drink_from_water_source( ws.pos ) ) {
                    return npc_noop;
                }
            } else {
                if( move_to_and_verify( ws.pos ) ) {
                    return npc_noop;
                }
            }
        }
        // Last resort: harvest scavenging (same as extreme path).
        for( const scored_water_source &h : find_nearby_harvestable( true ) ) {
            if( square_dist( pos_bub(), h.pos ) <= 1 ) {
                ccb::domains::maps::examine( here,  *this, h.pos );
                return mind_.activity ? self_activity() : npc_noop;
            } else if( move_to_and_verify( h.pos ) ) {
                return npc_noop;
            }
        }
    }

    if( one_in( 3 ) && wants_to_recharge_cbm() && recharge_cbm() ) {
        return npc_noop;
    }

    if( can_do_pulp() ) {
        if( !mind_.activity ) {
            assign_activity( pulp_activity_actor( *pulp_location ) );
        }
        return self_activity();
    } else if( find_corpse_to_pulp() ) {
        move_to_next();
        return npc_noop;
    }

    if( one_in( 3 ) && adjust_worn() ) {
        return npc_noop;
    }

    const Character *sleep_leader = follower_leader();
    const bool leader_sleeping = sleep_leader && sleep_leader->in_sleep_state();
    const auto could_sleep = [&]() {
        if( danger <= 0.01 ) {
            if( get_sleepiness() >= sleepiness_levels::TIRED ) {
                return true;
            }
            if( is_walking_with() && leader_sleeping &&
                get_sleepiness() > ( sleepiness_levels::TIRED / 2 ) ) {
                return true;
            }
        }
        return false;
    };
    // TODO: More risky attempts at sleep when exhausted
    if( could_sleep() ) {
        if( !is_player_ally() ) {
            return npc_sleep;
        }

        if( rules.has_flag( ally_rule::allow_sleep ) ||
            get_sleepiness() > sleepiness_levels::MASSIVE_SLEEPINESS ) {
            return npc_sleep;
        }
        if( leader_sleeping ) {
            // TODO: "Guard me while I sleep" command
            return npc_sleep;
        }
    }
    // TODO: Mutation & trait related needs
    // e.g. finding glasses; getting out of sunlight if we're an albino; etc.

    return npc_undecided;
}

npc_action npc::address_player()
{
    const map &here = get_map();

    Character &player_character = get_player_character();
    if( ( attitude == NPCATT_TALK || attitude == NPCATT_RECOVER_GOODS ) &&
        sees( here, player_character ) ) {
        if( player_character.in_sleep_state() ) {
            // Leave sleeping characters alone.
            return npc_undecided;
        }
        if( rl_dist( pos_abs(), player_character.pos_abs() ) <= 6 ) {
            return npc_talk_to_player;    // Close enough to talk to you
        } else {
            if( one_in( 10 ) ) {
                say( chat_snippets().snip_lets_talk.translated() );
            }
            return npc_follow_player;
        }
    }

    if( attitude == NPCATT_MUG && sees( here, player_character ) ) {
        if( one_in( 3 ) ) {
            say( chat_snippets().snip_mug_dontmove.translated() );
        }
        return npc_mug_player;
    }

    if( attitude == NPCATT_WAIT_FOR_LEAVE ) {
        patience--;
        if( patience <= 0 ) {
            patience = 0;
            set_attitude( NPCATT_KILL );
            return npc_noop;
        }
        return npc_undecided;
    }

    if( attitude == NPCATT_FLEE_TEMP ) {
        return npc_flee;
    }

    if( attitude == NPCATT_LEAD ) {
        if( rl_dist( pos_abs(), player_character.pos_abs() ) >= 12 || !sees( here, player_character ) ) {
            int intense = get_effect_int( effect_catch_up );
            if( intense < 10 ) {
                say( chat_snippets().snip_keep_up.translated() );
                add_effect( effect_catch_up, 5_turns );
                return npc_pause;
            } else {
                say( chat_snippets().snip_im_leaving_you.translated() );
                set_attitude( NPCATT_NULL );
                return npc_pause;
            }
        } else if( has_omt_destination() && !has_flag( json_flag_CANNOT_MOVE ) ) {
            return npc_goto_destination;
        } else { // At goal. Now, waiting on nearby player
            return npc_pause;
        }
    }
    return npc_undecided;
}

npc_action npc::long_term_goal_action()
{
    add_msg_debug( debugmode::DF_NPC, "long_term_goal_action()" );

    if( mission == NPC_MISSION_SHOPKEEP || mission == NPC_MISSION_SHELTER || ( is_player_ally() &&
            mission != NPC_MISSION_TRAVELLING ) ) {
        return npc_pause;    // Shopkeepers just stay put.
    }

    if( !has_omt_destination() ) {
        set_omt_destination();
    }

    if( has_omt_destination() && !has_flag( json_flag_CANNOT_MOVE ) ) {
        if( mission != NPC_MISSION_TRAVELLING ) {
            set_mission( NPC_MISSION_TRAVELLING );
            set_attitude( attitude );
        }
        return npc_goto_destination;
    }

    return npc_undecided;
}
