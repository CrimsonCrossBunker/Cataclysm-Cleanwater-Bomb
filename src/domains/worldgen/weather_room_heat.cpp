#include "domains/worldgen/weather.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <unordered_map>
#include <vector>

#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/calendar.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_hvac_climate.h"
#include "domains/vehicles/vehicle_hydronic_boiler.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/weather_gen.h"
#include "sim/world/world_runtime.h"

static const field_type_str_id field_fd_fire( "fd_fire" );
static const furn_str_id furn_f_brazier( "f_brazier" );
static const furn_str_id furn_f_makeshift_brazier( "f_makeshift_brazier" );
static const furn_str_id furn_f_woodstove( "f_woodstove" );

namespace
{

constexpr int room_heat_radius = 18;
constexpr std::array<point, 4> cardinal_steps{ point::north, point::east,
              point::south, point::west };

double room_heat_retention( const map &here, const tripoint_bub_ms &location, double wind )
{
    constexpr int sample_radius = 6;
    int openings = 0;
    double wall_loss = 0;
    for( const point &direction : cardinal_steps ) {
        double side_loss = 0.20;
        for( int distance = 1; distance <= sample_radius; ++distance ) {
            const tripoint_bub_ms boundary = location + direction * distance;
            if( !here.inbounds( boundary ) ) {
                break;
            }
            const ter_t &surface = here.ter( boundary ).obj();
            if( surface.movecost == 0 ) {
                if( surface.has_flag( "WINDOW" ) ) {
                    side_loss = 0.32;
                } else if( surface.has_flag( "DOOR" ) ) {
                    side_loss = 0.20;
                } else if( surface.has_flag( "WALL" ) ) {
                    side_loss = 0.07;
                }
                break;
            }
            if( here.is_outside( boundary ) ||
                ( ( surface.has_flag( "WINDOW" ) || surface.has_flag( "DOOR" ) ) &&
                  here.is_outside( boundary + direction ) ) ) {
                side_loss = 0;
                ++openings;
                break;
            }
        }
        wall_loss += side_loss;
    }
    return indoor_heat_retention( wall_loss, openings, wind );
}

bool world_sim_active( const ccb::sim::WorldRuntime *wr )
{
    return wr != nullptr && wr->sim_world() != nullptr &&
           !wr->sim_world()->new_game && !wr->sim_world()->swapping_dimensions;
}

dimension_id resolve_dimension( const ccb::sim::WorldRuntime *wr )
{
    return wr != nullptr ? ccb::domains::game::get_dimension_prefix( *wr ) : dimension_id::NULL_ID();
}

double tile_fire_watts( const map &here, const tripoint_bub_ms &p, const field_type_id &fire )
{
    const int intensity = here.get_field_intensity( p, fire );
    if( intensity <= 0 || has_wood_boiler( here, p ) ) {
        return 0.0;
    }
    const furn_id fixture = here.furn( p );
    // Delivered heat in watts per intensity level. A vented open hearth
    // heats the room less efficiently than a closed wood stove.
    const double output = fixture == furn_f_woodstove.id() ? 2400 :
                          fixture == furn_f_brazier.id() ? 1700 :
                          fixture == furn_f_makeshift_brazier.id() ? 800 :
                          here.has_flag( ter_furn_flag::TFLAG_FIRE_CONTAINER, p ) ? 1100 : 1500;
    return output * intensity;
}

} // namespace

struct weather_room_heat_ops {
    static void decay_previous_layer( weather_manager::room_heat_layer &previous,
                                      const time_point now ) {
        if( previous.sampled_at > now ) {
            previous.assignments.clear();
            previous.rooms.clear();
            return;
        }
        const double elapsed = to_seconds<double>( now - previous.sampled_at );
        const double heated_for = std::min( elapsed, 60.0 );
        for( weather_manager::room_heat &room : previous.rooms ) {
            // On a time skip, only credit one sampling interval of unattended burning.
            room.excess = room.equilibrium + ( room.excess - room.equilibrium ) *
                          std::exp( -heated_for / room.time_constant );
            room.excess *= std::exp( -( elapsed - heated_for ) / room.time_constant );
        }
    }

    static std::unordered_map<tripoint_bub_ms, double> collect_appliance_heat(
        weather_manager &weather, map &here, const tripoint_bub_ms &center,
        const weather_manager::room_heat_layer &previous ) {
        std::unordered_map<tripoint_bub_ms, double> appliance_heat;
        const level_cache *const lc = here.get_cache_lazy( center.z() );
        if( lc == nullptr || lc->vehicle_list.empty() ) {
            return appliance_heat;
        }
        for( vehicle *const veh : lc->vehicle_list ) {
            if( veh == nullptr || !veh->is_appliance() ) {
                continue;
            }
            for( const vpart_reference &part : veh->get_all_parts() ) {
                if( !is_room_heat_source( part ) ) {
                    continue;
                }
                const tripoint_bub_ms p = part.pos_bub( here );
                if( p.z() != center.z() ||
                    square_dist( p.xy(), center.xy() ) > room_heat_radius ||
                    !is_hvac_indoors( here, p ) ) {
                    continue;
                }
                const auto old = previous.assignments.find( here.get_abs( p ) );
                const double residual = old == previous.assignments.end() ? 0.0 :
                                        previous.rooms[old->second].excess;
                const double ambient_c = units::to_celsius( weather.ambient_temperature_at( here, p ) );
                const double base_c = weather.sheltered_temperature( here, p, center, ambient_c );
                const double output = room_appliance_watts( here, part, ambient_c, base_c + residual );
                if( output != 0 ) {
                    appliance_heat[p] += output;
                }
            }
        }
        return appliance_heat;
    }

