#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_D_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_D_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/handles_c.h"

namespace cata::lua_platform::creatures_detail
{
struct monster_flag_definition_handle {
    std::shared_ptr<monster_flag_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "monster flag" );
        return definition->id;
    }
};

struct species_definition_handle {
    std::shared_ptr<species_definition_data> definition;
    std::shared_ptr<owner_token> token;

    species_definition_handle &description( const sol::object &value ) {
        set_authored_text( token, *definition, definition->description, value,
                           "species description", "species" );
        return *this;
    }

    species_definition_handle &footsteps( const sol::object &value ) {
        set_authored_text( token, *definition, definition->footsteps, value,
                           "species footsteps", "species" );
        return *this;
    }

    species_definition_handle &flag( const std::string &id ) {
        require_building_handle( token, *definition, "species" );
        if( id.empty() ) {
            throw std::runtime_error( "species flag id cannot be empty" );
        }
        definition->flags.insert( id );
        return *this;
    }

    species_definition_handle &anger( const std::string &trigger ) {
        require_building_handle( token, *definition, "species" );
        if( trigger.empty() ) {
            throw std::runtime_error( "species anger trigger cannot be empty" );
        }
        definition->anger.insert( trigger );
        return *this;
    }

    species_definition_handle &fear( const std::string &trigger ) {
        require_building_handle( token, *definition, "species" );
        if( trigger.empty() ) {
            throw std::runtime_error( "species fear trigger cannot be empty" );
        }
        definition->fear.insert( trigger );
        return *this;
    }

    species_definition_handle &placate( const std::string &trigger ) {
        require_building_handle( token, *definition, "species" );
        if( trigger.empty() ) {
            throw std::runtime_error( "species placate trigger cannot be empty" );
        }
        definition->placate.insert( trigger );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "species" );
        return definition->id;
    }
};

struct emission_definition_handle {
    std::shared_ptr<emission_definition_data> definition;
    std::shared_ptr<owner_token> token;

    emission_definition_handle &profile( const std::string &handler_id ) {
        require_building_handle( token, *definition, "emission" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "emission profile handler id cannot be empty" );
        }
        definition->profile_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "emission" );
        return definition->id;
    }
};

struct monster_faction_definition_handle {
    std::shared_ptr<monster_faction_definition_data> definition;
    std::shared_ptr<owner_token> token;

    monster_faction_definition_handle &attitude( const std::string &kind,
            const std::string &target ) {
        require_building_handle( token, *definition, "monster faction" );
        if( target.empty() ) {
            throw std::runtime_error( "monster faction attitude target cannot be empty" );
        }
        if( kind != "by_mood" && kind != "neutral" &&
            kind != "friendly" && kind != "hate" ) {
            throw std::runtime_error( "monster faction attitude must be by_mood, neutral, friendly, or hate" );
        }
        definition->attitudes[target] = kind;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "monster faction" );
        return definition->id;
    }
};

struct mutation_type_definition_handle {
    std::shared_ptr<mutation_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "mutation type" );
        return definition->id;
    }
};

struct connect_group_definition_handle {
    std::shared_ptr<connect_group_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "connect group" );
        return definition->id;
    }
};

struct mutation_category_definition_handle {
    std::shared_ptr<mutation_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    mutation_category_definition_handle &name( const sol::object &value ) {
        set_authored_text( token, *definition, definition->name, value,
                           "mutation-category name", "mutation category" );
        return *this;
    }

    mutation_category_definition_handle &mutagen_message( const sol::object &value ) {
        set_authored_text( token, *definition, definition->mutagen_message, value,
                           "mutation-category mutagen message", "mutation category" );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "mutation category" );
        return definition->id;
    }
};



// Original runtime handle block 3
struct mutation_definition_handle {
    std::shared_ptr<mutation_definition_data> definition;
    std::shared_ptr<owner_token> token;

    mutation_definition_handle &name( const sol::object &value ) {
        set_authored_text( token, *definition, definition->name, value,
                           "mutation name", "mutation" );
        return *this;
    }

    mutation_definition_handle &description( const sol::object &value ) {
        set_authored_text( token, *definition, definition->description, value,
                           "mutation description", "mutation" );
        return *this;
    }

    mutation_definition_handle &activation_message( const sol::object &value ) {
        set_authored_text( token, *definition, definition->activation_message, value,
                           "mutation activation message", "mutation" );
        return *this;
    }

