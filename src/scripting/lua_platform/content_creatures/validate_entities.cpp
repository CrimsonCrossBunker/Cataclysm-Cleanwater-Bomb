#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

bool native_behavior( const std::string &id )
{
    return string_id<behavior::node_t>( id ).is_valid();
}

bool native_effect( const std::string &id )
{
    return detail::effect_type_registry_find( id ) != nullptr;
}

bool native_attack( const std::string &id )
{
    return detail::monster_attack_registry_find( id ) != nullptr;
}

bool native_weakpoint( const std::string &id )
{
    return weakpoints_id( id ).is_valid();
}

bool native_field( const std::string &id )
{
    return field_type_str_id( id ).is_valid();
}

bool native_sub_body( const std::string &id )
{
    return sub_bodypart_str_id( id ).is_valid();
}

bool native_wound( const std::string &id )
{
    return wound_type_id( id ).is_valid();
}

bool native_body( const std::string &id )
{
    return bodypart_str_id( id ).is_valid();
}

bool native_wound_fix( const std::string &id )
{
    return wound_fix_id( id ).is_valid();
}

bool native_anatomy( const std::string &id )
{
    return anatomy_id( id ).is_valid();
}

bool native_graph( const std::string &id )
{
    return bodygraph_id( id ).is_valid();
}

bool native_monster( const std::string &id )
{
    return mtype_id( id ).is_valid();
}

bool native_morale( const std::string &id )
{
    return morale_type( id ).is_valid();
}

bool native_disease( const std::string &id )
{
    return diseasetype_id( id ).is_valid();
}

bool native_monster_flag( const std::string &id )
{
    return mon_flag_str_id( id ).is_valid();
}

bool native_species( const std::string &id )
{
    return species_id( id ).is_valid();
}

bool native_emission( const std::string &id )
{
    return detail::emission_registry_find( id ) != nullptr;
}

bool native_faction( const std::string &id )
{
    return mfaction_str_id( id ).is_valid();
}

bool native_mutation_type( const std::string &id )
{
    return detail::mutation_type_registry_contains( id );
}

bool native_connect_group( const std::string &id )
{
    return detail::connect_group_registry_find( id ) != nullptr;
}

bool native_mutation_category( const std::string &id )
{
    return detail::mutation_category_registry_find( id ) != nullptr;
}

bool native_mutation( const std::string &id )
{
    return trait_id( id ).is_valid();
}

template<typename Entries, typename NativeExists>
void validate_catalog( const bool check_engine_state, const Entries &entries,
                       const char *kind, const NativeExists &native_exists )
{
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
        validate_operation( check_engine_state, entry.operation,
                            native_exists( definition.id ), definition.id, kind );
    }
}

template<typename Entries, typename NativeExists>
bool is_staged_or_native( const bool check_engine_state, const Entries &entries,
                          const std::string_view id, const NativeExists &native_exists )
{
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
}

struct entity_validation_ctx {
    const runtime &owner_runtime;
    bool check_engine_state;
    const creatures_content_validation_index &index;
    const std::vector<effect_type_registration> &effect_types;
    const std::vector<field_type_registration> &field_types;
    const std::vector<body_part_registration> &body_parts;
    const std::vector<sub_body_part_registration> &sub_body_parts;
    const std::vector<body_graph_registration> &body_graphs;
    const std::vector<wound_type_registration> &wound_types;
    const std::vector<species_registration> &species;
    const std::vector<emission_registration> &emissions;
    const std::vector<monster_attack_registration> &monster_attacks;
    const std::vector<weakpoint_set_registration> &weakpoint_sets;
    const std::vector<mutation_registration> &mutations;
    const std::vector<monster_registration> &monsters;

