#include "scripting/lua_platform/rt_services/impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/debug.h"
#include "scripting/lua_platform/lua_platform_mapgen.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/mapgendata.h"
#include "sim/map/map_world_access.h"
#include "sim/world/world_runtime.h"

namespace cata::lua_platform::rt_services_detail
{

using detail::active_runtimes;
using detail::callback_scope;
using detail::platform_event_dispatch_scope;
using detail::report_callback_error;

void apply_platform_declarative_mapgen(
    const std::shared_ptr<runtime> &owner,
    const runtime::declarative_mapgen_definition &definition,
    mapgendata &data )
{
    platform_mapgen_transaction_report report;
    platform_mapgen_callback_transaction transaction( data, &report );
    if( !transaction.ready() ) {
        throw std::runtime_error( report.message );
    }
    std::shared_ptr<cata::lua_platform::script_mapgen_context> context;
    try {
        const std::uint64_t seed = platform_mapgen_seed(
                                       *owner, data, definition.id );
        context = std::make_shared<cata::lua_platform::script_mapgen_context>(
                      data, true, seed, owner->mod_id );
        if( definition.before_generate.valid() &&
            definition.before_generate.get_type() != sol::type::nil ) {
            invoke_platform_mapgen_callback(
                *owner, definition.before_generate.as<sol::protected_function>(), context );
        }
        if( !definition.fill_terrain.empty() ) {
            context->reset( definition.fill_terrain );
        }
        std::map<std::string, sol::object> symbols;
        std::set<std::string> active_palettes;
        for( const std::string &palette : definition.palettes ) {
            merge_platform_mapgen_palette(
                *owner, palette, symbols, active_palettes );
        }
        for( const auto &entry : definition.symbols ) {
            symbols[entry.first] = entry.second;
        }
        for( std::size_t y = 0; y < definition.rows.size(); ++y ) {
            for( std::size_t x = 0; x < definition.rows[y].size(); ++x ) {
                const std::string &glyph = definition.rows[y][x];
                const auto found = symbols.find( glyph );
                if( found == symbols.end() ) {
                    if( glyph == " " || !definition.fill_terrain.empty() ) {
                        continue;
                    }
                    throw std::runtime_error( "mapgen definition '" + definition.id +
                                              "' has no symbol mapping for '" + glyph + "'" );
                }
                apply_platform_mapgen_symbol(
                    *owner, context, found->second,
                    definition.offset_x + static_cast<int>( x ),
                    definition.offset_y + static_cast<int>( y ), glyph );
            }
        }
        if( definition.after_generate.valid() &&
            definition.after_generate.get_type() != sol::type::nil ) {
            invoke_platform_mapgen_callback(
                *owner, definition.after_generate.as<sol::protected_function>(), context );
        }
        transaction.commit();
        if( owner->world_runtime != nullptr ) {
            set_queued_points( *owner->world_runtime );
        }
        context->publish_deferred( report, owner->world_runtime );
        context->invalidate();
    } catch( const std::exception &exception ) {
        const std::string message = exception.what();
        const bool rolled_back = transaction.rollback( "callback_failed", message );
        if( context ) {
            context->invalidate();
        }
        if( !rolled_back ) {
            throw std::runtime_error(
                "Lua-first mapgen callback failed and rollback_failed: " + message );
        }
        throw;
    } catch( ... ) {
        const std::string message = "unknown exception";
        const bool rolled_back = transaction.rollback( "callback_failed", message );
        if( context ) {
            context->invalidate();
        }
        if( !rolled_back ) {
            throw std::runtime_error(
                "Lua-first mapgen callback failed and rollback_failed: " + message );
        }
        throw;
    }
}

static bool invoke_platform_mapgen_handler(
    const std::shared_ptr<runtime> &owner,
    const runtime::mapgen_registration &registration,
    mapgendata &data )
{
    const auto handler = owner->handlers.find( registration.handler_id );
    if( handler == owner->handlers.end() || owner->callback_depth >= 16 ) {
        return false;
    }
    platform_mapgen_transaction_report report;
    platform_mapgen_callback_transaction transaction( data, &report );
    if( !transaction.ready() ) {
        DebugLog( D_ERROR, D_MAP_GEN ) << "Lua-first Mod '" << owner->mod_id
                                       << "' mapgen handler '"
                                       << registration.handler_id
                                       << "' transaction rejected: "
                                       << report.message;
        return false;
    }
    std::shared_ptr<cata::lua_platform::script_mapgen_context> context;
    try {
        const std::uint64_t seed = platform_mapgen_seed(
                                       *owner, data, registration.handler_id );
        context = std::make_shared<cata::lua_platform::script_mapgen_context>(
                      data, true, seed, owner->mod_id );
        sol::table payload = owner->lua->create_table();
        payload["context"] = context;
        sol::protected_function callback = handler->second.callback;
        callback_scope scope( *owner );
        platform_mapgen_callback_write_scope mapgen_write_scope;
        const sol::protected_function_result result = callback( payload );
        if( !result.valid() ) {
            const sol::error error = result;
            const std::string message = error.what();
            const bool rolled_back = transaction.rollback( "callback_failed", message );
            context->invalidate();
            report_callback_error( *owner, registration.handler_id, result );
            if( !rolled_back ) {
                DebugLog( D_ERROR, D_MAP_GEN ) << "Lua-first Mod '"
                                               << owner->mod_id
                                               << "' mapgen handler '"
                                               << registration.handler_id
                                               << "' callback failed and rollback_failed: "
                                               << message;
            }
            return false;
        }
        transaction.commit();
        if( owner->world_runtime != nullptr ) {
            set_queued_points( *owner->world_runtime );
        }
        context->publish_deferred( report, owner->world_runtime );
        context->invalidate();
        return true;
    } catch( const std::exception &exception ) {
        const std::string message = exception.what();
        const bool rolled_back = transaction.rollback( "callback_failed", message );
        if( context ) {
            context->invalidate();
        }
        DebugLog( D_ERROR, D_MAP_GEN ) << "Lua-first Mod '" << owner->mod_id
                                       << "' mapgen handler '"
                                       << registration.handler_id << "': "
                                       << ( rolled_back ? message :
                                            "rollback_failed: " + message );
        return false;
    } catch( ... ) {
        const std::string message = "unknown exception";
        const bool rolled_back = transaction.rollback( "callback_failed", message );
        if( context ) {
            context->invalidate();
        }
        DebugLog( D_ERROR, D_MAP_GEN ) << "Lua-first Mod '" << owner->mod_id
                                       << "' mapgen handler '"
                                       << registration.handler_id << "': "
                                       << ( rolled_back ? message :
                                            "rollback_failed: " + message );
        return false;
    }
}

bool dispatch_platform_mapgen_phase( mapgendata &data, const bool primary )
{
    ccb::sim::WorldRuntime *const world = ccb::sim::map_world( data.m );
    if( detail::current_platform_event_dispatch_depth( world ) >= 4 ) {
        DebugLog( D_ERROR, D_MAP_GEN ) <<
        "Lua-first Platform mapgen recursion limit reached";
        return false;
    }
    platform_event_dispatch_scope dispatch_scope( world );
    bool matched = false;
    const std::vector<std::shared_ptr<runtime>> runtimes = active_runtimes;
    for( const std::shared_ptr<runtime> &owner : runtimes ) {
        if( !owner || owner->lua == nullptr ) {
            continue;
        }
        for( const runtime::declarative_mapgen_definition &definition :
             owner->declarative_mapgens ) {
            if( !platform_declarative_mapgen_matches( definition, data, primary ) ) {
                continue;
            }
            try {
                apply_platform_declarative_mapgen( owner, definition, data );
                matched = true;
            } catch( const std::exception &exception ) {
                DebugLog( D_ERROR, D_MAP_GEN ) << "Lua-first Mod '" << owner->mod_id
                                               << "' mapgen definition '"
                                               << definition.id << "': "
                                               << exception.what();
            } catch( ... ) {
                DebugLog( D_ERROR, D_MAP_GEN ) << "Lua-first Mod '" << owner->mod_id
                                               << "' mapgen definition '"
                                               << definition.id
                                               << "': unknown exception";
            }
        }
        for( const runtime::mapgen_registration &registration :
             owner->mapgen_handlers ) {
            if( registration.primary != primary ||
                data.zlevel() < registration.z_min ||
                data.zlevel() > registration.z_max ) {
                continue;
            }
            const std::string terrain_id = data.terrain_type().id().str();
            if( !registration.terrain_ids.empty() &&
                !std::binary_search( registration.terrain_ids.begin(),
                                     registration.terrain_ids.end(), terrain_id ) ) {
                continue;
            }
            if( invoke_platform_mapgen_handler( owner, registration, data ) ) {
                matched = true;
            }
        }
    }
    return matched;
}

} // namespace cata::lua_platform::rt_services_detail

