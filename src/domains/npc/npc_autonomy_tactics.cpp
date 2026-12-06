#include "domains/npc/npc.h"

#include <algorithm>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/items/flag.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/systems/translations.h"
#include "domains/character/char_combat_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
bool on_shot_line( const tripoint_bub_ms &from, const tripoint_bub_ms &target,
                   const tripoint_bub_ms &position )
{
    if( from.z() != position.z() || from == target || rl_dist( from, target ) > 40 ||
        rl_dist( from, position ) >= rl_dist( from, target ) ) {
        return false;
    }
    const auto ray = line_to( from, target );
    return std::any_of( ray.begin(), ray.end(), [&position]( const tripoint_bub_ms & p ) {
        return rl_dist( p, position ) <= 1;
    } );
}
struct tactical_friend_entry {
    const Character *character;
    const npc *companion;
};

struct tactical_firing_lane {
    std::vector<tripoint_bub_ms> points;
    tripoint_bub_ms origin;
    int length;
};

struct tactical_score_context {
    const npc &self;
    map &here;
    const Creature *target;
    const item_location &weapon;
    bool shooter;
    bool vulnerable;
    int preferred_range;
    const std::vector<const Creature *> &threats;
    const std::vector<tactical_friend_entry> &friends;
    const std::vector<tactical_firing_lane> &firing_lanes;
    const npc *protected_ally;
    tripoint_bub_ms leader;
};

std::vector<const Creature *> collect_tactical_threats(
    const tripoint_bub_ms &self_pos, const Creature *target,
    const std::vector<weak_ptr_fast<Creature>> &hostile_guys )
{
    std::vector<const Creature *> threats;
    for( const auto &weak : hostile_guys ) {
        if( const auto enemy = weak.lock() ) {
            threats.push_back( enemy.get() );
        }
    }
    if( std::find( threats.begin(), threats.end(), target ) == threats.end() ) {
        threats.push_back( target );
    }
    // Local positioning evaluates only the eight nearest known threats, never new unseen enemies.
    const auto nearer = [&self_pos]( const Creature * a, const Creature * b ) {
        return rl_dist( self_pos, a->pos_bub() ) < rl_dist( self_pos, b->pos_bub() );
    };
    if( threats.size() > 8 ) {
        std::partial_sort( threats.begin(), threats.begin() + 8, threats.end(), nearer );
        threats.resize( 8 );
    }
    return threats;
}

std::vector<tactical_friend_entry> collect_tactical_friends(
    const npc &self, const std::vector<weak_ptr_fast<Creature>> &cached_friends,
    const npc *&protected_ally )
{
    std::vector<tactical_friend_entry> friends;
    for( const auto &weak : cached_friends ) {
        if( const auto ally = weak.lock() ) {
            if( const Character *person = ally->as_character() ) {
                if( person != &self && friends.size() < 12 ) {
                    friends.push_back( { person, person->as_npc() } );
                }
            }
        }
    }
    protected_ally = nullptr;
    for( const tactical_friend_entry &entry : friends ) {
        const npc *companion = entry.companion;
        if( companion && self.is_autonomy_teammate( *companion ) &&
            rl_dist( self.pos_bub(), companion->pos_bub() ) <= 4 &&
            ( companion->autonomy.recovering_until > calendar::now( self.world() ) ||
              companion->autonomy.withdrawing_until > calendar::now( self.world() ) ) ) {
            if( !protected_ally || companion->hp_percentage() < protected_ally->hp_percentage() ) {
                protected_ally = companion;
            }
        }
    }
    return friends;
}

