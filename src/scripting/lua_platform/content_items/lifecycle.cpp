#include "scripting/lua_platform/content_items/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

namespace
{

bool check_finalized_entry(
    const bool valid, const std::string &kind,
    const std::string &id, std::string &error )
{
    if( !valid ) {
        error = "Lua-first " + kind + " '" + id + "' did not survive global finalization";
        return false;
    }
    return true;
}

template<typename IdType, typename Registration>
bool check_finalized_id_list(
    const std::vector<Registration> &entries, const char *kind, std::string &error )
{
    for( const Registration &entry : entries ) {
        if( !check_finalized_entry( IdType( entry.definition->id ).is_valid(), kind,
                                    entry.definition->id, error ) ) {
            return false;
        }
    }
    return true;
}

} // namespace

bool items_content_transaction::impl::validate_finalized_catalogs( std::string &error ) const
{
    if( !check_finalized_id_list<quality_id>( tool_qualities, "tool quality", error ) ||
        !check_finalized_id_list<skill_displayType_id>(
            skill_displays, "skill display category", error ) ||
        !check_finalized_id_list<skill_id>( skills, "skill", error ) ||
        !check_finalized_id_list<vitamin_id>( vitamins, "vitamin", error ) ||
        !check_finalized_id_list<flag_id>( json_flags, "JSON flag", error ) ||
        !check_finalized_id_list<jmath_func_id>( math_functions, "math function", error ) ||
        !check_finalized_id_list<damage_type_id>( damage_types, "damage type", error ) ||
        !check_finalized_id_list<material_id>( materials, "material", error ) ) {
        return false;
    }
    for( const ammunition_type_registration &entry : ammunition_types ) {
        const ammotype id( entry.definition->id );
        if( !check_finalized_entry( id.is_valid(), "ammunition type",
                                    entry.definition->id, error ) ) {
            return false;
        }
        // A default item can inherit its definition from a later JSON file or
        // be defined by another Mod. Check the final overlaid ammunition type.
        const itype_id &item_id = id->default_ammotype();
        if( !item_id.is_empty() && item_id.str() != "components" &&
            item_id.str() != "thrown" && !item::type_is_defined( item_id ) ) {
            error = "Lua-first ammunition type '" + id.str() +
                    "' references unknown default item '" + item_id.str() + "'";
            return false;
        }
    }
    if( !check_finalized_id_list<item_category_id>( item_categories, "item category", error ) ||
        !check_finalized_id_list<crafting_category_id>(
            crafting_categories, "recipe category", error ) ||
        !check_finalized_id_list<proficiency_category_id>(
            proficiency_categories, "proficiency category", error ) ||
        !check_finalized_id_list<proficiency_id>( proficiencies, "proficiency", error ) ||
        !check_finalized_id_list<weapon_category_id>(
            weapon_categories, "weapon category", error ) ) {
        return false;
    }
    for( const requirement_registration &entry : requirements ) {
        if( !check_finalized_entry(
                requirement_data::registry().count( requirement_id( entry.definition->id ) ) != 0,
                "requirement", entry.definition->id, error ) ) {
            return false;
        }
    }
    for( const recipe_group_registration &entry : recipe_groups ) {
        if( !check_finalized_entry( detail::recipe_group_exists( entry.definition->id ),
                                    "recipe group", entry.definition->id, error ) ) {
            return false;
        }
    }
    if( !check_finalized_id_list<scenttype_id>( scent_types, "scent type", error ) ||
        !check_finalized_id_list<string_id<butchery_requirements>>(
            butchery_requirement_entries, "butchery requirement", error ) ) {
        return false;
    }
    for( const item_action_registration &entry : item_actions ) {
        if( !check_finalized_entry( detail::item_action_registry_find( entry.definition->id ) != nullptr,
                                    "item action", entry.definition->id, error ) ) {
            return false;
        }
    }
    for( const item_group_registration &entry : item_groups ) {
        if( !check_finalized_entry( item_group::group_is_defined( item_group_id( entry.definition->id ) ),
                                    "item group", entry.definition->id, error ) ) {
            return false;
        }
    }
    return check_finalized_id_list<ammo_effect_str_id>( ammo_effects, "ammo effect", error );
}

