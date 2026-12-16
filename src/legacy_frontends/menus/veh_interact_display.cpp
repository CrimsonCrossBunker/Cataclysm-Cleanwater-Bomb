#include "legacy_frontends/menus/veh_interact.h"
#include "legacy_frontends/menus/veh_interact_internal.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/character/pimpl.h"
#include "item.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/point.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

namespace
{
const vpart_location_id vpart_location_structure( "structure" );

std::string vel_to_str( const double vel )
{
    return three_digit_display( convert_velocity( vel, VU_VEHICLE ) );
}

std::string wheel_state_description( map &here, const vehicle &veh )
{
    bool is_boat = !veh.floating.empty();
    bool is_land = !veh.wheelcache.empty() || !is_boat;

    bool suf_land = ccb::domains::vehicles::kinematics::sufficient_wheel_config( veh );
    bool bal_land = ccb::domains::vehicles::kinematics::balanced_wheel_config( veh, here );
    bool suf_boat = veh.can_float( here );
    float steer = ccb::domains::vehicles::kinematics::steering_effectiveness( veh, here );

    std::string wheel_status;
    if( !suf_land && is_boat ) {
        wheel_status = _( "<color_light_red>disabled</color>" );
    } else if( !suf_land ) {
        wheel_status = _( "<color_light_red>lack</color>" );
    } else if( !bal_land ) {
        wheel_status = _( "<color_light_red>unbalanced</color>" );
    } else if( steer < 0 ) {
        wheel_status = _( "<color_light_red>no steering</color>" );
    } else if( steer < 0.033 ) {
        wheel_status = _( "<color_light_red>broken steering</color>" );
    } else if( steer < 0.5 ) {
        wheel_status = _( "<color_light_red>poor steering</color>" );
    } else {
        wheel_status = _( "<color_light_green>enough</color>" );
    }

    std::string boat_status = suf_boat
                              ? _( "<color_light_blue>floats</color>" )
                              : _( "<color_light_red>sinks</color>" );

    if( is_boat && is_land ) {
        return string_format( _( "Wheels/boat: %s/%s" ), wheel_status, boat_status );
    }
    if( is_boat ) {
        return string_format( _( "Boat: %s" ), boat_status );
    }
    return string_format( _( "Wheels: %s" ), wheel_status );
}

std::string veh_act_desc( const input_context &ctxt, const std::string &id,
                          const std::string &desc, const task_reason reason )
{
    static const translation inline_fmt_enabled = to_translation(
            "keybinding", "<color_light_gray>%1$s<color_light_green>%2$s</color>%3$s</color>" );
    static const translation inline_fmt_disabled = to_translation(
            "keybinding", "<color_dark_gray>%1$s<color_green>%2$s</color>%3$s</color>" );
    static const translation separate_fmt_enabled = to_translation(
            "keybinding", "<color_light_gray><color_light_green>%1$s</color>-%2$s</color>" );
    static const translation separate_fmt_disabled = to_translation(
            "keybinding", "<color_dark_gray><color_green>%1$s</color>-%2$s</color>" );
    if( reason == task_reason::CAN_DO ) {
        return ctxt.get_desc( id, desc, input_context::allow_all_keys,
                              inline_fmt_enabled, separate_fmt_enabled );
    }
    return ctxt.get_desc( id, desc, input_context::allow_all_keys,
                          inline_fmt_disabled, separate_fmt_disabled );
}

std::string bonus_label_for_part( const vpart_info &part, bool small_mode )
{
    if( part.has_flag( VPFLAG_SEATBELT ) ) {
        return small_mode ? _( "Str" ) : _( "Strength" );
    }
    if( part.has_flag( "HORN" ) ) {
        return _( "Noise" );
    }
    if( part.has_flag( "MUFFLER" ) ) {
        return small_mode ? _( "NoisRed" ) : _( "Noise Reduction" );
    }
    if( part.has_flag( VPFLAG_EXTENDS_VISION ) ) {
        return _( "Range" );
    }
    if( part.has_flag( VPFLAG_LIGHT ) || part.has_flag( VPFLAG_CONE_LIGHT ) ||
        part.has_flag( VPFLAG_WIDE_CONE_LIGHT ) || part.has_flag( VPFLAG_CIRCLE_LIGHT ) ||
        part.has_flag( VPFLAG_DOME_LIGHT ) || part.has_flag( VPFLAG_AISLE_LIGHT ) ||
        part.has_flag( VPFLAG_EVENTURN ) || part.has_flag( VPFLAG_ODDTURN ) ||
        part.has_flag( VPFLAG_ATOMIC_LIGHT ) ) {
        return _( "Light" );
    }
    return std::string();
}
} // namespace

