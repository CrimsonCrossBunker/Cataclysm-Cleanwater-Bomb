#include "faction_camp.h" // IWYU pragma: associated

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "basecamp.h"
#include "catacharset.h"
#include "character.h"
#include "color.h"
#include "cursesdef.h"
#include "domains/camp/camp_internal.h"
#include "faction.h"
#include "game.h"
#include "legacy_frontends/input/input_context.h"
#include "input_enums.h"
#include "legacy_frontends/menus/faction_camp_ui.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "localized_comparator.h"
#include "messages.h"
#include "mission_companion.h"
#include "npc.h"
#include "npctalk.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "overmapbuffer.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "skill.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "enums.h"
#include "game_constants.h"
#include "stomach.h"

namespace ccb::internal::camp_split
{

void notify_popup_or_headless( const char *source, const std::string &msg,
                               const PopupFlags flags )
{
    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
        add_msg( m_info, "%s", msg );
    }
    ccb::legacy_frontends::menus::notify_gameplay_popup( source, msg, static_cast<int>( flags ) );
}

bool confirm_yn_or_headless( const char *source, const std::string &msg )
{
    return ccb::legacy_frontends::menus::confirm_gameplay_yn( source, msg );
}

int choose_string_list_or_headless( const char *source, const std::string &title,
                                    const std::vector<std::string> &entries )
{
    return ccb::legacy_frontends::menus::choose_gameplay_label( source, title, entries );
}

bool query_int_or_headless( const char *source, int &result, bool /*show_default*/,
                            const std::string &text )
{
    if( const std::optional<int> val = ccb::legacy_frontends::menus::prompt_gameplay_int(
                                           source, text, result ) ) {
        result = *val;
        return true;
    }
    return false;
}

int choose_crafter_or_headless( const std::vector<npc_ptr> &assigned_npcs, const recipe &making )
{
    std::vector<const npc *> ptrs;
    ptrs.reserve( assigned_npcs.size() );
    for( const npc_ptr &guy : assigned_npcs ) {
        ptrs.push_back( guy.get() );
    }
    return ccb::legacy_frontends::menus::choose_camp_crafter_ui( ptrs, making );
}

bool negotiate_recruit_offer_or_headless( const basecamp &camp, const npc &recruit,
        int &appeal, int &food_desire )
{
    int rec_m = 0;
    int headless_iters = 0;
    while( true ) {
        if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() && ++headless_iters > 64 ) {
            notify_popup_or_headless(
                "basecamp::recruit_return",
                _( "You decide you aren't interested…" ) );
            return false;
        }
        std::string description = _( "NPC Overview:\n\n" );
        description += string_format( _( "Name:  %s\n\n" ), right_justify( recruit.get_name(), 20 ) );
        description += string_format( _( "Strength:        %10d\n" ), recruit.get_str_base() );
        description += string_format( _( "Dexterity:       %10d\n" ), recruit.get_dex_base() );
        description += string_format( _( "Intelligence:    %10d\n" ), recruit.get_int_base() );
        description += string_format( _( "Perception:      %10d\n\n" ), recruit.get_per_base() );
        description += _( "Top 3 Skills:\n" );

        const auto skillslist = Skill::get_skills_sorted_by(
        [&]( const Skill & a, const Skill & b ) {
            const int level_a = recruit.get_skill_level( a.ident() );
            const int level_b = recruit.get_skill_level( b.ident() );
            return localized_compare( std::make_pair( -level_a, a.name() ),
                                      std::make_pair( -level_b, b.name() ) );
        } );

        description += string_format( "%s:          %4d\n", right_justify( skillslist[0]->name(), 12 ),
                                      static_cast<int>( recruit.get_skill_level( skillslist[0]->ident() ) ) );
        description += string_format( "%s:          %4d\n", right_justify( skillslist[1]->name(), 12 ),
                                      static_cast<int>( recruit.get_skill_level( skillslist[1]->ident() ) ) );
        description += string_format( "%s:          %4d\n\n", right_justify( skillslist[2]->name(), 12 ),
                                      static_cast<int>( recruit.get_skill_level( skillslist[2]->ident() ) ) );

        description += _( "Asking for:\n" );
        description += string_format( _( "> Food:     %10d days\n\n" ), food_desire );
        description += string_format( _( "Faction Food:%9d days\n\n" ),
                                      camp.camp_food_supply_days( NO_EXERCISE ) );
        description += string_format( _( "Recruit Chance: %10d%%\n\n" ),
                                      std::min( 100 * ( 10 + appeal ) / 20, 100 ) );
        description += _( "Select an option:" );

        std::vector<std::string> rec_options;
        rec_options.reserve( 4 );
        rec_options.emplace_back( _( "Increase Food" ) );
        rec_options.emplace_back( _( "Decrease Food" ) );
        rec_options.emplace_back( _( "Make Offer" ) );
        rec_options.emplace_back( _( "Not Interested" ) );

        rec_m = choose_string_list_or_headless(
                    "basecamp::recruit_return", description, rec_options );
        if( rec_m < 0 || rec_m == 3 || static_cast<size_t>( rec_m ) >= rec_options.size() ) {
            notify_popup_or_headless(
                "basecamp::recruit_return",
                _( "You decide you aren't interested…" ) );
            return false;
        }

        if( rec_m == 0 && food_desire + 1 <= camp.camp_food_supply_days( NO_EXERCISE ) ) {
            food_desire++;
            appeal++;
        }
        if( rec_m == 1 ) {
            if( food_desire > 0 ) {
                food_desire--;
                appeal--;
            }
        }
        if( rec_m == 2 ) {
            return true;
        }
    }
}


} // namespace ccb::internal::camp_split

