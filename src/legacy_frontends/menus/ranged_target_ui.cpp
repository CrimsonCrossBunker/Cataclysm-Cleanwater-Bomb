#include "domains/combat/ranged.h"
#include "domains/combat/combat_internal.h"
#include "legacy_frontends/menus/ranged_target_ui.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/combat/dispersion.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/itype.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "domains/npc/npc.h"
#include "sim/prompts/combat_prompt_port.h"
#include "domains/systems/sounds.h"
#include "domains/map/trap.h"
#include "domains/systems/units_utility.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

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

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/systems/enums.h"
#include "game.h"
#include "domains/items/gun_mode.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/map_draw_ui.h"
#include "legacy_frontends/menus/creature_ui.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_type.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/map/point.h"
#include "domains/combat/ranged_actions.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_pathfinding_ops.h"

static const ammo_effect_str_id ammo_effect_MAGIC( "MAGIC" );
static constexpr int AIF_DURATION_LIMIT = 10;
static const trap_str_id tr_practice_target( "tr_practice_target" );
static const trap_str_id tr_target_spinner( "tr_target_spinner" );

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
               casting->get_level( you != nullptr ? you->world() : nullptr ) );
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

static double confidence_estimate( const Target_attributes &attributes,
                                   const dispersion_sources &dispersion )
{
    // This is a rough estimate of accuracy based on a linear distribution across min and max
    // dispersion.  It is highly inaccurate probability-wise, but this is intentional, the player
    // is not doing Gaussian integration in their head while aiming.  The result gives the player
    // correct relative measures of chance to hit, and corresponds with the actual distribution at
    // min, max, and mean.
    if( attributes.range == 0 ) {
        return 2 * attributes.size;
    }
    double max_lateral_offset = iso_tangent( attributes.range, units::from_arcmin( dispersion.max() ) );
    return 1 / ( max_lateral_offset / attributes.size );
}

std::string get_colored_bar( const double val, const int width, const std::string &label,
                             rating_vector::iterator begin, rating_vector::iterator end )
{
    return get_labeled_bar<rating_vector::iterator>( val, width, label, begin, end,
    []( rating_vector::iterator it, int seg_width ) -> std::string {
        std::string result = string_format( "<color_%s>", std::get<2>( *it ) );
        result.insert( result.end(), seg_width, std::get<1>( *it ) );
        result += "</color>";
        return result;} );
}

// struct used for returning values from predict_recoil()
// recoil is the either the sight dispersion or the aim mode's threshold
// moves it the amount of moves it'll take to reach that aim state
struct recoil_prediction {
    double recoil;
    int moves;
};

/*
* This method tries to estimate the amount of moves required to reach
* the aim mode's recoil threshold or the sight's dispersion value
*/
static recoil_prediction predict_recoil( const Character &you, const item &weapon,
        const Target_attributes &target, int sight_dispersion,
        const aim_type &aim_mode, double start_recoil )
{
    if( !aim_mode.has_threshold || aim_mode.threshold > start_recoil ) {
        return { start_recoil, 0 };
    }

    double predicted_recoil = start_recoil;
    int predicted_delay = 0;
    const aim_mods_cache &aim_cache = ccb::domains::character::gen_aim_mods_cache( you,  weapon );
    // next loop simulates aiming until either aim mode threshold or sight_dispersion is reached
    do {
        const double aim_amount = ccb::domains::character::aim_per_move( you,  weapon, predicted_recoil, target, aim_cache );
        if( aim_amount <= MIN_RECOIL_IMPROVEMENT ) {
            break;
        }
        predicted_delay++;
        predicted_recoil = std::max( predicted_recoil - aim_amount, 0.0 );
    } while( predicted_recoil > aim_mode.threshold && predicted_recoil > sight_dispersion );

    return { predicted_recoil, predicted_delay };
}

/*
* This method calculates the ranged to-hit chances, split by
* confidence ratings for UI display purposes.
* The returned vector contains all the
* a mapping of all weapon aiming modes to their chance predictions.
* Inside each prediction there is a vector of "confidences";
* they represent the great/hit/graze/miss chances.
*/
static std::vector < aim_type_prediction > calculate_ranged_chances(
    const target_ui &ui, const Character &you,
    target_ui::TargetMode mode, const input_context &ctxt, const item &weapon,
    const dispersion_sources &dispersion, const std::vector < confidence_rating > &confidence_ratings,
    const Target_attributes &target, const tripoint_bub_ms &pos, const item_location &load_loc )
{
    std::vector < aim_type > aim_types { get_default_aim_type() };
    std::vector < aim_type_prediction > aim_outputs;

    if( mode != target_ui::TargetMode::Throw && mode != target_ui::TargetMode::ThrowBlind ) {
        aim_types = ccb::domains::character::get_aim_types( you,  weapon );
    }

    const double start_recoil = mode == target_ui::TargetMode::Fire ?
                                ui.get_predicted_recoil() : 0.0;

    double target_mobility_multiplier = 1.0;
    if( mode == target_ui::TargetMode::Fire ) {
        const Creature *target_critter = get_creature_tracker().creature_at( pos, true );
        if( target_critter != nullptr && !ccb::domains::items::ammo_effects( weapon ).count( ammo_effect_MAGIC ) ) {
            target_mobility_multiplier = projectile_target_mobility_weight( *target_critter,
                get_map(), &you );
        }
    }

    // predict how long it'll take to reach from current recoil
    // to the ui's selected default aim mode threshold.
    const recoil_prediction aim_to_selected = predict_recoil( you, weapon, target,
        ui.get_sight_dispersion(), ui.get_selected_aim_type(), start_recoil );

    const double selected_steadiness = calc_steadiness( you, weapon, pos, aim_to_selected.recoil );

    const int throw_moves = ui.sling_moves > 0 ? ui.sling_moves : throw_cost( you, weapon );

    for( const aim_type &aim_type : aim_types ) {
        const std::vector < input_event > keys = ctxt.keys_bound_to( aim_type.action.empty() ? "FIRE" :
            aim_type.action, /*maximum_modifier_count=*/1 );

        aim_type_prediction prediction = {};
        prediction.name = aim_type.has_threshold ? aim_type.name : _( "Current" );
        prediction.is_default = aim_type.action.empty(); // default mode defaults to FIRE hotkey
        prediction.hotkey = ( keys.empty() ? input_event() : keys.front() ).short_description();

        if( mode == target_ui::TargetMode::Throw || mode == target_ui::TargetMode::ThrowBlind ) {
            prediction.moves = throw_moves;
        } else {
            prediction.moves = predict_recoil( you, weapon, target, ui.get_sight_dispersion(), aim_type,
                                               start_recoil ).moves + time_to_attack( you, *weapon.type )
                               + reload_and_shoot_time( you, load_loc ) + action_time( you, *weapon.type );
        }

        // if the default method is "behind" the selected; e.g. you are in immediate
        // firing mode with almost close no chances of hitting, but UI has selected
        // "precise" this will "catch up" the default method adding the required moves
        // and steadiness that it will gain if player presses fire, so pressing fire
        // hotkey in this case will actually use 'precise' aim mode.
        // in case where it already surpassed the UI selected mode this should be a
        // no-op.
        if( prediction.is_default ) {
            prediction.moves += aim_to_selected.moves;
            prediction.steadiness = selected_steadiness;
        } else {
            // predict how long it'll take to reach from current recoil
            // to the current aim mode's threshold.
            const recoil_prediction aim_to_type = ( aim_type == ui.get_selected_aim_type() ) ? aim_to_selected :
                                                  predict_recoil( you, weapon, target, ui.get_sight_dispersion(), aim_type,
                                                      start_recoil );
            prediction.steadiness = calc_steadiness( you, weapon, pos, aim_to_type.recoil );
        }

        // make a copy of the given dispersion, apply the aiming and calculate hit confidence
        dispersion_sources current_dispersion = dispersion;
        current_dispersion.add_multiplier( target_mobility_multiplier );
        current_dispersion.add_range( aim_type.has_threshold ? aim_type.threshold :
                                      aim_to_selected.recoil );

        // this loop fills in the "confidence" values; the chances of great/good/graze outcomes
        prediction.confidence = confidence_estimate( target, current_dispersion );
        for( const confidence_rating &rating : confidence_ratings ) {
            const int chance = std::min < int > ( 100, 100 * rating.aim_level * prediction.confidence )
                               - prediction.chance_to_hit;
            prediction.ratings.push_back( rating );
            prediction.chances.push_back( {rating.label, rating.color, chance} );
            prediction.chance_to_hit += chance;
        }

        // Adds the "miss" outcome
        prediction.chances.push_back( { _( "Miss" ), "light_gray", 100 - prediction.chance_to_hit } );

        aim_outputs.push_back( prediction );
    }
    return aim_outputs;
}

