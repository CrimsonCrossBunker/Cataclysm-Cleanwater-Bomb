#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_infection( "infection" );
static const efftype_id effect_npc_flee_player( "npc_flee_player" );
static const efftype_id effect_pkill1_acetaminophen( "pkill1_acetaminophen" );
static const efftype_id effect_pkill1_generic( "pkill1_generic" );
static const efftype_id effect_pkill1_nsaid( "pkill1_nsaid" );
static const efftype_id effect_pkill2( "pkill2" );
static const efftype_id effect_pkill3( "pkill3" );
static const efftype_id effect_pkill_l( "pkill_l" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const faction_id faction_your_followers( "your_followers" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const npc_class_id NC_BOUNTY_HUNTER( "NC_BOUNTY_HUNTER" );

void healing_options::clear_all()
{
    bandage = false;
    disinfect = false;
    bleed = false;
    bite = false;
    infect = false;
}

bool healing_options::all_false() const
{
    return !any_true();
}

bool healing_options::any_true() const
{
    return bandage || bleed || bite || infect || disinfect;
}

void healing_options::set_all()
{
    bandage = true;
    bleed = true;
    bite = true;
    infect = true;
    disinfect = true;
}

bool npc::has_healing_item( healing_options try_to_fix )
{
    return !get_healing_item( try_to_fix, true ).is_null();
}

healing_options npc::has_healing_options()
{
    healing_options try_to_fix;
    try_to_fix.set_all();
    return has_healing_options( try_to_fix );
}

healing_options npc::has_healing_options( healing_options try_to_fix )
{
    healing_options can_fix;
    can_fix.clear_all();
    healing_options *fix_p = &can_fix;

    visit_items( [&fix_p, try_to_fix]( item * node, item * ) {
        const use_function *use = node->type->get_use( "heal" );
        if( use == nullptr ) {
            return VisitResponse::NEXT;
        }

        const iuse_actor *actor = use->get_actor_ptr();
        if( actor == nullptr ) {
            return VisitResponse::NEXT;
        }
        if( try_to_fix.bandage && !fix_p->bandage && actor->healing_bandages_power() > 0.0f ) {
            fix_p->bandage = true;
        }
        if( try_to_fix.disinfect && !fix_p->disinfect && actor->healing_disinfectant_power() > 0.0f ) {
            fix_p->disinfect = true;
        }
        if( try_to_fix.bleed && !fix_p->bleed && actor->healing_bleed_level() > 0 ) {
            fix_p->bleed = true;
        }
        if( try_to_fix.bite && !fix_p->bite && actor->healing_bite_chance() > 0 ) {
            fix_p->bite = true;
        }
        if( try_to_fix.infect && !fix_p->infect && actor->healing_infect_chance() > 0 ) {
            fix_p->infect = true;
        }
        // if we've found items for everything we're looking for, we're done
        if( ( !try_to_fix.bandage || fix_p->bandage ) &&
            ( !try_to_fix.disinfect || fix_p->disinfect ) &&
            ( !try_to_fix.bleed || fix_p->bleed ) &&
            ( !try_to_fix.bite || fix_p->bite ) &&
            ( !try_to_fix.infect || fix_p->infect ) ) {
            return VisitResponse::ABORT;
        }

        return VisitResponse::NEXT;
    } );
    return can_fix;
}

item &npc::get_healing_item( healing_options try_to_fix, bool first_best )
{
    item *best = &null_item_reference();
    visit_items( [&best, try_to_fix, first_best]( item * node, item * ) {
        const use_function *use = node->type->get_use( "heal" );
        if( use == nullptr ) {
            return VisitResponse::NEXT;
        }

        const iuse_actor *actor = use->get_actor_ptr();
        if( actor != nullptr &&
            ( ( try_to_fix.bandage && actor->healing_bandages_power() > 0.0f ) ||
              ( try_to_fix.disinfect && actor->healing_disinfectant_power() > 0.0f ) ||
              ( try_to_fix.bleed && actor->healing_bleed_level() > 0 ) ||
              ( try_to_fix.bite && actor->healing_bite_chance() > 0 ) ||
              ( try_to_fix.infect && actor->healing_infect_chance() > 0 ) ) ) {
            best = node;
            if( first_best ) {
                return VisitResponse::ABORT;
            }
        }

        return VisitResponse::NEXT;
    } );

    return *best;
}

bool npc::has_painkiller()
{
    return inventory_.inv->has_enough_painkiller( get_pain() );
}

bool npc::took_painkiller() const
{
    return has_effect( effect_pkill1_generic )  || has_effect( effect_pkill1_acetaminophen ) ||
           has_effect( effect_pkill1_nsaid ) || has_effect( effect_pkill2 ) ||
           has_effect( effect_pkill3 ) || has_effect( effect_pkill_l );
}

int npc::get_faction_ver() const
{
    return identity_.faction_api_version;
}

void npc::set_faction_ver( int new_version )
{
    identity_.faction_api_version = new_version;
}

bool npc::has_faction_relationship( const Character &you,
                                    const npc_factions::relationship flag ) const
{
    faction *p_fac = you.get_faction();
    if( !identity_.my_fac || !p_fac ) {
        return false;
    }

    return identity_.my_fac->has_relationship( p_fac->id, flag );
}

bool npc::is_ally( const Character &p ) const
{
    if( p.getID() == getID() ) {
        return true;
    }
    if( p.has_native_player_control() ||
        ( p.world() != nullptr && p.world()->controls() != nullptr &&
          p.world()->controls()->controlled( p ) ) ) {
        if( identity_.my_fac && identity_.my_fac->id == faction_your_followers ) {
            return true;
        }
        if( identity_.faction_api_version < 2 ) {
            // legacy attitude support so let's be specific here
            if( attitude == NPCATT_FOLLOW || attitude == NPCATT_LEAD ||
                attitude == NPCATT_WAIT || mission == NPC_MISSION_ACTIVITY ||
                mission == NPC_MISSION_TRAVELLING || mission == NPC_MISSION_GUARD_ALLY ||
                mission == NPC_MISSION_CAMP_RESIDENT || has_companion_mission() ) {
                return true;
            }
        }
    } else {
        if( identity_.my_fac && p.get_faction() && identity_.my_fac->id == p.get_faction()->id ) {
            return true;
        }
        if( identity_.faction_api_version < 2 ) {
            const ccb::sim::WorldRuntime *const rt = world();
            if( rt == nullptr || rt->primary_character() == nullptr ) {
                return false;
            }
            Character &player_character = rt->player();
            if( is_ally( player_character ) && p.is_ally( player_character ) ) {
                return true;
            }
            if( get_attitude_group( get_attitude() ) ==
                get_attitude_group( p.get_attitude() ) ) {
                return true;
            }
        }
    }
    return false;
}

bool npc::is_player_ally() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return false;
    }
    return is_ally( rt->player() );
}

