#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <optional>
#include <queue>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/debug.h"
#include "domains/map/field.h"
#include "domains/map/flood_fill.h"
#include "item.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mdarray.h"
#include "domains/map/point.h"
#include "sim/world/world_runtime.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_drivetrain.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_autodrive_internal.h"
#include "domains/character/character.h"

using namespace vehicle_autodrive_detail;

namespace
{

const proficiency_id proficiency_prof_boat_pilot( "prof_boat_pilot" );
const proficiency_id proficiency_prof_driver( "prof_driver" );
const skill_id skill_driving( "driving" );

float compute_effective_driver_skill( const vehicle &veh, const Character &driver )
{
    float skill = driver.get_skill_level( skill_driving );
    if( !veh.in_deep_water && !driver.has_proficiency( proficiency_prof_driver ) ) {
        skill *= driver.get_proficiency_practice( proficiency_prof_driver );
    } else if( veh.in_deep_water && !driver.has_proficiency( proficiency_prof_boat_pilot ) ) {
        skill *= driver.get_proficiency_practice( proficiency_prof_boat_pilot );
    }
    return std::clamp( skill + ( driver.get_dex() + driver.get_per() ) * 0.1f, 0.0f, 12.0f );
}

int compute_vehicle_footprint_length( const vehicle &veh )
{
    int min_x = 0;
    int max_x = 0;
    bool first = true;
    for( const vehicle_part &part : veh.parts ) {
        if( part.removed ) {
            continue;
        }
        if( first ) {
            min_x = part.mount.x();
            max_x = part.mount.x();
            first = false;
        } else {
            min_x = std::min( min_x, part.mount.x() );
            max_x = std::max( max_x, part.mount.x() );
        }
    }
    return std::max( 1, max_x - min_x + 1 );
}

float compute_vehicle_agility( const vehicle &veh, map &here, float steering_eff )
{
    if( steering_eff <= 0.0f ) {
        return 0.0f;
    }
    const int length = compute_vehicle_footprint_length( veh );
    const float length_factor = std::clamp( 1.25f - 0.08f * std::max( 0, length - 2 ), 0.35f, 1.0f );
    const float grip = ( veh.wheelcache.empty() || veh.is_flying || veh.is_watercraft() ) ?
                       1.0f : std::clamp( static_cast<float>( veh.tire_grip( here, false ) / 0.85 ), 0.25f, 1.1f );
    return std::clamp( steering_eff * length_factor * grip, 0.1f, 1.0f );
}

int compute_eco_cruise_tps( const vehicle &veh, map &here, int safe_tps, bool afloat, bool flying )
{
    constexpr double mps_per_tps = 4.0 * 0.44704;
    if( safe_tps <= MIN_SPEED_TPS ) {
        return MIN_SPEED_TPS;
    }
    if( flying ) {
        return std::min( safe_tps, MAX_AIR_SPEED_TPS );
    }
    const int upper = std::min( safe_tps, MAX_CRUISE_SPEED_TPS );
    const int lower = std::min( upper, std::max( MIN_SPEED_TPS + 2, upper / 3 ) );
    const double available = std::max( 1.0, static_cast<double>( units::to_watt(
                                           ccb::domains::vehicles::kinematics::total_power( veh, here, false ) ) ) );
    bool has_liquid = false;
    for( int index : veh.engines ) {
        const vehicle_part &part = veh.parts[index];
        if( ccb::domains::vehicles::fuel::is_engine_on( veh, part ) &&
            ccb::domains::vehicles::drivetrain::uses_liquid_fuel_model( part ) ) {
            has_liquid = true;
            break;
        }
    }
    if( !has_liquid ) {
        // Electric/other drivetrains lack liquid BSFC curves; cruise briskly within drag limits.
        return std::clamp( static_cast<int>( std::lround( upper * 0.72 ) ), lower, upper );
    }
    int best_tps = std::clamp( static_cast<int>( std::lround( upper * 0.65 ) ), lower, upper );
    double best_energy_per_m = std::numeric_limits<double>::max();
    for( int tps = lower; tps <= upper; ++tps ) {
        const double speed_mps = tps * mps_per_tps;
        const double work = veh.propulsion_power_w( here, speed_mps, afloat, flying );
        const double duty = std::clamp( work / available, 0.0, 1.0 );
        double total_input_w = 0.0;
        for( int index : veh.engines ) {
            const vehicle_part &part = veh.parts[index];
            if( !ccb::domains::vehicles::fuel::is_engine_on( veh, part ) ||
                !ccb::domains::vehicles::drivetrain::uses_liquid_fuel_model( part ) ) {
                continue;
            }
            const double shaft = units::to_watt( ccb::domains::vehicles::fuel::part_vpower_w( veh, here,
                                                 part ) ) * duty;
            total_input_w += ccb::domains::vehicles::drivetrain::liquid_fuel_input_w(
                                 part, shaft, speed_mps, !flying && !afloat );
        }
        const double energy_per_m = total_input_w / speed_mps;
        if( energy_per_m > 0.0 && energy_per_m < best_energy_per_m ) {
            best_energy_per_m = energy_per_m;
            best_tps = tps;
        }
    }
    return best_tps;
}

float sample_corridor_surface_factor( const vehicle &veh, map &here,
                                      const auto_navigation_data &data, bool flying )
{
    if( flying || !data.land_ok ) {
        return 1.0f;
    }
    const weather_manager *weather = here.world() != nullptr ? here.world()->weather() : nullptr;
    const bool raining = weather != nullptr && weather->weather_id->rains &&
                         weather->weather_id->precip != precip_class::none;
    const float offroad_rating = std::clamp(
                                     ccb::domains::vehicles::kinematics::average_offroad_rating( veh ), 0.1f, 1.2f );
    const double grip = veh.wheelcache.empty() ? 0.85 : veh.tire_grip( here, false );
    const float wet_scale = std::clamp( static_cast<float>( 0.72 + 0.22 * ( grip / 0.85 ) ),
                                        0.68f, 0.94f );
    bool has_paved_samples = false;
    float sum = 0.0f;
    int samples = 0;
    float fallback_sum = 0.0f;
    int fallback_samples = 0;
    const int z = data.current_omt.z();
    for( int mx = 2; mx < NAV_MAP_SIZE_X; mx += 4 ) {
        for( int my = 1; my < OMT_SIZE - 1; my += 2 ) {
            const point view_pt = data.nav_to_view.transform( point( mx, my ) );
            if( !data.view_bounds.contains( view_pt ) || data.is_obstacle[view_pt] ) {
                continue;
            }
            const tripoint_abs_ms abs_pt( data.nav_to_map.transform( point( mx, my ), z ) );
            const tripoint_bub_ms bub = data.adjust_z( here, here.get_bub( abs_pt ) );
            const ter_id &tid = here.ter( bub );
            if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_THICK_ICE, bub ) ||
                here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_THIN_ICE, bub ) ) {
                const float val = std::clamp( static_cast<float>( 0.30 + 0.25 * ( grip / 0.85 ) ), 0.28f, 0.55f );
                fallback_sum += val;
                ++fallback_samples;
            } else if( data.is_paved_surface[view_pt] ) {
                sum += ( raining && here.is_outside( bub ) ) ? wet_scale : 1.0f;
                ++samples;
                has_paved_samples = true;
            } else if( tid->movecost <= 2 ) {
                fallback_sum += std::clamp( 0.58f + 0.22f * offroad_rating, 0.55f, 0.82f );
                ++fallback_samples;
            } else {
                fallback_sum += std::clamp( 0.34f + 0.28f * offroad_rating, 0.30f, 0.68f );
                ++fallback_samples;
            }
        }
    }
    if( has_paved_samples && samples > 0 ) {
        return sum / samples;
    }
    return fallback_samples > 0 ? fallback_sum / fallback_samples : 0.75f;
}

