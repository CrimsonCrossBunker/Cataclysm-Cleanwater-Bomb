#include "legacy_frontends/menus/main_menu_internal.h"

#include "domains/map/cuboid_rectangle.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "domains/map/point.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/cata_imgui.h"
    #include "imgui/imgui.h"
    #include <deque>
#endif

#define MP_ENABLED

#include "core/android_ui_mode.h"
#include "avatar.h"
#include "domains/items/auto_pickup.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/help.h"
#include "legacy_frontends/imgui/imgui_demo.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "game.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/systems/safemode_ui.h"
#include "domains/systems/scenario.h"
#include "legacy_frontends/audio/music.h"
#include "legacy_frontends/audio/sdlsound.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/ui_profile.h"
#include "legacy_frontends/menus/ui_style_picker.h"
#include "legacy_frontends/menus/uilist.h"
#include "domains/game/worldfactory.h"
#include "legacy_frontends/legacy_world_globals.h"
#ifdef MP_ENABLED
    #include "session/multiplayer/mp_gamestate.h"
#endif

#if defined(__ANDROID__)
#include "legacy_frontends/menus/main_menu_android.h"
#endif

namespace
{

#if defined(__ANDROID__)

std::string plain_menu_text( const std::string &text )
{
    return remove_color_tags( shortcut_text( c_white, text ) );
}

void append_plain_items( std::vector<std::string> &dest, const std::vector<std::string> &items )
{
    dest.reserve( items.size() );
    for( const std::string &item : items ) {
        dest.push_back( plain_menu_text( item ) );
    }
}

main_menu_snapshot make_main_menu_snapshot(
    const int sel1, const int sel2, const std::vector<std::string> &vMenuItems,
    const std::vector<std::string> &vNewGameSubItems,
    const std::vector<std::string> &vCoopSubItems,
    const std::vector<std::string> &vSettingsSubItems,
    const std::vector<std::string> &vOtherSubItems )
{
    main_menu_snapshot snapshot;
    snapshot.selected_primary = sel1;
    snapshot.selected_secondary = sel2;
    snapshot.primary_items.reserve( vMenuItems.size() );
    for( const std::string &item : vMenuItems ) {
        snapshot.primary_items.push_back( plain_menu_text( item ) );
    }
    switch( static_cast<main_menu_opts>( sel1 ) ) {
        case main_menu_opts::NEWCHAR:
            append_plain_items( snapshot.secondary_items, vNewGameSubItems );
            break;
#ifdef MP_ENABLED
        case main_menu_opts::COOP:
            append_plain_items( snapshot.secondary_items, vCoopSubItems );
            break;
#endif
        case main_menu_opts::LOADCHAR:
        case main_menu_opts::WORLD:
            if( sel1 == getopt( main_menu_opts::WORLD ) ) {
                snapshot.secondary_items.push_back( _( "Create World" ) );
            }
            for( const auto &[name, world] : world_generator->get_all_worlds() ) {
                snapshot.secondary_items.push_back(
                    string_format( "%s (%d)", name, world->world_saves.size() ) );
            }
            break;
        case main_menu_opts::SETTINGS:
            append_plain_items( snapshot.secondary_items, vSettingsSubItems );
            break;
        case main_menu_opts::OTHER:
            append_plain_items( snapshot.secondary_items, vOtherSubItems );
            break;
        case main_menu_opts::QUIT:
        default:
            break;
    }
    return snapshot;
}
#endif

bool match_submenu_hotkey( const std::string &text,
                           const std::vector<std::vector<std::string>> &hotkeys,
                           int &sel2, std::string &action )
{
    for( int i = 0; static_cast<size_t>( i ) < hotkeys.size(); ++i ) {
        for( const std::string &hotkey : hotkeys[i] ) {
            if( text == hotkey ) {
                sel2 = i;
                action = "CONFIRM";
                return true;
            }
        }
    }
    return false;
}

#ifdef MP_ENABLED
int coop_pick_char_type()
{
    constexpr int RET_CUSTOM = 10;
    constexpr int RET_PRESET = 11;
    constexpr int RET_RANDOM = 12;
    constexpr int RET_CANCEL = 19;
    uilist cpick;
    cpick.title = _( "Co-op: choose character" );
    cpick.entries.emplace_back( RET_CUSTOM, true, 'c', _( "Custom Character" ) );
    cpick.entries.emplace_back( RET_PRESET, true, 'p', _( "Preset Character" ) );
    cpick.entries.emplace_back( RET_RANDOM, true, 'r', _( "Random Character" ) );
    cpick.entries.emplace_back( RET_CANCEL, true, 'q', _( "Cancel" ) );
    cpick.query();
    switch( cpick.ret ) {
        case RET_CUSTOM:
            return 0;
        case RET_PRESET:
            return 1;
        case RET_RANDOM:
            return 2;
        default:
            return -1;
    }
}

std::string pick_coop_world( const std::string &title, const std::vector<std::string> &wnames )
{
    uilist wpick;
    wpick.title = title;
    int idx = 0;
    for( const std::string &name : wnames ) {
        const bool has_coop = cata_mp::mp_world_has_history( name );
        const std::string display = name +
                                    ( has_coop ? colorize( cata_mp::mp_world_marker_badge( name ), c_light_green ) :
                                      "  " + colorize( "(solo)", c_dark_gray ) );
        wpick.entries.emplace_back( idx++, true, MENU_AUTOASSIGN, display );
    }
    wpick.entries.emplace_back( -1, true, 'q', _( "Cancel" ) );
    wpick.query();
    if( wpick.ret < 0 || static_cast<size_t>( wpick.ret ) >= wnames.size() ) {
        return std::string();
    }
    return wnames[wpick.ret];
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
        popup( "%s", msg );
        return false;
    }
    if( !warn_reasons.empty() ) {
        std::string msg = _( "This world may not work fully in co-op:" );
        for( const std::string &r : warn_reasons ) {
            msg += "\n  - " + r;
        }
        msg += _( "\n\nHost it anyway?" );
        if( !query_yn( "%s", msg ) ) {
            return false;
        }
    }
    return true;
}

