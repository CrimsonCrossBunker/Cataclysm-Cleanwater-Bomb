#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

bool native_int( const std::int64_t value )
{
    return value >= std::numeric_limits<int>::min() &&
           value <= std::numeric_limits<int>::max();
}

bool finite_native_float( const double value )
{
    return std::isfinite( value ) && std::fabs( value ) <= std::numeric_limits<float>::max();
}

template<typename ValidationState>
void validate_recipe_skills(
    const recipe_definition_data &definition,
    const bool check_engine_state, const ValidationState &state )
{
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
}

template<typename QualityGroups, typename ValidationState>
void validate_recipe_qualities(
    const std::string &recipe_id_str,
    const QualityGroups &groups,
    const bool check_engine_state, const ValidationState &state )
{
    for( const auto &group : groups ) {
        for( const quality_requirement_definition &quality : group ) {
            if( check_engine_state && state.tool_quality_ids.count( quality.id ) == 0 &&
                !quality_id( quality.id ).is_valid() ) {
                throw std::runtime_error( "recipe '" + recipe_id_str + "' references an invalid quality" );
            }
        }
    }
}

template<typename ValidationState>
void validate_recipe_proficiencies(
    const std::string &recipe_id_str,
    const std::vector<recipe_proficiency_data> &values,
    const bool check_engine_state, const ValidationState &state )
{
    for( const recipe_proficiency_data &proficiency : values ) {
        if( proficiency.id.empty() ||
            ( check_engine_state && state.proficiency_ids.count( proficiency.id ) == 0 &&
              !proficiency_id( proficiency.id ).is_valid() ) ||
            !finite_native_float( proficiency.time_multiplier ) ||
            !finite_native_float( proficiency.skill_penalty ) ||
            !finite_native_float( proficiency.learning_time_multiplier ) ) {
            throw std::runtime_error( "recipe '" + recipe_id_str + "' has an invalid proficiency" );
        }
    }
}

template<typename ValidationState>
void validate_plant_lifecycles(
    const std::vector<plant_lifecycle_registration> &plant_lifecycles,
    const runtime &owner_runtime, const bool check_engine_state,
    const items_content_validation_context &context,
    const ValidationState &state )
{
    static const std::set<std::string> plant_lifecycle_phases = {
        "plant", "grow", "mature", "overgrow", "harvest", "fertilize", "water"
    };
    std::set<std::pair<std::string, std::string>> plant_lifecycle_targets;
    for( const plant_lifecycle_registration &entry : plant_lifecycles ) {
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
}

template<typename Groups>
bool scaled_counts_fit( const std::int64_t count, const Groups &groups )
{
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
}

template<typename Groups, typename TypeFn, typename ReqFn>
void append_scaled_groups(
    const std::int64_t count, const Groups &groups,
    scaled_requirement_groups &target,
    const TypeFn &type_of, const ReqFn &is_requirement )
{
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
}

bool consolidated_counts_fit( scaled_requirement_groups old_groups, const bool tools )
{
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
}

} // namespace

void items_content_transaction::impl::validate_recipe_requirements(
    const std::string &recipe_id_str,
    const recipe_requirement_sets &req_sets,
    const bool check_engine_state, const validation_state &state )
{
    for( const auto &[requirement, multiplier] : req_sets ) {
        if( requirement.empty() || multiplier == 0 || !native_int( multiplier ) ||
            ( check_engine_state && state.requirement_ids.count( requirement ) == 0 &&
              requirement_data::registry().count( requirement_id( requirement ) ) == 0 ) ) {
            throw std::runtime_error( "recipe '" + recipe_id_str +
                                      "' references invalid requirement '" + requirement + "'" );
        }
    }
}

void items_content_transaction::impl::validate_recipe_component_groups(
    const std::string &recipe_id_str,
    const std::vector<std::vector<component_requirement>> &groups,
    const char *kind, const bool tools,
    const bool check_engine_state, const validation_state &state )
{
    for( const std::vector<component_requirement> &group : groups ) {
        if( group.empty() ) {
            throw std::runtime_error( "recipe '" + recipe_id_str +
                                      "' has an empty " + kind + " group" );
        }
        for( const component_requirement &component : group ) {
            if( component.id.empty() || ( tools ? component.count == 0 : component.count <= 0 ) ||
                !native_int( component.count ) ) {
                throw std::runtime_error( "recipe '" + recipe_id_str + "' has an invalid " + kind );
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
                throw std::runtime_error( "recipe '" + recipe_id_str +
                                          "' references unknown " +
                                          ( component.requirement ? std::string( "requirement" ) : kind ) +
                                          " '" + component.id + "'" );
            }
        }
    }
}

void items_content_transaction::impl::validate_nested_recipe_category(
    const recipe_definition_data &definition,
    const bool check_engine_state, const validation_state &state )
{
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
    validate_recipe_skills( definition, check_engine_state, state );
    if( check_engine_state ) {
        for( const auto &[member, optional] : definition.nested_recipes ) {
            if( !optional && state.declared_recipe_ids.count( member ) == 0 &&
                recipe_dict.recipes.count( recipe_id( member ) ) == 0 ) {
                throw std::runtime_error( "nested recipe category '" + definition.id +
                                          "' references unknown recipe '" + member + "'" );
            }
        }
    }
}

