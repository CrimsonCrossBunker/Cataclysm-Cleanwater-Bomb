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
#include "domains/character/character.h"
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
#include "sim/world/world_runtime.h"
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
#include "domains/items/item_pockets_ops.h"

using namespace ccb::internal::vehicle_split;

static const ammotype ammo_battery( "battery" );

// alternators, solar panels, reactors, and accessories all have epower.
// alternators, solar panels, and reactors provide, whilst accessories consume.
// for motor consumption see @ref vpart_info::energy_consumption instead
units::power ccb::domains::vehicles::power_grid::part_epower( const vehicle &/*veh_self*/,  const vehicle_part &vp )
{
    units::power e = vp.info().epower;
    if( e < 0_W ) {
        return e; // Consumers always draw full power, even if broken
    }
    return e * vp.health_percent();
}

int ccb::domains::vehicles::power_grid::power_to_energy_bat( const vehicle &veh_self,
        const units::power power, const time_duration &d )
{
    units::energy produced = power * d;
    int produced_kj = roll_remainder( veh_self.world(), units::to_millijoule( produced ) / 1000000.0 );
    return produced_kj;
}

units::power ccb::domains::vehicles::power_grid::total_accessory_epower( const vehicle &veh_self )
{
    units::power epower = 0_W;
    for( int part : veh_self.accessories ) {
        const vehicle_part &vp = veh_self.parts[part];
        if( vp.enabled ) {
            epower += vp.info().epower;
        }
    }
    return epower;
}

std::pair < int, int > ccb::domains::vehicles::power_grid::battery_power_level( const vehicle &veh_self  )
{
    int total_epower_capacity = 0;
    int remaining_epower = 0;

    for( const int bi : veh_self.batteries ) {
        const vehicle_part &b = veh_self.parts[bi];
        if( b.is_available() ) {
            remaining_epower += b.ammo_remaining( );
            total_epower_capacity += b.ammo_capacity( ammo_battery );
        }
    }

    return std::make_pair( remaining_epower, total_epower_capacity );
}

std::pair < int, int > vehicle::connected_battery_power_level( const map &here ) const
{
    int total_epower_remaining = 0;
    int total_epower_capacity = 0;

    for( const std::pair < const vehicle *const, float > &pair : ccb::domains::vehicles::power_grid::search_connected_vehicles( *this,  here ) ) {
        int epower_remaining;
        int epower_capacity;
        std::tie( epower_remaining, epower_capacity ) = ccb::domains::vehicles::power_grid::battery_power_level( *(pair.first)  );
        total_epower_remaining += epower_remaining;
        total_epower_capacity += epower_capacity;
    }

    return std::make_pair( total_epower_remaining, total_epower_capacity );
}

units::power ccb::domains::vehicles::power_grid::total_alternator_epower( const vehicle &veh_self,  map &here )
{
    if( !veh_self.engine_on ) {
        return 0_W;
    }
    units::power epower = 0_W;
    for( const int p : veh_self.alternators ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( ccb::domains::vehicles::fuel::is_alternator_on( veh_self,  here, vp ) ) {
            epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
        }
    }
    return epower;
}

units::power ccb::domains::vehicles::power_grid::total_engine_epower( const vehicle &veh_self )
{
    if( !veh_self.engine_on ) {
        return 0_W;
    }
    // Engines: can both produce (plasma) or consume (gas, diesel) epower.
    // Gas engines require epower to run for ignition system, ECU, etc.
    // Electric motor consumption not included, see @ref vpart_info::energy_consumption
    units::power epower = 0_W;
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) ) {
            epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
        }
    }
    return epower;
}

units::power ccb::domains::vehicles::power_grid::total_solar_epower( const vehicle &veh_self,  map &here )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    units::power epower = 0_W;
    for( const int p : veh_self.solar_panels ) {
        const vehicle_part &vp = veh_self.parts[p];
        const tripoint_bub_ms pos = veh_self.bub_part_pos( here, vp );
        if( vp.is_unavailable() || !is_sm_tile_outside( wr, here.get_abs( pos ) ) ) {
            continue;
        }

        epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
    }
    if( wr == nullptr || wr->weather() == nullptr ) {
        return 0_W;
    }
    // Weather doesn't change much across the area of the vehicle, so just
    // sample it once.
    weather_type_id wtype = current_weather( *wr->weather(), veh_self.pos_abs() );
    const float intensity = incident_sun_irradiance( wr, wtype,
                            calendar::now( veh_self.world() ) ) / max_sun_irradiance();
    return epower * intensity;
}

