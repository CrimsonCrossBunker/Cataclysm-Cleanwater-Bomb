#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_TYPES_ITEMS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_TYPES_ITEMS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/character/character_id.h"
#include "domains/combat/damage.h"
#include "domains/combat/explosion.h"
#include "domains/map/fire.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/magic.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/creatures/monster_uid.h"
#include "domains/items/pocket_type.h"
#include "domains/character/stomach.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_uid.h"

#include <algorithm>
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

#include "domains/items/ammo.h"
#include "domains/items/ammo_effect.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/combat/bonuses.h"
#include "domains/crafting/build_reqs.h"
#include "domains/crafting/butchery.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/recipe_categories.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "item.h"
#include "domains/items/item_action.h"
#include "domains/items/item_category.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_group.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "scripting/lua_platform/lua_platform_content_items.h"
#include "scripting/lua_platform/lua_platform_content_text.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_values.h"
#include "domains/character/martialarts.h"
#include "domains/items/material.h"
#include "domains/systems/math_parser_diag.h"
#include "domains/systems/math_parser_jmath.h"
#include "domains/systems/mod_tracker.h"
#include "domains/systems/options.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/creatures/scent_map.h"
#include "scripting/lua_platform/content_common.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"


namespace cata::lua_platform::items_detail
{

using content_detail::catalog_registration;
using content_detail::definition_operation;
using content_detail::handle_lifecycle;
using content_detail::operation_name;
using content_detail::owner_token;
using content_detail::require_building_handle;
using content_detail::require_dense_array;
using content_detail::require_readable_handle;
using detail::authored_text;
using detail::localized_text;
using detail::read_singular_text;

template<typename Registration>
bool defines_registration( const std::vector<Registration> &entries, const std::string_view id )
{
    return content_detail::registration_id_exists( entries, id );
}

inline void hash_part( std::uint64_t &state, const std::string_view value )
{
    content_detail::hash_part( state, value );
}

inline void hash_part( std::uint64_t &state, const authored_text &text )
{
    content_detail::hash_authored_text( state, text, false );
}

inline authored_text read_text_option( const sol::table &options, const char *key,
                                       const authored_text &fallback, const std::string &field )
{
    return detail::read_singular_text_or( options.get<sol::object>( key ), fallback, field );
}

const void *lua_object_metatable_key( const sol::object &value );

struct material_part {
    std::string id;
    std::int64_t portions = 1;
};

struct quality_level {
    std::string id;
    std::int64_t level = 1;
    float speed = 1.0f;
};


quality_level read_item_quality( const std::string &id, std::int64_t level,
                                 double speed );

struct item_numeric_adjustment {
    std::optional<double> factor;
    std::int64_t offset = 0;
};

struct item_measurement_changes {
    std::optional<item_numeric_adjustment> mass;
    std::optional<item_numeric_adjustment> volume;
    std::optional<item_numeric_adjustment> length;
    std::optional<item_numeric_adjustment> price;
    std::optional<item_numeric_adjustment> postapoc_price;
    std::optional<item_numeric_adjustment> accuracy;

