#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_drivetrain.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <queue>
#include <set>
#include <utility>
#include <vector>

#include "item.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/itype.h"
#include "domains/items/material.h"
#include "domains/map/mapdata.h"
#include "domains/systems/debug.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "sim/world/world_runtime.h"

namespace
{

const vpart_id vpart_axle_differential( "axle_differential" );
const vpart_id vpart_drive_shaft( "drive_shaft" );
const vpart_id vpart_transfer_case( "transfer_case" );

constexpr double city_speed_mps = 40.0 / 3.6;
constexpr double highway_speed_mps = 90.0 / 3.6;
constexpr double city_start_acceleration = 0.055;
constexpr double city_distance_share = 0.55;

constexpr double combined_road_cycle( double city, double highway )
{
    return city_distance_share * city + ( 1.0 - city_distance_share ) * highway;
}

double uncalibrated_liquid_fuel_input_w( const vpart_info &data, double shaft_w, double speed_mps )
{
    const vpslot_engine &engine = *data.engine_info;
    const double rated = std::max( 1.0, static_cast<double>( units::to_watt( data.power ) ) );
    const double pressure = std::clamp( shaft_w / rated, 0.0, 1.0 );
    const bool diesel = data.has_flag( "E_DIESEL_FUEL" );
    const double input = units::to_watt( data.energy_consumption );
    const double peak = input > 0 ? std::clamp( rated / input, 0.18, 0.46 ) :
                        diesel ? 0.39 : 0.30;
    if( engine.turbine ) {
        return shaft_w / ( peak * ( 0.65 + 0.35 * pressure ) ) + rated * 0.12;
    }
    const double displacement = engine.displacement_ml > 0 ? engine.displacement_ml / 1000.0 :
                                rated / ( diesel ? 45000.0 : 60000.0 );
    const int rated_rpm = engine.rated_rpm > 0 ? engine.rated_rpm : diesel ? 3000 : 5800;
    const double idle_rpm = std::min( 800.0, rated_rpm * 0.3 );
    const double rpm = idle_rpm + ( rated_rpm - idle_rpm ) *
                       std::clamp( pressure * 0.75 + speed_mps / 95.0, 0.0, 1.0 );
    const double loss = displacement * rpm * ( diesel ? 0.75 : 1.25 );
    const double efficiency = peak * ( 0.65 + 0.35 * std::min( 1.0, pressure * 2.5 ) );
    return ( shaft_w + loss ) / efficiency;
}

std::set<int> collect_local_engine_axles( const vehicle &veh, const std::set<int> &axles )
{
    std::set<int> local_axles;
    for( const int p : veh.engines ) {
        const vehicle_part &source = veh.parts[p];
        if( source.has_flag( vp_flag::carried_flag ) || !source.is_available() ||
            ( veh.engine_on && !ccb::domains::vehicles::fuel::is_engine_on( veh, source ) ) ) {
            continue;
        }
        int local_axle = *axles.begin();
        for( const int axle : axles ) {
            if( std::abs( axle - source.mount.x() ) < std::abs( local_axle - source.mount.x() ) ) {
                local_axle = axle;
            }
        }
        local_axles.insert( local_axle );
    }
    return local_axles;
}

struct exhaust_graph_inputs {
    std::vector<int> sources;
    std::vector<int> frames;
    std::vector<int> outlets;
    bool motorcycle = false;
};

exhaust_graph_inputs collect_exhaust_inputs( vehicle &veh, map &here )
{
    exhaust_graph_inputs in;
    for( const int engine : veh.engines ) {
        if( veh.parts[engine].mount_level == 0 &&
            ccb::domains::vehicles::fuel::is_engine_type_combustion( veh, veh.parts[engine] ) &&
            !veh.parts[engine].is_fake && !veh.parts[engine].has_flag( vp_flag::carried_flag ) ) {
            in.sources.push_back( engine );
        }
    }
    if( in.sources.empty() ) {
        return in;
    }
    for( int i = 0; i < veh.part_count(); ++i ) {
        const vehicle_part &vp = veh.parts[i];
        if( !vp.removed && !vp.is_fake && vp.mount_level == 0 &&
            !vp.has_flag( vp_flag::carried_flag ) && !vp.info().has_flag( "PROTRUSION" ) &&
            vp.info().location == ccb::internal::vehicle_split::vpart_location_structure ) {
            in.frames.push_back( i );
        }
    }
    if( in.frames.empty() ) {
        return in;
    }
    in.motorcycle = veh.wheelcache.size() == 2 &&
                    veh.parts[veh.wheelcache.front()].mount.y() ==
                    veh.parts[veh.wheelcache.back()].mount.y();
    for( const int muffler : veh.mufflers ) {
        if( veh.parts[muffler].mount_level == 0 && !veh.parts[muffler].is_fake ) {
            in.outlets.push_back( muffler );
        }
    }
    if( in.outlets.empty() ) {
        const int engine_y = veh.parts[in.sources.front()].mount.y();
        const int rear = *std::min_element( in.frames.begin(), in.frames.end(), [&]( int a, int b ) {
            const point_rel_ms &pa = veh.parts[a].mount;
            const point_rel_ms &pb = veh.parts[b].mount;
            return pa.x() != pb.x() ? pa.x() < pb.x() :
                   std::abs( pa.y() - engine_y ) < std::abs( pb.y() - engine_y );
        } );
        const int installed = ccb::domains::vehicles::topology::install_part(
                                  veh, here, veh.parts[rear].mount_pos3(),
                                  vpart_id( in.motorcycle ? "muffler_motorcycle" : "muffler" ) );
        if( installed < 0 ) {
            debugmsg( "Cannot install exhaust outlet in prototype %s", veh.name );
            return in;
        }
        in.outlets.push_back( installed );
    }
    return in;
}

void bfs_exhaust_route( const vehicle &veh, const exhaust_graph_inputs &in,
                        const std::vector<std::vector<int>> &neighbors,
                        std::set<int> &route, std::map<int, int> &onward, bool &short_sections )
{
    for( const int engine : in.sources ) {
        int start = -1;
        for( size_t i = 0; i < in.frames.size(); ++i ) {
            if( veh.parts[in.frames[i]].mount == veh.parts[engine].mount ) {
                start = static_cast<int>( i );
                break;
            }
        }
        if( start < 0 ) {
            continue;
        }
        std::vector<int> parent( in.frames.size(), -1 );
        std::queue<int> pending;
        parent[start] = start;
        pending.push( start );
        while( !pending.empty() ) {
            const int current = pending.front();
            pending.pop();
            for( const int next : neighbors[current] ) {
                if( parent[next] < 0 ) {
                    parent[next] = current;
                    pending.push( next );
                }
            }
        }
        for( const int outlet : in.outlets ) {
            for( size_t i = 0; i < in.frames.size(); ++i ) {
                if( veh.parts[in.frames[i]].mount != veh.parts[outlet].mount || parent[i] < 0 ) {
                    continue;
                }
                int current = static_cast<int>( i );
                route.insert( current );
                while( current != start ) {
                    const int previous = parent[current];
                    const point_rel_ms delta =
                        veh.parts[in.frames[current]].mount - veh.parts[in.frames[previous]].mount;
                    short_sections = short_sections &&
                                     std::abs( delta.x() ) + std::abs( delta.y() ) <= 4;
                    onward.emplace( previous, current );
                    route.insert( previous );
                    current = previous;
                }
                break;
            }
        }
    }
}

} // namespace