void veh_interact::display_grid()
{
    draw_border( w_border );
    wattron( w_border, BORDER_COLOR );

    const int y_mode = getmaxy( w_mode ) + 1;
    mvwaddch( w_border, point( 0, y_mode ), LINE_XXXO );
    mvwaddch( w_border, point( TERMX - 1, y_mode ), LINE_XOXX );
    const int y_list = getbegy( w_list ) + getmaxy( w_list );
    mvwaddch( w_border, point( 0, y_list ), LINE_XXXO );
    mvwaddch( w_border, point( TERMX - 1, y_list ), LINE_XOXX );

    const int grid_w = getmaxx( w_border ) - 2;
    mvwvline( w_border, point( getmaxx( w_disp ) + 1, getmaxy( w_mode ) + 2 ), LINE_XOXO, page_size );
    mvwvline( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ), getmaxy( w_mode ) + 2 ),
              LINE_XOXO, page_size );
    mvwhline( w_border, point( 1, getmaxy( w_mode ) + 1 ), LINE_OXOX, grid_w );
    mvwhline( w_border, point( 1, getmaxy( w_mode ) + 2 + page_size ), LINE_OXOX, grid_w );
    mvwaddch( w_border, point( getmaxx( w_disp ) + 1, getmaxy( w_mode ) + 1 ), LINE_OXXX );
    mvwaddch( w_border, point( getmaxx( w_disp ) + 1, getmaxy( w_mode ) + 2 + page_size ), LINE_XXOX );
    mvwaddch( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ), getmaxy( w_mode ) + 1 ),
              LINE_OXXX );
    mvwaddch( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ),
                               getmaxy( w_mode ) + 2 + page_size ), LINE_XXOX );

    wattroff( w_border, BORDER_COLOR );
    wnoutrefresh( w_border );
}

bool veh_interact::is_in_service_area( const point_rel_ms &mount ) const
{
    if( !service_area_start ) {
        return false;
    }
    const point_rel_ms end = service_area_end.value_or( -cursor_vp_mount );
    return mount.x() >= std::min( service_area_start->x(), end.x() ) &&
           mount.x() <= std::max( service_area_start->x(), end.x() ) &&
           mount.y() >= std::min( service_area_start->y(), end.y() ) &&
           mount.y() <= std::max( service_area_start->y(), end.y() );
}

void veh_interact::draw_service_area_background( const point &h_size ) const
{
    if( !service_area_start ) {
        return;
    }
    for( int x = 0; x < getmaxx( w_disp ); ++x ) {
        for( int y = 0; y < getmaxy( w_disp ); ++y ) {
            const point screen( x, y );
            const point_rel_ms mount = point_rel_ms( screen - h_size ).rotate( 1 ) - cursor_vp_mount;
            if( is_in_service_area( mount ) ) {
                mvwputch( w_disp, screen, hilite( c_dark_gray ), ' ' );
            }
        }
    }
}

void veh_interact::display_veh_standard( const point &h_size, nc_color &col_at_cursor,
        int &sym_at_cursor )
{
    for( const int structural_part_idx : veh->all_parts_at_location( vpart_location_structure ) ) {
        const vehicle_part &vp = veh->part( structural_part_idx );
        if( vp.mount_level != cursor_level ) {
            continue;
        }
        const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile(
                                     *( veh ), vp.mount_pos3(), false, false );
        const point_rel_ms q = ( vp.mount + cursor_vp_mount ).rotate( 3 );
        if( q != point_rel_ms::zero ) {
            mvwputch( w_disp, h_size + q.raw(),
                      is_in_service_area( vp.mount ) ? hilite( vd.color ) : vd.color,
                      vd.symbol_curses );
            continue;
        }
        cpart = structural_part_idx;
        col_at_cursor = vd.color;
        sym_at_cursor = vd.symbol_curses;
    }
}

