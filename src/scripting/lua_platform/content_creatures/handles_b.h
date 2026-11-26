#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_B_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_B_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/handles_a.h"

namespace cata::lua_platform::creatures_detail
{
struct body_part_definition_handle {
        std::shared_ptr<body_part_definition_data> definition;
        std::shared_ptr<owner_token> token;

        body_part_definition_handle &name( const sol::object &value ) {
            set_authored_text( token, *definition, definition->name, value,
                               "body-part name", "body part" );
            return *this;
        }

        body_part_definition_handle &plural_name( const sol::object &value ) {
            set_authored_text( token, *definition, definition->plural_name, value,
                               "body-part plural name", "body part" );
            return *this;
        }

        body_part_definition_handle &accusative( const sol::object &value ) {
            set_authored_text( token, *definition, definition->accusative, value,
                               "body-part accusative", "body part" );
            return *this;
        }

        body_part_definition_handle &plural_accusative( const sol::object &value ) {
            set_authored_text( token, *definition, definition->plural_accusative, value,
                               "body-part plural accusative", "body part" );
            return *this;
        }

        body_part_definition_handle &heading( const sol::object &value ) {
            set_authored_text( token, *definition, definition->heading, value,
                               "body-part heading", "body part" );
            return *this;
        }

        body_part_definition_handle &plural_heading( const sol::object &value ) {
            set_authored_text( token, *definition, definition->plural_heading, value,
                               "body-part plural heading", "body part" );
            return *this;
        }

        body_part_definition_handle &encumbrance_text( const sol::object &value ) {
            set_authored_text( token, *definition, definition->encumbrance_text, value,
                               "body-part encumbrance text", "body part" );
            return *this;
        }

        body_part_definition_handle &hp_bar_text( const sol::object &value ) {
            set_authored_text( token, *definition, definition->hp_bar_text, value,
                               "body-part HP bar text", "body part" );
            return *this;
        }

        body_part_definition_handle &sub_part( const std::string &id ) {
            require_building_handle( token, *definition, "body part" );
            if( id.empty() ) {
                throw std::runtime_error( "body-part sub location cannot be empty" );
            }
            definition->sub_parts.push_back( id );
            return *this;
        }

        body_part_definition_handle &limb_type( const std::string &kind,
                                                const sol::optional<double> &weight ) {
            require_building_handle( token, *definition, "body part" );
            const double value = weight.value_or( 1.0 );
            if( kind.empty() || !std::isfinite( value ) || value < 0.0 ) {
                throw std::runtime_error( "body-part limb type is invalid" );
            }
            const auto existing = std::find_if( definition->limb_types.begin(),
            definition->limb_types.end(), [&kind]( const auto & entry ) {
                return entry.first == kind;
            } );
            if( existing == definition->limb_types.end() ) {
                definition->limb_types.emplace_back( kind, value );
            } else {
                existing->second = value;
            }
            return *this;
        }

        body_part_definition_handle &armor( const std::string &damage_type,
                                            const double amount ) {
            return set_damage( definition->armor, damage_type, amount, "armor" );
        }

        body_part_definition_handle &unarmed_damage( const std::string &damage_type,
                const double amount, const sol::optional<double> &armor_penetration ) {
            require_building_handle( token, *definition, "body part" );
            const double penetration = armor_penetration.value_or( 0.0 );
            if( damage_type.empty() || !std::isfinite( amount ) ||
                !std::isfinite( penetration ) || penetration < 0.0 ) {
                throw std::runtime_error( "body-part unarmed damage is invalid" );
            }
            const damage_type_id type( damage_type );
            const damage_unit damage( type, static_cast<float>( amount ),
                                      static_cast<float>( penetration ) );
            const auto found = std::find_if( definition->unarmed_damage.begin(),
            definition->unarmed_damage.end(), [&type]( const damage_unit & entry ) {
                return entry.type == type;
            } );
            if( found == definition->unarmed_damage.end() ) {
                definition->unarmed_damage.push_back( damage );
            } else {
                *found = damage;
            }
            return *this;
        }

        body_part_definition_handle &conditional_flag( const std::string &id ) {
            require_building_handle( token, *definition, "body part" );
            definition->conditional_flags.insert( id );
            return *this;
        }

        body_part_definition_handle &technique( const std::string &id ) {
            require_building_handle( token, *definition, "body part" );
            definition->techniques.emplace( id );
            return *this;
        }

