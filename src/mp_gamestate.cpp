#include "mp_gamestate.h"
#include "domains/multiplayer/mp_internal.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "catacharset.h"
#include "character.h"
#include "color.h"
#include "core/ui_prompt_hook.h"
#include "cursesdef.h"
#include "display.h"
#include "game.h"
#include "get_version.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_log.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "npc.h"
#include "output.h"
#include "panels.h"
#include "player_activity.h"
#include "point.h"
#include "popup.h"
#include "sleep.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "ui_manager.h"
#include "uilist.h"
#include "worldfactory.h"
#ifdef TILES
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

// This experimental multiplayer implementation intentionally keeps wire-only
// IDs and helper types local to this translation unit while it is being split
// into smaller components.
// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)


namespace cata_mp
{
using namespace ccb::internal::mp_split;


static bool mp_turn_show_green();

static constexpr size_t MP_CHAT_OVERLAY_MAX = 3;
// Each line carries the sender's color so host vs client messages are visually
// distinct (host = light cyan, client = light blue) in both the overlay and log.

static int mp_chat_overlay_count()
{
    return static_cast<int>( std::min( mp_session().presentation.mp_chat_overlay.size(),
                                       MP_CHAT_OVERLAY_MAX ) );
}

struct mp_hud_t {
    catacurses::window win;
    ui_adaptor ui;

    // Width is recomputed on resize to span the whole map viewport (left edge up
    // to just before the right sidebar). Full TERMX would overdraw the sidebar's
    // bottom rows, so we stop at panel_manager's right boundary.
    int W = 56;
    static constexpr int H = 3;   // top border + status row + bottom border

    mp_hud_t() {
        ui.on_screen_resize( [this]( ui_adaptor & ua ) {
            // Single window: any chat lines render INSIDE the top of the co-op
            // box, above the status row.  One stable window/area — the earlier
            // two-window overlay churned the ui_adaptor stack and made the panel
            // flicker / vanish on unrelated redraws (focus changes, turn-waits).
            panel_manager &pm = panel_manager::get_manager();
            W = std::max( 40, TERMX - pm.get_width_right() );
            const int ch = mp_chat_overlay_count();
            // border + chat lines + separator + status row + border
            const int height = ch > 0 ? ch + 4 : H;
            win = catacurses::newwin( height, W, point( 0, TERMY - height ) );
            ua.position_from_window( win );
        } );
        ui.on_redraw( [this]( const ui_adaptor & ) {
            draw();
        } );
        ui.mark_resize();
    }

