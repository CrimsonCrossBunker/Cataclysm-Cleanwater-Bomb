#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

void items_content_transaction::impl::validate_recipes(
    const runtime &owner_runtime, const bool check_engine_state,
    const items_content_validation_context &context, validation_state &state ) const
{
    const auto *pimpl_ = this;
    const auto validate_op = [check_engine_state]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_operation( check_engine_state, operation, exists, id, kind );
    };
    const auto native_int = []( const std::int64_t value ) {
        return value >= std::numeric_limits<int>::min() &&
               value <= std::numeric_limits<int>::max();
    };
    const auto native_nonnegative_int = []( const std::int64_t value ) {
        return value >= 0 && value <= std::numeric_limits<int>::max();
    };
    const auto finite_native_float = []( const double value ) {
        return std::isfinite( value ) && std::fabs( value ) <= std::numeric_limits<float>::max();
    };
    static_cast<void>( &validate_op );
    static_cast<void>( &native_int );
    static_cast<void>( &native_nonnegative_int );
    static_cast<void>( &finite_native_float );
    const auto validate_recipe_skills = [&]( const recipe_definition_data & definition ) {
        if( check_engine_state && !definition.skill.empty() &&
            state.skill_ids.count( definition.skill ) == 0 &&
            !skill_id( definition.skill ).is_valid() ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' references unknown skill '" + definition.skill + "'" );
        }
        for( const auto &[skill, level] : definition.required_skills ) {
            if( ( check_engine_state && state.skill_ids.count( skill ) == 0 &&
                  !skill_id( skill ).is_valid() ) ||
                level < 0 || level > MAX_SKILL ) {
                throw std::runtime_error( "recipe '" + definition.id +
                                          "' has an invalid required skill '" + skill + "'" );
            }
        }
    };
    std::set<std::string> recipe_ids;
    std::set<std::string> uncraft_results;
    for( const recipe_registration &entry : pimpl_->recipes ) {
        const recipe_definition_data &definition = *entry.definition;
        require_valid_id( definition.id,
                          definition.nested_category ? "nested recipe category" : "recipe" );
        if( !recipe_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' is registered more than once in one transaction" );
        }
        if( definition.uncraft && !uncraft_results.insert( definition.result ).second ) {
            throw std::runtime_error( "disassembly result '" + definition.result +
                                      "' is registered more than once in one transaction" );
        }
        const bool exists = definition.uncraft ?
                            recipe_dict.uncraft.count( recipe_id( definition.result ) ) != 0 :
                            recipe_dict.recipes.count( recipe_id( definition.id ) ) != 0;
        validate_op( entry.operation, exists, definition.id,
                     definition.nested_category ? "nested recipe category" : "recipe" );
        if( definition.obsolete ) {
            if( definition.result.empty() || definition.uncraft || !definition.steps.empty() ) {
                throw std::runtime_error( "obsolete recipe '" + definition.id +
                                          "' requires a result and cannot define disassembly or steps" );
            }
            continue;
        }
        if( definition.nested_category ) {
            if( definition.name.empty() || definition.category.empty() || definition.subcategory.empty() ||
                definition.nested_recipes.empty() || definition.difficulty < 0 ||
                definition.difficulty > MAX_SKILL || !finite_native_float( definition.activity_level ) ||
                definition.activity_level <= 0.0 ) {
                throw std::runtime_error( "nested recipe category '" + definition.id +
                                          "' has invalid presentation, difficulty, activity, or members" );
            }
            if( check_engine_state && state.crafting_category_ids.count( definition.category ) == 0 &&
                !crafting_category_id( definition.category ).is_valid() ) {
                throw std::runtime_error( "nested recipe category '" + definition.id +
                                          "' references unknown category '" + definition.category + "'" );
            }
            validate_recipe_skills( definition );
            if( check_engine_state ) {
                for( const auto &[member, optional] : definition.nested_recipes ) {
                    if( !optional && state.declared_recipe_ids.count( member ) == 0 &&
                        recipe_dict.recipes.count( recipe_id( member ) ) == 0 ) {
                        throw std::runtime_error( "nested recipe category '" + definition.id +
                                                  "' references unknown recipe '" + member + "'" );
                    }
                }
            }
            continue;
        }
        if( definition.practice &&
            ( !definition.result.empty() || definition.name.empty() || definition.skill.empty() ||
              definition.blueprint || !definition.steps.empty() ) ) {
            throw std::runtime_error( "practice recipe '" + definition.id +
                                      "' needs a name and skill without an item result, blueprint or steps" );
        }
        if( definition.result.empty() &&
            ( definition.name.empty() || ( !definition.practice && definition.result_handler.empty() ) ||
              definition.uncraft || definition.reversible || definition.result_charges ) ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' without an item result requires a name and completion handler, and cannot supply disassembly or result charges" );
        }
        if( definition.time_moves < 0 ||
            definition.difficulty < 0 || definition.difficulty > MAX_SKILL ||
            !finite_native_float( definition.activity_level ) || definition.activity_level <= 0.0 ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' has invalid result, duration, difficulty, or activity" );
        }
        if( check_engine_state && ( !definition.uncraft || !definition.category.empty() ) &&
            state.crafting_category_ids.count( definition.category ) == 0 &&
            !crafting_category_id( definition.category ).is_valid() ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' references unknown category '" + definition.category + "'" );
        }
        validate_recipe_skills( definition );
        for( const auto &[skill, level] : definition.autolearn_skills ) {
            if( ( check_engine_state && state.skill_ids.count( skill ) == 0 &&
                  !skill_id( skill ).is_valid() ) ||
                level < 0 || level > MAX_SKILL ) {
                throw std::runtime_error( "recipe '" + definition.id +
                                          "' has an invalid autolearn skill '" + skill + "'" );
            }
        }
        if( const auto *linear = std::get_if<batch_savings::linear>( &definition.batching.data );
            linear && linear->offset > definition.time_moves ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' has a batch setup longer than its base duration" );
        }
        if( definition.reversible && ( !definition.byproducts.empty() ||
                                       !definition.byproduct_group.empty() ) ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' cannot be reversible and have byproducts" );
        }
        if( check_engine_state && !definition.byproduct_group.empty() &&
            state.item_group_ids.count( definition.byproduct_group ) == 0 &&
            !item_group::group_is_defined( item_group_id( definition.byproduct_group ) ) ) {
            throw std::runtime_error( "recipe '" + definition.id + "' references an unknown byproduct group" );
        }
        for( const auto &[skill, level] : definition.disassembly_learning ) {
            if( ( check_engine_state && state.skill_ids.count( skill ) == 0 &&
                  !skill_id( skill ).is_valid() ) ||
                level < 0 || level > MAX_SKILL ) {
                throw std::runtime_error( "recipe '" + definition.id +
                                          "' has an invalid disassembly learning skill '" + skill + "'" );
            }
        }
        const auto validate_recipe_requirements = [&]( const recipe_requirement_sets & requirements ) {
            for( const auto &[requirement, multiplier] : requirements ) {
                if( requirement.empty() || multiplier == 0 || !native_int( multiplier ) ||
                    ( check_engine_state && state.requirement_ids.count( requirement ) == 0 &&
                      requirement_data::registry().count( requirement_id( requirement ) ) == 0 ) ) {
                    throw std::runtime_error( "recipe '" + definition.id +
                                              "' references invalid requirement '" + requirement + "'" );
                }
            }
        };
        validate_recipe_requirements( definition.external_requirements );
        const auto validate_recipe_groups = [&]( const std::vector<std::vector<component_requirement>>
            &groups,
        const char *kind, const bool tools ) {
            for( const std::vector<component_requirement> &group : groups ) {
                if( group.empty() ) {
                    throw std::runtime_error( "recipe '" + definition.id +
                                              "' has an empty " + kind + " group" );
                }
                for( const component_requirement &component : group ) {
                    if( component.id.empty() || ( tools ? component.count == 0 : component.count <= 0 ) ||
                        !native_int( component.count ) ) {
                        throw std::runtime_error( "recipe '" + definition.id + "' has an invalid " + kind );
                    }
                    const bool valid = component.requirement ?
                                       state.requirement_ids.count( component.id ) != 0 ||
                                       requirement_data::registry().count( requirement_id( component.id ) ) != 0 :
                                       state.declared_item_ids.count( component.id ) != 0 ||
                                       state.item_migration_ids.count( component.id ) != 0 ||
                                       item::type_is_defined( itype_id( component.id ) ) ||
                                       item_controller->has_template_migration( itype_id( component.id ) );
                    // Native item inheritance is resolved before the engine-state pass.
                    if( check_engine_state && !valid ) {
                        throw std::runtime_error( "recipe '" + definition.id +
                                                  "' references unknown " +
                                                  ( component.requirement ? std::string( "requirement" ) : kind ) +
                                                  " '" + component.id + "'" );
                    }
                }
            }
        };
        if( definition.result_charges &&
            ( *definition.result_charges <= 0 ||
              *definition.result_charges > std::numeric_limits<int>::max() ) ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' has invalid result charges" );
        }
        if( definition.result_multiplier <= 0 || !native_int( definition.result_multiplier ) ) {
            throw std::runtime_error( "recipe '" + definition.id + "' has an invalid result multiplier" );
        }
        const auto validate_recipe_qualities = [&]( const auto & groups ) {
            for( const auto &group : groups ) {
                for( const quality_requirement_definition &quality : group ) {
                    if( check_engine_state && state.tool_quality_ids.count( quality.id ) == 0 &&
                        !quality_id( quality.id ).is_valid() ) {
                        throw std::runtime_error( "recipe '" + definition.id + "' references an invalid quality" );
                    }
                }
            }
        };
        const auto validate_recipe_proficiencies = [&]( const std::vector<recipe_proficiency_data>
        &values ) {
            for( const recipe_proficiency_data &proficiency : values ) {
                if( proficiency.id.empty() ||
                    ( check_engine_state && state.proficiency_ids.count( proficiency.id ) == 0 &&
                      !proficiency_id( proficiency.id ).is_valid() ) ||
                    !finite_native_float( proficiency.time_multiplier ) ||
                    !finite_native_float( proficiency.skill_penalty ) ||
                    !finite_native_float( proficiency.learning_time_multiplier ) ) {
                    throw std::runtime_error( "recipe '" + definition.id + "' has an invalid proficiency" );
                }
            }
        };
        validate_recipe_qualities( definition.qualities );
        validate_recipe_groups( definition.components, "component", false );
        validate_recipe_groups( definition.tools, "tool", true );
        validate_recipe_proficiencies( definition.proficiencies );
        if( definition.disassembly_moves < 0 ||
            definition.disassembly_moves > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "recipe '" + definition.id + "' has an invalid disassembly duration" );
        }
        if( !definition.steps.empty() && ( definition.uncraft || !definition.tools.empty() ||
                                           !definition.qualities.empty() || !definition.proficiencies.empty() ||
                                           !std::holds_alternative<batch_savings::none>( definition.batching.data ) ) ) {
            throw std::runtime_error( "stepped recipe '" + definition.id +
                                      "' must define tools, qualities, proficiencies and batch rules on each step" );
        }
        std::int64_t total_step_moves = 0;
        for( const recipe_step_definition_data &step : definition.steps ) {
            if( step.name.empty() || step.moves <= 0 ||
                step.moves > std::numeric_limits<std::int64_t>::max() - total_step_moves ||
                !finite_native_float( step.activity ) || step.activity <= 0.0 ||
                ( step.max_time && to_turns<int>( *step.max_time ) <= step.moves / 100 ) ||
                ( step.grace_period && ( !step.max_time ||
                                         to_turns<int>( *step.grace_period ) >
                                         std::numeric_limits<int>::max() - to_turns<int>( *step.max_time ) ) ) ) {
                throw std::runtime_error( "recipe '" + definition.id + "' has an invalid crafting step" );
            }
            total_step_moves += step.moves;
            if( const auto *linear = std::get_if<batch_savings::linear>( &step.batching.data );
                linear && linear->offset > step.moves ) {
                throw std::runtime_error( "recipe '" + definition.id + "' has a batch setup longer than its step" );
            }
            validate_recipe_qualities( step.qualities );
            validate_recipe_groups( step.tools, "step tool", true );
            validate_recipe_requirements( step.requirements );
            validate_recipe_proficiencies( step.proficiencies );
        }
        if( definition.blueprint ) {
            if( definition.result.empty() || definition.uncraft || !definition.steps.empty() ||
                definition.time_moves > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "recipe '" + definition.id + "' has invalid camp blueprint options" );
            }
            if( const auto &needs = definition.blueprint->needs ) {
                if( needs->time > std::numeric_limits<int>::max() - definition.time_moves ) {
                    throw std::runtime_error( "recipe '" + definition.id + "' has an invalid blueprint duration" );
                }
                for( const auto &[skill, level] : needs->skills ) {
                    if( check_engine_state && state.skill_ids.count( skill ) == 0 && !skill_id( skill ).is_valid() ) {
                        throw std::runtime_error( "recipe '" + definition.id + "' has an unknown blueprint skill" );
                    }
                }
                validate_recipe_groups( needs->components, "blueprint component", false );
                validate_recipe_groups( needs->tools, "blueprint tool", true );
                validate_recipe_qualities( needs->qualities );
            }
        }
        for( const auto &[book, properties] : definition.books ) {
            if( book.empty() || properties.level < -1 || properties.level > MAX_SKILL ||
                ( check_engine_state && !item::type_is_defined( itype_id( book ) ) &&
                  state.declared_item_ids.count( book ) == 0 ) ) {
                throw std::runtime_error( "recipe '" + definition.id + "' has an invalid book" );
            }
        }
        if( definition.scripted_output && definition.result_handler.empty() ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' with scripted output needs a completion handler" );
        }
        if( !definition.result_handler.empty() &&
            !runtime_has_handler( owner_runtime, definition.result_handler ) ) {
            throw std::runtime_error( "recipe '" + definition.id +
                                      "' references missing completion handler '" + definition.result_handler + "'" );
        }
    }

    static const std::set<std::string> plant_lifecycle_phases = {
        "plant", "grow", "mature", "overgrow", "harvest", "fertilize", "water"
    };
    std::set<std::pair<std::string, std::string>> plant_lifecycle_targets;
    for( const plant_lifecycle_registration &entry : pimpl_->plant_lifecycles ) {
        const plant_lifecycle_definition_data &definition = *entry.definition;
        if( entry.operation != definition_operation::add || definition.id.empty() ||
            definition.id.find( '#' ) != std::string::npos ||
            ( definition.target != "seed" && definition.target != "furniture" ) ||
            definition.handlers.empty() ||
            !plant_lifecycle_targets.emplace( definition.target, definition.id ).second ) {
            throw std::runtime_error( "plant lifecycle definition has an invalid or duplicate target" );
        }
        if( check_engine_state ) {
            if( definition.target == "seed" ) {
                if( state.declared_item_ids.count( definition.id ) == 0 &&
                    !item::type_is_defined( itype_id( definition.id ) ) ) {
                    throw std::runtime_error( "plant lifecycle references unknown seed item '" +
                                              definition.id + "'" );
                }
            } else if( !ctx_defines( context.defines_furniture, definition.id ) &&
                       !furn_str_id( definition.id ).is_valid() ) {
                throw std::runtime_error( "plant lifecycle references unknown furniture '" +
                                          definition.id + "'" );
            }
        }
        for( const auto &[phase, handler] : definition.handlers ) {
            if( plant_lifecycle_phases.count( phase ) == 0 || handler.empty() ||
                !runtime_has_handler( owner_runtime, handler ) ) {
                throw std::runtime_error( "plant lifecycle '" + definition.target + ":" + definition.id +
                                          "' has an invalid " + phase + " handler" );
            }
        }
    }
} catch( const std::exception &exception )
{
}