bool items_content_transaction::impl::validate_finalized_items( std::string &error ) const
{
    for( const item_registration &entry : items ) {
        const item_definition_data &definition = *entry.definition;
        if( !definition.is_abstract &&
            !check_finalized_entry(
                item_controller->get_generic_factory().is_valid( itype_id( definition.id ) ),
                "item", definition.id, error ) ) {
            return false;
        }
        if( definition.book && !definition.book->martial_art.empty() &&
            !matype_id( definition.book->martial_art ).is_valid() ) {
            error = "Lua-first item '" + definition.id + "' teaches an unknown martial art '" +
                    definition.book->martial_art + "'";
            return false;
        }
        for( const std::string &spell : definition.learned_spells ) {
            if( !spell_id( spell ).is_valid() ) {
                error = "Lua-first item '" + definition.id + "' teaches an unknown spell '" + spell + "'";
                return false;
            }
        }
        const auto check_action_reference = [&definition, &error]( const auto & id, const char *kind ) {
            if( id.is_valid() ) {
                return true;
            }
            error = "Lua-first item '" + definition.id + "' references unknown " + kind +
                    " '" + id.str() + "'";
            return false;
        };
        if( definition.monster_deployment ) {
            const place_monster_iuse &actor = definition.monster_deployment->actor;
            if( !check_action_reference( actor.mtypeid, "deployment monster" ) ) {
                return false;
            }
            for( const skill_id &skill : actor.skills ) {
                if( !check_action_reference( skill, "deployment skill" ) ) {
                    return false;
                }
            }
        }
        if( definition.fire_starting ) {
            for( const auto &quality : definition.fire_starting->qualities_needed ) {
                if( !check_action_reference( quality.first, "firestarter quality" ) ) {
                    return false;
                }
            }
        }
        if( definition.trap_placement ) {
            const place_trap_actor &actor = definition.trap_placement->actor;
            if( !check_action_reference( actor.unburied_data.trap, "trap" ) ||
                ( !actor.bury_question.empty() &&
                  !check_action_reference( actor.buried_data.trap, "buried trap" ) ) ||
                ( !actor.outer_layer_trap.is_null() &&
                  !check_action_reference( actor.outer_layer_trap, "outer layer trap" ) ) ||
                ( !actor.needs_neighbor_terrain.is_null() &&
                  !check_action_reference( actor.needs_neighbor_terrain, "trap neighboring terrain" ) ) ) {
                return false;
            }
        }
    }
    return true;
}

bool items_content_transaction::impl::validate_finalized_recipes( std::string &error ) const
{
    for( const recipe_registration &entry : recipes ) {
        if( entry.shadowed_by_later_source ) {
            continue;
        }
        const auto &native_dict = entry.definition->uncraft ? recipe_dict.uncraft : recipe_dict.recipes;
        const recipe_id id( entry.definition->uncraft ? recipe_id( entry.definition->result ) :
                            recipe_id( entry.definition->id ) );
        if( !entry.definition->nested_category && native_dict.count( id ) == 0 ) {
            const itype_id result( entry.definition->result );
            const requirement_id inline_id = recipe_root_requirement_id( id, *entry.definition );
            const auto uses_blacklisted_requirement = []( const recipe_requirement_sets & req_sets ) {
                return std::any_of( req_sets.begin(), req_sets.end(), []( const auto & req ) {
                    return requirement_id( req.first )->is_blacklisted();
                } );
            };
            // The native finalizer discards recipes affected by item blacklists or migrations.
            if( ( !entry.definition->result.empty() &&
                  ( item_is_blacklisted( result ) || item_controller->has_template_migration( result ) ) ) ||
                ( inline_id.is_valid() && inline_id->is_blacklisted() ) ||
                uses_blacklisted_requirement( entry.definition->external_requirements ) ) {
                continue;
            }
            bool step_blacklisted = false;
            for( std::size_t i = 0; i < entry.definition->steps.size(); ++i ) {
                const requirement_id step_id( inline_id.str() + "_step_" + std::to_string( i ) );
                if( step_id->is_blacklisted() ||
                    uses_blacklisted_requirement( entry.definition->steps[i].requirements ) ) {
                    step_blacklisted = true;
                    break;
                }
            }
            if( step_blacklisted ) {
                continue;
            }
        }
        if( !check_finalized_entry( native_dict.count( id ) != 0, "recipe",
                                    entry.definition->id, error ) ) {
            return false;
        }
    }
    return true;
}

