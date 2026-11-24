#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_TYPES_CATALOGS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_TYPES_CATALOGS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_items/types_items.h"

namespace cata::lua_platform::items_detail
{

struct quality_requirement_definition {
    std::string id;
    std::int64_t level = 1;
    std::int64_t count = 1;
};


std::vector<quality_requirement_definition> read_quality_alternatives(
    const sol::table &choices, const std::string &description );

struct component_requirement {
    std::string id;
    std::int64_t count = 1;
    bool requirement = false;
    bool recoverable = true;
};

struct recipe_proficiency_data {
    std::string id;
    bool required = false;
    double time_multiplier = 0.0;
    double skill_penalty = 0.0;
    bool skill_penalty_assigned = false;
    double learning_time_multiplier = 1.0;
    std::optional<time_duration> max_experience;
};


std::optional<time_duration> read_recipe_turns( const sol::table &options, const char *key );
recipe_proficiency_data read_recipe_proficiency( const std::string &id,
        const sol::optional<sol::table> &options );
recipe_proficiency make_recipe_proficiency( const recipe_proficiency_data &source );

using recipe_requirement_sets = std::vector<std::pair<std::string, std::int64_t>>;

struct recipe_step_definition_data {
    authored_text name;
    std::int64_t moves = 0;
    double activity = NO_EXERCISE;
    step_attention attention = step_attention::none;
    std::optional<time_duration> max_time;
    std::optional<time_duration> grace_period;
    authored_text unattended_message;
    batch_savings batching;
    std::vector<std::vector<component_requirement>> tools;
    std::vector<std::vector<quality_requirement_definition>> qualities;
    recipe_requirement_sets requirements;
    std::vector<recipe_proficiency_data> proficiencies;
};

using blueprint_tokens = std::vector<std::pair<std::string, int>>;

struct recipe_blueprint_needs_data {
    int time = 0;
    std::map<std::string, int> skills;
    std::vector<std::vector<component_requirement>> components;
    std::vector<std::vector<component_requirement>> tools;
    std::vector<std::vector<quality_requirement_definition>> qualities;
};

struct recipe_blueprint_data {
    std::string update;
    authored_text name;
    std::vector<std::string> resources;
    blueprint_tokens provides;
    blueprint_tokens requires_tokens;
    blueprint_tokens excludes;
    std::map<std::string, std::map<std::string, authored_text>> parameter_labels;
    bool check_needs = true;
    std::optional<recipe_blueprint_needs_data> needs;
};

struct recipe_definition_data {
    std::string id;
    bool nested_category = false;
    std::optional<practice_recipe_data> practice;
    character_resource_costs character_resources;
    bool uncraft = false;
    bool obsolete = false;
    std::string result;
    authored_text name;
    authored_text description;
    std::string category = "CC_OTHER";
    std::string subcategory = "CSC_OTHER_OTHER";
    std::set<std::string> flags;
    double activity_level = NO_EXERCISE;
    std::map<std::string, bool> nested_recipes;
    std::string skill;
    std::int64_t difficulty = 0;
    std::int64_t time_moves = 100;
    bool autolearn = true;
    bool never_learn = false;
    bool reversible = false;
    std::optional<recipe_blueprint_data> blueprint;
    std::string variant;
    std::string container;
    std::string container_variant;
    bool contained = false;
    bool sealed = true;
    batch_savings batching;
    std::set<std::string> removed_result_flags;
    std::map<std::string, int> byproducts;
    std::string byproduct_group;
    std::map<std::string, int> autolearn_skills;
    std::optional<std::int64_t> result_charges;
    std::int64_t result_multiplier = 1;
    std::vector<std::vector<quality_requirement_definition>> qualities;
    std::vector<std::vector<component_requirement>> components;
    std::vector<std::vector<component_requirement>> tools;
    std::map<std::string, std::int64_t> required_skills;
    std::map<scaling_stat, int> required_stats;
    recipe_requirement_sets external_requirements;
    std::vector<recipe_step_definition_data> steps;
    std::int64_t disassembly_moves = 0;
    std::map<std::string, std::int64_t> disassembly_learning;
    int morale_bonus = 0;
    time_duration morale_duration;
    std::vector<recipe_proficiency_data> proficiencies;
    struct book_data {
        int level = -1;
        authored_text name;
        bool hidden = false;
    };
    std::map<std::string, book_data> books;
    std::string result_handler;
    bool scripted_output = false;
    bool registered = false;

