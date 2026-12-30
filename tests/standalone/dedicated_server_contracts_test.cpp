#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "session/dedicated_server_config.h"

namespace
{

using ccb::session::DedicatedServerOptions;
using ccb::session::dedicated_server_usage_text;
using ccb::session::load_dedicated_server_config_json;
using ccb::session::parse_dedicated_server_args;
using ccb::session::validate_dedicated_server_options;

bool parse_vec( const std::vector<std::string> &args, DedicatedServerOptions &out,
                std::string &err )
{
    std::vector<const char *> argv;
    argv.reserve( args.size() + 1 );
    argv.push_back( "ccb_server" );
    for( const std::string &a : args ) {
        argv.push_back( a.c_str() );
    }
    return parse_dedicated_server_args( static_cast<int>( argv.size() ), argv.data(), out, err );
}

struct ScopedEnvVar {
    std::string name;
    explicit ScopedEnvVar( std::string key, const char *val ) : name( std::move( key ) ) {
#if defined(_WIN32)
        _putenv_s( name.c_str(), val != nullptr ? val : "" );
#else
        if( val != nullptr ) {
            setenv( name.c_str(), val, 1 );
        } else {
            unsetenv( name.c_str() );
        }
#endif
    }
    ~ScopedEnvVar() {
#if defined(_WIN32)
        _putenv_s( name.c_str(), "" );
#else
        unsetenv( name.c_str() );
#endif
    }
};

void test_defaults_and_usage()
{
    const DedicatedServerOptions defaults;
    assert( defaults.world.empty() );
    assert( !defaults.create_world );
    assert( defaults.bind_ip == "0.0.0.0" );
    assert( defaults.port == 8080 );
    assert( defaults.max_players == 8 );
    assert( defaults.tick_ms == 25 );
    assert( defaults.autosave_minutes == 5 );
    assert( !defaults.seed.has_value() );
    assert( !defaults.max_uptime_ticks.has_value() );
    assert( !defaults.exit_when_empty_after_sec.has_value() );

    const std::string usage = dedicated_server_usage_text();
    for( const char *tok : {
             "--world", "--create-world", "--bind", "--port", "--password",
             "--password-env", "--max-players", "--host-players", "--seed",
             "--mods", "--datadir", "--userdir", "--user-dir", "--tick-ms",
             "--autosave-minutes", "--server-config", "--max-uptime-ticks",
             "--exit-when-empty-after", "--version", "--help"
         } ) {
        assert( usage.find( tok ) != std::string::npos );
    }
}

void test_all_cli_flags_and_aliases()
{
    DedicatedServerOptions opts;
    std::string err;

    assert( parse_vec( { "--help" }, opts, err ) );
    assert( opts.show_help && !opts.show_version );
    assert( parse_vec( { "-h" }, opts, err ) );
    assert( opts.show_help );
    assert( parse_vec( { "--version" }, opts, err ) );
    assert( opts.show_version && !opts.show_help );

    assert( parse_vec( {
        "--server", "--world", "alpha", "--create-world",
        "--bind=127.0.0.1", "--port", "9090", "--password=pw123",
        "--host-players", "16", "--seed=4242", "--mods", "ccb,no_npc_food",
        "--datadir", "data", "--user-dir", "/tmp/srv_user",
        "--tick-ms=50", "--autosave-minutes", "12",
        "--max-uptime-ticks", "100", "--exit-when-empty-after=30"
    }, opts, err ) );
    assert( err.empty() );
    assert( opts.world == "alpha" );
    assert( opts.create_world );
    assert( opts.bind_ip == "127.0.0.1" );
    assert( opts.port == 9090 );
    assert( opts.password == "pw123" );
    assert( opts.max_players == 16 );
    assert( opts.seed == 4242ULL );
    assert( opts.mods == ( std::vector<std::string> { "ccb", "no_npc_food" } ) );
    assert( opts.datadir == "data" );
    assert( opts.userdir == "/tmp/srv_user" );
    assert( opts.tick_ms == 50 );
    assert( opts.autosave_minutes == 12 );
    assert( opts.max_uptime_ticks == 100ULL );
    assert( opts.exit_when_empty_after_sec == 30 );

    const ScopedEnvVar env_guard( "CCB_TEST_SERVER_PW", "from_env_pw" );
    assert( parse_vec( {
        "--world=beta", "--password-env", "CCB_TEST_SERVER_PW",
        "--max-players=32", "--userdir", "/tmp/u2"
    }, opts, err ) );
    assert( opts.password == "from_env_pw" );
    assert( opts.max_players == 32 );
    assert( opts.userdir == "/tmp/u2" );
}

void test_server_config_json_and_cli_precedence()
{
    const std::filesystem::path cfg_path =
        std::filesystem::temp_directory_path() / "ccb_dedicated_server_contracts_cfg.json";
    {
        std::ofstream ofs( cfg_path, std::ios::binary );
        ofs << R"({
            "//": "test config",
            "world": "cfg_world",
            "create_world": true,
            "bind_ip": "::1",
            "port": 7777,
            "password_env": "CCB_TEST_CFG_PW",
            "max_players": 12,
            "seed": 999,
            "mods": ["ccb", "StatsThroughSkills"],
            "datadir": "cfg_data",
            "user_dir": "cfg_user",
            "tick_ms": 40,
            "autosave_minutes": 10,
            "max_uptime_ticks": 500,
            "exit_when_empty_after_sec": 60
        })";
    }
    struct Cleanup {
        std::filesystem::path p;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove( p, ec );
        }
    } cleanup{ cfg_path };

    const ScopedEnvVar env_guard( "CCB_TEST_CFG_PW", "cfg_secret" );
    DedicatedServerOptions opts;
    std::string err;
    assert( parse_vec( { "--server-config", cfg_path.string() }, opts, err ) );
    assert( opts.server_config_path == cfg_path.string() );
    assert( opts.world == "cfg_world" );
    assert( opts.create_world );
    assert( opts.bind_ip == "::1" );
    assert( opts.port == 7777 );
    assert( opts.password == "cfg_secret" );
    assert( opts.max_players == 12 );
    assert( opts.seed == 999ULL );
    assert( opts.mods == ( std::vector<std::string> { "ccb", "StatsThroughSkills" } ) );
    assert( opts.datadir == "cfg_data" );
    assert( opts.userdir == "cfg_user" );
    assert( opts.tick_ms == 40 );
    assert( opts.autosave_minutes == 10 );
    assert( opts.max_uptime_ticks == 500ULL );
    assert( opts.exit_when_empty_after_sec == 60 );

    assert( parse_vec( {
        "--server-config=" + cfg_path.string(),
        "--port", "8181", "--max-players", "20", "--password", "cli_pw",
        "--mods", "ccb"
    }, opts, err ) );
    assert( opts.port == 8181 );
    assert( opts.max_players == 20 );
    assert( opts.password == "cli_pw" );
    assert( opts.password_env.empty() );
    assert( opts.mods == ( std::vector<std::string> { "ccb" } ) );

    DedicatedServerOptions json_only;
    json_only.seed = 123;
    assert( load_dedicated_server_config_json(
                R"({"world":"w","seed":null,"exit_when_empty_after":15})", json_only, err ) );
    assert( !json_only.seed.has_value() );
    assert( json_only.exit_when_empty_after_sec == 15 );
    assert( !load_dedicated_server_config_json(
                R"({"world":"w","password":"a","password_env":"B"})", json_only, err ) );
    assert( !load_dedicated_server_config_json(
                R"({"world":"w","unknown_key":1})", json_only, err ) );
    assert( !load_dedicated_server_config_json( R"({"world":"w"} trailing)", json_only, err ) );
}