    void draw() const {
        werase( win );
        // Border color tracks the same turn-state signal as the edge frame so
        // panel + frame pulse together.
        draw_border( win, mp_turn_show_green() ? c_light_green : c_red );

        // Chat lines inside the top of the box, each in its sender's color
        // (host = light cyan, client = light blue).  The status row sits below.
        const int ch = mp_chat_overlay_count();
        if( ch > 0 ) {
            const int start = static_cast<int>( mp_session().presentation.mp_chat_overlay.size() ) - ch;
            for( int i = 0; i < ch; ++i ) {
                const mp_chat_line &cl = mp_session().presentation.mp_chat_overlay[start + i];
                mvwprintz( win, point( 1, 1 + i ), cl.color, "%s",
                           cl.text.substr( 0, W - 2 ).c_str() );
            }
            // Separator between chat and the status row.
            mvwprintz( win, point( 1, ch + 1 ), c_dark_gray, "%s",
                       std::string( W - 2, '-' ).c_str() );
        }
        // Status row sits below the chat + separator when chat is present.
        const int crow = ch > 0 ? ch + 2 : 1;

        // Partner-centric single content row.  Host sees the connected client;
        // client sees the host.  Both read from the local NPC proxy that the
        // wire-state apply path keeps fresh (HP, move_mode, position), plus
        // the latest g_partner_activity / g_partner_activity_pct received
        // from the wire.
        npc *partner = is_hosting() ? get_partner_npc() : mp_host_view_actor();

        if( mp_session().remote_players.empty() && is_hosting() ) {
            mvwprintz( win, point( 2, crow ), c_dark_gray, "%s",
                       _( "Partner not connected" ) );
            wnoutrefresh( win );
            return;
        }

        // Column 0: partner name.  Prefer the live proxy NPC's name; fall back
        // to the cached name from the wire when the proxy isn't resolvable
        // (first-frame race after connect, between npc despawn/respawn).
        // Truncated to 10 chars with a ".." continuation marker.
        std::string pname = partner ? partner->name : mp_partner_observation().partner_name_cached;
        if( pname.empty() ) {
            pname = "Partner";
        }
        // First name only.
        const size_t pname_sp = pname.find( ' ' );
        if( pname_sp != std::string::npos ) {
            pname = pname.substr( 0, pname_sp );
        }
        if( pname.size() > 8 ) {
            pname = pname.substr( 0, 8 );
        }
        int x = 1;
        mvwprintz( win, point( x, crow ), c_white, "%-8s", pname.c_str() );
        x += 9;

        // Move mode in square brackets — first char only (w/r/c/p) for compactness.
        // Requires the proxy NPC; show a placeholder when it isn't available.
        char mm = '?';
        if( partner ) {
            const std::string mode_str = partner->move_mode.str();
            if( !mode_str.empty() ) {
                mm = mode_str[0];
            }
        }
        mvwprintz( win, point( x, crow ), partner ? c_white : c_dark_gray, "[%c]", mm );
        x += 4;

        // Mood: CDDA's own morale face + color (display::morale_emotion), so it
        // matches the player's sidebar mood widget exactly. The partner proxy is
        // an npc (no character_mood_face(), which is avatar-only), so we feed the
        // synced morale level through the DEFAULT mood face's value table.
        {
            static const mood_face_id mood_face_DEFAULT( "DEFAULT" );
            const std::pair<std::string, nc_color> mf =
                display::morale_emotion( mp_partner_observation().partner_morale, mood_face_DEFAULT.obj() );
            const nc_color col = partner ? mf.second : c_dark_gray;
            mvwprintz( win, point( x, crow ), col, "%s", mf.first.c_str() );
            // Advance by the actual face width + 1 so the HP bar sits right up
            // against the mood emoji instead of after a fixed reserved slot.
            x += static_cast<int>( utf8_width( mf.first ) ) + 1;
        }

        // HP bar — the partner's WORST body part rendered with the game's native
        // get_hp_bar (same glyphs + coloring as the sidebar limb bars). cur/max
        // come synced from the partner's real character (g_partner_hp_*), NOT the
        // local proxy, whose proxy-derived max HP gave the wrong length/color.
        std::string hpbar = "-----";
        nc_color hp_color = c_dark_gray;
        if( partner && mp_partner_observation().partner_hp_max > 0 ) {
            const std::pair<std::string, nc_color> bar =
                get_hp_bar( mp_partner_observation().partner_hp_cur, mp_partner_observation().partner_hp_max );
            hpbar = bar.first;
            hp_color = bar.second;
        }
        // Fixed 5-wide slot inside the brackets so the columns after it stay put;
        // get_hp_bar returns a variable-length string (empty..5 chars).
        mvwprintz( win, point( x, crow ), c_white, "[" );
        mvwprintz( win, point( x + 1, crow ), hp_color, "%s", hpbar.c_str() );
        mvwprintz( win, point( x + 6, crow ), c_white, "]" );
        x += 9;

        // Activity + progress %.  Use the verb phrase (e.g. "reading",
        // "constructing a vehicle") so the panel matches the begin/finish
        // sentences.  Empty when partner is idle.
        if( !mp_partner_observation().partner_activity.empty() ) {
            const std::string verb = mp_activity_verb_phrase( mp_partner_observation().partner_activity );
            // Compose "<verb> NN%" — clamp verb length so the % stays on row.
            const int avail = W - x - 8; // reserve room for " NN%" + drift
            std::string vshown = verb;
            if( static_cast<int>( vshown.size() ) > avail ) {
                vshown = vshown.substr( 0, std::max( 0, avail - 2 ) ) + "..";
            }
            mvwprintz( win, point( x, crow ), c_yellow, "%s", vshown.c_str() );
            x += static_cast<int>( vshown.size() ) + 1;
            mvwprintz( win, point( x, crow ), c_light_blue, "%d%%",
                       mp_partner_observation().partner_activity_pct );
            x += 5;
        }

        // Latency to the partner on the right edge — the player-facing replacement
        // for the old dev calendar-drift indicator. Round-trip ms, colored
        // green/yellow/red by how laggy the link feels. "--" until first measured.
        {
            std::string ps;
            nc_color pc;
            if( mp_partner_observation().partner_ping_ms < 0 ) {
                ps = "--";
                pc = c_dark_gray;
            } else {
                pc = mp_partner_observation().partner_ping_ms < 120 ? c_green
                     : mp_partner_observation().partner_ping_ms < 300 ? c_yellow : c_red;
                ps = std::to_string( mp_partner_observation().partner_ping_ms ) + "ms";
            }
            mvwprintz( win, point( W - static_cast<int>( ps.size() ) - 1, crow ),
                       pc, "%s", ps.c_str() );
        }

        wnoutrefresh( win );
    }
};

// ---------------------------------------------------------------------------
// Turn-state signal: shared helper + thin-frame border around the game view
// ---------------------------------------------------------------------------

// True when the player can act this instant — used for both the edge frame
// color and the mp_hud panel border color. Tracks raw moves, in-flight wait
// activities (catch-breath etc. that own the move budget), and host wait-for-
// client lockstep. Updates the shared smoother on green so the 400ms hold
// covers the ack-gap blip.
static bool mp_turn_show_green()
{
    const player_activity &pact = get_avatar().activity;
    const bool in_wait_act = is_wait_activity( pact.id().str() );
    // On the CLIENT, local moves>0 is NOT sufficient to act: the client must
    // also not be waiting on the host's grant/ack for the turn it already sent.
    // Without this, the bar paints green (we have stale local moves) while the
    // client is actually blocked until the host moves/waits — the "green but
    // can't proceed" lie. Mirrors the client's act-readiness gate
    // (moves>0 && !waiting_for_ack). On the host this term is false (host uses
    // g_host_waiting_for_client), so host behavior is unchanged.
    const bool client_blocked_on_ack = is_client_mode() &&
                                       mp_session().client_turn.client_waiting_for_ack;
    const bool go = get_avatar().get_moves() > 0 && !in_wait_act
                    && !mp_session().host_waiting_for_clients && !client_blocked_on_ack;
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    if( go ) {
        mp_session().presentation.mp_last_go_time = now;
    }
    const std::chrono::milliseconds::rep since_go_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now - mp_session().presentation.mp_last_go_time ).count();
    return !in_wait_act && ( go || since_go_ms < 400 );
}

