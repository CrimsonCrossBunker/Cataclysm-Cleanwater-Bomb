#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_internal.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/messages.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/coop_menu_flow.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/prompts/prompt_types.h"

namespace cata_mp
{
using namespace ccb::internal::mp_split;

namespace
{
std::string format_ping_label( int ping_ms )
{
    return ping_ms >= 0 ? ( std::to_string( ping_ms ) + "ms" ) : std::string( "--" );
}

std::string format_roster_row( const mp_roster_entry &entry )
{
    const std::string role = entry.is_host ? _( "[Host]" )
                             : ( entry.is_self ? _( "[You]" ) : _( "[Peer]" ) );
    const std::string state = entry.waiting_choice ? _( " (waiting)" )
                              : ( entry.ready ? _( " (ready)" ) : std::string() );
    const std::string hp = entry.hp_max > 0
                           ? string_format( "HP %d/%d", entry.hp_cur, entry.hp_max )
                           : std::string( "HP --" );
    return string_format( "%s %s — %s — ping %s%s",
                          role, entry.name.empty() ? std::string( "Player" ) : entry.name,
                          hp, format_ping_label( entry.ping_ms ), state );
}

void open_client_session_menu()
{
    const world_session &session = mp_session();
    const std::string addr = client_identity_scope();
    const std::string world_name = mp_client_host_world_name();
    const bool dedicated = !mp_client_host_has_avatar( session );
    const std::string host_desc = dedicated
                                  ? std::string( _( "Dedicated Server (avatar-less)" ) )
                                  : string_format( _( "Listen Host (%s)" ),
                                          mp_client_host_player_name().empty()
                                          ? std::string( "host" )
                                          : mp_client_host_player_name() );

    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.emplace_back( -10, "info_addr",
                          string_format( _( "Server: %s  |  World: %s" ),
                                         addr.empty() ? std::string( "<unknown>" ) : addr,
                                         world_name.empty() ? std::string( "<unknown>" ) : world_name ),
                          false );
    options.emplace_back( -11, "info_mode", string_format( _( "Mode: %s" ), host_desc ), false );
    options.emplace_back( -12, "roster_hdr", _( "--- Connected Players ---" ), false );
    options.back().is_header = true;

    const std::vector<mp_roster_entry> roster = mp_client_roster_snapshot( session );
    if( roster.empty() ) {
        options.emplace_back( -13, "roster_empty", _( "  (Waiting for roster sync…)" ), false );
    } else {
        int idx = 0;
        for( const mp_roster_entry &entry : roster ) {
            const int row_idx = idx++;
            options.emplace_back( 100 + row_idx, "peer_" + std::to_string( row_idx ),
                                  "  " + format_roster_row( entry ), false );
        }
    }
    constexpr int ret_disconnect = 1;
    options.emplace_back( ret_disconnect, "disconnect",
                          _( "Disconnect & Save (return to main menu)" ), true, 'd' );

    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Co-op Session (Client)" );
    cfg.allow_cancel = true;
    cfg.allow_disabled = true;
    const int chosen = ccb::legacy_frontends::menus::choose_menu(
                           "mp_gamestate::open_session_menu_client", cfg, options );
    if( chosen != ret_disconnect ) {
        return;
    }
    if( !ccb::legacy_frontends::menus::confirm_yn(
            "mp_gamestate::disconnect_client_session",
            _( "Save local map memory, notify server, and return to main menu?" ) ) ) {
        return;
    }
    if( g->save() ) {
        ccb::domains::game::finalize_avatar_quit( g->runtime(), QUIT_NOSAVED, true );
        mp_notify_session_ending();
    } else {
        add_msg( m_bad, _( "Could not save your exploration memory.  Retry before disconnecting." ) );
    }
}

void open_host_session_menu()
{
    const world_session &session = mp_session();
    const std::shared_ptr<server> srv = get_active_server();
    const uint16_t port = srv ? srv->port() : 8080;
    const int cap = srv ? srv->max_remote_players() : ( default_room_players - 1 );
    const std::vector<mp_roster_entry> roster = mp_get_roster_snapshot( session );

    std::vector<mp_roster_entry> kickable;
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.emplace_back( -10, "host_info",
                          string_format( _( "Hosting on port %d  |  Remote slots: %d/%d" ),
                                         static_cast<int>( port ),
                                         static_cast<int>( session.remote_players.size() ), cap ),
                          false );
    options.emplace_back( -11, "roster_hdr", _( "--- Connected Players (select peer to kick) ---" ),
                          false );
    options.back().is_header = true;

    for( const mp_roster_entry &entry : roster ) {
        if( entry.is_host ) {
            options.emplace_back( -12, "host_row", "  " + format_roster_row( entry ), false );
            continue;
        }
        const int retval = 100 + static_cast<int>( kickable.size() );
        kickable.push_back( entry );
        options.emplace_back( retval, "kick_" + std::to_string( entry.peer_id ),
                              "  " + format_roster_row( entry ) + _( "  [Kick]" ), true );
    }
    if( kickable.empty() ) {
        options.emplace_back( -13, "no_peers", _( "  (No remote players connected)" ), false );
    }
    constexpr int ret_close = 1;
    options.emplace_back( ret_close, "close_room", _( "Close room and continue solo" ), true, 's' );

    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Co-op Session (Host)" );
    cfg.allow_cancel = true;
    cfg.allow_disabled = true;
    const int chosen = ccb::legacy_frontends::menus::choose_menu(
                           "mp_gamestate::open_session_menu_host", cfg, options );
    if( chosen == ret_close ) {
        const std::string close_msg = _( "Save the world, disconnect the guests and continue solo?" );
        if( ccb::legacy_frontends::menus::confirm_yn( "mp_gamestate::close_host_session", close_msg ) &&
            mp_close_host_session() ) {
            add_msg( m_good, _( "Co-op room closed.  Continuing solo." ) );
        }
        return;
    }
    if( chosen >= 100 && static_cast<size_t>( chosen - 100 ) < kickable.size() ) {
        const mp_roster_entry &target = kickable[chosen - 100];
        const std::string kick_msg = string_format( _( "Kick %s from the co-op session?" ), target.name );
        if( ccb::legacy_frontends::menus::confirm_yn( "mp_gamestate::kick_peer", kick_msg ) &&
            mp_server_kick_peer( g->runtime(), target.peer_id, "Kicked by host" ) ) {
            add_msg( m_warning, _( "Kicked %s from the session." ), target.name );
            ensure_mp_hud();
        }
    }
}

void open_solo_to_host_menu()
{
    const ccb::legacy_frontends::menus::coop_profile profile =
        ccb::legacy_frontends::menus::load_coop_profile();
    constexpr int ret_open = 1;
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        {
            ret_open, "open_room",
            string_format( _( "Open this world to co-op (port %d, max %d players)" ),
                           static_cast<int>( profile.host_port ), profile.host_max_players ),
            true, 'h'
        }
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Co-op session" );
    cfg.allow_cancel = true;
    if( ccb::legacy_frontends::menus::choose_menu(
            "mp_gamestate::open_session_menu", cfg, options ) != ret_open ) {
        return;
    }
    const std::string &wn = world_generator->current_world->world_name;
    if( !ccb::legacy_frontends::menus::check_coop_world_reasons( wn ) ) {
        return;
    }
    if( mp_menu_start_host_session() ) {
        mp_start_pending_host();
        if( is_hosting() ) {
            mp_world_marker_update();
            ensure_mp_hud();
            const std::shared_ptr<server> srv = get_active_server();
            add_msg( m_good, _( "Co-op room open on port %d." ),
                     static_cast<int>( srv ? srv->port() : profile.host_port ) );
        }
    }
}

void pick_mod_source_world( std::string &selected_world_name )
{
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.emplace_back( 0, "default_mods", _( "Core defaults (standard CCB)" ), true, 'd' );
    std::vector<std::string> names;
    for( const auto &kv : world_generator->get_all_worlds() ) {
        names.push_back( kv.first );
        options.emplace_back( static_cast<int>( names.size() ), "world_" + kv.first,
                              string_format( _( "Match world: %s (%d mods)" ), kv.first,
                                             static_cast<int>( kv.second->active_mod_order.size() ) ),
                              true );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Co-op: client mod profile" );
    cfg.allow_cancel = true;
    const int chosen = ccb::legacy_frontends::menus::choose_menu(
                           "coop_menu::join_mod_profile", cfg, options );
    if( chosen == 0 ) {
        selected_world_name.clear();
    } else if( chosen > 0 && static_cast<size_t>( chosen - 1 ) < names.size() ) {
        selected_world_name = names[chosen - 1];
    }
}

bool attempt_join_endpoint( const std::string &host, uint16_t port,
                            const std::string &player_name, const std::string &password,
                            const std::vector<mod_id> &mod_ids, const std::string &label_in,
                            bool ask_label )
{
    std::string err;
    if( !ccb::legacy_frontends::menus::connect_coop_client(
            host, port, player_name, password, mod_ids, err ) ) {
        ccb::legacy_frontends::menus::notify_popup(
            "mp_gamestate::join_session_connect_error", err );
        return false;
    }
    std::string label_out = label_in;
    if( ask_label && label_in.empty() ) {
        ccb::sim::prompts::PromptTextInputConfig label_cfg;
        label_cfg.title = _( "Save as (optional label, e.g. 'Home Server' — blank to skip)" );
        label_cfg.width = 36;
        label_out = ccb::legacy_frontends::menus::prompt_text(
                        "mp_gamestate::join_session_label", label_cfg ).value_or( std::string() );
    }
    mp_recent_hosts_remember( host, port, label_out );
    return true;
}
} // namespace

void mp_open_chat()
{
    mp_log( "[cdda-mp] mp_open_chat: ENTER hosting=" + std::string( is_hosting() ? "1" : "0" ) +
            " remote_connected=" + std::string( !mp_session().remote_players.empty() ? "1" : "0" ) +
            " client_mode=" + std::string( is_client_mode() ? "1" : "0" ) );
    if( !is_hosting() && !is_client_mode() ) {
        add_msg( m_warning, _( "Not in an active co-op session." ) );
        return;
    }
    ccb::sim::prompts::PromptTextInputConfig chat_cfg;
    chat_cfg.title = _( "Co-op chat: " );
    chat_cfg.width = 60;
    std::string text = ccb::legacy_frontends::menus::prompt_text(
                           "mp_gamestate::open_chat", chat_cfg ).value_or( std::string() );
    const size_t a = text.find_first_not_of( " \t" ); // NOLINT(cata-text-style)
    if( a == std::string::npos ) {
        return;
    }
    text = text.substr( a, text.find_last_not_of( " \t" ) - a + 1 ); // NOLINT(cata-text-style)
    if( text.size() > 256 ) {
        text = text.substr( 0, 256 );
    }
    const bool host = is_hosting();
    const std::string from = get_avatar().get_name();
    const std::string js = R"({"type":"chat","from":")" + json_escape_str( from ) +
                           R"(","text":")" + json_escape_str( text ) +
                           R"(","host":)" + ( host ? "true" : "false" ) + "}";
    if( host ) {
        if( std::shared_ptr<server> srv = get_active_server() ) {
            srv->post_broadcast( js + "\n" );
        }
    } else {
        client_send( js );
    }
    if( host ) {
        mp_chat_display( _( "You" ), text, true );
    }
}

