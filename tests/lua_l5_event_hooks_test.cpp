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
#include "domains/systems/global_vars.h"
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

constexpr int l5_test_avatar_id = 6201;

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

std::string read_text_file( const std::filesystem::path &path )
{
    std::ifstream in( path, std::ios::binary );
    REQUIRE( in.good() );
    std::ostringstream buf;
    buf << in.rdbuf();
    return buf.str();
}

void write_text_file( const std::filesystem::path &path, const std::string &content )
{
    std::filesystem::create_directories( path.parent_path() );
    std::ofstream out( path, std::ios::binary | std::ios::trunc );
    REQUIRE( out.good() );
    out << content;
    REQUIRE( out.good() );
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

platform::mod_source make_l5_mod(
    const platform_lua_test_directory &dir,
    const std::string &mod_id,
    const std::string &main_lua,
    const std::string &deps_lua = "" )
{
    dir.write( std::filesystem::u8path( "mod.lua" ),
               "local ccb = require(\"ccb\")\nreturn ccb.ModDefinition {\n"
               "    id = " + lua_quote( mod_id ) + ", name = " + lua_quote( mod_id ) +
               ", version = '0.1.0',\n    dependencies = { " + deps_lua + " },\n}\n" );
    dir.write( std::filesystem::u8path( "main.lua" ), main_lua );
    return platform::mod_source {
        mod_id,
        dir.root,
        dir.root / "main.lua",
        platform::mod_source_type::mod
    };
}

struct l5_world_session {
    platform_lua_test_directory temp;
    std::string old_savedir;
    WORLD *old_world = nullptr;
    time_point old_turn = calendar::turn_zero;
    std::shared_ptr<void> old_domain_slot;
    global_variables::impl_t old_globals;
    WORLD isolated_world;

    explicit l5_world_session( const std::string &suffix ) :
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
        ccb::domains::character::setID( get_avatar(), character_id( l5_test_avatar_id ), true );
        calendar::turn = calendar::turn_zero;
        Messages::clear_messages();
        PATH_INFO::set_savedir( temp.root.u8string() + "/" );
        world_generator->current_world = &isolated_world;
        g->runtime().set_current_world( &isolated_world );
        REQUIRE( std::filesystem::create_directory(
                     isolated_world.folder_path().get_unrelative_path() ) );
    }

    ~l5_world_session() {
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

    void boot( const std::vector<platform::mod_source> &sources, const bool new_game ) {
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

std::string build_l5_legacy_character_save_json()
{
    return R"json({
  "version": 1,
  "scope": "character",
  "mods": {
    "ccb": {
      "last_task_id": 3,
      "values": {},
      "tasks": [
        {
          "id": 1,
          "handler": "portal_storm_end_due",
          "due_turn": 5,
          "interval_turns": 0,
          "owner_mod_id": "ccb",
          "state_character_id": 6201,
          "actor_character_id": 6201,
          "payload_version": 1,
          "payload": {}
        },
        {
          "id": 2,
          "handler": "lixa_unfold_hallway",
          "due_turn": 5,
          "interval_turns": 0,
          "owner_mod_id": "ccb",
          "state_character_id": 6201,
          "actor_character_id": 6201,
          "payload_version": 1,
          "payload": {
            "stage": { "type": "integer", "value": 2 }
          }
        },
        {
          "id": 3,
          "handler": "finish_isherwood_wall",
          "due_turn": 5,
          "interval_turns": 0,
          "owner_mod_id": "ccb",
          "state_character_id": 6201,
          "actor_character_id": 6201,
          "payload_version": 1,
          "payload": {}
        }
      ]
    },
    "innawood": {
      "last_task_id": 1,
      "values": {},
      "tasks": [
        {
          "id": 1,
          "handler": "innawood_milder_portal_storms_due",
          "due_turn": 5,
          "interval_turns": 0,
          "owner_mod_id": "innawood",
          "state_character_id": 6201,
          "actor_character_id": 6201,
          "payload_version": 1,
          "payload": {}
        }
      ]
    }
  }
})json";
}

} // namespace

