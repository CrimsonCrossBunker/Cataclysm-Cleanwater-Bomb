#include "scripting/lua_platform/loader/static_writers.h"

#include <string>

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform::loader_detail
{

namespace
{
void write_static_mutation_links( native_flex_writer &json, const sol::table &options )
{
    write_item_ids( json, options, {
        { "categories", "category" }, { "prerequisites", "prereqs" },
        { "secondary_prerequisites", "prereqs2" }, { "threshold_requirements", "threshreq" },
        { "cancels", "cancels" }, { "replacements", "changes_to" }, { "additions", "leads_to" },
        { "flags", "flags" }, { "active_flags", "active_flags" }, { "inactive_flags", "inactive_flags" },
        { "types", "types" },
    } );
}

template<typename T>
void write_static_mutation_pairs( native_flex_writer &json, const sol::table &options,
                                  const char *field,
                                  const char *native )
{
    if( const auto entries = options.get<sol::optional<sol::table>>( field ) ) {
        json.member( native );
        json.start_array();
        for( const auto &[key, value] : *entries ) {
            json.start_array();
            json.write( key.template as<std::string>() );
            json.write( value.template as<T>() );
            json.end_array();
        }
        json.end_array();
    }
}

void write_static_mutation_nutrition( native_flex_writer &json, const sol::table &options )
{
    write_static_mutation_pairs<int>( json, options, "vitamin_intervals", "vitamin_rates" );
    if( const auto absorption = options.get<sol::optional<sol::table>>( "vitamin_absorption" ) ) {
        json.member( "vitamins_absorb_multi" );
        json.start_array();
        for( const auto &[material, entries] : *absorption ) {
            json.start_array();
            json.write( material.as<std::string>() );
            json.start_array();
            for( const auto &[vitamin, multiplier] : entries.as<sol::table>() ) {
                json.start_array();
                json.write( vitamin.as<std::string>() );
                json.write( multiplier.as<double>() );
                json.end_array();
            }
            json.end_array();
            json.end_array();
        }
        json.end_array();
    }
}

void write_static_mutation_protection( native_flex_writer &json, const sol::table &options )
{
    if( const auto armor = options.get<sol::optional<sol::table>>( "armor" ) ) {
        json.member( "armor" );
        json.start_array();
        for( std::size_t i = 1, count = armor->size(); i <= count; ++i ) {
            const sol::table entry = armor->raw_get<sol::table>( i );
            json.start_object();
            write_item_ids( json, entry, { { "parts", "parts" }, { "part_types", "part_types" } } );
            for( const auto &[damage_type, value] : entry.get<sol::table>( "resistances" ) ) {
                json.member( damage_type.as<std::string>(), value.as<double>() );
            }
            json.end_object();
        }
        json.end_array();
    }
    if( const auto protection = options.get<sol::optional<sol::table>>( "wet_protection" ) ) {
        json.member( "wet_protection" );
        json.start_array();
        for( std::size_t i = 1, count = protection->size(); i <= count; ++i ) {
            const sol::table entry = protection->raw_get<sol::table>( i );
            json.start_object();
            json.member( "part", entry.get<std::string>( "part" ) );
            write_item_fields<int>( json, entry, {
                { "ignored", "ignored" }, { "neutral", "neutral" }, { "good", "good" },
            } );
            json.end_object();
        }
        json.end_array();
    }
    write_static_mutation_pairs<int>( json, options, "encumbrance", "encumbrance_always" );
    write_static_mutation_pairs<int>( json, options, "covered_encumbrance", "encumbrance_covered" );
    if( const auto multiplier = options.get<sol::optional<sol::table>>( "encumbrance_multipliers" ) ) {
        write_item_keyed_values<double>( json, "encumbrance_multiplier_always", *multiplier );
    }
    if( const auto bionic = options.get<sol::optional<sol::table>>( "bionic_slots" ) ) {
        write_item_keyed_values<int>( json, "bionic_slot_bonuses", *bionic );
    }
    write_placement_member<int>( json, options, "universal_bionic_slots",
                                 "universal_bionic_slots" );
}

void write_static_mutation_variants( native_flex_writer &json, const sol::table &options )
{
    if( const auto variants = options.get<sol::optional<sol::table>>( "variants" ) ) {
        json.member( "variants" );
        json.start_array();
        for( std::size_t i = 1, count = variants->size(); i <= count; ++i ) {
            const sol::table variant = variants->raw_get<sol::table>( i );
            json.start_object();
            json.member( "id", variant.get<std::string>( "id" ) );
            write_item_text( json, "name", variant.raw_get<sol::object>( "name" ), false );
            write_item_text( json, "description", variant.raw_get<sol::object>( "description" ), false );
            write_placement_member<int>( json, variant, "weight", "weight" );
            write_placement_member<bool>( json, variant, "append_description", "append_desc" );
            json.end_object();
        }
        json.end_array();
    }
    if( const auto appearance = options.get<sol::optional<sol::table>>( "appearance" ) ) {
        json.member( "override_look" );
        json.start_object();
        json.member( "id", appearance->get<std::string>( "id" ) );
        json.member( "tile_category", appearance->get<std::string>( "tile_category" ) );
        json.end_object();
    }
}

void write_static_mutation_uses( native_flex_writer &json, const sol::table &options )
{
    write_item_text( json, "activation_msg", options.raw_get<sol::object>( "activation_message" ),
                     false );
    const sol::object cooldown = options.raw_get<sol::object>( "cooldown" );
    if( cooldown.get_type() == sol::type::string ) {
        json.member( "time", cooldown.as<std::string>() );
    } else if( cooldown.get_type() == sol::type::number ) {
        json.member( "time", cooldown.as<int>() );
    }
    for( const char *field : {
             "spawn_item", "ranged_mutation"
         } ) {
        if( const auto action = options.get<sol::optional<sol::table>>( field ) ) {
            json.member( field );
            json.start_object();
            write_placement_member<std::string>( json, *action, "item", "type" );
            write_item_text( json, "message", action->raw_get<sol::object>( "message" ), false );
            json.end_object();
        }
    }
    if( const auto transform = options.get<sol::optional<sol::table>>( "transform" ) ) {
        json.member( "transform" );
        json.start_object();
        write_placement_member<std::string>( json, *transform, "target", "target" );
        write_item_text( json, "msg_transform", transform->raw_get<sol::object>( "message" ), false );
        write_item_fields<bool>( json, *transform, { { "active", "active" }, { "safe", "safe" } } );
        write_placement_member<int>( json, *transform, "moves", "moves" );
        json.end_object();
    }
}

void write_static_mutation_attacks( native_flex_writer &json, const sol::table &options )
{
    if( const auto attacks = options.get<sol::optional<sol::table>>( "attacks" ) ) {
        json.member( "attacks" );
        json.start_array();
        for( std::size_t i = 1, count = attacks->size(); i <= count; ++i ) {
            const sol::table attack = attacks->raw_get<sol::table>( i );
            json.start_object();
            write_item_text( json, "attack_text_u", attack.raw_get<sol::object>( "player_message" ), false );
            write_item_text( json, "attack_text_npc", attack.raw_get<sol::object>( "npc_message" ), false );
            write_item_ids( json, attack, { { "required_mutations", "required_mutations" },
                { "blocker_mutations", "blocker_mutations" }
            } );
            write_placement_member<std::string>( json, attack, "body_part", "body_part" );
            write_placement_member<int>( json, attack, "chance", "chance" );
            write_placement_member<bool>( json, attack, "native_effect", "hardcoded_effect" );
            write_item_damage( json, attack, "base_damage", "base_damage" );
            write_item_damage( json, attack, "strength_damage", "strength_damage" );
            json.end_object();
        }
        json.end_array();
    }
}

void write_static_mutation_comfort( native_flex_writer &json, const sol::table &options )
{
    if( const auto profiles = options.get<sol::optional<sol::table>>( "comfort" ) ) {
        json.member( "comfort" );
        json.start_array();
        for( std::size_t i = 1, count = profiles->size(); i <= count; ++i ) {
            const sol::table profile = profiles->raw_get<sol::table>( i );
            json.start_object();
            write_placement_member<std::string>( json, profile, "comfort", "comfort" );
            write_item_fields<bool>( json, profile, {
                { "any_condition", "conditions_any" }, { "add_human_comfort", "add_human_comfort" },
                { "use_better_comfort", "use_better_comfort" }, { "add_sleep_aids", "add_sleep_aids" },
            } );
            if( const auto conditions = profile.get<sol::optional<sol::table>>( "conditions" ) ) {
                json.member( "conditions" );
                json.start_array();
                for( std::size_t j = 1, n = conditions->size(); j <= n; ++j ) {
                    const sol::table condition = conditions->raw_get<sol::table>( j );
                    json.start_object();
                    json.member( "type", condition.get<std::string>( "kind" ) );
                    write_item_fields<std::string>( json, condition, { { "id", "id" }, { "flag", "flag" } } );
                    write_placement_member<int>( json, condition, "intensity", "intensity" );
                    write_item_fields<bool>( json, condition, { { "invert", "invert" }, { "active", "active" } } );
                    json.end_object();
                }
                json.end_array();
            }
            for( const auto &[field, native] : {
            item_field{ "try_message", "msg_try" }, { "hint_message", "msg_hint" },
        { "sleep_message", "msg_sleep" },
             } ) {
                if( const auto message = profile.get<sol::optional<sol::table>>( field ) ) {
                    json.member( native );
                    json.start_object();
                    write_item_text( json, "text", message->raw_get<sol::object>( "text" ), false );
                    write_placement_member<std::string>( json, *message, "rating", "rating" );
                    json.end_object();
                }
            }
            json.end_object();
        }
        json.end_array();
    }
}
} // namespace

void load_static_mutation( const sol::table &options, const std::string &source )
{
    native_flex_writer json;
    json.start_object();
    json.member( "type", "mutation" );
    json.member( options.get_or( "abstract", false ) ? "abstract" : "id",
                 options.get<std::string>( "id" ) );
    write_item_text( json, "name", options.raw_get<sol::object>( "name" ), false );
    write_item_text( json, "description", options.raw_get<sol::object>( "description" ), false );
    write_item_fields<std::string>( json, options, {
        { "copy_from", "copy-from" }, { "scent_type", "scent_type" },
    } );
    write_item_fields<int>( json, options, {
        { "points", "points" }, { "vitamin_cost", "vitamin_cost" }, { "visibility", "visibility" },
        { "ugliness", "ugliness" }, { "cost", "cost" }, { "scent_intensity", "scent_intensity" },
    } );
    write_item_fields<bool>( json, options, {
        { "starting_trait", "starting_trait" }, { "chargen_allow_npc", "chargen_allow_npc" },
        { "random_start_allowed", "random_start_allowed" }, { "mixed_effect", "mixed_effect" },
        { "active", "active" }, { "starts_active", "starts_active" }, { "destroys_gear", "destroys_gear" },
        { "allow_soft_gear", "allow_soft_gear" }, { "consumes_calories", "kcal" },
        { "consumes_water", "thirst" }, { "consumes_rest", "sleepiness" },
        { "consumes_mana", "mana" }, { "consumes_stamina", "stamina" },
        { "valid", "valid" }, { "purifiable", "purifiable" }, { "threshold", "threshold" },
        { "strict_threshold_requirements", "strict_threshreq" }, { "profession", "profession" },
        { "debug", "debug" }, { "player_display", "player_display" }, { "vanity", "vanity" },
        { "dummy", "dummy" }, { "activation_setup_only", "activated_is_setup" },
    } );
    write_item_ids( json, options, {
        { "initial_martial_arts", "initial_ma_styles" }, { "threshold_substitutes", "threshold_substitutes" },
        { "ignored_by", "ignored_by" }, { "empathize_with", "empathize_with" },
        { "no_empathize_with", "no_empathize_with" }, { "can_only_eat", "can_only_eat" },
        { "can_only_heal_with", "can_only_heal_with" }, { "can_heal_with", "can_heal_with" },
        { "allowed_categories", "allowed_category" }, { "enchantments", "enchantments" },
        { "bionic_exclusions", "no_cbm_on_bp" }, { "restricts_gear", "restricts_gear" },
        { "remove_rigid", "remove_rigid" }, { "allowed_item_flags", "allowed_items" },
        { "integrated_armor", "integrated_armor" },
    } );
    write_mapgen_range( json, "bodytemp_modifiers",
                        options.raw_get<sol::object>( "body_temperature" ) );
    write_static_mutation_links( json, options );
    for( const auto &[field, native] : {
             item_field{ "add", "extend" }, { "remove", "delete" }
         } ) {
        if( const auto changes = options.get<sol::optional<sol::table>>( field ) ) {
            json.member( native );
            json.start_object();
            write_static_mutation_links( json, *changes );
            json.end_object();
        }
    }
    write_static_mutation_pairs<int>( json, options, "monster_cameras", "moncams" );
    write_static_mutation_pairs<int>( json, options, "spells_learned", "spells_learned" );
    write_static_mutation_pairs<int>( json, options, "craft_skill_bonuses", "craft_skill_bonus" );
    write_static_mutation_pairs<double>( json, options, "body_light", "lumination" );
    write_static_mutation_pairs<int>( json, options, "species_anger", "anger_relations" );
    if( const auto social = options.get<sol::optional<sol::table>>( "social_modifiers" ) ) {
        json.member( "social_modifiers" );
        json.start_object();
        write_item_fields<int>( json, *social, {
            { "lie", "lie" }, { "persuade", "persuade" }, { "intimidate", "intimidate" },
        } );
        json.end_object();
    }
    if( const auto personality = options.get<sol::optional<sol::table>>( "personality" ) ) {
        json.member( "personality_score" );
        json.start_object();
        write_item_fields<int>( json, *personality, {
            { "min_aggression", "min_aggression" }, { "max_aggression", "max_aggression" },
            { "min_bravery", "min_bravery" }, { "max_bravery", "max_bravery" },
            { "min_collector", "min_collector" }, { "max_collector", "max_collector" },
            { "min_altruism", "min_altruism" }, { "max_altruism", "max_altruism" },
        } );
        json.end_object();
    }
    if( const auto qualities = options.get<sol::optional<sol::table>>( "provided_qualities" ) ) {
        write_item_keyed_values<int>( json, "provided_qualities", *qualities );
    }
    write_static_mutation_variants( json, options );
    write_static_mutation_nutrition( json, options );
    write_static_mutation_protection( json, options );
    write_static_mutation_uses( json, options );
    write_static_mutation_attacks( json, options );
    write_static_mutation_comfort( json, options );
    const auto activate = options.get<sol::optional<std::string>>( "on_activate" );
    const auto deactivate = options.get<sol::optional<std::string>>( "on_deactivate" );
    const auto process = options.get<sol::optional<std::string>>( "on_process" );
    if( activate || deactivate || process ) {
        // Keep the names on the native input for deferred inheritance after
        // the temporary Lua state has been discarded.
        json.member( "//ccb_lua_mutation_lifecycle" );
        json.start_object();
        if( activate ) {
            json.member( "activate", *activate );
        }
        if( deactivate ) {
            json.member( "deactivate", *deactivate );
        }
        if( process ) {
            json.member( "process", *process );
        }
        json.end_object();
    }
    json.end_object();
    emit_static_fb_record( static_fb_loader::mutation, json.finish_bytes(), source );
}

} // namespace cata::lua_platform::loader_detail

#endif // CATA_ENABLE_LUA_PLATFORM
