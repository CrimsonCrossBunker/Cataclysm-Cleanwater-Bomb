#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/types_effects_body.h"

namespace cata::lua_platform::creatures_detail
{

struct monster_damage_definition_data {
    double amount = 0.0;
    double armor_penetration = 0.0;
};

struct monster_attack_reference_definition_data {
    std::string id;
    std::optional<double> cooldown;
};

struct monster_definition_data {
    std::string id;
    std::string copy_from;
    std::set<std::string> authored_options;
    authored_text name;
    std::string plural_name;
    authored_text description;
    std::string symbol = "?";
    std::string color = "white";
    std::optional<color_grading_mask> color_grading;
    std::string looks_like;
    std::string body_type;
    std::string default_faction;
    std::string harvest = "human";
    std::string dissect;
    std::string decay;
    std::string speed_description = "DEFAULT";
    std::string death_drops;
    std::string death_corpse_type = "NORMAL";
    authored_text death_message;
    std::int64_t volume_ml = 62499;
    std::int64_t weight_grams = 81499;
    std::string phase = "solid";
    std::int64_t difficulty_adjustment = 0;
    std::int64_t hp = 1;
    std::int64_t speed = 100;
    std::int64_t aggression = 0;
    std::int64_t morale = 0;
    std::int64_t tracking_distance = 8;
    std::int64_t attack_cost = 100;
    std::int64_t grab_strength = 1;
    std::int64_t melee_skill = 0;
    std::int64_t melee_dice = 0;
    std::int64_t melee_sides = 0;
    std::int64_t melee_armor_penetration = 0;
    std::int64_t dodge = 0;
    std::int64_t vision_day = 40;
    std::int64_t vision_night = 1;
    std::int64_t regenerates = 0;
    std::int64_t bleed_rate = 100;
    double status_chance_multiplier = 1.0;
    double luminance = 0.0;
    std::string defense;
    std::int64_t defense_chance = 0;
    bool regenerates_in_dark = false;
    bool regenerates_morale = false;
    bool aggressive_to_characters = true;
    std::map<std::string, std::int64_t> materials;
    std::set<std::string> species;
    std::set<std::string> categories;
    std::set<std::string> flags;
    std::map<std::string, double> armor;
    std::map<std::string, monster_damage_definition_data> melee_damage;
    std::vector<monster_attack_reference_definition_data> attacks;
    std::map<std::string, std::string> attack_handlers;
    std::vector<std::string> weakpoint_sets;
    std::vector<weakpoint_family> weakpoint_families;
    std::map<std::string, std::int64_t> emissions;
    std::map<std::string, std::int64_t> starting_ammo;
    std::set<std::string> tracked_scents;
    std::set<std::string> ignored_scents;
    std::map<std::string, std::int64_t> regeneration_modifiers;
    std::vector<std::string> goals;
    std::set<std::string> anger_triggers;
    std::set<std::string> fear_triggers;
    std::set<std::string> placate_triggers;
    std::string death_handler;
    bool registered = false;
};

class lua_platform_examine_actor final : public iexamine_actor
{
    public:
        lua_platform_examine_actor( std::string target_kind, std::string target_id,
                                    std::string owner, std::string handler,
                                    const std::string &label ) :
            iexamine_actor( "lua_platform" ), target_kind_( std::move( target_kind ) ),
            target_id_( std::move( target_id ) ), owner_( std::move( owner ) ),
            handler_( std::move( handler ) ) {
            name = no_translation( label.empty() ? "Examine" : label );
        }

        void load( const JsonObject &, const std::string & ) override {}

        void call( Character &character, const tripoint_bub_ms &position ) const override {
            invoke_examine_handler( target_kind_, target_id_, owner_, handler_,
                                    character, position );
        }

        void finalize() const override {}

        std::unique_ptr<iexamine_actor> clone() const override {
            return std::make_unique<lua_platform_examine_actor>( *this );
        }

    private:
        std::string target_kind_;
        std::string target_id_;
        std::string owner_;
        std::string handler_;
};

class lua_monster_attack_actor final : public mattack_actor
{
    public:
        lua_monster_attack_actor( const std::string &id_value, const double cooldown_value,
                                  std::string owner_value, std::string handler_value ) :
            mattack_actor( id_value ), owner_( std::move( owner_value ) ),
            handler_( std::move( handler_value ) ) {
            cooldown = cooldown_value;
            was_loaded = true;
        }

        bool call( monster &attacker ) const override {
            return invoke_monster_attack_handler(
                       owner_, id, handler_, attacker, attacker.attack_target() ).value_or( false );
        }

        std::unique_ptr<mattack_actor> clone() const override {
            return std::make_unique<lua_monster_attack_actor>( *this );
        }

        void load_internal( const JsonObject &, const std::string & ) override {}

    private:
        std::string owner_;
        std::string handler_;
};

class lua_monster_attack_result_actor final : public mattack_actor
{
    public:
        lua_monster_attack_result_actor(
            std::unique_ptr<mattack_actor> inner, std::string monster_type,
            std::string owner, std::string handler ) :
            mattack_actor( inner->id ), inner_( std::move( inner ) ),
            monster_type_( std::move( monster_type ) ),
            owner_( std::move( owner ) ), handler_( std::move( handler ) ) {
            cooldown = inner_->cooldown;
            was_loaded = true;
        }