bool has_hazardous_item_for_wheels( const vehicle &veh, map &here, const tripoint_bub_ms &pt )
{
    if( !here.has_items( pt ) ) {
        return false;
    }
    if( veh.wheelcache.empty() ) {
        return false;
    }
    const vehicle_part &wheel = veh.part( veh.wheelcache.front() );
    for( const item &it : here.i_at( pt ) ) {
        if( it.volume() >= 750_ml || it.weight() >= 2_kilogram ) {
            return true;
        }
        if( ccb::domains::vehicles::collision::wheel_damage_chance_vs_item( veh, it, wheel ) > 0.001 ) {
            return true;
        }
    }
    return false;
}

} // namespace

void vehicle::autodrive_controller::compute_coordinates()
{
    data.view_bounds = { point::zero, {NAV_VIEW_SIZE_X, NAV_VIEW_SIZE_Y} };
    data.nav_bounds = { point::zero, {NAV_MAP_SIZE_X, NAV_MAP_SIZE_Y} };
    data.next_omt_bounds = { {OMT_SIZE, 0}, {OMT_SIZE * 2, OMT_SIZE} };

    const tripoint_rel_omt omt_diff = data.next_omt - data.current_omt;
    quad_rotation next_dir = to_quad_rotation( omt_diff.raw().xy() );
    point mid_omt( OMT_SIZE / 2, OMT_SIZE / 2 );
    const tripoint_abs_ms abs_mid_omt = project_to<coords::ms>( data.current_omt ) + mid_omt;

    data.nav_to_view = { point::zero, quad_rotation::d0, {NAV_VIEW_PADDING, NAV_VIEW_PADDING} } ;
    data.nav_to_map = { mid_omt, next_dir, abs_mid_omt.raw().xy() };
    data.view_to_map = data.nav_to_map;
    data.view_to_map.pre_offset += data.nav_to_view.post_offset;
}

