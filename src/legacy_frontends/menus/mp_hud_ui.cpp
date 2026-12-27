#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_internal.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/display.h"
#include "domains/npc/npc.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/character/sleep.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"

namespace cata_mp
{
using namespace ccb::internal::mp_split;

namespace
{
constexpr size_t MP_CHAT_OVERLAY_MAX = 3;
constexpr int MAX_HUD_PEER_ROWS = 5;

struct hud_roster_view {
    bool dedicated_server = false;
    bool hosting = false;
    uint16_t host_port = 0;
    std::string server_world;
    int self_ping_ms = -1;
    int total_players = 0;
    std::vector<mp_roster_entry> peers;
};

int mp_chat_overlay_count()
{
    return static_cast<int>( std::min( mp_session().presentation.mp_chat_overlay.size(),
                                       MP_CHAT_OVERLAY_MAX ) );
}

bool mp_turn_show_green()
{
    const player_activity &pact = get_avatar().mind().activity;
    const bool in_wait_act = is_wait_activity( pact.id().str() );
    const bool client_blocked = is_client_mode() && mp_session().client_turn.client_waiting_for_ack;
    const bool go = get_avatar().get_moves() > 0 && !in_wait_act &&
                    !mp_session().host_waiting_for_clients && !client_blocked;
    const auto now = std::chrono::steady_clock::now();
    if( go ) {
        mp_session().presentation.mp_last_go_time = now;
    }
    const auto since_go = std::chrono::duration_cast<std::chrono::milliseconds>(
                              now - mp_session().presentation.mp_last_go_time ).count();
    return !in_wait_act && ( go || since_go < 400 );
}

mp_roster_entry make_legacy_host_fallback_entry( const npc *partner )
{
    const peer_observation &obs = mp_partner_observation();
    mp_roster_entry entry;
    entry.name = partner != nullptr ? partner->identity().name : obs.partner_name_cached;
    if( entry.name.empty() ) {
        entry.name = "Partner";
    }
    if( partner != nullptr ) {
        entry.move_mode = partner->body_state().move_mode.str();
    }
    entry.morale = obs.partner_morale;
    entry.hp_cur = obs.partner_hp_cur;
    entry.hp_max = obs.partner_hp_max;
    entry.activity = obs.partner_activity;
    entry.activity_pct = obs.partner_activity_pct;
    entry.ping_ms = obs.partner_ping_ms;
    entry.is_host = true;
    return entry;
}

hud_roster_view collect_hud_roster( const world_session &session )
{
    hud_roster_view view;
    if( is_hosting( session ) ) {
        view.hosting = true;
        if( const std::shared_ptr<server> srv = get_active_server( session ) ) {
            view.host_port = srv->port();
        }
        const std::vector<mp_roster_entry> snap = mp_get_roster_snapshot( session );
        view.total_players = static_cast<int>( snap.size() );
        for( const mp_roster_entry &entry : snap ) {
            if( !entry.is_host && !entry.is_self ) {
                view.peers.push_back( entry );
            }
        }
        return view;
    }
    view.dedicated_server = !mp_client_host_has_avatar( session );
    view.server_world = session.admission.client_host_world_name;
    const std::vector<mp_roster_entry> snap = mp_client_roster_snapshot( session );
    view.total_players = static_cast<int>( snap.size() );
    for( const mp_roster_entry &entry : snap ) {
        if( entry.is_self ) {
            view.self_ping_ms = entry.ping_ms;
        } else {
            view.peers.push_back( entry );
        }
    }
    if( snap.empty() && !view.dedicated_server && session.world() != nullptr ) {
        if( const npc *partner = mp_host_view_actor( *session.world() ) ) {
            view.peers.push_back( make_legacy_host_fallback_entry( partner ) );
            view.total_players = 2;
        } else if( !mp_partner_observation().partner_name_cached.empty() ) {
            view.peers.push_back( make_legacy_host_fallback_entry( nullptr ) );
            view.total_players = 2;
        }
    }
    return view;
}

int compute_content_rows( const hud_roster_view &view )
{
    if( !view.dedicated_server && view.peers.size() <= 1 ) {
        return 1;
    }
    const int visible_peers = std::min<int>( static_cast<int>( view.peers.size() ), MAX_HUD_PEER_ROWS );
    int rows = ( view.dedicated_server ? 1 : 0 ) + visible_peers;
    if( !view.dedicated_server && visible_peers == 0 ) {
        rows = 1;
    }
    return std::max( 1, rows + ( static_cast<int>( view.peers.size() ) > MAX_HUD_PEER_ROWS ? 1 : 0 ) );
}
int compute_hud_height( const world_session &session )
{
    const int ch = mp_chat_overlay_count();
    const int content_rows = compute_content_rows( collect_hud_roster( session ) );
    return ch > 0 ? ( ch + 1 + content_rows + 2 ) : ( content_rows + 2 );
}
void draw_chat_overlay( const catacurses::window &win, int width, int ch )
{
    if( ch <= 0 ) {
        return;
    }
    const int start = static_cast<int>( mp_session().presentation.mp_chat_overlay.size() ) - ch;
    for( int i = 0; i < ch; ++i ) {
        const mp_chat_line &cl = mp_session().presentation.mp_chat_overlay[start + i];
        mvwprintz( win, point( 1, 1 + i ), cl.color, "%s",
                   cl.text.substr( 0, std::max( 0, width - 2 ) ).c_str() );
    }
    mvwprintz( win, point( 1, ch + 1 ), c_dark_gray, "%s",
               std::string( std::max( 0, width - 2 ), '-' ).c_str() );
}
void draw_ping_badge( const catacurses::window &win, int row, int width, int ping_ms )
{
    const nc_color pc = ping_ms < 0 ? c_dark_gray
                        : ( ping_ms < 120 ? c_green : ( ping_ms < 300 ? c_yellow : c_red ) );
    const std::string ps = ping_ms >= 0 ? ( std::to_string( ping_ms ) + "ms" ) : std::string( "--" );
    mvwprintz( win, point( std::max( 1, width - static_cast<int>( ps.size() ) - 1 ), row ),
               pc, "%s", ps.c_str() );
}
void draw_dedicated_status_row( const catacurses::window &win, int row, int width,
                                const hud_roster_view &view )
{
    const std::string world_lbl = view.server_world.empty() ? _( "Dedicated" ) : view.server_world;
    const int online = std::max( view.total_players, static_cast<int>( view.peers.size() ) + 1 );
    const std::string text = view.peers.empty()
                             ? string_format( _( "Dedicated Server [%s] — solo online" ), world_lbl )
                             : string_format( _( "Dedicated Server [%s] — %d online" ), world_lbl, online );
    trim_and_print( win, point( 1, row ), std::max( 1, width - 9 ), c_light_cyan, "%s", text );
    draw_ping_badge( win, row, width, view.self_ping_ms );
}
std::string short_peer_name( const mp_roster_entry &peer )
{
    std::string pname = peer.name.empty() ? std::string( "Peer" ) : peer.name;
    if( const size_t sp = pname.find( ' ' ); sp != std::string::npos ) {
        pname = pname.substr( 0, sp );
    }
    return pname.size() > 8 ? pname.substr( 0, 8 ) : pname;
}

void draw_peer_row( const catacurses::window &win, int row, int width, const mp_roster_entry &peer )
{
    const std::string pname = short_peer_name( peer );
    int x = 1;
    mvwprintz( win, point( x, row ), peer.is_host ? c_light_cyan : c_white, "%-8s",
               pname.c_str() );
    x += 9;

    const char mm = !peer.move_mode.empty() ? peer.move_mode[0] : '?';
    mvwprintz( win, point( x, row ), peer.move_mode.empty() ? c_dark_gray : c_white, "[%c]", mm );
    x += 4;

    static const mood_face_id mood_face_DEFAULT( "DEFAULT" );
    const std::pair<std::string, nc_color> mf =
        display::morale_emotion( peer.morale, mood_face_DEFAULT.obj() );
    const bool has_stats = peer.hp_max > 0;
    mvwprintz( win, point( x, row ), has_stats ? mf.second : c_dark_gray, "%s", mf.first.c_str() );
    x += static_cast<int>( utf8_width( mf.first ) ) + 1;

    std::string hpbar = "-----";
    nc_color hp_color = c_dark_gray;
    if( has_stats ) {
        const std::pair<std::string, nc_color> bar = get_hp_bar( peer.hp_cur, peer.hp_max );
        hpbar = bar.first;
        hp_color = bar.second;
    }
    mvwprintz( win, point( x, row ), c_white, "[" );
    mvwprintz( win, point( x + 1, row ), hp_color, "%s", hpbar.c_str() );
    mvwprintz( win, point( x + 6, row ), c_white, "]" );
    x += 9;

    if( peer.waiting_choice && x + 4 < width - 7 ) {
        mvwprintz( win, point( x, row ), c_yellow, "[?]" );
        x += 4;
    }
    if( !peer.activity.empty() && x + 8 < width - 7 ) {
        const std::string verb = mp_activity_verb_phrase( peer.activity );
        const int avail = width - x - 8;
        std::string vshown = verb;
        if( static_cast<int>( vshown.size() ) > avail ) {
            vshown = vshown.substr( 0, std::max( 0, avail - 2 ) ) + "..";
        }
        mvwprintz( win, point( x, row ), c_yellow, "%s", vshown.c_str() );
        x += static_cast<int>( vshown.size() ) + 1;
        mvwprintz( win, point( x, row ), c_light_blue, "%d%%", peer.activity_pct );
    }
    draw_ping_badge( win, row, width, peer.ping_ms );
}
} // namespace

struct mp_hud_t {
    catacurses::window win;
    ui_adaptor ui;
    int W = 56;
    int last_height = 3;

