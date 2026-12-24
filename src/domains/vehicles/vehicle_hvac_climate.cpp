#include "domains/vehicles/vehicle_hvac_climate.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_hydronic_boiler.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "item.h"
#include "sim/world/world_runtime.h"

namespace
{

const field_type_str_id boiler_fire( "fd_fire" );

bool hvac_power( map &here, vehicle &target, int watts )
{
    const int energy_kj = ( watts * 60 + 999 ) / 1000;
    const ccb::sim::WorldRuntime *const wr =
        ccb::internal::vehicle_hvac::resolve_hvac_world( here, &target );
    return energy_kj > 0 && !ccb::internal::vehicle_hvac::hvac_is_client( wr ) &&
           ccb::domains::vehicles::power_grid::battery_left( target, here ) >= energy_kj &&
           ccb::domains::vehicles::power_grid::discharge_battery( target, here, energy_kj ) == 0;
}

bool split_hvac_requested( const vehicle_part &part )
{
    const item &base = part.get_base();
    return part.enabled || part.power_disabled ||
           ( !base.has_var( "hvac_native_switch" ) && base.get_var( "hvac_mode", 0.0 ) != 0 );
}

const vpart_reference *split_hvac_feed( map &here, const vpart_reference &indoor,
                                        const vpart_reference &outdoor )
{
    if( outdoor.vehicle().can_enable( here, outdoor.part() ) ) {
        return &outdoor;
    }
    return indoor.vehicle().can_enable( here, indoor.part() ) ? &indoor : nullptr;
}

int split_hvac_turn( const ccb::sim::WorldRuntime *wr )
{
    return to_turns<int>( calendar::now( wr ) - calendar::turn_zero );
}

bool split_hvac_load_is_current( const item &base, const ccb::sim::WorldRuntime *wr )
{
    const int now = split_hvac_turn( wr );
    const double sampled = base.get_var( "hvac_ac_turn", -1.0 );
    return sampled >= 0 && now >= sampled && now - sampled <= to_turns<int>( 1_minutes );
}

void compute_split_hvac_loads( const item &unit, double room_c, double outside_c,
                               double &out_watts, int &in_watts )
{
    // PKA-A12/PUZ-A12 rating points, with the low/high outdoor limits of the standard unit.
    // Cooling's latent component removes moisture rather than lowering the room temperature.
    const std::vector<std::pair<float, float>> heating_output{
        { -11.0f, 2'400.0f }, { -8.0f, 2'670.0f }, { 8.0f, 4'100.0f }
    };
    const std::vector<std::pair<float, float>> heating_input{
        { -11.0f, 1'140.0f }, { -8.0f, 1'120.0f }, { 8.0f, 1'030.0f }, { 21.0f, 950.0f }
    };
    const std::vector<std::pair<float, float>> cooling_output{
        { 20.0f, 3'800.0f }, { 35.0f, 3'520.0f }, { 46.0f, 3'200.0f }
    };
    const std::vector<std::pair<float, float>> cooling_input{
        { 20.0f, 760.0f }, { 35.0f, 900.0f }, { 46.0f, 1'100.0f }
    };
    const double demand = unit.get_var( "hvac_setpoint", 22.0 ) - room_c;
    const int mode = static_cast<int>( unit.get_var( "hvac_mode", 4.0 ) );
    const double deadband = mode == 3 ? 2.0 : 0.75;
    const bool heat = mode != 1 && demand > deadband && outside_c >= -11 && outside_c <= 21;
    const bool cool = mode != 2 && demand < -deadband && outside_c >= -5 && outside_c <= 46;
    constexpr int standby_watts = 5;
    out_watts = 0.0;
    in_watts = standby_watts;
    if( !heat && !cool ) {
        return;
    }
    const float outdoor_c = static_cast<float>( outside_c );
    const double capacity = heat ? multi_lerp( heating_output, outdoor_c ) :
                            0.88 * multi_lerp( cooling_output, outdoor_c );
    const double full_input = multi_lerp( heat ? heating_input : cooling_input, outdoor_c );
    const double watts = std::min( capacity, std::abs( demand ) * 700.0 );
    out_watts = heat ? watts : -watts;
    in_watts = static_cast<int>( std::ceil( standby_watts +
                                            ( full_input - standby_watts ) * watts / capacity ) );
}

void update_cabin_hvac_unit( map &here, vehicle &target, item &unit,
                             const ccb::sim::WorldRuntime *wr, double ambient_c )
{
    const int now = ccb::internal::vehicle_hvac::hvac_minute( wr );
    const int last = static_cast<int>( unit.get_var( "hvac_minute", now - 1.0 ) );
    double delta = unit.get_var( "hvac_cabin_delta", 0.0 );
    if( last == now ) {
        return;
    }
    target.refresh_insides();
    bool has_enclosed_cabin = false;
    bool has_roofed_cabin = false;
    for( const vpart_reference &bp : target.get_avail_parts( VPFLAG_BOARDABLE ) ) {
        if( bp.part().inside ) {
            has_enclosed_cabin = true;
            has_roofed_cabin = true;
            break;
        }
        if( target.part_with_feature( bp.mount_pos3(), "ROOF", true ) >= 0 ) {
            has_roofed_cabin = true;
        }
    }
    const auto openings = target.get_any_parts( "OPENABLE" );
    const int open = std::count_if( openings.begin(), openings.end(), []( const vpart_reference & p ) {
        return ( p.part().open || p.part().is_broken() ) &&
               ( p.has_feature( "CABIN_WINDOW" ) || p.has_feature( VPFLAG_OBSTACLE ) );
    } );
    // Require structural cabin enclosure (roof and unbroken non-door walls); openable doors/windows vent proportionally.
    const bool structurally_open = !has_enclosed_cabin && ( !has_roofed_cabin || open == 0 );
    const double retention = structurally_open ? 0.0 : 1.0 / ( 1.0 + 0.7 * open );
    const int elapsed = std::max( 0, now - last );
    delta = structurally_open ? 0.0 : delta * std::exp( -elapsed / ( 8.0 * retention ) );
    const int mode = static_cast<int>( unit.get_var( "hvac_mode", 0.0 ) );
    const double demand = unit.get_var( "hvac_setpoint", 22.0 ) - ambient_c - delta;
    const double deadband = mode == 3 ? 2.5 : 0.75;
    const bool heat = mode >= 2 && demand > deadband;
    const bool cool = mode != 0 && mode != 2 && demand < -deadband;
    if( !structurally_open && elapsed > 0 && ( heat || cool ) ) {
        const bool combustion_running = target.engine_on &&
                                        ( ccb::domains::vehicles::fuel::has_engine_type(
                                              target, itype_id( "gasoline" ), true ) ||
                                          ccb::domains::vehicles::fuel::has_engine_type(
                                              target, itype_id( "diesel" ), true ) );
        const int peak_watts = cool ? ( combustion_running ? 550 : 950 ) :
                               ( combustion_running ? 120 : 1200 );
        const double duty = std::clamp( std::abs( demand ) / 5, 0.20, 1.0 );
        if( hvac_power( here, target, static_cast<int>( std::ceil( peak_watts * duty ) ) ) ) {
            delta += std::clamp( demand, -2.5 * duty, 2.0 * duty ) * retention;
        }
    }
    unit.set_var( "hvac_minute", now );
    unit.set_var( "hvac_cabin_delta", delta );
}

} // namespace

namespace ccb::internal::vehicle_hvac
{

std::optional<vpart_reference> split_hvac_outdoor( map &here, const vpart_reference &indoor )
{
    const tripoint_abs_ms source = indoor.pos_abs();
    const tripoint_abs_ms link = indoor.part().get_base().get_var( "hvac_link", no_hvac_link() );
    if( link == no_hvac_link() || link == source || link.z() != source.z() ||
        square_dist( link.xy(), source.xy() ) > hvac_link_range ) {
        return std::nullopt;
    }
    const tripoint_bub_ms position = here.get_bub( link );
    if( !here.inbounds( position ) || !is_hvac_indoors( here, indoor.pos_bub( here ) ) ||
        is_hvac_indoors( here, position ) ) {
        return std::nullopt;
    }
    const optional_vpart_position endpoint = here.veh_at( position );
    const int index = endpoint ? hvac_part_at( endpoint->vehicle(), link, "SPLIT_HVAC_OUTDOOR" ) : -1;
    return index >= 0 ? std::optional<vpart_reference>( std::in_place, endpoint->vehicle(), index ) :
           std::nullopt;
}

std::string split_hvac_power_action( const vehicle_part &part )
{
    return split_hvac_requested( part ) ? _( "Turn off the air conditioner" ) :
           _( "Turn on the air conditioner" );
}

void clear_split_hvac_load( const vpart_reference &indoor,
                            const std::optional<vpart_reference> &outdoor )
{
    if( item_location unit = indoor.vehicle().part_base( indoor.part_index() ) ) {
        unit->erase_var( "hvac_ac_watts" );
        unit->erase_var( "hvac_output" );
    }
    if( outdoor ) {
        item_location unit = outdoor->vehicle().part_base( outdoor->part_index() );
        if( unit && unit->get_var( "hvac_ac_source", no_hvac_link() ) == indoor.pos_abs() ) {
            unit->erase_var( "hvac_ac_watts" );
            unit->erase_var( "hvac_ac_source" );
            outdoor->part().enabled = false;
            outdoor->part().power_disabled = false;
        }
    }
}

void update_split_hvac( map &here, const vpart_reference &indoor, double outside_c )
{
    vehicle_part &part = indoor.part();
    item_location unit = indoor.vehicle().part_base( indoor.part_index() );
    if( !unit ) {
        return;
    }
    if( !unit->has_var( "hvac_native_switch" ) ) {
        part.enabled = split_hvac_requested( part ) && !part.power_disabled;
        unit->set_var( "hvac_native_switch", 1 );
    }
    if( !part.enabled && !part.power_disabled ) {
        return;
    }
    const std::optional<vpart_reference> outdoor = split_hvac_outdoor( here, indoor );
    clear_split_hvac_load( indoor, outdoor );
    if( !outdoor ) {
        return;
    }
    const ccb::sim::WorldRuntime *const wr = resolve_hvac_world( here, &indoor.vehicle() );
    item_location compressor = outdoor->vehicle().part_base( outdoor->part_index() );
    if( !compressor || ( compressor->has_var( "hvac_ac_source" ) &&
                         split_hvac_load_is_current( *compressor, wr ) ) ) {
        return;
    }
    const vpart_reference *feed = split_hvac_feed( here, indoor, *outdoor );
    if( !feed ) {
        return;
    }
    item_location feed_base = feed->vehicle().part_base( feed->part_index() );
    if( !feed_base ) {
        return;
    }
    const double room_c = resolve_hvac_tile_celsius(
                              here, wr, indoor.pos_bub( here ), outside_c );
    double output_watts = 0.0;
    int input_watts = 0;
    compute_split_hvac_loads( *unit, room_c, outside_c, output_watts, input_watts );
    part.enabled = true;
    part.power_disabled = false;
    outdoor->part().enabled = feed != &indoor;
    outdoor->part().power_disabled = false;
    const int now = split_hvac_turn( wr );
    compressor->erase_var( "hvac_ac_watts" );
    compressor->set_var( "hvac_ac_source", indoor.pos_abs() );
    compressor->set_var( "hvac_ac_turn", now );
    feed_base->set_var( "hvac_ac_watts", input_watts );
    feed_base->set_var( "hvac_ac_turn", now );
    unit->set_var( "hvac_output", output_watts );
}

bool set_split_hvac_enabled( Character &who, map &here, const vpart_reference &indoor,
                             bool enabled )
{
    vehicle_part &part = indoor.part();
    const std::optional<vpart_reference> outdoor = split_hvac_outdoor( here, indoor );
    if( enabled ) {
        if( !outdoor ) {
            who.add_msg_if_player( _( "Connect an indoor unit to a working outdoor unit first." ) );
            return false;
        }
        if( !split_hvac_feed( here, indoor, *outdoor ) ) {
            outdoor->vehicle().can_enable( here, outdoor->part(), true );
            return false;
        }
    }
    part.enabled = enabled;
    part.power_disabled = false;
    if( item_location unit = indoor.vehicle().part_base( indoor.part_index() ) ) {
        unit->set_var( "hvac_native_switch", 1 );
        if( enabled && unit->get_var( "hvac_mode", 0.0 ) == 0 ) {
            unit->set_var( "hvac_mode", unit->get_var( "hvac_previous_mode", 4.0 ) );
        }
    }
    if( !enabled ) {
        clear_split_hvac_load( indoor, outdoor );
    }
    return true;
}

void toggle_split_hvac( Character &who, map &here, const vpart_reference &indoor )
{
    const bool enabled = !split_hvac_requested( indoor.part() );
    if( set_split_hvac_enabled( who, here, indoor, enabled ) ) {
        if( enabled ) {
            const ccb::sim::WorldRuntime *const wr = resolve_hvac_world( here, &indoor.vehicle() );
            update_split_hvac( here, indoor, resolve_hvac_outside_celsius( wr ) );
        }
        who.add_msg_if_player( enabled ? _( "You turn on the air conditioner." ) :
                               _( "You turn off the air conditioner." ) );
    }
}

} // namespace ccb::internal::vehicle_hvac

bool is_hvac_indoors( const map &here, const tripoint_bub_ms &position )
{
    return here.inbounds( position ) &&
           ( position.z() < 0 || here.has_flag( ter_furn_flag::TFLAG_INDOORS, position ) ||
             ( here.has_loaded_submap( position + tripoint::above ) &&
               ccb::domains::maps::is_roofed( here, position ) ) );
}

void set_hvac_link( item &unit, const tripoint_abs_ms &destination, const itype_id &material,
                    int quantity )
{
    unit.set_var( "hvac_link", destination );
    unit.set_var( "hvac_link_material", material.str() );
    unit.set_var( "hvac_link_quantity", quantity );
}

bool is_room_heat_source( const vpart_reference &part )
{
    const vehicle_part &vp = part.part();
    const vpart_info &info = vp.info();
    return !vp.removed && vp.is_available() &&
           ( info.has_flag( "HYDRONIC_BOILER" ) || info.has_flag( "HYDRONIC_RADIATOR" ) ||
             ( info.has_flag( "SPLIT_HVAC_INDOOR" ) && vp.enabled ) ||
             ( info.has_flag( "SPACE_HEATER" ) && vp.enabled ) );
}

double room_appliance_watts( map &here, const vpart_reference &part, double outside_c,
                             double room_c )
{
    const vpart_info &info = part.part().info();
    if( info.has_flag( "SPACE_HEATER" ) ) {
        return std::max( 0.0, -static_cast<double>( units::to_watt( info.epower ) ) );
    }
    vehicle &target = part.vehicle();
    item_location unit = target.part_base( part.part_index() );
    if( !unit ) {
        return 0.0;
    }
    if( info.has_flag( "HYDRONIC_BOILER" ) ) {
        const tripoint_bub_ms position = part.pos_bub( here );
        ccb::internal::vehicle_hvac::update_boiler( here, target, *unit, position, outside_c );
        const bool burning = info.base_item == ccb::internal::vehicle_hvac::wood_boiler_id() &&
                             here.get_field_intensity( position, boiler_fire.id() ) > 0;
        return unit->get_var( "hvac_boiler_jacket_watts", 0.0 ) +
               ( burning ? unit->get_var( "hvac_combustion_room_watts", 0.0 ) : 0.0 );
    }
    if( info.has_flag( "SPLIT_HVAC_INDOOR" ) ) {
        return split_hvac_input_power( here, part ) > 0_W ? unit->get_var( "hvac_output", 0.0 ) : 0.0;
    }
    return ccb::internal::vehicle_hvac::radiator_room_watts( here, part, outside_c, room_c );
}

units::power split_hvac_epower( const vehicle_part &part )
{
    return split_hvac_epower( part, nullptr );
}

units::power split_hvac_epower( const vehicle_part &part, const ccb::sim::WorldRuntime *wr )
{
    const item &base = part.get_base();
    if( !part.enabled || !part.is_available() || !split_hvac_load_is_current( base, wr ) ) {
        return 0_W;
    }
    return units::from_watt( -static_cast<int>( base.get_var( "hvac_ac_watts", 0.0 ) ) );
}

units::power split_hvac_input_power( map &here, const vpart_reference &indoor )
{
    if( !indoor.part().enabled || !indoor.part().is_available() ) {
        return 0_W;
    }
    const std::optional<vpart_reference> outdoor =
        ccb::internal::vehicle_hvac::split_hvac_outdoor( here, indoor );
    if( !outdoor ||
        outdoor->part().get_base().get_var(
            "hvac_ac_source", ccb::internal::vehicle_hvac::no_hvac_link() ) != indoor.pos_abs() ) {
        return 0_W;
    }
    const ccb::sim::WorldRuntime *const wr =
        ccb::internal::vehicle_hvac::resolve_hvac_world( here, &indoor.vehicle() );
    return -split_hvac_epower( indoor.part(), wr ) - split_hvac_epower( outdoor->part(), wr );
}

void update_vehicle_climate( map &here, vehicle &target )
{
    const ccb::sim::WorldRuntime *const wr =
        ccb::internal::vehicle_hvac::resolve_hvac_world( here, &target );
    if( ccb::internal::vehicle_hvac::hvac_is_client( wr ) ) {
        return;
    }
    const double ambient_c = ccb::internal::vehicle_hvac::resolve_hvac_outside_celsius( wr, true );
    for( const vpart_reference &part : target.get_avail_parts( "SPLIT_HVAC_INDOOR" ) ) {
        if( split_hvac_requested( part.part() ) ) {
            ccb::internal::vehicle_hvac::update_split_hvac( here, part, ambient_c );
        }
    }
    for( const vpart_reference &part : target.get_avail_parts( "HYDRONIC_BOILER" ) ) {
        item_location boiler = target.part_base( part.part_index() );
        if( boiler && ( boiler->typeId() == ccb::internal::vehicle_hvac::wood_boiler_id() ||
                        boiler->get_var( "hvac_water_l", 0.0 ) > 0 ) ) {
            ccb::internal::vehicle_hvac::update_boiler(
                here, target, *boiler, part.pos_bub( here ), ambient_c );
        }
    }
    for( const vpart_reference &part : target.get_avail_parts( "CABIN_HVAC" ) ) {
        item_location unit = target.part_base( part.part_index() );
        if( unit ) {
            update_cabin_hvac_unit( here, target, *unit, wr, ambient_c );
            return;
        }
    }
}

double cabin_temperature_delta( const map &here, const tripoint_bub_ms &position )
{
    const optional_vpart_position seat = here.veh_at( position );
    if( seat && !seat->vehicle().is_appliance() && seat->is_inside() ) {
        vehicle &target = seat->vehicle();
        for( const vpart_reference &part : target.get_avail_parts( "CABIN_HVAC" ) ) {
            if( item_location unit = target.part_base( part.part_index() ) ) {
                return unit->get_var( "hvac_cabin_delta", 0.0 );
            }
        }
    }
    return 0.0;
}

bool has_active_vehicle_climate( const vehicle &target )
{
    for( const vpart_reference &part : target.get_avail_parts( "SPLIT_HVAC_INDOOR" ) ) {
        if( split_hvac_requested( part.part() ) ) {
            return true;
        }
    }
    for( const vpart_reference &part : target.get_avail_parts( "HYDRONIC_BOILER" ) ) {
        const item &boiler = part.part().get_base();
        if( boiler.typeId() == ccb::internal::vehicle_hvac::wood_boiler_id() ||
            boiler.get_var( "hvac_water_l", 0.0 ) > 0.0 ) {
            return true;
        }
    }
    for( const vpart_reference &part : target.get_avail_parts( "CABIN_HVAC" ) ) {
        const item &unit = part.part().get_base();
        if( part.part().enabled || unit.get_var( "hvac_cabin_delta", 0.0 ) != 0.0 ||
            unit.get_var( "hvac_mode", 0.0 ) != 0.0 ) {
            return true;
        }
    }
    return false;
}
