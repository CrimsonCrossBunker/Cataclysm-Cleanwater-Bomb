#pragma once
#ifndef CATA_SRC_DOMAINS_VEHICLES_VEHICLE_WORK_TYPES_H
#define CATA_SRC_DOMAINS_VEHICLES_VEHICLE_WORK_TYPES_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enum_traits.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"

class Character;
class item;
class JsonObject;
class JsonOut;
class map;
class vehicle;
class vpart_info;
struct vehicle_part;

/** Represents possible return values from the cant_do function. */
enum class task_reason : int {
    UNKNOWN_TASK = -1, //No such task
    CAN_DO, //Task can be done
    INVALID_TARGET, //No valid target i.e. can't "change tire" if no tire present
    LACK_TOOLS, //Player doesn't have all the tools they need
    NOT_FREE, //Part is attached to something else and can't be unmounted
    LACK_SKILL, //Player doesn't have high enough mechanics skill
    MOVING_VEHICLE, // vehicle is moving, no modifications allowed
    LOW_MORALE, // Player has too low morale (for operations that require it)
    LOW_LIGHT // Player cannot see enough to work (for operations that require it)
};

// For marking 'leaking' tanks/reactors/batteries
inline const std::string leak_marker = "<color_red>*</color>";

// the action done by this vehicle activity
enum vehicle_action {
    VEHICLE_INSTALL,    // 'i'
    VEHICLE_REPAIR,     // 'r'
    VEHICLE_REFILL,     // 'f'
    VEHICLE_REMOVE,     // 'o'
    VEHICLE_REMOVE_APPLIANCE,     // 'O'
    VEHICLE_UNPLUG,     // 'u'
    VEHICLE_MEND_FAULTS,// 'm'
    VEHICLE_SIPHON,     // 's'
    VEHICLE_UNLOAD,     // 'd'
    // not intended to be activities or legacy
    VEHICLE_SHAPE,      // 'p'
    VEHICLE_ASSIGN_CREW,// 'w'
    VEHICLE_RELABEL,    // 'a'
    VEHICLE_QUIT,        // 'q' or ' '
    VEHICLE_LAST
};

struct vehicle_work_selection {
    vehicle_action action = VEHICLE_QUIT;
    tripoint_abs_ms origin;
    tripoint_abs_ms position;
    tripoint_rel_ms mount;
    int64_t vehicle_uid = 0;
    int64_t part_uid = 0;
    faction_id owner;
    vpart_id part_type;
    item_source refill;
    bool allow_theft = false;
    bool allow_refill_theft = false;
    bool allow_flight_loss = false;
    bool allow_fold_loss = false;
    std::string variant;
    std::optional<double> direction;

    void serialize( JsonOut &out ) const;
    void deserialize( const JsonObject &data );
};

enum class vehicle_service_action : int {
    install,
    install_batch,
    repair,
    remove
};

struct vehicle_service_selection {
    vehicle_service_action action = vehicle_service_action::repair;
    point_rel_ms mount = point_rel_ms::zero;
    std::vector<point_rel_ms> mounts;
    vpart_id part_id;
    int part_index = -1;
    int mount_level = 0;
};

struct vehicle_installation_skills {
    int engines = 0;
    int engine_skill = 0;
    int steering_skill = 0;
};

inline constexpr int vehicle_service_installation_area_limit = 4096;

time_duration vehicle_work_duration( vehicle_action action, const Character &who,
                                     const vehicle &target, const vpart_info &info,
                                     const vehicle_part *part );
bool vehicle_work_in_reach( const Character &who, map &here, const vehicle &target );
bool can_refill_vehicle_part( const vehicle_part &part, const item &source );
std::optional<time_duration> validate_vehicle_work( Character &who, map &here, vehicle &target,
        const vehicle_work_selection &selection, const vehicle_part *part, item_location fuel );

double vehicle_jack_quality( map &here, const vehicle &veh );
int available_vehicle_jack_quality( Character &who, map &here, vehicle &target );
bool has_vehicle_self_jack( vehicle &target, int quality );
std::optional<std::string> vehicle_part_removal_denial( const vehicle &target,
        const vehicle_part &part );
vehicle_installation_skills additional_vehicle_installation_skills( vehicle &target,
        const point_rel_ms &mount, const vpart_info &info );

int vehicle_service_installation_area_size( const point_rel_ms &first,
        const point_rel_ms &second );
std::optional<std::string> vehicle_service_installation_denial( const vehicle &veh,
        const point_rel_ms &mount, const vpart_info &vpart, int mount_level = 0 );
std::optional<std::string> vehicle_service_installation_position_denial( map &here,
        const vehicle &veh, const point_rel_ms &mount, const vpart_info &vpart,
        int mount_level = 0 );
std::vector<point_rel_ms> vehicle_service_installation_mounts( map &here, const vehicle &veh,
        const point_rel_ms &first, const point_rel_ms &second, const vpart_info &vpart,
        int mount_level = 0 );
std::optional<std::string> vehicle_service_removal_denial( const vehicle &veh,
        int part_index );

namespace cata_mp
{
void client_start_vehicle_work( map &here, vehicle_action action, vehicle &target,
                                const tripoint_rel_ms &mount, const vpart_info &info,
                                const vehicle_part *part, const item_location &refill,
                                bool allow_flight_loss = false, bool allow_fold_loss = false,
                                const std::string &variant = std::string() );
} // namespace cata_mp

namespace io
{
template<>
std::string enum_to_string<vehicle_action>( vehicle_action stage );
} // namespace io

template<>
struct enum_traits<vehicle_action> {
    static constexpr vehicle_action last = vehicle_action::VEHICLE_LAST;
};

#endif // CATA_SRC_DOMAINS_VEHICLES_VEHICLE_WORK_TYPES_H