void extend_extent_point( std::map<int, std::pair<int, int>> &extent_map, int x, int y )
{
    auto it = extent_map.find( y );
    if( it == extent_map.end() ) {
        extent_map[y] = { x, x };
    } else {
        it->second.first = std::min( it->second.first, x );
        it->second.second = std::max( it->second.second, x );
    }
}

void extend_extent_subtile_part( const vehicle &veh, const tileray &tdir, const point_rel_ms &pivot,
                                 const vehicle_part &part,
                                 std::map<int, std::pair<int, int>> &extent_map )
{
    const double inv_scale = 1.0 / std::max( 1, veh.grid_scale );
    const point eff_sz = veh.effective_sub_size( part );
    const double cx = static_cast<double>( part.mount.x() - pivot.x() ) * inv_scale;
    const double cy = static_cast<double>( part.mount.y() - pivot.y() ) * inv_scale;
    const double hx = 0.5 * std::max( 1, eff_sz.x ) * inv_scale;
    const double hy = 0.5 * std::max( 1, eff_sz.y ) * inv_scale;
    const double c = units::cos( tdir.dir() );
    const double s = units::sin( tdir.dir() );
    const std::array<std::pair<double, double>, 4> corners = {{
            { ( cx - hx ) *c - ( cy - hy ) *s, ( cx - hx ) *s + ( cy - hy ) *c },
            { ( cx + hx ) *c - ( cy - hy ) *s, ( cx + hx ) *s + ( cy - hy ) *c },
            { ( cx + hx ) *c - ( cy + hy ) *s, ( cx + hx ) *s + ( cy + hy ) *c },
            { ( cx - hx ) *c - ( cy + hy ) *s, ( cx - hx ) *s + ( cy + hy ) *c }
        }
    };
    for( std::size_t i = 0; i < 4; ++i ) {
        const auto &[ax, ay] = corners[i];
        const auto &[bx, by] = corners[( i + 1 ) % 4];
        const int steps = std::max( 1, static_cast<int>( std::ceil( std::hypot( bx - ax,
                                    by - ay ) * 2.0 ) ) );
        for( int k = 0; k <= steps; ++k ) {
            const double t = static_cast<double>( k ) / steps;
            extend_extent_point( extent_map, static_cast<int>( std::llround( ax + ( bx - ax ) * t ) ),
                                 static_cast<int>( std::llround( ay + ( by - ay ) * t ) ) );
        }
    }
}

vehicle_profile vehicle::autodrive_controller::compute_profile( map &here,
        orientation facing ) const
{
    vehicle_profile ret;
    tileray tdir( to_angle( facing ) );
    ret.tdir = tdir;
    std::map<int, std::pair<int, int>> extent_map;
    const point_rel_ms pivot = ccb::domains::vehicles::kinematics::pivot_point( driven_veh,  here );
    const bool subtile = driven_veh.is_subtile();
    for( const vehicle_part &part : driven_veh.parts ) {
        if( part.removed || part.is_fake ||
            ( subtile && part.info().has_flag( VPFLAG_ROTOR ) ) ) {
            continue;
        }
        if( subtile ) {
            extend_extent_subtile_part( driven_veh, tdir, pivot, part, extent_map );
            continue;
        }
        tripoint_rel_ms pos;
        ccb::domains::vehicles::topology::coord_translate( driven_veh,  tdir, pivot, part.mount, pos );
        extend_extent_point( extent_map, pos.x(), pos.y() );
    }
    for( const auto &extent : extent_map ) {
        const int y = extent.first;
        const int x_min = extent.second.first;
        const int x_max = extent.second.second;
        for( int x = x_min; x <= x_max; x++ ) {
            ret.occupied_zone.emplace_back( x, y );
        }
    }
    for( int part_num : driven_veh.rotors ) {
        const vehicle_part &part = driven_veh.part( part_num );
        const int diameter = part.info().rotor_info->rotor_diameter;
        const int radius = ( diameter + 1 ) / 2;
        if( radius > 0 ) {
            tripoint_rel_ms pos;
            ccb::domains::vehicles::topology::coord_translate( driven_veh,  tdir, pivot, part.mount, pos );
            for( tripoint_rel_ms pt : points_in_radius( pos, radius ) ) {
                ret.occupied_zone.emplace_back( pt.xy().raw() );
            }
        }
    }
    // figure out the maximum amount of displacement that can happen from advancing the
    // tileray a single step by advancing it a bunch of times and reducing the x and y
    // components of the displacement to at most 1
    constexpr int far_advance = 100;
    tdir.advance( far_advance );
    const point increment( signum( tdir.dx() ), signum( tdir.dy() ) );
    // compute the subset of vehicle points that would move to previously unoccupied spots
    // (a.k.a. "moving first") when the vehicle moves one step; these are the only points
    // we need to check for collision when the vehicle is moving in this direction
    const std::unordered_set<point_rel_ms> occupied_set( ret.occupied_zone.begin(),
            ret.occupied_zone.end() );
    for( const point_rel_ms &pt : ret.occupied_zone ) {
        if( occupied_set.find( pt + increment ) == occupied_set.end() ) {
            ret.collision_points.emplace_back( pt );
        }
    }
    return ret;
}

