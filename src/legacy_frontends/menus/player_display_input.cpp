#include "legacy_frontends/menus/player_display_internal.h"
#include "domains/character/char_mutations_ops.h"

namespace ccb::legacy_frontends::menus::player_display_detail
{

void draw_tip( const catacurses::window &w_tip, const Character &you,
               const std::string &race, const input_context &ctxt, bool customize_character,
               int &tip_btn_highlight )
{
    werase( w_tip );

    // Print name and header
    if( you.crossed_threshold() ) {
        //~ player info window: 1s - name, 2s - gender, 3s - Prof or Mutation name
        mvwprintz( w_tip, point::zero, c_white, _( " %1$s | %2$s | %3$s" ), you.get_name(),
                   you.get_gender() ? _( "Male" ) : _( "Female" ), race );
    } else {
        std::string profession = ccb::domains::character::disp_profession( you );
        if( !profession.empty() ) {
            mvwprintz( w_tip, point::zero, c_white, _( " %1$s | %2$s | %3$s " ), you.get_name(),
                       you.get_gender() ? _( "Male" ) : _( "Female" ), profession );
        } else {
            mvwprintz( w_tip, point::zero, c_white, _( " %1$s | %2$s " ), you.get_name(),
                       you.get_gender() ? _( "Male" ) : _( "Female" ) );
        }
    }

    const auto btn_color = [&tip_btn_highlight]( const int btn_to_draw ) {
        if( tip_btn_highlight == btn_to_draw ) {
            return h_light_gray;
        } else {
            return c_light_gray;
        }
    };

    if( customize_character ) {
        right_print( w_tip, 0, 16, btn_color( 0 ), string_format(
                         _( "[<color_yellow>%s</color>] Customize " ),
                         ctxt.get_desc( "SWITCH_GENDER" ) ) );
    }

    right_print( w_tip, 0, 6, btn_color( 1 ), string_format(
                     _( "[<color_yellow>%s</color>] Morale" ),
                     ctxt.get_desc( "morale" ) ) );

    right_print( w_tip, 0, 1, btn_color( 2 ), string_format(
                     _( "[<color_yellow>%s</color>]" ),
                     ctxt.get_desc( "HELP_KEYBINDINGS" ) ) );

    right_print( w_tip, 0, 0, c_light_gray, string_format( "%s", LINE_XOXO_S ) );

    wnoutrefresh( w_tip );
}

static void on_customize_character( Character &you )
{
    uilist cmenu;
    cmenu.title = _( "Customize Character" );
    cmenu.addentry( 1, true, 'y', _( "Change gender" ) );
    cmenu.addentry( 2, true, 'n', _( "Change name" ) );

    cmenu.query();
    if( cmenu.ret == 1 ) {
        if( ( get_option<bool>( "PLAYER_ARBITRARY_CHANGE_GENDER" ) ||
              you.has_flag( json_flag_GENDER_FLUIDITY ) ) && !you.has_flag( json_flag_GENDER_INVARIANCE ) ) {
            const character_action_guard lifetime( you );
            you.set_gender( !you.get_gender() );
            if( !lifetime.get() ) {
                return;
            }
            popup( _( "Gender set to %s." ), you.get_gender() ? _( "Male" ) : _( "Female" ) );
        } else {
            popup( _( "You can't reset your gender, because %s." ),
                   get_option<bool>( "PLAYER_ARBITRARY_CHANGE_GENDER" ) ? _( "you don't have that ability" ) :
                   _( "option is disabled" ) );
        }
    } else if( cmenu.ret == 2 ) {
        std::string filterstring = you.identity().play_name.value_or( std::string() );
        string_input_popup popup;
        popup
        .title( _( "New name ( leave empty to reset ):" ) )
        .width( 85 )
        .max_length( NAME_CHARACTER_LIMIT )
        .edit( filterstring );
        if( popup.confirmed() ) {
            if( filterstring.empty() ) {
                you.identity().play_name.reset();
            } else {
                you.identity().play_name = filterstring;
            }
        }
    }
}

static void change_armor_sprite( Character &you )
{
    item_location target_loc;
    target_loc = game_menus::inv::change_sprite( you );
    if( target_loc && target_loc.get_item() ) {
        item *target_item = target_loc.get_item();

        uilist menu;
        menu.title = _( "Change sprite" );
        menu.addentry( 0, true, MENU_AUTOASSIGN, _( "Select sprite from items" ) );
        menu.addentry( 1, true, MENU_AUTOASSIGN, _( "Restore default sprite" ) );
        menu.addentry( 2, true, MENU_AUTOASSIGN, _( "Cancel" ) );

        menu.query();
        if( menu.ret == 0 ) {
            item_location sprite_loc;
            auto armor_filter = [&]( const item & i ) {
                return i.is_armor();
            };
            sprite_loc = game_menus::inv::titled_filter_menu( armor_filter,
                         you,
                         _( "Select appearance of this armor:" ),
                         -1,
                         _( "You have nothing to wear." ) );
            if( sprite_loc && sprite_loc.get_item() ) {
                const item *sprite_item = sprite_loc.get_item();
                const std::string variant = ccb::domains::items::has_itype_variant( *( sprite_item ) ) ?
                                            ccb::domains::items::itype_variant( *( sprite_item ) ).id : "";
                target_item->set_var( "sprite_override", sprite_item->typeId().str() );
                target_item->set_var( "sprite_override_variant", variant );
            }
        } else if( menu.ret == 1 ) {
            target_item->erase_var( "sprite_override" );
            target_item->erase_var( "sprite_override_variant" );
        }
    }
}

static int get_line_count( player_display_tab curtab,
                           Character &you,
                           const std::vector<speedlist_entry> &speedlist,
                           std::vector<trait_and_var> &traitslist,
                           const std::vector<bionic_grouping> &bionicslist,
                           const std::vector<std::pair<std::string,
                           std::string>> &effect_name_and_text,
                           const std::vector<HeaderSkill> &skillslist )
{
    switch( curtab ) {
        case player_display_tab::stats:
            return 9;
        case player_display_tab::encumbrance: {
            const std::vector<std::pair<bodypart_id, bool>> bps = list_and_combine_bps( you, nullptr );
            return bps.size();
        }
        case player_display_tab::speed:
            return speedlist.size();
        case player_display_tab::traits:
            return traitslist.size();
        case player_display_tab::bionics:
            return bionicslist.size();
        case player_display_tab::effects:
            return effect_name_and_text.size();
        case player_display_tab::skills:
            return skillslist.size();
        case player_display_tab::proficiencies:
            return ccb::domains::character::display_proficiencies( you ).size();
        case player_display_tab::num_tabs:
            cata_fatal( "Invalid curtab" );
    }
    return 0;
}

bool handle_player_display_action( Character &you, unsigned int &line,
                                   unsigned int &info_line,
                                   player_display_tab &curtab, input_context &ctxt, const ui_adaptor &ui_tip,
                                   const ui_adaptor &ui_info, const ui_adaptor &ui_stats, const ui_adaptor &ui_encumb,
                                   const ui_adaptor &ui_speed, const ui_adaptor &ui_traits, const ui_adaptor &ui_bionics,
                                   const ui_adaptor &ui_effects, const ui_adaptor &ui_skills, const ui_adaptor &ui_proficiencies,
                                   const std::vector<speedlist_entry> &speedlist,
                                   std::vector<trait_and_var> &traitslist,
                                   const std::vector<bionic_grouping> &bionicslist,
                                   const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                                   const std::vector<HeaderSkill> &skillslist, bool customize_character,
                                   const std::vector<catacurses::window *> &windows, const catacurses::window &w_tip,
                                   int &tip_btn_selected )
{
    const auto invalidate_tab = [&]( const player_display_tab tab ) {
        switch( tab ) {
            case player_display_tab::stats:
                ui_stats.invalidate_ui();
                break;
            case player_display_tab::encumbrance:
                ui_encumb.invalidate_ui();
                break;
            case player_display_tab::speed:
                ui_speed.invalidate_ui();
                break;
            case player_display_tab::traits:
                ui_traits.invalidate_ui();
                break;
            case player_display_tab::bionics:
                ui_bionics.invalidate_ui();
                break;
            case player_display_tab::effects:
                ui_effects.invalidate_ui();
                break;
            case player_display_tab::skills:
                ui_skills.invalidate_ui();
                break;
            case player_display_tab::proficiencies:
                ui_proficiencies.invalidate_ui();
                break;
            case player_display_tab::num_tabs:
                cata_fatal( "Invalid tab" );
        }
    };

    unsigned int line_count = get_line_count( curtab, you, speedlist, traitslist, bionicslist,
                              effect_name_and_text, skillslist );

    if( line_count > 0 ) {
        line = std::clamp( line, 0U, line_count - 1 );
        if( curtab == player_display_tab::skills ) {
            skip_skill_headers( skillslist, line, true );
        }
    } else {
        line = 0;
    }

    bool done = false;
    const std::string action = ctxt.handle_input();

    if( navigate_ui_list( action, line, 3, line_count, true ) ) {
        if( tip_btn_selected != -1 ) {
            tip_btn_selected = -1;
            ui_tip.invalidate_ui();
        }
        if( curtab == player_display_tab::skills ) {
            // including actios "PAGE_UP", and "HOME", because these shouldn't wrap
            const bool inc = action == "DOWN" || action == "PAGE_DOWN" || action == "PAGE_UP" ||
                             action == "SCROLL_DOWN" || action == "HOME";
            skip_skill_headers( skillslist, line, inc );
        }
        info_line = 0;
        invalidate_tab( curtab );
        ui_info.invalidate_ui();
    } else if( action == "MOUSE_MOVE" ) {
        int orig_tip_btn = tip_btn_selected;
        tip_btn_selected = -1;
        std::optional<point> p;
        for( size_t i = 0; i < windows.size(); i++ ) {
            p = ctxt.get_coordinates_text( *windows[i] );
            if( p.has_value() && window_contains_point_relative( *windows[i], p.value() ) ) {
                invalidate_tab( curtab );
                curtab = player_display_tab( i );
                invalidate_tab( curtab );
                line_count = get_line_count( curtab, you, speedlist, traitslist, bionicslist, effect_name_and_text,
                                             skillslist );
                line = std::clamp( p.value().y - 1, 0, int( line_count ) );
                ui_info.invalidate_ui();
                break;
            }
        }
        p = ctxt.get_coordinates_text( w_tip );
        if( p.has_value() && window_contains_point_relative( w_tip, p.value() ) ) {
            int rightX = catacurses::getmaxx( w_tip ) - p.value().x;
            if( rightX  > 1 && rightX < 5 ) {
                tip_btn_selected = 2;
            } else if( rightX >= 7 && rightX < 17 ) {
                tip_btn_selected = 1;
            } else if( customize_character && rightX > 17  && rightX <= 30 ) {
                tip_btn_selected = 0;
            }
        }
        if( orig_tip_btn != tip_btn_selected ) {
            ui_tip.invalidate_ui();
        }
    } else if( action == "LEFT" || action == "PREV_TAB" || action == "RIGHT" || action == "NEXT_TAB" ) {
        if( tip_btn_selected != -1 ) {
            tip_btn_selected = -1;
            ui_tip.invalidate_ui();
        }
        invalidate_tab( curtab );
        curtab = inc_clamp_wrap( curtab, action == "RIGHT" || action == "NEXT_TAB",
                                 player_display_tab::num_tabs );
        invalidate_tab( curtab );
        line = curtab == player_display_tab::skills ? 1 : 0; // avoid a call to skip_skill_headers
        info_line = 0;
        ui_info.invalidate_ui();
    } else if( action == "SELECT_TRAIT_VARIANT" ) {
        if( curtab == player_display_tab::traits ) {
            const mutation_variant *var = nullptr;
            if( you.world() != nullptr ) {
                var = ccb::legacy_frontends::menus::run_with_interactive_choices( *you.world(), [&]() {
                    return traitslist[line].trait->pick_variant_menu( you.world() );
                } );
            } else {
                var = traitslist[line].trait->pick_variant_menu( nullptr );
            }
            ccb::domains::character::set_mut_variant( you,  traitslist[line].trait, var );
            const std::string &varid = var == nullptr ? "" : var->id;
            traitslist[line].variant = varid;
        }
    } else if( action == "QUIT" ) {
        done = true;
    } else if( action == "CONFIRM" || action == "SELECT" ) {
        bool header_clicked = false;
        if( action == "SELECT" ) {
            header_clicked = false;
            int mouse_line = -1;
            if( curtab < player_display_tab::num_tabs ) {
                std::optional<point> p = ctxt.get_coordinates_text( *windows[int( curtab )] );
                if( p.has_value() && window_contains_point_relative( *windows[int( curtab )], p.value() ) ) {
                    mouse_line = std::clamp( p.value().y - 1, 0, int( line_count ) );
                    header_clicked = p.value().y == 0;
                    if( curtab == player_display_tab::skills && skillslist[mouse_line].is_header ) {
                        mouse_line = -1;
                    }
                }
            }
            if( tip_btn_selected != -1 ) {
                switch( tip_btn_selected ) {
                    case 0:
                        if( customize_character ) {
                            on_customize_character( you );
                        }
                        break;
                    case 1:
                        character_ui::disp_morale( you );
                        break;
                    case 2:
                        ctxt.display_menu();
                        break;
                }
                return done;
            } else if( mouse_line == -1 ) {
                return done;
            }
        }
        switch( curtab ) {
            default:
                break;
            case player_display_tab::stats:
                if( header_clicked ) {
                    display_bodygraph( you );
                }

                invalidate_tab( curtab );
                break;
            case player_display_tab::skills:
                invalidate_tab( curtab );
                break;
            case player_display_tab::proficiencies:
                const std::vector<display_proficiency> profs = ccb::domains::character::display_proficiencies(
                            you );
                if( !profs.empty() ) {
                    show_proficiencies_window( you, profs[line].id );
                }
                break;
        }
    } else if( action == "CHANGE_PROFESSION_NAME" ) {
        string_input_popup popup;
        popup.title( _( "Profession Name: " ) )
        .width( 25 )
        .text( "" )
        .max_length( 25 )
        .query();

        you.identity().custom_profession = popup.text();
        ui_tip.invalidate_ui();
    } else if( action == "VIEW_PROFICIENCIES" ) {
        show_proficiencies_window( you );

    } else if( action == "morale" ) {
        character_ui::disp_morale( you );
    } else if( action == "VIEW_BODYSTAT" ) {
        display_bodygraph( you );
    } else if( customize_character && action == "SWITCH_GENDER" ) {
        on_customize_character( you );
    } else if( action == "SCROLL_INFOBOX_UP" ) {
        if( info_line > 0 ) {
            --info_line;
            ui_info.invalidate_ui();
        }
    } else if( action == "SCROLL_INFOBOX_DOWN" ) {
        ++info_line;
        ui_info.invalidate_ui();
    } else if( action == "MEDICAL_MENU" ) {
        if( ccb::domains::character::disp_medical( you ) ) {
            done = true;
        }
    } else if( action == "SELECT_STATS_TAB" ) {
        invalidate_tab( curtab );
        curtab = player_display_tab::stats;
        invalidate_tab( curtab );
        line = 0;
        info_line = 0;
        ui_info.invalidate_ui();
    } else if( action == "SELECT_ENCUMBRANCE_TAB" ) {
        invalidate_tab( curtab );
        curtab = player_display_tab::encumbrance;
        invalidate_tab( curtab );
        line = 0;
        info_line = 0;
        ui_info.invalidate_ui();
    } else if( action == "SELECT_SKILLS_TAB" ) {
        invalidate_tab( curtab );
        curtab = player_display_tab::skills;
        invalidate_tab( curtab );
        line = 1; // avoid a call to skip_skill_headers
        info_line = 0;
        ui_info.invalidate_ui();
    } else if( action == "SELECT_TRAITS_TAB" ) {
        invalidate_tab( curtab );
        curtab = player_display_tab::traits;
        invalidate_tab( curtab );
        line = 0;
        info_line = 0;
        ui_info.invalidate_ui();
    } else if( action == "SELECT_BIONICS_TAB" ) {
        invalidate_tab( curtab );
        curtab = player_display_tab::bionics;
        invalidate_tab( curtab );
        line = 0;
        info_line = 0;
        ui_info.invalidate_ui();
    } else if( action == "SELECT_EFFECTS_TAB" ) {
        invalidate_tab( curtab );
        curtab = player_display_tab::effects;
        invalidate_tab( curtab );
        line = 0;
        info_line = 0;
        ui_info.invalidate_ui();
    } else if( action == "SELECT_PROFICIENCIES_TAB" ) {
        invalidate_tab( curtab );
        curtab = player_display_tab::proficiencies;
        invalidate_tab( curtab );
        line = 0;
        info_line = 0;
        ui_info.invalidate_ui();
    } else if( action == "CHANGE_ARMOR_SPRITE" ) {
        change_armor_sprite( you );
    }
    return done;
}

std::pair<unsigned, unsigned> calculate_shared_column_win_height(
    const unsigned available_height, unsigned first_win_size_y_max, unsigned second_win_size_y_max )
/**
 * Calculate max allowed height of two windows sharing column space.
 */
{
    if( ( second_win_size_y_max + 1 + first_win_size_y_max ) > available_height ) {
        // maximum space for either window if they're both the same size
        unsigned max_shared_y = ( available_height - 1 ) / 2;
        if( std::min( second_win_size_y_max, first_win_size_y_max ) > max_shared_y ) {
            // both are larger than the shared size
            second_win_size_y_max = max_shared_y;
            first_win_size_y_max = available_height - 1 - second_win_size_y_max;
        } else if( first_win_size_y_max <= max_shared_y ) {
            // first window is less than the shared size, so give space to second window
            second_win_size_y_max = available_height - 1 - first_win_size_y_max;
        } else {
            // second window is less than the shared size
            first_win_size_y_max = available_height - 1 - second_win_size_y_max;
        }
    }
    return { first_win_size_y_max, second_win_size_y_max };
}


} // namespace ccb::legacy_frontends::menus::player_display_detail
