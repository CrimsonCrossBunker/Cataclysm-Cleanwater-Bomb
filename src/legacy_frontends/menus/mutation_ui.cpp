#include "character.h" // IWYU pragma: associated

#include <algorithm> //std::min
#include <cmath>
#include <cstddef>
#include <cstring>
#include <functional>
#include <set>
#include <string>
#include <unordered_map>

#include "avatar.h"
#include "calendar.h"
#include "cata_imgui.h"
#include "cata_utility.h"
#include "color.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "cursesdef.h"
#include "dialogue.h"
#include "domains/systems/systems_internal.h"
#include "enums.h"
#include "game_constants.h"
#include "imgui/imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "inventory.h"
#include "localized_comparator.h"
#include "magic.h"
#include "legacy_frontends/menus/spellbook_callback.h"
#include "mutation.h"
#include "npc.h"
#include "npc_attack.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/popup.h"
#include "requirements.h"
#include "string_formatter.h"
#include "translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
namespace
{
enum class mutation_menu_mode {
    activating,
    examining,
    reassigning,
    hiding
};
enum class mutation_tab_mode {
    active,
    passive,
    none
};
} // namespace
// '!' and '=' are uses as default bindings in the menu
static const invlet_wrapper
mutation_chars( "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ\"#&()*+./:;@[\\]^_{|}" );

static void draw_exam_window( const catacurses::window &win, const int border_y )
{
    const int width = getmaxx( win );
    wattron( win, BORDER_COLOR );
    mvwaddch( win, point( 0, border_y ), LINE_XXXO );
    mvwhline( win, point( 1, border_y ), LINE_OXOX, width - 2 );
    mvwaddch( win, point( width - 1, border_y ), LINE_XOXX );
    wattroff( win, BORDER_COLOR );
}

static const auto shortcut_desc = []( std::string_view comment, const std::string &keys )
{
    return string_format( comment, string_format( "[<color_yellow>%s</color>]", keys ) );
};

// needs extensive improvement

static std::optional<trait_id> GetTrait( const std::vector<trait_id> &active,
        const std::vector<trait_id> &passive,
        int cursor, mutation_tab_mode tab_mode )
{
    std::optional<trait_id> mut_id;
    if( tab_mode == mutation_tab_mode::active ) {
        mut_id = active[cursor];
    } else if( tab_mode == mutation_tab_mode::passive ) {
        mut_id = passive[cursor];
    }
    return mut_id;
}

static void show_mutations_titlebar( const catacurses::window &window,
                                     const mutation_menu_mode menu_mode, const input_context &ctxt )
{
    werase( window );
    std::string desc;
    if( menu_mode == mutation_menu_mode::reassigning ) {
        desc += std::string( _( "Reassigning." ) ) + "  " +
                _( "Select a mutation to reassign or press [<color_yellow>SPACE</color>] to cancel. " );
    }
    if( menu_mode == mutation_menu_mode::activating ) {
        desc += colorize( _( "Activating" ),
                          c_green ) + "  " + shortcut_desc( _( "%s Examine, " ),
                              ctxt.get_desc( "TOGGLE_EXAMINE" ) );
    }
    if( menu_mode == mutation_menu_mode::examining ) {
        desc += colorize( _( "Examining" ),
                          c_light_blue ) + "  " + shortcut_desc( _( "%s Activate, " ),
                              ctxt.get_desc( "TOGGLE_EXAMINE" ) );
    }
    if( menu_mode == mutation_menu_mode::hiding ) {
        desc += colorize( _( "Hiding" ), c_cyan ) + "  " + shortcut_desc( _( "%s Activate, " ),
            ctxt.get_desc( "TOGGLE_EXAMINE" ) );
    }
    if( menu_mode != mutation_menu_mode::reassigning ) {
        desc += shortcut_desc( _( "%s Reassign, " ), ctxt.get_desc( "REASSIGN" ) );
    }
    desc += shortcut_desc( _( "%s Toggle sprite visibility, " ), ctxt.get_desc( "TOGGLE_SPRITE" ) );
    desc += shortcut_desc( _( "%s Change keybindings." ), ctxt.get_desc( "HELP_KEYBINDINGS" ) );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    fold_and_print( window, point( 1, 0 ), getmaxx( window ) - 1, c_white, desc );
    wnoutrefresh( window );
}

void avatar::power_mutations()
{
    std::vector<trait_id> passive;
    std::vector<trait_id> active;
    for( std::pair<const trait_id, trait_data> &mut : cached_mutations ) {
        if( mut.second.corrupted > 0 ) {
            continue;
        }
        if( !mut.first->player_display ) {
            continue;
        }
        if( !mut.first->activated ) {
            passive.push_back( mut.first );
        } else {
            active.push_back( mut.first );
        }
        // New mutations are initialized with no key at all, so we have to do this here.
        if( mut.second.key == ' ' ) {
            for( const char &letter : mutation_chars ) {
                if( trait_by_invlet( letter ).is_null() && mut.first->activated ) {
                    mut.second.key = letter;
                    break;
                }
            }
        }
    }

    // maximal number of rows in both columns
    const int mutations_count = std::max( passive.size(), active.size() );
    const int TITLE_HEIGHT = 2;

    const int DESCRIPTION_HEIGHT = 5;
    // + lines with text in titlebar, local
    const int HEADER_LINE_Y = TITLE_HEIGHT + 1;
    const int list_start_y = HEADER_LINE_Y + 2;

    // Main window
    /** Total required height is:
    * top frame line:                                         + 1
    * height of title window:                                 + TITLE_HEIGHT
    * line after the title:                                   + 1
    * line with active/passive mutation captions:               + 1
    * height of the biggest list of active/passive mutations:   + mutations_count
    * line before mutation description:                         + 1
    * height of description window:                           + DESCRIPTION_HEIGHT
    * bottom frame line:                                      + 1
    * TOTAL: TITLE_HEIGHT + mutations_count + DESCRIPTION_HEIGHT + 5
    */

    int HEIGHT = 0;
    int WIDTH = 0;
    catacurses::window wBio;

    int DESCRIPTION_LINE_Y = 0;
    catacurses::window w_description;

    catacurses::window w_title;

    int second_column = 0;

    int scroll_position = 0;
    int examine_pos = 0;
    int cursor = 0;
    int max_scroll_position = 0;
    int list_height = 0;
    int half_list_view_location = 0;
    mutation_menu_mode menu_mode = mutation_menu_mode::activating;
    mutation_tab_mode tab_mode;
    if( !active.empty() ) {
        tab_mode = mutation_tab_mode::active;
    } else if( !passive.empty() ) {
        tab_mode = mutation_tab_mode::passive;
    } else {
        tab_mode = mutation_tab_mode::none;
    }

    const auto recalc_max_scroll_position = [&]() {
        list_height = ( menu_mode == mutation_menu_mode::examining ?
                        DESCRIPTION_LINE_Y : HEIGHT - 1 ) - list_start_y;
        max_scroll_position = mutations_count - list_height;
        half_list_view_location = list_height / 2;
        if( max_scroll_position < 0 ) {
            scroll_position = 0;
        } else if( scroll_position > max_scroll_position ) {
            scroll_position = max_scroll_position;
        }
    };

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        HEIGHT = std::min( TERMY, std::max( FULL_SCREEN_HEIGHT,
                                            TITLE_HEIGHT + mutations_count + DESCRIPTION_HEIGHT + 5 ) );
        WIDTH = FULL_SCREEN_WIDTH + ( TERMX - FULL_SCREEN_WIDTH ) / 2;
        const point START( ( TERMX - WIDTH ) / 2, ( TERMY - HEIGHT ) / 2 );
        wBio = catacurses::newwin( HEIGHT, WIDTH, START );

        // Description window @ the bottom of the bionic window
        const int DESCRIPTION_START_Y = START.y + HEIGHT - DESCRIPTION_HEIGHT - 1;
        DESCRIPTION_LINE_Y = DESCRIPTION_START_Y - START.y - 1;
        w_description = catacurses::newwin( DESCRIPTION_HEIGHT, WIDTH - 2,
                                            point( START.x + 1, DESCRIPTION_START_Y ) );

        // Title window
        const int TITLE_START_Y = START.y + 1;
        w_title = catacurses::newwin( TITLE_HEIGHT, WIDTH - 2,
                                      point( START.x + 1, TITLE_START_Y ) );

        recalc_max_scroll_position();
        examine_pos = 0;

        // X-coordinate of the list of active mutations
        second_column = 32 + ( TERMX - FULL_SCREEN_WIDTH ) / 4;

        ui.position_from_window( wBio );
    } );
    ui.mark_resize();

    input_context ctxt( "MUTATIONS", keyboard_mode::keychar );
    ctxt.register_updown();
    ctxt.register_action( "ANY_INPUT" );
    ctxt.register_action( "TOGGLE_EXAMINE" );
    ctxt.register_action( "TOGGLE_SPRITE" );
    ctxt.register_action( "REASSIGN" );
    ctxt.register_action( "NEXT_TAB" );
    ctxt.register_action( "PREV_TAB" );
    ctxt.register_action( "SCROLL_TRAIT_INFO_UP" );
    ctxt.register_action( "SCROLL_TRAIT_INFO_DOWN" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "QUIT" );
