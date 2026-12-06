#include "vehicle.h" // IWYU pragma: associated
#include "vehicle_control.h"
#include "character_action_guard.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <tuple>

#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "character.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "domains/game/world_ops.h"
#include "effect_source.h"
#include "enums.h"
#include "explosion.h"
#include "field.h"
#include "itype.h"
#include "line.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "material.h"
#include "messages.h"
#include "monster.h"
#include "options.h"
#include "point.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "tileray.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "veh_type.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"

#define dbg(x) DebugLog((x),D_MAP) << __FILE__ << ":" << __LINE__ << ": "

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );

static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_pet( "pet" );
static const efftype_id effect_stunned( "stunned" );

static const fault_id fault_axle_broken( "fault_axle_broken" );
static const fault_id fault_cracked_rim( "fault_cracked_rim" );
static const fault_id fault_flat_tire_riding_on_rims( "fault_flat_tire_riding_on_rims" );
static const fault_id fault_punctured_tires( "fault_punctured_tires" );

static const flag_id json_flag_CANNOT_TAKE_DAMAGE( "CANNOT_TAKE_DAMAGE" );
static const flag_id json_flag_PUNCTURE_VEHICLE_WHEELS( "PUNCTURE_VEHICLE_WHEELS" );

static const itype_id fuel_type_animal( "animal" );
static const itype_id fuel_type_battery( "battery" );
static const itype_id fuel_type_muscle( "muscle" );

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

static const trait_id trait_DEFT( "DEFT" );
static const trait_id trait_PROF_SKATER( "PROF_SKATER" );

static const trap_str_id tr_thick_ice( "tr_thick_ice" );

static const vpart_location_id vpart_location_structure( "structure" );

// tile height in meters
static const float tile_height = 4.0f;
// miles per hour to vehicle 100ths of miles per hour
static const int mi_to_vmi = 100;
// meters per second to miles per hour
static const float mps_to_miph = 2.23694f;

// convert m/s to vehicle 100ths of a mile per hour
int mps_to_vmiph( double mps )
{
    return mps * mps_to_miph * mi_to_vmi;
}

// convert vehicle 100ths of a mile per hour to m/s
double vmiph_to_mps( int vmiph )
{
    return vmiph / mps_to_miph / mi_to_vmi;
}

int cmps_to_vmiph( int cmps )
{
    return cmps * mps_to_miph;
}

int vmiph_to_cmps( int vmiph )
{
    return vmiph / mps_to_miph;
}

int ccb::domains::vehicles::kinematics::slowdown( const vehicle &veh_self,  map &here, int at_velocity )
{
    double mps = vmiph_to_mps( std::abs( at_velocity ) );

    // slowdown due to air resistance is proportional to square of speed
    double f_total_drag = ccb::domains::vehicles::kinematics::coeff_air_drag( veh_self ) * mps * mps;
    if( veh_self.is_watercraft() ) {
        // same with water resistance
        f_total_drag += ccb::domains::vehicles::kinematics::coeff_water_drag( veh_self,  here ) * mps * mps;
    } else if( !veh_self.is_falling && !veh_self.is_flying ) {
        double f_rolling_drag = ccb::domains::vehicles::kinematics::coeff_rolling_drag( veh_self,  here ) * ( ::vehicles::rolling_constant_to_variable +
                                mps );
        // increase rolling resistance by up to 25x if the vehicle is skidding at right angle to facing
        const double skid_factor = 1 + 24 * std::abs( units::sin( veh_self.face.dir() - veh_self.move.dir() ) );
        f_total_drag += f_rolling_drag * skid_factor;
    }
    // check mass to make sure it's not 0 which happens for some reason
    double accel_slowdown = veh_self.total_mass( here ).value() > 0 ? f_total_drag / to_kilogram( veh_self.total_mass(
                                here ) ) : 0;
    // converting m/s^2 to vmiph/s
    int slowdown = mps_to_vmiph( accel_slowdown );
    if( veh_self.is_towing() ) {
        vehicle *other_veh = veh_self.tow_data.get_towed();
        if( other_veh ) {
            slowdown += ccb::domains::vehicles::kinematics::slowdown( *(other_veh),  here,  at_velocity );
        }
    }
    if( slowdown < 0 ) {
        debugmsg( "vehicle %s has negative drag slowdown %d\n", veh_self.name, slowdown );
    }
    add_msg_debug( debugmode::DF_VEHICLE_MOVE,
                   "%s at %d vimph, f_drag %3.2f, drag accel %d vmiph - extra drag %d",
                   veh_self.name, at_velocity, f_total_drag, slowdown, units::to_watt( ccb::domains::vehicles::kinematics::static_drag( veh_self ) ) );
    // plows slow rolling vehicles, but not falling or floating vehicles
    if( !( veh_self.is_falling || ( veh_self.is_watercraft() && veh_self.can_float( here ) ) || veh_self.is_flying ) ) {
        slowdown -= units::to_watt( ccb::domains::vehicles::kinematics::static_drag( veh_self ) );
    }

    return std::max( 1, slowdown );
}

namespace
{

struct smart_controller_eval_ctx {
    bool is_stationary = false;
    bool discharge_forbidden_soft = false;
    bool discharge_forbidden_hard = false;
    bool gas_engine_shutdown_forbidden = false;
    units::power target_charging_rate = 0_W;
    int accel_demand = 0;
    int velocity_demand = 0;
    float traction = 1.0f;
};

struct smart_controller_opt_state {
    int mask = 0;
    units::power fuel_usage = 0_W;
    units::power net_echarge_rate = 0_W;
    int accel = 0;
    int safe_vel = 0;
};

bool collect_controllable_engines_or_shutdown( vehicle &veh_self, map &here,
        std::vector<int> &c_engines, bool &has_electric_engine )
{
    for( int i = 0; i < static_cast<int>( veh_self.engines.size() ); ++i ) {
        const vehicle_part &vp = veh_self.parts[veh_self.engines[i]];
        const bool is_electric = ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, fuel_type_battery );
        if( ( is_electric || ccb::domains::vehicles::fuel::is_engine_type_combustion( veh_self,  vp ) ) &&
            ( ( vp.is_available() && ccb::domains::vehicles::fuel::engine_fuel_left( veh_self,  here, vp ) ) || vp.enabled ) ) {
            c_engines.push_back( i );
            if( is_electric ) {
                has_electric_engine = true;
            }
        }
    }

    const bool aircraft = veh_self.is_flying && ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here );
    // bail and shut down
    if( aircraft || c_engines.empty() || ( has_electric_engine && c_engines.size() == 1 ) ||
        c_engines.size() > 5 ) {
        for( const vpart_reference &vp : veh_self.get_avail_parts( "SMART_ENGINE_CONTROLLER" ) ) {
            vp.part().enabled = false;
        }

        if( Character *operator_character = vehicle_operator( veh_self, here ) ) {
            if( aircraft ) {
                operator_character->add_msg_if_player( _( "Smart controller does not support flying vehicles." ) );
            } else if( c_engines.empty() ) {
                //TODO: make translation
                operator_character->add_msg_if_player(
                    _( "Smart controller can not detect any controllable engine." ) );
            } else if( c_engines.size() == 1 ) {
                //TODO: make translation
                operator_character->add_msg_if_player(
                    _( "Smart controller detects only a single electric engine." ) );
                operator_character->add_msg_if_player( _( "An electric engine does not need optimization." ) );
            } else {
                operator_character->add_msg_if_player(
                    _( "Smart controller does not support more than five engines." ) );
            }
            operator_character->add_msg_if_player( m_bad, _( "Smart controller is shutting down." ) );
        }
        veh_self.has_enabled_smart_controller = false;
        veh_self.smart_controller_state = std::nullopt;
        return false;
    }
    return true;
}

void find_optimal_engine_mask( vehicle &veh_self, map &here,
                               const std::vector<int> &c_engines, int prev_mask,
                               const smart_controller_eval_ctx &ctx,
                               smart_controller_cache &cur_state,
                               smart_controller_opt_state &opt )
{
    // trying all combinations of engine state (max 31 iterations for 5 engines)
    for( int mask = 1; mask < static_cast<int>( 1 << c_engines.size() ); ++mask ) {
        if( mask == prev_mask ) {
            continue;
        }

        bool gas_engine_to_shut_down = false;
        for( size_t i = 0; i < c_engines.size(); ++i ) {
            vehicle_part &vp = veh_self.parts[veh_self.engines[c_engines[i]]];
            bool old_state = ( prev_mask & ( 1 << i ) ) != 0;
            bool new_state = ( mask & ( 1 << i ) ) != 0;
            // switching enabled flag temporarily to perform calculations below
            vp.enabled = new_state;

            if( old_state && !new_state && !ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, fuel_type_battery ) ) {
                gas_engine_to_shut_down = true;
            }
        }

        if( gas_engine_to_shut_down && ctx.gas_engine_shutdown_forbidden ) {
            continue; // skip checking this state
        }

        int safe_vel = ctx.is_stationary ? 1 : ccb::domains::vehicles::kinematics::safe_ground_velocity( veh_self,  here, true );
        int accel = ctx.is_stationary ? 1 : ccb::domains::vehicles::kinematics::current_acceleration( veh_self,  here ) * ctx.traction;
        units::power fuel_usage = 0_W;
        units::power net_echarge_rate = veh_self.net_battery_charge_rate( here, /* include_reactors = */ true );
        float load_approx = static_cast<float>( std::min( ctx.accel_demand, accel ) ) / std::max( accel, 1 );
        ccb::domains::vehicles::power_grid::update_alternator_load( veh_self,  here );
        float load_approx_alternator = std::min( 0.01f, static_cast<float>( veh_self.alternator_load ) / 1000 );

        for( int e : c_engines ) {
            const vehicle_part &vp = veh_self.parts[veh_self.engines[e]];
            const bool is_electric = ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, fuel_type_battery );
            units::power fu = ccb::domains::vehicles::fuel::engine_fuel_usage( veh_self,  vp ) * ( load_approx + ( is_electric ? 0 :
                              load_approx_alternator ) );
            fuel_usage += fu;
            if( is_electric ) {
                net_echarge_rate -= fu;
            }
        }

        if( std::forward_as_tuple(
                !ctx.discharge_forbidden_hard || ( net_echarge_rate > 0_W ),
                accel >= ctx.accel_demand,
                opt.accel < ctx.accel_demand ? accel : 0, // opt_accel usage here is intentional
                safe_vel >= ctx.velocity_demand,
                opt.safe_vel < ctx.velocity_demand ? -safe_vel : 0, //opt_safe_vel usage here is intentional
                !ctx.discharge_forbidden_soft || ( net_echarge_rate > ctx.target_charging_rate ),
                -fuel_usage,
                net_echarge_rate
            ) >= std::forward_as_tuple(
                !ctx.discharge_forbidden_hard || ( opt.net_echarge_rate > 0_W ),
                opt.accel >= ctx.accel_demand,
                opt.accel < ctx.accel_demand ? opt.accel : 0,
                opt.safe_vel >= ctx.velocity_demand,
                opt.safe_vel < ctx.velocity_demand ? -opt.safe_vel : 0,
                !ctx.discharge_forbidden_soft || ( opt.net_echarge_rate > ctx.target_charging_rate ),
                -opt.fuel_usage,
                opt.net_echarge_rate
            ) ) {
            opt.mask = mask;
            opt.fuel_usage = fuel_usage;
            opt.net_echarge_rate = net_echarge_rate;
            opt.accel = accel;
            opt.safe_vel = safe_vel;

            cur_state.battery_net_charge_rate = net_echarge_rate;
            cur_state.load = load_approx + load_approx_alternator;
            // other `cur_state` fields do not change for different engine state combinations
        }
    }

    for( size_t i = 0; i < c_engines.size(); ++i ) { // return to prev state
        vehicle_part &vp = veh_self.parts[veh_self.engines[c_engines[i]]];
        vp.enabled = static_cast<bool>( prev_mask & ( 1 << i ) );
    }
}

void apply_smart_controller_engine_mask( vehicle &veh_self, map &here,
        const std::vector<int> &c_engines, int prev_mask, int opt_mask,
        smart_controller_cache &cur_state )
{
    if( opt_mask != prev_mask ) { // we found new configuration
        bool failed_to_start = false;
        bool turned_on_gas_engine = false;
        for( size_t i = 0; i < c_engines.size(); ++i ) {
            vehicle_part &vp = veh_self.parts[veh_self.engines[c_engines[i]]];
            // ..0.. < ..1..  was off, new state on
            if( ( prev_mask & ( 1 << i ) ) < ( opt_mask & ( 1 << i ) ) ) {
                if( !veh_self.start_engine( here, vp, true ) ) {
                    failed_to_start = true;
                }
                turned_on_gas_engine |= !ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, fuel_type_battery );
            }
        }
        if( failed_to_start ) {
            veh_self.smart_controller_state = std::nullopt;

            for( size_t i = 0; i < c_engines.size(); ++i ) { // return to prev state
                vehicle_part &vp = veh_self.parts[veh_self.engines[c_engines[i]]];
                vp.enabled = static_cast<bool>( prev_mask & ( 1 << i ) );
            }
            for( const vpart_reference &vp : veh_self.get_avail_parts( "SMART_ENGINE_CONTROLLER" ) ) {
                vp.part().enabled = false;
            }
            if( Character *operator_character = vehicle_operator( veh_self, here ) ) {
                operator_character->add_msg_if_player( m_bad, _( "Smart controller failed to start an engine." ) );
                operator_character->add_msg_if_player( m_bad, _( "Smart controller is shutting down." ) );
            }
            veh_self.has_enabled_smart_controller = false;

        } else {  //successfully changed engines state
            for( size_t i = 0; i < c_engines.size(); ++i ) {
                vehicle_part &vp = veh_self.parts[veh_self.engines[c_engines[i]]];
                // was on, needs to be off
                if( ( prev_mask & ( 1 << i ) ) > ( opt_mask & ( 1 << i ) ) ) {
                    veh_self.start_engine( here, vp, false );
                }
            }
            if( turned_on_gas_engine ) {
                cur_state.gas_engine_last_turned_on = calendar::now( veh_self.world() );
            }
            veh_self.smart_controller_state = cur_state;

            if( veh_self.player_is_driving_this_veh( &here ) ) {
                add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Smart controller optimizes engine state." );
            }
        }
    } else {
        // as the optimization was performed (even without state change), cache needs to be updated as well
        veh_self.smart_controller_state = cur_state;
    }
}