    mp_hud_t() {
        ui.on_screen_resize( [this]( ui_adaptor & ua ) {
            panel_manager &pm = panel_manager::get_manager();
            W = std::max( 40, TERMX - pm.get_width_right() );
            last_height = compute_hud_height( mp_session() );
            win = catacurses::newwin( last_height, W, point( 0, std::max( 0, TERMY - last_height ) ) );
            ua.position_from_window( win );
        } );
        ui.on_redraw( [this]( const ui_adaptor & ) {
            draw();
        } );
        ui.mark_resize();
    }

    void draw() const {
        werase( win );
        draw_border( win, mp_turn_show_green() ? c_light_green : c_red );
        const int ch = mp_chat_overlay_count();
        draw_chat_overlay( win, W, ch );

        int row = ch > 0 ? ch + 2 : 1;
        const hud_roster_view view = collect_hud_roster( mp_session() );
        if( view.dedicated_server ) {
            draw_dedicated_status_row( win, row++, W, view );
        }
        if( view.peers.empty() ) {
            if( !view.dedicated_server ) {
                const std::string wait_txt = view.host_port > 0
                                             ? string_format( _( "Waiting for players (port %d)" ),
                                                     static_cast<int>( view.host_port ) )
                                             : std::string( _( "Partner not connected" ) );
                mvwprintz( win, point( 2, row ), c_dark_gray, "%s", wait_txt.c_str() );
            }
            wnoutrefresh( win );
            return;
        }
        const int shown = std::min<int>( static_cast<int>( view.peers.size() ), MAX_HUD_PEER_ROWS );
        for( int i = 0; i < shown; ++i ) {
            draw_peer_row( win, row++, W, view.peers[i] );
        }
        if( static_cast<int>( view.peers.size() ) > MAX_HUD_PEER_ROWS ) {
            const int extra = static_cast<int>( view.peers.size() ) - MAX_HUD_PEER_ROWS;
            mvwprintz( win, point( 2, row ), c_dark_gray,
                       _( "+%d more online (open Co-op session menu)" ), extra );
        }
        wnoutrefresh( win );
    }
};

struct mp_edge_t {
    catacurses::window lft_win, rgt_win;
    ui_adaptor ui;
    int last_left = -1, last_right = -1, last_termx = -1;