void handle_coop_host_flow( bool &start, bool &load_game, int &sel2,
                            const std::function<bool()> &new_char_cb,
                            const std::function<bool( const std::string & )> &load_char_cb )
{
    if( !cata_mp::mp_menu_start_host_session() ) {
        return;
    }
    const bool any_worlds = !world_generator->get_all_worlds().empty();
    uilist hflow;
    hflow.title = _( "Co-op: host a session" );
    hflow.entries.emplace_back( 0, true, 'n', _( "New character" ) );
    hflow.entries.emplace_back( 1, any_worlds, 'l', _( "Load saved world" ) );
    hflow.entries.emplace_back( -1, true, 'q', _( "Cancel co-op" ) );
    hflow.query();
    if( hflow.ret == 0 ) {
        uilist wflow;
        wflow.title = _( "Co-op: world for new character" );
        if( !any_worlds ) {
            wflow.text = _( "No existing worlds yet — create a new one." );
        }
        wflow.entries.emplace_back( 0, any_worlds, 'e', _( "Use existing world" ) );
        wflow.entries.emplace_back( 1, true, 'n', _( "Create new world" ) );
        wflow.entries.emplace_back( -1, true, 'q', _( "Cancel" ) );
        wflow.query();
        if( wflow.ret < 0 ) {
            cata_mp::mp_menu_cancel_host();
            return;
        }
        if( wflow.ret == 1 ) {
            WORLD *neww = world_generator->make_new_world();
            if( neww == nullptr || !query_yn(
                    _( "World '%s' created.\n\nContinue to character creation?" ),
                    neww->world_name.c_str() ) ) {
                cata_mp::mp_menu_cancel_host();
                return;
            }
        }
        const int ct = coop_pick_char_type();
        if( ct < 0 ) {
            cata_mp::mp_menu_cancel_host();
            return;
        }
        sel2 = ct;
        start = new_char_cb();
        if( !start ) {
            cata_mp::mp_menu_cancel_host();
            sel2 = 0;
        }
    } else if( hflow.ret == 1 ) {
        std::vector<std::string> coop_w;
        std::vector<std::string> solo_w;
        for( const auto &kv : world_generator->get_all_worlds() ) {
            ( cata_mp::mp_world_has_history( kv.first ) ? coop_w : solo_w ).push_back( kv.first );
        }
        if( coop_w.empty() && solo_w.empty() ) {
            popup( _( "No worlds to load.\n\nCreate one from Host > New character, or from the main menu under World." ) );
            return;
        }
        std::vector<std::string> wnames;
        wnames.reserve( coop_w.size() + solo_w.size() );
        wnames.insert( wnames.end(), coop_w.begin(), coop_w.end() );
        wnames.insert( wnames.end(), solo_w.begin(), solo_w.end() );
        const std::string chosen_w = pick_coop_world( _( "Co-op: load saved world" ), wnames );
        if( !chosen_w.empty() && check_coop_world_reasons( chosen_w ) ) {
            start = load_char_cb( chosen_w );
            if( start ) {
                load_game = true;
            }
        }
    } else {
        cata_mp::mp_menu_cancel_host();
    }
}