std::vector<aim_type_prediction> calculate_gun_aim_chances(
    const target_ui &ui, const Character &you, const input_context &ctxt,
    const item &weapon, const tripoint_bub_ms &pos, const item_location &load_loc )
{
    dispersion_sources dispersion = ccb::domains::character::get_weapon_dispersion( you,  weapon );
    dispersion.add_range( ccb::domains::character::recoil_vehicle( you ) );

    static const std::vector<confidence_rating> confidence_config = {{
            { accuracy_critical, '*', "green", translate_marker_context( "aim_confidence", "Great" ) },
            { accuracy_standard, '+', "light_gray", translate_marker_context( "aim_confidence", "Normal" ) },
            { accuracy_grazing, '|', "magenta", translate_marker_context( "aim_confidence", "Graze" ) }
        }
    };

    return calculate_ranged_chances( ui, you, target_ui::TargetMode::Fire, ctxt, weapon,
                                     dispersion, confidence_config,
                                     Target_attributes( you.world(), you.pos_bub(), pos ), pos, load_loc );
}

std::vector<aim_type_prediction> calculate_throw_aim_chances(
    const target_ui &ui, const Character &you, const input_context &ctxt,
    const item &weapon, const tripoint_bub_ms &target_pos, bool is_blind_throw )
{
    const map &here = get_map();

    Creature *target = get_creature_tracker().creature_at( target_pos, true );
    if( target != nullptr && !you.sees( here, *target ) ) {
        target = nullptr;
    }

    const dispersion_sources dispersion( ccb::domains::character::throwing_dispersion( you,  weapon, target, is_blind_throw ) );
    const double range = rl_dist( you.pos_bub(), target_pos );
    const double target_size = target != nullptr ? target->ranged_target_size() : 1.0f;

    static const std::vector<confidence_rating> confidence_config_critter = {{
            { accuracy_critical, '*', "green", translate_marker_context( "aim_confidence", "Great" ) },
            { accuracy_standard, '+', "light_gray", translate_marker_context( "aim_confidence", "Normal" ) },
            { accuracy_grazing, '|', "magenta", translate_marker_context( "aim_confidence", "Graze" ) }
        }
    };
    static const std::vector<confidence_rating> confidence_config_object = {{
            { accuracy_grazing, '*', "white", translate_marker_context( "aim_confidence", "Hit" ) }
        }
    };
    const auto &confidence_config = target != nullptr ?
                                    confidence_config_critter : confidence_config_object;

    const target_ui::TargetMode throwing_target_mode = is_blind_throw ?
        target_ui::TargetMode::ThrowBlind :
        target_ui::TargetMode::Throw;
    Target_attributes attributes( range, target_size,
                                  here.ambient_light_at( target_pos ),
                                  you.sees( here, target_pos ) );

    return calculate_ranged_chances( ui, you, throwing_target_mode, ctxt, weapon, dispersion,
                                     confidence_config, attributes, target_pos, item_location() );
}

std::vector<control_line_entry> build_target_ui_controls_lines( const target_ui &ui )
{
    const nc_color col_enabled = c_white;
    const nc_color col_disabled = c_light_gray;
    const nc_color col_move = ( ui.get_status() != target_ui::Status::OutOfAmmo ? col_enabled :
                                col_disabled );
    const nc_color col_fire = ( ui.get_status() == target_ui::Status::Good ? col_enabled :
                                col_disabled );

    const auto bound_key = [&ui]( const std::string & s ) {
        const std::vector<input_event> keys = ui.get_ctxt().keys_bound_to(
                s, /*maximum_modifier_count=*/1 );
        return keys.empty() ? input_event() : keys.front();
    };
    const auto colored = [col_enabled]( nc_color color, const std::string & s ) {
        if( color == col_enabled ) {
            return s;
        }
        return colorize( s, color );
    };

    std::vector<control_line_entry> lines;
    if( ui.is_shifting_view() ) {
        lines.push_back( { 8, colored( col_move, _( "Shift view with directional keys" ) ) } );
    } else {
        lines.push_back( { 8, colored( col_move, _( "Move cursor with directional keys" ) ) } );
    }
    if( is_mouse_enabled() ) {
        const std::string move = _( "Mouse: LMB: Target, Wheel: Cycle," );
        const std::string fire = _( "RMB: Fire" );
        lines.push_back( { 7, colored( col_move, move ) + " " + colored( col_fire, fire ) } );
    }
    {
        const std::string cycle = string_format( _( "[%s] Cycle targets;" ),
            ui.get_ctxt().get_desc( "NEXT_TARGET", 1 ) );
        const std::string fire = string_format( _( "[%s] %s." ), bound_key( "FIRE" ).short_description(),
                                                ui.mode == target_ui::TargetMode::Throw ||
                                                ui.mode == target_ui::TargetMode::ThrowBlind
                                                ? ( ui.sling_moves > 0
                                                    ? to_translation( "[Hotkey] to launch", "to launch" ).translated()
                                                    : to_translation( "[Hotkey] to throw", "to throw" ).translated() )
                                                : ui.mode == target_ui::TargetMode::Reach
                                                ? to_translation( "[Hotkey] to attack", "to attack" ).translated()
                                                : ui.mode == target_ui::TargetMode::Spell
                                                ? to_translation( "[Hotkey] to cast the spell", "to cast" ).translated()
                                                : to_translation( "[Hotkey] to fire", "to fire" ).translated() );
        lines.push_back( { 0, colored( col_move, cycle ) + " " + colored( col_fire, fire ) } );
    }
    {
        const std::string text = string_format( _( "[%s] target self; [%s] toggle snap-to-target" ),
                                                bound_key( "CENTER" ).short_description(),
                                                bound_key( "TOGGLE_SNAP_TO_TARGET" ).short_description() );
        lines.push_back( { 3, colored( col_enabled, text ) } );
    }
    if( ui.mode == target_ui::TargetMode::Fire ) {
        std::string aim_and_fire;
        for( const aim_type &e : ui.get_aim_types() ) {
            if( e.has_threshold ) {
                aim_and_fire += string_format( "[%s] ", bound_key( e.action ).short_description() );
            }
        }
        aim_and_fire += _( "to aim and fire." );

        const std::string aim = string_format( _( "[%s] to steady your aim.  (10 moves)" ),
                                               bound_key( "AIM" ).short_description() );
        const std::string dropaim = string_format( _( "[%s] to stop aiming." ),
            bound_key( "STOPAIM" ).short_description() );
        lines.push_back( { 2, colored( col_fire, aim ) } );
        lines.push_back( { 2, colored( col_fire, dropaim ) } );
        lines.push_back( { 4, colored( col_fire, aim_and_fire ) } );
    }
    if( ui.mode == target_ui::TargetMode::Fire || ui.mode == target_ui::TargetMode::TurretManual ||
        ( ui.mode == target_ui::TargetMode::Reach &&
          ( ui.relevant && ui.relevant->is_gun() ) &&
          ccb::domains::character::get_aim_types( *(ui.you),  *ui.relevant ).size() > 1 ) ) {
        lines.push_back( { 5, colored( col_enabled, string_format( _( "[%s] to switch firing modes." ),
                bound_key( "SWITCH_MODE" ).short_description() ) ) } );
        if( ( ui.mode == target_ui::TargetMode::Fire ||
              ui.mode == target_ui::TargetMode::TurretManual ) &&
            ( !ui.relevant->ammo_remaining() || !ui.relevant->has_flag( flag_RELOAD_AND_SHOOT ) ) ) {
            lines.push_back( { 6, colored( col_enabled, string_format( _( "[%s] to reload/switch ammo." ),
                    bound_key( "SWITCH_AMMO" ).short_description() ) ) } );
        } else {
            if( !ui.is_unload_RAS_weapon() ) {
                const std::string unload = string_format( _( "[%s] to unload the %s after quitting." ),
                    bound_key( "TOGGLE_UNLOAD_RAS_WEAPON" ).short_description(),
                    ui.relevant->tname() );
                lines.push_back( { 3, colored( col_enabled, unload ) } );
            } else {
                const std::string unload = string_format( _( "[%s] to keep the %s loaded after quitting." ),
                    bound_key( "TOGGLE_UNLOAD_RAS_WEAPON" ).short_description(),
                    ui.relevant->tname() );
                lines.push_back( { 3, colored( col_enabled, unload ) } );
            }
        }
    }
    if( ui.mode == target_ui::TargetMode::Turrets ) {
        const std::string label = ui.is_draw_turret_lines()
                                  ? _( "[%s] Hide lines of fire" )
                                  : _( "[%s] Show lines of fire" );
        lines.push_back( { 1, colored( col_enabled, string_format( label,
                bound_key( "TOGGLE_TURRET_LINES" ).short_description() ) ) } );
    }
    return lines;
}

