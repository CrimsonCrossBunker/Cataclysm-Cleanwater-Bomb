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

bool native_nonnegative_int( const std::int64_t value )
{
    return value >= 0 && value <= std::numeric_limits<int>::max();
}

bool finite_native_float( const double value )
{
    return std::isfinite( value ) && std::fabs( value ) <= std::numeric_limits<float>::max();
}

template<typename ValidationState>
void validate_recipe_groups(
    const std::vector<recipe_group_registration> &recipe_groups,
    const bool check_engine_state,
    ValidationState &state )
{
    static const std::set<std::string> recipe_group_match_types = {
        "EXACT", "TYPE", "SUBTYPE", "PREFIX", "CONTAINS"
    };
    for( const recipe_group_registration &entry : recipe_groups ) {
        const recipe_group_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "recipe group" );
        if( definition.building_type.empty() || !state.recipe_group_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "recipe group '" + definition.id +
                                      "' requires a building type and one registration per transaction" );
        }
        std::set<std::string> group_recipe_ids;
        for( const recipe_group_recipe_data &recipe : definition.recipes ) {
            if( recipe.id.empty() || recipe.description.empty() ||
                !group_recipe_ids.insert( recipe.id ).second ) {
                throw std::runtime_error( "recipe group '" + definition.id +
                                          "' has an invalid or duplicate recipe entry" );
            }
            if( check_engine_state && state.declared_recipe_ids.count( recipe.id ) == 0 &&
                !recipe_id( recipe.id ).is_valid() ) {
                throw std::runtime_error( "recipe group '" + definition.id +
                                          "' references unknown recipe '" + recipe.id + "'" );
            }
            for( const recipe_group_terrain_data &terrain : recipe.terrains ) {
                std::string match_type = terrain.match_type;
                std::transform( match_type.begin(), match_type.end(), match_type.begin(),
                []( const unsigned char ch ) {
                    return static_cast<char>( std::toupper( ch ) );
                } );
                if( terrain.overmap_terrain.empty() || recipe_group_match_types.count( match_type ) == 0 ) {
                    throw std::runtime_error( "recipe group '" + definition.id +
                                              "' has an invalid overmap-terrain matcher" );
                }
                for( const auto &[parameter, values] : terrain.parameters ) {
                    if( parameter.empty() || values.empty() || values.count( "" ) != 0 ) {
                        throw std::runtime_error( "recipe group '" + definition.id +
                                                  "' has an invalid terrain parameter" );
                    }
                }
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            detail::recipe_group_exists( definition.id ),
                            definition.id, "recipe group" );
    }
}

template<typename ValidationState>
void validate_scents_butchery_and_actions(
    const std::vector<scent_type_registration> &scent_types,
    const std::vector<butchery_requirement_registration> &butchery_requirement_entries,
    const std::vector<item_action_registration> &item_actions,
    const bool check_engine_state,
    const items_content_validation_context &context,
    ValidationState &state )
{
    for( const scent_type_registration &entry : scent_types ) {
        const scent_type_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "scent type" );
        if( definition.receptive_species.empty() || !state.scent_type_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "scent type '" + definition.id +
                                      "' requires receptive species and one registration per transaction" );
        }
        for( const std::string &species : definition.receptive_species ) {
            if( species.empty() || ( check_engine_state &&
                                     !ctx_defines( context.defines_species, species ) &&
                                     !species_id( species ).is_valid() ) ) {
                throw std::runtime_error( "scent type '" + definition.id +
                                          "' references unknown species '" + species + "'" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            scenttype_id( definition.id ).is_valid(),
                            definition.id, "scent type" );
    }

    for( const butchery_requirement_registration &entry : butchery_requirement_entries ) {
        const butchery_requirement_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "butchery requirement" );
        if( definition.entries.empty() || !state.butchery_requirement_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "butchery requirement '" + definition.id +
                                      "' requires entries and one registration per transaction" );
        }
        for( const auto &requirement : definition.entries ) {
            if( !finite_native_float( requirement.speed ) || requirement.speed < 0.0 ||
                !platform_creature_size( requirement.size ) || !platform_butcher_type( requirement.butcher ) ||
                requirement.requirement.empty() ||
                ( check_engine_state && state.requirement_ids.count( requirement.requirement ) == 0 &&
                  !requirement_id( requirement.requirement ).is_valid() ) ) {
                throw std::runtime_error( "butchery requirement '" + definition.id +
                                          "' has an invalid entry" );
            }
        }
        validate_operation( check_engine_state, entry.operation,
                            string_id<butchery_requirements>( definition.id ).is_valid(),
                            definition.id, "butchery requirement" );
    }

    for( const item_action_registration &entry : item_actions ) {
        const item_action_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "item action" );
        if( definition.name.empty() || !state.item_action_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "item action '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        validate_operation( check_engine_state, entry.operation,
                            detail::item_action_registry_find( definition.id ) != nullptr,
                            definition.id, "item action" );
    }
}