void announce_coop_host( const std::string &host_world, const std::string &host_player )
{
    if( host_world.empty() ) {
        return;
    }
    static std::string s_announced_host;
    const std::string host_key = host_player + '@' + host_world;
    if( host_key == s_announced_host ) {
        return;
    }
    s_announced_host = host_key;
    if( host_player.empty() ) {
        popup( _( "Joining world \"%s\"." ), host_world );
    } else {
        popup( _( "Joining %s's game.\nWorld: \"%s\"" ), host_player, host_world );
    }
}

void handle_coop_join_flow( bool &start, bool &load_game, int &sel2,
                            const std::function<bool()> &new_char_cb,
                            const std::function<bool( const std::string & )> &load_char_cb )
{
    if( !cata_mp::mp_menu_join_session() ) {
        return;
    }
    std::vector<std::string> wnames;
    for( const auto &kv : world_generator->get_all_worlds() ) {
        if( !kv.second->world_saves.empty() ) {
            wnames.push_back( kv.first );
        }
    }
    const std::string host_world = cata_mp::mp_client_host_world_name();
    const std::string host_player = cata_mp::mp_client_host_player_name();
    announce_coop_host( host_world, host_player );

    std::string join_title = _( "Co-op: join a session" );
    if( !host_world.empty() ) {
        join_title = host_player.empty() ?
                     string_format( _( "Joining \"%s\"" ), host_world ) :
                     string_format( _( "Joining \"%s\" — %s's game" ), host_world, host_player );
    }
    uilist jflow;
    jflow.title = join_title;
    jflow.entries.emplace_back( 0, true, 'n', _( "New character" ) );
    jflow.entries.emplace_back( 1, !wnames.empty(), 'l', _( "Load existing character" ) );
    jflow.entries.emplace_back( -1, true, 'q', _( "Cancel" ) );
    jflow.query();
    if( jflow.ret < 0 ) {
        return;
    }
    if( jflow.ret == 1 ) {
        const std::string chosen_world = wnames.size() == 1 ? wnames[0] :
                                         pick_coop_world( join_title, wnames );
        if( !chosen_world.empty() ) {
            start = load_char_cb( chosen_world );
            if( start ) {
                load_game = true;
            }
        }
        return;
    }
    const int ct = coop_pick_char_type();
    if( ct < 0 ) {
        return;
    }
    if( !cata_mp::mp_ensure_client_scratch_world() ) {
        popup( _( "Couldn't prepare a client scratch world." ) );
        return;
    }
    sel2 = ct;
    start = new_char_cb();
}
#endif

} // namespace

