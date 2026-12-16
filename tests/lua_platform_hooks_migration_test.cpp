#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "domains/character/character_id.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/path_info.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "lua_platform_test_support.h"
#include "map_helpers_tests.h"
#include "player_helpers.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "scripting/lua_platform/lua_platform_runtime_internal.h"
#include "scripting/lua_platform/lua_platform_sol.h"
#include "sim/world/world_runtime.h"

namespace
{

namespace platform = cata::lua_platform;

std::filesystem::path data_mod_dir( const std::string &mod_folder )
{
    const std::filesystem::path candidate =
        PATH_INFO::base_path().get_unrelative_path() / "data" / "mods" / mod_folder;
    if( std::filesystem::exists( candidate ) ) {
        return candidate;
    }
    return std::filesystem::path( __FILE__ ).parent_path().parent_path() /
           "data" / "mods" / mod_folder;
}

std::filesystem::path migration_fixture_dir()
{
    const std::filesystem::path candidate =
        PATH_INFO::base_path().get_unrelative_path() / "tests" / "data" / "rc_hook_migration_save";
    if( std::filesystem::exists( candidate ) ) {
        return candidate;
    }
    return std::filesystem::path( __FILE__ ).parent_path() / "data" / "rc_hook_migration_save";
}

std::string read_text_file( const std::filesystem::path &path )
{
    std::ifstream in( path, std::ios::binary );
    REQUIRE( in.good() );
    std::ostringstream buf;
    buf << in.rdbuf();
    return buf.str();
}

std::string lua_quote( const std::string &value )
{
    std::string out = "'";
    for( const char ch : value ) {
        if( ch == '\\' || ch == '\'' ) {
            out.push_back( '\\' );
        }
        out.push_back( ch );
    }
    out.push_back( '\'' );
    return out;
}

void write_mod_manifest( const platform_lua_test_directory &dir,
                         const std::string &id, const std::string &deps_lua )
{
    dir.write( std::filesystem::u8path( "mod.lua" ),
               "local ccb = require(\"ccb\")\nreturn ccb.ModDefinition {\n"
               "    id = " + lua_quote( id ) + ", name = " + lua_quote( id ) +
               ", version = '0.1.0',\n    dependencies = { " + deps_lua + " },\n}\n" );
}

struct rc_migration_mods {
    platform_lua_test_directory ccb_dir;
    platform_lua_test_directory xedra_dir;
    platform_lua_test_directory afs_dir;
    platform_lua_test_directory mom_dir;
    platform_lua_test_directory no_hope_dir;
    platform_lua_test_directory observer_dir;