std::vector<gun_info_line> build_target_ui_gun_info_lines( const target_ui &ui )
{
    std::vector<gun_info_line> out;
    gun_mode m = ccb::domains::items::gun_current_mode( *(ui.relevant) );
    const std::string mode_name = m.tname();
    std::string gunmod_name;
    if( m.target != ui.relevant ) {
        gunmod_name = m->tname() + " ";
    }
    const nc_color clr = c_light_gray;
    out.push_back( { clr, string_format( _( "Firing mode: <color_cyan>%s</color>" ),
                                         m.firing_label( gunmod_name + mode_name ) ) } );

    if( ui.mode == target_ui::TargetMode::TurretManual && ui.turret &&
        ccb::domains::items::uses_firing_requirements( *(ui.relevant) ) ) {
        if( ui.get_status() == target_ui::Status::OutOfAmmo ) {
            out.push_back( { c_red, _( "OUT OF AMMO" ) } );
        }
        const std::vector<multimag_display_pocket> dps = ui.turret->multimag_display_state();
        for( const multimag_display_pocket &dp : dps ) {
            const itype *ad = dp.ammo_itype.is_null() ? nullptr : item::find_type( dp.ammo_itype );
            const std::string ammo_name = ad ? ad->nname( std::max( dp.effective_qty, 1 ) ) :
                                          dp.pocket_id;
            const nc_color ammo_clr = ad ? ad->color : c_light_gray;
            const bool short_of_one_use = dp.effective_qty < dp.per_use_qty;
            const nc_color row_clr = short_of_one_use ? c_red : clr;
            std::string ammo_str;
            if( dp.vehicle_bound ) {
                ammo_str = string_format( _( "%s: %s (vehicle %d, need %d)" ),
                                          dp.pocket_id, colorize( ammo_name, ammo_clr ),
                                          dp.effective_qty, dp.per_use_qty );
            } else {
                ammo_str = string_format( _( "%s: %s (%d, need %d)" ),
                                          dp.pocket_id, colorize( ammo_name, ammo_clr ),
                                          dp.effective_qty, dp.per_use_qty );
            }
            out.push_back( { row_clr, ammo_str } );
        }
    } else if( ui.get_status() == target_ui::Status::OutOfAmmo ) {
        out.push_back( { c_red, _( "OUT OF AMMO" ) } );
    } else if( ui.ammo ) {
        const bool is_favorite = ccb::domains::items::is_ammo_container( *(ui.relevant) ) && ccb::domains::items::first_ammo( *(ui.relevant) ).is_favorite;
        const int rounds_left = m->ammo_remaining();
        const std::string ammo_str = string_format(
                                         rounds_left ? _( "Ammo: %s%s (%d/%d)" ) : _( "Ammo: %s%s" ),
                                         colorize( ui.ammo->nname( std::max( rounds_left, 1 ) ), ui.ammo->color ),
                                         colorize( is_favorite ? " *" : "", ui.ammo->color ), rounds_left,
                                         ccb::domains::items::ammo_capacity( *(m), ui.ammo->ammo->type, false,
                                                 ui.you != nullptr ? ui.you->world() : nullptr ) );
        out.push_back( { clr, ammo_str } );
    }
    return out;
}

std::string build_target_ui_recoil_line( const target_ui &ui )
{
    const int val = ccb::domains::character::recoil_total( *(ui.you) );
    const int min_recoil = ccb::domains::items::sight_dispersion( *(ui.relevant),  *ui.you ).second;
    const int recoil_range = MAX_RECOIL - min_recoil;
    std::string str;
    if( val >= min_recoil + ( recoil_range * 2 / 3 ) ) {
        str = pgettext( "amount of backward momentum", "<color_red>High</color>" );
    } else if( val >= min_recoil + ( recoil_range / 2 ) ) {
        str = pgettext( "amount of backward momentum", "<color_yellow>Medium</color>" );
    } else if( val >= min_recoil + ( recoil_range / 4 ) ) {
        str = pgettext( "amount of backward momentum", "<color_light_green>Low</color>" );
    } else {
        str = pgettext( "amount of backward momentum", "<color_cyan>None</color>" );
    }
    return string_format( _( "Recoil: %s" ), str );
}

std::vector<std::string> build_target_ui_cursor_labels( const target_ui &ui )
{
    std::string label_range;
    if( ui.get_src() == ui.get_dst() ) {
        label_range = string_format( _( "Range: %d" ), ui.range );
    } else {
        label_range = string_format( _( "Range: %d/%d" ), ui.get_dist( ui.get_dst() ), ui.range );
    }
    if( ui.get_status() == target_ui::Status::OutOfRange &&
        ui.mode != target_ui::TargetMode::Turrets ) {
        label_range = colorize( label_range, c_red );
    }

    std::vector<std::string> labels;
    labels.push_back( label_range );
    if( fov_3d_z_range > 0 ) {
        labels.push_back( string_format( _( "Elevation: %d" ), ui.get_dst().z() - ui.get_src().z() ) );
    }
    labels.push_back( string_format( _( "Targets: %d" ), ui.get_targets().size() ) );
    return labels;
}

std::vector<std::string> build_hidden_critter_info_lines( Character &you, Creature &dst_critter )
{
    std::vector<std::string> buf;
    static std::string raw_description;
    static std::string critter_name;
    const_dialogue d( get_const_talker_for( you ), get_const_talker_for( dst_critter ) );
    const enchant_cache::special_vision sees_with_special = you.enchantment_cache->get_vision( d );
    if( !sees_with_special.is_empty() ) {
        if( critter_name != dst_critter.get_name() ) {
            const enchant_cache::special_vision_descriptions special_vis_desc =
                you.enchantment_cache->get_vision_description_struct( sees_with_special, d );
            raw_description = special_vis_desc.description.translated();
            parse_tags( raw_description, you, dst_critter );
            critter_name = dst_critter.get_name();
        }
        buf.emplace_back( raw_description );
    }
    return buf;
}