void mp_open_session_menu()
{
    if( is_server_mode() || g->sim_world().uquit != QUIT_NO ) {
        return;
    }
    if( is_client_mode() ) {
        open_client_session_menu();
        return;
    }
    if( !world_generator || !world_generator->current_world ) {
        return;
    }
    if( is_host_mode() ) {
        open_host_session_menu();
    } else {
        open_solo_to_host_menu();
    }
}

bool mp_load_promote_prompt( const std::string &worldname )
{
    if( !mp_world_has_history( worldname ) ) {
        return true;
    }
    if( is_host_mode() || is_client_mode() ) {
        return true;
    }
    constexpr int ret_solo = 1;
    constexpr int ret_host = 2;
    constexpr int ret_cancel = 3;
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { ret_solo, "solo", _( "Load solo" ), true, 's' },
        { ret_host, "host", _( "Arm Host (co-op)" ), true, 'h' },
        { ret_cancel, "cancel", _( "Cancel" ), true, 'q' }
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "This world has co-op history" );
    cfg.text = _( "Load as solo, or arm Host so your partner can Join?" );
    cfg.allow_cancel = true;
    const int chosen_ret = ccb::legacy_frontends::menus::choose_menu(
                               "mp_gamestate::load_promote_prompt", cfg, options );
    if( chosen_ret == ret_solo ) {
        mp_log( "[cdda-mp] promote-prompt: solo for " + worldname );
        return true;
    }
    if( chosen_ret == ret_host ) {
        mp_log( "[cdda-mp] promote-prompt: arm host for " + worldname );
        mp_menu_start_host_session();
        return true;
    }
    mp_log( "[cdda-mp] promote-prompt: cancel for " + worldname + " (ret=" + std::to_string(
                chosen_ret ) + ")" );
    return false;
}

