#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "domains/items/itype.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_wood_gasifier.h"
#include "domains/vehicles/vpart_range.h"
#include "item.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

class map;

static const itype_id fuel_type_muscle( "muscle" );
static const itype_id itype_battery( "battery" );

/**
 * Returns an array of fuel types that can be printed
 * @return An array of printable fuel type ids
 */
std::vector<itype_id> ccb::domains::vehicles::fuel::get_printable_fuel_types(
    const vehicle &veh_self, map &here )
{
    std::set<itype_id> opts;
    for( const vpart_reference &vpr : veh_self.get_all_parts() ) {
        const vehicle_part &pt = vpr.part();
        if( !pt.has_flag( vp_flag::carried_flag ) && pt.is_fuel_store() &&
            !pt.ammo_current().is_null() ) {
            opts.emplace( pt.ammo_current() );
        }
    }
    if( veh_self.has_part( "WOOD_GASIFIER" ) ) {
        opts.emplace( ccb::domains::vehicles::gasifier::wood_gas_id() );
    }

    std::vector<itype_id> res( opts.begin(), opts.end() );

    std::sort( res.begin(), res.end(), [&]( const itype_id & lhs, const itype_id & rhs ) {
        return ccb::domains::vehicles::fuel::basic_consumption( veh_self, here, rhs ) <
               ccb::domains::vehicles::fuel::basic_consumption( veh_self, here, lhs );
    } );

    return res;
}

std::string ccb::domains::vehicles::fuel::print_fuel_indicators(
    vehicle &veh_self, map &here, int start_index )
{
    std::string ret;

    auto fuels = ccb::domains::vehicles::fuel::get_printable_fuel_types( veh_self, here );
    if( fuels.empty() ) {
        return "";
    }

    for( int i = start_index; i < static_cast<int>( fuels.size() ); i++ ) {
        const itype_id &f = fuels[i];
        ret += ccb::domains::vehicles::fuel::print_fuel_indicator(
                   veh_self, here, f, veh_self.fuel_used_last_turn );
        ret += "\n";
    }

    return ret;
}

/**
 * Prints all of the fuel indicators of the vehicle
 * @param win Pointer to the window to draw in.
 * @param p location to draw at.
 * @param start_index Starting index in array of fuel gauges to start reading from
 * @param fullsize true if it's expected to print multiple rows
 * @param verbose true if there should be anything after the gauge (either the %, or number)
 * @param desc true if the name of the fuel should be at the end
 * @param isHorizontal true if the menu is not vertical
 */
void vehicle_ui::print_fuel_indicators( vehicle &veh, map &here, const catacurses::window &win,
                                        const point &p, int start_index,
                                        bool fullsize, bool verbose, bool desc, bool isHorizontal )
{
    auto fuels = ccb::domains::vehicles::fuel::get_printable_fuel_types( veh, here );
    if( fuels.empty() ) {
        return;
    }
    if( !fullsize ) {
        for( const int part_idx : veh.engines ) {
            const vehicle_part &vp = veh.parts[part_idx];
            // if only one display, print the first engine that's on and consumes power
            if( ccb::domains::vehicles::fuel::is_engine_on( veh, vp ) &&
                !ccb::domains::vehicles::fuel::is_perpetual_type( veh, vp ) &&
                !ccb::domains::vehicles::fuel::is_engine_type( veh, vp, fuel_type_muscle ) ) {
                print_fuel_indicator( veh, here, win, p, vp.fuel_current(), verbose, desc );
                return;
            }
        }
        // or print the first fuel if no engines
        print_fuel_indicator( veh, here, win, p, fuels.front(), verbose, desc );
        return;
    }

    int yofs = 0;
    int max_gauge = ( isHorizontal ? 12 : 5 ) + start_index;
    int max_size = std::min( static_cast<int>( fuels.size() ), max_gauge );

    for( int i = start_index; i < max_size; i++ ) {
        const itype_id &f = fuels[i];
        print_fuel_indicator( veh, here, win, p + point( 0, yofs ), f, veh.fuel_used_last_turn,
                              verbose, desc );
        yofs++;
    }

    // check if the current index is less than the max size minus 12 or 5, to indicate that there's more
    if( start_index < static_cast<int>( fuels.size() ) - ( isHorizontal ? 12 : 5 ) ) {
        mvwprintz( win, p + point( 0, yofs ), c_light_green, ">" );
        wprintz( win, c_light_gray, " for more" );
    }
}