void main_menu_detail::handle_queued_world_load( main_menu &m, bool &start, bool &load_game )
{
    if( main_menu::queued_world_to_load.empty() ) {
        return;
    }
    WORLD *world_to_load = nullptr;
    try {
        const save_t &save_to_load = [&]() -> const save_t & {
            if( main_menu::queued_save_id_to_load.empty() ) {
                world_to_load = world_generator->get_world( main_menu::queued_world_to_load );
                const std::vector<save_t> &world_saves = world_to_load->world_saves;
                if( world_saves.empty() ) {
                    throw false;
                }
                return world_saves.front();
            }
            static std::optional<save_t> queued_save;
            queued_save = save_t::from_save_id( main_menu::queued_save_id_to_load );
            return *queued_save;
        }();
        start = m.load_game( main_menu::queued_world_to_load, save_to_load );
        main_menu::queued_world_to_load.clear();
        main_menu::queued_save_id_to_load.clear();
        if( start ) {
            load_game = true;
        }
    } catch( bool has_save ) {
        load_game = has_save;
        if( world_to_load ) {
            popup( _( "%s has no characters to load!" ), world_to_load->world_name );
        }
    }
}

bool main_menu_detail::apply_opening_shortcuts( main_menu &m, const input_event &sInput,
        int &sel_line, std::string &action )
{
    bool match = false;
    for( int i = 0; static_cast<size_t>( i ) < m.vMenuHotkeys.size() && !match; ++i ) {
        for( const std::string &hotkey : m.vMenuHotkeys[i] ) {
            if( sInput.text == hotkey && m.sel1 != i ) {
                m.sel1 = i;
                m.sel2 = i == getopt( main_menu_opts::LOADCHAR ) ? m.last_world_pos : 0;
                sel_line = 0;
                if( i == getopt( main_menu_opts::QUIT ) ) {
                    action = "QUIT";
                }
                match = true;
                break;
            }
        }
    }
    if( !match && m.sel1 == getopt( main_menu_opts::SETTINGS ) ) {
        match = match_submenu_hotkey( sInput.text, m.vSettingsHotkeys, m.sel2, action );
    } else if( !match && m.sel1 == getopt( main_menu_opts::NEWCHAR ) ) {
        match = match_submenu_hotkey( sInput.text, m.vNewGameHotkeys, m.sel2, action );
    } else if( !match && m.sel1 == getopt( main_menu_opts::OTHER ) ) {
        match = match_submenu_hotkey( sInput.text, m.vOtherHotkeys, m.sel2, action );
    }
#ifdef MP_ENABLED
    else if( !match && m.sel1 == getopt( main_menu_opts::COOP ) ) {
        match = match_submenu_hotkey( sInput.text, m.vCoopHotkeys, m.sel2, action );
    }
#endif
    return match;
}

bool main_menu_detail::handle_opening_mouse( main_menu &m, int &sel_line, std::string &action )
{
    if( action != "SELECT" && action != "MOUSE_MOVE" ) {
        return false;
    }
    const std::optional<point> coord = m.ctxt.get_coordinates_text( catacurses::stdscr );
    if( !coord.has_value() ) {
        return false;
    }
    for( const auto &it : m.main_menu_button_map ) {
        if( it.first.contains( coord.value() ) ) {
            if( m.sel1 != it.second ) {
                m.sel1 = it.second;
                m.sel2 = m.sel1 == getopt( main_menu_opts::LOADCHAR ) ? m.last_world_pos : 0;
                sel_line = 0;
                m.on_move();
            }
            if( action == "SELECT" && m.sel1 == getopt( main_menu_opts::QUIT ) ) {
                action = "CONFIRM";
            }
            ui_manager::redraw();
            return true;
        }
    }
    for( const auto &it : m.main_menu_sub_button_map ) {
        if( it.first.contains( coord.value() ) ) {
            if( m.sel1 != it.second.first || m.sel2 != it.second.second ) {
                m.on_move();
            }
            m.sel1 = it.second.first;
            m.sel2 = it.second.second;
            sel_line = 0;
            if( action == "SELECT" ) {
                action = "CONFIRM";
            }
            ui_manager::redraw();
            break;
        }
    }
    return false;
}

