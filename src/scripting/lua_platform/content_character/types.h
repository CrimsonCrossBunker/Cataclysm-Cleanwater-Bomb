#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_TYPES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_TYPES_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/addiction.h"
#include "domains/character/body_part_set.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/enums.h"
#include "domains/systems/flat_set.h"
#include "domains/character/martialarts.h"
#include "domains/character/mutation.h"
#include "domains/character/sleep.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <initializer_list>
#include <limits>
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
#include <variant>
#include <vector>

extern "C" {
#include <lua.h>
}

class Character;
namespace sounds
{
enum class sound_t : int;
}  // namespace sounds

#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "item.h"
#include "domains/items/item_group.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_character.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/missions/mission.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/profession.h"
#include "domains/systems/profession_group.h"
#include "scripting/lua_platform/content_common.h"
#include "domains/systems/spell_impact.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/widget.h"


namespace cata::lua_platform::character_detail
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
using detail::enchantment_character_inputs;
using detail::enchantment_vision_target_inputs;
using detail::invoke_enchantment_condition_handler;
using detail::invoke_enchantment_number_handler;
using detail::invoke_mission_condition_handler;
using detail::invoke_mission_deadline_handler;
using detail::invoke_mission_phase_handler;
using detail::invoke_mission_place_handler;
using detail::invoke_spell_condition_handler;
using detail::invoke_spell_effect_handler;
using detail::invoke_spell_stat_handler;
using detail::invoke_widget_condition_handler;
using detail::read_singular_text;

inline void hash_part( std::uint64_t &state, const std::string_view value )
{
    content_detail::hash_part( state, value );
}

inline void hash_part( std::uint64_t &state, const authored_text &text )
{
    content_detail::hash_authored_text( state, text, false );
}

std::optional<magic_energy_type> platform_magic_energy_type( std::string value );
std::optional<move_mode_type> platform_movement_mode_type( std::string value );
std::optional<steed_type> platform_steed_type( std::string value );

std::vector<std::string> read_enchantment_id_array( const sol::table &list, const char *field );
std::vector<std::string> read_enchantment_ids( const sol::table &table, const char *field );
std::optional<enchantment_vision_target_inputs> read_enchantment_vision_target_inputs(
    const sol::table &table );

struct profession_addiction_definition_data {
    std::string type;
    std::int64_t intensity = 1;
};

struct profession_trait_definition_data {
    std::string trait;
    std::string variant;
};

struct profession_definition_data {
    std::string id;
    authored_text name_male;
    authored_text name_female;
    authored_text description_male;
    authored_text description_female;
    std::int64_t points = 0;
    std::optional<std::int64_t> starting_cash;
    std::string npc_background = "BG_survival_story_UNIVERSAL";
    bool chargen_allow_npc = true;
    std::int64_t age_lower = profession::DEFAULT_PROF_AGE_LOWER;
    std::int64_t age_upper = profession::DEFAULT_PROF_AGE_UPPER;
    std::string starting_vehicle;
    std::string items_both = "EMPTY_GROUP";
    std::string items_male = "EMPTY_GROUP";
    std::string items_female = "EMPTY_GROUP";
    std::string no_bonus;
    std::vector<std::string> requirements;
    bool hard_requirement = false;
    std::vector<std::pair<std::string, std::int64_t>> skills;
    std::vector<profession_addiction_definition_data> addictions;
    std::vector<std::string> cbms;
    std::vector<std::string> proficiencies;
    std::vector<std::string> recipes;
    std::vector<profession_trait_definition_data> traits;
    std::vector<std::string> forbidden_traits;
    std::vector<std::string> flags;
    std::vector<std::string> hobbies;
    bool hobbies_whitelist = true;
    std::vector<std::string> martial_arts;
    std::vector<std::string> martial_arts_choices;
    std::int64_t martial_arts_choice_amount = 1;
    std::vector<std::pair<std::string, std::int64_t>> pets;
    std::vector<std::pair<std::string, std::int64_t>> spells;
    std::vector<std::string> missions;
    std::string subtype;
    std::string start_handler;
    bool registered = false;
};

struct profession_patch {
    profession_id target;
    std::optional<authored_text> name_male;
    std::optional<authored_text> name_female;
    std::vector<std::string> remove_flags;
};

struct profession_group_definition_data {
    std::string id;
    std::vector<std::string> professions;
    bool registered = false;
};

struct widget_clause_definition_data {
    std::string id;
    std::string symbol;
    authored_text text;
    std::string color;
    std::int64_t value = std::numeric_limits<int>::min();
    std::vector<std::string> widgets;
    std::string condition_handler;
    bool parse_tags = false;
};

