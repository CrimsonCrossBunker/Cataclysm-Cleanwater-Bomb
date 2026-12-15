#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_C_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_C_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_creatures/handles_body.h"

namespace cata::lua_platform::creatures_detail
{
struct monster_definition_handle {
        std::shared_ptr<monster_definition_data> definition;
        std::shared_ptr<owner_token> token;

        monster_definition_handle &name( const sol::object &value ) {
            set_counted_name( token, *definition, definition->name, definition->plural_name,
                              value, "monster name", "monster" );
            definition->authored_options.insert( "name" );
            return *this;
        }

        monster_definition_handle &plural_name( const std::string &value ) {
            set_counted_plural( token, *definition, definition->name, definition->plural_name,
                                value, "monster" );
            return *this;
        }

        monster_definition_handle &description( const sol::object &value ) {
            set_authored_text( token, *definition, definition->description, value,
                               "monster description", "monster" );
            definition->authored_options.insert( "description" );
            return *this;
        }

        monster_definition_handle &material( const std::string &id,
                                             const sol::optional<std::int64_t> &portions ) {
            require_building_handle( token, *definition, "monster" );
            const std::int64_t value = portions.value_or( 1 );
            if( id.empty() || value <= 0 ) {
                throw std::runtime_error( "monster material needs an id and positive portions" );
            }
            definition->materials[id] = value;
            return *this;
        }

        monster_definition_handle &species( const std::string &id ) {
            return insert_id( definition->species, id, "species" );
        }

        monster_definition_handle &category( const std::string &id ) {
            return insert_id( definition->categories, id, "category" );
        }

        monster_definition_handle &flag( const std::string &id ) {
            return insert_id( definition->flags, id, "flag" );
        }

        monster_definition_handle &armor( const std::string &damage_type,
                                          const double amount ) {
            require_building_handle( token, *definition, "monster" );
            if( damage_type.empty() || !std::isfinite( amount ) || amount < 0.0 ) {
                throw std::runtime_error( "monster armor is invalid" );
            }
            definition->armor[damage_type] = amount;
            return *this;
        }

        monster_definition_handle &melee_damage(
            const std::string &damage_type, const double amount,
            const sol::optional<double> &armor_penetration ) {
            require_building_handle( token, *definition, "monster" );
            const double penetration = armor_penetration.value_or( 0.0 );
            if( damage_type.empty() || !std::isfinite( amount ) || amount < 0.0 ||
                !std::isfinite( penetration ) || penetration < 0.0 ) {
                throw std::runtime_error( "monster melee damage is invalid" );
            }
            definition->melee_damage[damage_type] = { amount, penetration };
            return *this;
        }

        monster_definition_handle &attack( const std::string &id,
                                           const sol::optional<double> &cooldown ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || std::any_of( definition->attacks.begin(),
                                           definition->attacks.end(),
            [&id]( const monster_attack_reference_definition_data & value ) {
            return value.id == id;
        } ) ) {
                throw std::runtime_error( "monster attack reference needs a unique id" );
            }
            monster_attack_reference_definition_data attack;
            attack.id = id;
            if( cooldown ) {
                attack.cooldown = *cooldown;
            }
            definition->attacks.push_back( std::move( attack ) );
            return *this;
        }

        monster_definition_handle &on_attack( const std::string &attack_id,
                                              const std::string &handler_id ) {
            require_building_handle( token, *definition, "monster" );
            if( attack_id.empty() || handler_id.empty() ) {
                throw std::runtime_error(
                    "monster attack callback needs attack and handler ids" );
            }
            definition->attack_handlers[attack_id] = handler_id;
            return *this;
        }

