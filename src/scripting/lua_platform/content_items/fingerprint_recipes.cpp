#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

template<typename Groups>
void hash_qualities( std::uint64_t &state, const Groups &groups )
{
    for( const auto &group : groups ) {
        hash_part( state, "quality_group" );
        for( const quality_requirement_definition &quality : group ) {
            hash_part( state, quality.id );
            hash_part( state, std::to_string( quality.level ) );
            hash_part( state, std::to_string( quality.count ) );
        }
    }
}

template<typename Groups>
void hash_tools( std::uint64_t &state, const Groups &groups )
{
    for( const auto &group : groups ) {
        hash_part( state, "tool_group" );
        for( const component_requirement &tool : group ) {
            hash_part( state, tool.id );
            hash_part( state, std::to_string( tool.count ) );
            hash_part( state, tool.requirement ? "requirement" : "item" );
        }
    }
}

template<typename Groups>
void hash_components( std::uint64_t &state, const Groups &groups )
{
    for( const auto &group : groups ) {
        hash_part( state, "component_group" );
        for( const component_requirement &component : group ) {
            hash_part( state, component.id );
            hash_part( state, std::to_string( component.count ) );
            hash_part( state, component.requirement ? "requirement" : "item" );
            hash_part( state, component.recoverable ? "recoverable" : "consumed" );
        }
    }
}

void hash_blueprint_tokens(
    std::uint64_t &state, const char *name, const blueprint_tokens &tokens )
{
    hash_part( state, name );
    for( const auto &[id, amount] : tokens ) {
        hash_part( state, id );
        hash_part( state, std::to_string( amount ) );
    }
}

void hash_batch( std::uint64_t &state, const batch_savings &batch )
{
    if( const auto *linear = std::get_if<batch_savings::linear>( &batch.data ) ) {
        hash_part( state, "linear" );
        hash_part( state, std::to_string( linear->offset ) );
        hash_part( state, std::to_string( linear->max_batch.value_or( 0 ) ) );
    } else if( const auto *logistic = std::get_if<batch_savings::logistic>( &batch.data ) ) {
        hash_part( state, "logistic" );
        hash_part( state, std::to_string( logistic->rscale ) );
        hash_part( state, std::to_string( logistic->rsize ) );
    }
}

void hash_proficiencies(
    std::uint64_t &state, const std::vector<recipe_proficiency_data> &values )
{
    for( const recipe_proficiency_data &p : values ) {
        hash_part( state, "recipe_proficiency" );
        hash_part( state, p.id );
        hash_part( state, p.required ? "required" : "optional" );
        hash_part( state, std::to_string( p.time_multiplier ) );
        hash_part( state, p.skill_penalty_assigned ? "assigned" : "default" );
        hash_part( state, std::to_string( p.skill_penalty ) );
        hash_part( state, std::to_string( p.learning_time_multiplier ) );
        hash_part( state, p.max_experience ?
                   std::to_string( to_turns<int>( *p.max_experience ) ) : "unlimited" );
    }
}

void append_recipe_entry_head_fingerprint(
    std::uint64_t &state, const recipe_registration &entry )
{
    const auto &v = *entry.definition;
    hash_part( state, "recipe" );
    hash_part( state, operation_name( entry.operation ) );
    hash_part( state, v.id );
    hash_part( state, v.nested_category ? "nested_category" :
               v.uncraft ? "uncraft_recipe" : "craft_recipe" );
    hash_part( state, v.result );
    hash_part( state, v.obsolete ? "obsolete" : "available" );
    hash_part( state, v.result_charges ?
               std::to_string( *v.result_charges ) : "default_charges" );
    hash_part( state, std::to_string( v.result_multiplier ) );
    hash_qualities( state, v.qualities );
    hash_part( state, std::to_string( v.morale_bonus ) );
    hash_part( state, std::to_string( to_turns<int>( v.morale_duration ) ) );
    for( const auto &[id, level] : v.disassembly_learning ) {
        hash_part( state, "disassembly_learning" );
        hash_part( state, id );
        hash_part( state, std::to_string( level ) );
    }
    hash_part( state, v.name );
    hash_part( state, v.description );
    hash_part( state, v.category );
    hash_part( state, v.subcategory );
    for( const std::string &flag : v.flags ) {
        hash_part( state, flag );
    }
    hash_part( state, std::to_string( v.activity_level ) );
    for( const auto &[id, optional] : v.nested_recipes ) {
        hash_part( state, id );
        hash_part( state, optional ? "optional" : "required" );
    }
    hash_part( state, v.skill );
    hash_part( state, std::to_string( v.difficulty ) );
    hash_part( state, std::to_string( v.time_moves ) );
    hash_part( state, v.autolearn ? "autolearn" : "manual" );
    hash_part( state, v.never_learn ? "never_learn" : "learnable" );
    if( const auto &practice = v.practice ) {
        hash_part( state, "recipe_practice" );
        hash_part( state, std::to_string( practice->min_difficulty ) );
        hash_part( state, std::to_string( practice->max_difficulty ) );
        hash_part( state, std::to_string( practice->skill_limit ) );
    }
    hash_part( state, std::to_string( v.character_resources.mana ) );
    hash_part( state, std::to_string( v.character_resources.stamina ) );
    for( const auto &[stat, minimum] : v.required_stats ) {
        hash_part( state, "recipe_stat_requirement" );
        hash_part( state, std::to_string( static_cast<int>( stat ) ) );
        hash_part( state, std::to_string( minimum ) );
    }
    hash_part( state, v.reversible ? "reversible" : "irreversible" );
    hash_part( state, v.variant );
    hash_part( state, v.container );
    hash_part( state, v.container_variant );
    hash_part( state, v.contained ? "contained" : "uncontained" );
    hash_part( state, v.sealed ? "sealed" : "unsealed" );
    hash_batch( state, v.batching );
    hash_part( state, std::to_string( v.disassembly_moves ) );
}