units::power ccb::domains::vehicles::power_grid::total_wind_epower( const vehicle &veh_self,
        map &here )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    overmapbuffer *const omb = ( veh_self.world() != nullptr && veh_self.world()->overmaps() != nullptr ) ?
                               veh_self.world()->overmaps() :
                               ( here.world() != nullptr ? here.world()->overmaps() : nullptr );
    weather_manager *const weather = wr != nullptr ? wr->weather() : nullptr;
    if( omb == nullptr || weather == nullptr ) {
        return 0_W;
    }
    const oter_id &cur_om_ter = omb->ter( veh_self.pos_abs_omt() );
    const w_point weatherPoint = *weather->weather_precise;
    units::power epower = 0_W;
    for( const int p : veh_self.wind_turbines ) {
        const vehicle_part &vp = veh_self.parts[p];
        const tripoint_bub_ms pos = veh_self.bub_part_pos( here, vp );
        if( vp.is_unavailable() || !is_sm_tile_outside( wr, here.get_abs( pos ) ) ) {
            continue;
        }

        int windpower = get_local_windpower( &here, weather->windspeed, cur_om_ter, here.get_abs( pos ),
                                             weather->winddirection, false );
        if( windpower <= ( weather->windspeed / 10.0 ) ) {
            continue;
        }
        epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp ) * windpower;
    }
    return epower;
}

units::power ccb::domains::vehicles::power_grid::total_water_wheel_epower( const vehicle &veh_self,  map &here )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    units::power epower = 0_W;
    for( const int p : veh_self.water_wheels ) {
        const vehicle_part &vp = veh_self.parts[p];
        const tripoint_bub_ms pos = veh_self.bub_part_pos( here, vp );
        if( vp.is_unavailable() || !is_sm_tile_over_water( wr, here.get_abs( pos ) ) ) {
            continue;
        }

        epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
    }
    // TODO: river current intensity changes power - flat for now.
    return epower;
}

units::power ccb::domains::vehicles::power_grid::rated_solar_epower( const vehicle &veh_self )
{
    units::power epower = 0_W;
    for( const int p : veh_self.solar_panels ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( !vp.is_unavailable() ) {
            epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
        }
    }
    return epower;
}

units::power ccb::domains::vehicles::power_grid::rated_wind_epower( const vehicle &veh_self )
{
    units::power epower = 0_W;
    for( const int p : veh_self.wind_turbines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( !vp.is_unavailable() ) {
            epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
        }
    }
    return epower;
}

units::power ccb::domains::vehicles::power_grid::rated_water_epower( const vehicle &veh_self )
{
    units::power epower = 0_W;
    for( const int p : veh_self.water_wheels ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( !vp.is_unavailable() ) {
            epower += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
        }
    }
    return epower;
}

units::power vehicle::net_battery_charge_rate( map &here, bool include_reactors ) const
{
    return ccb::domains::vehicles::power_grid::total_engine_epower( *this ) + ccb::domains::vehicles::power_grid::total_alternator_epower( *this,  here ) + ccb::domains::vehicles::power_grid::total_accessory_epower( *this ) +
           ccb::domains::vehicles::power_grid::total_solar_epower( *this,  here ) + ccb::domains::vehicles::power_grid::total_wind_epower( *this,  here ) + ccb::domains::vehicles::power_grid::total_water_wheel_epower( *this,  here ) +
           linked_item_epower_this_turn + recharge_epower_this_turn + ( include_reactors ?
                   ccb::domains::vehicles::power_grid::active_reactor_epower( *this,  here ) : 0_W );
}

