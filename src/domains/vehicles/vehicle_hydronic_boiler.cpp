#include "domains/vehicles/vehicle_hydronic_boiler.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>

#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_hvac_climate.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "sim/map/map_world_access.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

namespace
{

const tripoint_abs_ms no_hvac_link_sentinel( tripoint::min );
const itype_id wood_boiler_type( "atlas_wood_hydronic_boiler" );
const itype_id household_water_heater( "household_water_heater" );
const itype_id family_water_heater( "household_water_heater_family" );
const itype_id otherworldly_boiler( "nl_safehouse_boiler" );
const field_type_str_id boiler_fire( "fd_fire" );

constexpr double boiling_point_c = 100.0;
constexpr double loop_target_c = 75.0;
constexpr double water_heat_capacity = 4184.0;
// Assume air-dried firewood at roughly 20% moisture, and 75% useful heat recovery.
constexpr double wood_heat_j_per_gram = 14'700.0 * 0.75;
constexpr double wood_boiler_rated_watts = 24'000.0;
constexpr double wood_firebox_time_constant_s = 180.0;
constexpr double wood_water_heat_fraction = 0.55;
constexpr double wood_idle_exchanger_room_fraction = 0.35;
constexpr double wood_tank_conductance = 3.0;
constexpr double insulated_tank_conductance_at_50_l = 0.9;
constexpr double radiator_rated_watts = 2000.0;
constexpr double radiator_rating_delta_c = 50.0;
constexpr double radiator_exponent = 1.3;
constexpr double radiator_pipe_loss_per_tile = 0.03;

int electric_boiler_watts( const item &boiler )
{
    if( boiler.typeId() == household_water_heater ) {
        return 6000;
    }
    if( boiler.typeId() == otherworldly_boiler ) {
        return 12000;
    }
    return 9000;
}

int hvac_energy_kj( int watts )
{
    return ( watts * 60 + 999 ) / 1000;
}

double cool_boiler_water_jacket( const map &here, const ccb::sim::WorldRuntime *wr,
                                 const item &boiler, const tripoint_bub_ms &position,
                                 double ambient, int elapsed, double liters, double &water_c )
{
    if( liters <= 0 || elapsed <= 0 ) {
        return 0.0;
    }
    if( is_hvac_indoors( here, position ) ) {
        ambient = ccb::internal::vehicle_hvac::resolve_hvac_tile_celsius(
                      here, wr, position, ambient );
    }
    const bool wood = boiler.typeId() == wood_boiler_type;
    const double heat_capacity = liters * water_heat_capacity;
    const double elapsed_s = elapsed * 60.0;
    const double conductance = wood ? wood_tank_conductance :
                               insulated_tank_conductance_at_50_l *
                               std::pow( ccb::internal::vehicle_hvac::boiler_capacity_liters( boiler ) / 50.0,
                                         2.0 / 3.0 );
    const double cooling = ( water_c - ambient ) *
                           -std::expm1( -conductance * elapsed_s / heat_capacity );
    water_c -= cooling;
    return heat_capacity * cooling / elapsed_s;
}

double heat_electric_boiler( map &here, vehicle &target, item &boiler, int now,
                             double needed_watts )
{
    const int rated_watts = electric_boiler_watts( boiler );
    const double requested_watts = std::min<double>( needed_watts, rated_watts );
    const int requested_kj = hvac_energy_kj( static_cast<int>( std::ceil( requested_watts ) ) );
    const int available_kj = static_cast<int>(
                                 std::clamp<int64_t>(
                                     ccb::domains::vehicles::power_grid::battery_left( target, here ),
                                     0, requested_kj ) );
    if( available_kj <= 0 ) {
        return 0.0;
    }
    const int supplied_kj = available_kj -
                            ccb::domains::vehicles::power_grid::discharge_battery(
                                target, here, available_kj );
    const double supplied_watts = supplied_kj * 1000.0 / 60.0;
    if( supplied_kj > 0 ) {
        boiler.set_var( "hvac_power_watts", supplied_watts );
        boiler.set_var( "hvac_power_minute", now );
    }
    return std::min( requested_watts, supplied_watts );
}

std::optional<vpart_reference> wood_boiler_at( const map &here, const tripoint_bub_ms &position )
{
    const optional_vpart_position at = here.veh_at( position );
    if( !at || !at->vehicle().is_appliance() ) {
        return std::nullopt;
    }
    const std::optional<vpart_reference> boiler = at.avail_part_with_feature( "HYDRONIC_BOILER" );
    return boiler && boiler->part().info().base_item == wood_boiler_type ? boiler : std::nullopt;
}

} // namespace

