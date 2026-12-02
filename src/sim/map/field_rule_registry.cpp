#include "sim/map/field_rule_registry.h"

#include <algorithm>

namespace ccb::sim::map
{

int FireBurnPlan::max_fire_intensity( const int age_minutes, const int adjacent_fires )
{
    if( age_minutes < -500 ) {
        return 3;
    }
    int maximum_intensity = 1 + ( adjacent_fires >= 3 ? 1 : 0 ) + ( adjacent_fires >= 7 ? 1 : 0 );
    if( maximum_intensity < 2 && age_minutes < -50 ) {
        maximum_intensity = 2;
    }
    return maximum_intensity;
}

int FireBurnPlan::spread_chance_percent( const int intensity, const bool has_web )
{
    const int base = 25 * ( intensity - 1 );
    return has_web ? ( 50 + base / 2 ) : base;
}

int FireBurnPlan::terrain_fuel_turns( const int intensity, const bool hard_flammable )
{
    return ( hard_flammable ? 4 : 5 ) - intensity;
}

int FireBurnPlan::terrain_smoke( const int windpower )
{
    return 2 + ( windpower / 5 );
}

int FireBurnPlan::vehicle_heat_damage( const int intensity )
{
    return intensity * 10;
}

int FireBurnPlan::character_fire_intensity( const int raw_intensity, const bool in_vehicle,
        const bool inside_vehicle )
{
    if( !in_vehicle ) {
        return raw_intensity;
    }
    return raw_intensity - ( inside_vehicle ? 2 : 1 );
}

FieldRuleRegistry::PhaseBucket &FieldRuleRegistry::bucket_for( const FieldRulePhase phase )
{
    switch( phase ) {
        case FieldRulePhase::tick:
            return tick_bucket_;
        case FieldRulePhase::character_contact:
            return char_bucket_;
        case FieldRulePhase::monster_contact:
            return mon_bucket_;
    }
    return tick_bucket_;
}

const FieldRuleRegistry::PhaseBucket &FieldRuleRegistry::bucket_for(
    const FieldRulePhase phase ) const
{
    switch( phase ) {
        case FieldRulePhase::tick:
            return tick_bucket_;
        case FieldRulePhase::character_contact:
            return char_bucket_;
        case FieldRulePhase::monster_contact:
            return mon_bucket_;
    }
    return tick_bucket_;
}

void FieldRuleRegistry::register_rule( const std::string &field_id, const FieldRulePhase phase,
                                       FieldRuleFn fn, const std::string &rule_name,
                                       const int priority )
{
    if( field_id.empty() || !fn ) {
        return;
    }
    auto &entries = bucket_for( phase ).by_field[field_id];
    entries.push_back( FieldRuleEntry{ field_id, phase, rule_name, priority, std::move( fn ) } );
    std::stable_sort( entries.begin(), entries.end(),
    []( const FieldRuleEntry &lhs, const FieldRuleEntry &rhs ) {
        return lhs.priority < rhs.priority;
    } );
}

size_t FieldRuleRegistry::dispatch( const FieldRulePhase phase, const std::string &field_id,
                                    void *ctx ) const
{
    const auto &by_field = bucket_for( phase ).by_field;
    const auto it = by_field.find( field_id );
    if( it == by_field.end() ) {
        return 0;
    }
    size_t invoked = 0;
    for( const FieldRuleEntry &entry : it->second ) {
        if( entry.fn ) {
            entry.fn( ctx );
            ++invoked;
        }
    }
    return invoked;
}

bool FieldRuleRegistry::has_rule( const FieldRulePhase phase, const std::string &field_id ) const
{
    const auto &by_field = bucket_for( phase ).by_field;
    const auto it = by_field.find( field_id );
    return it != by_field.end() && !it->second.empty();
}

size_t FieldRuleRegistry::rule_count( const FieldRulePhase phase ) const
{
    size_t total = 0;
    for( const auto &kv : bucket_for( phase ).by_field ) {
        total += kv.second.size();
    }
    return total;
}

size_t FieldRuleRegistry::rule_count() const
{
    return rule_count( FieldRulePhase::tick ) +
           rule_count( FieldRulePhase::character_contact ) +
           rule_count( FieldRulePhase::monster_contact );
}

std::vector<std::string> FieldRuleRegistry::registered_fields( const FieldRulePhase phase ) const
{
    std::vector<std::string> fields;
    const auto &by_field = bucket_for( phase ).by_field;
    fields.reserve( by_field.size() );
    for( const auto &kv : by_field ) {
        fields.push_back( kv.first );
    }
    std::sort( fields.begin(), fields.end() );
    return fields;
}

void FieldRuleRegistry::clear()
{
    tick_bucket_.by_field.clear();
    char_bucket_.by_field.clear();
    mon_bucket_.by_field.clear();
}

} // namespace ccb::sim::map