void veh_interact::display_veh( map &here )
{
#if defined(TILES)
    if( use_tiles && get_option<bool>( "VEHICLE_EDIT_TILES" ) ) {
        werase( w_disp );
        wnoutrefresh( w_disp );
        std::optional<std::pair<point_rel_ms, point_rel_ms>> selection;
        if( service_area_start ) {
            selection = std::make_pair( *service_area_start,
                                        service_area_end.value_or( -cursor_vp_mount ) );
        }
        if( tilecontext->draw_vehicle_preview( w_disp, *veh, cursor_vp_mount, cpart, selection,
                                               cursor_level ) ) {
            return;
        }
    }
#endif
    werase( w_disp );
    const point h_size = point( getmaxx( w_disp ), getmaxy( w_disp ) ) / 2;

    if( debug_mode ) {
        const point_rel_ms &pivot = ccb::domains::vehicles::kinematics::pivot_point( *( veh ), here );
        const point_rel_ms &com = ccb::domains::vehicles::kinematics::local_center_of_mass( *( veh ), here );
        mvwprintz( w_disp, point::zero, c_green, "CoM   %d,%d", com.x(), com.y() );
        mvwprintz( w_disp, point( 0, 1 ), c_red, "Pivot %d,%d", pivot.x(), pivot.y() );
        const point_rel_ms com_s = ( com + cursor_vp_mount ).rotate( 3 ) + h_size;
        const point_rel_ms pivot_s = ( pivot + cursor_vp_mount ).rotate( 3 ) + h_size;
        mvwhline( w_disp, point( 0, com_s.y() ), c_green, LINE_OXOX,
                  std::min( getmaxx( w_disp ), com_s.x() + 1 ) );
        mvwvline( w_disp, point( com_s.x(), 0 ), c_green, LINE_XOXO,
                  std::min( getmaxy( w_disp ), com_s.y() + 1 ) );
        mvwhline( w_disp, point( std::max( 0, pivot_s.x() ), pivot_s.y() ), c_red, LINE_OXOX,
                  getmaxx( w_disp ) - std::max( 0, pivot_s.x() ) + 1 );
        mvwvline( w_disp, point( pivot_s.x(), std::max( 0, pivot_s.y() ) ), c_red, LINE_XOXO,
                  getmaxy( w_disp ) - std::max( 0, pivot_s.y() ) + 1 );
    }

    mvwvline( w_disp, point( h_size.x, 0 ), c_dark_gray, LINE_XOXO, getmaxy( w_disp ) );
    mvwhline( w_disp, point( 0, h_size.y ), c_dark_gray, LINE_OXOX, getmaxx( w_disp ) );
    draw_service_area_background( h_size );

    nc_color col_at_cursor = c_black;
    int sym_at_cursor = ' ';
    if( veh->is_subtile() ) {
        display_veh_subtile( h_size, col_at_cursor, sym_at_cursor );
    } else {
        display_veh_standard( h_size, col_at_cursor, sym_at_cursor );
    }

    const point pt_disp( getmaxx( w_disp ) / 2, getmaxy( w_disp ) / 2 );
    const tripoint_bub_ms pos_at_cursor = ccb::domains::vehicles::topology::mount_to_tripoint(
            *( veh ), &here, tripoint_rel_ms( -cursor_vp_mount, cursor_level ) );
    const optional_vpart_position ovp = here.veh_at( pos_at_cursor );
    col_at_cursor = hilite( col_at_cursor );
    if( ccb::domains::maps::impassable_ter_furn( here, pos_at_cursor ) ||
        ( ovp && &ovp->vehicle() != veh ) ) {
        col_at_cursor = red_background( col_at_cursor );
    }
    mvwputch( w_disp, pt_disp, col_at_cursor, sym_at_cursor );
    wnoutrefresh( w_disp );
}

