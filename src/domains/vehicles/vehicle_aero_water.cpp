#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"


#include "domains/vehicles/vehicle_internal.h"

using namespace ccb::internal::vehicle_split;

static const proficiency_id proficiency_prof_aircraft_mechanic( "prof_aircraft_mechanic" );
static const vpart_location_id vpart_location_center( "center" );

static double tile_to_width( int tiles )
{
    if( tiles < 1 ) {
        return 0.1;
    } else if( tiles < 6 ) {
        return 0.5 + 0.4 * tiles;
    } else {
        return 2.5 + 0.15 * ( tiles - 5 );
    }
}

static constexpr int minrow = -122;

static constexpr int maxrow = 122;

namespace
{
struct drag_column {
    int pro = minrow;
    int hboard = minrow;
    int fboard = minrow;
    int aisle = minrow;
    int seat = minrow;
    int exposed = minrow;
    int roof = minrow;
    int shield = minrow;
    int turret = minrow;
    int panel = minrow;
    int windmill = minrow;
    int sail = minrow;
    int rotor = minrow;
    int last = maxrow;
    int lastpart = maxrow;
};
} // namespace

double ccb::domains::vehicles::kinematics::coeff_air_drag( const vehicle &veh_self )
{
    if( !veh_self.coeff_air_dirty ) {
        return veh_self.coefficient_air_resistance;
    }
    constexpr double c_air_base = 0.25;
    constexpr double c_air_mod = 0.1;
    constexpr double base_height = 1.4;
    constexpr double aisle_height = 0.6;
    constexpr double fullboard_height = 0.5;
    constexpr double roof_height = 0.1;
    constexpr double windmill_height = 0.7;
    constexpr double sail_height = 0.8;
    constexpr double rotor_height = 0.6;

    std::vector < int > structure_indices = veh_self.all_parts_at_location( vpart_location_structure );
    int width = veh_self.mount_max.y() - veh_self.mount_min.y() + 1;
    int length = veh_self.mount_max.x() - veh_self.mount_min.x() + 1;
    // a mess of lambdas to make the next bit slightly easier to read
    const auto d_exposed = [&]( const vehicle_part & p ) {
        // if it's not inside, it's a center location, and it doesn't need a roof, it's exposed
        if( p.info().location != vpart_location_center ) {
            return false;
        }
        return !( p.inside || p.info().has_flag( "NO_ROOF_NEEDED" ) ||
                  p.info().has_flag( "WINDSHIELD" ) ||
                  p.info().has_flag( "OPENABLE" ) );
    };

    const auto d_protrusion = [&]( std::vector < int > parts_at ) {
        if( parts_at.size() > 1 ) {
            return false;
        } else {
            return veh_self.parts[ parts_at.front() ].info().has_flag( "PROTRUSION" );
        }
    };
    const auto d_check_min = [&]( int &value, const vehicle_part & p, bool test ) {
        value = std::min( value, test ? p.mount.x() - veh_self.mount_min.x() : maxrow );
    };
    const auto d_check_max = [&]( int &value, const vehicle_part & p, bool test ) {
        value = std::max( value, test ? p.mount.x() - veh_self.mount_min.x() : minrow );
    };

    // raycast down each column. the least drag vehicle has halfboard, windshield, seat with roof,
    // windshield, halfboard and is twice as long as it is wide.
    // find the first instance of each item and compare against the ideal configuration.
    std::vector < drag_column > drag( width );
    for( int p : structure_indices ) {
        if( veh_self.parts[ p ].removed || veh_self.parts[ p ].is_fake ) {
            continue;
        }
        int col = veh_self.parts[ p ].mount.y() - veh_self.mount_min.y();
        std::vector<int> parts_at = veh_self.parts_at_relative( veh_self.parts[ p ].mount_pos3(), true );
        d_check_min( drag[ col ].pro, veh_self.parts[ p ], d_protrusion( parts_at ) );
        for( int pa_index : parts_at ) {
            const vehicle_part &pa = veh_self.parts[ pa_index ];
            d_check_max( drag[ col ].hboard, pa, pa.info().has_flag( "HALF_BOARD" ) );
            d_check_max( drag[ col ].fboard, pa, pa.info().has_flag( "FULL_BOARD" ) );
            d_check_max( drag[ col ].aisle, pa, pa.info().has_flag( "AISLE" ) );
            d_check_max( drag[ col ].shield, pa, pa.info().has_flag( "WINDSHIELD" ) &&
                         pa.is_available() );
            d_check_max( drag[ col ].seat, pa, pa.info().has_flag( "SEAT" ) ||
                         pa.info().has_flag( "BED" ) );
            d_check_max( drag[ col ].turret, pa, pa.info().location == vpart_location_on_roof &&
                         !pa.info().has_flag( "SOLAR_PANEL" ) );
            d_check_max( drag[ col ].roof, pa, pa.info().has_flag( "ROOF" ) );
            d_check_max( drag[ col ].panel, pa, pa.info().has_flag( "SOLAR_PANEL" ) );
            d_check_max( drag[ col ].windmill, pa, pa.info().has_flag( "WIND_TURBINE" ) );
            d_check_max( drag[ col ].rotor, pa, pa.info().has_flag( "ROTOR" ) );
            d_check_max( drag[ col ].sail, pa, pa.info().has_flag( "WIND_POWERED" ) );
            d_check_max( drag[ col ].exposed, pa, d_exposed( pa ) );
            d_check_min( drag[ col ].last, pa, pa.info().has_flag( "LOW_FINAL_AIR_DRAG" ) ||
                         pa.info().has_flag( "HALF_BOARD" ) );
            d_check_min( drag[ col ].lastpart, pa, true );
        }
    }
    double height = 0;
    double c_air_drag = 0;
    // tally the results of each row and prorate them relative to vehicle width
    for( drag_column &dc : drag ) {
        // even as m_debug you rarely want to see this
        add_msg_debug( debugmode::DF_VEHICLE_DRAG,
                       "veh %: pro %d, hboard %d, fboard %d, shield %d, seat %d, roof %d, aisle %d, turret %d, panel %d, exposed %d, last %d\n",
                       veh_self.name, dc.pro, dc.hboard, dc.fboard, dc.shield, dc.seat, dc.roof, dc.aisle, dc.turret, dc.panel,
                       dc.exposed, dc.last );

        double c_air_drag_c = c_air_base;
        // rams in front of the vehicle mildly worsens air drag
        c_air_drag_c += ( dc.pro > dc.hboard ) ? c_air_mod : 0;
        // not having halfboards in front of any windshields or fullboards moderately worsens
        // air drag
        c_air_drag_c += ( std::max( { dc.hboard, dc.fboard, dc.shield } ) != dc.hboard ) ? 2 * c_air_mod :
                        0;
        // not having windshields in front of seats severely worsens air drag
        c_air_drag_c += ( dc.shield < dc.seat ) ? 3 * c_air_mod : 0;
        // missing roofs and open doors severely worsen air drag
        c_air_drag_c += ( dc.exposed > minrow ) ? 3 * c_air_mod : 0;
        // being twice as long as wide mildly reduces air drag
        c_air_drag_c -= ( length >= 2 * width ) ? c_air_mod : 0;
        // trunk doors and halfboards at the tail mildly reduce air drag
        c_air_drag_c -= ( dc.last == dc.lastpart ) ? c_air_mod : 0;
        // turrets severely worsen air drag
        c_air_drag_c += ( dc.turret > minrow ) ? 3 * c_air_mod : 0;
        // having a windmill is terrible for your drag
        c_air_drag_c += ( dc.windmill > minrow ) ? 5 * c_air_mod : 0;
        // rotors are not great for drag!
        c_air_drag_c += ( dc.rotor > minrow ) ? 6 * c_air_mod : 0;
        // having a sail is terrible for your drag
        c_air_drag_c += ( dc.sail > minrow ) ? 7 * c_air_mod : 0;
        c_air_drag += c_air_drag_c;
        // vehicles are 1.4m tall
        double c_height = base_height;
        // plus a bit for a roof
        c_height += ( dc.roof > minrow ) ? roof_height : 0;
        // plus a lot for an aisle
        c_height += ( dc.aisle > minrow ) ?  aisle_height : 0;
        // or fullboards
        c_height += ( dc.fboard > minrow ) ? fullboard_height : 0;
        // and a little for anything on the roof
        c_height += ( dc.turret > minrow ) ? 2 * roof_height : 0;
        // solar panels are better than turrets or floodlights, though
        c_height += ( dc.panel > minrow ) ? roof_height : 0;
        // windmills are tall, too
        c_height += ( dc.windmill > minrow ) ? windmill_height : 0;
        c_height += ( dc.rotor > minrow ) ? rotor_height : 0;
        // sails are tall, too
        c_height += ( dc.sail > minrow ) ? sail_height : 0;
        height += c_height;
    }
    constexpr double air_density = 1.29; // kg/m^3
    // prorate per row height and c_air_drag
    height /= width;
    c_air_drag /= width;
    double cross_area = height * tile_to_width( width );
    add_msg_debug( debugmode::DF_VEHICLE_DRAG,
                   "%s: height %3.2fm, width %3.2fm (%d tiles), c_air %3.2f\n", veh_self.name, height,
                   tile_to_width( width ), width, c_air_drag );
    if( !veh_self.balloons.empty() ) {
        c_air_drag += ccb::domains::vehicles::kinematics::coeff_balloon_drag( veh_self );
    }
    // F_air_drag = c_air_drag * cross_area * 1/2 * air_density * v^2
    // coeff_air_resistance = c_air_drag * cross_area * 1/2 * air_density
    veh_self.coefficient_air_resistance = std::max( 0.1, c_air_drag * cross_area * 0.5 * air_density );
    veh_self.coeff_air_dirty = false;
    return veh_self.coefficient_air_resistance;
}