bool main_menu_detail::handle_opening_vertical_move_or_tab(
    main_menu &m, const std::string &action, int &sel_line )
{
    if( action == "LEFT" || action == "PREV_TAB" ||
        action == "RIGHT" || action == "NEXT_TAB" ) {
        sel_line = 0;
        m.sel1 = inc_clamp_wrap( m.sel1, action == "RIGHT" || action == "NEXT_TAB",
                                 static_cast<int>( main_menu_opts::NUM_MENU_OPTS ) );
        m.sel2 = m.sel1 == getopt( main_menu_opts::LOADCHAR ) ? m.last_world_pos : 0;
        m.on_move();
        return true;
    }
    if( action == "UP" || action == "DOWN" || action == "PAGE_UP" ||
        action == "PAGE_DOWN" || action == "SCROLL_UP" || action == "SCROLL_DOWN" ) {
        int max_item_count = 0;
        switch( static_cast<main_menu_opts>( m.sel1 ) ) {
            case main_menu_opts::LOADCHAR:
                max_item_count = world_generator->get_all_worlds().size();
                break;
            case main_menu_opts::WORLD:
                max_item_count = world_generator->get_all_worlds().size() + 1;
                break;
            case main_menu_opts::NEWCHAR:
                max_item_count = m.vNewGameSubItems.size();
                break;
#ifdef MP_ENABLED
            case main_menu_opts::COOP:
                max_item_count = m.vCoopSubItems.size();
                break;
#endif
            case main_menu_opts::SETTINGS:
                max_item_count = m.vSettingsSubItems.size();
                break;
            case main_menu_opts::OTHER:
                max_item_count = m.vOtherSubItems.size();
                break;
            case main_menu_opts::QUIT:
            default:
                break;
        }
        if( max_item_count <= 0 ) {
            return true;
        }
        if( action == "UP" || action == "PAGE_UP" || action == "SCROLL_UP" ) {
            m.sel2--;
            if( m.sel2 < 0 ) {
                m.sel2 = max_item_count - 1;
            }
        } else {
            m.sel2++;
            if( m.sel2 >= max_item_count ) {
                m.sel2 = 0;
            }
        }
        m.on_move();
        return true;
    }
    return false;
}

