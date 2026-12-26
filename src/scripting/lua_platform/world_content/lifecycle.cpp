#include "scripting/lua_platform/world_content/impl.h"
#include "domains/worldgen/omdata_specials.h"
#include "domains/worldgen/overmap_connection.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

namespace cata::lua_platform
{

bool world_content_transaction::register_definition( const sol::object &value,
        const int raw_operation )
{
    if( raw_operation < 0 || ( raw_operation > 2 && raw_operation != 4 ) ) {
        throw std::runtime_error( "invalid Platform content operation" );
    }
    const operation op = raw_operation == 4 ? operation::upsert :
                         static_cast<operation>( raw_operation );
    const auto register_value = [this, op]( auto handle, auto & entries, const char *kind ) {
        if( handle.owner != pimpl_->handle_token ) {
            throw std::runtime_error( std::string( "cannot register a " ) + kind +
                                      " definition owned by another Mod" );
        }
        if( handle.owner->state != lifecycle::building || handle.definition->registered ) {
            throw std::runtime_error( std::string( kind ) + " definition is not building" );
        }
        handle.definition->registered = true;
        if( op == operation::edit ) {
            const auto target = std::find_if( entries.rbegin(), entries.rend(),
            [&handle]( const auto & entry ) {
                return entry.definition->id == handle.definition->id;
            } );
            if( target == entries.rend() ) {
                handle.definition->registered = false;
                throw std::runtime_error( std::string( "edit requires a " ) + kind +
                                          " staged earlier by this Mod" );
            }
            target->definition = handle.definition;
            return;
        }
        entries.push_back( { op, handle.definition } );
    };

    if( value.is<definition_handle<faction_data>>() ) {
        register_value( value.as<definition_handle<faction_data>>(), pimpl_->factions, "faction" );
        return true;
    }
    if( value.is<definition_handle<npc_class_data>>() ) {
        register_value( value.as<definition_handle<npc_class_data>>(), pimpl_->npc_classes, "NPC class" );
        return true;
    }
    if( value.is<definition_handle<npc_data>>() ) {
        register_value( value.as<definition_handle<npc_data>>(), pimpl_->npcs, "NPC" );
        return true;
    }
    if( value.is<definition_handle<overmap_terrain_data>>() ) {
        register_value( value.as<definition_handle<overmap_terrain_data>>(), pimpl_->overmap_terrains,
                        "overmap terrain" );
        return true;
    }
    if( value.is<definition_handle<overmap_special_data>>() ) {
        register_value( value.as<definition_handle<overmap_special_data>>(), pimpl_->overmap_specials,
                        "overmap special" );
        return true;
    }
    if( value.is<definition_handle<vehicle_part_data>>() ) {
        register_value( value.as<definition_handle<vehicle_part_data>>(), pimpl_->vehicle_parts,
                        "vehicle part" );
        return true;
    }
    if( value.is<definition_handle<vehicle_data>>() ) {
        register_value( value.as<definition_handle<vehicle_data>>(), pimpl_->vehicles, "vehicle" );
        return true;
    }
    return false;
}

bool world_content_transaction::defines_overmap_terrain_type( const std::string &id ) const
{
    return std::any_of( pimpl_->overmap_terrains.begin(), pimpl_->overmap_terrains.end(),
    [&id]( const registration<overmap_terrain_data> &entry ) {
        return entry.definition->id == id;
    } );
}

bool world_content_transaction::defines_overmap_terrain_exact( const std::string &id ) const
{
    if( defines_overmap_terrain_type( id ) ) {
        return true;
    }
    for( const std::string_view suffix : {
             "_north", "_east", "_south", "_west"
         } ) {
        if( id.size() > suffix.size() &&
            id.compare( id.size() - suffix.size(), suffix.size(), suffix ) == 0 &&
            defines_overmap_terrain_type( id.substr( 0, id.size() - suffix.size() ) ) ) {
            return true;
        }
    }
    return false;
}

bool world_content_transaction::defines_overmap_special( const std::string &id ) const
{
    return std::any_of( pimpl_->overmap_specials.begin(), pimpl_->overmap_specials.end(),
    [&id]( const registration<overmap_special_data> &entry ) {
        return entry.definition->id == id;
    } );
}

bool world_content_transaction::defines_vehicle( const std::string &id ) const
{
    return std::any_of( pimpl_->vehicles.begin(), pimpl_->vehicles.end(),
    [&id]( const registration<vehicle_data> &entry ) {
        return entry.definition->id == id;
    } );
}

bool world_content_transaction::defines_npc_class( const std::string &id ) const
{
    return std::any_of( pimpl_->npc_classes.begin(), pimpl_->npc_classes.end(),
    [&id]( const registration<npc_class_data> &entry ) {
        return entry.definition->id == id;
    } );
}

bool world_content_transaction::find_overmap_terrain_handler(
    const std::string &id, const std::string &phase, std::string &handler_id ) const
{
    const auto found = std::find_if(
                           pimpl_->overmap_terrains.rbegin(), pimpl_->overmap_terrains.rend(),
    [&id]( const registration<overmap_terrain_data> &entry ) {
        return entry.definition->id == id;
    } );
    if( found == pimpl_->overmap_terrains.rend() ) {
        return false;
    }
    handler_id = phase == "entry" ? found->definition->entry_handler :
                 phase == "exit" ? found->definition->exit_handler : std::string();
    return true;
}

bool world_content_transaction::find_overmap_special_handler(
    const std::string &id, const std::string &phase, std::string &handler_id ) const
{
    const auto found = std::find_if(
                           pimpl_->overmap_specials.rbegin(), pimpl_->overmap_specials.rend(),
    [&id]( const registration<overmap_special_data> &entry ) {
        return entry.definition->id == id;
    } );
    if( found == pimpl_->overmap_specials.rend() ) {
        return false;
    }
    handler_id = phase == "condition" ? found->definition->condition_handler :
                 phase == "placement" ? found->definition->placement_handler : std::string();
    return true;
}

bool world_content_transaction::has_overmap_special_handlers() const
{
    return std::any_of( pimpl_->overmap_specials.begin(), pimpl_->overmap_specials.end(),
    []( const registration<overmap_special_data> &entry ) {
        return entry.definition &&
               ( !entry.definition->condition_handler.empty() ||
                 !entry.definition->placement_handler.empty() );
    } );
}

bool world_content_transaction::find_vehicle_part_handler(
    const std::string &id, const std::string &phase, std::string &handler_id ) const
{
    const auto found = std::find_if(
                           pimpl_->vehicle_parts.rbegin(), pimpl_->vehicle_parts.rend(),
    [&id]( const registration<vehicle_part_data> &entry ) {
        return entry.definition->id == id;
    } );
    if( found == pimpl_->vehicle_parts.rend() ) {
        return false;
    }
    handler_id = phase == "activation" ? found->definition->activation_handler : std::string();
    return true;
}

bool world_content_transaction::validate_finalized( std::string &error ) const
{
    if( !pimpl_->applied ) {
        error = "world content transaction is not applied";
        return false;
    }
    if( pimpl_->finalization_validated ) {
        error = "world content finalization was already validated";
        return false;
    }
    const auto validate = [&error]( const auto & entries, auto make_id, const char *kind ) {
        for( const auto &entry : entries ) {
            if( !make_id( entry.definition->id ).is_valid() ) {
                error = std::string( "Lua-first " ) + kind + " '" + entry.definition->id +
                        "' did not survive global finalization";
                return false;
            }
        }
        return true;
    };
    const std::vector<faction_template> &factions = detail::faction_template_registry();
    for( const registration<faction_data> &entry : pimpl_->factions ) {
        if( std::none_of( factions.begin(), factions.end(), [&entry]( const faction_template & value ) {
        return value.id == faction_id( entry.definition->id );
        } ) ) {
            error = "Lua-first faction '" + entry.definition->id +
                    "' did not survive global finalization";
            return false;
        }
    }
    if( !validate( pimpl_->npc_classes, []( const std::string & id ) {
    return npc_class_id( id );
    }, "NPC class" ) ||
    !validate( pimpl_->npcs, []( const std::string & id ) {
        return npc_template_id( id );
    }, "NPC" ) ||
    !validate( pimpl_->overmap_terrains, []( const std::string & id ) {
        return oter_type_str_id( id );
    }, "overmap terrain" ) ||
    !validate( pimpl_->overmap_specials, []( const std::string & id ) {
        return overmap_special_id( id );
    }, "overmap special" ) ||
    !validate( pimpl_->vehicle_parts, []( const std::string & id ) {
        return vpart_id( id );
    }, "vehicle part" ) ||
    !validate( pimpl_->vehicles, []( const std::string & id ) {
        return vproto_id( id );
    }, "vehicle" ) ) {
        return false;
    }
    for( const registration<vehicle_data> &entry : pimpl_->vehicles ) {
        const vehicle_prototype &prototype = vproto_id( entry.definition->id ).obj();
        // Check the resolved prototype, including inherited and extended placements.
        // Unknown native parts are skipped by blueprint construction, so the vehicle
        // id surviving finalization alone does not prove that its parts are valid.
        for( const vehicle_prototype::part_def &part : prototype.parts ) {
            if( !part.part.is_valid() ) {
                error = "Lua-first Mod '" + pimpl_->owner + "': vehicle '" +
                        entry.definition->id + "' references unknown part '" + part.part.str() +
                        "' at (" + std::to_string( part.pos.x() ) + ", " +
                        std::to_string( part.pos.y() ) + ") after global finalization";
                return false;
            }
        }
    }
    pimpl_->finalization_validated = true;
    error.clear();
    return true;
}

void world_content_transaction::rollback_overmap_definitions()
{
    world_content_transaction::impl &state = *pimpl_;
    const bool rebuilt_specials = !state.overmap_special_undo.empty();
    for( auto it = state.overmap_special_undo.rbegin();
         it != state.overmap_special_undo.rend(); ++it ) {
        if( it->second ) {
            detail::overmap_special_registry().restore( *it->second );
        } else {
            detail::overmap_special_registry().erase( it->first );
        }
    }
    state.overmap_special_undo.clear();
    const bool rebuilt_om_terrains = !state.overmap_terrain_undo.empty();
    for( auto it = state.overmap_terrain_undo.rbegin();
         it != state.overmap_terrain_undo.rend(); ++it ) {
        std::vector<oter_id> generated = it->generated;
        if( generated.empty() && it->id.is_valid() ) {
            generated = it->id.obj().directional_peers;
        }
        for( const oter_id &terrain : generated ) {
            detail::overmap_terrain_registry().erase( terrain.id() );
        }
        detail::overmap_terrain_type_registry().erase( it->id );
        if( it->previous ) {
            detail::overmap_terrain_type_registry().restore( *it->previous ).finalize();
        }
    }
    state.overmap_terrain_undo.clear();
    if( DynamicDataLoader::get_instance().is_data_finalized() ) {
        if( rebuilt_om_terrains ) {
            overmap_connections::finalize();
        }
        if( rebuilt_om_terrains || rebuilt_specials ) {
            overmap_specials::finalize_placement_caches();
        }
    }
}

void world_content_transaction::rollback()
{
    const bool rebuild_vehicles = !pimpl_->vehicle_undo.empty() ||
                                  !pimpl_->vehicle_part_undo.empty();
    for( auto it = pimpl_->vehicle_undo.rbegin(); it != pimpl_->vehicle_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_prototype_registry().restore( *it->second );
        } else {
            detail::vehicle_prototype_registry().erase( it->first );
        }
    }
    pimpl_->vehicle_undo.clear();
    for( auto it = pimpl_->vehicle_self_group_undo.rbegin();
         it != pimpl_->vehicle_self_group_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_group_registry_set( it->first, *it->second );
        } else {
            detail::vehicle_group_registry_erase( it->first );
        }
    }
    pimpl_->vehicle_self_group_undo.clear();
    for( auto it = pimpl_->vehicle_part_undo.rbegin();
         it != pimpl_->vehicle_part_undo.rend(); ++it ) {
        if( it->second ) {
            detail::vehicle_part_registry().restore( *it->second );
        } else {
            detail::vehicle_part_registry().erase( it->first );
        }
    }
    pimpl_->vehicle_part_undo.clear();
    // Before the global data pass, item templates are deliberately not frozen yet.
    // Vehicle prototype finalization constructs part items and therefore cannot run
    // safely while rolling back an earlier Lua-first transaction during loading.
    // The normal global finalization pass will rebuild the restored prototypes.
    if( rebuild_vehicles && DynamicDataLoader::get_instance().is_data_finalized() ) {
        vehicles::finalize_prototypes();
    }
    rollback_overmap_definitions();
    for( const auto &[id, entry] : pimpl_->nested_mapgen_undo ) {
        const auto found = nested_mapgens.find( id );
        if( found != nested_mapgens.end() ) {
            found->second.remove( entry );
            if( found->second.funcs().empty() ) {
                nested_mapgens.erase( found );
            }
        }
    }
    pimpl_->nested_mapgen_undo.clear();
    for( const auto &[id, entry] : pimpl_->update_mapgen_undo ) {
        const auto found = update_mapgens.find( id );
        if( found != update_mapgens.end() ) {
            found->second.remove( entry );
            if( found->second.funcs().empty() ) {
                update_mapgens.erase( found );
            }
        }
    }
    pimpl_->update_mapgen_undo.clear();
    std::map<npc_template_id, npc_template> &npc_registry = npc_template::get_npc_templates();
    for( auto it = pimpl_->npc_undo.rbegin(); it != pimpl_->npc_undo.rend(); ++it ) {
        npc_registry.erase( it->first );
        if( !it->second.empty() ) {
            npc_registry.insert( std::move( it->second ) );
        }
    }
    pimpl_->npc_undo.clear();
    for( auto it = pimpl_->npc_class_undo.rbegin();
         it != pimpl_->npc_class_undo.rend(); ++it ) {
        if( it->second ) {
            detail::npc_class_registry().restore( *it->second );
        } else {
            detail::npc_class_registry().erase( it->first );
        }
    }
    pimpl_->npc_class_undo.clear();
    std::vector<faction_template> &factions = detail::faction_template_registry();
    for( auto it = pimpl_->faction_undo.rbegin(); it != pimpl_->faction_undo.rend(); ++it ) {
        const auto current = std::find_if( factions.begin(), factions.end(),
        [&it]( const faction_template & value ) {
            return value.id == it->first;
        } );
        if( current != factions.end() ) {
            factions.erase( current );
        }
        if( it->second ) {
            factions.push_back( *it->second );
        }
    }
    pimpl_->faction_undo.clear();
    pimpl_->applied = false;
    pimpl_->finalization_validated = false;
    pimpl_->handle_token->state = lifecycle::discarded;
}