double ccb::domains::vehicles::kinematics::coeff_balloon_drag( const vehicle &/*veh_self*/ )
{
    // Matches CBN's effective behaviour: CBN computes pow( volume, 2 / 3 ),
    // where the integer division evaluates the exponent as 0 and leaves a
    // small constant extra drag.  A true 2/3-power frontal-area term would be
    // an order of magnitude too strong for the existing drag model, so keep
    // the same constant as CBN instead of "fixing" the exponent.
    return 1.0;
}

double ccb::domains::vehicles::kinematics::coeff_rolling_drag( const vehicle &veh_self,  map &here )
{
    if( !veh_self.coeff_rolling_dirty ) {
        return veh_self.coefficient_rolling_resistance;
    }
    constexpr double wheel_ratio = 1.25;
    constexpr double base_wheels = 4.0;
    // SAE J2452 measurements are in F_rr = N * C_rr * 0.000225 * ( v + 33.33 )
    // Don't ask me why, but it's the numbers we have. We want N * C_rr * 0.000225 here,
    // and N is mass * accel from gravity (aka weight)
    constexpr double sae_ratio = 0.000225;
    constexpr double newton_ratio = accel_g * sae_ratio;
    double wheel_factor = 0;
    if( veh_self.wheelcache.empty() ) {
        wheel_factor = 50;
    } else {
        // should really sum each wheel's c_rolling_resistance * its share of vehicle mass
        for( int wheel : veh_self.wheelcache ) {
            wheel_factor += veh_self.parts[wheel].rolling_resistance();
        }
        // mildly increasing rolling resistance for vehicles with more than 4 wheels and mildly
        // decrease it for vehicles with less
        wheel_factor *= wheel_ratio /
                        ( base_wheels * wheel_ratio - base_wheels + veh_self.wheelcache.size() );
    }
    veh_self.coefficient_rolling_resistance = newton_ratio * wheel_factor * to_kilogram( veh_self.total_mass( here ) );
    veh_self.coeff_rolling_dirty = false;
    return veh_self.coefficient_rolling_resistance;
}

