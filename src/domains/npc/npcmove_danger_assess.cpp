#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_types.h"
#include "domains/map/map_vision_ops.h"
#include "domains/npc/npc_perception_cache.h"
#include "sim/creatures/ai_planner.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

static const efftype_id effect_hit_by_player( "hit_by_player" );
static const efftype_id effect_npc_fire_bad( "npc_fire_bad" );
static const efftype_id effect_npc_run_away( "npc_run_away" );
static const json_character_flag json_flag_TRUE_SEEING( "TRUE_SEEING" );

static bool clear_shot_reach( const map &here, const creature_tracker &creatures,
                              const tripoint_bub_ms &from, const tripoint_bub_ms &to,
                              bool check_ally = true )
{
    std::vector<tripoint_bub_ms> path = line_to( from, to );
    path.pop_back();
    for( const tripoint_bub_ms &p : path ) {
        const Creature *inter = creatures.creature_at( p );
        if( check_ally && inter != nullptr ) {
            return false;
        }
        if( here.impassable( p ) ) {
            return false;
        }
    }

    return true;
}

static bool too_close( const tripoint_bub_ms &critter_pos, const tripoint_bub_ms &ally_pos,
                       const int def_radius )
{
    return rl_dist( critter_pos, ally_pos ) <= def_radius;
}

struct danger_assess_state {
    const map &here;
    Character &player_character;
    const Character *leader = nullptr;
    npc_short_term_cache &ai_cache;
    npc_threat_map &cur_threat_map;
    ccb::sim::creatures::NpcDangerAssessmentConfig cfg;
    const ccb::domains::npcs::NpcTurnPerceptionCache *perception_cache = nullptr;
    bool npc_ranged = false;
    bool sees_player = false;
    bool sees_leader = false;
    bool self_defense_only = false;
    bool no_fighting = false;
    bool must_retreat = false;
    float highest_priority = 1.0f;
    int hostile_count = 0;
    int friendly_count = 1;
};

static bool npc_target_ok_by_rules( npc &who, const danger_assess_state &st,
                                    const Creature &c, const int dist, const int scaled_dist )
{
    if( who.rules.has_flag( ally_rule::forbid_engage ) ) {
        return false;
    }
    switch( who.rules.engagement ) {
        case combat_engagement::NONE:
            return false;
        case combat_engagement::CLOSE:
            return ( dist <= st.cfg.max_range && ( st.npc_ranged ||
                                                   scaled_dist <= st.cfg.def_radius * 0.5 ) ) ||
                   too_close( c.pos_bub(), st.player_character.pos_bub(), st.cfg.def_radius );
        case combat_engagement::WEAK:
            return c.get_hp() <= who.average_damage_dealt();
        case combat_engagement::HIT:
            return c.has_effect( effect_hit_by_player );
        case combat_engagement::NO_MOVE:
        case combat_engagement::FREE_FIRE:
            return dist <= st.cfg.max_range;
        case combat_engagement::ALL:
            return true;
    }
    return true;
}