#if defined(__ANDROID__)
    for( const auto &p : passive ) {
        ctxt.register_manual_key( cached_mutations[p].key, p.obj().name() );
    }
    for( const auto &a : active ) {
        ctxt.register_manual_key( cached_mutations[a].key, a.obj().name() );
    }
#endif

    std::optional<trait_id> examine_id;

    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( wBio );
        draw_border( wBio, BORDER_COLOR, _( "Mutations" ) );
        wattron( wBio, BORDER_COLOR );
        // Draw line under title
        mvwhline( wBio, point( 1, HEADER_LINE_Y ), LINE_OXOX, WIDTH - 2 );
        // Draw symbols to connect additional lines to border
        mvwaddch( wBio, point( 0, HEADER_LINE_Y ), LINE_XXXO ); // |-
        mvwaddch( wBio, point( WIDTH - 1, HEADER_LINE_Y ), LINE_XOXX ); // -|
        wattroff( wBio, BORDER_COLOR );

        // Captions
        mvwprintz( wBio, point( 2, HEADER_LINE_Y + 1 ), c_light_blue, _( "Passive:" ) );
        mvwprintz( wBio, point( second_column, HEADER_LINE_Y + 1 ), c_light_blue, _( "Active:" ) );

        if( menu_mode == mutation_menu_mode::examining ) {
            draw_exam_window( wBio, DESCRIPTION_LINE_Y );
        }
        nc_color type;
        if( passive.empty() ) {
            mvwprintz( wBio, point( 2, list_start_y ), c_light_gray, _( "None" ) );
        } else {
            for( int i = scroll_position; static_cast<size_t>( i ) < passive.size(); i++ ) {
                const mutation_branch &md = passive[i].obj();
                const trait_data &td = cached_mutations[passive[i]];
                const bool is_highlighted = cursor == static_cast<int>( i );
                if( i - scroll_position == list_height ) {
                    break;
                }
                if( is_highlighted && tab_mode == mutation_tab_mode::passive ) {
                    type = has_base_trait( passive[i] ) ? c_cyan_yellow : c_light_cyan_yellow;
                } else {
                    type = has_base_trait( passive[i] ) ? c_cyan : c_light_cyan;
                }
                mvwprintz( wBio, point( 2, list_start_y + i - scroll_position ),
                           type, "%c %s", td.key, mutation_name( md.id ) );
                if( !td.show_sprite ) {
                    //~ Hint: Letter to show which mutation is Hidden in the mutation menu
                    wprintz( wBio, c_cyan, _( " H" ) );
                }
            }
        }

        if( active.empty() ) {
            mvwprintz( wBio, point( second_column, list_start_y ), c_light_gray, _( "None" ) );
        } else {
            for( int i = scroll_position; static_cast<size_t>( i ) < active.size(); i++ ) {
                const mutation_branch &md = active[i].obj();
                const trait_data &td = cached_mutations[active[i]];
                const bool is_highlighted = cursor == static_cast<int>( i );
                if( i - scroll_position == list_height ) {
                    break;
                }
                if( td.powered ) {
                    if( is_highlighted && tab_mode == mutation_tab_mode::active ) {
                        type = has_base_trait( active[i] ) ? c_green_yellow : c_light_green_yellow;
                    } else {
                        type = has_base_trait( active[i] ) ? c_green : c_light_green;
                    }
                } else {
                    if( is_highlighted && tab_mode == mutation_tab_mode::active ) {
                        type = has_base_trait( active[i] ) ? c_red_yellow : c_light_red_yellow;
                    } else {
                        type = has_base_trait( active[i] ) ? c_red : c_light_red;
                    }
                }
                // TODO: track resource(s) used and specify
                mvwputch( wBio, point( second_column, list_start_y + i - scroll_position ),
                          type, td.key );
                std::string mut_desc;
                std::string resource_unit;
                int number_of_resource = 0;
                if( md.hunger ) {
                    resource_unit += _( " kcal" );
                    number_of_resource++;
                }
                if( md.thirst ) {
                    if( number_of_resource > 0 ) {
                        //~ Resources consumed by a mutation: "kcal & thirst & sleepiness & mana & stamina"
                        resource_unit += _( " &" );
                    }
                    resource_unit += _( " thirst" );
                    number_of_resource++;
                }
                if( md.sleepiness ) {
                    if( number_of_resource > 0 ) {
                        //~ Resources consumed by a mutation: "kcal & thirst & sleepiness & mana & stamina"
                        resource_unit += _( " &" );
                    }
                    resource_unit += _( " sleepiness" );
                }
                if( md.stamina ) {
                    if( number_of_resource > 0 ) {
                        //~ Resources consumed by a mutation: "kcal & thirst & sleepiness & mana & stamina"
                        resource_unit += _( " &" );
                    }
                    resource_unit += _( " stamina" );
                }
                if( md.mana ) {
                    resource_unit += _( " mana" );
                    number_of_resource++;
                }
                mut_desc += mutation_name( md.id );
                if( md.cost > 0 && md.cooldown > 0_turns ) {
                    mut_desc += string_format( _( " - %d%s / %s" ),
                                               md.cost, resource_unit, to_string_clipped( md.cooldown ) );
                } else if( md.cost > 0 ) {
                    mut_desc += string_format( _( " - %d%s" ), md.cost, resource_unit );
                } else if( md.cooldown > 0_turns ) {
                    mut_desc += string_format( _( " - %s" ), to_string_clipped( md.cooldown ) );
                }
                if( td.powered ) {
                    mut_desc += _( " - Active" );
                }
                mvwprintz( wBio, point( second_column + 2, list_start_y + i - scroll_position ),
                           type, mut_desc );
            }
        }

        draw_scrollbar( wBio, scroll_position, list_height, mutations_count,
                        point( 0, list_start_y ), c_white, true );

        if( menu_mode == mutation_menu_mode::examining && examine_id.has_value() ) {
            werase( w_description );
            std::string description = mutation_desc( examine_id.value() );
            if( !purifiable( examine_id.value() ) ) {
                description +=
                    _( "\n<color_yellow>This trait is an intrinsic part of you now, purifier won't be able to remove it.</color>" );
            }
            std::vector<std::string> desc = foldstring( description, WIDTH - 2 );
            const int winh = catacurses::getmaxy( w_description );
            const bool do_scroll = desc.size() > static_cast<unsigned>( std::abs( winh ) );
            const int fline = do_scroll ? examine_pos % ( desc.size() + 1 - winh ) : 0;
            const int lline = do_scroll ? fline + winh : desc.size();
            for( int i = fline; i < lline; i++ ) {
                trim_and_print( w_description, point( 0, i - fline ), WIDTH - 2, c_light_blue, desc[i] );
            }
            draw_scrollbar( wBio, fline, winh, desc.size(), point( 0, catacurses::getmaxy( wBio ) - winh - 1 ),
                            c_white, true );
        }
        wnoutrefresh( wBio );
        show_mutations_titlebar( w_title, menu_mode, ctxt );
        if( menu_mode == mutation_menu_mode::examining && examine_id.has_value() ) {
            wnoutrefresh( w_description );
        }
    } );

    bool exit = false;
    while( !exit ) {
        recalc_max_scroll_position();
        ui_manager::redraw();
        bool handled = false;
        const std::string action = ctxt.handle_input();
        const input_event evt = ctxt.get_raw_input();
        if( evt.type == input_event_t::keyboard_char && !evt.sequence.empty() ) {
            const int ch = evt.get_first_input();
            if( ch == ' ' ) { //skip if space is pressed (space is used as an empty hotkey)
                continue;
            }
            const trait_id mut_id = trait_by_invlet( ch );
            if( !mut_id.is_null() ) {
                const mutation_branch &mut_data = mut_id.obj();
                switch( menu_mode ) {
                    case mutation_menu_mode::reassigning: {
                        query_popup pop;
                        pop.message( _( "%s; enter new letter." ), mutation_name( mut_id ) )
                           .preferred_keyboard_mode( keyboard_mode::keychar )
                           .context( "POPUP_WAIT" )
                           .allow_cancel( true )
                           .allow_anykey( true );

                        bool pop_exit = false;
                        while( !pop_exit ) {
                            const query_popup::result ret = pop.query();
                            bool pop_handled = false;
                            if( ret.evt.type == input_event_t::keyboard_char && !ret.evt.sequence.empty() ) {
                                const int newch = ret.evt.get_first_input();
                                if( mutation_chars.valid( newch ) ) {
                                    const trait_id other_mut_id = trait_by_invlet( newch );
                                    if( !other_mut_id.is_null() ) {
                                        std::swap( cached_mutations[mut_id].key, cached_mutations[other_mut_id].key );
                                    } else {
                                        cached_mutations[mut_id].key = newch;
                                    }
                                    pop_exit = true;
                                    pop_handled = true;
                                }
                            }
                            if( !pop_handled ) {
                                if( ret.action == "QUIT" ) {
                                    pop_exit = true;
                                } else if( ret.action != "HELP_KEYBINDINGS" &&
                                           ret.evt.type == input_event_t::keyboard_char ) {
                                    popup( _( "Invalid mutation letter.  Only those characters are valid:\n\n%s" ),
                                           mutation_chars.get_allowed_chars() );
                                }
                            }
                        }

                        menu_mode = mutation_menu_mode::activating;
                        examine_id = std::nullopt;
                        // TODO: show a message like when reassigning a key to an item?
                        break;
                    }
                    case mutation_menu_mode::activating: {
                        if( mut_data.activated ) {
                            if( cached_mutations[mut_id].powered ) {
                                add_msg_if_player( m_neutral, _( "You stop using your %s." ), mutation_name( mut_data.id ) );
                                // Reset menu in advance
                                ui.reset();
                                deactivate_mutation( mut_id );
                                // Action done, leave screen
                                exit = true;
                            } else if( ( !mut_data.hunger || get_kcal_percent() >= 0.8f ) &&
                                       ( !mut_data.thirst || get_thirst() <= 400 ) &&
                                       ( !mut_data.sleepiness || get_sleepiness() <= 400 ) &&
                                       ( !mut_data.mana || magic->available_mana() >= mut_data.cost ) &&
                                       ( !mut_data.stamina || get_stamina() >= mut_data.cost ) ) {
                                add_msg_if_player( m_neutral,
                                                   string_format( mut_data.activation_msg.translated(), mutation_name( mut_data.id ) ) );
                                // Reset menu in advance
                                ui.reset();
                                activate_mutation( mut_id );
                                // Action done, leave screen
                                exit = true;
                            } else {
                                popup( _( "You don't have enough in you to activate your %s!" ), mutation_name( mut_data.id ) );
                            }
                        } else {
                            popup( _( "You cannot activate %1$s!  To read a description of "
                                      "%1$s, press '%2$s', then '%3$c'." ),
                                   mutation_name( mut_data.id ), ctxt.get_desc( "TOGGLE_EXAMINE" ), cached_mutations[mut_id].key );
                        }
                        break;
                    }
                    case mutation_menu_mode::examining:
                        // Describing mutations, not activating them!
                        examine_id = mut_id;
                        break;
                    case mutation_menu_mode::hiding:
                        cached_mutations[mut_id].show_sprite = !cached_mutations[mut_id].show_sprite;
                        break;
                }
                handled = true;
            } else if( mutation_chars.valid( ch ) ) {
                handled = true;
            }
        }
        if( !handled ) {

            // Essentially, up-down navigation adapted from the bionics_ui.cpp, with a bunch of extra workarounds to keep functionality

            if( action == "DOWN" ) {

                int lowerlim;

                if( tab_mode == mutation_tab_mode::passive ) {
                    lowerlim = static_cast<int>( passive.size() ) - 1;
                } else if( tab_mode == mutation_tab_mode::active ) {
                    lowerlim = static_cast<int>( active.size() ) - 1;
                } else {
                    continue;
                }

                if( cursor < lowerlim ) {
                    cursor++;
                } else {
                    cursor = 0;
                }
                if( scroll_position < max_scroll_position &&
                    cursor - scroll_position > list_height - half_list_view_location ) {
                    scroll_position++;
                }
                if( scroll_position > 0 && cursor - scroll_position < half_list_view_location ) {
                    scroll_position = std::max( cursor - half_list_view_location, 0 );
                }
                examine_pos = 0;

                // Draw the description, shabby workaround
                examine_id = GetTrait( active, passive, cursor, tab_mode );

            } else if( action == "UP" ) {

                int lim;
                if( tab_mode == mutation_tab_mode::passive ) {
                    lim = passive.size() - 1;
                } else if( tab_mode == mutation_tab_mode::active ) {
                    lim = active.size() - 1;
                } else {
                    continue;
                }
                if( cursor > 0 ) {
                    cursor--;
                } else {
                    cursor = lim;
                }
                if( scroll_position > 0 && cursor - scroll_position < half_list_view_location ) {
                    scroll_position--;
                }
                if( scroll_position < max_scroll_position &&
                    cursor - scroll_position > list_height - half_list_view_location ) {
                    scroll_position =
                        std::max( std::min<int>( lim + 1 - list_height,
                                                 cursor - half_list_view_location ), 0 );
                }
                examine_pos = 0;

                examine_id = GetTrait( active, passive, cursor, tab_mode );
            } else if( ( action == "SCROLL_TRAIT_INFO_UP" || action == "SCROLL_TRAIT_INFO_DOWN" ) &&
                       menu_mode == mutation_menu_mode::examining ) {
                examine_pos += action == "SCROLL_TRAIT_INFO_UP" ? -1 : 1;
            } else if( action == "NEXT_TAB" || action == "PREV_TAB" ) {
                if( tab_mode == mutation_tab_mode::active && !passive.empty() ) {
                    tab_mode = mutation_tab_mode::passive;
                } else if( tab_mode == mutation_tab_mode::passive && !active.empty() ) {
                    tab_mode = mutation_tab_mode::active;
                } else {
                    continue;
                }
                scroll_position = 0;
                examine_pos = 0;
                cursor = 0;
                examine_id = GetTrait( active, passive, cursor, tab_mode );
            } else if( action == "CONFIRM" ) {
                trait_id mut_id;
                if( tab_mode == mutation_tab_mode::active ) {
                    mut_id = active[cursor];
                } else if( tab_mode == mutation_tab_mode::passive ) {
                    mut_id = passive[cursor];
                } else {
                    continue;
                }
                if( !mut_id.is_null() ) {
                    const mutation_branch &mut_data = mut_id.obj();
                    switch( menu_mode ) {
                        case mutation_menu_mode::reassigning: {
                            query_popup pop;
                            pop.message( _( "%s; enter new letter." ), mutation_name( mut_id ) )
                               .preferred_keyboard_mode( keyboard_mode::keychar )
                               .context( "POPUP_WAIT" )
                               .allow_cancel( true )
                               .allow_anykey( true );

                            bool pop_exit = false;
                            while( !pop_exit ) {
                                const query_popup::result ret = pop.query();
                                bool pop_handled = false;
                                if( ret.evt.type == input_event_t::keyboard_char && !ret.evt.sequence.empty() ) {
                                    const int newch = ret.evt.get_first_input();
                                    if( mutation_chars.valid( newch ) ) {
                                        const trait_id other_mut_id = trait_by_invlet( newch );
                                        if( !other_mut_id.is_null() ) {
                                            std::swap( cached_mutations[mut_id].key, cached_mutations[other_mut_id].key );
                                        } else {
                                            cached_mutations[mut_id].key = newch;
                                        }
                                        pop_exit = true;
                                        pop_handled = true;
                                    } else if( newch == ' ' ) {
                                        cached_mutations[mut_id].key = newch;
                                        pop_exit = true;
                                        pop_handled = true;
                                    }
                                }
                                if( !pop_handled ) {
                                    if( ret.action == "QUIT" ) {
                                        pop_exit = true;
                                    } else if( ret.action != "HELP_KEYBINDINGS" &&
                                               ret.evt.type == input_event_t::keyboard_char ) {
                                        popup( _( "Invalid mutation letter.  Only those characters are valid:\n\n%s" ),
                                               mutation_chars.get_allowed_chars() );
                                    }
                                }
                            }

                            menu_mode = mutation_menu_mode::activating;
                            examine_id = std::nullopt;
                            // TODO: show a message like when reassigning a key to an item?
                            break;
                        }
                        case mutation_menu_mode::activating: {
                            if( mut_data.activated ) {
                                if( cached_mutations[mut_id].powered ) {
                                    add_msg_if_player( m_neutral, _( "You stop using your %s." ), mutation_name( mut_data.id ) );
                                    // Reset menu in advance
                                    ui.reset();
                                    deactivate_mutation( mut_id );
                                    // Action done, leave screen
                                    exit = true;
                                } else if( ( !mut_data.hunger || get_kcal_percent() >= 0.8f ) &&
                                           ( !mut_data.thirst || get_thirst() <= 400 ) &&
                                           ( !mut_data.sleepiness || get_sleepiness() <= 400 ) &&
                                           ( !mut_data.mana || magic->available_mana() >= mut_data.cost ) ) {
                                    add_msg_if_player( m_neutral,
                                                       string_format( mut_data.activation_msg.translated(), mutation_name( mut_data.id ) ) );
                                    // Reset menu in advance
                                    ui.reset();
                                    activate_mutation( mut_id );
                                    // Action done, leave screen
                                    exit = true;
                                } else {
                                    popup( _( "You don't have enough in you to activate your %s!" ), mutation_name( mut_data.id ) );
                                }
                            } else {
                                popup( _( "You cannot activate %1$s!  To read a description of "
                                          "%1$s, press '%2$s'." ),
                                       mutation_name( mut_data.id ), ctxt.get_desc( "TOGGLE_EXAMINE" ) );
                            }
                            break;
                        }
                        case mutation_menu_mode::examining:
                            // Describing mutations, not activating them!
                            examine_id = mut_id;
                            break;
                        case mutation_menu_mode::hiding:
                            cached_mutations[mut_id].show_sprite = !cached_mutations[mut_id].show_sprite;
                            break;
                    }
                }
            } else if( action == "REASSIGN" ) {
                menu_mode = mutation_menu_mode::reassigning;
                examine_id = std::nullopt;
            } else if( action == "TOGGLE_EXAMINE" ) {
                // switches between activation and examination
                menu_mode = menu_mode == mutation_menu_mode::activating ?
                            mutation_menu_mode::examining : mutation_menu_mode::activating;
                if( menu_mode == mutation_menu_mode::examining ) {
                    examine_id = GetTrait( active, passive, cursor, tab_mode );
                } else {
                    examine_id = std::nullopt;
                }
                examine_pos = 0;
            } else if( action == "TOGGLE_SPRITE" ) {
                menu_mode = mutation_menu_mode::hiding;
                examine_id = std::nullopt;
            } else if( action == "QUIT" ) {
                exit = true;
            }
        }
    }
}

