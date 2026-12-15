#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/character/character_action_guard.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <unordered_set>

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/map/tileray.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_drivetrain.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_types.h"
#include "sim/world/world_runtime.h"

static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_pet( "pet" );

static const itype_id fuel_type_animal( "animal" );

static const proficiency_id proficiency_prof_boat_pilot( "prof_boat_pilot" );
static const proficiency_id proficiency_prof_driver( "prof_driver" );

static const skill_id skill_driving( "driving" );

static const ter_str_id ter_t_railroad_track( "t_railroad_track" );
static const ter_str_id ter_t_railroad_track_d( "t_railroad_track_d" );
static const ter_str_id ter_t_railroad_track_d1( "t_railroad_track_d1" );
static const ter_str_id ter_t_railroad_track_d2( "t_railroad_track_d2" );
static const ter_str_id ter_t_railroad_track_d_on_tie( "t_railroad_track_d_on_tie" );
static const ter_str_id ter_t_railroad_track_h( "t_railroad_track_h" );
static const ter_str_id ter_t_railroad_track_h_on_tie( "t_railroad_track_h_on_tie" );
static const ter_str_id ter_t_railroad_track_on_tie( "t_railroad_track_on_tie" );
static const ter_str_id ter_t_railroad_track_v( "t_railroad_track_v" );
static const ter_str_id ter_t_railroad_track_v_on_tie( "t_railroad_track_v_on_tie" );

monster *ccb::domains::vehicles::fuel::get_harnessed_animal( const vehicle &veh_self,
        const map &here )
{
    for( size_t e = 0; e < veh_self.parts.size(); e++ ) {
        const vehicle_part &vp = veh_self.parts[ e ];
        if( vp.info().fuel_type == fuel_type_animal ) {
            monster *mon = veh_self.get_monster( here, e );
            if( mon && mon->has_effect( effect_harnessed ) && mon->has_effect( effect_pet ) ) {
                return mon;
            }
        }
    }
    return nullptr;
}

void ccb::domains::vehicles::kinematics::selfdrive( vehicle &veh_self,  map &here, const int trn,
        const int acceleration )
{
    if( !veh_self.is_towed() && !veh_self.magic &&
        !ccb::domains::vehicles::fuel::get_harnessed_animal( veh_self,  here ) &&
        empty( veh_self.get_avail_parts( "AUTOPILOT" ) ) ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self );
        return;
    }
    if( trn != 0 ) {
        if( ccb::domains::vehicles::kinematics::steering_effectiveness( veh_self,  here ) <= 0 ) {
            return; // no steering
        }
        ccb::domains::vehicles::kinematics::turn( veh_self,  trn * ::vehicles::steer_increment );
    }
    if( acceleration != 0 ) {
        if( !veh_self.is_towed() ) {
            const int thr_amount = std::abs( veh_self.velocity ) < 2000 ? 400 : 500;
            ccb::domains::vehicles::kinematics::cruise_thrust( veh_self,  here, -acceleration * thr_amount );
        } else {
            ccb::domains::vehicles::kinematics::thrust( veh_self,  here, -acceleration );
        }
    }
    // TODO: Actually check if we're on land on water (or disable water-skidding)
    if( veh_self.skidding &&
        ccb::domains::vehicles::kinematics::valid_wheel_config( veh_self,  here ) ) {
        const float handling_diff = ccb::domains::vehicles::kinematics::handling_difficulty( veh_self,
                                    here );
        if( handling_diff * ccb::sim::random::range( here.world(),  1, 10 ) < 15 ) {
            veh_self.velocity = static_cast<int>( veh_self.forward_velocity() );
            veh_self.skidding = false;
            veh_self.move.init( veh_self.turn_dir );
        }
    }
}

bool ccb::domains::vehicles::kinematics::check_is_heli_landed( vehicle &veh_self,  map &here )
{
    if( !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, veh_self.pos_bub( here ) ) ) {
        veh_self.is_flying = false;
        return true;
    }
    return false;
}