void veh_interact::display_speed_and_mass_stats( map &here,
        const std::array<const catacurses::window *, 24> &win,
        const std::array<int, 24> &row, int &i ) const
{
    bool is_boat = !veh->floating.empty();
    bool is_ground = !veh->wheelcache.empty() || !is_boat;
    bool is_aircraft = ccb::domains::vehicles::kinematics::is_aircraft( *( veh ), here ) &&
                       veh->is_flying_in_air();
    if( is_aircraft ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Air Safe/Top speed: <color_light_green>%3s</color>/<color_light_red>%3s</color> %s" ),
                        vel_to_str( ccb::domains::vehicles::kinematics::safe_rotor_velocity( *( veh ), here, false ) ),
                        vel_to_str( ccb::domains::vehicles::kinematics::max_rotor_velocity( *( veh ), here, false ) ),
                        velocity_units( VU_VEHICLE ) );
        i += 1;
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Air acceleration: <color_light_blue>%3s</color> %s/s" ),
                        vel_to_str( ccb::domains::vehicles::kinematics::rotor_acceleration( *( veh ), here, false ) ),
                        velocity_units( VU_VEHICLE ) );
        i += 1;
    } else {
        if( is_ground ) {
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Safe/Top speed: <color_light_green>%3s</color>/<color_light_red>%3s</color> %s" ),
                            vel_to_str( ccb::domains::vehicles::kinematics::safe_ground_velocity( *( veh ), here, false ) ),
                            vel_to_str( ccb::domains::vehicles::kinematics::max_ground_velocity( *( veh ), here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Acceleration: <color_light_blue>%3s</color> %s/s" ),
                            vel_to_str( ccb::domains::vehicles::kinematics::ground_acceleration( *( veh ), here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
        } else {
            i += 2;
        }
        if( is_boat ) {
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Water Safe/Top speed: <color_light_green>%3s</color>/<color_light_red>%3s</color> %s" ),
                            vel_to_str( ccb::domains::vehicles::kinematics::safe_water_velocity( *( veh ), here, false ) ),
                            vel_to_str( ccb::domains::vehicles::kinematics::max_water_velocity( *( veh ), here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Water acceleration: <color_light_blue>%3s</color> %s/s" ),
                            vel_to_str( ccb::domains::vehicles::kinematics::water_acceleration( *( veh ), here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
        } else {
            i += 2;
        }
    }
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Mass: <color_light_blue>%5.0f</color> %s" ),
                    convert_weight( veh->total_mass( here ) ), weight_units() );
    i += 1;
    if( !veh->balloons.empty() ) {
        const units::mass maximum_lift = units::from_kilogram( veh->total_balloon_lift() / 9.8 );
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Maximum Lift: <color_light_blue>%5.0f</color> %s" ),
                        convert_weight( maximum_lift ), weight_units() );
        i += 1;
    }
}

void veh_interact::display_damage_and_drag_stats( map &here,
        const std::array<const catacurses::window *, 24> &win,
        const std::array<int, 24> &row, int &i ) const
{
    const int slots = 24;
    if( const auto economy = veh->combined_liquid_fuel_consumption( here ) ) {
        trim_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        string_format( _( "Fuel: %.1f L/100 km" ), *economy ) );
        ++i;
    }
    const auto print_part = [&]( const std::string & str, int slot, vehicle_part * pt ) {
        mvwprintz( *win[slot], point( 0, row[slot] ), c_light_gray, str );
        int iw = utf8_width( str ) + 1;
        return fold_and_print( *win[slot], point( iw, row[slot] ), getmaxx( *win[slot] ), c_light_gray,
                               pt->name() );
    };

    vehicle_part *mostDamagedPart = get_most_damaged_part();
    vehicle_part *most_repairable = get_most_repairable_part();
    if( mostDamagedPart && mostDamagedPart->damage_percent() ) {
        const std::string damaged_header = mostDamagedPart == most_repairable
                                           ? _( "Most damaged:" )
                                           : _( "Most damaged (can't repair):" );
        i += print_part( damaged_header, i, mostDamagedPart );
    } else {
        i += 1;
    }
    if( most_repairable && most_repairable != mostDamagedPart ) {
        i += print_part( _( "Needs repair:" ), i, most_repairable );
    } else {
        i += 1;
    }

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Air drag / Cd:  <color_light_blue>%4.2f</color> / <color_light_blue>%.2f</color>" ),
                    ccb::domains::vehicles::kinematics::coeff_air_drag( *( veh ) ), veh->aerodynamic_cd() );
    i += 1;

    if( veh->is_subtile() && i + 1 < slots ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Size / Hard:    <color_light_blue>%.2f</color>x<color_light_blue>%.2fm</color> / <color_yellow>%d</color>" ),
                        veh->metric_length(), veh->metric_width(), veh->average_hardness() );
        i += 1;
    }

    bool is_boat = !veh->floating.empty();
    bool is_ground = !veh->wheelcache.empty() || !is_boat;
    if( is_boat ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Water drag:     <color_light_blue>%5.2f</color>" ),
                        ccb::domains::vehicles::kinematics::coeff_water_drag( *( veh ), here ) );
    }
    i += 1;
    if( is_ground ) {
        if( debug_mode ) {
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Contact area:   <color_light_blue>%d</color>" ),
                            ccb::domains::vehicles::kinematics::wheel_area( *( veh ) ) );
            i += 1;
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Total wheel traction:   <color_light_blue>%5.2f</color>" ),
                            ccb::domains::maps::vehicle_wheel_traction( here, *veh ) );
            i += 1;
        }
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Rolling drag:   <color_light_blue>%5.2f</color>" ),
                        ccb::domains::vehicles::kinematics::coeff_rolling_drag( *( veh ), here ) );
    }
    i += 1;
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Static drag:    <color_light_blue>%5d</color>" ),
                    units::to_watt( ccb::domains::vehicles::kinematics::static_drag( *( veh ), false ) ) );
    i += 1;
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Offroad:        <color_light_blue>%4d</color>%%" ),
                    static_cast<int>( ccb::domains::vehicles::kinematics::k_traction(
                                          *( veh ), here, ccb::domains::vehicles::kinematics::wheel_area( *( veh ) ) *
                                          ccb::domains::vehicles::kinematics::average_offroad_rating( *( veh ) ) ) * 100 ) );
    i += 1;
    if( is_boat ) {
        const double water_clearance =
            ccb::domains::vehicles::kinematics::water_hull_height( *( veh ), here ) -
            ccb::domains::vehicles::kinematics::water_draft( *( veh ), here );
        const char *draft_string = water_clearance > 0 ?
                                   _( "Draft/Clearance:<color_light_blue>%4.2f</color>m/<color_light_blue>%4.2f</color>m" ) :
                                   _( "Draft/Clearance:<color_light_blue>%4.2f</color>m/<color_light_red>%4.2f</color>m" );
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        draft_string, ccb::domains::vehicles::kinematics::water_draft( *( veh ), here ),
                        water_clearance );
        i += 1;
    }
}