void append_recipe_entry_steps_and_blueprint_fingerprint(
    std::uint64_t &state, const recipe_definition_data &v )
{
    for( const recipe_step_definition_data &step : v.steps ) {
        hash_part( state, "recipe_step" );
        hash_part( state, step.name );
        hash_part( state, std::to_string( step.moves ) );
        hash_part( state, std::to_string( step.activity ) );
        hash_part( state, step.attention == step_attention::unattended ? "unattended" : "none" );
        hash_part( state, step.unattended_message );
        hash_part( state, step.max_time ? std::to_string( to_turns<int>( *step.max_time ) ) :
                   "no_max_time" );
        hash_part( state, step.grace_period ? std::to_string( to_turns<int>( *step.grace_period ) ) :
                   "no_grace_period" );
        hash_batch( state, step.batching );
        hash_qualities( state, step.qualities );
        hash_tools( state, step.tools );
        for( const auto &[id, amount] : step.requirements ) {
            hash_part( state, "step_requirement" );
            hash_part( state, id );
            hash_part( state, std::to_string( amount ) );
        }
        hash_proficiencies( state, step.proficiencies );
    }
    for( const std::string &flag : v.removed_result_flags ) {
        hash_part( state, "removed_result_flag" );
        hash_part( state, flag );
    }
    for( const auto &[id, count] : v.byproducts ) {
        hash_part( state, "byproduct" );
        hash_part( state, id );
        hash_part( state, std::to_string( count ) );
    }
    hash_part( state, v.byproduct_group );
    if( const auto &blueprint = v.blueprint ) {
        hash_part( state, "camp_blueprint" );
        hash_part( state, blueprint->update );
        hash_part( state, blueprint->name );
        for( const std::string &resource : blueprint->resources ) {
            hash_part( state, "blueprint_resource" );
            hash_part( state, resource );
        }
        hash_blueprint_tokens( state, "blueprint_provides", blueprint->provides );
        hash_blueprint_tokens( state, "blueprint_requires", blueprint->requires_tokens );
        hash_blueprint_tokens( state, "blueprint_excludes", blueprint->excludes );
        for( const auto &[parameter, labels] : blueprint->parameter_labels ) {
            hash_part( state, "blueprint_parameter" );
            hash_part( state, parameter );
            for( const auto &[value, label] : labels ) {
                hash_part( state, value );
                hash_part( state, label );
            }
        }
        hash_part( state, blueprint->check_needs ? "check_needs" : "unchecked_needs" );
        if( const auto &needs = blueprint->needs ) {
            hash_part( state, "explicit_needs" );
            hash_part( state, std::to_string( needs->time ) );
            for( const auto &[skill, level] : needs->skills ) {
                hash_part( state, skill );
                hash_part( state, std::to_string( level ) );
            }
            hash_components( state, needs->components );
            hash_tools( state, needs->tools );
            hash_qualities( state, needs->qualities );
        }
    }
}

void append_recipe_entry_tail_fingerprint(
    std::uint64_t &state, const recipe_definition_data &v )
{
    for( const auto &[skill, level] : v.autolearn_skills ) {
        hash_part( state, "autolearn_skill" );
        hash_part( state, skill );
        hash_part( state, std::to_string( level ) );
    }
    hash_components( state, v.components );
    hash_tools( state, v.tools );
    for( const auto &[id, level] : v.required_skills ) {
        hash_part( state, id );
        hash_part( state, std::to_string( level ) );
    }
    for( const auto &[id, amount] : v.external_requirements ) {
        hash_part( state, id );
        hash_part( state, std::to_string( amount ) );
    }
    hash_proficiencies( state, v.proficiencies );
    for( const auto &[id, book] : v.books ) {
        hash_part( state, id );
        hash_part( state, std::to_string( book.level ) );
        hash_part( state, book.name );
        hash_part( state, book.hidden ? "hidden" : "visible" );
    }
    hash_part( state, v.result_handler );
    hash_part( state, v.scripted_output ? "scripted_output" : "ordinary_output" );
}

void append_plant_lifecycle_fingerprints(
    std::uint64_t &state,
    const std::vector<plant_lifecycle_registration> &plant_lifecycles )
{
    for( const auto &entry : plant_lifecycles ) {
        hash_part( state, "plant_lifecycle" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->target );
        hash_part( state, entry.definition->id );
        for( const auto &[id, handler] : entry.definition->handlers ) {
            hash_part( state, id );
            hash_part( state, handler );
        }
    }
}

} // namespace

void items_content_transaction::impl::append_fingerprint_recipes( std::uint64_t &state ) const
{
    for( const auto &entry : recipes ) {
        append_recipe_entry_head_fingerprint( state, entry );
        append_recipe_entry_steps_and_blueprint_fingerprint( state, *entry.definition );
        append_recipe_entry_tail_fingerprint( state, *entry.definition );
    }
    append_plant_lifecycle_fingerprints( state, plant_lifecycles );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