        bool call( monster &attacker ) const override {
            Creature *target = attacker.attack_target();
            if( !inner_->call( attacker ) ) {
                return false;
            }
            invoke_monster_attack_result_handler(
                monster_type_, id, owner_, handler_, attacker, target, -1 );
            return true;
        }

        std::unique_ptr<mattack_actor> clone() const override {
            return std::make_unique<lua_monster_attack_result_actor>(
                       inner_->clone(), monster_type_, owner_, handler_ );
        }

        void load_internal( const JsonObject &, const std::string & ) override {}

    private:
        std::unique_ptr<mattack_actor> inner_;
        std::string monster_type_;
        std::string owner_;
        std::string handler_;
};

struct morale_type_definition_data {
    std::string id;
    authored_text text;
    bool permanent = false;
    bool registered = false;
};

struct disease_type_definition_data {
    std::string id;
    std::string symptoms;
    std::int64_t minimum_duration_turns = 1;
    std::int64_t maximum_duration_turns = 1;
    std::int64_t minimum_intensity = 1;
    std::int64_t maximum_intensity = 1;
    std::optional<std::int64_t> health_threshold;
    std::set<std::string> affected_body_parts;
    bool registered = false;
};

struct monster_flag_definition_data {
    std::string id;
    bool registered = false;
};

struct species_definition_data {
    std::string id;
    authored_text description;
    authored_text footsteps = { "footsteps.", std::nullopt };
    std::string bleeds = "fd_null";
    std::set<std::string> flags;
    std::set<std::string> anger;
    std::set<std::string> fear;
    std::set<std::string> placate;
    bool registered = false;
};

struct emission_definition_data {
    std::string id;
    std::string field;
    std::int64_t intensity = 1;
    std::int64_t quantity = 1;
    std::int64_t chance = 100;
    std::string profile_handler;
    bool registered = false;
};

struct monster_faction_definition_data {
    std::string id;
    std::string base;
    std::map<std::string, std::string> attitudes;
    bool registered = false;
};

struct mutation_type_definition_data {
    std::string id;
    bool registered = false;
};

struct connect_group_definition_data {
    std::string id;
    bool registered = false;
};

struct mutation_category_definition_data {
    std::string id;
    authored_text name;
    std::string threshold_mutation;
    authored_text mutagen_message;
    std::string memorial_message = "Crossed a threshold";
    std::string vitamin = "null";
    std::int64_t threshold_minimum = 2200;
    std::int64_t base_removal_chance = 100;
    double base_removal_cost_multiplier = 3.0;
    bool work_in_progress = false;
    bool skip_consistency_test = false;
    bool registered = false;
};

// Original runtime definition block 3
struct mutation_variant_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    bool append_description = false;
    std::int64_t weight = 0;
};

struct mutation_transform_definition_data {
    std::string target;
    authored_text message;
    bool active = false;
    bool safe = false;
    std::int64_t moves = 0;
};

struct mutation_personality_definition_data {
    std::int64_t min_aggression = NPC_PERSONALITY_MIN;
    std::int64_t max_aggression = NPC_PERSONALITY_MAX;
    std::int64_t min_bravery = NPC_PERSONALITY_MIN;
    std::int64_t max_bravery = NPC_PERSONALITY_MAX;
    std::int64_t min_collector = NPC_PERSONALITY_MIN;
    std::int64_t max_collector = NPC_PERSONALITY_MAX;
    std::int64_t min_altruism = NPC_PERSONALITY_MIN;
    std::int64_t max_altruism = NPC_PERSONALITY_MAX;
};

struct mutation_wet_protection_definition_data {
    std::string bodypart;
    std::int64_t ignored = 0;
    std::int64_t neutral = 0;
    std::int64_t good = 0;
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
    authored_text player_message;
    authored_text npc_message;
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
    authored_text message_on;
    std::string message_on_type = "neutral";
    authored_text message_off;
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
    authored_text try_message;
    std::string try_message_type = "neutral";
    authored_text hint_message;
    std::string hint_message_type = "neutral";
    authored_text sleep_message;
    std::string sleep_message_type = "neutral";
};

