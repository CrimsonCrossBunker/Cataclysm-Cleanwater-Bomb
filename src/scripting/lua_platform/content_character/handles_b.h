#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_B_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_B_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/handles_a.h"

namespace cata::lua_platform::character_detail
{
struct spell_definition_handle {
    std::shared_ptr < spell_definition_data > definition;
    std::shared_ptr < owner_token > token;

    spell_definition_handle &target( const std::string &target ) {
        require_building_handle( token, *definition, "spell" );
        definition->valid_targets.push_back( target );
        return *this;
    }

    spell_definition_handle &flag( const std::string &flag ) {
        require_building_handle( token, *definition, "spell" );
        definition->flags.push_back( flag );
        return *this;
    }

    spell_definition_handle &target_monster( const std::string &monster ) {
        require_building_handle( token, *definition, "spell" );
        definition->targeted_monsters.push_back( monster );
        return *this;
    }

    spell_definition_handle &target_species( const std::string &species ) {
        require_building_handle( token, *definition, "spell" );
        definition->targeted_species.push_back( species );
        return *this;
    }

    spell_definition_handle &ignore_species( const std::string &species ) {
        require_building_handle( token, *definition, "spell" );
        definition->ignored_species.push_back( species );
        return *this;
    }

    spell_definition_handle &bodypart( const std::string &bodypart ) {
        require_building_handle( token, *definition, "spell" );
        definition->affected_bodyparts.push_back( bodypart );
        return *this;
    }

    spell_definition_handle &extra_spell( const sol::table &options ) {
        require_building_handle( token, *definition, "spell" );
        definition->additional_spells.push_back(
            enchantment_definition_handle::parse_spell( options ) );
        return *this;
    }

    spell_definition_handle &learn_spell( const std::string &spell,
                                          const std::int64_t level ) {
        require_building_handle( token, *definition, "spell" );
        definition->learned_spells.emplace_back( spell, level );
        return *this;
    }

    spell_definition_handle &stat( const std::string &name, const double value ) {
        require_building_handle( token, *definition, "spell" );
        const auto found = definition->stats.find( name );
        if( found == definition->stats.end() ) {
            throw std::runtime_error( "unknown spell stat '" + name + "'" );
        }
        found->second = value;
        definition->stat_maximums.erase( name );
        definition->stat_handlers.erase( name );
        return *this;
    }

    spell_definition_handle &stat_range( const std::string &name,
                                         const double minimum,
                                         const double maximum ) {
        require_building_handle( token, *definition, "spell" );
        const auto found = definition->stats.find( name );
        if( found == definition->stats.end() ) {
            throw std::runtime_error( "unknown spell stat '" + name + "'" );
        }
        found->second = minimum;
        definition->stat_maximums[name] = maximum;
        definition->stat_handlers.erase( name );
        return *this;
    }

    spell_definition_handle &dynamic_stat( const std::string &name,
                                           const std::string &handler ) {
        require_building_handle( token, *definition, "spell" );
        if( definition->stats.count( name ) == 0 ) {
            throw std::runtime_error( "unknown spell stat '" + name + "'" );
        }
        definition->stat_maximums.erase( name );
        definition->stat_handlers[name] = handler;
        return *this;
    }

    spell_definition_handle &lua_effect( const std::string &handler ) {
        require_building_handle( token, *definition, "spell" );
        definition->effect = "lua";
        definition->effect_handler = handler;
        definition->effect_per_impact = false;
        return *this;
    }

    spell_definition_handle &lua_impact( const std::string &handler ) {
        lua_effect( handler );
        definition->effect_per_impact = true;
        return *this;
    }

    spell_definition_handle &caster_when( const std::string &handler,
                                          const sol::object &failure_message ) {
        require_building_handle( token, *definition, "spell" );
        authored_text message = read_singular_text(
                                    failure_message, {}, "spell caster failure message" );
        definition->caster_condition_handler = handler;
        definition->caster_condition_fail_message = std::move( message );
        return *this;
    }

    spell_definition_handle &target_when( const std::string &handler,
                                          const sol::object &failure_message ) {
        require_building_handle( token, *definition, "spell" );
        authored_text message = read_singular_text(
                                    failure_message, {}, "spell target failure message" );
        definition->target_condition_handler = handler;
        definition->target_condition_fail_message = std::move( message );
        return *this;
    }

    spell_definition_handle &progression( const std::string &level_handler,
                                          const std::string &experience_handler ) {
        require_building_handle( token, *definition, "spell" );
        if( level_handler.empty() || experience_handler.empty() ) {
            throw std::runtime_error( "spell progression needs two named handlers" );
        }
        definition->get_level_formula = level_handler;
        definition->exp_for_level_formula = experience_handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "spell" );
        return definition->id;
    }
};

struct mission_definition_handle {
    std::shared_ptr < mission_definition_data > definition;
    std::shared_ptr < owner_token > token;

    mission_definition_handle &origin( const std::string &origin ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->origins.push_back( origin );
        return *this;
    }