// Return true if the map tile at the given position (in map coordinates)
// can be driven on (not an obstacle).
// The logic should match what is in vehicle::part_collision().
bool vehicle::autodrive_controller::check_drivable( map &here, const tripoint_bub_ms &pt,
        bool *out_dynamic_hazard ) const
{
    if( out_dynamic_hazard != nullptr ) {
        *out_dynamic_hazard = false;
    }
    // check if another vehicle is there; tiles occupied by the current
    // vehicle are evidently drivable
    const optional_vpart_position ovp = here.veh_at( pt );
    if( ovp ) {
        // Known corner case: some furniture can be driven over, but will collide with
        // wheel parts; if the vehicle starts over such a furniture we'll mark that tile
        // as safe and may collide with it by turning; however if we mark it unsafe
        // we'll have no viable paths away from the starting point.
        return &ovp->vehicle() == &driven_veh;
    }

    const tripoint_abs_ms pt_abs = here.get_abs( pt );
    const tripoint_abs_omt pt_omt = project_to<coords::omt>( pt_abs );
    // only check visibility for the current OMT, we'll check other OMTs when
    // we reach them
    if( pt_omt == data.current_omt ) {
        // driver must see the tile or have seen it before in order to plan a route over it
        if( !driver.sees( here, pt ) ) {
            if( driver.world() == nullptr || &driver != &driver.world()->u() ) {
                return false;
            }
            if( !driver.is_map_memory_valid() ) {
                debugmsg( "autodrive querying uninitialized map memory at %s", pt_abs.to_string() );
                return false;
            }
            if( !driver.is_tile_memorized( pt_abs ) ) {
                // Some air-drivable tiles don't get memorized, so pretend they are visible
                // or flying vehicles can't plan through open air or treetops.
                if( !( data.air_ok && air_autodrive_allows( here, pt ) ) ) {
                    return false;
                }
            }
        }
    }

    // check for creatures
    Creature *critter = ( here.world() != nullptr && here.world()->creatures() != nullptr )
                        ? here.world()->creatures()->creature_at( pt, true )
                        : nullptr;
    if( critter && driver.sees( here, *critter ) ) {
        if( out_dynamic_hazard != nullptr ) {
            *out_dynamic_hazard = true;
        }
        return false;
    }

    // don't drive over visible traps
    if( here.can_see_trap_at( pt, driver ) ) {
        return false;
    }

    // Ignore ultra-light soft debris that cannot damage wheels; still avoid sharp or bulky items.
    if( has_hazardous_item_for_wheels( driven_veh, here, pt ) ) {
        return false;
    }

    // check for furniture that hinders movement; furniture with 0 move cost
    // can be driven on
    const furn_id &furniture = here.furn( pt );
    if( furniture != furn_str_id::NULL_ID() && furniture.obj().movecost != 0 ) {
        return false;
    }

    const ter_id &terrain = here.ter( pt );
    if( terrain == ter_str_id::NULL_ID() ) {
        return false;
    }
    // Open air and treetops are obstacles to non-flying vehicles, but not to flying vehicles.
    if( data.air_ok && air_autodrive_allows( here, pt ) ) {
        return true;
    }
    if( ccb::domains::maps::is_open_air( here,  pt ) ) {
        return false;
    }
    const ter_t &terrain_type = terrain.obj();
    // watercraft can drive on water
    if( data.water_ok && terrain_type.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ) {
        return true;
    }
    // remaining checks are for land-based navigation
    if( !data.land_ok ) {
        return false;
    }
    // NOLINTNEXTLINE(bugprone-branch-clone)
    if( terrain_type.movecost <= 0 ) {
        // walls and other impassable terrain
        return false;
    } else if( terrain_type.movecost == 2 || terrain_type.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ||
               ( terrain_type.has_flag( ter_furn_flag::TFLAG_RAIL ) &&
                 !ccb::domains::maps::is_bashable_furn( here, pt ) ) ) {
        // terrain with neutral move cost or tagged with NOCOLLIDE will never cause
        // collisions
        return true;
    } else if( terrain_type.is_smashable() ) {
        // bashable terrain (but not bashable floors) will cause collisions
        return false;
    } else if( terrain_type.has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
        // water and lava
        return false;
    }
    return true;
}