bool npc::is_friendly( const Character &p ) const
{
    const bool controlled = p.has_native_player_control() ||
                            ( p.world() != nullptr && p.world()->controls() != nullptr &&
                              p.world()->controls()->controlled( p ) );
    return is_ally( p ) || ( controlled && ( is_walking_with() || is_player_ally() ) );
}

bool npc::is_minion() const
{
    return is_player_ally() && op_of_u.trust >= 5;
}

bool npc::guaranteed_hostile() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt != nullptr && rt->primary_character() != nullptr &&
        attitude_to( rt->player() ) == Attitude::HOSTILE ) {
        return true;
    }
    return is_enemy() || ( identity_.my_fac && identity_.my_fac->likes_u < -10 );
}

bool npc::is_walking_with() const
{
    return attitude == NPCATT_FOLLOW || attitude == NPCATT_LEAD || attitude == NPCATT_WAIT;
}

bool npc::can_follow_player_now() const
{
    if( !is_following() ) {
        return false;
    }
    if( has_flag( json_flag_CANNOT_MOVE ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return false;
    }
    const Character &player = rt->player();
    if( player.body_state().in_vehicle && !body_state_.in_vehicle ) {
        return false;
    }
    if( player.body_state().in_vehicle && body_state_.in_vehicle ) {
        return false;
    }
    return true;
}

int npc::desired_follow_radius() const
{
    return rules.has_flag( ally_rule::follow_close ) ? follow_distance() : 6;
}

bool npc::is_obeying( const Character &p ) const
{
    const bool controlled = p.has_native_player_control() ||
                            ( p.world() != nullptr && p.world()->controls() != nullptr &&
                              p.world()->controls()->controlled( p ) );
    return is_ally( p ) && ( ( controlled && is_walking_with() ) || is_stationary( true ) );
}

bool npc::is_following() const
{
    return attitude == NPCATT_FOLLOW || attitude == NPCATT_WAIT;
}

bool npc::is_leader() const
{
    return attitude == NPCATT_LEAD;
}

bool npc::is_enemy() const
{
    return attitude == NPCATT_KILL || attitude == NPCATT_FLEE;
}

bool npc::is_stationary( bool include_guards ) const
{
    if( include_guards && is_guarding() ) {
        return true;
    }
    return ( !is_following() && mission == NPC_MISSION_SHELTER ) || mission == NPC_MISSION_SHOPKEEP ||
           has_effect( effect_infection );
}

bool npc::is_guarding( ) const
{
    return mission == NPC_MISSION_GUARD || mission == NPC_MISSION_GUARD_ALLY || is_patrolling();
}

bool npc::is_patrolling() const
{
    return mission == NPC_MISSION_GUARD_PATROL;
}

bool npc::has_player_activity() const
{
    return mind_.activity && mission == NPC_MISSION_ACTIVITY && attitude == NPCATT_ACTIVITY;
}

bool npc::is_travelling() const
{
    return mission == NPC_MISSION_TRAVELLING;
}

Creature::Attitude npc::attitude_to( const Creature &other ) const
{
    const auto same_as = []( const Creature * lhs, const Creature * rhs ) {
        return &lhs == &rhs;
    };

    for( const weak_ptr_fast<Creature> &buddy : ai_cache.friends ) {
        if( same_as( &other, buddy.lock().get() ) ) {
            return Creature::Attitude::FRIENDLY;
        }
    }
    for( const weak_ptr_fast<Creature> &enemy : ai_cache.hostile_guys ) {
        if( same_as( &other, enemy.lock().get() ) ) {
            return Creature::Attitude::HOSTILE;
        }
    }
    for( const weak_ptr_fast<Creature> &neutral : ai_cache.neutral_guys ) {
        if( same_as( &other, neutral.lock().get() ) ) {
            return Creature::Attitude::NEUTRAL;
        }
    }

    if( const Character *guy_ptr = other.as_character() ) {
        const Character &guy = *guy_ptr;
        // check faction relationships first
        if( has_faction_relationship( guy, npc_factions::relationship::kill_on_sight ) ) {
            return Attitude::HOSTILE;
        } else if( has_faction_relationship( guy, npc_factions::relationship::watch_your_back ) ) {
            return Attitude::FRIENDLY;
        }
    }

    const ccb::sim::WorldRuntime *const rt = world();
    if( rt != nullptr && rt->primary_character() != nullptr ) {
        Character &player_character = rt->player();
        if( is_player_ally() ) {
            // Friendly NPCs share player's alliances
            return player_character.attitude_to( other );
        }

        if( other.script_actor_kind() == "npc" ) {
            // Hostile NPCs are also hostile towards player's allies
            if( is_enemy() && other.attitude_to( player_character ) == Attitude::FRIENDLY ) {
                return Attitude::HOSTILE;
            }

            return Attitude::NEUTRAL;
        } else if( other.script_actor_kind() == "avatar" ) {
            // For now, make it symmetric.
            return other.attitude_to( *this );
        }
    } else if( other.script_actor_kind() == "npc" || other.script_actor_kind() == "avatar" ) {
        return Attitude::NEUTRAL;
    }

    // TODO: Get rid of the ugly cast without duplicating checks
    const monster &m = dynamic_cast<const monster &>( other );
    switch( m.attitude( this ) ) {
        case MATT_FOLLOW:
        case MATT_FPASSIVE:
        case MATT_IGNORE:
        case MATT_FLEE:
            if( m.has_flag( mon_flag_HIT_AND_RUN ) ) {
                return Attitude::HOSTILE;
            } else {
                return Attitude::NEUTRAL;
            }
        case MATT_FRIEND:
            return Attitude::FRIENDLY;
        case MATT_ATTACK:
            return Attitude::HOSTILE;
        case MATT_NULL:
        case NUM_MONSTER_ATTITUDES:
            break;
    }

    return Attitude::NEUTRAL;
}

void npc::npc_dismount()
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    if( !body_state_.mounted_creature || !has_effect( effect_riding ) ) {
        add_msg_debug( debugmode::DF_NPC,
                       "NPC %s tried to dismount, but they have no mount, or they are not riding",
                       disp_name() );
        return;
    }
    std::optional<tripoint_bub_ms> pnt;
    for( const tripoint_bub_ms &elem : here.points_in_radius( pos_bub( here ), 1 ) ) {
        if( ccb::domains::game::is_empty( *rt, elem ) ) {
            pnt = elem;
            break;
        }
    }
    if( !pnt ) {
        add_msg_debug( debugmode::DF_NPC, "NPC %s could not find a place to dismount.", disp_name() );
        return;
    }
    remove_effect( effect_riding );
    if( body_state_.mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) &&
        !body_state_.mounted_creature->type->mech_weapon.is_empty() ) {
        get_wielded_item().remove_item();
    }
    body_state_.mounted_creature->remove_effect( effect_ridden );
    body_state_.mounted_creature->add_effect( effect_controlled, 5_turns );
    body_state_.mounted_creature = nullptr;
    setpos( here, *pnt );
    mod_moves( -get_speed() );
}