static const trait_id trait_NONE( "NONE" );

static void refresh_favorite( uilist *menu, std::vector<spell *> known_spells )
{
    for( uilist_entry &entry : menu->entries ) {
        if( get_player_character().magic->is_favorite( known_spells[entry.retval]->id() ) ) {
            entry.extratxt.left = 0;
            entry.extratxt.txt = _( "*" );
            entry.extratxt.color = c_white;
        } else {
            entry.extratxt.txt = "";
        }
    }
}

namespace
{
class spellcasting_callback : public uilist_callback
{
    private:
        std::vector<spell *> known_spells;
        cataimgui::scroll spell_info_scroll = cataimgui::scroll::none;
        void display_spell_info( size_t index );
    public:
        static const std::set<int> reserved_invlets;
        bool casting_ignore;

        spellcasting_callback( std::vector<spell *> &spells,
                               bool casting_ignore ) : known_spells( spells ),
            casting_ignore( casting_ignore ) {}
        bool key( const input_context &ctxt, const input_event &event, int entnum,
                  uilist *menu ) override {
            const std::string &action = ctxt.input_to_action( event );
            if( action == "CAST_IGNORE" ) {
                casting_ignore = !casting_ignore;
                return true;
            } else if( action == "CHOOSE_INVLET" ) {
                int invlet = 0;
                if( ccb::core::has_active_ui_prompt_hook() ) {
                    if( const std::optional<std::string> input = ccb::core::try_headless_text_input(
                            "magic::choose_invlet", _( "Choose a new hotkey for this spell." ) ) ) {
                        if( !input->empty() ) {
                            invlet = static_cast<int>( static_cast<unsigned char>( ( *input )[0] ) );
                        }
                    }
                } else {
                    invlet = popup_getkey( _( "Choose a new hotkey for this spell." ) );
                }
                if( inv_chars.valid( invlet ) ) {
                    if( spellcasting_callback::reserved_invlets.count( invlet ) ) {
                        ccb::internal::magic_split::notify_popup_or_headless( "magic::reserved_hotkey",
                                _( "Can't use a reserved hotkey." ) );
                    } else {
                        const bool invlet_set = get_player_character().magic->set_invlet(
                                                    known_spells[entnum]->id(), invlet );
                        if( !invlet_set ) {
                            if( ccb::internal::magic_split::confirm_yn_or_headless( "magic::swap_hotkeys",
                                    _( "Hotkey already used.  Swap hotkeys?" ) ) ) {
                                get_player_character().magic->swap_invlet( known_spells[entnum]->id(), invlet );
                                ccb::internal::magic_split::notify_popup_or_headless(
                                    "magic::hotkey_set",
                                    string_format(
                                        _( "%c set.  Close and reopen spell menu to refresh list with changes." ),
                                        invlet ) );
                            }
                        } else {
                            ccb::internal::magic_split::notify_popup_or_headless(
                                "magic::hotkey_set",
                                string_format(
                                    _( "%c set.  Close and reopen spell menu to refresh list with changes." ),
                                    invlet ) );
                        }
                    }
                } else {
                    ccb::internal::magic_split::notify_popup_or_headless( "magic::hotkey_removed",
                            _( "Hotkey removed." ) );
                    get_player_character().magic->rem_invlet( known_spells[entnum]->id() );
                }
                return true;
            } else if( action == "SCROLL_FAVORITE" ) {
                get_player_character().magic->toggle_favorite( known_spells[entnum]->id() );
                refresh_favorite( menu, known_spells );
            } else if( action == "SCROLL_UP_SPELL_MENU" ) {
                spell_info_scroll = cataimgui::scroll::line_up;
            } else if( action == "SCROLL_DOWN_SPELL_MENU" ) {
                spell_info_scroll = cataimgui::scroll::line_down;
            }
            return false;
        }