bool vehicle::autodrive_controller::is_paved_road_at( map &here, const tripoint_bub_ms &pt ) const
{
    if( !data.land_ok || data.is_flying ) {
        return false;
    }
    const ter_id &tid = here.ter( pt );
    if( tid == ter_str_id::NULL_ID() ) {
        return false;
    }
    return tid->has_flag( ter_furn_flag::TFLAG_ROAD ) ||
           ( tid->has_flag( ter_furn_flag::TFLAG_FLAT ) &&
             !tid->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) &&
             !tid->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
             tid->movecost == 2 );
}

void vehicle::autodrive_controller::compute_obstacles( map &here )
{
    const int z = data.current_omt.z();
    point_queue ramp_points;
    int paved_in_nav = 0;
    for( int dx = 0; dx < NAV_VIEW_SIZE_X; dx++ ) {
        for( int dy = 0; dy < NAV_VIEW_SIZE_Y; dy++ ) {
            const tripoint_abs_ms abs_map_pt( data.view_to_map.transform( point( dx, dy ), z ) );
            const tripoint_bub_ms p = here.get_bub( abs_map_pt );
            bool dynamic_hazard = false;
            const bool blocked = !check_drivable( here, p, &dynamic_hazard );
            const bool paved = is_paved_road_at( here, p );
            data.is_obstacle[dx][dy] = blocked;
            data.is_dynamic_hazard[dx][dy] = dynamic_hazard;
            data.is_static_obstacle[dx][dy] = blocked && !dynamic_hazard;
            data.is_paved_surface[dx][dy] = paved;
            data.ground_z[dx][dy] = z;
            if( paved && !blocked &&
                dx >= NAV_VIEW_PADDING && dx < NAV_VIEW_PADDING + NAV_MAP_SIZE_X &&
                dy >= NAV_VIEW_PADDING && dy < NAV_VIEW_PADDING + NAV_MAP_SIZE_Y ) {
                ++paved_in_nav;
            }
            enqueue_if_ramp( ramp_points, here, p );
        }
    }
    data.has_paved_road_corridor = paved_in_nav >= 24;
    compute_obstacles_from_enqueued_ramp_points( ramp_points, here );
}

void vehicle::autodrive_controller::refresh_dynamic_obstacles( map &here )
{
    for( int dx = 0; dx < NAV_VIEW_SIZE_X; dx++ ) {
        for( int dy = 0; dy < NAV_VIEW_SIZE_Y; dy++ ) {
            const tripoint_abs_ms abs_map_pt( data.view_to_map.transform( point( dx, dy ),
                                              data.ground_z[dx][dy] ) );
            const tripoint_bub_ms p = here.get_bub( abs_map_pt );
            bool dynamic_hazard = false;
            const bool blocked = !check_drivable( here, p, &dynamic_hazard );
            data.is_obstacle[dx][dy] = blocked;
            data.is_dynamic_hazard[dx][dy] = dynamic_hazard;
            data.is_static_obstacle[dx][dy] = blocked && !dynamic_hazard;
            data.is_paved_surface[dx][dy] = is_paved_road_at( here, p );
        }
    }
    compute_clearance_field();
    compute_valid_positions();
    compute_goal_zone();
}