std::map<damage_type_id, int> npc::smash_ability() const
{
    if( is_hallucination() || ( is_player_ally() && !rules.has_flag( ally_rule::allow_bash ) ) ) {
        // Not allowed to bash
        return {};
    }

    return Character::smash_ability();
}

float npc::danger_assessment() const
{
    return ai_cache.danger_assessment;
}

float npc::average_damage_dealt()
{
    item &weap = get_wielded_item() ? *get_wielded_item() : null_item_reference();
    return static_cast<float>( ccb::domains::character::melee_value( *this,  weap ) );
}

bool npc::bravery_check( int diff ) const
{
    return dice( world(),  10 + personality.bravery, 6 ) >= dice( world(),  diff, 4 );
}

bool npc::emergency() const
{
    return emergency( ai_cache.danger_assessment );
}

bool npc::emergency( float danger ) const
{
    return danger > ( personality.bravery * 3 * hp_percentage() ) / 100.0;
}

//Check if this npc is currently in the list of active npcs.
//Active npcs are the npcs near the player that are actively simulated.
bool npc::is_active() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    return rt != nullptr && rt->creatures() != nullptr &&
           rt->creatures()->creature_at<npc>( pos_bub() ) == this;
}

int npc::follow_distance() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ||
        rt->active_map_context() == nullptr ) {
        return rules.has_flag( ally_rule::follow_distance_2 ) ? 2 : 4;
    }
    Character &player_character = rt->player();
    map &here = rt->current_map();
    // HACK: If the player is standing on stairs, follow closely
    // This makes the stair hack less painful to use
    if( is_walking_with() &&
        ( here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, player_character.pos_bub() ) ||
          here.has_flag( ter_furn_flag::TFLAG_GOES_UP, player_character.pos_bub() ) ) ) {
        return 1;
    }
    // Uses ally_rule follow_distance_2 to determine if should follow by 2 or 4 tiles
    if( rules.has_flag( ally_rule::follow_distance_2 ) ) {
        return 2;
    }
    // If NPC doesn't see player, change follow distance to 2
    if( !sees( here,  player_character ) ) {
        return 2;
    }
    return 4;
}