    rc_migration_mods() {
        const std::string dda_path = data_mod_dir( "dda" ).generic_u8string();
        const std::string xedra_path = data_mod_dir( "Xedra_Evolved" ).generic_u8string();
        const std::string afs_path = data_mod_dir( "aftershock_exoplanet" ).generic_u8string();

        write_mod_manifest( ccb_dir, "ccb", "" );
        write_mod_manifest( xedra_dir, "xedra_evolved", "'ccb'" );
        write_mod_manifest( afs_dir, "aftershock_exoplanet", "'ccb'" );
        write_mod_manifest( mom_dir, "mindovermatter", "'ccb'" );
        write_mod_manifest( no_hope_dir, "no_hope", "'ccb'" );
        write_mod_manifest( observer_dir, "mig_observer",
                            "'ccb', 'xedra_evolved', 'aftershock_exoplanet'" );

        ccb_dir.write( std::filesystem::u8path( "main.lua" ),
                       "package.path = package.path .. ';' .. " + lua_quote( dda_path + "/?.lua" ) + "\n" +
                       R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")
require("std.task_migrations").install_default_migrations()
require("logic.character_needs_sleep_dreams")
require("logic.refugee_factions_quests")

hooks.define {
    id = "dda:migration.moonstruck_check",
    kind = "action",
    params = { actor = "character" },
    run = function()
        local cur = ccb.state.world.get("moonstruck_ticks", 0)
        ccb.state.world.set("moonstruck_ticks", cur + 1)
    end,
}
hooks.every {
    id = "dda:migration.moonstruck_check",
    scope = "character",
    interval = 10,
    legacy_due_key = "__ccb_recurring_4654093412666838152",
    deact_key = "eoc_deact:EOC_PERK_MOONSTRUCK",
}
hooks.define {
    id = "dda:migration.world_guard_tick",
    kind = "action",
    params = {},
    run = function()
        local cur = ccb.state.world.get("world_guard_ticks", 0)
        ccb.state.world.set("world_guard_ticks", cur + 1)
    end,
}
hooks.every {
    id = "dda:migration.world_guard_tick",
    scope = "world",
    interval = 10,
    start_key = "eoc_glob_started:EOC_MIG_WORLD_GUARD",
    deact_key = "eoc_deact:EOC_MIG_WORLD_GUARD",
}
)lua" );

        xedra_dir.write( std::filesystem::u8path( "main.lua" ),
                         "package.path = package.path .. ';' .. " + lua_quote( xedra_path + "/?.lua" ) + "\n" +
                         R"lua(
require("logic.dreams_inventors")
require("logic.hedge_magic")
)lua" );

        afs_dir.write( std::filesystem::u8path( "main.lua" ),
                       "package.path = package.path .. ';' .. " + lua_quote( afs_path + "/?.lua" ) + "\n" +
                       R"lua(
require("logic.cybernetics_hacking")
)lua" );

        mom_dir.write( std::filesystem::u8path( "main.lua" ), "require('ccb')\n" );
        no_hope_dir.write( std::filesystem::u8path( "main.lua" ), "require('ccb')\n" );

        observer_dir.write( std::filesystem::u8path( "main.lua" ), R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")

hooks.wrap("aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock", function(next_fn, p)
    ccb.state.world.set("afs_seen", true)
    ccb.state.world.set("afs_actor_valid", p.actor ~= nil and p.actor:is_valid() or false)
    if p.furn_pos ~= nil and type(p.furn_pos) == "userdata" then
        ccb.state.world.set("afs_furn_x", p.furn_pos.x)
        ccb.state.world.set("afs_furn_y", p.furn_pos.y)
        ccb.state.world.set("afs_furn_z", p.furn_pos.z)
    end
    ccb.state.world.set("afs_difficulty", p.difficulty or -1)
    ccb.state.world.set("afs_t_radius", p.t_radius or -1)
    return next_fn(p)
end)

hooks.wrap("dda:refugee_factions.nunez_travel_to_tacoma", function(next_fn, p)
    ccb.state.world.set("nunez_seen", true)
    ccb.state.world.set("nunez_actor_valid", p.actor ~= nil and p.actor:is_valid() or false)
    if p.refcenter_nunez_departure ~= nil and type(p.refcenter_nunez_departure) == "userdata" then
        ccb.state.world.set("nunez_dep_x", p.refcenter_nunez_departure.x)
        ccb.state.world.set("nunez_dep_y", p.refcenter_nunez_departure.y)
        ccb.state.world.set("nunez_dep_z", p.refcenter_nunez_departure.z)
    end
    if p.tacoma_nunez_trailer_arrive ~= nil and type(p.tacoma_nunez_trailer_arrive) == "userdata" then
        ccb.state.world.set("nunez_arr_x", p.tacoma_nunez_trailer_arrive.x)
        ccb.state.world.set("nunez_arr_y", p.tacoma_nunez_trailer_arrive.y)
        ccb.state.world.set("nunez_arr_z", p.tacoma_nunez_trailer_arrive.z)
    end
    return next_fn(p)
end)
)lua" );
    }

