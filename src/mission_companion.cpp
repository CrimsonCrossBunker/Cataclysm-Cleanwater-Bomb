#include "mission_companion.h"
#include "domains/missions/mission_internal.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "basecamp.h"
#include "catacharset.h"
#include "character.h"
#include "character_id.h"
#include "color.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "cursesdef.h"
#include "faction.h"
#include "faction_camp.h"
#include "game.h"
#include "input_context.h"
#include "map.h"
#include "map_scale_constants.h"
#include "messages.h"
#include "npc.h"
#include "output.h"
#include "overmapbuffer.h"
#include "point.h"
#include "skill.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "ui_manager.h"
#include "uilist.h"

static const std::string role_id_faction_camp = "FACTION_CAMP";

namespace
{

int resolve_headless_choice( const std::optional<int> &chosen,
                             const std::vector<ccb::core::ui_prompt_option> &options )
{
    if( !chosen.has_value() || *chosen < 0 ) {
        return UILIST_CANCEL;
    }
    const bool valid = std::any_of( options.begin(), options.end(),
    [&chosen]( const ccb::core::ui_prompt_option & opt ) {
        return opt.enabled && opt.retval == *chosen;
    } );
    return valid ? *chosen : UILIST_CANCEL;
}

int choose_uilist_entries_or_headless( const char *source, const std::string &title,
                                       const std::vector<uilist_entry> &entries )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( entries.size() );
        for( const uilist_entry &entry : entries ) {
            options.push_back( {
                entry.retval,
                std::to_string( entry.retval ),
                entry.txt,
                entry.enabled
            } );
        }
        return resolve_headless_choice(
                   ccb::core::try_headless_choose( source, title, options, true ),
                   options );
    }
    return uilist( title, entries );
}

} // namespace

namespace ccb::internal::mission_split
{

void notify_popup_or_headless( const char *source, const std::string &msg )
{
    if( ccb::core::try_headless_notify_popup( source, msg ) ) {
        add_msg( m_info, "%s", msg );
        return;
    }
    popup( msg, PF_NONE );
}

bool confirm_yn_or_headless( const char *source, const std::string &msg )
{
    if( const std::optional<bool> ans = ccb::core::try_headless_confirm_yn( source, msg ) ) {
        return *ans;
    }
    return query_yn( msg );
}

int choose_string_list_or_headless( const char *source, const std::string &title,
                                    const std::vector<std::string> &entries )
{
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( entries.size() );
        for( size_t i = 0; i < entries.size(); ++i ) {
            options.push_back( { static_cast<int>( i ), std::to_string( i ), entries[i], true } );
        }
        return resolve_headless_choice(
                   ccb::core::try_headless_choose( source, title, options, true ),
                   options );
    }
    return uilist( title, entries );
}

} // namespace ccb::internal::mission_split