void veh_interact::display_stats( map &here ) const
{
    werase( w_stats_1 );
    werase( w_stats_2 );
    werase( w_stats_3 );
    on_out_of_scope refresh_windows( [&]() {
        wnoutrefresh( w_stats_1 );
        wnoutrefresh( w_stats_2 );
        wnoutrefresh( w_stats_3 );
    } );

    const int slots = 24;
    std::array<const catacurses::window *, slots> win;
    std::array<int, slots> row;
    for( int j = 0; j < slots; j++ ) {
        if( j < stats_h ) {
            win[j] = &w_stats_1;
            row[j] = j;
        } else if( j < 2 * stats_h ) {
            win[j] = &w_stats_2;
            row[j] = j - stats_h;
        } else {
            win[j] = &w_stats_3;
            row[j] = j - 2 * stats_h;
        }
    }

    units::volume total_cargo = 0_ml;
    units::volume free_cargo = 0_ml;
    for( const vpart_reference &vpr : veh->get_any_parts( VPFLAG_CARGO ) ) {
        const vehicle_stack vs = vpr.items();
        total_cargo += vs.max_volume();
        free_cargo += vs.free_volume();
    }

    int i = 0;
    display_speed_and_mass_stats( here, win, row, i );
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    disp_w > 35 ? _( "Cargo volume: <color_light_blue>%s</color> / <color_light_blue>%s</color> %s" ) :
                    _( "Cargo: <color_light_blue>%s</color> / <color_light_blue>%s</color> %s" ),
                    format_volume( total_cargo - free_cargo ),
                    format_volume( total_cargo ), volume_units_abbr() );
    i += 1;
    mvwprintz( *win[i], point( 0, row[i] ), c_light_gray, _( "Status: " ) );
    fold_and_print( *win[i], point( utf8_width( _( "Status: " ) ), row[i] ), getmaxx( *win[i] ),
                    total_durability_color, total_durability_text );
    i += 1;
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    wheel_state_description( here, *veh ) );
    i += 1;
    if( veh->tags.count( "DRIVELINE_REQUIRED" ) && i < stats_h ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        ccb::domains::vehicles::drivetrain::format_driveline_status_line( *veh ) );
        i += 1;
        const std::string detail = ccb::domains::vehicles::drivetrain::format_driveline_detail_hint( *veh );
        if( !detail.empty() && i < stats_h ) {
            trim_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_yellow, detail );
            i += 1;
        }
    }

    if( install_info || remove_info ) {
        return;
    }

    i = std::max( i, stats_h );
    display_damage_and_drag_stats( here, win, row, i );
    i = std::max( i, 2 * stats_h );
    display_flight_stats( here, win, row, i );
    vehicle_ui::print_fuel_indicators( *veh, here, *win[i], point( 0, row[i] ), fuel_index, true,
                                       ( getmaxx( *win[i] ) > 10 ),
                                       ( getmaxx( *win[i] ) > 10 ) );
}

