#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_ABILITIES_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_ABILITIES_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/content_character/impl.h"

namespace cata::lua_platform::character_detail
{
struct magic_type_definition_handle {
    std::shared_ptr < magic_type_definition_data > definition;
    std::shared_ptr < owner_token > token;

    magic_type_definition_handle &cannot_cast_when( const std::string &flag ) {
        require_building_handle( token, *definition, "magic type" );
        if( flag.empty() ) {
            throw std::runtime_error( "magic-type casting flag cannot be empty" );
        }
        definition->cannot_cast_flags.insert( flag );
        return *this;
    }

    magic_type_definition_handle &progression( const std::string &level_handler,
            const std::string &experience_handler ) {
        require_building_handle( token, *definition, "magic type" );
        if( level_handler.empty() || experience_handler.empty() ) {
            throw std::runtime_error( "magic-type progression needs two named handlers" );
        }
        definition->level_for_experience_handler = level_handler;
        definition->experience_for_level_handler = experience_handler;
        return *this;
    }

    magic_type_definition_handle &casting_experience( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type casting-experience handler cannot be empty" );
        }
        definition->casting_experience_handler = handler_id;
        return *this;
    }

    magic_type_definition_handle &failure_chance( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type failure-chance handler cannot be empty" );
        }
        definition->failure_chance_handler = handler_id;
        return *this;
    }

    magic_type_definition_handle &failure_cost( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type failure-cost handler cannot be empty" );
        }
        definition->failure_cost_handler = handler_id;
        return *this;
    }

    magic_type_definition_handle &failure_experience( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type failure-experience handler cannot be empty" );
        }
        definition->failure_experience_handler = handler_id;
        return *this;
    }

    magic_type_definition_handle &on_failure( const std::string &handler_id ) {
        require_building_handle( token, *definition, "magic type" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "magic-type failure handler cannot be empty" );
        }
        definition->failure_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "magic type" );
        return definition->id;
    }
};

struct enchantment_definition_handle {
    std::shared_ptr < enchantment_definition_data > definition;
    std::shared_ptr < owner_token > token;

    static enchantment_fake_spell_definition_data parse_spell( const sol::table &options ) {
        enchantment_fake_spell_definition_data spell;
        spell.spell = options.get_or( "id", options.get_or( "spell", std::string() ) );
        if( const sol::optional < std::int64_t > maximum =
                options.get < sol::optional < std::int64_t>>( "max_level" ) ) {
            spell.max_level = *maximum;
        }
        spell.level = options.get_or < std::int64_t > ( "level", fake_spell::level_default );
        spell.self = options.get_or( "self", fake_spell::self_default );
        spell.trigger_once_in = options.get_or < std::int64_t > (
                                    "trigger_once_in", fake_spell::trigger_once_in_default );
        spell.trigger_message = read_singular_text(
                                    options.get < sol::object > ( "trigger_message" ), {}, "spell trigger message" );
        spell.npc_trigger_message = read_singular_text(
                                        options.get < sol::object > ( "npc_trigger_message" ), {}, "NPC spell trigger message" );
        return spell;
    }

    enchantment_definition_handle &modifier( const std::string &kind,
            const std::string &target, const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        enchantment_modifier_definition_data value;
        value.kind = kind;
        value.target = target;
        value.part = options.get_or( "part", std::string() );
        if( const sol::optional < double > add = options.get < sol::optional<double >> ( "add" ) ) {
            value.add = *add;
        }
        if( const sol::optional < double > multiply =
                options.get < sol::optional < double>>( "multiply" ) ) {
            value.multiply = *multiply;
        }
        value.add_handler = options.get_or( "add_handler", std::string() );
        value.multiply_handler = options.get_or( "multiply_handler", std::string() );
        const auto load_ids = [&]( const char *key ) {
            std::optional<std::vector<std::string>> ids;
            if( const auto list = options.get<sol::optional<sol::table>>( key ) ) {
                const std::size_t count = require_dense_array( *list, key, 0, 256 );
                ids.emplace();
                ids->reserve( count );
                for( std::size_t index = 1; index <= count; ++index ) {
                    ids->push_back( list->raw_get<std::string>( index ) );
                }
            }
            return ids;
        };
        value.load_skills = load_ids( "load_skills" );
        value.load_spell_levels = load_ids( "load_spell_levels" );
        definition->modifiers.push_back( std::move( value ) );
        return *this;
    }