bool ccb::domains::vehicles::kinematics::check_heli_descend( const vehicle &veh_self,  map &here,
        Character &p )
{
    if( !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
        debugmsg( "A vehicle is somehow flying without being an aircraft" );
        return true;
    }
    int count = 0;
    int air_count = 0;
    const creature_tracker *creatures = here.world() != nullptr ? here.world()->creatures() : nullptr;
    for( const tripoint_abs_ms &pt : veh_self.get_points( true ) ) {
        const tripoint_bub_ms pos = here.get_bub( pt );
        tripoint_bub_ms below( pos + tripoint::below );
        if( pt.z() < here.min_z() || !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, pos ) ) {
            p.add_msg_if_player( _( "You are already landed!" ) );
            return false;
        }
        const optional_vpart_position ovp = here.veh_at( below );
        if( ccb::domains::maps::impassable_ter_furn( here,  below ) || ovp ||
            ( creatures != nullptr && creatures->creature_at( below ) ) ) {
            p.add_msg_if_player( m_bad,
                                 _( "It would be unsafe to try and land when there are obstacles below you." ) );
            return false;
        }
        if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, below ) ) {
            air_count++;
        }
        count++;
    }
    if( veh_self.velocity > 0 && air_count != count ) {
        p.add_msg_if_player( m_bad, _( "It would be unsafe to try and land while you are moving." ) );
        return false;
    }
    return true;

}

bool ccb::domains::vehicles::kinematics::check_heli_ascend( const vehicle &veh_self,  map &here,
        Character &p )
{
    if( !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
        debugmsg( "A vehicle is somehow flying without being an aircraft" );
        return true;
    }
    if( veh_self.velocity != 0 && !veh_self.is_flying_in_air() ) {
        p.add_msg_if_player( m_bad, _( "It would be unsafe to try and take off while you are moving." ) );
        return false;
    }
    if( veh_self.sm_pos.z() + 1 >= here.max_z() ) {
        return false; // don't allow trying to ascend to max zlevel
    }
    const double step = ccb::domains::vehicles::drivetrain::floor_height_m;
    if( !veh_self.can_climb_to( here, veh_self.pos_bub( here ) + tripoint::above,
                                veh_self.operating_altitude( here ) + step ) ) {
        p.add_msg_if_player( m_bad, _( "The %s has reached its climb limit." ), veh_self.name );
        return false;
    }
    const creature_tracker *creatures = here.world() != nullptr ? here.world()->creatures() : nullptr;
    for( const tripoint_abs_ms &pt : veh_self.get_points( true ) ) {
        const tripoint_bub_ms pos = here.get_bub( pt );
        const tripoint_bub_ms above( pos + tripoint::above );
        if( !here.inbounds_z( above.z() ) ||
            here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, pos ) ||
            ccb::domains::maps::impassable_ter_furn( here,  above ) ||
            here.veh_at( above ) ||
            ( creatures != nullptr && creatures->creature_at( above ) ) ) {
            p.add_msg_if_player( m_bad,
                                 _( "It would be unsafe to try and ascend when there are obstacles above you." ) );
            return false;
        }
    }
    return true;
}