std::vector<tactical_firing_lane> collect_tactical_firing_lanes(
    const npc &self, map &here, const Creature *target,
    const std::vector<tactical_friend_entry> &friends )
{
    std::vector<tactical_firing_lane> firing_lanes;
    for( const tactical_friend_entry &entry : friends ) {
        const Character *ally = entry.character;
        const item_location ally_weapon = ally->get_wielded_item();
        if( !ally_weapon || !ally_weapon->is_gun() || ally_weapon->ammo_remaining() <= 0 ) {
            continue;
        }
        const npc *companion = entry.companion;
        const auto planned = companion ? companion->autonomy.attack_target.lock() :
                             shared_ptr_fast<Creature>();
        const tripoint_bub_ms aim = planned && self.sees( here, *planned ) ?
                                    planned->pos_bub() : target->pos_bub();
        const int distance = rl_dist( ally->pos_bub(), aim );
        if( distance > 0 && distance <= 40 && ally->posz() == self.posz() && aim.z() == self.posz() ) {
            firing_lanes.push_back( { line_to( ally->pos_bub(), aim ), ally->pos_bub(), distance } );
        }
    }
    return firing_lanes;
}

int score_tactical_position( const tactical_score_context &ctx, const tripoint_bub_ms &p )
{
    int result = 0;
    const int range = rl_dist( p, ctx.target->pos_bub() );
    if( ctx.shooter && !ctx.vulnerable ) {
        result -= std::abs( range - ctx.preferred_range ) * 5;
        if( !ctx.here.sees( p, ctx.target->pos_bub(),
                            ccb::domains::items::gun_range( *( ctx.weapon ), &ctx.self ) ) ) {
            result -= 35;
        }
    }
    for( const Creature *enemy : ctx.threats ) {
        const int distance = rl_dist( p, enemy->pos_bub() );
        result -= std::max( 0, ( ctx.vulnerable ? 6 : ctx.shooter ? 4 : 1 ) - distance ) * 18;
        if( ctx.vulnerable && ctx.here.sees( enemy->pos_bub(), p, -1 ) ) {
            result -= 20;
        }
    }
    for( const tactical_friend_entry &entry : ctx.friends ) {
        const Character *ally = entry.character;
        if( ctx.shooter && on_shot_line( p, ctx.target->pos_bub(), ally->pos_bub() ) ) {
            result -= 50;
        }
        // Leave room around the wounded and the teammate already treating them.
        if( ally->hp_percentage() < 35 && rl_dist( p, ally->pos_bub() ) == 1 ) {
            result -= 5;
        }
    }
    for( const tactical_firing_lane &lane : ctx.firing_lanes ) {
        if( rl_dist( lane.origin, p ) < lane.length &&
        std::any_of( lane.points.begin(), lane.points.end(), [&p]( const auto & pt ) {
        return rl_dist( pt, p ) <= 1;
        } ) ) {
            result -= 35;
        }
    }
    if( ctx.protected_ally && !ctx.vulnerable ) {
        result -= std::max( 0, rl_dist( p, ctx.protected_ally->pos_bub() ) - 2 ) * 10;
        if( ctx.protected_ally->autonomy.withdrawing_until > calendar::now(
                ctx.protected_ally->world() ) ) {
            const int screen_range = std::max( 1,
                                               rl_dist( ctx.protected_ally->pos_bub(), ctx.target->pos_bub() ) - 2 );
            result -= std::abs( range - screen_range ) * 8;
        }
    }
    result -= std::max( 0, rl_dist( p, ctx.leader ) - ctx.self.follow_distance() - 2 ) * 8;
    if( ctx.self.autonomy.tactical_goal && ctx.here.get_bub( *ctx.self.autonomy.tactical_goal ) == p &&
        ctx.self.autonomy.tactical_enemy && *ctx.self.autonomy.tactical_enemy == ctx.target->pos_abs() ) {
        result += 2;
    }
    return result;
}
} // namespace