double ccb::domains::vehicles::kinematics::water_hull_height( const vehicle &veh_self,  map &here )
{
    if( veh_self.coeff_water_dirty ) {
        ccb::domains::vehicles::kinematics::coeff_water_drag( veh_self,  here );
    }
    return veh_self.hull_height;
}

double ccb::domains::vehicles::kinematics::water_draft( const vehicle &veh_self,  map &here )
{
    if( veh_self.coeff_water_dirty ) {
        ccb::domains::vehicles::kinematics::coeff_water_drag( veh_self,  here );
    }
    return veh_self.draft_m;
}

bool vehicle::can_float( map &here ) const
{
    if( coeff_water_dirty ) {
        ccb::domains::vehicles::kinematics::coeff_water_drag( *this,  here );
    }
    // Someday I'll deal with submarines, but now, you can only float if you have freeboard
    return draft_m < hull_height;
}

// apologies for the imperial measurements, they'll get converted before used finally in the vehicle speed at the end of the function.
// sources for the equations to calculate rotor lift thrust were only available in imperial, and the constants used are designed for that.
// r= radius or d = diameter of rotor blades.
// area A [ft^2] = Pi * r^2 -or- A [ft^2] = (Pi/4) * D^2
// Power loading [hp/ft^2] = power( in hp ) / A
// thrust loading [lb/hp]= 8.6859 * Power loading^(-0.3107)
// Lift = Thrust loading * power >>>[lb] = [lb/hp] * [hp]

