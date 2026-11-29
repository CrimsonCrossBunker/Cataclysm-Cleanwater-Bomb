#include "ranged.h"
#include "domains/combat/combat_internal.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "avatar.h"
#include "cached_options.h"
#include "character.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "cursesdef.h"
#include "enums.h"
#include "game.h"
#include "gun_mode.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "item.h"
#include "item_location.h"
#include "magic.h"
#include "magic_type.h"
#include "map.h"
#include "mapdata.h"
#include "options.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "point.h"
#include "ranged_actions.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "units.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"

namespace ccb::internal::combat_split
{

struct target_ui_curses_state {
    catacurses::window w_target;
};

target_ui::target_ui() : curses_state( std::make_unique<target_ui_curses_state>() ) {}
target_ui::~target_ui() = default;

void target_ui::position_ui_window( ui_adaptor &ui )
{
    ui.position_from_window( curses_state->w_target );
}

std::shared_ptr<void> target_ui::create_ui_session()
{
    auto ui = std::make_shared<ui_adaptor>();
    ui->on_screen_resize( [this]( ui_adaptor & adaptor ) {
        init_window_and_input();
        position_ui_window( adaptor );
    } );
    ui->mark_resize();
    ui->on_redraw( [this]( const ui_adaptor & ) {
        draw_ui_window();
    } );
    return ui;
}

void target_ui::init_window_layout()
{
    int top = 0;
    int width = panel_manager::get_manager().get_current_layout().panels().begin()->get_width();
    int height;
    narrow = width <= 42;
    if( narrow ) {
        if( width < 34 ) {
            width = 34;
        }
        height = 24;
        compact = true;
    } else {
        width = 55;
        compact = TERMY < 41;
        tiny = TERMY < 28;
        bool use_whole_sidebar = TERMY < 32;
        if( use_whole_sidebar ) {
            // If we're extremely short on space, use the whole sidebar.
            height = TERMY;
        } else if( compact ) {
            // Cover up more low-value ui elements if we're tight on space.
            height = 28;
        } else {
            // Go all out
            height = 33;
        }
    }

    curses_state->w_target = catacurses::newwin( height, width, point( TERMX - width, top ) );
}

} // namespace ccb::internal::combat_split