std::string npc_attitude_id( npc_attitude att )
{
    static const std::map<npc_attitude, std::string> npc_attitude_ids = {
        { NPCATT_NULL, "NPCATT_NULL" },
        { NPCATT_TALK, "NPCATT_TALK" },
        { NPCATT_FOLLOW, "NPCATT_FOLLOW" },
        { NPCATT_LEAD, "NPCATT_LEAD" },
        { NPCATT_WAIT, "NPCATT_WAIT" },
        { NPCATT_MUG, "NPCATT_MUG" },
        { NPCATT_WAIT_FOR_LEAVE, "NPCATT_WAIT_FOR_LEAVE" },
        { NPCATT_KILL, "NPCATT_KILL" },
        { NPCATT_FLEE, "NPCATT_FLEE" },
        { NPCATT_FLEE_TEMP, "NPCATT_FLEE_TEMP" },
        { NPCATT_HEAL, "NPCATT_HEAL" },
        { NPCATT_ACTIVITY, "NPCATT_ACTIVITY" },
        { NPCATT_RECOVER_GOODS, "NPCATT_RECOVER_GOODS" },
        { NPCATT_LEGACY_1, "NPCATT_LEGACY_1" },
        { NPCATT_LEGACY_2, "NPCATT_LEGACY_2" },
        { NPCATT_LEGACY_3, "NPCATT_LEGACY_3" },
        { NPCATT_LEGACY_4, "NPCATT_LEGACY_4" },
        { NPCATT_LEGACY_5, "NPCATT_LEGACY_5" },
        { NPCATT_LEGACY_6, "NPCATT_LEGACY_6" },
    };
    const auto &iter = npc_attitude_ids.find( att );
    if( iter == npc_attitude_ids.end() ) {
        debugmsg( "Invalid attitude: %d", att );
        return "NPCATT_INVALID";
    }

    return iter->second;
}

