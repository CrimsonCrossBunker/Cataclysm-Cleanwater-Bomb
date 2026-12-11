#include "legacy_frontends/menus/player_display_split_internal.h"

namespace ccb::legacy_frontends::menus::player_display_detail
{

bool is_cqb_skill( const skill_id &id )
{
    // TODO: this skill list here is used in other places as well. Useless redundancy and
    // dependency. Maybe change it into a flag of the skill that indicates it's a skill used
    // by the bionic?
    static const std::array<skill_id, 5> cqb_skills = { {
            skill_melee, skill_unarmed, skill_cutting,
            skill_bashing, skill_stabbing,
        }
    };
    return std::find( cqb_skills.begin(), cqb_skills.end(), id ) != cqb_skills.end();
}

void draw_effects_tab( ui_adaptor &ui, const catacurses::window &w_effects,
                              const unsigned line, const player_display_tab curtab,
                              const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                              const input_context &ctxt )
{
    werase( w_effects );
    const bool is_current_tab = curtab == player_display_tab::effects;
    const nc_color title_col = is_current_tab ? h_light_gray : c_light_gray;
    if( is_current_tab ) {
        ui.set_cursor( w_effects, point::zero );
    }
    center_print( w_effects, 0, title_col, _( title_EFFECTS ) );
    right_print( w_effects, 0, 0, title_col, string_format( "[<color_yellow>%s</color>]",
            ctxt.get_desc( "SELECT_EFFECTS_TAB" ) ) );
    const int height = getmaxy( w_effects ) - 1;
    const bool do_draw_scrollbar = height < static_cast<int>( effect_name_and_text.size() );
    const int width = getmaxx( w_effects ) - 1 - ( do_draw_scrollbar ? 1 : 0 );
    const auto& [i_start, i_end] = subindex_around_cursor( effect_name_and_text.size(), height, line,
        is_current_tab );

    for( size_t i = i_start; i < static_cast<size_t>( i_end ); ++i ) {
        const bool highlight_line = is_current_tab && i == line;
        const point pos( 1, 1 + i - i_start );
        if( highlight_line ) {
            ui.set_cursor( w_effects, pos );
        }
        trim_and_print( w_effects, pos, width,
                        highlight_line ? h_light_gray : c_light_gray, effect_name_and_text[i].first );
    }
    if( do_draw_scrollbar ) {
        draw_scrollbar( w_effects, i_start, height, effect_name_and_text.size(), point( width + 1, 1 ),
                        c_white, true );
    }
    wnoutrefresh( w_effects );
}

static void draw_effects_info( const catacurses::window &w_info, const unsigned line,
                               const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                               const unsigned info_line )
{
    werase( w_info );
    const size_t actual_size = effect_name_and_text.size();
    if( line < actual_size ) {
        draw_x_info( w_info, effect_name_and_text[line].second, info_line );
    }
    wnoutrefresh( w_info );
}

void draw_skills_tab( ui_adaptor &ui, const catacurses::window &w_skills,
                             Character &you, unsigned int line, const player_display_tab curtab,
                             std::vector<HeaderSkill> &skillslist, const input_context &ctxt )
{
    werase( w_skills );
    const bool is_current_tab = curtab == player_display_tab::skills;
    nc_color cstatus = is_current_tab ? h_light_gray : c_light_gray;
    if( is_current_tab ) {
        ui.set_cursor( w_skills, point::zero );
    }
    center_print( w_skills, 0, cstatus, _( title_SKILLS ) );
    right_print( w_skills, 0, 0, c_light_gray, string_format( "[<color_yellow>%s</color>]",
            ctxt.get_desc( "SELECT_SKILLS_TAB" ) ) );

    const int height = getmaxy( w_skills ) - 1;
    const bool do_draw_scrollbar = height < static_cast<int>( skillslist.size() );
    const int width = getmaxx( w_skills ) - 1 - ( do_draw_scrollbar ? 1 : 0 );

    const auto& [i_start, i_end] = subindex_around_cursor( skillslist.size(), height, line,
        is_current_tab );

    int y_pos = 1;
    for( int i = i_start; i < i_end; ++i, ++y_pos ) {
        const Skill *aSkill = skillslist[i].skill;
        if( skillslist[i].is_header ) {
            const SkillDisplayType t = SkillDisplayType::get_skill_type( aSkill->display_category() );
            std::string type_name = t.display_string();
            center_print( w_skills, y_pos, c_yellow, type_name );
        } else {
            const SkillLevel &level = you.get_skill_level_object( aSkill->ident() );
            int exercise = level.knowledgeExperience();
            int level_num = level.knowledgeLevel();
            const bool can_train = level.can_train();
            const bool skill_gap = level_num > level.level();
            const bool skill_small_gap = exercise > level.exercise();
            bool locked = false;
            if( ccb::domains::character::has_active_bionic( you,  bio_cqb ) && is_cqb_skill( aSkill->ident() ) ) {
                level_num = 5;
                exercise = 0;
                locked = true;
            }
            level_num = you.enchantment_cache->modify_value( aSkill->ident(), level_num );
            if( is_current_tab && i == static_cast<int>( line ) ) {
                ui.set_cursor( w_skills, point( 1, y_pos ) );
                if( locked ) {
                    cstatus = h_yellow;
                } else if( !can_train ) {
                    cstatus = h_white;
                } else if( exercise >= 100 ) {
                    cstatus = h_pink;
                } else if( skill_gap || skill_small_gap ) {
                    cstatus = h_light_cyan;
                } else {
                    cstatus = h_light_blue;
                }
            } else {
                if( locked ) {
                    cstatus = c_yellow;
                } else if( skill_gap || skill_small_gap ) {
                    cstatus = c_light_cyan;
                } else if( !can_train ) {
                    cstatus = c_white;
                } else {
                    cstatus = c_light_blue;
                }
            }
            mvwprintz( w_skills, point( 1, y_pos ), cstatus, "%s:", aSkill->name() );
            if( aSkill->ident() == skill_dodge ) {
                mvwprintz( w_skills, point( width - 11, y_pos ), cstatus, "%4.1f/%-2d(%2d%%)", you.get_dodge(),
                           level_num, ( exercise < 0 ? 0 : exercise ) );
            } else {
                mvwprintz( w_skills, point( width - 6, y_pos ), cstatus, "%-2d(%2d%%)", level_num,
                           ( exercise < 0 ? 0 : exercise ) );
            }
        }
    }

    if( do_draw_scrollbar ) {
        draw_scrollbar( w_skills, i_start, height, skillslist.size(), point( width + 1, 1 ), c_white,
                        true );
    }
    wnoutrefresh( w_skills );
}


static void draw_speed_info( const catacurses::window &w_info,
                             unsigned int line,
                             const std::vector<speedlist_entry> &speedlist )
{
    werase( w_info );

    if( line >= speedlist.size() ) {
        wnoutrefresh( w_info );
        return;
    }

    if( speedlist[line].val != 0 ) {
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w_info, point( 1, 0 ), c_light_gray,
                   //~ One of a list of reasons speed or movecost are being changed
                   _( "Cause: %s" ), speedlist[line].description );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w_info, point( 1, 1 ), c_light_gray,
                   //~ speed or movecost reduced by a constant or percentage
                   speedlist[line].val < 0 ? _( "Effect: %1$s reduced by %2$d%3$c" ) :
                   //~ speed or movecost increased by a constant or percentage
                   _( "Effect: %1$s increased by %2$d%3$c" ),
                   speedlist[line].is_speed ? _( "Speed" ) : _( "Move Cost" ),
                   std::abs( speedlist[line].val ),
                   speedlist[line].percent ? '%' : ' ' );
    } else {
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w_info, point( 1, 0 ), c_light_gray, speedlist[line].description );
    }

    wnoutrefresh( w_info );
}