int build_smart_controller_baseline( vehicle &veh_self, map &here,
                                     const std::vector<int> &c_engines,
                                     const smart_controller_eval_ctx &ctx,
                                     int battery_level_percent,
                                     smart_controller_cache &cur_state,
                                     smart_controller_opt_state &opt )
{
    int prev_mask = 0;
    opt.net_echarge_rate = veh_self.net_battery_charge_rate( here, /* include_reactors = */ true );
    // total engine fuel energy usage (J)
    opt.fuel_usage = 0_W;

    opt.accel = ctx.is_stationary ? 1 : ccb::domains::vehicles::kinematics::current_acceleration( veh_self,  here ) * ctx.traction;
    opt.safe_vel = ctx.is_stationary ? 1 : ccb::domains::vehicles::kinematics::safe_ground_velocity( veh_self,  here, true );
    float cur_load_approx = static_cast<float>( std::min( ctx.accel_demand,
                            opt.accel ) ) / std::max( opt.accel, 1 );
    float cur_load_alternator = std::min( 0.01f, static_cast<float>( veh_self.alternator_load ) / 1000 );

    for( size_t i = 0; i < c_engines.size(); ++i ) {
        const vehicle_part &vp = veh_self.parts[veh_self.engines[c_engines[i]]];
        if( ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) ) {
            const bool is_electric = ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, fuel_type_battery );
            prev_mask |= 1 << i;
            units::power fu = ccb::domains::vehicles::fuel::engine_fuel_usage( veh_self,  vp ) * ( cur_load_approx + ( is_electric ? 0 :
                              cur_load_alternator ) );
            opt.fuel_usage += fu;
            if( is_electric ) {
                opt.net_echarge_rate -= fu;
            }
        }
    }
    cur_state.created = calendar::now( veh_self.world() );
    cur_state.battery_percent = battery_level_percent;
    cur_state.battery_net_charge_rate = opt.net_echarge_rate;
    cur_state.velocity = veh_self.avg_velocity;
    cur_state.load = cur_load_approx + cur_load_alternator;
    if( veh_self.smart_controller_state ) {
        cur_state.gas_engine_last_turned_on = veh_self.smart_controller_state->gas_engine_last_turned_on;
    }
    cur_state.gas_engine_shutdown_forbidden = ctx.gas_engine_shutdown_forbidden;

    opt.mask = prev_mask; // save current engine state, because it will be temporarily modified
    return prev_mask;
}

} // namespace

void ccb::domains::vehicles::power_grid::smart_controller_handle_turn( vehicle &veh_self,  map &here,
        const std::optional<float> &k_traction_cache )
{
    // get settings or defaults
    smart_controller_config cfg = veh_self.smart_controller_cfg.value_or( smart_controller_config() );

    if( !veh_self.has_enabled_smart_controller ) {
        veh_self.smart_controller_state = std::nullopt;
        return;
    }

    if( veh_self.smart_controller_state &&
        veh_self.smart_controller_state->created == calendar::now( veh_self.world() ) ) {
        return;
    }

    // controlled engines
    // note: contains indices of of elements in `engines` array, not the part ids
    std::vector<int> c_engines;
    bool has_electric_engine = false;
    if( !collect_controllable_engines_or_shutdown( veh_self, here, c_engines, has_electric_engine ) ) {
        return;
    }

    int cur_battery_level;
    int max_battery_level;
    std::tie( cur_battery_level, max_battery_level ) = ccb::domains::vehicles::power_grid::battery_power_level( veh_self  );
    int battery_level_percent = max_battery_level == 0 ? 0 : cur_battery_level * 100 /
                                max_battery_level;

    // ensure sane values
    cfg.battery_hi = clamp( cfg.battery_hi, 0, 100 );
    cfg.battery_lo = clamp( cfg.battery_lo, 0, cfg.battery_hi );

    smart_controller_eval_ctx ctx;
    // when battery > 90%, discharge is allowed
    // otherwise trying to charge battery to 90% within 30 minutes
    ctx.discharge_forbidden_soft = battery_level_percent <= cfg.battery_hi;
    ctx.discharge_forbidden_hard = battery_level_percent <= cfg.battery_lo;
    if( max_battery_level == 0 || !ctx.discharge_forbidden_soft ) {
        ctx.target_charging_rate = 0_W;
    } else {
        ctx.target_charging_rate = units::from_watt( static_cast<std::int64_t>( ( max_battery_level *
                                   cfg.battery_hi / 100 -
                                   cur_battery_level ) * 10 / ( 6 * 3 ) ) );
    }
    //      ( max_battery_level * battery_hi / 100 - cur_battery_level )  * (1000 / (60 * 30))   // originally
    //                                ^ battery_hi%                  bat to W ^         ^ 30 minutes

    // using avg_velocity reduces unnecessary oscillations when traction is low
    ctx.accel_demand = std::max( std::abs( veh_self.cruise_velocity - veh_self.velocity ),
                                 std::abs( veh_self.cruise_velocity - veh_self.avg_velocity ) );
    if( veh_self.velocity != 0 && ctx.accel_demand == 0 ) {
        ctx.accel_demand = 1;    // to prevent zero fuel usage
    }

    ctx.velocity_demand = std::max( std::abs( veh_self.velocity ), std::abs( veh_self.cruise_velocity ) );

    // for stationary vehicles all velocity and acceleration calculations are skipped
    ctx.is_stationary = veh_self.avg_velocity == 0 && ctx.velocity_demand == 0 && ctx.accel_demand == 0;

    ctx.gas_engine_shutdown_forbidden = veh_self.smart_controller_state &&
                                        veh_self.smart_controller_state->gas_engine_last_turned_on != calendar::before_time_starts &&
                                        ( calendar::now( veh_self.world() ) - veh_self.smart_controller_state->gas_engine_last_turned_on ) <
                                        15_seconds;

    smart_controller_cache cur_state;

    ctx.traction = ctx.is_stationary ? 1.0f :
                   ( k_traction_cache ? *k_traction_cache : ccb::domains::vehicles::kinematics::k_traction( veh_self,  here, ccb::domains::maps::vehicle_wheel_traction( here,  veh_self ) ) );

    // opt denotes values for currently found "optimal" engine configuration
    smart_controller_opt_state opt;
    const int prev_mask = build_smart_controller_baseline( veh_self, here, c_engines, ctx,
                          battery_level_percent, cur_state, opt );

    // if vehicle state has not change, skip actual optimization
    if( veh_self.smart_controller_state &&
        std::abs( veh_self.smart_controller_state->velocity - cur_state.velocity ) < 100 &&
        std::abs( veh_self.smart_controller_state->battery_percent - cur_state.battery_percent ) <= 2 &&
        std::abs( veh_self.smart_controller_state->load - cur_state.load ) < 0.1 && // load diff < 10%
        veh_self.smart_controller_state->battery_net_charge_rate == cur_state.battery_net_charge_rate &&
        // reevaluate cache if when cache was created, gas engine shutdown was forbidden, but now it's not
        !( veh_self.smart_controller_state->gas_engine_shutdown_forbidden && !ctx.gas_engine_shutdown_forbidden )
      ) {
        veh_self.smart_controller_state->created = calendar::now( veh_self.world() );
        return;
    }

    // turn on/off combustion engines when necessary
    if( !has_electric_engine ) {
        if( !ctx.discharge_forbidden_soft && ctx.is_stationary && veh_self.engine_on && !veh_self.autopilot_on &&
            !vehicle_operator( veh_self, here ) && !veh_self.tags.count( "IN_CONTROL_OVERRIDE" ) ) {
            veh_self.stop_engines( here );
            sfx::do_vehicle_engine_sfx( here.world() != nullptr ? here.world() : veh_self.world() );
            // temporary solution
        } else if( ctx.discharge_forbidden_hard && !veh_self.engine_on && cur_battery_level > 0 ) {
            veh_self.engine_on = true;
            sfx::do_vehicle_engine_sfx( here.world() != nullptr ? here.world() : veh_self.world() );
        }
    }

    find_optimal_engine_mask( veh_self, here, c_engines, prev_mask, ctx, cur_state, opt );
    apply_smart_controller_engine_mask( veh_self, here, c_engines, prev_mask, opt.mask, cur_state );
    ccb::domains::vehicles::power_grid::update_alternator_load( veh_self,  here );
}

namespace
{

bool can_vehicle_thrust_on_surface( vehicle &veh_self, map &here,
                                    Character *operator_character, int z )
{
    // No need to change velocity if there are no wheels
    if( ( veh_self.is_watercraft() && veh_self.can_float( here ) ) ||
        ( ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) && ( z != 0 ||
                veh_self.is_flying ) ) ) {
        return true;
    }
    if( veh_self.in_deep_water && !veh_self.can_float( here ) ) {
        veh_self.stop( here );
        if( operator_character ) {
            operator_character->add_msg_if_player( _( "The %s is too leaky!" ), veh_self.name );
        }
        return false;
    }
    if( !ccb::domains::vehicles::kinematics::valid_wheel_config( veh_self,  here ) && z == 0 ) {
        veh_self.stop( here );
        if( operator_character ) {
            operator_character->add_msg_if_player( _( "The %s doesn't have enough wheels to move!" ), veh_self.name );
        }
        return false;
    }
    return true;
}

int compute_thrust_load_and_vel_inc( vehicle &veh_self, map &here, int thd, int z,
                                     int accel, int max_vel, bool &thrusting, int &vel_inc )
{
    // maximum braking is 20 mph/s, assumes high friction tires; reduce on thick ice
    bool on_thick_ice = false;
    for( const int wheel_idx : veh_self.wheelcache ) {
        const vehicle_part &wp = veh_self.part( wheel_idx );
        const tripoint_bub_ms pwp = veh_self.bub_part_pos( here, wp );
        if( here.ter( pwp ).obj().has_flag( ter_furn_flag::TFLAG_THICK_ICE ) ) {
            on_thick_ice = true;
            break;
        }
    }
    const float ICE_BRAKE_FACTOR = 0.25f;
    const int max_brake = static_cast<int>( 20 * 100 * ( on_thick_ice ? ICE_BRAKE_FACTOR : 1.0f ) );
    //pos or neg if accelerator or brake
    vel_inc = ( accel + ( thrusting ? 0 : max_brake ) ) * thd;
    // Reverse is only 60% acceleration, unless an electric motor is in use
    if( thd == -1 && thrusting && !ccb::domains::vehicles::fuel::has_engine_type( veh_self,  fuel_type_battery, true ) ) {
        vel_inc = .6 * vel_inc;
    }

    //find ratio of used acceleration to maximum available, returned in tenths of a percent
    //so 1000 = 100% and 453 = 45.3%
    int load;
    if( accel != 0 ) {
        int effective_cruise;
        if( veh_self.cruise_velocity > 0 ) {
            effective_cruise = std::min( veh_self.cruise_velocity, max_vel );
        } else {
            effective_cruise = std::max( veh_self.cruise_velocity, -max_vel );
        }
        if( thd > 0 ) {
            vel_inc = std::min( vel_inc, effective_cruise - veh_self.velocity );
        } else {
            vel_inc = std::max( vel_inc, effective_cruise - veh_self.velocity );
        }
        if( thrusting ) {
            load = 1000 * std::abs( vel_inc ) / accel;
        } else {
            // brakes provide 20 mph/s of slowdown and the rest is engine braking
            // TODO: braking depends on wheels, traction, driver skill
            load = 1000 * std::max( 0, std::abs( vel_inc ) - max_brake ) / accel;
        }
    } else {
        load = ( thrusting ? 1000 : 0 );
    }
    // rotorcraft need to spend 15% of load to hover, 30% to change z.
    // Airships are kept aloft by buoyant balloons instead, so they only pay
    // for horizontal thrust, just like a ground vehicle.
    if( ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) && ( z > 0 || veh_self.is_flying_in_air() ) ) {
        if( veh_self.is_rotorcraft( here ) ) {
            load = std::max( load, z > 0 ? 300 : 150 );
        }
        thrusting = true;
    }
    if( thrusting && z != 0 && ( veh_self.is_airship( here ) || veh_self.engine_on ) ) {
        veh_self.requested_z_change = z;
    }
    return load;
}