namespace ccb::domains::vehicles::drivetrain
{

bool uses_liquid_fuel_model( const vehicle_part &part )
{
    return part.info().engine_info && part.info().has_flag( "E_COMBUSTION" ) &&
           !part.fuel_current().is_null() && item( part.fuel_current() ).made_of( phase_id::LIQUID );
}

double liquid_fuel_input_w( const vehicle_part &part, double shaft_w, double speed_mps, bool road )
{
    const vpart_info &data = part.info();
    const double input = uncalibrated_liquid_fuel_input_w( data, shaft_w, speed_mps );
    const auto &economy = data.engine_info->typical_fuel_economy;
    if( !road || !economy || data.fuel_type.is_null() || !data.fuel_type.is_valid() ) {
        return input;
    }
    const double energy_per_litre = units::to_joule(
                                        item::find_type( data.fuel_type )->get_base_material().get_fuel_data().energy );
    if( energy_per_litre <= 0.0 ) {
        return input;
    }
    const double mass = economy->mass_kg;
    const double rolling_force = mass * accel_g * 0.012;
    const double drag_area = std::clamp( 0.70 * std::sqrt( mass / 1600.0 ), 0.40, 6.0 );
    const double rated = units::to_watt( data.power );
    const auto reference_cycle = [&]( double speed, double start_acceleration ) {
        const double aero_force = 0.5 * 1.225 * drag_area * speed * speed;
        const double shaft = ( rolling_force + aero_force + mass * start_acceleration ) * speed;
        return uncalibrated_liquid_fuel_input_w( data, std::clamp( shaft, 0.0, std::max( rated, 0.0 ) ),
                speed ) * 100000.0 / speed;
    };
    const double energy_per_100km = combined_road_cycle(
                                        reference_cycle( city_speed_mps, city_start_acceleration ),
                                        reference_cycle( highway_speed_mps, 0.0 ) );
    return input * ( economy->litres_per_100km * energy_per_litre / energy_per_100km );
}

double compute_driven_wheel_radius( const vehicle &veh )
{
    return veh.driven_wheel_radius();
}

double compute_tire_grip( const vehicle &veh, map &here, bool driven_only )
{
    return veh.tire_grip( here, driven_only );
}

std::vector<int> collect_driven_wheels( const vehicle &veh )
{
    return veh.driven_wheels();
}

std::string detect_drive_layout( const vehicle &veh )
{
    return veh.drive_layout();
}

double compute_driveline_efficiency( const vehicle &veh )
{
    return veh.driveline_efficiency();
}

double compute_driven_axle_load( const vehicle &veh, map &here, double acceleration )
{
    return veh.driven_axle_load( here, acceleration );
}

std::optional<double> compute_combined_liquid_fuel_consumption( const vehicle &veh, map &here )
{
    return veh.combined_liquid_fuel_consumption( here );
}

double compute_propulsion_power_w( const vehicle &veh, map &here, double speed_mps,
                                   bool afloat, bool flying )
{
    return veh.propulsion_power_w( here, speed_mps, afloat, flying );
}

} // namespace ccb::domains::vehicles::drivetrain