target_handler::trajectory target_ui::run()
{
    if( mode == TargetMode::Spell && !no_mana && !casting->can_cast( *you ) ) {
        you->add_msg_if_player( m_bad, _( "You don't have enough %s to cast this spell" ),
                                casting->energy_string() );
    } else if( mode == TargetMode::Fire ) {
        update_ammo_range_from_gun_mode();
        sight_dispersion = ccb::domains::character::most_accurate_aiming_method_limit( *(you),  *relevant );
    }

    map &here = get_map();
    // Load settings
    unload_RAS_weapon = get_option < bool > ( "UNLOAD_RAS_WEAPON" );
    snap_to_target = get_option < bool > ( "SNAP_TO_TARGET" );
    if( mode == TargetMode::Turrets ) {
        // Due to how cluttered the display would become, disable it by default
        // unless aiming a single turret.
        draw_turret_lines = vturrets->size() == 1;
    }

    avatar &player_character = get_avatar();
    on_out_of_scope cleanup( [&here, &player_character]() {
        here.invalidate_map_cache( player_character.posz() + player_character.mind().view_offset.z() );
    } );

    shared_ptr_fast < game::draw_callback_t > target_ui_cb = make_shared_fast <
        game::draw_callback_t > (
    [&]() {
        draw_terrain_overlay();
    } );
    g->add_draw_callback( target_ui_cb );

    std::shared_ptr<void> ui_session = create_ui_session();

    // Handle multi-turn aiming
    std::string action;
    bool attack_was_confirmed = false;
    bool reentered = false;
    bool resume_critter = false;
    if( mode == TargetMode::Fire && !activity->action.empty() ) {
        // We were in this UI during previous turn...
        reentered = true;
        std::string act_data = activity->action;
        if( act_data == "AIM" ) {
            // ...and ran out of moves while aiming.
        } else {
            // ...and selected 'aim and shoot', but ran out of moves.
            // So, skip retrieving input and go straight to the action.
            action = act_data;
            attack_was_confirmed = true;
        }
        // Load state to keep the ui consistent across turns
        unload_RAS_weapon = activity->should_unload_RAS;
        snap_to_target = activity->snap_to_target;
        shifting_view = activity->shifting_view;
        resume_critter = activity->aiming_at_critter;
    }

    // Initialize cursor position
    src = ccb::domains::maps::observer_position( here,  *you );
    if( src != you->pos_bub( here ) ) {
        set_view_offset( src - you->pos_bub( here ) );
    }
    if( mode == TargetMode::Fire ) {
        last_aim_pos = you->mind().last_target_pos ? here.get_bub( *you->mind().last_target_pos ) : src;
    }
    update_target_list();

    if( abort_if_no_targets && targets.empty() ) {
        // this branch is taken when already shot once and re-entered
        // aiming, if no targets are available we want to abort so
        // players don't arrive at aiming ui with nothing to shoot at.
        if( activity ) {
            activity->aborted = true;
        }
        traj.clear();
        return traj;
    }
    tripoint_bub_ms initial_dst = src;
    if( reentered ) {
        if( !try_reacquire_target( resume_critter, initial_dst ) ) {
            // Target lost
            action.clear();
            attack_was_confirmed = false;
        }
    } else {
        initial_dst = choose_initial_target();
    }
    set_cursor_pos( initial_dst );
    if( dst != initial_dst ) {
        // Our target moved out of range
        action.clear();
        attack_was_confirmed = false;
    }
    if( mode == TargetMode::Fire ) {
        if( activity->aif_duration > AIF_DURATION_LIMIT ) {
            // Break long (potentially infinite) aim-and-fire loop.
            // May happen if e.g. avatar tries to get 'precise' shot while being
            // attacked by multiple zombies, which triggers dodges and corresponding aim loss.
            action.clear();
            attack_was_confirmed = false;
        }
        if( !action.empty() && !prompt_friendlies_in_lof() ) {
            // A friendly creature moved into line of fire during aim-and-shoot,
            // and player decided to stop aiming
            action.clear();
            attack_was_confirmed = false;
        }
        activity->acceptable_losses.clear();
        if( action.empty() ) {
            activity->aif_duration = 0;
        } else {
            activity->aif_duration += 1;
        }
    }

    // Event loop!
    ExitCode loop_exit_code;
    std::string timed_out_action;
    bool skip_redraw = false;
    int requested_burst = mode == TargetMode::Fire && !action.empty() ? activity->burst_rounds : 0;
    for( ;; action.clear() ) {
        if( !skip_redraw ) {
            g->invalidate_main_ui_adaptor();
            ccb::sim::prompts::redraw_combat_ui();
        }
        skip_redraw = false;

        // Wait for user input (or use value retrieved from activity)
        if( action.empty() ) {
            requested_burst = 0;
            int timeout = get_option < int > ( "EDGE_SCROLL" );
            action = ctxt.handle_input( timeout );
        }

        const bool attempted_shot = action == "FIRE" || action == "AIMED_SHOT" ||
                                    action == "CAREFUL_SHOT" || action == "PRECISE_SHOT";
        if( mode == TargetMode::Fire && status == Status::OutOfAmmo && attempted_shot ) {
            const gun_mode gun = ccb::domains::items::gun_current_mode( *(relevant) );
            if( !ccb::domains::items::ammo_sufficient( *(gun),  you ) &&
                !gun->has_flag( flag_RELOAD_AND_SHOOT ) &&
                !gun->ammo_remaining() ) {
                sfx::play_variant_sound( "fire_gun", "empty",
                                         sfx::get_heard_volume( you->pos_bub() ) );
            }
            continue;
        }

        // If an aiming mode is selected, use "*_SHOT" instead of "FIRE"
        if( mode == TargetMode::Fire && action == "FIRE" && aim_mode->has_threshold ) {
            action = aim_mode->action;
        }

        if( mode == TargetMode::Fire && !sweeping && status == Status::Good && attempted_shot ) {
            if( !ccb::domains::items::gun_current_mode( *(relevant) ).full_auto() ) {
                requested_burst = 0;
            } else if( !valid_firearm_burst_rounds( requested_burst ) ) {
                requested_burst = select_burst_rounds();
                if( requested_burst == 0 ) {
                    attack_was_confirmed = false;
                    continue;
                }
            }
        }

        // Handle received input
        if( handle_cursor_movement( action, skip_redraw ) ) {
            continue;
        } else if( action == "TOGGLE_UNLOAD_RAS_WEAPON" ) {
            unload_RAS_weapon = !unload_RAS_weapon;
            activity->should_unload_RAS = unload_RAS_weapon;
        } else if( action == "TOGGLE_SNAP_TO_TARGET" ) {
            toggle_snap_to_target();
        } else if( action == "TOGGLE_TURRET_LINES" ) {
            draw_turret_lines = !draw_turret_lines;
        } else if( action == "TOGGLE_MOVE_CURSOR_VIEW" ) {
            if( snap_to_target ) {
                toggle_snap_to_target();
            }
            shifting_view = !shifting_view;
        } else if( action == "zoom_in" ) {
            g->zoom_in();
            g->mark_main_ui_adaptor_resize();
        } else if( action == "zoom_out" ) {
            g->zoom_out();
            g->mark_main_ui_adaptor_resize();
        } else if( action == "QUIT" ) {
            loop_exit_code = ExitCode::Abort;
            break;
        } else if( action == "SWITCH_MODE" ) {
            if( action_switch_mode() ) {
                loop_exit_code = ExitCode::Abort;
                break;
            }
        } else if( action == "SWITCH_AMMO" ) {
            if( !action_switch_ammo() ) {
                loop_exit_code = ExitCode::Reload;
                break;
            }
        } else if( action == "FIRE" ) {
            if( status != Status::Good ) {
                continue;
            }
            bool can_skip_confirm = mode == TargetMode::Spell && ( casting->damage( player_character ) <= 0 ||
                casting->effect() == "pickup" || casting->effect() == "summon" );
            if( !can_skip_confirm && !confirm_non_enemy_target() ) {
                continue;
            }
            if( sweeping && mode == TargetMode::Fire ) {
                apply_aim_turning_penalty();
            }
            set_last_target();
            if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
                cata_mp::client_request_firearm( dst, "FIRE", activity->reload_loc, requested_burst );
                timed_out_action = "AIM";
                loop_exit_code = ExitCode::Timeout;
                break;
            }
            loop_exit_code = ExitCode::Fire;
            break;
        } else if( action == "AIM" ) {
            if( status != Status::Good ) {
                continue;
            }

            // No confirm_non_enemy_target here because we have not initiated the firing.
            // Aiming can be stopped / aborted at any time.

            if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
                set_last_target();
                cata_mp::client_request_firearm( dst, "AIM", activity->reload_loc );
                timed_out_action = "AIM";
                loop_exit_code = ExitCode::Timeout;
                break;
            }
            if( !action_aim() ) {
                timed_out_action = "AIM";
                loop_exit_code = ExitCode::Timeout;
                break;
            }

            if( relevant->has_flag( flag_RELOAD_AND_SHOOT ) ) {
                if( !relevant->ammo_remaining( ) && activity->reload_loc ) {
                    ready_ranged_ammo( *you, *relevant, activity->reload_loc );
                    activity->reload_loc = item_location();
                }
            }
        } else if( action == "STOPAIM" ) {
            if( status != Status::Good ) {
                continue;
            }

            if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
                cata_mp::client_request_firearm( dst, "DROP_AIM", activity->reload_loc );
                timed_out_action = "AIM";
                loop_exit_code = ExitCode::Timeout;
                break;
            }
            action_drop_aim();
        } else if( action == "AIMED_SHOT" || action == "CAREFUL_SHOT" || action == "PRECISE_SHOT" ) {
            if( status != Status::Good ) {
                continue;
            }

            // This action basically means "Fire" as well; the actual firing may be delayed
            // through aiming, but there is usually no means to abort it. Therefore we query now
            if( !attack_was_confirmed && !confirm_non_enemy_target() ) {
                continue;
            }

            if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
                set_last_target();
                cata_mp::client_request_firearm( dst, action, activity->reload_loc, requested_burst );
                timed_out_action = action;
                loop_exit_code = ExitCode::Timeout;
                break;
            }
            if( action_aim_and_shoot( action ) ) {
                loop_exit_code = ExitCode::Fire;
            } else {
                timed_out_action = action;
                loop_exit_code = ExitCode::Timeout;
            }
            break;
        }
    } // for(;;)

    switch( loop_exit_code ) {
        case ExitCode::Abort: {
            traj.clear();
            if( mode == TargetMode::Fire || ( mode == TargetMode::Reach && activity ) ) {
                activity->aborted = true;
                activity->should_unload_RAS = unload_RAS_weapon;
            }
            break;
        }
        case ExitCode::Fire: {
            if( sweeping && !select_sweep() ) {
                traj.clear();
                if( activity ) {
                    activity->aborted = true;
                }
                break;
            }
            if( mode == TargetMode::Fire ) {
                activity->burst_rounds = requested_burst;
                if( selected_sweep ) {
                    activity->sweep_end = here.get_abs( selected_sweep->end );
                    activity->sweep_speed = selected_sweep->speed;
                }
            }
            if( mode != TargetMode::SelectOnly && !defer_target_effects ) {
                bool harmful = !( mode == TargetMode::Spell && casting->damage( player_character ) <= 0 );
                on_target_accepted( harmful );
            }
            break;
        }
        case ExitCode::Timeout: {
            // We've ran out of moves, save UI state
            activity->acceptable_losses = list_friendlies_in_lof();
            traj.clear();
            activity->action = timed_out_action;
            activity->burst_rounds = requested_burst;
            activity->should_unload_RAS = unload_RAS_weapon;
            activity->snap_to_target = snap_to_target;
            activity->shifting_view = shifting_view;
            activity->aiming_at_critter = !!dst_critter;
            break;
        }
        case ExitCode::Reload: {
            traj.clear();
            activity->aborted = true;
            activity->reload_requested = true;
            break;
        }
    }

    return traj;
}