    void add_required_skill( const std::string &skill_name, std::int64_t level ) {
        if( skill_name.empty() || level < 0 || level > MAX_SKILL ) {
            throw std::runtime_error( "recipe skill requires a non-empty id and non-negative level" );
        }
        required_skills[skill_name] = level;
    }
};


requirement_id recipe_root_requirement_id( const recipe_id &id, std::size_t step_index );

struct plant_lifecycle_definition_data {
    std::string id;
    std::string target = "seed";
    std::map<std::string, std::string> handlers;
    bool registered = false;
};

struct requirement_definition_data {
    std::string id;
    authored_text name;
    std::vector<std::vector<component_requirement>> components;
    std::vector<std::vector<component_requirement>> tools;
    std::vector<std::vector<quality_requirement_definition>> qualities;
    std::shared_ptr<const requirement_definition_data> alternatives;
    bool merge = false;
    bool registered = false;
};

struct recipe_group_terrain_data {
    std::string overmap_terrain;
    std::string match_type = "TYPE";
    std::map<std::string, std::set<std::string>> parameters;
};

struct recipe_group_recipe_data {
    std::string id;
    authored_text description;
    std::vector<recipe_group_terrain_data> terrains;
};


requirement_data native_requirement_groups( const requirement_definition_data &source );
requirement_source_layer native_requirement_layer( const requirement_definition_data &source,
        const std::string &owner );

struct recipe_group_definition_data {
    std::string id;
    std::string building_type = "NONE";
    std::vector<recipe_group_recipe_data> recipes;
    bool registered = false;
};

struct scent_type_definition_data {
    std::string id;
    std::set<std::string> receptive_species;
    bool registered = false;
};

struct butchery_requirement_definition_data {
    std::string id;
    struct requirement_entry {
        double speed = 0.0;
        std::string size;
        std::string butcher;
        std::string requirement;
    };
    std::vector<requirement_entry> entries;
    bool registered = false;
};

struct item_action_definition_data {
    std::string id;
    authored_text name;
    bool registered = false;
};

struct item_group_reference {
    std::string id;
    bool group;
};

struct item_group_entry_definition_data {
    std::string id;
    bool group = false;
    std::int64_t probability = 100;
    std::string variant;
    bool variant_specified = false;
    bool count_specified = false;
    std::int64_t count_min = 1;
    std::int64_t count_max = 1;
    bool charges_specified = false;
    std::int64_t charges_min = -1;
    std::int64_t charges_max = -1;
    std::optional<item_group_reference> container = std::nullopt;
    std::optional<item_group_reference> ammo = std::nullopt;
    std::optional<std::string> wrapper = std::nullopt;
    std::optional<std::string> wrapper_variant = std::nullopt;
    std::optional<bool> sealed = std::nullopt;
    std::optional<bool> active = std::nullopt;
    holiday event = holiday::none;
    std::optional<Item_spawn_data::relic_generator> artifact = std::nullopt;
    std::vector<std::string> components = {};
    std::vector<std::string> flags = {};
    std::optional<std::map<std::string, diag_value>> variables = std::nullopt;
    std::optional<Item_group::Type> subgroup = std::nullopt;
    std::vector<item_group_entry_definition_data> children = {};
    std::optional<std::pair<int, int>> damage = std::nullopt;
    std::optional<std::pair<int, int>> dirt = std::nullopt;
    std::vector<item_group_reference> contents = {};
};

struct item_group_definition_data {
    std::string id;
    std::string kind = "distribution";
    std::int64_t with_ammo = 0;
    std::int64_t with_magazine = 0;
    std::optional<std::string> container;
    std::optional<std::string> container_variant;
    Item_spawn_data::overflow_behaviour overflow = Item_spawn_data::overflow_behaviour::none;
    bool sealed = true;
    std::vector<item_group_entry_definition_data> entries;
    bool registered = false;
};

struct ammo_field_definition_data {
    std::string field;
    std::int64_t intensity_min = 1;
    std::int64_t intensity_max = 1;
    std::int64_t radius = 1;
    std::int64_t height = 0;
    std::int64_t chance = 100;
    std::int64_t footprint = 0;
    bool passable_only = false;
};

struct ammo_character_effect_definition_data {
    std::string effect;
    std::int64_t duration_turns = 1;
    std::int64_t intensity_min = 1;
    std::int64_t intensity_max = 1;
    std::int64_t chance = 100;
    std::int64_t radius = 1;
    std::int64_t hits_min = 1;
    std::int64_t hits_max = 1;
    bool touch_skin = false;
    bool all_body_parts = false;
};

struct ammo_spell_definition_data {
    std::string spell;
    std::int64_t level = 0;
    bool self = false;
};

struct ammo_effect_definition_data {
    std::string id;
    std::int64_t trigger_chance = 100;
    std::vector<ammo_field_definition_data> field_bursts;
    std::vector<ammo_field_definition_data> trails;
    std::vector<ammo_character_effect_definition_data> on_hit_effects;
    std::vector<ammo_character_effect_definition_data> area_effects;
    bool has_explosion = false;
    double explosion_power = 0.0;
    double explosion_distance_factor = 0.8;
    std::int64_t explosion_max_noise = 90000000;
    bool explosion_fire = false;
    std::string explosion_light;
    bool has_shrapnel = false;
    std::int64_t casing_mass = 0;
    double fragment_mass = 0.005;
    std::int64_t fragment_recovery = 0;
    std::string fragment_drop = "null";
    bool flashbang = false;
    bool emp = false;
    bool foamcrete = false;
    bool cast_spells_on_miss = false;
    std::vector<ammo_spell_definition_data> spells;
    std::string impact_handler;
    bool registered = false;
};

struct tool_quality_definition_data {
    std::string id;
    authored_text name;
    std::vector<std::pair<std::int64_t, std::string>> usages;
    bool registered = false;
};

struct skill_display_definition_data {
    std::string id;
    authored_text label;
    bool registered = false;
};

struct skill_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    std::string display_category = "none";
    std::int64_t sort_rank = 1000000;
    std::set<std::string> tags;
    std::map<std::string, std::int64_t> companion_practice;
    std::map<std::int64_t, authored_text> theory_descriptions;
    std::map<std::int64_t, authored_text> practice_descriptions;
    std::set<std::string> requires_all_traits;
    std::set<std::string> requires_any_traits;
    std::int64_t attack_min_time = 50;
    std::int64_t attack_base_time = 220;
    std::int64_t attack_reduction_per_level = 25;
    std::int64_t companion_combat_rank_factor = 0;
    std::int64_t companion_survival_rank_factor = 0;
    std::int64_t companion_industry_rank_factor = 0;
    bool teachable = true;
    bool obsolete = false;
    bool consumes_focus = true;
    bool registered = false;
};