template<typename ValidationState>
void validate_item_group_entries(
    const std::string &id,
    const std::vector<item_group_entry_definition_data> &entries,
    const bool collection,
    const bool check_engine_state,
    const items_content_validation_context &context,
    const ValidationState &state,
    std::map<std::string, std::vector<std::string>> &item_group_children )
{
    const auto validate_group_reference = [&]( const std::string & target ) {
        if( target == id || ( state.item_group_ids.count( target ) == 0 && check_engine_state &&
                              !item_group::group_is_defined( item_group_id( target ) ) ) ) {
            throw std::runtime_error( "item group '" + id +
                                      "' references unknown or recursive group '" + target + "'" );
        }
        if( state.item_group_ids.count( target ) != 0 ) {
            item_group_children[id].push_back( target );
        }
    };
    const auto validate_group_item = [&]( const std::string & target,
    const std::string_view field, const bool migrate ) {
        const itype_id item_id( target );
        if( target.empty() || ( target != "null" && state.declared_item_ids.count( target ) == 0 &&
                                check_engine_state &&
                                !item::type_is_defined( item_id ) &&
                                ( !migrate || !item::type_is_defined( item_controller->migrate_id( item_id ) ) ) ) ) {
            throw std::runtime_error( "item group '" + id + "' references an unknown " +
                                      std::string( field ) + " item '" + target + "'" );
        }
    };
    const auto validate_spawn_reference = [&]( const item_group_reference & reference,
    const std::string_view field ) {
        if( reference.group ) {
            validate_group_reference( reference.id );
        } else {
            validate_group_item( reference.id, field, true );
        }
    };
    for( const item_group_entry_definition_data &group_entry : entries ) {
        const bool probability_valid = group_entry.probability > 0 &&
                                       native_int( group_entry.probability ) &&
                                       ( !collection || group_entry.probability <= 100 );
        if( !probability_valid ) {
            throw std::runtime_error( "item group '" + id + "' has an invalid probability" );
        }
        if( group_entry.subgroup ) {
            validate_item_group_entries(
                id, group_entry.children, *group_entry.subgroup == Item_group::G_COLLECTION,
                check_engine_state, context, state, item_group_children );
            continue;
        }
        if( group_entry.id.empty() || group_entry.variant.size() > 256 ||
            group_entry.variant.find( '\0' ) != std::string::npos ||
            !native_int( group_entry.count_min ) || !native_int( group_entry.count_max ) ||
            group_entry.charges_min < -1 || group_entry.charges_max < -1 ||
            !native_int( group_entry.charges_min ) || !native_int( group_entry.charges_max ) ||
            ( group_entry.wrapper_variant && !group_entry.wrapper ) ) {
            throw std::runtime_error( "item group '" + id + "' contains an invalid entry" );
        }
        if( group_entry.wrapper ) {
            validate_group_item( *group_entry.wrapper, "wrapper", false );
        }
        if( group_entry.container ) {
            validate_spawn_reference( *group_entry.container, "container" );
        }
        if( group_entry.ammo ) {
            validate_spawn_reference( *group_entry.ammo, "ammo" );
        }
        for( const std::string &component : group_entry.components ) {
            validate_group_item( component, "component", false );
        }
        if( group_entry.artifact && ( group_entry.artifact->id.is_empty() ||
                                      ( check_engine_state &&
                                        !ctx_defines( context.defines_relic_procgen,
                                                group_entry.artifact->id.str() ) &&
                                        !group_entry.artifact->id.is_valid() ) ) ) {
            throw std::runtime_error( "item group '" + id + "' references an unknown relic preset" );
        }
        if( group_entry.group ) {
            validate_group_reference( group_entry.id );
        }
        for( const item_group_reference &child : group_entry.contents ) {
            validate_spawn_reference( child, "contents" );
        }
    }
}