    std::vector<platform::mod_source> sources( const bool include_retired_mods ) const {
        std::vector<platform::mod_source> out {
            { "ccb", ccb_dir.root, ccb_dir.root / "main.lua", platform::mod_source_type::mod },
            { "xedra_evolved", xedra_dir.root, xedra_dir.root / "main.lua", platform::mod_source_type::mod },
            { "aftershock_exoplanet", afs_dir.root, afs_dir.root / "main.lua", platform::mod_source_type::mod },
        };
        if( include_retired_mods ) {
            out.push_back( { "mindovermatter", mom_dir.root, mom_dir.root / "main.lua", platform::mod_source_type::mod } );
            out.push_back( { "no_hope", no_hope_dir.root, no_hope_dir.root / "main.lua", platform::mod_source_type::mod } );
        }
        out.push_back( { "mig_observer", observer_dir.root, observer_dir.root / "main.lua", platform::mod_source_type::mod } );
        return out;
    }
};

struct migration_world_session {
    platform_lua_test_directory temp;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    global_variables::impl_t old_globals;
    WORLD isolated_world;

    explicit migration_world_session( const std::string &suffix ) :
        old_savedir( PATH_INFO::savedir() ),
        old_world( world_generator != nullptr ? world_generator->current_world : nullptr ),
        old_turn( calendar::turn ),
        old_domain_slot( g != nullptr ?
                         g->runtime().domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry ) :
                         nullptr ),
        old_globals( get_globals().get_global_values() ),
        isolated_world( temp.root.filename().u8string() + "_" + suffix ) {
        REQUIRE( g != nullptr );
        REQUIRE( world_generator != nullptr );
        platform::shutdown();
        clear_avatar();
        clear_map_without_vision();
        ccb::domains::character::setID( get_avatar(), character_id( 4801 ), true );
        calendar::turn = calendar::turn_zero;
        Messages::clear_messages();
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~migration_world_session() {
        if( g != nullptr ) {
            g->runtime().set_domain_slot(
                ccb::sim::WorldDomainSlot::lua_hook_registry, old_domain_slot );
        }
        platform::shutdown();
        if( world_generator != nullptr ) {
            world_generator->current_world = old_world;
        }
        if( g != nullptr ) {
            g->runtime().set_current_world( old_world );
        }
        PATH_INFO::set_savedir( old_savedir );
        calendar::turn = old_turn;
        get_globals().set_global_values( std::move( old_globals ) );
        Messages::clear_messages();
        clear_avatar();
    }

    void boot_mods( const std::vector<platform::mod_source> &sources, const bool new_game ) {
        platform::shutdown();
        g->runtime().set_domain_slot( ccb::sim::WorldDomainSlot::lua_hook_registry, {} );
        std::string error;
        const bool prepared = platform::prepare_mods( sources, error );
        INFO( error );
        REQUIRE( prepared );
        const bool applied = platform::apply_prepared_content( error );
        INFO( error );
        REQUIRE( applied );
        const bool finalized = platform::validate_finalized_prepared_content( error );
        INFO( error );
        REQUIRE( finalized );
        platform::commit_prepared_mods();
        platform::runtime_world_ready( new_game, &g->runtime() );
    }

    void save_all() {
        platform::runtime_before_save();
        std::string error;
        const bool saved = platform::save_persistent_state( &g->runtime(), error );
        INFO( error );
        REQUIRE( saved );
        platform::runtime_after_save( true, error );
    }
};

template<typename T>
T eval_lua_one( platform::runtime &rt, const std::string &code )
{
    const platform::detail::callback_scope scope( rt );
    const sol::protected_function_result res = rt.lua->script( code, sol::script_pass_on_error );
    if( !res.valid() ) {
        const sol::error err = res;
        FAIL( err.what() );
    }
    return res.get<T>();
}

void exec_lua_ok( platform::runtime &rt, const std::string &code )
{
    const platform::detail::callback_scope scope( rt );
    const sol::protected_function_result res = rt.lua->script( code, sol::script_pass_on_error );
    if( !res.valid() ) {
        const sol::error err = res;
        FAIL( err.what() );
    }
}

int count_ccb_hook_task( const std::vector<platform::persistent_task> &tasks,
                         const std::string &target_hook_id )
{
    int matches = 0;
    for( const platform::persistent_task &t : tasks ) {
        CHECK( t.handler_id == "__ccb_hook_task" );
        const auto hook_it = t.payload.find( "hook_id" );
        REQUIRE( hook_it != t.payload.end() );
        if( std::get<std::string>( hook_it->second ) == target_hook_id ) {
            ++matches;
        }
    }
    return matches;
}

} // namespace

