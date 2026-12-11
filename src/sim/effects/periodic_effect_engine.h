#pragma once
#ifndef CCB_SIM_EFFECTS_PERIODIC_EFFECT_ENGINE_H
#define CCB_SIM_EFFECTS_PERIODIC_EFFECT_ENGINE_H

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>

namespace ccb::sim::effects
{

using EffectRuleFn = std::function<void( void * )>;

struct EvilStatPenalties {
    int str_mod = 0;
    int dex_mod = 0;
    int int_mod = 0;
    int per_mod = 0;
};

struct InfectionRecoveryInput {
    int recover_effect_hours = 0;
    bool has_infresist = false;
    bool has_infection_recovery_flag = false;
    bool has_panacea = false;
    bool has_strong_antibiotic = false;
    bool has_antibiotic = false;
    bool has_weak_antibiotic = false;
    int lifestyle = 0;
    int denominator = 648000;
};

enum class SunburnSeverity {
    none = 0,
    focus_loss = 1,
    pain = 2,
    damage = 3
};

enum class EffectFreqBucket {
    none = 0,
    rare = 1,
    uncommon = 2,
    frequent = 3,
    constant = 4
};

struct PeriodicEffectMath {
    static EvilStatPenalties compute_evil_penalties( double duration_minutes );
    static int compute_infection_recovery_factor( const InfectionRecoveryInput &in );
    static int compute_dream_strength( bool crossed_threshold, int category_strength );
    static float sunburn_light_chance( float exposure );
    static float sunburn_medium_chance( float exposure );
    static float sunburn_heavy_chance( float exposure );
    static SunburnSeverity classify_sunburn_roll( float exposure, float roll, bool severe,
            bool *out_missed_expected = nullptr );
    static double compute_sizing_modifier( bool is_fat, int creature_size_class );
    static EffectFreqBucket classify_frequency_bucket( double chance_percent );
};

class PeriodicEffectEngine
{
    public:
        void register_rule( const std::string &effect_id, EffectRuleFn fn );
        bool dispatch( const std::string &effect_id, void *ctx ) const;
        bool has_rule( const std::string &effect_id ) const;
        size_t rule_count() const;
        void clear();

    private:
        std::unordered_map<std::string, EffectRuleFn> rules_;
};

} // namespace ccb::sim::effects

#endif // CCB_SIM_EFFECTS_PERIODIC_EFFECT_ENGINE_H
