#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_ITEMS_ITEMS_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_ITEMS_ITEMS_INTERNAL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "domains/creatures/creature.h" // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_items.h" // IWYU pragma: export

#include "domains/systems/cached_options.h" // IWYU pragma: export
#include "domains/character/character_attire.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/items/item_uid.h" // IWYU pragma: export
#include <sim/world/world_runtime.h> // IWYU pragma: export
#include "domains/systems/translations.h" // IWYU pragma: export
#include "domains/vehicles/vpart_position.h" // IWYU pragma: export

#include "scripting/lua_platform/lua_platform_values.h" // IWYU pragma: export

extern "C" {
#include <lua.h> // IWYU pragma: export
}
#include "domains/map/map_selector.h" // IWYU pragma: export
#include "domains/character/pimpl.h" // IWYU pragma: export
#include "domains/items/pocket_type.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/character/stomach.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/value_ptr.h" // IWYU pragma: export
#include "domains/vehicles/veh_type.h" // IWYU pragma: export
#include "domains/items/visitable.h" // IWYU pragma: export
#include <algorithm> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <exception> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <iterator> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <list> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <sstream> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <type_traits> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/camp/basecamp.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_utility.h" // IWYU pragma: export
#include "domains/systems/catacharset.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/combat/damage.h" // IWYU pragma: export
#include "domains/npc/faction.h" // IWYU pragma: export
#include "domains/items/flag.h" // IWYU pragma: export
#include "domains/systems/flexbuffer_json.h" // IWYU pragma: export
#include "domains/items/game_inventory.h" // IWYU pragma: export
#include "domains/items/inventory.h" // IWYU pragma: export
#include "domains/crafting/temp_crafting_inventory.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/item_category.h" // IWYU pragma: export
#include "domains/items/item_contents.h" // IWYU pragma: export
#include "domains/items/item_group.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/items/item_pocket.h" // IWYU pragma: export
#include "domains/items/itype.h" // IWYU pragma: export
#include "domains/systems/json.h" // IWYU pragma: export
#include "domains/systems/json_loader.h" // IWYU pragma: export
#include "domains/map/line.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_world.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/systems/math_parser_diag_value.h" // IWYU pragma: export
#include "domains/systems/output_text.h" // IWYU pragma: export
#include "domains/crafting/requirements.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/dialogue/talker.h" // IWYU pragma: export
#include "domains/dialogue/talker_character.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

static const flag_id json_flag_ONE_PER_LAYER( "ONE_PER_LAYER" );

struct bionic;