        float desired_extra_space_right( ) override {
            return std::clamp( float( EVEN_MINIMUM_TERM_WIDTH * ImGui::CalcTextSize( "X" ).x ),
                               ImGui::GetMainViewport()->Size.x * 3 / 8, ImGui::GetMainViewport()->Size.x );
        }

        void refresh( uilist *menu ) override {
            ImGui::TableSetColumnIndex( 2 );
            ImGui::SameLine( 0.0, -1.0 );
            ImVec2 info_size = ImGui::GetContentRegionAvail();
            info_size.y -= ImGui::GetTextLineHeightWithSpacing();
            if( ImGui::BeginChild( "spell info", info_size, ImGuiChildFlags_None,
                                   ImGuiWindowFlags_None ) ) {
                if( menu->previewing >= 0 && static_cast<size_t>( menu->previewing ) < known_spells.size() ) {
                    display_spell_info( menu->previewing );
                }
            }
            ImGui::EndChild();
            std::string ignore_string = casting_ignore ? _( "Ignore Distractions" ) :
                                        _( "Popup Distractions" );
            ImGui::TextColored( casting_ignore ? c_red : c_light_green, "%s %s", "[I]", ignore_string.c_str() );
            ImGui::SameLine();
            if( cataimgui::BeginRightAlign( "hotkeys" ) ) {
                ImGui::TextColored( c_yellow, "%s", _( "Assign Hotkey [=]" ) );
                cataimgui::EndRightAlign();
            }
        }
};
} // namespace