struct vitamin_definition_data {
    std::string id;
    authored_text name;
    std::string type = "vitamin";
    std::string deficiency;
    std::string excess;
    std::int64_t minimum = 0;
    std::int64_t maximum = 0;
    std::int64_t rate_turns = 1;
    std::optional<std::int64_t> weight_micrograms;
    std::vector<std::pair<std::int64_t, std::int64_t>> disease;
    std::vector<std::pair<std::int64_t, std::int64_t>> disease_excess;
    std::vector<std::pair<std::string, std::int64_t>> decays_into;
    std::set<std::string> flags;
    bool registered = false;
};

struct json_flag_definition_data {
    std::string id;
    authored_text info;
    authored_text restriction;
    authored_text name;
    authored_text item_prefix;
    authored_text item_suffix;
    std::string requires_flag;
    std::set<std::string> conflicts;
    std::int64_t taste_modifier = 0;
    bool inherit = true;
    bool craft_inherit = false;
    bool registered = false;
};

struct math_function_definition_data {
    std::string id;
    std::int64_t num_args = 0;
    std::string expression;
    bool registered = false;
};

struct material_burn_definition {
    bool immune = false;
    std::int64_t volume_ml_per_turn = 0;
    double fuel = 0.0;
    double smoke = 0.0;
    double burn = 0.0;
};

