#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_A_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_A_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/systems/catacharset.h"
#include "domains/map/coords_fwd.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "domains/game/init.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/monster.h"
#include "domains/character/sleep.h"
#include "domains/systems/value_ptr.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

extern "C" {
#include <lua.h>
}

class Creature;
struct const_dialogue;

#include "domains/character/anatomy.h"
#include "domains/creatures/behavior.h"
#include "domains/creatures/behavior_oracle.h"
#include "domains/creatures/behavior_strategy.h"
#include "domains/character/bodygraph.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/combat/damage.h"
#include "domains/character/disease.h"
#include "domains/character/effect.h"
#include "domains/map/emit.h"
#include "domains/systems/enum_conversions.h"
#include "domains/map/field_type.h"
#include "domains/systems/generic_factory.h"
#include "scripting/lua_platform/lua_platform_content_creatures.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/creatures/mattack_actors.h"
#include "domains/creatures/mattack_common.h"
#include "domains/systems/mod_tracker.h"
#include "domains/creatures/mondefense.h"
#include "domains/creatures/monfaction.h"
#include "domains/creatures/monstergenerator.h"
#include "domains/character/morale_types.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/map/point.h"
#include "scripting/lua_platform/content_common.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/wound.h"


namespace cata::lua_platform::creatures_detail
{

using content_detail::catalog_registration;
using content_detail::definition_operation;
using content_detail::fits_native_int;
using content_detail::handle_lifecycle;
using content_detail::operation_name;
using content_detail::owner_token;
using content_detail::registration_id_exists;
using content_detail::require_building_handle;
using content_detail::require_dense_array;
using content_detail::require_readable_handle;
using detail::authored_text;
using detail::localized_text;
using detail::read_singular_text;

inline void hash_part( std::uint64_t &state, const std::string_view value )
{
    content_detail::hash_part( state, value );
}

inline void hash_part( std::uint64_t &state, const authored_text &text )
{
    content_detail::hash_authored_text( state, text, true );
}

inline authored_text read_text_option( const sol::table &options, const char *key,
                                       const authored_text &fallback, const std::string &field )
{
    const sol::object value = options[key];
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return fallback;
    }
    return read_singular_text( value, fallback.raw, field );
}

inline authored_text read_text_option_with_alias( const sol::table &options, const char *key,
        const char *alias, const authored_text &fallback, const std::string &field )
{
    const sol::object value = options[key];
    if( value.valid() && value.get_type() != sol::type::nil ) {
        return read_singular_text( value, fallback.raw, field );
    }
    return read_text_option( options, alias, fallback, field );
}

inline authored_text read_counted_name_option( const sol::table &options, const char *name_key,
        const char *plural_key,
        const authored_text &fallback_name,
        const std::string &fallback_plural,
        std::string &plural, const std::string &field )
{
    const sol::object name_value = options[name_key];
    if( !name_value.valid() || name_value.get_type() == sol::type::nil ) {
        plural = options.get_or( plural_key, fallback_plural );
        return fallback_name;
    }
    authored_text name;
    if( name_value.is<localized_text>() ) {
        const localized_text &localized = name_value.as<const localized_text &>();
        name = { localized.singular, localized };
        const sol::object plural_value = options[plural_key];
        if( plural_value.valid() && plural_value.get_type() != sol::type::nil ) {
            plural = plural_value.as<std::string>();
            if( localized.plural && plural != *localized.plural ) {
                throw std::runtime_error( field + " plural conflicts with plural_name" );
            }
        } else {
            plural = localized.plural.value_or( localized.singular );
        }
        name.translated->plural = plural;
        return name;
    }
    name = read_singular_text( name_value, fallback_name.raw, field );
    plural = options.get_or( plural_key, name.raw );
    return name;
}

inline translation native_counted_name( const authored_text &name, const std::string &plural )
{
    return name.translated ? name.native() : pl_translation( name.raw, plural );
}

template<typename Definition>
void set_authored_text( const std::shared_ptr<owner_token> &token,
                        const Definition &definition, authored_text &target,
                        const sol::object &value, const std::string &field,
                        const std::string_view kind )
{
    require_building_handle( token, definition, kind );
    authored_text parsed = detail::read_singular_text_or( value, target, field );
    target = std::move( parsed );
}

