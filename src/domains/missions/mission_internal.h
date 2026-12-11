#pragma once
#ifndef CATA_SRC_DOMAINS_MISSIONS_MISSION_INTERNAL_H
#define CATA_SRC_DOMAINS_MISSIONS_MISSION_INTERNAL_H

#include <array> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/missions/mission_companion.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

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

// Shared internal helper implemented in src/domains/missions/mission_helpers.cpp
int scavenging_combat_skill( npc &p, int bonus, bool guns );

// Explicit-WorldRuntime internal entrypoints backing legacy mission_companion.h wrappers
npc_ptr individual_mission( ccb::sim::WorldRuntime *world, const tripoint_abs_omt &omt_pos,
                            const std::string &role_id, const std::string &desc,
                            const mission_id &miss_id, bool group = false,
                            const std::vector<item *> &equipment = {},
                            const std::map<skill_id, int> &required_skills = {},
                            bool silent_failure = false,
                            const npc_ptr &preselected_choice = nullptr );
int caravan_dist( const ccb::sim::WorldRuntime *world, const std::string &dest );
npc_ptr companion_choose_return( const ccb::sim::WorldRuntime *world,
                                 const tripoint_abs_omt &omt_pos,
                                 const std::string &role_id,
                                 const mission_id &miss_id,
                                 const time_point &deadline,
                                 bool by_mission = true,
                                 bool ignore_parameters = false );
npc_ptr companion_choose_return_from_list( const ccb::sim::WorldRuntime *world,
        comp_list &npc_list );
npc_ptr companion_choose_choice(
    ccb::sim::WorldRuntime *world,
    const std::map<skill_id, int> &required_skills = {},
    bool silent_failure = false,
    const std::string &choice_id = "talk_function::companion_choose",
    const std::unordered_set<int> &excluded_npc_ids = {} );
bool companion_om_combat_check( ccb::sim::WorldRuntime *world, const std::vector<npc_ptr> &group,
                                const tripoint_abs_omt &om_tgt, bool try_engage );
bool force_on_force( ccb::sim::WorldRuntime *world, const std::vector<npc_ptr> &defender,
                     const std::string &def_desc,
                     const std::vector<monster *> &monsters_fighting,
                     const std::string &att_desc, int advantage );
std::set<item> loot_building( ccb::sim::WorldRuntime *world, const tripoint_abs_omt &site,
                              const oter_str_id &looted_replacement );

} // namespace ccb::internal::mission_split

#endif // CATA_SRC_DOMAINS_MISSIONS_MISSION_INTERNAL_H