    mission_definition_handle &dialogue( const std::string &phase,
                                         const std::string &text ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->dialogue[phase] = text;
        return *this;
    }

    mission_definition_handle &reward( const double value, const std::string &description,
                                       const sol::optional<std::string> &quantity_variable = {} ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->likely_rewards.push_back( {
            value, description, quantity_variable.value_or( std::string() )
        } );
        return *this;
    }

    mission_definition_handle &deadline( const std::int64_t minimum_turns,
                                         const sol::optional < std::int64_t > &maximum_turns ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->deadline_min_turns = minimum_turns;
        definition->deadline_max_turns = maximum_turns ?
                                         std::optional < std::int64_t > ( *maximum_turns ) : std::nullopt;
        definition->deadline_handler.clear();
        return *this;
    }

    mission_definition_handle &dynamic_deadline( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->deadline_handler = handler;
        definition->deadline_max_turns.reset();
        return *this;
    }

    mission_definition_handle &place_when( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->place_handler = handler;
        return *this;
    }

    mission_definition_handle &start_with( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->start_handler = handler;
        return *this;
    }

    mission_definition_handle &finish_with( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->end_handler = handler;
        return *this;
    }

    mission_definition_handle &fail_with( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->fail_handler = handler;
        return *this;
    }

    mission_definition_handle &complete_when( const std::string &handler ) {
        require_building_handle( token, *definition, "mission definition" );
        definition->goal = "MGOAL_CONDITION";
        definition->goal_condition_handler = handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "mission definition" );
        return definition->id;
    }
};

struct profession_item_substitution_definition_handle {
    std::shared_ptr < profession_item_substitution_definition_data > definition;
    std::shared_ptr < owner_token > token;

    static std::vector < std::string > traits( const sol::table &options,
            const std::string &key ) {
        const sol::optional < sol::table > values =
            options.get < sol::optional < sol::table>>( key );
        if( !values ) {
            return {};
        }
        const std::size_t count = require_dense_array(
                                      *values, "profession item substitution " + key, 0, 64 );
        std::vector < std::string > result;
        result.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object value = values->raw_get < sol::object > ( index );
            if( !value.is < std::string > () ) {
                throw std::runtime_error(
                    "profession item substitution trait lists require strings" );
            }
            result.push_back( value.as < std::string > () );
        }
        return result;
    }

    profession_item_substitution_definition_handle &when(
        const sol::table &conditions, const sol::table &replacements ) {
        require_building_handle( token, *definition, "profession item substitution" );
        if( definition->rules.size() >= 256 ) {
            throw std::runtime_error(
                "profession item substitution exceeds the Platform rule limit" );
        }
        detail::profession_item_substitution_native_rule rule;
        rule.requirements.present = traits( conditions, "present" );
        rule.requirements.absent = traits( conditions, "absent" );
        const std::size_t count = require_dense_array(
                                      replacements,
                                      "profession item substitution replacements", 1, 64 );
        rule.replacements.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object value = replacements.raw_get < sol::object > ( index );
            detail::profession_item_substitution_native_replacement replacement;
            if( value.is < std::string > () ) {
                replacement.item = value.as < std::string > ();
            } else if( value.is < sol::table > () ) {
                const sol::table options = value.as < sol::table > ();
                replacement.item = options.get_or( "item", std::string() );
                replacement.ratio = options.get_or( "ratio", 1.0 );
            } else {
                throw std::runtime_error(
                    "profession item replacements require item ids or option tables" );
            }
            rule.replacements.push_back( std::move( replacement ) );
        }
        definition->rules.push_back( std::move( rule ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "profession item substitution" );
        return definition->id;
    }
};

struct profession_item_bonus_definition_handle {
    std::shared_ptr < profession_item_bonus_definition_data > definition;
    std::shared_ptr < owner_token > token;

    profession_item_bonus_definition_handle &when( const sol::table &conditions ) {
        require_building_handle( token, *definition, "profession item bonus" );
        if( definition->requirements.size() >= 256 ) {
            throw std::runtime_error(
                "profession item bonus exceeds the Platform condition limit" );
        }
        detail::profession_item_substitution_native_requirement requirements;
        requirements.present = profession_item_substitution_definition_handle::traits(
                                   conditions, "present" );
        requirements.absent = profession_item_substitution_definition_handle::traits(
                                  conditions, "absent" );
        definition->requirements.push_back( std::move( requirements ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "profession item bonus" );
        return definition->id;
    }
};

struct technique_definition_handle {
    std::shared_ptr < technique_definition_data > definition;
    std::shared_ptr < owner_token > token;

    technique_definition_handle &weapon_category( const std::string &value ) {
        require_building_handle( token, *definition, "technique" );
        if( value.empty() ) {
            throw std::runtime_error( "technique weapon category cannot be empty" );
        }
        definition->weapon_categories.insert( value );
        return *this;
    }