units::power vehicle::wheel_power( map &here, bool fueled, bool safe ) const
{
    if( tags.count( "DRIVELINE_REQUIRED" ) && driven_wheels().empty() ) {
        return 0_W;
    }
    const int gearbox_part = transmission_part();
    if( uses_road_transmission() &&
        ( ( gearbox_part < 0 && tags.count( "TRANSMISSION_REQUIRED" ) ) ||
          ( gearbox_part >= 0 && !parts[gearbox_part].is_available() ) ) ) {
        return 0_W;
    }
    const double gearbox = uses_road_transmission() ? transmission().efficiency : 1.0;
    return ccb::domains::vehicles::kinematics::total_power( *this, here, fueled, safe ) *
           gearbox * driveline_efficiency();
}

bool vehicle::has_gear_selector() const
{
    return std::any_of( parts.begin(), parts.end(), []( const vehicle_part & p ) {
        return !p.removed && !p.is_fake && !p.has_flag( vp_flag::carried_flag ) &&
               p.is_available() && p.info().has_flag( "GEAR_SELECTOR" );
    } );
}

void vehicle::configure_driveline( map &here, const std::string &layout,
                                   const std::string &orientation, const std::string &selector )
{
    if( wheelcache.empty() || engines.empty() || is_watercraft() ||
        ccb::domains::vehicles::kinematics::is_aircraft( *this, here ) ) {
        return;
    }
    int front = std::numeric_limits<int>::min();
    std::map<int, point_rel_ms> axles;
    std::set<int> axle_xs;
    for( const int p : wheelcache ) {
        const vehicle_part &wheel = parts[p];
        front = std::max( front, wheel.mount.x() );
        axles.emplace( wheel.mount.x(), wheel.mount );
        axle_xs.insert( wheel.mount.x() );
    }
    const point_rel_ms power_mount = parts[engines.front()].mount;
    const std::set<int> local_axles = collect_local_engine_axles( *this, axle_xs );
    for( const int p : engines ) {
        if( !orientation.empty() && parts[p].info().has_flag( "SELECTABLE_ORIENTATION" ) ) {
            parts[p].direction = orientation == "transverse" ? 90_degrees : 0_degrees;
        }
    }
    bool remote = false;
    for( const auto &axle : axles ) {
        const bool selected = axles.size() == 1 || layout == "AWD" ||
                              ( layout == "FWD" && axle.first == front ) ||
                              ( layout == "RWD" && axle.first != front );
        if( selected ) {
            remote = remote || !local_axles.count( axle.first );
            if( ccb::domains::vehicles::topology::install_part(
                    *this, here, tripoint_rel_ms( axle.second, 0 ), vpart_axle_differential ) < 0 ) {
                debugmsg( "Cannot install differential in prototype %s at %d,%d", name,
                          axle.second.x(), axle.second.y() );
            }
        }
    }
    if( remote ) {
        if( ccb::domains::vehicles::topology::install_part(
                *this, here, tripoint_rel_ms( power_mount, 0 ), vpart_drive_shaft ) < 0 ) {
            debugmsg( "Cannot install propeller shaft in prototype %s", name );
        }
        const vehicle_part &power_unit = parts[engines.front()];
        const bool transverse = power_unit.info().has_flag( "SELECTABLE_ORIENTATION" ) &&
                                std::abs( units::sin( power_unit.direction ) ) > 0.5;
        if( ( layout == "AWD" || transverse ) &&
            ccb::domains::vehicles::topology::install_part(
                *this, here, tripoint_rel_ms( power_mount, 0 ), vpart_transfer_case ) < 0 ) {
            debugmsg( "Cannot install transfer case in prototype %s", name );
        }
    }
    for( const vehicle_part &p : parts ) {
        if( !p.removed && p.info().has_flag( "CONTROLS" ) ) {
            if( !has_gear_selector() &&
                ccb::domains::vehicles::topology::install_part(
                    *this, here, tripoint_rel_ms( p.mount, 0 ),
                    vpart_id( selector == "column" ? "gear_shifter_column" : "gear_shifter" ) ) < 0 ) {
                debugmsg( "Cannot install gear selector in prototype %s", name );
            }
            break;
        }
    }
    refresh();
}