    mp_edge_t() {
        ui.on_screen_resize( [this]( ui_adaptor & ua ) {
            panel_manager &pm = panel_manager::get_manager();
            const int left_col = pm.get_width_left();
            const int right_col = std::max( left_col, TERMX - pm.get_width_right() - 1 );
            lft_win = catacurses::newwin( TERMY, 1, point( left_col, 0 ) );
            rgt_win = catacurses::newwin( TERMY, 1, point( right_col, 0 ) );
            last_left = pm.get_width_left();
            last_right = pm.get_width_right();
            last_termx = TERMX;
            ua.position_from_window( lft_win );
        } );
        ui.on_redraw( [this]( const ui_adaptor & ) {
            draw();
        } );
        ui.mark_resize();
    }
    void maybe_resize() const {
        panel_manager &pm = panel_manager::get_manager();
        if( pm.get_width_left() != last_left || pm.get_width_right() != last_right ||
            TERMX != last_termx ) {
            ui.mark_resize();
        }
    }
    void draw() const {
        const nc_color c = mp_turn_show_green() ? c_light_green : c_red;
        werase( lft_win );
        werase( rgt_win );
        for( int y = 0; y < TERMY; y++ ) {
            mvwprintz( lft_win, point( 0, y ), c, "\xe2\x96\x8c" );
            mvwprintz( rgt_win, point( 0, y ), c, "\xe2\x96\x90" );
        }
        wnoutrefresh( lft_win );
        wnoutrefresh( rgt_win );
    }
};
namespace
{
std::unique_ptr<mp_edge_t> g_mp_edge;
std::unique_ptr<mp_hud_t> g_mp_hud;
} // namespace

void ensure_mp_hud()
{
    if( !is_hosting() && !is_client_mode() ) {
        return;
    }
    if( !g_mp_edge ) {
        g_mp_edge = std::make_unique<mp_edge_t>();
        mp_log( "[cdda-mp] HUD: created mp_edge (fresh)" );
    }
    g_mp_edge->maybe_resize();
    g_mp_edge->ui.invalidate_ui();
    if( !g_mp_hud ) {
        g_mp_hud = std::make_unique<mp_hud_t>();
        mp_log( "[cdda-mp] HUD: created mp_hud (fresh)" );
    } else if( g_mp_hud->last_height != compute_hud_height( mp_session() ) ) {
        g_mp_hud->ui.mark_resize();
    }
    g_mp_hud->ui.invalidate_ui();
}
} // namespace cata_mp

namespace ccb::internal::mp_split
{
void mark_mp_hud_resize()
{
    if( cata_mp::g_mp_hud ) {
        cata_mp::g_mp_hud->ui.mark_resize();
        cata_mp::ensure_mp_hud();
    }
}
void reset_mp_hud()
{
    cata_mp::g_mp_edge.reset();
    cata_mp::g_mp_hud.reset();
}
} // namespace ccb::internal::mp_split