bool consume_thrust_engine_resources( vehicle &veh_self, map &here,
                                      Character *operator_character,
                                      const safe_reference<vehicle> &lifetime,
                                      int z, int accel, float traction, int &load )
{
    //abort if engines not operational
    if( ccb::domains::vehicles::kinematics::total_power( veh_self,  here ) <= 0_W || !veh_self.engine_on || ( z == 0 && accel == 0 ) ) {
        if( operator_character && !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
            if( ccb::domains::vehicles::kinematics::total_power( veh_self,  here, false ) <= 0_W ) {
                operator_character->add_msg_if_player( m_info, _( "The %s doesn't have an engine!" ), veh_self.name );
            } else if( ccb::domains::vehicles::fuel::has_engine_type( veh_self,  fuel_type_muscle, true ) ) {
                operator_character->add_msg_if_player( m_info, _( "The %s's mechanism is out of reach!" ), veh_self.name );
            } else if( !veh_self.engine_on ) {
                operator_character->add_msg_if_player( _( "The %s's engine isn't on!" ), veh_self.name );
            } else if( traction < 0.01f ) {
                operator_character->add_msg_if_player( _( "The %s is stuck." ), veh_self.name );
            } else {
                operator_character->add_msg_if_player( _( "The %s's engine emits a sneezing sound." ), veh_self.name );
            }
        }
        veh_self.cruise_velocity = 0;
        return false;
    }
    // helicopters improve efficiency the closer they get to 50-70 knots
    // then it drops off as they go over that.
    // see https://i.stack.imgur.com/0zIO7.jpg
    if( veh_self.is_rotorcraft( here ) && veh_self.is_flying_in_air() ) {
        const int velocity_kt = veh_self.velocity * 0.01;
        int value;
        if( velocity_kt < 70 ) {
            value = 49 * std::pow( velocity_kt, 3 ) -
                    4118 * std::pow( velocity_kt, 2 ) - 76512 * velocity_kt + 18458000;
        } else {
            value = 1864 * std::pow( velocity_kt, 2 ) - 272190 * velocity_kt + 19473000;
        }
        value *= 0.0001;
        load = std::max( 200, std::min( 1000, ( ( value / 2 ) + 100 ) ) );
    }
    //make noise and consume fuel
    ccb::domains::vehicles::fuel::noise_and_smoke( veh_self,  here, load + veh_self.alternator_load );
    ccb::domains::vehicles::collision::check_flats_do_rim_damage_or_sounds( veh_self,  here );
    ccb::domains::vehicles::fuel::consume_fuel( veh_self,  here, load + veh_self.alternator_load, false );
    if( !lifetime ) {
        return false;
    }
    //break the engines a bit, if going too fast.
    const int strn = static_cast<int>( ccb::domains::vehicles::kinematics::strain( veh_self,  here ) * ccb::domains::vehicles::kinematics::strain( veh_self,  here ) * 100 );
    for( const int p : veh_self.engines ) {
        ccb::domains::vehicles::fuel::do_engine_damage( veh_self,  here, veh_self.parts[p], strn );
    }
    return true;
}

void damage_overdriven_animal_harnesses( vehicle &veh_self, map &here )
{
    // If you are going faster than the animal can handle, harness is damaged
    // Animal may come free ( and possibly hit by vehicle )
    for( size_t e = 0; e < veh_self.parts.size(); e++ ) {
        vehicle_part &vp = veh_self.parts[e];
        if( vp.info().fuel_type == fuel_type_animal && veh_self.engines.size() != 1 ) {
            monster *mon = veh_self.get_monster( here, e );
            if( mon != nullptr && mon->has_effect( effect_harnessed ) ) {
                if( veh_self.velocity > mon->get_speed() * 12 ) {
                    if( Character *operator_character = vehicle_operator( veh_self, here ) ) {
                        operator_character->add_msg_if_player( m_bad,
                                                               _( "Your %s is not fast enough to keep up with the %s" ), mon->get_name(), veh_self.name );
                    }
                    int dmg = ccb::sim::random::range( here.world(),  0, 10 );
                    ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp, dmg );
                }
            }
        }
    }
}

} // namespace

void ccb::domains::vehicles::kinematics::thrust( vehicle &veh_self,  map &here, int thd, int z )
{
    //if vehicle is stopped, set target direction to forward.
    //ensure it is not skidding. Set turns used to 0.
    if( !veh_self.is_moving() && z == 0 ) {
        veh_self.turn_dir = veh_self.face.dir();
        veh_self.stop( here );
    }
    const safe_reference<vehicle> lifetime = veh_self.get_safe_reference();
    Character *operator_character = vehicle_operator( veh_self, here );
    if( !can_vehicle_thrust_on_surface( veh_self, here, operator_character, z ) ) {
        return;
    }
    // Accelerate (true) or brake (false)
    bool thrusting = true;
    if( veh_self.velocity ) {
        int sgn = ( veh_self.velocity < 0 ) ? -1 : 1;
        thrusting = ( sgn == thd );
    }

    // TODO: Pass this as an argument to avoid recalculating
    float traction = ccb::domains::vehicles::kinematics::k_traction( veh_self,  here, ccb::domains::maps::vehicle_wheel_traction( here,  veh_self ) );

    // If vehicle has wheels on thick ice, increase chance to start skidding
    if( !veh_self.skidding && !veh_self.wheelcache.empty() ) {
        int thick_ice_wheels = 0;
        for( const int wheel_idx : veh_self.wheelcache ) {
            const vehicle_part &wp = veh_self.part( wheel_idx );
            const tripoint_bub_ms pwp = veh_self.bub_part_pos( here, wp );
            if( here.ter( pwp ).obj().has_flag( ter_furn_flag::TFLAG_THICK_ICE ) ) {
                thick_ice_wheels++;
            }
        }
        if( thick_ice_wheels > 0 ) {
            // Higher speeds make skidding more likely
            if( ccb::sim::random::chance( here.world(),  4 ) || std::abs( veh_self.velocity ) > 1000 ) {
                veh_self.skidding = true;
            }
        }
    }

    if( thrusting ) {
        ccb::domains::vehicles::power_grid::smart_controller_handle_turn( veh_self,  here, traction );
    }

    int accel = ccb::domains::vehicles::kinematics::current_acceleration( veh_self,  here ) * traction;
    // A balloon craft can glide on its buoyancy: without propellers or rotors
    // the engine cannot provide horizontal thrust, even though it stays aloft.
    if( veh_self.is_flying && veh_self.has_part( "BALLOON" ) &&
        !( veh_self.has_part( "PROPELLER" ) || veh_self.has_part( "ROTOR" ) ) ) {
        accel = 0;
    }
    if( accel < 200 && veh_self.velocity > 0 && veh_self.is_towing() ) {
        if( operator_character ) {
            operator_character->add_msg_if_player( _( "The %s struggles to pull the %s on this surface!" ),
                                                   veh_self.name,
                                                   veh_self.tow_data.get_towed()->name );
        }
        return;
    }
    if( thrusting && accel == 0 ) {
        if( z != 0 && veh_self.is_airship( here ) ) {
            // buoyant craft can still change altitude without engine power;
            // rotorcraft must not bypass engine-on checks this way
            veh_self.requested_z_change = z;
            return;
        } else if( veh_self.is_airship( here ) ) {
            return;
        }
        if( operator_character ) {
            if( ccb::domains::vehicles::fuel::has_engine_type( veh_self,  fuel_type_muscle, true ) ) {
                operator_character->add_msg_if_player( _( "The %s is too heavy to move!" ), veh_self.name );
            } else {
                operator_character->add_msg_if_player( n_gettext( "The %s is too heavy for its engine!",
                                                       "The %s is too heavy for its engines!",
                                                       veh_self.engines.size() ), veh_self.name );
            }
        }
        return;
    }
    const int max_vel = traction * veh_self.max_velocity( here );
    int vel_inc = 0;
    int load = compute_thrust_load_and_vel_inc( veh_self, here, thd, z, accel, max_vel,
               thrusting, vel_inc );

    // only consume resources if engine accelerating
    if( load >= 1 && thrusting ) {
        if( !consume_thrust_engine_resources( veh_self, here, operator_character, lifetime,
                                              z, accel, traction, load ) ) {
            return;
        }
    }

    //wheels aren't facing the right way to change velocity properly
    //lower down, since engines should be getting damaged anyway
    if( veh_self.skidding ) {
        return;
    }

    //change vehicles velocity
    if( ( veh_self.velocity > 0 && veh_self.velocity + vel_inc < 0 ) || ( veh_self.velocity < 0 && veh_self.velocity + vel_inc > 0 ) ) {
        //velocity within braking distance of 0
        veh_self.stop( here );
    } else {
        // Increase velocity up to max_vel or min_vel, but not above.
        const int min_vel = veh_self.max_reverse_velocity( here );
        if( vel_inc > 0 ) {
            // Don't allow braking by accelerating (could happen with damaged engines)
            veh_self.velocity = std::max( veh_self.velocity, std::min( veh_self.velocity + vel_inc, max_vel ) );
        } else {
            veh_self.velocity = std::min( veh_self.velocity, std::max( veh_self.velocity + vel_inc, min_vel ) );
        }
    }
    damage_overdriven_animal_harnesses( veh_self, here );
}

void ccb::domains::vehicles::kinematics::cruise_thrust( vehicle &veh_self,  map &here, int amount )
{
    if( amount == 0 ) {
        return;
    }
    int safe_vel = veh_self.safe_velocity( here );
    int max_vel = veh_self.autopilot_on ? veh_self.safe_velocity( here ) : veh_self.max_velocity( here );
    int max_rev_vel = veh_self.max_reverse_velocity( here );

    //if the safe velocity is between the cruise velocity and its next value, set to safe velocity
    if( ( veh_self.cruise_velocity < safe_vel && safe_vel < ( veh_self.cruise_velocity + amount ) ) ||
        ( veh_self.cruise_velocity > safe_vel && safe_vel > ( veh_self.cruise_velocity + amount ) ) ) {
        veh_self.cruise_velocity = safe_vel;
    } else {
        if( amount < 0 && ( veh_self.cruise_velocity == safe_vel || veh_self.cruise_velocity == max_vel ) ) {
            // If coming down from safe_velocity or max_velocity decrease by one so
            // the rounding below will drop velocity to a multiple of amount.
            veh_self.cruise_velocity += -1;
        } else if( amount > 0 && veh_self.cruise_velocity == max_rev_vel ) {
            // If increasing from max_rev_vel, do the opposite.
            veh_self.cruise_velocity += 1;
        } else {
            // Otherwise just add the amount.
            veh_self.cruise_velocity += amount;
        }
        // Integer round to lowest multiple of amount.
        // The result is always equal to the original or closer to zero,
        // even if negative
        veh_self.cruise_velocity = ( veh_self.cruise_velocity / std::abs( amount ) ) * std::abs( amount );
    }
    // Can't have a cruise speed faster than max speed
    // or reverse speed faster than max reverse speed.
    if( veh_self.cruise_velocity > max_vel ) {
        veh_self.cruise_velocity = max_vel;
    } else if( veh_self.cruise_velocity < max_rev_vel ) {
        veh_self.cruise_velocity = max_rev_vel;
    }
}

void ccb::domains::vehicles::kinematics::turn( vehicle &veh_self,  units::angle deg )
{
    veh_self.turning_arc.reset();
    if( deg == 0_degrees ) {
        return;
    }
    if( veh_self.velocity < 0 &&
        !options_manager::get_option<bool>( veh_self.world() != nullptr ? veh_self.world()->options() :
                                            nullptr, "REVERSE_STEERING" ) ) {
        deg = -deg;
    }
    veh_self.last_turn = deg;
    veh_self.turn_dir = normalize( veh_self.turn_dir + deg );
    // quick rounding the turn dir to a multiple of 15
    veh_self.turn_dir = round_to_multiple_of( veh_self.turn_dir, ::vehicles::steer_increment );
}

void vehicle::stop( map &here )
{
    turning_arc.reset();
    velocity = 0;
    skidding = false;
    move = face;
    last_turn = 0_degrees;
    of_turn_carry = 0;
    for( const tripoint_abs_ms &p : get_points() ) {
        if( here.inbounds( p ) ) {
            ccb::domains::maps::memory_cache_dec_set_dirty( here,  here.get_bub( p ), true );
        }
    }
}