std::optional<int> npc::closest_enemy_to_friendly_distance() const
{
    return ai_cache.closest_enemy_to_friendly_distance();
}

const std::vector<weak_ptr_fast<Creature>> &npc::get_cached_friends() const
{
    return ai_cache.friends;
}

std::string npc_attitude_name( npc_attitude att )
{
    switch( att ) {
        // Don't care/ignoring player
        case NPCATT_NULL:
            return _( "Ignoring" );
        // Move to and talk to player
        case NPCATT_TALK:
            return _( "Wants to talk" );
        // Follow the player
        case NPCATT_FOLLOW:
            return _( "Following" );
        // Lead the player, wait for them if they're behind
        case NPCATT_LEAD:
            return _( "Leading" );
        // Waiting for the player
        case NPCATT_WAIT:
            return _( "Waiting for you" );
        // Mug the player
        case NPCATT_MUG:
            return _( "Mugging you" );
        // Attack the player if our patience runs out
        case NPCATT_WAIT_FOR_LEAVE:
            return _( "Waiting for you to leave" );
        // Kill the player
        case NPCATT_KILL:
            return _( "Attacking to kill" );
        // Get away from the player
        case NPCATT_FLEE:
        case NPCATT_FLEE_TEMP:
            return _( "Fleeing" );
        // Get to the player and heal them
        case NPCATT_HEAL:
            return _( "Healing you" );
        case NPCATT_ACTIVITY:
            return _( "Performing a task" );
        case NPCATT_RECOVER_GOODS:
            return _( "Trying to recover stolen goods" );
        case NPCATT_LEGACY_1:
        case NPCATT_LEGACY_2:
        case NPCATT_LEGACY_3:
        case NPCATT_LEGACY_4:
        case NPCATT_LEGACY_5:
        case NPCATT_LEGACY_6:
            return _( "ERROR!  Legacy Attitude" );
        default:
            break;
    }

    debugmsg( "Invalid attitude: %d", att );
    return _( "Unknown attitude" );
}

attitude_group npc::get_attitude_group( npc_attitude att ) const
{
    switch( att ) {
        case NPCATT_MUG:
        case NPCATT_WAIT_FOR_LEAVE:
        case NPCATT_KILL:
            return attitude_group::hostile;
        case NPCATT_FLEE:
        case NPCATT_FLEE_TEMP:
            return attitude_group::fearful;
        case NPCATT_FOLLOW:
        case NPCATT_ACTIVITY:
        case NPCATT_LEAD:
            return attitude_group::friendly;
        default:
            break;
    }
    return attitude_group::neutral;
}

void npc::set_unique_id( const std::string &id )
{
    if( !unique_id.empty() ) {
        debugmsg( "Tried to set unique_id of npc with one already of value: ", unique_id );
    } else {
        unique_id = id;
        if( ccb::sim::WorldRuntime *const rt = world(); rt != nullptr ) {
            ccb::domains::game::update_unique_npc_location( *rt, id, project_to<coords::om>( pos_abs().xy() ) );
        }
    }
}

std::string npc::get_unique_id() const
{
    return unique_id;
}

std::uint64_t npc::platform_identity_generation() const noexcept
{
    return platform_identity_generation_;
}

void npc::set_mission( npc_mission new_mission )
{
    if( new_mission != mission ) {
        previous_mission = mission;
        mission = new_mission;
    }
    if( mission == NPC_MISSION_ACTIVITY ) {
        current_activity_id = mind_.activity.id();
    }
}

bool npc::has_activity() const
{
    return mission == NPC_MISSION_ACTIVITY && attitude == NPCATT_ACTIVITY;
}