TEST_CASE( "lua_l5_event_hooks_cross_mod_override_and_wrap",
           "[lua][platform][hooks][l5]" )
{
    l5_world_session session( "l5_cross_mod" );
    const platform_lua_test_directory ccb_dir;
    const platform_lua_test_directory innawood_dir;
    const platform_lua_test_directory classic_dir;
    const platform_lua_test_directory observer_dir;

    const std::string dda_path = data_mod_dir( "dda" ).generic_u8string();
    const std::string inna_path = data_mod_dir( "innawood" ).generic_u8string();
    const std::string classic_path = data_mod_dir( "classic_zombies" ).generic_u8string();

    session.boot( {
        make_l5_mod( ccb_dir, "ccb",
                     "package.path = package.path .. ';' .. " + lua_quote( dda_path + "/?.lua" ) +
                     "\nrequire('portal_storm')\nrequire('portal_storm_cycle')\n"
                     "require('mission_construction')\n" ),
        make_l5_mod( innawood_dir, "innawood",
                     "package.path = package.path .. ';' .. " + lua_quote( inna_path + "/?.lua" ) +
                     "\nrequire('portal_storm_strength')\n",
                     "'ccb'" ),
        make_l5_mod( classic_dir, "classic_zombies",
                     "package.path = package.path .. ';' .. " + lua_quote( classic_path + "/?.lua" ) +
                     "\nrequire('portal_storm_cycle')\n",
                     "'ccb'" ),
        make_l5_mod( observer_dir, "l5_observer", R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")

hooks.wrap("dda:portal_storm.worsen", function(next_fn, p)
    local count = ccb.state.world.get("worsen_wrap_count", 0)
    ccb.state.world.set("worsen_wrap_count", count + 1)
    return next_fn(p)
end)

hooks.wrap("dda:portal_storm.stop", function(next_fn, p)
    ccb.state.world.set("stop_wrapped", true)
    ccb.state.world.set("stop_actor_valid", p ~= nil and p.actor ~= nil and p.actor:is_valid() or false)
    return next_fn(p)
end)

hooks.override("dda:mission_construction.finish_isherwood_wall", {
    run = function(p)
        ccb.state.world.set("isherwood_overridden", true)
        ccb.state.world.set("isherwood_actor_valid", p ~= nil and p.actor ~= nil and p.actor:is_valid() or false)
        ccb.services.variables.set_global("isherwood_wall_status", 42, { include_before = false })
        return true
    end,
})
)lua", "'ccb', 'innawood', 'classic_zombies'" ),
    }, true );

    const std::shared_ptr<platform::runtime> ccb_rt =
        platform::detail::find_active_runtime( "ccb" );
    const std::shared_ptr<platform::runtime> obs_rt =
        platform::detail::find_active_runtime( "l5_observer" );
    REQUIRE( ccb_rt );
    REQUIRE( obs_rt );

    exec_lua_ok( *obs_rt, R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")
local av = ccb.services.characters.avatar()

local info = hooks.provider_info("dda:mission_construction.finish_isherwood_wall")
assert(info ~= nil and info.run_owner_mod_id == "l5_observer")

hooks.call("dda:mission_construction.finish_isherwood_wall", { actor = av })
hooks.call("dda:portal_storm.worsen", { actor = av })
hooks.call("dda:portal_storm.end_due", { actor = av })

local interval = hooks.call("dda:portal_storm.cycle_interval", {})
assert(type(interval) == "number" and interval >= 10 * 24 * 3600 and interval <= 11 * 24 * 3600)
assert(hooks.call("dda:portal_storm.cycle", { actor = av }) == false)
)lua" );

    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("isherwood_overridden", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("isherwood_actor_valid", false))lua" ) );
    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local r = require("ccb").services.variables.get_global_number("isherwood_wall_status")
        return (r.ok and r.value.value) or -1
    )lua" ) == 42.0 );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("worsen_wrap_count", 0))lua" ) == 1 );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("stop_wrapped", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("stop_actor_valid", false))lua" ) );
}