bool mp_menu_join_session()
{
    if( is_client_mode() ) {
        return true;
    }
    ccb::legacy_frontends::menus::coop_profile profile =
        ccb::legacy_frontends::menus::load_coop_profile();
    std::string password = ccb::legacy_frontends::menus::get_coop_session_join_password();
    std::string mod_world;

    while( true ) {
        const std::vector<mp_recent_host> recent = mp_recent_hosts_load();
        std::vector<ccb::sim::prompts::PromptMenuOption> options;
        options.emplace_back( -2, "player_name",
                              string_format( _( "Player Name: %s" ), profile.player_name ), true, 'p' );
        options.emplace_back( -3, "password",
                              string_format( _( "Password: %s" ), password.empty() ? _( "(none)" ) : _( "*** (set)" ) ),
                              true, 'w' );
        options.emplace_back( -4, "mods",
                              string_format( _( "Mods: %s" ), mod_world.empty() ? _( "Core defaults" ) : mod_world ),
                              true, 'm' );
        const int new_addr_idx = static_cast<int>( recent.size() );
        for( size_t i = 0; i < recent.size(); ++i ) {
            std::string display = recent[i].host + ":" + std::to_string( recent[i].port );
            if( !recent[i].label.empty() ) {
                display = recent[i].label + "  —  " + display;
            }
            options.emplace_back( static_cast<int>( i ), "recent_" + std::to_string( i ), display, true );
        }
        options.emplace_back( new_addr_idx, "new_address", _( "Enter address (host:port)…" ), true, 'n' );
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.title = _( "Co-op: Join Session" );
        cfg.allow_cancel = true;
        const int chosen = ccb::legacy_frontends::menus::choose_menu(
                               "mp_gamestate::join_session_recent", cfg, options );
        if( chosen == -2 ) {
            ccb::sim::prompts::PromptTextInputConfig name_cfg;
            name_cfg.title = _( "Co-op player name:" );
            name_cfg.default_value = profile.player_name;
            name_cfg.width = 32;
            if( const std::optional<std::string> nm = ccb::legacy_frontends::menus::prompt_text(
                        "coop_menu::join_player_name", name_cfg ) ) {
                profile.player_name = ccb::legacy_frontends::menus::sanitize_player_name( *nm );
                ccb::legacy_frontends::menus::save_coop_profile( profile );
            }
            continue;
        }
        if( chosen == -3 ) {
            ccb::sim::prompts::PromptTextInputConfig pw_cfg;
            pw_cfg.title = _( "Server password (blank for none):" );
            pw_cfg.default_value = password;
            pw_cfg.width = 36;
            if( const std::optional<std::string> pw = ccb::legacy_frontends::menus::prompt_text(
                        "coop_menu::join_password", pw_cfg ) ) {
                password = *pw;
                ccb::legacy_frontends::menus::set_coop_session_join_password( password );
            }
            continue;
        }
        if( chosen == -4 ) {
            pick_mod_source_world( mod_world );
            continue;
        }
        if( chosen < 0 || chosen > new_addr_idx ) {
            return false;
        }
        std::string host;
        uint16_t port = 8080;
        std::string label_in;
        bool ask_label = false;
        if( chosen < static_cast<int>( recent.size() ) ) {
            host = recent[chosen].host;
            port = recent[chosen].port;
            label_in = recent[chosen].label;
        } else {
            ccb::sim::prompts::PromptTextInputConfig addr_cfg;
            addr_cfg.title = _( "Host address (e.g. 192.168.1.5 or 127.0.0.1:8080)" );
            addr_cfg.width = 44;
            const std::string entered = ccb::legacy_frontends::menus::prompt_text(
                                            "mp_gamestate::join_session_address", addr_cfg ).value_or( std::string() );
            std::string parse_err;
            if( entered.empty() ) {
                continue;
            }
            if( !ccb::legacy_frontends::menus::parse_mp_host_port( entered, host, port, parse_err ) ) {
                ccb::legacy_frontends::menus::notify_popup( "mp_gamestate::invalid_port", parse_err );
                continue;
            }
            ask_label = true;
        }
        if( attempt_join_endpoint( host, port, profile.player_name, password,
                                   ccb::legacy_frontends::menus::resolve_client_mod_ids( mod_world ),
                                   label_in, ask_label ) ) {
            return true;
        }
    }
}

} // namespace cata_mp
