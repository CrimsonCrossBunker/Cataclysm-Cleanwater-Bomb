#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void character_content_transaction::impl::validate_spells_and_missions(
    const runtime &owner_runtime, const bool check_engine_state,
    const character_content_validation_index &index ) const
{
    const auto validate_op = [check_engine_state]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_operation( check_engine_state, operation, exists, id, kind );
    };
    static_cast<void>( &validate_op );
    const auto *pimpl_ = this;
    const auto staged_requirement = [&index]( const std::string_view id ) {
        return index_defines( index.defines_requirement, id );
    };
    const auto staged_magic_type = [pimpl_]( const std::string_view id ) {
        return registration_id_exists( pimpl_->magic_types, id );
    };
    const auto staged_explosion_light = [&index]( const std::string_view id ) {
        return index_defines( index.defines_explosion_light, id );
    };
    const auto staged_field = [&index]( const std::string_view id ) {
        return index_defines( index.defines_field_type, id );
    };
    const auto staged_species = [&index]( const std::string_view id ) {
        return index_defines( index.defines_species, id );
    };
    const auto staged_monster_for_spell = [&index]( const std::string_view id ) {
        return index_defines( index.defines_monster, id );
    };
    const auto staged_spell_id = [pimpl_]( const std::string_view id ) {
        return registration_id_exists( pimpl_->spells, id );
    };
    const auto staged_item_group_for_mission = [&index](
    const std::string_view id ) {
        return index_defines( index.defines_item_group, id );
    };
    std::set < std::string > spell_ids;
    for( const spell_registration &entry : pimpl_->spells ) {
        if( !spell_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "spell '" + entry.definition->id +
                                      "' is registered more than once per transaction" );
        }
    }
    const auto validate_spell_handler = [&owner_runtime](
    const std::string & owner, const std::string & handler, const char *kind ) {
        if( !handler.empty() && owner_runtime.handlers.count( handler ) == 0 ) {
            throw std::runtime_error( "spell '" + owner + "' references missing " +
                                      kind + " handler '" + handler + "'" );
        }
    };
    for( const spell_registration &entry : pimpl_->spells ) {
        const spell_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "spell" );
        if( definition.name.empty() || definition.valid_targets.empty() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' requires name, description, and targets" );
        }
        // Native spells can use the default spellcraft skill even in worlds
        // without a Mod that defines it, such as worlds with core relics.
        if( check_engine_state && definition.skill != default_spell_skill &&
            !index_defines( index.defines_skill, definition.skill ) &&
            !skill_id( definition.skill ).is_valid() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' references unknown skill '" + definition.skill + "'" );
        }
        if( !definition.magic_type.empty() && check_engine_state &&
            !staged_magic_type( definition.magic_type ) &&
            !magic_type_id( definition.magic_type ).is_valid() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' references unknown magic type '" +
                                      definition.magic_type + "'" );
        }
        if( !definition.components.empty() && check_engine_state &&
            !staged_requirement( definition.components ) &&
            !requirement_id( definition.components ).is_valid() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' references unknown component requirement '" +
                                      definition.components + "'" );
        }
        if( !io::string_to_enum_optional < sounds::sound_t > ( definition.sound_type ) ) {
            throw std::runtime_error( "spell '" + definition.id +

                                      "' has unknown sound type '" +
                                      definition.sound_type + "'" );
        }
        if( !io::string_to_enum_optional < spell_shape > ( definition.shape ) ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' has unknown shape '" + definition.shape + "'" );
        }
        if( definition.effect == "lua" ) {
            if( definition.effect_handler.empty() ) {
                throw std::runtime_error( "Lua spell '" + definition.id +
                                          "' requires an effect handler" );
            }
            validate_spell_handler( definition.id, definition.effect_handler, "effect" );
        } else {
            if( !definition.effect_handler.empty() ||
                spell_effect::effect_map.count( definition.effect ) == 0 ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' has an unknown or inconsistent effect '" +
                                          definition.effect + "'" );
            }
        }
        if( !definition.explosion_light.empty() && check_engine_state &&
            !staged_explosion_light( definition.explosion_light ) &&
            !explosion_light_str_id( definition.explosion_light ).is_valid() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' references unknown explosion light '" +
                                      definition.explosion_light + "'" );
        }
        if( !definition.field.empty() && check_engine_state &&
            !staged_field( definition.field ) &&
            !field_type_id( definition.field ).is_valid() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' references unknown field '" + definition.field + "'" );
        }
        if( definition.spell_class != "NONE" && check_engine_state &&
            !index_defines( index.defines_trait, definition.spell_class ) &&
            !trait_id( definition.spell_class ).is_valid() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' references unknown spell class '" +
                                      definition.spell_class + "'" );
        }
        const std::optional < magic_energy_type > energy = definition.energy_source.empty() ?
            std::optional < magic_energy_type > () :
            io::string_to_enum_optional < magic_energy_type > ( definition.energy_source );
        if( !definition.energy_source.empty() && !energy ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' has unknown energy source '" +
                                      definition.energy_source + "'" );
        }
        if( energy && *energy == magic_energy_type::vitamin ) {
            if( definition.energy_vitamin.empty() ||
                ( check_engine_state &&
                  !index_defines( index.defines_vitamin, definition.energy_vitamin ) &&
                  !vitamin_id( definition.energy_vitamin ).is_valid() ) ||
                color_from_string( definition.energy_color,
                                   report_color_error::no ) == c_unset ) {
                throw std::runtime_error( "vitamin-powered spell '" + definition.id +
                                          "' requires a valid vitamin and color" );
            }
        } else if( !definition.energy_vitamin.empty() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' specifies a vitamin for a non-vitamin energy source" );
        }
        if( !definition.damage_type.empty() && check_engine_state &&
            !index_defines( index.defines_damage_type,  definition.damage_type ) &&
            !damage_type_id( definition.damage_type ).is_valid() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' references unknown damage type '" +
                                      definition.damage_type + "'" );
        }
        if( definition.get_level_formula.empty() !=
            definition.exp_for_level_formula.empty() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' must define both progression formulas or neither" );
        }
        for( const std::string *formula : {
                 &definition.get_level_formula, &definition.exp_for_level_formula
             } ) {
            if( !formula->empty() && check_engine_state &&
                !index_defines( index.defines_math_function, *formula ) &&
                !jmath_func_id( *formula ).is_valid() ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' references unknown progression formula '" +
                                          *formula + "'" );
            }
        }
        if( definition.max_book_level &&
            ( !fits_native_int( *definition.max_book_level ) ||
              *definition.max_book_level < 0 ) ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' has an invalid maximum book level" );
        }
        validate_spell_handler( definition.id,
                                definition.caster_condition_handler, "caster-condition" );
        validate_spell_handler( definition.id,
                                definition.target_condition_handler, "target-condition" );
        for( const auto &[stat, value] : definition.stats ) {
            if( !std::isfinite( value ) ||
                std::abs( value ) > std::numeric_limits < int >::max() ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' has invalid stat '" + stat + "'" );
            }
        }
        for( const auto &[stat, value] : definition.stat_maximums ) {
            if( definition.stats.count( stat ) == 0 || !std::isfinite( value ) ||
                std::abs( value ) > std::numeric_limits < int >::max() ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' has invalid stat range '" + stat + "'" );
            }
        }
        for( const auto &[stat, handler] : definition.stat_handlers ) {
            if( definition.stats.count( stat ) == 0 || handler.empty() ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' has unknown dynamic stat '" + stat + "'" );
            }
            validate_spell_handler( definition.id, handler, "dynamic-stat" );
        }
        if( definition.stats.at( "field_chance" ) <= 0.0 ||
            definition.stats.at( "multiple_projectiles" ) < 0.0 ||
            definition.stats.at( "max_level" ) < 0.0 ||
            definition.stats.at( "base_casting_time" ) < 0.0 ||
            definition.stats.at( "final_casting_time" ) < 0.0 ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' has an invalid nonnegative or chance stat" );
        }
        std::set < std::string > unique;
        for( const std::string &target : definition.valid_targets ) {
            if( !unique.insert( target ).second ||
                !io::string_to_enum_optional < spell_target > ( target ) ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' has unknown or duplicate target '" + target + "'" );
            }
        }
        unique.clear();
        for( const std::string &flag : definition.flags ) {
            if( flag.empty() || !unique.insert( flag ).second ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' has an empty or duplicate flag" );
            }
        }
        if( unique.count( "TOUCH_REQUIRED" ) != 0 &&
            unique.count( "NO_HANDS" ) != 0 ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' cannot require touch while forbidding hands" );
        }
        if( unique.count( "WONDER" ) != 0 && definition.additional_spells.empty() ) {
            throw std::runtime_error( "wonder spell '" + definition.id +
                                      "' requires additional spells" );
        }
        const auto validate_spell_string_list = [&]( const std::vector < std::string > &values,
        const char *kind, const auto & exists ) {
            std::set < std::string > ids;
            for( const std::string &value : values ) {
                require_valid_id( value, kind );
                if( !ids.insert( value ).second ||
                    ( check_engine_state && !exists( value ) ) ) {
                    throw std::runtime_error( "spell '" + definition.id +
                                              "' has unknown or duplicate " + kind +
                                              " '" + value + "'" );
                }
            }
        };
        validate_spell_string_list(
            definition.targeted_monsters, "targeted monster",
        [&staged_monster_for_spell]( const std::string & id ) {
            return staged_monster_for_spell( id ) || mtype_id( id ).is_valid();
        } );
        validate_spell_string_list(
            definition.targeted_species, "targeted species",
        [&staged_species]( const std::string & id ) {
            return staged_species( id ) || species_id( id ).is_valid();
        } );
        validate_spell_string_list(
            definition.ignored_species, "ignored species",
        [&staged_species]( const std::string & id ) {
            return staged_species( id ) || species_id( id ).is_valid();
        } );
        const auto body_part_exists = [&index]( const std::string & id ) {
            return index_defines( index.defines_body_part, id ) ||
                   bodypart_str_id( id ).is_valid();
        };
        validate_spell_string_list(
            definition.affected_bodyparts, "affected body part", body_part_exists );
        const auto spell_exists = [&staged_spell_id]( const std::string & id ) {
            return staged_spell_id( id ) || spell_id( id ).is_valid();
        };

        for( const enchantment_fake_spell_definition_data &spell :
             definition.additional_spells ) {
            require_valid_id( spell.spell, "additional spell" );
            if( !fits_native_int( spell.level ) || spell.level < 0 ||
                !fits_native_int( spell.trigger_once_in ) || spell.trigger_once_in <= 0 ||
                ( spell.max_level &&
                  ( !fits_native_int( *spell.max_level ) || *spell.max_level < spell.level ) ) ||
                ( check_engine_state && !spell_exists( spell.spell ) ) ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' has an unknown or invalid additional spell '" +
                                          spell.spell + "'" );
            }
        }
        std::set < std::string > learned;
        for( const auto &[spell, level] : definition.learned_spells ) {
            require_valid_id( spell, "learned spell" );
            if( !fits_native_int( level ) || level < 0 ||
                !learned.insert( spell ).second ||
                ( check_engine_state && !spell_exists( spell ) ) ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' has an unknown, duplicate, or invalid learned spell '" +
                                          spell + "'" );
            }
        }
        if( definition.channel_turns < 0 || !fits_native_int( definition.channel_turns ) ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' has invalid channel duration" );
        }
        if( definition.channel_turns > 0 ) {
            for( const std::string *channel_spell : {
                     &definition.channel_spell, &definition.channel_end_spell
                 } ) {
                require_valid_id( *channel_spell, "channel spell" );
                if( check_engine_state && !spell_exists( *channel_spell ) ) {
                    throw std::runtime_error( "spell '" + definition.id +
                                              "' references unknown channel spell '" +
                                              *channel_spell + "'" );
                }
            }
            if( !definition.channel_interrupt_spell.empty() && check_engine_state &&
                !spell_exists( definition.channel_interrupt_spell ) ) {
                throw std::runtime_error( "spell '" + definition.id +
                                          "' references unknown channel interrupt spell '" +
                                          definition.channel_interrupt_spell + "'" );
            }
        } else if( !definition.channel_spell.empty() ||
                   !definition.channel_end_spell.empty() ||
                   !definition.channel_interrupt_spell.empty() ) {
            throw std::runtime_error( "spell '" + definition.id +
                                      "' has channel spells without a positive duration" );
        }
        validate_op( entry.operation, spell_id( definition.id ).is_valid(),
                     definition.id, "spell" );
    }
    if( !pimpl_->spells.empty() ) {
        std::map < std::string, std::vector < std::string>> graph;
        for( const spell_registration &entry : pimpl_->spells ) {
            std::vector < std::string > &edges = graph[entry.definition->id];
            for( const enchantment_fake_spell_definition_data &spell :
                 entry.definition->additional_spells ) {
                if( spell_ids.count( spell.spell ) != 0 ) {
                    edges.push_back( spell.spell );
                }
            }
        }
        std::map < std::string, int > visited;
        std::function < void( const std::string & ) > visit_spell =
        [&]( const std::string & id ) {
            if( visited[id] == 2 ) {
                return;
            }
            if( visited[id] == 1 ) {
                throw std::runtime_error(
                    "spell additional-effect graph contains a cycle at '" + id + "'" );
            }
            visited[id] = 1;
            for( const std::string &next : graph[id] ) {
                visit_spell( next );
            }
            visited[id] = 2;
        };
        for( const spell_registration &entry : pimpl_->spells ) {
            visit_spell( entry.definition->id );
        }
    }

    std::set < std::string > mission_definition_ids;
    for( const mission_definition_registration &entry : pimpl_->mission_definitions ) {
        if( !mission_definition_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "mission definition '" + entry.definition->id +
                                      "' is registered more than once per transaction" );
        }
    }
    const auto mission_definition_exists = [&mission_definition_ids](
    const std::string & id ) {
        return mission_definition_ids.count( id ) != 0 || mission_type_id( id ).is_valid();
    };
    const auto validate_mission_handler = [&owner_runtime](
    const std::string & owner, const std::string & handler, const char *kind ) {
        if( !handler.empty() && owner_runtime.handlers.count( handler ) == 0 ) {
            throw std::runtime_error( "mission definition '" + owner +
                                      "' references missing " + kind + " handler '" +
                                      handler + "'" );
        }
    };
    static const std::set < std::string > mission_dialogue_phases = {
        "describe", "offer", "accepted", "rejected", "advice",
        "inquire", "success", "success_lie", "failure"
    };
    for( const mission_definition_registration &entry : pimpl_->mission_definitions ) {
        const mission_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "mission definition" );
        if( definition.name.empty() || !fits_native_int( definition.difficulty ) ||
            !fits_native_int( definition.value ) || definition.value < 0 ||
            !fits_native_int( definition.item_count ) || definition.item_count <= 0 ||
            !fits_native_int( definition.monster_kill_goal ) ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' has missing text or values outside native ranges" );
        }
        if( !io::string_to_enum_optional < mission_goal > ( definition.goal ) ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' has unknown goal '" + definition.goal + "'" );
        }
        std::set < std::string > origins;
        bool needs_dialogue = false;
        for( const std::string &origin : definition.origins ) {
            const std::optional < mission_origin > parsed =
                io::string_to_enum_optional < mission_origin > ( origin );
            if( !parsed || !origins.insert( origin ).second ) {
                throw std::runtime_error( "mission definition '" + definition.id +
                                          "' has unknown or duplicate origin '" + origin + "'" );
            }
            needs_dialogue = needs_dialogue || *parsed == ORIGIN_ANY_NPC ||
                             *parsed == ORIGIN_OPENER_NPC || *parsed == ORIGIN_SECONDARY;
        }
        if( needs_dialogue ) {
            for( const std::string &phase : mission_dialogue_phases ) {
                const auto found = definition.dialogue.find( phase );
                if( found == definition.dialogue.end() || found->second.empty() ) {
                    throw std::runtime_error( "NPC mission definition '" + definition.id +
                                              "' is missing dialogue phase '" + phase + "'" );
                }
            }
        }
        for( const auto &[phase, text] : definition.dialogue ) {
            if( mission_dialogue_phases.count( phase ) == 0 || text.empty() ||
                text.size() > 32768 || text.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( "mission definition '" + definition.id +
                                          "' has invalid dialogue" );
            }
        }
        if( definition.deadline_min_turns < 0 ||
            !fits_native_int( definition.deadline_min_turns ) ||
            ( definition.deadline_max_turns &&
              ( !fits_native_int( *definition.deadline_max_turns ) ||
                *definition.deadline_max_turns < definition.deadline_min_turns ) ) ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' has an invalid deadline" );
        }
        validate_mission_handler( definition.id, definition.deadline_handler, "deadline" );
        validate_mission_handler( definition.id, definition.place_handler, "place" );
        validate_mission_handler( definition.id, definition.start_handler, "start" );
        validate_mission_handler( definition.id, definition.end_handler, "success" );
        validate_mission_handler( definition.id, definition.fail_handler, "failure" );
        validate_mission_handler( definition.id,
                                  definition.goal_condition_handler, "goal-condition" );
        if( definition.place_handler.empty() && definition.place != "always" &&
            definition.place != "never" && definition.place != "near_town" ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' has unknown place selector '" + definition.place + "'" );
        }
        if( definition.goal == "MGOAL_CONDITION" &&
            definition.goal_condition_handler.empty() ) {
            throw std::runtime_error( "conditional mission definition '" + definition.id +

                                      "' requires a Lua goal-condition handler" );
        }
        const auto validate_item_reference = [&]( const std::string & id,
        const char *kind ) {
            if( id.empty() ) {
                return;
            }
            require_valid_id( id, kind );
            if( check_engine_state && !index_defines( index.defines_item,  id ) &&
                !item::type_is_defined( itype_id( id ) ) ) {
                throw std::runtime_error( "mission definition '" + definition.id +
                                          "' references unknown " + kind + " '" + id + "'" );
            }
        };
        validate_item_reference( definition.item, "item" );
        validate_item_reference( definition.required_container, "required container" );
        validate_item_reference( definition.empty_container, "empty container" );
        if( !definition.item_group.empty() && check_engine_state &&
            !staged_item_group_for_mission( definition.item_group ) &&
            !item_group_id( definition.item_group ).is_valid() ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' references unknown item group '" +
                                      definition.item_group + "'" );
        }
        if( !definition.recruit_class.empty() && check_engine_state &&
            !index_defines( index.defines_npc_class, definition.recruit_class ) &&
            !npc_class_id( definition.recruit_class ).is_valid() ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' references unknown NPC class '" +
                                      definition.recruit_class + "'" );
        }
        if( !definition.monster_type.empty() && check_engine_state &&
            !staged_monster_for_spell( definition.monster_type ) &&
            !mtype_id( definition.monster_type ).is_valid() ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' references unknown monster '" +
                                      definition.monster_type + "'" );
        }
        if( !definition.monster_species.empty() && check_engine_state &&
            !staged_species( definition.monster_species ) &&
            !species_id( definition.monster_species ).is_valid() ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' references unknown monster species '" +
                                      definition.monster_species + "'" );
        }
        if( !definition.destination.empty() && check_engine_state &&
            !index_defines( index.defines_overmap_terrain_type, definition.destination ) &&
            !oter_type_str_id( definition.destination ).is_valid() &&
            !detail::overmap_terrain_type_is_pending( definition.destination ) ) {
            throw std::runtime_error( "mission definition '" + definition.id +
                                      "' references unknown destination '" +
                                      definition.destination + "'" );
        }
        if( !definition.followup.empty() ) {
            require_valid_id( definition.followup, "mission followup" );
            if( definition.followup == definition.id ||
                ( check_engine_state &&
                  !mission_definition_exists( definition.followup ) ) ) {
                throw std::runtime_error( "mission definition '" + definition.id +
                                          "' has an unknown or self-referential followup '" +
                                          definition.followup + "'" );
            }
        }
        for( const auto &reward : definition.likely_rewards ) {
            if( !std::isfinite( reward.value ) ||
                std::abs( reward.value ) > std::numeric_limits < int >::max() ||
                reward.description.empty() || reward.description.size() > 16384 ||
                reward.quantity_variable.find( '\0' ) != std::string::npos ) {
                throw std::runtime_error( "mission definition '" + definition.id +
                                          "' has an invalid likely reward" );
            }
        }
        if( definition.goal == "MGOAL_FIND_ITEM" && definition.item.empty() ) {
            throw std::runtime_error( "find-item mission definition '" + definition.id +
                                      "' requires an item" );
        }
        if( definition.goal == "MGOAL_FIND_ITEM_GROUP" &&
            definition.item_group.empty() ) {
            throw std::runtime_error( "find-item-group mission definition '" +
                                      definition.id + "' requires an item group" );
        }
        if( definition.goal == "MGOAL_KILL_MONSTER_TYPE" &&
            definition.monster_type.empty() ) {
            throw std::runtime_error( "kill-monster-type mission definition '" +
                                      definition.id + "' requires a monster type" );
        }
        if( definition.goal == "MGOAL_KILL_MONSTER_SPEC" &&
            definition.monster_species.empty() ) {
            throw std::runtime_error( "kill-species mission definition '" +
                                      definition.id + "' requires a monster species" );
        }
        if( definition.goal == "MGOAL_RECRUIT_NPC_CLASS" &&
            definition.recruit_class.empty() ) {
            throw std::runtime_error( "recruit-class mission definition '" +
                                      definition.id + "' requires an NPC class" );
        }
        validate_op( entry.operation,
                     mission_type_id( definition.id ).is_valid(),
                     definition.id, "mission definition" );
    }

    const auto validate_profession_item_requirements =
        [&]( const detail::profession_item_substitution_native_requirement & requirements,
    const std::string & owner ) {
        std::set < std::string > traits;
        for( const std::string &trait : requirements.present ) {
            require_valid_id( trait, "profession item substitution trait" );
            if( !traits.insert( trait ).second ||
                ( check_engine_state && !index_defines( index.defines_trait, trait ) &&
                  !trait_id( trait ).is_valid() ) ) {
                throw std::runtime_error( std::string( owner ).append(
                                              " has an unknown, duplicate, or contradictory trait '" ).append( trait ).append( "'" ) );
            }
        }
        for( const std::string &trait : requirements.absent ) {
            require_valid_id( trait, "profession item substitution trait" );
            if( !traits.insert( trait ).second ||
                ( check_engine_state && !index_defines( index.defines_trait, trait ) &&
                  !trait_id( trait ).is_valid() ) ) {
                throw std::runtime_error( std::string( owner ).append(
                                              " has an unknown, duplicate, or contradictory trait '" ).append( trait ).append( "'" ) );
            }
        }
    };
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