struct widget_definition_data {
    std::string id;
    std::int64_t width = 0;
    std::int64_t height = 1;
    std::string symbols = "-";
    std::string fill = "bucket";
    authored_text label;
    std::string description;
    std::string style = "number";
    std::string arrange = "columns";
    std::string body_graph = "full_body_widget";
    std::string direction;
    std::string text_align = "left";
    std::string label_align = "left";
    std::optional<bool> pad_labels;
    std::optional<std::string> separator;
    std::optional<std::int64_t> padding;
    std::string variable;
    std::string custom_handler;
    std::vector<std::string> bodyparts;
    std::vector<std::string> colors;
    std::vector<std::int64_t> breaks;
    std::vector<widget_clause_definition_data> clauses;
    std::optional<widget_clause_definition_data> default_clause;
    std::string text;
    std::vector<std::string> widgets;
    std::vector<std::string> flags;
    bool registered = false;
};

struct enchantment_modifier_definition_data {
    std::string kind;
    std::string target;
    std::string part;
    std::optional<double> add;
    std::optional<double> multiply;
    std::string add_handler;
    std::string multiply_handler;
    std::optional<std::vector<std::string>> load_skills;
    std::optional<std::vector<std::string>> load_spell_levels;
};

struct enchantment_fake_spell_definition_data {
    std::string spell;
    std::optional<std::int64_t> max_level;
    std::int64_t level = 0;
    bool self = false;
    std::int64_t trigger_once_in = 1;
    authored_text trigger_message;
    authored_text npc_trigger_message;
};


struct enchantment_vision_description_definition_data {
    std::string id = "infrared_creature";
    std::string color = "red";
    std::string symbol = "?";
    authored_text text;
    std::string condition_handler;
    std::optional<enchantment_vision_target_inputs> target_inputs;
};

struct enchantment_vision_definition_data {
    double distance = 0.0;
    std::string distance_handler;
    std::string condition_handler;
    bool precise = false;
    bool ignores_aiming_cone = false;
    std::optional<enchantment_vision_target_inputs> target_inputs;
    std::vector<enchantment_vision_description_definition_data> descriptions;
};

struct enchantment_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    std::string has = "HELD";
    std::string condition = "ALWAYS";
    std::string condition_handler;
    std::optional<enchantment_character_inputs> load_character_inputs;
    bool native_modifier_order = false;
    bool item_instance = false;
    std::string emitter;
    std::vector<std::pair<std::string, std::int64_t>> effects;
    std::vector<std::pair<std::string, std::string>> modified_bodyparts;
    std::vector<std::string> mutations;
    std::vector<enchantment_modifier_definition_data> modifiers;
    std::vector<enchantment_fake_spell_definition_data> hit_you_effects;
    std::vector<enchantment_fake_spell_definition_data> hit_me_effects;
    std::vector<std::pair<std::int64_t, enchantment_fake_spell_definition_data>>
    intermittent_effects;
    std::vector<enchantment_vision_definition_data> visions;
    bool registered = false;
};

struct bionic_protection_definition_data {
    std::string bodypart;
    std::string damage_type;
    double amount = 0.0;
};

struct bionic_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    std::optional<authored_text> cant_remove_reason;
    std::int64_t activation_energy_millijoules = 0;
    std::int64_t deactivation_energy_millijoules = 0;
    std::int64_t over_time_energy_millijoules = 0;
    std::int64_t trigger_energy_millijoules = 0;
    std::int64_t capacity_energy_millijoules = 0;
    std::int64_t charge_time_turns = 0;
    std::optional<enchantment_fake_spell_definition_data> activation_spell;
    std::string power_gen_emission;
    std::string fake_weapon;
    std::string upgraded_bionic;
    std::string required_bionic;
    std::string installation_requirement;
    std::vector<std::string> fuel_options;
    std::vector<std::string> enchantments;
    std::vector<std::string> martial_arts;
    std::vector<std::string> proficiencies;
    std::vector<std::string> passive_pseudo_items;
    std::vector<std::string> toggled_pseudo_items;
    std::vector<std::string> canceled_mutations;
    std::vector<std::string> included_bionics;
    std::vector<std::string> auto_deactivated_bionics;
    std::vector<std::string> flags;
    std::vector<std::string> active_flags;
    std::vector<std::string> inactive_flags;
    std::vector<std::pair<std::string, std::int64_t>> environment_protection;
    std::vector<bionic_protection_definition_data> protection;
    std::vector<std::pair<std::string, std::int64_t>> occupied_bodyparts;
    std::vector<std::pair<std::string, std::int64_t>> encumbrance;
    std::vector<std::string> installable_weapon_flags;
    std::vector<std::string> replaced_bodyparts;
    std::vector<std::string> mutation_conflicts;
    std::vector<std::string> give_mutation_on_removal;
    std::vector<std::pair<std::string, std::int64_t>> learned_spells;
    std::vector<std::string> available_upgrades;
    double fuel_efficiency = 0.0;
    double passive_fuel_efficiency = 0.0;
    std::optional<double> coverage_power_gen_penalty;
    std::int64_t social_lie = 0;
    std::int64_t social_persuade = 0;
    std::int64_t social_intimidate = 0;
    bool dupes_allowed = false;
    bool activated_on_install = false;
    bool included = false;
    bool activate_remove_cbm = false;
    bool is_remote_fueled = false;
    bool exothermic_power_gen = false;
    bool activated_close_ui = false;
    bool deactivated_close_ui = false;
    bool registered = false;
};