bool ccb::domains::vehicles::collision::collision( vehicle &veh_self,  map &here, std::vector<veh_collision> &colls,
                         const tripoint_rel_ms &dp,
                         bool just_detect, bool bash_floor )
{
    /*
     * Big TODO:
     * Rewrite this function so that it has "pre-collision" phase (detection)
     *  and "post-collision" phase (applying damage).
     * Then invoke the functions cyclically (pre-post-pre-post-...) until
     *  velocity == 0 or no collision happens.
     * Make all post-collisions in a given phase use the same momentum.
     *
     * How it works right now: find the first obstacle, then ram it over and over
     *  until either the obstacle is removed or the vehicle stops.
     * Bug: when ramming a critter without enough force to send it flying,
     *  the vehicle will phase into it.
     */

    if( dp.z() != 0 && ( dp.x() != 0 || dp.y() != 0 ) ) {
        // Split into horizontal + vertical
        return ccb::domains::vehicles::collision::collision( veh_self,  here, colls, tripoint_rel_ms( dp.xy(), 0 ), just_detect, bash_floor ) ||
               ccb::domains::vehicles::collision::collision( veh_self,  here, colls, tripoint_rel_ms( 0,    0,    dp.z() ), just_detect, bash_floor );
    }

    if( dp.z() == -1 && !bash_floor ) {
        // First check current level, then the one below if current had no collisions
        // Bash floors on the current one, but not on the one below.
        if( ccb::domains::vehicles::collision::collision( veh_self,  here, colls, tripoint_rel_ms::zero, just_detect, true ) ) {
            return true;
        }
    }

    const bool vertical = bash_floor || dp.z() != 0;
    const int &coll_velocity = vertical ? veh_self.vertical_velocity : veh_self.velocity;
    // Skip collisions when there is no apparent movement, except verticially moving rotorcraft.
    if( coll_velocity == 0 && !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
        just_detect = true;
    }

    const int velocity_before = coll_velocity;
    int lowest_velocity = coll_velocity;
    const int sign_before = sgn( velocity_before );
    bool empty = true;
    ccb::domains::vehicles::topology::part_project_points( veh_self,  dp );
    for( int p = 0; p < veh_self.part_count(); p++ ) {
        const vehicle_part &vp = veh_self.parts.at( p );
        if( vp.removed || !vp.is_real_or_active_fake() ) {
            continue;
        }

        const vpart_info &info = vp.info();
        if( !vp.is_fake && info.location != vpart_location_structure && !info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        empty = false;
        // Coordinates of where part will go due to movement (dx/dy/dz)
        //  and turning (precalc[1])
        const tripoint_abs_ms dsp = vp.next_pos;
        veh_collision coll = veh_self.part_collision( here, p, dsp, just_detect, bash_floor );
        if( coll.type == veh_coll_nothing && info.has_flag( VPFLAG_ROTOR ) ) {
            size_t radius = static_cast<size_t>( std::round( info.rotor_info->rotor_diameter / 2.0f ) );
            for( const tripoint_bub_ms &rotor_point : here.points_in_radius( here.get_bub( dsp ), radius ) ) {
                veh_collision rotor_coll = veh_self.part_collision( here, p, here.get_abs( rotor_point ), just_detect,
                                           false );
                if( rotor_coll.type != veh_coll_nothing ) {
                    coll = rotor_coll;
                    if( just_detect ) {
                        break;
                    } else {
                        colls.push_back( rotor_coll );
                    }
                }
            }
        }
        if( coll.type == veh_coll_nothing ) {
            continue;
        }

        colls.push_back( coll );

        if( just_detect ) {
            // DO insert the first collision so we can tell what was it
            return true;
        }

        const int velocity_after = coll_velocity;
        // A hack for falling vehicles: restore the velocity so that it hits at full force everywhere
        // TODO: Make this more elegant
        if( vertical ) {
            if( velocity_before < 0 ) {
                lowest_velocity = std::max( lowest_velocity, coll_velocity );
            } else {
                lowest_velocity = std::min( lowest_velocity, coll_velocity );
            }
            veh_self.vertical_velocity = velocity_before;
        } else if( sgn( velocity_after ) != sign_before ) {
            // Sign of velocity inverted, collisions would be in wrong direction
            break;
        }
    }

    if( vertical ) {
        veh_self.vertical_velocity = lowest_velocity;
        if( veh_self.vertical_velocity == 0 ) {
            veh_self.is_falling = false;
        }
    }

    if( empty ) {
        // HACK: Hack for dirty vehicles that didn't yet get properly removed
        veh_collision fake_coll;
        fake_coll.type = veh_coll_other;
        colls.push_back( fake_coll );
        veh_self.velocity = 0;
        veh_self.vertical_velocity = 0;
        add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Collision check on a dirty vehicle %s", veh_self.name );
        return true;
    }

    return !colls.empty();
}

// A helper to make sure mass and density is always calculated the same way
static void terrain_collision_data( map &here, const tripoint_bub_ms &p, bool bash_floor,
                                    float &mass, float &density, float &elastic )
{
    elastic = 0.30;
    // Just a rough rescale for now to obtain approximately equal numbers
    const int bash_min = here.bash_resistance( p, bash_floor );
    const int bash_max = here.bash_strength( p, bash_floor );
    mass = ( bash_min + bash_max ) / 2.0;
    density = bash_min;
}

namespace
{

struct part_collision_target {
    float mass2 = 0.0f;
    // e = 0 -> plastic collision; e = 1 -> inelastic collision
    float e = 0.3f;
    float part_dens = 0.0f;
};

void push_swimmable_critter_aside( vehicle &veh, map &here, int part, int coll_velocity,
                                   Creature &critter )
{
    tripoint_abs_ms end_pos = critter.pos_abs();
    tripoint_abs_ms start_pos;
    const std::set<tripoint_abs_ms> projected_points = ccb::domains::vehicles::topology::get_projected_part_points( veh );
    const units::angle angle =
        veh.move.dir() + ( coll_velocity > 0 ? 0_degrees : 180_degrees ) + 45_degrees *
        ( veh.parts[part].mount.x() > ccb::domains::vehicles::kinematics::pivot_point( veh,  here ).x() ? -1 : 1 );
    const std::set<tripoint_abs_ms> &cur_points = veh.get_points( true );
    // push the animal out of way until it's no longer in our vehicle and not in
    // anyone else's position
    const creature_tracker *creatures = here.world() != nullptr ? here.world()->creatures() : nullptr;
    while( ( creatures != nullptr && creatures->creature_at( end_pos, true ) ) ||
           cur_points.find( end_pos ) != cur_points.end() ||
           projected_points.find( end_pos ) != projected_points.end() ) {
        start_pos = end_pos;
        calc_ray_end( angle, 2, start_pos, end_pos );
    }
    critter.setpos( end_pos );
}

part_collision_target classify_part_collision_target( vehicle &veh, map &here,
        const tripoint_bub_ms &pos, bool bash_floor, bool is_body_collision, Creature *critter,
        const vehicle_part &vp, veh_collision &ret )
{
    part_collision_target target;
    std::optional<field_entry> potential_impassable_field = ccb::domains::maps::get_impassable_field_at( here,  pos );
    if( potential_impassable_field.has_value() ) {
        // impassable fields are not destructible
        ret.type = veh_coll_other;
        target.mass2 = 1000;
        target.e = 0.10f;
        target.part_dens = 80;
        ret.target_name = potential_impassable_field.value().name();
    } else if( is_body_collision ) {
        // Check any monster/NPC/player on the way
        ret.type = veh_coll_body;
        ret.target = critter;
        target.e = 0.30f;
        target.part_dens = 15;
        target.mass2 = units::to_kilogram( critter->get_weight() );
        ret.target_name = critter->disp_name();
    } else if( ( bash_floor && here.is_bashable_ter_furn( pos, true ) ) ||
               ( here.is_bashable_ter_furn( pos, false ) && ccb::domains::maps::move_cost_ter_furn( here,  pos ) != 2 &&
                 // Don't collide with tiny things, like flowers, unless we have a wheel in our space.
                 ( veh.part_with_feature( ret.part, VPFLAG_WHEEL, true ) >= 0 ||
                   !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_TINY, pos ) ) &&
                 // Protrusions don't collide with short terrain.
                 // Tiny also doesn't, but it's already excluded unless there's a wheel present.
                 !( veh.part_with_feature( vp.mount, "PROTRUSION", true ) >= 0 &&
                    here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SHORT, pos ) ) &&
                 // These are bashable, but don't interact with vehicles.
                 !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NOCOLLIDE, pos ) &&
                 // Do not collide with track tiles if we can use rails
                 !( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_RAIL, pos ) &&
                    veh.can_use_rails( here ) ) ) ) {
        // Movecost 2 indicates flat terrain like a floor, no collision there.
        ret.type = veh_coll_bashable;
        terrain_collision_data( here, pos, bash_floor, target.mass2, target.part_dens, target.e );
        ret.target_name = here.disp_name( pos );
    } else if( ccb::domains::maps::impassable_ter_furn( here,  pos ) ||
               ( bash_floor && !here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, pos ) ) ) {
        // not destructible
        ret.type = veh_coll_other;
        target.mass2 = 1000;
        target.e = 0.10f;
        target.part_dens = 80;
        ret.target_name = here.disp_name( pos );
    }
    return target;
}

float compute_part_collision_k( const vpart_info &vpi, float mass, float mass2, float part_dens )
{
    const itype *type = item::find_type( vpi.base_item );
    const auto &mats = type->materials;
    float mat_total = type->mat_portion_total == 0 ? 1 : type->mat_portion_total;
    float vpart_dens = 0.0f;
    if( !mats.empty() ) {
        for( const std::pair<const material_id, int> &mat_id : mats ) {
            vpart_dens += mat_id.first->density() * ( static_cast<float>( mat_id.second ) / mat_total );
        }
        // average
        vpart_dens /= mats.size();
    }

    //k=100 -> 100% damage on part
    //k=0 -> 100% damage on obj
    float material_factor = ( part_dens - vpart_dens ) * 0.5f;
    material_factor = std::max( -25.0f, std::min( 25.0f, material_factor ) );
    // factor = -25 if mass is much greater than mass2
    // factor = +25 if mass2 is much greater than mass
    const float weight_factor = mass >= mass2 ?
                                -25 * ( std::log( mass ) - std::log( mass2 ) ) / std::log( mass ) :
                                25 * ( std::log( mass2 ) - std::log( mass ) ) / std::log( mass2 );

    float k = 50 + material_factor + weight_factor;
    return std::max( 10.0f, std::min( 90.0f, k ) );
}

bool resolve_body_collision_step( vehicle &veh, const tripoint_abs_ms &p, bool vert_coll,
                                  Creature *critter, Character *ph, Character *driver,
                                  vehicle_part &vp, const vpart_info &vpi, float obj_dmg,
                                  float mass, float mass2, float e, float vel1_a, float vel2_a,
                                  float &vel2, time_duration &time_stunned, bool &smashed )
{
    int dam = obj_dmg * vpi.dmg_mod / 100;

    // We know critter is set for this type.  Assert to inform static
    // analysis.
    cata_assert( critter );

    // No blood from hallucinations
    if( !critter->is_hallucination() ) {
        if( vpi.has_flag( "SHARP" ) ) {
            vp.blood += 100 + 5 * dam;
        } else if( dam > ccb::sim::random::range( ( driver != nullptr ? driver->world() : nullptr ),  10,
                   30 ) ) {
            vp.blood += 50 + dam * 5 / 2;
        }

        veh.check_environmental_effects = true;
    }

    time_stunned = time_duration::from_turns( ( ccb::sim::random::range( (
                       driver != nullptr ? driver->world() : nullptr ),  0,
                   dam ) > 10 ) + ( ccb::sim::random::range( ( driver != nullptr ? driver->world() : nullptr ),  0,
                                    dam ) > 40 ) );
    if( time_stunned > 0_turns ) {
        critter->add_effect( effect_stunned, time_stunned );
    }

    if( ph != nullptr ) {
        ccb::domains::character::hitall( *( ph ),  dam, 40, driver );
    } else {
        const int armor = vpi.has_flag( "SHARP" ) ?
                          critter->get_armor_type( damage_cut, bodypart_id( "torso" ) ) :
                          critter->get_armor_type( damage_bash, bodypart_id( "torso" ) );
        dam = std::max( 0, dam - armor );
        critter->apply_damage( driver, bodypart_id( "torso" ), dam );
        if( !critter->has_flag( json_flag_CANNOT_TAKE_DAMAGE ) ) {
            const effect_source source = driver != nullptr ? effect_source( driver ) :
                                         effect_source::empty();
            if( vpi.has_flag( "SHARP" ) ) {
                critter->add_effect( source, effect_bleed,
                                     1_minutes * ccb::sim::random::range( ( driver != nullptr ? driver->world() : nullptr ),  1, dam ),
                                     critter->get_random_body_part_of_type( bp_type::torso ) );
            } else if( dam > 18 &&
                       ccb::sim::random::range( ( driver != nullptr ? driver->world() : nullptr ),  1, 20 ) > 15 ) {
                //low chance of lighter bleed even with non sharp objects.
                critter->add_effect( source, effect_bleed, 1_minutes,
                                     critter->get_random_body_part_of_type( bp_type::torso ) );
            }
        }
        add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Critter collision damage: %d", dam );
    }

    // Don't fling if vertical - critter got smashed into the ground
    if( !vert_coll ) {
        if( std::fabs( vel2_a ) > 10.0f ||
            std::fabs( e * mass * vel1_a ) > std::fabs( mass2 * ( 10.0f - vel2_a ) ) ) {
            const units::angle angle = rng_float( ( driver != nullptr ? driver->world() : nullptr ),
                                                  -60_degrees, 60_degrees );
            // Also handle the weird case when we don't have enough force
            // but still have to push (in such case compare momentum)
            const float push_force = std::max<float>( std::fabs( vel2_a ), 10.1f );
            // move.dir is where the vehicle is facing. If velocity is negative,
            // we're moving backwards and have to adjust the angle accordingly.
            const units::angle angle_sum =
                angle + veh.move.dir() + ( vel2_a > 0 ? 0_degrees : 180_degrees );
            ccb::sim::WorldRuntime *wr = driver != nullptr ? driver->world() : veh.world();
            if( wr != nullptr ) {
                ccb::domains::game::fling_creature( *wr, critter, angle_sum, push_force );
            }
        } else if( std::fabs( vel2_a ) > std::fabs( vel2 ) ) {
            vel2 = vel2_a;
        } else {
            // Vehicle's momentum isn't big enough to push the critter
            veh.velocity = 0;
            return false;
        }

        if( critter->is_dead_state() ) {
            smashed = true;
        } else if( critter != nullptr ) {
            // Only count critter as pushed away if it actually changed position
            smashed = critter->pos_abs() != p;
        }
    }
    return true;
}