    static void step_neighbor(
        const map &here, const tripoint_bub_ms &center, const point &step,
        const tripoint_bub_ms &p, int windspeed, std::size_t room_id,
        weather_manager::room_heat_layer &layer, std::vector<tripoint_bub_ms> &tiles,
        double &losses ) {
        const tripoint_bub_ms next = p + step;
        if( !here.inbounds( next ) ) {
            losses += 20;
            return;
        }
        const ter_t &terrain = here.ter( next ).obj();
        if( terrain.movecost == 0 ) {
            const bool exterior = here.is_outside( next + step );
            const double exterior_loss = terrain.has_flag( ter_furn_flag::TFLAG_WINDOW ) ? 4.0 :
                                         terrain.has_flag( ter_furn_flag::TFLAG_DOOR ) ? 3.0 : 1.5;
            losses += exterior ? exterior_loss : 0.5;
            return;
        }
        if( !is_hvac_indoors( here, next ) ) {
            losses += 35 + 3 * windspeed;
            return;
        }
        if( square_dist( next.xy(), center.xy() ) > room_heat_radius ) {
            losses += 2.5;
            return;
        }
        if( layer.assignments.emplace( here.get_abs( next ), room_id ).second ) {
            tiles.push_back( next );
        }
    }

    static void add_room(
        const map &here, const tripoint_bub_ms &center, const tripoint_bub_ms &start,
        int windspeed, const weather_manager::room_heat_layer &previous,
        const std::unordered_map<tripoint_bub_ms, double> &appliance_heat,
        weather_manager::room_heat_layer &layer ) {
        if( square_dist( start.xy(), center.xy() ) > room_heat_radius ||
            !is_hvac_indoors( here, start ) || here.ter( start )->movecost == 0 ) {
            return;
        }
        const std::size_t room_id = layer.rooms.size();
        if( !layer.assignments.emplace( here.get_abs( start ), room_id ).second ) {
            return;
        }
        const field_type_id fire = field_fd_fire.id();
        std::vector<tripoint_bub_ms> tiles{ start };
        double retained = 0;
        double losses = 0;
        double watts = 0;
        for( std::size_t i = 0; i < tiles.size(); ++i ) {
            const tripoint_bub_ms p = tiles[i];
            const auto old = previous.assignments.find( here.get_abs( p ) );
            if( old != previous.assignments.end() ) {
                retained += previous.rooms[old->second].excess;
            }
            const auto appliance = appliance_heat.find( p );
            if( appliance != appliance_heat.end() ) {
                watts += appliance->second;
            }
            watts += tile_fire_watts( here, p, fire );
            for( const point &step : cardinal_steps ) {
                step_neighbor( here, center, step, p, windspeed, room_id, layer, tiles, losses );
            }
        }
        // Allow for floor and ceiling losses plus background infiltration per square metre.
        // Exterior walls, windows and open paths are accounted for separately above.
        const double area = tiles.size();
        const double conductance = 0.85 * area + losses;
        layer.rooms.push_back( { retained / area, std::clamp( watts / conductance, -25.0, 65.0 ),
                                 12'000 * area / conductance } );
    }
};

void weather_manager::reset_room_heat()
{
    heated_rooms.clear();
    heat_dimension.reset();
}

void weather_manager::update_room_heat( map &here, const tripoint_bub_ms &player )
{
    const ccb::sim::WorldRuntime *const wr = world();
    if( !world_sim_active( wr ) ) {
        return;
    }
    const dimension_id dimension = resolve_dimension( wr );
    if( heat_dimension != dimension ) {
        heated_rooms.clear();
        heat_dimension = dimension;
    }
    for( auto it = heated_rooms.begin(); it != heated_rooms.end(); ) {
        if( std::abs( it->first - player.z() ) > 1 ) {
            it = heated_rooms.erase( it );
        } else {
            ++it;
        }
    }
    const time_point now = calendar::now( wr );
    const tripoint_abs_ms observer = here.get_abs( player );
    const int minute = to_minutes<int>( now - calendar::turn_zero );
    bool sampled = false;
    for( int z = player.z() - 1; z <= player.z() + 1; ++z ) {
        const tripoint_bub_ms center( player.xy(), z );
        if( !here.inbounds( center ) || !here.has_loaded_submap( center ) ) {
            continue;
        }
        const auto found = heated_rooms.find( z );
        if( found != heated_rooms.end() && now >= found->second.sampled_at &&
            to_minutes<int>( found->second.sampled_at - calendar::turn_zero ) == minute &&
            square_dist( observer.xy(), found->second.origin.xy() ) < 5 ) {
            continue;
        }
        sample_room_heat( here, center );
        sampled = true;
    }
    if( sampled ) {
        temperature_cache.clear();
    }
}

units::temperature_delta weather_manager::get_room_heat( const tripoint_abs_ms &location ) const
{
    if( heat_dimension != resolve_dimension( world() ) ) {
        return units::from_kelvin_delta( 0 );
    }
    const auto found = heated_rooms.find( location.z() );
    if( found == heated_rooms.end() ) {
        return units::from_kelvin_delta( 0 );
    }
    const room_heat_layer &layer = found->second;
    const auto assignment = layer.assignments.find( location );
    return units::from_kelvin_delta( assignment == layer.assignments.end() ? 0.0 :
                                     layer.rooms[assignment->second].excess );
}

void weather_manager::sample_room_heat( map &here, const tripoint_bub_ms &center )
{
    const time_point now = calendar::now( world() );
    const tripoint_abs_ms observer = here.get_abs( center );
    room_heat_layer &layer = heated_rooms[center.z()];
    room_heat_layer previous = std::move( layer );
    layer = { observer, now, {}, {} };
    weather_room_heat_ops::decay_previous_layer( previous, now );

    const std::unordered_map<tripoint_bub_ms, double> appliance_heat =
        weather_room_heat_ops::collect_appliance_heat( *this, here, center, previous );
    const field_type_id fire = field_fd_fire.id();
    const bool has_residual = std::any_of( previous.rooms.begin(), previous.rooms.end(),
    []( const room_heat & room ) {
        return std::abs( room.excess ) >= 0.05;
    } );
    for( const tripoint_bub_ms &p : here.points_in_radius( center, room_heat_radius ) ) {
        if( !here.inbounds( p ) ) {
            continue;
        }
        const tripoint_abs_ms absolute = here.get_abs( p );
        if( layer.assignments.count( absolute ) ) {
            continue;
        }
        const auto old = has_residual ? previous.assignments.find( absolute ) : previous.assignments.end();
        if( ( old != previous.assignments.end() &&
              std::abs( previous.rooms[old->second].excess ) >= 0.05 ) ||
            appliance_heat.count( p ) || here.get_field_intensity( p, fire ) > 0 ) {
            weather_room_heat_ops::add_room( here, center, p, windspeed, previous, appliance_heat, layer );
        }
    }
}

units::temperature weather_manager::ambient_temperature_at(
    const map &here, const tripoint_bub_ms &location ) const
{
    if( forced_temperature ) {
        return *forced_temperature;
    }
    units::temperature temp = location.z() < 0 ?
                              get_area_temperature( project_to<coords::omt>( here.get_abs( location ) ) ) :
                              temperature;
    const ccb::sim::WorldRuntime *const wr = world();
    if( world_sim_active( wr ) && location.z() >= 0 && here.inbounds( location ) &&
        north_america::elevation_active( wr ) ) {
        const double current = north_america::altitude_at( here, location );
        const double sampled = north_america::altitude_at( wr, weather_precise->location );
        temp += units::from_kelvin_delta( north_america::temperature_delta_at_height( current, sampled ) );
    }
    return temp;
}

double weather_manager::sheltered_temperature(
    const map &here, const tripoint_bub_ms &location,
    const tripoint_bub_ms &observer, double ambient_c )
{
    if( forced_temperature || location.z() < 0 ) {
        return ambient_c;
    }
    const ccb::sim::WorldRuntime *const wr = world();
    const time_point now = calendar::now( wr );
    const time_point midnight = now - time_past_midnight( now );
    if( !indoor_reference_time || now < *indoor_reference_time ||
        *indoor_reference_time < midnight || now - *indoor_reference_time >= 30_minutes ) {
        const weather_generator &generator = get_cur_weather_gen();
        const tripoint_abs_ms origin = here.get_abs( observer );
        const unsigned int seed = wr != nullptr ? ccb::domains::game::get_seed( *wr ) : 0U;
        double mean_c = 0;
        for( int hours = 2; hours < 24; hours += 4 ) {
            mean_c += units::to_celsius( generator.get_weather_temperature(
                                             origin, midnight + hours * 1_hours, seed, nullptr, wr ) ) / 6;
        }
        indoor_reference_temperature = units::from_celsius( mean_c );
        indoor_reference_time = now;
    }
    const double retention = room_heat_retention( here, location, windspeed );
    return ambient_c * ( 1 - retention ) + units::to_celsius( indoor_reference_temperature ) *
           retention;
}