template<typename Definition>
void set_counted_name( const std::shared_ptr<owner_token> &token,
                       const Definition &definition, authored_text &name,
                       std::string &plural, const sol::object &value,
                       const std::string &field, const std::string_view kind )
{
    require_building_handle( token, definition, kind );
    if( !value.valid() || value.get_type() == sol::type::nil ) {
        return;
    }
    authored_text parsed;
    if( value.is<localized_text>() ) {
        const localized_text &localized = value.as<const localized_text &>();
        parsed = { localized.singular, localized };
    } else {
        parsed = read_singular_text( value, name.raw, field );
    }
    std::string next_plural = plural;
    if( parsed.translated && parsed.translated->plural ) {
        next_plural = *parsed.translated->plural;
    } else if( plural == name.raw ) {
        next_plural = parsed.raw;
    }
    if( parsed.translated ) {
        parsed.translated->plural = next_plural;
    }
    name = std::move( parsed );
    plural = std::move( next_plural );
}

template<typename Definition>
void set_counted_plural( const std::shared_ptr<owner_token> &token,
                         const Definition &definition, authored_text &name,
                         std::string &plural, const std::string &value,
                         const std::string_view kind )
{
    require_building_handle( token, definition, kind );
    if( name.translated ) {
        name.translated->plural = value;
    }
    plural = value;
}

template<typename Definition>
bool defines_registration( const std::vector<std::pair<definition_operation,
                           std::shared_ptr<Definition>>> &entries,
                           const std::string_view id )
{
    return std::any_of( entries.begin(), entries.end(), [id]( const auto & entry ) {
        return entry.second && entry.second->id == id;
    } );
}

template<typename Registration>
bool has_id( const std::vector<Registration> &entries, const std::string_view id )
{
    return std::any_of( entries.begin(), entries.end(), [id]( const Registration & entry ) {
        return entry.definition && entry.definition->id == id;
    } );
}

struct behavior_condition_definition_data {
    std::string policy;
    std::string argument;
    bool native = false;
    bool inverted = false;
};

struct behavior_score_definition_data {
    std::string policy;
    std::string argument;
    bool native = false;
};

struct behavior_definition_data {
    std::string id;
    std::string strategy;
    std::string goal;
    std::vector<std::string> children;
    std::vector<behavior_condition_definition_data> conditions;
    std::optional<behavior_score_definition_data> score;
    bool registered = false;
};


inline const std::map<std::string_view, game_message_type> effect_message_ratings = {
    { "neutral", m_neutral }, { "good", m_good }, { "bad", m_bad }, { "mixed", m_mixed }
};


struct effect_type_definition_data {
    struct modifier_data {
        double base = 0.0;
        double per_intensity = 0.0;
        double resisted_base = 0.0;
        double resisted_per_intensity = 0.0;
    };
    struct effect_reference {
        std::string id;
        bool optional;
    };
    std::string id;
    std::vector<authored_text> names;
    authored_text speed_name;
    std::vector<authored_text> descriptions;
    std::vector<authored_text> reduced_descriptions;
    authored_text remove_message;
    authored_text apply_message;
    authored_text death_message;
    std::string rating = "neutral";
    std::vector<std::pair<authored_text, game_message_type>> apply_messages;
    std::vector<std::pair<authored_text, game_message_type>> decay_messages;
    std::vector<std::pair<authored_text, int>> miss_messages;
    std::string death_event;
    bool harmful_cough = false;
    std::vector<std::pair<int, int>> death_chances;
    std::vector<std::pair<int, int>> resisted_death_chances;
    bool monster_only_death_roll = false;
    std::vector<vitamin_rate_effect> vitamin_modifiers;
    std::vector<limb_score_effect> limb_score_modifiers;
    std::vector<effect_dur_mod> duration_modifiers;
    std::map<std::pair<std::string, mod_action>, modifier_data> modifiers;
    std::string apply_memorial_log;
    std::string remove_memorial_log;
    authored_text blood_analysis_description;
    std::int64_t maximum_intensity = 1;
    std::int64_t maximum_effective_intensity = 0;
    std::int64_t maximum_duration_turns = 31536000;
    std::int64_t intensity_duration_turns = 0;
    std::int64_t duration_add_percent = 100;
    std::int64_t intensity_add_value = 0;
    std::int64_t intensity_decay_step = -1;
    std::int64_t intensity_decay_tick = 0;
    bool intensity_decay_removes = false;
    bool main_parts_only = false;
    bool pain_sizing = false;
    bool hurt_sizing = false;
    bool painkiller_addiction_reduces = false;
    bool show_in_info = false;
    bool show_intensity = true;
    bool part_descriptions = false;
    std::set<std::string> flags;
    std::set<std::string> immune_character_flags;
    std::set<std::string> immune_bodypart_flags;
    std::set<std::string> resist_traits;
    std::vector<effect_reference> resist_effects;
    std::vector<effect_reference> removes_effects;
    std::vector<effect_reference> blocks_effects;
    std::vector<std::string> enchantments;
    bool registered = false;
};


