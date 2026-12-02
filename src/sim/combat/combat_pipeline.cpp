#include "sim/combat/combat_pipeline.h"

#include <algorithm>
#include <cmath>

namespace ccb::sim::combat
{

double BallisticsTrace::effective_missed_by( const double base_missed_by,
        const double spread_per_tile, const int distance ) noexcept
{
    return std::min( 1.0, base_missed_by + spread_per_tile * std::max( distance - 1, 0 ) );
}

double BallisticsTrace::excess_penetration_scale( const int creature_size_value ) noexcept
{
    const int safe_size = std::max( 1, creature_size_value );
    return 0.8 * ( 1.0 / static_cast<double>( safe_size ) );
}

std::size_t BallisticsTrace::blood_trail_length( const int total_damage ) noexcept
{
    if( total_damage <= 0 ) {
        return 0;
    }
    return static_cast<std::size_t>( std::min( 5, 1 + total_damage / 15 ) );
}

std::size_t BallisticsTrace::clipped_draw_length( const std::size_t traj_len,
        const std::size_t stop_idx ) noexcept
{
    const std::size_t draw_len = std::min( traj_len, stop_idx );
    return draw_len > 0 ? draw_len : traj_len;
}

int BallisticsTrace::clamped_miss_range_offset( const double range,
        const double missed_by_tiles ) noexcept
{
    if( range <= 0.0 || missed_by_tiles <= 0.0 ) {
        return 0;
    }
    return std::min<int>( static_cast<int>( range ),
                          static_cast<int>( std::sqrt( missed_by_tiles ) ) );
}

HitRoll HitRoll::from_melee( const int hit_spread, const bool critical ) noexcept
{
    HitRoll r;
    r.kind = CombatKind::melee;
    r.hit_spread = hit_spread;
    r.hit = hit_spread >= 0;
    r.critical = r.hit && critical;
    r.grazing = r.hit && !r.critical && hit_spread == 0;
    r.missed_by = r.hit ? 0.0 : 1.0;
    return r;
}

HitRoll HitRoll::from_ballistics( const double missed_by, const double missed_by_tiles,
                                  const double dispersion_arcmin, const double target_size,
                                  const bool is_thrown ) noexcept
{
    HitRoll r;
    r.kind = is_thrown ? CombatKind::thrown : CombatKind::ranged;
    r.missed_by = missed_by;
    r.missed_by_tiles = missed_by_tiles;
    r.dispersion_arcmin = dispersion_arcmin;
    r.target_size = target_size;
    r.hit = missed_by < 1.0;
    r.critical = r.hit && missed_by < 0.25;
    r.grazing = r.hit && missed_by >= 0.7;
    return r;
}

double HitRoll::apply_hard_to_hit_reroll( const double primary_missed_by,
        const double lucky_missed_by ) noexcept
{
    return lucky_missed_by > primary_missed_by ? lucky_missed_by : primary_missed_by;
}

double DamagePlan::melee_stance_multiplier( const bool polearm_adjacent, const bool on_ground,
        const bool crouching, const bool natural_stance, const bool unarmed,
        const bool pseudopod_grasp ) noexcept
{
    double mult = 1.0;
    if( polearm_adjacent ) {
        mult *= 0.7;
    }
    if( on_ground ) {
        if( pseudopod_grasp ) {
            mult *= 0.8;
        }
        mult *= 0.3;
    } else if( crouching && !natural_stance && !unarmed && !pseudopod_grasp ) {
        mult *= 0.8;
    }
    return mult;
}

int DamagePlan::melee_miss_move_cost( const int base_move_cost, const int stumble_penalty,
                                      const bool has_miss_recovery ) noexcept
{
    int cost = base_move_cost + std::min( 60, stumble_penalty );
    if( has_miss_recovery ) {
        cost /= 2;
    }
    return cost;
}

float DamagePlan::blast_force( const float power, const float distance_factor,
                               const float distance ) noexcept
{
    return power * std::pow( distance_factor, distance );
}

float DamagePlan::blast_bash_force( const float force, const int empty_neighbors,
                                    const bool is_fire ) noexcept
{
    if( is_fire ) {
        return force / 2.0f;
    }
    const int safe_neighbors = std::max( 1, empty_neighbors );
    return force + ( 2.0f * force / static_cast<float>( safe_neighbors ) );
}

double DamagePlan::blast_non_character_damage_base( const float force,
        const double armor_bash ) noexcept
{
    return std::max( static_cast<double>( force ) - armor_bash / 2.0, 0.0 );
}

int DamagePlan::blast_fire_intensity( const float force, const bool random_ignite ) noexcept
{
    int intensity = ( force > 50.0f ? 1 : 0 ) + ( force > 100.0f ? 1 : 0 );
    if( force > 10.0f || random_ignite ) {
        intensity++;
    }
    return intensity;
}

int DamagePlan::blast_color_tier( const float force ) noexcept
{
    if( force < 10.0f ) {
        return 0;
    }
    if( force < 30.0f ) {
        return 1;
    }
    return 2;
}

int DamagePlan::emp_deactivation_chance( const int size_bucket ) noexcept
{
    // 0 = tiny -> 1 in 6, 1 = small -> 1 in 3, larger -> 0 (not deactivated)
    if( size_bucket == 0 ) {
        return 6;
    }
    if( size_bucket == 1 ) {
        return 3;
    }
    return 0;
}

void CombatEventBus::subscribe( ICombatEventSubscriber *const subscriber )
{
    if( subscriber == nullptr ) {
        return;
    }
    if( std::find( subscribers_.begin(), subscribers_.end(), subscriber ) == subscribers_.end() ) {
        subscribers_.push_back( subscriber );
    }
}

void CombatEventBus::unsubscribe( ICombatEventSubscriber *const subscriber )
{
    subscribers_.erase(
        std::remove( subscribers_.begin(), subscribers_.end(), subscriber ),
        subscribers_.end() );
}

void CombatEventBus::publish( const CombatEvent &event ) const
{
    const std::vector<ICombatEventSubscriber *> snapshot = subscribers_;
    for( ICombatEventSubscriber *const sub : snapshot ) {
        if( sub != nullptr ) {
            sub->on_combat_event( event );
        }
    }
}

ScopedCombatEventSubscriber::ScopedCombatEventSubscriber( CombatEventBus &bus,
        ICombatEventSubscriber *const subscriber ) :
    bus_( bus ),
    subscriber_( subscriber )
{
    bus_.subscribe( subscriber_ );
}

ScopedCombatEventSubscriber::~ScopedCombatEventSubscriber()
{
    bus_.unsubscribe( subscriber_ );
}

CombatEventBus &default_combat_event_bus() noexcept
{
    static CombatEventBus instance;
    return instance;
}

} // namespace ccb::sim::combat