struct mp_edge_t {
    // Two full-height 1-cell windows on the left and right edges of the game
    // view (excluding the right sidebar). Half-block glyphs render as crisp
    // vertical lines at the very edge of their cell. Top/bottom bars removed
    // to claim back vertical screen real estate; the partner-info panel keeps
    // its own colored border so the turn-state signal is still visible there.
    catacurses::window lft_win, rgt_win;
    ui_adaptor ui;
    // Last sidebar geometry the windows were built for. on_screen_resize only
    // fires on terminal/font changes, NOT when the player flips sidebar side or
    // switches layout from the options menu — so we watch these and force a
    // re-resize when they change (see maybe_resize()).
    int last_left = -1, last_right = -1, last_termx = -1;

    mp_edge_t() {
        ui.on_screen_resize( [this]( ui_adaptor & ua ) {
            // Mirror the SP terrain-window math (game.cpp): the map view spans
            // columns [get_width_left(), TERMX - get_width_right() - 1]. Both
            // accessors already account for SIDEBAR_POSITION (left vs right) and
            // the active layout's width, so the stripes land flush on the
            // sidebar's inner edge no matter which side it's on or how wide it
            // is. The ▌/▐ half-blocks then hug that boundary: when a sidebar is
            // present the colored half faces it; when an edge is the bare screen
            // edge the stripe frames the map there instead.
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

    // Re-run the resize callback when the sidebar geometry changed out from
    // under us (side flip / layout switch / width change). ui_adaptor only
    // re-runs on_screen_resize on its own for terminal/font changes, so without
    // this the stripes stay pinned to their startup columns.
    void maybe_resize() const {
        panel_manager &pm = panel_manager::get_manager();
        if( pm.get_width_left() != last_left || pm.get_width_right() != last_right
            || TERMX != last_termx ) {
            ui.mark_resize();
        }
    }

    void draw() const {
        const nc_color c = mp_turn_show_green() ? c_light_green : c_red;

        // ▌ left half block on the left column, ▐ right half block on right.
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

session_presentation::session_presentation() = default;
session_presentation::~session_presentation() = default;
session_presentation::session_presentation( session_presentation && ) noexcept = default;
session_presentation &session_presentation::operator=( session_presentation && ) noexcept = default;

void ensure_mp_hud()
{
    // Only create the MP HUD when actually in an active MP session (hosting
    // with a running server, or connected as client).  Creating ui_adaptors in
    // SP mode (when host_mode_ is armed but the server hasn't started yet)
    // interferes with the ImGui render stack and causes assertion failures.
    if( !is_hosting() && !is_client_mode() ) {
        return;
    }
    // Edge frame rendered first so the panel draws on top in the overlap zone.
    if( !mp_session().presentation.mp_edge ) {
        mp_session().presentation.mp_edge = std::make_unique<mp_edge_t>();
        mp_log( "[cdda-mp] HUD: created mp_edge (fresh)" );
    }
    mp_session().presentation.mp_edge->maybe_resize();
    mp_session().presentation.mp_edge->ui.invalidate_ui();
    if( !mp_session().presentation.mp_hud ) {
        mp_session().presentation.mp_hud = std::make_unique<mp_hud_t>();
        mp_log( "[cdda-mp] HUD: created mp_hud (fresh)" );
    }
    mp_session().presentation.mp_hud->ui.invalidate_ui();
}

void mp_open_chat()
{
    mp_log( "[cdda-mp] mp_open_chat: ENTER hosting=" + std::string( is_hosting() ? "1" : "0" ) +
            " remote_connected=" + std::string( !mp_session().remote_players.empty() ? "1" : "0" ) +
            " client_mode=" + std::string( is_client_mode() ? "1" : "0" ) );
    // remote_player_connected is host-side only; on the client, being in client
    // mode means we're joined to a host.  Gate on the correct side.
    const bool partner = is_hosting() ? !mp_session().remote_players.empty() : is_client_mode();
    if( !partner ) {
        add_msg( m_warning, _( "No co-op partner connected." ) );
        return;
    }
    const std::string chat_prompt = _( "Co-op chat: " );
    std::string text;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                "mp_gamestate::open_chat", chat_prompt ) ) {
            text = *res;
        }
    } else {
        text = string_input_popup()
               .title( chat_prompt )
               .width( 60 )
               .query_string();
    }
    // Trim surrounding whitespace; ignore empty/cancelled input.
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
        if( auto srv = get_active_server() ) {
            srv->post_broadcast( js + "\n" );
        }
    } else {
        client_send( js );
    }
    mp_chat_display( _( "You" ), text, host );   // local echo — own messages show as "You"
}

void mp_open_session_menu()
{
    if( is_client_mode() || is_server_mode() || g->uquit != QUIT_NO ||
        !world_generator || !world_generator->active_world ) {
        return;
    }
    constexpr int change_mode = 1;
    const bool hosting = is_host_mode();
    const std::string title = _( "Co-op session" );
    const std::string entry_label = hosting ? _( "Close room and continue solo" ) :
                                    _( "Open this world to co-op" );
    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { change_mode, hosting ? "close_room" : "open_room", entry_label, true }
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "mp_gamestate::open_session_menu", title, options, true ) ) {
            if( *chosen == change_mode ) {
                chosen_ret = *chosen;
            }
        }
    } else {
        uilist menu;
        menu.title = title;
        menu.addentry( change_mode, true, hosting ? 's' : 'h', entry_label );
        menu.query();
        chosen_ret = menu.ret;
    }
    if( chosen_ret != change_mode ) {
        return;
    }
    if( hosting ) {
        const std::string close_msg = _( "Save the world, disconnect the guests and continue solo?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "mp_gamestate::close_host_session", close_msg );
        const bool confirmed = ans ? *ans : query_yn( close_msg );
        if( confirmed && mp_close_host_session() ) {
            add_msg( m_good, _( "Co-op room closed.  Continuing solo." ) );
        }
    } else if( mp_menu_start_host_session() ) {
        mp_start_pending_host();
        if( is_hosting() ) {
            mp_world_marker_update();
            ensure_mp_hud();
            add_msg( m_good, _( "Co-op room open on port 8080." ) );
        }
    }
}

