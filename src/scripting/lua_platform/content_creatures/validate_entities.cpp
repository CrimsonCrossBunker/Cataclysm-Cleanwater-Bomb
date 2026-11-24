#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void creatures_content_transaction::impl::validate_entities(
    const runtime &owner_runtime, const bool check_engine_state,
    const creatures_content_validation_index &index ) const
{
    const auto validate_op = [check_engine_state]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_operation( check_engine_state, operation, exists, id, kind );
    };
    static_cast<void>( &validate_op );
    const auto *pimpl_ = this;
    const auto validate_catalog = [&require_valid_id, &validate_operation]( const auto & entries,
    const char *kind, const auto & native_exists ) {
        using registration_type = typename std::decay_t<decltype( entries )>::value_type;
        static_cast<void>( sizeof( registration_type ) );
        std::set<std::string> ids;
        for( const auto &entry : entries ) {
            if( !entry.definition ) {
                throw std::runtime_error( std::string( kind ) + " has null definition" );
            }
            const auto &definition = *entry.definition;
            require_valid_id( definition.id, kind );
            if( !ids.insert( definition.id ).second ) {
                throw std::runtime_error( std::string( kind ) + " '" + definition.id +
                                          "' is registered more than once per transaction" );
            }
            validate_op( entry.operation, native_exists( definition.id ),
                         definition.id, kind );
        }
    };
    const auto native_behavior = []( const std::string & id ) {
        return string_id<behavior::node_t>( id ).is_valid();
    };
    const auto native_effect = []( const std::string & id ) {
        return detail::effect_type_registry_find( id ) != nullptr;
    };
    const auto native_attack = []( const std::string & id ) {
        return detail::monster_attack_registry_find( id ) != nullptr;
    };
    const auto native_weakpoint = []( const std::string & id ) {
        return weakpoints_id( id ).is_valid();
    };
    const auto native_field = []( const std::string & id ) {
        return field_type_str_id( id ).is_valid();
    };
    const auto native_sub_body = []( const std::string & id ) {
        return sub_bodypart_str_id( id ).is_valid();
    };
    const auto native_wound = []( const std::string & id ) {
        return wound_type_id( id ).is_valid();
    };
    const auto native_body = []( const std::string & id ) {
        return bodypart_str_id( id ).is_valid();
    };
    const auto native_wound_fix = []( const std::string & id ) {
        return wound_fix_id( id ).is_valid();
    };
    const auto native_anatomy = []( const std::string & id ) {
        return anatomy_id( id ).is_valid();
    };
    const auto native_graph = []( const std::string & id ) {
        return bodygraph_id( id ).is_valid();
    };
    const auto native_monster = []( const std::string & id ) {
        return mtype_id( id ).is_valid();
    };
    const auto native_morale = []( const std::string & id ) {
        return morale_type( id ).is_valid();
    };
    const auto native_disease = []( const std::string & id ) {
        return diseasetype_id( id ).is_valid();
    };
    const auto native_monster_flag = []( const std::string & id ) {
        return mon_flag_str_id( id ).is_valid();
    };
    const auto native_species = []( const std::string & id ) {
        return species_id( id ).is_valid();
    };
    const auto native_emission = []( const std::string & id ) {
        return detail::emission_registry_find( id ) != nullptr;
    };
    const auto native_faction = []( const std::string & id ) {
        return mfaction_str_id( id ).is_valid();
    };
    const auto native_mutation_type = []( const std::string & id ) {
        return detail::mutation_type_registry_contains( id );
    };
    const auto native_connect_group = []( const std::string & id ) {
        return detail::connect_group_registry_find( id ) != nullptr;
    };
    const auto native_mutation_category = []( const std::string & id ) {
        return detail::mutation_category_registry_find( id ) != nullptr;
    };
    const auto native_mutation = []( const std::string & id ) {
        return trait_id( id ).is_valid();
    };

    validate_catalog( pimpl_->behaviors, "behavior", native_behavior );
    validate_catalog( pimpl_->effect_types, "effect type", native_effect );
    validate_catalog( pimpl_->monster_attacks, "monster attack", native_attack );
    validate_catalog( pimpl_->weakpoint_sets, "weakpoint set", native_weakpoint );
    validate_catalog( pimpl_->field_types, "field type", native_field );
    validate_catalog( pimpl_->sub_body_parts, "sub body part", native_sub_body );
    validate_catalog( pimpl_->wound_types, "wound", native_wound );
    validate_catalog( pimpl_->body_parts, "body part", native_body );
    validate_catalog( pimpl_->wound_fixes, "wound fix", native_wound_fix );
    validate_catalog( pimpl_->anatomies, "anatomy", native_anatomy );
    validate_catalog( pimpl_->body_graphs, "body graph", native_graph );
    validate_catalog( pimpl_->monsters, "monster", native_monster );
    validate_catalog( pimpl_->morale_types, "morale type", native_morale );
    validate_catalog( pimpl_->disease_types, "disease type", native_disease );
    validate_catalog( pimpl_->monster_flags, "monster flag", native_monster_flag );
    validate_catalog( pimpl_->species, "species", native_species );
    validate_catalog( pimpl_->emissions, "emission", native_emission );
    validate_catalog( pimpl_->monster_factions, "monster faction", native_faction );
    validate_catalog( pimpl_->mutation_types, "mutation type", native_mutation_type );
    validate_catalog( pimpl_->connect_groups, "connect group", native_connect_group );
    validate_catalog( pimpl_->mutation_categories, "mutation category",
                      native_mutation_category );
    validate_catalog( pimpl_->mutations, "mutation", native_mutation );
    const auto staged = [check_engine_state]( const auto & entries,
    const std::string_view id, const auto & native_exists ) {
        // Bootstrap validates structure without consulting engine registries.
        // Resolve native and dependency-Mod references during apply validation.
        if( id.empty() ) {
            return false;
        }
        if( !check_engine_state ) {
            return true;
        }
        return std::any_of( entries.begin(), entries.end(), [id]( const auto & entry ) {
            return entry.definition->id == id;
        } ) || native_exists( std::string( id ) );
    };
    for( const auto &[id, handler] : pimpl_->monster_death_bindings ) {
        require_valid_id( id, "monster" );
        require_valid_id( handler, "monster death handler" );
        if( !staged( pimpl_->monsters, id, native_monster ) ) {
            throw std::runtime_error( "death binding references unknown monster '" + id + "'" );
        }
        if( owner_runtime.handlers.count( handler ) == 0 ) {
            throw std::runtime_error( "monster '" + id + "' references missing death handler" );
        }
    }
    const auto item_exists = [&index, check_engine_state]( const std::string & id ) {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_item && index.defines_item( id ) ) ||
                                itype_id( id ).is_valid() );
    };
    const auto material_exists = [&index, check_engine_state]( const std::string & id ) {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_material && index.defines_material( id ) ) ||
                                material_id( id ).is_valid() );
    };
    const auto damage_exists = [&index, check_engine_state]( const std::string & id ) {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_damage_type && index.defines_damage_type( id ) ) ||
                                damage_type_id( id ).is_valid() );
    };
    const auto skill_exists = [&index, check_engine_state]( const std::string & id ) {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_skill && index.defines_skill( id ) ) ||
                                skill_id( id ).is_valid() );
    };
    const auto proficiency_exists = [&index, check_engine_state]( const std::string & id ) {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_proficiency && index.defines_proficiency( id ) ) ||
                                proficiency_id( id ).is_valid() );
    };
    const auto vitamin_exists = [&index, check_engine_state]( const std::string & id ) {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_vitamin && index.defines_vitamin( id ) ) ||
                                vitamin_id( id ).is_valid() );
    };
    const auto effect_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->effect_types, id, native_effect );
    };
    const auto field_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->field_types, id, native_field );
    };
    const auto body_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->body_parts, id, native_body );
    };
    const auto sub_body_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->sub_body_parts, id, native_sub_body );
    };
    const auto graph_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->body_graphs, id, native_graph );
    };
    const auto wound_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->wound_types, id, native_wound );
    };
    const auto species_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->species, id, native_species );
    };
    const auto emission_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->emissions, id, native_emission );
    };
    const auto attack_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->monster_attacks, id, native_attack );
    };
    const auto weakpoint_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->weakpoint_sets, id, native_weakpoint );
    };
    const auto mutation_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->mutations, id, native_mutation );
    };
    for( const auto &entry : pimpl_->body_parts ) {
        const auto &definition = *entry.definition;
        if( !definition.main_part.empty() && !body_exists( definition.main_part ) ) {
            throw std::runtime_error( "body part '" + definition.id +
                                      "' references unknown main part" );
        }
        if( !definition.connected_to.empty() && !body_exists( definition.connected_to ) ) {
            throw std::runtime_error( "body part '" + definition.id +
                                      "' references unknown connected part" );
        }
        if( !definition.opposite.empty() && !body_exists( definition.opposite ) ) {
            throw std::runtime_error( "body part '" + definition.id +
                                      "' references unknown opposite" );
        }
        for( const std::string &id : definition.sub_parts ) {
            if( !sub_body_exists( id ) ) {
                throw std::runtime_error( "body part '" + definition.id +
                                          "' references unknown sub part '" + id + "'" );
            }
        }
        for( const auto &damage : definition.armor ) {
            if( !damage_exists( damage.first ) ) {
                throw std::runtime_error( "body part '" + definition.id +
                                          "' references unknown damage type '" + damage.first + "'" );
            }
        }
        for( const damage_unit &damage : definition.unarmed_damage ) {
            if( !damage_exists( damage.type.str() ) ) {
                throw std::runtime_error( "body part '" + definition.id +
                                          "' references unknown damage type '" + damage.type.str() + "'" );
            }
        }
        if( !definition.similar_body_part.empty() &&
            !body_exists( definition.similar_body_part ) ) {
            throw std::runtime_error( "body part '" + definition.id +
                                      "' references unknown similar part" );
        }
        for( const bp_onhit_effect &effect : definition.hit_effects ) {
            if( !effect_exists( effect.id.str() ) ||
                ( !effect.dtype.is_null() && !damage_exists( effect.dtype.str() ) ) ) {
                throw std::runtime_error( "body part '" + definition.id +
                                          "' has an unknown hit effect or damage type" );
            }
        }
    }
    for( const auto &entry : pimpl_->wound_types ) {
        const auto &definition = *entry.definition;
        if( definition.pain_min > definition.pain_max ||
            definition.healing_min_turns > definition.healing_max_turns ||
            definition.damage_min > definition.damage_max || definition.weight <= 0 ) {
            throw std::runtime_error( "wound '" + definition.id + "' has invalid bounds" );
        }
        for( const std::string &id : definition.damage_types ) {
            if( !damage_exists( id ) ) {
                throw std::runtime_error( "wound '" + definition.id +
                                          "' references unknown damage type '" + id + "'" );
            }
        }
        for( const cata::lua_platform::wound_progression_definition_data &progression :
             definition.progressions ) {
            if( !wound_exists( progression.id ) ) {
                throw std::runtime_error( "wound '" + definition.id +
                                          "' references unknown progression '" + progression.id + "'" );
            }
        }
    }
    for( const auto &entry : pimpl_->wound_fixes ) {
        const auto &definition = *entry.definition;
        for( const auto &[id, level] : definition.skills ) {
            if( !skill_exists( id ) || !fits_native_int( level ) ) {
                throw std::runtime_error( "wound fix '" + definition.id +
                                          "' has an invalid skill" );
            }
        }
        for( const cata::lua_platform::wound_fix_proficiency_definition_data &proficiency :
             definition.proficiencies ) {
            if( !proficiency_exists( proficiency.id ) ||
                !std::isfinite( proficiency.multiplier ) || proficiency.multiplier < 0.0 ) {
                throw std::runtime_error( "wound fix '" + definition.id +
                                          "' has an invalid proficiency" );
            }
        }
        for( const std::string &id : definition.wounds_removed ) {
            if( !wound_exists( id ) ) {
                throw std::runtime_error( "wound fix '" + definition.id +
                                          "' references unknown removed wound '" + id + "'" );
            }
        }
        for( const std::string &id : definition.wounds_added ) {
            if( !wound_exists( id ) ) {
                throw std::runtime_error( "wound fix '" + definition.id +
                                          "' references unknown added wound '" + id + "'" );
            }
        }
        std::set<std::string> requirement_ids;
        std::vector<std::pair<std::string, std::int64_t>> scaled_requirements;
        scaled_requirements.reserve( definition.requirements.size() );
        for( const wound_fix_requirement_definition_data &requirement :
             definition.requirements ) {
            if( requirement.id.empty() || requirement.id.size() > 256 ||
                requirement.id.find( '\0' ) != std::string::npos ||
                requirement.count <= 0 || !fits_native_int( requirement.count ) ||
                !requirement_ids.insert( requirement.id ).second ) {
                throw std::runtime_error( "wound fix '" + definition.id +
                                          "' has invalid requirement '" + requirement.id + "'" );
            }
            scaled_requirements.emplace_back( requirement.id, requirement.count );
        }
        if( check_engine_state ) {
            std::string requirement_error;
            if( !index.validate_scaled_requirements ||
                !index.validate_scaled_requirements(
                    scaled_requirements, requirement_error ) ) {
                throw std::runtime_error( "wound fix '" + definition.id + "' " +
                                          requirement_error );
            }
        }
    }
    for( const auto &entry : pimpl_->anatomies ) {
        for( const std::string &id : entry.definition->parts ) {
            if( !body_exists( id ) ) {
                throw std::runtime_error( "anatomy '" + entry.definition->id +
                                          "' references unknown body part '" + id + "'" );
            }
        }
    }
    for( const auto &entry : pimpl_->body_graphs ) {
        const auto &definition = *entry.definition;
        if( !definition.parent_body_part.empty() && !body_exists( definition.parent_body_part ) ) {
            throw std::runtime_error( "body graph '" + definition.id +
                                      "' references unknown parent body part" );
        }
        if( !definition.mirror.empty() && !graph_exists( definition.mirror ) ) {
            throw std::runtime_error( "body graph '" + definition.id +
                                      "' references unknown mirror graph" );
        }
        for( const cata::lua_platform::body_graph_part_definition_data &part : definition.parts ) {
            if( !part.nested_graph.empty() && !graph_exists( part.nested_graph ) ) {
                throw std::runtime_error( "body graph '" + definition.id +
                                          "' references unknown nested graph" );
            }
            for( const std::string &id : part.body_parts ) {
                if( !body_exists( id ) ) {
                    throw std::runtime_error( "body graph '" + definition.id +
                                              "' references unknown body part '" + id + "'" );
                }
            }
            for( const std::string &id : part.sub_body_parts ) {
                if( !sub_body_exists( id ) ) {
                    throw std::runtime_error( "body graph '" + definition.id +
                                              "' references unknown sub body part '" + id + "'" );
                }
            }
        }
    }
    for( const auto &entry : pimpl_->monsters ) {
        const auto &definition = *entry.definition;
        if( !definition.defense.empty() &&
            ( definition.defense_chance < 0 || definition.defense_chance > 100 ||
              !MonsterGenerator::generator().find_defense( definition.defense ) ) ) {
            throw std::runtime_error( "monster '" + definition.id + "' has an invalid defense" );
        }
        if( definition.grab_strength < 0 || !fits_native_int( definition.grab_strength ) ||
            !io::string_to_enum_optional<mdeath_type>( definition.death_corpse_type ) ) {
            throw std::runtime_error( "monster '" + definition.id + "' has invalid grab or death options" );
        }
        if( !std::isfinite( definition.status_chance_multiplier ) ||
            definition.status_chance_multiplier < 0.0 || !std::isfinite( definition.luminance ) ) {
            throw std::runtime_error( "monster '" + definition.id + "' has invalid numeric values" );
        }
        for( const auto &[id, portions] : definition.materials ) {
            if( !material_exists( id ) || portions <= 0 || !fits_native_int( portions ) ) {
                throw std::runtime_error( "monster '" + definition.id + "' has invalid material" );
            }
        }
        for( const std::string &id : definition.species ) {
            if( !species_exists( id ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references unknown species '" + id + "'" );
            }
        }
        for( const auto &[id, value] : definition.melee_damage ) {
            if( !damage_exists( id ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references unknown melee damage type '" + id + "'" );
            }
            if( value.amount < 0.0 || value.armor_penetration < 0.0 ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' has invalid melee damage for type '" + id + "'" );
            }
        }
        for( const auto &[id, amount] : definition.armor ) {
            if( !damage_exists( id ) || !std::isfinite( amount ) || amount < 0.0 ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' has invalid armor for damage type '" + id + "'" );
            }
        }
        for( const cata::lua_platform::monster_attack_reference_definition_data &attack :
             definition.attacks ) {
            if( !attack_exists( attack.id ) ||
                ( attack.cooldown && ( !std::isfinite( *attack.cooldown ) || *attack.cooldown < 0.0 ) ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references invalid attack '" + attack.id + "'" );
            }
            const auto callback = definition.attack_handlers.find( attack.id );
            if( callback != definition.attack_handlers.end() &&
                owner_runtime.handlers.count( callback->second ) == 0 ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references missing attack handler" );
            }
        }
        for( const std::string &id : definition.weakpoint_sets ) {
            if( !weakpoint_exists( id ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references unknown weakpoint set '" + id + "'" );
            }
        }
        for( const ::weakpoint_family &family : definition.weakpoint_families ) {
            if( !proficiency_exists( family.proficiency.str() ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references unknown weakpoint proficiency '" +
                                          family.proficiency.str() + "'" );
            }
        }
        for( const auto &[id, interval] : definition.emissions ) {
            if( !emission_exists( id ) || interval <= 0 || !fits_native_int( interval ) ) {
                throw std::runtime_error( "monster '" + definition.id + "' has invalid emission" );
            }
        }
        for( const auto &[id, amount] : definition.starting_ammo ) {
            if( !item_exists( id ) || amount <= 0 || !fits_native_int( amount ) ) {
                throw std::runtime_error( "monster '" + definition.id + "' has invalid starting ammo" );
            }
        }
        for( const auto &[id, amount] : definition.regeneration_modifiers ) {
            if( !effect_exists( id ) || !fits_native_int( amount ) ) {
                throw std::runtime_error( "monster '" + definition.id + "' has invalid regeneration modifier" );
            }
        }
        if( !definition.death_handler.empty() &&
            owner_runtime.handlers.count( definition.death_handler ) == 0 ) {
            throw std::runtime_error( "monster '" + definition.id +
                                      "' references missing death handler" );
        }
    }
    for( const auto &entry : pimpl_->disease_types ) {
        const auto &definition = *entry.definition;
        if( definition.minimum_duration_turns < 0 ||
            definition.maximum_duration_turns < definition.minimum_duration_turns ||
            definition.minimum_intensity < 0 ||
            definition.maximum_intensity < definition.minimum_intensity ) {
            throw std::runtime_error( "disease type '" + definition.id + "' has invalid bounds" );
        }
        if( !definition.symptoms.empty() && !effect_exists( definition.symptoms ) ) {
            throw std::runtime_error( "disease type '" + definition.id +
                                      "' references unknown symptoms effect" );
        }
        for( const std::string &id : definition.affected_body_parts ) {
            if( !body_exists( id ) ) {
                throw std::runtime_error( "disease type '" + definition.id +
                                          "' references unknown body part" );
            }
        }
    }
    for( const auto &entry : pimpl_->species ) {
        const auto &definition = *entry.definition;
        for( const std::string &id : definition.flags ) {
            if( id.empty() ) {
                throw std::runtime_error( "species '" + definition.id + "' has an empty flag" );
            }
        }
    }
    for( const auto &entry : pimpl_->emissions ) {
        const auto &definition = *entry.definition;
        if( definition.field.empty() || definition.field == "fd_null" ||
            ( check_engine_state && !field_exists( definition.field ) ) ||
            definition.intensity <= 0 || !fits_native_int( definition.intensity ) ||
            definition.quantity <= 0 || !fits_native_int( definition.quantity ) ||
            definition.chance <= 0 || definition.chance > 100 ) {
            throw std::runtime_error( "emission '" + definition.id + "' has invalid profile" );
        }
        if( !definition.profile_handler.empty() &&
            owner_runtime.handlers.count( definition.profile_handler ) == 0 ) {
            throw std::runtime_error( "emission '" + definition.id +
                                      "' references missing profile handler" );
        }
    }
    for( const auto &entry : pimpl_->mutation_categories ) {
        const auto &definition = *entry.definition;
        if( definition.threshold_minimum < 0 || definition.base_removal_chance < 0 ||
            definition.base_removal_chance > 100 ||
            !std::isfinite( definition.base_removal_cost_multiplier ) ||
            definition.base_removal_cost_multiplier < 0.0 ) {
            throw std::runtime_error( "mutation category '" + definition.id +
                                      "' has invalid thresholds" );
        }
        if( !definition.threshold_mutation.empty() &&
            !mutation_exists( definition.threshold_mutation ) ) {
            throw std::runtime_error( "mutation category '" + definition.id +
                                      "' references unknown threshold mutation" );
        }
        if( !definition.vitamin.empty() && definition.vitamin != "null" &&
            !vitamin_exists( definition.vitamin ) ) {
            throw std::runtime_error( "mutation category '" + definition.id +
                                      "' references unknown vitamin" );
        }
    }
    for( const auto &entry : pimpl_->mutations ) {
        const auto &definition = *entry.definition;
        if( !definition.activation_handler.empty() &&
            ( !definition.active || owner_runtime.handlers.count( definition.activation_handler ) == 0 ) ) {
            throw std::runtime_error( "mutation '" + definition.id +
                                      "' requires active=true and a registered activation handler" );
        }
        if( !definition.deactivation_handler.empty() &&
            ( !definition.active || owner_runtime.handlers.count( definition.deactivation_handler ) == 0 ) ) {
            throw std::runtime_error( "mutation '" + definition.id +
                                      "' requires active=true and a registered deactivation handler" );
        }
        for( const std::string &id : definition.prereqs ) {
            if( !mutation_exists( id ) ) {
                throw std::runtime_error( "mutation '" + definition.id +
                                          "' references unknown prerequisite" );
            }
        }
        for( const std::string &id : definition.replacements ) {
            if( !mutation_exists( id ) ) {
                throw std::runtime_error( "mutation '" + definition.id +
                                          "' references unknown replacement" );
            }
        }
        for( const std::string &id : definition.categories ) {
            if( id.empty() ) {
                throw std::runtime_error( "mutation '" + definition.id +
                                          "' has an empty category" );
            }
        }
        for( const auto &[id, amount] : definition.vitamin_rates ) {
            if( !vitamin_exists( id ) || !fits_native_int( amount ) ) {
                throw std::runtime_error( "mutation '" + definition.id +
                                          "' has an invalid vitamin rate" );
            }
        }
        for( const auto &[id, amount] : definition.provided_qualities ) {
            if( id.empty() || !fits_native_int( amount ) ) {
                throw std::runtime_error( "mutation '" + definition.id +
                                          "' has an invalid quality" );
            }
        }
        for( const cata::lua_platform::mutation_armor_definition_data &armor : definition.armor ) {
            if( !body_exists( armor.bodypart ) || !damage_exists( armor.damage_type ) ||
                !std::isfinite( armor.amount ) ) {
                throw std::runtime_error( "mutation '" + definition.id +
                                          "' has invalid armor" );
            }
        }
        for( const cata::lua_platform::mutation_attack_definition_data &attack : definition.attacks ) {
            for( const std::string &id : attack.required_mutations ) {
                if( !mutation_exists( id ) ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' has unknown attack prerequisite" );
                }
            }
            for( const std::string &id : attack.blocker_mutations ) {
                if( !mutation_exists( id ) ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' has unknown attack blocker" );
                }
            }
            for( const cata::lua_platform::mutation_damage_definition_data &damage : attack.base_damage ) {
                if( !damage_exists( damage.damage_type ) ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' has unknown attack damage type" );
                }
            }
            for( const cata::lua_platform::mutation_damage_definition_data &damage : attack.strength_damage ) {
                if( !damage_exists( damage.damage_type ) ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' has unknown strength damage type" );
                }
            }
        }
        for( const auto &group : definition.reflex_triggers ) {
            for( const cata::lua_platform::mutation_reflex_definition_data &trigger : group ) {
                if( !trigger.handler.empty() && owner_runtime.handlers.count( trigger.handler ) == 0 ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' references missing reflex handler" );
                }
            }
        }
    }
    error.clear();
    return true;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