void target_ui::init_window_and_input()
{
    init_window_layout();

    ctxt = input_context( "TARGET" );
#if defined(__ANDROID__)
    ctxt.set_hud_scene( "gameplay.target", _( "Aiming" ) );
#endif
    ctxt.set_iso( true );
    ctxt.register_directions();
    ctxt.register_action( "COORDINATE" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "FIRE" );
    ctxt.register_action( "NEXT_TARGET" );
    ctxt.register_action( "PREV_TARGET" );
    ctxt.register_action( "CENTER" );
    if( mode == TargetMode::Fire && relevant->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        ctxt.register_action( "TOGGLE_UNLOAD_RAS_WEAPON" );
    }
    ctxt.register_action( "TOGGLE_SNAP_TO_TARGET" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "zoom_out" );
    ctxt.register_action( "zoom_in" );
    ctxt.register_action( "TOGGLE_MOVE_CURSOR_VIEW" );
    if( !sweeping && ccb::domains::maps::observer_z_range( get_map(),  *you ) > 0 ) {
        ctxt.register_action( "LEVEL_UP" );
        ctxt.register_action( "LEVEL_DOWN" );
    }
    if( mode == TargetMode::Fire || mode == TargetMode::TurretManual || ( mode == TargetMode::Reach &&
            ( relevant && relevant->is_gun() ) && ccb::domains::character::get_aim_types( *(you),  *relevant ).size() > 1 ) ) {
        if( !sweeping ) {
            ctxt.register_action( "SWITCH_MODE" );
        }
        if( mode == TargetMode::Fire || mode == TargetMode::TurretManual ) {
            ctxt.register_action( "SWITCH_AMMO" );
        }
    }
    if( mode == TargetMode::Fire ) {
        ctxt.register_action( "AIM" );
        ctxt.register_action( "STOPAIM" );

        aim_types = ccb::domains::character::get_aim_types( *(you),  *relevant );
        for( aim_type &type : aim_types ) {
            if( type.has_threshold ) {
                ctxt.register_action( type.action );
            }
        }
        aim_mode = aim_types.begin();
        for( auto it = aim_types.begin(); it != aim_types.end(); ++it ) {
            if( you->get_preferred_aiming_mode() == it->action ) {
                aim_mode = it; // default to persisted mode if possible
            }
        }
    }
    if( mode == TargetMode::Turrets ) {
        ctxt.register_action( "TOGGLE_TURRET_LINES" );
    }
}

aim_type target_ui::get_selected_aim_type() const
{
    return this->aim_mode != this->aim_types.end() ? *( this->aim_mode ) : get_default_aim_type();
}

int target_ui::get_sight_dispersion() const
{
    return sight_dispersion;
}

double target_ui::get_predicted_recoil() const
{
    return predicted_recoil;
}

std::string target_ui::uitext_title() const
{
    if( sweeping ) {
        return sweep_start ? selecting_sweep_speed ? _( "Sweep speed" ) : _( "Sweep endpoint" ) :
               _( "Aim at the sweep start" );
    }
    if( burst_rounds > 0 ) {
        return string_format( _( "Burst length: %s" ), relevant->tname() );
    }
    switch( mode ) {
        case TargetMode::Fire:
        case TargetMode::TurretManual:
            return string_format( _( "Firing %s" ), relevant->tname() );
        case TargetMode::Throw:
            return string_format( sling_moves > 0 ? _( "Launching %s" ) : _( "Throwing %s" ),
                                  relevant->tname() );
        case TargetMode::ThrowBlind:
            return string_format( _( "Blind throwing %s" ), relevant->tname() );
        default:
            return _( "Set target" );
    }
}

std::string target_ui::uitext_fire() const
{
    if( sling_moves > 0 ) {
        return to_translation( "[Hotkey] to launch", "to launch" ).translated();
    }
    if( mode == TargetMode::Throw || mode == TargetMode::ThrowBlind ) {
        return to_translation( "[Hotkey] to throw", "to throw" ).translated();
    } else if( mode == TargetMode::Reach ) {
        return to_translation( "[Hotkey] to attack", "to attack" ).translated();
    } else if( mode == TargetMode::Spell ) {
        return to_translation( "[Hotkey] to cast the spell", "to cast" ).translated();
    } else {
        return to_translation( "[Hotkey] to fire", "to fire" ).translated();
    }
}


void target_ui::recalc_aim_turning_penalty()
{
    you->mark_aim_cache_dirty();
    predicted_recoil = status == Status::Good ?
                       aim_turning_recoil( *you, src, last_aim_pos, dst ) : MAX_RECOIL;
}

void target_ui::apply_aim_turning_penalty() const
{
    you->body_state().recoil = predicted_recoil;
}

void target_ui::update_ammo_range_from_gun_mode()
{
    if( mode == TargetMode::TurretManual ) {
        itype_id ammo_current = turret->ammo_current();
        if( ammo_current.is_null() ) {
            ammo = nullptr;
            range = 0;
        } else {
            ammo = item::find_type( ammo_current );
            range = turret->range();
        }
    } else {
        if( ccb::domains::items::gun_current_mode( *(relevant) ).melee() ) {
            range = ccb::domains::items::current_reach_range( *(relevant),  *you ).first;
        } else {
            ammo = activity->reload_loc ? activity->reload_loc.get_item()->type :
                   ccb::domains::items::ammo_data( *(ccb::domains::items::gun_current_mode( *(relevant) ).target) );
            if( activity->reload_loc ) {
                item temp_weapon = *relevant;
                temp_weapon.ammo_set( ammo->get_id() );
                range = ccb::domains::items::gun_range( *(ccb::domains::items::gun_current_mode( temp_weapon ).target),  you );
            } else {
                range = ccb::domains::items::gun_range( *(ccb::domains::items::gun_current_mode( *(relevant) ).target),  you );
            }
        }
    }
}