    mutation_definition_handle &variant( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_variant_definition_data value;
        value.id = options.get_or( "id", std::string() );
        value.name = read_text_option( options, "name", {}, "mutation variant name" );
        value.description = read_text_option( options, "description", {},
                                              "mutation variant description" );
        value.append_description = options.get_or(
                                       "append_description", options.get_or( "append_desc", false ) );
        value.weight = options.get_or<std::int64_t>( "weight", 0 );
        definition->variants.push_back( std::move( value ) );
        return *this;
    }

    mutation_definition_handle &transform( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_transform_definition_data value;
        value.target = options.get_or( "target", std::string() );
        const sol::object message = options["message"];
        value.message = message.valid() && message.get_type() != sol::type::nil ?
                        read_singular_text( message, {}, "mutation transform message" ) :
                        read_text_option( options, "msg_transform", {},
                                          "mutation transform message" );
        value.active = options.get_or( "active", false );
        value.safe = options.get_or( "safe", false );
        value.moves = options.get_or<std::int64_t>( "moves", 0 );
        definition->transform = std::move( value );
        return *this;
    }

    mutation_definition_handle &personality( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_personality_definition_data value;
        value.min_aggression = options.get_or<std::int64_t>(
                                   "min_aggression", value.min_aggression );
        value.max_aggression = options.get_or<std::int64_t>(
                                   "max_aggression", value.max_aggression );
        value.min_bravery = options.get_or<std::int64_t>(
                                "min_bravery", value.min_bravery );
        value.max_bravery = options.get_or<std::int64_t>(
                                "max_bravery", value.max_bravery );
        value.min_collector = options.get_or<std::int64_t>(
                                  "min_collector", value.min_collector );
        value.max_collector = options.get_or<std::int64_t>(
                                  "max_collector", value.max_collector );
        value.min_altruism = options.get_or<std::int64_t>(
                                 "min_altruism", value.min_altruism );
        value.max_altruism = options.get_or<std::int64_t>(
                                 "max_altruism", value.max_altruism );
        definition->personality = value;
        return *this;
    }

    mutation_definition_handle &relationship( const std::string &kind,
            const std::string &id ) {
        require_building_handle( token, *definition, "mutation" );
        static const std::map<std::string, std::vector<std::string> mutation_definition_data::*>
        fields = {
            { "threshold_substitute", &mutation_definition_data::threshold_substitutes },
            { "ignored_by", &mutation_definition_data::ignored_by },
            { "empathize_with", &mutation_definition_data::empathize_with },
            { "no_empathize_with", &mutation_definition_data::no_empathize_with },
            { "can_only_eat", &mutation_definition_data::can_only_eat },
            { "can_only_heal_with", &mutation_definition_data::can_only_heal_with },
            { "can_heal_with", &mutation_definition_data::can_heal_with },
            { "allowed_category", &mutation_definition_data::allowed_categories },
            { "prereq", &mutation_definition_data::prereqs },
            { "prereq2", &mutation_definition_data::prereqs2 },
            { "threshold_requirement", &mutation_definition_data::threshold_requirements },
            { "cancel", &mutation_definition_data::cancels },
            { "replace_with", &mutation_definition_data::replacements },
            { "lead_to", &mutation_definition_data::additions },
            { "flag", &mutation_definition_data::flags },
            { "active_flag", &mutation_definition_data::active_flags },
            { "inactive_flag", &mutation_definition_data::inactive_flags },
            { "type", &mutation_definition_data::types },
            { "enchantment", &mutation_definition_data::enchantments },
            { "no_cbm_bodypart", &mutation_definition_data::no_cbm_bodyparts },
            { "category", &mutation_definition_data::categories },
            { "restricts_gear", &mutation_definition_data::restricts_gear },
            { "remove_rigid", &mutation_definition_data::remove_rigid },
            { "allowed_item_flag", &mutation_definition_data::allowed_item_flags },
            { "integrated_armor", &mutation_definition_data::integrated_armor },
            { "martial_art", &mutation_definition_data::initial_martial_arts }
        };
        const auto found = fields.find( kind );
        if( found == fields.end() ) {
            throw std::runtime_error( "unknown mutation relationship kind '" + kind + "'" );
        }
        ( definition.get()->*( found->second ) ).push_back( id );
        return *this;
    }