const std::set<int> spellcasting_callback::reserved_invlets { 'I', '=', '*' };

namespace ccb::internal::magic_split
{
const std::set<int> &reserved_spell_invlets()
{
    return spellcasting_callback::reserved_invlets;
}
} // namespace ccb::internal::magic_split

void spellcasting_callback::display_spell_info( size_t index )
{
    const spell &sp = *known_spells[ index ];
    Character &pc = get_player_character();

    cataimgui::set_scroll( spell_info_scroll );
    ImGui::TextColored( c_yellow, "%s", sp.spell_class() == trait_NONE ? _( "Classless" ) :
                        sp.spell_class()->name().c_str() );
    std::string desc = sp.description();
    parse_tags( desc, *get_avatar().as_character(), *get_avatar().as_character() );
    std::vector<std::string> lines = string_split( desc, '\n' );
    for( std::string &l : lines ) {
        cataimgui::TextColoredParagraph( c_white, l );
        ImGui::NewLine();
    }
    ImGui::NewLine();

    std::vector<std::string> lines2 = string_split( sp.enumerate_spell_data( pc ), '\n' );
    for( std::string &l : lines2 ) {
        cataimgui::TextColoredParagraph( c_white, l );
        ImGui::NewLine();
    }
    ImGui::NewLine();

    if( sp.is_channeling_spell() ) {
        cataimgui::TextColoredParagraph( c_light_blue,
                                         _( "Passing turns after casting this spell will actively channel it, causing continued effects." ) );
        ImGui::NewLine();
    }

    int temp_level_adjust = sp.get_temp_level_adjustment();
    std::string temp_level_adjust_string;
    if( temp_level_adjust < 0 ) {
        temp_level_adjust_string = " (-" + std::to_string( -temp_level_adjust ) + ")";
    } else if( temp_level_adjust > 0 ) {
        temp_level_adjust_string = " (+" + std::to_string( temp_level_adjust ) + ")";
    }
    const bool is_psi = sp.has_flag( spell_flag::PSIONIC );

    double column_width = ImGui::GetContentRegionAvail().x / 2.0;
    if( ImGui::BeginTable( "data", 2 ) ) {
        ImGui::TableSetupColumn( "current level", ImGuiTableColumnFlags_WidthFixed, column_width );
        ImGui::TableSetupColumn( "max level", ImGuiTableColumnFlags_WidthFixed, column_width );

        ImGui::TableNextColumn();
        ImGui::Text( "%s: %d%s%s", is_psi ? _( "Power Level" ) : _( "Spell Level" ),
                     sp.get_effective_level(),
                     sp.is_max_level( pc ) ? _( " (MAX)" ) : "", temp_level_adjust_string.c_str() );
        ImGui::TableNextColumn();
        ImGui::Text( "%s: %d", _( "Max Level" ), sp.get_max_level( pc ) );

        ImGui::TableNextColumn();

        if( !sp.valid_caster_condition( pc ) ) {
            cataimgui::draw_colored_text( sp.failed_caster_condition_message(), c_light_red, column_width );
        } else {
            cataimgui::draw_colored_text( sp.colorized_fail_percent( pc ), c_white );
        }
        ImGui::TableNextColumn();
        ImGui::Text( "%s: %d", _( "Difficulty" ), sp.get_difficulty( pc ) );

        ImGui::TableNextColumn();
        ImGui::Text( "%s: ", _( "Current Exp" ) );
        ImGui::SameLine( 0, 0 );
        ImGui::TextColored( c_light_green, "%d", sp.xp() );
        ImGui::TableNextColumn();
        ImGui::Text( "%s: ", _( "to Next Level" ) );
        ImGui::SameLine( 0, 0 );
        ImGui::TextColored( c_light_green, "%d", sp.exp_to_next_level() );

        ImGui::EndTable();
    }
    ImGui::NewLine();

    const bool cost_encumb = sp.energy_cost_encumbered( pc );
    if( pc.magic->has_enough_energy( pc, sp ) ) {
        std::string cost_string = cost_encumb ? _( "Casting Cost (impeded)" ) : _( "Casting Cost" );
        std::string psi_cost_string = cost_encumb ? _( "Channeling Cost (impeded)" ) :
                                      _( "Channeling Cost" );
        std::string energy_cur = sp.energy_source() == magic_energy_type::hp ? "" :
                                 string_format( _( " (%s current)" ), sp.energy_cur_string( pc ) );
        cataimgui::draw_colored_text( string_format( "%s: %s %s%s",
                is_psi ? psi_cost_string.c_str() : cost_string.c_str(),
                sp.energy_cost_string( pc ).c_str(),
                sp.energy_string().c_str(), energy_cur.c_str() ) );
    } else {
        ImGui::TextColored( c_red, "%s %s", _( "Not Enough" ), sp.energy_string().c_str() );
        ImGui::SameLine( 0, 0 );
        cataimgui::draw_colored_text( string_format( ": %s %s",
                sp.energy_cost_string( pc ).c_str(),
                sp.energy_string().c_str() ) );
    }
    const bool c_t_encumb = sp.casting_time_encumbered( pc );
    std::string psi_cast_time = c_t_encumb ? _( "Channeling Time (impeded)" ) : _( "Channeling Time" );
    std::string cast_time = c_t_encumb ? _( "Casting Time (impeded)" ) : _( "Casting Time" );
    ImGui::Text( "%s: ", is_psi ? psi_cast_time.c_str() : cast_time.c_str() );
    ImGui::SameLine( 0, 0 );
    ImGui::TextColored( c_t_encumb ? c_red : c_white, "%s",
                        ccb::internal::magic_split::moves_to_string( sp.casting_time( pc ) ).c_str() );

    std::string targets;
    if( sp.is_valid_target( spell_target::none ) ) {
        targets = _( "self" );
    } else {
        targets = sp.enumerate_targets();
    }
    ImGui::Text( "%s: %s", _( "Valid Targets" ), targets.c_str() );
    ImGui::NewLine();

    std::string target_ids = sp.list_targeted_monster_names();
    if( !target_ids.empty() ) {
        ImGui::TextWrapped( _( "Only affects the monsters: %s" ), target_ids.c_str() );
        ImGui::NewLine();
    }

    std::string range = sp.range( pc ) <= 0 ? _( "self" ) : std::to_string( sp.range( pc ) );
    ImGui::Text( "%s: %s", _( "Range" ), range.c_str() );

    const ccb::internal::magic_split::spell_display_summary summary =
        ccb::internal::magic_split::build_spell_display_summary( sp, pc );
    if( !summary.aoe_line.empty() ) {
        ImGui::Text( "%s", summary.aoe_line.c_str() );
    }
    if( !summary.effect_prefix.empty() ) {
        ImGui::Text( "%s: ", summary.effect_prefix.c_str() );
        ImGui::SameLine( 0, 0 );
        ImGui::TextColored( summary.effect_color, "%s", summary.effect_text.c_str() );
    } else if( !summary.effect_text.empty() ) {
        ImGui::TextColored( summary.effect_color, "%s", summary.effect_text.c_str() );
    }

    if( sp.duration( pc ) > 0 || sp.has_flag( spell_flag::PERMANENT ) ||
        sp.has_flag( spell_flag::PERMANENT_ALL_LEVELS ) ) {
        ImGui::Text( "%s: %s", _( "Duration" ), sp.duration_string( pc ).c_str() );
    }

    if( sp.has_components() ) {
        ImGui::NewLine();
        if( !sp.components().get_components().empty() ) {
            for( const std::string &line : sp.components().get_folded_components_list(
                     &pc, 0, c_light_gray, pc.crafting_inventory( pc.pos_bub(), 0, false ), return_true<item> ) ) {
                cataimgui::TextColoredParagraph( c_white, line );
                ImGui::NewLine();
            }
        }
        if( !( sp.components().get_tools().empty() && sp.components().get_qualities().empty() ) ) {
            for( const std::string &line : sp.components().get_folded_tools_list(
                     &pc, 0, c_light_gray, pc.crafting_inventory( pc.pos_bub(), 0, false ) ) ) {
                cataimgui::TextColoredParagraph( c_white, line );
                ImGui::NewLine();
            }
        }
    }
}