// Preserve the reactor's internal fuel supply, then fall back to compatible
// liquid tanks on this vehicle. Electrical connections do not carry fuel.
static int reactor_fuel_source( const vehicle &veh, const int reactor )
{
    const vehicle_part &generator = veh.part( reactor );
    if( generator.ammo_remaining() > 0 || !generator.info().has_flag( "USE_TANKS" ) ) {
        return reactor;
    }
    for( const int tank : veh.fuel_containers ) {
        const vehicle_part &source = veh.part( tank );
        if( source.is_available() && !source.is_reactor() && source.contains_liquid() &&
            source.ammo_remaining() > 0 ) {
            // Reuse the generator's own fuel restrictions, including diesel
            // substitutes. Test a single charge, not the tank's entire contents.
            const item fuel( source.ammo_current(), calendar::now( veh.world() ), 1 );
            if( ccb::domains::items::can_contain( generator.get_base(),  fuel ).success() ) {
                return tank;
            }
        }
    }
    return reactor;
}

units::power ccb::domains::vehicles::power_grid::active_reactor_epower( const vehicle &veh_self,  map &here )
{
    units::power reactors_flow = 0_W;
    for( const int p : veh_self.reactors ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( vp.enabled && vp.is_available() &&
            ( vp.info().has_flag( flag_PERPETUAL.str() ) ||
              veh_self.parts[reactor_fuel_source( veh_self, p )].ammo_remaining() > 0 ) ) {
            reactors_flow += ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp );
        }
    }

    if( reactors_flow <= 0_W ) {
        return 0_W; // reactors don't output any power
    }

    // Reactors are providing power, but not all of it will really be used.
    // Only count as much power as will be drawn from the reactor to fill the batteries.
    const auto [bat_remaining, bat_capacity] = veh_self.connected_battery_power_level( here );
    // max power flow into batteries for next turn
    const units::power max_battery_flow = units::from_kilowatt( static_cast < std::int64_t >
        ( bat_capacity - bat_remaining ) );
    // power flow by all parts except reactors
    const units::power non_reactor_flow = veh_self.net_battery_charge_rate( here, false );

    if( non_reactor_flow >= max_battery_flow ) {
        return 0_W; // other parts will fully charge battery without a reactor involved
    }
    // return how much power the reactor will contribute after other parts
    return std::min( reactors_flow, max_battery_flow - non_reactor_flow );
}

units::power ccb::domains::vehicles::power_grid::max_reactor_epower( const vehicle &veh_self )
{
    units::power epower = 0_W;
    for( const int p : veh_self.reactors ) {
        const vehicle_part &vp = veh_self.parts[p];
        epower += vp.enabled ? ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp ) : 0_W;
    }
    return epower;
}

void ccb::domains::vehicles::power_grid::update_alternator_load( vehicle &veh_self,  map &here )
{
    if( !veh_self.engine_on ) {
        veh_self.alternator_load = 0;
        return;
    }
    units::power engine_vpower = 0_W;
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) && vp.info().has_flag( "E_ALTERNATOR" ) ) {
            engine_vpower += ccb::domains::vehicles::fuel::part_vpower_w( veh_self,  here,  vp );
        }
    }

    if( engine_vpower == 0_W ) {
        veh_self.alternator_load = 0;
        return;
    }

    units::power alternators_power = 0_W;
    for( const int p : veh_self.alternators ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( ccb::domains::vehicles::fuel::is_alternator_on( veh_self,  here, vp ) ) {
            alternators_power += ccb::domains::vehicles::fuel::part_vpower_w( veh_self,  here,  vp );
        }
    }
    alternators_power += veh_self.extra_drag;

    veh_self.alternator_load = std::abs( 1000 * alternators_power / engine_vpower );
}

