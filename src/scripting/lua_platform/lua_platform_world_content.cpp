#include "scripting/lua_platform/lua_platform_world_content.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/world_content/impl.h"

namespace cata::lua_platform
{

world_content_transaction::world_content_transaction( std::string owner,
        const std::size_t generation ) :
    pimpl_( std::make_unique<impl>( std::move( owner ), generation ) )
{
}

world_content_transaction::~world_content_transaction() = default;

void world_content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        sol::table &content )
{
    using faction_handle = definition_handle<faction_data>;
    using npc_class_handle = definition_handle<npc_class_data>;
    using npc_handle = definition_handle<npc_data>;
    using omt_handle = definition_handle<overmap_terrain_data>;
    using special_handle = definition_handle<overmap_special_data>;
    using vpart_handle = definition_handle<vehicle_part_data>;
    using vehicle_handle = definition_handle<vehicle_data>;

    ccb.new_usertype<faction_handle>( "FactionDefinition", sol::no_constructor,
                                      "id", sol::property( &faction_handle::id ) );
    ccb.new_usertype<npc_class_handle>( "NpcClassDefinition", sol::no_constructor,
                                        "id", sol::property( &npc_class_handle::id ) );
    ccb.new_usertype<npc_handle>( "NpcDefinition", sol::no_constructor,
                                  "id", sol::property( &npc_handle::id ) );
    ccb.new_usertype<omt_handle>( "OvermapTerrainDefinition", sol::no_constructor,
                                  "id", sol::property( &omt_handle::id ) );
    ccb.new_usertype<special_handle>( "OvermapSpecialDefinition", sol::no_constructor,
                                      "id", sol::property( &special_handle::id ) );
    ccb.new_usertype<vpart_handle>( "VehiclePartDefinition", sol::no_constructor,
                                    "id", sol::property( &vpart_handle::id ) );
    ccb.new_usertype<vehicle_handle>( "VehicleDefinition", sol::no_constructor,
                                      "id", sol::property( &vehicle_handle::id ) );

    pimpl_->install_faction_api( content );
    pimpl_->install_npc_class_api( content );
    pimpl_->install_npc_api( content );
    pimpl_->install_overmap_terrain_api( content );
    pimpl_->install_overmap_special_api( content );
    pimpl_->install_vehicle_part_api( content );
    pimpl_->install_vehicle_api( content );
    const auto stage_mapgen = [this]( const sol::table & options, bool nested ) {
        if( pimpl_->handle_token->state != lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        if( nested ) {
            require_known_table_keys( options, { "id", "size", "weight", "build" }, "nested mapgen" );
        } else {
            require_known_table_keys( options, { "id", "build" }, "update mapgen" );
        }
        const std::string id = options.get_or( "id", std::string() );
        const sol::object build = options.raw_get<sol::object>( "build" );
        if( id.empty() || id == "null" || build.get_type() != sol::type::function ) {
            throw std::invalid_argument( "Mapgen registration requires an id and build function" );
        }
        std::optional<int> size;
        int weight = 1000;
        if( nested ) {
            size = options.get_or( "size", 0 );
            weight = options.get_or( "weight", 1000 );
            if( *size < 1 || *size > SEEX * 2 || weight < 1 ) {
                throw std::invalid_argument( "Nested mapgen requires a square size and positive weight" );
            }
        }
        pimpl_->mapgen_definitions.push_back( { id, size, weight, build.as<sol::protected_function>() } );
    };
    content.set_function( "add_nested_mapgen", [stage_mapgen]( const sol::table & options ) {
        stage_mapgen( options, true );
    } );
    content.set_function( "add_update_mapgen", [stage_mapgen]( const sol::table & options ) {
        stage_mapgen( options, false );
    } );
    static_cast<void>( lua );
}

} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct world_content_transaction::impl {};

world_content_transaction::world_content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{
}

world_content_transaction::~world_content_transaction() = default;

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