static void scan_npc_fire_and_characters( npc &who, danger_assess_state &st )
{
    if( ccb::domains::npcs::any_fire_fields_near( st.here, who.pos_bub(), 6 ) ) {
        const field_type_id fd_fire = ::fd_fire;
        for( const tripoint_bub_ms &pt : st.here.points_in_radius( who.pos_bub(), 6 ) ) {
            if( pt == who.pos_bub() || !st.here.get_field( pt, fd_fire ) ||
                st.here.has_flag( ter_furn_flag::TFLAG_FIRE_CONTAINER, pt ) ) {
                continue;
            }
            const int dist = rl_dist( who.pos_bub(), pt );
            st.cur_threat_map[direction_from( who.pos_bub(), pt )] += 2.0f * ( NPC_MONSTER_DANGER_MAX - dist );
            if( dist < 3 && !who.has_effect( effect_npc_fire_bad ) ) {
                who.warn_about( "fire_bad", 1_minutes );
                who.add_effect( effect_npc_fire_bad, 5_turns );
                who.path.clear();
            }
        }
    }

    const ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : st.here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const creature_tracker &creatures = *rt->creatures();
    const bool clairvoyant = ccb::domains::character::clairvoyance( who );
    if( st.perception_cache != nullptr ) {
        const auto visit_npc = [&]( const ccb::domains::npcs::NpcSnapshotEntry & entry ) {
            const npc *const guy = entry.guy;
            if( guy == nullptr || guy->is_dead() || guy == &who || guy == st.leader ) {
                return;
            }
            if( !clairvoyant &&
                !ccb::domains::maps::has_potential_los( st.here, who.pos_bub(), entry.pos_bub ) ) {
                return;
            }
            if( who.has_faction_relationship( *guy, npc_factions::relationship::watch_your_back ) ) {
                st.ai_cache.friends.emplace_back( entry.shared );
            } else if( who.attitude_to( *guy ) != Creature::Attitude::NEUTRAL && who.sees( st.here, *guy ) ) {
                st.ai_cache.hostile_guys.emplace_back( entry.shared );
            }
        };
        if( !clairvoyant && st.perception_cache->live_npcs.size() > 16U ) {
            std::vector<std::uint32_t> cands;
            st.perception_cache->query_npc_candidates( who.pos_bub(), MAX_VIEW_DISTANCE, cands );
            for( const std::uint32_t idx : cands ) {
                visit_npc( st.perception_cache->live_npcs[idx] );
            }
        } else {
            for( const auto &entry : st.perception_cache->live_npcs ) {
                visit_npc( entry );
            }
        }
    } else {
        for( const npc &guy : creatures.all_npcs() ) {
            if( &guy == &who || &guy == st.leader ) {
                continue;
            }
            if( !clairvoyant &&
                !ccb::domains::maps::has_potential_los( st.here, who.pos_bub(), guy.pos_bub() ) ) {
                continue;
            }
            if( who.has_faction_relationship( guy, npc_factions::relationship::watch_your_back ) ) {
                st.ai_cache.friends.emplace_back( creatures.shared_from( guy ) );
            } else if( who.attitude_to( guy ) != Creature::Attitude::NEUTRAL &&
                       who.sees( st.here, guy ) ) {
                st.ai_cache.hostile_guys.emplace_back( creatures.shared_from( guy ) );
            }
        }
    }
    if( st.leader && st.leader != &st.player_character && st.sees_leader ) {
        st.ai_cache.friends.emplace_back( creatures.shared_from( *st.leader ) );
    }
    if( who.is_friendly( st.player_character ) && st.sees_player ) {
        st.ai_cache.friends.emplace_back( creatures.shared_from( st.player_character ) );
    } else if( st.sees_player && who.guaranteed_hostile() ) {
        st.ai_cache.hostile_guys.emplace_back( creatures.shared_from( st.player_character ) );
    }
}

static void assess_single_monster_threat(
    npc &who, danger_assess_state &st, const creature_tracker &creatures,
    const bool clairvoyant, const monster &critter, const tripoint_bub_ms &critter_pos,
    const shared_ptr_fast<Creature> &shared_ref )
{
    if( !clairvoyant &&
        !ccb::domains::maps::has_potential_los( st.here, who.pos_bub(), critter_pos ) ) {
        return;
    }
    const Creature::Attitude att = critter.attitude_to( who );
    if( att == Creature::Attitude::FRIENDLY ) {
        st.ai_cache.friends.emplace_back( shared_ref ? shared_ref : creatures.shared_from( critter ) );
        st.friendly_count += 1;
        return;
    }
    if( att != Creature::Attitude::HOSTILE && ( critter.friendly || !who.is_enemy() ) ) {
        return;
    }
    if( !who.sees( st.here, critter ) ) {
        return;
    }

    st.ai_cache.hostile_guys.emplace_back( shared_ref ? shared_ref : creatures.shared_from( critter ) );
    const int dist = rl_dist( who.pos_bub(), critter_pos );
    const float critter_threat = who.evaluate_monster( critter, dist );

    if( !clear_shot_reach( st.here, creatures, who.pos_bub(), critter_pos, false ) ) {
        if( who.is_enemy() || !critter.friendly ) {
            add_msg_debug( debugmode::DF_NPC_COMBATAI,
                           "%s ignored %s because there's an obstacle in between.  Might warn about it.",
                           who.identity().name, critter.type->nname() );
            if( critter_threat > 2 * ( 8.0f + who.personality.bravery + ccb::sim::random::range( who.world(),
                                       0, 5 ) ) ) {
                who.warn_about( "monster", 10_minutes, critter.type->nname(), dist, critter_pos );
            }
        } else {
            add_msg_debug( debugmode::DF_NPC_COMBATAI,
                           "%s ignored %s because there's an obstacle in between, and it's not worth warning about.",
                           who.identity().name, critter.type->nname() );
        }
        return;
    }

    if( who.is_enemy() || !critter.friendly ) {
        who.mem_combat.assess_enemy += critter_threat;
        if( critter_threat > ( 8.0f + who.personality.bravery + ccb::sim::random::range( who.world(),  0,
                               5 ) ) ) {
            who.warn_about( "monster", 10_minutes, critter.type->nname(), dist, critter_pos );
        }
        if( st.cfg.preferred_close_range < dist && dist <= st.cfg.preferred_medium_range &&
            critter_threat > who.mem_combat.my_defence_assess / 5.0f ) {
            st.hostile_count += 1;
        }
        if( 1 < dist && dist <= st.cfg.preferred_close_range &&
            critter_threat > who.mem_combat.my_defence_assess / 7.0f ) {
            st.hostile_count += 1;
            who.mem_combat.swarm_count += 1;
        } else if( dist <= 1 && critter_threat > who.mem_combat.my_defence_assess / 10.0f ) {
            st.hostile_count += 1;
            who.mem_combat.swarm_count += 1;
        }
    }
    if( st.must_retreat || st.no_fighting ) {
        return;
    }

    add_msg_debug( debugmode::DF_NPC, "%s assessed threat of critter %s as %1.2f.",
                   who.identity().name, critter.type->nname(), critter_threat );
    st.ai_cache.total_danger += critter_threat;
    const float scaled_distance = std::max( 1.0f, dist / critter.speed_rating() );

    bool is_too_close = dist <= st.cfg.def_radius;
    for( const weak_ptr_fast<Creature> &guy : st.ai_cache.friends ) {
        if( is_too_close || st.self_defense_only ) {
            break;
        }
        if( guy.lock() ) {
            is_too_close |= too_close( critter_pos, guy.lock()->pos_bub(), st.cfg.def_radius );
        }
    }
    if( !is_too_close && who.is_player_ally() &&
        !npc_target_ok_by_rules( who, st, critter, dist, scaled_distance ) ) {
        return;
    }
    const bool ranged_opportunity = st.npc_ranged && dist <= st.cfg.max_range;
    float priority = std::max( critter_threat - 2.0f * ( scaled_distance - 1.0f ),
                               is_too_close ? critter_threat : 0.0f );
    if( ranged_opportunity ) {
        priority = std::max( priority, 1.0f + critter_threat / ( 1.0f + dist ) );
    }
    st.cur_threat_map[direction_from( who.pos_bub(), critter_pos )] += priority;
    if( priority > st.highest_priority ) {
        st.highest_priority = priority;
        st.ai_cache.target = shared_ref ? shared_ref : creatures.shared_from( critter );
        st.ai_cache.danger = critter_threat;
    }
}

