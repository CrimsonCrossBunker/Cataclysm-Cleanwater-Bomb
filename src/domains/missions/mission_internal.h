#pragma once
#ifndef CATA_SRC_DOMAINS_MISSIONS_MISSION_INTERNAL_H
#define CATA_SRC_DOMAINS_MISSIONS_MISSION_INTERNAL_H

#include <array>
#include <string>
#include <vector>

#include "mission_companion.h"
#include "translation.h"

class npc;

struct comp_rank {
    int industry;
    int combat;
    int survival;
};

namespace ccb::internal::mission_split
{

inline const std::string var_SCAVENGER_HOSPITAL_RAID_STARTED =
    "mission_tacoma_ranch_scavenger_hospital_raid_started";

inline const std::string caravan_commune_center_job_assign_parameter = "Assign";
inline const std::string caravan_commune_center_job_active_parameter = "Active";

struct miss_data {
    std::string serialize_id;  // Serialized string for enum
    translation action;        // Optional extended UI description of task for return.
};

const std::array < miss_data, Camp_Harvest + 1 > &get_miss_info();

// UI prompt wrappers implemented in src/mission_companion.cpp
void notify_popup_or_headless( const char *source, const std::string &msg );
bool confirm_yn_or_headless( const char *source, const std::string &msg );
int choose_string_list_or_headless( const char *source, const std::string &title,
                                    const std::vector<std::string> &entries );

// Shared internal helper implemented in src/domains/missions/mission_helpers.cpp
int scavenging_combat_skill( npc &p, int bonus, bool guns );

} // namespace ccb::internal::mission_split

#endif // CATA_SRC_DOMAINS_MISSIONS_MISSION_INTERNAL_H
