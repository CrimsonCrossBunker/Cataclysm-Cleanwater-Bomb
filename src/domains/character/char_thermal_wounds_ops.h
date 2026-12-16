#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_THERMAL_WOUNDS_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_THERMAL_WOUNDS_OPS_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/character_fwd.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/wound.h"
#include "domains/systems/calendar.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Creature;
class JsonObject;
class JsonOut;
class bodypart;
struct creature_effect_scope_heads;
struct dealt_damage_instance;

namespace ccb::domains::character
{

struct recent_damage {
    bodypart_str_id part = bodypart_str_id::NULL_ID();
    int amount = 0;
    int pain = 0;
    bool burn_reverted = false;
};

struct recent_damage_record {
    recent_damage damage;
    std::uint64_t hp_identity = 0; // Rebound to the exact saved part when loading.
    std::uint64_t burn_identity = 0;
    bodypart_str_id burn_part = bodypart_str_id::NULL_ID();
    wound_type_id burn_type{};
    std::optional<wound> prior_blister = std::nullopt;
    time_duration prior_blister_burn_progress = 0_turns;
};

struct thermal_rewind_details {
    recent_damage fallback_hit;
    bool has_hp_baseline = false;
};

struct thermal_hit {
    thermal_hit();
    bodypart_id contact;
    std::uint64_t contact_identity = 0;
    std::uint64_t wound_identity = 0;
};

struct direct_hit {
    const thermal_hit &thermal;
    const dealt_damage_instance &dealt;
    std::optional<bool> &wound_roll;
    int pain_added;
};

enum class bodytemp_update {
    equilibrium_only,
    live,
    live_without_frostbite
};

enum class bodytemp_effect_result {
    stable,
    part_replaced,
    actor_invalidated
};

// React once to the net felt-pain change, including nested callbacks.
class pain_reaction_scope
{
    public:
        explicit pain_reaction_scope( Character &target );
        ~pain_reaction_scope();
        pain_reaction_scope( const pain_reaction_scope & ) = delete;
        pain_reaction_scope &operator=( const pain_reaction_scope & ) = delete;
        static bool is_active( const Character &target );
        void finish();
        const character_action_guard &lifetime() const {
            return character;
        }

    private:
        std::shared_ptr<creature_effect_scope_heads> heads;
        const pain_reaction_scope *parent = nullptr;
        const character_action_guard character;
        int previous_pain = 0;
        bool active_link = false;
};

bodypart_id thermal_wound_part( const Character &who, const bodypart_id &contact );
bool apply_thermal_burn( Character &who, const bodypart_id &contact, bool severe,
                         bool from_exposure = false );
void support_contact_burn( Character &who, bodypart &part, bool severe );
void save_thermal_wounds( Character &who, const std::string &slot, bool include_hp = false );
bool restore_thermal_wounds( Character &who, const std::string &slot, bool keep_snapshot = false,
                             thermal_rewind_details *details = nullptr );

std::optional<recent_damage> take_recent_damage( Character &who );
void forget_recent_damage( Character &who );
bodypart_str_id record_scripted_damage( Character &who, const bodypart_str_id &part, int amount,
                                        int pain );
void remember_damage( Character &who, const bodypart_str_id &part, std::uint64_t hp_identity,
                      int amount, int pain );
recent_damage damage_for_reversal( const Character &who, const recent_damage_record &record );
void read_last_damage_record( Character &who, const JsonObject &data,
                              const JsonObject *rewind_identities = nullptr );
void write_last_damage_record( const Character &who, JsonOut &out );

void apply_damage_internal( Character &who, damage_event_participants &participants,
                            bodypart_id hurt, int dam, bool bypass_med,
                            const direct_hit *hit = nullptr );
void commit_thermal_contact( Character &who, const thermal_hit &thermal,
                             const dealt_damage_instance &dealt,
                             std::optional<bool> &wound_roll, bool record_contact );

std::pair<int, int> pain_components( const Character &who );
int adjusted_pain_delta( const Character &who, int delta, const bodypart_id &bp );
void update_perceived_pain( Character &who, int previous_pain );
void relieve_pain( Character &who, int amount, const efftype_id &thermal_relief,
                   time_duration duration );
void remove_effect_with_pain_delta( Character &who, const efftype_id &id,
                                    const std::string &target, int delta, bool exact_base );
bool is_pain_effect( const efftype_id &id, const bodypart_id &bp );
bool is_pain_relief_effect( const efftype_id &id, const bodypart_id &bp );
int compute_perceived_pain( const Character &who );

void refresh_bodytemp( Character &who );
bool update_bodytemp_impl( Character &who, bodytemp_update mode, bool sample_heat_exposure,
                           std::optional<units::temperature> local_temperature = std::nullopt );
bodytemp_effect_result update_bodytemp_effects( Character &who, const bodypart_id &bp,
        units::temperature temp, int tier, std::optional<bool> &heat_immune );
bool update_thermal_exposure( Character &who );
units::temperature converged_bodytemp( units::temperature current, units::temperature target );
int bodytemp_tier( units::temperature temp );
std::optional<std::uint64_t> bodytemp_part_identity( const Character &who, const bodypart_id &bp );

} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_THERMAL_WOUNDS_OPS_H