    bool item_exists( const std::string &id ) const {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_item && index.defines_item( id ) ) ||
                                itype_id( id ).is_valid() );
    }
    bool material_exists( const std::string &id ) const {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_material && index.defines_material( id ) ) ||
                                material_id( id ).is_valid() );
    }
    bool damage_exists( const std::string &id ) const {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_damage_type && index.defines_damage_type( id ) ) ||
                                damage_type_id( id ).is_valid() );
    }
    bool skill_exists( const std::string &id ) const {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_skill && index.defines_skill( id ) ) ||
                                skill_id( id ).is_valid() );
    }
    bool proficiency_exists( const std::string &id ) const {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_proficiency && index.defines_proficiency( id ) ) ||
                                proficiency_id( id ).is_valid() );
    }
    bool vitamin_exists( const std::string &id ) const {
        return !id.empty() && ( !check_engine_state ||
                                ( index.defines_vitamin && index.defines_vitamin( id ) ) ||
                                vitamin_id( id ).is_valid() );
    }
    bool effect_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, effect_types, id, native_effect );
    }
    bool field_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, field_types, id, native_field );
    }
    bool body_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, body_parts, id, native_body );
    }
    bool sub_body_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, sub_body_parts, id, native_sub_body );
    }
    bool graph_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, body_graphs, id, native_graph );
    }
    bool wound_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, wound_types, id, native_wound );
    }
    bool species_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, species, id, native_species );
    }
    bool emission_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, emissions, id, native_emission );
    }
    bool attack_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, monster_attacks, id, native_attack );
    }
    bool weakpoint_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, weakpoint_sets, id, native_weakpoint );
    }
    bool mutation_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, mutations, id, native_mutation );
    }
    bool monster_exists( const std::string_view id ) const {
        return is_staged_or_native( check_engine_state, monsters, id, native_monster );
    }
};

void validate_monster_death_bindings( const entity_validation_ctx &ctx,
                                      const std::map<std::string, std::string> &bindings )
{
    for( const auto &[id, handler] : bindings ) {
        require_valid_id( id, "monster" );
        require_valid_id( handler, "monster death handler" );
        if( !ctx.monster_exists( id ) ) {
            throw std::runtime_error( "death binding references unknown monster '" + id + "'" );
        }
        if( ctx.owner_runtime.handlers.count( handler ) == 0 ) {
            throw std::runtime_error( "monster '" + id + "' references missing death handler" );
        }
    }
}

void validate_body_parts( const entity_validation_ctx &ctx )
{
    for( const auto &entry : ctx.body_parts ) {
        const auto &definition = *entry.definition;
        if( !definition.main_part.empty() && !ctx.body_exists( definition.main_part ) ) {
            throw std::runtime_error( "body part '" + definition.id +
                                      "' references unknown main part" );
        }
        if( !definition.connected_to.empty() && !ctx.body_exists( definition.connected_to ) ) {
            throw std::runtime_error( "body part '" + definition.id +
                                      "' references unknown connected part" );
        }
        if( !definition.opposite.empty() && !ctx.body_exists( definition.opposite ) ) {
            throw std::runtime_error( "body part '" + definition.id +
                                      "' references unknown opposite" );
        }
        for( const std::string &id : definition.sub_parts ) {
            if( !ctx.sub_body_exists( id ) ) {
                throw std::runtime_error( "body part '" + definition.id +
                                          "' references unknown sub part '" + id + "'" );
            }
        }
        for( const auto &damage : definition.armor ) {
            if( !ctx.damage_exists( damage.first ) ) {
                throw std::runtime_error( "body part '" + definition.id +
                                          "' references unknown damage type '" + damage.first + "'" );
            }
        }
        for( const damage_unit &damage : definition.unarmed_damage ) {
            if( !ctx.damage_exists( damage.type.str() ) ) {
                throw std::runtime_error( "body part '" + definition.id +
                                          "' references unknown damage type '" + damage.type.str() + "'" );
            }
        }
        if( !definition.similar_body_part.empty() &&
            !ctx.body_exists( definition.similar_body_part ) ) {
            throw std::runtime_error( "body part '" + definition.id +
                                      "' references unknown similar part" );
        }
        for( const bp_onhit_effect &effect : definition.hit_effects ) {
            if( !ctx.effect_exists( effect.id.str() ) ||
                ( !effect.dtype.is_null() && !ctx.damage_exists( effect.dtype.str() ) ) ) {
                throw std::runtime_error( "body part '" + definition.id +
                                          "' has an unknown hit effect or damage type" );
            }
        }
    }
}