TEST_CASE( "lua_platform_hooks_rc5_cross_mod_and_table_payload_regressions",
           "[lua][platform][hooks][persistence]" )
{
    migration_world_session session( "rc5_reg" );
    const rc_migration_mods mods;
    session.boot_mods( mods.sources( false ), true );

    const std::shared_ptr<platform::runtime> ccb_rt =
        platform::detail::find_active_runtime( "ccb" );
    const std::shared_ptr<platform::runtime> xedra_rt =
        platform::detail::find_active_runtime( "xedra_evolved" );
    const std::shared_ptr<platform::runtime> afs_rt =
        platform::detail::find_active_runtime( "aftershock_exoplanet" );
    const std::shared_ptr<platform::runtime> obs_rt =
        platform::detail::find_active_runtime( "mig_observer" );
    REQUIRE( ccb_rt );
    REQUIRE( xedra_rt );
    REQUIRE( afs_rt );
    REQUIRE( obs_rt );
    REQUIRE_FALSE( ccb_rt->tasks.empty() );
    CHECK( count_ccb_hook_task( ccb_rt->tasks, "dda:migration.world_guard_tick" ) == 1 );

    exec_lua_ok( *xedra_rt, R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")
        hooks.call("xedra:dreams_inventors.dreams_or_nightmares_mana", {
            actor = ccb.services.creatures.avatar(),
        })
    )lua" );

    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local r = require("ccb").services.variables.get_global("dream_counter")
        return (r.ok and r.value.exists and tonumber(r.value.value)) or -1
    )lua" ) == 1.0 );

    exec_lua_ok( *afs_rt, R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")
        local actor = ccb.services.creatures.avatar()
        hooks.schedule(3, "aftershock_exoplanet:cybernetics_hacking.afs_hack_unlock", {
            furn_pos = ccb.services.coords.tripoint_abs_ms(10, 20, 0),
            difficulty = 3,
            t_radius = 1,
        }, {
            scope = "character",
            actor = actor,
        })
    )lua" );

    exec_lua_ok( *ccb_rt, R"lua(
        local ccb = require("ccb")
        local hooks = require("ccb_hooks")
        local actor = ccb.services.creatures.avatar()
        hooks.schedule(3, "dda:refugee_factions.nunez_travel_to_tacoma", {
            refcenter_nunez_departure = ccb.services.coords.tripoint_abs_ms(12, 14, 0),
            tacoma_nunez_trailer_arrive = ccb.services.coords.tripoint_abs_ms(40, 50, 0),
        }, {
            scope = "character",
            actor = actor,
        })
    )lua" );

    Messages::clear_messages();
    calendar::turn += 1_turns;
    platform::runtime_process_tasks();

    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local r = require("ccb").services.variables.get_global("dream_counter")
        return (r.ok and r.value.exists and tonumber(r.value.value)) or -1
    )lua" ) == 0.0 );

    calendar::turn += 2_turns;
    platform::runtime_process_tasks();

    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("afs_seen", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("afs_actor_valid", false))lua" ) );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("afs_furn_x", -1))lua" ) == 10 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("afs_furn_y", -1))lua" ) == 20 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("afs_furn_z", -1))lua" ) == 0 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("afs_difficulty", -1))lua" ) == 3 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("afs_t_radius", -1))lua" ) == 1 );

    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("nunez_seen", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("nunez_actor_valid", false))lua" ) );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("nunez_dep_x", -1))lua" ) == 12 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("nunez_dep_y", -1))lua" ) == 14 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("nunez_arr_x", -1))lua" ) == 40 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("nunez_arr_y", -1))lua" ) == 50 );
    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local ccb = require("ccb")
        local r = ccb.services.variables.get(ccb.services.creatures.avatar(), "counter_refugee_center_refugee_happiness")
        return (r.ok and r.value.exists and tonumber(r.value.value)) or -1
    )lua" ) == 1.0 );

    for( const auto &msg : Messages::recent_messages( 20 ) ) {
        CHECK( msg.second.find( "missing handler" ) == std::string::npos );
        CHECK( msg.second.find( "discarded" ) == std::string::npos );
    }
}