    mutation_definition_handle &integer_value( const std::string &kind,
            const std::string &id, const std::int64_t amount ) {
        require_building_handle( token, *definition, "mutation" );
        static const std::map<std::string,
               std::vector<std::pair<std::string, std::int64_t>> mutation_definition_data::*>
        fields = {
            { "quality", &mutation_definition_data::provided_qualities },
            { "vitamin_rate", &mutation_definition_data::vitamin_rates },
            { "monster_camera", &mutation_definition_data::monster_cameras },
            { "spell", &mutation_definition_data::learned_spells },
            { "craft_skill_bonus", &mutation_definition_data::craft_skill_bonuses },
            { "anger_relation", &mutation_definition_data::anger_relations },
            { "encumbrance_always", &mutation_definition_data::encumbrance_always },
            { "encumbrance_covered", &mutation_definition_data::encumbrance_covered },
            { "bionic_slot_bonus", &mutation_definition_data::bionic_slot_bonuses }
        };
        const auto found = fields.find( kind );
        if( found == fields.end() ) {
            throw std::runtime_error( "unknown mutation integer-value kind '" + kind + "'" );
        }
        ( definition.get()->*( found->second ) ).emplace_back( id, amount );
        return *this;
    }

    mutation_definition_handle &integer_value( const std::string &kind,
            const std::int64_t amount ) {
        require_building_handle( token, *definition, "mutation" );
        if( kind == "universal_bionic_slots" ) {
            definition->universal_bionic_slots = amount;
            return *this;
        }
        throw std::runtime_error( "unknown scalar mutation integer-value kind '" + kind + "'" );
    }

    mutation_definition_handle &decimal_value( const std::string &kind,
            const std::string &id, const double amount ) {
        require_building_handle( token, *definition, "mutation" );
        if( kind == "lumination" ) {
            definition->lumination.emplace_back( id, amount );
        } else if( kind == "encumbrance_multiplier" ) {
            definition->encumbrance_multipliers.emplace_back( id, amount );
        } else {
            throw std::runtime_error( "unknown mutation decimal-value kind '" + kind + "'" );
        }
        return *this;
    }

    mutation_definition_handle &vitamin_absorption( const std::string &material,
            const std::string &vitamin, const double multiplier ) {
        require_building_handle( token, *definition, "mutation" );
        definition->vitamin_absorption.emplace_back( material, vitamin, multiplier );
        return *this;
    }

    mutation_definition_handle &wet_protection( const std::string &bodypart,
            const std::int64_t ignored, const std::int64_t neutral,
            const std::int64_t good ) {
        require_building_handle( token, *definition, "mutation" );
        definition->wet_protection.push_back( { bodypart, ignored, neutral, good } );
        return *this;
    }

    mutation_definition_handle &armor( const std::string &bodypart,
                                       const std::string &damage_type,
                                       const double amount ) {
        require_building_handle( token, *definition, "mutation" );
        definition->armor.push_back( { bodypart, damage_type, amount } );
        return *this;
    }

    static mutation_damage_definition_data parse_damage( const sol::table &options ) {
        mutation_damage_definition_data damage;
        damage.damage_type = options.get_or(
                                 "damage_type", options.get_or( "type", std::string() ) );
        damage.amount = options.get_or( "amount", 0.0 );
        damage.armor_penetration = options.get_or(
                                       "armor_penetration", options.get_or( "arpen", 0.0 ) );
        damage.armor_penetration_multiplier = options.get_or(
                "armor_penetration_multiplier", options.get_or( "arpen_mult", 1.0 ) );
        damage.damage_multiplier = options.get_or(
                                       "damage_multiplier", options.get_or( "damage_mult", 1.0 ) );
        damage.unconditional_armor_penetration_multiplier = options.get_or(
                    "unconditional_armor_penetration_multiplier",
                    options.get_or( "unc_arpen_mult", 1.0 ) );
        damage.unconditional_damage_multiplier = options.get_or(
                    "unconditional_damage_multiplier", options.get_or( "unc_damage_mult", 1.0 ) );
        return damage;
    }

    mutation_definition_handle &attack( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_attack_definition_data attack;
        attack.player_message = read_text_option_with_alias( options, "player_message",
                                "attack_text_u", {}, "mutation attack player message" );
        attack.npc_message = read_text_option_with_alias( options, "npc_message",
                             "attack_text_npc", {}, "mutation attack NPC message" );
        attack.bodypart = options.get_or(
                              "bodypart", options.get_or( "body_part", std::string() ) );
        attack.chance = options.get_or<std::int64_t>( "chance", 0 );
        attack.hardcoded = options.get_or(
                               "hardcoded", options.get_or( "hardcoded_effect", false ) );
        const auto read_strings = [&options]( const char *key, std::vector<std::string> &result ) {
            const sol::optional<sol::table> values =
                options.get<sol::optional<sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array(
                                          *values, std::string( "mutation attack " ) + key, 0, 256 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object value = values->raw_get<sol::object>( index );
                if( !value.is<std::string>() ) {
                    throw std::runtime_error( "mutation attack id lists require strings" );
                }
                result.push_back( value.as<std::string>() );
            }
        };
        read_strings( "required_mutations", attack.required_mutations );
        read_strings( "blocker_mutations", attack.blocker_mutations );
        const auto read_damage = [&options]( const char *key,
        std::vector<mutation_damage_definition_data> &result ) {
            const sol::optional<sol::table> values =
                options.get<sol::optional<sol::table>>( key );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array(
                                          *values, std::string( "mutation attack " ) + key, 0, 64 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object value = values->raw_get<sol::object>( index );
                if( !value.is<sol::table>() ) {
                    throw std::runtime_error( "mutation attack damage requires tables" );
                }
                result.push_back( parse_damage( value.as<sol::table>() ) );
            }
        };
        read_damage( "base_damage", attack.base_damage );
        read_damage( "strength_damage", attack.strength_damage );
        definition->attacks.push_back( std::move( attack ) );
        return *this;
    }