namespace ccb::internal::vehicle_hvac
{

const tripoint_abs_ms &no_hvac_link()
{
    return no_hvac_link_sentinel;
}

const itype_id &wood_boiler_id()
{
    return wood_boiler_type;
}

int boiler_capacity_liters( const item &boiler )
{
    if( boiler.typeId() == household_water_heater ) {
        return 100;
    }
    if( boiler.typeId() == family_water_heater ) {
        return 200;
    }
    return 40;
}

int hvac_part_at( const vehicle &target, const tripoint_abs_ms &p, const std::string &flag )
{
    for( const vpart_reference &part : target.get_avail_parts( flag ) ) {
        if( part.pos_abs() == p ) {
            return part.part_index();
        }
    }
    return -1;
}

int hvac_minute( const ccb::sim::WorldRuntime *wr )
{
    return to_minutes<int>( calendar::now( wr ) - calendar::turn_zero );
}

bool hvac_is_client( const ccb::sim::WorldRuntime *wr )
{
    return wr != nullptr && wr->mp_hooks() != nullptr && wr->mp_hooks()->is_client_mode( *wr );
}

ccb::sim::WorldRuntime *resolve_hvac_world( map &here, vehicle *target )
{
    ccb::sim::WorldRuntime *const map_wr = ccb::sim::map_world( here );
    if( map_wr != nullptr ) {
        return map_wr;
    }
    return target != nullptr ? target->world() : nullptr;
}

const ccb::sim::WorldRuntime *resolve_hvac_world( const map &here, const vehicle *target )
{
    const ccb::sim::WorldRuntime *const map_wr = ccb::sim::map_world( here );
    if( map_wr != nullptr ) {
        return map_wr;
    }
    return target != nullptr ? target->world() : nullptr;
}

double resolve_hvac_outside_celsius( const ccb::sim::WorldRuntime *wr, bool use_precise )
{
    if( wr != nullptr && wr->weather() != nullptr ) {
        const weather_manager &weather = *wr->weather();
        const units::temperature fallback =
            use_precise ? weather.weather_precise->temperature : weather.temperature;
        return units::to_celsius( weather.forced_temperature.value_or( fallback ) );
    }
    return 20.0;
}

double resolve_hvac_tile_celsius( const map &here, const ccb::sim::WorldRuntime *wr,
                                  const tripoint_bub_ms &pos, double fallback_c )
{
    if( wr != nullptr && wr->active_map_context() != nullptr &&
        &here == &wr->current_map() && wr->weather() != nullptr ) {
        return units::to_celsius( wr->weather()->get_temperature( pos ) );
    }
    return fallback_c;
}

double update_boiler( map &here, vehicle &target, item &boiler, const tripoint_bub_ms &position,
                      double ambient )
{
    const ccb::sim::WorldRuntime *const wr = resolve_hvac_world( here, &target );
    const int now = hvac_minute( wr );
    const int last = static_cast<int>( boiler.get_var( "hvac_minute", now - 1.0 ) );
    const double liters = boiler.get_var( "hvac_water_l", 0.0 );
    double water_c = boiler.get_var( "hvac_water_c", ambient );
    if( last == now || hvac_is_client( wr ) ) {
        return water_c;
    }
    const int elapsed = std::max( 0, now - last );
    const bool wood = boiler.typeId() == wood_boiler_type;
    const double jacket_watts = cool_boiler_water_jacket(
                                    here, wr, boiler, position, ambient, elapsed, liters, water_c );
    double combustion_watts = 0.0;
    if( wood ) {
        if( here.get_field_intensity( position, boiler_fire.id() ) > 0 ) {
            const double firebox_j = boiler.get_var( "hvac_fire_energy_j", 0.0 );
            combustion_watts = std::min( wood_boiler_rated_watts,
                                         firebox_j / wood_firebox_time_constant_s );
            boiler.set_var( "hvac_fire_energy_j", firebox_j - combustion_watts * 60.0 );
        } else {
            boiler.erase_var( "hvac_fire_energy_j" );
        }
    }
    const double wood_water_watts = combustion_watts * wood_water_heat_fraction;
    double unused_water_watts = wood_water_watts;
    const double mode = boiler.get_var( "hvac_mode", 0.0 );
    const bool boil = wood || mode == 2;
    const bool heating = wood ? combustion_watts > 0 : mode != 0;
    const double target_c = boil ? boiling_point_c : loop_target_c;
    if( elapsed > 0 && liters > 0 && heating && water_c < target_c - 0.01 ) {
        const double needed_watts = ( target_c - water_c ) * liters * water_heat_capacity / 60.0;
        double water_watts = 0.0;
        if( wood ) {
            water_watts = std::min( needed_watts, wood_water_watts );
            unused_water_watts -= water_watts;
        } else {
            water_watts = heat_electric_boiler( here, target, boiler, now, needed_watts );
        }
        water_c = std::min( target_c, water_c + water_watts * 60.0 / ( liters * water_heat_capacity ) );
    }
    if( boil && liters > 0 && water_c >= boiling_point_c - 0.01 ) {
        boiler.set_var( "hvac_clean", 1 );
        if( !wood ) {
            boiler.set_var( "hvac_mode", 0 );
        }
    }
    if( wood ) {
        const double room_watts = combustion_watts - wood_water_watts +
                                  unused_water_watts * wood_idle_exchanger_room_fraction;
        boiler.set_var( "hvac_combustion_room_watts", room_watts );
    }
    boiler.set_var( "hvac_boiler_jacket_watts", jacket_watts );
    boiler.set_var( "hvac_minute", now );
    boiler.set_var( "hvac_water_c", water_c );
    return water_c;
}

double radiator_room_watts( map &here, const vpart_reference &part, double outside_c,
                            double room_c )
{
    vehicle &target = part.vehicle();
    item_location unit = target.part_base( part.part_index() );
    if( !unit ) {
        return 0.0;
    }
    const tripoint_abs_ms abs = part.pos_abs();
    const tripoint_abs_ms link = unit->get_var( "hvac_link", no_hvac_link_sentinel );
    if( link == no_hvac_link_sentinel || abs == link || abs.z() != link.z() ) {
        return 0.0;
    }
    const int distance = square_dist( abs.xy(), link.xy() );
    if( distance > hvac_link_range ) {
        return 0.0;
    }
    const tripoint_bub_ms connected = here.get_bub( link );
    if( !here.inbounds( connected ) ) {
        return 0.0;
    }
    const optional_vpart_position vp = here.veh_at( connected );
    const int other_index = vp ? hvac_part_at( vp->vehicle(), link, "HYDRONIC_BOILER" ) : -1;
    if( other_index < 0 ) {
        return 0.0;
    }
    vehicle &supply = vp->vehicle();
    item_location other = supply.part_base( other_index );
    if( !other ) {
        return 0.0;
    }
    const ccb::sim::WorldRuntime *const wr = resolve_hvac_world( here, &target );
    const int now = hvac_minute( wr );
    if( unit->get_var( "hvac_minute", -1.0 ) == now || hvac_is_client( wr ) ) {
        return unit->get_var( "hvac_output", 0.0 );
    }
    double output = 0.0;
    const double liters = other->get_var( "hvac_water_l", 0.0 );
    if( liters > 0 && ( other->typeId() == wood_boiler_type ||
                        other->get_var( "hvac_mode", 0.0 ) == 1 ) ) {
        const double water_c = update_boiler( here, supply, *other, connected, outside_c );
        const double difference = std::max( 0.0, water_c - room_c );
        const double relative_delta = difference / radiator_rating_delta_c;
        const double rad_watts = radiator_rated_watts * std::pow( relative_delta, radiator_exponent );
        const double water_watts = liters * water_heat_capacity * difference / 60.0;
        const double extracted = std::min( rad_watts, water_watts );
        other->set_var( "hvac_water_c", water_c - extracted * 60.0 / ( liters * water_heat_capacity ) );
        output = extracted * std::exp( -radiator_pipe_loss_per_tile * distance );
    }
    unit->set_var( "hvac_minute", now );
    unit->set_var( "hvac_output", output );
    return output;
}

} // namespace ccb::internal::vehicle_hvac

