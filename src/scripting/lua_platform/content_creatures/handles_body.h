#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_BODY_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_BODY_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/handles_combat_wounds.h"

namespace cata::lua_platform::creatures_detail
{
struct sub_body_part_definition_handle {
    std::shared_ptr<sub_body_part_definition_data> definition;
    std::shared_ptr<owner_token> token;

    sub_body_part_definition_handle &name( const sol::object &value ) {
        set_authored_text( token, *definition, definition->name, value,
                           "sub-body-part name", "sub body part" );
        return *this;
    }

    sub_body_part_definition_handle &plural_name( const sol::object &value ) {
        set_authored_text( token, *definition, definition->plural_name, value,
                           "sub-body-part plural name", "sub body part" );
        return *this;
    }

    sub_body_part_definition_handle &location_under( const std::string &id ) {
        require_building_handle( token, *definition, "sub body part" );
        if( id.empty() ) {
            throw std::runtime_error( "sub-body-part lower location cannot be empty" );
        }
        if( !definition->locations_under ) {
            definition->locations_under.emplace();
        }
        definition->locations_under->push_back( id );
        return *this;
    }

    sub_body_part_definition_handle &unarmed_damage( const std::string &damage_type,
            const double amount ) {
        require_building_handle( token, *definition, "sub body part" );
        if( damage_type.empty() || !std::isfinite( amount ) ) {
            throw std::runtime_error( "sub-body-part unarmed damage is invalid" );
        }
        definition->unarmed_damage[damage_type] = amount;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "sub body part" );
        return definition->id;
    }
};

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

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_BODY_H