bool mp_load_promote_prompt( const std::string &worldname )
{
    if( !mp_world_has_history( worldname ) ) {
        return true;
    }
    // If already armed/connected from a previous menu interaction, no point
    // re-prompting — just continue.
    if( is_host_mode() || is_client_mode() ) {
        return true;
    }
    // Distinct positive retvals + an explicit cancel sentinel.  Avoids any
    // ambiguity with uilist's own UILIST_CANCEL (-1027) on ESC.
    constexpr int RET_SOLO = 1;
    constexpr int RET_HOST = 2;
    constexpr int RET_CANCEL = 3;
    const std::string title = _( "This world has co-op history" );
    const std::string text = _( "Load as solo, or arm Host so your partner can Join?" );
    int chosen_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { RET_SOLO, "solo", _( "Load solo" ), true },
            { RET_HOST, "host", _( "Arm Host (co-op)" ), true },
            { RET_CANCEL, "cancel", _( "Cancel" ), true }
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "mp_gamestate::load_promote_prompt", title, options, true ) ) {
            if( *chosen == RET_SOLO || *chosen == RET_HOST || *chosen == RET_CANCEL ) {
                chosen_ret = *chosen;
            }
        }
    } else {
        uilist menu;
        menu.title = title;
        menu.text = text;
        menu.entries.emplace_back( RET_SOLO,   true, 's', _( "Load solo" ) );
        menu.entries.emplace_back( RET_HOST,   true, 'h', _( "Arm Host (co-op)" ) );
        menu.entries.emplace_back( RET_CANCEL, true, 'q', _( "Cancel" ) );
        menu.query();
        chosen_ret = menu.ret;
    }
    if( chosen_ret == RET_SOLO ) {
        mp_log( "[cdda-mp] promote-prompt: solo for " + worldname );
        return true;
    }
    if( chosen_ret == RET_HOST ) {
        mp_log( "[cdda-mp] promote-prompt: arm host for " + worldname );
        mp_menu_start_host_session();
        return true;
    }
    mp_log( "[cdda-mp] promote-prompt: cancel for " + worldname + " (ret=" + std::to_string(
                chosen_ret ) + ")" );
    return false;
}