    enchantment_definition_handle &value( const std::string &target,
                                          const sol::table &options ) {
        return modifier( "value", target, options );
    }

    enchantment_definition_handle &skill( const std::string &target,
                                          const sol::table &options ) {
        return modifier( "skill", target, options );
    }

    enchantment_definition_handle &custom( const std::string &target,
                                           const sol::table &options ) {
        return modifier( "custom", target, options );
    }

    enchantment_definition_handle &encumbrance( const std::string &bodypart,
            const sol::table &options ) {
        return modifier( "encumbrance", bodypart, options );
    }

    enchantment_definition_handle &max_hp( const std::string &bodypart,
                                           const sol::table &options ) {
        return modifier( "max_hp", bodypart, options );
    }

    enchantment_definition_handle &limb_score( const std::string &score,
            const sol::table &options ) {
        return modifier( "limb_score", score, options );
    }

    enchantment_definition_handle &melee_damage( const std::string &damage_type,
            const sol::table &options ) {
        return modifier( "melee_damage", damage_type, options );
    }

    enchantment_definition_handle &incoming_damage( const std::string &damage_type,
            const sol::table &options ) {
        return modifier( "incoming_damage", damage_type, options );
    }

    enchantment_definition_handle &post_armor_damage( const std::string &damage_type,
            const sol::table &options ) {
        return modifier( "post_armor_damage", damage_type, options );
    }

    enchantment_definition_handle &effect( const std::string &effect,
                                           const std::int64_t intensity ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->effects.emplace_back( effect, intensity );
        return *this;
    }

    enchantment_definition_handle &bodypart_change( const std::string &gain,
            const std::string &lose ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->modified_bodyparts.emplace_back( gain, lose );
        return *this;
    }

    enchantment_definition_handle &mutation( const std::string &mutation ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->mutations.push_back( mutation );
        return *this;
    }

    enchantment_definition_handle &hit_you( const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->hit_you_effects.push_back( parse_spell( options ) );
        return *this;
    }

    enchantment_definition_handle &hit_me( const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->hit_me_effects.push_back( parse_spell( options ) );
        return *this;
    }

    enchantment_definition_handle &every( const std::int64_t turns,
                                          const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->intermittent_effects.emplace_back( turns, parse_spell( options ) );
        return *this;
    }

    enchantment_definition_handle &vision( const sol::table &options ) {
        require_building_handle( token, *definition, "enchantment" );
        enchantment_vision_definition_data vision;
        vision.distance = options.get_or( "distance", 0.0 );
        vision.distance_handler = options.get_or( "distance_handler", std::string() );
        vision.condition_handler = options.get_or( "condition", options.get_or(
                "condition_handler", std::string() ) );
        vision.precise = options.get_or( "precise", false );
        vision.ignores_aiming_cone = options.get_or( "ignores_aiming_cone", false );
        vision.target_inputs = read_enchantment_vision_target_inputs( options );
        if( const sol::optional < sol::table > descriptions =
                options.get < sol::optional < sol::table>>( "descriptions" ) ) {
            const std::size_t count = require_dense_array(
                                          *descriptions, "enchantment vision descriptions", 1, 256 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object value = descriptions->raw_get < sol::object > ( index );
                if( !value.is < sol::table > () ) {
                    throw std::runtime_error(
                        "enchantment vision descriptions must contain tables" );
                }
                const sol::table item = value.as < sol::table > ();
                enchantment_vision_description_definition_data description;
                description.id = item.get_or( "id", description.id );
                description.color = item.get_or( "color", description.color );
                description.symbol = item.get_or(
                                         "symbol", item.get_or( "sym", description.symbol ) );
                description.text = read_singular_text(
                                       item.get < sol::object > ( "text" ), {}, "enchantment vision description" );
                description.condition_handler = item.get_or(
                                                    "condition", item.get_or( "condition_handler", std::string() ) );
                description.target_inputs = read_enchantment_vision_target_inputs( item );
                vision.descriptions.push_back( std::move( description ) );
            }
        }
        definition->visions.push_back( std::move( vision ) );
        return *this;
    }

    enchantment_definition_handle &active_when( const std::string &handler ) {
        require_building_handle( token, *definition, "enchantment" );
        definition->condition = "DIALOG_CONDITION";
        definition->condition_handler = handler;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "enchantment" );
        return definition->id;
    }
};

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

} // namespace cata::lua_platform::character_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CONTENT_CHARACTER_HANDLES_ABILITIES_H