inline constexpr std::array melee_message_fields = {
    std::pair{ "avatar_hit", &melee_actor::hit_dmg_u },
    std::pair{ "avatar_miss", &melee_actor::miss_msg_u },
    std::pair{ "avatar_no_damage", &melee_actor::no_dmg_msg_u },
    std::pair{ "npc_hit", &melee_actor::hit_dmg_npc },
    std::pair{ "npc_miss", &melee_actor::miss_msg_npc },
    std::pair{ "npc_no_damage", &melee_actor::no_dmg_msg_npc }
};


struct monster_melee_damage_definition {
    std::string type;
    double amount;
    double armor_penetration;
    double armor_multiplier;
};

struct monster_melee_definition {
    std::int64_t move_cost;
    std::int64_t minimum_hit_size;
    bool dodgeable;
    bool blockable;
    std::optional<std::vector<monster_melee_damage_definition>> damage;
    std::array<std::optional<authored_text>, melee_message_fields.size()> messages;
};

struct monster_attack_definition_data {
    std::string id;
    double cooldown = 1.0;
    std::string handler;
    std::optional<monster_melee_definition> melee;
    std::string hit_handler;
    bool registered = false;
};

struct weakpoint_effect_definition_data {
    std::string effect;
    double chance = 100.0;
    bool permanent = false;
    std::int64_t duration_min_turns = 0;
    std::int64_t duration_max_turns = 0;
    std::int64_t intensity_min = 1;
    std::int64_t intensity_max = 1;
    double damage_required_min = 0.0;
    double damage_required_max = 100.0;
    authored_text message;
    std::string handler;
};

struct weakpoint_definition_data {
    std::string id;
    authored_text name;
    double coverage = 100.0;
    bool good = true;
    bool head = false;
    std::map<std::string, double> armor_multipliers;
    std::map<std::string, double> armor_penalties;
    std::map<std::string, double> damage_multipliers;
    std::map<std::string, double> critical_multipliers;
    std::vector<weakpoint_effect_definition_data> effects;
};

struct weakpoint_set_definition_data {
    std::string id;
    std::vector<weakpoint_definition_data> weakpoints;
    bool registered = false;
};

struct field_effect_definition_data {
    std::string effect;
    std::int64_t duration_min_turns = 0;
    std::int64_t duration_max_turns = 0;
    std::int64_t intensity = 1;
    std::string body_part;
    bool environmental = true;
    authored_text message;
    authored_text npc_message;
};

struct field_intensity_definition_data {
    authored_text name;
    std::string symbol = "%";
    std::string color = "white";
    bool dangerous = false;
    bool transparent = true;
    std::int64_t move_cost = 0;
    std::int64_t upgrade_chance = 0;
    std::int64_t upgrade_duration_turns = 0;
    double light_emitted = 0.0;
    double local_light_override = -1.0;
    double translucency = 0.0;
    std::int64_t concentration = 1;
    std::int64_t convection_temperature_modifier = 0;
    std::int64_t scent_neutralization = 0;
    std::vector<field_effect_definition_data> effects;
};

struct field_type_definition_data {
    std::string id;
    std::vector<field_intensity_definition_data> intensity_levels;
    std::int64_t underwater_age_speedup_turns = 0;
    std::int64_t outdoor_age_speedup_turns = 0;
    std::int64_t decay_amount_factor = 0;
    std::int64_t percent_spread = 0;
    std::int64_t gas_absorption_turns = 0;
    std::int64_t priority = 0;
    std::int64_t half_life_turns = 0;
    std::string phase = "null";
    std::string description_affix = "in";
    std::string wandering_field;
    std::string looks_like;
    bool splattering = false;
    bool has_fire = false;
    bool has_acid = false;
    bool has_electricity = false;
    bool has_fume = false;
    bool moppable = false;
    bool accelerated_decay = false;
    bool display_items = true;
    bool display_field = false;
    bool linear_half_life = false;
    bool indestructible = false;
    bool mopsafe = false;
    bool decrease_intensity_on_contact = false;
    std::set<std::string> immune_monsters;
    std::set<std::string> blocked_monsters;
    bool registered = false;
};



// Original runtime definition block 2
struct sub_body_part_definition_data {
    std::string id;
    authored_text name;
    authored_text plural_name;
    std::string parent;
    std::string opposite;
    std::string side = "both";
    bool secondary = false;
    // Legacy sub body parts default to zero maximum coverage.
    std::int64_t maximum_coverage = 0;
    std::optional<std::vector<std::string>> locations_under;
    std::string similar_body_part;
    std::map<std::string, double> unarmed_damage;
    bool registered = false;
};

struct body_part_limb_score_definition_data {
    double score = 0.0;
    double maximum = 0.0;
};

struct body_part_quality_definition_data {
    std::string id;
    std::int64_t level = 1;
    double disable_fraction = 0.0;
};

