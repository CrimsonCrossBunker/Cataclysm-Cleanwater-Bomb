#include "domains/systems/display.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <type_traits>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/character/bodygraph.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "domains/game/init.h"
#include "domains/systems/display_internal.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/widget.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"


static const itype_id fuel_type_battery( "battery" );
static const itype_id fuel_type_muscle( "muscle" );

disp_overmap_cache::disp_overmap_cache()
{
    _center = tripoint_abs_omt::invalid;
    _mission = tripoint_abs_omt::invalid;
    _width = 0;
}

namespace
{
struct OvermapWidgetCacheSlot {
    std::unique_ptr<disp_overmap_cache> cache;
    std::uint64_t epoch = 0;
};

std::atomic<std::uint64_t> overmap_cache_epoch{ 1 };

disp_overmap_cache &world_overmap_cache( const ccb::sim::WorldRuntime &wr )
{
    std::shared_ptr<OvermapWidgetCacheSlot> entry =
        std::static_pointer_cast<OvermapWidgetCacheSlot>(
            wr.get_or_init_cache_slot( ccb::sim::WorldDomainSlot::display_overmap_cache,
    []() -> std::shared_ptr<void> {
        return std::make_shared<OvermapWidgetCacheSlot>();
    } ) );
    const std::uint64_t current_epoch = overmap_cache_epoch.load( std::memory_order_acquire );
    if( !entry->cache || entry->epoch != current_epoch ) {
        entry->cache = std::make_unique<disp_overmap_cache>();
        entry->epoch = current_epoch;
    }
    return *entry->cache;
}
} // namespace

void display::invalidate_overmap_cache()
{
    overmap_cache_epoch.fetch_add( 1, std::memory_order_release );
}

namespace
{
std::string format_vehicle_drivetrain_status( const vehicle &veh )
{
    if( !veh.uses_road_transmission() ) {
        return {};
    }
    const std::string gear = veh.transmission_gear == 0 ? "N" :
                             veh.velocity < 0 ? "R" : std::to_string( veh.transmission_gear );
    int rpm = 0;
    for( const int p : veh.engines ) {
        const vehicle_part &vp = veh.part( p );
        if( ccb::domains::vehicles::fuel::is_engine_on( veh, vp ) ) {
            rpm = std::max( rpm, static_cast<int>( veh.engine_rpm( vp ) ) );
        }
    }
    return string_format( " %s%s %d rpm", veh.transmission().type, gear, rpm );
}
} // namespace

std::string display::vehicle_azimuth_text( const Character &u )
{
    vehicle *veh = display::vehicle_driven( u );
    if( veh ) {
        return veh->face.to_string_azimuth_from_north();
    }
    return "";
}

std::pair<std::string, nc_color> display::vehicle_cruise_text_color( const Character &u )
{
    // Defaults in case no vehicle is found
    std::string vel_text;
    nc_color vel_color = c_light_gray;

    ccb::sim::WorldRuntime *const wr = u.world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return std::make_pair( vel_text, vel_color );
    }
    map &here = wr->current_map();

    // Show target velocity and current velocity, with units.
    // For example:
    //     25 < 10 mph : accelerating towards 25 mph
    //     25 < 25 mph : cruising at 25 mph
    //     10 < 25 mph : decelerating toward 10
    // Text color indicates how much the engine is straining beyond its safe velocity.
    vehicle *veh = display::vehicle_driven( u );
    if( veh ) {
        const double target = convert_velocity( veh->cruise_velocity, VU_VEHICLE );
        const double current = convert_velocity( veh->velocity, VU_VEHICLE );
        vel_text = string_format( "%s < %s %s", three_digit_display( target ),
                                  three_digit_display( current ), velocity_units( VU_VEHICLE ) );
        vel_text += format_vehicle_drivetrain_status( *veh );

        const float strain = ccb::domains::vehicles::kinematics::strain( *( veh ),  here );
        if( strain <= 0 ) {
            vel_color = c_light_blue;
        } else if( strain <= 0.2 ) {
            vel_color = c_yellow;
        } else if( strain <= 0.4 ) {
            vel_color = c_light_red;
        } else {
            vel_color = c_red;
        }
    }
    return std::make_pair( vel_text, vel_color );
}

