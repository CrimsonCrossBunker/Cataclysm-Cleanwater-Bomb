#include "domains/vehicles/veh_type_split_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <string_view>

#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"

namespace ccb::internal::veh_type_split
{
namespace
{

const vpart_location_id vpart_location_structure( "structure" );

bool is_perimeter_panel_family( const vpart_id &pid )
{
    static constexpr std::array<std::string_view, 8> families = {{
            "windshield", "reinforced_windshield",
            "door_trunk", "hddoor_trunk",
            "hatchback_trunk", "door_shutter",
            "door_trunk_glass", "hddoor_trunk_glass"
        }
    };
    const std::string &id_str = pid.str();
    return std::any_of( families.begin(), families.end(), [&id_str]( std::string_view family ) {
        return id_str == family;
    } );
}

bool is_horizontal_perimeter_panel( const vehicle_prototype &proto,
                                    const vehicle_prototype::part_def &panel )
{
    if( !is_perimeter_panel_family( panel.part ) || !panel.part.is_valid() ) {
        return false;
    }
    const std::string &variant = panel.variant;
    if( variant.find( "vertical" ) != std::string::npos || variant == "left" ||
        variant == "right" || variant == "nw_edge" || variant == "ne_edge" ||
        variant == "sw_edge" || variant == "se_edge" ) {
        return false;
    }
    if( variant.find( "horizontal" ) != std::string::npos ||
        variant == "front" || variant == "rear" ||
        variant == "cover_left" || variant == "cover_right" ) {
        return true;
    }
    for( const vehicle_prototype::part_def &support : proto.parts ) {
        if( support.pos != panel.pos || support.mount_level != panel.mount_level ||
            !support.part.is_valid() || support.part->location != vpart_location_structure ) {
            continue;
        }
        if( support.variant.find( "vertical" ) != std::string::npos &&
            support.part->sub_size.y <= 2 ) {
            return false;
        }
    }
    return std::abs( panel.pos.x() ) >= std::abs( panel.pos.y() );
}

bool has_paired_opposite_panel( const vehicle_prototype &proto,
                                const vehicle_prototype::part_def &panel )
{
    const point_rel_ms opposite( panel.pos.x(), -panel.pos.y() );
    return std::any_of( proto.parts.begin(), proto.parts.end(),
    [&]( const vehicle_prototype::part_def & other ) {
        return other.pos == opposite && other.mount_level == panel.mount_level &&
               other.part == panel.part && is_horizontal_perimeter_panel( proto, other );
    } );
}

bool has_occupied_wide_slot( const vehicle_prototype &proto,
                             const vehicle_prototype::part_def &panel )
{
    return std::any_of( proto.parts.begin(), proto.parts.end(),
    [&]( const vehicle_prototype::part_def & other ) {
        if( other.mount_level != panel.mount_level || other.pos.x() != panel.pos.x() ) {
            return false;
        }
        if( std::abs( other.pos.y() ) == 3 ) {
            return true;
        }
        return std::abs( other.pos.y() ) == 4 && other.part.is_valid() &&
               ( other.part->has_flag( VPFLAG_WHEEL ) ||
                 other.part->has_flag( VPFLAG_ENGINE ) || other.part->has_flag( "SEAT" ) ||
                 other.part->has_flag( "BED" ) || other.part->has_flag( "CONTROLS" ) );
    } );
}

void apply_perimeter_remapping( vehicle_prototype &proto,
                                const std::map<tripoint_rel_ms, point_rel_ms> &mounts,
                                const std::map<std::size_t, vpart_id> &replacements )
{
    const auto fit_mount = [&mounts]( point_rel_ms & pos, int level ) {
        const auto found = mounts.find( tripoint_rel_ms( pos, level ) );
        if( found != mounts.end() ) {
            pos = found->second;
        }
    };
    for( std::size_t index = 0; index < proto.parts.size(); ++index ) {
        vehicle_prototype::part_def &part = proto.parts[index];
        const auto fitted = replacements.find( index );
        if( fitted != replacements.end() ) {
            part.part = fitted->second;
        }
        fit_mount( part.pos, part.mount_level );
    }
    for( vehicle_item_spawn &spawn : proto.item_spawns ) {
        fit_mount( spawn.pos, spawn.mount_level );
    }
    for( vehicle_prototype::zone_def &zone : proto.zone_defs ) {
        fit_mount( zone.pt, zone.mount_level );
    }
}

} // namespace

void fit_prototype_perimeter_panels( vehicle_prototype &proto )
{
    if( proto.grid_scale != 8 ) {
        return;
    }
    std::map<tripoint_rel_ms, point_rel_ms> mounts;
    std::map<std::size_t, vpart_id> replacements;
    for( std::size_t index = 0; index < proto.parts.size(); ++index ) {
        const vehicle_prototype::part_def &panel = proto.parts[index];
        const int lateral = std::abs( panel.pos.y() );
        if( ( lateral != 2 && lateral != 4 ) || !is_horizontal_perimeter_panel( proto, panel ) ) {
            continue;
        }
        if( !has_paired_opposite_panel( proto, panel ) ) {
            continue;
        }
        const vpart_id fitted( panel.part.str() + ( lateral == 4 ? "_7" : "_5" ) );
        if( !fitted.is_valid() || fitted->base_item != panel.part->base_item ) {
            continue;
        }
        if( lateral == 4 ) {
            if( has_occupied_wide_slot( proto, panel ) ) {
                continue;
            }
            // Keep the exterior within the authored body width while closing the center seam.
            mounts[tripoint_rel_ms( panel.pos, panel.mount_level )] =
                point_rel_ms( panel.pos.x(), panel.pos.y() < 0 ? -3 : 3 );
        }
        replacements[index] = fitted;
    }
    apply_perimeter_remapping( proto, mounts, replacements );
}

void load_prototype_powertrain_fields( const JsonObject &jo, vehicle_prototype &proto,
                                       bool was_loaded )
{
    optional( jo, was_loaded, "grid_scale", proto.grid_scale, 1 );
    proto.grid_scale = std::clamp( proto.grid_scale, 1, 8 );
    optional( jo, was_loaded, "curb_mass", proto.target_curb_mass, 0_gram );
    optional( jo, was_loaded, "drive_layout", proto.drive_layout, std::string() );
    optional( jo, was_loaded, "engine_orientation", proto.engine_orientation, std::string() );
    optional( jo, was_loaded, "gear_selector", proto.gear_selector, std::string() );
    optional( jo, was_loaded, "front_tire", proto.front_tire, std::string() );
    optional( jo, was_loaded, "rear_tire", proto.rear_tire, std::string() );
    if( !proto.drive_layout.empty() && proto.drive_layout != "FWD" &&
        proto.drive_layout != "RWD" && proto.drive_layout != "AWD" ) {
        jo.throw_error_at( "drive_layout", "Expected FWD, RWD or AWD." );
    }
    if( !proto.engine_orientation.empty() && proto.engine_orientation != "longitudinal" &&
        proto.engine_orientation != "transverse" ) {
        jo.throw_error_at( "engine_orientation", "Expected longitudinal or transverse." );
    }
    if( !proto.gear_selector.empty() && proto.gear_selector != "floor" &&
        proto.gear_selector != "column" ) {
        jo.throw_error_at( "gear_selector", "Expected floor or column." );
    }
}

void apply_prototype_part_replacements( const JsonObject &jo, vehicle_prototype &proto )
{
    for( const JsonObject replacement : jo.get_array( "replace_parts" ) ) {
        const vpart_id from( replacement.get_string( "from" ) );
        const vpart_id to( replacement.get_string( "to" ) );
        bool found = false;
        for( vehicle_prototype::part_def &part : proto.parts ) {
            if( part.part == from ) {
                part.part = to;
                part.variant.clear();
                found = true;
            }
        }
        if( !found ) {
            replacement.throw_error_at( "from", "No matching part in the vehicle prototype" );
        }
    }
}

prototype_axle_metrics collect_prototype_axle_metrics( const vehicle_prototype &proto )
{
    prototype_axle_metrics metrics;
    metrics.front_axle = std::numeric_limits<int>::min();
    metrics.rear_axle = std::numeric_limits<int>::max();
    std::set<int> wheel_tracks;
    for( const vehicle_prototype::part_def &pt : proto.parts ) {
        if( pt.mount_level == 0 && pt.part.is_valid() && pt.part->has_flag( VPFLAG_WHEEL ) ) {
            metrics.front_axle = std::max( metrics.front_axle, pt.pos.x() );
            metrics.rear_axle = std::min( metrics.rear_axle, pt.pos.x() );
            ++metrics.wheel_count;
            wheel_tracks.insert( pt.pos.y() );
        }
    }
    metrics.unique_tracks = static_cast<int>( wheel_tracks.size() );
    metrics.axle_middle = ( static_cast<double>( metrics.front_axle ) + metrics.rear_axle ) / 2.0;
    return metrics;
}

std::optional<vehicle_prototype::part_def> resolve_fitted_prototype_part(
    const vehicle_prototype &proto, const prototype_axle_metrics &axles,
    const vehicle_prototype::part_def &authored )
{
    std::optional<vehicle_prototype::part_def> fitted;
    if( axles.wheel_count == 2 && axles.unique_tracks == 1 &&
        authored.part == vpart_id( "muffler" ) ) {
        fitted = authored;
        fitted->part = vpart_id( "muffler_motorcycle" );
    }
    if( ( !proto.front_tire.empty() || !proto.rear_tire.empty() ) &&
        authored.part.is_valid() && authored.part->has_flag( VPFLAG_WHEEL ) ) {
        fitted = authored;
    }
    vehicle_prototype::part_def candidate = fitted ? *fitted : authored;
    if( candidate.mount_level != 0 || !candidate.part.is_valid() ||
        !candidate.part->has_flag( VPFLAG_WHEEL ) ) {
        return fitted;
    }
    const std::string &fitment =
        candidate.pos.x() > axles.axle_middle ? proto.front_tire : proto.rear_tire;
    if( fitment.empty() ) {
        return fitted;
    }
    const vpart_id tire( fitment );
    if( !tire.is_valid() || !tire->has_flag( VPFLAG_WHEEL ) ) {
        debugmsg( "Vehicle prototype %s has invalid tire fitment %s", proto.id.str(), fitment );
    } else if( candidate.part != tire ) {
        if( !fitted ) {
            fitted = authored;
        }
        fitted->part = tire;
        fitted->variant.clear();
    }
    return fitted;
}

void append_powertrain_and_shell_desc(
    const vpart_info &vpi, const std::function<void( const std::string & )> &append_desc )
{
    append_desc( string_format( _( "Footprint: %1$.3gm x %2$.3gm  Hardness: %3$d." ),
                                vpi.sub_size.x * 0.125, vpi.sub_size.y * 0.125, vpi.hardness ) );
    if( vpi.wheel_info && vpi.wheel_info->tire ) {
        const vpslot_tire &tire = *vpi.wheel_info->tire;
        append_desc( string_format( _( "Tire: %1$d/%2$d R%3$d.  Overall diameter: %4$.3f m." ),
                                    tire.width_mm, tire.aspect_ratio, tire.rim_diameter_in, tire.diameter_m() ) );
        append_desc( string_format( _( "Rolling coefficient: %.3f.  Dry/wet grip: %.2f/%.2f." ),
                                    tire.rolling_coefficient, tire.dry_grip, tire.wet_grip ) );
    }
    if( vpi.shell_info ) {
        append_desc( string_format(
                         _( "Body shell Cd: %1$.2f  Profile height: %2$.2fm  Crumple absorption: %3$d%%." ),
                         vpi.shell_info->drag_coeff, vpi.shell_info->frontal_height_m,
                         static_cast<int>( std::lround( vpi.shell_info->crumple_absorption * 100.0f ) ) ) );
    }
    if( vpi.engine_info && vpi.engine_info->peak_torque_nm > 0 ) {
        append_desc( string_format(
                         _( "Rated engine/motor shaft power: %.1f kW (before transmission and driveline losses)." ),
                         units::to_watt( vpi.power ) / 1000.0 ) );
        if( vpi.engine_info->peak_torque_rpm > 0 ) {
            append_desc( string_format( _( "Peak torque: %1$d N·m at %2$d rpm." ),
                                        vpi.engine_info->peak_torque_nm, vpi.engine_info->peak_torque_rpm ) );
        } else {
            append_desc( string_format( _( "Peak torque: %d N·m." ), vpi.engine_info->peak_torque_nm ) );
        }
    }
    if( vpi.engine_info && vpi.engine_info->typical_fuel_economy ) {
        const engine_fuel_economy &economy = *vpi.engine_info->typical_fuel_economy;
        append_desc( string_format( _( "Typical combined fuel consumption: %1$.1f L/100 km at %2$d kg." ),
                                    economy.litres_per_100km, economy.mass_kg ) );
    }
    if( vpi.engine_info && vpi.engine_info->typical_acceleration ) {
        const engine_acceleration_reference &reference = *vpi.engine_info->typical_acceleration;
        append_desc( string_format(
                         _( "Reference 0-100 km/h: approximately %1$.2f s at %2$d kg; actual performance depends on the vehicle." ),
                         reference.zero_to_100_kmh_seconds, reference.mass_kg ) );
    }
    if( vpi.transmission_info ) {
        append_desc( string_format( _( "Transmission: %1$s, %2$d forward ratios, final drive %3$.3f." ),
                                    vpi.transmission_info->type,
                                    static_cast<int>( vpi.transmission_info->ratios.size() ),
                                    vpi.transmission_info->final_drive ) );
    }
    if( vpi.rotor_info ) {
        append_desc( string_format( _( "Ground effect extends up to about %d m above the surface." ),
                                    vpi.rotor_info->rotor_diameter + vpi.bonus ) );
        append_desc( string_format( _( "Operating altitude limit: %d m MSL." ),
                                    vpi.rotor_info->max_flight_altitude_m ) );
    } else if( vpi.balloon_info ) {
        append_desc( string_format( _( "Operating altitude limit: %d m MSL." ),
                                    vpi.balloon_info->max_flight_altitude_m ) );
    }
}

} // namespace ccb::internal::veh_type_split
