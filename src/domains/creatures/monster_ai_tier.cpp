#include "domains/creatures/monster_ai_tier.h"

#include <cstdint>
#include <utility>

#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/creatures/scent_map.h"
#include "domains/map/field.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/submap.h"
#include "domains/npc/npc.h"
#include "domains/systems/coordinates_algorithms.h"
#include "domains/map/point.h"
#include "domains/vehicles/vehicle.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::creatures
{

MonsterTierTurnContext build_monster_tier_context(
    const ccb::sim::WorldRuntime &wr, const Character &player, const map &primary )
{
    MonsterTierTurnContext ctx;
    ctx.player_pos = player.pos_bub( primary );
    ctx.now = calendar::now( &wr );
    ctx.turn_index = to_turns<std::int64_t>( ctx.now - calendar::turn_zero );
    ctx.daily_tick = calendar::once_every( const_cast<ccb::sim::WorldRuntime *>( &wr ), 1_days );
    ctx.world_valid = true;

    if( wr.creatures() != nullptr ) {
        for( const npc &guy : wr.creatures()->all_npcs() ) {
            if( !guy.is_dead() && primary.inbounds( guy.pos_abs() ) ) {
                ctx.npc_positions.push_back( guy.pos_bub( primary ) );
            }
        }
    }
    for( int z = primary.min_z(); z <= primary.max_z(); ++z ) {
        const level_cache *const lc = primary.get_cache_lazy( z );
        if( lc == nullptr ) {
            continue;
        }
        for( const vehicle *veh : lc->active_vehicle_list ) {
            if( veh != nullptr && ( veh->velocity != 0 || veh->vertical_velocity != 0 ||
                                    veh->cruise_velocity != 0 ) ) {
                ctx.moving_veh_positions.push_back( veh->pos_bub( primary ) );
            }
        }
    }
    return ctx;
}

std::uint64_t monster_ai_bucket_key( const monster &mon ) noexcept
{
    if( mon.uid().is_valid() ) {
        return static_cast<std::uint64_t>( mon.uid().get_value() );
    }
    const tripoint_abs_ms abs_p = mon.pos_abs();
    const std::uint64_t x = static_cast<std::uint64_t>( static_cast<std::uint32_t>( abs_p.x() ) );
    const std::uint64_t y = static_cast<std::uint64_t>( static_cast<std::uint32_t>( abs_p.y() ) );
    const std::uint64_t z = static_cast<std::uint64_t>( static_cast<std::uint32_t>( abs_p.z() ) );
    return ( x * 0x9E3779B97F4A7C15ULL ) ^ ( y * 0xBF58476D1CE4E5B9ULL ) ^
           ( z * 0x94D049BB133111EBULL );
}

MonsterAiTier classify_monster_ai_tier(
    const MonsterTierTurnContext &ctx, const ccb::sim::WorldRuntime &wr,
    const map &here, const monster &mon )
{
    if( !ctx.world_valid || ctx.daily_tick ||
        mon.is_dead() || mon.is_hallucination() || mon.is_friendly_monster() ||
        mon.is_pet() || !mon.mission_ids.empty() || mon.mounted_player != nullptr ||
        !mon.is_wandering() || mon.has_dest() || mon.dragged_foe_id.is_valid() ||
        mon.wandf > 0 || mon.ai_wake_until() > ctx.now ||
        mon.get_hp() < mon.get_hp_max() ||
        !mon.get_effects().empty() || !mon.type->emit_fields.empty() ) {
        return MonsterAiTier::full;
    }

    const tripoint_bub_ms mon_bub = mon.pos_bub( here );
    if( !here.inbounds( mon_bub ) ) {
        return MonsterAiTier::full;
    }

    const int player_dist = rl_dist( mon_bub, ctx.player_pos );
    if( player_dist <= 24 ) {
        return MonsterAiTier::full;
    }

    const level_cache *const lc = here.get_cache_lazy( mon_bub.z() );
    if( lc != nullptr ) {
        if( ( !lc->seen_cache_empty && lc->seen_cache[mon_bub.x()][mon_bub.y()] > 0.0f ) ||
            ( !lc->camera_cache_empty && lc->camera_cache[mon_bub.x()][mon_bub.y()] > 0.0f ) ||
            ( !lc->floor_blocked_seen_empty &&
              lc->floor_blocked_seen_cache[mon_bub.x()][mon_bub.y()] > 0.0f ) ) {
            return MonsterAiTier::full;
        }
    }

    for( const tripoint_bub_ms &npc_pos : ctx.npc_positions ) {
        if( rl_dist( mon_bub, npc_pos ) <= 16 ) {
            return MonsterAiTier::full;
        }
    }
    for( const tripoint_bub_ms &veh_pos : ctx.moving_veh_positions ) {
        if( rl_dist( mon_bub, veh_pos ) <= 16 ) {
            return MonsterAiTier::full;
        }
    }

    if( const scent_map *const scents = wr.scent() ) {
        if( scents->inbounds( mon_bub ) && scents->get_unsafe( mon_bub ) > 0 ) {
            return MonsterAiTier::full;
        }
    }

    for( int dy = -1; dy <= 1; ++dy ) {
        for( int dx = -1; dx <= 1; ++dx ) {
            const tripoint_bub_ms adj( mon_bub.x() + dx, mon_bub.y() + dy, mon_bub.z() );
            if( !here.inbounds( adj ) ) {
                continue;
            }
            point_sm_ms sm_off;
            const submap *const sm = here.unsafe_get_submap_at( adj, sm_off );
            if( sm == nullptr || sm->field_count <= 0 ) {
                continue;
            }
            const field &f = sm->get_field( sm_off );
            if( dx == 0 && dy == 0 ) {
                if( f.field_count() > 0 ) {
                    return MonsterAiTier::full;
                }
            } else if( f.find_field( fd_fire ) != nullptr ) {
                return MonsterAiTier::full;
            }
        }
    }

    if( mon_bub.z() != ctx.player_pos.z() || player_dist > 40 ) {
        return MonsterAiTier::deep_occluded;
    }
    return MonsterAiTier::distant_occluded;
}

bool should_run_ai_this_turn(
    const MonsterTierTurnContext &ctx, const monster &mon, const MonsterAiTier tier ) noexcept
{
    if( tier == MonsterAiTier::full ) {
        return true;
    }
    const std::uint64_t turn_u = static_cast<std::uint64_t>( ctx.turn_index );
    const std::uint64_t bucket = monster_ai_bucket_key( mon );
    const std::uint64_t mask = ( tier == MonsterAiTier::deep_occluded ) ? 7ULL : 3ULL;
    return ( ( turn_u + bucket ) & mask ) == 0ULL;
}

} // namespace ccb::domains::creatures
