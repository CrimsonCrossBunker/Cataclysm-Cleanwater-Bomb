#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_COMBAT_WOUNDS_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_COMBAT_WOUNDS_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/handles_effects.h"

namespace cata::lua_platform::creatures_detail
{
struct monster_attack_definition_handle {
    std::shared_ptr<monster_attack_definition_data> definition;
    std::shared_ptr<owner_token> token;

    monster_attack_definition_handle &policy( const std::string &handler ) {
        require_building_handle( token, *definition, "monster attack" );
        if( handler.empty() ) {
            throw std::runtime_error( "monster attack policy cannot be empty" );
        }
        definition->handler = handler;
        return *this;
    }

    monster_attack_definition_handle &melee( const sol::table &options ) {
        require_building_handle( token, *definition, "monster attack" );
        monster_melee_definition melee{};
        melee.move_cost = options.get_or<std::int64_t>( "move_cost", 100 );
        melee.minimum_hit_size = options.get_or<std::int64_t>( "minimum_hit_size", -1 );
        melee.dodgeable = options.get_or( "dodgeable", true );
        melee.blockable = options.get_or( "blockable", true );
        if( const auto damage = options.get<sol::optional<sol::table>>( "damage" ) ) {
            melee.damage.emplace();
            const std::size_t count = require_dense_array( *damage, "monster melee damage", 0, 4096 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::table unit = damage->get<sol::table>( index );
                melee.damage->push_back( {
                    unit.get_or( "type", std::string() ), unit.get_or( "amount", 0.0 ),
                    unit.get_or( "armor_penetration", 0.0 ), unit.get_or( "armor_multiplier", 1.0 )
                } );
            }
        }
        for( std::size_t index = 0; index < melee_message_fields.size(); ++index ) {
            const char *key = melee_message_fields[index].first;
            const sol::object value = options[key];
            if( value.valid() && value.get_type() != sol::type::nil ) {
                melee.messages[index] = read_singular_text( value, {}, key );
            }
        }
        definition->melee = std::move( melee );
        return *this;
    }

    monster_attack_definition_handle &on_hit( const std::string &handler ) {
        require_building_handle( token, *definition, "monster attack" );
        if( handler.empty() ) {
            throw std::runtime_error( "monster attack hit handler cannot be empty" );
        }
        definition->hit_handler = handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "monster attack" );
        return definition->id;
    }
};

struct weakpoint_set_definition_handle {
        using damage_value_map = std::map<std::string, double>;

        std::shared_ptr<weakpoint_set_definition_data> definition;
        std::shared_ptr<owner_token> token;

        weakpoint_set_definition_handle &weakpoint( const sol::table &options ) {
            require_building_handle( token, *definition, "weakpoint set" );
            weakpoint_definition_data value;
            value.id = options.get_or( "id", std::string() );
            value.name = read_text_option( options, "name", {}, "weakpoint name" );
            value.coverage = options.get_or( "coverage", 100.0 );
            value.good = options.get_or( "good", true );
            value.head = options.get_or( "head", false );
            if( value.id.empty() || std::any_of(
                    definition->weakpoints.begin(), definition->weakpoints.end(),
            [&value]( const weakpoint_definition_data & existing ) {
            return existing.id == value.id;
        } ) ) {
                throw std::runtime_error( "weakpoint needs a unique non-empty id" );
            }
            definition->weakpoints.push_back( std::move( value ) );
            return *this;
        }

        weakpoint_set_definition_handle &armor_multiplier(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value ) {
            return set_damage_value( weakpoint_id, damage_type, value,
            []( weakpoint_definition_data & point ) -> damage_value_map & {
                return point.armor_multipliers;
            }, "armor multiplier" );
        }

        weakpoint_set_definition_handle &armor_penalty(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value ) {
            return set_damage_value( weakpoint_id, damage_type, value,
            []( weakpoint_definition_data & point ) -> damage_value_map & {
                return point.armor_penalties;
            }, "armor penalty" );
        }

        weakpoint_set_definition_handle &damage_multiplier(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value ) {
            return set_damage_value( weakpoint_id, damage_type, value,
            []( weakpoint_definition_data & point ) -> damage_value_map & {
                return point.damage_multipliers;
            }, "damage multiplier" );
        }

        weakpoint_set_definition_handle &critical_multiplier(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value ) {
            return set_damage_value( weakpoint_id, damage_type, value,
            []( weakpoint_definition_data & point ) -> damage_value_map & {
                return point.critical_multipliers;
            }, "critical multiplier" );
        }

        weakpoint_set_definition_handle &effect( const std::string &weakpoint_id,
                const sol::table &options ) {
            require_building_handle( token, *definition, "weakpoint set" );
            weakpoint_effect_definition_data value;
            value.effect = options.get_or( "effect", std::string() );
            value.chance = options.get_or( "chance", 100.0 );
            value.permanent = options.get_or( "permanent", false );
            value.duration_min_turns = options.get_or<std::int64_t>(
                                           "duration_min_turns", 0 );
            value.duration_max_turns = options.get_or<std::int64_t>(
                                           "duration_max_turns", value.duration_min_turns );
            value.intensity_min = options.get_or<std::int64_t>( "intensity_min", 1 );
            value.intensity_max = options.get_or<std::int64_t>(
                                      "intensity_max", value.intensity_min );
            value.damage_required_min = options.get_or( "damage_required_min", 0.0 );
            value.damage_required_max = options.get_or(
                                            "damage_required_max", 100.0 );
            value.message = read_text_option( options, "message", {},
                                              "weakpoint effect message" );
            value.handler = options.get_or(
                                "on_apply",
                                options.get_or( "handler", std::string() ) );
            require_weakpoint( weakpoint_id ).effects.push_back( std::move( value ) );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "weakpoint set" );
            return definition->id;
        }

    private:
        weakpoint_definition_data &require_weakpoint( const std::string &id ) {
            const auto found = std::find_if(
                                   definition->weakpoints.begin(), definition->weakpoints.end(),
            [&id]( const weakpoint_definition_data & point ) {
                return point.id == id;
            } );
            if( found == definition->weakpoints.end() ) {
                throw std::runtime_error(
                    "weakpoint metadata requires an id staged earlier on this definition" );
            }
            return *found;
        }

        template<typename Select>
        weakpoint_set_definition_handle &set_damage_value(
            const std::string &weakpoint_id, const std::string &damage_type,
            const double value, Select select, const std::string_view label ) {
            require_building_handle( token, *definition, "weakpoint set" );
            if( damage_type.empty() || !std::isfinite( value ) ) {
                throw std::runtime_error( "weakpoint " + std::string( label ) +
                                          " needs a damage type and finite value" );
            }
            select( require_weakpoint( weakpoint_id ) )[damage_type] = value;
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

} // namespace cata::lua_platform::creatures_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_COMBAT_WOUNDS_H
