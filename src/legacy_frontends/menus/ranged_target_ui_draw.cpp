#include "legacy_frontends/menus/ranged_target_ui_internal.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "activities/actor_defs_combat_tech.h"

static const ammo_effect_str_id ammo_effect_MAGIC( "MAGIC" );

namespace ccb::internal::combat_split
{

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
                                *ccb::domains::items::gun_current_mode( *( relevant ) ), dst,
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
        const double aim_amount = ccb::domains::character::aim_per_move( you,  weapon, predicted_recoil,
                                  target, aim_cache );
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
        if( target_critter != nullptr &&
            !ccb::domains::items::ammo_effects( weapon ).count( ammo_effect_MAGIC ) ) {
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
                               + reload_and_shoot_time( you, load_loc ) + action_time( you, weapon );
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

    const dispersion_sources dispersion( ccb::domains::character::throwing_dispersion( you,  weapon,
                                         target, is_blind_throw ) );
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
          ccb::domains::character::get_aim_types( *( ui.you ),  *ui.relevant ).size() > 1 ) ) {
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
    gun_mode m = ccb::domains::items::gun_current_mode( *( ui.relevant ) );
    const std::string mode_name = m.tname();
    std::string gunmod_name;
    if( m.target != ui.relevant ) {
        gunmod_name = m->tname() + " ";
    }
    const nc_color clr = c_light_gray;
    out.push_back( { clr, string_format( _( "Firing mode: <color_cyan>%s</color>" ),
                                         m.firing_label( gunmod_name + mode_name ) ) } );

    if( ui.mode == target_ui::TargetMode::TurretManual && ui.turret &&
        ccb::domains::items::uses_firing_requirements( *( ui.relevant ) ) ) {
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
        const bool is_favorite = ccb::domains::items::is_ammo_container( *( ui.relevant ) ) &&
                                 ccb::domains::items::first_ammo( *( ui.relevant ) ).is_favorite;
        const int rounds_left = m->ammo_remaining();
        const std::string ammo_str = string_format(
                                         rounds_left ? _( "Ammo: %s%s (%d/%d)" ) : _( "Ammo: %s%s" ),
                                         colorize( ui.ammo->nname( std::max( rounds_left, 1 ) ), ui.ammo->color ),
                                         colorize( is_favorite ? " *" : "", ui.ammo->color ), rounds_left,
                                         ccb::domains::items::ammo_capacity( *( m ), ui.ammo->ammo->type, false,
                                                 ui.you != nullptr ? ui.you->world() : nullptr ) );
        out.push_back( { clr, ammo_str } );
    }
    return out;
}

std::string build_target_ui_recoil_line( const target_ui &ui )
{
    const int val = ccb::domains::character::recoil_total( *( ui.you ) );
    const int min_recoil = ccb::domains::items::sight_dispersion( *( ui.relevant ),  *ui.you ).second;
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


} // namespace ccb::internal::combat_split
