#include "scripting/lua_platform/content_character/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

bool character_content_transaction::validate_finalized( std::string &error ) const
{
    if( !pimpl_->applied ) {
        error = "character content transaction for '" + pimpl_->owner + "' is not applied";
        return false;
    }
    if( pimpl_->finalization_validated ) {
        error = "character content finalization for '" + pimpl_->owner +
                "' was already validated";
        return false;
    }
    const auto require_valid = [&error]( const bool valid, const std::string & kind,
    const std::string & id ) {
        if( !valid ) {
            error = "Lua-first " + kind + " '" + id +
                    "' did not survive global finalization";
            return false;
        }
        return true;
    };
    for( const profession_registration &entry : pimpl_->professions ) {
        if( !require_valid( profession_id( entry.definition->id ).is_valid(),
                            "profession", entry.definition->id ) ) {
            return false;
        }
        // Staged mutations (including replacements of existing ids) are installed
        // after professions. Resolve their variants against the final definitions.
        for( const profession_trait_definition_data &value : entry.definition->traits ) {
            const trait_id trait( value.trait );
            if( !trait.is_valid() ||
                ( !value.variant.empty() && trait->variant( value.variant ) == nullptr ) ) {
                error = "profession '" + entry.definition->id +
                        "' has an unknown or invalid finalized trait '" + value.trait + "'";
                return false;
            }
        }
        for( const std::string &value : entry.definition->forbidden_traits ) {
            if( !trait_id( value ).is_valid() ) {
                error = "profession '" + entry.definition->id +
                        "' has an unknown finalized forbidden trait '" + value + "'";
                return false;
            }
        }
    }
    for( const profession_group_registration &entry : pimpl_->profession_groups ) {
        if( !require_valid( profession_group_id( entry.definition->id ).is_valid(),
                            "profession group", entry.definition->id ) ) {
            return false;
        }
    }
    for( const widget_registration &entry : pimpl_->widgets ) {
        if( !require_valid( widget_id( entry.definition->id ).is_valid(),
                            "widget", entry.definition->id ) ) {
            return false;
        }
    }
    for( const enchantment_registration &entry : pimpl_->enchantments ) {
        if( !require_valid( enchantment_id( entry.definition->id ).is_valid(),
                            "enchantment", entry.definition->id ) ) {
            return false;
        }
    }
    for( const bionic_registration &entry : pimpl_->bionics ) {
        if( !require_valid( bionic_id( entry.definition->id ).is_valid(),
                            "bionic", entry.definition->id ) ) {
            return false;
        }
    }
    for( const spell_registration &entry : pimpl_->spells ) {
        if( !require_valid( spell_id( entry.definition->id ).is_valid(),
                            "spell", entry.definition->id ) ) {
            return false;
        }
    }
    for( const mission_definition_registration &entry : pimpl_->mission_definitions ) {
        if( !require_valid( mission_type_id( entry.definition->id ).is_valid(),
                            "mission definition", entry.definition->id ) ) {
            return false;
        }
    }
    for( const profession_item_substitution_registration &entry :
         pimpl_->profession_item_substitutions ) {
        if( !require_valid( detail::profession_item_substitution_registry_contains(
                                entry.definition->id ),
                            "profession item substitution", entry.definition->id ) ) {
            return false;
        }
    }
    for( const profession_item_bonus_registration &entry : pimpl_->profession_item_bonuses ) {
        if( !require_valid( detail::profession_item_bonus_registry_contains(
                                entry.definition->id ),
                            "profession item bonus", entry.definition->id ) ) {
            return false;
        }
    }
    for( const technique_registration &entry : pimpl_->techniques ) {
        if( !require_valid( matec_id( entry.definition->id ).is_valid(),
                            "technique", entry.definition->id ) ) {
            return false;
        }
    }
    for( const martial_art_registration &entry : pimpl_->martial_arts ) {
        if( !require_valid( matype_id( entry.definition->id ).is_valid(),
                            "martial art", entry.definition->id ) ) {
            return false;
        }
    }
    for( const magic_type_registration &entry : pimpl_->magic_types ) {
        if( !require_valid( magic_type_id( entry.definition->id ).is_valid(),
                            "magic type", entry.definition->id ) ) {
            return false;
        }
    }
    for( const movement_mode_registration &entry : pimpl_->movement_modes ) {
        if( !require_valid( move_mode_id( entry.definition->id ).is_valid(),
                            "movement mode", entry.definition->id ) ) {
            return false;
        }
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}

void character_content_transaction::rollback_phase(
    const character_content_rollback_phase phase )
{
    using content_detail::restore_factory_undo;

    switch( phase ) {
        case character_content_rollback_phase::movement_mode: {
            const bool had_movement_modes = !pimpl_->movement_mode_undo.empty();
            restore_factory_undo( detail::movement_mode_registry(), pimpl_->movement_mode_undo );
            if( had_movement_modes ) {
                detail::refresh_movement_mode_registry();
            }
        }
        break;
        case character_content_rollback_phase::magic_type: {
            const bool had_magic_types = !pimpl_->magic_type_undo.empty();
            restore_factory_undo( detail::magic_type_registry(), pimpl_->magic_type_undo );
            if( had_magic_types ) {
                detail::magic_type_registry().finalize();
            }
        }
        break;
        case character_content_rollback_phase::martial_art:
            for( auto it = pimpl_->martial_art_undo.rbegin();
                 it != pimpl_->martial_art_undo.rend(); ++it ) {
                if( it->second ) {
                    detail::martialart_registry().restore( *it->second );
                } else {
                    detail::martialart_registry().erase( it->first );
                }
            }
            if( !pimpl_->martial_art_undo.empty() ) {
                detail::martialart_registry().finalize();
            }
            pimpl_->martial_art_undo.clear();
            break;
        case character_content_rollback_phase::technique:
            for( auto it = pimpl_->technique_undo.rbegin();
                 it != pimpl_->technique_undo.rend(); ++it ) {
                if( it->second ) {
                    detail::ma_technique_registry().restore( *it->second );
                } else {
                    detail::ma_technique_registry().erase( it->first );
                }
            }
            if( !pimpl_->technique_undo.empty() ) {
                detail::ma_technique_registry().finalize();
            }
            pimpl_->technique_undo.clear();
            break;
        case character_content_rollback_phase::profession_item:
            if( pimpl_->profession_item_substitution_undo ) {
                detail::profession_item_substitution_registry_restore(
                    *pimpl_->profession_item_substitution_undo );
            }
            pimpl_->profession_item_substitution_undo.reset();
            break;
        case character_content_rollback_phase::mission_definition: {
            const bool had_missions = !pimpl_->mission_definition_undo.empty();
            restore_factory_undo( detail::mission_type_registry(), pimpl_->mission_definition_undo );
            if( had_missions ) {
                detail::mission_type_registry().finalize();
            }
        }
        break;
        case character_content_rollback_phase::spell: {
            const bool had_spells = !pimpl_->spell_undo.empty();
            restore_factory_undo( detail::spell_registry(), pimpl_->spell_undo );
            if( had_spells ) {
                detail::spell_registry().finalize();
            }
        }
        break;
        case character_content_rollback_phase::bionic: {
            const bool had_bionics = !pimpl_->bionic_undo.empty();
            restore_factory_undo( detail::bionic_registry(), pimpl_->bionic_undo );
            if( had_bionics ) {
                detail::bionic_registry().finalize();
                detail::refresh_bionic_registry_cache();
            }
        }
        break;
        case character_content_rollback_phase::enchantment: {
            const bool had_enchantments = !pimpl_->enchantment_undo.empty();
            restore_factory_undo( detail::enchantment_registry(), pimpl_->enchantment_undo );
            if( had_enchantments ) {
                detail::enchantment_registry().finalize();
            }
        }
        break;
        case character_content_rollback_phase::widget: {
            const bool had_widgets = !pimpl_->widget_undo.empty();
            restore_factory_undo( detail::widget_registry(), pimpl_->widget_undo );
            if( had_widgets ) {
                detail::widget_registry().finalize();
            }
        }
        break;
        case character_content_rollback_phase::profession_group: {
            const bool had_profession_groups = !pimpl_->profession_group_undo.empty();
            restore_factory_undo( detail::profession_group_registry(), pimpl_->profession_group_undo );
            if( had_profession_groups ) {
                detail::profession_group_registry().finalize();
            }
        }
        break;
        case character_content_rollback_phase::profession: {
            const bool had_professions = !pimpl_->profession_undo.empty();
            restore_factory_undo( detail::profession_registry(), pimpl_->profession_undo );
            if( had_professions ) {
                detail::profession_registry().finalize();
            }
        }
        break;
    }
    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    if( pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::discarded;
    }
}

void character_content_transaction::rollback_all()
{
    rollback_phase( character_content_rollback_phase::movement_mode );
    rollback_phase( character_content_rollback_phase::magic_type );
    rollback_phase( character_content_rollback_phase::technique );
    rollback_phase( character_content_rollback_phase::martial_art );
    rollback_phase( character_content_rollback_phase::mission_definition );
    rollback_phase( character_content_rollback_phase::spell );
    rollback_phase( character_content_rollback_phase::bionic );
    rollback_phase( character_content_rollback_phase::enchantment );
    rollback_phase( character_content_rollback_phase::widget );
    rollback_phase( character_content_rollback_phase::profession_group );
    rollback_phase( character_content_rollback_phase::profession );
    rollback_phase( character_content_rollback_phase::profession_item );
    pimpl_->applied_phase_count = 0;
    pimpl_->next_apply_phase = character_content_apply_phase::profession;
    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    if( pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::discarded;
    }
}

void character_content_transaction::commit()
{
    if( !pimpl_->applied ) {
        return;
    }
    pimpl_->profession_undo.clear();
    pimpl_->profession_group_undo.clear();
    pimpl_->widget_undo.clear();
    pimpl_->enchantment_undo.clear();
    pimpl_->bionic_undo.clear();
    pimpl_->spell_undo.clear();
    pimpl_->mission_definition_undo.clear();
    pimpl_->profession_item_substitution_undo.reset();
    pimpl_->technique_undo.clear();
    pimpl_->martial_art_undo.clear();
    pimpl_->magic_type_undo.clear();
    pimpl_->movement_mode_undo.clear();
    pimpl_->token->lifecycle = handle_lifecycle::committed;
}

void character_content_transaction::seal()
{
    if( pimpl_->applied && pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::committed;
    }
}

void character_content_transaction::discard()
{
    rollback_all();
    pimpl_->token->lifecycle = handle_lifecycle::discarded;
}


bool character_content_transaction::was_applied() const
{
    return pimpl_->applied;
}

#define CATA_CHARACTER_DEFINES( name, member ) \
    bool character_content_transaction::name( const std::string_view id ) const { \
        return registration_id_exists( pimpl_->member, id ); \
    }
CATA_CHARACTER_DEFINES( defines_profession, professions )
bool character_content_transaction::defines_hobby( const std::string_view id ) const
{
    return std::any_of( pimpl_->professions.begin(), pimpl_->professions.end(),
    [id]( const profession_registration & entry ) {
        return entry.definition->id == id && entry.definition->subtype == "hobby";
    } );
}
CATA_CHARACTER_DEFINES( defines_profession_group, profession_groups )
CATA_CHARACTER_DEFINES( defines_widget, widgets )
CATA_CHARACTER_DEFINES( defines_enchantment, enchantments )
CATA_CHARACTER_DEFINES( defines_bionic, bionics )
CATA_CHARACTER_DEFINES( defines_spell, spells )
CATA_CHARACTER_DEFINES( defines_mission_definition, mission_definitions )
CATA_CHARACTER_DEFINES( defines_profession_item_substitution, profession_item_substitutions )
CATA_CHARACTER_DEFINES( defines_profession_item_bonus, profession_item_bonuses )
CATA_CHARACTER_DEFINES( defines_technique, techniques )
CATA_CHARACTER_DEFINES( defines_martial_art, martial_arts )
CATA_CHARACTER_DEFINES( defines_magic_type, magic_types )
CATA_CHARACTER_DEFINES( defines_movement_mode, movement_modes )
#undef CATA_CHARACTER_DEFINES

bool character_content_transaction::find_magic_type_handler(
    const std::string_view magic_type_id, const std::string_view phase,
    std::string &handler_id ) const
{
    const auto found = std::find_if( pimpl_->magic_types.rbegin(),
                                     pimpl_->magic_types.rend(),
    [magic_type_id]( const magic_type_registration & entry ) {
        return entry.definition->id == magic_type_id;
    } );
    if( found == pimpl_->magic_types.rend() ) {
        return false;
    }
    const magic_type_definition_data &definition = *found->definition;
    if( phase == "level_for_experience" ) {
        handler_id = definition.level_for_experience_handler;
    } else if( phase == "experience_for_level" ) {
        handler_id = definition.experience_for_level_handler;
    } else if( phase == "casting_experience" ) {
        handler_id = definition.casting_experience_handler;
    } else if( phase == "failure_chance" ) {
        handler_id = definition.failure_chance_handler;
    } else if( phase == "failure_cost" ) {
        handler_id = definition.failure_cost_handler;
    } else if( phase == "failure_experience" ) {
        handler_id = definition.failure_experience_handler;
    } else {
        handler_id.clear();
    }
    return true;
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_content_character.h"

namespace cata::lua_platform
{

bool character_content_transaction::validate_finalized( std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

void character_content_transaction::rollback_phase( character_content_rollback_phase ) {}
void character_content_transaction::rollback_all() {}
void character_content_transaction::commit() {}
void character_content_transaction::seal() {}
void character_content_transaction::discard() {}
bool character_content_transaction::was_applied() const
{
    return false;
}

#define CATA_CHARACTER_FALSE_QUERY( name ) \
    bool character_content_transaction::name( std::string_view ) const { return false; }
CATA_CHARACTER_FALSE_QUERY( defines_profession )
CATA_CHARACTER_FALSE_QUERY( defines_hobby )
CATA_CHARACTER_FALSE_QUERY( defines_profession_group )
CATA_CHARACTER_FALSE_QUERY( defines_widget )
CATA_CHARACTER_FALSE_QUERY( defines_enchantment )
CATA_CHARACTER_FALSE_QUERY( defines_bionic )
CATA_CHARACTER_FALSE_QUERY( defines_spell )
CATA_CHARACTER_FALSE_QUERY( defines_mission_definition )
CATA_CHARACTER_FALSE_QUERY( defines_profession_item_substitution )
CATA_CHARACTER_FALSE_QUERY( defines_profession_item_bonus )
CATA_CHARACTER_FALSE_QUERY( defines_technique )
CATA_CHARACTER_FALSE_QUERY( defines_martial_art )
CATA_CHARACTER_FALSE_QUERY( defines_magic_type )
CATA_CHARACTER_FALSE_QUERY( defines_movement_mode )
#undef CATA_CHARACTER_FALSE_QUERY

bool character_content_transaction::find_magic_type_handler(
    std::string_view, std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