std::pair<std::string, nc_color> display::vehicle_fuel_percent_text_color( const Character &u )
{
    // Defaults in case no vehicle is found
    std::string fuel_text;
    nc_color fuel_color = c_light_gray;

    ccb::sim::WorldRuntime *const wr = u.world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return std::make_pair( fuel_text, fuel_color );
    }
    map &here = wr->current_map();

    vehicle *veh = display::vehicle_driven( u );
    if( veh ) {
        itype_id fuel_type = itype_id::NULL_ID();
        // FIXME: Move this to a vehicle helper function like get_active_engine
        for( const int p : veh->engines ) {
            const vehicle_part &vp = veh->part( p );
            if( ccb::domains::vehicles::fuel::is_engine_on( *( veh ),  vp )
                && !ccb::domains::vehicles::fuel::is_perpetual_type( *( veh ),  vp )
                && !ccb::domains::vehicles::fuel::is_engine_type( *( veh ),  vp, fuel_type_battery )
                && !ccb::domains::vehicles::fuel::is_engine_type( *( veh ),  vp, fuel_type_muscle ) ) {
                // Get the fuel type of the first engine that is turned on
                fuel_type = vp.fuel_current();
            }
        }
        int max_fuel = veh->fuel_capacity( here, fuel_type );
        int cur_fuel = veh->fuel_left( here, fuel_type );
        if( max_fuel != 0 ) {
            int percent = cur_fuel * 100 / max_fuel;
            // Simple percent indicator, yellow under 25%, red under 10%
            fuel_text = string_format( "%d %%", percent );
            fuel_color = percent < 10 ? c_red : ( percent < 25 ? c_yellow : c_green );
        }
    }

    return std::make_pair( fuel_text, fuel_color );
}

std::pair<std::string, nc_color> display::vehicle_battery_percent_text_color( const Character &u )
{
    // Defaults in case no vehicle is found
    std::string battery_text;
    nc_color battery_color = c_light_gray;

    ccb::sim::WorldRuntime *const wr = u.world();
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return std::make_pair( battery_text, battery_color );
    }
    map &here = wr->current_map();

    const vehicle *veh = vehicle_driven( u );
    if( veh ) {
        const int max_battery = veh->fuel_capacity( here, fuel_type_battery );
        const int cur_battery = veh->fuel_left( here, fuel_type_battery );
        if( max_battery != 0 ) {
            int percent = cur_battery * 100 / max_battery;
            // Simple percent indicator, yellow under 25%, red under 10%
            battery_text = string_format( "%d %%", percent );
            battery_color = percent < 10 ? c_red : ( percent < 25 ? c_yellow : c_green );
        }
    }

    return std::make_pair( battery_text, battery_color );
}

// Single-letter move mode (W, R, C, P)
std::pair<std::string, nc_color> display::move_mode_letter_color( const Character &u )
{
    const std::string mm_text = std::string( 1, u.current_movement_mode()->panel_letter() );
    const nc_color mm_color = u.current_movement_mode()->panel_color();
    return std::make_pair( mm_text, mm_color );
}

// Movement counter and mode letter, like "50(R)" or "100(W)"
std::pair<std::string, nc_color> display::move_count_and_mode_text_color( const Character &u )
{
    std::pair<std::string, nc_color> mode_pair = display::move_mode_letter_color( u );
    std::string count_and_mode = string_format( "%d(%s)", ccb::domains::character::movecounter( u ),
                                 mode_pair.first );
    return std::make_pair( count_and_mode, mode_pair.second );
}

// Weight carried, relative to capacity, in %, like "90%".
std::pair<std::string, nc_color> display::carry_weight_text_color( const Character &u )
{
    int carry_wt;

    if( u.weight_capacity() > 0_gram ) {
        carry_wt = ( 100 * u.weight_carried() ) / u.weight_capacity();
    } else {
        carry_wt = 100;
    }

    std::string weight_text = string_format( "%d%%", carry_wt );

    nc_color weight_color = c_green;
    if( carry_wt > 100 ) {
        weight_color = c_white_red;
    } else if( carry_wt > 75 ) {
        weight_color = c_light_red;
    } else if( carry_wt > 50 ) {
        weight_color = c_yellow;
    } else if( carry_wt > 25 ) {
        weight_color = c_light_green;
    } else {
        weight_color = c_green;
    }

    return std::make_pair( weight_text, weight_color );
}