double vehicle::lift_thrust_of_rotorcraft( map &here, const bool fuelled, const bool safe ) const
{
    int rotor_area_in_feet = 0;
    for( const int rotor : rotors ) {
        double rotor_diameter_in_feet = ( parts[rotor].info().rotor_info->rotor_diameter +
                                          parts[rotor].info().bonus ) * 3.28084;
        rotor_area_in_feet += ( M_PI / 4 ) * std::pow( rotor_diameter_in_feet, 2 );
    }
    if( rotor_area_in_feet == 0 ) {
        return 0.0;
    }
    // take off 15 % due to the imaginary tail rotor power.
    double engine_power_in_hp = 0.00134102 * units::to_watt( ccb::domains::vehicles::kinematics::total_power( *this,  here, fuelled, safe ) );
    if( engine_power_in_hp <= 0 ) {
        return 0.0;
    }
    // lift_thrust in lbthrust
    double lift_thrust = ( 8.8658 * std::pow( engine_power_in_hp / rotor_area_in_feet,
        -0.3107 ) ) * engine_power_in_hp;
    add_msg_debug( debugmode::DF_VEHICLE,
                   "lift thrust in lbs of %s = %f, rotor area in feet : %d, engine power in hp %f, thrust in newtons : %f",
                   name, lift_thrust, rotor_area_in_feet, engine_power_in_hp, lift_thrust * 4.45 );
    // convert to newtons.
    return lift_thrust * 4.45;
}

double ccb::domains::vehicles::kinematics::foward_thrust_of_propellers( const vehicle &veh_self,  map &here, const bool fuelled, const bool safe )
{
    double propeller_area_in_feet = 0.0;
    for( const int propeller : veh_self.propellers ) {
        const vehicle_part &vp = veh_self.parts[propeller];
        if( vp.is_broken() || vp.removed || !vp.info().propeller_info ) {
            continue;
        }
        double diameter_in_feet = ( vp.info().propeller_info->propeller_diameter +
                                    vp.info().bonus ) * 3.28084;
        propeller_area_in_feet += ( M_PI / 4 ) * std::pow( diameter_in_feet, 2 );
    }
    if( propeller_area_in_feet == 0 ) {
        return 0.0;
    }
    // Same thrust-loading model as rotor lift, applied to horizontal propellers.
    double engine_power_in_hp = 0.00134102 * units::to_watt( ccb::domains::vehicles::kinematics::total_power( veh_self,  here, fuelled, safe ) );
    if( engine_power_in_hp <= 0 ) {
        return 0.0;
    }
    double forward_thrust = ( 8.8658 * std::pow( engine_power_in_hp / propeller_area_in_feet,
        -0.3107 ) ) * engine_power_in_hp;
    return forward_thrust * 4.45;
}

double ccb::domains::vehicles::kinematics::total_aircraft_thrust( const vehicle &veh_self,  map &here, const bool fuelled, const bool safe )
{
    return veh_self.lift_thrust_of_rotorcraft( here, fuelled, safe ) +
           ccb::domains::vehicles::kinematics::foward_thrust_of_propellers( veh_self,  here, fuelled, safe );
}

bool vehicle::has_sufficient_rotorlift( map &here ) const
{
    // comparison of newton to newton - convert kg to newton.
    return lift_thrust_of_rotorcraft( here, true ) > to_kilogram( total_mass( here ) ) * 9.8;
}

