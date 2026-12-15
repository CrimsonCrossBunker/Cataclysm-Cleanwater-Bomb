#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_PROFESSIONS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_PROFESSIONS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/impl.h"

namespace cata::lua_platform::character_detail
{
struct movement_mode_definition_handle {
    std::shared_ptr < movement_mode_definition_data > definition;
    std::shared_ptr < owner_token > token;

    movement_mode_definition_handle &messages( const std::string &steed,
            const sol::table &options ) {
        require_building_handle( token, *definition, "movement mode" );
        movement_mode_message_definition_data messages;
        messages.steed = steed;
        messages.prepare = detail::read_singular_text(
                               options.get < sol::object > ( "prepare" ), "", "movement-mode prepare message" );
        messages.success = detail::read_singular_text(
                               options.get < sol::object > ( "success" ), "", "movement-mode success message" );
        messages.failure = detail::read_singular_text_or(
                               options.get < sol::object > ( "failure" ), messages.failure,
                               "movement-mode failure message" );
        if( messages.prepare.empty() || messages.success.empty() || messages.failure.empty() ) {
            throw std::runtime_error( "movement-mode messages cannot be empty" );
        }
        definition->messages.push_back( std::move( messages ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "movement mode" );
        return definition->id;
    }
};

struct profession_definition_handle {
    std::shared_ptr < profession_definition_data > definition;
    std::shared_ptr < owner_token > token;

    profession_definition_handle &items( const std::string &both,
                                         const std::string &male,
                                         const std::string &female ) {
        require_building_handle( token, *definition, "profession" );
        definition->items_both = both.empty() ? "EMPTY_GROUP" : both;
        definition->items_male = male.empty() ? "EMPTY_GROUP" : male;
        definition->items_female = female.empty() ? "EMPTY_GROUP" : female;
        return *this;
    }

    profession_definition_handle &requirement( const std::string &achievement ) {
        require_building_handle( token, *definition, "profession" );
        definition->requirements.push_back( achievement );
        return *this;
    }

    profession_definition_handle &skill( const std::string &skill,
                                         const std::int64_t level ) {
        require_building_handle( token, *definition, "profession" );
        definition->skills.emplace_back( skill, level );
        return *this;
    }

    profession_definition_handle &addiction( const std::string &type,
            const std::int64_t intensity ) {
        require_building_handle( token, *definition, "profession" );
        definition->addictions.push_back( { type, intensity } );
        return *this;
    }

    profession_definition_handle &cbm( const std::string &bionic ) {
        require_building_handle( token, *definition, "profession" );
        definition->cbms.push_back( bionic );
        return *this;
    }

    profession_definition_handle &proficiency( const std::string &proficiency ) {
        require_building_handle( token, *definition, "profession" );
        definition->proficiencies.push_back( proficiency );
        return *this;
    }

    profession_definition_handle &recipe( const std::string &recipe ) {
        require_building_handle( token, *definition, "profession" );
        definition->recipes.push_back( recipe );
        return *this;
    }

    profession_definition_handle &trait( const std::string &trait,
                                         const std::string &variant ) {
        require_building_handle( token, *definition, "profession" );
        definition->traits.push_back( { trait, variant } );
        return *this;
    }

    profession_definition_handle &forbid_trait( const std::string &trait ) {
        require_building_handle( token, *definition, "profession" );
        definition->forbidden_traits.push_back( trait );
        return *this;
    }

    profession_definition_handle &flag( const std::string &flag ) {
        require_building_handle( token, *definition, "profession" );
        definition->flags.push_back( flag );
        return *this;
    }

    profession_definition_handle &hobby( const std::string &profession ) {
        require_building_handle( token, *definition, "profession" );
        definition->hobbies.push_back( profession );
        return *this;
    }

    profession_definition_handle &martial_art( const std::string &style ) {
        require_building_handle( token, *definition, "profession" );
        definition->martial_arts.push_back( style );
        return *this;
    }

    profession_definition_handle &martial_art_choice( const std::string &style ) {
        require_building_handle( token, *definition, "profession" );
        definition->martial_arts_choices.push_back( style );
        return *this;
    }