void items_content_transaction::impl::restore_requirements_undo(
    std::vector<std::pair<requirement_id, std::optional<requirement_data>>> &undo )
{
    for( auto it = undo.rbegin(); it != undo.rend(); ++it ) {
        requirement_data::pop_requirement_layer( it->first );
        requirement_data::registry().erase( it->first );
        if( it->second ) {
            requirement_data::registry()[it->first] = *it->second;
        }
    }
    undo.clear();
}

void items_content_transaction::impl::rollback_foundations_phase()
{
    using content_detail::restore_factory_undo;
    for( auto it = item_migration_undo.rbegin(); it != item_migration_undo.rend(); ++it ) {
        if( it->second ) {
            item_controller->migrations[it->first] = std::move( *it->second );
        } else {
            item_controller->migrations.erase( it->first );
        }
    }
    item_migration_undo.clear();
    restore_factory_undo( detail::damage_type_registry(), damage_type_undo );
    restore_factory_undo( detail::vitamin_registry(), vitamin_undo );
    for( auto it = skill_undo.rbegin(); it != skill_undo.rend(); ++it ) {
        const skill_id id = it->first;
        Skill::skills.erase( std::remove_if( Skill::skills.begin(), Skill::skills.end(),
        [&id]( const Skill & value ) {
            return value.ident() == id;
        } ), Skill::skills.end() );
        Skill::contextual_skills.erase( id );
        if( it->second ) {
            if( it->second->is_contextual_skill() ) {
                Skill::contextual_skills[id] = *it->second;
            } else {
                Skill::skills.push_back( *it->second );
            }
        }
    }
    skill_undo.clear();
    for( auto it = skill_display_undo.rbegin(); it != skill_display_undo.rend(); ++it ) {
        const skill_displayType_id id = it->first;
        SkillDisplayType::skillTypes.erase(
            std::remove_if( SkillDisplayType::skillTypes.begin(), SkillDisplayType::skillTypes.end(),
        [&id]( const SkillDisplayType & value ) {
            return value.ident() == id;
        } ),
        SkillDisplayType::skillTypes.end() );
        if( it->second ) {
            SkillDisplayType::skillTypes.push_back( *it->second );
        }
    }
    skill_display_undo.clear();
    restore_factory_undo( detail::tool_quality_registry(), tool_quality_undo );
    restore_factory_undo( detail::jmath_func_registry(), math_function_undo );
    restore_factory_undo( detail::json_flag_registry(), json_flag_undo );
}

void items_content_transaction::impl::rollback_recipes_phase()
{
    for( auto it = recipe_undo.rbegin(); it != recipe_undo.rend(); ++it ) {
        if( it->second ) {
            recipe_dict.recipes[it->first] = *it->second;
        } else {
            recipe_dict.recipes.erase( it->first );
        }
    }
    recipe_undo.clear();
    for( auto it = uncraft_undo.rbegin(); it != uncraft_undo.rend(); ++it ) {
        if( it->second ) {
            recipe_dict.uncraft[it->first] = *it->second;
        } else {
            recipe_dict.uncraft.erase( it->first );
        }
    }
    uncraft_undo.clear();
    restore_requirements_undo( recipe_requirement_undo );
}