void run_part_collision_impulse_loop( vehicle &veh, map &here, const tripoint_abs_ms &p,
                                      const tripoint_bub_ms &pos, bool vert_coll, bool bash_floor,
                                      Creature *critter, Character *ph, Character *driver,
                                      vehicle_part &vp, const vpart_info &vpi,
                                      float mass, float k, part_collision_target &target,
                                      veh_collision &ret, int &coll_velocity,
                                      bool &smashed, float &part_dmg, time_duration &time_stunned )
{
    float dmg = 0.0f;
    const int vel_sign = sgn( coll_velocity );
    // Velocity of the object we're hitting
    // Assuming it starts at 0, but we'll probably hit it many times
    // in one collision, so accumulate the velocity gain from each hit.
    float vel2 = 0.0f;
    do {
        smashed = false;
        // Impulse of vehicle
        const float vel1 = coll_velocity / 100.0f;
        // Velocity of car after collision
        const float vel1_a = ( mass * vel1 + target.mass2 * vel2 + target.e * target.mass2 * ( vel2 - vel1 ) ) /
                             ( mass + target.mass2 );
        // Velocity of object after collision
        const float vel2_a = ( mass * vel1 + target.mass2 * vel2 + target.e * mass * ( vel1 - vel2 ) ) /
                             ( mass + target.mass2 );
        // Lost energy at collision -> deformation energy -> damage
        const float E_before = 0.5f * ( mass * vel1 * vel1 )     + 0.5f * ( target.mass2 * vel2 * vel2 );
        const float E_after  = 0.5f * ( mass * vel1_a * vel1_a ) + 0.5f * ( target.mass2 * vel2_a * vel2_a );
        const float d_E = E_before - E_after;
        if( d_E <= 0 ) {
            // Deformation energy is signed
            // If it's negative, it means something went wrong
            // But it still does happen sometimes...
            if( std::fabs( vel1_a ) < std::fabs( vel1 ) ) {
                // Lower vehicle's speed to prevent infinite loops
                coll_velocity = vel1_a * 90;
            }
            if( std::fabs( vel2_a ) > std::fabs( vel2 ) ) {
                vel2 = vel2_a;
            }
            // this causes infinite loop
            if( target.mass2 == 0 ) {
                target.mass2 = 1;
            }
            continue;
        }

        add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Deformation energy: %.2f", d_E );
        // Damage calculation: Damage dealt overall
        dmg += d_E / 400;
        // Damage for vehicle-part: Always if no critters, otherwise if critter is real
        if( critter == nullptr || !critter->is_hallucination() ) {
            part_dmg = dmg * k / 100.0f;
            add_msg_debug( debugmode::DF_VEHICLE_MOVE, "Part collision damage: %.2f", part_dmg );
        }
        // Damage for object
        const float obj_dmg = dmg * ( 100.0f - k ) / 100.0f;

        if( ret.type == veh_coll_bashable ) {
            // Something bashable -- use map::bash to determine outcome
            // NOTE: Floor bashing disabled for balance reasons
            //       Floor values are still used to set damage dealt to vehicle
            smashed = here.is_bashable_ter_furn( pos, false ) &&
                      here.bash_resistance( pos, bash_floor ) <= obj_dmg &&
                      ccb::domains::maps::bash( here,  pos, obj_dmg, false, false, false, &veh ).success;
            if( smashed ) {
                if( here.is_bashable_ter_furn( pos, bash_floor ) ) {
                    // There's new terrain there to smash
                    smashed = false;
                    terrain_collision_data( here, pos, bash_floor, target.mass2, target.part_dens, target.e );
                    ret.target_name = here.disp_name( pos );
                } else if( ccb::domains::maps::impassable_ter_furn( here,  pos ) ) {
                    // There's new terrain there, but we can't smash it!
                    smashed = false;
                    ret.type = veh_coll_other;
                    target.mass2 = 1000;
                    target.e = 0.10f;
                    target.part_dens = 80;
                    ret.target_name = here.disp_name( pos );
                }
            }
        } else if( ret.type == veh_coll_body ) {
            if( !resolve_body_collision_step( veh, p, vert_coll, critter, ph, driver, vp, vpi,
                                              obj_dmg, mass, target.mass2, target.e, vel1_a, vel2_a,
                                              vel2, time_stunned, smashed ) ) {
                break;
            }
        }

        if( critter == nullptr || !critter->is_hallucination() ) {
            coll_velocity = vel1_a * 100;
        }
        // Stop processing when sign inverts, not when we reach 0
    } while( !smashed && sgn( coll_velocity ) == vel_sign );
}

void apply_part_collision_aftermath( vehicle &veh, map &here, const tripoint_bub_ms &pos,
                                     bool vert_coll, bool smashed, Creature *critter,
                                     const vehicle_part &vp, const vpart_info &vpi,
                                     const veh_collision &ret, const std::string &snd,
                                     time_duration time_stunned, float part_dmg,
                                     int prev_velocity, int coll_velocity )
{
    // Apply special effects from collision.
    if( critter != nullptr ) {
        if( !critter->is_hallucination() ) {
            if( veh.player_is_driving_this_veh( &here ) ) {
                if( time_stunned > 0_turns ) {
                    //~ 1$s - vehicle name, 2$s - part name, 3$s - NPC or monster
                    ccb::sim::messages::push( here.world(),  m_warning,
                                              _( "Your %1$s's %2$s rams into %3$s and stuns it!" ),
                                              veh.name, vp.name(), ret.target_name );
                } else {
                    //~ 1$s - vehicle name, 2$s - part name, 3$s - NPC or monster
                    ccb::sim::messages::push( here.world(),  m_warning, _( "Your %1$s's %2$s rams into %3$s!" ),
                             veh.name, vp.name(), ret.target_name );
                }
            }

            if( vpi.has_flag( "SHARP" ) ) {
                critter->bleed( here );
            } else {
                sounds::sound( here.world() != nullptr ? here.world() : veh.world(), pos, 20,
                               sounds::sound_t::combat, snd, false, "smash_success", "hit_vehicle" );
            }
        }
    } else {
        if( veh.player_is_driving_this_veh( &here ) ) {
            if( !snd.empty() ) {
                //~ 1$s - vehicle name, 2$s - part name, 3$s - collision object name, 4$s - sound message
                ccb::sim::messages::push( here.world(),  m_warning,
                                          _( "Your %1$s's %2$s rams into %3$s with a %4$s!" ),
                                          veh.name, vp.name(), ret.target_name, snd );
            } else {
                //~ 1$s - vehicle name, 2$s - part name, 3$s - collision object name
                ccb::sim::messages::push( here.world(),  m_warning, _( "Your %1$s's %2$s rams into %3$s!" ),
                         veh.name, vp.name(), ret.target_name );
            }
        }

        sounds::sound( here.world() != nullptr ? here.world() : veh.world(), pos,
                       smashed ? 80 : 50, sounds::sound_t::combat, snd, false, "smash_success",
                       "hit_vehicle" );
    }

    if( smashed && !vert_coll ) {
        int turn_amount = ccb::sim::random::range( here.world(),  1,
                          3 ) * std::sqrt( static_cast<double>( part_dmg ) );
        turn_amount /= 15;
        if( turn_amount < 1 ) {
            turn_amount = 1;
        }
        turn_amount *= 15;
        if( turn_amount > 120 ) {
            turn_amount = 120;
        }
        int turn_roll = ccb::sim::random::range( here.world(),  0, 100 );
        // Probability of skidding increases with higher delta_v
        if( turn_roll < std::abs( ( prev_velocity - coll_velocity ) / 100.0f * 2.0f ) ) {
            //delta_v = vel1 - vel1_a
            //delta_v = 50 mph -> 100% probability of skidding
            //delta_v = 25 mph -> 50% probability of skidding
            veh.skidding = true;
            ccb::domains::vehicles::kinematics::turn( veh,
                    units::from_degrees( ccb::sim::random::chance( here.world(),  2 ) ? turn_amount : -turn_amount ) );
        }
    }
}

} // namespace

veh_collision vehicle::part_collision( map &here, int part, const tripoint_abs_ms &p,
                                       bool just_detect, bool bash_floor )
{
    tripoint_bub_ms pos = here.get_bub( p );
    // Vertical collisions need to be handled differently
    // All collisions have to be either fully vertical or fully horizontal for now
    const bool vert_coll = bash_floor || p.z() != abs_part_pos( part ).z();
    Creature *critter = ( here.world() != nullptr && here.world()->creatures() != nullptr )
                        ? here.world()->creatures()->creature_at( p, true )
                        : nullptr;
    Character *ph = dynamic_cast<Character *>( critter );

    Character *driver = get_driver( here );

    // If in a vehicle assume it's this one
    if( ph != nullptr && ph->body_state().in_vehicle ) {
        critter = nullptr;
        ph = nullptr;
    }

    const optional_vpart_position ovp = here.veh_at( p );
    // Disable vehicle/critter collisions when bashing floor
    // TODO: More elegant code
    const bool is_veh_collision = !bash_floor && ovp && &ovp->vehicle() != this;
    const bool is_body_collision = !bash_floor && critter != nullptr;

    veh_collision ret;
    ret.type = veh_coll_nothing;
    ret.part = part;

    // Vehicle collisions are a special case. just return the collision.
    // The map takes care of the dynamic stuff.
    if( is_veh_collision ) {
        ret.type = veh_coll_veh;
        //"imp" is too simplistic for vehicle-vehicle collisions
        ret.target = &ovp->vehicle();
        ret.target_part = ovp->part_index();
        ret.target_name = ovp->vehicle().disp_name();
        return ret;
    }

    // Typical rotor tip speed in MPH * 100.
    int rotor_velocity = 45600;
    // Non-vehicle collisions can't happen when the vehicle is not moving
    int &coll_velocity = ( parts[part].info().has_flag( VPFLAG_ROTOR ) == 0 ) ?
                         ( vert_coll ? vertical_velocity : velocity ) :
                         rotor_velocity;
    if( !just_detect && coll_velocity == 0 ) {
        return ret;
    }

    if( is_body_collision ) {
        // critters on a BOARDABLE part in this vehicle aren't colliding
        if( ovp && ( &ovp->vehicle() == this ) && get_monster( here, ovp->part_index() ) ) {
            return ret;
        }
        // we just ran into a fish, so move it out of the way
        if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, critter->pos_bub() ) ) {
            push_swimmable_critter_aside( *this, here, part, coll_velocity, *critter );
            return ret;
        }
    }

    // Damage armor before damaging any other parts
    // Actually target, not just damage - spiked plating will "hit back", for example
    const int armor_part = part_with_feature( ret.part, VPFLAG_ARMOR, true );
    if( armor_part >= 0 ) {
        ret.part = armor_part;
    }
    vehicle_part &vp = this->part( ret.part );
    const vpart_info &vpi = vp.info();

    part_collision_target target = classify_part_collision_target( *this, here, pos, bash_floor,
                                   is_body_collision, critter, vp, ret );
    if( ret.type == veh_coll_nothing || just_detect ) {
        // Hit nothing or we aren't actually hitting
        return ret;
    }
    ccb::domains::vehicles::autopilot::stop_autodriving( *this );
    // Calculate mass AFTER checking for collision
    //  because it involves iterating over all cargo
    // Rotors only use rotor mass in calculation.
    const float mass = vpi.has_flag( VPFLAG_ROTOR )
                       ? to_kilogram( vp.base.weight() )
                       : to_kilogram( total_mass( here ) );

    const float k = compute_part_collision_k( vpi, mass, target.mass2, target.part_dens );

    bool smashed = true;
    const std::string snd = _( "smash!" );
    float part_dmg = 0.0f;
    // Calculate Impulse of car
    time_duration time_stunned = 0_turns;
    const int prev_velocity = coll_velocity;

    run_part_collision_impulse_loop( *this, here, p, pos, vert_coll, bash_floor,
                                     critter, ph, driver, vp, vpi, mass, k, target,
                                     ret, coll_velocity, smashed, part_dmg, time_stunned );
    apply_part_collision_aftermath( *this, here, pos, vert_coll, smashed, critter,
                                    vp, vpi, ret, snd, time_stunned, part_dmg,
                                    prev_velocity, coll_velocity );

    ret.imp = part_dmg;
    return ret;
}

// Simple boilerplate extracted to a static to re-use.
static std::pair<double, double> item_hardness_calc( const item &it )
{
    // To prevent DBZ. A material's chip resist could well be 0!
    const double min_value_clamp = 0.001;
    const double max_value_clamp = 1000.0;
    // These are intentionally "reversed".
    double min_hardness = max_value_clamp;
    double max_hardness = min_value_clamp;
    const std::map<material_id, int> &mats = it.made_of();
    if( mats.empty() ) {
        // weird item, no defined materials. Just skip it.
        return std::make_pair( min_value_clamp, max_value_clamp );
    }
    for( const std::pair<const material_id, int> &mat_pair : mats ) {
        const double chip_resist = mat_pair.first->chip_resist();
        min_hardness = std::min( min_hardness, chip_resist );
        max_hardness = std::max( max_hardness, chip_resist );
    }
    min_hardness = std::clamp( min_hardness, min_value_clamp, max_value_clamp );
    max_hardness = std::clamp( max_hardness, min_value_clamp, max_value_clamp );
    return std::make_pair( min_hardness, max_hardness );
}

double vehicle::hit_probability( const item &it, const vehicle_part *vp_wheel )
{
    // We don't have item widths, so just go with length. This will cause long narrow items to cover the maximum
    // extent at all times, rather than account for orientation.
    const double item_coverage = to_millimeter( it.length() ) / 1000.0;

    const double wheel_coverage = static_cast<double>( vp_wheel->contact_area() ) / 100000.0;
    return std::min( wheel_coverage + item_coverage, 1.0 );
}

double ccb::domains::vehicles::collision::wheel_damage_chance_vs_item( const vehicle &veh_self,  const item &it, const vehicle_part &vp_wheel )
{
    // We damage the tire, so we want to pick the weakest material
    double wheel_hardness = item_hardness_calc( vp_wheel.get_base() ).first;
    if( vp_wheel.info().has_flag( "RESIST_RUNOVER_DAMAGE" ) ) {
        // Wheels with the flag have double effective hardness due to their design, etc.
        wheel_hardness = wheel_hardness * 2.0;
    }
    // Items attempting to do damage use the best/hardest possible value, the pointy bits.
    const double item_hardness = item_hardness_calc( it ).second;
    // CCB: soften wheel damage from debris by using a sixth-power hardness
    // ratio capped at 0.2 instead of upstream's squared ratio.
    // It is exponentially more difficult for soft items to damage wheels, even if you're hitting a lot of them.
    const double chance_to_damage = std::min( std::pow( item_hardness / wheel_hardness, 6.0 ), 0.2 );
    add_msg_debug( debugmode::DF_VEHICLE_MOVE,
                   "Vehicle %s running over item %s."
                   "\n Chance to damage: %f%%."
                   "\n Item hardness: %f"
                   "\n Wheel hardness: %f",
                   veh_self.disp_name(), it.tname(), chance_to_damage * 100.0, item_hardness,
                   wheel_hardness );
    return chance_to_damage;
}