constexpr char default_spell_skill[] = "spellcraft";

struct spell_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    authored_text message{ "You cast %s!", std::nullopt };
    std::string skill = default_spell_skill;
    std::string magic_type;
    std::string components;
    authored_text sound_description{ "an explosion.", std::nullopt };
    std::string sound_type = "combat";
    bool sound_ambient = false;
    std::string sound_id;
    std::string sound_variant = "default";
    std::string effect = "none";
    std::string effect_handler;
    bool effect_per_impact = false;
    std::string shape = "line";
    std::string effect_data;
    std::string explosion_light;
    std::string field;
    std::string spell_class = "NONE";
    std::string energy_source;
    std::string energy_vitamin;
    std::string energy_color = "cyan";
    std::string damage_type;
    std::string get_level_formula;
    std::string exp_for_level_formula;
    std::optional<std::int64_t> max_book_level;
    std::string caster_condition_handler;
    authored_text caster_condition_fail_message;
    std::string target_condition_handler;
    authored_text target_condition_fail_message;
    std::vector<std::string> valid_targets;
    std::vector<std::string> flags;
    std::vector<std::string> targeted_monsters;
    std::vector<std::string> targeted_species;
    std::vector<std::string> ignored_species;
    std::vector<std::string> affected_bodyparts;
    std::vector<enchantment_fake_spell_definition_data> additional_spells;
    std::vector<std::pair<std::string, std::int64_t>> learned_spells;
    std::int64_t channel_turns = 0;
    std::string channel_spell;
    std::string channel_end_spell;
    std::string channel_interrupt_spell;
    bool channel_uses_energy = true;
    bool teachable = true;
    std::map<std::string, double> stats = {
        { "field_chance", 1.0 },
        { "min_field_intensity", 0.0 },
        { "field_intensity_increment", 0.0 },
        { "max_field_intensity", 0.0 },
        { "field_intensity_variance", 0.0 },
        { "min_accuracy", 20.0 },
        { "accuracy_increment", 0.0 },
        { "max_accuracy", 20.0 },
        { "min_damage", 0.0 },
        { "damage_increment", 0.0 },
        { "max_damage", 0.0 },
        { "min_range", 0.0 },
        { "range_increment", 0.0 },
        { "max_range", 0.0 },
        { "min_aoe", 0.0 },
        { "aoe_increment", 0.0 },
        { "max_aoe", 0.0 },
        { "min_dot", 0.0 },
        { "dot_increment", 0.0 },
        { "max_dot", 0.0 },
        { "min_duration", 0.0 },
        { "duration_increment", 0.0 },
        { "max_duration", 0.0 },
        { "min_pierce", 0.0 },
        { "pierce_increment", 0.0 },
        { "max_pierce", 0.0 },
        { "min_bash_scaling", 0.0 },
        { "bash_scaling_increment", 0.0 },
        { "max_bash_scaling", 0.0 },
        { "base_energy_cost", 0.0 },
        { "energy_increment", 0.0 },
        { "final_energy_cost", 0.0 },
        { "difficulty", 0.0 },
        { "multiple_projectiles", 0.0 },
        { "max_level", 0.0 },
        { "base_casting_time", 0.0 },
        { "casting_time_increment", 0.0 },
        { "final_casting_time", 0.0 }
    };
    std::map<std::string, double> stat_maximums;
    std::map<std::string, std::string> stat_handlers;
    bool registered = false;
};