void items_content_transaction::impl::rollback_definitions_phase()
{
    using content_detail::restore_factory_undo;
    for( auto it = item_abstract_undo.rbegin(); it != item_abstract_undo.rend(); ++it ) {
        auto &factory = item_controller->get_generic_factory();
        if( it->second ) {
            factory.restore_abstract( *it->second );
        } else {
            factory.erase_abstract( it->first );
        }
    }
    item_abstract_undo.clear();
    if( !item_undo.empty() ) {
        restore_factory_undo( item_controller->get_generic_factory(), item_undo );
        item_controller->m_runtimes_dirty = true;
        item_controller->templates_all_cache.clear();
        item_controller->armor_containers.clear();
    }
}

void items_content_transaction::impl::rollback_item_groups_phase()
{
    for( auto it = item_group_extension_undo.rbegin();
         it != item_group_extension_undo.rend(); ++it ) {
        const auto existing = item_controller->m_template_groups.find( it->first );
        if( existing != item_controller->m_template_groups.end() ) {
            existing->second->truncate_entries( it->second );
        }
    }
    item_group_extension_undo.clear();
    for( auto it = item_group_undo.rbegin(); it != item_group_undo.rend(); ++it ) {
        item_controller->m_template_groups.erase( it->first );
        if( it->second ) {
            item_controller->m_template_groups[it->first] = std::move( it->second );
        }
    }
    item_group_undo.clear();
}

void items_content_transaction::impl::rollback_catalogs_phase()
{
    using content_detail::restore_factory_undo;
    for( auto it = ammunition_type_undo.rbegin(); it != ammunition_type_undo.rend(); ++it ) {
        if( it->second ) {
            ammunition_type::registry()[it->first] = *it->second;
        } else {
            ammunition_type::registry().erase( it->first );
        }
    }
    ammunition_type_undo.clear();
    restore_factory_undo( detail::crafting_category_registry(), crafting_category_undo );
    for( auto it = item_category_undo.rbegin(); it != item_category_undo.rend(); ++it ) {
        const item_category_id &id = std::get<0>( *it );
        if( std::get<1>( *it ) ) {
            detail::item_category_registry().restore( *std::get<1>( *it ) );
        } else {
            detail::item_category_registry().erase( id );
        }
        item_category_spawn_rates::get_item_category_spawn_rates().set_spawn_rate(
            id, std::get<2>( *it ) );
    }
    item_category_undo.clear();
    restore_factory_undo( detail::weapon_category_registry(), weapon_category_undo );
    restore_factory_undo( detail::proficiency_registry(), proficiency_undo );
    restore_factory_undo( detail::proficiency_category_registry(), proficiency_category_undo );
}