void vehicle::configure_exhaust( map &here )
{
    if( wheelcache.empty() || ccb::domains::vehicles::kinematics::is_aircraft( *this, here ) ||
        is_watercraft() || has_part( "EXHAUST_PIPE" ) ) {
        return;
    }
    const exhaust_graph_inputs in = collect_exhaust_inputs( *this, here );
    if( in.sources.empty() || in.frames.empty() || in.outlets.empty() ) {
        return;
    }
    std::vector<std::vector<int>> neighbors( in.frames.size() );
    for( size_t a = 0; a < in.frames.size(); ++a ) {
        for( size_t b = a + 1; b < in.frames.size(); ++b ) {
            const point_rel_ms delta = parts[in.frames[a]].mount - parts[in.frames[b]].mount;
            if( sub_footprints_touch( parts[in.frames[a]], parts[in.frames[b]] ) &&
                std::abs( delta.x() ) + std::abs( delta.y() ) <= ( is_subtile() ? 6 : 1 ) ) {
                neighbors[a].push_back( static_cast<int>( b ) );
                neighbors[b].push_back( static_cast<int>( a ) );
            }
        }
    }
    std::set<int> route;
    std::map<int, int> onward;
    bool short_sections = in.motorcycle;
    bfs_exhaust_route( *this, in, neighbors, route, onward, short_sections );
    const vpart_id pipe( short_sections ? "exhaust_pipe_short" : "exhaust_pipe" );
    for( const int node : route ) {
        const int frame = in.frames[node];
        const int installed = ccb::domains::vehicles::topology::install_part(
                                  *this, here, parts[frame].mount_pos3(), pipe );
        if( installed < 0 ) {
            debugmsg( "Cannot install exhaust pipe in prototype %s at %d,%d", name,
                      parts[frame].mount.x(), parts[frame].mount.y() );
            continue;
        }
        const auto next = onward.find( node );
        if( next != onward.end() &&
            parts[in.frames[next->second]].mount.y() != parts[frame].mount.y() ) {
            parts[installed].direction = 90_degrees;
        }
    }
}