bool items_content_transaction::validate_scaled_requirement_set(
    const std::vector<std::pair<std::string, std::int64_t>> &requirements,
    std::string &error ) const
{
    try {
        struct scaled_requirement_component {
            std::string type;
            bool is_requirement = false;
            std::int64_t count = 0;
        };
        using scaled_requirement_groups =
            std::vector<std::vector<scaled_requirement_component>>;
        scaled_requirement_groups scaled_component_groups;
        scaled_requirement_groups scaled_tool_groups;
        std::set<std::string> ids;
        for( const std::pair<std::string, std::int64_t> &requirement : requirements ) {
            const std::string &id = requirement.first;
            const std::int64_t count = requirement.second;
            if( id.empty() || id.size() > 256 || id.find( '\0' ) != std::string::npos ||
                count <= 0 || count > std::numeric_limits<int>::max() ||
                !ids.insert( id ).second ) {
                throw std::runtime_error( "has invalid requirement '" + id + "'" );
            }
            const requirement_id native_id( id );
            std::vector<requirement_source_layer> pending;
            for( const requirement_registration &entry : pimpl_->requirements ) {
                if( entry.definition->id == id ) {
                    pending.push_back( native_requirement_layer( *entry.definition, pimpl_->owner ) );
                    pending.back().definition.id_ = native_id;
                    pending.back().definition.name_ = entry.definition->name.native();
                }
            }
            const auto existing = requirement_data::registry().find( native_id );
            std::optional<requirement_data> staged;
            if( !pending.empty() ) {
                staged = requirement_data::resolve_requirement_layers( native_id, pending );
            }
            const requirement_data *effective = staged ? &*staged :
                                                existing == requirement_data::registry().end() ? nullptr :
                                                &existing->second;
            if( !effective ) {
                throw std::runtime_error( "has invalid requirement '" + id + "'" );
            }
            const auto scaled_counts_fit = [count]( const auto & groups ) {
                constexpr std::int64_t native_min = std::numeric_limits<int>::min();
                constexpr std::int64_t native_max = std::numeric_limits<int>::max();
                for( const auto &group : groups ) {
                    for( const auto &component : group ) {
                        const std::int64_t component_count = component.count;
                        if( ( component_count < 0 && component_count < native_min / count ) ||
                            ( component_count > 0 && component_count > native_max / count ) ) {
                            return false;
                        }
                    }
                }
                return true;
            };
            const auto append_scaled_groups = [count](
                                                  const auto & groups,
                                                  scaled_requirement_groups & target,
            const auto & type_of, const auto & is_requirement ) {
                for( const auto &group : groups ) {
                    std::vector<scaled_requirement_component> scaled_group;
                    scaled_group.reserve( group.size() );
                    for( const auto &component : group ) {
                        const std::int64_t scaled_count =
                            static_cast<std::int64_t>( component.count ) * count;
                        scaled_group.push_back( {
                            type_of( component ), is_requirement( component ),
                            std::max<std::int64_t>( scaled_count, -1 )
                        } );
                    }
                    target.push_back( std::move( scaled_group ) );
                }
            };
            const bool counts_fit = scaled_counts_fit( effective->get_components() ) &&
                                    scaled_counts_fit( effective->get_tools() );
            if( counts_fit ) {
                append_scaled_groups(
                    effective->get_components(), scaled_component_groups,
                []( const item_comp & component ) {
                    return component.type.str();
                }, []( const item_comp & component ) {
                    return component.requirement;
                } );
                append_scaled_groups(
                    effective->get_tools(), scaled_tool_groups,
                []( const tool_comp & component ) {
                    return component.type.str();
                }, []( const tool_comp & component ) {
                    return component.requirement;
                } );
            }
            if( !counts_fit ) {
                throw std::runtime_error(
                    "requirement '" + id +
                    "' exceeds the native component/tool count range when scaled" );
            }
        }
        const auto consolidated_counts_fit = []( scaled_requirement_groups old_groups,
        const bool tools ) {
            const auto type_less = []( const scaled_requirement_component & lhs,
            const scaled_requirement_component & rhs ) {
                return std::tie( lhs.type, lhs.is_requirement ) <
                       std::tie( rhs.type, rhs.is_requirement );
            };
            for( std::vector<scaled_requirement_component> &group : old_groups ) {
                std::sort( group.begin(), group.end(), type_less );
            }
            std::sort( old_groups.begin(), old_groups.end(),
            [&type_less]( const auto & lhs, const auto & rhs ) {
                return std::lexicographical_compare(
                           lhs.begin(), lhs.end(), rhs.begin(), rhs.end(), type_less );
            } );
            std::vector<std::vector<scaled_requirement_component>> consolidated;
            for( std::vector<scaled_requirement_component> &old_group : old_groups ) {
                bool match = false;
                for( std::vector<scaled_requirement_component> &new_group : consolidated ) {
                    if( std::includes( new_group.begin(), new_group.end(),
                                       old_group.begin(), old_group.end(), type_less ) ) {
                        match = true;
                        std::swap( old_group, new_group );
                    } else if( std::includes( old_group.begin(), old_group.end(),
                                              new_group.begin(), new_group.end(), type_less ) ) {
                        match = true;
                    }
                    if( !match ) {
                        continue;
                    }
                    auto old_component = old_group.begin();
                    for( auto new_component = new_group.begin();
                         new_component != new_group.end(); ++old_component ) {
                        if( !type_less( *old_component, *new_component ) ) {
                            if( tools ) {
                                if( new_component->count < 0 && old_component->count < 0 ) {
                                    new_component->count = std::min(
                                                               new_component->count,
                                                               old_component->count );
                                } else if( new_component->count > 0 && old_component->count > 0 ) {
                                    const std::int64_t sum =
                                        new_component->count + old_component->count;
                                    if( sum > std::numeric_limits<int>::max() ) {
                                        return false;
                                    }
                                    new_component->count = sum;
                                }
                            } else {
                                const std::int64_t sum =
                                    new_component->count + old_component->count;
                                if( sum < std::numeric_limits<int>::min() ||
                                    sum > std::numeric_limits<int>::max() ) {
                                    return false;
                                }
                                new_component->count = sum;
                            }
                            ++new_component;
                        }
                    }
                    break;
                }
                if( !match ) {
                    consolidated.push_back( std::move( old_group ) );
                }
            }
            return true;
        };
        if( !consolidated_counts_fit( std::move( scaled_component_groups ), false ) ||
            !consolidated_counts_fit( std::move( scaled_tool_groups ), true ) ) {
            throw std::runtime_error(
                "combined requirements exceed the native count range during consolidation" );
        }
    } catch( const std::exception &exception ) {
        error = exception.what();
        return false;
    }
    error.clear();
    return true;
}

} // namespace cata::lua_platform

#else

#include "lua_platform_content_items.h"

namespace cata::lua_platform
{

bool items_content_transaction::validate_scaled_requirement_set(
    const std::vector<std::pair<std::string, std::int64_t>> &, std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