static void assess_npc_monster_threats( npc &who, danger_assess_state &st )
{
    const ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : st.here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const creature_tracker &creatures = *rt->creatures();
    const bool clairvoyant = ccb::domains::character::clairvoyance( who );
    if( st.perception_cache != nullptr ) {
        const auto visit_mon = [&]( const ccb::domains::npcs::MonsterSnapshotEntry & entry ) {
            if( entry.critter != nullptr && !entry.critter->is_dead() ) {
                assess_single_monster_threat( who, st, creatures, clairvoyant, *entry.critter, entry.pos_bub,
                                              entry.shared );
            }
        };
        if( !clairvoyant && st.perception_cache->live_monsters.size() > 16U ) {
            std::vector<std::uint32_t> cands;
            st.perception_cache->query_monster_candidates( who.pos_bub(), MAX_VIEW_DISTANCE, cands );
            for( const std::uint32_t idx : cands ) {
                visit_mon( st.perception_cache->live_monsters[idx] );
            }
        } else {
            for( const auto &entry : st.perception_cache->live_monsters ) {
                visit_mon( entry );
            }
        }
    } else {
        for( const monster &critter : creatures.all_monsters() ) {
            assess_single_monster_threat(
                who, st, creatures, clairvoyant, critter, critter.pos_bub(),
                shared_ptr_fast<Creature>() );
        }
    }
}

static float assess_npc_hostile_character( npc &who, danger_assess_state &st, const Character &foe,
        const float foe_threat, const std::string &bogey, const std::string &warning )
{
    const ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : st.here.world();
    cata_assert( rt != nullptr && rt->creatures() != nullptr );
    const creature_tracker &creatures = *rt->creatures();
    const int dist = rl_dist( who.pos_bub(), foe.pos_bub() );
    if( !clear_shot_reach( st.here, creatures, who.pos_bub(), foe.pos_bub(), false ) ) {
        if( foe_threat > 2 * ( 8.0f + who.personality.bravery + ccb::sim::random::range( who.world(),  0,
                               5 ) ) ) {
            who.warn_about( "monster", 10_minutes, bogey, dist, foe.pos_bub() );
        }
        return 0.0f;
    }
    add_msg_debug( debugmode::DF_NPC_COMBATAI, "%s ignored %s because there's an obstacle in between.",
                   who.identity().name, bogey );
    if( foe_threat > ( 8.0f + who.personality.bravery + ccb::sim::random::range( who.world(),  0,
                       5 ) ) ) {
        who.warn_about( "monster", 10_minutes, bogey, dist, foe.pos_bub() );
    }

    const int scaled_distance = std::max( 1, ( 100 * dist ) / foe.get_speed() );
    st.ai_cache.total_danger += foe_threat / scaled_distance;
    if( st.must_retreat || st.no_fighting ) {
        return 0.0f;
    }
    bool is_too_close = dist <= st.cfg.def_radius;
    for( const weak_ptr_fast<Creature> &guy : st.ai_cache.friends ) {
        if( st.self_defense_only ) {
            break;
        }
        is_too_close |= too_close( foe.pos_bub(), guy.lock()->pos_bub(), st.cfg.def_radius );
        if( is_too_close ) {
            break;
        }
    }
    if( !who.is_player_ally() || is_too_close ||
        npc_target_ok_by_rules( who, st, foe, dist, scaled_distance ) ) {
        float priority = std::max( foe_threat - 2.0f * ( scaled_distance - 1 ),
                                   is_too_close ? std::max( foe_threat, NPC_DANGER_VERY_LOW ) : 0.0f );
        if( st.npc_ranged && dist <= st.cfg.max_range ) {
            priority = std::max( priority, 1.0f + foe_threat / ( 1.0f + dist ) );
        }
        st.cur_threat_map[direction_from( who.pos_bub(), foe.pos_bub() )] += priority;
        if( priority > st.highest_priority ) {
            who.warn_about( warning, 1_minutes );
            st.highest_priority = priority;
            st.ai_cache.danger = foe_threat;
            st.ai_cache.target = creatures.shared_from( foe );
        }
    }
    return foe_threat;
}