using namespace ccb::internal::camp_split;

int ccb::legacy_frontends::menus::choose_camp_crafter_ui(
    const std::vector<const npc *> &assigned_npcs, const recipe &making )
{
    const std::string crafter_title = _( "Choose a companion to craft" );
    const bool is_headless = ccb::legacy_frontends::menus::is_gameplay_prompt_headless();
    std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> options;
    options.reserve( assigned_npcs.size() );
    int i = 0;
    for( const npc *const guy : assigned_npcs ) {
        if( guy != nullptr ) {
            const bool has_skills = making.skill_used.is_null() ||
                                    guy->get_skill_level( making.skill_used ) >= making.get_difficulty( *guy );
            const bool has_profs = making.character_has_required_proficiencies( *guy );
            const bool is_available_for_work = !guy->has_companion_mission();
            const bool can_be_picked = has_skills && has_profs && is_available_for_work;
            std::string refusal_reason;
            if( !has_skills ) {
                refusal_reason = _( "lacks necessary skills" );
            } else if( !has_profs ) {
                refusal_reason = _( "lacks necessary proficiencies" );
            } else if( !is_available_for_work ) {
                refusal_reason = _( "already working on something else" );
            }
            if( is_headless ) {
                std::string label = guy->disp_name();
                if( !refusal_reason.empty() ) {
                    label += string_format( " (%s)", refusal_reason );
                }
                options.emplace_back( i, std::to_string( i ), label, can_be_picked );
            } else {
                const std::string refuse_string = string_format( "<color_red>%s</color>", refusal_reason );
                options.emplace_back( i, std::to_string( i ), guy->disp_name(), can_be_picked,
                                      -1, "", refuse_string, true );
            }
            i++;
        }
    }
    ccb::legacy_frontends::menus::gameplay_menu_config cfg;
    cfg.title = crafter_title;
    return ccb::legacy_frontends::menus::choose_gameplay_menu(
               "basecamp::start_crafting", cfg, options );
}