void veh_interact::display_name()
{
    werase( w_name );
    mvwprintz( w_name, point( 1, 0 ), c_light_gray, _( "Name: " ) );

    trim_and_print( w_name, point( 1 + utf8_width( _( "Name: " ) ), 0 ),
                    getmaxx( w_name ) - utf8_width( _( "Name: " ) ) - 2,
                    !veh->is_owned_by( get_player_character(), true ) ? c_light_red : c_light_green,
                    //~ Original Chinese: 楼层 %d  [%s / %s]
                    string_format( _( "Deck %d  [%s / %s]  " ), cursor_level + 1,
                                   main_context.get_desc( "VEHICLE_DECK_UP" ),
                                   main_context.get_desc( "VEHICLE_DECK_DOWN" ) ) +
                    string_format( _( "%s (%s)" ), veh->name, veh->get_owner_name() ) +
                    ( veh->is_subtile()
                      ? string_format( _( " [%.2fm x %.2fm]" ), veh->metric_length(), veh->metric_width() )
                      : std::string() ) );
    wnoutrefresh( w_name );
}

void veh_interact::display_mode( const map &here )
{
    werase( w_mode );
    if( title.has_value() ) {
        nc_color title_col = c_light_gray;
        print_colored_text( w_mode, point( 1, 0 ), title_col, title_col, title.value() );
    } else if( part_selection_mode || vehicle_service_mode ) {
        constexpr size_t maximum_action_count = 5;
        const size_t action_cnt = vehicle_service_mode ? maximum_action_count : 2;
        const std::array<std::string, maximum_action_count> actions = { {
                veh_act_desc( main_context, vehicle_service_mode ? "INSTALL" : "CONFIRM",
                              vehicle_service_mode ? pgettext( "veh_interact", "install" ) :
                              pgettext( "veh_interact", "select part" ),
                              task_reason::CAN_DO ),
                vehicle_service_mode ? veh_act_desc( main_context, "REPAIR",
                                                     pgettext( "veh_interact", "repair" ), task_reason::CAN_DO ) :
                veh_act_desc( main_context, "QUIT", pgettext( "veh_interact", "back" ),
                              task_reason::CAN_DO ),
                vehicle_service_mode ? veh_act_desc( main_context, "REMOVE",
                                                     pgettext( "veh_interact", "remove" ), task_reason::CAN_DO ) :
                std::string(),
                vehicle_service_mode ? veh_act_desc( main_context, "BATCH_INSTALL",
                                                     pgettext( "veh_interact", "batch install" ), task_reason::CAN_DO ) :
                std::string(),
                veh_act_desc( main_context, "QUIT",
                              pgettext( "veh_interact", "back" ), task_reason::CAN_DO ),
            }
        };
        std::array < int, maximum_action_count + 1 > pos;
        pos[0] = 0;
        for( size_t i = 0; i < action_cnt; ++i ) {
            pos[i + 1] = pos[i] + utf8_width( actions[i], true );
        }
        const int space = std::max<int>( getmaxx( w_mode ) - pos[action_cnt], action_cnt + 1 );
        for( size_t i = 0; i < action_cnt; ++i ) {
            nc_color dummy = c_white;
            print_colored_text( w_mode, point( pos[i] + space * ( i + 1 ) / ( action_cnt + 1 ), 0 ),
                                dummy, c_white, actions[i] );
        }
    } else {
        constexpr size_t action_cnt = 12;
        const std::array<std::string, action_cnt> actions = { {
                veh_act_desc( main_context, "INSTALL", pgettext( "veh_interact", "install" ),
                              cant_do( here, VEHICLE_INSTALL ) ),
                veh_act_desc( main_context, "REPAIR", pgettext( "veh_interact", "repair" ),
                              cant_do( here, VEHICLE_REPAIR ) ),
                veh_act_desc( main_context, "MEND", pgettext( "veh_interact", "mend" ),
                              cant_do( here, VEHICLE_MEND_FAULTS ) ),
                veh_act_desc( main_context, "REFILL", pgettext( "veh_interact", "refill" ),
                              cant_do( here, VEHICLE_REFILL ) ),
                veh_act_desc( main_context, "REMOVE", pgettext( "veh_interact", "remove" ),
                              cant_do( here, VEHICLE_REMOVE ) ),
                veh_act_desc( main_context, "SIPHON", pgettext( "veh_interact", "siphon" ),
                              cant_do( here, VEHICLE_SIPHON ) ),
                veh_act_desc( main_context, "UNLOAD", pgettext( "veh_interact", "unload" ),
                              cant_do( here, VEHICLE_UNLOAD ) ),
                veh_act_desc( main_context, "ASSIGN_CREW", pgettext( "veh_interact", "crew" ),
                              cant_do( here, VEHICLE_ASSIGN_CREW ) ),
                veh_act_desc( main_context, "CHANGE_SHAPE", pgettext( "veh_interact", "shape" ),
                              cant_do( here, VEHICLE_SHAPE ) ),
                veh_act_desc( main_context, "RENAME", pgettext( "veh_interact", "rename" ),
                              task_reason::CAN_DO ),
                veh_act_desc( main_context, "RELABEL", pgettext( "veh_interact", "label" ),
                              cant_do( here, VEHICLE_RELABEL ) ),
                veh_act_desc( main_context, "QUIT", pgettext( "veh_interact", "back" ),
                              task_reason::CAN_DO ),
            }
        };
        std::array < int, action_cnt + 1 > pos;
        pos[0] = 0;
        for( size_t i = 0; i < action_cnt; i++ ) {
            pos[i + 1] = pos[i] + utf8_width( actions[i], true );
        }
        const int space = std::max<int>( getmaxx( w_mode ) - pos.back(), action_cnt + 1 );
        for( size_t i = 0; i < action_cnt; i++ ) {
            nc_color dummy = c_white;
            print_colored_text( w_mode, point( pos[i] + space * ( i + 1 ) / ( action_cnt + 1 ), 0 ),
                                dummy, c_white, actions[i] );
        }
    }
    wnoutrefresh( w_mode );
}