struct material_definition_data {
    std::string id;
    std::string copy_from;
    authored_text name;
    std::string salvaged_into;
    std::vector<std::string> repaired_with;
    authored_text repaired_with_name;
    authored_text bash_damage_verb;
    authored_text cut_damage_verb;
    std::vector<authored_text> damage_adjectives = {
        { "lightly damaged", std::nullopt }, { "damaged", std::nullopt },
        { "very damaged", std::nullopt }, { "thoroughly damaged", std::nullopt }
    };
    std::map<std::string, double> resistances;
    std::map<std::string, double> vitamins;
    std::vector<material_burn_definition> burn_data;
    std::vector<std::pair<std::string, double>> burn_products;
    std::optional<std::int64_t> chip_resistance;
    std::optional<std::int64_t> breathability;
    std::optional<std::int64_t> repair_difficulty;
    std::optional<std::int64_t> wind_resistance;
    std::optional<double> density;
    std::optional<double> sheet_thickness;
    std::optional<double> specific_heat_liquid;
    std::optional<double> specific_heat_solid;
    std::optional<double> latent_heat;
    std::optional<double> freezing_point;
    std::optional<bool> rotting;
    std::optional<bool> soft;
    std::optional<bool> uncomfortable;
    std::optional<bool> conductive;
    bool has_fuel = false;
    std::int64_t fuel_energy_kilojoules = 0;
    std::string fuel_pump_terrain = "t_null";
    bool perpetual_fuel = false;
    std::int64_t explosion_chance_hot = 0;
    std::int64_t explosion_chance_cold = 0;
    double explosion_factor = 0.0;
    bool fiery_explosion = false;
    double fuel_size_factor = 0.0;
    bool registered = false;
};

struct damage_type_definition_data {
    std::string id;
    authored_text name;
    std::string skill;
    std::string magic_color = "black";
    std::string derived_from;
    std::string on_hit_handler;
    std::string on_damage_handler;
    double derived_factor = 0.0;
    double bash_conversion_factor = 0.1;
    double melee_crit_dmg_mult = 0.0;
    double melee_crit_dmg_mult_per_skill = 0.0;
    double melee_crit_armor_mult = 1.0;
    double melee_crit_armor_penetration = 0.0;
    std::set<std::string> character_immune_flags;
    std::set<std::string> monster_immune_flags;
    bool melee_only = false;
    bool physical = false;
    bool monster_difficulty = false;
    bool no_resist = false;
    bool edged = false;
    bool environmental = false;
    bool material_required = false;
    bool registered = false;
};

struct ammunition_type_definition_data {
    std::string id;
    authored_text name;
    std::string default_item;
    bool registered = false;
};

struct item_category_priority_definition {
    std::string zone;
    bool filthy = false;
    std::set<std::string> flags;
};

struct item_category_definition_data {
    std::string id;
    authored_text header;
    authored_text noun;
    std::int64_t sort_rank = 0;
    double spawn_rate = 1.0;
    std::string zone;
    std::vector<item_category_priority_definition> priority_zones;
    bool registered = false;
};

struct crafting_category_definition_data {
    std::string id;
    std::vector<std::string> subcategories;
    bool hidden = false;
    bool practice = false;
    bool building = false;
    bool wildcard = false;
    bool registered = false;
};

struct proficiency_category_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    bool registered = false;
};

struct proficiency_bonus_definition {
    std::string category;
    std::string attribute;
    double value = 0.0;
};

struct proficiency_definition_data {
    std::string id;
    authored_text name;
    authored_text description;
    std::string category;
    std::int64_t time_to_learn_turns = 35996400;
    std::set<std::string> required;
    std::vector<proficiency_bonus_definition> bonuses;
    double time_multiplier = 2.0;
    double skill_penalty = 1.0;
    double weakpoint_bonus = 0.0;
    double weakpoint_penalty = 0.0;
    bool can_learn = false;
    bool ignore_focus = false;
    bool teachable = true;
    bool registered = false;
};

struct weapon_category_definition_data {
    std::string id;
    authored_text name;
    std::vector<std::string> proficiencies;
    bool registered = false;
};


struct item_migration_definition_data {
    std::vector<itype_id> from;
    migration specification;
    bool registered = false;
};


