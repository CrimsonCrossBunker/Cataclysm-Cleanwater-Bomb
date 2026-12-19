#pragma once
#ifndef CATA_SRC_DOMAINS_CRAFTING_CRAFTING_INTERNAL_H
#define CATA_SRC_DOMAINS_CRAFTING_CRAFTING_INTERNAL_H

#include <map> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/crafting/requirements.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/crafting/crafting_enums.h" // IWYU pragma: export
#include "domains/crafting/craft_reservation.h" // IWYU pragma: export
#include "domains/crafting/craft_reservation_search.h" // IWYU pragma: export
#include <cstdint> // IWYU pragma: export

class Character;
class nc_color;
class temp_crafting_inventory;
class vpart_reference;
struct recipe_step;
class recipe;
class map;
class zone_manager;
struct construction;
struct zone_query_context;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::crafting_split
{

namespace construct
{
bool check_nothing( const ccb::sim::WorldRuntime *, const tripoint_bub_ms & );
bool check_channel( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_empty_lite( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_empty( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_unblocked( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_support( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_support_below( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_single_support( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_stable( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_floor_above( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_nofloor_above( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_deconstruct( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_up_OK( const ccb::sim::WorldRuntime *, const tripoint_bub_ms & );
bool check_down_OK( const ccb::sim::WorldRuntime *, const tripoint_bub_ms & );
bool check_dig_pit( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_no_trap( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_ramp_high( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_no_wiring( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_matching_down_above( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_z_transition_removable( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );
bool check_z_transition_removable_down( const ccb::sim::WorldRuntime *, const tripoint_bub_ms &p );

void done_nothing( const tripoint_bub_ms &, Character & );
void done_trunk_plank( const tripoint_bub_ms &p, Character &player_character );
void done_grave( const tripoint_bub_ms &p, Character &player_character );
void complete_grave( const tripoint_bub_ms &p, Character &player_character,
                     const std::optional<std::string> &inscription );
void done_vehicle( const tripoint_bub_ms &p, Character & );
void complete_vehicle( map &here, const tripoint_bub_ms &p, const std::string &selected_name );
void complete_wiring( const tripoint_bub_ms &p, Character &who, std::optional<bool> reveal_wiring );
void complete_digormine_stair( const tripoint_bub_ms &p, bool dig, Character &player_character,
                               std::optional<bool> proceed_lava );
void done_appliance( const tripoint_bub_ms &p, Character &who );
void done_wiring( const tripoint_bub_ms &p, Character &who );
void done_deconstruct( const tripoint_bub_ms &p, Character &player_character );
void done_digormine_stair( const tripoint_bub_ms &p, bool dig, Character &player_character );
void done_dig_grave( const tripoint_bub_ms &p, Character &who );
void done_dig_grave_nospawn( const tripoint_bub_ms &p, Character &who );
void done_channel_fill( const tripoint_bub_ms &p, Character & );
void done_channel_close( const tripoint_bub_ms &p, Character & );
void done_dig_stair( const tripoint_bub_ms &p, Character &who );
void done_dig_pit( const tripoint_bub_ms &p, Character &who );
void done_mine_downstair( const tripoint_bub_ms &p, Character &who );
void done_mine_upstair( const tripoint_bub_ms &p, Character &player_character );
void done_wood_stairs( const tripoint_bub_ms &p, Character &who );
void done_window_curtains( const tripoint_bub_ms &, Character &who );
void done_extract_maybe_revert_to_dirt( const tripoint_bub_ms &p, Character &who );
void done_mark_firewood( const tripoint_bub_ms &p, Character &who );
void done_mark_practice_target( const tripoint_bub_ms &p, Character &who );
void done_ramp_low( const tripoint_bub_ms &p, Character &who );
void done_ramp_high( const tripoint_bub_ms &p, Character &who );
void add_matching_down_above( const tripoint_bub_ms &p, Character &who );
void remove_above( const tripoint_bub_ms &p, Character &who );
void remove_z_transition( const tripoint_bub_ms &p, Character &who );
void remove_z_transition_down( const tripoint_bub_ms &p, Character &who );
void add_roof( const tripoint_bub_ms &p, Character &who );

void do_turn_deconstruct( const tripoint_bub_ms &p, Character &who );
void do_turn_shovel( const tripoint_bub_ms &p, Character &who );
void do_turn_exhume( const tripoint_bub_ms &p, Character &who );

void failure_standard( const ccb::sim::WorldRuntime *, const tripoint_bub_ms & );
void failure_deconstruct( const ccb::sim::WorldRuntime *, const tripoint_bub_ms & );
} // namespace construct

bool is_z_transition_removable_terrain( const ter_id &t );
bool try_remove_z_transition_pair( map &here, const tripoint_bub_ms &p, Character *notify_who,
                                   bool remove_downward_leg );

bool has_pre_terrain( const map &here, const construction &con, const tripoint_bub_ms &p );
bool has_pre_terrain( const map &here, const Character &you, const construction &con );
bool can_construct( const map &here, const Character &you, const construction &con );
std::vector<const construction *> player_can_build_valid_constructions(
    Character &you, const temp_crafting_inventory &inv,
    const construction_group_str_id &group );
bool player_can_build( Character &you, const temp_crafting_inventory &inv,
                       const construction_group_str_id &group );
bool player_can_see_to_build( Character &you, const construction_group_str_id &group );
std::pair<std::map<tripoint_bub_ms, const construction *>, std::vector<const construction *>>
valid_constructions_near_player( const std::vector<construction_group_str_id> &groups,
                                 const temp_crafting_inventory &total_inv,
                                 Character &player_character );
void load_available_constructions(
    std::vector<construction_group_str_id> &available,
    std::map<construction_category_id, std::vector<construction_group_str_id>> &cat_available,
    int filter_mode );
void load_available_constructions(
    Character &player_character,
    std::vector<construction_group_str_id> &available,
    std::map<construction_category_id, std::vector<construction_group_str_id>> &cat_available,
    int filter_mode );
std::optional<ter_id> excavated_pit_floor( const map &here, const tripoint_bub_ms &p );

void build_construction_info_buffer(
    int w_height, const std::vector<std::string> &notes,
    const std::vector<construction_group_str_id> &constructs,
    int &select, int filter_mode, Character &player_character,
    const temp_crafting_inventory &total_inv, int available_window_width,
    const nc_color &color_stage, int &available_buffer_height,
    int &current_construct_breakpoint, std::vector<int> &construct_buffer_breakpoints,
    std::vector<std::string> &full_construct_buffer, int &total_project_breakpoints );

void finish_place_construction(
    const tripoint_bub_ms &pnt,
    const std::map<tripoint_bub_ms, const construction *> &valid,
    const std::vector<const construction *> &cons );
void finish_place_construction(
    Character &player_character,
    const tripoint_bub_ms &pnt,
    const std::map<tripoint_bub_ms, const construction *> &valid,
    const std::vector<const construction *> &cons );


faction_id act_item_fac_id( Character &you );
item_location carried_study_book( Character &you, bool ignore_darkness = false );
item_location find_study_book( const tripoint_abs_ms &zone_pos, Character &you );
bool start_automatic_reading( Character &you, item_location book );
itype_id get_first_fertilizer_itype( Character &you, const tripoint_abs_ms &src );
void act_move_item( Character &you, item &it, int quantity, const tripoint_bub_ms &src,
                    const tripoint_bub_ms &dest, const std::optional<vpart_reference> &vpr_src,
                    const activity_id &activity_to_restore = activity_id::NULL_ID() );

bool activity_must_be_in_zone( map &here, activity_id act_id, const tripoint_bub_ms &src_loc );
void prune_dangerous_field_locations( map &here, std::unordered_set<tripoint_abs_ms> &src_set );
zone_type_id get_zone_for_act( const map &here, const tripoint_bub_ms &src_loc,
                               const zone_manager &mgr, const activity_id &act_id,
                               const faction_id &fac_id,
                               const zone_query_context *query = nullptr );
std::vector<std::pair<item *, std::optional<int>>> zone_populate_items(
    const map &here, const tripoint_bub_ms &src_bub );
std::vector<vpart_reference> zone_cargo_parts_at(
    const map &here, const tripoint_bub_ms &pos );
std::optional<vpart_reference> zone_cargo_part_from_index(
    const map &here, const tripoint_bub_ms &pos, int part_index );
bool zone_dest_has_capacity( map &here, const tripoint_abs_ms &dest,
                             const zone_type_id &ztype, const item &sample,
                             const faction_id &fac, const zone_query_context *query = nullptr );
void zone_add_item( map &here, const std::optional<vpart_reference> &vp,
                    const tripoint_bub_ms &src_bub, const item &it );
void zone_remove_item( map &here, const std::optional<vpart_reference> &vp,
                       const tripoint_bub_ms &src_bub, item *it );


std::optional<item_location> wield_craft( Character &p, item &craft );
item_location set_item_inventory( Character &p, item &newit );
item_location set_item_map( map &here, const tripoint_bub_ms &loc, item &newit );
void set_item_map_copies( map &here, const tripoint_bub_ms &loc, item &exemplar, int copies );
item_location set_item_map_or_vehicle( const Character &p, const tripoint_bub_ms &loc,
                                       item &newit );
std::optional<tripoint_bub_ms> craft_placement_target(
    const Character &ch, std::optional<tripoint_bub_ms> target, bool always_start_on_ground );
item_location place_craft_or_disassembly(
    Character &ch, item &craft, std::optional<tripoint_bub_ms> target,
    bool always_start_on_ground = false,
    std::optional<craft_placement> selected = std::nullopt );

bool step_has_env_requirements( const recipe_step &step );
bool step_has_charged_alloc( const item &craft, int idx );
bool step_wants_env_poll( const item &craft, const recipe_step &step, int idx );
Character *resolve_crafter( ccb::sim::WorldRuntime *rt, const character_id &cid );

enum class acquire_outcome : uint8_t {
    ok,
    provider_lost,
    infeasible,
    undetermined,
    deferred,
    last
};

struct pending_tool_debit {
    comp_selection<tool_comp> sel;
    usage_from eff_use = usage_from::none;
    int units = 0;
    int step_idx = 0;
    int alloc_idx = 0;
    int new_count = 0;
};

struct settled_tool_bucket {
    int step_idx = 0;
    int alloc_idx = 0;
    int new_count = 0;
};

enum class env_check_result {
    paused,
    restored,
    ok,
};

step_source_context resolve_step_source( ccb::sim::WorldRuntime *rt, const item &craft,
        const item_location &loc );
Character *resolve_consume_crafter( ccb::sim::WorldRuntime *rt, const item &craft,
                                    const item_location &loc );
int step_bucket_cumulative( int total, int count );
std::vector<pending_tool_debit> collect_step_tool_debits(
    const std::vector<std::vector<step_tool_alloc>> &allocs,
    const std::vector<int> &targets, bool pin_to_map,
    std::vector<settled_tool_bucket> *settled );
void aggregate_tool_debits( const std::vector<pending_tool_debit> &debits,
                            std::map<itype_id, int> &need_player,
                            std::map<itype_id, int> &need_map,
                            std::map<itype_id, int> &need_both );

void release_step_resources( const ccb::sim::WorldRuntime *world, item &craft );
void release_step_resources( item &craft );
std::optional<tripoint_abs_ms> craft_site_tile( const item_location &loc );
uint8_t pause_reason_for( acquire_outcome outcome );
void craft_note_reservation_pause( const ccb::sim::WorldRuntime *rt, item &craft,
                                   acquire_outcome outcome );
bool tool_covered_by_binding( const item &craft, const itype_id &type );
void craft_refresh_reservation_lease( item &craft, time_point now, const item_location &loc );
std::string compose_unattend_message( const item &craft, const recipe_step &step );
bool activity_targets_loc( const Character &c, const item_location &loc );
std::optional<tripoint_bub_ms> craft_loc_for_complete( ccb::sim::WorldRuntime *rt,
        const item_location &loc );
int step_buckets_for_fraction( double f );

std::vector<provider_candidate> enumerate_admitted_providers( map &m,
        const step_source_context &src );
std::vector<provider_candidate> filter_available_for_binding(
    const ccb::sim::WorldRuntime *world,
    std::vector<provider_candidate> admitted, const item &craft );
bool charged_pool_feasible_without(
    map &here, const item &craft, const step_source_context &src,
    const std::vector<provider_candidate> &debitable,
    const std::vector<craft_reservation::binding> &selected );
std::vector<craft_reservation::binding> step_binding_requests(
    const item &craft, const recipe &rec, int idx );
acquire_outcome reserve_step_resources( ccb::sim::WorldRuntime *rt, item &craft,
                                        const item_location &loc, time_point now );
void craft_actualize_alarm( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                            const item_location &loc );
void end_live_wait_for( ccb::sim::WorldRuntime *rt, const item_location &loc );
void craft_actualize_fail( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                           const item_location &loc );
void finalize_passive_craft( ccb::sim::WorldRuntime *rt, item &craft, const item_location &loc );
void craft_enter_env_pause( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                            const item_location &loc );
env_check_result craft_check_env_step( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                                       const item_location &loc );
void craft_actualize_env( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                          const item_location &loc );
void craft_actualize_ready( ccb::sim::WorldRuntime *rt, item &craft, time_point now,
                            const item_location &loc );
void craft_actualize_scheduled( ccb::sim::WorldRuntime *rt, item &craft, item_wakeup_kind kind,
                                time_point now, const item_location &loc );
void fire_step_complete_distraction( ccb::sim::WorldRuntime *rt, const std::string &interrupt_msg,
                                     const std::string &no_watch_msg, const item_location &loc );

struct disassembly_extra {
    item value;
    bool inventory = false;
};
void spill_disassembly_contents( item &value, std::vector<disassembly_extra> *extras );
void strip_disassembly_contents( item &value, std::vector<disassembly_extra> *extras,
                                 const time_point &now = calendar::turn_zero );
item_location place_disassembly_result( Character &who, map &here, item_location source,
                                        const tripoint_bub_ms &position );
void deliver_immediate_disassembly_liquids( Character &who, std::vector<item_location> &liquids );

} // namespace ccb::internal::crafting_split

#endif // CATA_SRC_DOMAINS_CRAFTING_CRAFTING_INTERNAL_H
