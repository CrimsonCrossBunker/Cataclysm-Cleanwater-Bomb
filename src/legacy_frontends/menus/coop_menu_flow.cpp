#include "legacy_frontends/menus/coop_menu_flow.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <vector>

#include "domains/game/worldfactory.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/get_version.h"
#include "domains/systems/json.h"
#include "domains/systems/path_info.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/main_menu_internal.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_server.h"
#include "sim/prompts/prompt_types.h"

namespace ccb::legacy_frontends::menus
{
namespace
{
struct coop_session_passwords {
    std::string host_password;
    std::string join_password;
};
coop_session_passwords &session_passwords()
{
    static coop_session_passwords state;
    return state;
}
std::string &announced_host_key()
{
    static std::string key;
    return key;
}
cata_path coop_profile_path()
{
    return PATH_INFO::config_dir_path() / "mp_profile.json";
}
std::string trim_copy( const std::string &raw )
{
    const size_t first = raw.find_first_not_of( " \t\r\n" );
    if( first == std::string::npos ) {
        return std::string();
    }
    return raw.substr( first, raw.find_last_not_of( " \t\r\n" ) - first + 1 );
}
std::string world_compat_badge( const std::string &name )
{
    std::vector<std::string> blocks;
    std::vector<std::string> warns;
    if( cata_mp::mp_world_coop_block( name, blocks, warns ) ) {
        return std::string( _( " [BLOCKED]" ) );
    }
    if( !warns.empty() ) {
        return std::string( _( " [WARN]" ) );
    }
    return std::string( _( " [OK]" ) );
}

std::string pick_coop_world( const std::string &title, const std::vector<std::string> &wnames,
                             bool show_compat )
{
    std::vector<ccb::sim::prompts::PromptMenuOption> options;
    options.reserve( wnames.size() );
    for( size_t i = 0; i < wnames.size(); ++i ) {
        const std::string &name = wnames[i];
        const bool has_coop = cata_mp::mp_world_has_history( name );
        std::string display = name + ( has_coop ? cata_mp::mp_world_marker_badge( name )
                                       : std::string( "  (solo)" ) );
        if( show_compat ) {
            display += world_compat_badge( name );
        }
        options.emplace_back( static_cast<int>( i ), "world_" + std::to_string( i ), display, true );
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = title;
    cfg.allow_cancel = true;
    const int chosen = choose_menu( "coop_menu::pick_world", cfg, options );
    if( chosen < 0 || static_cast<size_t>( chosen ) >= wnames.size() ) {
        return std::string();
    }
    return wnames[chosen];
}

bool start_host_new_char_flow( bool &start, int &sel2,
                               const std::function<bool()> &new_char_cb )
{
    const bool any_worlds = !world_generator->get_all_worlds().empty();
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { 0, "existing", _( "Use existing world" ), any_worlds, 'e' },
        { 1, "create", _( "Create new world" ), true, 'n' }
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Co-op: world for new character" );
    if( !any_worlds ) {
        cfg.text = _( "No existing worlds yet — create a new one." );
    }
    cfg.allow_cancel = true;
    const int wflow_ret = choose_menu( "coop_menu::host_world_choice", cfg, options );
    if( wflow_ret < 0 ) {
        return false;
    }
    std::string created_world;
    if( wflow_ret == 1 ) {
        WORLD *neww = world_generator->make_new_world();
        if( neww == nullptr || !check_coop_world_reasons( neww->world_name ) ) {
            return false;
        }
        if( !confirm_yn( "coop_menu::host_new_world_confirm",
                         string_format( _( "World '%s' created.\n\nContinue to character creation?" ),
                                        neww->world_name ) ) ) {
            return false;
        }
        created_world = neww->world_name;
    }
    const int ct = coop_pick_char_type();
    if( ct < 0 ) {
        return false;
    }
    if( !created_world.empty() ) {
        main_menu_detail::queued_new_char_world() = created_world;
    }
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

bool start_host_load_world_flow( bool &start, bool &load_game,
                                 const std::function<bool( const std::string & )> &load_char_cb )
{
    std::vector<std::string> coop_w;
    std::vector<std::string> solo_w;
    for( const auto &kv : world_generator->get_all_worlds() ) {
        ( cata_mp::mp_world_has_history( kv.first ) ? coop_w : solo_w ).push_back( kv.first );
    }
    coop_w.insert( coop_w.end(), solo_w.begin(), solo_w.end() );
    if( coop_w.empty() ) {
        notify_popup( "coop_menu::no_worlds_to_load",
                      _( "No worlds to load.\n\nCreate one from Host > New character, or from World." ) );
        return false;
    }
    const std::string chosen_w = pick_coop_world( _( "Co-op: load saved world" ), coop_w, true );
    if( chosen_w.empty() || !check_coop_world_reasons( chosen_w ) ) {
        return false;
    }
    start = load_char_cb( chosen_w );
    if( start ) {
        load_game = true;
    }
    return start;
}

bool edit_host_config_option( int chosen, coop_profile &profile, std::string &password )
{
    if( chosen == 1 ) {
        if( const std::optional<int> p = prompt_int( "coop_menu::host_port",
                                         _( "Listen UDP Port (1–65535):" ), profile.host_port ) ) {
            if( *p >= 1 && *p <= 65535 ) {
                profile.host_port = static_cast<uint16_t>( *p );
                save_coop_profile( profile );
            } else {
                notify_popup( "coop_menu::bad_port", _( "Port must be between 1 and 65535." ) );
            }
        }
        return true;
    }
    if( chosen == 2 ) {
        ccb::sim::prompts::PromptTextInputConfig pw_cfg;
        pw_cfg.title = _( "Host password (blank for none):" );
        pw_cfg.default_value = password;
        pw_cfg.width = 36;
        if( const std::optional<std::string> pw = prompt_text( "coop_menu::host_password", pw_cfg ) ) {
            password = *pw;
            set_coop_session_host_password( password );
        }
        return true;
    }
    if( chosen == 3 ) {
        if( const std::optional<int> cap = prompt_int( "coop_menu::host_max_players",
                                           string_format( _( "Max Players (2–%d):" ), cata_mp::maximum_room_players ),
                                           profile.host_max_players ) ) {
            if( cata_mp::valid_room_size( *cap ) ) {
                profile.host_max_players = *cap;
                save_coop_profile( profile );
            } else {
                notify_popup( "coop_menu::bad_cap",
                              string_format( _( "Max players must be between 2 and %d." ), cata_mp::maximum_room_players ) );
            }
        }
        return true;
    }
    return false;
}

} // namespace

std::string sanitize_player_name( const std::string &raw )
{
    std::string cleaned = trim_copy( raw );
    if( cleaned.empty() ) {
        return std::string( "player2" );
    }
    if( cleaned.size() > 32 ) {
        cleaned.resize( 32 );
    }
    return cleaned;
}

int coop_pick_char_type()
{
    constexpr int ret_custom = 0;
    constexpr int ret_preset = 1;
    constexpr int ret_random = 2;
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { ret_custom, "custom", _( "Custom Character" ), true, 'c' },
        { ret_preset, "preset", _( "Preset Character" ), true, 'p' },
        { ret_random, "random", _( "Random Character" ), true, 'r' }
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = _( "Co-op: choose character" );
    cfg.allow_cancel = true;
    const int chosen = choose_menu( "coop_menu::pick_char_type", cfg, options );
    return ( chosen >= 0 && chosen <= 2 ) ? chosen : -1;
}
void cancel_coop_client_join()
{
    if( cata_mp::client_connection *const client = cata_mp::current_client_connection() ) {
        client->reset();
    }
    cata_mp::set_client_mode( false );
}
void run_client_character_select( bool &start, bool &load_game, int &sel2,
                                  const std::function<bool()> &new_char_cb,
                                  const std::function<bool( const std::string & )> &load_char_cb )
{
    std::vector<std::string> wnames;
    for( const auto &kv : world_generator->get_all_worlds() ) {
        if( !kv.second->world_saves.empty() ) {
            wnames.push_back( kv.first );
        }
    }
    const std::string host_world = cata_mp::mp_client_host_world_name();
    const std::string host_player = cata_mp::mp_client_host_player_name();
    const cata_mp::client_connection *conn = cata_mp::current_client_connection();
    const bool host_has_avatar = conn == nullptr || conn->host_has_avatar();
    const int max_players = conn != nullptr ? conn->max_players() : cata_mp::default_room_players;
    const bool resumed = conn != nullptr && conn->resumed();
    announce_coop_host( host_world, host_player, host_has_avatar, max_players, resumed );

    std::string join_title = _( "Co-op: choose your character" );
    if( !host_world.empty() ) {
        join_title = !host_has_avatar
                     ? string_format( _( "Dedicated Server: \"%s\"" ), host_world )
                     : ( host_player.empty()
                         ? string_format( _( "Joining \"%s\"" ), host_world )
                         : string_format( _( "Joining \"%s\" — %s's game" ), host_world, host_player ) );
    }
    constexpr int ret_new = 0;
    constexpr int ret_load = 1;
    const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
        { ret_new, "new_char", _( "New character" ), true, 'n' },
        { ret_load, "load_char", _( "Load existing character" ), !wnames.empty(), 'l' }
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.title = join_title;
    cfg.allow_cancel = true;
    const int chosen = choose_menu( "coop_menu::join_char_flow", cfg, options );
    if( chosen == ret_load ) {
        const std::string chosen_w = wnames.size() == 1 ? wnames[0]
                                     : pick_coop_world( join_title, wnames, false );
        if( !chosen_w.empty() ) {
            start = load_char_cb( chosen_w );
            if( start ) {
                load_game = true;
            }
        }
        return;
    }
    if( chosen != ret_new ) {
        return;
    }
    const int ct = coop_pick_char_type();
    if( ct < 0 ) {
        return;
    }
    if( !cata_mp::mp_ensure_client_scratch_world() ) {
        notify_popup( "coop_menu::scratch_world_fail", _( "Couldn't prepare a client scratch world." ) );
        return;
    }
    sel2 = ct;
    start = new_char_cb();
    if( !start ) {
        sel2 = 0;
    }
}
coop_profile load_coop_profile()
{
    coop_profile profile;
    read_from_file_optional_json( coop_profile_path(), [&]( const JsonValue & jv ) {
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        profile.player_name = sanitize_player_name( jo.get_string( "player_name", "player2" ) );
        const int port = jo.get_int( "host_port", 8080 );
        if( port >= 1 && port <= 65535 ) {
            profile.host_port = static_cast<uint16_t>( port );
        }
        const int max_p = jo.get_int( "host_max_players", cata_mp::default_room_players );
        if( cata_mp::valid_room_size( max_p ) ) {
            profile.host_max_players = max_p;
        }
    } );
    return profile;
}
void save_coop_profile( const coop_profile &profile )
{
    write_to_file( coop_profile_path(), [&]( std::ostream & fout ) {
        JsonOut jo( fout );
        jo.start_object();
        jo.member( "player_name", sanitize_player_name( profile.player_name ) );
        jo.member( "host_port", static_cast<int>( profile.host_port ) );
        jo.member( "host_max_players", profile.host_max_players );
        jo.end_object();
    }, "mp profile" );
}

std::string get_coop_session_host_password()
{
    return session_passwords().host_password;
}
void set_coop_session_host_password( const std::string &password )
{
    session_passwords().host_password = password;
}
std::string get_coop_session_join_password()
{
    return session_passwords().join_password;
}
void set_coop_session_join_password( const std::string &password )
{
    session_passwords().join_password = password;
}

bool check_coop_world_reasons( const std::string &chosen_w )
{
    std::vector<std::string> block_reasons;
    std::vector<std::string> warn_reasons;
    if( cata_mp::mp_world_coop_block( chosen_w, block_reasons, warn_reasons ) ) {
        std::string msg = _( "This world can't be hosted in co-op:" );
        for( const std::string &r : block_reasons ) {
            msg += "\n  - " + r;
        }
        msg += _( "\n\nPick a different world or create a new one." );
        notify_popup( "coop_menu::world_coop_blocked", msg );
        return false;
    }
    if( !warn_reasons.empty() ) {
        std::string msg = _( "This world may not work fully in co-op:" );
        for( const std::string &r : warn_reasons ) {
            msg += "\n  - " + r;
        }
        msg += _( "\n\nHost it anyway?" );
        if( !confirm_yn( "coop_menu::world_coop_warn", msg ) ) {
            return false;
        }
    }
    return true;
}
void announce_coop_host( const std::string &host_world, const std::string &host_player,
                         bool host_has_avatar, int max_players, bool resumed )
{
    if( host_world.empty() ) {
        return;
    }
    const std::string key = host_player + '@' + host_world +
                            ( host_has_avatar ? ":H" : ":D" );
    if( key == announced_host_key() ) {
        return;
    }
    announced_host_key() = key;
    const std::string mode_line = host_has_avatar
                                  ? ( host_player.empty() ? std::string( _( "Mode: Listen Host" ) )
                                      : string_format( _( "Mode: Listen Host (%s)" ), host_player ) )
                                  : std::string( _( "Mode: Dedicated Server (avatar-less host)" ) );
    const std::string resume_line = resumed ? _( "\nSession: Resuming saved character" ) :
                                    std::string();
    notify_popup( "coop_menu::announce_host",
                  string_format( _( "Connected to world \"%s\"\n%s\nCapacity: %d players | Mods: matched%s" ),
                                 host_world, mode_line, max_players, resume_line ) );
}
void handle_coop_host_flow( bool &start, bool &load_game, int &sel2,
                            const std::function<bool()> &new_char_cb,
                            const std::function<bool( const std::string & )> &load_char_cb )
{
    coop_profile profile = load_coop_profile();
    std::string password = get_coop_session_host_password();
    while( true ) {
        const std::string pw_disp = password.empty() ? _( "(none)" ) : _( "*** (set)" );
        const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
            { 1, "port", string_format( _( "Listen Port: %d" ), static_cast<int>( profile.host_port ) ), true, 'p' },
            { 2, "password", string_format( _( "Password: %s" ), pw_disp ), true, 'w' },
            { 3, "max_players", string_format( _( "Max Players: %d (2–%d)" ), profile.host_max_players, cata_mp::maximum_room_players ), true, 'm' },
            { 4, "start_new", _( "Start Hosting — New Character" ), true, 'n' },
            { 5, "start_load", _( "Start Hosting — Load Saved World" ), true, 'l' }
        };
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.title = _( "Co-op: Host Configuration" );
        cfg.allow_cancel = true;
        const int chosen = choose_menu( "coop_menu::host_config", cfg, options );
        if( edit_host_config_option( chosen, profile, password ) ) {
            continue;
        }
        if( chosen != 4 && chosen != 5 ) {
            cata_mp::mp_menu_cancel_host();
            return;
        }
        if( !cata_mp::mp_request_host_session( profile.host_port, password, getVersionString(),
                                               profile.host_max_players ) ) {
            notify_popup( "coop_menu::arm_failed", _( "Unable to arm co-op host session." ) );
            return;
        }
        const bool ok = ( chosen == 4 )
                        ? start_host_new_char_flow( start, sel2, new_char_cb )
                        : start_host_load_world_flow( start, load_game, load_char_cb );
        if( ok ) {
            return;
        }
        cata_mp::mp_menu_cancel_host();
    }
}

void handle_coop_join_flow( bool &start, bool &load_game, int &sel2,
                            const std::function<bool()> &new_char_cb,
                            const std::function<bool( const std::string & )> &load_char_cb )
{
    if( !cata_mp::mp_menu_join_session() ) {
        return;
    }
    run_client_character_select( start, load_game, sel2, new_char_cb, load_char_cb );
    if( !start ) {
        cancel_coop_client_join();
    }
}

} // namespace ccb::legacy_frontends::menus
