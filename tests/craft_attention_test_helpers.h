#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "activities/activity_item_handling.h"
#include "avatar.h"
#include "domains/character/bionics.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/map/clzones.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/items/inventory.h"
#include "item.h"
#include "domains/items/item_components.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_wakeup.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "map_helpers_tests.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"


namespace craft_attention_test
{

inline const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );


inline const bionic_id test_bio_reserve_toggled_pseudo( "test_bio_reserve_toggled_pseudo" );

inline const bionic_id test_bio_reserve_two_pseudo( "test_bio_reserve_two_pseudo" );

inline const bionic_id test_bio_reserve_weapon( "test_bio_reserve_weapon" );


inline const construction_str_id
construction_test_constr_pit_shallow( "test_constr_pit_shallow" );


inline const field_type_str_id field_fd_fire( "fd_fire" );


inline const furn_str_id furn_f_plant_harvest( "f_plant_harvest" );

inline const furn_str_id furn_f_plant_seed( "f_plant_seed" );

inline const furn_str_id furn_f_standing_tank( "f_standing_tank" );

inline const furn_str_id furn_test_f_reserve_charged( "test_f_reserve_charged" );

inline const furn_str_id furn_test_f_reserve_qual( "test_f_reserve_qual" );


inline const itype_id itype_2x4( "2x4" );

inline const itype_id itype_M24( "M24" );

inline const itype_id itype_backpack( "backpack" );

inline const itype_id itype_bat( "bat" );

inline const itype_id itype_battery( "battery" );

inline const itype_id itype_canteen( "canteen" );

inline const itype_id itype_cudgel( "cudgel" );

inline const itype_id itype_debug_backpack( "debug_backpack" );

inline const itype_id itype_fertilizer( "fertilizer" );

inline const itype_id itype_fire( "fire" );

inline const itype_id itype_hammer( "hammer" );

inline const itype_id itype_leather_belt( "leather_belt" );

inline const itype_id itype_microwave( "microwave" );

inline const itype_id itype_mop( "mop" );

inline const itype_id itype_pot( "pot" );

inline const itype_id itype_seed_hops( "seed_hops" );

inline const itype_id itype_sickle( "sickle" );

inline const itype_id itype_soldering_iron_portable( "soldering_iron_portable" );

inline const itype_id itype_test_reserve_bionic_powered_tool(
    "test_reserve_bionic_powered_tool" );

inline const itype_id itype_test_reserve_bionic_rod( "test_reserve_bionic_rod" );

inline const itype_id itype_test_reserve_bionic_tool_1( "test_reserve_bionic_tool_1" );

inline const itype_id itype_test_reserve_bolted_powered_tool(
    "test_reserve_bolted_powered_tool" );

inline const itype_id itype_test_reserve_cabled_tool( "test_reserve_cabled_tool" );

inline const itype_id itype_test_reserve_charge_stack( "test_reserve_charge_stack" );

inline const itype_id itype_test_reserve_charged_tool( "test_reserve_charged_tool" );

inline const itype_id itype_test_reserve_liquid( "test_reserve_liquid" );

inline const itype_id itype_test_reserve_multitool_ab( "test_reserve_multitool_ab" );

inline const itype_id itype_test_reserve_multitool_ab_charged(
    "test_reserve_multitool_ab_charged" );

inline const itype_id itype_test_reserve_pseudo_kiln_b( "test_reserve_pseudo_kiln_b" );

inline const itype_id itype_test_reserve_pseudo_kiln_charged(
    "test_reserve_pseudo_kiln_charged" );

inline const itype_id itype_test_reserve_tool_a( "test_reserve_tool_a" );

inline const itype_id itype_test_reserve_tool_a_good( "test_reserve_tool_a_good" );

inline const itype_id itype_test_reserve_tool_b( "test_reserve_tool_b" );

inline const itype_id itype_test_vitfood( "test_vitfood" );

inline const itype_id itype_water( "water" );

inline const itype_id itype_water_clean( "water_clean" );

inline const itype_id itype_welder( "welder" );


inline const quality_id qual_BOIL( "BOIL" );

inline const quality_id qual_DIG( "DIG" );

inline const quality_id qual_TEST_RESERVE_A( "TEST_RESERVE_A" );

inline const quality_id qual_TEST_RESERVE_B( "TEST_RESERVE_B" );


inline const recipe_id recipe_cudgel_test_charged_fast_stepless(
    "cudgel_test_charged_fast_stepless" );

inline const recipe_id recipe_cudgel_test_consecutive_unattended(
    "cudgel_test_consecutive_unattended" );

inline const recipe_id recipe_cudgel_test_first_step_unattended(
    "cudgel_test_first_step_unattended" );

inline const recipe_id recipe_cudgel_test_only_unattended(
    "cudgel_test_only_unattended" );

inline const recipe_id recipe_cudgel_test_root_unattended(
    "cudgel_test_root_unattended" );

inline const recipe_id recipe_cudgel_test_steps_basic(
    "cudgel_test_steps_basic" );

inline const recipe_id recipe_cudgel_test_steps_charged(
    "cudgel_test_steps_charged" );

inline const recipe_id recipe_cudgel_test_steps_two_tools(
    "cudgel_test_steps_two_tools" );

inline const recipe_id recipe_cudgel_test_timeout_recipe(
    "cudgel_test_timeout_recipe" );