recipe_id base_camps::select_camp_option( const std::map<recipe_id, translation> &pos_options,
        const std::string &option )
{
    std::vector<std::string> pos_names;
    int choice = 0;

    pos_names.reserve( pos_options.size() );
    for( const auto &it : pos_options ) {
        pos_names.push_back( it.second.translated() );
    }

    std::sort( pos_names.begin(), pos_names.end(), localized_compare );

    std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> options;
    options.reserve( pos_names.size() );
    for( size_t i = 0; i < pos_names.size(); ++i ) {
        const size_t p = pos_names[i].find( "  " );
        if( p == std::string::npos ) {
            options.emplace_back( static_cast<int>( i ), std::to_string( i ), pos_names[i], true );
        } else {
            options.emplace_back( static_cast<int>( i ), std::to_string( i ),
                                  pos_names[i].substr( 0, p ), true, -1,
                                  wrap60( pos_names[i].substr( p + 2, pos_names[i].size() ) ) );
        }
    }
    ccb::legacy_frontends::menus::gameplay_menu_config cfg;
    cfg.title = option;
    cfg.desc_enabled = true;
    choice = ccb::legacy_frontends::menus::choose_gameplay_menu(
                 "base_camps::select_camp_option", cfg, options );

    if( choice < 0 || static_cast<size_t>( choice ) >= pos_names.size() ) {
        notify_popup_or_headless( "base_camps::select_camp_option", _( "You choose to wait…" ) );
        return recipe_id::NULL_ID();
    }

    std::string selected_name = pos_names[choice];

    std::map<recipe_id, translation>::const_iterator iter = find_if( pos_options.begin(),
    pos_options.end(), [selected_name]( const std::pair<const recipe_id, translation> &node ) {
        return node.second.translated() == selected_name;
    } );
    return iter->first;
}


void basecamp::player_eats_meal()
{
    const std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> options = {
        { 1, "1", _( "Snack" ), true, '1' },
        { 2, "2", _( "Meal" ), true, '2' },
        { 3, "3", _( "Just stuff your face.  You're hungry!" ), true, '3' }
    };
    ccb::legacy_frontends::menus::gameplay_menu_config cfg;
    cfg.text = _( "Have a meal?" );
    std::string ret_act;
    const int chosen_meal = ccb::legacy_frontends::menus::choose_gameplay_menu(
                                "basecamp::player_eats_meal", cfg, options, nullptr, &ret_act );
    if( ret_act != "CONFIRM" || chosen_meal < 1 || chosen_meal > 3 ) {
        notify_popup_or_headless(
            "basecamp::player_eats_meal",
            _( "You decide not to have anything after all." ) );
        return;
    }
    int kcal_to_eat = chosen_meal * 750 - 250; // 500, 1250, 2000 kcal
    Character &you = get_player_character();
    const int &food_available = fac()->food_supply().kcal();
    if( food_available <= 0 ) {
        notify_popup_or_headless(
            "basecamp::player_eats_meal",
            _( "You check storage for some food, but there is nothing but dust and cobwebs…" ) );
        return;
    } else if( food_available <= kcal_to_eat ) {
        add_msg( _( "There's only one meal left.  Guess that's dinner!" ) );
        kcal_to_eat = food_available;
    }
    nutrients dinner = camp_food_supply( -kcal_to_eat );
    feed_workers( you, dinner, true );
}