    mutation_definition_handle &reflex( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        std::vector<mutation_reflex_definition_data> group;
        const sol::optional<sol::table> entries =
            options.get<sol::optional<sol::table>>( "conditions" );
        const sol::table source = entries ? *entries : options;
        const std::size_t count = require_dense_array(
                                      source, "mutation reflex conditions", 1, 64 );
        group.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object object = source.raw_get<sol::object>( index );
            if( !object.is<sol::table>() ) {
                throw std::runtime_error( "mutation reflex conditions require tables" );
            }
            const sol::table entry = object.as<sol::table>();
            mutation_reflex_definition_data condition;
            condition.handler = entry.get_or(
                                    "handler", entry.get_or( "condition", std::string() ) );
            condition.message_on = read_text_option_with_alias( entry, "message_on", "msg_on", {},
                                   "mutation reflex activation message" );
            condition.message_on_type = entry.get_or(
                                            "message_on_type", entry.get_or( "msg_on_type", std::string( "neutral" ) ) );
            condition.message_off = read_text_option_with_alias( entry, "message_off", "msg_off", {},
                                    "mutation reflex deactivation message" );
            condition.message_off_type = entry.get_or(
                                             "message_off_type", entry.get_or( "msg_off_type", std::string( "neutral" ) ) );
            group.push_back( std::move( condition ) );
        }
        definition->reflex_triggers.push_back( std::move( group ) );
        return *this;
    }

    mutation_definition_handle &comfort( const sol::table &options ) {
        require_building_handle( token, *definition, "mutation" );
        mutation_comfort_definition_data value;
        value.conditions_or = options.get_or( "conditions_or", false );
        value.base_comfort = options.get_or<std::int64_t>( "base_comfort", 0 );
        value.add_human_comfort = options.get_or( "add_human_comfort", false );
        value.use_better_comfort = options.get_or( "use_better_comfort", false );
        value.add_sleep_aids = options.get_or( "add_sleep_aids", false );
        value.try_message = read_text_option( options, "try_message", {},
                                              "mutation comfort try message" );
        value.try_message_type = options.get_or( "try_message_type", std::string( "neutral" ) );
        value.hint_message = read_text_option( options, "hint_message", {},
                                               "mutation comfort hint message" );
        value.hint_message_type = options.get_or( "hint_message_type", std::string( "neutral" ) );
        value.sleep_message = read_text_option( options, "sleep_message", {},
                                                "mutation comfort sleep message" );
        value.sleep_message_type = options.get_or( "sleep_message_type", std::string( "neutral" ) );
        if( const sol::optional<sol::table> conditions =
                options.get<sol::optional<sol::table>>( "conditions" ) ) {
            const std::size_t count = require_dense_array(
                                          *conditions, "mutation comfort conditions", 0, 64 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object object = conditions->raw_get<sol::object>( index );
                if( !object.is<sol::table>() ) {
                    throw std::runtime_error( "mutation comfort conditions require tables" );
                }
                const sol::table condition = object.as<sol::table>();
                mutation_comfort_condition_definition_data parsed;
                parsed.type = condition.get_or( "type", std::string() );
                parsed.id = condition.get_or( "id", std::string() );
                parsed.flag = condition.get_or( "flag", std::string() );
                parsed.intensity = condition.get_or<std::int64_t>( "intensity", 1 );
                parsed.active = condition.get_or( "active", false );
                parsed.invert = condition.get_or( "invert", false );
                value.conditions.push_back( std::move( parsed ) );
            }
        }
        definition->comfort.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "mutation" );
        return definition->id;
    }
};


} // namespace cata::lua_platform::creatures_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_D_H