void ccb::domains::vehicles::power_grid::power_parts( vehicle &veh_self,  map &here )
{
    ccb::domains::vehicles::power_grid::update_alternator_load( veh_self,  here );
    // Things that drain energy: engines and accessories.
    units::power engine_epower = ccb::domains::vehicles::power_grid::total_engine_epower( veh_self );
    units::power epower = engine_epower + ccb::domains::vehicles::power_grid::total_accessory_epower( veh_self ) + ccb::domains::vehicles::power_grid::total_alternator_epower( veh_self,  here );

    int delta_energy_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  epower, 1_turns );
    const Character *const player_character = veh_self.world() != nullptr ?
            veh_self.world()->primary_character() :
            ( here.world() != nullptr ? here.world()->primary_character() : nullptr );
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();

    if( !veh_self.reactors.empty() ) {
        // Reactors trigger only on demand -- that is, if they can fill up a battery in the vehicle or any connected vehicles.
        // Check the entire graph of connected vehicles to determine power output.
        int battery_left;
        int battery_capacity;
        std::tie( battery_left, battery_capacity ) = veh_self.connected_battery_power_level( here );
        int storage_deficit_bat = std::max( 0, battery_capacity - battery_left - delta_energy_bat );
        if( storage_deficit_bat > 0 ) {
            // Still not enough surplus epower to fully charge battery
            // Produce additional epower from any reactors
            bool reactor_working = false;
            bool reactor_online = false;
            for( const int p : veh_self.reactors ) {
                vehicle_part &vp = veh_self.parts[p];
                // Check whether the reactor is on. If not, move on.
                if( !vp.enabled ) {
                    continue;
                }
                // Keep track whether or not the vehicle has any reactors activated
                reactor_online = true;
                // the amount of energy the reactor generates each turn
                const int gen_energy_bat = ccb::domains::vehicles::power_grid::power_to_energy_bat( veh_self,  ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp ), 1_turns );
                vehicle_part &fuel_source = veh_self.parts[reactor_fuel_source( veh_self, p )];
                if( vp.is_unavailable() ) {
                    continue;
                } else if( vp.info().has_flag( flag_PERPETUAL.str() ) ) {
                    reactor_working = true;
                    delta_energy_bat += std::min( storage_deficit_bat, gen_energy_bat );
                } else if( fuel_source.ammo_remaining() > 0 ) {
                    // Efficiency: one unit of fuel is this many units of battery
                    // Note: One battery is 1 kJ
                    const int efficiency = units::to_watt( vp.info().power );
                    const int64_t avail_fuel = static_cast < int64_t >( fuel_source.ammo_remaining() ) * efficiency;
                    const int elem_energy_bat = std::min < int64_t > ( gen_energy_bat, avail_fuel );
                    // Cap output at what we can achieve and utilize
                    const int reactors_output_bat = std::min( elem_energy_bat, storage_deficit_bat );
                    // Fuel consumed in actual units of the resource
                    int fuel_consumed = reactors_output_bat / efficiency;
                    // Remainder has a chance of resulting in more fuel consumption
                    fuel_consumed += ccb::sim::random::ratio( wr,
                                     reactors_output_bat % efficiency, efficiency ) ? 1 : 0;
                    fuel_source.ammo_consume( fuel_consumed, &here, veh_self.bub_part_pos( here, fuel_source ) );
                    ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
                    reactor_working = true;
                    delta_energy_bat += reactors_output_bat;
                }
            }

            if( !reactor_working && reactor_online ) {
                // All reactors out of fuel or destroyed
                for( int elem : veh_self.reactors ) {
                    veh_self.parts[ elem ].enabled = false;
                }
                if( veh_self.player_is_driving_this_veh( &here ) ||
                    ( player_character != nullptr && player_character->sees( here, veh_self.pos_bub( here ) ) ) ) {
                    ccb::sim::messages::push( wr, _( "The %s's reactor dies!" ), veh_self.name );
                }
            }
        }
    }

    int battery_deficit = 0;
    if( delta_energy_bat > 0 ) {
        // store epower surplus in battery
        ccb::domains::vehicles::power_grid::charge_battery( veh_self,  here, delta_energy_bat );
    } else if( epower < 0_W ) {
        // draw epower deficit from battery
        battery_deficit = ccb::domains::vehicles::power_grid::discharge_battery( veh_self,  here, std::abs( delta_energy_bat ) );
    }

    if( battery_deficit != 0 ) {
        // Scoops need a special case since they consume power during actual use
        for( const vpart_reference &vp : veh_self.get_enabled_parts( "SCOOP" ) ) {
            vp.part().enabled = false;
            vp.part().power_disabled = true;
        }
        // Rechargers need special case since they consume power on demand
        for( const vpart_reference &vp : veh_self.get_enabled_parts( "RECHARGE" ) ) {
            vp.part().enabled = false;
            vp.part().power_disabled = true;
        }

        for( const vpart_reference &vp : veh_self.get_enabled_parts( VPFLAG_ENABLED_DRAINS_EPOWER ) ) {
            vehicle_part &pt = vp.part();
            if( pt.info().epower < 0_W ) {
                pt.enabled = false;
                pt.power_disabled = true;
            }
        }

        veh_self.is_alarm_on = false;
        veh_self.camera_on = false;
        if( veh_self.player_is_driving_this_veh( &here ) ||
            ( player_character != nullptr && player_character->sees( here, veh_self.pos_bub( here ) ) ) ) {
            ccb::sim::messages::push( wr, _( "The %s's battery dies!" ), veh_self.name );
        }
        if( engine_epower < 0_W ) {
            // Not enough epower to run gas engine ignition system
            veh_self.engine_on = false;
            if( veh_self.player_is_driving_this_veh( &here ) ||
                ( player_character != nullptr && player_character->sees( here, veh_self.pos_bub( here ) ) ) ) {
                ccb::sim::messages::push( wr, _( "The %s's engine dies!" ), veh_self.name );
            }
        }
        ccb::domains::vehicles::fuel::noise_and_smoke( veh_self,  here, 0, 1_turns ); // refreshes this->vehicle_noise
    }
}