namespace
{

using confidence_rating = ccb::internal::combat_split::confidence_rating;
using aim_type_prediction = ccb::internal::combat_split::aim_type_prediction;
using RatingVector = ccb::internal::combat_split::rating_vector;
using target_ui = ccb::internal::combat_split::target_ui;

static int print_steadiness( const catacurses::window &w, int line_number, double steadiness )
{
    const int window_width = getmaxx( w ) - 2; // Window width minus borders.

    if( get_option<std::string>( "ACCURACY_DISPLAY" ) == "numbers" ) {
        std::string steadiness_s = string_format( "%s: %d%%", _( "Steadiness" ),
            static_cast<int>( 100.0 * steadiness ) );
        mvwprintw( w, point( 1, line_number++ ), steadiness_s );
    } else {
        const std::string &steadiness_bar = get_labeled_bar( steadiness, window_width,
            _( "Steadiness" ), '*' );
        mvwprintw( w, point( 1, line_number++ ), steadiness_bar );
    }

    return line_number;
}

static void print_confidence_ratings( const catacurses::window &w,
                                      const std::vector < confidence_rating > &ratings, int &line_number, int width, int &column_number,
                                      nc_color col )
{
    for( const confidence_rating &cr : ratings ) {
        std::string label = pgettext( "aim_confidence", cr.label.c_str() );
        std::string symbols = string_format( "<color_%s>%c</color> = %s", cr.color, cr.symbol, label );
        int line_len = utf8_width( label ) + 5; // 5 for '# = ' and whitespace at end
        if( ( width - column_number ) < line_len ) {
            column_number = 1;
            line_number++;
        }
        print_colored_text( w, point( column_number, line_number ), col, col, symbols );
        column_number += line_len;
    }
    line_number++;
}

static void print_confidence_rating_bar( const catacurses::window &w,
        aim_type_prediction prediction, int &line_number, int width, nc_color col )
{
    RatingVector confidence_ratings;
    std::transform( prediction.ratings.begin(), prediction.ratings.end(),
                    std::back_inserter( confidence_ratings ),
    [&]( const confidence_rating & config ) {
        return std::make_tuple( config.aim_level, config.symbol, config.color );
    } );

    const std::string &confidence_bar = ccb::internal::combat_split::get_colored_bar(
                                            prediction.confidence, width, "",
                                            confidence_ratings.begin(), confidence_ratings.end() );

    print_colored_text( w, point( 1, line_number++ ), col, col, confidence_bar );
}

static int print_ranged_chance( const catacurses::window &w, int line_number,
                                const std::vector < aim_type_prediction > &aim_chances, const int time,
                                const target_ui::TargetMode mode, bool sling = false )
{
    std::vector < aim_type_prediction > sorted = aim_chances;

    // Sort aim types so that 'current' mode is placed at the current probability it provides
    // TODO: consider removing it, but for now it demonstrates the odds changing pretty well
    std::sort( sorted.begin(), sorted.end(),
    []( const auto & lhs, const auto & rhs ) {
        return lhs.confidence < rhs.confidence;
    } );

    int width = getmaxx( w ) - 2; // window width minus borders
    const int bars_pad = 3;
    bool display_numbers = get_option < std::string > ( "ACCURACY_DISPLAY" ) == "numbers";
    bool narrow = panel_manager::get_manager().get_current_layout().panels().begin()->get_width() <= 42;
    nc_color col = c_light_gray;

    const bool is_throw = mode == target_ui::TargetMode::Throw ||
                          mode == target_ui::TargetMode::ThrowBlind;

    if( !is_throw ) {
        const auto &current_steadiness_it = std::find_if( sorted.begin(),
        sorted.end(), []( const aim_type_prediction & atp ) {
            return atp.is_default;
        } );
        if( current_steadiness_it != sorted.end() ) {
            line_number = print_steadiness( w, line_number, current_steadiness_it->steadiness );
        }
    }

    // Start printing by available width of aim window
    if( narrow ) {
        std::vector < std::string > t_aims( 4 );
        std::vector < std::string > t_confidence( 20 );
        int aim_iter = 0;
        int conf_iter = 0;
        if( !display_numbers ) {
            int column_number = 1;
            print_confidence_ratings( w, aim_chances.front().ratings, line_number, width, column_number, col );
            width -= bars_pad;
        } else {
            std::string symbols = _( " <color_green>Great</color> <color_light_gray>Normal</color>"
                                     " <color_magenta>Graze</color> <color_dark_gray>Miss</color> <color_light_blue>Moves</color>" );
            fold_and_print( w, point( 1, line_number++ ), width + bars_pad, c_dark_gray, symbols );
            int len = utf8_width( symbols ) - 121; // to subtract color codes
            if( len > width + bars_pad ) {
                line_number++;
            }
            for( int i = 0; i < width; i++ ) {
                mvwprintw( w, point( i + 1, line_number ), "-" );
            }
        }
        for( const aim_type_prediction &out : sorted ) {
            if( display_numbers ) {
                t_aims[aim_iter] = string_format( "<color_dark_gray>%s:</color>",
                                                  is_throw ? ( sling ? _( "Launch" ) : _( "Throw" ) ) : out.name );
                t_confidence[( aim_iter * 5 ) + 4] = string_format( "<color_light_blue>%d</color>", out.moves );
            } else {
                if( is_throw ) {
                    print_colored_text( w, point( 1, line_number ), col, col, sling ? _( "Launch:" ) : _( "Throw:" ) );
                } else {
                    print_colored_text( w, point( 1, line_number ), col, col, string_format( _( "%s %s:" ), out.name,
                            _( "Aim" ) ) );
                }
                right_print( w, line_number++, 1, c_light_blue, _( "Moves" ) );
                right_print( w, line_number, 1, c_light_blue, string_format( "%d", out.moves ) );
            }

            if( display_numbers ) {
                int last_chance = 0;
                conf_iter = 0;
                for( const confidence_rating &cr : narrow ? aim_chances.front().ratings : out.ratings ) {
                    int chance = std::min < int > ( 100, 100.0 * ( cr.aim_level ) * out.confidence ) - last_chance;
                    last_chance += chance;
                    t_confidence[conf_iter + ( aim_iter * 5 )] = string_format( "<color_%s>%3d%%</color>", cr.color,
                        chance );
                    conf_iter++;
                    if( conf_iter == 3 ) {
                        t_confidence[conf_iter + ( aim_iter * 5 )] = string_format( "<color_%s>%3d%%</color>", "dark_gray",
                            100 - last_chance );
                    }
                }
                aim_iter++;
            } else {
                print_confidence_rating_bar( w, out, line_number, width, col );
            }
        }

        // Draw tables for compact Numbers display
        if( display_numbers ) {
            const std::string divider = "|";
            int left_pad = 8;
            int columns = 5;
            insert_table( w, left_pad, ++line_number, columns, c_light_gray, divider, true, t_confidence );
            insert_table( w, 0, line_number, 1, c_light_gray, "", false, t_aims );
            line_number = line_number + 4; // 4 to account for the tables
        }
        return line_number;
    } else { // print normally

        int column_number = 1;
        if( !narrow ) {
            std::string label = _( "Symbols:" );
            mvwprintw( w, point( column_number, line_number ), label );
            column_number += utf8_width( label ) + 1; // 1 for whitespace after 'Symbols:'
        }

        print_confidence_ratings( w, sorted.front().ratings, line_number, width, column_number, col );

        for( const aim_type_prediction &out : sorted ) {
            std::string col_hl = out.is_default ? "light_green" : "light_gray";
            std::string desc;
            if( is_throw ) {
                desc = string_format( "<color_white>[%s]</color> <color_%s>%s</color> | %s: <color_light_blue>%3d</color>",
                                      out.hotkey, col_hl, sling ? _( "Launch" ) : _( "Throw" ),
                                      sling ? _( "Moves to launch" ) : _( "Moves to throw" ), out.moves );
            } else {
                desc = time == 0 ?
                       string_format( "<color_white>[%s]</color> <color_%s>%s %s</color> | %s: <color_light_blue>%3d</color>",
                                      out.hotkey, col_hl, out.name, _( "Aim" ), _( "Moves to fire" ), out.moves ) :
                       string_format( "<color_white>[%s]</color> <color_%s>%s %s</color> | %s: <color_light_blue>%3d</color> (%d)",
                                      out.hotkey, col_hl, out.name, _( "Aim" ), _( "Moves to fire" ), out.moves, time );
            }

            print_colored_text( w, point( 1, line_number++ ), col, col, desc );

            if( display_numbers ) {
                const std::string line = enumerate_as_string( out.chances.cbegin(), out.chances.cend(),
                []( const aim_type_prediction::aim_confidence & conf ) {
                    const std::string label_loc = pgettext( "aim_confidence", conf.label.c_str() );
                    return string_format( "%s: <color_%s>%3d%%</color>", label_loc, conf.color, conf.chance );
                }, enumeration_conjunction::none );

                line_number += fold_and_print_from( w, point( 1, line_number ), width, 0, c_dark_gray, line );
            } else {
                print_confidence_rating_bar( w, out, line_number, width, col );
            }
        }

        return line_number;
    }
}

static int print_aim( const target_ui &ui, const Character &you, const catacurses::window &w,
                      int line_number, const input_context &ctxt, const item &weapon,
                      const tripoint_bub_ms &pos, const item_location &load_loc )
{
    const std::vector<aim_type_prediction> aim_chances =
        ccb::internal::combat_split::calculate_gun_aim_chances( ui, you, ctxt, weapon, pos, load_loc );
    const int time = reload_and_shoot_time( you, load_loc );
    return print_ranged_chance( w, line_number, aim_chances, time, target_ui::TargetMode::Fire );
}

static void draw_throw_aim( const target_ui &ui, const Character &you, const catacurses::window &w,
                            int &text_y, const input_context &ctxt, const item &weapon,
                            const tripoint_bub_ms &target_pos, bool is_blind_throw )
{
    const target_ui::TargetMode throwing_target_mode = is_blind_throw ?
        target_ui::TargetMode::ThrowBlind :
        target_ui::TargetMode::Throw;
    const std::vector<aim_type_prediction> aim_chances =
        ccb::internal::combat_split::calculate_throw_aim_chances(
            ui, you, ctxt, weapon, target_pos, is_blind_throw );
    text_y = print_ranged_chance( w, text_y, aim_chances, 0, throwing_target_mode,
                                  ui.sling_moves > 0 );
}

} // namespace