namespace
{

bool apply_pldrive_steering( vehicle &veh_self, map &here, Character &driver,
                             units::angle turn_delta, float effective_driver_skill,
                             float handling_diff, bool non_prof_fumble,
                             std::optional<vehicle_turning_arc> &assisted_arc )
{
    float eff = ccb::domains::vehicles::kinematics::steering_effectiveness( veh_self,  here );
    if( eff == -2 ) {
        driver.add_msg_if_player( m_info,
                                  _( "You cannot steer an animal-drawn vehicle with no animal harnessed." ) );
        return false;
    }

    if( eff < 0 ) {
        driver.add_msg_if_player( m_info,
                                  _( "This vehicle has no steering system installed, you can't turn it." ) );
        return false;
    }

    if( eff == 0 ) {
        driver.add_msg_if_player( m_bad, _( "The steering is completely broken!" ) );
        return false;
    }

    // If you've got more moves than speed, it's most likely time stop
    // Let's get rid of that
    driver.set_moves( std::min( driver.get_moves(), driver.get_speed() ) );

    ///\EFFECT_DEX reduces chance of losing control of vehicle when turning

    ///\EFFECT_PER reduces chance of losing control of vehicle when turning

    ///\EFFECT_DRIVING reduces chance of losing control of vehicle when turning
    float skill = std::min( 10.0f, effective_driver_skill +
                            ( driver.get_dex() + driver.get_per() ) / 10.0f );
    float penalty = rng_float( driver.world(),  0.0f, handling_diff ) - skill;

    int cost;
    if( penalty > 0.0f ) {
        // At 10 penalty (rather hard to get), we're taking 4 turns per turn
        cost = 100 * ( 1.0f + penalty / 2.5f );
    } else {
        // At 10 skill, with a perfect vehicle, we could turn up to 3 times per turn
        cost = std::max( driver.get_speed(), 100 ) * ( 1.0f - ( -penalty / 10.0f ) * 2 / 3 );
    }

    // Chance to fumble steering when in a non-proficient vehicle, or in difficult conditions
    if( non_prof_fumble || penalty > skill || ( penalty > 0 && cost > 400 ) ) {
        int fumble_roll = ccb::sim::random::range( driver.world(),  0, 6 );
        int fumble_factor = 0;
        int fumble_time = 1;
        if( fumble_roll <= 1 ) {
            // On a 0 or 1, fumble briefly instead of steering for 1 turn
            driver.add_msg_if_player( m_warning, _( "You fumble with the %s's controls." ), veh_self.name );
        } else if( fumble_roll <= 4 ) {
            // On a 2, 3, or 4, steer as intended but take 2 turns to do it
            driver.add_msg_if_player( m_warning, _( "You turn slower than you meant to." ) );
            fumble_factor = 1;
            fumble_time = 2;
        } else {
            // On a 5 or 6, steer twice as far as you meant to, and take 2 turns to do it.
            driver.add_msg_if_player( m_warning, _( "You oversteer the %s!" ), veh_self.name );
            fumble_factor = 2;
            fumble_time = 2;
        }
        turn_delta *= fumble_factor;
        cost = std::max( cost, driver.get_moves() + fumble_time * 100 );
    } else if( ccb::sim::random::chance( driver.world(),  10 ) ) {
        // Don't warn all the time or it gets spammy
        if( cost >= driver.get_speed() * 2 ) {
            driver.add_msg_if_player( m_warning, _( "It takes you a very long time to steer the vehicle!" ) );
        } else if( cost >= driver.get_speed() * 1.5f ) {
            driver.add_msg_if_player( m_warning, _( "It takes you a long time to steer the vehicle!" ) );
        }
    }

    if( assisted_arc && turn_delta != 0_degrees ) {
        // Apply the same fumble/oversteer result as manual steering, but
        // spread the accepted turn over the arc's travelled distance.
        const double factor = to_radians( turn_delta ) / assisted_arc->remaining;
        assisted_arc->remaining *= factor;
        assisted_arc->curvature *= factor;
        veh_self.turning_arc = assisted_arc;
    } else {
        ccb::domains::vehicles::kinematics::turn( veh_self,  turn_delta );
    }

    // At most 3 turns per turn, because otherwise it looks really weird and jumpy
    driver.mod_moves( -std::max( cost, driver.get_speed() / 3 + 1 ) );
    return true;
}

} // namespace