void test_json_string_escapes_and_surrogates()
{
    DedicatedServerOptions opts;
    std::string err;
    assert( load_dedicated_server_config_json(
                R"({"world":"w\b\f\u0041\uD83D\uDE00"})", opts, err ) );
    assert( opts.world == "w\b\fA\xF0\x9F\x98\x80" );

    for( const char *bad : {
             R"({"world":"\uD83D"})",
             R"({"world":"\uD83Dabc"})",
             R"({"world":"\uD83D\u0041"})",
             R"({"world":"\uDE00"})",
             R"({"world":"\u12"})",
             R"({"world":"\uZZZZ"})",
         } ) {
        err.clear();
        assert( !load_dedicated_server_config_json( bad, opts, err ) );
        assert( !err.empty() );
    }
}

void test_bounds_and_validation_rejections()
{
    const std::vector<std::vector<std::string>> bad_invocations = {
        {},
        { "--world", "" },
        { "--world", "w", "--bind", "" },
        { "--world", "w", "--port", "0" },
        { "--world", "w", "--port", "65536" },
        { "--world", "w", "--port", "abc" },
        { "--world", "w", "--max-players", "1" },
        { "--world", "w", "--max-players", "33" },
        { "--world", "w", "--host-players", "1" },
        { "--world", "w", "--tick-ms", "9" },
        { "--world", "w", "--tick-ms", "251" },
        { "--world", "w", "--autosave-minutes", "-1" },
        { "--world", "w", "--autosave-minutes", "1441" },
        { "--world", "w", "--exit-when-empty-after", "-1" },
        { "--world", "w", "--password", "a", "--password-env", "HOME" },
        { "--world", "w", "--password-env", "CCB_DEFINITELY_UNSET_VAR_XYZ" },
        { "--world", "w", "--mods", "ccb,,no_npc_food" },
        { "--world", "w", "--unknown-flag", "1" },
        { "--world" },
        { "--server-config", "/nonexistent/ccb_missing_server_cfg.json" },
    };
    for( const auto &args : bad_invocations ) {
        DedicatedServerOptions opts;
        std::string err;
        assert( !parse_vec( args, opts, err ) );
        assert( !err.empty() );
    }

    DedicatedServerOptions manual;
    manual.world = "w";
    manual.port = 0;
    std::string err;
    assert( !validate_dedicated_server_options( manual, err ) );
    assert( !err.empty() );
}

} // namespace

int main()
{
    test_defaults_and_usage();
    test_all_cli_flags_and_aliases();
    test_server_config_json_and_cli_precedence();
    test_json_string_escapes_and_surrogates();
    test_bounds_and_validation_rejections();
    return 0;
}
