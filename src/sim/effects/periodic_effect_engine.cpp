#include "sim/effects/periodic_effect_engine.h"

namespace ccb::sim::effects
{

namespace
{

float clamp_lerp( const float x_start, const float y_start,
                  const float x_end, const float y_end, const float x )
{
    if( x < x_start ) {
        return y_start;
    }
    if( x > x_end ) {
        return y_end;
    }
    const float perc_to_end = ( x - x_start ) / ( x_end - x_start );
    return ( 1.0f - perc_to_end ) * y_start + perc_to_end * y_end;
}

} // namespace

EvilStatPenalties PeriodicEffectMath::compute_evil_penalties( const double duration_minutes )
{
    EvilStatPenalties out;
    out.str_mod = static_cast<int>( -( duration_minutes > 500.0 ? 10.0 : duration_minutes / 50.0 ) );
    out.dex_mod = static_cast<int>( -( duration_minutes > 600.0 ? 10.0 : duration_minutes / 60.0 ) );
    out.int_mod = static_cast<int>( -( duration_minutes > 450.0 ? 10.0 : duration_minutes / 45.0 ) );
    out.per_mod = static_cast<int>( -( duration_minutes > 400.0 ? 10.0 : duration_minutes / 40.0 ) );
    return out;
}

int PeriodicEffectMath::compute_infection_recovery_factor( const InfectionRecoveryInput &in )
{
    int factor = 100;
    factor -= in.recover_effect_hours;
    if( in.has_infresist ) {
        factor += 200;
    }
    if( in.has_infection_recovery_flag ) {
        factor += 200;
    }
    if( in.has_panacea ) {
        factor = in.denominator;
    } else if( in.has_strong_antibiotic ) {
        factor += 400;
    } else if( in.has_antibiotic ) {
        factor += 200;
    } else if( in.has_weak_antibiotic ) {
        factor += 100;
    }
    factor += in.lifestyle / 10;
    return factor;
}

int PeriodicEffectMath::compute_dream_strength( const bool crossed_threshold,
        const int category_strength )
{
    if( crossed_threshold ) {
        return 4;
    }
    if( category_strength >= 30 ) {
        return 3;
    }
    if( category_strength >= 22 ) {
        return 2;
    }
    if( category_strength >= 15 ) {
        return 1;
    }
    return 0;
}

float PeriodicEffectMath::sunburn_light_chance( const float exposure )
{
    return clamp_lerp( 0.01f, 0.0f, 0.05f, 1.0f, exposure );
}

float PeriodicEffectMath::sunburn_medium_chance( const float exposure )
{
    return clamp_lerp( 0.05f, 0.0f, 0.55f, 0.25f, exposure );
}

float PeriodicEffectMath::sunburn_heavy_chance( const float exposure )
{
    return clamp_lerp( 0.15f, 0.0f, 1.0f, 0.1f, exposure );
}

SunburnSeverity PeriodicEffectMath::classify_sunburn_roll( const float exposure, const float roll,
        const bool severe, bool *out_missed_expected )
{
    if( out_missed_expected != nullptr ) {
        *out_missed_expected = false;
    }
    const float heavy_cumul = sunburn_heavy_chance( exposure );
    const float medium_cumul = heavy_cumul + sunburn_medium_chance( exposure );
    const float light_cumul = medium_cumul + sunburn_light_chance( exposure );

    if( roll < heavy_cumul ) {
        return severe ? SunburnSeverity::damage : SunburnSeverity::pain;
    }
    if( roll < medium_cumul ) {
        return severe ? SunburnSeverity::pain : SunburnSeverity::focus_loss;
    }
    if( roll < light_cumul ) {
        return severe ? SunburnSeverity::focus_loss : SunburnSeverity::none;
    }
    if( out_missed_expected != nullptr && exposure > 0.05f ) {
        *out_missed_expected = true;
    }
    return SunburnSeverity::none;
}

double PeriodicEffectMath::compute_sizing_modifier( const bool is_fat,
        const int creature_size_class )
{
    double mod = 1.0;
    if( is_fat ) {
        mod *= 1.5;
    }
    // size_class: 3 == large, 4 == huge
    if( creature_size_class == 3 ) {
        mod *= 2.0;
    } else if( creature_size_class == 4 ) {
        mod *= 3.0;
    }
    return mod;
}

EffectFreqBucket PeriodicEffectMath::classify_frequency_bucket( const double chance_percent )
{
    if( chance_percent >= 50.0 ) {
        return EffectFreqBucket::constant;
    }
    if( chance_percent >= 1.0 ) {
        return EffectFreqBucket::frequent;
    }
    if( chance_percent >= 0.4 ) {
        return EffectFreqBucket::uncommon;
    }
    if( chance_percent > 0.0 ) {
        return EffectFreqBucket::rare;
    }
    return EffectFreqBucket::none;
}

void PeriodicEffectEngine::register_rule( const std::string &effect_id, EffectRuleFn fn )
{
    if( effect_id.empty() || !fn ) {
        return;
    }
    rules_[effect_id] = std::move( fn );
}

bool PeriodicEffectEngine::dispatch( const std::string &effect_id, void *ctx ) const
{
    const auto it = rules_.find( effect_id );
    if( it == rules_.end() || !it->second ) {
        return false;
    }
    it->second( ctx );
    return true;
}

bool PeriodicEffectEngine::has_rule( const std::string &effect_id ) const
{
    return rules_.find( effect_id ) != rules_.end();
}

size_t PeriodicEffectEngine::rule_count() const
{
    return rules_.size();
}

void PeriodicEffectEngine::clear()
{
    rules_.clear();
}

} // namespace ccb::sim::effects