    static constexpr std::pair<const char *, std::optional<item_numeric_adjustment>
    item_measurement_changes::*> fields[] = {
        { "mass_milligrams", &item_measurement_changes::mass },
        { "volume_ml", &item_measurement_changes::volume },
        { "longest_side_mm", &item_measurement_changes::length },
        { "price_cents", &item_measurement_changes::price },
        { "price_postapoc_cents", &item_measurement_changes::postapoc_price },
        { "melee_to_hit", &item_measurement_changes::accuracy }
    };
};

template<typename T>
T apply_item_adjustment( T current, const item_numeric_adjustment &adjustment )
{
    constexpr auto minimum = std::numeric_limits<T>::min();
    constexpr auto maximum = std::numeric_limits<T>::max();
    if( adjustment.factor ) {
        const double result = std::trunc( current * *adjustment.factor );
        if( result < static_cast<double>( minimum ) ||
            result >= -static_cast<double>( minimum ) ) {
            throw std::runtime_error( "scaled item measurement exceeds its native range" );
        }
        return static_cast<T>( result );
    }
    const std::int64_t offset = adjustment.offset;
    if( ( offset > 0 && current > maximum - offset ) ||
        ( offset < 0 && current < minimum - offset ) ) {
        throw std::runtime_error( "item measurement offset exceeds its native range" );
    }
    return static_cast<T>( current + offset );
}

template<typename V, typename U>
void apply_item_adjustment( units::quantity<V, U> &current,
                            const std::optional<item_numeric_adjustment> &adjustment )
{
    if( adjustment ) {
        current = units::quantity<V, U>( apply_item_adjustment( current.value(), *adjustment ), U{} );
    }
}


int item_option_int( std::int64_t value, const char *field );
float item_option_float( const sol::table &options, const char *field, double fallback );
std::optional<int> read_nonnegative_item_int( const sol::table &options, const char *field );
damage_instance read_item_damage( const sol::table &entries );
throw_correction_data read_throw_correction( const sol::table &options );
item_transformation read_item_transformation( const sol::table &options );

struct item_transform_action {
    item_transformation result;
    authored_text message;
    authored_text menu_text;
    authored_text not_ready;
    std::optional<authored_text> damage_failure_message;
    std::optional<authored_text> need_charges_message;
    std::optional<authored_text> need_fire_message;
    std::optional<int> minimum_age;
    std::optional<int> ammo_scale;
    int moves = 0;
    int chance = 100;
    int sound_volume = 0;
    int need_charges = 0;
    int need_fire = 0;
    bool set_timer = false;
    bool need_empty = false;
    bool need_wielding = false;
    bool need_worn = false;
};


item_transform_action read_item_transform_action( const sol::table &options );
std::unique_ptr<iuse_transform> make_item_transform_actor( const item_transform_action &action );

struct item_definition_data {
    struct monster_deployment_data {
        place_monster_iuse actor;
        authored_text friendly_message;
        authored_text hostile_message;
    };
    struct trap_placement_data {
        place_trap_actor actor;
        authored_text message;
        authored_text bury_question;
        authored_text buried_message;
    };
    struct cable_link_data {
        link_up_actor actor;
        authored_text menu_text;
        std::optional<int> ammo_scale;
    };
    struct tick_sound_data {
        sound_iuse actor;
        authored_text message;
    };
    struct tick_music_data {
        musical_instrument_actor actor;
        std::vector<authored_text> player_text;
        std::vector<authored_text> npc_text;
    };
    struct tool_data {
        std::optional<std::set<std::string>> ammo_types;
        std::optional<int> charges_per_use;
        std::optional<int> max_charges;
        std::optional<int> initial_charges;
        std::optional<int> charge_factor;
        std::optional<int> turns_per_charge;
        std::optional<units::power> power_draw;
        std::optional<itype_id> subtype;
        std::optional<authored_text> revert_message;