void vehicle::autodrive_controller::compute_clearance_field()
{
    const float skill_buffer = 0.65f + 0.055f * std::min( data.effective_driver_skill, 10.0f );
    for( int dx = 0; dx < NAV_VIEW_SIZE_X; dx++ ) {
        for( int dy = 0; dy < NAV_VIEW_SIZE_Y; dy++ ) {
            int max_pen = 0;
            for( int ox = -4; ox <= 4; ox++ ) {
                const int nx = dx + ox;
                if( nx < 0 || nx >= NAV_VIEW_SIZE_X ) {
                    continue;
                }
                for( int oy = -4; oy <= 4; oy++ ) {
                    const int ny = dy + oy;
                    if( ny < 0 || ny >= NAV_VIEW_SIZE_Y || !data.is_obstacle[nx][ny] ) {
                        continue;
                    }
                    const int dist = std::max( std::abs( ox ), std::abs( oy ) );
                    if( data.is_dynamic_hazard[nx][ny] ) {
                        const int base = dist <= 1 ? 36 : dist == 2 ? 20 : dist == 3 ? 10 : 4;
                        max_pen = std::max( max_pen, static_cast<int>( std::lround( base * skill_buffer ) ) );
                    } else if( dist <= 3 ) {
                        const int base = dist <= 1 ? 24 : dist == 2 ? 10 : 3;
                        max_pen = std::max( max_pen, base );
                    }
                }
            }
            data.clearance_penalty[dx][dy] = static_cast<uint8_t>( std::min( max_pen, 64 ) );
        }
    }
}

// Checks whether `p` is a drivable ramp up or down,
// and if so adds the ramp's destination tripoint to `ramp_points`
void vehicle::autodrive_controller::enqueue_if_ramp( point_queue &ramp_points,
        const map &here, const tripoint_bub_ms &p ) const
{
    if( !data.land_ok ) {
        return;
    }
    ramp_points.visited.emplace( p );
    if( p.z() < OVERMAP_HEIGHT && here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, p ) ) {
        ramp_points.enqueue( p + tripoint::above );
    }
    if( p.z() > -OVERMAP_DEPTH && here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, p ) ) {
        ramp_points.enqueue( p + tripoint::below );
    }
}

// Flood-fills from all enqueued points of up or down ramps. For each connected point, we
// set `is_obstacle` and `ground_z` again, based on whether they are an obstacle or not on
// this zlevel.
void vehicle::autodrive_controller::compute_obstacles_from_enqueued_ramp_points(
    point_queue &ramp_points, map &here )
{
    auto is_drivable = [this, &here]( const tripoint_bub_ms & p ) {
        return here.inbounds( p ) && check_drivable( here, p );
    };
    while( !ramp_points.to_check.empty() ) {
        const tripoint_bub_ms ramp_point = ramp_points.to_check.front();
        ramp_points.to_check.pop();
        for( const tripoint_bub_ms &p : ff::point_flood_fill_4_connected<std::vector>( ramp_point,
                ramp_points.visited, is_drivable ) ) {
            const point pt_view = data.to_view( here, p );
            if( !data.view_bounds.contains( pt_view ) ) {
                continue;
            }
            // We now know that point p is drivable (and not an obstacle) on this zlevel, since
            // it passed the is_drivable check.
            if( data.is_obstacle[pt_view] ) {
                // We have examined this point previously on a different zlevel but conluded
                // that it was an obstacle at that zlevel. But on this zlevel it is apparently
                // not an obstacle, so this must be our groundlevel.
                data.ground_z[pt_view] = p.z();
            } else {
                data.ground_z[pt_view] = std::min( data.ground_z[pt_view], p.z() );
            }
            data.is_obstacle[pt_view] = false;
            data.is_static_obstacle[pt_view] = false;
            data.is_dynamic_hazard[pt_view] = false;
            data.is_paved_surface[pt_view] = is_paved_road_at( here, p );
            enqueue_if_ramp( ramp_points, here, p );
        }
    };
}

void vehicle::autodrive_controller::compute_valid_positions()
{
    const coord_transformation veh_rot = { point::zero, -data.nav_to_map.rotation, point::zero };
    for( orientation facing : all_orientations() ) {
        const vehicle_profile &profile = data.profile( data.nav_to_map.transform( facing ) );
        for( int mx = 0; mx < NAV_MAP_SIZE_X; mx++ ) {
            for( int my = 0; my < NAV_MAP_SIZE_Y; my++ ) {
                const point nav_pt( mx, my );
                bool valid = true;
                for( const point_rel_ms &veh_pt : profile.occupied_zone ) {
                    const point view_pt = data.nav_to_view.transform( nav_pt ) + veh_rot.transform(
                                              veh_pt.raw() ) - veh_rot.transform( point::zero );
                    if( !data.view_bounds.contains( view_pt ) || data.is_obstacle[view_pt.x][view_pt.y] ) {
                        valid = false;
                        break;
                    }
                }
                data.valid_position( facing, nav_pt ) = valid;
            }
        }
    }
}