template<typename ValidationState>
void validate_ammo_effects(
    const std::vector<ammo_effect_registration> &ammo_effects,
    const runtime &owner_runtime,
    const bool check_engine_state,
    const items_content_validation_context &context,
    ValidationState &state )
{
    const auto defines_explosion_light = [&context, check_engine_state]( const std::string & id ) {
        return !check_engine_state || id.empty() ||
               ctx_defines( context.defines_explosion_light, id ) ||
               explosion_light_str_id( id ).is_valid();
    };
    const auto percent = []( const std::int64_t value ) {
        return value >= 0 && value <= 100;
    };
    for( const ammo_effect_registration &entry : ammo_effects ) {
        const ammo_effect_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "ammo effect" );
        if( !state.ammo_effect_ids.insert( definition.id ).second ||
            !percent( definition.trigger_chance ) ) {
            throw std::runtime_error( "ammo effect '" + definition.id +
                                      "' has a duplicate id or invalid trigger chance" );
        }
        const auto validate_field = [&]( const ammo_field_definition_data & field, const bool trail ) {
            if( field.field.empty() || !native_nonnegative_int( field.intensity_min ) ||
                !native_nonnegative_int( field.intensity_max ) || field.intensity_max < field.intensity_min ||
                !percent( field.chance ) || ( !trail && ( !native_nonnegative_int( field.radius ) ||
                    !native_nonnegative_int( field.height ) || !native_nonnegative_int( field.footprint ) ) ) ||
                ( check_engine_state && !ctx_defines( context.defines_field_type, field.field ) &&
                  !field_type_str_id( field.field ).is_valid() ) ) {
                throw std::runtime_error( "ammo effect '" + definition.id + "' has an invalid " +
                                          ( trail ? "trail" : "field burst" ) );
            }
        };
        for( const ammo_field_definition_data &field : definition.field_bursts ) {
            validate_field( field, false );
        }
        for( const ammo_field_definition_data &field : definition.trails ) {
            validate_field( field, true );
        }
        const auto validate_character_effect = [&]( const ammo_character_effect_definition_data & effect,
        const bool area ) {
            if( effect.effect.empty() || effect.duration_turns <= 0 || !native_int( effect.duration_turns ) ||
                effect.intensity_min <= 0 || !native_nonnegative_int( effect.intensity_max ) ||
                effect.intensity_max < effect.intensity_min || ( area && ( !percent( effect.chance ) ||
                    !native_nonnegative_int( effect.radius ) || effect.hits_min <= 0 ||
                    effect.hits_max < effect.hits_min || !native_nonnegative_int( effect.hits_max ) ) ) ||
                ( check_engine_state && !ctx_defines( context.defines_effect_type, effect.effect ) &&
                  !efftype_id( effect.effect ).is_valid() ) ) {
                throw std::runtime_error( "ammo effect '" + definition.id + "' has an invalid " +
                                          ( area ? "area effect" : "on-hit effect" ) );
            }
        };
        for( const ammo_character_effect_definition_data &effect : definition.on_hit_effects ) {
            validate_character_effect( effect, false );
        }
        for( const ammo_character_effect_definition_data &effect : definition.area_effects ) {
            validate_character_effect( effect, true );
        }
        if( definition.has_explosion && ( !finite_native_float( definition.explosion_power ) ||
                                          definition.explosion_power < 0.0 || !finite_native_float( definition.explosion_distance_factor ) ||
                                          definition.explosion_distance_factor < 0.0 || definition.explosion_distance_factor > 1.0 ||
                                          !native_nonnegative_int( definition.explosion_max_noise ) ||
                                          !native_nonnegative_int( definition.casing_mass ) ||
                                          !finite_native_float( definition.fragment_mass ) ||
                                          definition.fragment_mass <= 0.0 || !percent( definition.fragment_recovery ) ||
                                          ( check_engine_state && !defines_explosion_light( definition.explosion_light ) ) ||
                                          ( check_engine_state && definition.fragment_drop != "null" &&
                                            state.declared_item_ids.count( definition.fragment_drop ) == 0 &&
                                            !item::type_is_defined( itype_id( definition.fragment_drop ) ) ) ) ) {
            throw std::runtime_error( "ammo effect '" + definition.id +
                                      "' has invalid explosion or shrapnel values" );
        }
        if( definition.has_shrapnel && !definition.has_explosion ) {
            throw std::runtime_error( "ammo effect '" + definition.id +
                                      "' attaches shrapnel without an explosion" );
        }
        for( const ammo_spell_definition_data &spell : definition.spells ) {
            if( spell.spell.empty() || spell.level < 0 || !native_int( spell.level ) ||
                ( check_engine_state && !ctx_defines( context.defines_spell, spell.spell ) &&
                  !spell_id( spell.spell ).is_valid() ) ) {
                throw std::runtime_error( "ammo effect '" + definition.id + "' has an invalid spell" );
            }
        }
        if( !definition.impact_handler.empty() &&
            !runtime_has_handler( owner_runtime, definition.impact_handler ) ) {
            throw std::runtime_error( "ammo effect '" + definition.id +
                                      "' references missing impact handler '" + definition.impact_handler + "'" );
        }
        validate_operation( check_engine_state, entry.operation,
                            ammo_effect_str_id( definition.id ).is_valid(),
                            definition.id, "ammo effect" );
    }
}

} // namespace