// Weight carried, formatted as "current/max" in kg
std::pair<std::string, nc_color> display::carry_weight_value_color( const Character &ava )
{
    float carry_wt = convert_weight( ava.weight_carried() );
    float max_wt = convert_weight( ava.weight_capacity() );

    // Create a string showing "current_weight / max_weight"
    std::string weight_text = string_format( "%.1f/%.1f %s", carry_wt, max_wt, weight_units() );

    // Set the color based on carry weight
    nc_color weight_color = c_green;  // Default color

    if( max_wt > 0 ) {
        if( carry_wt > max_wt ) {
            weight_color = c_red;  // Exceeds capacity
        } else if( carry_wt > 0.75 * max_wt ) {
            weight_color = c_light_red;  // Approaching capacity (75%)
        } else if( carry_wt > 0.5 * max_wt ) {
            weight_color = c_yellow;  // At half capacity (50%)
        } else if( carry_wt > 0.25 * max_wt ) {
            weight_color = c_light_green;  // Below half capacity (25%)
        } else {
            weight_color = c_green;  // Light load
        }
    }

    return std::make_pair( weight_text, weight_color );
}

std::pair<std::string, nc_color> display::overmap_note_symbol_color( std::string_view
        note_text )
{
    std::string ter_sym = "N";
    nc_color ter_color = c_yellow;

    // Parse note text for : (symbol) and ; (color) separators
    int symbolIndex = note_text.find( ':' );
    int colorIndex = note_text.find( ';' );

    bool symbolFirst = symbolIndex < colorIndex;

    // Both color and symbol
    if( colorIndex > -1 && symbolIndex > -1 ) {
        if( symbolFirst ) {
            if( colorIndex > 4 ) {
                colorIndex = -1;
            }
            if( symbolIndex > 1 ) {
                symbolIndex = -1;
                colorIndex = -1;
            }
        } else {
            if( symbolIndex > 4 ) {
                symbolIndex = -1;
            }
            if( colorIndex > 2 ) {
                colorIndex = -1;
            }
        }
    } else if( colorIndex > 2 ) {
        colorIndex = -1;
    } else if( symbolIndex > 1 ) {
        symbolIndex = -1;
    }

    if( symbolIndex > -1 ) {
        int symbolStart = 0;
        if( colorIndex > -1 && !symbolFirst ) {
            symbolStart = colorIndex + 1;
        }
        ter_sym = note_text.substr( symbolStart, symbolIndex - symbolStart );
    }

    if( colorIndex > -1 ) {

        int colorStart = 0;

        if( symbolIndex > -1 && symbolFirst ) {
            colorStart = symbolIndex + 1;
        }

        std::string_view sym = note_text.substr( colorStart, colorIndex - colorStart );

        if( sym.length() == 2 ) {
            if( sym == "br" ) {
                ter_color = c_brown;
            } else if( sym == "lg" ) {
                ter_color = c_light_gray;
            } else if( sym == "dg" ) {
                ter_color = c_dark_gray;
            }
        } else {
            char colorID = sym[0];
            if( colorID == 'r' ) {
                ter_color = c_light_red;
            } else if( colorID == 'R' ) {
                ter_color = c_red;
            } else if( colorID == 'g' ) {
                ter_color = c_light_green;
            } else if( colorID == 'G' ) {
                ter_color = c_green;
            } else if( colorID == 'b' ) {
                ter_color = c_light_blue;
            } else if( colorID == 'B' ) {
                ter_color = c_blue;
            } else if( colorID == 'W' ) {
                ter_color = c_white;
            } else if( colorID == 'C' ) {
                ter_color = c_cyan;
            } else if( colorID == 'c' ) {
                ter_color = c_light_cyan;
            } else if( colorID == 'P' ) {
                ter_color = c_pink;
            } else if( colorID == 'm' ) {
                ter_color = c_magenta;
            }
        }
    }
    return std::make_pair( ter_sym, ter_color );
}