void vehicle::autodrive_controller::compute_goal_zone()
{
    data.goal_zone.clear();
    coord_transformation goal_transform;
    if( data.next_next_omt.xy() != data.next_omt.xy() ) {
        // set the goal at the edge of next_omt and next_next_omt (in next_omt
        // space, pointing towards next_next_omt)
        const point next_omt_middle( OMT_SIZE + OMT_SIZE / 2, OMT_SIZE / 2 );
        const tripoint_rel_omt omt_diff = data.next_next_omt - data.next_omt;
        const quad_rotation rotation = to_quad_rotation( omt_diff.raw().xy() ) - data.nav_to_map.rotation;
        goal_transform = {next_omt_middle, rotation, next_omt_middle};
    } else {
        // set the goal at the edge of cur_omt and next_omt (in next_omt space,
        // pointing away from cur_omt)
        goal_transform = { point( OMT_SIZE - 1, 0 ), quad_rotation::d0, point::zero };
    }
    constexpr int max_turns = NUM_ORIENTATIONS / 8 + 1;
    const int x = 2 * OMT_SIZE - 1;
    std::vector<int> straight_all_ys;
    std::vector<int> straight_paved_ys;
    int paved_min_y = OMT_SIZE;
    int paved_max_y = -1;
    for( int turns = -max_turns; turns <= max_turns; turns++ ) {
        const orientation dir = orientation::d0 + turns;
        static_assert( NAV_MAP_SIZE_Y == OMT_SIZE, "Unexpected nav map size" );
        for( int y = 0; y < OMT_SIZE; y++ ) {
            const point pt( x, y );
            const node_address addr = goal_transform.transform( pt, dir );
            if( !data.valid_position( addr ) ) {
                continue;
            }
            data.goal_zone.insert( addr );
            if( turns != 0 ) {
                continue;
            }
            straight_all_ys.push_back( addr.y );
            const point view_pt = data.nav_to_view.transform( addr.get_point() );
            if( data.view_bounds.contains( view_pt ) && data.is_paved_surface[view_pt] ) {
                straight_paved_ys.push_back( addr.y );
                paved_min_y = std::min( paved_min_y, static_cast<int>( addr.y ) );
                paved_max_y = std::max( paved_max_y, static_cast<int>( addr.y ) );
            }
        }
    }
    const bool use_paved = data.has_paved_road_corridor && !straight_paved_ys.empty();
    const std::vector<int> &chosen = use_paved ? straight_paved_ys : straight_all_ys;
    const int mid_y = use_paved ? ( paved_min_y + paved_max_y ) / 2 : OMT_SIZE / 2;
    data.road_center_y = mid_y;
    int right_sum_y = 0;
    int right_count = 0;
    int right_strict_sum_y = 0;
    int right_strict_count = 0;
    int left_sum_y = 0;
    int left_count = 0;
    for( int y : chosen ) {
        if( y >= mid_y ) {
            right_sum_y += y;
            ++right_count;
            if( y > mid_y ) {
                right_strict_sum_y += y;
                ++right_strict_count;
            }
        } else {
            left_sum_y += y;
            ++left_count;
        }
    }
    const point veh_nav = data.nav_to_map.inverse().transform( driven_veh.pos_abs().raw().xy() );
    // Bias to the right-hand lane center (avoiding the centerline when wider pavement exists).
    data.right_lane_bias = use_paved && veh_nav.y >= mid_y - 1 && right_count > 0;
    const int right_target_y = right_strict_count > 0 ?
                               ( right_strict_sum_y / right_strict_count ) :
                               ( right_sum_y / right_count );
    const int target_y = data.right_lane_bias ? right_target_y :
                         ( left_count > 0 ? ( left_sum_y / left_count ) :
                           ( right_count > 0 ? right_target_y : mid_y ) );
    data.goal_points[0] = point( OMT_SIZE, target_y );
    data.goal_points[1] = goal_transform.transform( point( x, target_y ) );
}