TEST_CASE( "lua_platform_hooks_rc_save_migration_and_recurring_key_preservation",
           "[lua][platform][hooks][persistence]" )
{
    migration_world_session session( "rc_save_mig" );
    const rc_migration_mods mods;
    const std::filesystem::path fix_dir = migration_fixture_dir();
    const std::filesystem::path world_state_file =
        session.isolated_world.folder_path().get_unrelative_path() /
        std::filesystem::u8path( "lua_platform_world.json" );
    const std::filesystem::path char_state_file =
        ( PATH_INFO::player_base_save_path( &g->runtime() ) + ".lua_platform.json" )
        .get_unrelative_path();

    std::filesystem::create_directories( char_state_file.parent_path() );
    std::filesystem::copy_file(
        fix_dir / "lua_platform_world.json", world_state_file,
        std::filesystem::copy_options::overwrite_existing );
    std::filesystem::copy_file(
        fix_dir / "character_state.lua_platform.json", char_state_file,
        std::filesystem::copy_options::overwrite_existing );

    avatar &player = get_avatar();
    const JsonObject rec_json =
        json_loader::from_string(
            read_text_file( fix_dir / "recurring_character_values.json" ) ).get_object();
    for( const JsonMember member : rec_json ) {
        player.set_value( member.name(), member.get_float() );
    }
    get_globals().set_global_value( "eoc_glob_started:EOC_MIG_WORLD_GUARD", 1.0 );

    session.boot_mods( mods.sources( true ), false );

    for( const auto &msg : Messages::recent_messages( 50 ) ) {
        INFO( msg.second );
        CHECK( msg.second.find( "discarded" ) == std::string::npos );
        CHECK( msg.second.find( "missing handler" ) == std::string::npos );
        CHECK( msg.second.find( "retired" ) == std::string::npos );
    }

    const std::shared_ptr<platform::runtime> ccb_rt =
        platform::detail::find_active_runtime( "ccb" );
    const std::shared_ptr<platform::runtime> xedra_rt =
        platform::detail::find_active_runtime( "xedra_evolved" );
    const std::shared_ptr<platform::runtime> afs_rt =
        platform::detail::find_active_runtime( "aftershock_exoplanet" );
    const std::shared_ptr<platform::runtime> mom_rt =
        platform::detail::find_active_runtime( "mindovermatter" );
    const std::shared_ptr<platform::runtime> no_hope_rt =
        platform::detail::find_active_runtime( "no_hope" );
    const std::shared_ptr<platform::runtime> obs_rt =
        platform::detail::find_active_runtime( "mig_observer" );
    REQUIRE( ccb_rt );
    REQUIRE( xedra_rt );
    REQUIRE( afs_rt );
    REQUIRE( mom_rt );
    REQUIRE( no_hope_rt );
    REQUIRE( obs_rt );

    CHECK( xedra_rt->tasks.empty() );
    CHECK( mom_rt->tasks.empty() );
    CHECK( no_hope_rt->tasks.empty() );
    REQUIRE( afs_rt->tasks.size() == 1 );
    CHECK( afs_rt->tasks.front().handler_id == "__ccb_hook_task" );
    REQUIRE( ccb_rt->tasks.size() >= 2 );
    CHECK( count_ccb_hook_task( ccb_rt->tasks, "dda:character_needs.reset_dream_counter" ) == 1 );
    CHECK( count_ccb_hook_task( ccb_rt->tasks, "dda:refugee_factions.nunez_travel_to_tacoma" ) == 1 );
    CHECK( count_ccb_hook_task( ccb_rt->tasks, "dda:migration.world_guard_tick" ) == 0 );

    session.save_all();
    const std::string world_saved_before_fire = read_text_file( world_state_file );
    const std::string char_saved_before_fire = read_text_file( char_state_file );
    CHECK( world_saved_before_fire.find( "__ccb_hook_task" ) != std::string::npos );
    CHECK( char_saved_before_fire.find( "__ccb_hook_task" ) != std::string::npos );
    CHECK( world_saved_before_fire.find( "eoc:" ) == std::string::npos );
    CHECK( world_saved_before_fire.find( "eoc_glob:" ) == std::string::npos );
    CHECK( char_saved_before_fire.find( "eoc:" ) == std::string::npos );
    CHECK( char_saved_before_fire.find( "eoc_glob:" ) == std::string::npos );

    exec_lua_ok( *ccb_rt, R"lua(
        require("ccb").services.variables.set_global("dream_counter", 7)
    )lua" );

    calendar::turn += 2_turns;
    platform::runtime_process_character_recurring( player );
    platform::on_turn();
    CHECK( eval_lua_one<int>( *ccb_rt,
                              R"lua(return require("ccb").state.world.get("moonstruck_ticks", 0))lua" ) == 0 );

    calendar::turn += 3_turns;
    platform::runtime_process_character_recurring( player );
    platform::on_turn();
    CHECK( eval_lua_one<int>( *ccb_rt,
                              R"lua(return require("ccb").state.world.get("moonstruck_ticks", 0))lua" ) == 1 );
    CHECK( eval_lua_one<int>( *ccb_rt,
                              R"lua(return require("ccb").state.world.get("world_guard_ticks", 0))lua" ) == 0 );
    const diag_value *const updated_due =
        player.maybe_get_value( "__ccb_recurring_4654093412666838152" );
    REQUIRE( updated_due != nullptr );
    CHECK( updated_due->dbl() == 15.0 );

    player.set_value( "eoc_deact:EOC_PERK_MOONSTRUCK", "1" );
    calendar::turn += 10_turns;
    platform::runtime_process_character_recurring( player );
    platform::on_turn();

    CHECK( eval_lua_one<int>( *ccb_rt,
                              R"lua(return require("ccb").state.world.get("moonstruck_ticks", 0))lua" ) == 1 );
    CHECK( eval_lua_one<int>( *ccb_rt,
                              R"lua(return require("ccb").state.world.get("world_guard_ticks", 0))lua" ) == 0 );
    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local r = require("ccb").services.variables.get_global("dream_counter")
        return (r.ok and r.value.exists and tonumber(r.value.value)) or -1
    )lua" ) == 0.0 );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("afs_seen", false))lua" ) );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("afs_furn_x", -1))lua" ) == 10 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("afs_difficulty", -1))lua" ) == 3 );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("nunez_seen", false))lua" ) );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("nunez_arr_x", -1))lua" ) == 40 );
    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local ccb = require("ccb")
        local r = ccb.services.variables.get(ccb.services.creatures.avatar(), "counter_refugee_center_refugee_happiness")
        return (r.ok and r.value.exists and tonumber(r.value.value)) or -1
    )lua" ) == 1.0 );

    session.save_all();
    const std::string world_saved_after = read_text_file( world_state_file );
    const std::string char_saved_after = read_text_file( char_state_file );
    CHECK( world_saved_after.find( "eoc:" ) == std::string::npos );
    CHECK( world_saved_after.find( "eoc_glob:" ) == std::string::npos );
    CHECK( char_saved_after.find( "eoc:" ) == std::string::npos );
    CHECK( char_saved_after.find( "eoc_glob:" ) == std::string::npos );
}

#endif // CATA_ENABLE_LUA_PLATFORM
