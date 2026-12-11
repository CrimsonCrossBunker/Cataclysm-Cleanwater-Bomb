#include "domains/character/char_progression_social_ops.h"
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "item.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "domains/map/map.h"
#include "domains/systems/mod_manager.h"
#include "player_helpers.h"
#include "domains/systems/type_id.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>
#include "lua_platform_test_support.h"
#include "domains/items/itype.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "domains/systems/path_info.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "sim/world/world_runtime.h"
#include "domains/game/worldfactory.h"

static const efftype_id effect_lua_first_nano_recovery( "lua_first_nano_recovery" );

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_lua_first_cleanwater_cell( "lua_first_cleanwater_cell" );
static const itype_id itype_lua_first_nano_tonic( "lua_first_nano_tonic" );

static const mod_id MOD_INFORMATION_Lua_First_Example( "Lua_First_Example" );
static const mod_id MOD_INFORMATION_ccb( "ccb" );

TEST_CASE( "lua_platform_tonic_survives_character_and_runtime_reload",
           "[lua][platform][playable_mvp][persistence][mod_manager]" )
{
    namespace platform = cata::lua_platform;
    REQUIRE( platform::is_enabled() );
    platform::shutdown();
    REQUIRE( platform::loaded_mod_ids().empty() );
    clear_avatar();
    avatar &player = get_avatar();
    ccb::domains::character::setID( player,  character_id( 4401 ), true );
    const time_point old_turn = calendar::turn;
    const std::string old_savedir = PATH_INFO::savedir();
    REQUIRE( world_generator != nullptr );
    WORLD *old_world = world_generator->current_world;
    const platform_lua_test_directory temporary;
    const std::filesystem::path &directory = temporary.root;
    WORLD isolated_world( directory.filename().u8string() + "_tonic" );
    const on_out_of_scope cleanup( [&]() {
        platform::shutdown();
        world_generator->current_world = old_world;
        g->runtime().set_current_world( old_world );
        PATH_INFO::set_savedir( old_savedir );
        calendar::turn = old_turn;
        clear_avatar();
    } );
    PATH_INFO::set_savedir( directory.u8string() + "/" );
    world_generator->current_world = &isolated_world;
    g->runtime().set_current_world( &isolated_world );
    REQUIRE( std::filesystem::create_directory( isolated_world.folder_path().get_unrelative_path() ) );
    // A committed static catalog lasts until the game data is unloaded. Keep
    // discovery, activation and reload acceptance in one case so this shared
    // test world never registers the bundled example twice.
    mod_manager &manager = world_generator->get_mod_manager();
    manager.refresh_mod_list();
    REQUIRE( manager.has_mod( MOD_INFORMATION_Lua_First_Example ) );
    const MOD_INFORMATION *info_ptr = manager.find_mod( MOD_INFORMATION_Lua_First_Example );
    REQUIRE( info_ptr != nullptr );
    const MOD_INFORMATION &info = *info_ptr;
    REQUIRE( info.lua_platform_version == platform::platform_version );
    REQUIRE( info.lua_platform_error.empty() );
    REQUIRE( info.version == "0.1.0" );
    REQUIRE( info.dependencies == std::vector<mod_id> { MOD_INFORMATION_ccb } );
    const std::filesystem::path root = PATH_INFO::moddir().get_unrelative_path() /
                                       std::filesystem::u8path( "Lua_First_Example" );
    REQUIRE( info.mod_root_path.get_unrelative_path() == root );
    REQUIRE( info.lua_platform_entry.get_unrelative_path() ==
             root / std::filesystem::u8path( "main.lua" ) );
    const platform::mod_source source { MOD_INFORMATION_Lua_First_Example.str(),
                                        info.mod_root_path.get_unrelative_path(),
                                        info.lua_platform_entry.get_unrelative_path() };
    const auto load = [&]( bool new_game ) {
        std::string error;
        REQUIRE( platform::prepare_mods( { source }, error ) );
        const bool applied = platform::apply_prepared_content( error );
        INFO( error );
        REQUIRE( applied );
        REQUIRE( platform::validate_finalized_prepared_content( error ) );
        platform::commit_prepared_mods();
        REQUIRE( platform::loaded_mod_ids() == std::vector<std::string> { source.id } );
        platform::runtime_world_ready( new_game );
    };
    const auto integer_state = [&]( const std::string & key ) {
        const std::shared_ptr<platform::runtime> owner = platform::detail::find_active_runtime( source.id );
        REQUIRE( owner );
        sol::table ccb = ( *owner->lua )["package"]["loaded"]["ccb"];
        sol::protected_function_result call = ccb["state"]["character"]["get"]( key, 0 );
        REQUIRE( call.valid() );
        return call.get<int>();
    };
    const auto save = [&]() {
        platform::runtime_before_save();
        std::string error;
        REQUIRE( platform::runtime_save( error ) );
        platform::runtime_after_save( true, error );
        std::ofstream stream( directory / std::filesystem::u8path( "avatar.json" ) );
        JsonOut json( stream );
        player.serialize( json );
    };
    load( true );
    const itype_id &tonic_id = itype_lua_first_nano_tonic;
    const itype_id &cell_id = itype_lua_first_cleanwater_cell;
    const efftype_id &recovery = effect_lua_first_nano_recovery;
    REQUIRE( tonic_id.is_valid() );
    REQUIRE( recovery.is_valid() );
    item tonic( tonic_id );
    const auto use = [&]() {
        const std::optional<int> used = tonic.type->invoke( &player, tonic, &get_map(), player.pos_bub() );
        REQUIRE( used );
        CHECK( *used == 0 );
    };
    player.set_stamina( 1000 );
    use(); // Empty resource path must not create a task or cooldown.
    CHECK( integer_state( "tonic_ready_at" ) == 0 );
    CHECK_FALSE( player.has_effect( recovery ) );
    REQUIRE( player.wear_item( item( itype_backpack ), false ) );
    player.i_add( item( cell_id ) );
    player.i_add( item( cell_id ) );
    REQUIRE( player.amount_of( cell_id ) == 2 );
    use();
    CHECK( player.amount_of( cell_id ) == 1 );
    CHECK( player.has_effect( recovery ) );
    CHECK( integer_state( "tonic_events" ) == 1 );
    CHECK( integer_state( "tonic_task" ) > 0 );
    use(); // Cooldown does not consume a second resource or schedule a duplicate.
    CHECK( player.amount_of( cell_id ) == 1 );
    calendar::turn += 10_seconds;
    platform::runtime_process_tasks();
    CHECK( player.get_stamina() == 1100 );
    CHECK( integer_state( "lua_first_tonic_ticks" ) == 1 );
    save();
    const std::weak_ptr<platform::runtime> previous = platform::detail::find_active_runtime(
                source.id );
    // Keep static definitions cached, but retire the active registry so the loader
    // cannot transfer in-memory character state or tasks during replacement.
    platform::clear_active_runtimes();
    clear_avatar();
    REQUIRE( !player.has_effect( recovery ) );
    std::ifstream stream( directory / std::filesystem::u8path( "avatar.json" ) );
    std::stringstream saved;
    saved << stream.rdbuf();
    ccb::domains::character::setID( player,  character_id(), true );
    player.deserialize( json_loader::from_string( saved.str() ).get_object() );
    REQUIRE( player.get_stamina() == 1100 );
    REQUIRE( player.amount_of( cell_id ) == 1 );
    REQUIRE( player.has_effect( recovery ) );
    std::string reload_error;
    const bool reloaded = platform::reload_active_mods( reload_error );
    INFO( reload_error );
    REQUIRE( reloaded );
    REQUIRE( previous.expired() );
    {
        const std::shared_ptr<platform::runtime> fresh = platform::detail::find_active_runtime( source.id );
        REQUIRE( fresh );
        REQUIRE( fresh->character_state.empty() );
        REQUIRE( fresh->tasks.empty() );
    }
    // Native avatar data supplies per-character progress; the sidecar restores tasks.
    platform::runtime_world_ready( false );
    CHECK( integer_state( "lua_first_tonic_ticks" ) == 1 );
    CHECK( integer_state( "tonic_events" ) == 1 );
    use();
    CHECK( player.amount_of( cell_id ) == 1 );
    for( const int expected : {
             1200, 1300
         } ) {
        calendar::turn += 10_seconds;
        platform::runtime_process_tasks();
        CHECK( player.get_stamina() == expected );
    }
    CHECK( integer_state( "lua_first_tonic_ticks" ) == 3 );
    CHECK( integer_state( "tonic_task" ) == 0 );
    CHECK_FALSE( player.has_effect( recovery ) );
    platform::runtime_process_tasks();
    CHECK( player.get_stamina() == 1300 );
    CHECK( integer_state( "lua_first_tonic_ticks" ) == 3 );
    calendar::turn += 30_seconds;
    use(); // Persisted cooldown expires; the remaining resource starts a fresh cycle.
    CHECK( player.amount_of( cell_id ) == 0 );
    CHECK( integer_state( "tonic_events" ) == 2 );
    CHECK( player.has_effect( recovery ) );
    platform::shutdown();
    CHECK( platform::loaded_mod_ids().empty() );
}
#endif