void validate_wounds_and_fixes( const entity_validation_ctx &ctx,
                                const std::vector<wound_fix_registration> &wound_fixes )
{
    for( const auto &entry : ctx.wound_types ) {
        const auto &definition = *entry.definition;
        if( definition.pain_min > definition.pain_max ||
            definition.healing_min_turns > definition.healing_max_turns ||
            definition.damage_min > definition.damage_max || definition.weight <= 0 ) {
            throw std::runtime_error( "wound '" + definition.id + "' has invalid bounds" );
        }
        for( const std::string &id : definition.damage_types ) {
            if( !ctx.damage_exists( id ) ) {
                throw std::runtime_error( "wound '" + definition.id +
                                          "' references unknown damage type '" + id + "'" );
            }
        }
        for( const wound_progression_definition_data &progression :
             definition.progressions ) {
            if( !ctx.wound_exists( progression.id ) ) {
                throw std::runtime_error( "wound '" + definition.id +
                                          "' references unknown progression '" + progression.id + "'" );
            }
        }
    }
    for( const auto &entry : wound_fixes ) {
        const auto &definition = *entry.definition;
        for( const auto &[id, level] : definition.skills ) {
            if( !ctx.skill_exists( id ) || !fits_native_int( level ) ) {
                throw std::runtime_error( "wound fix '" + definition.id +
                                          "' has an invalid skill" );
            }
        }
        for( const wound_fix_proficiency_definition_data &proficiency :
             definition.proficiencies ) {
            if( !ctx.proficiency_exists( proficiency.id ) ||
                !std::isfinite( proficiency.multiplier ) || proficiency.multiplier < 0.0 ) {
                throw std::runtime_error( "wound fix '" + definition.id +
                                          "' has an invalid proficiency" );
            }
        }
        for( const std::string &id : definition.wounds_removed ) {
            if( !ctx.wound_exists( id ) ) {
                throw std::runtime_error( "wound fix '" + definition.id +
                                          "' references unknown removed wound '" + id + "'" );
            }
        }
        for( const std::string &id : definition.wounds_added ) {
            if( !ctx.wound_exists( id ) ) {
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
        if( ctx.check_engine_state ) {
            std::string requirement_error;
            if( !ctx.index.validate_scaled_requirements ||
                !ctx.index.validate_scaled_requirements(
                    scaled_requirements, requirement_error ) ) {
                throw std::runtime_error( "wound fix '" + definition.id + "' " +
                                          requirement_error );
            }
        }
    }
}

void validate_anatomies_and_body_graphs( const entity_validation_ctx &ctx,
        const std::vector<anatomy_registration> &anatomies )
{
    for( const auto &entry : anatomies ) {
        for( const std::string &id : entry.definition->parts ) {
            if( !ctx.body_exists( id ) ) {
                throw std::runtime_error( "anatomy '" + entry.definition->id +
                                          "' references unknown body part '" + id + "'" );
            }
        }
    }
    for( const auto &entry : ctx.body_graphs ) {
        const auto &definition = *entry.definition;
        if( !definition.parent_body_part.empty() && !ctx.body_exists( definition.parent_body_part ) ) {
            throw std::runtime_error( "body graph '" + definition.id +
                                      "' references unknown parent body part" );
        }
        if( !definition.mirror.empty() && !ctx.graph_exists( definition.mirror ) ) {
            throw std::runtime_error( "body graph '" + definition.id +
                                      "' references unknown mirror graph" );
        }
        for( const body_graph_part_definition_data &part : definition.parts ) {
            if( !part.nested_graph.empty() && !ctx.graph_exists( part.nested_graph ) ) {
                throw std::runtime_error( "body graph '" + definition.id +
                                          "' references unknown nested graph" );
            }
            for( const std::string &id : part.body_parts ) {
                if( !ctx.body_exists( id ) ) {
                    throw std::runtime_error( "body graph '" + definition.id +
                                              "' references unknown body part '" + id + "'" );
                }
            }
            for( const std::string &id : part.sub_body_parts ) {
                if( !ctx.sub_body_exists( id ) ) {
                    throw std::runtime_error( "body graph '" + definition.id +
                                              "' references unknown sub body part '" + id + "'" );
                }
            }
        }
    }
}

void validate_monsters( const entity_validation_ctx &ctx )
{
    for( const auto &entry : ctx.monsters ) {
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
            if( !ctx.material_exists( id ) || portions <= 0 || !fits_native_int( portions ) ) {
                throw std::runtime_error( "monster '" + definition.id + "' has invalid material" );
            }
        }
        for( const std::string &id : definition.species ) {
            if( !ctx.species_exists( id ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references unknown species '" + id + "'" );
            }
        }
        for( const auto &[id, value] : definition.melee_damage ) {
            if( !ctx.damage_exists( id ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references unknown melee damage type '" + id + "'" );
            }
            if( value.amount < 0.0 || value.armor_penetration < 0.0 ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' has invalid melee damage for type '" + id + "'" );
            }
        }
        for( const auto &[id, amount] : definition.armor ) {
            if( !ctx.damage_exists( id ) || !std::isfinite( amount ) || amount < 0.0 ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' has invalid armor for damage type '" + id + "'" );
            }
        }
        for( const monster_attack_reference_definition_data &attack :
             definition.attacks ) {
            if( !ctx.attack_exists( attack.id ) ||
                ( attack.cooldown && ( !std::isfinite( *attack.cooldown ) || *attack.cooldown < 0.0 ) ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references invalid attack '" + attack.id + "'" );
            }
            const auto callback = definition.attack_handlers.find( attack.id );
            if( callback != definition.attack_handlers.end() &&
                ctx.owner_runtime.handlers.count( callback->second ) == 0 ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references missing attack handler" );
            }
        }
        for( const std::string &id : definition.weakpoint_sets ) {
            if( !ctx.weakpoint_exists( id ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references unknown weakpoint set '" + id + "'" );
            }
        }
        for( const ::weakpoint_family &family : definition.weakpoint_families ) {
            if( !ctx.proficiency_exists( family.proficiency.str() ) ) {
                throw std::runtime_error( "monster '" + definition.id +
                                          "' references unknown weakpoint proficiency '" +
                                          family.proficiency.str() + "'" );
            }
        }
        for( const auto &[id, interval] : definition.emissions ) {
            if( !ctx.emission_exists( id ) || interval <= 0 || !fits_native_int( interval ) ) {
                throw std::runtime_error( "monster '" + definition.id + "' has invalid emission" );
            }
        }
        for( const auto &[id, amount] : definition.starting_ammo ) {
            if( !ctx.item_exists( id ) || amount <= 0 || !fits_native_int( amount ) ) {
                throw std::runtime_error( "monster '" + definition.id + "' has invalid starting ammo" );
            }
        }
        for( const auto &[id, amount] : definition.regeneration_modifiers ) {
            if( !ctx.effect_exists( id ) || !fits_native_int( amount ) ) {
                throw std::runtime_error( "monster '" + definition.id + "' has invalid regeneration modifier" );
            }
        }
        if( !definition.death_handler.empty() &&
            ctx.owner_runtime.handlers.count( definition.death_handler ) == 0 ) {
            throw std::runtime_error( "monster '" + definition.id +
                                      "' references missing death handler" );
        }
    }
}

void validate_diseases_species_emissions( const entity_validation_ctx &ctx,
        const std::vector<disease_type_registration> &disease_types )
{
    for( const auto &entry : disease_types ) {
        const auto &definition = *entry.definition;
        if( definition.minimum_duration_turns < 0 ||
            definition.maximum_duration_turns < definition.minimum_duration_turns ||
            definition.minimum_intensity < 0 ||
            definition.maximum_intensity < definition.minimum_intensity ) {
            throw std::runtime_error( "disease type '" + definition.id + "' has invalid bounds" );
        }
        if( !definition.symptoms.empty() && !ctx.effect_exists( definition.symptoms ) ) {
            throw std::runtime_error( "disease type '" + definition.id +
                                      "' references unknown symptoms effect" );
        }
        for( const std::string &id : definition.affected_body_parts ) {
            if( !ctx.body_exists( id ) ) {
                throw std::runtime_error( "disease type '" + definition.id +
                                          "' references unknown body part" );
            }
        }
    }
    for( const auto &entry : ctx.species ) {
        const auto &definition = *entry.definition;
        for( const std::string &id : definition.flags ) {
            if( id.empty() ) {
                throw std::runtime_error( "species '" + definition.id + "' has an empty flag" );
            }
        }
    }
    for( const auto &entry : ctx.emissions ) {
        const auto &definition = *entry.definition;
        if( definition.field.empty() || definition.field == "fd_null" ||
            ( ctx.check_engine_state && !ctx.field_exists( definition.field ) ) ||
            definition.intensity <= 0 || !fits_native_int( definition.intensity ) ||
            definition.quantity <= 0 || !fits_native_int( definition.quantity ) ||
            definition.chance <= 0 || definition.chance > 100 ) {
            throw std::runtime_error( "emission '" + definition.id + "' has invalid profile" );
        }
        if( !definition.profile_handler.empty() &&
            ctx.owner_runtime.handlers.count( definition.profile_handler ) == 0 ) {
            throw std::runtime_error( "emission '" + definition.id +
                                      "' references missing profile handler" );
        }
    }
}

void validate_mutations( const entity_validation_ctx &ctx,
                         const std::vector<mutation_category_registration> &mutation_categories )
{
    for( const auto &entry : mutation_categories ) {
        const auto &definition = *entry.definition;
        if( definition.threshold_minimum < 0 || definition.base_removal_chance < 0 ||
            definition.base_removal_chance > 100 ||
            !std::isfinite( definition.base_removal_cost_multiplier ) ||
            definition.base_removal_cost_multiplier < 0.0 ) {
            throw std::runtime_error( "mutation category '" + definition.id +
                                      "' has invalid thresholds" );
        }
        if( !definition.threshold_mutation.empty() &&
            !ctx.mutation_exists( definition.threshold_mutation ) ) {
            throw std::runtime_error( "mutation category '" + definition.id +
                                      "' references unknown threshold mutation" );
        }
        if( !definition.vitamin.empty() && definition.vitamin != "null" &&
            !ctx.vitamin_exists( definition.vitamin ) ) {
            throw std::runtime_error( "mutation category '" + definition.id +
                                      "' references unknown vitamin" );
        }
    }
    for( const auto &entry : ctx.mutations ) {
        const auto &definition = *entry.definition;
        if( !definition.activation_handler.empty() &&
            ( !definition.active ||
              ctx.owner_runtime.handlers.count( definition.activation_handler ) == 0 ) ) {
            throw std::runtime_error( "mutation '" + definition.id +
                                      "' requires active=true and a registered activation handler" );
        }
        if( !definition.deactivation_handler.empty() &&
            ( !definition.active ||
              ctx.owner_runtime.handlers.count( definition.deactivation_handler ) == 0 ) ) {
            throw std::runtime_error( "mutation '" + definition.id +
                                      "' requires active=true and a registered deactivation handler" );
        }
        for( const std::string &id : definition.prereqs ) {
            if( !ctx.mutation_exists( id ) ) {
                throw std::runtime_error( "mutation '" + definition.id +
                                          "' references unknown prerequisite" );
            }
        }
        for( const std::string &id : definition.replacements ) {
            if( !ctx.mutation_exists( id ) ) {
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
            if( !ctx.vitamin_exists( id ) || !fits_native_int( amount ) ) {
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
        for( const mutation_armor_definition_data &armor : definition.armor ) {
            if( !ctx.body_exists( armor.bodypart ) || !ctx.damage_exists( armor.damage_type ) ||
                !std::isfinite( armor.amount ) ) {
                throw std::runtime_error( "mutation '" + definition.id +
                                          "' has invalid armor" );
            }
        }
        for( const mutation_attack_definition_data &attack : definition.attacks ) {
            for( const std::string &id : attack.required_mutations ) {
                if( !ctx.mutation_exists( id ) ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' has unknown attack prerequisite" );
                }
            }
            for( const std::string &id : attack.blocker_mutations ) {
                if( !ctx.mutation_exists( id ) ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' has unknown attack blocker" );
                }
            }
            for( const mutation_damage_definition_data &damage : attack.base_damage ) {
                if( !ctx.damage_exists( damage.damage_type ) ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' has unknown attack damage type" );
                }
            }
            for( const mutation_damage_definition_data &damage : attack.strength_damage ) {
                if( !ctx.damage_exists( damage.damage_type ) ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' has unknown strength damage type" );
                }
            }
        }
        for( const auto &group : definition.reflex_triggers ) {
            for( const mutation_reflex_definition_data &trigger : group ) {
                if( !trigger.handler.empty() &&
                    ctx.owner_runtime.handlers.count( trigger.handler ) == 0 ) {
                    throw std::runtime_error( "mutation '" + definition.id +
                                              "' references missing reflex handler" );
                }
            }
        }
    }
}

} // namespace

void creatures_content_transaction::impl::validate_entities(
    const runtime &owner_runtime, const bool check_engine_state,
    const creatures_content_validation_index &index ) const
{
    validate_catalog( check_engine_state, behaviors, "behavior", native_behavior );
    validate_catalog( check_engine_state, effect_types, "effect type", native_effect );
    validate_catalog( check_engine_state, monster_attacks, "monster attack", native_attack );
    validate_catalog( check_engine_state, weakpoint_sets, "weakpoint set", native_weakpoint );
    validate_catalog( check_engine_state, field_types, "field type", native_field );
    validate_catalog( check_engine_state, sub_body_parts, "sub body part", native_sub_body );
    validate_catalog( check_engine_state, wound_types, "wound", native_wound );
    validate_catalog( check_engine_state, body_parts, "body part", native_body );
    validate_catalog( check_engine_state, wound_fixes, "wound fix", native_wound_fix );
    validate_catalog( check_engine_state, anatomies, "anatomy", native_anatomy );
    validate_catalog( check_engine_state, body_graphs, "body graph", native_graph );
    validate_catalog( check_engine_state, monsters, "monster", native_monster );
    validate_catalog( check_engine_state, morale_types, "morale type", native_morale );
    validate_catalog( check_engine_state, disease_types, "disease type", native_disease );
    validate_catalog( check_engine_state, monster_flags, "monster flag", native_monster_flag );
    validate_catalog( check_engine_state, species, "species", native_species );
    validate_catalog( check_engine_state, emissions, "emission", native_emission );
    validate_catalog( check_engine_state, monster_factions, "monster faction", native_faction );
    validate_catalog( check_engine_state, mutation_types, "mutation type", native_mutation_type );
    validate_catalog( check_engine_state, connect_groups, "connect group", native_connect_group );
    validate_catalog( check_engine_state, mutation_categories, "mutation category",
                      native_mutation_category );
    validate_catalog( check_engine_state, mutations, "mutation", native_mutation );

    const entity_validation_ctx ctx{
        owner_runtime, check_engine_state, index, effect_types, field_types, body_parts,
        sub_body_parts, body_graphs, wound_types, species, emissions, monster_attacks,
        weakpoint_sets, mutations, monsters
    };
    validate_monster_death_bindings( ctx, monster_death_bindings );
    validate_body_parts( ctx );
    validate_wounds_and_fixes( ctx, wound_fixes );
    validate_anatomies_and_body_graphs( ctx, anatomies );
    validate_monsters( ctx );
    validate_diseases_species_emissions( ctx, disease_types );
    validate_mutations( ctx, mutation_categories );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
