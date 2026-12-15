#pragma once
#ifndef CATA_SRC_DOMAINS_CAMP_CAMP_INTERNAL_H
#define CATA_SRC_DOMAINS_CAMP_CAMP_INTERNAL_H

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/camp/basecamp.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/camp/faction_camp.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/systems/output_text.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export

namespace pf
{
template<typename Point> struct simple_path;
}

class Character;
class faction;
class item_components;
class item_location;
class npc;
class recipe;
struct requirement_data;
class temp_crafting_inventory;
class translation;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::camp_split
{

inline constexpr std::int64_t maximum_platform_resource_work_amount = 1000000000;
inline constexpr std::int64_t maximum_platform_resource_work_duration = 1000000;
inline constexpr int maximum_platform_recipe_batch = 1000;
inline constexpr std::int64_t maximum_platform_recipe_duration = 1000000;
inline constexpr std::int64_t maximum_platform_upgrade_duration = 1000000;
inline constexpr std::size_t maximum_platform_recipe_holders = 16;
inline constexpr std::size_t maximum_platform_recipe_escrow_items = 256;

inline constexpr int max_salt_water_pipe_distance = 10;
inline constexpr int max_salt_water_pipe_length = 20;

inline const std::string faction_wall_level_n_0_string = "faction_wall_level_N_0";
inline const std::string faction_wall_level_n_1_string = "faction_wall_level_N_1";
inline const std::string salt_water_pipe_string_base = "salt_water_pipe_";
inline const std::string salt_water_pipe_string_suffix = "_scheduled";
inline const std::string base_recipe_group_string = "BASE";
inline const std::string cook_recipe_group_string = "COOK";
inline const std::string farm_recipe_group_string = "FARM";
inline const std::string smith_recipe_group_string = "SMITH";

struct mass_volume {
    units::mass wgt = 0_gram;
    units::volume vol = 0_ml;
    int count = 0;
};

struct detached_recipe_item {
    basecamp_platform_recipe_escrow_item metadata;
    item value;
};

// Shared platform helpers implemented in src/domains/camp/camp_helpers.cpp
std::uint64_t allocate_platform_expansion_id();
void reserve_platform_expansion_id_impl( std::uint64_t id );
bool platform_task_is_active( const basecamp_platform_task &task );
void retire_platform_task_record( basecamp_platform_task &task, time_point now );
bool resource_change_sets_equal(
    const std::vector<basecamp_platform_resource_change> &lhs,
    const std::vector<basecamp_platform_resource_change> &rhs );
bool apply_platform_resource_availability(
    std::vector<basecamp_resource> &resources,
    const std::vector<basecamp_platform_resource_change> &changes,
    bool add, std::string &error,
    const std::vector<basecamp_platform_resource_change> *outstanding_liability = nullptr );
faction *platform_task_owner( basecamp &camp, std::string &error );
bool validate_platform_food_delta( const faction &owner, std::int64_t delta,
                                   std::string &error,
                                   std::int64_t outstanding_liability_kcal = 0 );
bool apply_platform_food_delta( faction &owner, std::int64_t delta,
                                std::string &error,
                                std::int64_t outstanding_liability_kcal = 0 );
bool recipe_holders_equal( const basecamp_platform_recipe_holder &lhs,
                           const basecamp_platform_recipe_holder &rhs );
bool validate_recipe_holder( const basecamp_platform_recipe_holder &holder,
                             const char *label, std::string &error );
bool deserialize_platform_recipe_item( const std::string &serialized, item &result,
                                       std::string &error );
bool serialize_platform_recipe_item( const item &value, std::string &serialized,
                                     std::string &error );
bool recipe_escrow_shape_matches_work(
    const basecamp_platform_recipe_work &work,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    std::string &error );
bool recipe_escrow_matches_work(
    const basecamp_platform_recipe_work &work,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    const Character *worker, std::string &error );
bool upgrade_escrow_shape_matches_work(
    const basecamp_platform_upgrade_work &work,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    std::string &error );
bool upgrade_escrow_matches_work(
    const basecamp_platform_upgrade_work &work,
    const std::vector<basecamp_platform_recipe_escrow_item> &escrow,
    const Character *worker, std::string &error );
bool recipe_escrow_equal(
    const std::vector<basecamp_platform_recipe_escrow_item> &lhs,
    const std::vector<basecamp_platform_recipe_escrow_item> &rhs );
bool stage_platform_task_refund(
    const basecamp &camp, const basecamp_platform_task &task,
    std::vector<basecamp_resource> &staged_resources,
    std::int64_t &food_refund_kcal, std::string &error );

// Platform task executors & parameter validators across basecamp_platform_*.cpp
std::uint64_t allocate_platform_task_id();
void reserve_platform_task_id_impl( std::uint64_t id );
bool validate_empty_platform_task_parameters( std::string_view parameters, std::string &error );
bool validate_resource_work_parameters( std::string_view parameters, std::string &error );
bool validate_recipe_work_parameters( std::string_view parameters, std::string &error );
bool validate_upgrade_work_parameters( std::string_view parameters, std::string &error );
bool dispatch_worker_reservation_task(
    basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error );
bool dispatch_resource_work_task(
    basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error );
bool dispatch_recipe_work_task(
    basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error );
bool dispatch_upgrade_work_task(
    basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error );

// Shared faction_camp helpers implemented in src/domains/camp/camp_helpers.cpp
std::string mission_ui_activity_of( const mission_id &miss_id );
std::string upgrade_mission_name( const mission_id &miss_id, const translation &bldg_name );
std::map<std::string, comp_list> companion_per_recipe_building_type( comp_list &npc_list );
bool extract_and_check_orientation_flags(
    const recipe_id &recipe, const point_rel_omt &dir,
    bool &mirror_horizontal, bool &mirror_vertical, int &rotation,
    std::string_view base_error_message, const std::string &actor );
int salt_water_pipe_segment_of( const recipe &making );
void salt_water_pipe_orientation_adjustment(
    const point_rel_omt &dir, bool &orthogonal,
    bool &mirror_vertical, bool &mirror_horizontal, int &rotation );

int om_harvest_ter( npc &comp, const tripoint_abs_omt &omt_tgt, const ter_id &t,
                    int chance = 100, bool estimate = false, bool bring_back = true );
int om_harvest_ter_est( npc &comp, const tripoint_abs_omt &omt_tgt, const ter_id &t,
                        int chance = 100 );
int om_harvest_ter_break( npc &comp, const tripoint_abs_omt &omt_tgt, const ter_id &t,
                          int chance = 100 );
mass_volume om_harvest_itm( const npc_ptr &comp, const tripoint_abs_omt &omt_tgt,
                            int chance = 100, bool take = true );
int om_cutdown_trees( const tripoint_abs_omt &omt_tgt, int chance = 100,
                      bool estimate = false, bool force_cut_trunk = true,
                      const ccb::sim::WorldRuntime *world = nullptr );
int om_cutdown_trees_est( const tripoint_abs_omt &omt_tgt, int chance = 100,
                          const ccb::sim::WorldRuntime *world = nullptr );
int om_cutdown_trees_logs( const tripoint_abs_omt &omt_tgt, int chance = 100,
                           const ccb::sim::WorldRuntime *world = nullptr );
int om_cutdown_trees_trunks( const tripoint_abs_omt &omt_tgt, int chance = 100,
                             const ccb::sim::WorldRuntime *world = nullptr );
bool om_set_hide_site( npc &comp, const tripoint_abs_omt &omt_tgt,
                       const drop_locations &itms, const drop_locations &itms_rem = {} );
tripoint_abs_omt om_target_tile(
    const tripoint_abs_omt &omt_pos, int min_range = 1, int range = 1,
    const std::unordered_set<oter_type_str_id> &possible_om_types = {}, bool must_see = true,
    const tripoint_abs_omt &source = tripoint_abs_omt::invalid, bool bounce = false,
    const std::optional<std::string> &message = std::nullopt,
    const ccb::sim::WorldRuntime *world = nullptr );
pf::simple_path<tripoint_abs_omt> om_companion_path(
    const tripoint_abs_omt &start, int range_start = 90, bool bounce = true,
    const ccb::sim::WorldRuntime *world = nullptr );
std::vector<std::pair<std::string, tripoint_abs_omt>> om_building_region(
            const ccb::sim::WorldRuntime *world, const tripoint_abs_omt &omt_pos, int range = 1,
            bool purge = true );
time_duration companion_travel_time_calc(
    const pf::simple_path<tripoint_abs_omt> &journey, int trips = 1 );
int om_carry_weight_to_trips( const units::mass &total_mass,
                              const units::volume &total_volume, const npc_ptr &comp = nullptr );
int om_carry_weight_to_trips( const units::mass &mass, const units::volume &volume,
                              const units::mass &carry_mass, const units::volume &carry_volume );
std::string camp_trip_description( const time_duration &total_time,
                                   const time_duration &working_time,
                                   const time_duration &travel_time,
                                   int dist_m, int trips, int need_food,
                                   const ccb::sim::WorldRuntime *world = nullptr );
std::string select_camp_option_choice(
    ccb::sim::WorldRuntime *world,
    const std::vector<std::pair<std::string, std::string>> &id_and_labels,
    const std::string &option,
    const std::string &choice_id = "base_camps::select_camp_option",
    bool *out_pending = nullptr );
const recipe *select_camp_recipe_choice(
    basecamp &camp, int &batch_size_out, Character &dummy,
    temp_crafting_inventory &inv );
int choose_camp_crafter_choice(
    ccb::sim::WorldRuntime *world,
    const std::vector<const npc *> &assigned_npcs,
    const recipe &making );
void collect_item_tree_choice(
    const item_location &loc,
    const std::function<bool( const item_location & )> &filter,
    std::unordered_set<const item *> &seen,
    std::vector<item_location> &out );

} // namespace ccb::internal::camp_split

#endif // CATA_SRC_DOMAINS_CAMP_CAMP_INTERNAL_H