std::string display::colorized_overmap_text( const Character &u, const int width, const int height )
{
    std::string overmap_text;
    ccb::sim::WorldRuntime *const wr = u.world();
    if( wr == nullptr || wr->active_map_context() == nullptr || wr->overmaps() == nullptr ) {
        return overmap_text;
    }
    map &here = wr->current_map();

    // Map is roughly centered around this point
    const tripoint_abs_omt &center_xyz = u.pos_abs_omt();
    const tripoint_abs_omt &mission_xyz = ccb::domains::character::get_active_mission_target( u );
    disp_overmap_cache &disp_om_cache = world_overmap_cache( *wr );
    // Retrieve cached string instead of constantly rebuilding it
    if( disp_om_cache.is_valid_for( center_xyz, mission_xyz, width ) ) {
        return disp_om_cache.get_val();
    }

    // Figure out extents of the map area, so we know where the edges are
    const int left = -( width / 2 );
    const int right = width + left - 1;
    const int top = -( height / 2 );
    const int bottom = height + top - 1;

    oter_display_options opts( center_xyz,
                               ccb::domains::character::overmap_modified_sight_range(
                                   u, ccb::domains::game::light_level( *wr, u.posz() ) ) );
    opts.showhordes = true;
    if( !mission_xyz.is_invalid() ) {
        opts.mission_target = mission_xyz;
    }
    opts.mission_inbounds = ( mission_xyz.x() >= center_xyz.x() + left &&
                              mission_xyz.x() <= center_xyz.x() + right &&
                              mission_xyz.y() >= center_xyz.y() + top &&
                              mission_xyz.y() <= center_xyz.y() + bottom );
    opts.hilite_pc = true;
    opts.hilite_mission = true;

    // Scan each row of overmap tiles
    overmapbuffer &omb = *wr->overmaps();
    for( int row = top; row <= bottom; row++ ) {
        // Scan across the width of the row
        for( int col = left; col <= right; col++ ) {
            // Is this point along the border of the overmap text area we have to work with?
            // If so, overmap_tile_symbol_color may draw a mission indicator at this point.
            // Get colorized symbol for this point
            const tripoint_abs_omt omt( center_xyz.xy() + point( col, row ), here.get_abs_sub().z() );

            oter_display_args args( omb.seen( omt ) );
            args.edge_tile = ( row == top || row == bottom || col == left || col == right );

            // Append the colorized symbol for this point to the map
            const std::pair<std::string, nc_color> sym_col =
                oter_symbol_and_color( *wr, omt, args, opts );
            overmap_text += colorize( sym_col.first, sym_col.second );
        }
        overmap_text += "\n";
    }

    // Rebuild the cache so we can reuse it if nothing changes
    disp_om_cache.rebuild( center_xyz, mission_xyz, width, overmap_text );

    return overmap_text;
}

std::string display::overmap_position_text( const ccb::sim::WorldRuntime *const world,
        const tripoint_abs_omt &loc, std::optional<double> actual_altitude )
{
    if( !loc.is_invalid() && north_america::elevation_active( world ) ) {
        const double altitude = actual_altitude ? *actual_altitude :
                                north_america::altitude_at( world, loc );
        return string_format( _( "(%d, %d, %.1f m)" ), loc.x(), loc.y(), altitude );
    }
    return loc.to_string();
}

std::string display::current_position_text( const tripoint_abs_omt &loc,
        const ccb::sim::WorldRuntime &rt )
{
    if( const timed_event *e = rt.timed_events()->get( timed_event_type::OVERRIDE_PLACE ) ) {
        return e->string_id;
    }
    overmapbuffer *omb = rt.overmaps();
    if( omb == nullptr ) {
        return {};
    }
    om_vision_level seen = omb->seen( loc );
    return omb->ter( loc )->get_name( seen );
}