spell &known_magic::select_spell( Character &guy )
{
    std::vector<spell *> known_spells_sorted = get_spells();

    sort( known_spells_sorted.begin(), known_spells_sorted.end(),
    [&guy, this]( spell * left, spell * right ) -> int {
        const bool l_fav = guy.magic->is_favorite( left->id() );
        const bool r_fav = guy.magic->is_favorite( right->id() );
        if( l_fav != r_fav )
        {
            return l_fav > r_fav;
        }
        const int l_invlet = get_invlet( left->id() );
        const int r_invlet = get_invlet( right->id() );
        if( l_invlet != r_invlet )
        {
            return inv_chars.ordinal( l_invlet ) < inv_chars.ordinal( r_invlet );
        }
        return strcmp( left->name().c_str(), right->name().c_str() ) < 0;
    } );

    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( known_spells_sorted.size() );
        for( size_t i = 0; i < known_spells_sorted.size(); i++ ) {
            options.push_back( {
                static_cast<int>( i ),
                known_spells_sorted[i]->id().str(),
                known_spells_sorted[i]->name(),
                known_spells_sorted[i]->can_cast( guy )
            } );
        }
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "magic::select_spell",
                                              _( "Choose a Supernatural Power" ),
                                              options,
                                              true );
        if( !chosen.has_value() || *chosen < 0 ||
            static_cast<size_t>( *chosen ) >= known_spells_sorted.size() ||
            !options[static_cast<size_t>( *chosen )].enabled ) {
            static spell null_spell_reference( spell_id::NULL_ID() );
            return null_spell_reference;
        }
        return *known_spells_sorted[static_cast<size_t>( *chosen )];
    }

    const float min_y_pix = EVEN_MINIMUM_TERM_HEIGHT * ImGui::GetTextLineHeight();
    float spell_menu_height = std::max( std::min( ( ( known_spells_sorted.size() + 3 ) *
        ImGui::GetTextLineHeightWithSpacing() ), ImGui::GetMainViewport()->Size.y * 9 / 10 ),
                                        float( ( ImGui::GetMainViewport()->Size.y < min_y_pix * 1.50 ) ? min_y_pix : min_y_pix * 1.50 ) );

    uilist spell_menu;
    spell_menu.desired_bounds = {
        -1.0,
        -1.0,
        std::clamp( float( EVEN_MINIMUM_TERM_WIDTH * ImGui::CalcTextSize( "X" ).x ), ImGui::GetMainViewport()->Size.x * 3 / 8, ImGui::GetMainViewport()->Size.x ),
        spell_menu_height
    };

    spell_menu.title = _( "Choose a Supernatural Power" );
    spell_menu.input_category = "SPELL_MENU";
    spell_menu.additional_actions.emplace_back( "CHOOSE_INVLET", translation() );
    spell_menu.additional_actions.emplace_back( "CAST_IGNORE", translation() );
    spell_menu.additional_actions.emplace_back( "SCROLL_UP_SPELL_MENU", translation() );
    spell_menu.additional_actions.emplace_back( "SCROLL_DOWN_SPELL_MENU", translation() );
    spell_menu.additional_actions.emplace_back( "SCROLL_FAVORITE", translation() );
    spell_menu.hilight_disabled = true;
    spellcasting_callback cb( known_spells_sorted, casting_ignore );
    spell_menu.callback = &cb;
    spell_menu.add_category( "all", _( "All" ) );
    spell_menu.add_category( "favorites", _( "Favorites" ) );

    std::vector<std::pair<std::string, std::string>> categories;
    for( const spell *s : known_spells_sorted ) {
        if( ( s->spell_class().is_valid() || s->spell_class() == trait_NONE ) ) {
            const std::string spell_class_name = s->spell_class() == trait_NONE ? _( "Classless" ) :
                                                 s->spell_class().obj().name();
            categories.emplace_back( s->spell_class().str(), spell_class_name );
            std::sort( categories.begin(), categories.end(), []( const std::pair<std::string, std::string> &a,
            const std::pair<std::string, std::string> &b ) {
                return localized_compare( a.second, b.second );
            } );
            const auto itr = std::unique( categories.begin(), categories.end() );
            categories.erase( itr, categories.end() );
        }
    }
    for( std::pair<std::string, std::string> &cat : categories ) {
        spell_menu.add_category( cat.first, cat.second );
    }

    spell_menu.set_category_filter( [&guy, known_spells_sorted]( const uilist_entry & entry,
    const std::string & key )->bool {
        if( key == "all" )
        {
            return true;
        } else if( key == "favorites" )
        {
            return guy.magic->is_favorite( known_spells_sorted[entry.retval]->id() );
        }
        return ( known_spells_sorted[entry.retval]->spell_class().is_valid() ||
                 known_spells_sorted[entry.retval]->spell_class() == trait_NONE ) &&
        known_spells_sorted[entry.retval]->spell_class().str() == key;
    } );
    if( !favorites.empty() ) {
        spell_menu.set_category( "favorites" );
    } else {
        spell_menu.set_category( "all" );
    }

    for( size_t i = 0; i < known_spells_sorted.size(); i++ ) {
        spell_menu.addentry( static_cast<int>( i ), known_spells_sorted[i]->can_cast( guy ),
                             get_invlet( known_spells_sorted[i]->id() ), known_spells_sorted[i]->name() );
    }
    refresh_favorite( &spell_menu, known_spells_sorted );

    spell_menu.query( true, 50, true );

    casting_ignore = static_cast<spellcasting_callback *>( spell_menu.callback )->casting_ignore;
    if( spell_menu.ret < 0 ) {
        static spell null_spell_reference( spell_id::NULL_ID() );
        return null_spell_reference;
    }
    spell *selected_spell = known_spells_sorted[spell_menu.ret];
    return *selected_spell;
}