void items_content_transaction::impl::validate_recipe_basics_and_materials(
    const recipe_definition_data &definition,
    const bool check_engine_state, const validation_state &state )
{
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
    validate_recipe_skills( definition, check_engine_state, state );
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
    validate_recipe_requirements( definition.id, definition.external_requirements,
                                  check_engine_state, state );
    if( definition.result_charges &&
        ( *definition.result_charges <= 0 ||
          *definition.result_charges > std::numeric_limits<int>::max() ) ) {
        throw std::runtime_error( "recipe '" + definition.id +
                                  "' has invalid result charges" );
    }
    if( definition.result_multiplier <= 0 || !native_int( definition.result_multiplier ) ) {
        throw std::runtime_error( "recipe '" + definition.id + "' has an invalid result multiplier" );
    }
    validate_recipe_qualities( definition.id, definition.qualities, check_engine_state, state );
    validate_recipe_component_groups( definition.id, definition.components, "component", false,
                                      check_engine_state, state );
    validate_recipe_component_groups( definition.id, definition.tools, "tool", true,
                                      check_engine_state, state );
    validate_recipe_proficiencies( definition.id, definition.proficiencies,
                                   check_engine_state, state );
    if( definition.disassembly_moves < 0 ||
        definition.disassembly_moves > std::numeric_limits<int>::max() ) {
        throw std::runtime_error( "recipe '" + definition.id + "' has an invalid disassembly duration" );
    }
}

void items_content_transaction::impl::validate_recipe_steps_blueprint_and_handlers(
    const recipe_definition_data &definition,
    const runtime &owner_runtime, const bool check_engine_state,
    const validation_state &state )
{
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
        validate_recipe_qualities( definition.id, step.qualities, check_engine_state, state );
        validate_recipe_component_groups( definition.id, step.tools, "step tool", true,
                                          check_engine_state, state );
        validate_recipe_requirements( definition.id, step.requirements, check_engine_state, state );
        validate_recipe_proficiencies( definition.id, step.proficiencies,
                                       check_engine_state, state );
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
            validate_recipe_component_groups( definition.id, needs->components, "blueprint component", false,
                                              check_engine_state, state );
            validate_recipe_component_groups( definition.id, needs->tools, "blueprint tool", true,
                                              check_engine_state, state );
            validate_recipe_qualities( definition.id, needs->qualities, check_engine_state, state );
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

void items_content_transaction::impl::resolve_and_scale_requirement(
    const std::string &id, const std::int64_t count,
    scaled_requirement_groups &scaled_component_groups,
    scaled_requirement_groups &scaled_tool_groups ) const
{
    const requirement_id native_id( id );
    std::vector<requirement_source_layer> pending;
    for( const requirement_registration &entry : requirements ) {
        if( entry.definition->id == id ) {
            pending.push_back( native_requirement_layer( *entry.definition, owner ) );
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
    const bool counts_fit = scaled_counts_fit( count, effective->get_components() ) &&
                            scaled_counts_fit( count, effective->get_tools() );
    if( !counts_fit ) {
        throw std::runtime_error(
            "requirement '" + id +
            "' exceeds the native component/tool count range when scaled" );
    }
    append_scaled_groups(
        count, effective->get_components(), scaled_component_groups,
    []( const item_comp & component ) {
        return component.type.str();
    }, []( const item_comp & component ) {
        return component.requirement;
    } );
    append_scaled_groups(
        count, effective->get_tools(), scaled_tool_groups,
    []( const tool_comp & component ) {
        return component.type.str();
    }, []( const tool_comp & component ) {
        return component.requirement;
    } );
}

void items_content_transaction::impl::validate_recipes(
    const runtime &owner_runtime, const bool check_engine_state,
    const items_content_validation_context &context, validation_state &state ) const
{
    std::set<std::string> recipe_ids;
    std::set<std::string> uncraft_results;
    for( const recipe_registration &entry : recipes ) {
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
        validate_operation( check_engine_state, entry.operation, exists, definition.id,
                            definition.nested_category ? "nested recipe category" : "recipe" );
        if( definition.obsolete ) {
            if( definition.result.empty() || definition.uncraft || !definition.steps.empty() ) {
                throw std::runtime_error( "obsolete recipe '" + definition.id +
                                          "' requires a result and cannot define disassembly or steps" );
            }
            continue;
        }
        if( definition.nested_category ) {
            validate_nested_recipe_category( definition, check_engine_state, state );
            continue;
        }
        validate_recipe_basics_and_materials( definition, check_engine_state, state );
        validate_recipe_steps_blueprint_and_handlers(
            definition, owner_runtime, check_engine_state, state );
    }
    validate_plant_lifecycles( plant_lifecycles, owner_runtime, check_engine_state, context, state );
}

bool items_content_transaction::validate_scaled_requirement_set(
    const std::vector<std::pair<std::string, std::int64_t>> &requirements,
    std::string &error ) const
{
    try {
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
            pimpl_->resolve_and_scale_requirement(
                id, count, scaled_component_groups, scaled_tool_groups );
        }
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

#include "scripting/lua_platform/lua_platform_content_items.h"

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