void ccb::domains::vehicles::kinematics::pldrive( vehicle &veh_self,  map &here, Character &driver,
        const int trn, const int acceleration,
        const int z, std::optional<vehicle_turning_arc> assisted_arc )
{
    if( trn != 0 || acceleration > 0 || z != 0 || assisted_arc ) {
        veh_self.turning_arc.reset();
    }
    const character_action_guard driver_lifetime( driver );
    const safe_reference<vehicle> vehicle_lifetime = veh_self.get_safe_reference();
    bool is_non_proficient = false;
    float effective_driver_skill = driver.get_skill_level( skill_driving );
    float vehicle_proficiency;
    // Check if you're piloting on land or water, and reduce effective driving skill proportional to relevant proficiencies (10% Boat Proficiency = 10% driving skill on water)
    if( !driver.has_proficiency( proficiency_prof_driver ) && !veh_self.in_deep_water ) {
        is_non_proficient = true;
        vehicle_proficiency = driver.get_proficiency_practice( proficiency_prof_driver );
    } else if( !driver.has_proficiency( proficiency_prof_boat_pilot ) && veh_self.in_deep_water ) {
        is_non_proficient = true;
        vehicle_proficiency = driver.get_proficiency_practice( proficiency_prof_boat_pilot );
    }

    bool non_prof_fumble = false;
    float non_prof_penalty = 0;
    //If you lack the appropriate piloting proficiency, increase handling penalty, and roll chance to fumble while steering
    if( is_non_proficient ) {
        effective_driver_skill *= vehicle_proficiency;
        non_prof_penalty = std::max( 0.0f,
                                     ( 1.0f - vehicle_proficiency ) * 10.0f -
                                     ( driver.get_dex() + driver.get_per() ) * 0.25f );
        non_prof_fumble = ccb::sim::random::chance( driver.world(),  vehicle_proficiency * 12.0f +
                          ( driver.get_dex() + driver.get_per() ) * 0.5f + 6.0f );
        // Penalties mitigated by proficiency progress, and dex/per stats.
        // - Unskilled pilot at Per/Dex 4: 1-in-8 chance to fumble while turning
        // - Unskilled pilot at Per/Dex 8: 1-in-10
        // - Unskilled pilot at Per/Dex 12: 1-in-12
        // - 50% Skill at Per/Dex 4: 1-in-14 chance
        // - 50% Skill at Per/Dex 8: 1-in-16 chance
        // - 50% Skill at Per/Dex 12: 1-in-18 chance
    }
    if( z != 0 && ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
        driver.set_moves( std::min( driver.get_moves(), 0 ) );
        ccb::domains::vehicles::kinematics::thrust( veh_self,  here, 0, z );
        if( !driver_lifetime || !vehicle_lifetime ) {
            return;
        }
    }
    units::angle turn_delta = assisted_arc ? units::from_radians( assisted_arc->remaining ) :
                              ::vehicles::steer_increment * trn;
    const float handling_diff = ccb::domains::vehicles::kinematics::handling_difficulty( veh_self,
                                here ) + non_prof_penalty;
    if( turn_delta != 0_degrees ) {
        if( !apply_pldrive_steering( veh_self, here, driver, turn_delta, effective_driver_skill,
                                     handling_diff, non_prof_fumble, assisted_arc ) ) {
            return;
        }
    }

    if( acceleration != 0 ) {
        ccb::domains::vehicles::kinematics::cruise_thrust( veh_self,  here, -acceleration * 400 );
    }

    // TODO: Actually check if we're on land on water (or disable water-skidding)
    if( veh_self.skidding && trn != 0 &&
        ccb::domains::vehicles::kinematics::valid_wheel_config( veh_self,  here ) ) {
        ///\EFFECT_DEX increases chance of regaining control of a vehicle

        ///\EFFECT_DRIVING increases chance of regaining control of a vehicle
        if( handling_diff * ccb::sim::random::range( driver.world(),  1, 10 ) <
            driver.get_dex() + effective_driver_skill * 2 ) {
            driver.add_msg_if_player( _( "You regain control of the %s." ), veh_self.name );
            driver.practice( skill_driving, veh_self.velocity / 5 );
            if( !driver_lifetime || !vehicle_lifetime ) {
                return;
            }
            veh_self.velocity = static_cast<int>( veh_self.forward_velocity() );
            veh_self.skidding = false;
            veh_self.move.init( veh_self.turn_dir );
        }
    }
}

