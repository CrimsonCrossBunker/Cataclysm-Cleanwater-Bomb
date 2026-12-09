#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/itype.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

static const ammotype ammo_battery( "battery" );
static const itype_id itype_battery( "battery" );
static const vpart_location_id vpart_location_structure( "structure" );

/**
 * Prints a list of all parts to the screen inside of a boxed window, possibly
 * highlighting a selected one.
 * @param win The window to draw in.
 * @param y1 The y-coordinate to start drawing at.
 * @param max_y Draw no further than this y-coordinate.
 * @param width The width of the window.
 * @param p The index of the part being examined.
 * @param hl The index of the part to highlight (if any).
 * @param detail Whether or not to show detailed contents for fuel components.
 */
int vehicle_ui::print_part_list( const vehicle &veh, const catacurses::window &win, int y1,
                                 const int max_y, int width,
                                 int p, int hl /*= -1*/, bool detail, bool include_fakes,
                                 bool world_tile )
{
    if( p < 0 || p >= static_cast<int>( veh.parts.size() ) ) {
        return y1;
    }
    std::vector<int> pl = ( world_tile && veh.is_subtile() )
                          ? veh.parts_at_world_tile( veh.parts[p].precalc[0] )
                          : veh.parts_at_relative( veh.parts[p].mount_pos3(), true, include_fakes );
    int y = y1;
    for( size_t i = 0; i < pl.size(); i++ ) {
        const vehicle_part &vp = veh.parts[pl[i]];
        const vpart_info &vpi = vp.info();
        if( !vp.is_real_or_active_fake() ) {
            continue;
        }
        if( y >= max_y ) {
            mvwprintz( win, point( 1, y ), c_yellow, _( "More parts here…" ) );
            ++y;
            break;
        }

        std::string partname = vp.name();

        if( vp.is_fuel_store() && !vp.ammo_current().is_null() ) {
            if( detail ) {
                if( vp.ammo_current() == itype_battery ) {
                    partname += string_format( _( " (%d/%d charge)" ), vp.ammo_remaining(),
                                               vp.ammo_capacity( ammo_battery ) );
                } else if( vp.ammo_current()->stack_size > 0 ) {
                    units::volume volume = 0_ml;
                    if( vp.ammo_remaining() > 0 ) {
                        const item &base = vp.get_base();
                        const item &fuel = vp.is_tank() ? ccb::domains::items::legacy_front( base ) :
                                           ccb::domains::items::first_ammo( base );
                        volume = fuel.volume();
                    }
                    partname += string_format( _( " (%.1fL %s)" ),
                                               round_up( units::to_liter( volume ), 1 ),
                                               item::nname( vp.ammo_current() ) );
                }
            } else {
                partname += string_format( " (%s)", item::nname( vp.ammo_current() ) );
            }
        }

        if( vpi.has_flag( VPFLAG_CARGO ) ) {
            const vehicle_stack vs = veh.get_items( vp );
            //~ used/total volume of a cargo vehicle part
            partname += string_format( _( " (vol: %s/%s %s)" ),
                                       format_volume( vs.stored_volume() ),
                                       format_volume( vs.max_volume() ),
                                       volume_units_abbr() );
        }

        const bool armor = vpi.has_flag( VPFLAG_ARMOR );
        std::string left_sym;
        std::string right_sym;
        if( armor ) {
            left_sym = "(";
            right_sym = ")";
        } else if( vpi.location == vpart_location_structure ) {
            left_sym = "[";
            right_sym = "]";
        } else {
            left_sym = "-";
            right_sym = "-";
        }
        nc_color sym_color = static_cast<int>( i ) == hl ? hilite( c_light_gray ) : c_light_gray;
        mvwprintz( win, point( 1, y ), sym_color, left_sym );
        trim_and_print( win, point( 2, y ), getmaxx( win ) - 4,
                        static_cast<int>( i ) == hl ? hilite( c_light_gray ) : c_light_gray, partname );
        wprintz( win, sym_color, right_sym );

        if( i == 0 && vpart_position( const_cast<vehicle &>( veh ), pl[i] ).is_inside() ) {
            //~ indicates that a vehicle part is inside
            mvwprintz( win, point( width - 2 - utf8_width( _( "Interior" ) ), y ), c_light_gray,
                       _( "Interior" ) );
        } else if( i == 0 ) {
            //~ indicates that a vehicle part is outside
            mvwprintz( win, point( width - 2 - utf8_width( _( "Exterior" ) ), y ), c_light_gray,
                       _( "Exterior" ) );
        }
        y++;
    }

    // print the label for this location
    const std::optional<std::string> label = vpart_position( const_cast<vehicle &>( veh ),
        p ).get_label();
    if( label && y <= max_y ) {
        mvwprintz( win, point( 1, y++ ), c_light_red, _( "Label: %s" ), label->c_str() );
    }

    return y;
}

/**
 * Prints a list of descriptions for all parts to the screen inside of a boxed window
 * @param win The window to draw in.
 * @param max_y Draw no further than this y-coordinate.
 * @param width The width of the window.
 * @param p The index of the part being examined.
 * @param start_at Which vehicle part to start printing at.
 * @param start_limit the part index beyond which the display is full
 */
void vehicle_ui::print_vparts_descs( const vehicle &veh, const catacurses::window &win, int max_y,
                                     int width, int p,
                                     int &start_at, int &start_limit )
{
    if( p < 0 || p >= static_cast<int>( veh.parts.size() ) ) {
        return;
    }

    std::vector<int> pl = veh.parts_at_relative( veh.parts[p].mount_pos3(), true );
    std::string msg;

    int lines = 0;
    start_at = std::max( 0, std::min( start_at, start_limit ) );
    if( start_at ) {
        msg += std::string( "<color_yellow>" ) + "<  " + _( "More parts here…" ) + "</color>\n";
        lines += 1;
    }
    for( size_t i = start_at; i < pl.size(); i++ ) {
        const vehicle_part &vp = veh.parts[pl[i]];
        std::string possible_msg;
        const nc_color name_color = vp.is_broken() ? c_dark_gray : c_light_green;
        possible_msg += colorize( vp.name(), name_color ) + "\n";
        const nc_color desc_color = vp.is_broken() ? c_dark_gray : c_light_gray;
        // -4 = -2 for left & right padding + -2 for "> "
        int new_lines = 2 + vp.info().format_description( possible_msg, desc_color, width - 4 );
        if( vp.has_flag( vp_flag::carrying_flag ) ) {
            possible_msg += _( "  Carrying a vehicle on a rack.\n" );
            new_lines += 1;
        }
        if( vp.has_flag( vp_flag::carried_flag ) ) {
            possible_msg += string_format( _( "  Part of a %s carried on a rack.\n" ),
                                           vp.carried_name() );
            new_lines += 1;
        }
        if( vp.degradation() > 0 && vp.damage() == vp.degradation() ) {
            possible_msg += string_format( "   %s\n",
                                           _( "<color_c_red>Degraded and cannot be repaired beyond the current level.</color>" ) );
            new_lines += 1;
        }

        possible_msg += "</color>\n";
        if( lines + new_lines <= max_y ) {
            msg += possible_msg;
            lines += new_lines;
            start_limit = start_at;
        } else {
            msg += std::string( "<color_yellow>" ) + _( "More parts here…" ) + "  >" + "</color>\n";
            start_limit = i;
            break;
        }
    }
    werase( win );
    // -2 for left & right padding
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    fold_and_print( win, point( 1, 0 ), width - 2, c_light_gray, msg );
    wnoutrefresh( win );
}