static void apply_tire_punctures( vehicle_part *vp_wheel, std::vector<std::string> *messages )
{
    if( vp_wheel->has_fault( fault_flat_tire_riding_on_rims ) ) { // Already in worst possible state.
        return;
    }

    if( !vp_wheel->has_fault( fault_punctured_tires ) ) {
        if( vp_wheel->fault_set( fault_punctured_tires ) ) {
            messages->emplace_back( string_format(
                                        _( "You hear a loud pop from below, and your vehicle suddenly start to wobble like crazy!" ) ) );
            return;
        }
    } else {
        // Already punctured, but get hit *again* --> chance to instantly set 100% flat
        if( vp_wheel->fault_set( fault_flat_tire_riding_on_rims ) ) {
            messages->emplace_back( string_format(
                                        _( "With a jolt, hitting something has blown out your tire!" ) ) );
            return;
        }
    }
}

static void apply_generic_wheel_fault( vehicle_part *vp_wheel, std::vector<std::string> *messages,
                                       const ccb::sim::WorldRuntime *world )
{
    if( vp_wheel->has_fault( fault_axle_broken ) ) { // Already in worst possible state.
        return;
    }

    // 90% chance to just crack rim on 'first' failure
    // 10% chance to go straight to broken axle on any 'first' failure
    // Wagon wheels are notorious for this kind of critical failure.
    if( !vp_wheel->has_fault( fault_cracked_rim ) && ccb::sim::random::ratio( world,  90, 100 ) ) {
        if( vp_wheel->fault_set( fault_cracked_rim ) ) {
            messages->emplace_back( string_format(
                                        _( "You hear a crunch as you run something over!" ) ) );
            return;
        }
    } else {
        if( vp_wheel->fault_set( fault_axle_broken ) ) {
            messages->emplace_back( string_format(
                                        _( "Your vehicle lurches as one of the wheels gives out!" ) ) );
            return;
        }
    }
}

static void apply_wheel_faults( vehicle_part *vp_wheel, std::vector<std::string> *messages,
                                const ccb::sim::WorldRuntime *world = nullptr )
{
    if( vp_wheel->faults_potential().count( fault_punctured_tires ) ) { // Most wheels
        apply_tire_punctures( vp_wheel, messages );
    } else if( vp_wheel->faults_potential().count( fault_cracked_rim ) ) { // Wooden cart wheels
        apply_generic_wheel_fault( vp_wheel, messages, world );
    }
}

void ccb::domains::vehicles::collision::damage_wheel_on_item( const vehicle &veh_self,  vehicle_part *vp_wheel, const item &it,
                                    std::vector<std::string> *messages )
{
    if( !it.has_flag( json_flag_PUNCTURE_VEHICLE_WHEELS ) ) {
        return;
    }
    if( veh_self.part_with_feature( veh_self.index_of_part( vp_wheel ), VPFLAG_TRAP_PROOF, true ) >= 0 ) {
        return;
    }

    const double chance_to_damage = ccb::domains::vehicles::collision::wheel_damage_chance_vs_item( veh_self,  it, *vp_wheel );

    if( chance_to_damage > 0.0 && chance_to_damage >= rng_float( veh_self.world(),  0.0, 1.0 ) ) {
        apply_wheel_faults( vp_wheel, messages, veh_self.world() );
        if( veh_self.world() != nullptr && veh_self.world()->active_map_context() != nullptr ) {
            map &here = veh_self.world()->current_map();
            ccb::domains::vehicles::kinematics::refresh_pivot( veh_self, here );
        }
        return;
    }
}

void ccb::domains::vehicles::collision::handle_trap( vehicle &veh_self,  map *here, const tripoint_bub_ms &p, vehicle_part &vp_wheel )
{
    if( !vp_wheel.info().has_flag( VPFLAG_WHEEL ) ) {
        debugmsg( "vehicle::handle_trap called on non-WHEEL part" );
        return;
    }
    if( veh_self.part_with_feature( veh_self.index_of_part( &vp_wheel ), VPFLAG_TRAP_PROOF, true ) >= 0 ) {
        return;
    }
    const trap &tr = here->tr_at( p );

    if( tr.is_null() ) {
        // If the trap doesn't exist, we can't interact with it, so just return
        return;
    }
    const vehicle_handle_trap_data &veh_data = tr.vehicle_data;

    if( veh_data.is_falling ) {
        return;
    }

    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                                       ( here != nullptr ? here->world() : nullptr );
    if( wr == nullptr || here == nullptr ) {
        return;
    }
    Character &player_character = wr->player();
    const Character *driver = veh_self.get_driver( *here );
    const bool seen = player_character.sees( *here, p );
    const bool known = tr.can_see( p, player_character );
    const bool damage_done = vp_wheel.info().durability <= veh_data.damage;
    if( seen && damage_done ) {
        if( known ) {
            //~ %1$s: name of the vehicle; %2$s: name of the related vehicle part; %3$s: trap name
            ccb::sim::messages::push( player_character.world(),  m_bad, _( "The %1$s's %2$s runs over %3$s." ),
                                      veh_self.name, vp_wheel.name(), tr.name() );
        } else {
            ccb::sim::messages::push( player_character.world(),  m_bad,
                                      _( "The %1$s's %2$s runs over something." ), veh_self.name, vp_wheel.name() );
        }
    }

    if( veh_data.chance >= ccb::sim::random::range( player_character.world(),  1, 100 ) ) {
        if( veh_data.sound_volume > 0 ) {
            sounds::sound( wr, p, veh_data.sound_volume, sounds::sound_t::combat, veh_data.sound,
                           false, veh_data.sound_type, veh_data.sound_variant );
        }
        if( veh_data.do_explosion ) {
            explosion_handler::explosion( driver, here, p, veh_data.damage, 0.5f, false, veh_data.shrapnel );
            // Don't damage wheels with very high durability, such as roller drums or rail wheels
        } else if( damage_done ) {
            // Hit the wheel directly since it ran right over the trap.
            ccb::domains::vehicles::collision::damage_direct( veh_self,  *here, vp_wheel, veh_data.damage );
        }
        bool still_has_trap = true;
        if( veh_data.remove_trap || veh_data.do_explosion ) {
            here->remove_trap( p );
            still_has_trap = false;
        }
        for( const auto &it : veh_data.spawn_items ) {
            int cnt = roll_remainder( player_character.world(),  it.second );
            if( cnt > 0 ) {
                here->spawn_item( p, it.first, cnt );
            }
        }
        if( veh_data.set_trap ) {
            here->trap_set( p, veh_data.set_trap.id() );
            still_has_trap = true;
        }
        if( still_has_trap && veh_self.player_is_driving_this_veh( here ) ) {
            const trap &tr = here->tr_at( p );
            if( seen || known ) {
                // known status has been reset by map::trap_set()
                ccb::domains::character::add_known_trap( player_character,  p, tr );
            }
            if( seen && !known ) {
                // hard to miss!
                const std::string direction = direction_name( direction_from( player_character.pos_bub(), p ) );
                if( tr.id != tr_thick_ice ) {
                    ccb::sim::messages::push( player_character.world(),  _( "You've spotted a %1$s to the %2$s!" ),
                                              tr.name(), direction );
                }
            }
        }
    }
}

monster *ccb::domains::vehicles::fuel::get_harnessed_animal( const vehicle &veh_self,  const map &here )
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