        monster_definition_handle &weakpoint_set( const std::string &id ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || std::find( definition->weakpoint_sets.begin(),
                                         definition->weakpoint_sets.end(), id ) !=
                definition->weakpoint_sets.end() ) {
                throw std::runtime_error( "monster weakpoint set needs a unique id" );
            }
            definition->weakpoint_sets.push_back( id );
            return *this;
        }

        monster_definition_handle &weakpoint_family(
            const std::string &proficiency,
            const sol::optional<sol::table> &options ) {
            require_building_handle( token, *definition, "monster" );
            ::weakpoint_family value;
            value.id = options ? options->get_or( "id", proficiency ) : proficiency;
            value.proficiency = proficiency_id( proficiency );
            if( proficiency.empty() || value.id.empty() ) {
                throw std::runtime_error( "monster weakpoint family needs an id and proficiency" );
            }
            if( options ) {
                const auto read_modifier = [&options]( const char *key ) -> std::optional<float> {
                    const sol::optional<double> modifier = options->get<sol::optional<double>>( key );
                    if( !modifier ) {
                        return std::nullopt;
                    }
                    if( !std::isfinite( *modifier ) ||
                        std::abs( *modifier ) > std::numeric_limits<float>::max() ) {
                        throw std::runtime_error( "monster weakpoint family modifier exceeds native range" );
                    }
                    return static_cast<float>( *modifier );
                };
                value.bonus = read_modifier( "bonus" );
                value.penalty = read_modifier( "penalty" );
            }
            auto &families = definition->weakpoint_families;
            families.erase( std::remove_if( families.begin(), families.end(),
            [&value]( const ::weakpoint_family & existing ) {
                return existing.id == value.id;
            } ), families.end() );
            families.push_back( std::move( value ) );
            return *this;
        }

        monster_definition_handle &emission( const std::string &id,
                                             const std::int64_t interval_turns ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || interval_turns <= 0 ) {
                throw std::runtime_error( "monster emission needs an id and positive interval" );
            }
            definition->emissions[id] = interval_turns;
            return *this;
        }

        monster_definition_handle &starting_ammo( const std::string &id,
                const std::int64_t amount ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || amount <= 0 ) {
                throw std::runtime_error( "monster starting ammo needs an id and positive amount" );
            }
            definition->starting_ammo[id] = amount;
            return *this;
        }

        monster_definition_handle &track_scent( const std::string &id ) {
            return insert_id( definition->tracked_scents, id, "tracked scent" );
        }

        monster_definition_handle &ignore_scent( const std::string &id ) {
            return insert_id( definition->ignored_scents, id, "ignored scent" );
        }

        monster_definition_handle &regeneration_modifier( const std::string &effect,
                const std::int64_t amount ) {
            require_building_handle( token, *definition, "monster" );
            if( effect.empty() || amount < std::numeric_limits<int>::min() ||
                amount > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "monster regeneration modifier is invalid" );
            }
            definition->regeneration_modifiers[effect] = amount;
            return *this;
        }

        monster_definition_handle &goal( const std::string &id ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() || std::find( definition->goals.begin(), definition->goals.end(), id ) !=
                definition->goals.end() ) {
                throw std::runtime_error( "monster behavior goal needs a unique id" );
            }
            definition->goals.push_back( id );
            return *this;
        }

        monster_definition_handle &anger_trigger( const std::string &id ) {
            return insert_id( definition->anger_triggers, id, "anger trigger" );
        }

        monster_definition_handle &fear_trigger( const std::string &id ) {
            return insert_id( definition->fear_triggers, id, "fear trigger" );
        }

        monster_definition_handle &placate_trigger( const std::string &id ) {
            return insert_id( definition->placate_triggers, id, "placate trigger" );
        }

        monster_definition_handle &on_death( const std::string &handler_id ) {
            require_building_handle( token, *definition, "monster" );
            if( handler_id.empty() ) {
                throw std::runtime_error( "monster death handler id cannot be empty" );
            }
            definition->death_handler = handler_id;
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "monster" );
            return definition->id;
        }

    private:
        monster_definition_handle &insert_id( std::set<std::string> &target,
                                              const std::string &id, const std::string_view label ) {
            require_building_handle( token, *definition, "monster" );
            if( id.empty() ) {
                throw std::runtime_error( "monster " + std::string( label ) +
                                          " cannot be empty" );
            }
            target.insert( id );
            return *this;
        }
};



// Original runtime handle block 2
struct field_type_definition_handle {
        std::shared_ptr<field_type_definition_data> definition;
        std::shared_ptr<owner_token> token;

