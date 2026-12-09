#pragma once
#ifndef CATA_SRC_VEH_TYPE_SPLIT_INTERNAL_H
#define CATA_SRC_VEH_TYPE_SPLIT_INTERNAL_H

#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

#include <functional>
#include <optional>
#include <string>

namespace ccb::internal::veh_type_split
{

struct prototype_axle_metrics {
    int front_axle = 0;
    int rear_axle = 0;
    int wheel_count = 0;
    int unique_tracks = 0;
    double axle_middle = 0.0;
};

void fit_prototype_perimeter_panels( vehicle_prototype &proto );
void load_prototype_powertrain_fields( const JsonObject &jo, vehicle_prototype &proto, bool was_loaded );
void apply_prototype_part_replacements( const JsonObject &jo, vehicle_prototype &proto );
prototype_axle_metrics collect_prototype_axle_metrics( const vehicle_prototype &proto );
std::optional<vehicle_prototype::part_def> resolve_fitted_prototype_part(
    const vehicle_prototype &proto, const prototype_axle_metrics &axles,
    const vehicle_prototype::part_def &authored );
void append_powertrain_and_shell_desc(
    const vpart_info &vpi, const std::function<void( const std::string & )> &append_desc );

} // namespace ccb::internal::veh_type_split

#endif // CATA_SRC_VEH_TYPE_SPLIT_INTERNAL_H