void items_content_transaction::impl::validate_requirement_groups(
    const std::string &id,
    const std::vector<std::vector<component_requirement>> &groups,
    const char *kind,
    const bool tools,
    const bool check_engine_state,
    const validation_state &state )
{
    for( const std::vector<component_requirement> &group : groups ) {
        if( group.empty() ) {
            throw std::runtime_error( "requirement '" + id +
                                      "' has an empty alternative group" );
        }
        for( const component_requirement &component : group ) {
            if( component.id.empty() || ( tools ? component.count == 0 : component.count <= 0 ) ||
                !native_int( component.count ) ) {
                throw std::runtime_error( "requirement '" + id + "' has an invalid " + kind );
            }
            // Some native definitions are still waiting for copy-from resolution during preparation.
            if( !check_engine_state ) {
                continue;
            }
            const itype_id item_id( component.id );
            const bool valid = component.requirement ?
                               state.requirement_ids.count( component.id ) != 0 ||
                               requirement_data::registry().count( requirement_id( component.id ) ) != 0 :
                               state.declared_item_ids.count( component.id ) != 0 ||
                               state.item_migration_ids.count( component.id ) != 0 ||
                               item::type_is_defined( item_id ) ||
                               item_controller->has_template_migration( item_id );
            if( !valid ) {
                throw std::runtime_error( "requirement '" + id + "' references unknown " +
                                          ( component.requirement ? std::string( "requirement" ) : kind ) +
                                          " '" + component.id + "'" );
            }
        }
    }
}

void items_content_transaction::impl::validate_requirement_body(
    const std::string &id,
    const requirement_definition_data &groups,
    const bool check_engine_state,
    const validation_state &state )
{
    validate_requirement_groups( id, groups.components, "component", false,
                                 check_engine_state, state );
    validate_requirement_groups( id, groups.tools, "tool", true,
                                 check_engine_state, state );
    for( const std::vector<quality_requirement_definition> &group : groups.qualities ) {
        if( group.empty() ) {
            throw std::runtime_error( "requirement '" + id + "' has an empty quality alternative group" );
        }
        for( const quality_requirement_definition &quality : group ) {
            if( quality.id.empty() || quality.level <= 0 || !native_int( quality.level ) ||
                quality.count <= 0 || !native_int( quality.count ) ||
                ( check_engine_state && state.tool_quality_ids.count( quality.id ) == 0 &&
                  !quality_id( quality.id ).is_valid() ) ) {
                throw std::runtime_error( "requirement '" + id + "' references an invalid quality" );
            }
        }
    }
}

void items_content_transaction::impl::validate_requirements(
    const bool check_engine_state,
    validation_state &state ) const
{
    for( const requirement_registration &entry : requirements ) {
        const requirement_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "requirement" );
        if( !definition.merge && definition.components.empty() && definition.tools.empty() &&
            definition.qualities.empty() ) {
            throw std::runtime_error( "requirement '" + definition.id + "' must contain native requirements" );
        }
        const bool first = state.requirement_ids.insert( definition.id ).second;
        if( !first && ( !definition.merge ||
                        state.exclusive_requirement_ids.count( definition.id ) != 0 ) ) {
            throw std::runtime_error( "requirement '" + definition.id +
                                      "' is registered more than once per transaction" );
        }
        if( !definition.merge ) {
            state.exclusive_requirement_ids.insert( definition.id );
        }
    }
    for( const requirement_registration &entry : requirements ) {
        const requirement_definition_data &definition = *entry.definition;
        validate_requirement_body( definition.id, definition, check_engine_state, state );
        if( definition.alternatives ) {
            validate_requirement_body( definition.id, *definition.alternatives,
                                       check_engine_state, state );
        }
        if( !definition.merge ) {
            validate_operation( check_engine_state, entry.operation,
                                requirement_data::registry().count( requirement_id( definition.id ) ) != 0,
                                definition.id, "requirement" );
        }
    }
}