namespace ccb::internal::combat_split
{

void target_ui::panel_sweep_selection( int text_y )
{
    if( !selecting_sweep_speed ) {
        trim_and_print( curses_state->w_target, point( 1, text_y ), getmaxx( curses_state->w_target ) - 2,
                        c_white,
                        string_format( _( "%s to set the end of the sweep" ), ctxt.get_desc( "FIRE" ) ) );
        return;
    }
    const gun_mode gun = ccb::domains::items::gun_current_mode( *(relevant) );
    const std::array<std::string, 3> labels = { _( "Fast" ), _( "Medium" ), _( "Slow" ) };
    const int moves_per_second = you->get_speed();
    for( int i = 0; i < 3; ++i ) {
        const firearm_sweep sweep{ *sweep_start, dst, i + 1 };
        const double seconds = sweep.duration( src );
        trim_and_print( curses_state->w_target, point( 1, text_y++ ), getmaxx( curses_state->w_target ) - 2,
                        c_white,
                        string_format( _( "%s %s: %d AP, %d rounds (%.2f s)" ),
                                       burst_ctxt.get_desc( burst_presets[i].first, 1 ),
                                       labels[i], sweep_move_cost( seconds, moves_per_second ),
                                       sweep.rounds( src, gun.rpm ), seconds ) );
    }
}

void target_ui::panel_burst_selection( int text_y )
{
    const gun_mode gun = ccb::domains::items::gun_current_mode( *(relevant) );
    if( !gun || !gun.full_auto() ) {
        return;
    }
    const auto print_line = [&]( const std::string & line ) {
        if( text_y < getmaxy( curses_state->w_target ) - 1 ) {
            trim_and_print( curses_state->w_target, point( 1, text_y++ ), getmaxx( curses_state->w_target ) - 2,
                            c_white, line );
        }
    };
    const auto [minimum, maximum] = firearm_burst_round_range( burst_rounds,
        you->get_skill_level( ccb::domains::items::gun_skill( *(gun) ) ) );
    const double seconds = burst_rounds * to_seconds<double>( 1_minutes ) / gun.rpm;
    print_line( string_format( _( "Estimated: %d rounds (%.2f s)" ), burst_rounds, seconds ) );
    if( minimum != maximum ) {
        print_line( string_format( _( "Trigger estimate: %d to %d rounds" ), minimum, maximum ) );
    }
    std::string presets;
    for( const auto &[action, rounds] : burst_presets ) {
        presets += string_format( "[%s] %d  ", burst_ctxt.get_desc( action, 1 ), rounds );
    }
    print_line( presets );
    print_line( string_format( _( "[%s] +1 round  [%s] Fire" ), burst_ctxt.get_desc( "AIM", 1 ),
                               burst_ctxt.get_desc( "FIRE", 1 ) ) );
    print_line( string_format( _( "[%s] Back to aiming" ), burst_ctxt.get_desc( "QUIT", 1 ) ) );
}

void target_ui::draw_terrain_overlay()
{
    tripoint_bub_ms center = you->pos_bub() + you->mind().view_offset;

    // Removes parts that don't belong to currently visible Z level
    const auto filter_this_z = [&center]( const std::vector < tripoint_bub_ms > &traj ) {
        std::vector < tripoint_bub_ms > this_z = traj;
        this_z.erase( std::remove_if( this_z.begin(), this_z.end(),
        [&center]( const tripoint_bub_ms & p ) {
            return p.z() != center.z();
        } ), this_z.end() );
        return this_z;
    };

    // FIXME: TILES version of g->draw_line helpfully draws a cursor at last point.
    //        This creates a fake cursor if 'dst' is on a z-level we cannot see.

    // Draw approximate line of fire for each turret in range
    if( mode == TargetMode::Turrets && draw_turret_lines ) {
        // TODO: TILES version doesn't know how to draw more than 1 line at a time.
        //       We merge all lines together and draw them as a big malformed one
        std::set < tripoint_bub_ms > points;
        for( const turret_with_lof &it : turrets_in_range ) {
            std::vector < tripoint_bub_ms > this_z = filter_this_z( it.line );
            for( const tripoint_bub_ms &p : this_z ) {
                points.insert( p );
            }
        }
        // Since "trajectory" for each turret is just a straight line,
        // we can draw it even if the player can't see some parts
        points.erase( dst ); // Workaround for fake cursor on TILES
        std::vector < tripoint_bub_ms > l( points.begin(), points.end() );
        if( dst.z() == center.z() ) {
            // Workaround for fake cursor bug on TILES
            l.push_back( dst );
        }
        g->draw_line( src, center, l, true );
    }

    if( sweep_start ) {
        const auto start_line = filter_this_z( ccb::domains::maps::find_clear_path( get_map(),  src, *sweep_start ) );
        g->draw_line( *sweep_start, center, start_line );
        if( dst.z() == center.z() && firearm_sweep{ *sweep_start, dst, 2 }.duration( src ) > 0.0 ) {
            const firearm_sweep outline{ *sweep_start, dst, 2 };
            drawsq_params params = drawsq_params().highlight( true ).center( center );
            for( const tripoint_bub_ms &tile : outline.shot_targets( src, 2400 ) ) {
                if( get_map().inbounds( tile ) && you->sees( get_map(), tile ) ) {
#ifdef TILES
                    if( use_tiles ) {
                        g->draw_highlight( tile );
                    } else {
#endif
                        map_draw_ui::drawsq( get_map(), game_windows( *g ).w_terrain, tile, params );
#ifdef TILES
                    }
#endif
                }
            }
        }
    }
    // Draw trajectory
    if( mode != TargetMode::Turrets && dst != src ) {
        std::vector < tripoint_bub_ms > this_z = filter_this_z( traj );

        // Draw a highlighted trajectory only if we can see the endpoint.
        // Provides feedback to the player, but avoids leaking information
        // about tiles they can't see.
        g->draw_line( dst, center, this_z );
    }

    // Since draw_line does nothing if destination is not visible,
    // cursor also disappears. Draw it explicitly.
    if( dst.z() == center.z() ) {
        g->draw_cursor( dst );
    }

    // Draw spell AOE
    if( mode == TargetMode::Spell ) {
        drawsq_params params = drawsq_params().highlight( true ).center( center );
        for( const tripoint_bub_ms &tile : spell_aoe ) {
            if( tile.z() != center.z() ) {
                continue;
            }
#ifdef TILES
            if( use_tiles ) {
                g->draw_highlight( tile );
            } else {
#endif
                map_draw_ui::drawsq( get_map(), game_windows( *g ).w_terrain, tile, params );
#ifdef TILES
            }
#endif
        }
    }
}

void target_ui::draw_ui_window()
{
    // Clear target window and make it non-transparent.
    int width = getmaxx( curses_state->w_target );
    int height = getmaxy( curses_state->w_target );
    mvwrectf( curses_state->w_target, point::zero, c_white, ' ', width, height );

    draw_border( curses_state->w_target );
    draw_window_title();
    draw_help_notice();

    int text_y = 1; // Skip top border

    panel_cursor_info( text_y );
    text_y += compact ? 0 : 1;

    if( mode == TargetMode::Fire || mode == TargetMode::TurretManual ) {
        panel_gun_info( text_y );
        panel_recoil( text_y );
        text_y += compact ? 0 : 1;
    } else if( mode == TargetMode::Spell ) {
        panel_spell_info( text_y );
        text_y += compact ? 0 : 1;
    }

    if( sweep_start ) {
        panel_sweep_selection( text_y );
        wnoutrefresh( curses_state->w_target );
        return;
    }
    if( burst_rounds > 0 ) {
        panel_burst_selection( text_y );
        wnoutrefresh( curses_state->w_target );
        return;
    }

    bool fill_with_blank_if_no_target = !tiny;
    panel_target_info( text_y, fill_with_blank_if_no_target );
    text_y++;

    if( mode == TargetMode::Turrets ) {
        panel_turret_list( text_y );
    } else if( status == Status::Good ) {
        // TODO: these are old, consider refactoring
        if( mode == TargetMode::Fire ) {
            item_location load_loc = activity->reload_loc;
            text_y = print_aim( *this, *you, curses_state->w_target, text_y, ctxt,
                                *ccb::domains::items::gun_current_mode( *(relevant) ), dst,
                                load_loc );
        } else if( mode == TargetMode::Throw || mode == TargetMode::ThrowBlind ) {
            bool blind = mode == TargetMode::ThrowBlind;
            draw_throw_aim( *this, *you, curses_state->w_target, text_y, ctxt, *relevant, dst, blind );
        }
    }

    // Narrow layout removes the list of controls. This allows us
    // to have small window size and not suffer from it.
    bool narrow = panel_manager::get_manager().get_current_layout().panels().begin()->get_width() <= 42;
    if( !narrow ) {
        draw_controls_list( text_y );
    }

    wnoutrefresh( curses_state->w_target );
}

void target_ui::draw_window_title()
{
    mvwprintz( curses_state->w_target, point( 2, 0 ), c_white, "< " );
    trim_and_print( curses_state->w_target, point( 4, 0 ), getmaxx( curses_state->w_target ) - 7, c_red,
                    uitext_title() );
    wprintz( curses_state->w_target, c_white, " >" );
}

void target_ui::draw_help_notice()
{
    int text_y = getmaxy( curses_state->w_target ) - 1;
    int width = getmaxx( curses_state->w_target );
    const std::string label_help = string_format(
                                       narrow ? _( "[%s] show help" ) : _( "[%s] show all controls" ),
                                       ctxt.get_desc( "HELP_KEYBINDINGS", 1 ) );
    int label_width = std::min( utf8_width( label_help ), width - 6 ); // 6 for borders and "< " + " >"
    int text_x = width - label_width - 6;
    mvwprintz( curses_state->w_target, point( text_x + 1, text_y ), c_white, "< " );
    trim_and_print( curses_state->w_target, point( text_x + 3, text_y ), label_width, c_white,
                    label_help );
    wprintz( curses_state->w_target, c_white, " >" );
}

void target_ui::draw_controls_list( int text_y )
{
    std::vector<control_line_entry> lines = build_target_ui_controls_lines( *this );
    const int height = getmaxy( curses_state->w_target );
    const int available_lines = height - text_y - 1;
    if( available_lines <= 0 ) {
        return;
    }
    while( lines.size() > static_cast<size_t>( available_lines ) ) {
        lines.erase( std::max_element( lines.begin(), lines.end(),
        []( const control_line_entry & l1, const control_line_entry & l2 ) {
            return l1.order < l2.order;
        } ) );
    }

    text_y = height - lines.size() - 1;
    for( const control_line_entry &l : lines ) {
        nc_color col = c_white;
        print_colored_text( curses_state->w_target, point( 1, text_y++ ), col, col, l.str );
    }
}

void target_ui::panel_cursor_info( int &text_y )
{
    const std::vector<std::string> labels = build_target_ui_cursor_labels( *this );
    nc_color col = c_light_gray;
    const int width = getmaxx( curses_state->w_target );
    int text_x = 1;
    for( const std::string &s : labels ) {
        const int x_left = width - text_x - 1;
        const int len = utf8_width( s, true );
        if( len > x_left ) {
            text_x = 1;
            text_y++;
        }
        print_colored_text( curses_state->w_target, point( text_x, text_y ), col, col, s );
        text_x += len + 1;
    }
    text_y++;
}

void target_ui::panel_gun_info( int &text_y )
{
    const std::vector<gun_info_line> rows = build_target_ui_gun_info_lines( *this );
    for( const gun_info_line &row : rows ) {
        nc_color clr = row.color;
        print_colored_text( curses_state->w_target, point( 1, text_y++ ), clr, clr, row.text );
    }
    if( rows.size() == 1 && !ammo ) {
        text_y++;
    }
}

void target_ui::panel_recoil( int &text_y )
{
    const std::string str = build_target_ui_recoil_line( *this );
    nc_color clr = c_light_gray;
    print_colored_text( curses_state->w_target, point( 1, text_y++ ), clr, clr, str );
}

void target_ui::panel_spell_info( int &text_y )
{
    nc_color clr = c_light_gray;

    mvwprintz( curses_state->w_target, point( 1, text_y++ ), c_light_green,
               _( "Casting: %s (Level %u)" ),
               casting->name(),
               casting->get_level() );
    if( !no_mana || casting->energy_source() == magic_energy_type::none ) {
        if( casting->energy_source() == magic_energy_type::hp ) {
            text_y += fold_and_print( curses_state->w_target, point( 1, text_y ),
                                      getmaxx( curses_state->w_target ) - 2,
                                      clr,
                                      _( "Cost: %s %s" ), casting->energy_cost_string( *you ), casting->energy_string() );
        } else {
            text_y += fold_and_print( curses_state->w_target, point( 1, text_y ),
                                      getmaxx( curses_state->w_target ) - 2,
                                      clr,
                                      _( "Cost: %s %s (Current: %s)" ), casting->energy_cost_string( *you ), casting->energy_string(),
                                      casting->energy_cur_string( *you ) );
        }
    }

    std::string fail_str;
    if( no_fail ) {
        // xgettext:no-c-format
        fail_str = colorize( _( "0.0 % Failure Chance" ), c_light_green );
    } else {
        fail_str = casting->colorized_fail_percent( *you );
    }
    print_colored_text( curses_state->w_target, point( 1, text_y++ ), clr, clr, fail_str );

    const optional_vpart_position &veh = get_map().veh_at( dst );

    const bool critter_cond = dst_critter ?
                              casting->valid_target_condition( *you, *dst_critter ) : true;
    const bool veh_cond = veh.has_value() ?
                          casting->valid_target_condition( *you, veh.value().vehicle() ) : true;

    if( !critter_cond && !veh_cond ) {
        nc_color red_color = c_red;
        print_colored_text( curses_state->w_target, point( 1, text_y++ ), red_color, red_color,
                            casting->failed_target_condition_message() );
    }

    if( casting->aoe( get_player_character() ) > 0 ) {
        nc_color color = c_light_gray;
        const std::string fx = casting->effect();
        const std::string aoes = casting->aoe_string( get_player_character() );
        if( fx == "attack" || fx == "area_pull" || fx == "area_push" || fx == "ter_transform" ||
            fx == "fertilize_plant" ) {

            if( casting->shape() == spell_shape::cone ) {
                text_y += fold_and_print( curses_state->w_target, point( 1, text_y ),
                                          getmaxx( curses_state->w_target ) - 2, color,
                                          _( "Cone Arc: %s degrees" ), aoes );
            } else if( casting->shape() == spell_shape::line ) {
                text_y += fold_and_print( curses_state->w_target, point( 1, text_y ),
                                          getmaxx( curses_state->w_target ) - 2, color,
                                          _( "Line width: %s" ), aoes );
            } else {
                text_y += fold_and_print( curses_state->w_target, point( 1, text_y ),
                                          getmaxx( curses_state->w_target ) - 2, color,
                                          _( "Effective Spell Radius: %s%s" ), aoes, casting->in_aoe( src, dst,
                                              get_player_character() ) ? colorize( _( " WARNING!  IN RANGE" ), c_red ) : "" );
            }
        }
    }

    mvwprintz( curses_state->w_target, point( 1, text_y++ ), c_light_red, _( "Damage: %s" ),
               casting->damage_string( get_player_character() ) );

    text_y += fold_and_print( curses_state->w_target, point( 1, text_y ),
                              getmaxx( curses_state->w_target ) - 2, clr,
                              casting->description() );
}

void target_ui::panel_target_info( int &text_y, bool fill_with_blank_if_no_target )
{
    const map &here = get_map();

    int max_lines = 6;
    if( dst_critter ) {
        if( you->sees( here, *dst_critter ) ) {
            int fix_for_print_info = max_lines - 2;
            creature_ui::print_info( *dst_critter, curses_state->w_target, text_y, fix_for_print_info, 1 );
            text_y += max_lines;
        } else {
            const std::vector<std::string> buf =
                build_hidden_critter_info_lines( *you, *dst_critter );
            for( size_t i = 0; i < static_cast<size_t>( max_lines ); i++, text_y++ ) {
                if( i >= buf.size() ) {
                    continue;
                }
                mvwprintw( curses_state->w_target, point( 1, text_y ), buf[i] );
            }
        }
    } else if( dst_veh ) {
        if( you->sees( here, dst_veh->pos_bub( here ) ) ) {
            mvwprintz( curses_state->w_target, point( 1, text_y ), c_light_gray, _( "Vehicle: " ) );
            mvwprintz( curses_state->w_target, point( 1 + utf8_width( _( "Vehicle: " ) ), text_y ),
                       c_white, "%s", dst_veh->name );
            text_y++;
        }
    } else if( fill_with_blank_if_no_target ) {
        text_y += max_lines;
    }
}

void target_ui::panel_turret_list( int &text_y )
{
    mvwprintw( curses_state->w_target, point( 1, text_y++ ), _( "Turrets in range: %d/%d" ),
               turrets_in_range.size(),
               vturrets->size() );

    for( const turret_with_lof &it : turrets_in_range ) {
        std::string str = string_format( "* %s", it.turret->name() );
        nc_color clr = c_white;
        print_colored_text( curses_state->w_target, point( 1, text_y++ ), clr, clr, str );
    }
}

} // namespace ccb::internal::combat_split