// helper method to calculate power loss weighted by capacity
static double weighted_power_loss( const std::map < vpart_reference, float > &batteries )
{
    double res = 0.0; // sum of power losses
    int64_t total_capacity = 0; // sum of capacity of all batteries
    for( const std::pair < const vpart_reference, float > &pair : batteries ) {
        vehicle_part &vp = pair.first.part();
        const int capacity = vp.ammo_capacity( ammo_battery );
        total_capacity += capacity;
        res += pair.second * capacity;
    }
    return res / total_capacity;
}

// helper method to take a map of batteries, amount of charge, total capacity of batteries
// and distribute given charge_kj over the batteries as evenly as possible
static void distribute_charge_evenly( const std::map < vpart_reference, float > &batteries,
                                      int64_t charge_kj, int64_t total_capacity_kj )
{
    int64_t distributed = 0;
    for( const std::pair < const vpart_reference, float > &pair : batteries ) {
        vehicle_part &vp = pair.first.part();
        const int bat_capacity = vp.ammo_capacity( ammo_battery );
        const float fraction = static_cast < float >( bat_capacity ) / total_capacity_kj;
        const int portion = charge_kj * fraction;
        vp.ammo_set( fuel_type_battery, portion );
        distributed += portion;
    }
    if( distributed < charge_kj ) { // dump indivisible remainder sequentially
        for( const std::pair < const vpart_reference, float > &pair : batteries ) {
            vehicle_part &vp = pair.first.part();
            const int64_t bat_charge = vp.ammo_remaining( );
            const int64_t bat_capacity = vp.ammo_capacity( ammo_battery );
            const int chargeable = std::min( charge_kj - distributed, bat_capacity - bat_charge );
            vp.ammo_set( fuel_type_battery, bat_charge + chargeable );
            distributed += chargeable;
            if( distributed >= charge_kj ) {
                break;
            }
        }
    }
    if( distributed < charge_kj ) { // safeguard, this shouldn't happen
        debugmsg( "no capacity to distribute distribute %d kJ", charge_kj - distributed );
    }
}

int64_t ccb::domains::vehicles::power_grid::battery_left( const vehicle &veh_self,  map &here, bool apply_loss )
{
    int64_t ret = 0;
    for( const std::pair < const vehicle *const, float > &pair : ccb::domains::vehicles::power_grid::search_connected_vehicles( veh_self,  here ) ) {
        const vehicle &veh = *pair.first;
        const float efficiency = 1.0f - ( apply_loss ? pair.second : 0.0f );
        for( const int part_idx : veh.batteries ) {
            const vehicle_part &vp = veh.parts[part_idx];
            ret += vp.ammo_remaining() * efficiency;
        }
    }
    return ret;
}

