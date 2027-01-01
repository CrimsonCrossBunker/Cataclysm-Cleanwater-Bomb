#include "legacy_frontends/menus/veh_interact.h"

#include <algorithm>
#include <array>
#include <climits>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

namespace
{
struct ascii_cell {
    int z_order = INT_MIN;
    bool is_center = false;
    nc_color col = c_black;
    int sym = ' ';
    int part_idx = -1;
};

void record_ascii_cell( const catacurses::window &w_disp, std::map<point, ascii_cell> &grid,
                        const point &screen_pt, const int z_order, const bool is_center,
                        const nc_color col, const int sym, const int idx )
{
    if( screen_pt.x < 0 || screen_pt.x >= getmaxx( w_disp ) ||
        screen_pt.y < 0 || screen_pt.y >= getmaxy( w_disp ) ) {
        return;
    }
    ascii_cell &cell = grid[screen_pt];
    if( is_center > cell.is_center ||
        ( is_center == cell.is_center && z_order >= cell.z_order ) ) {
        cell = { z_order, is_center, col, sym, idx };
    }
}

bool subtile_footprint_contains( const vehicle &veh, const vehicle_part &vp,
                                 const point_rel_ms &mount )
{
    const point esz = veh.effective_sub_size( vp );
    const int hx = std::max( 1, esz.x );
    const int hy = std::max( 1, esz.y );
    const int dx = mount.x() - vp.mount.x();
    const int dy = mount.y() - vp.mount.y();
    return std::abs( 2 * dx ) <= hx && std::abs( 2 * dy ) <= hy;
}

void stamp_subtile_part_cells( const vehicle &veh, const catacurses::window &w_disp,
                               const point &h_size, const point_rel_ms &cursor_vp_mount,
                               const std::optional<std::pair<point_rel_ms, point_rel_ms>> &area,
                               const int idx, const vehicle_part &vp, int grid_step,
                               std::map<point, ascii_cell> &grid )
{
    const vpart_info &vpi = vp.info();
    const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile(
                                 veh, vp.mount_pos3(), false, false );
    const point esz = veh.effective_sub_size( vp );
    const point half_size( std::max( 0, ( esz.x - 1 ) / 2 ),
                           std::max( 0, ( esz.y - 1 ) / 2 ) );
    const point offset( std::max( 0, esz.x - 1 - half_size.x ),
                        std::max( 0, esz.y - 1 - half_size.y ) );
    const int z_ord = vpi.location->z_order;
    for( int lx = vp.mount.x() - half_size.x; lx <= vp.mount.x() + offset.x; ++lx ) {
        for( int ly = vp.mount.y() - half_size.y; ly <= vp.mount.y() + offset.y; ++ly ) {
            const point_rel_ms q = ( point_rel_ms( lx, ly ) + cursor_vp_mount ).rotate( 3 );
            const point scr = h_size + point( divide_round_down( q.x() + grid_step / 2, grid_step ),
                                              divide_round_down( q.y() + grid_step / 2, grid_step ) );
            const bool is_ctr = lx == vp.mount.x() && ly == vp.mount.y();
            int cell_sym = vd.symbol_curses;
            if( !is_ctr && !vd.is_open && esz.x > 1 && esz.y > 1 &&
                ( vpi.has_flag( "SEAT" ) || vpi.has_flag( "BED" ) ||
                  vpi.has_flag( VPFLAG_ROOF ) ) ) {
                cell_sym = '.';
            }
            const bool selected = area &&
                                  lx >= std::min( area->first.x(), area->second.x() ) &&
                                  lx <= std::max( area->first.x(), area->second.x() ) &&
                                  ly >= std::min( area->first.y(), area->second.y() ) &&
                                  ly <= std::max( area->first.y(), area->second.y() );
            const nc_color cell_col = selected ? hilite( vd.color ) : vd.color;
            record_ascii_cell( w_disp, grid, scr, z_ord, is_ctr, cell_col, cell_sym, idx );
        }
    }
}
} // namespace

units::angle query_vehicle_part_direction( map &here, const vehicle &target, const vpart_info &info,
        const std::optional<point_rel_ms> &part_placement )
{
    return query_vehicle_part_direction( here,
                                         target.pos_bub( here ) + part_placement.value_or( point_rel_ms::zero ),
                                         info, target.face.dir() );
}