static void assess_npc_allies_and_player( npc &who, danger_assess_state &st )
{
    for( const weak_ptr_fast<Creature> &guy : st.ai_cache.hostile_guys ) {
        const Character *foe = dynamic_cast<Character *>( guy.lock().get() );
        if( foe && foe != &st.player_character ) {
            who.mem_combat.assess_enemy += assess_npc_hostile_character(
                                               who, st, *foe,
                                               who.evaluate_character( *foe, st.npc_ranged, true ),
                                               translate_marker( "bandit" ), "kill_npc" );
        }
    }
    for( const weak_ptr_fast<Creature> &guy : st.ai_cache.friends ) {
        const shared_ptr_fast<Creature> locked = guy.lock();
        const Character *ally_char = locked ? locked->as_character() : nullptr;
        if( !ally_char || ally_char == &st.player_character ) {
            continue;
        }
        const float guy_threat = std::max( who.evaluate_character( *ally_char, st.npc_ranged, false ),
                                           NPC_DANGER_VERY_LOW );
        who.mem_combat.assess_ally += guy_threat * 0.5f;
    }

    if( !st.sees_player ) {
        return;
    }
    const bool hostile_to_player = who.guaranteed_hostile();
    float player_diff = std::max( who.evaluate_character( st.player_character, st.npc_ranged,
                                  hostile_to_player ), NPC_DANGER_VERY_LOW );
    const int dist = rl_dist( who.pos_bub(), st.player_character.pos_bub() );
    if( hostile_to_player ) {
        who.mem_combat.assess_enemy += assess_npc_hostile_character(
                                           who, st, st.player_character, player_diff,
                                           translate_marker( "maniac" ), "kill_player" );
    } else if( who.is_friendly( st.player_character ) ) {
        if( dist <= 3 ) {
            who.mem_combat.turns_next_to_leader += 1;
            player_diff = ( player_diff + who.op_of_u.trust ) * ( 4 - dist ) /
                          std::max( 5 - who.mem_combat.turns_next_to_leader, 2 );
            if( who.mem_combat.turns_next_to_leader >= dist ) {
                who.mem_combat.swarm_count = std::max( who.mem_combat.swarm_count - ( 4 - dist ), 0 );
            }
            who.mem_combat.assess_ally += player_diff;
            if( who.mem_combat.turns_next_to_leader > who.mem_combat.panic &&
                who.mem_combat.panic > 0 && ccb::sim::random::chance( who.world(),  dist ) ) {
                who.mem_combat.panic -= 1;
            }
            st.friendly_count += 4 - dist;
        } else {
            who.mem_combat.assess_ally += player_diff * 0.5f;
            who.mem_combat.turns_next_to_leader = 0;
        }
        const ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() : st.here.world();
        cata_assert( rt != nullptr && rt->creatures() != nullptr );
        st.ai_cache.friends.emplace_back( rt->creatures()->shared_from( st.player_character ) );
    }
}

