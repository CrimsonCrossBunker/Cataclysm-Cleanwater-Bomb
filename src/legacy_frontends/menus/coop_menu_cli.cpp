#include "legacy_frontends/menus/coop_menu_flow.h"

#include <array>
#include <cstdint>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/worldfactory.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/get_version.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/main_menu_internal.h"
#include "legacy_frontends/mp_cli_startup.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_mod_compat.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_server.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

std::string trim_copy( const std::string &raw )
{
    const size_t first = raw.find_first_not_of( " \t\r\n" );
    if( first == std::string::npos ) {
        return std::string();
    }
    return raw.substr( first, raw.find_last_not_of( " \t\r\n" ) - first + 1 );
}

bool launch_new_char_in_world( const std::string &world_name, bool &start, int &sel2,
                               const std::function<bool()> &new_char_cb )
{
    const int ct = coop_pick_char_type();
    if( ct < 0 ) {
        return false;
    }
    main_menu_detail::queued_new_char_world() = world_name;
    on_out_of_scope clear_queued( []() {
        main_menu_detail::queued_new_char_world().clear();
    } );
    sel2 = ct;
    start = new_char_cb();
    if( !start ) {
        sel2 = 0;
        return false;
    }
    return true;
}

void run_cli_host_launch( const mp_cli::mp_cli_launch_config &cfg,
                          bool &start, bool &load_game, int &sel2,
                          const std::function<bool()> &new_char_cb,
                          const std::function<bool( const std::string & )> &load_char_cb )
{
    coop_profile profile = load_coop_profile();
    if( !cfg.player_name.empty() ) {
        profile.player_name = sanitize_player_name( cfg.player_name );
    }
    profile.host_port = cfg.port;
    if( cfg.host_players ) {
        profile.host_max_players = *cfg.host_players;
    }
    save_coop_profile( profile );
    set_coop_session_host_password( cfg.password );

    if( cfg.world_name.empty() ) {
        handle_coop_host_flow( start, load_game, sel2, new_char_cb, load_char_cb );
        return;
    }
    if( world_generator->has_world( cfg.world_name ) ) {
        if( !check_coop_world_reasons( cfg.world_name ) ) {
            cata_mp::mp_menu_cancel_host();
            return;
        }
        WORLD *w = world_generator->get_world( cfg.world_name );
        if( w != nullptr && !w->world_saves.empty() ) {
            start = load_char_cb( cfg.world_name );
            if( start ) {
                load_game = true;
            } else {
                cata_mp::mp_menu_cancel_host();
            }
            return;
        }
        if( !launch_new_char_in_world( cfg.world_name, start, sel2, new_char_cb ) ) {
            cata_mp::mp_menu_cancel_host();
        }
        return;
    }
    if( !world_generator->valid_worldname( cfg.world_name, true ) ) {
        notify_popup( "mp_cli::invalid_world",
                      string_format( _( "Invalid world name '%s'." ), cfg.world_name ) );
        handle_coop_host_flow( start, load_game, sel2, new_char_cb, load_char_cb );
        return;
    }
    WORLD *neww = world_generator->make_new_world(
                      cfg.world_name, world_generator->get_mod_manager().get_default_mods() );
    if( neww == nullptr || !check_coop_world_reasons( neww->world_name ) ) {
        cata_mp::mp_menu_cancel_host();
        return;
    }
    if( !launch_new_char_in_world( neww->world_name, start, sel2, new_char_cb ) ) {
        cata_mp::mp_menu_cancel_host();
    }
}

void run_cli_client_launch( const mp_cli::mp_cli_launch_config &cfg,
                            bool &start, bool &load_game, int &sel2, bool &abort_menu_loop,
                            const std::function<bool()> &new_char_cb,
                            const std::function<bool( const std::string & )> &load_char_cb )
{
    coop_profile profile = load_coop_profile();
    const std::string player_name = cfg.player_name.empty()
                                    ? profile.player_name
                                    : sanitize_player_name( cfg.player_name );
    if( !cfg.player_name.empty() ) {
        profile.player_name = player_name;
        save_coop_profile( profile );
    }
    set_coop_session_join_password( cfg.password );
    const std::vector<mod_id> mods = resolve_client_mod_ids( cfg.world_name );
    std::string err;
    if( !connect_coop_client( cfg.client_host, cfg.port, player_name, cfg.password, mods, err ) ) {
        std::cerr << err << '\n';
        notify_popup( "mp_cli::connect_error", err );
        mp_cli::mark_cli_launch_failed();
        abort_menu_loop = true;
        return;
    }
    cata_mp::mp_recent_hosts_remember( cfg.client_host, cfg.port, std::string() );
    run_client_character_select( start, load_game, sel2, new_char_cb, load_char_cb );
    if( !start ) {
        cancel_coop_client_join();
    }
}

} // namespace