// Return (x, y) position of mission target, relative to avatar location, within an overmap of the
// given width and height.
point display::mission_arrow_offset( const Character &you, int width, int height )
{
    // FIXME: Use tripoint for curs
    const point_abs_omt curs = you.pos_abs_omt().xy();
    const tripoint_abs_omt targ = ccb::domains::character::get_active_mission_target( you );
    const point mid( width / 2, height / 2 );

    // If x-coordinates are the same, mission is either due north or due south
    // Use an extreme slope rather than dividing by zero
    double slope = curs.x() == targ.x() ? 1000 :
                   static_cast<double>( targ.y() - curs.y() ) / ( targ.x() - curs.x() );

    if( std::fabs( slope ) > 12 ) {
        // For any near-vertical slope, center the marker
        if( targ.y() > curs.y() ) {
            // Target is due south
            return point( mid.x, height - 1 );
            //mvwputch( w_minimap, point( mid.x + start_x, height - 1 + start_y ), c_red, '*' );
        } else if( targ.y() < curs.y() ) {
            // Target is due north
            return point( mid.x, 1 );
            //mvwputch( w_minimap, point( mid.x + start_x, 1 + start_y ), c_red, '*' );
        } else {
            // Target is right here
            return mid;
        }
    } else {
        // For non-vertical slope, calculate where it intersects the edge of the map
        point arrow( point::north_west );
        if( std::fabs( slope ) >= 1. ) {
            // If target to the north or south, arrow on top or bottom edge of minimap
            if( targ.y() > curs.y() ) {
                arrow.x = static_cast<int>( ( 1. + ( 1. / slope ) ) * mid.x );
                arrow.y = height - 1;
            } else {
                arrow.x = static_cast<int>( ( 1. - ( 1. / slope ) ) * mid.x );
                arrow.y = 0;
            }
            // Clip to left/right edges
            arrow.x = std::max( arrow.x, 0 );
            arrow.x = std::min( arrow.x, width - 1 );
        } else {
            // If target to the east or west, arrow on left or right edge of minimap
            if( targ.x() > curs.x() ) {
                arrow.x = width - 1;
                arrow.y = static_cast<int>( ( 1. + slope ) * mid.y );
            } else {
                arrow.x = 0;
                arrow.y = static_cast<int>( ( 1. - slope ) * mid.y );
            }
            // Clip to top/bottom edges
            arrow.y = std::max( arrow.y, 0 );
            arrow.y = std::min( arrow.y, height - 1 );
        }
        return arrow;
        //mvwputch( w_minimap, arrow + point( start_x, start_y ), c_red, glyph );
    }
}

static std::string get_compass_for_direction( const ccb::sim::WorldRuntime &rt,
        const cardinal_direction dir, int max_width )
{
    const int d = static_cast<int>( dir );
    if( rt.primary_avatar() == nullptr ) {
        return "";
    }
    const monster_visible_info &mon_visible = ccb::domains::character::get_mon_visible( rt.u() );
    std::vector<std::pair<std::string, nc_color>> syms;
    for( const safe_reference<Creature> &entry : mon_visible.unique_types[d] ) {
        if( !entry ) {
            continue;
        }
        switch( static_cast<const npc &>( *entry ).get_attitude() ) {
            case NPCATT_KILL:
                syms.emplace_back( "@", c_red );
                break;
            case NPCATT_FOLLOW:
                syms.emplace_back( "@", c_light_green );
                break;
            default:
                syms.emplace_back( "@", c_pink );
                break;
        }
    }
    for( const std::pair<const mtype *, int> &m : mon_visible.unique_mons[d] ) {
        syms.emplace_back( m.first->sym, m.first->color );
    }

    std::string ret;
    for( int i = 0; i < static_cast<int>( syms.size() ); i++ ) {
        if( i >= max_width - 1 ) {
            ret += colorize( "+", c_white );
            break;
        }
        ret += colorize( syms[i].first, syms[i].second );
    }
    return ret;
}

std::string display::colorized_compass_text( const ccb::sim::WorldRuntime &rt,
        const cardinal_direction dir, int width )
{
    if( dir == cardinal_direction::num_cardinal_directions ) {
        return "";
    }
    return get_compass_for_direction( rt, dir, width );
}