std::vector<int> vehicle::driven_wheels() const
{
    std::vector<int> healthy;
    std::set<int> axles;
    for( const int p : wheelcache ) {
        const vehicle_part &wheel = parts[p];
        if( wheel.removed || wheel.is_fake || wheel.has_flag( vp_flag::carried_flag ) ) {
            continue;
        }
        axles.insert( wheel.mount.x() );
        if( wheel.is_available() ) {
            healthy.push_back( p );
        }
    }
    if( !tags.count( "DRIVELINE_REQUIRED" ) || axles.empty() ) {
        return healthy;
    }
    const vehicle_part *engine = nullptr;
    for( const int p : engines ) {
        const vehicle_part &candidate = parts[p];
        if( !candidate.has_flag( vp_flag::carried_flag ) && candidate.is_available() &&
            ( !engine || candidate.info().power > engine->info().power ) ) {
            engine = &candidate;
        }
    }
    if( !engine ) {
        return {};
    }
    const std::set<int> local_axles = collect_local_engine_axles( *this, axles );
    std::set<int> differentials;
    std::set<int> live_differentials;
    bool shaft = false;
    bool transfer = false;
    bool transfer_present = false;
    for( const vehicle_part &p : parts ) {
        if( p.removed || p.is_fake || p.has_flag( vp_flag::carried_flag ) || p.mount_level != 0 ) {
            continue;
        }
        if( p.info().has_flag( "DRIVE_DIFFERENTIAL" ) && axles.count( p.mount.x() ) ) {
            differentials.insert( p.mount.x() );
            if( p.is_available() ) {
                live_differentials.insert( p.mount.x() );
            }
        }
        shaft = shaft || ( p.is_available() && p.info().has_flag( "DRIVE_SHAFT" ) );
        if( p.info().has_flag( "TRANSFER_CASE" ) ) {
            transfer_present = true;
            transfer = transfer || p.is_available();
        }
    }
    const bool transverse = engine->info().has_flag( "SELECTABLE_ORIENTATION" ) &&
                            std::abs( units::sin( engine->direction ) ) > 0.5;
    const bool local_driven_axle = std::any_of( differentials.begin(), differentials.end(),
    [&]( int axle ) {
        return local_axles.count( axle ) != 0;
    } );
    const bool remote_drive = shaft && ( transfer ||
                                         ( !local_driven_axle && !transverse && !transfer_present ) );
    std::vector<int> result;
    for( const int p : healthy ) {
        const int axle = parts[p].mount.x();
        if( live_differentials.count( axle ) && ( local_axles.count( axle ) || remote_drive ) ) {
            result.push_back( p );
        }
    }
    return result;
}

std::string vehicle::drive_layout() const
{
    const std::vector<int> driven = driven_wheels();
    if( driven.empty() ) {
        return "disconnected";
    }
    int front = std::numeric_limits<int>::min();
    int rear = std::numeric_limits<int>::max();
    for( const int p : wheelcache ) {
        front = std::max( front, parts[p].mount.x() );
        rear = std::min( rear, parts[p].mount.x() );
    }
    const double middle = ( static_cast<double>( front ) + rear ) / 2;
    bool front_drive = false;
    bool rear_drive = false;
    for( const int p : driven ) {
        front_drive = front_drive || parts[p].mount.x() > middle;
        rear_drive = rear_drive || parts[p].mount.x() <= middle;
    }
    return front_drive && rear_drive ? "AWD" : front_drive ? "FWD" : "RWD";
}

double vehicle::driveline_efficiency() const
{
    if( !tags.count( "DRIVELINE_REQUIRED" ) ) {
        return 1.0;
    }
    bool shaft = false;
    bool transfer = false;
    for( const vehicle_part &p : parts ) {
        if( p.removed || p.is_fake || p.has_flag( vp_flag::carried_flag ) ||
            p.mount_level != 0 || !p.is_available() ) {
            continue;
        }
        shaft = shaft || p.info().has_flag( "DRIVE_SHAFT" );
        transfer = transfer || p.info().has_flag( "TRANSFER_CASE" );
    }
    return 0.97 * ( shaft ? 0.98 : 1.0 ) * ( transfer ? 0.97 : 1.0 );
}

