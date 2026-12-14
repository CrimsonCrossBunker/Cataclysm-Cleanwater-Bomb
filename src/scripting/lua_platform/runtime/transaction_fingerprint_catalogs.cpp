#include "scripting/lua_platform/runtime/transaction_impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <string>
#include <vector>

#include "domains/character/martialarts.h"

namespace cata::lua_platform
{

using namespace runtime_detail;

namespace
{

void fingerprint_attack_vectors(
    const std::vector<attack_vector_registration> &attack_vectors,
    std::uint64_t &state )
{
    for( const attack_vector_registration &entry : attack_vectors ) {
        hash_part( state, "attack_vector" );
        hash_part( state, operation_name( entry.operation ) );
        const attack_vector_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.weapon ? "weapon" : "unarmed" );
        hash_part( state, value.strict_limbs ? "strict" : "substitutions" );
        hash_part( state, value.armor_bonus ? "armor_bonus" : "natural_only" );
        hash_part( state, std::to_string( value.encumbrance_limit ) );
        hash_part( state, std::to_string( value.health_percent_limit ) );
        for( const std::string &limb : value.limbs ) {
            hash_part( state, limb );
        }
        for( const std::string &contact : value.contacts ) {
            hash_part( state, contact );
        }
        for( const auto &[kind, count] : value.limb_requirements ) {
            hash_part( state, kind );
            hash_part( state, std::to_string( count ) );
        }
        for( const std::string &flag : value.required_flags ) {
            hash_part( state, "requires" );
            hash_part( state, flag );
        }
        for( const std::string &flag : value.forbidden_flags ) {
            hash_part( state, "forbids" );
            hash_part( state, flag );
        }
    }
}

void fingerprint_terrain_and_post_process(
    const std::vector<terrain_transform_registration> &terrain_transforms,
    const std::vector<post_process_generator_registration> &post_process_generators,
    std::uint64_t &state )
{
    for( const terrain_transform_registration &entry : terrain_transforms ) {
        hash_part( state, "terrain_transform" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const terrain_transform_rule_definition_data &rule : entry.definition->rules ) {
            hash_part( state, rule.kind );
            for( const std::string &input : rule.inputs ) {
                hash_part( state, "input" );
                hash_part( state, input );
            }
            for( const std::string &flag : rule.flags ) {
                hash_part( state, "flag" );
                hash_part( state, flag );
            }
            for( const auto &[result, weight] : rule.results ) {
                hash_part( state, result );
                hash_part( state, std::to_string( weight ) );
            }
            for( const std::string &id : rule.optional_ids ) {
                hash_part( state, "optional_id" );
                hash_part( state, id );
            }
            hash_part( state, rule.message.raw );
            hash_part( state, rule.message.translated ? "translated" : "literal" );
            if( rule.message.translated && rule.message.translated->context ) {
                hash_part( state, "message_context" );
                hash_part( state, *rule.message.translated->context );
            }
            hash_part( state, rule.message_good ? "good" : "bad" );
        }
    }
    for( const post_process_generator_registration &entry : post_process_generators ) {
        hash_part( state, "post_process_generator" );
        hash_part( state, operation_name( entry.operation ) );
        hash_part( state, entry.definition->id );
        for( const post_process_stage_definition_data &stage : entry.definition->stages ) {
            hash_part( state, stage.kind );
            hash_part( state, std::to_string( stage.attempts ) );
            hash_part( state, std::to_string( stage.chance ) );
            hash_part( state, std::to_string( stage.min_intensity ) );
            hash_part( state, std::to_string( stage.max_intensity ) );
            hash_part( state, std::to_string( stage.scaling_days_start ) );
            hash_part( state, std::to_string( stage.scaling_days_end ) );
            hash_part( state, stage.scope );
        }
    }
}

void fingerprint_harvests(
    const std::vector<harvest_drop_type_registration> &harvest_drop_types,
    const std::vector<harvest_registration> &harvests,
    std::uint64_t &state )
{
    for( const harvest_drop_type_registration &entry : harvest_drop_types ) {
        hash_part( state, "harvest_drop_type" );
        hash_part( state, operation_name( entry.operation ) );
        const harvest_drop_type_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.item_group ? "item_group" : "item" );
        hash_part( state, value.dissect_only ? "dissect_only" : "all_butchery" );
        hash_part( state, value.field_dress_success );
        hash_part( state, value.field_dress_failure );
        hash_part( state, value.butcher_success );
        hash_part( state, value.butcher_failure );
        hash_part( state, value.dissect_success );
        hash_part( state, value.dissect_failure );
        for( const std::string &skill : value.skills ) {
            hash_part( state, skill );
        }
    }
    for( const harvest_registration &entry : harvests ) {
        hash_part( state, "harvest" );
        hash_part( state, operation_name( entry.operation ) );
        const harvest_definition_data &value = *entry.definition;
        hash_part( state, value.id );
        hash_part( state, value.message );
        hash_part( state, value.leftovers );
        hash_part( state, value.butchery_requirements );
        for( const harvest_entry_definition_data &drop : value.entries ) {
            hash_part( state, drop.output );
            hash_part( state, drop.category );
            hash_part( state, std::to_string( drop.base_minimum ) );
            hash_part( state, std::to_string( drop.base_maximum ) );
            hash_part( state, std::to_string( drop.skill_minimum ) );
            hash_part( state, std::to_string( drop.skill_maximum ) );
            hash_part( state, std::to_string( drop.maximum ) );
            hash_part( state, std::to_string( drop.mass_ratio ) );
            for( const std::string &flag : drop.flags ) {
                hash_part( state, "flag" );
                hash_part( state, flag );
            }
            for( const std::string &fault : drop.faults ) {
                hash_part( state, "fault" );
                hash_part( state, fault );
            }
        }
    }
}

} // namespace

void content_transaction::impl::fingerprint_world_catalogs( std::uint64_t &state ) const
{
    fingerprint_attack_vectors( attack_vectors, state );
    fingerprint_terrain_and_post_process( terrain_transforms, post_process_generators, state );
    fingerprint_harvests( harvest_drop_types, harvests, state );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
