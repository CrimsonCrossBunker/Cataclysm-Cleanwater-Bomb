#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void creatures_content_transaction::impl::validate_core(
    const runtime &owner_runtime, const bool check_engine_state,
    const creatures_content_validation_index &index ) const
{
    const auto validate_op = [check_engine_state]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_operation( check_engine_state, operation, exists, id, kind );
    };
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
    const auto damage_exists = [&index, check_engine_state]( const std::string & id ) {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_damage_type && index.defines_damage_type( id ) ) ||
                                damage_type_id( id ).is_valid() );
    };
    const auto vitamin_exists = [&index, check_engine_state]( const std::string & id ) {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_vitamin && index.defines_vitamin( id ) ) ||
                                vitamin_id( id ).is_valid() );
    };
    const auto behavior_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->behaviors, id, native_behavior );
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
    const auto monster_exists = [&]( const std::string_view id ) {
        return staged( pimpl_->monsters, id, native_monster );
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
    for( const auto &entry : pimpl_->behaviors ) {
        const auto &definition = *entry.definition;
        if( !definition.strategy.empty() && behavior::strategy_map.count( definition.strategy ) == 0 ) {
            throw std::runtime_error( "behavior '" + definition.id + "' has unknown strategy" );
        }
        for( const std::string &child : definition.children ) {
            if( child.empty() || !behavior_exists( child ) ) {
                throw std::runtime_error( "behavior '" + definition.id +
                                          "' references unknown child '" + child + "'" );
            }
        }
        for( const cata::lua_platform::behavior_condition_definition_data &condition :
             definition.conditions ) {
            if( condition.policy.empty() ||
                ( !condition.native && owner_runtime.handlers.count( condition.policy ) == 0 ) ) {
                throw std::runtime_error( "behavior '" + definition.id +
                                          "' references missing condition policy '" +
                                          condition.policy + "'" );
            }
            if( condition.native && behavior::predicate_map.count( condition.policy ) == 0 ) {
                throw std::runtime_error( "behavior '" + definition.id +
                                          "' has unknown native predicate '" +
                                          condition.policy + "'" );
            }
        }
        if( definition.score ) {
            if( definition.score->policy.empty() ||
                ( !definition.score->native && owner_runtime.handlers.count(
                      definition.score->policy ) == 0 ) ||
                ( definition.score->native && behavior::score_predicate_map.count(
                      definition.score->policy ) == 0 ) ) {
                throw std::runtime_error( "behavior '" + definition.id +
                                          "' has an unknown score policy" );
            }
        }
    }
    for( const auto &entry : pimpl_->effect_types ) {
        const auto &definition = *entry.definition;
        const auto native_int = []( const std::int64_t value ) {
            return value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max();
        };
        if( definition.maximum_intensity <= 0 || !native_int( definition.maximum_intensity ) ||
            definition.maximum_effective_intensity < 0 ||
            !native_int( definition.maximum_effective_intensity ) ||
            definition.maximum_duration_turns < 0 || !native_int( definition.maximum_duration_turns ) ||
            definition.intensity_duration_turns < 0 || !native_int( definition.intensity_duration_turns ) ||
            !native_int( definition.duration_add_percent ) ||
            !native_int( definition.intensity_add_value ) || !native_int( definition.intensity_decay_step ) ||
            definition.intensity_decay_tick < 0 || !native_int( definition.intensity_decay_tick ) ||
            definition.death_chances.size() > static_cast<std::size_t>( definition.maximum_intensity ) ) {
            throw std::runtime_error( "effect type '" + definition.id +
                                      "' has invalid intensity or duration values" );
        }
        if( effect_message_ratings.count( definition.rating ) == 0 ) {
            throw std::runtime_error( "effect type '" + definition.id + "' has an invalid rating" );
        }
        if( !definition.death_event.empty() ) {
            const auto event = io::string_to_enum_optional<event_type>( definition.death_event );
            if( !event || *event == event_type::num_event_types ||
                cata::event::get_fields( *event ) != cata::event::get_fields( event_type::dies_of_infection ) ) {
                throw std::runtime_error( "effect type '" + definition.id + "' requires a character death event" );
            }
        }
        for( const vitamin_rate_effect &entry : definition.vitamin_modifiers ) {
            if( !vitamin_exists( entry.vitamin.str() ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown vitamin '" + entry.vitamin.str() + "'" );
            }
        }
        for( const limb_score_effect &modifier : definition.limb_score_modifiers ) {
            const std::string &id = modifier.score_id.str();
            if( check_engine_state && !modifier.score_id.is_valid() &&
                !( index.defines_limb_score && index.defines_limb_score( id ) ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown limb score '" + id + "'" );
            }
        }
        for( const effect_dur_mod &modifier : definition.duration_modifiers ) {
            if( !effect_exists( modifier.effect_id.str() ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' scales unknown effect '" + modifier.effect_id.str() + "'" );
            }
        }
        for( const auto &[id, optional] : definition.resist_effects ) {
            if( !optional && !effect_exists( id ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown resistance effect '" + id + "'" );
            }
        }
        for( const auto &[id, optional] : definition.removes_effects ) {
            if( !optional && !effect_exists( id ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown removed effect '" + id + "'" );
            }
        }
        for( const auto &[id, optional] : definition.blocks_effects ) {
            if( !optional && !effect_exists( id ) ) {
                throw std::runtime_error( "effect type '" + definition.id +
                                          "' references unknown blocked effect '" + id + "'" );
            }
        }
    }
    for( const auto &entry : pimpl_->monster_attacks ) {
        const auto &definition = *entry.definition;
        if( !std::isfinite( definition.cooldown ) || definition.cooldown < 0.0 ) {
            throw std::runtime_error( "monster attack '" + definition.id +
                                      "' has an invalid cooldown" );
        }
        if( !definition.handler.empty() && owner_runtime.handlers.count( definition.handler ) == 0 ) {
            throw std::runtime_error( "monster attack '" + definition.id +
                                      "' references missing handler '" + definition.handler + "'" );
        }
        if( !definition.hit_handler.empty() && ( !definition.melee ||
                owner_runtime.handlers.count( definition.hit_handler ) == 0 ) ) {
            throw std::runtime_error( "monster attack '" + definition.id +
                                      "' needs a melee attack and a registered hit handler" );
        }
        if( definition.melee ) {
            const monster_melee_definition &melee = *definition.melee;
            if( !definition.handler.empty() || melee.move_cost < 0 ||
                melee.move_cost > std::numeric_limits<int>::max() || melee.minimum_hit_size < -1 ||
                melee.minimum_hit_size > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "monster attack '" + definition.id +
                                          "' has invalid melee options" );
            }
            const auto nonnegative_float = []( const double value ) {
                return value >= 0.0 && value <= std::numeric_limits<float>::max();
            };
            if( melee.damage ) {
                for( const monster_melee_damage_definition &unit : *melee.damage ) {
                    if( !damage_exists( unit.type ) || !nonnegative_float( unit.amount ) ||
                        !nonnegative_float( unit.armor_penetration ) ||
                        !nonnegative_float( unit.armor_multiplier ) ) {
                        throw std::runtime_error( "monster attack '" + definition.id +
                                                  "' has invalid melee damage" );
                    }
                }
            }
        }
    }
    for( const auto &entry : pimpl_->weakpoint_sets ) {
        const auto &definition = *entry.definition;
        std::set<std::string> ids;
        for( const cata::lua_platform::weakpoint_definition_data &point : definition.weakpoints ) {
            if( point.id.empty() || !ids.insert( point.id ).second ||
                !std::isfinite( point.coverage ) || point.coverage < 0.0 ) {
                throw std::runtime_error( "weakpoint set '" + definition.id +
                                          "' has invalid weakpoint metadata" );
            }
            for( const cata::lua_platform::weakpoint_effect_definition_data &effect : point.effects ) {
                if( !effect.effect.empty() && !effect_exists( effect.effect ) ) {
                    throw std::runtime_error( "weakpoint '" + point.id +
                                              "' references unknown effect '" + effect.effect + "'" );
                }
                if( !effect.handler.empty() && owner_runtime.handlers.count( effect.handler ) == 0 ) {
                    throw std::runtime_error( "weakpoint '" + point.id +
                                              "' references missing handler '" + effect.handler + "'" );
                }
            }
        }
    }
    for( const auto &entry : pimpl_->field_types ) {
        const auto &definition = *entry.definition;
        if( definition.intensity_levels.empty() ) {
            throw std::runtime_error( "field type '" + definition.id +
                                      "' requires at least one intensity" );
        }
        if( !definition.wandering_field.empty() && !field_exists( definition.wandering_field ) ) {
            throw std::runtime_error( "field type '" + definition.id +
                                      "' references unknown wandering field" );
        }
        for( const cata::lua_platform::field_intensity_definition_data &level :
             definition.intensity_levels ) {
            for( const cata::lua_platform::field_effect_definition_data &effect : level.effects ) {
                if( !effect.effect.empty() && !effect_exists( effect.effect ) ) {
                    throw std::runtime_error( "field type '" + definition.id +
                                              "' references unknown effect '" + effect.effect + "'" );
                }
                if( !effect.body_part.empty() && !body_exists( effect.body_part ) ) {
                    throw std::runtime_error( "field type '" + definition.id +
                                              "' references unknown body part '" + effect.body_part + "'" );
                }
            }
        }
        for( const std::string &id : definition.immune_monsters ) {
            if( !monster_exists( id ) ) {
                throw std::runtime_error( "field type '" + definition.id +
                                          "' references unknown immune monster '" + id + "'" );
            }
        }
        for( const std::string &id : definition.blocked_monsters ) {
            if( !monster_exists( id ) ) {
                throw std::runtime_error( "field type '" + definition.id +
                                          "' references unknown blocked monster '" + id + "'" );
            }
        }
    }
    for( const auto &entry : pimpl_->sub_body_parts ) {
        const auto &definition = *entry.definition;
        if( !definition.parent.empty() && !body_exists( definition.parent ) ) {
            throw std::runtime_error( "sub body part '" + definition.id +
                                      "' references unknown parent" );
        }
        if( !definition.opposite.empty() && !sub_body_exists( definition.opposite ) ) {
            throw std::runtime_error( "sub body part '" + definition.id +
                                      "' references unknown opposite" );
        }
        if( !definition.similar_body_part.empty() &&
            !sub_body_exists( definition.similar_body_part ) ) {
            throw std::runtime_error( "sub body part '" + definition.id +
                                      "' references unknown similar part" );
        }
        for( const auto &damage : definition.unarmed_damage ) {
            if( !damage_exists( damage.first ) ) {
                throw std::runtime_error( "sub body part '" + definition.id +
                                          "' references unknown damage type '" + damage.first + "'" );
            }
        }
    }
}

bool creatures_content_transaction::validate( const runtime &owner_runtime,
        const bool check_engine_state, const creatures_content_validation_index &index,
        std::string &error ) const
{
    try {
        pimpl_->validate_core( owner_runtime, check_engine_state, index );
        pimpl_->validate_entities( owner_runtime, check_engine_state, index );
        error.clear();
        return true;
    } catch( const std::exception &exception ) {
        error = "Lua-first Mod '" + pimpl_->owner + "': " + exception.what();
        return false;
    }
}

} // namespace cata::lua_platform

#else

#include "lua_platform_content_creatures.h"

namespace cata::lua_platform
{

bool creatures_content_transaction::validate( const runtime &, bool,
        const creatures_content_validation_index &, std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