using ccb::internal::magic_split::minmax_row_type;

static void draw_minmax_row( const dialogue &d, const std::string &label, const dbl_or_var &min_d,
                             const dbl_or_var &inc_d, const dbl_or_var &max_d, minmax_row_type type = minmax_row_type::DEFAULT,
                             bool check_minmax = false, bool absolute = false, const spell_type *sp = nullptr )
{
    const ccb::internal::magic_split::minmax_row_strings row =
        ccb::internal::magic_split::build_minmax_row_strings( d, min_d, inc_d, max_d, type,
            check_minmax, absolute, sp );
    if( row.skip ) {
        return;
    }
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextColored( c_light_gray, "%s", label.c_str() );
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( row.min_str );
    ImGui::TableNextColumn();
    if( row.draw_inc ) {
        cataimgui::draw_colored_text( row.inc_str );
    }
    ImGui::TableNextColumn();
    cataimgui::draw_colored_text( row.max_str );
}

static void draw_spellbook_info( const spell_type &sp )
{
    const spell fake_spell( sp.id );
    Character &pc = get_player_character();
    dialogue d( get_talker_for( pc ), nullptr );

    cataimgui::draw_colored_text( sp.name.translated(), c_light_green );
    ImGui::SameLine();

    const std::string spell_class = sp.spell_class == trait_NONE ? _( "Classless" ) :
                                    sp.spell_class->name();
    float posX = ImGui::GetCursorPosX() + ImGui::GetColumnWidth() - ImGui::CalcTextSize(
                     spell_class.c_str() ).x
                 - ImGui::GetScrollX() - 2 * ImGui::GetStyle().ItemSpacing.x;
    if( posX > ImGui::GetCursorPosX() ) {
        ImGui::SetCursorPosX( posX );
    }
    ImGui::TextColored( c_yellow, "%s", spell_class.c_str() );

    ImGui::NewLine();
    std::vector<std::string> lines = string_split( sp.description.translated(), '\n' );
    for( std::string &l : lines ) {
        cataimgui::TextColoredParagraph( c_white, l );
        ImGui::NewLine();
    }
    ImGui::NewLine();

    cataimgui::draw_colored_text( string_format( "%s: %d", _( "Difficulty" ),
            static_cast<int>( sp.difficulty.evaluate( d ) ) ) );
    cataimgui::draw_colored_text( string_format( "%s: %d", _( "Max Level" ),
            static_cast<int>( sp.max_level.evaluate( d ) ) ) );

    const ccb::internal::magic_split::spellbook_effect_labels labels =
        ccb::internal::magic_split::build_spellbook_effect_labels( sp, fake_spell, d );
    std::string damage_string = labels.damage_string;
    const std::string &aoe_string = labels.aoe_string;
    const bool has_damage_type = labels.has_damage_type;
    if( has_damage_type ) {
        cataimgui::draw_colored_text( string_format( "%s: %s",
                _( "Damage Type" ),
                colorize( fake_spell.damage_type_string(), fake_spell.damage_type_color() ) ) );
    }

    if( ImGui::BeginTable( "stats", 4,
                           ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_BordersOuter |
                           ImGuiTableFlags_BordersInnerV ) ) {
        ImGui::TableSetupColumn( _( "Stat Gain" ), 0 );
        ImGui::TableSetupColumn( _( "lvl 0" ), 0 );
        ImGui::TableSetupColumn( _( "per lvl" ), 0 );
        ImGui::TableSetupColumn( _( "max lvl" ), 0 );
        ImGui::TableHeadersRow();

        if( !damage_string.empty() ) {
            if( damage_string == _( "Damage" ) && ( sp.min_damage.evaluate( d ) < 0 ||
                                                    sp.max_damage.evaluate( d ) < 0 ) ) {
                damage_string = _( "Healing" );
            }
            if( fake_spell.has_flag( spell_flag::RANDOM_DAMAGE ) ) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored( c_light_gray, "%s", damage_string.c_str() );
                ImGui::TableNextColumn();
                ImGui::TextColored( c_light_green, "%d-%d",
                                    static_cast<int>( std::abs( sp.min_damage.evaluate( d ) ) ),
                                    std::abs( static_cast<int>( sp.max_damage.evaluate( d ) ) ) );
                ImGui::TableNextColumn();
                const std::pair<float, float> increment = sp.calculate_damage_increment();
                ImGui::TextColored( c_light_green, "%.2f - %.2f", std::min( std::abs( increment.first ),
                        std::abs( increment.second ) ), std::max( std::abs( increment.first ),
                                std::abs( increment.second ) ) );
                ImGui::TableNextColumn();
                const std::pair<int, int> max_damage = sp.damage_at_max_level();
                ImGui::TextColored( c_light_green, "%d-%d", std::min( std::abs( max_damage.first ),
                        std::abs( max_damage.second ) ), std::max( std::abs( max_damage.first ),
                                std::abs( max_damage.second ) ) );
            } else {
                draw_minmax_row( d, damage_string, sp.min_damage, sp.damage_increment, sp.max_damage,
                                 minmax_row_type::DEFAULT, true );
            }
        }

        draw_minmax_row( d, _( "Range" ), sp.min_range, sp.range_increment, sp.max_range,
                         minmax_row_type::DEFAULT, true );

        if( !aoe_string.empty() ) {
            draw_minmax_row( d, aoe_string, sp.min_aoe, sp.aoe_increment, sp.max_aoe, minmax_row_type::DEFAULT,
                             true );
        }

        draw_minmax_row( d, _( "Duration" ), sp.min_duration, sp.duration_increment, sp.max_duration,
                         minmax_row_type::DURATION, true, false );
        draw_minmax_row( d, _( "Cast Cost" ), sp.base_energy_cost, sp.energy_increment,
                         sp.final_energy_cost, minmax_row_type::ENERGY, false, false, &sp );
        draw_minmax_row( d, _( "Cast Time" ), sp.base_casting_time, sp.casting_time_increment,
                         sp.final_casting_time, minmax_row_type::DURATION, false );

        ImGui::EndTable();
    }
}

void spellbook_callback::add_spell( const spell_id &sp )
{
    spells.emplace_back( sp.obj() );
}

float spellbook_callback::desired_extra_space_right( )
{
    return 38 * ImGui::CalcTextSize( "X" ).x;
}

void spellbook_callback::refresh( uilist *menu )
{
    ImGui::TableSetColumnIndex( 2 );
    ImVec2 info_size = ImGui::GetContentRegionAvail();
    if( ImGui::BeginChild( "spellbook info", info_size,
                           ImGuiChildFlags_AlwaysAutoResize | ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY,
                           ImGuiWindowFlags_None ) ) {
        if( menu->selected >= 0 && static_cast<size_t>( menu->selected ) < spells.size() ) {
            draw_spellbook_info( spells[menu->selected] );
        }
    }
    ImGui::EndChild();
}