struct mutation_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    std::int64_t points = 0;
    std::int64_t vitamin_cost = 100;
    std::int64_t visibility = 0;
    std::int64_t ugliness = 0;
    std::int64_t activation_cost = 0;
    std::int64_t cooldown_turns = 0;
    std::int64_t bodytemp_min = 0;
    std::int64_t bodytemp_max = 0;
    std::optional<std::int64_t> scent_intensity;
    std::int64_t social_lie = 0;
    std::int64_t social_persuade = 0;
    std::int64_t social_intimidate = 0;
    bool starting_trait = false;
    bool chargen_allow_npc = true;
    bool random_start_allowed = true;
    bool mixed_effect = false;
    bool active = false;
    bool starts_active = false;
    bool destroys_gear = false;
    bool allow_soft_gear = false;
    bool consumes_kcal = false;
    bool consumes_thirst = false;
    bool consumes_sleepiness = false;
    bool consumes_mana = false;
    bool consumes_stamina = false;
    bool valid = true;
    bool purifiable = true;
    bool threshold = false;
    bool strict_threshold_requirement = false;
    bool profession = false;
    bool debug = false;
    bool player_display = true;
    bool vanity = false;
    bool dummy = false;
    std::optional<bool> hide_on_activated;
    std::optional<bool> hide_on_deactivated;
    std::optional<mutation_transform_definition_data> transform;
    std::optional<mutation_personality_definition_data> personality;
    authored_text activation_message;
    std::string activation_handler;
    std::string deactivation_handler;
    bool activation_stays_on = false;
    std::string scent_type;
    std::string spawn_item;
    authored_text spawn_item_message;
    std::string ranged_mutation;
    authored_text ranged_mutation_message;
    std::string override_look_id;
    std::string override_look_category;
    std::vector<mutation_variant_definition_data> variants;
    std::vector<std::string> initial_martial_arts;
    std::vector<std::string> threshold_substitutes;
    std::vector<std::pair<std::string, std::int64_t>> vitamin_rates;
    std::vector<std::tuple<std::string, std::string, double>> vitamin_absorption;
    std::vector<std::pair<std::string, std::int64_t>> provided_qualities;
    std::vector<std::string> ignored_by;
    std::vector<std::string> empathize_with;
    std::vector<std::string> no_empathize_with;
    std::vector<std::string> can_only_eat;
    std::vector<std::string> can_only_heal_with;
    std::vector<std::string> can_heal_with;
    std::vector<std::string> allowed_categories;
    std::vector<std::string> prereqs;
    std::vector<std::string> prereqs2;
    std::vector<std::string> threshold_requirements;
    std::vector<std::string> cancels;
    std::vector<std::string> replacements;
    std::vector<std::string> additions;
    std::vector<std::string> flags;
    std::vector<std::string> active_flags;
    std::vector<std::string> inactive_flags;
    std::vector<std::string> types;
    std::vector<std::pair<std::string, std::int64_t>> monster_cameras;
    std::vector<std::string> enchantments;
    std::vector<std::string> no_cbm_bodyparts;
    std::vector<std::string> categories;
    std::vector<std::pair<std::string, std::int64_t>> learned_spells;
    std::vector<std::pair<std::string, std::int64_t>> craft_skill_bonuses;
    std::vector<std::pair<std::string, double>> lumination;
    std::vector<std::pair<std::string, std::int64_t>> anger_relations;
    std::vector<mutation_wet_protection_definition_data> wet_protection;
    std::vector<std::pair<std::string, std::int64_t>> encumbrance_always;
    std::vector<std::pair<std::string, std::int64_t>> encumbrance_covered;
    std::vector<std::pair<std::string, double>> encumbrance_multipliers;
    std::vector<std::string> restricts_gear;
    std::vector<std::string> remove_rigid;
    std::vector<std::string> allowed_item_flags;
    std::vector<mutation_armor_definition_data> armor;
    std::vector<std::string> integrated_armor;
    std::vector<std::pair<std::string, std::int64_t>> bionic_slot_bonuses;
    std::int64_t universal_bionic_slots = 0;
    std::vector<mutation_attack_definition_data> attacks;
    std::vector<std::vector<mutation_reflex_definition_data>> reflex_triggers;
    std::vector<mutation_comfort_definition_data> comfort;
    bool registered = false;
};



using behavior_registration = catalog_registration<behavior_definition_data>;
using effect_type_registration = catalog_registration<effect_type_definition_data>;
using monster_attack_registration = catalog_registration<monster_attack_definition_data>;
using weakpoint_set_registration = catalog_registration<weakpoint_set_definition_data>;
using field_type_registration = catalog_registration<field_type_definition_data>;
using sub_body_part_registration = catalog_registration<sub_body_part_definition_data>;
using wound_type_registration = catalog_registration<wound_type_definition_data>;
using body_part_registration = catalog_registration<body_part_definition_data>;
using wound_fix_registration = catalog_registration<wound_fix_definition_data>;
using anatomy_registration = catalog_registration<anatomy_definition_data>;
using body_graph_registration = catalog_registration<body_graph_definition_data>;
using monster_registration = catalog_registration<monster_definition_data>;
using morale_type_registration = catalog_registration<morale_type_definition_data>;
using disease_type_registration = catalog_registration<disease_type_definition_data>;
using monster_flag_registration = catalog_registration<monster_flag_definition_data>;
using species_registration = catalog_registration<species_definition_data>;
using emission_registration = catalog_registration<emission_definition_data>;
using monster_faction_registration = catalog_registration<monster_faction_definition_data>;
using mutation_type_registration = catalog_registration<mutation_type_definition_data>;
using connect_group_registration = catalog_registration<connect_group_definition_data>;
using mutation_category_registration = catalog_registration<mutation_category_definition_data>;
using mutation_registration = catalog_registration<mutation_definition_data>;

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

} // namespace cata::lua_platform::creatures_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_TYPES_H
