#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void character_content_transaction::impl::validate_enchantments_and_bionics(
    const runtime &owner_runtime, const bool check_engine_state,
    const character_content_validation_index &index ) const
{
    const auto validate_op = [check_engine_state]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_operation( check_engine_state, operation, exists, id, kind );
    };
    static_cast<void>( &validate_op );
    const auto *pimpl_ = this;
    const auto staged_proficiency = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_proficiency, id );
    };
    const auto staged_martial_art = [pimpl_]( const std::string_view id ) {
        return registration_id_exists( pimpl_->martial_arts, id );
    };
    const auto staged_body_part = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_body_part, id );
    };
    const auto staged_emission = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_emission, id );
    };
    const auto staged_effect = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_effect_type, id );
    };
    const auto staged_limb_score = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_limb_score, id );
    };
    const auto staged_material = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_material, id );
    };
    const auto staged_requirement = [&index_defines, &index]( const std::string_view id ) {
        return index_defines( index.defines_requirement, id );
    };
    const auto staged_bionic = [pimpl_]( const std::string_view id ) {
        return registration_id_exists( pimpl_->bionics, id );
    };
    const auto staged_spell = [pimpl_]( const std::string_view id ) {
        return registration_id_exists( pimpl_->spells, id );
    };
    std::set < std::string > enchantment_ids;
    for( const enchantment_registration &entry : pimpl_->enchantments ) {
        if( !enchantment_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "enchantment '" + entry.definition->id +
                                      "' is registered more than once per transaction" );
        }
    }
    const auto validate_enchantment_handler = [&owner_runtime](
    const std::string & owner, const std::string & handler ) {
        if( !handler.empty() && owner_runtime.handlers.count( handler ) == 0 ) {
            throw std::runtime_error( "enchantment '" + owner +
                                      "' references missing Lua handler '" + handler + "'" );
        }
    };
    const auto validate_fake_spell = [&staged_spell, check_engine_state](
    const std::string & owner, const enchantment_fake_spell_definition_data & spell ) {
        if( spell.spell.empty() || !fits_native_int( spell.level ) || spell.level < 0 ||
            !fits_native_int( spell.trigger_once_in ) || spell.trigger_once_in <= 0 ||
            ( spell.max_level &&
              ( !fits_native_int( *spell.max_level ) || *spell.max_level < spell.level ) ) ||
            ( check_engine_state && !staged_spell( spell.spell ) &&
              !spell_id( spell.spell ).is_valid() ) ) {
            throw std::runtime_error( "enchantment '" + owner +
                                      "' has an unknown or invalid fake spell '" +
                                      spell.spell + "'" );
        }
    };
    for( const enchantment_registration &entry : pimpl_->enchantments ) {
        const enchantment_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "enchantment" );
        if( !io::string_to_enum_optional < enchantment::has > ( definition.has ) ||
            !io::string_to_enum_optional < enchantment::condition > ( definition.condition ) ) {
            throw std::runtime_error( "enchantment '" + definition.id +
                                      "' has an unknown location or activation condition" );
        }
        if( definition.condition == "DIALOG_CONDITION" ) {
            if( definition.condition_handler.empty() ) {
                throw std::runtime_error( "conditional enchantment '" + definition.id +
                                          "' requires a Lua condition handler" );
            }
            validate_enchantment_handler( definition.id, definition.condition_handler );
        } else if( !definition.condition_handler.empty() ) {
            throw std::runtime_error( "enchantment '" + definition.id +
                                      "' has a Lua condition handler but no dynamic condition" );
        }
        if( definition.load_character_inputs ) {
            const bool has_numeric_handler = std::any_of( definition.modifiers.begin(),
            definition.modifiers.end(), []( const enchantment_modifier_definition_data & modifier ) {
                return !modifier.add_handler.empty() || !modifier.multiply_handler.empty();
            } );
            const bool has_vision_handler = std::any_of( definition.visions.begin(),
            definition.visions.end(), []( const enchantment_vision_definition_data & vision ) {
                return !vision.distance_handler.empty() || !vision.condition_handler.empty() ||
                       std::any_of( vision.descriptions.begin(), vision.descriptions.end(),
                []( const enchantment_vision_description_definition_data & description ) {
                    return !description.condition_handler.empty();
                } );
            } );
            if( definition.condition_handler.empty() && !has_numeric_handler && !has_vision_handler ) {
                throw std::runtime_error( "enchantment load_character_inputs requires an activation, modifier or vision handler" );
            }
            const enchantment_character_inputs &inputs = *definition.load_character_inputs;
            for( const auto *ids : {
                     &inputs.effects, &inputs.traits, &inputs.worn_items, &inputs.worn_flags,
                     &inputs.wielded_flags, &inputs.effect_intensities,
                     &inputs.character_variables, &inputs.global_variables,
                     &inputs.character_flags, &inputs.spell_levels,
                     &inputs.spell_school_levels, &inputs.spell_school_level_sums,
                     &inputs.spell_school_counts, &inputs.vitamins, &inputs.skills,
                     &inputs.category_counts, &inputs.hit_points, &inputs.max_hit_points,
                     &inputs.known_proficiencies, &inputs.species, &inputs.wielded_skills,
                     &inputs.wielded_categories, &inputs.wielded_ammunition, &inputs.encumbrance,
                     &inputs.active_traits, &inputs.wielded_damage, &inputs.character_strings
                 } ) {
                for( const std::string &id : *ids ) {
                    require_valid_id( id, "enchantment character input" );
                }
            }
            for( const auto &request : inputs.calorie_history ) {
                require_valid_id( request.first, "enchantment calorie history request" );
            }
            for( const auto &request : inputs.nearby_characters ) {
                require_valid_id( request.first, "enchantment nearby character request" );
            }
            for( const auto *parts : {
                     &inputs.hit_points, &inputs.max_hit_points, &inputs.encumbrance
                 } ) {
                for( const std::string &part : *parts ) {
                    const bool aggregate = parts == &inputs.hit_points &&
                                           ( part == "ALL" || part == "ALL_MAJOR" || part == "ALL_MINOR" );
                    if( check_engine_state && !aggregate && !staged_body_part( part ) &&
                        !bodypart_str_id( part ).is_valid() ) {
                        throw std::runtime_error( "enchantment '" + definition.id +
                                                  "' references unknown body part '" + part + "'" );
                    }
                }
            }
            for( const auto &[name, query] : inputs.nearby_monsters ) {
                require_valid_id( name, "enchantment nearby monster request" );
                for( const std::string &species : query.species ) {
                    require_valid_id( species, "enchantment monster species" );
                }
                for( const std::string &type : query.types ) {
                    require_valid_id( type, "enchantment monster type" );
                }
            }
            for( const auto *requests : {
                     &inputs.body_part_effects, &inputs.body_part_effect_intensities,
                     &inputs.body_part_armor
                 } ) {
                for( const auto &[part, effects] : *requests ) {
                    require_valid_id( part, "enchantment effect body part" );
                    if( check_engine_state && !staged_body_part( part ) &&
                        !bodypart_str_id( part ).is_valid() ) {
                        throw std::runtime_error( "enchantment '" + definition.id +
                                                  "' references unknown body part '" + part + "'" );
                    }
                    for( const std::string &effect : effects ) {
                        require_valid_id( effect, "enchantment body part effect" );
                    }
                }
            }
            if( inputs.environment ) {
                for( const std::string &flag : inputs.environment->terrain_flags ) {
                    require_valid_id( flag, "enchantment terrain flag" );
                }
                for( const std::string &field : inputs.environment->fields ) {
                    require_valid_id( field, "enchantment field" );
                }
                for( const auto & query : inputs.environment->nearby_overmap_terrain ) {
                    require_valid_id( query.first, "enchantment overmap terrain" );
                }
            }
            for( const auto *ids : {
                     &inputs.proficiency_percentages, &inputs.known_proficiencies
                 } ) {
                for( const std::string &id : *ids ) {
                    require_valid_id( id, "enchantment proficiency" );
                    if( check_engine_state && !staged_proficiency( id ) &&
                        !proficiency_id( id ).is_valid() ) {
                        throw std::runtime_error( "enchantment '" + definition.id +
                                                  "' references unknown proficiency '" + id + "'" );
                    }
                }
            }
        }
        if( check_engine_state && !definition.emitter.empty() &&
            !staged_emission( definition.emitter ) &&
            !emit_id( definition.emitter ).is_valid() ) {
            throw std::runtime_error( "enchantment '" + definition.id +
                                      "' references unknown emitter '" + definition.emitter + "'" );
        }
        std::set < std::string > unique;
        for( const auto &[effect, intensity] : definition.effects ) {
            require_valid_id( effect, "enchantment effect" );
            if( !fits_native_int( intensity ) || intensity <= 0 ||
                !unique.insert( effect ).second ||
                ( check_engine_state && !staged_effect( effect ) &&
                  !efftype_id( effect ).is_valid() ) ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' has an unknown, duplicate, or invalid effect '" + effect + "'" );
            }
        }
        unique.clear();
        for( const auto &[gain, lose] : definition.modified_bodyparts ) {
            if( gain.empty() && lose.empty() ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' has an empty body-part change" );
            }
            for( const std::string *part : {
                     &gain, &lose
                 } ) {
                if( part->empty() ) {
                    continue;
                }
                require_valid_id( *part, "enchantment body part" );
                if( check_engine_state && !staged_body_part( *part ) &&
                    !bodypart_str_id( *part ).is_valid() ) {
                    throw std::runtime_error( "enchantment '" + definition.id +
                                              "' references unknown body part '" + *part + "'" );
                }
            }
        }
        for( const std::string &mutation : definition.mutations ) {
            require_valid_id( mutation, "enchantment mutation" );
            if( !unique.insert( mutation ).second ||
                ( check_engine_state && !index_defines( index.defines_trait, mutation ) &&
                  !trait_id( mutation ).is_valid() ) ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' has an unknown or duplicate mutation '" + mutation + "'" );
            }
        }
        unique.clear();
        static const std::set < std::string > modifier_kinds = {
            "value", "skill", "custom", "encumbrance", "max_hp",
            "limb_score", "melee_damage", "incoming_damage", "post_armor_damage"
        };
        for( const enchantment_modifier_definition_data &modifier : definition.modifiers ) {
            if( definition.item_instance && ( !modifier.add_handler.empty() ||
                                              !modifier.multiply_handler.empty() ) ) {
                throw std::runtime_error( "item instance enchantment '" + definition.id +
                                          "' requires constant numeric modifiers" );
            }
            if( modifier_kinds.count( modifier.kind ) == 0 || modifier.target.empty() ||
                ( !modifier.add && !modifier.multiply && modifier.add_handler.empty() &&
                  modifier.multiply_handler.empty() ) ||
                ( modifier.add && !std::isfinite( *modifier.add ) ) ||
                ( modifier.multiply && !std::isfinite( *modifier.multiply ) ) ||
                !unique.insert( modifier.kind + "\n" + modifier.target + "\n" +
                                modifier.part ).second ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' has an invalid or duplicate modifier" );
            }
            validate_enchantment_handler( definition.id, modifier.add_handler );
            validate_enchantment_handler( definition.id, modifier.multiply_handler );
            if( ( modifier.load_skills || modifier.load_spell_levels ) &&
                modifier.add_handler.empty() && modifier.multiply_handler.empty() ) {
                throw std::runtime_error( "enchantment snapshot inputs require a numeric handler" );
            }
            if( modifier.load_skills ) {
                std::set<std::string> skills;
                for( const std::string &skill : *modifier.load_skills ) {
                    if( skill.empty() || !skills.insert( skill ).second ||
                        ( check_engine_state &&
                          !index_defines( index.defines_skill, skill ) &&
                          !skill_id( skill ).is_valid() ) ) {
                        throw std::runtime_error( "enchantment '" + definition.id +
                                                  "' has an unknown or duplicate load skill '" + skill + "'" );
                    }
                }
            }
            if( modifier.load_spell_levels ) {
                std::set<std::string> spells;
                for( const std::string &spell : *modifier.load_spell_levels ) {
                    require_valid_id( spell, "enchantment load spell" );
                    if( !spells.insert( spell ).second ||
                        ( check_engine_state && !staged_spell( spell ) && !spell_id( spell ).is_valid() ) ) {
                        throw std::runtime_error( "enchantment '" + definition.id +
                                                  "' has an unknown or duplicate load spell '" + spell + "'" );
                    }
                }
            }
            if( modifier.kind == "value" &&
                !io::string_to_enum_optional < enchant_vals::mod > ( modifier.target ) ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' has unknown engine value '" + modifier.target + "'" );
            }
            if( modifier.kind == "skill" && check_engine_state &&
                !index_defines( index.defines_skill,  modifier.target ) &&
                !skill_id( modifier.target ).is_valid() ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' references unknown skill '" + modifier.target + "'" );
            }
            if( ( modifier.kind == "encumbrance" || modifier.kind == "max_hp" ) &&
                modifier.target != "all" && check_engine_state &&
                !staged_body_part( modifier.target ) &&
                !bodypart_str_id( modifier.target ).is_valid() ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' references unknown body part '" + modifier.target + "'" );
            }
            if( modifier.kind == "limb_score" ) {
                if( check_engine_state && !staged_limb_score( modifier.target ) &&
                    !limb_score_id( modifier.target ).is_valid() ) {
                    throw std::runtime_error( "enchantment '" + definition.id +
                                              "' references unknown limb score '" + modifier.target + "'" );
                }
                if( !modifier.part.empty() && check_engine_state &&
                    !staged_body_part( modifier.part ) &&
                    !bodypart_str_id( modifier.part ).is_valid() ) {
                    throw std::runtime_error( "enchantment '" + definition.id +
                                              "' references unknown limb-score body part '" +
                                              modifier.part + "'" );
                }
            }
            if( ( modifier.kind == "melee_damage" ||
                  modifier.kind == "incoming_damage" ||
                  modifier.kind == "post_armor_damage" ) && check_engine_state &&
                !index_defines( index.defines_damage_type,  modifier.target ) &&
                !damage_type_id( modifier.target ).is_valid() ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' references unknown damage type '" + modifier.target + "'" );
            }
        }
        for( const enchantment_fake_spell_definition_data &spell :
             definition.hit_you_effects ) {
            validate_fake_spell( definition.id, spell );
        }
        for( const enchantment_fake_spell_definition_data &spell :
             definition.hit_me_effects ) {
            validate_fake_spell( definition.id, spell );
        }
        for( const auto &[turns, spell] : definition.intermittent_effects ) {
            if( turns <= 0 ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' has a non-positive intermittent frequency" );
            }
            validate_fake_spell( definition.id, spell );
        }
        for( const enchantment_vision_definition_data &vision : definition.visions ) {
            if( definition.item_instance && !vision.distance_handler.empty() ) {
                throw std::runtime_error( "item instance enchantment '" + definition.id +
                                          "' requires a constant vision distance" );
            }
            if( !std::isfinite( vision.distance ) || vision.distance < 0.0 ||
                ( vision.descriptions.empty() && vision.condition_handler.empty() ) ) {
                throw std::runtime_error( "enchantment '" + definition.id +
                                          "' has invalid special vision" );
            }
            validate_enchantment_handler( definition.id, vision.distance_handler );
            validate_enchantment_handler( definition.id, vision.condition_handler );
            const auto validate_target_inputs = [&]( const auto & inputs ) {
                if( !inputs ) {
                    return;
                }
                for( const auto *ids : {
                         &inputs->species, &inputs->flags, &inputs->traits,
                         &inputs->effects
                     } ) {
                    for( const std::string &id : *ids ) {
                        require_valid_id( id, "enchantment vision target input" );
                    }
                }
                for( const auto &[part, effects] : inputs->body_part_effects ) {
                    require_valid_id( part, "enchantment vision body part" );
                    if( check_engine_state && !staged_body_part( part ) &&
                        !bodypart_str_id( part ).is_valid() ) {
                        throw std::runtime_error( "enchantment '" + definition.id +
                                                  "' references unknown vision body part '" + part + "'" );
                    }
                    for( const std::string &effect : effects ) {
                        require_valid_id( effect, "enchantment vision body part effect" );
                    }
                }
            };
            validate_target_inputs( vision.target_inputs );
            std::set < std::string > description_ids;
            for( const enchantment_vision_description_definition_data &description :
                 vision.descriptions ) {
                if( description.id.empty() || description.text.empty() ||
                    !description_ids.insert( description.id ).second ||
                    color_from_string( description.color,
                                       report_color_error::no ) == c_unset ) {
                    throw std::runtime_error( "enchantment '" + definition.id +
                                              "' has an invalid vision description" );
                }
                validate_enchantment_handler( definition.id, description.condition_handler );
                validate_target_inputs( description.target_inputs );
            }
        }
        validate_op( entry.operation,
                     enchantment_id( definition.id ).is_valid(),
                     definition.id, "enchantment" );
    }

    std::set < std::string > bionic_ids;
    for( const bionic_registration &entry : pimpl_->bionics ) {
        if( !bionic_ids.insert( entry.definition->id ).second ) {
            throw std::runtime_error( "bionic '" + entry.definition->id +
                                      "' is registered more than once per transaction" );
        }
    }
    const auto require_bionic_reference = [&]( const std::string & owner,
    const std::string & id, const char *kind, const auto & exists ) {
        require_valid_id( id, kind );
        if( check_engine_state && !exists( id ) ) {
            throw std::runtime_error( "bionic '" + owner + "' references unknown " +
                                      kind + " '" + id + "'" );
        }
    };
    const auto validate_bionic_list = [&]( const std::string & owner,
    const std::vector < std::string > &values, const char *kind, const auto & exists ) {
        std::set < std::string > unique;
        for( const std::string &value : values ) {
            if( !unique.insert( value ).second ) {
                throw std::runtime_error( std::string( "bionic '" ).append( owner ).append(
                                              "' has duplicate " ).append( kind ).append( " '" ).append( value ).append( "'" ) );
            }
            require_bionic_reference( owner, value, kind, exists );
        }
    };
    const auto item_exists = [&index_defines, &index]( const std::string & id ) {
        return index_defines( index.defines_item, id ) || item::type_is_defined( itype_id( id ) );
    };
    const auto material_exists = [&staged_material]( const std::string & id ) {
        return staged_material( id ) || material_id( id ).is_valid();
    };
    const auto enchantment_exists = [&enchantment_ids]( const std::string & id ) {
        return enchantment_ids.count( id ) != 0 || enchantment_id( id ).is_valid();
    };
    const auto martial_art_exists = [&staged_martial_art]( const std::string & id ) {
        return staged_martial_art( id ) || matype_id( id ).is_valid();
    };
    const auto proficiency_exists = [&staged_proficiency]( const std::string & id ) {
        return staged_proficiency( id ) || proficiency_id( id ).is_valid();
    };
    const auto trait_exists = [&index_defines, &index]( const std::string & id ) {
        return index_defines( index.defines_trait, id ) || trait_id( id ).is_valid();
    };
    const auto body_part_exists = [&staged_body_part]( const std::string & id ) {
        return staged_body_part( id ) || bodypart_str_id( id ).is_valid();
    };
    const auto character_flag_exists = [&index_defines, &index]( const std::string & id ) {
        return index_defines( index.defines_json_flag, id ) ||
               json_character_flag( id ).is_valid();
    };
    const auto bionic_exists = [&staged_bionic]( const std::string & id ) {
        return staged_bionic( id ) || bionic_id( id ).is_valid();
    };
    for( const bionic_registration &entry : pimpl_->bionics ) {
        const bionic_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "bionic" );
        if( definition.name.empty() || definition.description.empty() ) {
            throw std::runtime_error( "bionic '" + definition.id +
                                      "' requires a name and description" );
        }
        if( definition.activation_energy_millijoules < 0 ||
            definition.deactivation_energy_millijoules < 0 ||
            definition.over_time_energy_millijoules < 0 ||
            definition.trigger_energy_millijoules < 0 ||
            definition.charge_time_turns < 0 ||
            !fits_native_int( definition.charge_time_turns ) ) {
            throw std::runtime_error( "bionic '" + definition.id +
                                      "' has negative energy or an invalid charge time" );
        }
        const auto native_nonnegative_float = []( const double value ) {
            return std::isfinite( value ) && value >= 0.0 &&
                   value <= std::numeric_limits < float >::max();
        };
        if( !native_nonnegative_float( definition.fuel_efficiency ) ||
            !native_nonnegative_float( definition.passive_fuel_efficiency ) ||
            ( definition.coverage_power_gen_penalty &&
              !native_nonnegative_float( *definition.coverage_power_gen_penalty ) ) ) {
            throw std::runtime_error( "bionic '" + definition.id +
                                      "' has an invalid fuel efficiency" );
        }
        if( !fits_native_int( definition.social_lie ) ||
            !fits_native_int( definition.social_persuade ) ||
            !fits_native_int( definition.social_intimidate ) ) {
            throw std::runtime_error( "bionic '" + definition.id +
                                      "' has social modifiers outside the native range" );
        }
        if( definition.activation_spell ) {
            const enchantment_fake_spell_definition_data &spell =
                *definition.activation_spell;
            require_valid_id( spell.spell, "bionic activation spell" );
            if( !fits_native_int( spell.level ) || spell.level < 0 ||
                !fits_native_int( spell.trigger_once_in ) || spell.trigger_once_in <= 0 ||
                ( spell.max_level &&
                  ( !fits_native_int( *spell.max_level ) || *spell.max_level < spell.level ) ) ||
                ( check_engine_state && !staged_spell( spell.spell ) &&
                  !spell_id( spell.spell ).is_valid() ) ) {
                throw std::runtime_error( "bionic '" + definition.id +
                                          "' has an unknown or invalid activation spell '" +
                                          spell.spell + "'" );
            }
        }
        if( !definition.power_gen_emission.empty() ) {
            require_bionic_reference( definition.id, definition.power_gen_emission,
            "emission", [&staged_emission]( const std::string & id ) {
                return staged_emission( id ) || emit_id( id ).is_valid();
            } );
        }
        if( !definition.fake_weapon.empty() ) {
            require_bionic_reference( definition.id, definition.fake_weapon,
                                      "fake weapon", item_exists );
        }
        const auto validate_optional_bionic = [&]( const std::string & id,
        const char *kind ) {
            if( id.empty() ) {
                return;
            }
            require_bionic_reference( definition.id, id, kind, bionic_exists );
            if( id == definition.id ) {
                throw std::runtime_error( "bionic '" + definition.id + "' cannot reference " +
                                          "itself as its " + kind );
            }
        };
        validate_optional_bionic( definition.upgraded_bionic, "upgraded bionic" );
        validate_optional_bionic( definition.required_bionic, "required bionic" );
        if( !definition.installation_requirement.empty() ) {
            require_bionic_reference(
                definition.id, definition.installation_requirement,
            "installation requirement", [&staged_requirement]( const std::string & id ) {
                return staged_requirement( id ) || requirement_id( id ).is_valid();
            } );
        }
        validate_bionic_list( definition.id, definition.fuel_options,
                              "fuel material", material_exists );
        validate_bionic_list( definition.id, definition.enchantments,
                              "enchantment", enchantment_exists );
        validate_bionic_list( definition.id, definition.martial_arts,
                              "martial art", martial_art_exists );
        validate_bionic_list( definition.id, definition.proficiencies,
                              "proficiency", proficiency_exists );
        validate_bionic_list( definition.id, definition.passive_pseudo_items,
                              "passive pseudo-item", item_exists );
        validate_bionic_list( definition.id, definition.toggled_pseudo_items,
                              "toggled pseudo-item", item_exists );
        validate_bionic_list( definition.id, definition.canceled_mutations,
                              "canceled mutation", trait_exists );
        validate_bionic_list( definition.id, definition.included_bionics,
                              "included bionic", bionic_exists );
        validate_bionic_list( definition.id, definition.auto_deactivated_bionics,
                              "auto-deactivated bionic", bionic_exists );
        validate_bionic_list( definition.id, definition.flags,

                              "flag", character_flag_exists );
        validate_bionic_list( definition.id, definition.active_flags,
                              "active flag", character_flag_exists );
        validate_bionic_list( definition.id, definition.inactive_flags,
                              "inactive flag", character_flag_exists );
        validate_bionic_list( definition.id, definition.installable_weapon_flags,
                              "installable weapon flag", character_flag_exists );
        validate_bionic_list( definition.id, definition.replaced_bodyparts,
                              "replaced body part", body_part_exists );
        validate_bionic_list( definition.id, definition.mutation_conflicts,
                              "mutation conflict", trait_exists );
        validate_bionic_list( definition.id, definition.give_mutation_on_removal,
                              "removal mutation", trait_exists );
        validate_bionic_list( definition.id, definition.available_upgrades,
                              "available upgrade", bionic_exists );

        for( const std::vector < std::string > *references : {
                 &definition.included_bionics, &definition.auto_deactivated_bionics,
                 &definition.available_upgrades
             } ) {
            if( std::find( references->begin(), references->end(), definition.id ) !=
                references->end() ) {
                throw std::runtime_error( "bionic '" + definition.id +
                                          "' cannot reference itself" );
            }
        }
        std::set < std::string > keyed_bodyparts;
        for( const auto &[bodypart, amount] : definition.environment_protection ) {
            require_bionic_reference( definition.id, bodypart,
                                      "environmental-protection body part", body_part_exists );
            if( amount < 0 ||
                static_cast < std::uint64_t >( amount ) >
                std::numeric_limits < std::size_t >::max() ||
                !keyed_bodyparts.insert( bodypart ).second ) {
                throw std::runtime_error( "bionic '" + definition.id +
                                          "' has invalid or duplicate environmental protection" );
            }
        }
        keyed_bodyparts.clear();
        for( const auto &[bodypart, slots] : definition.occupied_bodyparts ) {
            require_bionic_reference( definition.id, bodypart,
                                      "occupied body part", body_part_exists );
            if( slots < 0 ||
                static_cast < std::uint64_t >( slots ) >
                std::numeric_limits < std::size_t >::max() ||
                !keyed_bodyparts.insert( bodypart ).second ) {
                throw std::runtime_error( "bionic '" + definition.id +
                                          "' has invalid or duplicate occupied body parts" );
            }
        }
        keyed_bodyparts.clear();
        for( const auto &[bodypart, amount] : definition.encumbrance ) {
            require_bionic_reference( definition.id, bodypart,
                                      "encumbered body part", body_part_exists );
            if( !fits_native_int( amount ) || amount < 0 ||
                !keyed_bodyparts.insert( bodypart ).second ) {
                throw std::runtime_error( "bionic '" + definition.id +
                                          "' has invalid or duplicate encumbrance" );
            }
        }
        std::set < std::string > protection_keys;
        for( const bionic_protection_definition_data &protection : definition.protection ) {
            require_bionic_reference( definition.id, protection.bodypart,
                                      "protection body part", body_part_exists );
            require_bionic_reference(
                definition.id, protection.damage_type, "protection damage type",
            [&index_defines, &index]( const std::string & id ) {
                return index_defines( index.defines_damage_type, id ) ||
                       damage_type_id( id ).is_valid();
            } );
            if( !native_nonnegative_float( protection.amount ) ||
                !protection_keys.insert( protection.bodypart + "\n" +
                                         protection.damage_type ).second ) {
                throw std::runtime_error( "bionic '" + definition.id +
                                          "' has invalid or duplicate damage protection" );
            }
        }
        std::set < std::string > learned_spell_ids;
        for( const auto &[spell, level] : definition.learned_spells ) {
            require_valid_id( spell, "bionic learned spell" );
            if( !fits_native_int( level ) || level < 0 ||
                !learned_spell_ids.insert( spell ).second ||
                ( check_engine_state && !staged_spell( spell ) &&
                  !spell_id( spell ).is_valid() ) ) {
                throw std::runtime_error( "bionic '" + definition.id +
                                          "' has an unknown, duplicate, or invalid learned spell '" +
                                          spell + "'" );
            }
        }
        const bool is_gun = std::find( definition.flags.begin(), definition.flags.end(),
                                       "BIONIC_GUN" ) != definition.flags.end();
        const bool is_weapon = std::find( definition.flags.begin(), definition.flags.end(),
                                          "BIONIC_WEAPON" ) != definition.flags.end();
        const bool is_toggled = std::find( definition.flags.begin(), definition.flags.end(),
                                           "BIONIC_TOGGLED" ) != definition.flags.end();
        if( ( is_gun && is_weapon ) || ( ( is_gun || is_weapon ) &&
                                         definition.fake_weapon.empty() ) ||
            ( is_weapon && !is_toggled ) ) {
            throw std::runtime_error( "bionic '" + definition.id +
                                      "' has inconsistent weapon flags or fake weapon" );
        }
        validate_op( entry.operation, bionic_id( definition.id ).is_valid(),
                     definition.id, "bionic" );
    }

}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