void items_content_transaction::impl::validate_item_groups(
    const bool check_engine_state,
    const items_content_validation_context &context,
    validation_state &state ) const
{
    std::map<std::string, std::vector<std::string>> item_group_children;
    for( const item_group_registration &entry : item_groups ) {
        const item_group_definition_data &definition = *entry.definition;
        require_valid_id( definition.id, "item group" );
        if( !state.item_group_ids.insert( definition.id ).second ||
            ( definition.kind != "collection" && definition.kind != "distribution" ) ||
            definition.with_ammo < 0 || definition.with_ammo > 100 ||
            definition.with_magazine < 0 || definition.with_magazine > 100 ) {
            throw std::runtime_error( "item group '" + definition.id +
                                      "' has invalid kind, chances, or duplicate registration" );
        }
        if( ( definition.container && ( definition.container->empty() ||
                                        ( *definition.container != "null" && check_engine_state &&
                                          state.declared_item_ids.count( *definition.container ) == 0 &&
                                          !item::type_is_defined( itype_id( *definition.container ) ) ) ) ) ||
            ( definition.container_variant && !definition.container ) ||
            ( definition.overflow != Item_spawn_data::overflow_behaviour::none &&
              !definition.container ) ) {
            throw std::runtime_error( "item group '" + definition.id + "' has an invalid container" );
        }
        item_group_children.emplace( definition.id, std::vector<std::string>() );
        validate_operation( check_engine_state, entry.operation,
                            item_group::group_is_defined( item_group_id( definition.id ) ),
                            definition.id, "item group" );
        if( entry.operation == definition_operation::extend ) {
            if( definition.with_ammo != 0 || definition.with_magazine != 0 ||
                definition.container || !definition.sealed ) {
                throw std::runtime_error( "item group extension '" + definition.id +
                                          "' may only append entries" );
            }
            if( check_engine_state ) {
                const auto existing = item_controller->m_template_groups.find(
                                          item_group_id( definition.id ) );
                const std::optional<bool> is_collection =
                    existing == item_controller->m_template_groups.end() ?
                    std::nullopt : existing->second->is_collection_group();
                const bool expected_collection = definition.kind == "collection";
                if( !is_collection || *is_collection != expected_collection ) {
                    throw std::runtime_error( "item group extension '" + definition.id +
                                              "' must match the existing group kind" );
                }
            }
        }
    }
    for( const auto &registration : item_groups ) {
        const auto &definition = *registration.definition;
        validate_item_group_entries(
            definition.id, definition.entries, definition.kind == "collection",
            check_engine_state, context, state, item_group_children );
    }
    std::set<std::string> visiting_item_groups;
    std::set<std::string> visited_item_groups;
    std::function<void( const std::string & )> visit_item_group;
    visit_item_group = [&]( const std::string & id ) {
        if( visited_item_groups.count( id ) != 0 ) {
            return;
        }
        if( !visiting_item_groups.insert( id ).second ) {
            throw std::runtime_error( "item-group graph contains a cycle at '" + id + "'" );
        }
        for( const std::string &child : item_group_children.at( id ) ) {
            visit_item_group( child );
        }
        visiting_item_groups.erase( id );
        visited_item_groups.insert( id );
    };
    for( const auto &[id, children] : item_group_children ) {
        static_cast<void>( children );
        visit_item_group( id );
    }
}

void items_content_transaction::impl::validate_groups_and_ammo(
    const runtime &owner_runtime, const bool check_engine_state,
    const items_content_validation_context &context, validation_state &state ) const
{
    validate_requirements( check_engine_state, state );
    validate_recipe_groups( recipe_groups, check_engine_state, state );
    validate_scents_butchery_and_actions(
        scent_types, butchery_requirement_entries, item_actions,
        check_engine_state, context, state );
    validate_item_groups( check_engine_state, context, state );
    validate_ammo_effects( ammo_effects, owner_runtime, check_engine_state, context, state );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