std::string display::colorized_compass_legend_text( const ccb::sim::WorldRuntime &rt, int width,
        int max_height, int &height )
{
    if( rt.primary_avatar() == nullptr ) {
        height = 0;
        return "";
    }
    const monster_visible_info &mon_visible = ccb::domains::character::get_mon_visible( rt.u() );
    std::vector<std::string> names;
    for( const auto &visible : mon_visible.unique_types ) {
        for( const safe_reference<Creature> &entry : visible ) {
            if( !entry ) {
                continue;
            }
            const npc &n = static_cast<const npc &>( *entry );
            std::string name;
            switch( n.get_attitude() ) {
                case NPCATT_KILL:
                    name = colorize( "@", c_red );
                    break;
                case NPCATT_FOLLOW:
                    name = colorize( "@", c_light_green );
                    break;
                default:
                    name = colorize( "@", c_pink );
                    break;
            }
            name = string_format( "%s %s", name, n.get_name() );
            names.emplace_back( name );
        }
    }
    std::map<const mtype *, int> mlist;
    for( const auto &mv : mon_visible.unique_mons ) {
        for( const std::pair<const mtype *, int> &m : mv ) {
            mlist[m.first] += m.second;
        }
    }
    for( const auto &m : mlist ) {
        nc_color danger = c_dark_gray;
        if( m.first->get_total_difficulty() >= 30 ) {
            danger = c_red;
        } else if( m.first->get_total_difficulty() >= 16 ) {
            danger = c_light_red;
        } else if( m.first->get_total_difficulty() >= 8 ) {
            danger = c_white;
        } else if( m.first->agro > 0 ) {
            danger = c_light_gray;
        }
        std::string name = m.second > 1 ? string_format( "%d ", m.second ) : "";
        name += m.first->nname( m.second );
        name = string_format( "%s %s", colorize( m.first->sym, m.first->color ), colorize( name, danger ) );
        names.emplace_back( name );
    }
    return format_widget_multiline( names, max_height, width, height );
}

std::pair<std::string, nc_color> display::snow_depth_text_color( const Character &u )
{
    ccb::sim::WorldRuntime *const wr = u.world();
    if( wr == nullptr || wr->active_map_context() == nullptr || wr->weather() == nullptr ) {
        return { std::string(), c_light_gray };
    }
    const map &here = wr->current_map();
    switch( wr->weather()->get_snow_cover( here, u.pos_bub() ) ) {
        case snow_cover::light:
            return { _( "Light snow" ), c_light_cyan };
        case snow_cover::medium:
            return { _( "Snow" ), c_light_blue };
        case snow_cover::deep:
            return { _( "Deep snow" ), c_white };
        case snow_cover::none:
            return { std::string(), c_light_gray };
    }
    return { std::string(), c_light_gray };
}

std::pair<std::string, nc_color> display::weather_text_color( const Character &u )
{
    if( u.posz() < 0 ) {
        return std::make_pair( _( "Underground" ), c_light_gray );
    } else {
        ccb::sim::WorldRuntime *const wr = u.world();
        if( wr == nullptr || wr->weather() == nullptr ) {
            return std::make_pair( std::string(), c_light_gray );
        }
        weather_manager &weather = *wr->weather();
        std::string weather_text = weather.weather_id->name.translated();
        nc_color weather_color = weather.weather_id->color;
        return std::make_pair( weather_text, weather_color );
    }
}

std::pair<std::string, nc_color> display::wind_text_color( const Character &u )
{
    ccb::sim::WorldRuntime *const wr = u.world();
    if( wr == nullptr || wr->overmaps() == nullptr || wr->weather() == nullptr ) {
        return std::make_pair( std::string(), c_light_gray );
    }
    weather_manager &weather = *wr->weather();
    const map *const here = wr->active_map_context() != nullptr ? &wr->current_map() : nullptr;
    double windpower = get_local_windpower( here, weather.windspeed,
                                            wr->overmaps()->ter( u.pos_abs_omt() ), u.pos_abs(), weather.winddirection,
                                            ccb::domains::game::is_sheltered( *wr, u.pos_bub() ) );

    // Wind descriptor followed by a directional arrow
    const std::string wind_text = get_wind_desc( windpower ) + " " + get_wind_arrow(
                                      weather.winddirection );

    return std::make_pair( wind_text, get_wind_color( windpower ) );
}