units::angle query_vehicle_part_direction( map &here, const tripoint_bub_ms &position,
        const vpart_info &info, units::angle facing )
{
    if( info.has_flag( "SELECTABLE_ORIENTATION" ) ) {
        uilist orientation;
        orientation.text = _( "Select installation orientation" );
        orientation.addentry( 0, true, 'l',
                              _( "Longitudinal (front to rear; drives remote axle via propeller shaft)" ) );
        orientation.addentry( 1, true, 't',
                              _( "Transverse (side to side; drives nearest axle, remote needs transfer case)" ) );
        do {
            orientation.query();
        } while( orientation.ret < 0 );
        return orientation.ret == 1 ? 90_degrees : 0_degrees;
    }
    avatar &player_character = get_avatar();
    // Stash offset and set it to the location of the part so look_around will
    // start there.
    const tripoint_rel_ms old_view_offset = player_character.mind().view_offset;
    player_character.mind().view_offset = position - player_character.pos_bub( here );

    point_rel_ms delta;
    do {
        popup( _( "Press space, choose a facing direction for the new %s and "
                  "confirm with enter." ),
               info.name() );

        const std::optional<tripoint_bub_ms> chosen = g->look_around();
        if( !chosen ) {
            continue;
        }
        delta = ( *chosen - position ).xy();
        // atan2 only gives reasonable values when delta is not all zero
    } while( delta == point_rel_ms::zero );

    // Restore previous view offsets.
    player_character.mind().view_offset = old_view_offset;

    return normalize( atan2( delta.raw() ) - facing );
}

void orient_part( map &here, vehicle *veh, const vpart_info &vpinfo, int partnum,
                  const std::optional<point_rel_ms> &part_placement )
{
    veh->part( partnum ).direction = query_vehicle_part_direction( here, *veh, vpinfo, part_placement );
}

bool veh_interact::handle_preview_input( map &here, const std::string &action )
{
    if( action == "TOGGLE_VEHICLE_PREVIEW_GRID" ) {
        coarse_preview = !coarse_preview;
        move_cursor( here, point_rel_ms::zero );
        return true;
    }
    if( action == "TOGGLE_VEHICLE_PREVIEW_ANCHORS" ) {
        show_preview_anchors = !show_preview_anchors;
        move_cursor( here, point_rel_ms::zero );
        return true;
    }
    if( const auto direction = main_context.get_direction_rel_ms( action ) ) {
        move_cursor( here, direction->xy() * ( coarse_preview ? veh->grid_scale : 1 ) );
        return true;
    }
    if( action == "SELECT" ) {
        handle_preview_click( here );
        return true;
    }
    return false;
}

void veh_interact::display_preview_grid_hint() const
{
    if( veh->is_subtile() ) {
        const std::string key = main_context.get_desc( "TOGGLE_VEHICLE_PREVIEW_GRID", 1 );
        if( coarse_preview ) {
            mvwprintz( w_disp, point::zero, c_light_gray, "%s %s", key, _( "Full tile grid" ) );
        } else {
            const std::string anchor_key = main_context.get_desc( "TOGGLE_VEHICLE_PREVIEW_ANCHORS", 1 );
            mvwprintz( w_disp, point::zero, c_light_gray, "%s %s  %s ", key, _( "Subtile grid" ), anchor_key );
            wprintz( w_disp, show_preview_anchors ? c_light_green : c_dark_gray, "%s",
                     _( "[mount center]" ) );
        }
    }
}

bool veh_interact::handle_preview_click( map &here )
{
#if defined( TILES )
    if( tilecontext != nullptr ) {
        if( const std::optional<point> coord = main_context.get_raw_coordinate() ) {
            if( const std::optional<point_rel_ms> delta =
                    tilecontext->vehicle_preview_click_delta( w_disp, *veh, *coord, coarse_preview ) ) {
                move_cursor( here, *delta );
                return true;
            }
        }
    }
#else
    ( void )here;
#endif
    return false;
}

int veh_interact::part_at_mount( const vehicle &veh, const point_rel_ms &mount )
{
    return part_at_mount( veh, tripoint_rel_ms( mount, 0 ) );
}