        field_type_definition_handle &intensity( const sol::table &options ) {
            require_building_handle( token, *definition, "field type" );
            field_intensity_definition_data value;
            value.name = read_text_option( options, "name", {}, "field intensity name" );
            value.symbol = options.get_or( "symbol", std::string( "%" ) );
            value.color = options.get_or( "color", std::string( "white" ) );
            value.dangerous = options.get_or( "dangerous", false );
            value.transparent = options.get_or( "transparent", true );
            value.move_cost = options.get_or<std::int64_t>( "move_cost", 0 );
            value.upgrade_chance = options.get_or<std::int64_t>( "upgrade_chance", 0 );
            value.upgrade_duration_turns = options.get_or<std::int64_t>(
                                               "upgrade_duration_turns", 0 );
            value.light_emitted = options.get_or( "light_emitted", 0.0 );
            value.local_light_override = options.get_or( "local_light_override", -1.0 );
            value.translucency = options.get_or( "translucency", 0.0 );
            value.concentration = options.get_or<std::int64_t>( "concentration", 1 );
            value.convection_temperature_modifier = options.get_or<std::int64_t>(
                    "convection_temperature_modifier", 0 );
            value.scent_neutralization = options.get_or<std::int64_t>(
                                             "scent_neutralization", 0 );
            definition->intensity_levels.push_back( std::move( value ) );
            return *this;
        }

        field_type_definition_handle &effect( const std::int64_t intensity_index,
                                              const sol::table &options ) {
            require_building_handle( token, *definition, "field type" );
            if( intensity_index <= 0 ||
                static_cast<std::size_t>( intensity_index ) >
                definition->intensity_levels.size() ) {
                throw std::runtime_error( "field effect needs an existing one-based intensity" );
            }
            field_effect_definition_data value;
            value.effect = options.get_or( "effect", std::string() );
            value.duration_min_turns = options.get_or<std::int64_t>(
                                           "duration_min_turns", 0 );
            value.duration_max_turns = options.get_or<std::int64_t>(
                                           "duration_max_turns", value.duration_min_turns );
            value.intensity = options.get_or<std::int64_t>( "intensity", 1 );
            value.body_part = options.get_or( "body_part", std::string() );
            value.environmental = options.get_or( "environmental", true );
            value.message = read_text_option( options, "message", {}, "field effect message" );
            value.npc_message = read_text_option( options, "npc_message", {},
                                                  "field effect NPC message" );
            definition->intensity_levels[static_cast<std::size_t>( intensity_index - 1 )].
            effects.push_back( std::move( value ) );
            return *this;
        }

        field_type_definition_handle &immune_monster( const std::string &id ) {
            return insert_monster( definition->immune_monsters, id, "immune monster" );
        }

        field_type_definition_handle &block_monster( const std::string &id ) {
            return insert_monster( definition->blocked_monsters, id, "blocked monster" );
        }

        std::string id() const {
            require_readable_handle( token, *definition, "field type" );
            return definition->id;
        }

    private:
        field_type_definition_handle &insert_monster( std::set<std::string> &target,
                const std::string &id, const std::string_view label ) {
            require_building_handle( token, *definition, "field type" );
            if( id.empty() ) {
                throw std::runtime_error( std::string( label ) + " cannot be empty" );
            }
            target.insert( id );
            return *this;
        }
};

struct morale_type_definition_handle {
    std::shared_ptr<morale_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    morale_type_definition_handle &text( const sol::object &value ) {
        set_authored_text( token, *definition, definition->text, value,
                           "morale type text", "morale type" );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "morale type" );
        return definition->id;
    }
};

struct disease_type_definition_handle {
    std::shared_ptr<disease_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    disease_type_definition_handle &affected_body_part( const std::string &id ) {
        require_building_handle( token, *definition, "disease type" );
        if( id.empty() ) {
            throw std::runtime_error( "disease affected body-part id cannot be empty" );
        }
        definition->affected_body_parts.insert( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "disease type" );
        return definition->id;
    }
};

} // namespace cata::lua_platform::creatures_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CREATURES_HANDLES_C_H
