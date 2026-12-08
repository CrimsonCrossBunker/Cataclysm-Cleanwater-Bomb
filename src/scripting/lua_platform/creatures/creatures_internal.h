#pragma once
#ifndef CATA_SRC_SCRIPTING_LUA_PLATFORM_CREATURES_CREATURES_INTERNAL_H
#define CATA_SRC_SCRIPTING_LUA_PLATFORM_CREATURES_CREATURES_INTERNAL_H

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_creatures.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_values.h" // IWYU pragma: export

#include "domains/character/character_attire.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/systems/enum_traits.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
extern "C" {
#include <lua.h> // IWYU pragma: export
}
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/creatures/monster_uid.h" // IWYU pragma: export
#include "domains/character/pimpl.h" // IWYU pragma: export
#include "activities/player_activity.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/systems/value_ptr.h" // IWYU pragma: export
#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <bitset> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <initializer_list> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <list> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <stdexcept> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/character/bodypart.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/combat/damage.h" // IWYU pragma: export
#include "domains/systems/enum_conversions.h" // IWYU pragma: export
#include "domains/combat/explosion.h" // IWYU pragma: export
#include "domains/npc/faction.h" // IWYU pragma: export
#include "domains/items/gun_mode.h" // IWYU pragma: export
#include "sim/world/world_runtime.h" // IWYU pragma: export
#include "sim/world/world_sim_ops.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/itype.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_coords.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_bindings_values.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_items.h" // IWYU pragma: export
#include "domains/systems/magic.h" // IWYU pragma: export
#include "domains/systems/magic_enchantment.h" // IWYU pragma: export
#include "domains/character/martialarts.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/systems/memorial_logger.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/creatures/mongroup.h" // IWYU pragma: export
#include "domains/creatures/monster.h" // IWYU pragma: export
#include "domains/npc/npctalk.h" // IWYU pragma: export
#include "domains/movement/move_mode.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/systems/overmapbuffer.h" // IWYU pragma: export
#include "domains/systems/profession.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "domains/systems/safe_reference.h" // IWYU pragma: export
#include "domains/dialogue/talker_character.h" // IWYU pragma: export
#include "domains/dialogue/talker_topic.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export
#include "domains/vehicles/vpart_position.h" // IWYU pragma: export
#include "domains/worldgen/weather.h" // IWYU pragma: export
#include "domains/systems/widget.h" // IWYU pragma: export
#include "domains/game/viewer.h" // IWYU pragma: export