std::vector<mod_id> resolve_client_mod_ids( const std::string &world_name )
{
    if( world_generator == nullptr ) {
        return {};
    }
    if( !world_name.empty() && world_generator->has_world( world_name ) ) {
        if( const WORLD *w = world_generator->get_world( world_name ) ) {
            return w->active_mod_order;
        }
    }
    return world_generator->get_mod_manager().get_default_mods();
}

std::string format_mp_reject_message( const std::string &code,
                                      const std::string &reason_or_error,
                                      const std::string &host,
                                      uint16_t port )
{
    std::string effective_code = code;
    if( effective_code.empty() && reason_or_error.find( "Timed out" ) != std::string::npos ) {
        effective_code = "timeout";
    }
    static const std::array<std::pair<const char *, const char *>, 9> labels = {{
            { "protocol_mismatch", translate_marker( "Protocol mismatch" ) },
            { "version_mismatch", translate_marker( "Version mismatch" ) },
            { "mod_mismatch", translate_marker( "Mod or load-order mismatch" ) },
            { "wrong_password", translate_marker( "Wrong server password" ) },
            { "world_mismatch", translate_marker( "World mismatch" ) },
            { "server_full", translate_marker( "Server is full" ) },
            { "invalid_credentials", translate_marker( "Invalid credentials" ) },
            { "duplicate_session", translate_marker( "Duplicate session" ) },
            { "timeout", translate_marker( "Connection timed out" ) }
        }
    };
    std::string label;
    for( const auto &entry : labels ) {
        if( effective_code == entry.first ) {
            label = _( entry.second );
            break;
        }
    }
    const std::string detail = reason_or_error.empty()
                               ? string_format( _( "Could not connect to %s:%d." ),
                                       host, static_cast<int>( port ) )
                               : reason_or_error;
    if( effective_code.empty() ) {
        return detail;
    }
    return label.empty()
           ? string_format( "[%s] %s", effective_code, detail )
           : string_format( "[%s] %s: %s", effective_code, label, detail );
}

bool parse_mp_host_port( const std::string &entered, std::string &host,
                         uint16_t &port, std::string &error_msg )
{
    port = 8080;
    const std::string trimmed = trim_copy( entered );
    bool explicit_port = false;
    if( !mp_cli::parse_client_endpoint( trimmed.c_str(), host, port, explicit_port ) ) {
        error_msg = string_format( _( "Invalid host or port in '%s'." ), entered );
        return false;
    }
    return true;
}

bool connect_coop_client( const std::string &host, uint16_t port,
                          const std::string &player_name,
                          const std::string &password,
                          const std::vector<mod_id> &mod_ids,
                          std::string &out_error )
{
    if( cata_mp::get_active_server() ) {
        out_error = _( "Stop hosting before joining another world." );
        return false;
    }
    cata_mp::client_connection *const client = cata_mp::current_client_connection();
    if( client == nullptr ) {
        out_error = _( "No active application session." );
        return false;
    }
    std::vector<std::string> mod_tokens;
    if( world_generator != nullptr ) {
        const mod_manager &mman = world_generator->get_mod_manager();
        const std::vector<mod_id> effective = mod_ids.empty() ? mman.get_default_mods() : mod_ids;
        mod_tokens = cata_mp::ordered_mod_tokens( mman, effective );
    }
    cata_mp::set_client_mode( true );
    const std::string effective_name = sanitize_player_name( player_name );
    if( !client->connect( host, port, effective_name, password, getVersionString(), mod_tokens ) ) {
        const std::string code = client->reject_code();
        const std::string reason = !client->disconnect_reason().empty()
                                   ? client->disconnect_reason()
                                   : cata_mp::client_connect_error();
        out_error = format_mp_reject_message( code, reason, host, port );
        cancel_coop_client_join();
        return false;
    }
    const std::string welcome = client->welcome();
    std::map<std::string, std::string> fields;
    cata_mp::read_handshake( welcome, fields );
    cata_mp::mp_set_client_host_world_name( fields["world"] );
    cata_mp::mp_set_client_host_player_name( fields["host_name"] );
    cata_mp::mp_store_pending_welcome( welcome );
    return true;
}

void handle_pending_cli_mp_launch( bool &start, bool &load_game, int &sel2,
                                   bool &abort_menu_loop,
                                   const std::function<bool()> &new_char_cb,
                                   const std::function<bool( const std::string & )> &load_char_cb )
{
    const std::optional<mp_cli::mp_cli_launch_config> pending = mp_cli::consume_pending_cli_launch();
    if( !pending ) {
        return;
    }
    if( pending->client_mode ) {
        run_cli_client_launch( *pending, start, load_game, sel2, abort_menu_loop,
                               new_char_cb, load_char_cb );
        return;
    }
    if( pending->host_mode ) {
        run_cli_host_launch( *pending, start, load_game, sel2, new_char_cb, load_char_cb );
    }
}

} // namespace ccb::legacy_frontends::menus