bool main_menu_detail::handle_opening_confirm( main_menu &m, bool &start, bool &load_game )
{
    switch( static_cast<main_menu_opts>( m.sel1 ) ) {
        case main_menu_opts::QUIT:
            return false;
        case main_menu_opts::OTHER:
            if( m.sel2 == 0 ) {
                m.show_text( m.mmenu_motd, _( "MOTD" ) );
            } else if( m.sel2 == 1 ) {
                get_help().display_help();
            } else if( m.sel2 == 2 ) {
                m.show_text( m.mmenu_credits, _( "Credits" ) );
            }
            break;
        case main_menu_opts::SETTINGS:
            if( m.sel2 == 0 ) {
                get_options().show( false );
                m.init_strings();
            } else if( m.sel2 == 1 ) {
                get_default_mode_input_context().display_menu();
            } else if( m.sel2 == 2 ) {
                get_auto_pickup().show();
            } else if( m.sel2 == 3 ) {
                get_safemode().show();
            } else if( m.sel2 == 4 ) {
                all_colors.show_gui();
            } else if( m.sel2 == 5 ) {
                style_picker picker;
                picker.show();
            } else if( m.sel2 == 6 ) {
                imgui_demo_ui demo;
                demo.run();
            }
            break;
        case main_menu_opts::WORLD:
            m.sel2 = std::min<int>( m.sel2, world_generator->get_all_worlds().size() );
            m.world_tab( m.sel2 > 0 ? world_generator->get_world_name( m.sel2 - 1 ) : "" );
            break;
        case main_menu_opts::LOADCHAR:
            if( static_cast<std::size_t>( m.sel2 ) < world_generator->get_all_worlds().size() ) {
                const std::string wn = world_generator->get_world_name( m.sel2 );
#ifdef MP_ENABLED
                if( !cata_mp::mp_load_promote_prompt( wn ) ) {
                    break;
                }
#endif
                start = m.load_character_tab( wn );
                if( start ) {
                    load_game = true;
                }
            } else {
                popup( _( "No world to load." ) );
            }
            break;
        case main_menu_opts::NEWCHAR:
            if( m.sel2 == static_cast<int>( m.vNewGameSubItems.size() ) - 1 ) {
                start = m.start_tutorial();
                if( start ) {
                    load_game = true;
                }
            } else {
                start = m.new_character_tab();
            }
            break;
#ifdef MP_ENABLED
        case main_menu_opts::COOP: {
            const auto new_cb = [&m]() {
                return m.new_character_tab();
            };
            const auto load_cb = [&m]( const std::string & w ) {
                return m.load_character_tab( w );
            };
            if( m.sel2 == 0 ) {
                handle_coop_host_flow( start, load_game, m.sel2, new_cb, load_cb );
            } else if( m.sel2 == 1 ) {
                handle_coop_join_flow( start, load_game, m.sel2, new_cb, load_cb );
            }
            break;
        }
#endif
        default:
            break;
    }
    return true;
}

void main_menu_detail::register_opening_context( main_menu &m )
{
    m.ctxt.register_cardinal();
    m.ctxt.register_action( "NEXT_TAB" );
    m.ctxt.register_action( "PREV_TAB" );
    m.ctxt.register_action( "PAGE_UP" );
    m.ctxt.register_action( "PAGE_DOWN" );
    m.ctxt.register_action( "CONFIRM" );
    m.ctxt.register_action( "QUIT" );
    m.ctxt.register_action( "SELECT" );
    m.ctxt.register_action( "MOUSE_MOVE" );
    m.ctxt.register_action( "SCROLL_UP" );
    m.ctxt.register_action( "SCROLL_DOWN" );
    m.ctxt.register_action( "ANY_INPUT" );
}

void main_menu_detail::select_initial_opening_world( main_menu &m )
{
    if( world_generator->get_all_worlds().empty() ) {
        return;
    }
    const std::vector<std::string> worlds = world_generator->all_worldnames();
    m.last_world_pos = world_generator->get_world_index( world_generator->last_world_name );
    if( m.last_world_pos >= worlds.size() ) {
        m.last_world_pos = 0;
    }
    m.sel1 = getopt( main_menu_opts::LOADCHAR );
    m.sel2 = m.last_world_pos;
}

bool main_menu_detail::dispatch_opening_action(
    main_menu &m, const std::string &action, int &sel_line, bool &start, bool &load_game )
{
    if( action == "QUIT" ) {
#if !defined(EMSCRIPTEN)
        if( query_yn( _( "Really quit?" ) ) ) {
            return false;
        }
#endif
        return true;
    }
    if( handle_opening_vertical_move_or_tab( m, action, sel_line ) ) {
        return true;
    }
    if( action == "CONFIRM" ) {
        return handle_opening_confirm( m, start, load_game );
    }
    return true;
}