inline const recipe_id recipe_cudgel_test_unattended_charged(
    "cudgel_test_unattended_charged" );

inline const recipe_id recipe_cudgel_test_unattended_charged_big(
    "cudgel_test_unattended_charged_big" );

inline const recipe_id recipe_cudgel_test_unattended_fire_tool(
    "cudgel_test_unattended_fire_tool" );

inline const recipe_id recipe_cudgel_test_unattended_furn_qual(
    "cudgel_test_unattended_furn_qual" );

inline const recipe_id recipe_cudgel_test_unattended_intrinsic_tool(
    "cudgel_test_unattended_intrinsic_tool" );

inline const recipe_id recipe_cudgel_test_unattended_liquid_reuse(
    "cudgel_test_unattended_liquid_reuse" );

inline const recipe_id recipe_cudgel_test_unattended_powered_qual(
    "cudgel_test_unattended_powered_qual" );

inline const recipe_id recipe_cudgel_test_unattended_presence_or(
    "cudgel_test_unattended_presence_or" );

inline const recipe_id recipe_cudgel_test_unattended_presence_tool(
    "cudgel_test_unattended_presence_tool" );

inline const recipe_id recipe_cudgel_test_unattended_qual_and_charges(
    "cudgel_test_unattended_qual_and_charges" );

inline const recipe_id recipe_cudgel_test_unattended_qual_or_counts(
    "cudgel_test_unattended_qual_or_counts" );

inline const recipe_id recipe_cudgel_test_unattended_qual_or_wide_first(
    "cudgel_test_unattended_qual_or_wide_first" );

inline const recipe_id recipe_cudgel_test_unattended_root_presence(
    "cudgel_test_unattended_root_presence" );

inline const recipe_id recipe_cudgel_test_unattended_simple(
    "cudgel_test_unattended_simple" );

inline const recipe_id recipe_cudgel_test_unattended_three_of_a(
    "cudgel_test_unattended_three_of_a" );

inline const recipe_id recipe_cudgel_test_unattended_three_of_a_four_of_b(
    "cudgel_test_unattended_three_of_a_four_of_b" );

inline const recipe_id recipe_cudgel_test_unattended_tree_qual(
    "cudgel_test_unattended_tree_qual" );

inline const recipe_id recipe_cudgel_test_unattended_two_groups_of_a(
    "cudgel_test_unattended_two_groups_of_a" );

inline const recipe_id recipe_cudgel_test_unattended_two_of_a(
    "cudgel_test_unattended_two_of_a" );

inline const recipe_id recipe_cudgel_test_unattended_two_qualities(
    "cudgel_test_unattended_two_qualities" );

inline const recipe_id recipe_cudgel_test_unattended_with_qual(
    "cudgel_test_unattended_with_qual" );

inline const recipe_id recipe_water_clean_test_unattended_boil(
    "water_clean_test_unattended_boil" );

inline const recipe_id recipe_water_clean_test_unattended_liquid(
    "water_clean_test_unattended_liquid" );


inline const requirement_id requirement_data_test_reserve_vehicle_weld(
    "test_reserve_vehicle_weld" );


inline const ter_str_id ter_t_dirt( "t_dirt" );

inline const ter_str_id ter_t_door_c( "t_door_c" );

inline const ter_str_id ter_t_door_locked( "t_door_locked" );

inline const ter_str_id ter_t_greenhouse_tilled( "t_greenhouse_tilled" );

inline const ter_str_id ter_t_tree( "t_tree" );

inline const ter_str_id ter_t_wall( "t_wall" );

inline const ter_str_id ter_t_water_sh( "t_water_sh" );


inline const trait_id trait_BURROW( "BURROW" );

inline const trait_id trait_BURROWLARGE( "BURROWLARGE" );

inline const trait_id trait_TEST_RESERVE_QUALITIES( "TEST_RESERVE_QUALITIES" );

inline const trait_id trait_TEST_RESERVE_QUALITIES_2( "TEST_RESERVE_QUALITIES_2" );


inline const vpart_id vpart_frame( "frame" );

inline const vpart_id vpart_small_storage_battery( "small_storage_battery" );

inline const vpart_id vpart_tank( "tank" );

inline const vpart_id vpart_test_vp_reserve_qual( "test_vp_reserve_qual" );

inline const vpart_id vpart_test_vp_reserve_welder( "test_vp_reserve_welder" );

inline const vpart_id vpart_test_vp_reserve_welder_b( "test_vp_reserve_welder_b" );

inline const vpart_id vpart_water_faucet( "water_faucet" );


inline const vproto_id vehicle_prototype_none( "none" );

inline const vproto_id vehicle_prototype_test_shopping_cart( "test_shopping_cart" );


inline const zone_type_id zone_type_FARM_PLOT( "FARM_PLOT" );


inline step_tool_alloc fire_presence_alloc()
{
    step_tool_alloc alloc;
    alloc.sel.use_from = usage_from::map;
    alloc.sel.comp.type = itype_fire;
    alloc.sel.comp.count = -1;
    return alloc;
}


inline craft_reservation_index::record make_item_record( const int64_t owner_token,
        const int64_t item_uid, const time_point expires_at )
{
    craft_reservation_index::record rec;
    rec.craft_uid = owner_token;
    rec.provider_item_uids.push_back( item_uid );
    rec.expires_at = expires_at;
    return rec;
}

} // namespace craft_attention_test