double vehicle::total_balloon_lift() const
{
    // Buoyant lift in newtons. Each balloon part declares a "balloon_height" value
    // which we treat as the effective volume of lifting gas in cubic meters.
    // Net lift of a helium/hydrogen envelope near sea level is roughly 1.1 kg/m^3.
    // Damaged envelopes leak gas, scaling lift down with their remaining health.
    constexpr double net_lift_kg_per_m3 = 1.1;
    double lift_kg = 0.0;
    for( const int balloon : balloons ) {
        const vehicle_part &vp = parts[balloon];
        if( vp.is_broken() || vp.removed ) {
            continue;
        }
        if( !vp.info().balloon_info ) {
            continue;
        }
        lift_kg += vp.info().balloon_info->height * net_lift_kg_per_m3 * vp.health_percent();
    }
    // convert to newtons.
    return lift_kg * 9.8;
}

bool vehicle::has_sufficient_balloonlift( map &here ) const
{
    // comparison of newton to newton - convert kg to newton.
    return total_balloon_lift() >= to_kilogram( total_mass( here ) ) * 9.8;
}

bool vehicle::is_airship( map &here ) const
{
    // A lighter-than-air craft floats on its balloons and is steered by propellers.
    // Buoyancy keeps it aloft whether or not a pilot is aboard, so - matching CBN -
    // we do not require a driver here. Without a pilot it simply hovers in place
    // instead of crashing (see issue #74).
    return !balloons.empty() && has_sufficient_balloonlift( here );
}

bool vehicle::is_rotorcraft( map &here ) const
{
    // A genuine rotorcraft: rotors provide enough lift to fly.  Lighter-than-air
    // airships are handled separately by @ref is_airship() so that they do not
    // inherit helicopter logic (hover fuel, rotor efficiency curves, etc.).
    return !rotors.empty() && has_sufficient_rotorlift( here );
}

bool ccb::domains::vehicles::kinematics::is_aircraft( const vehicle &veh_self,  map &here )
{
    // Like CBN, flightworthiness depends only on having enough lift, not on a
    // pilot being seated. An unmanned craft with sufficient lift hovers rather
    // than dropping out of the sky.
    return veh_self.is_rotorcraft( here ) || veh_self.is_airship( here );
}

bool vehicle::is_flyable() const
{
    return flyable;
}

void ccb::domains::vehicles::kinematics::set_flyable( vehicle &veh_self,  bool val )
{
    veh_self.flyable = val;
}

int ccb::domains::vehicles::kinematics::get_z_change( const vehicle &veh_self )
{
    return veh_self.requested_z_change;
}

bool ccb::domains::vehicles::kinematics::would_install_prevent_flyable( const vehicle &veh_self,  const vpart_info &vpinfo, const Character &pc )
{
    if( veh_self.flyable && !veh_self.rotors.empty() && !( vpinfo.has_flag( "SIMPLE_PART" ) ||
                                         vpinfo.has_flag( "AIRCRAFT_REPAIRABLE_NOPROF" ) ) ) {
        return !pc.has_proficiency( proficiency_prof_aircraft_mechanic );
    } else {
        return false;
    }
}

bool ccb::domains::vehicles::kinematics::would_repair_prevent_flyable( const vehicle &veh_self,  const vehicle_part &vp, const Character &pc )
{
    if( veh_self.flyable && !veh_self.rotors.empty() ) {
        if( vp.info().has_flag( "SIMPLE_PART" ) ||
            vp.info().has_flag( "AIRCRAFT_REPAIRABLE_NOPROF" ) ) {
            return false;
        } else {
            return !pc.has_proficiency( proficiency_prof_aircraft_mechanic );
        }
    } else {
        return false;
    }
}

bool ccb::domains::vehicles::kinematics::would_removal_prevent_flyable( const vehicle &veh_self,  const vehicle_part &vp, const Character &pc )
{
    if( veh_self.flyable && !veh_self.rotors.empty() && !vp.info().has_flag( "SIMPLE_PART" ) ) {
        return !pc.has_proficiency( proficiency_prof_aircraft_mechanic );
    } else {
        return false;
    }
}

bool vehicle::is_flying_in_air() const
{
    return is_flying;
}

void ccb::domains::vehicles::kinematics::set_flying( vehicle &veh_self,  bool new_flying_value )
{
    veh_self.is_flying = new_flying_value;
}

bool vehicle::is_watercraft() const
{
    return in_deep_water || ( in_water && wheelcache.empty() );
}

bool vehicle::is_in_water( bool deep_water ) const
{
    return deep_water ? in_deep_water : in_water;
}