        body_part_definition_handle &weight_encumbrance( const std::int64_t milligrams,
                const int encumbrance ) {
            require_building_handle( token, *definition, "body part" );
            if( milligrams < 0 ) {
                throw std::runtime_error( "body-part encumbrance weight cannot be negative" );
            }
            definition->encumbrance_per_weight[units::from_milligram( milligrams )] = encumbrance;
            return *this;
        }

        body_part_definition_handle &hit_effect( const sol::table &options ) {
            require_building_handle( token, *definition, "body part" );
            bp_onhit_effect effect;
            effect.id = efftype_id( options.get<std::string>( "id" ) );
            effect.global = options.get_or( "global", false );
            effect.dtype = damage_type_id( options.get_or( "damage_type",
                damage_type_id::NULL_ID().str() ) );
            effect.dmg_threshold = options.get_or( "damage_threshold", 1 );
            effect.scale_increment = options.get_or( "scale_increment", 1.0f );
            effect.chance = options.get_or( "chance", 100 );
            effect.chance_dmg_scaling = options.get_or( "chance_scaling", 0.0f );
            effect.intensity = options.get_or( "intensity", 1 );
            effect.intensity_dmg_scaling = options.get_or( "intensity_scaling", 0.0f );
            effect.max_intensity = options.get_or( "max_intensity", INT_MAX );
            effect.duration = options.get_or( "duration", 1 );
            effect.duration_dmg_scaling = options.get_or( "duration_scaling", 0.0f );
            effect.max_duration = options.get_or( "max_duration", INT_MAX );
            definition->hit_effects.push_back( effect );
            return *this;
        }

        body_part_definition_handle &flag( const std::string &id ) {
            require_building_handle( token, *definition, "body part" );
            if( id.empty() ) {
                throw std::runtime_error( "body-part flag cannot be empty" );
            }
            definition->flags.insert( id );
            return *this;
        }

        body_part_definition_handle &limb_score( const std::string &id,
                const double score, const sol::optional<double> &maximum ) {
            require_building_handle( token, *definition, "body part" );
            const double maximum_value = maximum.value_or( score );
            if( id.empty() || !std::isfinite( score ) || !std::isfinite( maximum_value ) ||
                maximum_value < score ) {
                throw std::runtime_error( "body-part limb score is invalid" );
            }
            definition->limb_scores[id] = { score, maximum_value };
            return *this;
        }

        body_part_definition_handle &quality( const std::string &id,
                                              const std::int64_t level,
                                              const sol::optional<double> &disable_fraction ) {
            require_building_handle( token, *definition, "body part" );
            definition->qualities.push_back( {
                id, level, disable_fraction.value_or( 0.0 )
            } );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "body part" );
            return definition->id;
        }

    private:
        body_part_definition_handle &set_damage( std::map<std::string, double> &target,
                const std::string &damage_type, const double amount,
                const std::string_view label ) {
            require_building_handle( token, *definition, "body part" );
            if( damage_type.empty() || !std::isfinite( amount ) || amount < 0.0 ) {
                throw std::runtime_error( "body-part " + std::string( label ) + " is invalid" );
            }
            target[damage_type] = amount;
            return *this;
        }
};

struct wound_type_definition_handle {
        std::shared_ptr<wound_type_definition_data> definition;
        std::shared_ptr<owner_token> token;

        wound_type_definition_handle &name( const sol::object &value ) {
            set_counted_name( token, *definition, definition->name, definition->plural_name,
                              value, "wound name", "wound" );
            return *this;
        }

        wound_type_definition_handle &plural_name( const std::string &value ) {
            set_counted_plural( token, *definition, definition->name, definition->plural_name,
                                value, "wound" );
            return *this;
        }

        wound_type_definition_handle &description( const sol::object &value ) {
            set_authored_text( token, *definition, definition->description, value,
                               "wound description", "wound" );
            return *this;
        }

        wound_type_definition_handle &damage_type( const std::string &id ) {
            require_building_handle( token, *definition, "wound" );
            require_reference( id, "damage type" );
            if( std::find( definition->damage_types.begin(), definition->damage_types.end(), id ) !=
                definition->damage_types.end() ) {
                throw std::runtime_error( "wound damage type must be unique" );
            }
            definition->damage_types.push_back( id );
            return *this;
        }