bool main_menu::opening_screen()
{
    ccb::legacy_frontends::menus::bind_local_interactive_choices();
    current_holiday = get_holiday_from_time();
    if( music::get_music_id() != music::music_id::title ) {
        music::deactivate_music_id_all();
    } else {
        play_music( music::get_music_id_string() );
    }

    world_generator->set_active_world( nullptr );
    world_generator->init();
    init_strings();
    load_char_templates();
    main_menu_detail::register_opening_context( *this );

    bool start = false;
    bool load_game = false;
    avatar &player_character = get_avatar();
    player_character = avatar();
    int sel_line = 0;
    main_menu_detail::select_initial_opening_world( *this );

    background_pane background;
    ui_adaptor ui;
    ui.on_redraw( [&]( const ui_adaptor & ) {
        print_menu( w_open, sel1, menu_offset, sel_line );
    } );
    ui.on_screen_resize( [this]( ui_adaptor & adaptor ) {
        init_windows();
        adaptor.position_from_window( w_open );
    } );
    ui.mark_resize();

#if defined(__ANDROID__)
    const bool use_touch_main_menu = android_ui_mode::is_new_ui_build() &&
                                     cata::ui::current_profile().use_touch_main_menu;
    std::unique_ptr<main_menu_imgui> imgui_menu;
    if( use_touch_main_menu ) {
        imgui_menu = std::make_unique<main_menu_imgui>();
        imgui_menu->set_visible( true );
    }
#endif

    main_menu_detail::handle_queued_world_load( *this, start, load_game );
#if defined(EMSCRIPTEN)
    EM_ASM( window.dispatchEvent( new Event( 'menuready' ) ); );
#endif

    while( !start ) {
        input_context::scoped_activation active_menu_context( ctxt );
        std::string action;
        input_event sInput;
#if defined(__ANDROID__)
        if( imgui_menu ) {
            imgui_menu->set_snapshot( make_main_menu_snapshot(
                                          sel1, sel2, vMenuItems, vNewGameSubItems, vCoopSubItems,
                                          vSettingsSubItems, vOtherSubItems ) );
        }
        ui_manager::redraw();
        const std::optional<main_menu_action> imgui_action =
            imgui_menu ? imgui_menu->take_action() : std::nullopt;
        if( imgui_action ) {
            if( imgui_action->type == main_menu_action_type::select_primary ) {
                if( sel1 != imgui_action->index ) {
                    sel1 = imgui_action->index;
                    sel2 = sel1 == getopt( main_menu_opts::LOADCHAR ) ? last_world_pos : 0;
                    sel_line = 0;
                    on_move();
                }
            } else {
                ( imgui_action->type == main_menu_action_type::activate_primary ? sel1 : sel2 ) =
                    imgui_action->index;
                if( imgui_action->type == main_menu_action_type::activate_primary ) {
                    sel2 = 0;
                }
                sel_line = 0;
                action = "CONFIRM";
            }
        } else {
            action = ctxt.handle_input();
            sInput = ctxt.get_raw_input();
        }
#else
        ui_manager::redraw();
        action = ctxt.handle_input();
        sInput = ctxt.get_raw_input();
#endif

        main_menu_detail::apply_opening_shortcuts( *this, sInput, sel_line, action );
        main_menu_detail::handle_opening_mouse( *this, sel_line, action );

#if defined(__ANDROID__)
        const bool modal_action = action == "QUIT" || action == "CONFIRM";
        on_out_of_scope restore_imgui_menu( [&]() {
            if( modal_action && imgui_menu ) {
                imgui_menu->set_visible( true );
            }
        } );
        if( modal_action && imgui_menu ) {
            imgui_menu->set_visible( false );
            ui_manager::redraw_invalidated();
        }
#endif
        if( !main_menu_detail::dispatch_opening_action( *this, action, sel_line, start, load_game ) ) {
            return false;
        }
    }
    if( start && !load_game && get_scenario() ) {
        add_msg( get_scenario()->description( player_character.get_gender() ) );
        if( get_option<std::string>( "ETERNAL_WEATHER" ) != "normal" &&
            player_character.posz() >= 0 ) {
            add_msg( _( "You feel as if this %1$s will last forever…" ),
                     get_options().get_option( "ETERNAL_WEATHER" ).getValueName() );
        }
    }
    return true;
}
