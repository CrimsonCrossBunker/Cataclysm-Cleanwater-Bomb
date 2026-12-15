#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <tuple>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"

static const itype_id fuel_type_battery( "battery" );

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