struct danger_cache_probe {
    tripoint_bub_ms cached_at_pos;
    tripoint_abs_sm map_abs_sub;
    npc_attitude attitude = NPCATT_NULL;
    faction_id fac_id;
    bool is_enemy = false;
    bool guaranteed_hostile = false;
    bool clairvoyant = false;
    bool self_defense_only = false;
    bool no_fighting = false;
    bool npc_ranged = false;
    int confident_range = 0;
    int def_radius = 0;
    int sight_max = 0;
    unsigned long long vision_mode_bits = 0;
    int per_cur = 0;
    const Character *leader_ptr = nullptr;
    tripoint_bub_ms leader_pos;
    bool sees_leader = false;
    tripoint_bub_ms player_pos;
    bool is_player_friendly = false;
    bool sees_player = false;
    std::uint64_t npc_roster_hash = 0;
    std::uint64_t faction_relations_hash = 0;
    std::uint64_t friendliness_revision = 0;
    std::uint64_t faction_revision = 0;
    std::uint64_t monster_revision = 0;
    std::uint64_t skew_mutation_count = 0;
    std::uint64_t lightmap_revision = 0;
    bool who_has_true_seeing = false;
    bool who_is_invisible = false;
    bool player_is_invisible = false;
    bool leader_is_invisible = false;
    bool had_active_explosives = false;
};

static bool matches_base_danger_keys(
    const npc_danger_eval_cache &dc, const danger_cache_probe &p ) noexcept
{
    return dc.valid && dc.was_calm && !p.had_active_explosives && !dc.had_active_explosives &&
           dc.cached_at_pos == p.cached_at_pos && dc.map_abs_sub == p.map_abs_sub &&
           dc.attitude == p.attitude && dc.fac_id == p.fac_id && dc.is_enemy == p.is_enemy &&
           dc.guaranteed_hostile == p.guaranteed_hostile && dc.clairvoyant == p.clairvoyant &&
           dc.self_defense_only == p.self_defense_only && dc.no_fighting == p.no_fighting &&
           dc.npc_ranged == p.npc_ranged && dc.confident_range == p.confident_range &&
           dc.def_radius == p.def_radius && dc.sight_max == p.sight_max &&
           dc.vision_mode_bits == p.vision_mode_bits && dc.per_cur == p.per_cur &&
           dc.leader_ptr == p.leader_ptr && dc.leader_pos == p.leader_pos &&
           dc.sees_leader == p.sees_leader && dc.player_pos == p.player_pos &&
           dc.is_player_friendly == p.is_player_friendly && dc.sees_player == p.sees_player &&
           dc.npc_roster_hash == p.npc_roster_hash &&
           dc.faction_relations_hash == p.faction_relations_hash &&
           dc.friendliness_revision == p.friendliness_revision &&
           dc.faction_revision == p.faction_revision &&
           dc.skew_mutation_count == p.skew_mutation_count &&
           dc.lightmap_revision == p.lightmap_revision &&
           dc.who_has_true_seeing == p.who_has_true_seeing &&
           dc.who_is_invisible == p.who_is_invisible &&
           dc.player_is_invisible == p.player_is_invisible &&
           dc.leader_is_invisible == p.leader_is_invisible;
}

static void store_calm_danger_cache(
    npc_danger_eval_cache &dc, const danger_cache_probe &p,
    const bool had_friendly_monsters ) noexcept
{
    dc.valid = true;
    dc.was_calm = true;
    dc.had_friendly_monsters = had_friendly_monsters;
    dc.had_active_explosives = p.had_active_explosives;
    dc.cached_at_pos = p.cached_at_pos;
    dc.map_abs_sub = p.map_abs_sub;
    dc.attitude = p.attitude;
    dc.fac_id = p.fac_id;
    dc.is_enemy = p.is_enemy;
    dc.guaranteed_hostile = p.guaranteed_hostile;
    dc.clairvoyant = p.clairvoyant;
    dc.self_defense_only = p.self_defense_only;
    dc.no_fighting = p.no_fighting;
    dc.npc_ranged = p.npc_ranged;
    dc.confident_range = p.confident_range;
    dc.def_radius = p.def_radius;
    dc.sight_max = p.sight_max;
    dc.vision_mode_bits = p.vision_mode_bits;
    dc.per_cur = p.per_cur;
    dc.leader_ptr = p.leader_ptr;
    dc.leader_pos = p.leader_pos;
    dc.sees_leader = p.sees_leader;
    dc.player_pos = p.player_pos;
    dc.is_player_friendly = p.is_player_friendly;
    dc.sees_player = p.sees_player;
    dc.npc_roster_hash = p.npc_roster_hash;
    dc.faction_relations_hash = p.faction_relations_hash;
    dc.friendliness_revision = p.friendliness_revision;
    dc.faction_revision = p.faction_revision;
    dc.monster_revision = p.monster_revision;
    dc.skew_mutation_count = p.skew_mutation_count;
    dc.lightmap_revision = p.lightmap_revision;
    dc.who_has_true_seeing = p.who_has_true_seeing;
    dc.who_is_invisible = p.who_is_invisible;
    dc.player_is_invisible = p.player_is_invisible;
    dc.leader_is_invisible = p.leader_is_invisible;
}

