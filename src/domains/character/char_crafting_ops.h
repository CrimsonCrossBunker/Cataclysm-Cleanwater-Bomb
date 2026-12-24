#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHAR_CRAFTING_OPS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHAR_CRAFTING_OPS_H

// Domain service declarations for Character crafting and repair operations.

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "domains/crafting/craft_command.h"
#include "domains/character/character_types.h"
#include "domains/items/item_components.h"
#include "domains/items/item_location.h"
#include "domains/systems/magic.h"
#include "domains/character/proficiency.h"
#include "domains/systems/ret_val.h"

class basecamp;
class item;
class map;
class recipe;
class recipe_subset;
class temp_crafting_inventory;
struct crafting_cost_context;
struct disassembly_preparation;
struct item_comp;
struct itype;
struct requirement_data;
struct tool_comp;
struct vitamin_resource_cost;
enum class recipe_filter_flags : int;

namespace ccb::domains::character
{
book_proficiency_bonuses book_bonuses_nearby( const Character &char_self,
        int radius = pickup_range );
void make_craft_with_command( Character &char_self, const recipe_id &id_to_make, int batch_size,
                              bool is_long, const std::optional < tripoint_bub_ms > &loc );
void forget_all_recipes( Character &char_self );
int exceeds_recipe_requirements( const Character &char_self, const recipe &rec );
bool can_decomp_learn( const Character &char_self, const recipe &rec );
bool studied_all_recipes( const Character &char_self, const itype &book );
recipe_subset get_available_nested( const Character &char_self, const recipe_subset & );
recipe_subset get_recipes_from_books( const Character &char_self,
                                      const temp_crafting_inventory &crafting_inv );
recipe_subset get_recipes_from_ebooks( const Character &char_self,
                                       const temp_crafting_inventory &crafting_inv );
recipe_subset get_available_recipes( const Character &char_self,
                                     const temp_crafting_inventory &crafting_inv, const std::vector < Character * > *helpers = nullptr );
recipe_subset &get_group_available_recipes( const Character &char_self,
        temp_crafting_inventory *inventory_override = nullptr );
std::set < itype_id > get_books_for_recipe( const Character &char_self,
        const temp_crafting_inventory &crafting_inv, const recipe *r );
float morale_crafting_speed_multiplier( const Character &char_self, const recipe &rec );
float lighting_craft_speed_multiplier( const Character &char_self, const recipe &rec,
                                       const tripoint_bub_ms &p = tripoint_bub_ms::invalid );
float crafting_speed_multiplier( const Character &char_self, const recipe &rec );
float workbench_crafting_speed_multiplier( const Character &char_self, const item &craft,
        const std::optional < tripoint_bub_ms > &loc );
float limb_score_crafting_speed_multiplier( const Character &char_self, const recipe &rec );
float pain_crafting_speed_multiplier( const Character &char_self, const recipe &rec );
float mut_crafting_speed_multiplier( const Character &char_self, const recipe &rec );
float crafting_speed_multiplier( const Character &char_self, const item &craft,
                                 const std::optional < tripoint_bub_ms > &loc, bool use_cached_workbench_multiplier = false,
                                 float cached_workbench_multiplier = 0.0f );
int available_assistant_count( const Character &char_self, const recipe &rec );
int64_t expected_time_to_craft( const Character &char_self, const recipe &rec, int batch_size = 1 );
std::vector < const item * > get_eligible_containers_for_crafting( const Character &char_self );
bool check_eligible_containers_for_crafting( const Character &char_self, const recipe &rec,
        int batch_size = 1 );
bool making_would_work( const Character &char_self, const recipe_id &id_to_make, int batch_size );
void craft( Character &char_self, const std::optional < tripoint_bub_ms > &loc = std::nullopt,
            const recipe_id &goto_recipe = recipe_id(), const std::string &filterstring = "" );
void recraft( Character &char_self, const std::optional < tripoint_bub_ms > &loc = std::nullopt );
void long_craft( Character &char_self, const std::optional < tripoint_bub_ms > &loc = std::nullopt,
                 const recipe_id &goto_recipe = recipe_id() );
void start_craft( Character &char_self, craft_command &command,
                  const std::optional < tripoint_bub_ms > &loc, std::vector < attention_plan > plans = {} );
float crafting_success_roll( const Character &char_self, const recipe &making );
float crafting_failure_roll( const Character &char_self, const recipe &making );
float get_recipe_weighted_skill_average( const Character &char_self, const recipe &making );
float recipe_success_chance( const Character &char_self, const recipe &making );
float item_destruction_chance( const Character &char_self, const recipe &making );
CharacterCraftRollData recipe_success_roll_data( const Character &char_self, const recipe &making );
CharacterCraftRollData recipe_failure_roll_data( const Character &char_self, const recipe &making );
void complete_craft( Character &char_self, item &craft,
                     const std::optional < tripoint_bub_ms > &loc );
bool complete_craft_for_workpiece( Character &char_self, item_location &workpiece,
                                   const std::optional < tripoint_bub_ms > &loc,
                                   bool remove_on_done = true );
bool advance_craft_completion( Character &char_self, item &craft,
                               const std::function < bool( std::vector < item> &, bool ) > &deliver );
bool can_continue_craft( Character &char_self, item &craft );
bool can_continue_craft( Character &char_self, item &craft, const requirement_data &continue_reqs,
                         craft_resume_selection *prepared = nullptr );
std::vector < Character * > get_crafting_helpers( const Character &char_self );
std::vector < Character * > get_crafting_group( const Character &char_self );
int get_num_crafting_helpers( const Character &char_self, int max );
bool craft_skill_gain( Character &char_self, const item &craft, const int &num_practice_ticks );
bool craft_proficiency_gain( Character &char_self, const item &craft, const time_duration &time );
ret_val < void > can_disassemble( const Character &char_self, const item &obj,
                                  const temp_crafting_inventory &inv );
item_location create_in_progress_disassembly( Character &char_self, item_location target,
        const disassembly_preparation *preparation = nullptr,
        std::vector < item_location > *liquids = nullptr );
bool disassemble( Character &char_self );
bool disassemble( Character &char_self, item_location target, bool interactive = true,
                  bool disassemble_all = false );
void disassemble_all( Character &char_self, bool one_pass );
void complete_disassemble( Character &char_self, item_location target );
std::vector < item_location > complete_disassemble( Character &char_self, item_location &target,
        const recipe &dis, const std::vector < comp_selection < tool_comp>> *tools = nullptr );
const requirement_data *select_requirements( const Character &char_self,
        const std::vector < const requirement_data * > &, int batch, const temp_crafting_inventory &,
        const std::function < bool( const item & ) > &filter );
comp_selection < item_comp > select_item_component( Character &char_self,
        const std::vector < item_comp > &components, int batch, temp_crafting_inventory &map_inv,
        bool can_cancel = false, const std::function < bool( const item & ) > &filter = return_true
                < item >, bool player_inv = true, bool npc_query = false, const recipe *rec = nullptr,
        bool automatic = false );
std::optional < item_components > preview_crafting_components( Character &char_self,
        const std::vector < comp_selection < item_comp>> &selections, int batch,
        const std::function < bool( const item & ) > &filter, int radius = pickup_range );
bool consume_software_container( Character &char_self, const itype_id &software_id );
comp_selection < tool_comp > select_tool_component( Character &char_self,
        const std::vector < tool_comp > &tools, int batch, temp_crafting_inventory &map_inv,
        bool can_cancel = false, bool player_inv = true, bool npc_query = false,
        const std::function < int( int ) > &charges_required_modifier = []( int i )
{
    return i;
}, bool automatic = false );
bool craft_consume_tools( Character &char_self, item &craft, int multiplier, bool start_craft );
bool craft_consume_step_tools( Character &char_self, item &craft,
                               const crafting_cost_context *cost_ctx = nullptr );
bool craft_consume_character_resources( Character &char_self, item &craft, int target_progress,
                                        bool consume = true );
int craft_character_resource_available( const Character &char_self, magic_energy_type resource );
int craft_vitamin_available( const Character &char_self, const vitamin_resource_cost &resource );
bool craft_consume_passive_step_tools( Character &char_self, item &craft, time_point now,
                                       const item_location &loc, bool report_shortfall = true );
bool consume_step_tool_targets( Character &char_self, item &craft,
                                const std::vector < int > &targets, const tripoint_bub_ms &origin, int radius, bool pin_to_map,
                                bool report_shortfall = true );
bool verify_step_tools( Character &char_self, item &craft, int step_idx,
                        const tripoint_bub_ms &origin, int radius, bool pin_to_map, bool report_shortfall = true );
void consume_tools( Character &char_self, const comp_selection < tool_comp > &tool, int batch );
void consume_tools( Character &char_self, map &m, const comp_selection < tool_comp > &tool,
                    int batch, const tripoint_bub_ms &origin = tripoint_bub_ms::zero, int radius = pickup_range,
                    basecamp *bcp = nullptr );
void consume_tools( Character &char_self, map &m, const comp_selection < tool_comp > &tool,
                    int batch, const std::vector < tripoint_bub_ms > &reachable_pts = {},   basecamp *bcp = nullptr );
void consume_tools( Character &char_self, const std::vector < tool_comp > &tools, int batch = 1 );
bool has_morale_to_craft( const Character &char_self );
void forget_recipe( Character &char_self, const recipe *rec );
bool has_recipe_requirements( const Character &char_self, const recipe &rec );
const recipe_subset &get_learned_recipes( const Character &char_self );
bool can_start_craft( const Character &char_self, const recipe *rec, recipe_filter_flags filter,
                      int batch_size = 1 );
void make_craft( Character &char_self, const recipe_id &id, int batch_size,
                 const std::optional < tripoint_bub_ms > &loc = std::nullopt );
void make_all_craft( Character &char_self, const recipe_id &id, int batch_size,
                     const std::optional < tripoint_bub_ms > &loc );
} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHAR_CRAFTING_OPS_H