double vehicle::driven_axle_load( map &here, double acceleration ) const
{
    if( !tags.count( "DRIVELINE_REQUIRED" ) || wheelcache.empty() ) {
        return 1.0;
    }
    int front = std::numeric_limits<int>::min();
    int rear = std::numeric_limits<int>::max();
    for( const int p : wheelcache ) {
        front = std::max( front, parts[p].mount.x() );
        rear = std::min( rear, parts[p].mount.x() );
    }
    if( front == rear ) {
        return driven_wheels().empty() ? 0.0 : 1.0;
    }
    const double span = static_cast<double>( front ) - rear;
    const double wheelbase = span / ( is_subtile() ? 8.0 : 1.0 );
    const double static_front = std::clamp(
                                    ( ccb::domains::vehicles::kinematics::local_center_of_mass( *this, here ).x() - rear ) / span,
                                    0.05, 0.95 );
    const double direction = velocity < 0 || ( velocity == 0 && cruise_velocity < 0 ) ? -1 : 1;
    const double transfer = direction * acceleration * 0.55 / ( 9.81 * wheelbase );
    const double front_load = std::clamp( static_front - transfer, 0.05, 0.95 );
    const double middle = ( static_cast<double>( front ) + rear ) / 2;
    int front_wheels = 0;
    int rear_wheels = 0;
    int driven_front = 0;
    int driven_rear = 0;
    for( const int p : wheelcache ) {
        parts[p].mount.x() > middle ? ++front_wheels : ++rear_wheels;
    }
    for( const int p : driven_wheels() ) {
        parts[p].mount.x() > middle ? ++driven_front : ++driven_rear;
    }
    return front_load * driven_front / std::max( 1, front_wheels ) +
           ( 1 - front_load ) * driven_rear / std::max( 1, rear_wheels );
}

double vehicle::driven_wheel_radius() const
{
    double radius = 0;
    int count = 0;
    const std::vector<int> driven = driven_wheels();
    for( int p : driven.empty() ? wheelcache : driven ) {
        const vehicle_part &wheel = parts[p];
        if( wheel.is_available() && wheel.get_base().type->wheel ) {
            const auto &data = wheel.info().wheel_info;
            radius += data && data->tire ? data->tire->diameter_m() / 2.0 :
                      wheel.get_base().type->wheel->diameter * 0.0254 / 2.0;
            ++count;
        }
    }
    return count > 0 ? std::max( 0.1, radius / count ) : 0.3;
}

double vehicle::tire_grip( map &here, bool driven_only ) const
{
    const std::vector<int> wheels = driven_only ? driven_wheels() : wheelcache;
    const weather_manager *weather = world() != nullptr ? world()->weather() : nullptr;
    const bool raining = weather != nullptr && weather->weather_id->rains &&
                         weather->weather_id->precip != precip_class::none;
    double grip = 0;
    int count = 0;
    for( const int index : wheels ) {
        const vehicle_part &wheel = parts[index];
        if( !wheel.is_available() || wheel.is_fake || wheel.has_flag( vp_flag::carried_flag ) ) {
            continue;
        }
        const tripoint_bub_ms position = bub_part_pos( here, wheel );
        const bool ice = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_THICK_ICE, position ) ||
                         here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_THIN_ICE, position );
        double coefficient = ice ? 0.85 * 0.25 : 0.85;
        if( wheel.info().wheel_info && wheel.info().wheel_info->tire ) {
            const vpslot_tire &tire = *wheel.info().wheel_info->tire;
            if( ice ) {
                coefficient = tire.ice_grip;
            } else if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_DIGGABLE, position ) ||
                       !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FLAT, position ) ) {
                coefficient = tire.offroad_grip;
            } else if( here.is_outside( position ) && raining ) {
                coefficient = tire.wet_grip;
            } else {
                coefficient = tire.dry_grip;
            }
        }
        grip += coefficient;
        ++count;
    }
    return count > 0 ? grip / count : 0.0;
}