int ccb::domains::vehicles::power_grid::charge_battery( vehicle &veh_self,  map &here, int amount, bool apply_loss )
{
    if( amount < 0 ) {
        debugmsg( "called vehicle::charge_battery(%d), potential bug", amount );
        return amount;
    }
    if( amount == 0 ) {
        return 0;
    }
    const std::map < vpart_reference, float > batteries = ccb::domains::vehicles::power_grid::search_connected_batteries( veh_self,  here );
    if( batteries.empty() ) {
        return amount;
    }
    const double loss = apply_loss ? weighted_power_loss( batteries ) : 0.0;
    int64_t total_charge = 0; // sum of current charge of all batteries
    int64_t total_capacity = 0; // sum of capacity of all batteries
    for( const std::pair < const vpart_reference, float > &pair : batteries ) {
        vehicle_part &vp = pair.first.part();
        total_charge += vp.ammo_remaining( );
        total_capacity += vp.ammo_capacity( ammo_battery );
    }
    const int64_t chargeable = total_capacity - total_charge;
    int64_t lost_amount = roll_remainder( here.world(),  amount * loss );
    int64_t lossy_amount = amount;
    int64_t charged = amount - lost_amount;
    if( charged > chargeable ) { // no battery capacity to absorb all charge, recalculate loss
        charged = chargeable; // cap at the maximum possible charge
        lost_amount = roll_remainder( here.world(),  charged * loss );
        lossy_amount = charged + lost_amount;
    }
    total_charge += charged;
    const int tried_charging = amount;
    amount -= charged + lost_amount;

    distribute_charge_evenly( batteries, total_charge, total_capacity );

    add_msg_debug( debugmode::DF_VEHICLE,
                   "batteries: %d, loss: %.3f, tried charging: %d kJ, actual charged: %d kJ, usable: %d kJ, lost: %d kJ, excess: %d kJ",
                   batteries.size(), loss, tried_charging, lossy_amount, charged, lost_amount, amount );

    return amount; // non zero if batteries couldn't absorb the entire amount
}

int ccb::domains::vehicles::power_grid::discharge_battery( vehicle &veh_self,  map &here, int amount, bool apply_loss )
{
    if( amount < 0 ) {
        debugmsg( "called vehicle::discharge_battery(%d), potential bug", amount );
        return amount;
    }
    if( amount == 0 ) {
        return 0;
    }
    const std::map < vpart_reference, float > batteries = ccb::domains::vehicles::power_grid::search_connected_batteries( veh_self,  here );
    if( batteries.empty() ) {
        return amount;
    }
    const double loss = apply_loss ? weighted_power_loss( batteries ) : 0.0;
    int64_t total_charge = 0; // sum of current charge of all batteries
    int64_t total_capacity = 0; // sum of capacity of all batteries
    for( const std::pair < const vpart_reference, float > &pair : batteries ) {
        vehicle_part &vp = pair.first.part();
        total_charge += vp.ammo_remaining( );
        total_capacity += vp.ammo_capacity( ammo_battery );
    }

    int64_t discharged = amount;
    int64_t lost_amount = roll_remainder( here.world(),  amount * loss );
    int64_t lossy_amount = amount + lost_amount;
    if( lossy_amount > total_charge ) { // not enough available, recalculate loss
        lossy_amount = total_charge; // cap at the maximum possible discharge
        lost_amount = roll_remainder( here.world(),  lossy_amount * loss );
        discharged = lossy_amount - lost_amount;
    }
    total_charge -= lossy_amount;
    const int tried_discharging = amount;
    amount -= discharged;

    distribute_charge_evenly( batteries, total_charge, total_capacity );

    add_msg_debug( debugmode::DF_VEHICLE,
                   "batteries: %d, loss: %.3f, tried discharging: %d kJ, actual discharged: %d kJ, usable: %d kJ, lost: %d kJ, missing: %d kJ",
                   batteries.size(), loss, tried_discharging, lossy_amount, discharged, lost_amount,
                   amount );

    return amount; // non zero if batteries couldn't provide the entire amount
}