    technique_definition_handle &damage_multiplier( const std::string &type, const double value ) {
        require_building_handle( token, *definition, "technique" );
        if( type.empty() || !std::isfinite( value ) || value <= 0 || value > 10 ) {
            throw std::runtime_error( "technique damage multiplier must be in (0, 10]" );
        }
        definition->damage_multipliers[type] = value;
        return *this;
    }

    technique_definition_handle &move_cost_multiplier( const double value ) {
        require_building_handle( token, *definition, "technique" );
        if( !std::isfinite( value ) || value <= 0 || value > 10 ) {
            throw std::runtime_error( "technique move-cost multiplier must be in (0, 10]" );
        }
        definition->move_cost_multiplier = value;
        return *this;
    }

    technique_definition_handle &accuracy_bonus( const double value ) {
        require_building_handle( token, *definition, "technique" );
        if( !std::isfinite( value ) || value < -20 || value > 20 ) {
            throw std::runtime_error( "technique accuracy bonus must be in [-20, 20]" );
        }
        definition->accuracy_bonus = value;
        return *this;
    }

    technique_definition_handle &style( const std::string &value ) {
        require_building_handle( token, *definition, "technique" );
        if( value.empty() ) {
            throw std::runtime_error( "technique style id cannot be empty" );
        }
        definition->styles.insert( value );
        return *this;
    }

    technique_definition_handle &flag( const std::string &value ) {
        require_building_handle( token, *definition, "technique" );
        if( value.empty() ) {
            throw std::runtime_error( "technique flag id cannot be empty" );
        }
        definition->flags.insert( value );
        return *this;
    }

    technique_definition_handle &attack_vector( const std::string &value ) {
        require_building_handle( token, *definition, "technique" );
        if( value.empty() ) {
            throw std::runtime_error( "technique attack-vector id cannot be empty" );
        }
        definition->attack_vectors.push_back( value );
        return *this;
    }

    technique_definition_handle &requires_skill( const std::string &skill,
            const std::int64_t level ) {
        require_building_handle( token, *definition, "technique" );
        if( skill.empty() || level < 0 ) {
            throw std::runtime_error( "technique skill requirement must be non-negative" );
        }
        definition->min_skills.emplace_back( skill, level );
        return *this;
    }

    technique_definition_handle &on_apply( const std::string &handler_id ) {
        require_building_handle( token, *definition, "technique" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "technique application handler id cannot be empty" );
        }
        definition->apply_handler = handler_id;
        return *this;
    }

    technique_definition_handle &cooldown_duration( const std::string &handler_id ) {
        require_building_handle( token, *definition, "technique" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "technique cooldown handler id cannot be empty" );
        }
        definition->cooldown_handler = handler_id;
        return *this;
    }

    technique_definition_handle &active_when( const std::string &handler_id ) {
        require_building_handle( token, *definition, "technique" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "technique condition handler id cannot be empty" );
        }
        definition->condition_handler = handler_id;
        return *this;
    }

    technique_definition_handle &charge_damage( const std::string &handler_id ) {
        require_building_handle( token, *definition, "technique" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "technique charge damage handler id cannot be empty" );
        }
        definition->charge_damage_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "technique" );
        return definition->id;
    }
};

struct martial_art_definition_handle {
    std::shared_ptr < martial_art_definition_data > definition;
    std::shared_ptr < owner_token > token;

    martial_art_definition_handle &autolearn( const std::string &skill,
            const std::int64_t level ) {
        require_building_handle( token, *definition, "martial art" );
        if( skill.empty() || level < 0 ) {
            throw std::runtime_error( "martial-art autolearn skill must be non-negative" );
        }
        definition->autolearn_skills.emplace_back( skill, level );
        return *this;
    }

    martial_art_definition_handle &technique( const std::string &value ) {
        require_building_handle( token, *definition, "martial art" );
        if( value.empty() ) {
            throw std::runtime_error( "martial-art technique id cannot be empty" );
        }
        definition->techniques.push_back( value );
        return *this;
    }

    martial_art_definition_handle &weapon( const std::string &value ) {
        require_building_handle( token, *definition, "martial art" );
        if( value.empty() ) {
            throw std::runtime_error( "martial-art weapon id cannot be empty" );
        }
        definition->weapons.push_back( value );
        return *this;
    }

    martial_art_definition_handle &weapon_category( const std::string &value ) {
        require_building_handle( token, *definition, "martial art" );
        if( value.empty() ) {
            throw std::runtime_error( "martial-art weapon-category id cannot be empty" );
        }
        definition->weapon_categories.push_back( value );
        return *this;
    }

    martial_art_definition_handle &on( const std::string &phase,
                                       const std::string &handler_id ) {
        require_building_handle( token, *definition, "martial art" );
        if( !martialart::is_lifecycle_phase( phase ) ) {
            throw std::runtime_error( "unknown martial-art phase '" + phase + "'" );
        }
        if( handler_id.empty() ) {
            throw std::runtime_error( "martial-art handler id cannot be empty" );
        }
        definition->handlers[phase] = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "martial art" );
        return definition->id;
    }
};

} // namespace cata::lua_platform::character_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_B_H