bool items_content_transaction::validate_finalized( std::string &error ) const
{
    if( !pimpl_->applied ) {
        error = "items content transaction is not fully applied";
        return false;
    }
    if( pimpl_->finalization_validated ) {
        error = "items content finalization was already validated";
        return false;
    }
    if( !pimpl_->validate_finalized_catalogs( error ) ||
        !pimpl_->validate_finalized_items( error ) ||
        !pimpl_->validate_finalized_recipes( error ) ) {
        return false;
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}

void items_content_transaction::rollback_phase( const items_content_rollback_phase phase )
{
    using content_detail::restore_factory_undo;
    switch( phase ) {
        case items_content_rollback_phase::foundations:
            pimpl_->rollback_foundations_phase();
            break;
        case items_content_rollback_phase::materials:
            restore_factory_undo( detail::material_registry(), pimpl_->material_undo );
            break;
        case items_content_rollback_phase::recipes:
            pimpl_->rollback_recipes_phase();
            break;
        case items_content_rollback_phase::definitions:
            pimpl_->rollback_definitions_phase();
            break;
        case items_content_rollback_phase::requirements:
            items_content_transaction::impl::restore_requirements_undo( pimpl_->requirement_undo );
            break;
        case items_content_rollback_phase::recipe_groups:
            for( auto it = pimpl_->recipe_group_undo.rbegin(); it != pimpl_->recipe_group_undo.rend(); ++it ) {
                detail::recipe_group_erase( it->first );
                if( it->second ) {
                    detail::recipe_group_set( *it->second );
                }
            }
            pimpl_->recipe_group_undo.clear();
            break;
        case items_content_rollback_phase::item_groups:
            pimpl_->rollback_item_groups_phase();
            break;
        case items_content_rollback_phase::metadata:
            for( auto it = pimpl_->item_action_undo.rbegin(); it != pimpl_->item_action_undo.rend(); ++it ) {
                detail::item_action_registry_erase( it->first );
                if( it->second ) {
                    detail::item_action_registry_set( *it->second );
                }
            }
            pimpl_->item_action_undo.clear();
            restore_factory_undo( detail::butchery_requirements_registry(),
                                  pimpl_->butchery_requirements_undo );
            restore_factory_undo( detail::scent_type_registry(), pimpl_->scent_type_undo );
            break;
        case items_content_rollback_phase::ammunition_effects:
            restore_factory_undo( get_all_ammo_effects(), pimpl_->ammo_effect_undo );
            if( !pimpl_->ammo_effects.empty() ) {
                get_all_ammo_effects().finalize();
            }
            break;
        case items_content_rollback_phase::catalogs:
            pimpl_->rollback_catalogs_phase();
            break;
    }
    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    pimpl_->token->lifecycle = handle_lifecycle::discarded;
}

void items_content_transaction::rollback_all()
{
    while( pimpl_->applied_phase_count > 0 ) {
        rollback_phase( static_cast<items_content_rollback_phase>( pimpl_->applied_phase_count - 1 ) );
        --pimpl_->applied_phase_count;
    }
    pimpl_->next_apply_phase = items_content_apply_phase::foundations;
    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    pimpl_->token->lifecycle = handle_lifecycle::discarded;
}

void items_content_transaction::commit()
{
    if( !pimpl_->applied ) {
        return;
    }
    pimpl_->item_migration_undo.clear();
    pimpl_->tool_quality_undo.clear();
    pimpl_->skill_display_undo.clear();
    pimpl_->skill_undo.clear();
    pimpl_->vitamin_undo.clear();
    pimpl_->json_flag_undo.clear();
    pimpl_->math_function_undo.clear();
    pimpl_->damage_type_undo.clear();
    pimpl_->material_undo.clear();
    pimpl_->ammunition_type_undo.clear();
    pimpl_->item_category_undo.clear();
    pimpl_->crafting_category_undo.clear();
    pimpl_->proficiency_category_undo.clear();
    pimpl_->proficiency_undo.clear();
    pimpl_->weapon_category_undo.clear();
    pimpl_->requirement_undo.clear();
    pimpl_->recipe_group_undo.clear();
    pimpl_->scent_type_undo.clear();
    pimpl_->butchery_requirements_undo.clear();
    pimpl_->item_action_undo.clear();
    pimpl_->item_group_undo.clear();
    pimpl_->item_group_extension_undo.clear();
    pimpl_->ammo_effect_undo.clear();
    pimpl_->item_undo.clear();
    pimpl_->item_abstract_undo.clear();
    pimpl_->recipe_undo.clear();
    pimpl_->uncraft_undo.clear();
    pimpl_->recipe_requirement_undo.clear();
    pimpl_->token->lifecycle = handle_lifecycle::committed;
}

void items_content_transaction::seal()
{
    if( pimpl_->applied && pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::committed;
    }
}

void items_content_transaction::discard()
{
    rollback_all();
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_items.h"

namespace cata::lua_platform
{

bool items_content_transaction::validate_finalized( std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

void items_content_transaction::rollback_phase( items_content_rollback_phase ) {}
void items_content_transaction::rollback_all() {}
void items_content_transaction::commit() {}
void items_content_transaction::seal() {}
void items_content_transaction::discard() {}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