// A chance to stop skidding if moving in roughly the faced direction
void ccb::domains::vehicles::kinematics::possibly_recover_from_skid( vehicle &veh_self )
{
    if( veh_self.last_turn > 13_degrees ) {
        // Turning on the initial skid is delayed, so move==face, initially. This filters out that case.
        return;
    }

    rl_vec2d mv = ccb::domains::vehicles::kinematics::move_vec( veh_self );
    rl_vec2d fv = ccb::domains::vehicles::kinematics::face_vec( veh_self );
    float dot = mv.dot_product( fv );
    // Threshold of recovery is Gaussianesque.

    if( std::fabs( dot ) * 100 > dice( veh_self.world(),  9, 20 ) ) {
        ccb::sim::messages::push( veh_self.world(),  _( "The %s recovers from its skid." ), veh_self.name );
        // face_vec takes over.
        veh_self.skidding = false;
        // Wheels absorb horizontal velocity.
        veh_self.velocity *= dot;
        if( dot < -.8 ) {
            // Pointed backwards, velo-wise.
            // Move backwards.
            veh_self.velocity *= -1;
        }

        veh_self.move = veh_self.face;
    }
}

// if not skidding, move_vec == face_vec, mv <dot> fv == 1, velocity*1 is returned.
float vehicle::forward_velocity() const
{
    rl_vec2d mv = ccb::domains::vehicles::kinematics::move_vec( *this );
    rl_vec2d fv = ccb::domains::vehicles::kinematics::face_vec( *this );
    float dot = mv.dot_product( fv );
    return velocity * dot;
}

rl_vec2d ccb::domains::vehicles::kinematics::velo_vec( const vehicle &veh_self )
{
    rl_vec2d ret;
    if( veh_self.skidding ) {
        ret = ccb::domains::vehicles::kinematics::move_vec( veh_self );
    } else {
        ret = ccb::domains::vehicles::kinematics::face_vec( veh_self );
    }
    ret = ret.normalized();
    ret = ret * veh_self.velocity;
    return ret;
}

static rl_vec2d angle_to_vec( const units::angle &angle )
{
    return rl_vec2d( units::cos( angle ), units::sin( angle ) );
}

// normalized.
rl_vec2d ccb::domains::vehicles::kinematics::move_vec( const vehicle &veh_self )
{
    return angle_to_vec( veh_self.move.dir() );
}

// normalized.
rl_vec2d ccb::domains::vehicles::kinematics::face_vec( const vehicle &veh_self )
{
    return angle_to_vec( veh_self.face.dir() );
}

rl_vec2d ccb::domains::vehicles::kinematics::dir_vec( const vehicle &veh_self )
{
    return angle_to_vec( veh_self.turn_dir );
}

float get_collision_factor( const float delta_v )
{
    if( std::abs( delta_v ) <= 31 ) {
        return 1 - ( 0.9 * std::abs( delta_v ) ) / 31;
    } else {
        return 0.1;
    }
}

void ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( const vehicle &veh_self,
        map &here, units::angle new_turn_dir,
        bool check_rail_direction,
        const ter_furn_flag ter_flag_to_check, int &wheels_on_rail,
        int &turning_wheels_that_are_one_axis )
{
    // The direction we're moving
    tileray mdir;
    // calculate direction after turn
    mdir.init( new_turn_dir );
    tripoint_rel_ms dp;
    bool is_diagonal_movement = std::lround( to_degrees( new_turn_dir ) ) % 90 == 45;

    if( std::abs( veh_self.velocity ) >= 20 ) {
        mdir.advance( veh_self.velocity < 0 ? -1 : 1 );
        dp.x() = mdir.dx();
        dp.y() = mdir.dy();
    }

    // number of wheels that will land on rail
    wheels_on_rail = 0;

    // used to count wheels that will land on different axis
    int yVal = INT_MAX;
    /*
    number of wheels that are on one axis and will land on rail
    (not sometimes correct, for vehicle with 4 wheels, wheels_on_rail==3
    this can get 1 or 2 depending on position inaxis .wheelcache
    */
    turning_wheels_that_are_one_axis = 0;

    for( int part_index : veh_self.wheelcache ) {
        const auto &wheel = veh_self.parts[ part_index ];
        bool rails_ahead = true;
        tripoint_rel_ms wheel_point;
        ccb::domains::vehicles::topology::coord_translate( veh_self,  mdir.dir(),
                ccb::domains::vehicles::kinematics::pivot_point( veh_self,  here ), wheel.mount,
                wheel_point );

        tripoint_bub_ms wheel_tripoint = veh_self.pos_bub( here ) + wheel_point;

        // maximum number of incorrect tiles for this type of turn(diagonal or not)
        const int allowed_incorrect_tiles_diagonal = 1;
        const int allowed_incorrect_tiles_not_diagonal = 2;
        int incorrect_tiles_diagonal = 0;
        int incorrect_tiles_not_diagonal = 0;

        // check if terrain under the wheel and in direction of moving is rails
        for( int try_num = 0; try_num < 3; try_num++ ) {
            // advance precalculated wheel position 1 time in direction of moving
            wheel_tripoint += dp;

            if( !here.has_flag_ter_or_furn( ter_flag_to_check, wheel_tripoint ) ) {
                // this tile is not allowed, disallow turn
                rails_ahead = false;
                break;
            }

            // special case for rails
            if( check_rail_direction ) {
                const ter_str_id &terrain_at_wheel = here.ter( wheel_tripoint ).id();
                // check is it correct tile to turn into
                if( !is_diagonal_movement ) {
                    const std::unordered_set<ter_str_id> diagonal_track_ters = { ter_t_railroad_track_d, ter_t_railroad_track_d1, ter_t_railroad_track_d2, ter_t_railroad_track_d_on_tie };
                    if( diagonal_track_ters.find( terrain_at_wheel ) != diagonal_track_ters.end() ) {
                        incorrect_tiles_not_diagonal++;
                    }
                } else if( const std::unordered_set<ter_str_id> straight_track_ters = { ter_t_railroad_track, ter_t_railroad_track_on_tie, ter_t_railroad_track_h, ter_t_railroad_track_v, ter_t_railroad_track_h_on_tie, ter_t_railroad_track_v_on_tie };
                           straight_track_ters.find( terrain_at_wheel ) != straight_track_ters.end() ) {
                    incorrect_tiles_not_diagonal++;
                }
                if( incorrect_tiles_diagonal > allowed_incorrect_tiles_diagonal ||
                    incorrect_tiles_not_diagonal > allowed_incorrect_tiles_not_diagonal ) {
                    rails_ahead = false;
                    break;
                }
            }
        }
        // found a wheel that turns correctly on rails
        if( rails_ahead ) {
            // if wheel that lands on rail still not found
            if( yVal == INT_MAX ) {
                // store mount point.y of wheel
                yVal = wheel.mount.y();
            }
            if( yVal == wheel.mount.y() ) {
                turning_wheels_that_are_one_axis++;
            }
            wheels_on_rail++;
        }
    }
}

// rounds turn_dir to 45*X degree, respecting face_dir
static units::angle get_corrected_turn_dir( const units::angle &turn_dir,
        const units::angle &face_dir )
{
    units::angle corrected_turn_dir = 0_degrees;

    // Driver turned vehicle, round angle to 45 deg
    if( turn_dir > face_dir && turn_dir < face_dir + 180_degrees ) {
        corrected_turn_dir = face_dir + 45_degrees;
    } else if( turn_dir < face_dir || turn_dir > 270_degrees ) {
        corrected_turn_dir = face_dir - 45_degrees;
    }
    return normalize( corrected_turn_dir );
}

bool ccb::domains::vehicles::kinematics::allow_manual_turn_on_rails( const vehicle &veh_self,
        map &here, units::angle &corrected_turn_dir )
{
    bool allow_turn_on_rail = false;
    // driver tried to turn rails vehicle
    if( veh_self.turn_dir != veh_self.face.dir() ) {
        corrected_turn_dir = get_corrected_turn_dir( veh_self.turn_dir, veh_self.face.dir() );

        int wheels_on_rail;
        int turning_wheels_that_are_one_axis;
        ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( veh_self,  here,
                corrected_turn_dir, true, ter_furn_flag::TFLAG_RAIL,
                wheels_on_rail,
                turning_wheels_that_are_one_axis );
        if( ccb::domains::vehicles::kinematics::is_wheel_state_correct_to_turn_on_rails( veh_self,
                wheels_on_rail, veh_self.rail_wheelcache.size(),
                turning_wheels_that_are_one_axis ) ) {
            allow_turn_on_rail = true;
        }
    }
    return allow_turn_on_rail;
}