void vehicle::autodrive_controller::compute_driver_and_vehicle_caps( map &here )
{
    data.land_ok = ccb::domains::vehicles::kinematics::valid_wheel_config( driven_veh, here );
    data.water_ok = driven_veh.can_float( here );
    data.is_flying = ccb::domains::vehicles::kinematics::is_aircraft( driven_veh, here ) &&
                     driven_veh.is_flying_in_air();
    data.air_ok = data.is_flying;

    data.effective_driver_skill = compute_effective_driver_skill( driven_veh, driver );
    const float steering_eff = std::max( 0.0f,
                                         ccb::domains::vehicles::kinematics::steering_effectiveness( driven_veh, here ) );
    data.vehicle_agility = compute_vehicle_agility( driven_veh, here, steering_eff );

    // Match apply_pldrive_steering()'s 1..3 steering increment ceiling per turn.
    if( data.effective_driver_skill >= 6.0f && steering_eff >= 0.85f &&
        data.vehicle_agility >= 0.55f ) {
        data.max_steer = 3;
    } else if( data.effective_driver_skill >= 2.5f && steering_eff >= 0.65f &&
               data.vehicle_agility >= 0.35f ) {
        data.max_steer = 2;
    } else {
        data.max_steer = 1;
    }

    const int safe_tps = std::max( MIN_SPEED_TPS, driven_veh.safe_velocity( here ) / VMIPH_PER_TPS );
    const bool afloat = data.water_ok && !data.land_ok;
    const int eco_tps = compute_eco_cruise_tps( driven_veh, here, safe_tps, afloat, data.is_flying );
    const float surface_factor = sample_corridor_surface_factor( driven_veh, here, data,
                                 data.is_flying );
    const float skill_factor = std::clamp( 0.48f + 0.055f * data.effective_driver_skill, 0.48f, 1.05f );
    const float agility_factor = std::clamp( 0.45f + 0.55f * data.vehicle_agility, 0.45f, 1.00f );
    const int max_cap = data.is_flying ? MAX_AIR_SPEED_TPS : MAX_CRUISE_SPEED_TPS;
    const int cruise_tps = std::clamp(
                               static_cast<int>( std::lround( eco_tps * surface_factor * skill_factor * agility_factor ) ),
                               MIN_SPEED_TPS, std::min( safe_tps, max_cap ) );
    const float maneuver_share = 0.45f + 0.20f * std::clamp( data.effective_driver_skill / 10.0f, 0.0f,
                                 1.0f );
    const int maneuver_cap = data.is_flying ? MAX_AIR_SPEED_TPS : MAX_MANEUVER_SPEED_TPS;
    const int maneuver_floor = std::min( safe_tps, BASE_CAUTIOUS_SPEED_TPS );
    data.base_cautious_speed_tps = std::clamp(
                                       static_cast<int>( std::lround( cruise_tps * maneuver_share ) ),
                                       maneuver_floor, std::min( safe_tps, maneuver_cap ) );
    data.max_cautious_speed_tps = data.base_cautious_speed_tps;
    data.max_greedy_speed_tps = std::max( data.base_cautious_speed_tps, cruise_tps );
    data.acceleration.resize( std::max( 1, data.max_cautious_speed_tps ) );
    for( int speed_tps = 0; speed_tps < static_cast<int>( data.acceleration.size() ); speed_tps++ ) {
        data.acceleration[speed_tps] = driven_veh.acceleration( here, true, speed_tps * VMIPH_PER_TPS );
    }
}

void vehicle::autodrive_controller::precompute_data( map &here )
{
    const tripoint_abs_omt current_omt = driven_veh.pos_abs_omt();
    const tripoint_abs_omt next_omt = driver.mind().omt_path.back();
    const tripoint_abs_omt next_next_omt = driver.mind().omt_path.size() >= 2 ?
                                           driver.mind().omt_path[driver.mind().omt_path.size() - 2] : next_omt;
    if( current_omt != data.current_omt || next_omt != data.next_omt ||
        next_next_omt != data.next_next_omt ) {
        data.current_omt = current_omt;
        data.next_omt = next_omt;
        data.next_next_omt = next_next_omt;
        for( orientation dir : all_orientations() ) {
            data.profile( dir ) = compute_profile( here, dir );
        }
        // initialize navigation data (obstacles first so surface sampling skips blocked tiles)
        data.land_ok = ccb::domains::vehicles::kinematics::valid_wheel_config( driven_veh, here );
        data.water_ok = driven_veh.can_float( here );
        data.is_flying = ccb::domains::vehicles::kinematics::is_aircraft( driven_veh, here ) &&
                         driven_veh.is_flying_in_air();
        data.air_ok = data.is_flying;
        compute_coordinates();
        compute_obstacles( here );
        compute_driver_and_vehicle_caps( here );
        compute_clearance_field();
        compute_valid_positions();
        compute_goal_zone();
        data.need_dynamic_replan = false;
        data.recovery_clear_turns = 0;
        data.path.clear();
    } else if( data.need_dynamic_replan || has_untracked_creature_ahead( here ) ) {
        refresh_dynamic_obstacles( here );
        data.need_dynamic_replan = false;
        data.path.clear();
        in_greedy_mode = false;
    }
}