character_id npc::follower_leader_id() const
{
    if( follower_leader_.is_valid() ) {
        return follower_leader_;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return character_id();
    }
    return rt->player().getID();
}

Character *npc::follower_leader() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt == nullptr || rt->primary_character() == nullptr ) {
        return nullptr;
    }
    Character &host = rt->player();
    if( !follower_leader_.is_valid() || follower_leader_ == host.getID() ) {
        return host.is_dead_state() ? nullptr : &host;
    }
    cata_assert( rt->creatures() != nullptr );
    Character *leader = rt->creatures()->critter_by_id<Character>( follower_leader_ );
    if( !leader || leader->is_dead_state() ||
        !( leader->has_native_player_control() ||
           ( leader->world() != nullptr && leader->world()->controls() != nullptr &&
             leader->world()->controls()->controlled( *leader ) ) ) ) {
        return nullptr;
    }
    cata_assert( rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    if( !here.has_loaded_submap( leader->pos_bub() ) ) {
        return nullptr;
    }
    return leader;
}

void npc::set_follower_leader( character_id leader )
{
    if( follower_leader_ == leader ) {
        return;
    }
    follower_leader_ = leader;
    last_player_seen_pos.reset();
    clear_committed_goal();
    path.clear();
    autonomy = {};
}

bool npc::is_autonomy_teammate( const Character &other ) const
{
    if( other.getID() == follower_leader_id() ) {
        return true;
    }
    const npc *peer = other.as_npc();
    const bool peer_controlled = peer != nullptr &&
                                 ( peer->has_native_player_control() ||
                                   ( peer->world() != nullptr && peer->world()->controls() != nullptr &&
                                     peer->world()->controls()->controlled( *peer ) ) );
    return peer && !peer_controlled && peer->is_player_ally() &&
           peer->follower_leader_id() == follower_leader_id();
}

npc_attitude npc::get_attitude() const
{
    return attitude;
}

void npc::set_attitude( npc_attitude new_attitude )
{
    if( new_attitude == attitude ) {
        return;
    }
    previous_attitude = attitude;
    if( new_attitude == NPCATT_FLEE ) {
        new_attitude = NPCATT_FLEE_TEMP;
    }
    if( new_attitude == NPCATT_FLEE_TEMP && !has_effect( effect_npc_flee_player ) ) {
        add_effect( effect_npc_flee_player, 24_hours );
    }

    add_msg_debug( debugmode::DF_NPC, "%s changes attitude from %s to %s",
                   get_name(), npc_attitude_id( attitude ), npc_attitude_id( new_attitude ) );
    attitude_group new_group = get_attitude_group( new_attitude );
    attitude_group old_group = get_attitude_group( attitude );
    const ccb::sim::WorldRuntime *const rt = world();
    if( new_group != old_group && !is_fake() && rt != nullptr &&
        rt->active_map_context() != nullptr && rt->player_view() != nullptr &&
        rt->player_view()->sees( rt->current_map(), *this ) ) {
        switch( new_group ) {
            case attitude_group::hostile:
                add_msg_if_npc( m_bad, _( "<npcname> gets angry!" ) );
                break;
            case attitude_group::fearful:
                add_msg_if_npc( m_warning, _( "<npcname> gets scared!" ) );
                break;
            default:
                if( old_group == attitude_group::hostile ) {
                    add_msg_if_npc( m_good, _( "<npcname> calms down." ) );
                } else if( old_group == attitude_group::fearful ) {
                    add_msg_if_npc( _( "<npcname> is no longer afraid." ) );
                }
                break;
        }
    }
    attitude = new_attitude;
}

bool npc::theft_witness_compare( const npc *lhs, const npc *rhs )
{
    const auto class_score = []( const npc * const guy ) {
        // Apparently a guard?
        if( guy->myclass == NC_BOUNTY_HUNTER ) {
            return 0;
            // If the guard? doesn't notice, the shopkeep will complain
            // Because they're probably the person who you have to talk to
            // and so will ensure the theft is noticed
        } else if( guy->mission == NPC_MISSION_SHOPKEEP ) {
            return 1;
            // Patrolling NPCs more likely to notice/be guards?
        } else if( guy->mission == NPC_MISSION_GUARD_PATROL ) {
            return 2;
        }
        return 3;
    };
    return class_score( lhs ) < class_score( rhs );
}