namespace cata::lua_platform::creatures_service_detail
{

constexpr int default_creature_query_radius = 20;
constexpr int maximum_creature_query_radius = 1000;
constexpr int maximum_creature_count_radius = 1000;
constexpr int default_creature_query_limit = 64;
constexpr int maximum_creature_query_limit = 256;
constexpr int maximum_creature_query_offset = 1000000;
constexpr int default_body_part_snapshot_limit = 32;
constexpr int maximum_body_part_snapshot_limit = 64;
constexpr int maximum_character_adjustment = 1000000;
constexpr int maximum_character_attribute = 1000000;
constexpr int maximum_character_healing = 10000;
constexpr double maximum_character_damage = 1000000.0;
constexpr double maximum_character_damage_multiplier = 1000.0;
constexpr int maximum_character_hit_option = 1000000;
constexpr double maximum_character_part_temperature = 1000000.0;
constexpr std::int64_t maximum_faction_trust_adjustment = 1000000;
constexpr double maximum_combat_number = 1000000.0;
constexpr double maximum_combat_multiplier = 1000.0;
constexpr int maximum_combat_radius = 1000;
constexpr int maximum_combat_noise = 1000000000;
constexpr int maximum_combat_string_bytes = 4096;
constexpr std::size_t maximum_character_message_bytes = 8192;
constexpr std::size_t maximum_training_offers = 256;
constexpr std::size_t maximum_enchantment_value_key_bytes = 256;
constexpr double maximum_enchantment_value_base = 1.0e15;

struct creature_query_options {
    int radius = default_creature_query_radius;
    int limit = default_creature_query_limit;
    int offset = 0;
    bool visible_only = true;
    bool include_avatar = false;
    bool include_hallucinations = false;
    std::string kind = "any";
    std::string attitude = "any";
    std::optional<tripoint_abs_ms> origin;
};

enum class nearby_monster_filter_kind {
    type,
    species,
    group
};

struct character_adjustments {
    int moves = 0;
    int pain = 0;
    int stamina = 0;
    int hunger = 0;
    int thirst = 0;
    int sleepiness = 0;
    int focus = 0;
    int radiation = 0;
    int painkiller = 0;
    int stored_kcal = 0;
    std::int64_t cash = 0;
};

struct character_damage_options {
    std::optional<script_game_id> body_part;
    std::optional<game_handle> source;
    double armor_penetration = 0.0;
    double armor_penetration_multiplier = 1.0;
    double damage_multiplier = 1.0;
    int min_hit = -1;
    int max_hit = -1;
    int hit_roll = 0;
    bool can_attack_high = true;
};

enum class spell_caster_kind {
    character,
    monster
};


creature_query_options read_query_options(
    const sol::optional<sol::table> &requested );

using detail::creature_kind;

game_handle make_creature_handle(
    Creature &creature, const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table snapshot_creature(
    sol::state_view lua, const Creature &creature,
    const Creature *observer = nullptr,
    const ccb::sim::WorldRuntime *world = nullptr );

sol::table creature_snapshot_result(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table creature_has_species(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table creature_has_flag(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table creature_has_flag_text(
    sol::this_state lua, const game_handle &handle, const std::string &flag,
    const game_handle_runtime &runtime_generation, std::size_t world_generation );

sol::table creature_has_body_type(
    sol::this_state lua, const game_handle &handle,
    const std::string &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table creature_line_of_sight(
    sol::this_state lua, const game_handle &observer_handle,
    const game_handle &target_handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table visible_monsters_by_direction(
    sol::this_state lua, const game_handle &observer_handle,
    const std::string &requested_direction,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table nearby_creatures(
    sol::this_state lua, const game_handle &observer_handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table creature_at(
    sol::this_state lua, const script_tripoint_coord &position,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation, bool allow_hallucination );

sol::table monsters_seeing_position(
    sol::this_state lua, const script_tripoint_coord &position, int radius,
    const game_handle_runtime &runtime_generation, std::size_t world_generation );

sol::table count_nearby_characters(
    sol::this_state lua, const script_tripoint_coord &origin,
    const sol::optional<game_handle> &requested_observer,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table nearby_monsters(
    sol::this_state lua, const script_tripoint_coord &origin, int radius,
    const sol::optional<sol::table> &requested_ids,
    const game_handle_runtime &runtime_generation, std::size_t world_generation );

sol::table count_nearby_monsters(
    sol::this_state lua, const ccb::sim::WorldRuntime *world,
    const script_tripoint_coord &origin,
    const sol::optional<sol::table> &requested_ids,
    const sol::optional<sol::table> &requested_options,
    nearby_monster_filter_kind kind );

sol::table character_can_see_location(
    sol::this_state lua, const game_handle &observer_handle,
    const script_tripoint_coord &requested_position,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table nearby_characters(
    sol::this_state lua, const game_handle &observer_handle,
    const sol::optional<sol::table> &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

bool character_has_profession(
    const Character &character, const profession_id &requested );

bool character_is_alive_value( const Character &character,
                               const ccb::sim::WorldRuntime *world );

bool character_is_underwater_value( const Character &character,
                                    const ccb::sim::WorldRuntime *world );

sol::table character_boolean_query(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation,
    bool ( *predicate )( const Character &, const ccb::sim::WorldRuntime * ) );

void require_id_kind( const script_game_id &id, const std::string &kind,
                      const std::string &api_name );

bodypart_id character_body_part(
    const Character &character, const script_game_id &requested,
    const std::string &api_name, bool native_fallback = false );

sol::table character_has_part_temperature(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &body_part, double minimum,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_armor(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_damage_type,
    const script_game_id &requested_body_part,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_coverage(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_body_part,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_limb_score(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_score,
    const sol::optional<std::string> &requested_body_part_type,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_consumption_count(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<script_game_id> &requested_item,
    const sol::optional<script_time_duration> &requested_window,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_enchantment_value(
    sol::this_state lua, const game_handle &handle,
    const std::string &key, const sol::optional<double> &requested_base,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_character_hp(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_body_part, int requested_hp,
    bool native_fallback,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_hp_group(
    sol::this_state lua, const game_handle &handle,
    const std::string &group,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_character_hp_group(
    sol::this_state lua, const game_handle &handle,
    const std::string &group, int requested_hp,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

character_adjustments read_character_adjustments(
    const sol::table &requested );

sol::table adjust_character(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table heal_character(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &body_part, int amount,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table pick_character_body_part(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation,
    bool interactive );

character_damage_options read_character_damage_options(
    const sol::optional<sol::table> &requested,
    const std::string &api_name = "services.characters.damage",
    bool allow_source = false );

bodypart_id creature_body_part(
    const Creature &creature, const script_game_id &requested,
    const std::string &api_name );

sol::table damage_character(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_damage_type, double amount,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table damage_creature(
    sol::this_state lua, const game_handle &target_handle,
    const script_game_id &requested_damage_type, double amount,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table heal_creature(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_body_part, int amount,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table add_character_faction_trust(
    sol::this_state lua, const game_handle &handle,
    std::int64_t amount,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_character_faction_relationship(
    sol::this_state lua, const game_handle &source_handle,
    const game_handle &target_handle, const std::string &relationship,
    bool enabled, const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_character_movement_mode(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_mode,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

bool combat_option_present( const sol::object &value );

sol::object combat_option( const sol::table &options, std::string_view name );

void reject_unknown_combat_options(
    const sol::table &options, std::string_view api_name,
    std::initializer_list<std::string_view> allowed );

double combat_number_option(
    const sol::object &value, std::string_view api_name,
    std::string_view name, double fallback, double minimum, double maximum );

int combat_integer_option(
    const sol::object &value, std::string_view api_name,
    std::string_view name, int fallback, int minimum, int maximum );

bool combat_boolean_option(
    const sol::object &value, std::string_view api_name,
    std::string_view name, bool fallback );

script_tripoint_coord combat_coordinate_option(
    const sol::object &value, std::string_view api_name, std::string_view name );

tripoint_bub_ms combat_bub_position( const ccb::sim::WorldRuntime *world,
                                     const script_tripoint_coord &coordinate );

std::vector<matec_id> read_technique_blacklist_impl(
    const sol::object &value, std::string_view api_name );

sol::table attack_character(
    sol::this_state lua, const game_handle &attacker_handle,
    const game_handle &target_handle, const std::string &technique,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table choose_character_technique(
    sol::this_state lua, const game_handle &attacker_handle,
    const game_handle &target_handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table ranged_attack_character(
    sol::this_state lua, const game_handle &attacker_handle,
    const game_handle &target_handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table knockback_character(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table explosion_character(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table emit_character(
    sol::this_state lua, const game_handle &handle,
    const std::string &emission, const sol::optional<double> &requested_chance,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table cast_spell_from_handle(
    sol::this_state lua, const game_handle &handle,
    const script_game_id &requested_spell,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation,
    spell_caster_kind caster_kind );

sol::table die_character(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table die_monster(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<sol::table> &requested_options,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table prevent_death_character(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table recalculate_character_enchantments(
    sol::this_state lua, const game_handle &handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_demographic_state(
    sol::state_view lua, const Character &character );

sol::table set_character_demographics(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_attribute_state(
    sol::state_view lua, const Character &character );

sol::table change_character_attributes(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested, bool relative,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table change_character_kill_xp(
    sol::this_state lua, const game_handle &handle,
    std::int64_t requested, bool relative,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_temperature_state(
    sol::state_view lua, const Character &character );

int body_part_limit( const sol::optional<int> &requested );

sol::table character_body_parts(
    sol::state_view lua, const Character &character, int limit );

sol::table character_snapshot_result(
    sol::this_state lua, const game_handle &handle,
    const sol::optional<int> &requested_body_part_limit,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_by_id(
    sol::this_state lua, std::int64_t id,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table character_training_offers(
    sol::this_state lua, const game_handle &trainer_handle,
    const game_handle &student_handle,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table change_monster_disposition(
    sol::this_state lua, const game_handle &handle,
    const sol::table &requested, bool relative,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table set_monster_friendly(
    sol::this_state lua, const game_handle &handle,
    bool friendly,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

sol::table configure_monster_summon(
    sol::this_state lua, const game_handle &handle,
    const script_time_duration &lifespan,
    const sol::optional<game_handle> &summoner_handle,
    const sol::optional<bool> &temporary_drop_items,
    const game_handle_runtime &runtime_generation,
    std::size_t world_generation );

void register_creatures_and_monsters_services(
    sol::table &services,
    sol::state_view lua,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

void register_character_query_services(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );

void register_character_combat_state_services(
    sol::table &characters,
    const std::function<game_handle_runtime()> &current_runtime_generation,
    const std::function<std::size_t()> &current_world_generation,
    const std::function<void()> &require_read,
    const std::function<void()> &require_write );


} // namespace cata::lua_platform::creatures_service_detail

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_SCRIPTING_LUA_PLATFORM_CREATURES_CREATURES_INTERNAL_H