static void draw_skills_info( const catacurses::window &w_info, const Character &you,
                              unsigned int line,
                              const std::vector<HeaderSkill> &skillslist, const unsigned info_line )
{
    werase( w_info );

    const Skill *selectedSkill = nullptr;
    if( line < skillslist.size() && !skillslist[line].is_header ) {
        selectedSkill = skillslist[line].skill;
    }

    if( selectedSkill ) {
        const SkillLevel &level = you.get_skill_level_object( selectedSkill->ident() );
        std::string info_text = selectedSkill->description();
        info_text = string_format( _( "%s\n%s\n%s" ), info_text,
                                   selectedSkill->get_level_description( level.knowledgeLevel(), false ),
                                   selectedSkill->get_level_description( level.level(), true ) );
        float level_gap = 100.0f * std::max( level.knowledgeLevel(), 1 ) / std::max( level.level(), 1 );
        if( level.knowledgeLevel() == 1 && level.level() == 0 ) {
            level_gap = 150.0f;
        }
        float learning_bonus = 100.0f * std::max( ( 1.0f + you.get_int() / 40.0f ) - 0.1f *
            level.exercise() / level.knowledgeExperience(), 1.0f );
        if( level.isRusty() ) {
            info_text = string_format( _( "%s\n\nPractical level: %d (%d%%) " ), info_text,
                                       level.level(), level.exercise() );
            if( level.knowledgeLevel() > level.level() ) {
                info_text = string_format( _( "%s| Learning bonus: %.0f%%" ), info_text,
                                           level_gap );
            } else {
                info_text = string_format( _( "%s| Learning bonus: %.0f%%" ), info_text,
                                           learning_bonus );
            }
        }
        draw_x_info( w_info, info_text, info_line );
    }

    wnoutrefresh( w_info );
}