bool target_ui::action_switch_mode()
{
    const std::pair < int, int > aim_modes_range = std::make_pair( 0, 100 );
    const std::pair < int, int > firing_modes_range = std::make_pair( 100, 200 );
    const std::map < gun_mode_id, gun_mode > gun_modes = ccb::domains::items::gun_all_modes( *(relevant) );

    std::vector<ccb::sim::prompts::PromptMenuOption> menu_options;
    menu_options.reserve( aim_types.size() + gun_modes.size() + 2 );
    if( !aim_types.empty() ) {
        menu_options.emplace_back( -1, "", "  " + std::string( _( "Default aiming mode" ) ), false, 0 );
        menu_options.back().is_header = true;
        for( auto it = aim_types.begin(); it != aim_types.end(); ++it ) {
            const bool is_active_aim_mode = aim_mode == it;
            const std::string text = ( it->name.empty() ? _( "Immediate" ) : it->name ) +
                                     ( is_active_aim_mode ? _( " (active)" ) : "" );
            const int ret_id = aim_modes_range.first + static_cast<int>( std::distance( aim_types.begin(),
                               it ) );
            menu_options.emplace_back( ret_id, it->action, text, true, -1 );
            menu_options.back().highlight_green = is_active_aim_mode;
        }
    }
    if( !gun_modes.empty() ) {
        menu_options.emplace_back( -1, "", "  " + std::string( _( "Firing mode" ) ), false, 0 );
        menu_options.back().is_header = true;
        for( auto it = gun_modes.begin(); it != gun_modes.end(); ++it ) {
            const bool active_gun_mode = ccb::domains::items::gun_get_mode_id( *(relevant) ) == it->first;
            const gun_mode &firing_mode = it->second;
            std::string text = firing_mode.target == relevant ? firing_mode.tname() : firing_mode->tname();
            if( firing_mode.rpm > 0 || firing_mode.target != relevant ) {
                text = firing_mode.firing_label( text );
            }
            text += ( active_gun_mode ? _( " (active)" ) : "" );
            const int ret_id = firing_modes_range.first + static_cast<int>( std::distance(
                                   gun_modes.begin(), it ) );
            menu_options.emplace_back( ret_id, it->first.str(), text, true, -1 );
            menu_options.back().highlight_green = active_gun_mode;
        }
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = _( "Select preferences" );
    cfg.allow_cancel = true;
    const int selected_ret = ccb::sim::prompts::choose_combat_menu(
                                 "ranged::switch_mode", cfg, menu_options );

    bool refresh = false;
    if( selected_ret >= firing_modes_range.first && selected_ret < firing_modes_range.second ) {
        // gun mode select
        const std::map < gun_mode_id, gun_mode > all_gun_modes = ccb::domains::items::gun_all_modes( *(relevant) );
        int skip = selected_ret - firing_modes_range.first;
        for( const std::pair < const gun_mode_id, gun_mode > &it : all_gun_modes ) {
            if( skip-- == 0 ) {
                if( ccb::domains::items::gun_current_mode( *(relevant) ).melee() ) {
                    refresh = true;
                }
                ccb::domains::items::gun_set_mode( *(relevant),  it.first );
                break;
            }
        }
    } else if( selected_ret >= aim_modes_range.first && selected_ret < aim_modes_range.second ) {
        // aiming mode select
        aim_mode = aim_types.begin();
        std::advance( aim_mode, selected_ret - aim_modes_range.first );
        you->set_preferred_aiming_mode( aim_mode->action );
    } // else - just refresh

    if( mode == TargetMode::TurretManual ) {
        itype_id ammo_current = turret->ammo_current();
        if( ammo_current.is_null() ) {
            ammo = nullptr;
            range = 0;
        } else {
            ammo = item::find_type( ammo_current );
            range = turret->range();
        }
    } else {
        if( ccb::domains::items::gun_current_mode( *(relevant) ).melee() ) {
            refresh = true;
            range = ccb::domains::items::current_reach_range( *(relevant),  *you ).first;
        } else {
            ammo = activity->reload_loc ? activity->reload_loc.get_item()->type :
                   ccb::domains::items::ammo_data( *(ccb::domains::items::gun_current_mode( *(relevant) ).target) );
            if( activity->reload_loc ) {
                item temp_weapon = *relevant;
                temp_weapon.ammo_set( ammo->get_id() );
                range = ccb::domains::items::gun_range( *(ccb::domains::items::gun_current_mode( temp_weapon ).target),  you );
            } else {
                range = ccb::domains::items::gun_range( *(ccb::domains::items::gun_current_mode( *(relevant) ).target),  you );
            }
        }
    }

    on_range_ammo_changed();
    return refresh;
}

bool target_ui::action_switch_ammo()
{
    if( mode == TargetMode::TurretManual ) {
        // For turrets that use vehicle tanks & can fire multiple liquids
        if( turret->ammo_options().size() > 1 ) {
            const auto opts = turret->ammo_options();
            auto iter = opts.find( turret->ammo_current() );
            turret->ammo_select( ++iter != opts.end() ? *iter : *opts.begin() );
            ammo = item::find_type( turret->ammo_current() );
            range = turret->range();
        }
    } else if( mode == TargetMode::Fire && relevant->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        item_location gun = you->get_wielded_item();
        item::reload_option opt = ccb::legacy_frontends::menus::run_with_interactive_choices(
        you->world() != nullptr ? *you->world() : g->runtime(), [&]() {
            return you->select_ammo( gun );
        } );
        if( opt ) {
            activity->reload_loc = opt.ammo;
            update_ammo_range_from_gun_mode();
        }
    } else {
        // Leave aiming UI and open reloading UI since
        // reloading annihilates our aim anyway
        return false;
    }
    on_range_ammo_changed();
    return true;
}

bool target_ui::action_aim()
{
    apply_aim_turning_penalty();
    const double hold_recoil = you->body_state().recoil;
    aim_gun_for_moves( *you, *relevant, dst, 10 );
    add_msg_debug( debugmode::debug_filter::DF_RANGED,
                   "you reduced recoil from %f to %f in 10 moves",
                   hold_recoil, you->body_state().recoil );
    set_last_target();
    last_aim_pos = dst;
    // We've changed pc.recoil, update penalty
    recalc_aim_turning_penalty();

    return you->get_moves() > 0;
}

bool target_ui::action_drop_aim()
{
    you->body_state().recoil = MAX_RECOIL;

    // We've changed pc.recoil, update penalty
    recalc_aim_turning_penalty();

    return true;
}


bool target_ui::action_aim_and_shoot( const std::string &action )
{
    apply_aim_turning_penalty();
    set_last_target();
    last_aim_pos = dst;
    return aim_gun_until_threshold( *you, *relevant, dst, action );
}

bool target_ui::select_sweep()
{
    sweep_start = dst;
    const auto initial_trajectory = traj;
    const tripoint_bub_ms start = dst;
    on_out_of_scope restore( [&]() {
        sweep_start.reset();
        selecting_sweep_speed = false;
        set_cursor_pos( start );
        traj = initial_trajectory;
    } );

    while( true ) {
        g->invalidate_main_ui_adaptor();
        ccb::sim::prompts::redraw_combat_ui();
        const std::string action = ctxt.handle_input();
        bool skip_redraw = false;
        if( action == "QUIT" ) {
            return false;
        }
        if( handle_cursor_movement( action, skip_redraw ) ) {
            continue;
        }
        if( action == "FIRE" && status == Status::Good &&
            firearm_sweep{ start, dst, 2 }.duration( src ) > 0.0 ) {
            break;
        }
    }

    const tripoint_bub_ms end = dst;
    selecting_sweep_speed = true;
    burst_ctxt = input_context( "TARGET" );
    burst_ctxt.register_action( "QUIT" );
    burst_ctxt.register_action( "HELP_KEYBINDINGS" );
    for( const auto &preset : burst_presets ) {
        burst_ctxt.register_action( preset.first );
    }
    while( true ) {
        g->invalidate_main_ui_adaptor();
        ccb::sim::prompts::redraw_combat_ui();
        const std::string action = burst_ctxt.handle_input();
        if( action == "QUIT" ) {
            return false;
        }
        for( int i = 0; i < 3; ++i ) {
            if( action != burst_presets[i].first ) {
                continue;
            }
            const firearm_sweep sweep{ start, end, i + 1 };
            bool friendly = false;
            for( const Creature &critter : g->all_creatures() ) {
                const tripoint_bub_ms pos = critter.pos_bub();
                if( &critter != you && !critter.is_dead_state() && pl_sees( critter ) &&
                    dist_fn( pos ) <= range && you->attitude_to( critter ) != Creature::Attitude::HOSTILE &&
                    sweep.contains( src, pos, M_PI / 4.0 ) ) {
                    friendly = true;
                    break;
                }
            }
            if( friendly && !ccb::sim::prompts::confirm_combat_yn(
                    "ranged::sweep_friendly",
                    _( "Sweep through a non-hostile creature's line of fire?" ) ) ) {
                continue;
            }
            selected_sweep = sweep;
            return true;
        }
    }
}

int target_ui::select_burst_rounds()
{
    burst_rounds = min_firearm_burst_rounds;
    on_out_of_scope reset( [&]() {
        burst_rounds = 0;
    } );
    burst_ctxt = input_context( "TARGET" );
    burst_ctxt.register_action( "FIRE" );
    burst_ctxt.register_action( "AIM" );
    burst_ctxt.register_action( "QUIT" );
    burst_ctxt.register_action( "HELP_KEYBINDINGS" );
    for( const auto &preset : burst_presets ) {
        burst_ctxt.register_action( preset.first );
    }

    for( ;; ) {
        g->invalidate_main_ui_adaptor();
        ccb::sim::prompts::redraw_combat_ui();
        const std::string action = burst_ctxt.handle_input();
        if( action == "QUIT" ) {
            return 0;
        }
        if( action == "AIM" ) {
            burst_rounds = std::min( burst_rounds + 1, max_firearm_burst_rounds );
        } else if( action == "FIRE" ) {
            return burst_rounds;
        } else {
            for( const auto &[preset, rounds] : burst_presets ) {
                if( action == preset ) {
                    return rounds;
                }
            }
        }
    }
}

bool target_ui::handle_cursor_movement( const std::string &action, bool &skip_redraw )
{
    std::optional < tripoint_bub_ms > mouse_pos;
    const auto shift_view_or_cursor = [this]( const tripoint_rel_ms & delta ) {
        if( this->shifting_view ) {
            this->set_view_offset( this->you->mind().view_offset + delta );
        } else {
            this->set_cursor_pos( dst + delta );
        }
    };

    if( action == "MOUSE_MOVE" || action == "TIMEOUT" ) {
        // Shift pos and/or view via edge scrolling
        tripoint_rel_ms edge_scroll = g->mouse_edge_scrolling_terrain( ctxt );
        if( edge_scroll == tripoint_rel_ms::zero ) {
            skip_redraw = true;
        } else {
            if( action == "MOUSE_MOVE" ) {
                edge_scroll.raw() *= 2; // TODO: Make *= etc. available to relative coordinates.
            }
            if( snap_to_target ) {
                set_cursor_pos( dst + edge_scroll );
            } else {
                set_view_offset( you->mind().view_offset + edge_scroll );
            }
        }
    } else if( const std::optional < tripoint_rel_ms > delta = ctxt.get_direction_rel_ms( action ) ) {
        // Shift view/cursor with directional keys
        shift_view_or_cursor( delta.value() );
    } else if( action == "SELECT" &&
               ( mouse_pos = ccb::legacy_frontends::menus::get_terrain_mouse_coordinates(
                                 *g, ctxt, g->ter_view_p.raw().xy() ) ) ) {
        // Set pos by clicking with mouse
        mouse_pos->z() = you->posz() + you->mind().view_offset.z();
        set_cursor_pos( *mouse_pos );
    } else if( action == "LEVEL_UP" || action == "LEVEL_DOWN" ) {
        // Shift view/cursor up/down one z level
        tripoint_rel_ms delta = tripoint_rel_ms(
                                    0,
                                    0,
                                    action == "LEVEL_UP" ? 1 : -1
                                );
        shift_view_or_cursor( delta );
    } else if( action == "NEXT_TARGET" ) {
        cycle_targets( 1 );
    } else if( action == "PREV_TARGET" ) {
        cycle_targets( -1 );
    } else if( action == "CENTER" ) {
        if( shifting_view ) {
            set_view_offset( src - you->pos_bub() );
        } else {
            set_cursor_pos( src );
        }
    } else {
        return false;
    }

    return true;
}

bool target_ui::set_cursor_pos( const tripoint_bub_ms &new_pos )
{
    if( dst == new_pos ) {
        return false;
    }
    if( status == Status::OutOfAmmo && new_pos != src ) {
        // range == 0, no sense in moving cursor
        return false;
    }

    // Make sure new position is valid or find a closest valid position
    std::vector < tripoint_bub_ms > new_traj;
    tripoint_bub_ms valid_pos = new_pos;
    if( sweeping && valid_pos.z() != src.z() ) {
        return false;
    }
    map &here = get_map();
    if( new_pos != src ) {
        // On Z axis, make sure we do not exceed map boundaries
        valid_pos.z() = clamp( valid_pos.z(), -OVERMAP_DEPTH, OVERMAP_HEIGHT );
        // Or current view range
        valid_pos.z() = clamp( valid_pos.z() - src.z(), -ccb::domains::maps::observer_z_range( get_map(),  *you ),
                               ccb::domains::maps::observer_z_range( get_map(),  *you ) ) + src.z();
        // Or across z-levels (in melee)
        if( mode == TargetMode::Reach && src.z() != valid_pos.z() ) {
            // CCB: keep cursor movement aligned with can_reach_attack and
            // reach_z_in_range; long-reach weapons may cross one z-level.
            int vert_reach = relevant ? ccb::domains::items::current_reach_range( *(relevant),  *you ).second :
                             ccb::domains::items::current_reach_range( null_item_reference(),  *you ).second;
            const int horiz_reach = relevant ? ccb::domains::items::reach_range( *(relevant),  *you ).first :
                                    ccb::domains::items::reach_range( null_item_reference(),  *you ).first;
            if( horiz_reach > 1 && vert_reach < 1 ) {
                vert_reach = 1;
            }
            if( std::abs( src.z() - valid_pos.z() ) > vert_reach ) {
                return false;
            }
        }

        new_traj = ccb::domains::maps::find_clear_path( here,  src, valid_pos );
        if( range == 1 ) {
            // We should always be able to hit adjacent squares
            if( square_dist( src, valid_pos ) > 1 ) {
                valid_pos = new_traj[0];
            }
        } else if( trigdist ) {
            if( dist_fn( valid_pos ) > range ) {
                // Find the farthest point that is still in range
                for( size_t i = new_traj.size(); i > 0; i-- ) {
                    if( dist_fn( new_traj[i - 1] ) <= range ) {
                        valid_pos = new_traj[i - 1];
                        break;
                    }
                }

                // FIXME: due to a bug in map::find_clear_path (#39693),
                //        returned trajectory is invalid in some cases.
                //        This bandaid stops us from exceeding range,
                //        but does not fix the issue.
                if( dist_fn( valid_pos ) > range ) {
                    debugmsg( "Exceeded allowed range!" );
                    valid_pos = src;
                }
            }
        } else {
            tripoint_rel_ms delta = valid_pos - src;
            valid_pos = src + tripoint(
                            clamp( delta.x(), -range, range ),
                            clamp( delta.y(), -range, range ),
                            clamp( delta.z(), -range, range )
                        );
        }
    } else {
        new_traj.push_back( src );
    }

    if( valid_pos == dst ) {
        // We don't need to move the cursor after all
        return false;
    } else if( new_pos == valid_pos ) {
        // We can reuse new_traj
        dst = valid_pos;
        traj = new_traj;
    } else {
        dst = valid_pos;
        traj = ccb::domains::maps::find_clear_path( here,  src, dst );
    }

    if( snap_to_target ) {
        set_view_offset( dst - you->pos_bub() );
    }

    // Make player's sprite flip to face the current target
    point_rel_ms d( dst.xy() - src.xy() );
    if( !g->is_tileset_isometric() ) {
        if( d.x() > 0 ) {
            you->facing = FacingDirection::RIGHT;
        } else if( d.x() < 0 ) {
            you->facing = FacingDirection::LEFT;
        }
    } else {
        if( d.x() >= 0 && d.y() >= 0 ) {
            you->facing = FacingDirection::RIGHT;
        }
        if( d.y() <= 0 && d.x() <= 0 ) {
            you->facing = FacingDirection::LEFT;
        }
    }

    // Cache creature under cursor
    if( src != dst ) {
        if( targeting_Mode == LegalTargets::Creatures ) {
            Creature *cr = get_creature_tracker().creature_at( dst, true );
            if( cr && pl_sees( *cr ) ) {
                dst_critter = cr;
            } else {
                dst_critter = nullptr;
            }
        } else if( targeting_Mode == LegalTargets::Vehicles ) {
            optional_vpart_position ovp = here.veh_at( dst );
            if( ovp.has_value() && pl_sees( ovp ) ) {
                dst_veh = &ovp.value().vehicle();
            } else {
                dst_veh = nullptr;
            }
        } else {
            Creature *cr = get_creature_tracker().creature_at( dst, true );
            if( cr && pl_sees( *cr ) ) {
                dst_critter = cr;
                dst_veh = nullptr;
            } else {
                optional_vpart_position ovp = here.veh_at( dst );
                if( ovp.has_value() && pl_sees( ovp ) ) {
                    dst_veh = &ovp.value().vehicle();
                    dst_critter = nullptr;
                } else {
                    dst_veh = nullptr;
                    dst_critter = nullptr;
                }
            }
        }
    } else {
        dst_critter = nullptr;
        dst_veh = nullptr;
    }

    // Update mode-specific stuff
    if( mode == TargetMode::Fire ) {
        recalc_aim_turning_penalty();
    } else if( mode == TargetMode::Spell ) {
        switch( casting->shape() ) {
            case spell_shape::blast:
                spell_aoe = spell_effect::spell_effect_blast(
                                spell_effect::override_parameters( *casting, get_player_character() ), src, dst );
                break;
            case spell_shape::cone:
                spell_aoe = spell_effect::spell_effect_cone(
                                spell_effect::override_parameters( *casting, get_player_character() ), src, dst );
                break;
            case spell_shape::line:
                spell_aoe = spell_effect::spell_effect_line(
                                spell_effect::override_parameters( *casting, get_player_character() ), src, dst );
                break;
            default:
                spell_aoe.clear();
                debugmsg( "%s does not have valid spell shape", casting->id().str() );
                break;
        }
    } else if( mode == TargetMode::Turrets ) {
        update_turrets_in_range();
    }

    // Update UI controls & colors
    update_status();

    return true;
}

void target_ui::on_range_ammo_changed()
{
    update_status();
    update_target_list();
}

void target_ui::update_target_list()
{
    if( range == 0 ) {
        targets.clear();
        return;
    }

    // Get targets in range and sort them by distance (targets[0] is the closest)
    if( targeting_Mode == LegalTargets::Both || targeting_Mode == LegalTargets::Vehicles ) {
        for( vehicle *target : ccb::domains::character::get_visible_vehicles( *(you),  range ) ) {
            targets.push_back( target->pos_bub( get_map() ) );
        }
    }
    if( targeting_Mode == LegalTargets::Both || targeting_Mode == LegalTargets::Creatures ) {
        for( Creature *target : ccb::domains::character::get_targetable_creatures( *(you),  range, mode == TargetMode::Reach ) ) {
            targets.push_back( target->pos_bub() );
        }
    }
    // Sort hostile creatures first, then by distance within each group.
    creature_tracker &creatures = get_creature_tracker();
    std::sort( targets.begin(), targets.end(), [&]( const tripoint_bub_ms lhs,
    const tripoint_bub_ms rhs ) {
        const Creature *cl = creatures.creature_at( lhs, true );
        const Creature *cr = creatures.creature_at( rhs, true );
        const bool lhs_hostile = cl && cl->attitude_to( *you ) == Creature::Attitude::HOSTILE;
        const bool rhs_hostile = cr && cr->attitude_to( *you ) == Creature::Attitude::HOSTILE;
        if( lhs_hostile != rhs_hostile ) {
            return lhs_hostile;
        }
        return rl_dist_exact( lhs, src ) < rl_dist_exact( rhs, src );
    } );
}

tripoint_bub_ms target_ui::choose_initial_target()
{
    map &here = get_map();

    // Try previously targeted creature
    shared_ptr_fast < Creature > cr = you->mind().last_target.lock();
    if( cr && !cr->is_dead_state() && pl_sees( *cr ) && dist_fn( cr->pos_bub() ) <= range ) {
        return cr->pos_bub();
    }

    // Try closest creature
    if( !targets.empty() ) {
        return targets[0];
    }

    // Try closest practice/spinner target
    std::optional < tripoint_bub_ms > target_spot = find_point_closest_first( src, 0, range, [this,
    &here]( const tripoint_bub_ms & pt ) {
        return ( here.tr_at( pt ).id == tr_practice_target || here.tr_at( pt ).id == tr_target_spinner ) &&
               this->you->sees( here, pt );
    } );

    if( target_spot != std::nullopt ) {
        return *target_spot;
    }

    // We've got nothing.
    return src;
}

bool target_ui::try_reacquire_target( bool critter, tripoint_bub_ms &new_dst )
{
    if( critter ) {
        // Try to re-acquire the creature
        shared_ptr_fast < Creature > cr = you->mind().last_target.lock();
        if( cr && cr->is_dead_state() ) {
            new_dst = choose_initial_target();
            return false;
        }
        if( cr && pl_sees( *cr ) && dist_fn( cr->pos_bub() ) <= range ) {
            new_dst = cr->pos_bub();
            return true;
        }
    }

    if( !you->mind().last_target_pos.has_value() ) {
        // This shouldn't happen
        return false;
    }

    // Try to re-acquire target tile or tile where the target creature used to be
    tripoint_bub_ms local_lt = get_map().get_bub( *you->mind().last_target_pos );
    if( dist_fn( local_lt ) <= range ) {
        new_dst = local_lt;
        // Abort aiming if a creature moved in
        return !critter && !get_creature_tracker().creature_at( local_lt, true );
    }

    // We moved out of range
    return false;
}

void target_ui::update_status()
{
    std::vector < std::string > msgbuf;
    if( mode == TargetMode::Turrets && turrets_in_range.empty() ) { // NOLINT(bugprone-branch-clone)
        // None of the turrets are in range
        status = Status::OutOfRange;
    } else if( mode == TargetMode::Fire &&
               ( ccb::domains::items::firing_mode_blocked( *(relevant),  ccb::domains::items::gun_get_mode_id( *(relevant) ) ) ||
                 !gunmode_checks_common( *you, get_map(), msgbuf, ccb::domains::items::gun_current_mode( *(relevant) ) ) ||
                 !gunmode_checks_weapon( *you, get_map(), msgbuf, ccb::domains::items::gun_current_mode( *(relevant) ) ) )
             ) { // NOLINT(bugprone-branch-clone)
        // Selected gun mode is empty
        // TODO: it might be some other error, but that's highly unlikely to happen, so a catch-all 'Out of ammo' is fine
        status = Status::OutOfAmmo;
    } else if( mode == TargetMode::TurretManual && ( turret->query() != turret_data::status::ready ||
            !gunmode_checks_common( *you, get_map(), msgbuf, ccb::domains::items::gun_current_mode( *(relevant) ) ) ) ) {
        status = Status::OutOfAmmo;
    } else if( ( src == dst ) && !( mode == TargetMode::Spell &&
                                    casting->is_valid_target( spell_target::self ) ) ) {
        // TODO: consider allowing targeting yourself with turrets
        status = Status::BadTarget;
    } else if( dist_fn( dst ) > range ) {
        // We're out of range. This can happen if we switch from long-ranged
        // gun mode to short-ranged. We can, of course, move the cursor into range automatically,
        // but that would be rude. Instead, wait for directional keys/etc. and *then* move the cursor.
        status = Status::OutOfRange;
    } else if( mode == TargetMode::Reach && src.z() != dst.z() &&
               !reach_z_in_range( dst ) ) {
        // CCB: only cross-z targets outside the weapon's vertical reach are
        // out of range.
        status = Status::OutOfRange;
    } else {
        status = Status::Good;
    }
}

// CCB: whether p is within the weapon's vertical reach on another z-level.
// Matches can_reach_attack and the cursor-movement check in set_cursor_pos.
bool target_ui::reach_z_in_range( const tripoint_bub_ms &p )
{
    int vert_reach = relevant ? ccb::domains::items::current_reach_range( *(relevant),  *you ).second :
                     ccb::domains::items::current_reach_range( null_item_reference(),  *you ).second;
    const int horiz_reach = relevant ? ccb::domains::items::reach_range( *(relevant),  *you ).first :
                            ccb::domains::items::reach_range( null_item_reference(),  *you ).first;
    if( horiz_reach > 1 && vert_reach < 1 ) {
        vert_reach = 1;
    }
    return std::abs( src.z() - p.z() ) <= vert_reach;
}

int target_ui::dist_fn( const tripoint_bub_ms &p ) const
{
    return static_cast < int >( std::round( rl_dist_exact( src, p ) ) );
}

void target_ui::set_last_target()
{
    map &here = get_map();

    if( !you->mind().last_target_pos.has_value() ||
        you->mind().last_target_pos.value() != here.get_abs( dst ) ) {
        you->mark_aim_cache_dirty();
    }
    you->mind().last_target_pos = here.get_abs( dst );
    if( dst_critter ) {
        you->mind().last_target = g->shared_from( *dst_critter );
    } else {
        you->mind().last_target.reset();
    }
}

bool target_ui::confirm_non_enemy_target()
{
    // Check if you are casting a spell at yourself.
    if( mode == TargetMode::Spell && ( src == dst || spell_aoe.count( src ) == 1 ) ) {
        if( !ccb::sim::prompts::confirm_combat_yn(
                "ranged::confirm_self_attack", _( "Really attack yourself?" ) ) ) {
            return false;
        }
    }
    if( targeting_Mode == LegalTargets::Vehicles ) {
        return true;
    }
    npc *const who = dynamic_cast < npc * >( dst_critter );
    if( who && !who->guaranteed_hostile() ) {
        const std::string msg = string_format( _( "Really attack %s?" ), who->get_name() );
        return ccb::sim::prompts::confirm_combat_yn(
                   "ranged::confirm_non_hostile_attack", msg );
    }
    return true;
}

bool target_ui::prompt_friendlies_in_lof()
{
    if( mode != TargetMode::Fire ) {
        debugmsg( "Not implemented" );
        return true;
    }

    std::vector < weak_ptr_fast < Creature>> in_lof = list_friendlies_in_lof();
    std::vector < Creature * > new_in_lof;
    for( const weak_ptr_fast < Creature > &cr_ptr : in_lof ) {
        bool found = false;
        Creature *cr = cr_ptr.lock().get();
        for( const weak_ptr_fast < Creature > &cr2_ptr : activity->acceptable_losses ) {
            Creature *cr2 = cr2_ptr.lock().get();
            if( cr == cr2 ) {
                found = true;
                break;
            }
        }
        if( !found ) {
            new_in_lof.push_back( cr );
        }
    }

    if( new_in_lof.empty() ) {
        return true;
    }

    std::string msg = _( "There are friendly creatures in line of fire:\n" );
    for( Creature *cr : new_in_lof ) {
        msg += "  " + cr->disp_name() + "\n";
    }
    msg += _( "Proceed with the attack?" );
    return ccb::sim::prompts::confirm_combat_yn(
               "ranged::friendlies_in_lof", msg );
}

std::vector < weak_ptr_fast < Creature>> target_ui::list_friendlies_in_lof()
{
    const map &here = get_map();

    std::vector < weak_ptr_fast < Creature>> ret;
    if( mode == TargetMode::Turrets || mode == TargetMode::Spell ) {
        debugmsg( "Not implemented" );
        return ret;
    }
    creature_tracker &creatures = get_creature_tracker();
    for( const tripoint_bub_ms &p : traj ) {
        if( p != dst && p != src ) {
            Creature *cr = creatures.creature_at( p, true );
            if( cr && you->sees( here, *cr ) ) {
                Creature::Attitude a = cr->attitude_to( *this->you );
                const bool is_non_player_char = cr->script_actor_kind() == "npc";
                if( ( is_non_player_char && a != Creature::Attitude::HOSTILE ) ||
                    ( !is_non_player_char && a == Creature::Attitude::FRIENDLY ) ) {
                    ret.emplace_back( g->shared_from( *cr ) );
                }
            }
        }
    }
    return ret;
}

void target_ui::toggle_snap_to_target()
{
    shifting_view = false;
    if( snap_to_target ) {
        // Keep current view offset
    } else {
        set_view_offset( dst - you->pos_bub() );
    }
    snap_to_target = !snap_to_target;
}

void target_ui::cycle_targets( int direction )
{
    if( targets.empty() ) {
        // Nothing to cycle
        return;
    }

    tripoint_bub_ms dst_pos;
    if( dst_critter ) {
        dst_pos = dst_critter->pos_bub();
    } else if( dst_veh ) {
        dst_pos = dst_veh->pos_bub( get_map() );
    }
    if( dst_critter || dst_veh ) {
        auto t = std::find( targets.begin(), targets.end(), dst_pos );
        size_t new_target = 0;
        if( t != targets.end() ) {
            size_t idx = std::distance( targets.begin(), t );
            new_target = ( idx + targets.size() + direction ) % targets.size();
            set_cursor_pos( targets[new_target] );
            return;
        }
    }

    // There is either no creature under the cursor or the player can't see it.
    // Use the closest/farthest target in this case
    if( direction == 1 ) {
        set_cursor_pos( targets.front() );
    } else {
        set_cursor_pos( targets.back() );
    }
}

void target_ui::set_view_offset( const tripoint_rel_ms &new_offset ) const
{
    const int desired_z = you->posz() + new_offset.z();
    const int target_z = clamp( desired_z, std::max( src.z() - ccb::domains::maps::observer_z_range( get_map(),  *you ),
        -OVERMAP_DEPTH ),
                                std::min( src.z() + ccb::domains::maps::observer_z_range( get_map(),  *you ), OVERMAP_HEIGHT ) );
    tripoint_rel_ms new_( new_offset.xy(), target_z - you->posz() );
    const bool changed_z = you->mind().view_offset.z() != new_.z();
    you->mind().view_offset = new_;
    if( changed_z ) {
        get_map().invalidate_map_cache( target_z );
    }
}

void target_ui::update_turrets_in_range()
{
    map &here = get_map();

    turrets_in_range.clear();
    for( vehicle_part *t : *vturrets ) {
        turret_data td = ccb::domains::vehicles::interaction::turret_query( *(veh),  *t );
        if( td.in_range( here.get_abs( dst ) ) ) {
            tripoint_bub_ms src = veh->bub_part_pos( here, *t );
            turrets_in_range.push_back( {t, line_to( src, dst )} );
        }
    }
}


int target_ui::get_dist( const tripoint_bub_ms &p ) const
{
    return dist_fn( p );
}


void target_ui::on_target_accepted( bool harmful ) const
{
    mark_ranged_target( *you, harmful );
}

} // namespace ccb::internal::combat_split