struct body_part_definition_data {
    std::string id;
    authored_text name;
    authored_text plural_name;
    authored_text accusative;
    authored_text plural_accusative;
    authored_text heading;
    authored_text plural_heading;
    authored_text encumbrance_text;
    authored_text hp_bar_text;
    std::string main_part;
    std::string connected_to;
    std::string opposite;
    std::string side = "both";
    double hit_size = 1.0;
    double hit_difficulty = 1.0;
    std::int64_t base_health = 60;
    std::int64_t drench_capacity = 0;
    bool limb = true;
    bool vital = false;
    authored_text smash_message;
    stat_hp_mods health_scaling;
    std::string legacy_id = "BP_NULL";
    std::string similar_body_part;
    std::string winded_effect;
    std::string no_power_effect;
    int heal_bonus = 0;
    double mend_rate = 1.0;
    int drench_increment = 2;
    double drying_rate = 1.0;
    int wet_morale = 0;
    int ugliness = 0;
    int ugliness_mandatory = 0;
    int environmental_protection = 0;
    double fire_warmth_c = 0.0;
    double minimum_temperature_c = 0.0;
    double maximum_temperature_c = 0.0;
    double smash_efficiency = 0.5;
    double pain_multiplier = 1.0;
    double hot_morale = 0.0;
    double cold_morale = 0.0;
    bool feels_discomfort = true;
    int squeamish_penalty = 0;
    int bionic_slots = 0;
    int encumbrance_threshold = 0;
    int encumbrance_limit = 100;
    int health_limit = 1;
    int technique_encumbrance_limit = 50;
    int bmi_encumbrance_threshold = 999;
    double bmi_encumbrance_scalar = 0.0;
    int power_efficiency = 0;
    std::vector<std::string> sub_parts;
    std::vector<std::pair<std::string, double>> limb_types;
    std::map<std::string, double> armor;
    std::vector<damage_unit> unarmed_damage;
    std::set<std::string> flags;
    std::set<std::string> conditional_flags;
    std::set<matec_id> techniques;
    std::map<units::mass, int> encumbrance_per_weight;
    std::vector<bp_onhit_effect> hit_effects;
    std::map<std::string, body_part_limb_score_definition_data> limb_scores;
    std::vector<body_part_quality_definition_data> qualities;
    bool registered = false;
};

struct wound_limb_score_definition_data {
    std::string id;
    double penalty = 0.0;
};

struct wound_progression_definition_data {
    std::string id;
    std::int64_t chance = 0;
};

struct wound_type_definition_data {
    std::string id;
    authored_text name;
    std::string plural_name;
    authored_text description;
    std::int64_t pain_min = 0;
    std::int64_t pain_max = 0;
    std::int64_t healing_min_turns = 1;
    std::int64_t healing_max_turns = 1;
    std::int64_t damage_min = 0;
    std::int64_t damage_max = 0;
    std::int64_t weight = 1;
    std::int64_t per_part_limit = 0;
    std::string required_body_part_flag;
    std::string forbidden_body_part_flag;
    std::vector<std::string> damage_types;
    std::vector<wound_limb_score_definition_data> limb_scores;
    std::vector<wound_progression_definition_data> progressions;
    std::vector<std::string> required_body_part_types;
    std::vector<std::string> forbidden_body_part_types;
    bool registered = false;
};

struct wound_fix_proficiency_definition_data {
    std::string id;
    double multiplier = 1.0;
    bool mandatory = false;
};

struct wound_fix_requirement_definition_data {
    std::string id;
    std::int64_t count = 1;
};

struct wound_fix_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    authored_text success_message;
    std::int64_t duration_turns = 0;
    std::int64_t health_delta = 0;
    std::map<std::string, std::int64_t> skills;
    std::vector<wound_fix_proficiency_definition_data> proficiencies;
    std::set<std::string> wounds_removed;
    std::set<std::string> wounds_added;
    std::vector<wound_fix_requirement_definition_data> requirements;
    bool registered = false;
};

struct anatomy_definition_data {
    std::string id;
    std::vector<std::string> parts;
    bool registered = false;
};

struct body_graph_part_definition_data {
    std::string symbol;
    std::vector<std::string> body_parts;
    std::vector<std::string> sub_body_parts;
    std::string nested_graph;
    std::string selected_color = "white";
    std::string display_symbol;
};

struct body_graph_definition_data {
    std::string id;
    std::string parent_body_part;
    std::string mirror;
    std::vector<std::string> rows;
    std::vector<std::string> fill_rows;
    std::vector<body_graph_part_definition_data> parts;
    std::string label_fill;
    std::string fill_symbol = " ";
    std::string fill_color = "white";
    bool registered = false;
};


} // namespace cata::lua_platform::creatures_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_A_H