std::vector<component_requirement> read_recipe_component_alternatives( const sol::table &choices );
std::vector<component_requirement> read_recipe_tool_alternatives( const sol::table &choices );
batch_savings::linear recipe_batch_setup( std::int64_t moves,
        const sol::optional<sol::table> &options );
batch_savings::logistic recipe_batch_discount( double max_percent, std::int64_t at_batch );
requirement_data make_recipe_requirements(
    const std::vector<std::vector<component_requirement>> &components,
    const std::vector<std::vector<component_requirement>> &tools,
    const std::vector<std::vector<quality_requirement_definition>> &qualities );
blueprint_tokens read_blueprint_tokens( const sol::table &options, const char *field );
recipe_blueprint_needs_data read_blueprint_needs( const sol::table &options );
practice_recipe_data read_practice_recipe( const sol::table &options );

struct item_registration {
    definition_operation operation = definition_operation::add;
    std::shared_ptr<item_definition_data> definition;
};

struct recipe_registration {
    definition_operation operation = definition_operation::add;
    std::shared_ptr<recipe_definition_data> definition;
    bool shadowed_by_later_source = false;
};

template<typename Definition>
struct catalog_registration {
    definition_operation operation = definition_operation::add;
    std::shared_ptr<Definition> definition;
};

using plant_lifecycle_registration = catalog_registration<plant_lifecycle_definition_data>;
using tool_quality_registration = catalog_registration<tool_quality_definition_data>;
using skill_display_registration = catalog_registration<skill_display_definition_data>;
using skill_registration = catalog_registration<skill_definition_data>;
using vitamin_registration = catalog_registration<vitamin_definition_data>;
using json_flag_registration = catalog_registration<json_flag_definition_data>;
using math_function_registration = catalog_registration<math_function_definition_data>;
using material_registration = catalog_registration<material_definition_data>;
using damage_type_registration = catalog_registration<damage_type_definition_data>;
using ammunition_type_registration = catalog_registration<ammunition_type_definition_data>;
using item_category_registration = catalog_registration<item_category_definition_data>;
using crafting_category_registration = catalog_registration<crafting_category_definition_data>;
using proficiency_category_registration =
    catalog_registration<proficiency_category_definition_data>;
using proficiency_registration = catalog_registration<proficiency_definition_data>;
using weapon_category_registration = catalog_registration<weapon_category_definition_data>;
using requirement_registration = catalog_registration<requirement_definition_data>;
using recipe_group_registration = catalog_registration<recipe_group_definition_data>;
using scent_type_registration = catalog_registration<scent_type_definition_data>;
using butchery_requirement_registration =
    catalog_registration<butchery_requirement_definition_data>;
using item_action_registration = catalog_registration<item_action_definition_data>;
using item_group_registration = catalog_registration<item_group_definition_data>;
using ammo_effect_registration = catalog_registration<ammo_effect_definition_data>;


class lua_platform_iuse_actor : public iuse_actor
{
    public:
        lua_platform_iuse_actor( std::string mod_id, std::string handler_id,
                                 authored_text label, std::optional<authored_text> description ) :
            iuse_actor( "lua_platform" ), mod_id_( std::move( mod_id ) ),
            handler_id_( std::move( handler_id ) ), label_( std::move( label ) ),
            description_( std::move( description ) ) {}

        void load( const JsonObject &, const std::string & ) override {}

        std::optional<int> use( Character *character, item &used_item, map *here,
                                const tripoint_bub_ms &position ) const override {
            return invoke_use_handler( mod_id_, handler_id_, character, used_item,
                                       here, position );
        }

        bool is_valid() const override {
            return true;
        }

        bool supports_owned_activation() const override {
            return true;
        }

        std::unique_ptr<iuse_actor> clone() const override {
            return std::make_unique<lua_platform_iuse_actor>( *this );
        }

        std::string get_name() const override {
            return label_.native().translated();
        }

        void info( const item &, std::vector<iteminfo> &dump ) const override {
            if( description_ ) {
                dump.emplace_back( "DESCRIPTION", description_->native().translated() );
            }
        }

    private:
        std::string mod_id_;
        std::string handler_id_;
        authored_text label_;
        std::optional<authored_text> description_;
};

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_TYPES_CATALOGS_H