namespace cata::lua_platform::items_service_detail
{

constexpr int default_item_relation_limit = 64;
constexpr int maximum_item_relation_limit = 256;
constexpr int maximum_item_text_width = 8192;
constexpr int maximum_item_charges = 1000000000;
constexpr int maximum_item_burnt = 1000000000;
constexpr double maximum_item_relative_rot = 1000000.0;
constexpr std::size_t maximum_item_method_bytes = 256;
constexpr std::size_t maximum_item_var_key_bytes = 128;
constexpr std::size_t maximum_item_var_string_bytes = 4096;
constexpr double maximum_item_var_number = 1.0e15;
constexpr int maximum_inventory_give_instances = 100;
constexpr int maximum_inventory_resource_quantity = 1000000000;
constexpr std::size_t maximum_inventory_sum_entries = 128;
constexpr std::size_t maximum_spawn_rate_updates = 256;
constexpr double maximum_item_category_spawn_rate = 1000000.0;
constexpr std::size_t maximum_inventory_spawn_flags = 128;
constexpr std::size_t maximum_inventory_group_items = 256;
constexpr std::size_t maximum_inventory_selection_items = 512;
constexpr std::size_t maximum_inventory_selection_title_bytes = 512;
constexpr int default_item_page_size = 64;
constexpr int maximum_item_page_size = 256;
constexpr int default_item_page_depth = 8;
constexpr int maximum_item_page_depth = 64;
constexpr std::size_t maximum_item_page_nodes = 1024;
constexpr std::size_t maximum_item_page_cursors = 1024;

enum class item_holder_kind : std::uint8_t {
    character,
    map_tile,
    container_pocket,
    vehicle_cargo,
};

struct item_holder_descriptor {
    item_holder_kind kind = item_holder_kind::character;
    std::string slot;
    std::optional<game_handle> character;
    std::optional<game_handle> container;
    std::optional<game_handle> vehicle;
    std::optional<game_handle> part;
    std::optional<map_tile_token> tile;
    int pocket_index = -1;
    int part_index = -1;
};

struct resolved_item_holder {
    item_holder_descriptor descriptor;
    Character *character = nullptr;
    item *container = nullptr;
    item_pocket *pocket = nullptr;
    ::vehicle *vehicle = nullptr;
    vehicle_part *part = nullptr;
    item *target = nullptr;
    std::optional<item_location> location;
};

struct item_page_options {
    int page_size = default_item_page_size;
    int max_depth = default_item_page_depth;
    bool recursive = true;
};

struct item_query_entry {
    item *value = nullptr;
    item *parent = nullptr;
    int pocket_index = -1;
    int depth = 0;
    std::vector<int> path;
};

struct item_query_root {
    resolved_item_holder holder;
    std::vector<item *> roots;
};

struct item_query_cursor_state {
    item_holder_descriptor holder;
    item_page_options options;
    game_handle_runtime runtime;
    std::size_t world_generation = 0;
    std::uint64_t mutation_epoch = 0;
    std::vector<int> next_path;
    std::optional<game_handle> next_item;
    std::set<std::int64_t> seen_item_uids;
    bool depth_limited = false;
};

enum class equipment_operation : std::uint8_t {
    wield,
    wear,
    unequip,
};

struct equipment_escrow_item {
    Character *source_character = nullptr;
    Character *destination_character = nullptr;
    item *source_item = nullptr;
    item *destination_item = nullptr;
    std::int64_t source_uid = 0;
    std::string source_slot;
    item value;
    bool extracted = false;
    bool inserted = false;
};

struct equipment_transaction_state {
    equipment_operation operation = equipment_operation::unequip;
    Character *actor = nullptr;
    item *equipped_item = nullptr;
    item_holder_descriptor source_holder;
    item_holder_descriptor destination_holder;
    resolved_item_holder destination;
    equipment_escrow_item requested;
    std::vector<equipment_escrow_item> displaced;
};


sol::table snapshot_item(
    sol::state_view lua, const item &entry,
    int relation_limit,
    const ccb::sim::WorldRuntime *world = nullptr );

std::int64_t integer_option(
    const sol::object &value, const std::string &name,
    const std::string &api_name );

bool boolean_option(
    const sol::object &value, const std::string &name,
    const std::string &api_name );

game_handle make_character_holder_handle(
    Character &character, const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

game_handle make_character_item_handle(
    Character &character, item &entry, std::string_view scope,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

game_handle_locator map_item_locator( const map_tile_token &tile );

std::string_view item_holder_kind_name( item_holder_kind kind );

item_holder_descriptor character_item_holder_descriptor(
    Character &character, item &entry, item *known_parent,
    int known_pocket_index,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table item_holder_to_lua(
    sol::state_view lua, const item_holder_descriptor &holder );

item_holder_descriptor read_item_holder_descriptor(
    const sol::table &requested, std::string_view api_name );

std::optional<item_location> exact_character_item_location(
    Character &character, item *target );

std::optional<game_handle_error> resolve_item_holder(
    const item_holder_descriptor &descriptor,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation,
    item *target, resolved_item_holder &result );

item_page_options read_item_page_options(
    const sol::optional<sol::table> &requested );

std::optional<game_handle_error> build_item_query_root(
    const item_holder_descriptor &descriptor,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation,
    item_query_root &result );

bool resolve_query_path(
    const item_query_root &root, const std::vector<int> &path,
    item_query_entry &result, bool &invalid );

bool query_path_contains_item(
    const item_query_root &root, const std::vector<int> &path,
    const item *wanted );

bool query_path_contains_pocket(
    const item_query_root &root, const std::vector<int> &path,
    const item_pocket *wanted );

bool first_query_child_path(
    const item_query_root &root, const std::vector<int> &path,
    const item_page_options &options, std::vector<int> &child_path,
    bool &depth_limited, std::string &diagnostic );

bool next_query_path(
    const item_query_root &root, const std::vector<int> &current_path,
    const item_page_options &options, std::vector<int> &next_path,
    bool &depth_limited, std::string &diagnostic );

game_handle make_query_item_handle(
    const item_query_root &root, const item_query_entry &entry,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

item_holder_descriptor query_entry_holder(
    const item_query_root &root, const item_query_entry &entry,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table item_query_entry_to_lua(
    sol::state_view lua, const item_query_root &root,
    const item_query_entry &entry,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

bool same_item_page_options(
    const item_page_options &lhs, const item_page_options &rhs );

bool same_query_holder_descriptor(
    const item_holder_descriptor &lhs,
    const item_holder_descriptor &rhs );

sol::table items_on_map(
    sol::this_state lua, const script_tripoint_coord &center,
    std::int64_t minimum, std::int64_t maximum,
    const game_handle_runtime &runtime_generation, std::size_t world_generation );

sol::table item_page(
    sol::this_state lua, const sol::table &holder_table,
    const sol::optional<sol::table> &requested_options,
    const sol::optional<sol::table> &requested_continuation,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

std::string bounded_item_text( const std::string &text );

sol::table item_snapshot_result(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_relation_limit,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

void require_id_kind(
    const script_game_id &id, const std::string &kind,
    const std::string &api_name );

int item_type_food_fun( const script_game_id &requested_id );

sol::table possible_items_from_group(
    sol::this_state lua, const script_game_id &requested_group,
    const sol::optional<sol::table> &options );

sol::table modify_item_battery_charges(
    sol::this_state lua, const game_handle &handle, std::int64_t delta,
    const game_handle_runtime &runtime_generation, std::size_t world_generation );

sol::table update_item(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation,
    const time_point &now );

sol::table item_melee_damage(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_damage_type,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table item_gun_damage(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_damage_type,
    const sol::optional<bool> &requested_with_ammo,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table item_quality(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_quality,
    const sol::optional<bool> &requested_strict,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table transform_item(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &target,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table get_item_category_spawn_rate(
    sol::this_state lua, const script_game_id &id );

sol::table set_item_category_spawn_rate(
    sol::this_state lua, const script_game_id &id,
    double requested_rate );

sol::table set_item_category_spawn_rates(
    sol::this_state lua, const sol::table &requested );

sol::table get_item_var(
    sol::this_state lua, const game_handle &handle,
    std::string_view key,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_item_var(
    sol::this_state lua, const game_handle &handle,
    const std::string &key, const sol::object &value,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table erase_item_var(
    sol::this_state lua, const game_handle &handle,
    const std::string &key,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table item_has_flag(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_flag,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table item_ammo_sufficient(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle &character_handle,
    const sol::optional<std::string> &method,
    int quantity,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table item_has_ammo(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle &character_handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_item_flag(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_flag, bool enabled,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table activate_item(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle &character_handle, const std::string &method,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_item_fault(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &fault,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_random_item_fault(
    sol::this_state lua, const game_handle &handle,
    const std::string &fault_type,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table item_has_technique(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &technique,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_item_technique(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &technique, bool enabled,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_item_owner(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle &owner_handle, bool remember_previous,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table clear_item_owner(
    sol::this_state lua, const game_handle &item_handle,
    bool remember_previous,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table clear_item_old_owner(
    sol::this_state lua, const game_handle &item_handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_item_to_lua(
    sol::state_view lua, Character &character, item &entry,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table choose_inventory_item(
    sol::this_state lua,
    const game_handle &character_handle,
    const sol::table &requested_candidates,
    const sol::optional<std::string> &requested_title,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table choose_inventory_items(
    sol::this_state lua,
    const game_handle &character_handle,
    const sol::table &requested_candidates,
    const sol::optional<std::string> &requested_title,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table choose_map_inventory_items(
    sol::this_state lua,
    const game_handle &character_handle,
    const sol::table &requested_candidates,
    const sol::optional<sol::table> &requested_options,
    bool multiple,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_resources(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, std::int64_t quantity,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_has_items(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, std::int64_t count,
    std::int64_t charges,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_has_items_sum(
    sol::this_state lua, const game_handle &character_handle,
    const sol::table &requested_entries,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_has_software(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &software,
    const sol::optional<std::int64_t> &minimum_charges,
    const sol::optional<script_game_id> &device,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_has_worn_flag(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &flag,
    const sol::optional<script_game_id> &body_part,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_is_wearing(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &item_id,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_has_item_flag(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &flag,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_has_item_type_flag(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &flag,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_category_count(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &category,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_item_radiation(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &flag,
    const sol::optional<std::string> &requested_aggregate,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_wielded_matches(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &criterion,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_has_stolen_from(
    sol::this_state lua, const game_handle &holder_handle,
    const game_handle &owner_handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table inventory_weapon_state(
    sol::this_state lua, const game_handle &character_handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table receive_inventory_items(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, std::int64_t quantity,
    bool group, const sol::optional<sol::table> &options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table give_inventory_items(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, std::int64_t quantity,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table give_inventory_item_group(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &group,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table consume_inventory_items(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, std::int64_t requested_count,
    std::int64_t requested_charges,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table consume_inventory_by_type(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type, std::int64_t requested_count,
    std::int64_t requested_charges,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table remove_inventory_items_by_type(
    sol::this_state lua, const game_handle &character_handle,
    const script_game_id &type,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table hand_in_inventory_items(
    sol::this_state lua, const game_handle &character_handle,
    const game_handle &recipient_handle,
    const script_game_id &type, std::int64_t requested_count,
    std::int64_t requested_charges,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table transfer_inventory_items_by_type(
    sol::this_state lua, const game_handle &character_handle,
    const game_handle &recipient_handle, const script_game_id &type,
    std::int64_t requested_count,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table consume_inventory_sum(
    sol::this_state lua, const game_handle &character_handle,
    const sol::table &requested_entries,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table consume_dialogue_inventory_sum(
    sol::this_state lua, const sol::optional<game_handle> &alpha_handle,
    const sol::optional<game_handle> &beta_handle,
    const std::string &participant, const sol::table &requested_entries,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table transfer_item(
    sol::this_state lua, const game_handle &item_handle,
    const sol::table &source_holder_table,
    const sol::table &destination_holder_table,
    const sol::optional<std::int64_t> &requested_quantity,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

std::string_view equipment_operation_name( equipment_operation operation );

std::optional<game_handle_error> require_equipment_character_holder(
    const sol::table &requested, std::string_view api_name,
    bool allow_equipment_slots, item_holder_descriptor &descriptor );

std::optional<game_handle_error> require_equipment_character_identity(
    const game_handle &handle, const Character &character,
    std::string_view description );

std::optional<game_handle_error> equipment_item_charges_error(
    const item &value, std::string_view description );

std::optional<game_handle_error> equipment_destination_preflight(
    const resolved_item_holder &destination, const item &value,
    const std::set<const item *> &ignored_items );

std::optional<game_handle_error> insert_equipment_item_into_inventory(
    Character &destination, item &value, item *&inserted );

bool remove_equipment_destination_item( equipment_escrow_item &entry );

bool restore_equipment_source( equipment_escrow_item &entry );

bool rollback_equipment_transaction( equipment_transaction_state &state );

bool equipment_worn_item_conflicts(
    const Character &actor, const item &incoming, const item &existing );

sol::table perform_equipment_transaction(
    sol::this_state lua, const game_handle &actor_handle,
    const game_handle &item_handle, const sol::table *source_holder,
    const sol::table &destination_holder, equipment_operation operation,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table equipment_stow_current_weapon(
    sol::this_state lua, const game_handle &actor_handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

void register_item_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write,
    const std::function<time_point()> &current_time );

void register_inventory_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_item_write );

void register_equipment_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_item_write );


template<typename Predicate>
sol::table inventory_matching_items(
    sol::this_state lua, const game_handle &handle, const Predicate &matches_item, const bool shuffle,
    const game_handle_runtime &runtime_generation, const std::size_t world_generation )
{
    sol::state_view state( lua );
    std::optional<game_handle_error> error;
    Character *character = resolve_exact_character( handle, runtime_generation, world_generation,
        error );
    if( character == nullptr ) {
        return make_game_error_result( state, *error );
    }

    std::vector<item_location> matches = character->all_items_loc();
    matches.erase( std::remove_if( matches.begin(),
    matches.end(), [&]( const item_location & location ) {
        return !location || !matches_item( *character, *location );
    } ), matches.end() );
    if( shuffle && !matches.empty() ) {
        std::shuffle( matches.begin(), matches.end(),
                      ccb::sim::random::engine( ( character != nullptr ? character->world() : nullptr ) ) );
    }

    const tripoint_abs_ms position = character->pos_abs();
    sol::table value = state.create_table();
    for( std::size_t i = 0; i < matches.size(); ++i ) {
        item &entry = *matches[i];
        game_handle_locator locator;
        locator.scope = "character_carried";
        locator.stable_id = entry.uid().get_value();
        locator.x = position.x();
        locator.y = position.y();
        locator.z = position.z();
        value[i + 1] = game_handle::from_item( entry, std::move( locator ), runtime_generation,
                                               world_generation );
    }
    return make_game_value_result( state, sol::make_object( state, std::move( value ) ) );
}

} // namespace cata::lua_platform::items_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_ITEMS_ITEMS_INTERNAL_H