int veh_interact::part_at_mount( const vehicle &veh, const tripoint_rel_ms &mount )
{
    const int displayed = veh.part_displayed_at( mount );
    if( displayed >= 0 ) {
        return displayed;
    }
    const std::vector<int> remaining = veh.parts_at_relative( mount, true, false );
    if( !remaining.empty() ) {
        return remaining.front();
    }
    if( veh.is_subtile() ) {
        int best_idx = -1;
        int best_z = INT_MIN;
        int best_dist_sq = INT_MAX;
        bool best_visible = false;
        for( int idx = 0; idx < veh.part_count(); ++idx ) {
            const vehicle_part &vp = veh.part( idx );
            if( vp.removed || vp.is_fake || vp.mount_level != mount.z() ) {
                continue;
            }
            if( !subtile_footprint_contains( veh, vp, mount.xy() ) ) {
                continue;
            }
            const int z_ord = vp.info().location->z_order;
            const bool visible = z_ord >= 0 && !vp.hidden && !veh.part_hidden_by_hood( idx );
            const point d = mount.xy().raw() - vp.mount.raw();
            const int dist_sq = d.x * d.x + d.y * d.y;
            const bool better = ( visible && !best_visible ) ||
                                ( visible == best_visible &&
                                  ( z_ord > best_z ||
                                    ( z_ord == best_z && dist_sq < best_dist_sq ) ) );
            if( better ) {
                best_visible = visible;
                best_z = z_ord;
                best_dist_sq = dist_sq;
                best_idx = idx;
            }
        }
        return best_idx;
    }
    return -1;
}

int veh_interact::part_at( const point_rel_ms &d )
{
    const point_rel_ms vd{ -cursor_vp_mount + d.rotate( 1 ) };
    return part_at_mount( *veh, tripoint_rel_ms( vd, cursor_level ) );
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
    const int step = coarse_preview ? veh->grid_scale : 1;
    for( int x = 0; x < getmaxx( w_disp ); ++x ) {
        for( int y = 0; y < getmaxy( w_disp ); ++y ) {
            const point screen( x, y );
            const point_rel_ms mount = point_rel_ms( ( screen - h_size ) * step ).rotate( 1 ) - cursor_vp_mount;
            if( is_in_service_area( mount ) ) {
                mvwputch( w_disp, screen, hilite( c_dark_gray ), ' ' );
            }
        }
    }
}

void veh_interact::display_veh_subtile( const point &h_size, nc_color &col_at_cursor,
                                        int &sym_at_cursor )
{
    std::optional<std::pair<point_rel_ms, point_rel_ms>> area;
    if( service_area_start ) {
        area = std::make_pair( *service_area_start,
                               service_area_end.value_or( -cursor_vp_mount ) );
    }
    std::map<point, ascii_cell> grid;
    for( int idx = 0; idx < veh->part_count(); ++idx ) {
        const vehicle_part &vp = veh->part( idx );
        if( vp.removed || vp.is_fake || vp.hidden || vp.mount_level != cursor_level ) {
            continue;
        }
        stamp_subtile_part_cells( *veh, w_disp, h_size, cursor_vp_mount, area, idx, vp,
                                  coarse_preview ? veh->grid_scale : 1, grid );
        if( ( vp.mount + cursor_vp_mount ).rotate( 3 ) == point_rel_ms::zero ) {
            cpart = idx;
        }
    }
    const point ctr_disp( getmaxx( w_disp ) / 2, getmaxy( w_disp ) / 2 );
    for( const auto &[scr, cell] : grid ) {
        if( scr == ctr_disp ) {
            col_at_cursor = cell.col;
            sym_at_cursor = cell.sym;
            if( cpart < 0 && !coarse_preview ) {
                cpart = cell.part_idx;
            }
        } else {
            mvwputch( w_disp, scr, cell.col, cell.sym );
        }
    }
}

void veh_interact::display_flight_stats( map &here,
        const std::array<const catacurses::window *, 24> &win,
        const std::array<int, 24> &row, int &i ) const
{
    const int slots = 24;
    if( const auto limits = veh->estimate_flight_limits( here ); limits && i + 2 < slots ) {
        const auto add_stat = [&]( const std::string & text ) {
            trim_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray, text );
            ++i;
        };
        add_stat( string_format( _( "Airframe limit: %d m MSL" ), limits->operating_altitude_m ) );
        add_stat( limits->climb_ceiling_m ?
                  string_format( _( "Climb ceiling: %d m MSL" ), *limits->climb_ceiling_m ) :
                  _( "Climb ceiling unavailable" ) );
        if( limits->rotorcraft && i + 1 < slots ) {
            add_stat( limits->hover_ceiling_m ?
                      string_format( _( "Free-air hover: %d m MSL" ), *limits->hover_ceiling_m ) :
                      _( "Free-air hover unavailable" ) );
        }
    }
}