void veh_interact::display_list( size_t pos, const std::vector<const vpart_info *> &list,
                                 const int header )
{
    werase( w_list );
    int lines_per_page = page_size - header;
    size_t page = pos / lines_per_page;
    for( size_t i = page * lines_per_page; i < ( page + 1 ) * lines_per_page && i < list.size(); i++ ) {
        const vpart_info &info = *list[i];
        const vpart_variant &vv = info.variants.at( info.variant_default );
        int y = i - page * lines_per_page + header;
        mvwputch( w_list, point( 1, y ), info.color, vv.get_symbol_curses( 0_degrees, false ) );
        nc_color col = can_potentially_install( info ) ? c_white : c_dark_gray;
        trim_and_print( w_list, point( 3, y ), getmaxx( w_list ) - 3, pos == i ? hilite( col ) : col,
                        info.name() );
    }

    if( install_info ) {
        auto &tab_list = install_info->tab_list;
        size_t &tab = install_info->tab;
        int tab_x = 0;
        for( size_t i = 0; i < tab_list.size(); i++ ) {
            bool active = tab == i;
            std::string tab_name = active ? tab_list[i].name() : tab_list[i].short_name();
            tab_x += active;
            draw_subtab( w_list, tab_x, tab_name, active, false );
            tab_x += 1 + utf8_width( tab_name ) + active;
        }
    }
    wnoutrefresh( w_list );
}