bool ccb::domains::vehicles::kinematics::allow_auto_turn_on_rails( const vehicle &veh_self,
        map &here, units::angle &corrected_turn_dir )
{
    bool allow_turn_on_rail = false;
    // check if autoturn is possible
    if( veh_self.turn_dir == veh_self.face.dir() ) {
        // precalculate wheels for every direction
        int straight_wheels_on_rail;
        int straight_turning_wheels_that_are_one_axis;
        ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( veh_self,  here,
                veh_self.face.dir(), true, ter_furn_flag::TFLAG_RAIL,
                straight_wheels_on_rail,
                straight_turning_wheels_that_are_one_axis );

        units::angle left_turn_dir =
            get_corrected_turn_dir( veh_self.face.dir() - 45_degrees, veh_self.face.dir() );
        int leftturn_wheels_on_rail;
        int leftturn_turning_wheels_that_are_one_axis;
        ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( veh_self,  here, left_turn_dir,
                true, ter_furn_flag::TFLAG_RAIL,
                leftturn_wheels_on_rail,
                leftturn_turning_wheels_that_are_one_axis );

        units::angle right_turn_dir =
            get_corrected_turn_dir( veh_self.face.dir() + 45_degrees, veh_self.face.dir() );
        int rightturn_wheels_on_rail;
        int rightturn_turning_wheels_that_are_one_axis;
        ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( veh_self,  here, right_turn_dir,
                true, ter_furn_flag::TFLAG_RAIL,
                rightturn_wheels_on_rail,
                rightturn_turning_wheels_that_are_one_axis );

        // if bad terrain ahead (landing wheels num is low)
        if( straight_wheels_on_rail <= leftturn_wheels_on_rail &&
            ccb::domains::vehicles::kinematics::is_wheel_state_correct_to_turn_on_rails( veh_self,
                    leftturn_wheels_on_rail, veh_self.rail_wheelcache.size(),
                    leftturn_turning_wheels_that_are_one_axis ) ) {
            allow_turn_on_rail = true;
            corrected_turn_dir = left_turn_dir;
        } else if( straight_wheels_on_rail <= rightturn_wheels_on_rail &&
                   ccb::domains::vehicles::kinematics::is_wheel_state_correct_to_turn_on_rails( veh_self,
                           rightturn_wheels_on_rail, veh_self.rail_wheelcache.size(),
                           rightturn_turning_wheels_that_are_one_axis ) ) {
            allow_turn_on_rail = true;
            corrected_turn_dir = right_turn_dir;
        }
    }
    return allow_turn_on_rail;
}

bool ccb::domains::vehicles::kinematics::is_wheel_state_correct_to_turn_on_rails(
    const vehicle &veh_self,  int wheels_on_rail, int wheel_count,
    int turning_wheels_that_are_one_axis )
{
    return ( wheels_on_rail >= 2 || // minimum wheels to be able to turn (excluding one axis vehicles)
             ( wheels_on_rail == 1 && ( wheel_count == 1 ||
                                        veh_self.all_wheels_on_one_axis ) ) ) // for bikes or 1 wheel vehicle
           && ( wheels_on_rail !=
                turning_wheels_that_are_one_axis // wheels that want to turn is not on same axis
                || veh_self.all_wheels_on_one_axis ||
                ( std::abs( veh_self.rail_wheel_bounding_box.p2.x() - veh_self.rail_wheel_bounding_box.p1.x() ) <
                  4 * std::max( 1, veh_self.grid_scale ) &&
                  veh_self.velocity < 0 ) );
    // allow turn for vehicles with wheel distance < 4 when moving backwards
}