bool npc::autonomous_tactical_step()
{
    const Creature *target = current_target();
    const Character *leader_character = follower_leader();
    if( !leader_character || !is_player_ally() || attitude != NPCATT_FOLLOW || !target ||
        body_state_.in_vehicle || mind_.activity || in_sleep_state() ||
        is_hallucination() || has_flag( json_flag_CANNOT_MOVE ) ||
        rules.engagement == combat_engagement::NO_MOVE ||
        rules.engagement == combat_engagement::FREE_FIRE ||
        rules.has_flag( ally_rule::hold_the_line ) ||
        calendar::now( world() ) == autonomy.tactics_checked || target->posz() != posz() ||
        rl_dist( pos_bub(), target->pos_bub() ) > 30 ) {
        return false;
    }
    autonomy.tactics_checked = calendar::now( world() );
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const item_location weapon = get_wielded_item();
    const bool shooter = weapon && weapon->is_gun() && rules.has_flag( ally_rule::use_guns );
    const bool vulnerable = hp_percentage() < 40 || ( shooter && weapon->ammo_remaining() == 0 );
    if( hp_percentage() < 35 ) {
        autonomy.withdrawing_until = calendar::now( world() ) + 3_seconds;
    }
    const int effective_range = shooter ? std::max( 1, confident_shoot_range( *weapon,
                                ccb::domains::character::most_accurate_aiming_method_limit( *this, *weapon ) ) ) : 1;
    const int preferred_range = shooter ? std::clamp( rl_dist( pos_bub(), target->pos_bub() ),
                                std::min( 4, effective_range ), effective_range ) : 1;

    const std::vector<const Creature *> threats =
        collect_tactical_threats( pos_bub(), target, ai_cache.hostile_guys );
    const npc *protected_ally = nullptr;
    const std::vector<tactical_friend_entry> friends =
        collect_tactical_friends( *this, ai_cache.friends, protected_ally );
    const std::vector<tactical_firing_lane> firing_lanes =
        collect_tactical_firing_lanes( *this, here, target, friends );

    const tripoint_bub_ms leader = leader_character->pos_bub();
    const tactical_score_context score_ctx{
        *this, here, target, weapon, shooter, vulnerable, preferred_range,
        threats, friends, firing_lanes, protected_ally, leader
    };
    const int current_score = score_tactical_position( score_ctx, pos_bub() );

    std::vector<std::pair<int, tripoint_bub_ms>> positions;
    for( const tripoint_bub_ms &p : here.points_in_radius( pos_bub(), 3 ) ) {
        if( p == pos_bub() || p == leader || !here.inbounds( p ) ||
            !ccb::domains::game::is_empty( *wr, p ) ||
            autonomous_position_reserved( here.get_abs( p ), false ) || !could_move_onto( p ) ||
            sees_dangerous_field( p ) || is_no_go_position( here.get_abs( p ) ) ||
            ( ( rules.has_flag( ally_rule::forbid_engage ) || rules.engagement == combat_engagement::NONE ) &&
              rl_dist( p, target->pos_bub() ) < rl_dist( pos_bub(), target->pos_bub() ) ) ) {
            continue;
        }
        const int candidate = score_tactical_position( score_ctx, p ) -
                              std::max( 0, rl_dist( pos_bub(), p ) - 1 ) * 3;
        if( candidate > current_score + 8 ) {
            positions.emplace_back( candidate, p );
        }
    }
    std::stable_sort( positions.begin(), positions.end(), []( const auto & a, const auto & b ) {
        return a.first > b.first;
    } );
    const auto previous_path = path;
    std::optional<tripoint_bub_ms> best;
    for( size_t i = 0; i < std::min<size_t>( positions.size(), 6 ); ++i ) {
        if( update_path( positions[i].second, true ) && !path.empty() ) {
            const bool unsafe_route = std::any_of( path.begin(), path.end(), [this, &here]( const auto & p ) {
                return sees_dangerous_field( p ) || is_no_go_position( here.get_abs( p ) );
            } );
            if( !unsafe_route ) {
                best = positions[i].second;
                break;
            }
        }
    }
    if( !best ) {
        path = previous_path;
        autonomy.tactical_goal.reset();
        return false;
    }
    autonomy.tactical_goal = here.get_abs( *best );
    autonomy.position_until = calendar::now( world() ) + 2_seconds;
    autonomy.tactical_enemy = target->pos_abs();
    autonomy.reason = vulnerable ? _( "Seeking a safer position before recovering." ) :
                      protected_ally ? _( "Covering a recovering or withdrawing teammate." ) :
                      _( "Keeping weapon distance and clearing friendly firing lanes." );
    if( vulnerable ) {
        autonomous_announce( "retreat", _( "I need to fall back!" ), true );
    } else if( protected_ally ) {
        autonomous_announce( "cover", _( "I'll cover our teammate." ) );
    }
    move_to_next();
    return true;
}
