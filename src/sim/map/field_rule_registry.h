#pragma once
#ifndef CCB_SIM_MAP_FIELD_RULE_REGISTRY_H
#define CCB_SIM_MAP_FIELD_RULE_REGISTRY_H

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ccb::sim::map
{

enum class FieldRulePhase {
    tick,
    character_contact,
    monster_contact
};

using FieldRuleFn = std::function<void( void * )>;

struct FieldRuleEntry {
    std::string field_id;
    FieldRulePhase phase = FieldRulePhase::tick;
    std::string rule_name;
    int priority = 0;
    FieldRuleFn fn;
};

struct FireBurnPlan {
    static int max_fire_intensity( int age_minutes, int adjacent_fires );
    static int spread_chance_percent( int intensity, bool has_web );
    static int terrain_fuel_turns( int intensity, bool hard_flammable );
    static int terrain_smoke( int windpower );
    static int vehicle_heat_damage( int intensity );
    static int character_fire_intensity( int raw_intensity, bool in_vehicle, bool inside_vehicle );
};

class FieldRuleRegistry
{
    public:
        void register_rule( const std::string &field_id, FieldRulePhase phase,
                            FieldRuleFn fn, const std::string &rule_name = {},
                            int priority = 0 );

        size_t dispatch( FieldRulePhase phase, const std::string &field_id, void *ctx ) const;
        bool has_rule( FieldRulePhase phase, const std::string &field_id ) const;
        size_t rule_count() const;
        size_t rule_count( FieldRulePhase phase ) const;
        std::vector<std::string> registered_fields( FieldRulePhase phase ) const;
        void clear();

    private:
        struct PhaseBucket {
            std::unordered_map<std::string, std::vector<FieldRuleEntry>> by_field;
        };
        PhaseBucket &bucket_for( FieldRulePhase phase );
        const PhaseBucket &bucket_for( FieldRulePhase phase ) const;

        PhaseBucket tick_bucket_;
        PhaseBucket char_bucket_;
        PhaseBucket mon_bucket_;
};

} // namespace ccb::sim::map

#endif // CCB_SIM_MAP_FIELD_RULE_REGISTRY_H