static danger_cache_probe build_danger_cache_probe(
    const npc &who, const ccb::sim::WorldRuntime &rt, const map &here,
    const ccb::domains::npcs::NpcTurnPerceptionCache *const map_pc,
    const Character *const leader, const Character &player_character,
    const ccb::sim::creatures::NpcDangerAssessmentConfig &cfg,
    const int confident_range, const bool self_defense_only, const bool no_fighting,
    const bool npc_ranged, const bool sees_leader, const bool sees_player,
    const bool had_active_explosives )
{
    const creature_tracker *const creatures = rt.creatures();
    return danger_cache_probe{
        who.pos_bub(), here.get_abs_sub(), who.get_attitude(), who.get_fac_id(), who.is_enemy(),
        who.guaranteed_hostile(), ccb::domains::character::clairvoyance( who ) > 0,
        self_defense_only, no_fighting, npc_ranged, confident_range, cfg.def_radius,
        who.body_state().sight_max, who.body_state().vision_mode_cache.to_ullong(), who.get_per(),
        leader, leader != nullptr ? leader->pos_bub( here ) : tripoint_bub_ms{}, sees_leader,
        player_character.pos_bub( here ), who.is_friendly( player_character ), sees_player,
        map_pc != nullptr ? map_pc->npc_roster_hash : ccb::domains::npcs::compute_npc_roster_hash( rt ),
        map_pc != nullptr ? map_pc->faction_relations_hash : ccb::domains::npcs::compute_faction_relations_hash( rt ),
        creatures != nullptr ? creatures->friendliness_revision() : 0,
        creatures != nullptr ? creatures->faction_revision() : 0,
        creatures != nullptr ? creatures->monster_revision() : 0,
        here.cache_state().skew_vision_cache.mutation_count(),
        here.cache_state().lightmap_revision_,
        who.has_flag( json_flag_TRUE_SEEING ) || who.has_flag( mon_flag_TRUESIGHT ),
        ccb::domains::character::is_invisible( who ),
        ccb::domains::character::is_invisible( player_character ),
        leader != nullptr &&ccb::domains::character::is_invisible( *leader ),
        had_active_explosives
    };
}

