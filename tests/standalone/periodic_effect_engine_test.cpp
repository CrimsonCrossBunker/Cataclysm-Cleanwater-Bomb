#include "sim/effects/periodic_effect_engine.h"

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace
{

struct TestEffectCtx {
    std::vector<std::string> log;
};

void handle_evil( void *raw )
{
    static_cast<TestEffectCtx *>( raw )->log.emplace_back( "evil" );
}

void handle_bite( void *raw )
{
    static_cast<TestEffectCtx *>( raw )->log.emplace_back( "bite" );
}

} // namespace

int main()
{
    using ccb::sim::effects::EffectFreqBucket;
    using ccb::sim::effects::EvilStatPenalties;
    using ccb::sim::effects::InfectionRecoveryInput;
    using ccb::sim::effects::PeriodicEffectEngine;
    using ccb::sim::effects::PeriodicEffectMath;
    using ccb::sim::effects::SunburnSeverity;

    // 1. Evil stat penalty curves
    const EvilStatPenalties mild = PeriodicEffectMath::compute_evil_penalties( 200.0 );
    assert( mild.str_mod == -4 );
    assert( mild.dex_mod == -3 );
    assert( mild.int_mod == -4 );
    assert( mild.per_mod == -5 );

    const EvilStatPenalties capped = PeriodicEffectMath::compute_evil_penalties( 900.0 );
    assert( capped.str_mod == -10 && capped.dex_mod == -10 &&
            capped.int_mod == -10 && capped.per_mod == -10 );

    // 2. Infection recovery factor (bite & infected)
    InfectionRecoveryInput in;
    in.has_infresist = true;
    in.has_antibiotic = true;
    in.lifestyle = 100;
    in.denominator = 648000;
    assert( PeriodicEffectMath::compute_infection_recovery_factor( in ) == 510 );

    in.has_panacea = true;
    assert( PeriodicEffectMath::compute_infection_recovery_factor( in ) == 648010 );

    // 3. Dream strength tiers
    assert( PeriodicEffectMath::compute_dream_strength( true, 0 ) == 4 );
    assert( PeriodicEffectMath::compute_dream_strength( false, 35 ) == 3 );
    assert( PeriodicEffectMath::compute_dream_strength( false, 22 ) == 2 );
    assert( PeriodicEffectMath::compute_dream_strength( false, 15 ) == 1 );
    assert( PeriodicEffectMath::compute_dream_strength( false, 14 ) == 0 );

    // 4. Sunburn classification
    bool missed = false;
    assert( PeriodicEffectMath::classify_sunburn_roll( 1.0f, 0.05f, true, &missed ) ==
            SunburnSeverity::damage );
    assert( !missed );
    assert( PeriodicEffectMath::classify_sunburn_roll( 1.0f, 0.05f, false, &missed ) ==
            SunburnSeverity::pain );
    assert( PeriodicEffectMath::classify_sunburn_roll( 0.0f, 0.5f, true, &missed ) ==
            SunburnSeverity::none );
    assert( !missed );

    // 5. Sizing modifier and frequency buckets
    assert( std::fabs( PeriodicEffectMath::compute_sizing_modifier( true, 3 ) - 3.0 ) < 1e-9 );
    assert( std::fabs( PeriodicEffectMath::compute_sizing_modifier( false, 4 ) - 3.0 ) < 1e-9 );
    assert( PeriodicEffectMath::classify_frequency_bucket( 55.0 ) == EffectFreqBucket::constant );
    assert( PeriodicEffectMath::classify_frequency_bucket( 1.0 ) == EffectFreqBucket::frequent );
    assert( PeriodicEffectMath::classify_frequency_bucket( 0.5 ) == EffectFreqBucket::uncommon );
    assert( PeriodicEffectMath::classify_frequency_bucket( 0.1 ) == EffectFreqBucket::rare );
    assert( PeriodicEffectMath::classify_frequency_bucket( 0.0 ) == EffectFreqBucket::none );

    // 6. Registry dispatch
    PeriodicEffectEngine engine;
    engine.register_rule( "evil", &handle_evil );
    engine.register_rule( "bite", &handle_bite );
    assert( engine.rule_count() == 2 );
    assert( engine.has_rule( "evil" ) );
    assert( !engine.has_rule( "unknown" ) );

    TestEffectCtx ctx;
    assert( engine.dispatch( "evil", &ctx ) );
    assert( engine.dispatch( "bite", &ctx ) );
    assert( !engine.dispatch( "missing", &ctx ) );
    assert( ctx.log.size() == 2 );
    assert( ctx.log[0] == "evil" && ctx.log[1] == "bite" );

    engine.clear();
    assert( engine.rule_count() == 0 );

    std::cout << "periodic_effect_engine_test PASSED\n";
    return 0;
}