bool talk_function::display_and_choose_opts(
    mission_data &mission_key, const tripoint_abs_omt &omt_pos, const std::string &role_id,
    const std::string &title )
{
    if( mission_key.entries.empty() ) {
        ccb::internal::mission_split::notify_popup_or_headless(
            "talk_function::display_and_choose_opts",
            _( "There are no missions at this colony.  Press Spacebar…" ) );
        return false;
    }

    int TITLE_TAB_HEIGHT = 0;
    if( role_id == role_id_faction_camp ) {
        TITLE_TAB_HEIGHT = 1;
    }

    base_camps::tab_mode tab_mode = base_camps::TAB_MAIN;

    size_t sel = 0;

    // The following are for managing the right pane scrollbar.
    size_t info_offset = 0;
    nc_color col = c_white;
    std::vector<std::string> name_text;
    std::vector<std::string> mission_text;

    input_context ctxt( "FACTIONS" );
    ctxt.register_action( "UP", to_translation( "Move cursor up" ) );
    ctxt.register_action( "DOWN", to_translation( "Move cursor down" ) );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "PAGE_UP", to_translation( "Fast scroll up" ) );
    ctxt.register_action( "PAGE_DOWN", to_translation( "Fast scroll down" ) );
    ctxt.register_action( "SCROLL_MISSION_INFO_UP" );
    ctxt.register_action( "SCROLL_MISSION_INFO_DOWN" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    std::vector<mission_entry> cur_key_list;

    auto reset_cur_key_list = [&]() {
        cur_key_list = mission_key.entries[0];
        for( const mission_entry &k : mission_key.entries[1] ) {
            bool has = false;
            for( const mission_entry &keys : cur_key_list ) {
                if( is_equal( k.id, keys.id ) ) {
                    has = true;
                    break;
                }
            }
            if( !has ) {
                cur_key_list.push_back( k );
            }
        }
    };

    reset_cur_key_list();

    if( cur_key_list.empty() ) {
        ccb::internal::mission_split::notify_popup_or_headless(
            "talk_function::display_and_choose_opts",
            _( "There are no missions at this colony.  Press Spacebar…" ) );
        return false;
    }

    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<mission_entry> all_entries = cur_key_list;
        if( role_id == role_id_faction_camp ) {
            for( size_t tab_idx = 2; tab_idx < mission_key.entries.size() && tab_idx <= 9; ++tab_idx ) {
                for( const mission_entry &k : mission_key.entries[tab_idx] ) {
                    all_entries.push_back( k );
                }
            }
        }
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( all_entries.size() );
        for( size_t i = 0; i < all_entries.size(); ++i ) {
            options.push_back( {
                static_cast<int>( i ),
                std::to_string( i ),
                all_entries[i].name_display,
                all_entries[i].possible
            } );
        }
        const int chosen = resolve_headless_choice(
                               ccb::core::try_headless_choose(
                                   "talk_function::display_and_choose_opts", title, options, true ),
                               options );
        if( chosen >= 0 && static_cast<size_t>( chosen ) < all_entries.size() &&
            all_entries[chosen].possible ) {
            mission_key.cur_key = all_entries[chosen];
            return true;
        }
        mission_entry dud;
        dud.id = { { No_Mission, "", {}, std::nullopt }, false };
        dud.name_display = "NONE";
        mission_key.cur_key = dud;
        return false;
    }

    size_t part_y = 0;
    size_t part_x = 0;
    size_t maxy = 0;
    size_t maxx = 0;
    size_t info_height = 0;
    size_t info_width = 0;

    catacurses::window w_list;
    catacurses::window w_tabs;
    catacurses::window w_info;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        part_y = TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 4 : 0;
        part_x = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 4 : 0;
        maxy = part_y ? TERMY - 2 * part_y : FULL_SCREEN_HEIGHT;
        maxx = part_x ? TERMX - 2 * part_x : FULL_SCREEN_WIDTH;
        info_height = maxy - 3;
        info_width = maxx - 1 - MAX_FAC_NAME_SIZE;

        w_list = catacurses::newwin( maxy, maxx,
                                     point( part_x, part_y + TITLE_TAB_HEIGHT ) );
        w_info = catacurses::newwin( info_height, info_width,
                                     point( part_x + MAX_FAC_NAME_SIZE, part_y + TITLE_TAB_HEIGHT + 1 ) );

        if( role_id == role_id_faction_camp ) {
            w_tabs = catacurses::newwin( TITLE_TAB_HEIGHT, maxx, point( part_x, part_y ) );
            ui.position( point( part_x, part_y ), point( maxx, maxy + TITLE_TAB_HEIGHT ) );
        } else {
            ui.position( point( part_x, part_y + TITLE_TAB_HEIGHT ), point( maxx, maxy ) );
        }
    } );
    ui.mark_resize();

    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( w_list );
        draw_border( w_list );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w_list, point( 1, 1 ), c_white, name_mission_tabs( omt_pos, role_id, title,
                tab_mode ) );

        std::vector<std::vector<std::string>> folded_names;
        size_t folded_names_lines = 0;
        for( const mission_entry &cur_key_entry : cur_key_list ) {
            std::vector<std::string> f_name = foldstring( cur_key_entry.name_display, MAX_FAC_NAME_SIZE - 5,
                ' ' );
            folded_names_lines += f_name.size();
            folded_names.emplace_back( f_name );
        }

        int name_offset = 0;
        size_t sel_pos = 0;
        // Translate from entry index to line index
        for( size_t i = 0; i < sel; i++ ) {
            sel_pos += folded_names[i].size();
        }

        calcStartPos( name_offset, sel_pos, info_height, folded_names_lines );

        int name_index = 0;
        // Are we so far down the list that we bump into the end?
        bool last_section = folded_names_lines < info_height ||
                            folded_names_lines - info_height <= static_cast<size_t>( name_offset );

        // Translate back from desired line index to the corresponding entry, making sure to round up
        // near the end to ensure the last line gets included.
        if( name_offset > 0 ) {
            for( size_t i = 0; i < cur_key_list.size(); i++ ) {
                name_offset -= folded_names[i].size();
                if( name_offset <= 0 ) {
                    if( name_offset == 0 || last_section ) {
                        name_index++;
                    }
                    break;
                }
                name_index++;
            }
        }

        size_t list_line = 2;
        for( size_t current = name_index; list_line < info_height + 2 &&
             current < cur_key_list.size(); current++ ) {
            nc_color col = current == sel ? h_white : c_white;
            //highlight important missions
            for( const mission_entry &k : mission_key.entries[0] ) {
                if( is_equal( cur_key_list[current].id, k.id ) ) {
                    col = ( current == sel ? h_white : c_yellow );
                    break;
                }
            }
            //dull uncraftable items
            for( const mission_entry &k : mission_key.entries[10] ) {
                if( is_equal( cur_key_list[current].id, k.id ) ) {
                    col = ( current == sel ? h_white : c_dark_gray );
                    break;
                }
            }
            std::vector<std::string> &name_text = folded_names[current];
            if( list_line + name_text.size() > info_height + 2 ) {
                break;  //  Skip last entry that would spill over into the bar.
            }
            for( size_t name_line = 0; name_line < name_text.size(); name_line++ ) {
                print_colored_text( w_list, point( name_line ? 5 : 1, list_line ),
                                    col, col, name_text[name_line] );
                list_line += 1;
            }
        }

        if( folded_names_lines > info_height ) {
            scrollbar()
            .offset_x( 0 )
            .offset_y( 1 )
            .content_size( folded_names_lines )
            .viewport_pos( sel_pos )
            .viewport_size( info_height )
            .apply( w_list );
        }
        wnoutrefresh( w_list );
        werase( w_info );

        // Fold mission text, store it for scrolling
        mission_text = foldstring( mission_key.cur_key.text, info_width - 2, ' ' );
        if( info_height >= mission_text.size() ) {
            info_offset = 0;
        } else if( info_offset + info_height > mission_text.size() ) {
            info_offset = mission_text.size() - info_height;
        }
        if( mission_text.size() > info_height ) {
            scrollbar()
            .offset_x( info_width - 1 )
            .offset_y( 0 )
            .content_size( mission_text.size() )
            .viewport_pos( info_offset )
            .viewport_size( info_height )
            .apply( w_info );
        }
        const size_t end_line = std::min( info_height, mission_text.size() - info_offset );

        // Display the current subset of the mission text.
        for( size_t start_line = 0; start_line < end_line; start_line++ ) {
            print_colored_text( w_info, point( 0, start_line ), col, col,
                                mission_text[start_line + info_offset] );
        }

        wnoutrefresh( w_info );

        if( role_id == role_id_faction_camp ) {
            werase( w_tabs );
            draw_camp_tabs( w_tabs, tab_mode, mission_key.entries );
            wnoutrefresh( w_tabs );
        }
    } );

    while( true ) {
        mission_key.cur_key = cur_key_list[sel];
        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        const int recmax = static_cast<int>( cur_key_list.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;
        if( action == "UP" || action == "SCROLL_UP" || action == "DOWN" || action == "SCROLL_DOWN" ) {
            sel = inc_clamp_wrap( sel, action == "DOWN" || action == "SCROLL_DOWN", cur_key_list.size() );
            info_offset = 0;
        } else if( action == "SCROLL_MISSION_INFO_UP" ) {
            if( info_offset > 0 ) {
                info_offset--;
            }
        } else if( action == "SCROLL_MISSION_INFO_DOWN" ) {
            info_offset++;
        } else if( action == "PAGE_UP" || action == "PAGE_DOWN" ) {
            sel = inc_clamp_wrap( sel, action == "PAGE_UP" ? -scroll_rate : scroll_rate, cur_key_list.size() );
            info_offset = 0;

        } else if( action == "NEXT_TAB" && role_id == role_id_faction_camp ) {
            sel = 0;
            info_offset = 0;

            do {
                if( tab_mode == base_camps::TAB_NW ) {
                    tab_mode = base_camps::TAB_MAIN;
                    reset_cur_key_list();
                } else {
                    tab_mode = static_cast<base_camps::tab_mode>( tab_mode + 1 );
                    cur_key_list = mission_key.entries[tab_mode + 1];
                }
            } while( cur_key_list.empty() );
        } else if( action == "PREV_TAB" && role_id == role_id_faction_camp ) {
            sel = 0;
            info_offset = 0;

            do {
                if( tab_mode == base_camps::TAB_MAIN ) {
                    tab_mode = base_camps::TAB_NW;
                } else {
                    tab_mode = static_cast<base_camps::tab_mode>( tab_mode - 1 );
                }

                if( tab_mode == base_camps::TAB_MAIN ) {
                    reset_cur_key_list();
                } else {
                    cur_key_list = mission_key.entries[size_t( tab_mode ) + 1];
                }
            } while( cur_key_list.empty() );
        } else if( action == "QUIT" ) {
            mission_entry dud;
            dud.id = { {No_Mission, "", {}, std::nullopt}, false};
            dud.name_display = "NONE";
            mission_key.cur_key = dud;
            break;
        } else if( action == "CONFIRM" ) {
            if( mission_key.cur_key.possible ) {
                break;
            } else {
                continue;
            }
        }
    }
    return true;
}