void ccb::domains::vehicles::kinematics::selfdrive( vehicle &veh_self,  map &here, const int trn, const int acceleration )
{
    if( !veh_self.is_towed() && !veh_self.magic && !ccb::domains::vehicles::fuel::get_harnessed_animal( veh_self,  here ) &&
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
    if( veh_self.skidding && ccb::domains::vehicles::kinematics::valid_wheel_config( veh_self,  here ) ) {
        const float handling_diff = ccb::domains::vehicles::kinematics::handling_difficulty( veh_self,  here );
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

bool ccb::domains::vehicles::kinematics::check_heli_descend( const vehicle &veh_self,  map &here, Character &p )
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
        if( pt.z() < -OVERMAP_DEPTH || !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, pos ) ) {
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

bool ccb::domains::vehicles::kinematics::check_heli_ascend( const vehicle &veh_self,  map &here, Character &p )
{
    if( !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
        debugmsg( "A vehicle is somehow flying without being an aircraft" );
        return true;
    }
    if( veh_self.velocity > 0 && !veh_self.is_flying_in_air() ) {
        p.add_msg_if_player( m_bad, _( "It would be unsafe to try and take off while you are moving." ) );
        return false;
    }
    if( veh_self.sm_pos.z() + 1 >= OVERMAP_HEIGHT ) {
        return false; // don't allow trying to ascend to max zlevel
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

void ccb::domains::vehicles::kinematics::pldrive( vehicle &veh_self,  map &here, Character &driver, const int trn, const int acceleration,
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
    const float handling_diff = ccb::domains::vehicles::kinematics::handling_difficulty( veh_self,  here ) + non_prof_penalty;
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
    if( veh_self.skidding && trn != 0 && ccb::domains::vehicles::kinematics::valid_wheel_config( veh_self,  here ) ) {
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

void ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( const vehicle &veh_self,  map &here, units::angle new_turn_dir,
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
        ccb::domains::vehicles::topology::coord_translate( veh_self,  mdir.dir(), ccb::domains::vehicles::kinematics::pivot_point( veh_self,  here ), wheel.mount,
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

bool ccb::domains::vehicles::kinematics::allow_manual_turn_on_rails( const vehicle &veh_self,  map &here, units::angle &corrected_turn_dir )
{
    bool allow_turn_on_rail = false;
    // driver tried to turn rails vehicle
    if( veh_self.turn_dir != veh_self.face.dir() ) {
        corrected_turn_dir = get_corrected_turn_dir( veh_self.turn_dir, veh_self.face.dir() );

        int wheels_on_rail;
        int turning_wheels_that_are_one_axis;
        ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( veh_self,  here,  corrected_turn_dir, true, ter_furn_flag::TFLAG_RAIL,
                                      wheels_on_rail,
                                      turning_wheels_that_are_one_axis );
        if( ccb::domains::vehicles::kinematics::is_wheel_state_correct_to_turn_on_rails( veh_self,  wheels_on_rail, veh_self.rail_wheelcache.size(),
                turning_wheels_that_are_one_axis ) ) {
            allow_turn_on_rail = true;
        }
    }
    return allow_turn_on_rail;
}

bool ccb::domains::vehicles::kinematics::allow_auto_turn_on_rails( const vehicle &veh_self,  map &here, units::angle &corrected_turn_dir )
{
    bool allow_turn_on_rail = false;
    // check if autoturn is possible
    if( veh_self.turn_dir == veh_self.face.dir() ) {
        // precalculate wheels for every direction
        int straight_wheels_on_rail;
        int straight_turning_wheels_that_are_one_axis;
        ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( veh_self,  here, veh_self.face.dir(), true, ter_furn_flag::TFLAG_RAIL,
                                      straight_wheels_on_rail,
                                      straight_turning_wheels_that_are_one_axis );

        units::angle left_turn_dir =
            get_corrected_turn_dir( veh_self.face.dir() - 45_degrees, veh_self.face.dir() );
        int leftturn_wheels_on_rail;
        int leftturn_turning_wheels_that_are_one_axis;
        ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( veh_self,  here, left_turn_dir, true, ter_furn_flag::TFLAG_RAIL,
                                      leftturn_wheels_on_rail,
                                      leftturn_turning_wheels_that_are_one_axis );

        units::angle right_turn_dir =
            get_corrected_turn_dir( veh_self.face.dir() + 45_degrees, veh_self.face.dir() );
        int rightturn_wheels_on_rail;
        int rightturn_turning_wheels_that_are_one_axis;
        ccb::domains::vehicles::kinematics::precalculate_vehicle_turning( veh_self,  here, right_turn_dir, true, ter_furn_flag::TFLAG_RAIL,
                                      rightturn_wheels_on_rail,
                                      rightturn_turning_wheels_that_are_one_axis );

        // if bad terrain ahead (landing wheels num is low)
        if( straight_wheels_on_rail <= leftturn_wheels_on_rail &&
            ccb::domains::vehicles::kinematics::is_wheel_state_correct_to_turn_on_rails( veh_self,  leftturn_wheels_on_rail, veh_self.rail_wheelcache.size(),
                    leftturn_turning_wheels_that_are_one_axis ) ) {
            allow_turn_on_rail = true;
            corrected_turn_dir = left_turn_dir;
        } else if( straight_wheels_on_rail <= rightturn_wheels_on_rail &&
                   ccb::domains::vehicles::kinematics::is_wheel_state_correct_to_turn_on_rails( veh_self,  rightturn_wheels_on_rail, veh_self.rail_wheelcache.size(),
                           rightturn_turning_wheels_that_are_one_axis ) ) {
            allow_turn_on_rail = true;
            corrected_turn_dir = right_turn_dir;
        }
    }
    return allow_turn_on_rail;
}

bool ccb::domains::vehicles::kinematics::is_wheel_state_correct_to_turn_on_rails( const vehicle &veh_self,  int wheels_on_rail, int wheel_count,
        int turning_wheels_that_are_one_axis )
{
    return ( wheels_on_rail >= 2 || // minimum wheels to be able to turn (excluding one axis vehicles)
             ( wheels_on_rail == 1 && ( wheel_count == 1 ||
                                        veh_self.all_wheels_on_one_axis ) ) ) // for bikes or 1 wheel vehicle
           && ( wheels_on_rail !=
                turning_wheels_that_are_one_axis // wheels that want to turn is not on same axis
                || veh_self.all_wheels_on_one_axis ||
                ( std::abs( veh_self.rail_wheel_bounding_box.p2.x() - veh_self.rail_wheel_bounding_box.p1.x() ) < 4 &&
                  veh_self.velocity < 0 ) );
    // allow turn for vehicles with wheel distance < 4 when moving backwards
}

namespace
{

bool resolve_act_on_map_step( vehicle &veh_self, map &here, Character *operator_character,
                              bool controlled, bool should_fall, bool falling_only,
                              tripoint_rel_ms &dp, tileray &mdir )
{
    bool can_use_rails = veh_self.can_use_rails( here );
    if( ccb::sim::random::chance( here.world(),  10 ) ) {
        if( operator_character ) {
            const character_action_guard driver_lifetime( *operator_character );
            const safe_reference<vehicle> lifetime = veh_self.get_safe_reference();
            operator_character->practice( skill_driving, 1 );
            if( !lifetime ) {
                return false;
            }
        }

        // Eventually send it skidding if no control
        // But not if it's remotely controlled, is in water or can use rails
        if( !controlled && !( veh_self.is_watercraft() && veh_self.can_float( here ) ) && !can_use_rails &&
            !veh_self.is_flying && veh_self.requested_z_change == 0 ) {
            veh_self.skidding = true;
        }
    }

    if( veh_self.skidding && ccb::sim::random::chance( here.world(),  4 ) ) {
        // Might turn uncontrollably while skidding
        ccb::domains::vehicles::kinematics::turn( veh_self,
                ::vehicles::steer_increment * ( ccb::sim::random::chance( here.world(),  2 ) ? -1 : 1 ) );
    }

    if( should_fall ) {
        // TODO: Insert a (hard) driving test to stop this from happening
        veh_self.skidding = true;
    }

    bool allow_turn_on_rail = false;
    if( can_use_rails && !falling_only ) {
        units::angle corrected_turn_dir;
        allow_turn_on_rail = ccb::domains::vehicles::kinematics::allow_manual_turn_on_rails( veh_self,  here,  corrected_turn_dir );
        if( !allow_turn_on_rail ) {
            allow_turn_on_rail = ccb::domains::vehicles::kinematics::allow_auto_turn_on_rails( veh_self,  here, corrected_turn_dir );
        }
        if( allow_turn_on_rail ) {
            veh_self.turn_dir = corrected_turn_dir;
        }
    }

    bool assisted_step = false;
    if( veh_self.turning_arc ) {
        if( !operator_character || veh_self.skidding || should_fall || falling_only ||
            veh_self.is_flying || veh_self.is_on_ramp || can_use_rails || veh_self.is_autodriving || veh_self.autopilot_on ||
            veh_self.velocity <= 0 || ccb::domains::vehicles::kinematics::steering_effectiveness( veh_self,  here ) <= 0.0f ) {
            veh_self.turning_arc.reset();
        } else {
            assisted_step = true;
            veh_self.last_turn = units::from_radians( veh_self.turning_arc->advance( to_radians( veh_self.turn_dir ) ) );
            veh_self.turn_dir = normalize( veh_self.turn_dir + veh_self.last_turn );
            if( veh_self.turning_arc->finished() ) {
                veh_self.turning_arc.reset();
            }
        }
    }

    // The direction we're moving
    if( veh_self.skidding || should_fall ) {
        // If skidding, it's the move vector
        // Same for falling - no air control
        mdir = veh_self.move;
    } else if( assisted_step ) {
        mdir = veh_self.face;
        mdir.redirect( veh_self.turn_dir );
    } else if( veh_self.turn_dir != veh_self.face.dir() && ( !can_use_rails || allow_turn_on_rail ) ) {
        // Driver turned vehicle, get turn_dir
        mdir.init( veh_self.turn_dir );
    } else {
        // Not turning, keep face.dir
        mdir = veh_self.face;
    }

    if( std::abs( veh_self.velocity ) >= 20 && !falling_only ) {
        mdir.advance( veh_self.velocity < 0 ? -1 : 1 );
        dp.x() = mdir.dx();
        dp.y() = mdir.dy();
    }

    if( should_fall ) {
        dp.z() = -1;
        veh_self.is_flying = false;
    } else {
        dp.z() = veh_self.requested_z_change;
        veh_self.requested_z_change = 0;
        if( dp.z() > 0 && ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
            veh_self.is_flying = true;
        }
    }
    return true;
}

} // namespace

vehicle *ccb::domains::vehicles::kinematics::act_on_map( vehicle &veh_self,  map &here )
{
    const tripoint_bub_ms pt = veh_self.pos_bub( here );
    if( !here.inbounds( pt ) ) {
        dbg( D_INFO ) << "stopping out-of-map vehicle.  (x,y,z)=(" << pt.x() << "," << pt.y() << "," <<
                      pt.z() <<
                      ")";
        veh_self.stop( here );
        veh_self.of_turn = 0;
        veh_self.is_falling = false;
        return (&veh_self);
    }
    if( veh_self.decrement_summon_timer( here ) ) {
        return nullptr;
    }
    Character *operator_character = vehicle_operator( veh_self, here );
    const bool controlled = operator_character || veh_self.tags.count( "IN_CONTROL_OVERRIDE" );
    // TODO: Remove this hack, have vehicle sink a z-level
    if( veh_self.in_deep_water && !veh_self.can_float( here ) ) {
        if( operator_character ) {
            operator_character->add_msg_if_player( m_bad, _( "Your %s sank." ), veh_self.name );
            if( resolve_remote_vehicle( *operator_character, here ) == (&veh_self) ) {
                set_remote_vehicle( *operator_character, here, nullptr );
            }
        }
        veh_self.unboard_all( here );

        ccb::domains::maps::on_vehicle_moved( here,  veh_self.sm_pos.z() );
        // Destroy vehicle (sank to nowhere)
        here.destroy_vehicle( (&veh_self) );
        return nullptr;
    }

    // It needs to fall when it has no support OR was falling before
    //  so that vertical collisions happen.
    const bool should_fall = veh_self.is_falling || veh_self.vertical_velocity != 0;

    // TODO: Saner diagonal movement, so that you can jump off cliffs properly
    // The ratio of vertical to horizontal movement should be vertical_velocity/velocity
    //  for as long as of_turn doesn't run out.
    if( should_fall ) {
        // 9.8 m/s^2
        const float g = 9.8f;
        // Convert from 100*mph to m/s
        const float old_vel = vmiph_to_mps( veh_self.vertical_velocity );
        // Formula is v_2 = sqrt( 2*d*g + v_1^2 )
        // Note: That drops the sign
        const float new_vel = -std::sqrt( 2 * tile_height * g + old_vel * old_vel );
        veh_self.vertical_velocity = mps_to_vmiph( new_vel );
        veh_self.is_falling = true;
    } else {
        // Not actually falling, was just marked for fall test
        veh_self.is_falling = false;
    }

    // Low enough for bicycles to go in reverse.
    // If the movement is due to a change in z-level, i.e a helicopter then the lateral movement will often be zero.
    if( !should_fall && std::abs( veh_self.velocity ) < 20 && veh_self.requested_z_change == 0 ) {
        veh_self.stop( here );
        veh_self.of_turn -= .321f;
        return (&veh_self);
    }

    const float wheel_traction_area = ccb::domains::maps::vehicle_wheel_traction( here,  veh_self );
    const float traction = ccb::domains::vehicles::kinematics::k_traction( veh_self,  here, wheel_traction_area );
    if( traction < 0.001f ) {
        veh_self.of_turn = 0;
        if( !should_fall ) {
            veh_self.stop( here );
            if( veh_self.floating.empty() ) {
                ccb::sim::messages::push( here.world(),  m_info, _( "Your %s can't move on this terrain." ),
                                          veh_self.name );
            } else {
                ccb::sim::messages::push( here.world(),  m_info, _( "Your %s is beached." ), veh_self.name );
            }
            return (&veh_self);
        }
    }
    const float turn_cost = ::vehicles::vmiph_per_tile / std::max<float>( 0.0001f, std::abs( veh_self.velocity ) );

    // Can't afford it this turn?
    // Low speed shouldn't prevent vehicle from falling, though
    bool falling_only = false;
    if( turn_cost >= veh_self.of_turn && ( ( !veh_self.is_flying && veh_self.requested_z_change == 0 ) ||
                                  !ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) ) {
        if( !should_fall ) {
            veh_self.of_turn_carry = veh_self.of_turn;
            veh_self.of_turn = 0;
            return (&veh_self);
        }
        falling_only = true;
    }

    // Decrease of_turn if falling+moving, but not when it's lower than move cost
    if( !falling_only ) {
        veh_self.of_turn -= turn_cost;
    }

    tileray mdir;
    tripoint_rel_ms dp;
    if( !resolve_act_on_map_step( veh_self, here, operator_character, controlled,
                                  should_fall, falling_only, dp, mdir ) ) {
        return nullptr;
    }

    return ccb::domains::maps::move_vehicle( here,  veh_self, dp, mdir );
}

bool ccb::domains::vehicles::topology::level_vehicle( vehicle &veh_self,  map &here )
{
    if( veh_self.is_flying && ccb::domains::vehicles::kinematics::is_aircraft( veh_self,  here ) ) {
        return true;
    }
    veh_self.is_on_ramp = false;
    // make sure that all parts are either supported across levels or on the same level
    std::map<int, bool> no_support;
    for( vehicle_part &prt : veh_self.parts ) {
        if( prt.mount_level != 0 || prt.info().location != vpart_location_structure ) {
            continue;
        }
        const tripoint_bub_ms part_pos = veh_self.bub_part_pos( here, prt );
        if( no_support.find( part_pos.z() ) == no_support.end() ) {
            no_support[part_pos.z()] = part_pos.z() > -OVERMAP_DEPTH;
        }
        if( no_support[part_pos.z()] ) {
            no_support[part_pos.z()] = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, part_pos ) &&
                                       !ccb::domains::maps::supports_above( here,  part_pos + tripoint::below );
        }
        if( !veh_self.is_on_ramp &&
            ( here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, tripoint_bub_ms( part_pos.x(), part_pos.y(),
                             part_pos.z() - 1 ) ) ||
              here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, tripoint_bub_ms( part_pos.x(), part_pos.y(),
                             part_pos.z() + 1 ) ) ) ) {
            veh_self.is_on_ramp = true;
        }
    }
    std::set<int> dropped_parts;
    // if it's unsupported but on the same level, just let it fall
    bool center_drop = false;
    bool adjust_level = false;
    if( no_support.size() > 1 ) {
        for( int zlevel = -OVERMAP_DEPTH; zlevel <= OVERMAP_DEPTH; zlevel++ ) {
            if( no_support.find( zlevel ) == no_support.end() || !no_support[zlevel] ) {
                continue;
            }
            center_drop |= veh_self.pos_abs().z() == zlevel;
            adjust_level = true;
            // drop unsupported parts 1 zlevel
            for( size_t prt = 0; prt < veh_self.parts.size(); prt++ ) {
                if( veh_self.abs_part_pos( prt ).z() - veh_self.parts[prt].mount_level == zlevel ) {
                    dropped_parts.insert( static_cast<int>( prt ) );
                }
            }
        }
    }
    if( adjust_level ) {
        ccb::domains::maps::displace_vehicle( here,  veh_self, tripoint_rel_ms::below, center_drop, dropped_parts );
        return false;
    } else {
        return true;
    }
}

void ccb::domains::vehicles::kinematics::check_falling_or_floating( vehicle &veh_self )
{
    if( veh_self.world() == nullptr || veh_self.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = veh_self.world()->current_map();

    // Buoyancy needs no engine, but rotor lift requires a running, fueled engine.
    const bool has_lift = veh_self.is_airship( here ) || ( veh_self.engine_on && veh_self.is_rotorcraft( here ) );
    if( veh_self.is_flying && has_lift ) {
        veh_self.is_falling = false;
        veh_self.in_deep_water = false;
        veh_self.in_water = false;
        return;
    }

    veh_self.is_falling = true;
    veh_self.is_flying = false;

    auto has_support = [&here]( const tripoint_bub_ms & position, const bool water_supports ) {
        // if we're at the bottom of the z-levels, we're supported
        if( position.z() == -OVERMAP_DEPTH ) {
            return true;
        }
        // water counts as support if we're swimming and checking to see if we're falling, but
        // not to see if the wheels are supported at all
        if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIMMABLE, position ) ) {
            return water_supports;
        }
        if( !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_FLOOR, position ) ) {
            return true;
        }
        tripoint_bub_ms below( position + tripoint::below );
        return ccb::domains::maps::supports_above( here,  below );
    };
    // Check under the wheels, if they're supported nothing else matters.
    int supported_wheels = 0;
    for( int wheel_index : veh_self.wheelcache ) {
        const tripoint_bub_ms position = veh_self.bub_part_pos( here, wheel_index );
        if( has_support( position, false ) ) {
            ++supported_wheels;
        }
    }
    // If half of the wheels are supported, we're not falling and we're not in water.
    if( supported_wheels > 0 &&
        static_cast<size_t>( supported_wheels ) * 2 >= veh_self.wheelcache.size() ) {
        veh_self.is_falling = false;
        veh_self.in_water = false;
        veh_self.in_deep_water = false;
        return;
    }
    // TODO: Make the vehicle "slide" towards its center of weight
    //  when it's not properly supported
    std::set<tripoint_abs_ms> pts;
    for( const vpart_reference &vp : veh_self.get_all_parts() ) {
        if( vp.part().mount_level == 0 ) {
            pts.insert( vp.pos_abs() );
        }
    }
    if( pts.empty() ) {
        // Dirty vehicle with no parts
        veh_self.is_falling = false;
        veh_self.in_deep_water = false;
        veh_self.in_water = false;
        veh_self.is_flying = false;
        return;
    }

    size_t deep_water_tiles = 0;
    size_t water_tiles = 0;
    for( const tripoint_abs_ms &position : pts ) {
        const tripoint_bub_ms pos = here.get_bub( position );
        deep_water_tiles += here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, pos ) ? 1 : 0;
        water_tiles += here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos ) ? 1 : 0;
        if( !veh_self.is_falling ) {
            continue;
        }
        veh_self.is_falling = !has_support( pos, true );
    }
    // in_deep_water if 2/3 of the vehicle is in deep water
    veh_self.in_deep_water = 3 * deep_water_tiles >= 2 * pts.size();
    // in_water if 1/2 of the vehicle is in water at all
    veh_self.in_water =  2 * water_tiles >= pts.size();
    // Water counts as support above, but a buoyant airship still has lift
    // at the water surface, even when loaded without the flying flag.
    if( ( veh_self.is_falling && has_lift ) || ( veh_self.in_water && veh_self.is_airship( here ) ) ) {
        veh_self.is_falling = false;
        veh_self.is_flying = true;
        veh_self.in_water = false;
        veh_self.in_deep_water = false;
    }
}

float ccb::domains::maps::vehicle_wheel_traction( map &map_self,  const vehicle &veh, bool ignore_movement_modifiers )
{
    if( veh.is_in_water( /* deep_water = */ true ) ) {
        return veh.can_float( map_self ) ? 1.0f : -1.0f;
    }
    if( veh.is_watercraft() && veh.can_float( map_self ) ) {
        return 1.0f;
    }

    if( veh.wheelcache.empty() ) {
        // TODO: Assume it is digging in dirt
        // TODO: Return something that could be reused for dragging
        return 0.0f;
    }

    float traction_wheel_area = 0.0f;
    for( const int wheel_idx : veh.wheelcache ) {
        const vehicle_part &vp = veh.part( wheel_idx );
        const vpart_info &vpi = vp.info();
        const tripoint_bub_ms pp = veh.bub_part_pos( map_self, vp );
        const ter_t &tr = map_self.ter( pp ).obj();
        if( tr.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ||
            tr.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
            continue; // No traction from wheel in deep water or air
        }

        int move_mod = ccb::domains::maps::move_cost_ter_furn( map_self,  pp );
        if( move_mod == 0 ) {
            return 0.0f; // Vehicle locked in wall, shouldn't happen, but does
        }

        if( ignore_movement_modifiers ) {
            traction_wheel_area += vp.contact_area();
            continue; // Ignore the movement modifier if caller specifies a bool
        }

        for( const veh_ter_mod &mod : vpi.wheel_info->terrain_modifiers ) {
            const bool ter_has_flag = tr.has_flag( mod.terrain_flag );
            if( ter_has_flag && mod.move_override ) {
                move_mod = mod.move_override;
                break;
            } else if( !ter_has_flag && mod.move_penalty ) {
                move_mod += mod.move_penalty;
                break;
            }
        }

        move_mod = std::max( move_mod, move_mod + vp.move_penalty() );

        if( move_mod == 0 ) {
            debugmsg( "move_mod resulted in a 0, ignoring wheel" );
            continue;
        }

        // Reduce traction contribution on thick ice
        constexpr float THICK_ICE_TRACTION_FACTOR = 0.3f;
        if( tr.has_flag( ter_furn_flag::TFLAG_THICK_ICE ) ) {
            traction_wheel_area += 2.0 * vp.contact_area() / move_mod * THICK_ICE_TRACTION_FACTOR;
        } else {
            traction_wheel_area += 2.0 * vp.contact_area() / move_mod;
        }
    }

    return traction_wheel_area;
}

float ccb::domains::maps::vehicle_wheel_traction( map &map_self,  const vehicle &veh, const tripoint_bub_ms &at_origin,
                                   bool ignore_movement_modifiers )
{
    if( veh.is_in_water( /* deep_water = */ true ) ) {
        return veh.can_float( map_self ) ? 1.0f : -1.0f;
    }
    if( veh.is_watercraft() && veh.can_float( map_self ) ) {
        return 1.0f;
    }

    if( veh.wheelcache.empty() ) {
        return 0.0f;
    }

    float traction_wheel_area = 0.0f;
    for( const int wheel_idx : veh.wheelcache ) {
        const vehicle_part &vp = veh.part( wheel_idx );
        const vpart_info &vpi = vp.info();
        const tripoint_bub_ms pp = at_origin + vp.precalc[0];
        const ter_t &tr = map_self.ter( pp ).obj();
        if( tr.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ||
            tr.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ) {
            continue;
        }

        int move_mod = ccb::domains::maps::move_cost_ter_furn( map_self,  pp );
        if( move_mod == 0 ) {
            return 0.0f;
        }

        if( ignore_movement_modifiers ) {
            traction_wheel_area += vp.contact_area();
            continue;
        }

        for( const veh_ter_mod &mod : vpi.wheel_info->terrain_modifiers ) {
            const bool ter_has_flag = tr.has_flag( mod.terrain_flag );
            if( ter_has_flag && mod.move_override ) {
                move_mod = mod.move_override;
                break;
            } else if( !ter_has_flag && mod.move_penalty ) {
                move_mod += mod.move_penalty;
                break;
            }
        }

        move_mod = std::max( move_mod, move_mod + vp.move_penalty() );

        if( move_mod == 0 ) {
            debugmsg( "move_mod resulted in a 0, ignoring wheel" );
            continue;
        }

        constexpr float THICK_ICE_TRACTION_FACTOR = 0.3f;
        if( tr.has_flag( ter_furn_flag::TFLAG_THICK_ICE ) ) {
            traction_wheel_area += 2.0 * vp.contact_area() / move_mod * THICK_ICE_TRACTION_FACTOR;
        } else {
            traction_wheel_area += 2.0 * vp.contact_area() / move_mod;
        }
    }

    return traction_wheel_area;
}

units::angle ccb::domains::maps::shake_vehicle( map &map_self,  vehicle &veh, const int velocity_before,
                                 const units::angle &direction )
{
    map &here = ( map_self.world() != nullptr && map_self.world()->active_map_context() != nullptr )
                ? map_self.world()->current_map() : map_self;
    const int d_vel = std::abs( veh.velocity - velocity_before ) / 100;

    std::vector<rider_data> riders = veh.get_riders();

    units::angle coll_turn = 0_degrees;
    for( const rider_data &r : riders ) {
        const int ps = r.prt;
        Creature *rider = r.psg;
        if( rider == nullptr ) {
            debugmsg( "throw passenger: empty passenger at part %d", ps );
            continue;
        }

        const tripoint_bub_ms rider_pos = rider->pos_bub( here );
        const tripoint_bub_ms part_pos = veh.bub_part_pos( here, ps );
        if( rider->pos_bub() != part_pos ) {
            debugmsg( "throw passenger: passenger at %d,%d,%d, part at %d,%d,%d",
                      rider_pos.x(), rider_pos.y(), rider_pos.z(),
                      part_pos.x(), part_pos.y(), part_pos.z() );
            veh.part( ps ).remove_flag( vp_flag::passenger_flag );
            continue;
        }

        Character *psg = dynamic_cast<Character *>( rider );

        bool throw_from_seat = false;
        int dmg = d_vel * rng_float( here.world(),  1.0f, 2.0f );
        int move_resist = 1;
        if( psg ) {
            ///\EFFECT_STR reduces chance of being thrown from your seat when not wearing a seatbelt
            move_resist = psg->get_str() * 150 + 500;
            if( veh.part( ps ).info().has_flag( "SEAT_REQUIRES_BALANCE" ) ) {
                // Much harder to resist being thrown on a skateboard-like vehicle.
                // Penalty mitigated by Deft and Skater.
                int resist_penalty = 500;
                if( psg->has_trait( trait_PROF_SKATER ) ) {
                    resist_penalty -= 150;
                }
                if( psg->has_trait( trait_DEFT ) ) {
                    resist_penalty -= 150;
                }
                move_resist -= resist_penalty;
            }
        } else {
            const int pet_resist = static_cast<int>( to_kilogram( rider->get_weight() ) * 200 );
            move_resist = std::max( 100, pet_resist );
        }
        const int belt_idx = veh.part_with_feature( ps, VPFLAG_SEATBELT, true );
        if( belt_idx == -1 ) {
            ///\EFFECT_STR reduces chance of being thrown from your seat when not wearing a seatbelt
            throw_from_seat = d_vel * ccb::sim::random::range( here.world(),  80, 120 ) > move_resist;
        } else {
            // Reduce potential damage based on quality of seatbelt
            dmg -= veh.part( belt_idx ).info().bonus;
        }

        // Damage passengers if d_vel is too high
        if( !throw_from_seat && ( 10 * d_vel ) > 6 * ccb::sim::random::range( here.world(),  25, 50 ) ) {
            if( psg ) {
                psg->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash, dmg ) );
                psg->add_msg_player_or_npc( m_bad,
                                            _( "You take %d damage by the power of the impact!" ),
                                            _( "<npcname> takes %d damage by the power of the "
                                               "impact!" ), dmg );
            } else {
                rider->apply_damage( nullptr, bodypart_id( "torso" ), dmg );
            }
        }

        if( psg && veh.player_in_control( here, *psg ) ) {
            const int lose_ctrl_roll = ccb::sim::random::range( here.world(),  0, d_vel );
            ///\EFFECT_DEX reduces chance of losing control of vehicle when shaken

            ///\EFFECT_DRIVING reduces chance of losing control of vehicle when shaken
            if( lose_ctrl_roll > psg->get_dex() * 2 + psg->get_skill_level( skill_driving ) * 3 ) {
                psg->add_msg_player_or_npc( m_warning,
                                            _( "You lose control of the %s." ),
                                            _( "<npcname> loses control of the %s." ), veh.name );
                int turn_amount = ccb::sim::random::range( here.world(),  1,
                                  3 ) * std::sqrt( std::abs( veh.velocity ) ) / 30;
                if( turn_amount < 1 ) {
                    turn_amount = 1;
                }
                units::angle turn_angle = std::min( turn_amount * ::vehicles::steer_increment, 120_degrees );
                coll_turn = ccb::sim::random::chance( here.world(),  2 ) ? turn_angle : -turn_angle;
            }
        }

        if( throw_from_seat ) {
            ccb::sim::WorldRuntime *wr = here.world() != nullptr ? here.world() : map_self.world();
            if( psg ) {
                psg->add_msg_player_or_npc( m_bad,
                                            _( "You are hurled from the %s's seat by "
                                               "the power of the impact!" ),
                                            _( "<npcname> is hurled from the %s's seat by "
                                               "the power of the impact!" ), veh.name );
                ccb::domains::maps::unboard_vehicle( map_self,  vpart_reference( veh, ps ), psg );
            } else {
                add_msg_if_player_sees( wr, part_pos, m_bad,
                                        _( "The %s is hurled from %s's by the power of the impact!" ),
                                        rider->disp_name(), veh.name );
            }
            ///\EFFECT_STR reduces distance thrown from seat in a vehicle impact
            if( wr != nullptr ) {
                ccb::domains::game::fling_creature( *wr, rider,
                        direction + rng_float( wr, -30_degrees, 30_degrees ),
                        std::max( 10, d_vel - move_resist / 100 ) );
            }
        }
    }

    return coll_turn;
}