void basecamp::worker_assignment_ui()
{
    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
        validate_assignees();
        g->validate_npc_followers();
        std::vector<npc *> followers;
        overmap_buffer.populate_followers_vec( followers, true, true );
        if( followers.empty() ) {
            notify_popup_or_headless(
                "basecamp::worker_assignment_ui",
                _( "You have no companions following you." ) );
            return;
        }
        std::vector<std::string> labels;
        labels.reserve( followers.size() );
        for( const npc *f : followers ) {
            labels.push_back( f->disp_name() );
        }
        const int chosen = ccb::legacy_frontends::menus::choose_gameplay_label(
                               "basecamp::worker_assignment_ui",
                               _( "Assign companion to camp" ), labels );
        if( chosen >= 0 && static_cast<size_t>( chosen ) < followers.size() ) {
            talk_function::assign_camp( *followers[chosen] );
        }
        return;
    }
    int entries_per_page = 0;
    catacurses::window w_followers;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        const point term( TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 : 0,
                          TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0 );

        w_followers = catacurses::newwin( FULL_SCREEN_HEIGHT, FULL_SCREEN_WIDTH,
                                          point( term.y, term.x ) );
        entries_per_page = FULL_SCREEN_HEIGHT - 5;

        ui.position_from_window( w_followers );
    } );
    ui.mark_resize();

    size_t selection = 0;
    input_context ctxt( "FACTION_MANAGER" );
    ctxt.register_action( "INSPECT_NPC" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    validate_assignees();
    g->validate_npc_followers();

    std::vector<npc *> followers;
    npc *cur_npc = nullptr;

    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( w_followers );

        // entries_per_page * page number
        const size_t top_of_page = entries_per_page * ( selection / entries_per_page );

        mvwvline( w_followers, point( 45, 0 ), BORDER_COLOR, LINE_XOXO, FULL_SCREEN_HEIGHT - 2 ) ;
        draw_border( w_followers );
        const nc_color col = c_white;
        const std::string no_npcs = _( "You have no companions following you." );
        if( !followers.empty() ) {
            draw_scrollbar( w_followers, selection, entries_per_page, followers.size(),
                            point( 0, 3 ) );
            for( size_t i = top_of_page; i < followers.size(); i++ ) {
                const int y = i - top_of_page + 3;
                trim_and_print( w_followers, point( 1, y ), 43, selection == i ? hilite( col ) : col,
                                followers[i]->disp_name() );
            }
        } else {
            mvwprintz( w_followers, point( 1, 4 ), c_light_red, no_npcs );
        }
        mvwprintz( w_followers, point( 1, FULL_SCREEN_HEIGHT - 2 ), c_light_gray,
                   _( "Press %s to inspect this follower." ), ctxt.get_desc( "INSPECT_NPC" ) );
        mvwprintz( w_followers, point( 1, FULL_SCREEN_HEIGHT - 1 ), c_light_gray,
                   _( "Press %s to assign this follower to this camp." ), ctxt.get_desc( "CONFIRM" ) );
        wnoutrefresh( w_followers );
    } );

    while( true ) {
        // create a list of npcs stationed at this camp
        overmap_buffer.populate_followers_vec( followers, true, true );
        cur_npc = nullptr;
        if( !followers.empty() ) {
            cur_npc = followers[selection];
        }

        ui_manager::redraw();
        const std::string action = ctxt.handle_input();
        if( action == "INSPECT_NPC" ) {
            if( cur_npc ) {
                cur_npc->disp_info();
            }
        } else if( navigate_ui_list( action, selection, 5, followers.size(), true ) ) {
        } else if( action == "CONFIRM" ) {
            if( !followers.empty() && cur_npc ) {
                talk_function::assign_camp( *cur_npc );
            }
        } else if( action == "QUIT" ) {
            break;
        }
    }
}