    profession_definition_handle &pet( const std::string &monster,
                                       const std::int64_t amount ) {
        require_building_handle( token, *definition, "profession" );
        definition->pets.emplace_back( monster, amount );
        return *this;
    }

    profession_definition_handle &spell( const std::string &spell,
                                         const std::int64_t level ) {
        require_building_handle( token, *definition, "profession" );
        definition->spells.emplace_back( spell, level );
        return *this;
    }

    profession_definition_handle &mission( const std::string &mission ) {
        require_building_handle( token, *definition, "profession" );
        definition->missions.push_back( mission );
        return *this;
    }

    profession_definition_handle &on_start( const std::string &handler_id ) {
        require_building_handle( token, *definition, "profession" );
        if( handler_id.empty() ) {
            throw std::runtime_error(
                "profession start handler id cannot be empty" );
        }
        definition->start_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "profession" );
        return definition->id;
    }
};

struct profession_group_definition_handle {
    std::shared_ptr < profession_group_definition_data > definition;
    std::shared_ptr < owner_token > token;

    profession_group_definition_handle &profession( const std::string &profession_id ) {
        require_building_handle( token, *definition, "profession group" );
        if( profession_id.empty() ) {
            throw std::runtime_error( "profession-group entry id cannot be empty" );
        }
        definition->professions.push_back( profession_id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "profession group" );
        return definition->id;
    }
};

struct widget_definition_handle {
    std::shared_ptr < widget_definition_data > definition;
    std::shared_ptr < owner_token > token;

    static widget_clause_definition_data parse_clause( const sol::table &options ) {
        widget_clause_definition_data clause;
        clause.id = options.get_or( "id", std::string() );
        clause.symbol = options.get_or( "symbol", options.get_or( "sym", std::string() ) );
        clause.text = detail::read_singular_text( options["text"], {}, "widget clause text" );
        clause.color = options.get_or( "color", std::string() );
        clause.value = options.get_or < std::int64_t > (
                           "value", std::numeric_limits < int >::min() );
        clause.condition_handler = options.get_or(
                                       "condition", options.get_or( "condition_handler", std::string() ) );
        clause.parse_tags = options.get_or( "parse_tags", false );
        if( const sol::optional < sol::table > children =
                options.get < sol::optional < sol::table>>( "widgets" ) ) {
            const std::size_t count = require_dense_array(
                                          *children, "widget clause children", 0, 1024 );
            clause.widgets.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object value = children->raw_get < sol::object > ( index );
                if( !value.is < std::string > () ) {
                    throw std::runtime_error( "widget clause children must contain widget ids" );
                }
                clause.widgets.push_back( value.as < std::string > () );
            }
        }
        return clause;
    }

    widget_definition_handle &bodypart( const std::string &bodypart ) {
        require_building_handle( token, *definition, "widget" );
        definition->bodyparts.push_back( bodypart );
        return *this;
    }

    widget_definition_handle &color( const std::string &color ) {
        require_building_handle( token, *definition, "widget" );
        definition->colors.push_back( color );
        return *this;
    }

    widget_definition_handle &break_at( const std::int64_t percentage ) {
        require_building_handle( token, *definition, "widget" );
        definition->breaks.push_back( percentage );
        return *this;
    }

    widget_definition_handle &child( const std::string &widget ) {
        require_building_handle( token, *definition, "widget" );
        definition->widgets.push_back( widget );
        return *this;
    }

    widget_definition_handle &flag( const std::string &flag ) {
        require_building_handle( token, *definition, "widget" );
        definition->flags.push_back( flag );
        return *this;
    }

    widget_definition_handle &clause( const sol::table &options ) {
        require_building_handle( token, *definition, "widget" );
        definition->clauses.push_back( parse_clause( options ) );
        return *this;
    }

    widget_definition_handle &default_clause( const sol::table &options ) {
        require_building_handle( token, *definition, "widget" );
        definition->default_clause = parse_clause( options );
        return *this;
    }

    widget_definition_handle &custom_value( const std::string &handler ) {
        require_building_handle( token, *definition, "widget" );
        definition->variable = "custom";
        definition->custom_handler = handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "widget" );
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

} // namespace cata::lua_platform::character_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_PROFESSIONS_H