std::vector<speedlist_entry> get_speedlist_entries( const Character &you, int &move_cost,
        const std::map<std::string, int> &speed_effects )
{
    std::vector<speedlist_entry> entries;

    for( const std::pair<const std::string, int> &speed_effect : speed_effects ) {
        if( speed_effect.second != 0 ) {
            const speedlist_entry entry { true, speed_effect.first, speed_effect.second, false };
            entries.push_back( entry );
        }
    }

    for( const speed_bonus_effect &effect : ccb::domains::character::get_speed_bonus_effects( you ) ) {
        if( effect.bonus != 0 && speed_effects.end() == speed_effects.find( effect.description ) ) {
            const speedlist_entry entry { true, effect.description, effect.bonus, false };
            entries.push_back( entry );
        }
    }


    float movecost = 100;
    for( const run_cost_effect &effect : ccb::domains::character::run_cost_effects( you,  movecost ) ) {
        const int percent = std::trunc( effect.times * 100 - 100 ); // truncate toward 0%
        const int constant = std::trunc( effect.plus ); // truncate toward 0
        if( ( effect.times != 1.0 && percent == 0 ) || ( effect.plus != 0 && constant == 0 ) ) {
            continue; // negligible effect
        }
        const speedlist_entry entry { false, effect.description, percent != 0 ? percent : constant, percent != 0 };
        entries.push_back( entry );
    }
    move_cost = static_cast<int>( movecost );

    return entries;
}