void world_content_transaction::commit()
{
    if( !pimpl_->applied ) {
        return;
    }
    pimpl_->faction_undo.clear();
    pimpl_->npc_class_undo.clear();
    pimpl_->npc_undo.clear();
    pimpl_->overmap_terrain_undo.clear();
    pimpl_->overmap_special_undo.clear();
    pimpl_->nested_mapgen_undo.clear();
    pimpl_->update_mapgen_undo.clear();
    pimpl_->vehicle_part_undo.clear();
    pimpl_->vehicle_undo.clear();
    pimpl_->vehicle_self_group_undo.clear();
    pimpl_->handle_token->state = lifecycle::committed;
}

void world_content_transaction::seal()
{
    if( pimpl_->applied && pimpl_->handle_token->state == lifecycle::building ) {
        pimpl_->handle_token->state = lifecycle::committed;
    }
}

void world_content_transaction::discard()
{
    rollback();
    pimpl_->handle_token->state = lifecycle::discarded;
}

void world_content_transaction::append_fingerprint( std::uint64_t &state ) const
{
    hash_registrations( state, "faction", pimpl_->factions );
    hash_registrations( state, "npc_class", pimpl_->npc_classes );
    hash_registrations( state, "npc", pimpl_->npcs );
    hash_registrations( state, "overmap_terrain", pimpl_->overmap_terrains );
    hash_registrations( state, "overmap_special", pimpl_->overmap_specials );
    for( const auto &[id, flags] : pimpl_->overmap_special_flag_additions ) {
        hash_part( state, "extend_overmap_special_flags" );
        hash_part( state, id );
        hash_strings( state, flags );
    }
    for( const impl::staged_mapgen_definition &definition : pimpl_->mapgen_definitions ) {
        hash_part( state, definition.nested_size ? "nested_mapgen" : "update_mapgen" );
        hash_part( state, definition.id );
        if( definition.nested_size ) {
            hash_number( state, *definition.nested_size );
            hash_number( state, definition.weight );
        }
    }
    hash_registrations( state, "vehicle_part", pimpl_->vehicle_parts );
    hash_registrations( state, "vehicle", pimpl_->vehicles );
}

} // namespace cata::lua_platform