void npc::assess_danger()
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    const map &here = rt->current_map();
    const item_location firearm = get_wielded_item();
    const bool npc_ranged = firearm && firearm->is_gun() &&
                            ( !is_player_ally() || ( rules.has_flag( ally_rule::use_guns ) &&
                                    ( !rules.has_flag( ally_rule::use_silent ) ||
                                      ccb::domains::items::is_silent( *( firearm ) ) ) ) );
    if( !confident_range_cache ) {
        invalidate_range_cache();
    }

    Character &player_character = rt->player();
    const Character *leader = is_walking_with() ? follower_leader() : &player_character;
    const bool sees_player = ccb::domains::npcs::cached_npc_sees_player( *this, here,
                             player_character );
    const bool sees_leader = leader == &player_character ? sees_player : ( leader &&
                             sees( here, *leader ) );
    if( sees_leader ) {
        last_player_seen_pos = leader->pos_abs();
        last_seen_player_turn = to_turns<int>( 5_minutes );
        autonomy.leader_seen = calendar::now( world() );
        autonomy.search_origin.reset();
        autonomy.search_goal.reset();
        autonomy.searched_positions.clear();
    }
    const bool self_defense_only = rules.engagement == combat_engagement::NO_MOVE ||
                                   rules.engagement == combat_engagement::NONE;
    const bool no_fighting = rules.has_flag( ally_rule::forbid_engage );
    const ccb::sim::creatures::NpcDangerAssessmentConfig cfg =
        ccb::sim::creatures::compute_npc_danger_radii(
            npc_ranged, *confident_range_cache, desired_follow_radius(), is_player_ally(),
            rules.engagement == combat_engagement::FREE_FIRE, self_defense_only, no_fighting );
    mem_combat.engagement_distance = cfg.def_radius;

    const ccb::domains::npcs::NpcTurnPerceptionCache *const perception_cache =
        ccb::domains::npcs::get_active_npc_perception_cache( rt );
    const ccb::domains::npcs::NpcTurnPerceptionCache *const map_pc =
        ( perception_cache != nullptr && perception_cache->active_map == &here )
        ? perception_cache : nullptr;
    const bool has_fields = ccb::domains::npcs::any_fire_fields_near( here, pos_bub(), 6 );
    const danger_cache_probe probe = build_danger_cache_probe(
                                         *this, *rt, here, map_pc, leader, player_character, cfg,
                                         *confident_range_cache, self_defense_only, no_fighting,
                                         npc_ranged, sees_leader, sees_player,
                                         !ai_cache.dangerous_explosives.empty() );

    const bool base_hit = !has_fields && matches_base_danger_keys( ai_cache.danger_cache, probe );
    if( base_hit && ai_cache.danger_cache.monster_revision == probe.monster_revision ) {
        if( mem_combat.panic > 0 ) {
            mem_combat.panic -= 1;
        }
        ai_cache.danger_assessment = mem_combat.assess_enemy;
        return;
    }

    npc_threat_map cur_threat_map;
    for( direction threat_dir : npc_threat_dir ) {
        cur_threat_map[ threat_dir ] = 0.25f * ai_cache.threat_map[ threat_dir ];
    }

    const bool follow_close_far = leader != nullptr &&
                                  rules.has_flag( ally_rule::follow_close ) &&
                                  !too_close( pos_bub(), leader->pos_bub(), follow_distance() ) &&
                                  !is_guarding();
    danger_assess_state st{
        here, player_character, leader, ai_cache, cur_threat_map, cfg, map_pc, npc_ranged,
        sees_player, sees_leader, self_defense_only, no_fighting, follow_close_far
    };

    const bool tier_b_hit = base_hit && !ai_cache.danger_cache.had_friendly_monsters;
    if( !tier_b_hit ) {
        ai_cache.friends.clear();
        scan_npc_fire_and_characters( *this, st );
    }
    assess_npc_monster_threats( *this, st );

    if( mem_combat.assess_enemy == 0.0 && ai_cache.hostile_guys.empty() ) {
        if( !has_fields ) {
            store_calm_danger_cache( ai_cache.danger_cache, probe, st.friendly_count > 1 );
        } else {
            ai_cache.danger_cache.reset();
        }
        if( mem_combat.panic > 0 ) {
            mem_combat.panic -= 1;
        }
        ai_cache.danger_assessment = mem_combat.assess_enemy;
        return;
    }
    ai_cache.danger_cache.reset();

    assess_npc_allies_and_player( *this, st );

    mem_combat.assess_enemy *= NPC_COWARDICE_MODIFIER;
    mem_combat.assess_ally *= mem_combat.my_health * NPC_COWARDICE_MODIFIER;
    if( st.hostile_count > st.friendly_count ) {
        mem_combat.assess_enemy *= std::max( st.hostile_count / static_cast<float>( st.friendly_count ),
                                             1.0f );
    }
    if( !has_effect( effect_npc_fire_bad ) ) {
        mem_combat.assess_ally += evaluate_self( npc_ranged ) * 0.5f;
    }

    for( size_t i = 0; i < 8; i++ ) {
        const direction threat_dir = npc_threat_dir[i];
        const direction dir_right = npc_threat_dir[( i + 1 ) % 8];
        const direction dir_left = npc_threat_dir[( i + 7 ) % 8];
        ai_cache.threat_map[threat_dir] = cur_threat_map[threat_dir] + 0.1f *
                                          ( cur_threat_map[dir_right] + cur_threat_map[dir_left] );
    }
    ai_cache.danger_assessment = mem_combat.assess_enemy <= 2.0f
                                 ? -10.0f + 5.0f * mem_combat.assess_enemy
                                 : mem_combat.assess_enemy;
}

static bool should_npc_support_leader( const npc &who, const map &here,
                                       const npc_short_term_cache &ai_cache,
                                       const Character *leader )
{
    return leader && who.is_player_ally() && who.get_attitude() == NPCATT_FOLLOW &&
           !who.rules.has_flag( ally_rule::forbid_engage ) &&
           who.rules.engagement != combat_engagement::NONE &&
           who.hp_percentage() >= 60 && who.get_sleepiness() < sleepiness_levels::EXHAUSTED &&
           ai_cache.my_weapon_value >= 1.0 &&
           who.sees( here, *leader ) &&
           rl_dist( who.pos_bub(), leader->pos_bub() ) <= 6 &&
           who.mem_combat.swarm_count <= 2 &&
           who.mem_combat.assess_enemy <= who.mem_combat.assess_ally * 1.25f &&
           who.mem_combat.panic < 10 + who.personality.bravery &&
           std::none_of( ai_cache.hostile_guys.begin(), ai_cache.hostile_guys.end(),
    []( const weak_ptr_fast<Creature> &weak ) {
        const auto enemy = weak.lock();
        if( !enemy ) {
            return false;
        }
        if( enemy->has_flag( mon_flag_RANGED_ATTACKER ) ) {
            return true;
        }
        const Character *person = enemy->as_character();
        const item_location weapon = person ? person->get_wielded_item() : item_location();
        return weapon && weapon->is_gun() && ccb::domains::items::ammo_sufficient( *( weapon ), person );
    } );
}