bool ccb::domains::vehicles::kinematics::can_control_in_air( const vehicle &veh_self,  const Character &pc )
{
    for( const int index : veh_self.control_req_parts ) {
        for( const proficiency_id prof : veh_self.parts[index].info().control_air.proficiencies ) {
            if( pc.get_proficiency_practice( prof ) <= 0.0f ) {
                return false;
            }
        }
        for( const std::pair < string_id < Skill>, int > &skill : veh_self.parts[index].info().control_air.skills ) {
            if( pc.get_skill_level( skill.first ) < skill.second ) {
                return false;
            }
        }
    }
    return true;
}

bool ccb::domains::vehicles::kinematics::can_control_on_land( const vehicle &veh_self,  const Character &pc )
{
    for( const int index : veh_self.control_req_parts ) {
        for( const proficiency_id prof : veh_self.parts[index].info().control_land.proficiencies ) {
            if( !pc.has_proficiency( prof ) ) {
                return false;
            }
        }
        for( const std::pair < string_id < Skill>,
             int > &skill : veh_self.parts[index].info().control_land.skills ) {
            if( pc.get_skill_level( skill.first ) < skill.second ) {
                return false;
            }
        }
    }
    return true;
}

double ccb::domains::vehicles::kinematics::coeff_water_drag( const vehicle &veh_self,  map &here )
{
    if( !veh_self.coeff_water_dirty ) {
        return veh_self.coefficient_water_resistance;
    }
    int structural_part_count = 0;
    for( int structural_part_idx : veh_self.all_parts_at_location( vpart_location_structure ) ) {
        const vehicle_part &vp = veh_self.part( structural_part_idx );
        const vpart_info &vpi = vp.info();
        if( !vp.has_flag( vp_flag::carried_flag ) &&
            !vpi.has_flag( "PROTRUSION" ) ) {
            ++structural_part_count;
        }
    }
    if( structural_part_count == 0 ) {
        // Invalid vehicle.  Return some default values.  Sinks.
        veh_self.coeff_water_dirty = false;
        veh_self.hull_height = 0.3;
        veh_self.draft_m = 1.0;
        veh_self.coefficient_water_resistance = 1250.0;
        return veh_self.coefficient_water_resistance;
    }
    double hull_coverage = static_cast < double >( veh_self.floating.size() ) / structural_part_count;

    int tile_width = veh_self.mount_max.y() - veh_self.mount_min.y() + 1;
    double width_m = tile_to_width( tile_width );

    // actual area of the hull in m^2 (handles non-rectangular shapes)
    // footprint area in tiles = tile width * tile length
    // effective footprint percent = # of structure tiles / footprint area in tiles
    // actual hull area in m^2 = footprint percent * length in meters * width in meters
    // length in meters = length in tiles
    // actual area in m = # of structure tiles * length in tiles * width in meters /
    //                    ( length in tiles * width in tiles )
    // actual area in m = # of structure tiles * width in meters / width in tiles
    double actual_area_m = width_m * structural_part_count / tile_width;

    // effective hull area is actual hull area * hull coverage
    double hull_area_m   = actual_area_m * std::max( 0.1, hull_coverage );
    // Treat the hullform as a simple cuboid to calculate displaced depth of
    // water.
    // Apply Archimedes' principle (mass of water displaced is mass of vehicle).
    // area * depth = hull_volume = water_mass / water density
    // water_mass = vehicle_mass
    // area * depth = vehicle_mass / water_density
    // depth = vehicle_mass / water_density / area
    constexpr double water_density = 1000.0; // kg/m^3
    veh_self.draft_m = to_kilogram( veh_self.total_mass( here ) ) / water_density / hull_area_m;
    // increase the streamlining as more of the boat is covered in boat boards
    double c_water_drag = 1.25 - hull_coverage;
    // hull height starts at 0.3m and goes up as you add more boat boards
    veh_self.hull_height = 0.3 + 0.5 * hull_coverage;
    // F_water_drag = c_water_drag * cross_area * 1/2 * water_density * v^2
    // coeff_water_resistance = c_water_drag * cross_area * 1/2 * water_density
    veh_self.coefficient_water_resistance = c_water_drag * width_m * veh_self.draft_m * 0.5 * water_density;
    veh_self.coeff_water_dirty = false;
    return veh_self.coefficient_water_resistance;
}