#else

#include "scripting/lua_platform/lua_platform_world_content.h"

namespace cata::lua_platform
{

bool world_content_transaction::defines_overmap_terrain_type( const std::string & ) const
{
    return false;
}

bool world_content_transaction::defines_overmap_terrain_exact( const std::string & ) const
{
    return false;
}

bool world_content_transaction::defines_overmap_special( const std::string & ) const
{
    return false;
}

bool world_content_transaction::defines_vehicle( const std::string & ) const
{
    return false;
}

bool world_content_transaction::defines_npc_class( const std::string & ) const
{
    return false;
}

bool world_content_transaction::find_overmap_terrain_handler(
    const std::string &, const std::string &, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}

bool world_content_transaction::find_overmap_special_handler(
    const std::string &, const std::string &, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}

bool world_content_transaction::has_overmap_special_handlers() const
{
    return false;
}

bool world_content_transaction::find_vehicle_part_handler(
    const std::string &, const std::string &, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}

bool world_content_transaction::validate_finalized( std::string &error ) const
{
    error.clear();
    return true;
}

void world_content_transaction::rollback() {}
void world_content_transaction::commit() {}
void world_content_transaction::seal() {}
void world_content_transaction::discard() {}
void world_content_transaction::append_fingerprint( std::uint64_t & ) const {}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