static void maybe_alert_player_of_npc_panic(
    npc &who, const map &here, const Character &player_character )
{
    if( who.mem_combat.panic <= 5 || !who.is_player_ally() || !who.sees( here, player_character ) ) {
        return;
    }
    const int panic_alert =
        rl_dist( who.pos_bub(), player_character.pos_bub() ) - player_character.get_per();
    if( who.mem_combat.panic - who.personality.bravery <= panic_alert ) {
        return;
    }
    if( ccb::sim::random::chance( who.world(), 4 ) &&
        who.mem_combat.panic < 10 + who.personality.bravery ) {
        ccb::sim::messages::push( who.world(), m_bad, _( "%s is starting to panic a bit." ),
                                  who.identity().name );
    } else if( who.mem_combat.panic >= 10 + who.personality.bravery ) {
        ccb::sim::messages::push( who.world(), m_bad, _( "%s is panicking!" ), who.identity().name );
    }
}

static void update_npc_panic_and_retreat( npc &who, const map &here,
        const Character &player_character, const bool failed_reposition )
{
    who.mem_combat.assessment_before_repos = std::round( who.mem_combat.assess_enemy );
    if( who.mem_combat.assess_ally < who.mem_combat.assess_enemy ) {
        if( who.mem_combat.reposition_countdown <= 0 ) {
            who.mem_combat.repositioning = true;
            who.add_effect( effect_npc_run_away, 2_turns );
            who.path.clear();
        }
        who.mem_combat.panic *= ( who.mem_combat.assess_enemy / ( who.mem_combat.assess_ally + 0.5f ) );
        who.mem_combat.panic += std::min( ccb::sim::random::range( who.world(),  1,
                                          3 ) + ( who.get_pain() / 5 ) - who.personality.bravery,
                                          1 );
        if( who.mem_combat.panic - who.personality.bravery >= who.mem_combat.failing_to_reposition ) {
            who.mem_combat.repositioning = false;
            const time_duration retreat_for =
                std::min( 2_turns + 1_turns * who.mem_combat.panic, 20_turns );
            who.add_effect( effect_npc_run_away, retreat_for );
            who.warn_about( "run_away", retreat_for );
            if( !who.is_player_ally() ) {
                who.set_attitude( NPCATT_FLEE_TEMP );
            }
            maybe_alert_player_of_npc_panic( who, here, player_character );
        }
    } else if( failed_reposition ||
               ( who.mem_combat.assess_ally / 3.0f + who.mem_combat.my_defence_assess <
                 who.mem_combat.assess_enemy * who.mem_combat.swarm_count ) ) {
        if( failed_reposition ) {
            who.mem_combat.failing_to_reposition++;
        }
        who.mem_combat.repositioning = true;
        who.add_effect( effect_npc_run_away, 2_turns );
        who.path.clear();
    } else {
        if( who.mem_combat.panic > 0 ) {
            who.mem_combat.panic -= 1;
        }
        who.mem_combat.failing_to_reposition = 0;
    }
}

void npc::act_on_danger_assessment()
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    const map &here = rt->current_map();
    const bool npc_ranged = get_wielded_item() && get_wielded_item()->is_gun();
    bool failed_reposition = false;
    Character &player_character = rt->player();
    const Character *leader = follower_leader();

    if( should_npc_support_leader( *this, here, ai_cache, leader ) &&
        !has_effect( effect_npc_fire_bad ) ) {
        if( has_effect( effect_npc_run_away ) ) {
            path.clear();
        }
        remove_effect( effect_npc_run_away );
        mem_combat.repositioning = false;
        mem_combat.failing_to_reposition = 0;
        mem_combat.panic = std::max( 0, mem_combat.panic - 1 );
        return;
    }
    if( has_effect( effect_npc_run_away ) ) {
        const bool melee_reposition_fail = !npc_ranged &&
                                           mem_combat.assessment_before_repos + ccb::sim::random::range( player_character.world(),  0,
                                                   5 ) <= mem_combat.assess_enemy;
        const bool range_reposition_fail = npc_ranged &&
                                           mem_combat.assessment_before_repos * mem_combat.swarm_count + ccb::sim::random::range(
                                               player_character.world(),  0, 5 ) <=
                                           mem_combat.assess_enemy * mem_combat.swarm_count;
        if( melee_reposition_fail || range_reposition_fail ) {
            failed_reposition = true;
            mem_combat.failing_to_reposition += 1;
        } else {
            mem_combat.failing_to_reposition = 0;
        }
    }
    if( !has_effect( effect_npc_run_away ) && !has_effect( effect_npc_fire_bad ) ) {
        update_npc_panic_and_retreat( *this, here, player_character, failed_reposition );
    }
    mem_combat.panic = std::max( 0, mem_combat.panic );
    if( mem_combat.failing_to_reposition > 2 && has_effect( effect_npc_run_away ) &&
        !has_effect( effect_npc_fire_bad ) &&
        mem_combat.panic - personality.bravery < mem_combat.failing_to_reposition ) {
        mem_combat.reposition_countdown = 4;
        remove_effect( effect_npc_run_away );
        path.clear();
    }
}

bool npc::is_safe() const
{
    return ai_cache.total_danger <= 0;
}