std::string ccb::domains::vehicles::fuel::print_fuel_indicator(
    vehicle &veh_self, map &here, const itype_id &fuel_type,
    std::map<itype_id, units::energy> fuel_usages )
{
    const std::string linebreak = "\n";
    std::map<int, std::string> fuel_indicator = {
        { 0, "E\\.··.F" },
        { 20, "E.\\··.F" },
        { 40, "E.·|·.F" },
        { 60, "E.··/.F" },
        { 80, "E.··./F" }
    };
    int cap = veh_self.fuel_capacity( here, fuel_type );
    int f_left = veh_self.fuel_left( here, fuel_type );
    nc_color f_color = item::find_type( fuel_type )->color;
    int pct_amount = cap > 0 ? f_left * 99 / cap : 0;
    auto fuel_string = fuel_indicator.rbegin();
    while( fuel_string != fuel_indicator.rend() && pct_amount < fuel_string->first ) {
        fuel_string++;
    }
    std::string ret = fuel_string->second;

    if( debug_mode || cap == 0 ) {
        // Space is intentional.
        ret += colorize( string_format( " %d/%d", f_left, cap ), f_color );
    } else {
        // Space is intentional.
        ret += colorize( string_format( " %d", f_left * 100 / cap ), f_color );
        // This uses a separate color, for some reason!
        ret += colorize( "%%", c_light_gray );
    }

    ret += colorize( string_format( " - %s", item::nname( fuel_type ) ), c_light_gray );

    auto fuel_data = fuel_usages.find( fuel_type );
    int rate = 0;
    std::string units;
    if( fuel_data != fuel_usages.end() ) {
        rate = ccb::domains::vehicles::fuel::consumption_per_hour(
                   veh_self, fuel_type, fuel_data->second );
        units = _( "mL" );
    }
    if( fuel_type == itype_battery ) {
        rate += ccb::domains::vehicles::power_grid::power_to_energy_bat(
                    veh_self, veh_self.net_battery_charge_rate( here, true ), 1_hours );
        units = _( "kJ" );
    }
    if( rate != 0 && cap != 0 ) {
        int tank_use = 0;
        nc_color tank_color = c_light_green;
        std::string tank_goal = _( "full" );
        if( rate > 0 ) {
            tank_use = cap - f_left;
            if( !tank_use ) {
                return ret;
            }
        } else {
            if( !f_left ) {
                return ret;
            }
            tank_use = f_left;
            tank_color = c_light_red;
            tank_goal = _( "empty" );
        }

        double turns = to_turns<double>( 60_minutes );
        time_duration estimate = time_duration::from_turns( turns * tank_use / std::abs( rate ) );

        if( debug_mode ) {
            ret += colorize( string_format( _( ", %d %s(%4.2f%%)/hour, %s until %s" ), rate, units,
                                            100.0 * rate / cap, to_string_clipped( estimate ), tank_goal ), tank_color );
        } else {
            ret += colorize( string_format( _( ", %3.1f%% / hour, %s until %s" ), 100.0 * rate / cap,
                                            to_string_clipped( estimate ), tank_goal ), tank_color );
        }
    }

    return ret;
}

void vehicle_ui::print_fuel_indicator( vehicle &veh, map &here, const catacurses::window &win,
                                       const point &p,
                                       const itype_id &fuel_type, bool verbose, bool desc )
{
    std::map<itype_id, units::energy> fuel_usages;
    print_fuel_indicator( veh, here, win, p, fuel_type, fuel_usages, verbose, desc );
}