struct mission_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    std::string goal = "MGOAL_NULL";
    std::int64_t difficulty = 0;
    std::int64_t value = 0;
    std::int64_t deadline_min_turns = 0;
    std::optional<std::int64_t> deadline_max_turns;
    std::string deadline_handler;
    bool urgent = false;
    bool has_generic_rewards = true;
    std::vector<std::string> origins;
    std::string item;
    std::string item_group;
    std::string required_container;
    std::string empty_container;
    std::int64_t item_count = 1;
    bool remove_container = false;
    bool invisible_on_complete = false;
    std::string recruit_class;
    std::string monster_type;
    std::string monster_species;
    std::int64_t monster_kill_goal = -1;
    std::string destination;
    std::string followup;
    std::string place = "always";
    std::string place_handler;
    std::string start_handler;
    std::string end_handler;
    std::string fail_handler;
    std::string goal_condition_handler;
    std::map<std::string, std::string> dialogue;
    struct likely_reward {
        double value;
        std::string description;
        std::string quantity_variable;
    };
    std::vector<likely_reward> likely_rewards;
    bool registered = false;
};

struct mutation_armor_definition_data {
    std::string bodypart;
    std::string damage_type;
    double amount = 0.0;
};

struct mutation_damage_definition_data {
    std::string damage_type;
    double amount = 0.0;
    double armor_penetration = 0.0;
    double armor_penetration_multiplier = 1.0;
    double damage_multiplier = 1.0;
    double unconditional_armor_penetration_multiplier = 1.0;
    double unconditional_damage_multiplier = 1.0;
};

struct mutation_attack_definition_data {
    std::string player_message;
    std::string npc_message;
    std::vector<std::string> required_mutations;
    std::vector<std::string> blocker_mutations;
    std::string bodypart;
    std::int64_t chance = 0;
    bool hardcoded = false;
    std::vector<mutation_damage_definition_data> base_damage;
    std::vector<mutation_damage_definition_data> strength_damage;
};

struct mutation_reflex_definition_data {
    std::string handler;
    std::string message_on;
    std::string message_on_type = "neutral";
    std::string message_off;
    std::string message_off_type = "neutral";
};

struct mutation_comfort_condition_definition_data {
    std::string type;
    std::string id;
    std::string flag;
    std::int64_t intensity = 1;
    bool active = false;
    bool invert = false;
};

struct mutation_comfort_definition_data {
    std::vector<mutation_comfort_condition_definition_data> conditions;
    bool conditions_or = false;
    std::int64_t base_comfort = comfort_data::COMFORT_NEUTRAL;
    bool add_human_comfort = false;
    bool use_better_comfort = false;
    bool add_sleep_aids = false;
    std::string try_message;
    std::string try_message_type = "neutral";
    std::string hint_message;
    std::string hint_message_type = "neutral";
    std::string sleep_message;
    std::string sleep_message_type = "neutral";
};

struct profession_item_substitution_definition_data {
    std::string id;
    std::vector<detail::profession_item_substitution_native_rule> rules;
    bool registered = false;
};

struct profession_item_bonus_definition_data {
    std::string id;
    std::vector<detail::profession_item_substitution_native_requirement> requirements;
    bool registered = false;
};

struct technique_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    authored_text avatar_message;
    authored_text npc_message;
    bool crit_tec = false;
    bool crit_ok = false;
    bool manual_activation = false;
    double cooldown_seconds = 0.0;
    std::string cooldown_handler;
    std::int64_t cooldown_turns = 0;
    std::string grapple_action;
    std::int64_t grapple_power = 100;
    std::int64_t grapple_stamina = 0;
    std::int64_t grapple_cooldown_turns = 0;
    std::string grapple_handler;
    std::string position_handler;
    std::set<std::string> weapon_categories;
    std::map<std::string, double> damage_multipliers;
    double move_cost_multiplier = 1.0;
    double accuracy_bonus = 0.0;
    bool wall_adjacent = false;
    bool reach_tec = false;
    bool reach_ok = false;
    bool needs_ammo = false;
    bool defensive = false;
    bool disarms = false;
    bool take_weapon = false;
    bool side_switch = false;
    bool dummy = false;
    bool dodge_counter = false;
    bool block_counter = false;
    bool miss_recovery = false;
    bool grab_break = false;
    std::int64_t weighting = 1;
    std::int64_t repeat_min = 1;
    std::int64_t repeat_max = 1;
    std::int64_t down_dur = 0;
    std::int64_t stun_dur = 0;
    std::int64_t knockback_dist = 0;
    double knockback_spread = 0.0;
    bool knockback_follow = false;
    std::string aoe;
    std::set<std::string> flags;
    std::vector<std::string> attack_vectors;
    std::set<std::string> styles;
    bool unarmed_allowed = false;
    bool melee_allowed = false;
    bool strictly_unarmed = false;
    std::vector<std::pair<std::string, std::int64_t>> min_skills;
    std::string condition_handler;
    std::string charge_damage_handler;
    std::string apply_handler;
    bool registered = false;
};