void store_boiler_water( item &boiler, double liters, double temperature_c, bool clean )
{
    boiler.set_var( "hvac_water_l", liters );
    boiler.set_var( "hvac_water_c", temperature_c );
    boiler.set_var( "hvac_clean", clean ? 1 : 0 );
}

bool has_wood_boiler( const map &here, const tripoint_bub_ms &position )
{
    return wood_boiler_at( here, position ).has_value();
}

void record_wood_boiler_burn( map &here, const tripoint_bub_ms &position, double fuel_grams )
{
    if( ccb::internal::vehicle_hvac::hvac_is_client(
            ccb::internal::vehicle_hvac::resolve_hvac_world( here ) ) ) {
        return;
    }
    const std::optional<vpart_reference> part = wood_boiler_at( here, position );
    if( !part ) {
        return;
    }
    if( item_location boiler = part->vehicle().part_base( part->part_index() ) ) {
        const double added_j = fuel_grams * wood_heat_j_per_gram;
        const double firebox_j = boiler->get_var( "hvac_fire_energy_j", 0.0 ) + added_j;
        const double max_j = wood_boiler_rated_watts * wood_firebox_time_constant_s;
        boiler->set_var( "hvac_fire_energy_j", std::min( firebox_j, max_j ) );
    }
}

units::power room_appliance_power_draw( const vehicle &target )
{
    const int now = ccb::internal::vehicle_hvac::hvac_minute( target.world() );
    units::power draw = 0_W;
    for( const vpart_reference &part : target.get_avail_parts( "HYDRONIC_BOILER" ) ) {
        const item &base = part.part().get_base();
        if( base.get_var( "hvac_power_minute", -1.0 ) == now ) {
            draw += units::from_watt( static_cast<int>( base.get_var( "hvac_power_watts", 0.0 ) ) );
        }
    }
    return draw;
}