static bool mp_parse_address( const std::string &entered, std::string &host,
                              uint16_t &port )
{
    host = entered;
    port = 8080;
    const size_t colon = entered.rfind( ':' );
    if( colon != std::string::npos ) {
        host = entered.substr( 0, colon );
        try {
            port = static_cast<uint16_t>( std::stoi( entered.substr( colon + 1 ) ) );
        } catch( const std::exception & ) {
            const std::string msg = string_format( _( "Invalid port in '%s'." ), entered );
            if( !ccb::core::try_headless_notify_popup( "mp_gamestate::invalid_port", msg ) ) {
                popup( "%s", msg.c_str() );
            }
            return false;
        }
    }
    return true;
}

bool mp_menu_join_session()
{
    if( is_client_mode() ) {
        // Already connected — treat as success so caller can drive the
        // next UI step (char-creation flow).
        return true;
    }

    std::vector<mp_recent_host> recent = mp_recent_hosts_load();
    std::string entered;
    std::string label_in;       // existing label if user picked from history
    if( !recent.empty() ) {
        const std::string title = _( "Co-op: join a session" );
        const int new_addr_idx = static_cast<int>( recent.size() );
        int chosen_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( recent.size() + 2 );
            int idx = 0;
            for( const mp_recent_host &rh : recent ) {
                std::string display = rh.host + ":" + std::to_string( rh.port );
                if( !rh.label.empty() ) {
                    display = rh.label + "  —  " + display;
                }
                options.push_back( { idx, "recent_" + std::to_string( idx ), display, true } );
                ++idx;
            }
            options.push_back( { new_addr_idx, "new_address", _( "Enter new address…" ), true } );
            options.push_back( { -1, "cancel", _( "Cancel" ), true } );
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "mp_gamestate::join_session_recent", title, options, true ) ) {
                if( *chosen >= 0 && *chosen <= new_addr_idx ) {
                    chosen_ret = *chosen;
                }
            }
        } else {
            uilist menu;
            menu.title = title;
            int idx = 0;
            for( const mp_recent_host &rh : recent ) {
                std::string display = rh.host + ":" + std::to_string( rh.port );
                if( !rh.label.empty() ) {
                    display = rh.label + "  —  " + display;
                }
                menu.entries.emplace_back( idx++, true, MENU_AUTOASSIGN, display );
            }
            menu.entries.emplace_back( new_addr_idx, true, 'n', _( "Enter new address…" ) );
            menu.entries.emplace_back( -1, true, 'q', _( "Cancel" ) );
            menu.query();
            chosen_ret = menu.ret;
        }
        if( chosen_ret < 0 || chosen_ret > new_addr_idx ) {
            return false;
        }
        if( chosen_ret < static_cast<int>( recent.size() ) ) {
            const mp_recent_host &rh = recent[chosen_ret];
            entered = rh.host + ":" + std::to_string( rh.port );
            label_in = rh.label;
        }
        // else: "Enter new address" — fall through to the input popup
    }
    if( entered.empty() ) {
        const std::string addr_prompt = _( "Host address  (e.g. 192.168.1.5  or  100.64.0.5:8080)" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                    "mp_gamestate::join_session_address", addr_prompt ) ) {
                entered = *res;
            }
        } else {
            entered = string_input_popup()
                      .title( addr_prompt )
                      .width( 40 )
                      .query_string();
        }
        if( entered.empty() ) {
            return false;
        }
    }

    std::string host;
    uint16_t port = 8080;
    if( !mp_parse_address( entered, host, port ) ) {
        return false;
    }
    // The Renet handshake below includes the bounded UDP connection attempt.
    set_client_mode( true );
    if( !client_connect( host, port, "player2", std::string(), getVersionString() ) ) {
        const std::string err = client_connect_error();
        const std::string msg = err.empty()
                                ? string_format( _( "Could not connect to %s:%d." ), host, static_cast<int>( port ) )
                                : err;
        if( !ccb::core::try_headless_notify_popup( "mp_gamestate::join_session_connect_error", msg ) ) {
            popup( "%s", msg.c_str() );
        }
        set_client_mode( false );
        return false;
    }
    mp_log( "[cdda-mp] MENU: client connected to " + host + ":" + std::to_string( port ) );
    // Log the running binary's exact version (the string the join handshake
    // sends) so the client log shows what's actually executing — catches the
    // host/client commit-mismatch that strands a client in its own world.
    mp_log( std::string( "[cdda-mp] VERSION=" ) + getVersionString() + " (role=CLIENT)" );
    // Only ask for a label the first time we see this address.  Skipping is
    // fine — the address alone is also a useful identifier.
    std::string label_out = label_in;
    if( label_in.empty() ) {
        const std::string label_prompt =
            _( "Save as (optional label, e.g. 'Intel Mac' — blank to skip)" );
        if( ccb::core::has_active_ui_prompt_hook() ) {
            if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                    "mp_gamestate::join_session_label", label_prompt ) ) {
                label_out = *res;
            }
        } else {
            label_out = string_input_popup()
                        .title( label_prompt )
                        .width( 30 )
                        .query_string();
        }
    }
    mp_recent_hosts_remember( host, port, label_out );
    return true;
}

} // namespace cata_mp


namespace ccb::internal::mp_split
{

void mark_mp_hud_resize()
{
    if( mp_session().presentation.mp_hud ) {
        mp_session().presentation.mp_hud->ui.mark_resize();
    }
}

void reset_mp_hud()
{
    mp_session().presentation.mp_edge.reset();
    mp_session().presentation.mp_hud.reset();
}

} // namespace ccb::internal::mp_split


// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