bool ccb::domains::vehicles::topology::should_enable_fake( const vehicle &/*veh_self*/,  const tripoint_rel_ms &fake_precalc,
                                  const tripoint_rel_ms &parent_precalc,
                                  const tripoint_rel_ms &neighbor_precalc )
{
    // if parent's pos is diagonal to neighbor, but fake isn't, fake can fill a gap opened
    tripoint abs_parent_neighbor_diff = ( parent_precalc - neighbor_precalc ).raw().abs();
    tripoint abs_fake_neighbor_diff = ( fake_precalc - neighbor_precalc ).raw().abs();
    return ( abs_parent_neighbor_diff.x == 1 && abs_parent_neighbor_diff.y == 1 ) &&
           ( ( abs_fake_neighbor_diff.x == 1 && abs_fake_neighbor_diff.y == 0 ) ||
             ( abs_fake_neighbor_diff.x == 0 && abs_fake_neighbor_diff.y == 1 ) );
}

void ccb::domains::vehicles::topology::update_active_fakes( vehicle &veh_self )
{
    for( const int fake_index : veh_self.fake_parts ) {
        vehicle_part &part_fake = veh_self.parts.at( fake_index );
        if( part_fake.removed ) {
            continue;
        }
        const vehicle_part &part_real = veh_self.parts.at( part_fake.fake_part_to );
        const tripoint_rel_ms &fake_precalc = part_fake.precalc[0];
        const tripoint_rel_ms &real_precalc = part_real.precalc[0];
        const vpart_edge_info &real_edge = veh_self.edges[part_real.mount_pos3()];
        const bool is_protrusion = part_real.info().has_flag( "PROTRUSION" );

        if( real_edge.forward != -1 ) {
            const tripoint_rel_ms &forward = veh_self.parts.at( real_edge.forward ).precalc[0];
            part_fake.is_active_fake = ccb::domains::vehicles::topology::should_enable_fake( veh_self,  fake_precalc, real_precalc, forward );
        }
        if( real_edge.back != -1 && ( !part_fake.is_active_fake || real_edge.forward == -1 ) ) {
            const tripoint_rel_ms &back = veh_self.parts.at( real_edge.back ).precalc[0];
            part_fake.is_active_fake = ccb::domains::vehicles::topology::should_enable_fake( veh_self,  fake_precalc, real_precalc, back );
        }
        if( is_protrusion && part_fake.fake_protrusion_on >= 0 ) {
            part_fake.is_active_fake = veh_self.parts.at( part_fake.fake_protrusion_on ).is_active_fake;
        }
    }
}
