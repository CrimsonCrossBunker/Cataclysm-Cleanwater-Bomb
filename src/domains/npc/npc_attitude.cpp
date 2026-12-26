#include "npc_internal.h"
#include "domains/character/character.h"
#include "domains/character/player_control.h"
#include "domains/creatures/monster.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_perception_cache.h"
#include "domains/systems/cata_assert.h"
#include "sim/world/world_runtime.h"

static const faction_id faction_your_followers( "your_followers" );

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

bool npc::guaranteed_hostile() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    if( rt != nullptr && rt->primary_character() != nullptr &&
        attitude_to( rt->player() ) == Attitude::HOSTILE ) {
        return true;
    }
    return is_enemy() || ( identity_.my_fac && identity_.my_fac->likes_u < -10 );
}

int npc::desired_follow_radius() const
{
    return rules.has_flag( ally_rule::follow_close ) ? follow_distance() : 6;
}

Creature::Attitude npc::attitude_to( const Creature &other ) const
{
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
    if( !ccb::domains::npcs::cached_npc_sees_player( *this, here, player_character ) ) {
        return 2;
    }
    return 4;
}