double vehicle::propulsion_power_w( map &here, double speed_mps, bool afloat, bool flying ) const
{
    const double drag = ccb::domains::vehicles::kinematics::coeff_air_drag( *this ) +
                        ( afloat ? ccb::domains::vehicles::kinematics::coeff_water_drag( *this, here ) : 0.0 );
    double demand = drag * speed_mps * speed_mps * speed_mps;
    if( flying ) {
        const double rotor_area_m2 = rotor_disk_area() * 0.09290304;
        if( rotor_area_m2 > 0.0 ) {
            const double weight = units::to_kilogram( total_mass( here ) ) * accel_g;
            const double air_density =
                1.225 * ccb::domains::vehicles::drivetrain::air_density_ratio_at_height(
                    operating_altitude( here ) );
            const double induced = weight * std::sqrt( weight / ( 2 * air_density * rotor_area_m2 ) );
            demand += induced * ( 1.30 - 0.34 * std::clamp( speed_mps / 32.0, 0.0, 1.0 ) );
        }
    } else if( !afloat ) {
        demand += ccb::domains::vehicles::kinematics::coeff_rolling_drag( *this, here ) *
                  ( speed_mps + 33.33 ) * speed_mps;
    }
    return demand;
}

std::optional<double> vehicle::combined_liquid_fuel_consumption( map &here ) const
{
    const bool flying = !rotors.empty() &&
                        ccb::domains::vehicles::kinematics::is_aircraft( *this, here );
    const bool afloat = !flying && ( is_watercraft() || ( wheelcache.empty() && !floating.empty() ) );
    const double max_speed = ( flying ? ccb::domains::vehicles::kinematics::safe_rotor_velocity( *this, here, false ) :
                               afloat ? ccb::domains::vehicles::kinematics::safe_water_velocity( *this, here, false ) :
                               ccb::domains::vehicles::kinematics::safe_ground_velocity( *this, here, false ) ) * 0.0044704;
    if( max_speed < 0.5 ) {
        return std::nullopt;
    }
    const double available = std::max( 1.0, static_cast<double>( units::to_watt(
                                           ccb::domains::vehicles::kinematics::total_power( *this, here, false ) ) ) );
    bool has_liquid = false;
    const auto cycle = [&]( double target_mps, double start_penalty ) {
        const double speed = std::min( target_mps, max_speed );
        const double work = propulsion_power_w( here, speed, afloat, flying ) +
                            start_penalty * units::to_kilogram( total_mass( here ) ) * speed;
        const double duty = std::clamp( work / available, 0.0, 1.0 );
        double litres_per_second = 0;
        for( int index : engines ) {
            const vehicle_part &part = parts[index];
            if( !ccb::domains::vehicles::fuel::is_engine_on( *this, part ) ||
                !ccb::domains::vehicles::drivetrain::uses_liquid_fuel_model( part ) ) {
                continue;
            }
            const item fuel( part.fuel_current() );
            const double joules_per_litre = units::to_joule(
                                                ccb::domains::items::get_base_material( fuel ).get_fuel_data().energy );
            if( joules_per_litre <= 0 ) {
                continue;
            }
            has_liquid = true;
            const double shaft = units::to_watt( ccb::domains::vehicles::fuel::part_vpower_w( *this, here, part ) ) * duty;
            const units::power input = units::from_watt(
                                           ccb::domains::vehicles::drivetrain::liquid_fuel_input_w( part, shaft, speed, !flying && !afloat ) );
            const double input_w = units::to_watt( enchantment_cache.modify_value(
                    enchant_vals::mod::FUEL_USAGE, input ) );
            litres_per_second += input_w * ( part.has_fault_flag( "DOUBLE_FUEL_CONSUMPTION" ) ? 2 : 1 ) /
                                 joules_per_litre;
        }
        return litres_per_second * 100000 / speed;
    };
    const double estimate = flying ? cycle( 52.0, 0 ) :
                            afloat ? cycle( 8.0, 0 ) :
                            combined_road_cycle( cycle( city_speed_mps, city_start_acceleration ),
                                    cycle( highway_speed_mps, 0 ) );
    return has_liquid ? std::optional<double>( estimate ) : std::nullopt;
}
