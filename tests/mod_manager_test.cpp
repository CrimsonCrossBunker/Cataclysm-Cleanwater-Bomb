#include <algorithm>
#include <memory>
#if !defined(CATA_ENABLE_LUA_PLATFORM) || !CATA_ENABLE_LUA_PLATFORM
    #include <filesystem>
    #include <string>
    #include "scripting/lua_platform/lua_platform_loader.h"
#endif

#include "domains/systems/cata_path.h"
#include "domains/systems/type_id.h"
#include <functional>
#include <vector>

#include "domains/systems/cached_options.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/mod_id_compat.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/game/worldfactory.h"

static const mod_id MOD_INFORMATION_Lua_First_Example( "Lua_First_Example" );
static const mod_id MOD_INFORMATION_dda( "dda" );
static const mod_id MOD_INFORMATION_test_builtin_platform_mod( "test_builtin_platform_mod" );
static const mod_id MOD_INFORMATION_test_third_party_mod( "test_third_party_mod" );
static const mod_id MOD_INFORMATION_test_third_party_mod_dda( "test_third_party_mod#dda" );
static const mod_id MOD_INFORMATION_test_user_mod( "test_user_mod" );

TEST_CASE( "unexpected_builtin_mod_detection", "[mod_manager]" )
{
    restore_on_out_of_scope<bool> restore_test_mode( test_mode );

    MOD_INFORMATION builtin_mod;
    builtin_mod.ident = MOD_INFORMATION_dda;
    builtin_mod.path = PATH_INFO::moddir() / "dda";

    MOD_INFORMATION third_party_mod;
    third_party_mod.ident = MOD_INFORMATION_test_third_party_mod;
    third_party_mod.path = PATH_INFO::moddir() / "test_third_party_mod";

    MOD_INFORMATION user_mod;
    user_mod.ident = MOD_INFORMATION_test_user_mod;
    user_mod.path = PATH_INFO::user_moddir_path() / "test_user_mod";

    MOD_INFORMATION virtual_mod;
    virtual_mod.ident = MOD_INFORMATION_test_third_party_mod_dda;
    virtual_mod.path = PATH_INFO::moddir() / "test_third_party_mod";

    MOD_INFORMATION builtin_platform_mod;
    builtin_platform_mod.ident = MOD_INFORMATION_test_builtin_platform_mod;
    builtin_platform_mod.path = PATH_INFO::moddir() / "Backrooms";
    builtin_platform_mod.mod_root_path = PATH_INFO::moddir() / "Backrooms";

    test_mode = false;
    CHECK_FALSE( is_unexpected_builtin_mod( builtin_mod ) );
    CHECK( is_unexpected_builtin_mod( third_party_mod ) );
    CHECK_FALSE( is_unexpected_builtin_mod( user_mod ) );
    CHECK_FALSE( is_unexpected_builtin_mod( virtual_mod ) );
    CHECK_FALSE( is_unexpected_builtin_mod( builtin_platform_mod ) );

    test_mode = true;
    CHECK_FALSE( is_unexpected_builtin_mod( third_party_mod ) );
}

#if !defined(CATA_ENABLE_LUA_PLATFORM) || !CATA_ENABLE_LUA_PLATFORM
TEST_CASE( "lua_first_platform_disabled_build_rejects_runtime_sources",
           "[mod_manager][lua][platform]" )
{
    CHECK_FALSE( cata::lua_platform::is_enabled() );

    REQUIRE( world_generator != nullptr );
    mod_manager &manager = world_generator->get_mod_manager();
    manager.refresh_mod_list();
    const mod_id &bundled_example = MOD_INFORMATION_Lua_First_Example;
    REQUIRE( manager.has_mod( bundled_example ) );
    const MOD_INFORMATION *const bundled_info = manager.find_mod( bundled_example );
    REQUIRE( bundled_info != nullptr );
    CHECK( bundled_info->lua_platform_version ==
           cata::lua_platform::platform_version );
    CHECK( bundled_info->lua_platform_error.find( "not enabled" ) !=
           std::string::npos );
    CHECK( bundled_info->lua_platform_entry.get_unrelative_path() ==
           PATH_INFO::moddir().get_unrelative_path() /
           "Lua_First_Example" / "main.lua" );

    const std::vector<cata::lua_platform::mod_source> sources = {
        { "disabled_test", "disabled_test", "disabled_test/main.lua" }
    };
    std::string error;
    CHECK_FALSE( cata::lua_platform::prepare_mods( sources, error ) );
    CHECK( error.find( "not enabled" ) != std::string::npos );
    CHECK( cata::lua_platform::loaded_mod_ids().empty() );

    REQUIRE( cata::lua_platform::prepare_mods( {}, error ) );
    const bool applied = cata::lua_platform::apply_prepared_content( error );
    INFO( error );
    REQUIRE( applied );
    REQUIRE( cata::lua_platform::validate_finalized_prepared_content( error ) );
    cata::lua_platform::commit_prepared_mods();
    CHECK( error.empty() );
}
#endif


#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
TEST_CASE( "lua_mod_discovery_notifies_once_across_catalog_refreshes",
           "[mod_manager][lua][platform][loader]" )
{
    // The bundled Platform example ensures that the real discovery path has
    // Lua candidates. Supplying a notice callback keeps this test noninteractive.
    int notices = 0;
    mod_manager manager( [&notices]() {
        ++notices;
    } );
    const std::vector<mod_id> discovered = manager.all_mods();
    REQUIRE( std::find( discovered.begin(), discovered.end(),
                        MOD_INFORMATION_Lua_First_Example ) != discovered.end() );
    CHECK( notices == 1 );
    manager.refresh_mod_list();
    CHECK( notices == 1 );
}
#endif

TEST_CASE( "core_pack_is_registered_once_with_legacy_lookup", "[mod_manager][core_id]" )
{
    REQUIRE( world_generator != nullptr );
    mod_manager &manager = world_generator->get_mod_manager();
    const mod_id core( "ccb" );
    const mod_id legacy( "dda" );
    REQUIRE( manager.has_mod( core ) );
    REQUIRE( manager.has_mod( legacy ) );
    const MOD_INFORMATION *const core_info = manager.find_mod( core );
    const MOD_INFORMATION *const legacy_info = manager.find_mod( legacy );
    REQUIRE( core_info != nullptr );
    CHECK( core_info == legacy_info );
    CHECK( core_info->core );
    CHECK( core_info->ident == core );
    const auto available = manager.all_mods();
    CHECK( std::count( available.begin(), available.end(), core ) == 1 );
    CHECK( std::count( available.begin(), available.end(), legacy ) == 0 );
    // TEST_DATA deliberately declares both names, like a transitional external Mod.
    const mod_id fixture( "test_data" );
    REQUIRE( manager.has_mod( fixture ) );
    const MOD_INFORMATION *const fixture_info = manager.find_mod( fixture );
    REQUIRE( fixture_info != nullptr );
    CHECK( fixture_info->dependencies == std::vector<mod_id> { core } );
}