npc_ptr talk_function::companion_choose( const std::map<skill_id, int> &required_skills,
        bool silent_failure )
{
    const map &here = get_map();

    Character &player_character = get_player_character();
    std::vector<npc_ptr> available;
    std::optional<basecamp *> bcp = overmap_buffer.find_camp(
                                        player_character.pos_abs_omt().xy() );

    for( const character_id &elem : g->get_follower_list() ) {
        npc_ptr guy = overmap_buffer.find_npc( elem );
        if( !guy || guy->is_hallucination() ) {
            continue;
        }
        npc_companion_mission c_mission = guy->get_companion_mission();
        // get non-assigned visible followers
        if( player_character.posz() == guy->posz() && !guy->has_companion_mission() &&
            !guy->is_travelling() &&
            ( rl_dist( player_character.pos_abs(), guy->pos_abs() ) <= SEEX * 2 ) &&
            player_character.sees( here, guy->pos_bub( here ) ) ) {
            available.push_back( guy );
        } else if( bcp ) {
            basecamp *player_camp = *bcp;
            std::vector<npc_ptr> camp_npcs = player_camp->get_npcs_assigned();
            if( std::any_of( camp_npcs.begin(), camp_npcs.end(),
            [guy]( const npc_ptr & i ) {
            return ( i == guy ) && ( !guy->has_companion_mission() );
            } ) ) {
                available.push_back( guy );
            }
        } else {
            const tripoint_abs_omt guy_omt_pos = guy->pos_abs_omt();
            std::optional<basecamp *> guy_camp = overmap_buffer.find_camp( guy_omt_pos.xy() );
            if( guy_camp ) {
                // get NPCs assigned to guard a remote base
                basecamp *temp_camp = *guy_camp;
                std::vector<npc_ptr> assigned_npcs = temp_camp->get_npcs_assigned();
                if( std::any_of( assigned_npcs.begin(), assigned_npcs.end(),
                [guy]( const npc_ptr & i ) {
                return ( i == guy ) && ( !guy->has_companion_mission() );
                } ) ) {
                    available.push_back( guy );
                }
            }
        }
    }
    if( available.empty() ) {
        if( !silent_failure ) {
            ccb::internal::mission_split::notify_popup_or_headless(
                "talk_function::companion_choose",
                _( "You don't have any companions to send out…" ) );
        }
        return nullptr;
    }
    std::vector<uilist_entry> npc_menu;
    available = companion_sort( available, required_skills );
    std::vector<comp_rank> rankings = companion_rank( available );

    int x = 0;
    std::string menu_header;

    if( silent_failure ) {
        menu_header = left_justify( _( "Do you want to send someone else?" ), 51 );
    } else {
        menu_header = left_justify( _( "Who do you want to send?" ), 51 );
    }

    if( required_skills.empty() ) {
        menu_header += _( "[ COMBAT : SURVIVAL : INDUSTRY ]" );
    }
    for( const npc_ptr &e : available ) {
        std::string npc_desc;
        bool can_do = true;
        if( e->mission == NPC_MISSION_CAMP_RESIDENT ) {
            //~ %1$s: npc name
            npc_desc = string_format( pgettext( "companion", "%1$s (Camp resident)" ), e->get_name() );
        } else if( e->mission == NPC_MISSION_GUARD_ALLY ) {
            //~ %1$s: npc name
            npc_desc = string_format( pgettext( "companion", "%1$s (Guarding)" ), e->get_name() );
        } else {
            npc_desc = e->get_name();
        }
        if( required_skills.empty() ) {
            npc_desc = string_format( pgettext( "companion ranking", "%s [ %4d : %4d : %4d ]" ),
                                      left_justify( npc_desc, 51 ), rankings[x].combat,
                                      rankings[x].survival, rankings[x].industry );
        } else {
            npc_desc = left_justify( npc_desc, 51 );
            bool first = true;
            for( const std::pair<const skill_id, int> &skill_tested : required_skills ) {
                if( first ) {
                    first = false;
                } else {
                    npc_desc += ", ";
                }
                skill_id skill_tested_id = skill_tested.first;
                int skill_level = skill_tested.second;
                if( skill_level == 0 ) {
                    //~ %1$s: skill name, %2$d: companion skill level
                    npc_desc += string_format( pgettext( "companion skill", "%1$s %2$d" ),
                                               skill_tested_id.obj().name(),
                                               e->get_knowledge_level( skill_tested_id ) );
                } else {
                    //~ %1$s: skill name, %2$d: companion skill level, %3$d: skill requirement
                    npc_desc += string_format( pgettext( "companion skill", "%1$s %2$d/%3$d" ),
                                               skill_tested_id.obj().name(),
                                               e->get_knowledge_level( skill_tested_id ),
                                               skill_level );
                    can_do &= e->get_knowledge_level( skill_tested_id ) >= skill_level;
                }
            }
        }
        uilist_entry npc_entry = uilist_entry( x, can_do, -1, npc_desc );
        npc_menu.push_back( npc_entry );
        x++;
    }
    const int npc_choice = choose_uilist_entries_or_headless(
                               "talk_function::companion_choose", menu_header, npc_menu );
    if( npc_choice < 0 || static_cast<size_t>( npc_choice ) >= available.size() ) {
        if( !silent_failure ) {
            ccb::internal::mission_split::notify_popup_or_headless(
                "talk_function::companion_choose", _( "You choose to send no one…" ) );
        }
        return nullptr;
    }

    return available[npc_choice];
}