        wound_type_definition_handle &limb_score( const std::string &id,
                const double penalty ) {
            require_building_handle( token, *definition, "wound" );
            require_reference( id, "limb score" );
            if( !std::isfinite( penalty ) || penalty < 0.0 || penalty > 1.0 ||
                std::any_of( definition->limb_scores.begin(), definition->limb_scores.end(),
            [&id]( const wound_limb_score_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error(
                    "wound limb score requires a unique id and finite 0..1 penalty" );
            }
            definition->limb_scores.push_back( { id, penalty } );
            return *this;
        }

        wound_type_definition_handle &progression( const std::string &id,
                const std::int64_t chance ) {
            require_building_handle( token, *definition, "wound" );
            require_reference( id, "progression wound" );
            if( id == definition->id || chance < 0 || chance > 100 ||
                std::any_of( definition->progressions.begin(), definition->progressions.end(),
            [&id]( const wound_progression_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error(
                    "wound progression requires a unique non-self id and integer 0..100 chance" );
            }
            definition->progressions.push_back( { id, chance } );
            return *this;
        }

        wound_type_definition_handle &require_body_part_type( const std::string &kind ) {
            return body_part_type( kind, true );
        }

        wound_type_definition_handle &forbid_body_part_type( const std::string &kind ) {
            return body_part_type( kind, false );
        }

        std::string id() const {
            require_readable_handle( token, *definition, "wound" );
            return definition->id;
        }

    private:
        static void require_reference( const std::string_view id, const char *kind ) {
            if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( std::string( "wound " ) + kind +
                                          " id is invalid" );
            }
        }

        wound_type_definition_handle &body_part_type( const std::string &kind,
                const bool required ) {
            require_building_handle( token, *definition, "wound" );
            if( kind.empty() || kind.size() > 64 ||
                kind.find( '\0' ) != std::string::npos ||
                !io::string_to_enum_optional<bp_type>( kind ) ) {
                throw std::runtime_error( "wound body-part type is invalid" );
            }
            std::vector<std::string> &target = required ?
                                               definition->required_body_part_types :
                                               definition->forbidden_body_part_types;
            const std::vector<std::string> &opposite = required ?
                definition->forbidden_body_part_types :
                definition->required_body_part_types;
            if( std::find( target.begin(), target.end(), kind ) != target.end() ) {
                throw std::runtime_error( "wound body-part type must be unique" );
            }
            if( std::find( opposite.begin(), opposite.end(), kind ) != opposite.end() ) {
                throw std::runtime_error(
                    "wound cannot both require and forbid one body-part type" );
            }
            target.push_back( kind );
            return *this;
        }
};

struct wound_fix_definition_handle {
        std::shared_ptr<wound_fix_definition_data> definition;
        std::shared_ptr<owner_token> token;

        wound_fix_definition_handle &name( const sol::object &value ) {
            set_authored_text( token, *definition, definition->name, value,
                               "wound-fix name", "wound fix" );
            return *this;
        }

        wound_fix_definition_handle &description( const sol::object &value ) {
            set_authored_text( token, *definition, definition->description, value,
                               "wound-fix description", "wound fix" );
            return *this;
        }

        wound_fix_definition_handle &success_message( const sol::object &value ) {
            set_authored_text( token, *definition, definition->success_message, value,
                               "wound-fix success message", "wound fix" );
            return *this;
        }

        wound_fix_definition_handle &skill( const std::string &id,
                                            const std::int64_t level ) {
            require_building_handle( token, *definition, "wound fix" );
            require_reference( id, "skill" );
            if( level < 0 || level > MAX_SKILL ||
                !definition->skills.emplace( id, level ).second ) {
                throw std::runtime_error(
                    "wound-fix skill requires a unique id and level within the native range" );
            }
            return *this;
        }

        wound_fix_definition_handle &proficiency( const std::string &id,
                const double multiplier, const bool mandatory ) {
            require_building_handle( token, *definition, "wound fix" );
            require_reference( id, "proficiency" );
            if( !std::isfinite( multiplier ) || multiplier <= 0.0 ||
                multiplier > std::numeric_limits<float>::max() ||
                static_cast<float>( multiplier ) <= 0.0f ||
                std::any_of( definition->proficiencies.begin(), definition->proficiencies.end(),
            [&id]( const wound_fix_proficiency_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error(
                    "wound-fix proficiency requires a unique id and positive finite multiplier" );
            }
            definition->proficiencies.push_back( { id, multiplier, mandatory } );
            return *this;
        }

        wound_fix_definition_handle &removes( const std::string &id ) {
            return wound_reference( id, true );
        }

        wound_fix_definition_handle &adds( const std::string &id ) {
            return wound_reference( id, false );
        }

        wound_fix_definition_handle &requires( const std::string &id,
                                               const std::int64_t count ) {
            require_building_handle( token, *definition, "wound fix" );
            require_reference( id, "requirement" );
            if( count <= 0 || count > std::numeric_limits<int>::max() ||
                std::any_of( definition->requirements.begin(), definition->requirements.end(),
            [&id]( const wound_fix_requirement_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error(
                    "wound-fix requirement requires a unique id and positive native count" );
            }
            definition->requirements.push_back( { id, count } );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "wound fix" );
            return definition->id;
        }

    private:
        static void require_reference( const std::string_view id, const char *kind ) {
            if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( std::string( "wound-fix " ) + kind +
                                          " id is invalid" );
            }
        }

        wound_fix_definition_handle &wound_reference( const std::string &id,
                const bool removed ) {
            require_building_handle( token, *definition, "wound fix" );
            require_reference( id, "wound" );
            std::set<std::string> &target = removed ? definition->wounds_removed :
                                            definition->wounds_added;
            const std::set<std::string> &opposite = removed ? definition->wounds_added :
                                                    definition->wounds_removed;
            if( opposite.count( id ) != 0 ) {
                throw std::runtime_error(
                    "wound fix cannot both remove and add one wound type" );
            }
            if( !target.insert( id ).second ) {
                throw std::runtime_error( "wound-fix wound reference must be unique" );
            }
            return *this;
        }
};

struct anatomy_definition_handle {
    std::shared_ptr<anatomy_definition_data> definition;
    std::shared_ptr<owner_token> token;

    anatomy_definition_handle &part( const std::string &id ) {
        require_building_handle( token, *definition, "anatomy" );
        if( id.empty() || std::find( definition->parts.begin(),
                                     definition->parts.end(), id ) != definition->parts.end() ) {
            throw std::runtime_error( "anatomy part needs a unique non-empty id" );
        }
        definition->parts.push_back( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "anatomy" );
        return definition->id;
    }
};

struct body_graph_definition_handle {
    std::shared_ptr<body_graph_definition_data> definition;
    std::shared_ptr<owner_token> token;

    body_graph_definition_handle &row( const std::string &value,
                                       const sol::optional<std::string> &fill ) {
        require_building_handle( token, *definition, "body graph" );
        if( value.empty() ) {
            throw std::runtime_error( "body-graph row cannot be empty" );
        }
        definition->rows.push_back( value );
        if( fill ) {
            if( definition->fill_rows.size() + 1 != definition->rows.size() ) {
                throw std::runtime_error(
                    "body-graph fill rows must be supplied for every row" );
            }
            definition->fill_rows.push_back( *fill );
        } else if( !definition->fill_rows.empty() ) {
            throw std::runtime_error(
                "body-graph fill rows must be supplied for every row" );
        }
        return *this;
    }

    body_graph_definition_handle &part( const std::string &symbol,
                                        const sol::table &options ) {
        require_building_handle( token, *definition, "body graph" );
        body_graph_part_definition_data value;
        value.symbol = symbol;
        value.nested_graph = options.get_or( "nested_graph", std::string() );
        value.selected_color = options.get_or(
                                   "selected_color", std::string( "white" ) );
        value.display_symbol = options.get_or( "display_symbol", std::string() );
        const auto read_ids = []( const sol::optional<sol::table> &source,
        const std::string_view label ) {
            std::vector<std::string> ids;
            if( !source ) {
                return ids;
            }
            const std::size_t count = require_dense_array( *source, label, 0, 256 );
            ids.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object raw = source->raw_get<sol::object>( index );
                if( raw.get_type() != sol::type::string ) {
                    throw std::invalid_argument( std::string( label ) +
                                                 " must contain strings" );
                }
                ids.push_back( raw.as<std::string>() );
            }
            return ids;
        };
        value.body_parts = read_ids(
                               options.get<sol::optional<sol::table>>( "body_parts" ),
                               "body graph body parts" );
        value.sub_body_parts = read_ids(
                                   options.get<sol::optional<sol::table>>( "sub_body_parts" ),
                                   "body graph sub body parts" );
        if( symbol.empty() || std::any_of( definition->parts.begin(),
                                           definition->parts.end(),
        [&symbol]( const body_graph_part_definition_data & existing ) {
        return existing.symbol == symbol;
    } ) ) {
            throw std::runtime_error( "body-graph part needs a unique symbol" );
        }
        definition->parts.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "body graph" );
        return definition->id;
    }
};

} // namespace cata::lua_platform::creatures_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_B_H