struct martial_art_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    authored_text initiate_avatar;
    authored_text initiate_npc;
    std::int64_t priority = 0;
    std::string primary_skill;
    std::int64_t learn_difficulty = 0;
    bool teachable = true;
    std::int64_t arm_block = 0;
    std::int64_t leg_block = 0;
    bool arm_block_with_bio_armor_arms = false;
    bool leg_block_with_bio_armor_legs = false;
    bool strictly_unarmed = false;
    bool strictly_melee = false;
    bool allow_all_weapons = false;
    bool force_unarmed = false;
    bool prevent_weapon_blocking = false;
    std::vector<std::pair<std::string, std::int64_t>> autolearn_skills;
    std::vector<std::string> techniques;
    std::vector<std::string> weapons;
    std::vector<std::string> weapon_categories;
    std::map<std::string, std::string> handlers;
    bool registered = false;
};

struct magic_type_definition_data {
    std::string id;
    std::string energy_source = "none";
    std::string vitamin;
    std::string energy_color = "cyan";
    std::set < std::string > cannot_cast_flags;
    std::optional < std::string > cannot_cast_message;
    std::optional < std::int64_t > max_book_level;
    double failure_cost_fraction = 0.0;
    double failure_experience_fraction = 0.2;
    std::string level_for_experience_handler;
    std::string experience_for_level_handler;
    std::string casting_experience_handler;
    std::string failure_chance_handler;
    std::string failure_cost_handler;
    std::string failure_experience_handler;
    std::string failure_handler;
    bool registered = false;
};

struct movement_mode_message_definition_data {
    std::string steed;
    authored_text prepare;
    authored_text success;
    authored_text failure = { "You feel bugs crawl over your skin.", std::nullopt };
};

struct movement_mode_definition_data {
    std::string id;
    authored_text name;
    std::string kind = "walking";
    std::uint32_t character_symbol = 0;
    std::uint32_t panel_symbol = 0;
    std::string panel_color = "white";
    std::string symbol_color = "white";
    double exertion = 1.0;
    double riding_exertion = 0.0;
    double stamina_multiplier = 1.0;
    double sound_multiplier = 1.0;
    double speed_multiplier = 1.0;
    std::int64_t mech_power_kilojoules = 2;
    std::int64_t swim_speed_modifier = 0;
    bool stop_hauling = false;
    std::vector < movement_mode_message_definition_data > messages;
    bool registered = false;
};

struct sidebar_extension {
    widget_id target;
    std::vector<widget_id> children;
};

using profession_registration = catalog_registration<profession_definition_data>;
using profession_group_registration = catalog_registration<profession_group_definition_data>;
using widget_registration = catalog_registration<widget_definition_data>;
using enchantment_registration = catalog_registration<enchantment_definition_data>;
using bionic_registration = catalog_registration<bionic_definition_data>;
using spell_registration = catalog_registration<spell_definition_data>;
using mission_definition_registration = catalog_registration<mission_definition_data>;
using profession_item_substitution_registration =
    catalog_registration<profession_item_substitution_definition_data>;
using profession_item_bonus_registration =
    catalog_registration<profession_item_bonus_definition_data>;
using technique_registration = catalog_registration<technique_definition_data>;
using martial_art_registration = catalog_registration<martial_art_definition_data>;
using magic_type_registration = catalog_registration<magic_type_definition_data>;
using movement_mode_registration = catalog_registration<movement_mode_definition_data>;

inline void require_valid_id( const std::string &id, const char *kind )
{
    if( id.empty() || id.find( '#' ) != std::string::npos ||
        id.find( '\0' ) != std::string::npos || id.size() > 256 ) {
        throw std::runtime_error( std::string( "invalid " ) + kind + " id '" + id + "'" );
    }
}

inline void validate_operation( const bool check_engine_state,
                                const definition_operation operation,
                                const bool exists, const std::string &id, const char *kind )
{
    if( !check_engine_state ) {
        return;
    }
    if( operation == definition_operation::add && exists ) {
        throw std::runtime_error( std::string( "add would overwrite existing " ) +
                                  kind + " '" + id + "'; use replace explicitly" );
    }
    if( operation == definition_operation::replace && !exists ) {
        throw std::runtime_error( std::string( "replace requires existing " ) +
                                  kind + " '" + id + "'" );
    }
}

inline bool index_defines( const std::function<bool( std::string_view )> &predicate,
                           const std::string_view id )
{
    return predicate && predicate( id );
}

} // namespace cata::lua_platform::character_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_TYPES_H
