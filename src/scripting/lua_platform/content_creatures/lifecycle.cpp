#include "scripting/lua_platform/content_creatures/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

bool creatures_content_transaction::validate_finalized( std::string &error ) const
{
    if( !pimpl_->applied ) {
        error = "creature content transaction for '" + pimpl_->owner + "' is not applied";
        return false;
    }
    if( pimpl_->finalization_validated ) {
        error = "creature content finalization for '" + pimpl_->owner +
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
    for( const auto &entry : pimpl_->behaviors ) {
        if( !require_valid( string_id<behavior::node_t>( entry.definition->id ).is_valid(),
                            "behavior", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->effect_types ) {
        if( !require_valid( detail::effect_type_registry_find( entry.definition->id ) != nullptr,
                            "effect type", entry.definition->id ) ) {
            return false;
        }
        for( const std::string &id : entry.definition->enchantments ) {
            if( !require_valid( enchantment_id( id ).is_valid(), "effect enchantment", id ) ) {
                return false;
            }
        }
    }
    for( const auto &entry : pimpl_->monster_attacks ) {
        if( !require_valid( detail::monster_attack_registry_find( entry.definition->id ) != nullptr,
                            "monster attack", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->weakpoint_sets ) {
        if( !require_valid( weakpoints_id( entry.definition->id ).is_valid(),
                            "weakpoint set", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->field_types ) {
        if( !require_valid( field_type_str_id( entry.definition->id ).is_valid(),
                            "field type", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->sub_body_parts ) {
        if( !require_valid( sub_bodypart_str_id( entry.definition->id ).is_valid(),
                            "sub body part", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->wound_types ) {
        if( !require_valid( wound_type_id( entry.definition->id ).is_valid(),
                            "wound", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->body_parts ) {
        if( !require_valid( bodypart_str_id( entry.definition->id ).is_valid(),
                            "body part", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->wound_fixes ) {
        if( !require_valid( wound_fix_id( entry.definition->id ).is_valid(),
                            "wound fix", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->anatomies ) {
        if( !require_valid( anatomy_id( entry.definition->id ).is_valid(),
                            "anatomy", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->body_graphs ) {
        if( !require_valid( bodygraph_id( entry.definition->id ).is_valid(),
                            "body graph", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->monsters ) {
        if( !require_valid( mtype_id( entry.definition->id ).is_valid(),
                            "monster", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->morale_types ) {
        if( !require_valid( morale_type( entry.definition->id ).is_valid(),
                            "morale type", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->disease_types ) {
        if( !require_valid( diseasetype_id( entry.definition->id ).is_valid(),
                            "disease type", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->monster_flags ) {
        if( !require_valid( mon_flag_str_id( entry.definition->id ).is_valid(),
                            "monster flag", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->species ) {
        if( !require_valid( species_id( entry.definition->id ).is_valid(),
                            "species", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->emissions ) {
        if( !require_valid( detail::emission_registry_find( entry.definition->id ) != nullptr,
                            "emission", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->monster_factions ) {
        if( !require_valid( mfaction_str_id( entry.definition->id ).is_valid(),
                            "monster faction", entry.definition->id ) ) {
            return false;
        }
    }
    for( const auto &entry : pimpl_->mutations ) {
        if( !require_valid( trait_id( entry.definition->id ).is_valid(),
                            "mutation", entry.definition->id ) ) {
            return false;
        }
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}

void creatures_content_transaction::prepare_rollback(
    const bool external_requirement_changes )
{
    if( external_requirement_changes ) {
        pimpl_->wound_fix_registry_dirty = true;
    }
}

void creatures_content_transaction::rollback_phase( const creatures_content_rollback_phase phase )
{
    using content_detail::restore_factory_undo;

    switch( phase ) {
        case creatures_content_rollback_phase::monster: {
            const bool had_monsters = !pimpl_->monster_undo.empty();
            restore_factory_undo( detail::monster_type_registry(), pimpl_->monster_undo );
            if( had_monsters ) {
                MonsterGenerator::generator().refresh_hallucination_monsters();
                MonsterGenerator::generator().refresh_behavior_goals();
            }
            break;
        }
        case creatures_content_rollback_phase::wound_fix:
            if( !pimpl_->wound_fix_undo.empty() ) {
                pimpl_->wound_fix_registry_dirty = true;
                pimpl_->wound_fix_links_dirty = true;
            }
            restore_factory_undo( detail::wound_fix_registry(), pimpl_->wound_fix_undo );
            break;
        case creatures_content_rollback_phase::disease_type:
            restore_factory_undo( detail::disease_type_registry(), pimpl_->disease_type_undo );
            break;
        case creatures_content_rollback_phase::morale_type:
            restore_factory_undo( detail::morale_type_registry(), pimpl_->morale_type_undo );
            break;
        case creatures_content_rollback_phase::weakpoint_set:
            restore_factory_undo( detail::weakpoint_set_registry(), pimpl_->weakpoint_set_undo );
            break;
        case creatures_content_rollback_phase::monster_attack:
            for( auto it = pimpl_->monster_attack_undo.rbegin();
                 it != pimpl_->monster_attack_undo.rend(); ++it ) {
                if( it->second ) {
                    detail::monster_attack_registry_set( *it->second );
                } else {
                    detail::monster_attack_registry_erase( it->first );
                }
            }
            pimpl_->monster_attack_undo.clear();
            break;
        case creatures_content_rollback_phase::field_type:
            restore_factory_undo( get_all_field_types(), pimpl_->field_type_undo );
            break;
        case creatures_content_rollback_phase::body_graph:
            restore_factory_undo( detail::bodygraph_registry(), pimpl_->body_graph_undo );
            break;
        case creatures_content_rollback_phase::anatomy:
            restore_factory_undo( detail::anatomy_registry(), pimpl_->anatomy_undo );
            break;
        case creatures_content_rollback_phase::body_part: {
            const bool had_body_parts = !pimpl_->body_part_undo.empty();
            if( had_body_parts ) {
                pimpl_->wound_fix_links_dirty = true;
            }
            restore_factory_undo( detail::body_part_registry(), pimpl_->body_part_undo );
            if( had_body_parts ) {
                detail::refresh_body_part_similarity_cache();
            }
            break;
        }
        case creatures_content_rollback_phase::wound_type:
            if( !pimpl_->wound_type_undo.empty() ) {
                pimpl_->wound_fix_links_dirty = true;
            }
            restore_factory_undo( detail::wound_type_registry(), pimpl_->wound_type_undo );
            break;
        case creatures_content_rollback_phase::sub_body_part: {
            const bool had_sub_body_parts = !pimpl_->sub_body_part_undo.empty();
            restore_factory_undo( detail::sub_body_part_registry(), pimpl_->sub_body_part_undo );
            if( had_sub_body_parts ) {
                detail::refresh_sub_body_part_similarity_cache();
            }
            break;
        }
        case creatures_content_rollback_phase::effect_type:
            for( auto it = pimpl_->effect_type_undo.rbegin();
                 it != pimpl_->effect_type_undo.rend(); ++it ) {
                if( it->second ) {
                    detail::effect_type_registry_set( *it->second );
                } else {
                    detail::effect_type_registry_erase( it->first );
                }
            }
            pimpl_->effect_type_undo.clear();
            break;
        case creatures_content_rollback_phase::behavior: {
            const bool had_behaviors = !pimpl_->behavior_undo.empty();
            restore_factory_undo( detail::behavior_registry(), pimpl_->behavior_undo );
            if( had_behaviors ) {
                behavior::finalize();
            }
            break;
        }
        case creatures_content_rollback_phase::mutation: {
            const bool had_mutations = !pimpl_->mutation_undo.empty();
            restore_factory_undo( detail::mutation_registry(), pimpl_->mutation_undo );
            if( had_mutations ) {
                detail::mutation_registry().finalize();
                detail::refresh_mutation_registry_cache();
            }
            break;
        }
        case creatures_content_rollback_phase::mutation_category:
            for( auto it = pimpl_->mutation_category_undo.rbegin();
                 it != pimpl_->mutation_category_undo.rend(); ++it ) {
                if( it->second ) {
                    detail::mutation_category_registry_set( *it->second );
                } else {
                    detail::mutation_category_registry_erase( it->first );
                }
            }
            pimpl_->mutation_category_undo.clear();
            break;
        case creatures_content_rollback_phase::connect_group:
            for( auto it = pimpl_->connect_group_undo.rbegin();
                 it != pimpl_->connect_group_undo.rend(); ++it ) {
                if( it->second ) {
                    detail::connect_group_registry_set( *it->second );
                } else {
                    detail::connect_group_registry_erase( it->first );
                }
            }
            pimpl_->connect_group_undo.clear();
            break;
        case creatures_content_rollback_phase::mutation_type:
            for( auto it = pimpl_->mutation_type_undo.rbegin();
                 it != pimpl_->mutation_type_undo.rend(); ++it ) {
                if( !it->second ) {
                    detail::mutation_type_registry_erase( it->first );
                }
            }
            pimpl_->mutation_type_undo.clear();
            break;
        case creatures_content_rollback_phase::monster_faction: {
            const bool had_factions = !pimpl_->monster_faction_undo.empty();
            restore_factory_undo( detail::monster_faction_registry(), pimpl_->monster_faction_undo );
            if( had_factions ) {
                monfactions::finalize();
            }
            break;
        }
        case creatures_content_rollback_phase::emission:
            for( auto it = pimpl_->emission_undo.rbegin();
                 it != pimpl_->emission_undo.rend(); ++it ) {
                if( it->second ) {
                    detail::emission_registry_set( *it->second );
                } else {
                    detail::emission_registry_erase( it->first );
                }
            }
            pimpl_->emission_undo.clear();
            break;
        case creatures_content_rollback_phase::species: {
            const bool had_species = !pimpl_->species_undo.empty();
            restore_factory_undo( detail::species_registry(), pimpl_->species_undo );
            if( had_species ) {
                detail::species_registry().finalize();
            }
            break;
        }
        case creatures_content_rollback_phase::monster_flag:
            restore_factory_undo( detail::monster_flag_registry(), pimpl_->monster_flag_undo );
            break;
        case creatures_content_rollback_phase::finalize:
            if( pimpl_->wound_fix_registry_dirty ) {
                detail::wound_fix_registry().finalize();
            }
            if( pimpl_->wound_fix_links_dirty ) {
                detail::refresh_wound_fix_links();
                detail::refresh_body_part_wound_cache();
            }
            pimpl_->wound_fix_registry_dirty = false;
            pimpl_->wound_fix_links_dirty = false;
            break;
    }

    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    if( pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::discarded;
    }
}

void creatures_content_transaction::rollback_all()
{
    rollback_phase( creatures_content_rollback_phase::monster );
    rollback_phase( creatures_content_rollback_phase::wound_fix );
    rollback_phase( creatures_content_rollback_phase::disease_type );
    rollback_phase( creatures_content_rollback_phase::morale_type );
    rollback_phase( creatures_content_rollback_phase::weakpoint_set );
    rollback_phase( creatures_content_rollback_phase::monster_attack );
    rollback_phase( creatures_content_rollback_phase::field_type );
    rollback_phase( creatures_content_rollback_phase::body_graph );
    rollback_phase( creatures_content_rollback_phase::anatomy );
    rollback_phase( creatures_content_rollback_phase::body_part );
    rollback_phase( creatures_content_rollback_phase::wound_type );
    rollback_phase( creatures_content_rollback_phase::sub_body_part );
    rollback_phase( creatures_content_rollback_phase::effect_type );
    rollback_phase( creatures_content_rollback_phase::behavior );
    rollback_phase( creatures_content_rollback_phase::mutation );
    rollback_phase( creatures_content_rollback_phase::mutation_category );
    rollback_phase( creatures_content_rollback_phase::connect_group );
    rollback_phase( creatures_content_rollback_phase::mutation_type );
    rollback_phase( creatures_content_rollback_phase::monster_faction );
    rollback_phase( creatures_content_rollback_phase::emission );
    rollback_phase( creatures_content_rollback_phase::species );
    rollback_phase( creatures_content_rollback_phase::monster_flag );
    rollback_phase( creatures_content_rollback_phase::finalize );
    pimpl_->next_apply_phase = creatures_content_apply_phase::foundations;
    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    if( pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::discarded;
    }
}

void creatures_content_transaction::commit()
{
    if( !pimpl_->applied ) {
        return;
    }
    pimpl_->behavior_undo.clear();
    pimpl_->effect_type_undo.clear();
    pimpl_->monster_attack_undo.clear();
    pimpl_->weakpoint_set_undo.clear();
    pimpl_->field_type_undo.clear();
    pimpl_->sub_body_part_undo.clear();
    pimpl_->wound_type_undo.clear();
    pimpl_->body_part_undo.clear();
    pimpl_->wound_fix_undo.clear();
    pimpl_->anatomy_undo.clear();
    pimpl_->body_graph_undo.clear();
    pimpl_->monster_undo.clear();
    pimpl_->morale_type_undo.clear();
    pimpl_->disease_type_undo.clear();
    pimpl_->monster_flag_undo.clear();
    pimpl_->species_undo.clear();
    pimpl_->emission_undo.clear();
    pimpl_->monster_faction_undo.clear();
    pimpl_->mutation_type_undo.clear();
    pimpl_->connect_group_undo.clear();
    pimpl_->mutation_category_undo.clear();
    pimpl_->mutation_undo.clear();
    pimpl_->token->lifecycle = handle_lifecycle::committed;
}

void creatures_content_transaction::seal()
{
    if( pimpl_->applied && pimpl_->token->lifecycle == handle_lifecycle::building ) {
        pimpl_->token->lifecycle = handle_lifecycle::committed;
    }
}

void creatures_content_transaction::discard()
{
    rollback_all();
    pimpl_->token->lifecycle = handle_lifecycle::discarded;
}


bool creatures_content_transaction::was_applied() const
{
    return pimpl_->applied;
}

std::set<std::string> creatures_content_transaction::staged_field_type_ids() const
{
    std::set<std::string> ids;
    for( const auto &entry : pimpl_->field_types ) {
        ids.insert( entry.definition->id );
    }
    return ids;
}

#define CATA_CREATURES_DEFINE_QUERY( name, member ) \
    bool creatures_content_transaction::name( const std::string_view id ) const { \
        return has_id( pimpl_->member, id ); \
    }
CATA_CREATURES_DEFINE_QUERY( defines_behavior, behaviors )
CATA_CREATURES_DEFINE_QUERY( defines_effect_type, effect_types )
CATA_CREATURES_DEFINE_QUERY( defines_monster_attack, monster_attacks )
CATA_CREATURES_DEFINE_QUERY( defines_weakpoint_set, weakpoint_sets )
CATA_CREATURES_DEFINE_QUERY( defines_field_type, field_types )
CATA_CREATURES_DEFINE_QUERY( defines_sub_body_part, sub_body_parts )
CATA_CREATURES_DEFINE_QUERY( defines_body_part, body_parts )
CATA_CREATURES_DEFINE_QUERY( defines_wound, wound_types )
CATA_CREATURES_DEFINE_QUERY( defines_wound_fix, wound_fixes )
CATA_CREATURES_DEFINE_QUERY( defines_anatomy, anatomies )
CATA_CREATURES_DEFINE_QUERY( defines_body_graph, body_graphs )
CATA_CREATURES_DEFINE_QUERY( defines_monster, monsters )
CATA_CREATURES_DEFINE_QUERY( defines_morale_type, morale_types )
CATA_CREATURES_DEFINE_QUERY( defines_disease_type, disease_types )
CATA_CREATURES_DEFINE_QUERY( defines_monster_flag, monster_flags )
CATA_CREATURES_DEFINE_QUERY( defines_species, species )
CATA_CREATURES_DEFINE_QUERY( defines_emission, emissions )
CATA_CREATURES_DEFINE_QUERY( defines_monster_faction, monster_factions )
CATA_CREATURES_DEFINE_QUERY( defines_mutation_type, mutation_types )
CATA_CREATURES_DEFINE_QUERY( defines_connect_group, connect_groups )
CATA_CREATURES_DEFINE_QUERY( defines_mutation_category, mutation_categories )
CATA_CREATURES_DEFINE_QUERY( defines_mutation, mutations )
#undef CATA_CREATURES_DEFINE_QUERY

bool creatures_content_transaction::find_behavior_handler( const std::string_view behavior_id,
        const std::string_view phase, std::string &handler_id ) const
{
    for( auto it = pimpl_->behaviors.rbegin(); it != pimpl_->behaviors.rend(); ++it ) {
        if( it->definition->id != behavior_id ) {
            continue;
        }
        if( phase == "score" && it->definition->score && !it->definition->score->native ) {
            handler_id = it->definition->score->policy;
            return true;
        }
        if( phase == "condition" ) {
            for( behavior_condition_definition_data const &condition :
                 it->definition->conditions ) {
                if( !condition.native ) {
                    handler_id = condition.policy;
                    return true;
                }
            }
        }
        handler_id.clear();
        return true;
    }
    handler_id.clear();
    return false;
}

bool creatures_content_transaction::find_monster_attack_handler(
    const std::string_view monster_id, const std::string_view attack_id,
    std::string &handler_id ) const
{
    for( auto it = pimpl_->monsters.rbegin(); it != pimpl_->monsters.rend(); ++it ) {
        if( it->definition->id != monster_id ) {
            continue;
        }
        const auto found = it->definition->attack_handlers.find( std::string( attack_id ) );
        if( found == it->definition->attack_handlers.end() ) {
            handler_id.clear();
            return false;
        }
        handler_id = found->second;
        return true;
    }
    handler_id.clear();
    return false;
}

bool creatures_content_transaction::find_monster_death_handler(
    const std::string_view monster_id, std::string &handler_id ) const
{
    for( auto it = pimpl_->monsters.rbegin(); it != pimpl_->monsters.rend(); ++it ) {
        if( it->definition->id == monster_id ) {
            handler_id = it->definition->death_handler;
            return true;
        }
    }
    handler_id.clear();
    return false;
}

bool creatures_content_transaction::find_emission_handler(
    const std::string_view emission_id, std::string &handler_id ) const
{
    for( auto it = pimpl_->emissions.rbegin(); it != pimpl_->emissions.rend(); ++it ) {
        if( it->definition->id == emission_id ) {
            handler_id = it->definition->profile_handler;
            return true;
        }
    }
    handler_id.clear();
    return false;
}

bool creatures_content_transaction::find_weakpoint_handler(
    const std::string_view weakpoint_set_id, const std::string_view weakpoint_id,
    const std::size_t effect_index, std::string &handler_id ) const
{
    for( auto it = pimpl_->weakpoint_sets.rbegin(); it != pimpl_->weakpoint_sets.rend(); ++it ) {
        if( it->definition->id != weakpoint_set_id ) {
            continue;
        }
        const auto point = std::find_if( it->definition->weakpoints.begin(),
                                         it->definition->weakpoints.end(),
        [weakpoint_id]( const weakpoint_definition_data & value ) {
            return value.id == weakpoint_id;
        } );
        if( point == it->definition->weakpoints.end() || effect_index >= point->effects.size() ) {
            handler_id.clear();
            return false;
        }
        handler_id = point->effects[effect_index].handler;
        return true;
    }
    handler_id.clear();
    return false;
}


} // namespace cata::lua_platform

#else

#include "lua_platform_content_creatures.h"

namespace cata::lua_platform
{

bool creatures_content_transaction::validate_finalized( std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

void creatures_content_transaction::rollback_phase( creatures_content_rollback_phase ) {}
void creatures_content_transaction::prepare_rollback( bool ) {}
void creatures_content_transaction::rollback_all() {}
void creatures_content_transaction::commit() {}
void creatures_content_transaction::seal() {}
void creatures_content_transaction::discard() {}
bool creatures_content_transaction::was_applied() const
{
    return false;
}
std::set<std::string> creatures_content_transaction::staged_field_type_ids() const
{
    return {};
}

#define CATA_CREATURES_FALSE_QUERY( name ) \
    bool creatures_content_transaction::name( std::string_view ) const { return false; }
CATA_CREATURES_FALSE_QUERY( defines_behavior )
CATA_CREATURES_FALSE_QUERY( defines_effect_type )
CATA_CREATURES_FALSE_QUERY( defines_monster_attack )
CATA_CREATURES_FALSE_QUERY( defines_weakpoint_set )
CATA_CREATURES_FALSE_QUERY( defines_field_type )
CATA_CREATURES_FALSE_QUERY( defines_sub_body_part )
CATA_CREATURES_FALSE_QUERY( defines_body_part )
CATA_CREATURES_FALSE_QUERY( defines_wound )
CATA_CREATURES_FALSE_QUERY( defines_wound_fix )
CATA_CREATURES_FALSE_QUERY( defines_anatomy )
CATA_CREATURES_FALSE_QUERY( defines_body_graph )
CATA_CREATURES_FALSE_QUERY( defines_monster )
CATA_CREATURES_FALSE_QUERY( defines_morale_type )
CATA_CREATURES_FALSE_QUERY( defines_disease_type )
CATA_CREATURES_FALSE_QUERY( defines_monster_flag )
CATA_CREATURES_FALSE_QUERY( defines_species )
CATA_CREATURES_FALSE_QUERY( defines_emission )
CATA_CREATURES_FALSE_QUERY( defines_monster_faction )
CATA_CREATURES_FALSE_QUERY( defines_mutation_type )
CATA_CREATURES_FALSE_QUERY( defines_connect_group )
CATA_CREATURES_FALSE_QUERY( defines_mutation_category )
CATA_CREATURES_FALSE_QUERY( defines_mutation )
#undef CATA_CREATURES_FALSE_QUERY

bool creatures_content_transaction::find_behavior_handler( std::string_view,
        std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool creatures_content_transaction::find_monster_attack_handler( std::string_view,
        std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool creatures_content_transaction::find_monster_death_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool creatures_content_transaction::find_emission_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool creatures_content_transaction::find_weakpoint_handler( std::string_view,
        std::string_view, std::size_t, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