void draw_speed_tab( ui_adaptor &ui, const catacurses::window &w_speed,
                            const unsigned line, const player_display_tab curtab,
                            const Character &you,
                            const std::vector<speedlist_entry> &speedlist, const int move_cost )
{
    werase( w_speed );
    const bool is_current_tab = curtab == player_display_tab::speed;
    if( is_current_tab ) {
        ui.set_cursor( w_speed, point( 0, 2 ) );
    }

    const int speed = you.get_speed();
    center_print( w_speed, 0, c_light_gray, string_format( "%s: <color_%s>%d</color>",
            _( title_SPEED ), speed >= 100 ? "light_green" : "red", speed ) );
    center_print( w_speed, 1, c_light_gray, string_format( "%s: <color_%s>%d</color>",
            _( title_MOVE_COST ), move_cost <= 100 ? "light_green" : "red", move_cost ) );

    const int height = getmaxy( w_speed ) - 2;
    const bool do_draw_scrollbar = height < static_cast<int>( speedlist.size() );
    const int width = getmaxx( w_speed ) - 1 - ( do_draw_scrollbar ? 1 : 0 );
    const auto& [i_start, i_end] = subindex_around_cursor( speedlist.size(), height, line,
        is_current_tab );

    for( size_t i = i_start; i < static_cast<size_t>( i_end ); ++i ) {
        const bool highlight_line = is_current_tab && i == line;
        const point pos( 1, 2 + i - i_start );
        if( highlight_line ) {
            ui.set_cursor( w_speed, pos );
        }
        const speedlist_entry &entry = speedlist[i];

        // +speed is good, -movecost is good
        const nc_color col = entry.is_speed == ( entry.val > 0 ) ? c_light_green : c_red;
        const nc_color hcol = highlight_line ? hilite( col ) : col;
        mvwprintz( w_speed, pos, hcol, "%s", entry.description );
        //~ single character abbreviations for Speed and Move Cost
        mvwprintz( w_speed, pos + point( 18, 0 ), hcol, "%s", entry.is_speed ? _( "S" ) : _( "M" ) );
        if( entry.val != 0 ) {
            const char prefix = entry.val < 0 ? '-' : '+';
            const char suffix = entry.percent ? '%' : ' ';
            if( std::abs( entry.val ) < 1000 ) {
                mvwprintz( w_speed, pos + point( 19, 0 ), hcol, "%c%3d%c", prefix, std::abs( entry.val ), suffix );
            } else {
                // broken limbs or very big numbers can cause this
                mvwprintz( w_speed, pos + point( 19, 0 ), hcol, "%c!!!%c", prefix, suffix );
            }
        }
    }

    if( do_draw_scrollbar ) {
        draw_scrollbar( w_speed, i_start, height, speedlist.size(), point( width + 1, 2 ),
                        c_white, true );
    }

    wnoutrefresh( w_speed );
}

void draw_info_window( const catacurses::window &w_info, const Character &you,
                              const unsigned line, const unsigned info_line, const player_display_tab curtab,
                              const std::vector<speedlist_entry> &speedlist,
                              const std::vector<trait_and_var> &traitslist,
                              const std::vector<bionic_grouping> &bionicslist,
                              const std::vector<std::pair<std::string, std::string>> &effect_name_and_text,
                              const std::vector<HeaderSkill> &skillslist )
{
    switch( curtab ) {
        case player_display_tab::stats:
            draw_stats_info( w_info, you, line );
            break;
        case player_display_tab::encumbrance:
            draw_encumbrance_info( w_info, you, line, info_line );
            break;
        case player_display_tab::speed:
            draw_speed_info( w_info, line, speedlist );
            break;
        case player_display_tab::skills:
            draw_skills_info( w_info, you, line, skillslist, info_line );
            break;
        case player_display_tab::traits:
            draw_traits_info( w_info, you, line, traitslist, info_line );
            break;
        case player_display_tab::bionics:
            draw_bionics_info( w_info, line, bionicslist, info_line );
            break;
        case player_display_tab::effects:
            draw_effects_info( w_info, line, effect_name_and_text, info_line );
            break;
        case player_display_tab::proficiencies:
            draw_proficiencies_info( w_info, line, you, info_line );
            break;
        case player_display_tab::num_tabs:
            cata_fatal( "Invalid curtab" );
    }
}


} // namespace ccb::legacy_frontends::menus::player_display_detail