void vehicle_ui::print_fuel_indicator( vehicle &veh, map &here, const catacurses::window &win,
                                       const point &p,
                                       const itype_id &fuel_type,
                                       std::map<itype_id, units::energy> fuel_usages,
                                       bool verbose, bool desc )
{
    static constexpr std::array<char, 5> fsyms = { 'E', '\\', '|', '/', 'F' };
    nc_color col_indf1 = c_light_gray;
    int cap = veh.fuel_capacity( here, fuel_type );
    int f_left = veh.fuel_left( here, fuel_type );
    nc_color f_color = item::find_type( fuel_type )->color;
    // NOLINTNEXTLINE(cata-text-style): not an ellipsis
    mvwprintz( win, p, col_indf1, "E...F" );
    int amnt = cap > 0 ? f_left * 99 / cap : 0;
    int indf = ( amnt / 20 ) % 5;
    mvwprintz( win, p + point( indf, 0 ), f_color, "%c", fsyms[indf] );
    if( verbose ) {
        if( debug_mode || cap == 0 ) {
            mvwprintz( win, p + point( 6, 0 ), f_color, "%d/%d", f_left, cap );
        } else {
            mvwprintz( win, p + point( 6, 0 ), f_color, "%d", f_left * 100 / cap );
            // Unicode character 045 AKA the percent sign.
            wprintz( win, c_light_gray, "%c", 045 );
        }
    }
    if( desc ) {
        wprintz( win, c_light_gray, " - %s", item::nname( fuel_type ) );
    }
    if( verbose ) {
        auto fuel_data = fuel_usages.find( fuel_type );
        int rate = 0;
        std::string units;
        if( fuel_data != fuel_usages.end() ) {
            rate = ccb::domains::vehicles::fuel::consumption_per_hour(
                       veh, fuel_type, fuel_data->second );
            units = _( "mL" );
        }
        if( fuel_type == itype_battery ) {
            rate += ccb::domains::vehicles::power_grid::power_to_energy_bat(
                        veh, veh.net_battery_charge_rate( here, true ), 1_hours );
            units = _( "kJ" );
        }
        if( rate != 0 && cap != 0 ) {
            int tank_use = 0;
            nc_color tank_color = c_light_green;
            std::string tank_goal = _( "full" );
            if( rate > 0 ) {
                tank_use = cap - f_left;
                if( !tank_use ) {
                    return;
                }
            } else {
                if( !f_left ) {
                    return;
                }
                tank_use = f_left;
                tank_color = c_light_red;
                tank_goal = _( "empty" );
            }

            double turns = to_turns<double>( 60_minutes );
            time_duration estimate = time_duration::from_turns( turns * tank_use / std::abs( rate ) );

            if( debug_mode ) {
                wprintz( win, tank_color, _( ", %d %s(%4.2f%%)/hour, %s until %s" ),
                         rate, units, 100.0 * rate / cap, to_string_clipped( estimate ), tank_goal );
            } else {
                wprintz( win, tank_color, _( ", %3.1f%% / hour, %s until %s" ),
                         100.0 * rate / cap, to_string_clipped( estimate ), tank_goal );
            }
        }
    }
}

void vehicle_ui::print_speed_gauge( const vehicle &veh, map &here, const catacurses::window &win,
                                    const point &p, int spacing )
{
    if( spacing < 0 ) {
        spacing = 0;
    }

    const float strain = ccb::domains::vehicles::kinematics::strain( veh, here );
    nc_color col_vel = strain <= 0 ? c_light_blue :
                       ( strain <= 0.2 ? c_yellow :
                         ( strain <= 0.4 ? c_light_red : c_red ) );
    const double t_speed = convert_velocity( veh.cruise_velocity, VU_VEHICLE );
    const double c_speed = convert_velocity( veh.velocity, VU_VEHICLE );
    auto ndigits = []( double value ) {
        return ( value < 0 ? 1 : 0 ) +
               ( value == 0 ? 1 :
                 ( ( value < 1000 && value > -1000 ) ? 3 :
                   static_cast<int>( std::log10( static_cast<double>( std::abs( value ) ) ) ) + 1 ) );
    };
    const std::string type = get_option<std::string>( "USE_METRIC_SPEEDS" );
    int t_offset = ndigits( t_speed );
    int c_offset = ndigits( c_speed );

    mvwprintz( win, p, c_light_green, "%s", three_digit_display( t_speed ) );
    mvwprintz( win, p + point( t_offset + spacing, 0 ), c_light_gray, "<" );
    mvwprintz( win, p + point( t_offset + 1 + 2 * spacing, 0 ), col_vel, "%s",
               three_digit_display( c_speed ) );
    mvwprintz( win, p + point( t_offset + c_offset + 1 + 3 * spacing, 0 ), c_light_gray, type );
}