void basecamp::job_assignment_ui()
{
    if( ccb::legacy_frontends::menus::is_gameplay_prompt_headless() ) {
        validate_assignees();
        std::vector<npc *> stationed_npcs;
        for( const auto &elem : get_npcs_assigned() ) {
            if( elem ) {
                stationed_npcs.push_back( elem.get() );
            }
        }
        if( stationed_npcs.empty() ) {
            notify_popup_or_headless(
                "basecamp::job_assignment_ui",
                _( "There are no NPCs stationed here" ) );
            return;
        }
        std::vector<std::string> worker_labels;
        worker_labels.reserve( stationed_npcs.size() );
        for( const npc *n : stationed_npcs ) {
            worker_labels.push_back( n->disp_name() );
        }
        const int worker_idx = ccb::legacy_frontends::menus::choose_gameplay_label(
                                   "basecamp::job_assignment_ui",
                                   _( "Job/Priority" ), worker_labels );
        if( worker_idx < 0 || static_cast<size_t>( worker_idx ) >= stationed_npcs.size() ) {
            return;
        }
        npc *cur_npc = stationed_npcs[worker_idx];
        std::vector<activity_id> job_vec = cur_npc->job.get_prioritised_vector();
        std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> job_options;
        job_options.reserve( job_vec.size() + 2 );
        job_options.emplace_back( 0, "clear", _( "Clear all priorities" ), true );
        job_options.emplace_back( 1, "set_all", _( "Set all priorities" ), true );
        for( size_t j = 0; j < job_vec.size(); ++j ) {
            player_activity test_act = player_activity( job_vec[j] );
            const int priority = cur_npc->job.get_priority_of_job( job_vec[j] );
            job_options.emplace_back(
                static_cast<int>( j + 2 ),
                test_act.id().str(),
                string_format( _( "%s : %s" ), test_act.get_verb(), std::to_string( priority ) ),
                true
            );
        }
        ccb::legacy_frontends::menus::gameplay_menu_config cfg;
        cfg.text = _( "Assign job priority (0 to disable)" );
        const int job_ret = ccb::legacy_frontends::menus::choose_gameplay_menu(
                                "basecamp::job_assignment_ui", cfg, job_options );
        if( job_ret == 0 ) {
            cur_npc->job.clear_all_priorities();
        } else if( job_ret == 1 ) {
            int priority = 0;
            query_int_or_headless( "basecamp::job_assignment_ui", priority, false,
                                   _( "Priority for all jobs " ) );
            cur_npc->job.set_all_priorities( priority );
        } else if( job_ret > 1 && job_ret <= static_cast<int>( job_vec.size() ) + 1 ) {
            activity_id sel_job = job_vec[size_t( job_ret - 2 )];
            player_activity test_act = player_activity( sel_job );
            int priority = 0;
            query_int_or_headless( "basecamp::job_assignment_ui", priority, false,
                                   string_format( _( "Priority for %s " ), test_act.get_verb() ) );
            cur_npc->job.set_task_priority( sel_job, priority );
        }
        return;
    }
    int entries_per_page = 0;
    catacurses::window w_jobs;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        const point term( TERMY > FULL_SCREEN_HEIGHT ? ( TERMY - FULL_SCREEN_HEIGHT ) / 2 : 0,
                          TERMX > FULL_SCREEN_WIDTH ? ( TERMX - FULL_SCREEN_WIDTH ) / 2 : 0 );

        w_jobs = catacurses::newwin( FULL_SCREEN_HEIGHT, FULL_SCREEN_WIDTH,
                                     point( term.y, term.x ) );

        entries_per_page = FULL_SCREEN_HEIGHT - 5;

        ui.position_from_window( w_jobs );
    } );
    ui.mark_resize();

    size_t selection = 0;
    input_context ctxt( "FACTION_MANAGER" );
    ctxt.register_action( "INSPECT_NPC" );
    ctxt.register_navigate_ui_list();
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    validate_assignees();

    std::vector<npc *> stationed_npcs;
    npc *cur_npc = nullptr;

    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( w_jobs );
        const size_t top_of_page = entries_per_page * ( selection / entries_per_page );
        mvwvline( w_jobs, point( 45, 0 ), BORDER_COLOR, LINE_XOXO, FULL_SCREEN_HEIGHT - 2 );
        draw_border( w_jobs );
        mvwprintz( w_jobs, point( 46, 1 ), c_white, _( "Job/Priority" ) );
        const nc_color col = c_white;
        const std::string no_npcs = _( "There are no NPCs stationed here" );
        if( !stationed_npcs.empty() ) {
            draw_scrollbar( w_jobs, selection, entries_per_page, stationed_npcs.size(),
                            point( 0, 3 ) );
            for( size_t i = top_of_page; i < stationed_npcs.size(); i++ ) {
                const int y = i - top_of_page + 3;
                trim_and_print( w_jobs, point( 1, y ), 43, selection == i ? hilite( col ) : col,
                                stationed_npcs[i]->disp_name() );
            }
            if( selection < stationed_npcs.size() ) {
                int start_y = 3;
                if( cur_npc ) {
                    if( cur_npc->has_job() ) {
                        for( activity_id &elem : cur_npc->job.get_prioritised_vector() ) {
                            const int priority = cur_npc->job.get_priority_of_job( elem );
                            player_activity test_act = player_activity( elem );
                            mvwprintz( w_jobs, point( 46, start_y ), c_light_gray, string_format( _( "%s : %s" ),
                                    test_act.get_verb(), std::to_string( priority ) ) );
                            start_y++;
                        }
                    } else {
                        mvwprintz( w_jobs, point( 46, start_y ), c_light_red, _( "No current job." ) );
                    }
                }
            } else {
                mvwprintz( w_jobs, point( 46, 4 ), c_light_red, no_npcs );
            }
        } else {
            mvwprintz( w_jobs, point( 46, 4 ), c_light_red, no_npcs );
        }
        mvwprintz( w_jobs, point( 1, FULL_SCREEN_HEIGHT - 2 ), c_light_gray,
                   _( "Press %s to inspect this follower." ), ctxt.get_desc( "INSPECT_NPC" ) );
        mvwprintz( w_jobs, point( 1, FULL_SCREEN_HEIGHT - 1 ), c_light_gray,
                   _( "Press %s to change this workers job priorities." ), ctxt.get_desc( "CONFIRM" ) );
        wnoutrefresh( w_jobs );
    } );

    while( true ) {
        // create a list of npcs stationed at this camp
        stationed_npcs.clear();
        for( const auto &elem : get_npcs_assigned() ) {
            if( elem ) {
                stationed_npcs.push_back( elem.get() );
            }
        }
        cur_npc = nullptr;
        // entries_per_page * page number
        if( !stationed_npcs.empty() ) {
            cur_npc = stationed_npcs[selection];
        }

        ui_manager::redraw();

        const std::string action = ctxt.handle_input();
        if( action == "INSPECT_NPC" ) {
            if( cur_npc ) {
                cur_npc->disp_info();
            }
        } else if( navigate_ui_list( action, selection, 5, stationed_npcs.size(), true ) ) {
        } else if( action == "CONFIRM" ) {
            if( cur_npc ) {
                while( true ) {
                    int count = 0;
                    std::vector<activity_id> job_vec = cur_npc->job.get_prioritised_vector();
                    std::vector<ccb::legacy_frontends::menus::gameplay_menu_option> job_opts;
                    job_opts.reserve( job_vec.size() + 2 );
                    job_opts.emplace_back( count++, "clear", _( "Clear all priorities" ), true, 'C' );
                    job_opts.emplace_back( count++, "set_all", _( "Set all priorities" ), true, 'S' );
                    for( const activity_id &elem : job_vec ) {
                        player_activity test_act = player_activity( elem );
                        const int priority = cur_npc->job.get_priority_of_job( elem );
                        job_opts.emplace_back(
                            count++, test_act.id().str(),
                            string_format( _( "%s : %s" ), test_act.get_verb(), std::to_string( priority ) ),
                            true );
                    }
                    ccb::legacy_frontends::menus::gameplay_menu_config cfg;
                    cfg.text = _( "Assign job priority (0 to disable)" );
                    const int smenu_ret = ccb::legacy_frontends::menus::choose_gameplay_menu(
                                              "basecamp::job_assignment_ui", cfg, job_opts );
                    if( smenu_ret == ccb::legacy_frontends::menus::GAMEPLAY_PROMPT_CANCEL || smenu_ret < 0 ) {
                        break;
                    }
                    if( smenu_ret == 0 ) {
                        cur_npc->job.clear_all_priorities();
                    } else if( smenu_ret == 1 ) {
                        int priority = 0;
                        query_int_or_headless( "basecamp::job_assignment_ui", priority, false,
                                               _( "Priority for all jobs " ) );
                        cur_npc->job.set_all_priorities( priority );
                    } else if( smenu_ret > 1 && smenu_ret <= static_cast<int>( job_vec.size() ) + 1 ) {
                        activity_id sel_job = job_vec[size_t( smenu_ret - 2 )];
                        player_activity test_act = player_activity( sel_job );
                        int priority = 0;
                        query_int_or_headless( "basecamp::job_assignment_ui", priority, false,
                                               string_format( _( "Priority for %s " ), test_act.get_verb() ) );
                        cur_npc->job.set_task_priority( sel_job, priority );
                    } else {
                        break;
                    }
                }
            }
        } else if( action == "QUIT" ) {
            break;
        }
    }
}


// window manipulation
void talk_function::draw_camp_tabs( const catacurses::window &win,
                                    const base_camps::tab_mode cur_tab,
                                    const std::vector<std::vector<mission_entry>> &entries )
{
    werase( win );
    const int width = getmaxx( win );
    mvwhline( win, point( 0, 2 ), BORDER_COLOR, LINE_OXOX, width );

    std::vector<std::string> tabs( base_camps::all_directions.size() );
    for( const auto &direction : base_camps::all_directions ) {
        tabs.at( direction.second.tab_order ) = direction.second.tab_title.translated();
    }
    const int tab_step = 3;
    int tab_space = 1;
    int tab_x = 0;
    for( auto &t : tabs ) {
        bool tab_empty = entries[tab_x + 1].empty();
        draw_subtab( win, tab_space, t, tab_x == cur_tab, false, tab_empty );
        tab_space += tab_step + utf8_width( t );
        tab_x++;
    }
    wnoutrefresh( win );
}