namespace cata::lua_platform
{

using rt_services_detail::dispatch_platform_mapgen_phase;

bool runtime_has_primary_mapgen_for( const std::shared_ptr<runtime> &value,
                                     const std::string_view terrain_id )
{
    if( !value ) {
        return false;
    }
    const bool declarative = std::any_of(
                                 value->declarative_mapgens.begin(), value->declarative_mapgens.end(),
    [terrain_id]( const runtime::declarative_mapgen_definition & definition ) {
        return definition.primary &&
               ( definition.terrain_ids.empty() ||
                 std::binary_search( definition.terrain_ids.begin(),
                                     definition.terrain_ids.end(),
                                     std::string( terrain_id ) ) );
    } );
    return declarative || std::any_of(
               value->mapgen_handlers.begin(), value->mapgen_handlers.end(),
    [terrain_id]( const runtime::mapgen_registration & registration ) {
        return registration.primary &&
               ( registration.terrain_ids.empty() ||
                 std::binary_search( registration.terrain_ids.begin(),
                                     registration.terrain_ids.end(), std::string( terrain_id ) ) );
    } );
}

bool has_platform_mapgen_postprocess_for( const std::string_view terrain_id, const int zlevel )
{
    const std::string terrain_key( terrain_id );
    for( const std::shared_ptr<runtime> &owner : rt_services_detail::active_runtimes ) {
        if( !owner || owner->lua == nullptr ) {
            continue;
        }
        const bool decl_match = std::any_of(
                                    owner->declarative_mapgens.begin(), owner->declarative_mapgens.end(),
        [&]( const runtime::declarative_mapgen_definition & def ) {
            return !def.primary && zlevel >= def.z_min && zlevel <= def.z_max &&
                   ( def.terrain_ids.empty() ||
                     std::binary_search( def.terrain_ids.begin(), def.terrain_ids.end(),
                                         terrain_key ) );
        } );
        if( decl_match ) {
            return true;
        }
        const bool handler_match = std::any_of(
                                       owner->mapgen_handlers.begin(), owner->mapgen_handlers.end(),
        [&]( const runtime::mapgen_registration & reg ) {
            return !reg.primary && zlevel >= reg.z_min && zlevel <= reg.z_max &&
                   ( reg.terrain_ids.empty() ||
                     std::binary_search( reg.terrain_ids.begin(), reg.terrain_ids.end(),
                                         terrain_key ) );
        } );
        if( handler_match ) {
            return true;
        }
    }
    return false;
}

bool dispatch_platform_mapgen_generate( mapgendata &data )
{
    return dispatch_platform_mapgen_phase( data, true );
}

void dispatch_platform_mapgen_postprocess( mapgendata &data )
{
    static_cast<void>( dispatch_platform_mapgen_phase( data, false ) );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
