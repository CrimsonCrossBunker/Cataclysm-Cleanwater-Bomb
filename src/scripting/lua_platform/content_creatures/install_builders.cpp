#include "scripting/lua_platform/lua_platform_content_creatures.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/impl.h"
#include "scripting/lua_platform/content_creatures/handles_effects.h"
#include "scripting/lua_platform/content_creatures/handles_combat_wounds.h"
#include "scripting/lua_platform/content_creatures/handles_body.h"
#include "scripting/lua_platform/content_creatures/handles_c.h"
#include "scripting/lua_platform/content_creatures/handles_d.h"

namespace cata::lua_platform
{
namespace
{

void require_building_transaction( const std::shared_ptr<owner_token> &token )
{
    if( token->lifecycle != handle_lifecycle::building ) {
        throw std::runtime_error( "content transaction is no longer building" );
    }
}

template<typename Visitor>
void for_each_string_option( const std::shared_ptr<owner_token> &token,
                             const sol::table &options, const char *key, const char *label,
                             const Visitor &visitor )
{
    const sol::optional<sol::table> values =
        options.get<sol::optional<sol::table>>( key );
    if( !values ) {
        return;
    }
    const std::size_t count = require_dense_array( *values, label, 0, 4096 );
    for( std::size_t index = 1; index <= count; ++index ) {
        const sol::object value = values->raw_get<sol::object>( index );
        if( !value.is<std::string>() ) {
            throw std::runtime_error( std::string( label ) + " must contain strings" );
        }
        visitor( value.as<std::string>() );
    }
    require_building_transaction( token );
}

template<typename Visitor>
void for_each_table_option( const std::shared_ptr<owner_token> &token,
                            const sol::table &options, const char *key, const char *label,
                            const Visitor &visitor )
{
    const sol::optional<sol::table> values =
        options.get<sol::optional<sol::table>>( key );
    if( !values ) {
        return;
    }
    const std::size_t count = require_dense_array( *values, label, 0, 4096 );
    for( std::size_t index = 1; index <= count; ++index ) {
        visitor( values->raw_get<sol::object>( index ) );
    }
    require_building_transaction( token );
}

effect_type_definition_handle build_effect_type( const sol::table &options,
        const std::shared_ptr<owner_token> &token )
{
    auto definition = std::make_shared<effect_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->speed_name = read_text_option( options, "speed_name", {}, "effect speed name" );
    if( authored_text value = read_text_option( options, "name", {}, "effect name" );
        options.get<sol::object>( "name" ).get_type() != sol::type::nil ) {
        definition->names.push_back( std::move( value ) );
    }
    if( authored_text value = read_text_option( options, "description", {},
                              "effect description" );
        options.get<sol::object>( "description" ).get_type() != sol::type::nil ) {
        definition->descriptions.push_back( std::move( value ) );
    }
    definition->remove_message = read_text_option( options, "remove_message", {},
                                 "effect remove message" );
    definition->apply_message = read_text_option( options, "apply_message", {},
                                "effect apply message" );
    definition->death_message = read_text_option( options, "death_message", {},
                                "effect death message" );
    definition->rating = options.get_or( "rating", std::string( "neutral" ) );
    definition->death_event = options.get_or( "death_event", std::string() );
    definition->harmful_cough = options.get_or( "harmful_cough", false );
    definition->apply_memorial_log = options.get_or( "apply_memorial_log", std::string() );
    definition->remove_memorial_log = options.get_or( "remove_memorial_log", std::string() );
    definition->blood_analysis_description = read_text_option( options,
            "blood_analysis_description", {}, "effect blood analysis description" );
    definition->maximum_intensity = options.get_or<std::int64_t>(
                                        "maximum_intensity", 1 );
    definition->maximum_effective_intensity = options.get_or<std::int64_t>(
                "maximum_effective_intensity", 0 );
    definition->maximum_duration_turns = options.get_or<std::int64_t>(
            "maximum_duration_turns", 31536000 );
    definition->intensity_duration_turns = options.get_or<std::int64_t>(
            "intensity_duration_turns", 0 );
    definition->duration_add_percent = options.get_or<std::int64_t>(
                                           "duration_add_percent", 100 );
    definition->intensity_add_value = options.get_or<std::int64_t>(
                                          "intensity_add_value", 0 );
    definition->intensity_decay_step = options.get_or<std::int64_t>(
                                           "intensity_decay_step", -1 );
    definition->intensity_decay_tick = options.get_or<std::int64_t>(
                                           "intensity_decay_tick", 0 );
    definition->intensity_decay_removes = options.get_or(
            "intensity_decay_removes", false );
    definition->main_parts_only = options.get_or( "main_parts_only", false );
    definition->pain_sizing = options.get_or( "pain_sizing", false );
    definition->hurt_sizing = options.get_or( "hurt_sizing", false );
    definition->painkiller_addiction_reduces = options.get_or( "painkiller_addiction_reduces", false );
    definition->show_in_info = options.get_or( "show_in_info", false );
    definition->show_intensity = options.get_or( "show_intensity", true );
    definition->part_descriptions = options.get_or( "part_descriptions", false );
    return effect_type_definition_handle{ std::move( definition ), token };
}

field_type_definition_handle build_field_type( const sol::table &options,
        const std::shared_ptr<owner_token> &token )
{
    auto definition = std::make_shared<field_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->underwater_age_speedup_turns = options.get_or<std::int64_t>(
                "underwater_age_speedup_turns", 0 );
    definition->outdoor_age_speedup_turns = options.get_or<std::int64_t>(
            "outdoor_age_speedup_turns", 0 );
    definition->decay_amount_factor = options.get_or<std::int64_t>(
                                          "decay_amount_factor", 0 );
    definition->percent_spread = options.get_or<std::int64_t>( "percent_spread", 0 );
    definition->gas_absorption_turns = options.get_or<std::int64_t>(
                                           "gas_absorption_turns", 0 );
    definition->priority = options.get_or<std::int64_t>( "priority", 0 );
    definition->half_life_turns = options.get_or<std::int64_t>( "half_life_turns", 0 );
    definition->phase = options.get_or( "phase", std::string( "null" ) );
    definition->description_affix = options.get_or(
                                        "description_affix", std::string( "in" ) );
    definition->wandering_field = options.get_or( "wandering_field", std::string() );
    definition->looks_like = options.get_or( "looks_like", std::string() );
    definition->splattering = options.get_or( "splattering", false );
    definition->has_fire = options.get_or( "has_fire", false );
    definition->has_acid = options.get_or( "has_acid", false );
    definition->has_electricity = options.get_or( "has_electricity", false );
    definition->has_fume = options.get_or( "has_fume", false );
    definition->moppable = options.get_or( "moppable", false );
    definition->accelerated_decay = options.get_or( "accelerated_decay", false );
    definition->display_items = options.get_or( "display_items", true );
    definition->display_field = options.get_or( "display_field", false );
    definition->linear_half_life = options.get_or( "linear_half_life", false );
    definition->indestructible = options.get_or( "indestructible", false );
    definition->mopsafe = options.get_or( "mopsafe", false );
    definition->decrease_intensity_on_contact = options.get_or(
                "decrease_intensity_on_contact", false );
    return field_type_definition_handle{ std::move( definition ), token };
}

sub_body_part_definition_handle build_sub_body_part( const sol::table &options,
        const std::shared_ptr<owner_token> &token )
{
    auto definition = std::make_shared<sub_body_part_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name", {}, "sub-body-part name" );
    definition->plural_name = read_text_option( options, "plural_name", definition->name,
                              "sub-body-part plural name" );
    definition->parent = options.get_or( "parent", std::string() );
    definition->opposite = options.get_or( "opposite", definition->id );
    definition->side = options.get_or( "side", std::string( "both" ) );
    definition->secondary = options.get_or( "secondary", false );
    definition->maximum_coverage = options.get_or<std::int64_t>( "maximum_coverage", 0 );
    definition->similar_body_part = options.get_or(
                                        "similar_body_part", std::string() );
    sub_body_part_definition_handle handle{ std::move( definition ), token };
    const sol::object under = options.raw_get<sol::object>( "locations_under" );
    if( under.valid() && under.get_type() != sol::type::nil ) {
        const sol::table locations = under.as<sol::table>();
        const std::size_t count = require_dense_array( locations, "locations_under", 0,
                                  std::numeric_limits<std::size_t>::max() );
        handle.definition->locations_under.emplace();
        for( std::size_t i = 1; i <= count; ++i ) {
            handle.location_under( locations.raw_get<std::string>( i ) );
        }
    }
    return handle;
}

wound_type_definition_handle build_wound( const sol::table &options,
        const std::shared_ptr<owner_token> &token )
{
    auto definition = std::make_shared<wound_type_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_counted_name_option( options, "name", "plural_name",
    { definition->id, std::nullopt }, definition->id,
    definition->plural_name, "wound name" );
    definition->description = read_text_option( options, "description", {},
                              "wound description" );
    definition->pain_min = options.get_or<std::int64_t>( "pain_min", 0 );
    definition->pain_max = options.get_or<std::int64_t>( "pain_max", 0 );
    definition->healing_min_turns = options.get_or<std::int64_t>(
                                        "healing_min_turns", 1 );
    definition->healing_max_turns = options.get_or<std::int64_t>(
                                        "healing_max_turns", 1 );
    definition->damage_min = options.get_or<std::int64_t>( "damage_min", 0 );
    definition->damage_max = options.get_or<std::int64_t>( "damage_max", 0 );
    definition->weight = options.get_or<std::int64_t>( "weight", 1 );
    definition->per_part_limit = options.get_or<std::int64_t>( "per_part_limit", 0 );
    definition->required_body_part_flag = options.get_or(
            "required_body_part_flag", std::string() );
    definition->forbidden_body_part_flag = options.get_or(
            "forbidden_body_part_flag", std::string() );
    return wound_type_definition_handle{ std::move( definition ), token };
}

body_part_definition_handle build_body_part( const sol::table &options,
        const std::shared_ptr<owner_token> &token )
{
    auto definition = std::make_shared<body_part_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->name = read_text_option( options, "name", {}, "body-part name" );
    definition->plural_name = read_text_option( options, "plural_name", definition->name,
                              "body-part plural name" );
    definition->accusative = read_text_option( options, "accusative", definition->name,
                             "body-part accusative" );
    definition->plural_accusative = read_text_option( options, "plural_accusative",
                                    definition->plural_name, "body-part plural accusative" );
    definition->heading = read_text_option( options, "heading", definition->name,
                                            "body-part heading" );
    definition->plural_heading = read_text_option( options, "plural_heading",
                                 definition->plural_name, "body-part plural heading" );
    definition->encumbrance_text = read_text_option( options, "encumbrance_text",
                                   definition->name, "body-part encumbrance text" );
    definition->hp_bar_text = read_text_option( options, "hp_bar_text", definition->name,
                              "body-part HP bar text" );
    definition->main_part = options.get_or( "main_part", definition->id );
    definition->connected_to = options.get_or(
                                   "connected_to", definition->main_part );
    definition->opposite = options.get_or( "opposite", definition->id );
    definition->side = options.get_or( "side", std::string( "both" ) );
    definition->hit_size = options.get_or( "hit_size", 1.0 );
    definition->hit_difficulty = options.get_or( "hit_difficulty", 1.0 );
    definition->base_health = options.get_or<std::int64_t>( "base_health", 60 );
    definition->drench_capacity = options.get_or<std::int64_t>(
                                      "drench_capacity", 0 );
    definition->limb = options.get_or( "limb", true );
    definition->vital = options.get_or( "vital", false );
    definition->legacy_id = options.get_or( "legacy_id", std::string( "BP_NULL" ) );
    definition->similar_body_part = options.get_or( "similar_body_part", std::string() );
    definition->winded_effect = options.get_or( "winded_effect", std::string() );
    definition->no_power_effect = options.get_or( "no_power_effect", std::string() );
    definition->heal_bonus = options.get_or( "heal_bonus", 0 );
    definition->mend_rate = options.get_or( "mend_rate", 1.0 );
    definition->drench_increment = options.get_or( "drench_increment", 2 );
    definition->drying_rate = options.get_or( "drying_rate", 1.0 );
    definition->wet_morale = options.get_or( "wet_morale", 0 );
    definition->ugliness = options.get_or( "ugliness", 0 );
    definition->ugliness_mandatory = options.get_or( "ugliness_mandatory", 0 );
    definition->environmental_protection = options.get_or( "environmental_protection", 0 );
    definition->fire_warmth_c = options.get_or( "fire_warmth_c", 0.0 );
    definition->minimum_temperature_c = options.get_or( "minimum_temperature_c", 0.0 );
    definition->maximum_temperature_c = options.get_or( "maximum_temperature_c", 0.0 );
    definition->smash_efficiency = options.get_or( "smash_efficiency", 0.5 );
    definition->pain_multiplier = options.get_or( "pain_multiplier", 1.0 );
    definition->hot_morale = options.get_or( "hot_morale", 0.0 );
    definition->cold_morale = options.get_or( "cold_morale", 0.0 );
    definition->feels_discomfort = options.get_or( "feels_discomfort", true );
    definition->squeamish_penalty = options.get_or( "squeamish_penalty", 0 );
    definition->bionic_slots = options.get_or( "bionic_slots", 0 );
    definition->encumbrance_threshold = options.get_or( "encumbrance_threshold", 0 );
    definition->encumbrance_limit = options.get_or( "encumbrance_limit", 100 );
    definition->health_limit = options.get_or( "health_limit", 1 );
    definition->technique_encumbrance_limit = options.get_or( "technique_encumbrance_limit", 50 );
    definition->bmi_encumbrance_threshold = options.get_or( "bmi_encumbrance_threshold", 999 );
    definition->bmi_encumbrance_scalar = options.get_or( "bmi_encumbrance_scalar", 0.0 );
    definition->power_efficiency = options.get_or( "power_efficiency", 0 );
    definition->smash_message = read_text_option( options, "smash_message", {},
                                "body-part smash message" );
    if( const auto scaling = options.get<sol::optional<sol::table>>( "health_scaling" ) ) {
        definition->health_scaling.str_mod = scaling->get_or( "strength", 3.0f );
        definition->health_scaling.dex_mod = scaling->get_or( "dexterity", 0.0f );
        definition->health_scaling.int_mod = scaling->get_or( "intelligence", 0.0f );
        definition->health_scaling.per_mod = scaling->get_or( "perception", 0.0f );
        definition->health_scaling.health_mod = scaling->get_or( "health", 0.0f );
    }
    return body_part_definition_handle{ std::move( definition ), token };
}

monster_definition_handle build_monster( const sol::table &options,
        const std::shared_ptr<owner_token> &token )
{
    auto definition = std::make_shared<monster_definition_data>();
    definition->id = options.get_or( "id", std::string() );
    definition->copy_from = options.get_or( "copy_from", std::string() );
    if( !definition->copy_from.empty() ) {
        for( const auto &option : options ) {
            if( option.first.is<std::string>() ) {
                definition->authored_options.insert( option.first.as<std::string>() );
            }
        }
    }
    definition->name = read_counted_name_option( options, "name", "plural_name",
                       {}, {}, definition->plural_name, "monster name" );
    definition->description = read_text_option( options, "description", {},
                              "monster description" );
    definition->symbol = options.get_or( "symbol", std::string( "?" ) );
    definition->color = options.get_or( "color", std::string( "white" ) );
    definition->color_grading = color_grading_mask_from_lua(
                                    options["color_grading_mask"], "Monster color_grading_mask" );
    definition->looks_like = options.get_or( "looks_like", std::string() );
    definition->body_type = options.get_or( "body_type", std::string() );
    definition->default_faction = options.get_or( "default_faction", std::string() );
    definition->harvest = options.get_or( "harvest", std::string( "human" ) );
    definition->dissect = options.get_or( "dissect", std::string() );
    definition->decay = options.get_or( "decay", std::string() );
    definition->speed_description = options.get_or(
                                        "speed_description", std::string( "DEFAULT" ) );
    definition->death_drops = options.get_or( "death_drops", std::string() );
    definition->death_corpse_type = options.get_or( "death_corpse_type", std::string( "NORMAL" ) );
    definition->death_message = read_text_option(
                                    options, "death_message", {}, "monster death message" );
    definition->volume_ml = options.get_or<std::int64_t>( "volume_ml", 62499 );
    definition->weight_grams = options.get_or<std::int64_t>( "weight_grams", 81499 );
    definition->phase = options.get_or( "phase", std::string( "solid" ) );
    definition->difficulty_adjustment = options.get_or<std::int64_t>(
                                            "difficulty_adjustment", 0 );
    definition->hp = options.get_or<std::int64_t>( "hp", 1 );
    definition->speed = options.get_or<std::int64_t>( "speed", 100 );
    definition->aggression = options.get_or<std::int64_t>( "aggression", 0 );
    definition->morale = options.get_or<std::int64_t>( "morale", 0 );
    definition->tracking_distance = options.get_or<std::int64_t>(
                                        "tracking_distance", 8 );
    definition->attack_cost = options.get_or<std::int64_t>( "attack_cost", 100 );
    definition->grab_strength = options.get_or<std::int64_t>( "grab_strength", 1 );
    definition->melee_skill = options.get_or<std::int64_t>( "melee_skill", 0 );
    definition->melee_dice = options.get_or<std::int64_t>( "melee_dice", 0 );
    definition->melee_sides = options.get_or<std::int64_t>( "melee_sides", 0 );
    definition->melee_armor_penetration = options.get_or<std::int64_t>(
            "melee_armor_penetration", 0 );
    definition->dodge = options.get_or<std::int64_t>( "dodge", 0 );
    definition->vision_day = options.get_or<std::int64_t>( "vision_day", 40 );
    definition->vision_night = options.get_or<std::int64_t>( "vision_night", 1 );
    definition->regenerates = options.get_or<std::int64_t>( "regenerates", 0 );
    definition->bleed_rate = options.get_or<std::int64_t>( "bleed_rate", 100 );
    definition->status_chance_multiplier = options.get_or(
            "status_chance_multiplier", 1.0 );
    definition->luminance = options.get_or( "luminance", 0.0 );
    if( const auto defense = options.get<std::optional<sol::table>>( "defense" ) ) {
        definition->defense = defense->get<std::string>( "id" );
        definition->defense_chance = defense->get<std::int64_t>( "chance" );
        if( definition->defense.empty() ) {
            throw std::runtime_error( "monster defense requires a built-in defense id" );
        }
    }
    definition->regenerates_in_dark = options.get_or(
                                          "regenerates_in_dark", false );
    definition->regenerates_morale = options.get_or(
                                         "regenerates_morale", false );
    definition->aggressive_to_characters = options.get_or(
            "aggressive_to_characters", true );
    definition->death_handler = options.get_or(
                                    "on_death", options.get_or( "death_handler", std::string() ) );
    return monster_definition_handle{ std::move( definition ), token };
}

void populate_mutation_scalar_options( mutation_definition_data &definition,
                                       const sol::table &options )
{
    definition.id = options.get_or( "id", std::string() );
    definition.name = read_text_option( options, "name", {}, "mutation name" );
    definition.description = read_text_option( options, "description", {},
                             "mutation description" );
    definition.points = options.get_or<std::int64_t>( "points", 0 );
    definition.vitamin_cost = options.get_or<std::int64_t>( "vitamin_cost", 100 );
    definition.visibility = options.get_or<std::int64_t>( "visibility", 0 );
    definition.ugliness = options.get_or<std::int64_t>( "ugliness", 0 );
    definition.activation_cost = options.get_or<std::int64_t>( "activation_cost", 0 );
    definition.cooldown_turns = options.get_or<std::int64_t>( "cooldown_turns", 0 );
    definition.bodytemp_min = options.get_or<std::int64_t>( "bodytemp_min", 0 );
    definition.bodytemp_max = options.get_or<std::int64_t>( "bodytemp_max", 0 );
    definition.universal_bionic_slots = options.get_or<std::int64_t>( "universal_bionic_slots", 0 );
    definition.starting_trait = options.get_or( "starting_trait", false );
    definition.chargen_allow_npc = options.get_or( "chargen_allow_npc", true );
    definition.random_start_allowed = options.get_or( "random_start_allowed", true );
    definition.mixed_effect = options.get_or( "mixed_effect", false );
    definition.active = options.get_or( "active", false );
    definition.starts_active = options.get_or( "starts_active", false );
    definition.destroys_gear = options.get_or( "destroys_gear", false );
    definition.allow_soft_gear = options.get_or( "allow_soft_gear", false );
    definition.consumes_kcal = options.get_or( "consumes_kcal", false );
    definition.consumes_thirst = options.get_or( "consumes_thirst", false );
    definition.consumes_sleepiness = options.get_or( "consumes_sleepiness", false );
    definition.consumes_mana = options.get_or( "consumes_mana", false );
    definition.consumes_stamina = options.get_or( "consumes_stamina", false );
    definition.valid = options.get_or( "valid", true );
    definition.purifiable = options.get_or( "purifiable", true );
    definition.threshold = options.get_or( "threshold", false );
    definition.strict_threshold_requirement = options.get_or(
                "strict_threshold_requirement", false );
    definition.profession = options.get_or( "profession", false );
    definition.debug = options.get_or( "debug", false );
    definition.player_display = options.get_or( "player_display", true );
    definition.vanity = options.get_or( "vanity", false );
    definition.dummy = options.get_or( "dummy", false );
    definition.activation_message = read_text_option( options, "activation_message", {},
                                    "mutation activation message" );
    definition.activation_handler = options.get_or( "on_activate", std::string() );
    definition.deactivation_handler = options.get_or( "on_deactivate", std::string() );
    definition.activation_stays_on = options.get_or( "activation_stays_on", false );
    definition.scent_type = options.get_or( "scent_type", std::string() );
    definition.spawn_item = options.get_or( "spawn_item", std::string() );
    definition.spawn_item_message = read_text_option( options, "spawn_item_message", {},
                                    "mutation spawn item message" );
    definition.ranged_mutation = options.get_or( "ranged_mutation", std::string() );
    definition.ranged_mutation_message = read_text_option( options,
                                         "ranged_mutation_message", {}, "mutation ranged message" );
    definition.override_look_id = options.get_or( "override_look_id", std::string() );
    definition.override_look_category = options.get_or(
                                            "override_look_category", std::string() );
    if( const sol::optional<std::int64_t> value = options.get<sol::optional<std::int64_t>>(
                "scent_intensity" ) ) {
        definition.scent_intensity = *value;
    }
    if( const sol::optional<bool> value = options.get<sol::optional<bool>>(
            "hide_on_activated" ) ) {
        definition.hide_on_activated = *value;
    }
    if( const sol::optional<bool> value = options.get<sol::optional<bool>>(
            "hide_on_deactivated" ) ) {
        definition.hide_on_deactivated = *value;
    }
}

void populate_mutation_nested_options( mutation_definition_handle &handle,
                                       const std::shared_ptr<owner_token> &token,
                                       const sol::table &options )
{
    if( const sol::optional<sol::table> value = options.get<sol::optional<sol::table>>(
                "transform" ) ) {
        handle.transform( *value );
    }
    if( const sol::optional<sol::table> value = options.get<sol::optional<sol::table>>(
                "personality" ) ) {
        handle.personality( *value );
    }
    for_each_string_option( token, options, "flags", "mutation flags",
    [&handle]( const std::string & id ) {
        handle.relationship( "flag", id );
    } );
    for_each_string_option( token, options, "active_flags", "mutation active flags",
    [&handle]( const std::string & id ) {
        handle.relationship( "active_flag", id );
    } );
    for_each_string_option( token, options, "inactive_flags", "mutation inactive flags",
    [&handle]( const std::string & id ) {
        handle.relationship( "inactive_flag", id );
    } );
    for_each_string_option( token, options, "types", "mutation types",
    [&handle]( const std::string & id ) {
        handle.relationship( "type", id );
    } );
    for_each_string_option( token, options, "categories", "mutation categories",
    [&handle]( const std::string & id ) {
        handle.relationship( "category", id );
    } );
    for_each_table_option( token, options, "variants", "mutation variants",
    [&handle]( const sol::object & value ) {
        if( !value.is<sol::table>() ) {
            throw std::runtime_error( "mutation variants require tables" );
        }
        handle.variant( value.as<sol::table>() );
    } );
    for_each_table_option( token, options, "armor", "mutation armor",
    [&handle]( const sol::object & value ) {
        if( !value.is<sol::table>() ) {
            throw std::runtime_error( "mutation armor requires tables" );
        }
        const sol::table item = value.as<sol::table>();
        handle.armor( item.get_or( "bodypart", item.get_or( "part", std::string() ) ),
                      item.get_or( "damage_type", item.get_or( "type", std::string() ) ),
                      item.get_or( "amount", 0.0 ) );
    } );
    for_each_table_option( token, options, "attacks", "mutation attacks",
    [&handle]( const sol::object & value ) {
        if( !value.is<sol::table>() ) {
            throw std::runtime_error( "mutation attacks require tables" );
        }
        handle.attack( value.as<sol::table>() );
    } );
    for_each_table_option( token, options, "reflex_triggers", "mutation reflex triggers",
    [&handle]( const sol::object & value ) {
        if( !value.is<sol::table>() ) {
            throw std::runtime_error( "mutation reflex triggers require tables" );
        }
        handle.reflex( value.as<sol::table>() );
    } );
    for_each_table_option( token, options, "comfort", "mutation comfort",
    [&handle]( const sol::object & value ) {
        if( !value.is<sol::table>() ) {
            throw std::runtime_error( "mutation comfort requires tables" );
        }
        handle.comfort( value.as<sol::table>() );
    } );
}

mutation_definition_handle build_mutation( const sol::table &options,
        const std::shared_ptr<owner_token> &token )
{
    auto definition = std::make_shared<mutation_definition_data>();
    populate_mutation_scalar_options( *definition, options );
    mutation_definition_handle handle{ definition, token };
    populate_mutation_nested_options( handle, token, options );
    return handle;
}

void install_combat_and_body_builders( sol::table &content,
                                       const std::shared_ptr<owner_token> &token,
                                       std::vector<effect_type_registration> &effect_types )
{
    content.set_function( "Behavior", [token]( const sol::table & options ) {
        auto definition = std::make_shared<behavior_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->strategy = options.get_or( "strategy", std::string() );
        definition->goal = options.get_or( "goal", std::string() );
        return behavior_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "EffectType", [token]( const sol::table & options ) {
        return build_effect_type( options, token );
    } );
    content.set_function( "upsert_effect_type", [token,
    &effect_types]( const effect_type_definition_handle & handle ) {
        if( handle.token != token ) {
            throw std::runtime_error( "cannot register an effect type definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "effect type" );
        handle.definition->registered = true;
        effect_types.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "MonsterAttack", [token]( const sol::table & options ) {
        auto definition = std::make_shared<monster_attack_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->cooldown = options.get_or( "cooldown", 1.0 );
        definition->handler = options.get_or( "policy", std::string() );
        return monster_attack_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "WeakpointSet", [token]( const sol::table & options ) {
        auto definition = std::make_shared<weakpoint_set_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return weakpoint_set_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "FieldType", [token]( const sol::table & options ) {
        return build_field_type( options, token );
    } );
    content.set_function( "SubBodyPart", [token]( const sol::table & options ) {
        return build_sub_body_part( options, token );
    } );
    content.set_function( "Wound", [token]( const sol::table & options ) {
        return build_wound( options, token );
    } );
    content.set_function( "WoundFix", [token]( const sol::table & options ) {
        auto definition = std::make_shared<wound_fix_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name", { definition->id, std::nullopt },
                                             "wound-fix name" );
        definition->description = read_text_option( options, "description", {},
                                  "wound-fix description" );
        definition->success_message = read_text_option( options, "success_message", {},
                                      "wound-fix success message" );
        definition->duration_turns = options.get_or<std::int64_t>( "duration_turns", 0 );
        definition->health_delta = options.get_or<std::int64_t>( "health_delta", 0 );
        return wound_fix_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "BodyPart", [token]( const sol::table & options ) {
        return build_body_part( options, token );
    } );
    content.set_function( "Anatomy", [token]( const sol::table & options ) {
        auto definition = std::make_shared<anatomy_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return anatomy_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "BodyGraph", [token]( const sol::table & options ) {
        auto definition = std::make_shared<body_graph_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->parent_body_part = options.get_or(
                                           "parent_body_part", std::string() );
        definition->mirror = options.get_or( "mirror", std::string() );
        definition->label_fill = options.get_or( "label_fill", std::string() );
        definition->fill_symbol = options.get_or( "fill_symbol", std::string( " " ) );
        definition->fill_color = options.get_or( "fill_color", std::string( "white" ) );
        return body_graph_definition_handle{ std::move( definition ), token };
    } );
}

void install_creature_and_mutation_builders( sol::table &content,
        const std::shared_ptr<owner_token> &token,
        std::vector<emission_registration> &emissions,
        std::map<std::string, std::string> &monster_death_bindings )
{
    content.set_function( "Monster", [token]( const sol::table & options ) {
        return build_monster( options, token );
    } );
    content.set_function( "MoraleType", [token]( const sol::table & options ) {
        auto definition = std::make_shared<morale_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->text = read_text_option( options, "text", {}, "morale type text" );
        definition->permanent = options.get_or( "permanent", false );
        return morale_type_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "DiseaseType", [token]( const sol::table & options ) {
        auto definition = std::make_shared<disease_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->symptoms = options.get_or( "symptoms", std::string() );
        definition->minimum_duration_turns = options.get_or<std::int64_t>(
                "minimum_duration_turns", 1 );
        definition->maximum_duration_turns = options.get_or<std::int64_t>(
                "maximum_duration_turns", definition->minimum_duration_turns );
        definition->minimum_intensity = options.get_or<std::int64_t>(
                                            "minimum_intensity", 1 );
        definition->maximum_intensity = options.get_or<std::int64_t>(
                                            "maximum_intensity", definition->minimum_intensity );
        if( const sol::optional<std::int64_t> value = options.get<sol::optional<std::int64_t>>(
                    "health_threshold" ) ) {
            definition->health_threshold = *value;
        }
        return disease_type_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "MonsterFlag", [token]( const sol::table & options ) {
        auto definition = std::make_shared<monster_flag_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return monster_flag_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "Species", [token]( const sol::table & options ) {
        auto definition = std::make_shared<species_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->description = read_text_option( options, "description", {},
                                  "species description" );
        definition->footsteps = read_text_option( options, "footsteps",
        { "footsteps.", std::nullopt }, "species footsteps" );
        definition->bleeds = options.get_or( "bleeds", std::string( "fd_null" ) );
        return species_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "upsert_emission", [token,
    &emissions]( const emission_definition_handle & handle ) {
        if( handle.token != token ) {
            throw std::runtime_error( "cannot register an emission definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, "emission" );
        handle.definition->registered = true;
        emissions.push_back( { definition_operation::upsert, handle.definition } );
    } );
    content.set_function( "Emission", [token]( const sol::table & options ) {
        auto definition = std::make_shared<emission_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->field = options.get_or( "field", std::string() );
        definition->intensity = options.get_or<std::int64_t>( "intensity", 1 );
        definition->quantity = options.get_or<std::int64_t>( "quantity", 1 );
        definition->chance = options.get_or<std::int64_t>( "chance", 100 );
        definition->profile_handler = options.get_or(
                                          "profile", options.get_or( "profile_handler", std::string() ) );
        return emission_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "MonsterFaction", [token]( const sol::table & options ) {
        auto definition = std::make_shared<monster_faction_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->base = options.get_or( "base", std::string() );
        return monster_faction_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "MutationType", [token]( const sol::table & options ) {
        auto definition = std::make_shared<mutation_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return mutation_type_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "ConnectGroup", [token]( const sol::table & options ) {
        auto definition = std::make_shared<connect_group_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return connect_group_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "MutationCategory", [token]( const sol::table & options ) {
        auto definition = std::make_shared<mutation_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = read_text_option( options, "name", { definition->id, std::nullopt },
                                             "mutation-category name" );
        definition->threshold_mutation = options.get_or(
                                             "threshold_mutation", std::string() );
        definition->mutagen_message = read_text_option( options, "mutagen_message", {},
                                      "mutation-category mutagen message" );
        definition->memorial_message = options.get_or(
                                           "memorial_message", std::string( "Crossed a threshold" ) );
        definition->vitamin = options.get_or( "vitamin", std::string( "null" ) );
        definition->threshold_minimum = options.get_or<std::int64_t>(
                                            "threshold_minimum", 2200 );
        definition->base_removal_chance = options.get_or<std::int64_t>(
                                              "base_removal_chance", 100 );
        definition->base_removal_cost_multiplier = options.get_or(
                    "base_removal_cost_multiplier", 3.0 );
        definition->work_in_progress = options.get_or( "work_in_progress", false );
        definition->skip_consistency_test = options.get_or(
                                                "skip_consistency_test", false );
        return mutation_category_definition_handle{ std::move( definition ), token };
    } );
    content.set_function( "Mutation", [token]( const sol::table & options ) {
        return build_mutation( options, token );
    } );
    content.set_function( "bind_monster_death", [token,
    &monster_death_bindings]( const std::string & id, const std::string & handler ) {
        if( token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        if( !monster_death_bindings.emplace( id, handler ).second ) {
            throw std::runtime_error( "monster '" + id + "' has more than one death binding" );
        }
    } );
}

} // namespace

void creatures_content_transaction::impl::install_builders( sol::table &content )
{
    install_combat_and_body_builders( content, token, effect_types );
    install_creature_and_mutation_builders( content, token, emissions, monster_death_bindings );

    const auto edit_catalog = [this]( const std::string & id, auto & registrations,
    const char *kind ) {
        return content_detail::clone_staged_for_edit( id, registrations, token, kind );
    };
#define CATA_CREATURES_EDIT( lua_name, handle_type, member, kind ) \
    content.set_function( lua_name, [this, edit_catalog]( const std::string &id ) { \
        using edited_handle = handle_type; \
        return edited_handle{ edit_catalog( id, member, kind ), token }; \
    } )
    CATA_CREATURES_EDIT( "edit_behavior", behavior_definition_handle, behaviors, "behavior" );
    CATA_CREATURES_EDIT( "edit_effect_type", effect_type_definition_handle, effect_types,
                         "effect_type" );
    CATA_CREATURES_EDIT( "edit_monster_attack", monster_attack_definition_handle, monster_attacks,
                         "monster_attack" );
    CATA_CREATURES_EDIT( "edit_weakpoint_set", weakpoint_set_definition_handle, weakpoint_sets,
                         "weakpoint_set" );
    CATA_CREATURES_EDIT( "edit_field_type", field_type_definition_handle, field_types, "field_type" );
    CATA_CREATURES_EDIT( "edit_sub_body_part", sub_body_part_definition_handle, sub_body_parts,
                         "sub_body_part" );
    CATA_CREATURES_EDIT( "edit_wound", wound_type_definition_handle, wound_types, "wound" );
    CATA_CREATURES_EDIT( "edit_body_part", body_part_definition_handle, body_parts, "body_part" );
    CATA_CREATURES_EDIT( "edit_wound_fix", wound_fix_definition_handle, wound_fixes, "wound_fix" );
    CATA_CREATURES_EDIT( "edit_anatomy", anatomy_definition_handle, anatomies, "anatomy" );
    CATA_CREATURES_EDIT( "edit_body_graph", body_graph_definition_handle, body_graphs, "body_graph" );
    CATA_CREATURES_EDIT( "edit_monster", monster_definition_handle, monsters, "monster" );
    CATA_CREATURES_EDIT( "edit_morale_type", morale_type_definition_handle, morale_types,
                         "morale_type" );
    CATA_CREATURES_EDIT( "edit_disease_type", disease_type_definition_handle, disease_types,
                         "disease_type" );
    CATA_CREATURES_EDIT( "edit_monster_flag", monster_flag_definition_handle, monster_flags,
                         "monster_flag" );
    CATA_CREATURES_EDIT( "edit_species", species_definition_handle, species, "species" );
    CATA_CREATURES_EDIT( "edit_emission", emission_definition_handle, emissions, "emission" );
    CATA_CREATURES_EDIT( "edit_monster_faction", monster_faction_definition_handle, monster_factions,
                         "monster_faction" );
    CATA_CREATURES_EDIT( "edit_mutation_type", mutation_type_definition_handle, mutation_types,
                         "mutation_type" );
    CATA_CREATURES_EDIT( "edit_connect_group", connect_group_definition_handle, connect_groups,
                         "connect_group" );
    CATA_CREATURES_EDIT( "edit_mutation_category", mutation_category_definition_handle,
                         mutation_categories, "mutation_category" );
    CATA_CREATURES_EDIT( "edit_mutation", mutation_definition_handle, mutations, "mutation" );
#undef CATA_CREATURES_EDIT

}
} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
