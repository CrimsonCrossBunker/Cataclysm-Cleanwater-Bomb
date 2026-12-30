#include "session/dedicated_server_config.h"

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string_view>
#include <utility>

namespace ccb::session
{
namespace
{
template<typename T>
bool parse_num( std::string_view s, T &out ) noexcept
{
    if( s.empty() ) {
        return false;
    }
    const auto [ptr, ec] = std::from_chars( s.data(), s.data() + s.size(), out );
    return ec == std::errc{} &&ptr == s.data() + s.size();
}
bool fail( std::string &err, const std::string &msg )
{
    err = msg;
    return false;
}

template<typename MemberT>
struct FieldSpec {
    const char *key;
    const char *key_alias;
    const char *flag;
    const char *flag_alias;
    MemberT DedicatedServerOptions::*member;
};

constexpr FieldSpec<std::string> kStrFields[] = {
    { "world", nullptr, "--world", nullptr, &DedicatedServerOptions::world },
    { "bind", "bind_ip", "--bind", nullptr, &DedicatedServerOptions::bind_ip },
    { "password", nullptr, "--password", nullptr, &DedicatedServerOptions::password },
    { "password_env", nullptr, "--password-env", nullptr, &DedicatedServerOptions::password_env },
    { "datadir", nullptr, "--datadir", nullptr, &DedicatedServerOptions::datadir },
    { "userdir", "user_dir", "--userdir", "--user-dir", &DedicatedServerOptions::userdir },
};

constexpr FieldSpec<int> kIntFields[] = {
    { "port", nullptr, "--port", nullptr, &DedicatedServerOptions::port },
    { "max_players", nullptr, "--max-players", "--host-players", &DedicatedServerOptions::max_players },
    { "tick_ms", nullptr, "--tick-ms", nullptr, &DedicatedServerOptions::tick_ms },
    { "autosave_minutes", nullptr, "--autosave-minutes", nullptr, &DedicatedServerOptions::autosave_minutes },
};

template<typename SpecT>
const SpecT *match_spec( const SpecT *arr, std::size_t n, std::string_view name, bool cli ) noexcept
{
    for( std::size_t i = 0; i < n; ++i ) {
        const char *a = cli ? arr[i].flag : arr[i].key;
        const char *b = cli ? arr[i].flag_alias : arr[i].key_alias;
        if( name == a || ( b != nullptr && name == b ) ) {
            return &arr[i];
        }
    }
    return nullptr;
}

bool assign_num( std::string_view name, std::string_view tok, bool cli,
                 DedicatedServerOptions &out, std::string &err )
{
    if( const auto *f = match_spec( kIntFields, std::size( kIntFields ), name, cli ) ) {
        return parse_num( tok, out.*( f->member ) ) ||
               fail( err, "Invalid " + std::string( name ) + ": " + std::string( tok ) );
    }
    auto set_opt = [&]( auto & opt ) {
        if( !cli && tok == "null" ) {
            return ( opt.reset(), true );
        }
        typename std::decay_t<decltype( opt )>::value_type val{};
        return parse_num( tok, val ) ? ( opt = val, true )
               : fail( err, "Invalid " + std::string( name ) + ": " + std::string( tok ) );
    };
    if( name == ( cli ? "--seed" : "seed" ) ) {
        return set_opt( out.seed );
    }
    if( name == ( cli ? "--max-uptime-ticks" : "max_uptime_ticks" ) ) {
        return set_opt( out.max_uptime_ticks );
    }
    if( name == ( cli ? "--exit-when-empty-after" : "exit_when_empty_after_sec" ) ||
        ( !cli && name == "exit_when_empty_after" ) ) {
        return set_opt( out.exit_when_empty_after_sec );
    }
    return fail( err, std::string( cli ? "Unknown option: " : "unknown server config field: " ) +
                 std::string( name ) );
}

struct JsonCursor {
    std::string_view s;
    std::size_t pos = 0;
    void skip_ws() noexcept {
        while( pos < s.size() && std::isspace( static_cast<unsigned char>( s[pos] ) ) != 0 ) {
            ++pos;
        }
    }
    bool consume( char c ) noexcept {
        skip_ws();
        return ( pos < s.size() && s[pos] == c ) ? ( ++pos, true ) : false;
    }
    bool match_lit( std::string_view lit ) noexcept {
        skip_ws();
        return s.compare( pos, lit.size(), lit ) == 0 ? ( pos += lit.size(), true ) : false;
    }
};

bool read_hex4( JsonCursor &cur, std::uint32_t &out, std::string &err )
{
    if( cur.pos + 4 > cur.s.size() ) {
        return fail( err, "unterminated \\uXXXX JSON escape" );
    }
    const char *p = cur.s.data() + cur.pos;
    const auto [end, ec] = std::from_chars( p, p + 4, out, 16 );
    cur.pos += 4;
    return ( ec == std::errc{} && end == p + 4 ) || fail( err, "invalid \\uXXXX JSON escape" );
}

void append_utf8( std::uint32_t cp, std::string &out )
{
    auto c8 = []( std::uint32_t v ) {
        return static_cast<char>( 0x80U | ( v & 0x3FU ) );
    };
    if( cp <= 0x7FU ) {
        out.push_back( static_cast<char>( cp ) );
    } else if( cp <= 0x7FFU ) {
        out.append( { static_cast<char>( 0xC0U | ( cp >> 6 ) ), c8( cp ) } );
    } else if( cp <= 0xFFFFU ) {
        out.append( { static_cast<char>( 0xE0U | ( cp >> 12 ) ), c8( cp >> 6 ), c8( cp ) } );
    } else {
        out.append( { static_cast<char>( 0xF0U | ( cp >> 18 ) ), c8( cp >> 12 ), c8( cp >> 6 ), c8( cp ) } );
    }
}

bool decode_json_escape( JsonCursor &cur, std::string &out, std::string &err )
{
    if( cur.pos >= cur.s.size() ) {
        return fail( err, "unterminated JSON string escape" );
    }
    const char esc = cur.s[cur.pos++];
    const std::size_t idx = std::string_view( "\"\\/bfnrt" ).find( esc );
    if( idx != std::string_view::npos ) {
        out.push_back( "\"\\/\b\f\n\r\t"[idx] );
        return true;
    }
    if( esc != 'u' ) {
        return fail( err, "unsupported JSON string escape" );
    }
    std::uint32_t cp = 0;
    if( !read_hex4( cur, cp, err ) ) {
        return false;
    }
    if( cp >= 0xDC00U && cp <= 0xDFFFU ) {
        return fail( err, "unpaired UTF-16 low surrogate in JSON string" );
    }
    if( cp >= 0xD800U && cp <= 0xDBFFU ) {
        std::uint32_t low = 0;
        if( cur.s.compare( cur.pos, 2, "\\u" ) != 0 || !( cur.pos += 2, read_hex4( cur, low, err ) ) ) {
            return err.empty() ? fail( err, "unpaired UTF-16 high surrogate in JSON string" ) : false;
        }
        if( low < 0xDC00U || low > 0xDFFFU ) {
            return fail( err, "invalid UTF-16 low surrogate in JSON string" );
        }
        cp = 0x10000U + ( ( ( cp - 0xD800U ) << 10 ) | ( low - 0xDC00U ) );
    }
    append_utf8( cp, out );
    return true;
}

bool read_json_str( JsonCursor &cur, std::string &out, std::string &err )
{
    if( !cur.consume( '"' ) ) {
        return fail( err, "expected JSON string" );
    }
    out.clear();
    while( cur.pos < cur.s.size() ) {
        const char c = cur.s[cur.pos++];
        if( c == '"' ) {
            return true;
        }
        if( c != '\\' ) {
            out.push_back( c );
        } else if( !decode_json_escape( cur, out, err ) ) {
            return false;
        }
    }
    return fail( err, "unterminated JSON string" );
}

std::string_view read_json_num( JsonCursor &cur, std::string &err )
{
    cur.skip_ws();
    const std::size_t start = cur.pos;
    if( cur.pos < cur.s.size() && cur.s[cur.pos] == '-' ) {
        ++cur.pos;
    }
    if( cur.pos >= cur.s.size() || std::isdigit( static_cast<unsigned char>( cur.s[cur.pos] ) ) == 0 ) {
        err = "expected JSON integer";
        return {};
    }
    while( cur.pos < cur.s.size() &&
           std::isdigit( static_cast<unsigned char>( cur.s[cur.pos] ) ) != 0 ) {
        ++cur.pos;
    }
    return cur.s.substr( start, cur.pos - start );
}

bool skip_json_val( JsonCursor &cur, std::string &err )
{
    cur.skip_ws();
    if( cur.pos >= cur.s.size() ) {
        return fail( err, "unexpected end of JSON" );
    }
    const char c = cur.s[cur.pos];
    if( c == '"' ) {
        std::string d;
        return read_json_str( cur, d, err );
    }
    if( c != '{' && c != '[' ) {
        return cur.match_lit( "null" ) || cur.match_lit( "true" ) || cur.match_lit( "false" ) ||
               !read_json_num( cur, err ).empty();
    }
    ++cur.pos;
    for( bool first = true; !cur.consume( c == '{' ? '}' : ']' ); first = false ) {
        std::string k;
        if( ( !first && !cur.consume( ',' ) ) ||
            ( c == '{' && ( !read_json_str( cur, k, err ) || !cur.consume( ':' ) ) ) ||
            !skip_json_val( cur, err ) ) {
            return err.empty() ? fail( err, "invalid JSON container" ) : false;
        }
    }
    return true;
}

bool apply_json_field( JsonCursor &cur, const std::string &key,
                       DedicatedServerOptions &out, std::string &err )
{
    if( key == "//" ) {
        return skip_json_val( cur, err );
    }
    if( key == "create_world" ) {
        if( cur.match_lit( "true" ) || cur.match_lit( "false" ) ) {
            out.create_world = ( cur.s[cur.pos - 1] == 'e' );
            return true;
        }
        return fail( err, "server config field 'create_world' must be a boolean" );
    }
    if( key == "mods" ) {
        if( !cur.consume( '[' ) ) {
            return fail( err, "server config field 'mods' must be an array" );
        }
        out.mods.clear();
        for( bool first = true; !cur.consume( ']' ); first = false ) {
            std::string m;
            if( ( !first && !cur.consume( ',' ) ) || !read_json_str( cur, m, err ) || m.empty() ) {
                return err.empty() ? fail( err, "invalid 'mods' entry in server config" ) : false;
            }
            out.mods.push_back( std::move( m ) );
        }
        return true;
    }
    if( const auto *sf = match_spec( kStrFields, std::size( kStrFields ), key, false ) ) {
        return read_json_str( cur, out.*( sf->member ), err );
    }
    const std::string_view tok = cur.match_lit( "null" ) ? "null" : read_json_num( cur, err );
    return !tok.empty() && assign_num( key, tok, false, out, err );
}

bool split_cli_flag( int argc, const char *const *argv, int &idx,
                     std::string_view &flag, std::string &val, std::string &err )
{
    const std::string_view raw( argv[idx] );
    const std::size_t eq = raw.find( '=' );
    if( eq != std::string_view::npos ) {
        flag = raw.substr( 0, eq );
        val = std::string( raw.substr( eq + 1 ) );
        return true;
    }
    flag = raw;
    if( idx + 1 >= argc ) {
        return fail( err, "Missing value for option: " + std::string( flag ) );
    }
    val = argv[++idx];
    return true;
}

bool prescan_and_load_config( int argc, const char *const *argv, DedicatedServerOptions &out,
                              bool &handled_early, std::string &err )
{
    handled_early = false;
    std::string cfg;
    for( int i = 1; i < argc; ++i ) {
        const std::string_view arg( argv[i] );
        if( arg == "--help" || arg == "-h" || arg == "--version" ) {
            ( arg == "--version" ? out.show_version : out.show_help ) = true;
            return ( handled_early = true, true );
        }
        if( arg == "--server-config" || arg.compare( 0, 16, "--server-config=" ) == 0 ) {
            std::string_view flag;
            if( !split_cli_flag( argc, argv, i, flag, cfg, err ) || cfg.empty() ) {
                return err.empty() ? fail( err, "Missing path for --server-config" ) : false;
            }
        }
    }
    if( cfg.empty() ) {
        return true;
    }
    std::ifstream ifs( cfg, std::ios::binary );
    if( !ifs.is_open() ) {
        return fail( err, "Failed to open --server-config file: " + cfg );
    }
    out.server_config_path = cfg;
    return load_dedicated_server_config_json(
               std::string( std::istreambuf_iterator<char>( ifs ), std::istreambuf_iterator<char>() ),
               out, err );
}

} // namespace

bool load_dedicated_server_config_json(
    const std::string &json_text, DedicatedServerOptions &out, std::string &err )
{
    err.clear();
    JsonCursor cur{ json_text, 0 };
    if( !cur.consume( '{' ) ) {
        return fail( err, "server config JSON root must be an object" );
    }
    for( bool first = true; !cur.consume( '}' ); first = false ) {
        std::string key;
        if( ( !first && !cur.consume( ',' ) ) || !read_json_str( cur, key, err ) ||
            !cur.consume( ':' ) || !apply_json_field( cur, key, out, err ) ) {
            return err.empty() ? fail( err, "invalid server config JSON entry" ) : false;
        }
    }
    cur.skip_ws();
    if( cur.pos != cur.s.size() ) {
        return fail( err, "unexpected trailing characters in server config JSON" );
    }
    return ( out.password.empty() || out.password_env.empty() ) ||
           fail( err, "server config JSON cannot specify both 'password' and 'password_env'" );
}

bool validate_dedicated_server_options( const DedicatedServerOptions &opts, std::string &err )
{
    err.clear();
    if( opts.show_help || opts.show_version ) {
        return true;
    }
    if( opts.world.empty() || opts.bind_ip.empty() ) {
        return fail( err, opts.world.empty() ? "--world must not be empty" : "--bind must not be empty" );
    }
    auto in_range = [&]( int v, int lo, int hi, const char *msg ) {
        return ( v >= lo && v <= hi ) || fail( err, msg );
    };
    return in_range( opts.port, 1, 65535, "--port must be in 1..65535" ) &&
           in_range( opts.max_players, 2, 32, "--max-players must be in 2..32" ) &&
           in_range( opts.tick_ms, 10, 250, "--tick-ms must be in 10..250" ) &&
           in_range( opts.autosave_minutes, 0, 1440, "--autosave-minutes must be in 0..1440" ) &&
           ( !opts.exit_when_empty_after_sec.has_value() || *opts.exit_when_empty_after_sec >= 0 ||
             fail( err, "--exit-when-empty-after must be >= 0" ) );
}

bool parse_dedicated_server_args(
    int argc, const char *const *argv, DedicatedServerOptions &out, std::string &err )
{
    err.clear();
    out = DedicatedServerOptions{};
    if( argc > 1 && argv == nullptr ) {
        return fail( err, "invalid null argv" );
    }
    bool handled_early = false;
    if( !prescan_and_load_config( argc, argv, out, handled_early, err ) || handled_early ) {
        return handled_early;
    }
    bool cli_pw = false;
    bool cli_pw_env = false;
    for( int i = 1; i < argc; ++i ) {
        const std::string_view arg( argv[i] );
        if( arg == "--server" || arg == "--create-world" ) {
            out.create_world = out.create_world || ( arg == "--create-world" );
            continue;
        }
        std::string_view flag;
        std::string val;
        if( !split_cli_flag( argc, argv, i, flag, val, err ) ) {
            return false;
        }
        if( flag == "--server-config" ) {
            continue;
        }
        if( flag == "--mods" ) {
            out.mods.clear();
            for( std::size_t s = 0, c = 0; !val.empty() && c != std::string::npos; s = c + 1 ) {
                c = val.find( ',', s );
                const std::string tok = val.substr( s, c - s );
                if( tok.empty() ) {
                    return fail( err, "Invalid --mods list: empty mod entry" );
                }
                out.mods.push_back( tok );
            }
        } else if( const auto *sf = match_spec( kStrFields, std::size( kStrFields ), flag, true ) ) {
            cli_pw = cli_pw || ( flag == "--password" );
            cli_pw_env = cli_pw_env || ( flag == "--password-env" );
            out.*( sf->member ) = std::move( val );
        } else if( !assign_num( flag, val, true, out, err ) ) {
            return false;
        }
    }
    if( cli_pw && cli_pw_env ) {
        return fail( err, "--password and --password-env cannot both be specified" );
    }
    if( cli_pw ) {
        out.password_env.clear();
    } else if( !out.password_env.empty() ) {
        const char *env_val = std::getenv( out.password_env.c_str() );
        if( env_val == nullptr ) {
            return fail( err, "Environment variable not set for --password-env: " + out.password_env );
        }
        out.password = env_val;
    }
    return validate_dedicated_server_options( out, err );
}

std::string dedicated_server_usage_text()
{
    return R"(Usage: ccb_server --world <name> [options]
  --world <name>                 World name to load or create (required)
  --create-world                 Create world if it does not exist
  --bind <ip> / --port <1..65535>  Bind IP (0.0.0.0) & UDP port (8080)
  --password <str>               Server password
  --password-env <VAR>           Read server password from env var
  --max-players <2..32>          Max players (alias: --host-players, default: 8)
  --seed <u64> / --mods <m1,m2>  World seed & comma-separated mod IDs
  --datadir <dir> / --userdir <dir>  Data / user directory (alias: --user-dir)
  --tick-ms <10..250> / --autosave-minutes <0..1440>  Tick ms (25) / autosave (5)
  --server-config <file>         JSON config loaded before CLI overrides
  --max-uptime-ticks <u64>       Exit cleanly after N ticks
  --exit-when-empty-after <sec>  Exit cleanly when empty for N seconds
  --server / --version / --help  Headless parity / version / help
)";
}

} // namespace ccb::session
