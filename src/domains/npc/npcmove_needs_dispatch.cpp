#include "npc_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/map_world_ops.h"
#include "domains/npc/npc_perception_cache.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "activities/actor_defs_wait_service.h"

static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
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

    for( const auto &[bp_id, bp] : c.get_body() ) {
        if( bp_id.obj().main_part != bp_id ) {
            continue;
        }
        const bodypart_id part_id( bp_id );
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
        if( bp_id == body_part_head ) {
            part_threshold += 20;
        } else if( bp_id == body_part_torso ) {
            part_threshold += 10;
        }
        part_threshold = std::min( 80, part_threshold );
        part_threshold = part_threshold * bp.get_hp_max() / 100;

        if( bp.get_hp_cur() <= part_threshold ) {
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

static bool try_find_ally_to_heal( npc &who, npc_short_term_cache &ai_cache,
                                   const map &here, const creature_tracker &creatures,
                                   const bool player_ally )
{
    if( const Character *leader = player_ally ? who.follower_leader() : nullptr ) {
        const healing_options try_to_fix_other = who.patient_assessment( *leader );
        if( try_to_fix_other.any_true() && !who.autonomous_patient_reserved( *leader ) ) {
            ai_cache.can_heal = who.has_healing_options( try_to_fix_other );
            if( ai_cache.can_heal.any_true() ) {
                ai_cache.ally = creatures.shared_from( *leader );
                return true;
            }
        }
    }
    const auto try_heal_peer = [&]( const npc & guy, const shared_ptr_fast<Creature> &shared_ref ) {
        if( &guy == &who || guy.posz() != who.posz() || !guy.is_ally( who ) ||
            ( player_ally && !who.is_autonomy_teammate( guy ) ) ||
            !who.sees( here, guy ) || who.autonomous_patient_reserved( guy ) ) {
            return false;
        }
        const healing_options try_to_fix_other = who.patient_assessment( guy );
        if( !try_to_fix_other.any_true() ) {
            return false;
        }
        ai_cache.can_heal = who.has_healing_options( try_to_fix_other );
        if( ai_cache.can_heal.any_true() ) {
            ai_cache.ally = shared_ref ? shared_ref : creatures.shared_from( guy );
            return true;
        }
        return false;
    };
    const ccb::domains::npcs::NpcTurnPerceptionCache *const perception_cache =
        ccb::domains::npcs::get_active_npc_perception_cache(
            who.world() != nullptr ? who.world() : here.world() );
    if( perception_cache != nullptr && perception_cache->active_map == &here ) {
        for( const ccb::domains::npcs::NpcSnapshotEntry &entry : perception_cache->live_npcs ) {
            if( entry.guy == nullptr || entry.guy->is_dead() ) {
                continue;
            }
            if( try_heal_peer( *entry.guy, entry.shared ) ) {
                return true;
            }
        }
        return false;
    }
    for( const npc &guy : creatures.all_npcs() ) {
        if( try_heal_peer( guy, shared_ptr_fast<Creature>() ) ) {
            return true;
        }
    }
    return false;
}

static npc_action address_npc_medical_and_reload( npc &who, npc_short_term_cache &ai_cache,
        const map &here )
{
    if( who.Character::has_activity( ACT_FIRSTAID ) ) {
        return npc_player_activity;
    }
    if( who.is_player_ally() || ccb::sim::random::chance( who.world(),  3 ) ) {
        const healing_options try_to_fix_me = who.patient_assessment( who );
        if( try_to_fix_me.any_true() ) {
            if( !who.use_bionic_by_id( bio_nanobots ) ) {
                ai_cache.can_heal = who.has_healing_options( try_to_fix_me );
                if( ai_cache.can_heal.any_true() ) {
                    return npc_heal;
                }
            }
        } else {
            who.deactivate_bionic_by_id( bio_nanobots );
        }
        if( static_cast<int>( who.get_skill_level( skill_firstaid ) ) > 0 ) {
            const ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : here.world();
            cata_assert( rt != nullptr && rt->creatures() != nullptr );
            if( try_find_ally_to_heal( who, ai_cache, here, *rt->creatures(),
                                       who.is_player_ally() ) ) {
                return npc_heal_player;
            }
        }
    }

    if( ccb::sim::random::chance( who.world(),  3 ) ) {
        if( who.get_perceived_pain() >= 15 ) {
            if( !who.activate_bionic_by_id( bio_painkiller ) && who.has_painkiller() &&
                !who.took_painkiller() ) {
                return npc_use_painkiller;
            }
        } else {
            who.deactivate_bionic_by_id( bio_painkiller );
        }
    }

    if( ( who.is_player_ally() || ccb::sim::random::chance( who.world(),  3 ) ) &&
        who.can_reload_current() ) {
        return npc_reload;
    }

    if( ccb::sim::random::chance( who.world(),  3 ) ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s decided to look into reloading items.",
                       who.identity().name );
        const item_location reloadable = who.find_reloadable();
        if( reloadable ) {
            who.do_reload( reloadable );
            return npc_noop;
        }
    }
    return npc_undecided;
}

static npc_action scavenge_npc_food_and_water( npc &who, map &here,
        const std::function<npc_action()> &self_activity )
{
    for( npc::scored_item &c : who.find_nearby_food() ) {
        if( square_dist( who.pos_bub(), c.loc.pos_bub( here ) ) <= 1 ) {
            if( who.consume_food_at( c.loc ) ) {
                return npc_noop;
            }
        } else if( who.move_to_and_verify( c.loc.pos_bub( here ) ) ) {
            return npc_noop;
        }
    }
    for( npc::scored_water_source &ws : who.find_nearby_water_sources() ) {
        if( square_dist( who.pos_bub(), ws.pos ) <= 1 ) {
            if( who.drink_from_water_source( ws.pos ) ) {
                return npc_noop;
            }
        } else if( who.move_to_and_verify( ws.pos ) ) {
            return npc_noop;
        }
    }
    for( const npc::scored_water_source &h : who.find_nearby_harvestable( true ) ) {
        if( square_dist( who.pos_bub(), h.pos ) <= 1 ) {
            ccb::domains::maps::examine( here, who, h.pos );
            return who.mind().activity ? self_activity() : npc_noop;
        } else if( who.move_to_and_verify( h.pos ) ) {
            return npc_noop;
        }
    }
    return npc_undecided;
}

static npc_action address_npc_urgent_warmth_and_food( npc &who, const map &here,
        const bool needs_warmth )
{
    if( needs_warmth && who.wear_warmest_item() ) {
        return npc_noop;
    }
    if( needs_warmth ) {
        for( npc::scored_item &c : who.find_nearby_warm_clothing() ) {
            if( square_dist( who.pos_bub(), c.loc.pos_bub( here ) ) <= 1 &&
                who.wear_item_at( c.loc ) ) {
                return npc_noop;
            }
        }
    }
    if( ccb::domains::character::needs_food( who ) &&
        ( who.get_thirst() > 80 ||
          who.get_stored_kcal() + who.metabolism().stomach.get_calories() <
          who.get_healthy_kcal() * 0.75 ) ) {
        if( who.consume_food_from_camp() || who.consume_food() ) {
            return npc_noop;
        }
        for( npc::scored_item &c : who.find_nearby_food() ) {
            if( square_dist( who.pos_bub(), c.loc.pos_bub( here ) ) <= 1 &&
                who.consume_food_at( c.loc ) ) {
                return npc_noop;
            }
        }
        for( npc::scored_water_source &ws : who.find_nearby_water_sources() ) {
            if( square_dist( who.pos_bub(), ws.pos ) <= 1 &&
                who.drink_from_water_source( ws.pos ) ) {
                return npc_noop;
            }
        }
    }
    return npc_undecided;
}

static npc_action address_npc_safe_needs( npc &who, map &here, const float danger,
        const bool needs_warmth, const std::function<npc_action()> &self_activity )
{
    if( needs_warmth && who.take_shelter_nearby() ) {
        return npc_noop;
    }
    if( needs_warmth ) {
        for( npc::scored_item &c : who.find_nearby_warm_clothing() ) {
            if( who.move_to_and_verify( c.loc.pos_bub( here ) ) ) {
                return npc_noop;
            }
        }
    }
    if( ccb::domains::character::needs_food( who ) &&
        ( who.get_thirst() > 80 ||
          who.get_stored_kcal() + who.metabolism().stomach.get_calories() <
          who.get_healthy_kcal() * 0.75 ) ) {
        const npc_action act = scavenge_npc_food_and_water( who, here, self_activity );
        if( act != npc_undecided ) {
            return act;
        }
    }
    if( ccb::domains::character::needs_food( who ) && ccb::sim::random::chance( who.world(),  3 ) &&
        ( who.get_thirst() > ccb::internal::npc_split::NPC_THIRST_CONSUME ||
          who.get_hunger() > ccb::internal::npc_split::NPC_HUNGER_CONSUME ) ) {
        if( who.consume_food_from_camp() || who.consume_food() ) {
            return npc_noop;
        }
        const npc_action act = scavenge_npc_food_and_water( who, here, self_activity );
        if( act != npc_undecided ) {
            return act;
        }
    }
    if( ccb::sim::random::chance( who.world(),  3 ) && who.wants_to_recharge_cbm() &&
        who.recharge_cbm() ) {
        return npc_noop;
    }
    if( who.can_do_pulp() ) {
        if( !who.mind().activity ) {
            who.assign_activity( pulp_activity_actor( *who.pulp_location ) );
        }
        return self_activity();
    }
    if( who.find_corpse_to_pulp() ) {
        who.move_to_next();
        return npc_noop;
    }
    if( ccb::sim::random::chance( who.world(),  3 ) && who.adjust_worn() ) {
        return npc_noop;
    }

    const Character *sleep_leader = who.follower_leader();
    const bool leader_sleeping = sleep_leader && sleep_leader->in_sleep_state();
    const bool could_sleep = ccb::domains::character::needs_food( who ) &&
                             danger <= 0.01 &&
                             ( who.get_sleepiness() >= sleepiness_levels::TIRED ||
                               ( who.is_walking_with() && leader_sleeping &&
                                 who.get_sleepiness() > ( sleepiness_levels::TIRED / 2 ) ) );
    if( could_sleep &&
        ( !who.is_player_ally() || who.rules.has_flag( ally_rule::allow_sleep ) ||
          who.get_sleepiness() > sleepiness_levels::MASSIVE_SLEEPINESS || leader_sleeping ) ) {
        return npc_sleep;
    }
    return npc_undecided;
}

npc_action npc::address_needs( float danger )
{
    const npc_attitude saved_attitude = attitude;
    const npc_mission saved_mission = mission;
    const auto self_activity = [&]() -> npc_action {
        attitude = saved_attitude;
        this->mission = saved_mission;
        return npc_player_activity;
    };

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

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( const npc_action act = address_npc_medical_and_reload( *this, ai_cache, here );
        act != npc_undecided ) {
        return act;
    }
    if( const npc_action act = address_npc_urgent_warmth_and_food( *this, here, needs_warmth );
        act != npc_undecided ) {
        return act;
    }
    if( is_hallucination() && ccb::sim::random::chance( here.world(),  25 ) ) {
        die( &here, nullptr );
    }
    if( danger > NPC_DANGER_VERY_LOW ) {
        return npc_undecided;
    }
    return address_npc_safe_needs( *this, here, danger, needs_warmth, self_activity );
}

npc_action npc::address_player()
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    const map &here = rt->current_map();

    Character &player_character = rt->player();
    if( ( attitude == NPCATT_TALK || attitude == NPCATT_RECOVER_GOODS ) &&
        sees( here, player_character ) ) {
        if( player_character.in_sleep_state() ) {
            // Leave sleeping characters alone.
            return npc_undecided;
        }
        if( rl_dist( pos_abs(), player_character.pos_abs() ) <= 6 ) {
            return npc_talk_to_player;    // Close enough to talk to you
        } else {
            if( ccb::sim::random::chance( player_character.world(),  10 ) ) {
                say( chat_snippets().snip_lets_talk.translated() );
            }
            return npc_follow_player;
        }
    }

    if( attitude == NPCATT_MUG && sees( here, player_character ) ) {
        if( ccb::sim::random::chance( player_character.world(),  3 ) ) {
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
