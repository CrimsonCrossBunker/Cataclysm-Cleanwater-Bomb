#include "sim/map/field_rule_registry.h"

#include <cassert>
#include <iostream>
#include <string>
#include <vector>

namespace
{

struct TestFieldCtx {
    std::vector<std::string> trace;
};

void rule_alpha( void *raw )
{
    static_cast<TestFieldCtx *>( raw )->trace.emplace_back( "alpha" );
}

void rule_beta( void *raw )
{
    static_cast<TestFieldCtx *>( raw )->trace.emplace_back( "beta" );
}

void rule_char_fire( void *raw )
{
    static_cast<TestFieldCtx *>( raw )->trace.emplace_back( "char_fire" );
}

void rule_mon_fire( void *raw )
{
    static_cast<TestFieldCtx *>( raw )->trace.emplace_back( "mon_fire" );
}

} // namespace

int main()
{
    using ccb::sim::map::FieldRulePhase;
    using ccb::sim::map::FieldRuleRegistry;
    using ccb::sim::map::FireBurnPlan;

    // 1. FireBurnPlan pure math invariants
    assert( FireBurnPlan::max_fire_intensity( -600, 0 ) == 3 );
    assert( FireBurnPlan::max_fire_intensity( -60, 0 ) == 2 );
    assert( FireBurnPlan::max_fire_intensity( -10, 0 ) == 1 );
    assert( FireBurnPlan::max_fire_intensity( -10, 3 ) == 2 );
    assert( FireBurnPlan::max_fire_intensity( -10, 7 ) == 3 );

    assert( FireBurnPlan::spread_chance_percent( 1, false ) == 0 );
    assert( FireBurnPlan::spread_chance_percent( 2, false ) == 25 );
    assert( FireBurnPlan::spread_chance_percent( 3, false ) == 50 );
    assert( FireBurnPlan::spread_chance_percent( 1, true ) == 50 );
    assert( FireBurnPlan::spread_chance_percent( 3, true ) == 75 );

    assert( FireBurnPlan::terrain_fuel_turns( 2, false ) == 3 );
    assert( FireBurnPlan::terrain_fuel_turns( 2, true ) == 2 );
    assert( FireBurnPlan::terrain_smoke( 15 ) == 5 );
    assert( FireBurnPlan::vehicle_heat_damage( 3 ) == 30 );
    assert( FireBurnPlan::character_fire_intensity( 3, false, false ) == 3 );
    assert( FireBurnPlan::character_fire_intensity( 3, true, false ) == 2 );
    assert( FireBurnPlan::character_fire_intensity( 3, true, true ) == 1 );

    // 2. Registry phase isolation, priority ordering, and deterministic dispatch
    FieldRuleRegistry reg;
    reg.register_rule( "fd_fire", FieldRulePhase::tick, &rule_beta, "beta", 20 );
    reg.register_rule( "fd_fire", FieldRulePhase::tick, &rule_alpha, "alpha", 10 );
    reg.register_rule( "fd_fire", FieldRulePhase::character_contact, &rule_char_fire, "char_fire" );
    reg.register_rule( "fd_fire", FieldRulePhase::monster_contact, &rule_mon_fire, "mon_fire" );

    assert( reg.rule_count() == 4 );
    assert( reg.rule_count( FieldRulePhase::tick ) == 2 );
    assert( reg.has_rule( FieldRulePhase::tick, "fd_fire" ) );
    assert( !reg.has_rule( FieldRulePhase::tick, "fd_missing" ) );

    TestFieldCtx ctx;
    assert( reg.dispatch( FieldRulePhase::tick, "fd_fire", &ctx ) == 2 );
    assert( ctx.trace.size() == 2 );
    assert( ctx.trace[0] == "alpha" );
    assert( ctx.trace[1] == "beta" );

    assert( reg.dispatch( FieldRulePhase::character_contact, "fd_fire", &ctx ) == 1 );
    assert( reg.dispatch( FieldRulePhase::monster_contact, "fd_fire", &ctx ) == 1 );
    assert( reg.dispatch( FieldRulePhase::tick, "fd_unknown", &ctx ) == 0 );
    assert( ctx.trace.size() == 4 );
    assert( ctx.trace[2] == "char_fire" );
    assert( ctx.trace[3] == "mon_fire" );

    reg.clear();
    assert( reg.rule_count() == 0 );

    std::cout << "field_rule_registry_test PASSED\n";
    return 0;
}