TEST_CASE( "lua_l5_event_hooks_persistent_task_migration_round_trip",
           "[lua][platform][hooks][l5][persistence]" )
{
    l5_world_session session( "l5_task_mig" );
    const platform_lua_test_directory ccb_dir;
    const platform_lua_test_directory innawood_dir;
    const platform_lua_test_directory observer_dir;

    const std::string dda_path = data_mod_dir( "dda" ).generic_u8string();
    const std::string inna_path = data_mod_dir( "innawood" ).generic_u8string();

    const std::filesystem::path char_state_file =
        ( PATH_INFO::player_base_save_path( &g->runtime() ) + ".lua_platform.json" )
        .get_unrelative_path();
    write_text_file( char_state_file, build_l5_legacy_character_save_json() );

    get_globals().set_global_value( "cause_portal_storm", 1.0 );
    get_globals().set_global_value( "isherwood_wall_status", 0.0 );
    get_globals().set_global_value( "ps_min_woc", 0.0 );

    session.boot( {
        make_l5_mod( ccb_dir, "ccb",
                     "package.path = package.path .. ';' .. " + lua_quote( dda_path + "/?.lua" ) +
                     "\n" + R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")
require("migrations.task_handlers")
require("portal_storm")
require("mission_construction")

hooks.define {
    id = "dda:lixa_hallway.unfold_hallway",
    kind = "action",
    params = { actor = "character", stage = "integer" },
    run = function(p)
        local r = ccb.services.variables.set(p.actor, "LIXA_unfold_level", math.min(p.stage + 1, 6),
            { include_before = false })
        if not r.ok then error(r.error.message) end
        return true
    end,
}
)lua" ),
        make_l5_mod( innawood_dir, "innawood",
                     "package.path = package.path .. ';' .. " + lua_quote( inna_path + "/?.lua" ) +
                     "\nrequire('migrations.task_handlers')\nrequire('portal_storm_strength')\n",
                     "'ccb'" ),
        make_l5_mod( observer_dir, "l5_mig_observer", R"lua(
local ccb = require("ccb")
local hooks = require("ccb_hooks")

hooks.wrap("dda:portal_storm.end_due", function(next_fn, p)
    ccb.state.world.set("mig_portal_end_fired", true)
    ccb.state.world.set("mig_portal_end_actor", p ~= nil and p.actor ~= nil and p.actor:is_valid() or false)
    return next_fn(p)
end)

hooks.wrap("dda:lixa_hallway.unfold_hallway", function(next_fn, p)
    ccb.state.world.set("mig_lixa_fired", true)
    ccb.state.world.set("mig_lixa_actor", p ~= nil and p.actor ~= nil and p.actor:is_valid() or false)
    ccb.state.world.set("mig_lixa_stage", p and p.stage or -1)
    return next_fn(p)
end)

hooks.wrap("dda:mission_construction.finish_isherwood_wall", function(next_fn, p)
    ccb.state.world.set("mig_isherwood_fired", true)
    ccb.state.world.set("mig_isherwood_actor", p ~= nil and p.actor ~= nil and p.actor:is_valid() or false)
    return next_fn(p)
end)

hooks.wrap("innawood:portal_storm.milder_storms_due", function(next_fn, p)
    ccb.state.world.set("mig_innawood_fired", true)
    ccb.state.world.set("mig_innawood_actor", p ~= nil and p.actor ~= nil and p.actor:is_valid() or false)
    return next_fn(p)
end)
)lua", "'ccb', 'innawood'" ),
    }, false );

    for( const auto &msg : Messages::recent_messages( 50 ) ) {
        INFO( msg.second );
        CHECK( msg.second.find( "discarded" ) == std::string::npos );
        CHECK( msg.second.find( "missing handler" ) == std::string::npos );
    }

    const std::shared_ptr<platform::runtime> ccb_rt =
        platform::detail::find_active_runtime( "ccb" );
    const std::shared_ptr<platform::runtime> inna_rt =
        platform::detail::find_active_runtime( "innawood" );
    const std::shared_ptr<platform::runtime> obs_rt =
        platform::detail::find_active_runtime( "l5_mig_observer" );
    REQUIRE( ccb_rt );
    REQUIRE( inna_rt );
    REQUIRE( obs_rt );

    REQUIRE( ccb_rt->tasks.size() == 3 );
    CHECK( count_ccb_hook_task( ccb_rt->tasks, "dda:portal_storm.end_due" ) == 1 );
    CHECK( count_ccb_hook_task( ccb_rt->tasks, "dda:lixa_hallway.unfold_hallway" ) == 1 );
    CHECK( count_ccb_hook_task( ccb_rt->tasks, "dda:mission_construction.finish_isherwood_wall" ) == 1 );

    REQUIRE( inna_rt->tasks.size() == 1 );
    CHECK( count_ccb_hook_task( inna_rt->tasks, "innawood:portal_storm.milder_storms_due" ) == 1 );

    session.save_all();
    const std::string saved_before = read_text_file( char_state_file );
    CHECK( saved_before.find( "__ccb_hook_task" ) != std::string::npos );
    CHECK( saved_before.find( "\"portal_storm_end_due\"" ) == std::string::npos );
    CHECK( saved_before.find( "\"lixa_unfold_hallway\"" ) == std::string::npos );
    CHECK( saved_before.find( "\"finish_isherwood_wall\"" ) == std::string::npos );
    CHECK( saved_before.find( "\"innawood_milder_portal_storms_due\"" ) == std::string::npos );

    calendar::turn += 5_turns;
    platform::runtime_process_tasks();

    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("mig_portal_end_fired", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("mig_portal_end_actor", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("mig_lixa_fired", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("mig_lixa_actor", false))lua" ) );
    CHECK( eval_lua_one<int>( *obs_rt,
                              R"lua(return require("ccb").state.world.get("mig_lixa_stage", -1))lua" ) == 2 );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("mig_isherwood_fired", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("mig_isherwood_actor", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("mig_innawood_fired", false))lua" ) );
    CHECK( eval_lua_one<bool>( *obs_rt,
                               R"lua(return require("ccb").state.world.get("mig_innawood_actor", false))lua" ) );

    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local r = require("ccb").services.variables.get_global_number("cause_portal_storm")
        return (r.ok and r.value.value) or -1
    )lua" ) == 0.0 );
    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local ccb = require("ccb")
        local r = ccb.services.variables.get_number(ccb.services.characters.avatar(), "LIXA_unfold_level")
        return (r.ok and r.value.value) or -1
    )lua" ) == 3.0 );
    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local r = require("ccb").services.variables.get_global_number("isherwood_wall_status")
        return (r.ok and r.value.value) or -1
    )lua" ) == 1.0 );
    CHECK( eval_lua_one<double>( *ccb_rt, R"lua(
        local r = require("ccb").services.variables.get_global_number("ps_min_woc")
        return (r.ok and r.value.value) or -1
    )lua" ) == 45.0 * 86400.0 );
}

#endif // CATA_ENABLE_LUA_PLATFORM
