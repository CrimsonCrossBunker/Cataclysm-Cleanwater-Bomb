#include "legacy_frontends/menus/ranged_target_ui_internal.h"

#include <algorithm>

#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

static const trap_str_id tr_practice_target( "tr_practice_target" );
static const trap_str_id tr_target_spinner( "tr_target_spinner" );

namespace ccb::internal::combat_split
{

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

} // namespace

namespace ccb::internal::combat_split
{

int print_aim( const target_ui &ui, const Character &you, const catacurses::window &w,
               int line_number, const input_context &ctxt, const item &weapon,
               const tripoint_bub_ms &pos, const item_location &load_loc )
{
    const std::vector<aim_type_prediction> aim_chances =
        ccb::internal::combat_split::calculate_gun_aim_chances( ui, you, ctxt, weapon, pos, load_loc );
    const int time = reload_and_shoot_time( you, load_loc );
    return print_ranged_chance( w, line_number, aim_chances, time, target_ui::TargetMode::Fire );
}

void draw_throw_aim( const target_ui &ui, const Character &you, const catacurses::window &w,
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

void target_ui::panel_sweep_selection( int text_y )
{
    if( !selecting_sweep_speed ) {
        trim_and_print( curses_state->w_target, point( 1, text_y ), getmaxx( curses_state->w_target ) - 2,
                        c_white,
                        string_format( _( "%s to set the end of the sweep" ), ctxt.get_desc( "FIRE" ) ) );
        return;
    }
    const gun_mode gun = ccb::domains::items::gun_current_mode( *( relevant ) );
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
    const gun_mode gun = ccb::domains::items::gun_current_mode( *( relevant ) );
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
                                    you->get_skill_level( ccb::domains::items::gun_skill( *( gun ) ) ) );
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
        const auto start_line = filter_this_z( ccb::domains::maps::find_clear_path( get_map(),  src,
                                               *sweep_start ) );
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

void target_ui::update_target_list()
{
    targets.clear();
    if( range == 0 ) {
        return;
    }

    // Get targets in range and sort them by distance (targets[0] is the closest)
    if( targeting_Mode == LegalTargets::Both || targeting_Mode == LegalTargets::Vehicles ) {
        for( vehicle *target : ccb::domains::character::get_visible_vehicles( *( you ),  range ) ) {
            targets.push_back( target->pos_bub( get_map() ) );
        }
    }
    if( targeting_Mode == LegalTargets::Both || targeting_Mode == LegalTargets::Creatures ) {
        for( Creature *target : ccb::domains::character::get_targetable_creatures( *( you ),  range,
                mode == TargetMode::Reach ) ) {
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
    const bool require_targetable = mode == TargetMode::Reach || mode == TargetMode::Fire ||
                                    mode == TargetMode::Throw || mode == TargetMode::TurretManual;

    // Try previously targeted creature if it remains a valid unobstructed target in range
    shared_ptr_fast<Creature> cr = you->mind().last_target.lock();
    if( cr && !cr->is_dead_state() && pl_sees( *cr ) && dist_fn( cr->pos_bub() ) <= range &&
        ( !require_targetable ||
          std::find( targets.begin(), targets.end(), cr->pos_bub() ) != targets.end() ) ) {
        return cr->pos_bub();
    }

    // Try closest creature
    if( !targets.empty() ) {
        return targets[0];
    }

    // Try closest practice/spinner target
    std::optional<tripoint_bub_ms> target_spot = find_point_closest_first( src, 0, range, [this,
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

tripoint_bub_ms target_ui::preview_initial_target( map &here )
{
    set_initial_source( here );
    update_target_list();
    return choose_initial_target();
}

bool target_ui::try_reacquire_target( bool critter, tripoint_bub_ms &new_dst )
{
    if( critter ) {
        const bool require_targetable = mode == TargetMode::Reach || mode == TargetMode::Fire ||
                                        mode == TargetMode::Throw || mode == TargetMode::TurretManual;
        shared_ptr_fast<Creature> cr = you->mind().last_target.lock();
        if( cr && !cr->is_dead_state() && pl_sees( *cr ) && dist_fn( cr->pos_bub() ) <= range &&
            ( !require_targetable ||
              std::find( targets.begin(), targets.end(), cr->pos_bub() ) != targets.end() ) ) {
            new_dst = cr->pos_bub();
            return true;
        }
        new_dst = choose_initial_target();
        return false;
    }

    if( !you->mind().last_target_pos.has_value() ) {
        return false;
    }

    // Try to re-acquire target tile
    tripoint_bub_ms local_lt = get_map().get_bub( *you->mind().last_target_pos );
    if( dist_fn( local_lt ) <= range ) {
        new_dst = local_lt;
        // Abort aiming if a creature moved in
        return !get_creature_tracker().creature_at( local_lt, true );
    }

    // We moved out of range
    return false;
}

} // namespace ccb::internal::combat_split