        struct charge_setting {
            const char *name;
            std::optional<int> tool_data::*authored;
            int islot_tool::*native;
        };
        static constexpr charge_setting charge_settings[] = {
            { "charges_per_use", &tool_data::charges_per_use, &islot_tool::charges_per_use },
            { "max_charges", &tool_data::max_charges, &islot_tool::max_charges },
            { "initial_charges", &tool_data::initial_charges, &islot_tool::def_charges },
            { "charge_factor", &tool_data::charge_factor, &islot_tool::charge_factor },
            { "turns_per_charge", &tool_data::turns_per_charge, &islot_tool::turns_per_charge },
        };
    };
    struct authored_pocket {
        pocket_data native;
        authored_text description;
    };
    struct use_message_data {
        authored_text message;
        authored_text name;
    };
    struct armor_data {
        std::optional<std::int64_t> warmth;
        std::optional<std::int64_t> max_worn;
    };
    struct armor_portion_definition {
        std::set<std::string> covers;
        std::set<std::string> sub_parts;
        std::int64_t encumbrance = 0;
        std::int64_t coverage = 0;
        std::set<std::string> materials;
        double material_thickness = 0.0;
        std::int64_t environmental_protection = 0;
    };
    struct activation_effect_data {
        std::string id;
        std::int64_t duration_turns = 0;
        std::int64_t intensity = 0;
        bool permanent = false;
    };
    struct activation_damage_over_time_data {
        std::string damage_type;
        std::int64_t duration_turns = 0;
        double amount = 0.0;
        std::vector<std::string> bodyparts;
    };
    struct activation_data {
        authored_text message;
        std::int64_t move_cost = 100;
        std::vector<activation_effect_data> effects;
        std::vector<activation_damage_over_time_data> damage_over_time;
    };
    struct ammunition_data {
        std::string type;
        std::optional<std::int64_t> count;
        std::optional<std::int64_t> stack_size;
        std::optional<damage_instance> damage;
        std::optional<int> dispersion;
        std::optional<int> loudness;
        std::optional<int> recovery_chance;
    };
    struct comestible_data {
        std::string type;
        std::int64_t calories = 0;
        std::int64_t fun = 0;
        std::int64_t healthy = 0;
        std::int64_t quench = 0;
        std::int64_t spoils_in_turns = 0;
        double freezing_point_celsius = 0.0;
        std::int64_t charges = 1;
        std::int64_t stack_size = 1;
        std::map<std::string, std::int64_t> vitamins;
    };
    struct book_data {
        std::string skill;
        std::string martial_art;
        std::int64_t required_level = 0;
        std::int64_t maximum_level = 0;
        std::int64_t intelligence = 0;
        std::int64_t read_time_turns = 0;
        std::int64_t fun = 0;
        std::int64_t chapters = 0;
        bool scannable = false;
        bool generic = false;
        std::vector<book_proficiency_bonus> proficiencies;
    };
    struct item_variant {
        std::string id;
        authored_text name;
        authored_text description;
        std::optional<std::string> symbol;
        std::optional<std::string> color;
        std::string ascii_picture;
        std::int64_t weight = 1;
        bool append = false;
        bool expand_snippets = false;
    };
    struct name_rule {
        condition_type kind;
        std::string key;
        std::string value;
        authored_text name;
    };
    struct map_reveal {
        std::int64_t radius = 0;
        std::string atlas_jurisdiction;
        std::vector<std::pair<std::string, ot_match_type>> terrains;
        authored_text message;
    };
    std::string id;
    std::string copy_from;
    bool is_abstract = false;
    std::string name;
    std::string description;
    std::optional<localized_text> translated_name;
    std::optional<localized_text> translated_description;
    std::string symbol = "?";
    std::int64_t mass_grams = 0;
    std::optional<std::int64_t> mass_milligrams;
    std::int64_t volume_ml = 0;
    std::optional<units::length> longest_side;
    std::int64_t price_cents = 0;
    std::int64_t price_postapoc_cents = 0;
    std::string color = "white";
    std::optional<color_grading_mask> color_grading;
    std::string category;
    std::string looks_like;
    std::optional<std::string> default_container;
    std::optional<std::string> ascii_picture;
    std::optional<std::string> snippet_category;
    std::optional<itype_variant_kind> variant_kind;
    std::optional<std::vector<item_variant>> variants;
    std::optional<std::vector<name_rule>> conditional_names;
    std::optional<std::int64_t> melee_to_hit;
    std::optional<std::int64_t> electronic_size_kb;
    std::optional<bool> stackable;
    std::optional<std::int64_t> stack_size;
    std::optional<std::int64_t> light;
    std::optional<std::int64_t> max_worn;
    std::optional<double> insulation;
    std::optional<bool> expand_snippets;
    std::optional<item_display_type> display_type;
    std::optional<phase_id> phase;
    std::optional<int> fall_damage_reduction;
    std::optional<itype_id> repair_like;
    std::optional<mtype_id> source_monster;
    std::optional<std::vector<std::string>> techniques;
    std::optional<std::vector<std::string>> weapon_categories;
    std::optional<std::vector<std::string>> field_emissions;
    std::optional<std::vector<std::string>> repair_materials;
    std::optional<std::vector<std::string>> removed_techniques;
    std::optional<std::vector<std::string>> removed_qualities;
    bool has_name = false;
    bool has_description = false;
    bool has_symbol = false;
    bool has_mass = false;
    bool has_volume = false;
    bool has_price = false;
    bool has_price_postapoc = false;
    bool has_color = false;
    bool has_category = false;
    bool has_looks_like = false;
    std::vector<material_part> materials;
    std::vector<std::pair<material_id, material_id>> material_replacements;
    item_measurement_changes measurements;
    std::vector<std::pair<fault_id, int>> faults;
    std::vector<std::tuple<int, int, float, std::string>> fault_groups;
    std::optional<mounted_charge_profile> mounted_charge;
    bool clear_mounted_charge = false;
    std::vector<quality_level> qualities;
    std::optional<std::vector<quality_level>> charged_qualities;
    std::vector<std::pair<quality_id, int>> quality_adjustments;
    bool replace_qualities = false;
    std::set<std::string> flags;
    bool clear_flags = false;
    std::map<std::string, double> melee_damage;
    bool clear_melee_damage = false;
    std::optional<damage_instance> throwing_damage;
    std::optional<int> throwing_recovery_chance;
    std::optional<throw_correction_data> throw_correction;
    bool replace_throw_correction = false;
    std::optional<std::map<skill_id, int>> minimum_skills;
    std::optional<item_melee_damage> melee_bonuses;
    std::optional<item_melee_damage> melee_factors;
    std::map<std::string, std::int64_t> magazine_ammo;
    std::int64_t magazine_capacity = 0;
    bool has_magazine_capacity = false;
    bool clear_use_actions = false;
    bool clear_tick_actions = false;
    std::set<std::string> native_tick_actions;
    std::optional<item_transform_action> tick_transform;
    std::optional<tick_sound_data> tick_sound;
    std::optional<tick_music_data> tick_music;
    std::variant<std::monostate, std::string, cast_spell_actor> expiry_action;
    bool play_instrument = false;
    bool has_tool = false;
    bool has_armor = false;
    std::optional<tool_data> tool;
    std::vector<authored_pocket> pockets;
    bool replace_pockets = false;
    std::optional<armor_data> armor;
    std::vector<armor_portion_definition> armor_portions;
    std::map<std::string, std::int64_t> ammo_pocket;
    std::vector<std::string> passive_enchantments;
    std::string deploy_furniture;
    std::string deploy_appliance;
    std::optional<map_reveal> reveal_map;
    std::set<std::string> native_use_actions;
    std::optional<cable_link_data> cable_link;
    std::optional<monster_deployment_data> monster_deployment;
    std::optional<trap_placement_data> trap_placement;
    std::optional<firestarter_actor> fire_starting;
    std::string capture_size;
    bool capture_on_use = false;
    std::optional<use_message_data> use_message;
    std::optional<heal_actor> healing;
    std::optional<cast_spell_actor> spell_use;
    itype_id assembled_belt;
    std::optional<item_transform_action> transform_use;
    std::optional<item_transform_action> delayed_transform_use;
    std::optional<item_transformation> transform_result;
    std::optional<time_duration> countdown_interval;
    std::optional<activation_data> activation;
    std::vector<std::string> learned_spells;
    bool martial_arts_manual = false;
    std::string use_handler;
    std::string use_action_id;
    std::optional<int> use_ammo_scale;
    std::string tick_handler;
    authored_text use_label;
    std::optional<authored_text> use_description;
    std::string consume_handler;
    std::optional<ammunition_data> ammunition;
    std::optional<comestible_data> comestible;
    std::optional<book_data> book;
    bool registered = false;
};


std::optional<creature_size> platform_creature_size( std::string value );
std::optional<butcher_type> platform_butcher_type( std::string value );

void hash_item_damage( std::uint64_t &state, const damage_instance &damage );
void hash_throw_correction( std::uint64_t &state, const throw_correction_data &correction );
void hash_item_transformation( std::uint64_t &state, const item_transformation &result );
void hash_item_transform_action( std::uint64_t &state, const item_transform_action &action );
void hash_item_spell_action( std::uint64_t &state, const cast_spell_actor &spell );

} // namespace cata::lua_platform::items_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_ITEMS_TYPES_ITEMS_H