void veh_interact::display_detail_specs( const vpart_info *part, int col_1, int col_2,
        int column_width, bool small_mode )
{
    const int line = 0;
    fold_and_print( w_details, point( col_1, line + 1 ), column_width, c_white,
                    "%s: <color_light_gray>%d</color>",
                    small_mode ? _( "Dur" ) : _( "Durability" ), part->durability );
    fold_and_print( w_details, point( col_2, line + 1 ), column_width, c_white,
                    "%s: <color_light_gray>%d%%</color>",
                    small_mode ? _( "Dmg" ) : _( "Damage" ), part->dmg_mod );
    fold_and_print( w_details, point( col_1, line + 2 ), column_width, c_white,
                    "%s: <color_light_gray>%.1f%s</color>",
                    small_mode ? _( "Wgt" ) : _( "Weight" ),
                    convert_weight( item::find_type( part->base_item )->weight ), weight_units() );
    if( part->folded_volume ) {
        fold_and_print( w_details, point( col_2, line + 2 ), column_width, c_white,
                        "%s: <color_light_gray>%s %s</color>",
                        small_mode ? _( "FoldVol" ) : _( "Folded Volume" ),
                        format_volume( part->folded_volume.value() ), volume_units_abbr() );
    }
    if( part->size > 0_ml && part->has_flag( VPFLAG_CARGO ) ) {
        fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%s %s</color>",
                        small_mode ? _( "Cap" ) : _( "Capacity" ),
                        format_volume( part->size ), volume_units_abbr() );
    }
    if( part->bonus > 0 ) {
        const std::string label = bonus_label_for_part( *part, small_mode );
        if( !label.empty() ) {
            fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                            "%s: <color_light_gray>%d</color>", label, part->bonus );
        }
    }
    if( part->has_flag( VPFLAG_WHEEL ) ) {
        const cata::value_ptr<islot_wheel> &whl = item::find_type( part->base_item )->wheel;
        fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%d\"</color>",
                        small_mode ? _( "Dia" ) : _( "Wheel Diameter" ),
                        whl ? whl->diameter : 0 );
        fold_and_print( w_details, point( col_2, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%d\"</color>",
                        small_mode ? _( "Wdt" ) : _( "Wheel Width" ),
                        whl ? whl->width : 0 );
    }
    if( part->epower != 0_W ) {
        fold_and_print( w_details, point( col_2, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%+4d</color>",
                        small_mode ? _( "Epwr" ) : _( "Electric Power" ),
                        units::to_watt( part->epower ) );
    }
}

void veh_interact::display_detail_power_and_flags( const vpart_info *part, int col_1, int col_2,
        int column_width, int details_w, bool small_mode )
{
    const int line = 0;
    if( !part->fuel_type.is_null() ) {
        fold_and_print( w_details, point( col_1, line + 4 ), column_width,
                        c_white, _( "Charge: <color_light_gray>%s</color>" ),
                        item::nname( part->fuel_type ) );
    }
    int part_consumption = units::to_watt( part->energy_consumption );
    if( part_consumption != 0 ) {
        fold_and_print( w_details, point( col_2, line + 4 ), column_width, c_white,
                        _( "Drain: <color_light_gray>%+8d</color>" ), -part_consumption );
    }

    const std::vector<std::string> flags = { { "OPAQUE", "OPENABLE", "BOARDABLE" } };
    const std::vector<std::string> flag_labels = { { _( "opaque" ), _( "openable" ), _( "boardable" ) } };
    std::string label;
    for( size_t i = 0; i < flags.size(); i++ ) {
        if( part->has_flag( flags[i] ) ) {
            label += ( label.empty() ? "" : " " ) + flag_labels[i];
        }
    }
    fold_and_print( w_details, point( col_1, line + 5 ), details_w, c_yellow, label );

    static const itype_id battery_id( "battery" );
    if( part->fuel_type == battery_id && !part->has_flag( VPFLAG_ENGINE ) &&
        !part->has_flag( VPFLAG_ALTERNATOR ) ) {
        const cata::value_ptr<islot_magazine> &battery = item::find_type( part->base_item )->magazine;
        fold_and_print( w_details, point( col_2, line + 5 ), column_width, c_white,
                        "%s: <color_light_gray>%8d</color>",
                        small_mode ? _( "BatCap" ) : _( "Battery Capacity" ), battery->capacity );
    } else if( part->power != 0_W ) {
        fold_and_print( w_details, point( col_2, line + 5 ), column_width, c_white,
                        _( "Power: <color_light_gray>%+8d</color>" ), units::to_watt( part->power ) );
    }
}

void veh_interact::display_details( const vpart_info *part )
{
    const int details_w = getmaxx( w_details );
    werase( w_details );
    draw_border( w_details );
    if( part == nullptr ) {
        wnoutrefresh( w_details );
        return;
    }

    int column_width = details_w / 2;
    int col_1 = 2;
    int col_2 = col_1 + column_width;
    bool small_mode = column_width < 20;

    fold_and_print( w_details, point( col_1, 0 ), details_w, c_light_green, part->name() );
    display_detail_specs( part, col_1, col_2, column_width, small_mode );
    display_detail_power_and_flags( part, col_1, col_2, column_width, details_w, small_mode );
    wnoutrefresh( w_details );
}
