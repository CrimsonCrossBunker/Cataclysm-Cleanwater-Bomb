#pragma once
#ifndef CATA_SRC_LUA_PLATFORM_RUNTIME_INTERNAL_H
#define CATA_SRC_LUA_PLATFORM_RUNTIME_INTERNAL_H

#include "scripting/lua_platform/lua_platform_runtime.h" // IWYU pragma: export

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <filesystem> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <random> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/character/character_id.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_handle.h" // IWYU pragma: export
#include "scripting/lua_platform/lua_platform_state.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/worldgen/mod_tileset.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export

class Character;
class const_talker;
class mission;
class spell;
struct const_dialogue;
struct dialogue;
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{

class HookRegistry;

struct handler_definition {
    int payload_version = 1;
    sol::protected_function callback;
};

struct task_payload_migration {
    int target_version = 1;
    sol::protected_function callback;
};

enum class persistent_task_participant_kind : int {
    character,
    item,
    monster,
    vehicle
};

struct persistent_task_participant {
    std::string role;
    persistent_task_participant_kind kind = persistent_task_participant_kind::character;
    std::int64_t stable_id = 0;
    game_handle_locator hint;
    bool pending = false;
};

struct persistent_task {
    std::uint64_t id = 0;
    std::string handler_id;
    std::int64_t due_turn = 0;
    std::int64_t interval_turns = 0;
    std::string owner = "world";
    std::string owner_mod_id;
    std::optional<character_id> state_character_id;
    std::optional<character_id> actor_character_id;
    std::optional<std::int64_t> actor_item_uid;
    std::optional<game_handle_locator> actor_item_hint;
    bool actor_item_pending = false;
    std::optional<std::int64_t> actor_monster_uid;
    std::optional<game_handle_locator> actor_monster_hint;
    bool actor_monster_pending = false;
    std::optional<std::int64_t> actor_vehicle_uid;
    std::optional<game_handle_locator> actor_vehicle_hint;
    bool actor_vehicle_pending = false;
    std::vector<persistent_task_participant> participants;
    int payload_version = 1;
    script_persistent_state payload;
};

inline constexpr std::size_t maximum_tasks_per_mod = 1024;
inline constexpr std::int64_t persistent_item_task_retry_turns = 60LL * 60LL;
inline constexpr std::int64_t persistent_monster_task_retry_turns = 60LL * 60LL;
inline constexpr std::int64_t persistent_vehicle_task_retry_turns = 60LL * 60LL;
inline constexpr std::int64_t persistent_participant_task_retry_turns = 60LL * 60LL;
inline constexpr std::size_t maximum_task_participants = 4;
inline constexpr std::size_t maximum_character_recurring_handlers_per_mod = 1024;
inline constexpr std::int64_t maximum_character_recurrence_turns =
    365LL * 24LL * 60LL * 60LL;
inline constexpr std::size_t maximum_platform_dialogue_topics = 8192;
inline constexpr std::size_t maximum_presentation_text_bytes = 32768;
// uilist indexes and return values use int; there is no separate script quota.
inline constexpr std::size_t maximum_presentation_choices = std::numeric_limits<int>::max();

class runtime : public std::enable_shared_from_this<runtime>
{
    public:
        struct character_recurring_registration {
            std::string effect_handler;
            std::string interval_handler;
            std::string due_variable;
            std::string hook_id;
            std::string deact_key;
            std::optional<std::int64_t> fixed_interval;
            sol::protected_function interval_fn;
            bool avatar_only = false;
        };

        struct declarative_dialogue_topic {
            std::uint64_t registration_id = 0;
            sol::object dynamic_line;
            std::optional<translation> dynamic_line_translation;
            sol::object responses;
            sol::object speaker_effects;
            sol::object repeat_responses;
            bool replace_built_in_responses = true;
            bool insert_before_standard_exits = false;
        };

        struct declarative_dialogue_extension {
            std::uint64_t registration_id = 0;
            std::string id;
            std::string key;
            bool insert_before_standard_exits = false;
            sol::object responses;
            sol::object speaker_effects;
            sol::object repeat_responses;
        };

        struct mapgen_registration {
            std::string handler_id;
            std::vector<std::string> terrain_ids;
            int z_min = std::numeric_limits<int>::min();
            int z_max = std::numeric_limits<int>::max();
            bool primary = false;
        };

        struct declarative_mapgen_palette {
            std::uint64_t registration_id = 0;
            std::vector<std::string> parents;
            std::map<std::string, sol::object> symbols;
        };

        // These fields mirror independently authored mapgen descriptor offsets.
        // NOLINTNEXTLINE(cata-xy)
        struct declarative_mapgen_definition {
            std::uint64_t registration_id = 0;
            std::string id;
            std::vector<std::string> terrain_ids;
            int z_min = std::numeric_limits<int>::min();
            int z_max = std::numeric_limits<int>::max();
            bool primary = true;
            int offset_x = 0;
            int offset_y = 0;
            std::string fill_terrain;
            std::vector<std::vector<std::string>> rows;
            std::vector<std::string> palettes;
            std::map<std::string, sol::object> symbols;
            sol::object before_generate;
            sol::object after_generate;
        };

        runtime( std::string id, std::size_t candidate_generation,
                 sol::state &state, std::filesystem::path root );

        game_handle_runtime handle_runtime() const;

        std::string mod_id;
        std::size_t generation = 0;
        game_handle_runtime_owner_ptr game_handle_owner =
            make_game_handle_runtime_owner( nullptr );
        sol::state *lua = nullptr;
        content_transaction content;
        std::filesystem::path mod_root;
        std::vector<mod_tileset_definition> native_tilesets;
        std::optional<std::size_t> tileset_registry_generation;
        std::unordered_map<std::string, handler_definition> handlers;
        std::unordered_map<std::string, std::map<int, task_payload_migration>>
                task_migrations;
        std::unordered_map<std::string, std::vector<std::string>> subscriptions;
        struct hook_subscription {
            std::string handler_id;
            int priority = 0;
        };
        std::unordered_map<std::string, std::vector<hook_subscription>> hooks;
        struct char_recurring_schedule_entry {
            character_id id;
            bool is_avatar = false;
            std::size_t handler_count = 0;
            std::uint64_t values_revision = 0;
            std::uint64_t script_state_revision = 0;
            std::int64_t cached_at_turn = 0;
            std::int64_t next_due_turn = 0;
        };
        std::vector<character_recurring_registration> character_recurring_handlers;
        std::unordered_map<const Character *, char_recurring_schedule_entry>
        char_recurring_schedule_cache;
        std::set<std::string> reported_character_recurring_failures;
        std::map<std::string, std::string> dialogue_topics;
        std::map<std::string, declarative_dialogue_topic> declarative_dialogue_topics;
        std::vector<declarative_dialogue_extension> declarative_dialogue_extensions;
        std::uint64_t next_dialogue_registration_id = 1;
        std::vector<mapgen_registration> mapgen_handlers;
        std::map<std::string, declarative_mapgen_palette> mapgen_palettes;
        std::vector<declarative_mapgen_definition> declarative_mapgens;
        std::uint64_t next_mapgen_registration_id = 1;
        // Legacy sidecar staging only; live state belongs to Character.
        script_persistent_state character_state;
        std::optional<game_handle> callback_character;
        script_persistent_state world_state;
        std::vector<persistent_task> tasks;
        std::uint64_t next_world_task_id = 1;
        std::uint64_t next_character_task_id = 1;
        bool task_migration_active = false;
        std::mt19937_64 random_engine;
        int callback_depth = 0;
        int mapgen_dispatch_depth = 0;
        bool avatar_death_callback = false;
        bool native_enchantment_random = false;
        bool world_is_ready = false;
        bool gc_inc_configured = false;
        std::size_t last_gc_mem_bytes = 0;
        bool gc_cycle_pending = false;
        bool presentation_canvas_open = false;
        ccb::sim::WorldRuntime *world_runtime = nullptr;
        std::vector<std::string> mod_dependencies;
        std::size_t mod_load_index = 0;
        std::shared_ptr<HookRegistry> hook_registry;
};

namespace detail
{

struct widget_custom_handler_result {
    int value = 0;
    int minimum = std::numeric_limits<int>::min();
    int normal_minimum = std::numeric_limits<int>::min();
    int normal_maximum = std::numeric_limits<int>::max();
    int maximum = std::numeric_limits<int>::max();
};

class platform_event_dispatch_scope
{
    public:
        explicit platform_event_dispatch_scope( ccb::sim::WorldRuntime *world ) noexcept;

        platform_event_dispatch_scope( const platform_event_dispatch_scope & ) = delete;
        platform_event_dispatch_scope &operator=( const platform_event_dispatch_scope & ) = delete;

        ~platform_event_dispatch_scope();

    private:
        ccb::sim::WorldRuntime *world_ = nullptr;
        bool tracked_runtimes_ = false;
};

const std::vector<std::shared_ptr<runtime>> &active_runtime_values();
bool is_protected_test_baseline_runtime( const std::shared_ptr<runtime> &owner ) noexcept;
void set_protected_test_baseline_runtimes( std::vector<std::shared_ptr<runtime>> runtimes );
const std::vector<std::shared_ptr<runtime>> &protected_test_baseline_runtimes() noexcept;
extern std::vector<std::shared_ptr<runtime>> active_runtimes;
extern std::size_t active_world_generation;
std::shared_ptr<runtime> find_active_runtime( std::string_view id );
std::size_t &runtime_world_generation_storage();
int current_platform_event_dispatch_depth( const ccb::sim::WorldRuntime *world ) noexcept;

std::uint64_t runtime_hash( std::string_view value );
std::size_t checked_dense_array( const sol::table &values,
                                 std::string_view description,
                                 std::size_t minimum,
                                 std::size_t maximum );

class callback_scope
{
    public:
        explicit callback_scope( runtime &owner, bool native_enchantment_random = false ) :
            owner_( owner ), previous_character_( owner.callback_character ),
            previous_native_enchantment_random_( std::exchange( owner.native_enchantment_random,
                                                 native_enchantment_random ) ) {
            ++owner_.callback_depth;
        }
        callback_scope( runtime &owner, Character *character );
        callback_scope( runtime &owner, const game_handle &character );

        callback_scope( const callback_scope & ) = delete;
        callback_scope &operator=( const callback_scope & ) = delete;

        ~callback_scope() {
            owner_.callback_character = previous_character_;
            owner_.native_enchantment_random = previous_native_enchantment_random_;
            --owner_.callback_depth;
        }

    private:
        runtime &owner_;
        std::optional<game_handle> previous_character_;
        bool previous_native_enchantment_random_;
};

void require_live_runtime( const std::weak_ptr<runtime> &weak,
                           std::string_view api_name );
bool runtime_callback_is_active( const std::weak_ptr<runtime> &weak );
void report_callback_error( const runtime &owner, std::string_view handler,
                            const sol::protected_function_result &result,
                            std::string_view context = {} );
void dispatch_lifecycle( runtime &owner, const std::string &name,
                         const sol::optional<sol::table> &payload = sol::nullopt );
bool migrate_task_payload( runtime &owner, persistent_task &task,
                           std::string &error );

inline bool fits_native_int( const std::int64_t value )
{
    return value >= std::numeric_limits<int>::min() &&
           value <= std::numeric_limits<int>::max();
}

sol::table platform_callback_payload(
    runtime &owner, const native_callback_arguments &arguments );
sol::object platform_talker_to_lua( runtime &owner,
                                    const const_talker &talker );
sol::object platform_callback_talker_to_lua(
    runtime &owner, const native_callback_talker &talker );
Character *platform_event_character( const ccb::sim::WorldRuntime *world,
                                     const character_id &id );
game_handle platform_creature_handle( const runtime &owner,
                                      const Creature &creature );
game_handle platform_item_handle( const runtime &owner,
                                  item_location &location,
                                  const game_handle_locator &stored_hint );
game_handle platform_vehicle_handle( const runtime &owner,
                                     vehicle &value );
item_locator_hint persistent_item_hint( const game_handle_locator &stored );
item_locator_hint persistent_task_item_hint( const persistent_task &task );

std::optional<bool> invoke_widget_condition_handler(
    std::string_view mod_id, std::string_view widget_id_value,
    std::string_view clause_id, std::string_view handler_id,
    std::string_view bodypart );
std::optional<widget_custom_handler_result> invoke_widget_custom_handler(
    std::string_view mod_id, std::string_view widget_id_value,
    std::string_view handler_id, const Character &subject );
struct enchantment_environment_inputs {
    std::vector<std::string> terrain_flags;
    std::vector<std::string> fields;
    std::map<std::string, int> nearby_overmap_terrain;
    bool position_z = false;
    bool daylight = false;
    bool outside = false;
    bool terrain = false;
    bool divable = false;
    bool overmap_terrain = false;
    bool temperature_kelvin = false;
    bool season = false;
    bool weather = false;
    bool dimension = false;
    bool moon_phase = false;
    bool turns_since_midnight = false;
    bool temperature_fahrenheit = false;
    bool furniture = false;
    bool faction_camp = false;
};
struct enchantment_vision_target_inputs {
    std::vector<std::string> species;
    std::vector<std::string> flags;
    std::vector<std::string> traits;
    std::vector<std::string> effects;
    bool line_of_sight = false;
    bool warm = false;
    bool size = false;
    bool npc = false;
    bool character = false;
    bool hostile = false;
    bool anger = false;
    bool spell_count = false;
    std::map<std::string, std::vector<std::string>> body_part_effects;
    bool divable = false;
};
struct enchantment_monster_count_query {
    int radius;
    std::string attitude;
    std::vector<std::string> species;
    std::vector<std::string> types;
};
struct enchantment_character_count_query {
    int radius;
    std::string attitude;
    bool allow_hallucinations;
};
struct enchantment_calorie_query {
    int day;
    std::string kind;
};
struct enchantment_character_inputs {
    std::vector<std::string> effects;
    std::vector<std::string> traits;
    std::vector<std::string> worn_items;
    std::vector<std::string> worn_flags;
    std::vector<std::string> wielded_flags;
    std::vector<std::string> effect_intensities;
    std::vector<std::string> character_variables;
    std::vector<std::string> global_variables;
    std::vector<std::string> character_flags;
    std::vector<std::string> proficiency_percentages;
    std::vector<std::string> spell_levels;
    std::vector<std::string> spell_school_levels;
    std::vector<std::string> spell_school_level_sums;
    bool move_mode = false;
    bool armed = false;
    bool pain = false;
    bool morale = false;
    bool max_mana = false;
    bool radiation = false;
    bool kill_xp = false;
    std::optional<enchantment_environment_inputs> environment;
    std::map<std::string, std::vector<std::string>> body_part_effects;
    std::vector<std::string> spell_school_counts;
    std::map<std::string, enchantment_monster_count_query> nearby_monsters;
    bool stats = false;
    std::vector<std::string> vitamins;
    bool physiology = false;
    bool fine_detail_vision = false;
    std::vector<std::string> skills;
    bool base_stats = false;
    bool climate_heat = false;
    std::vector<std::string> category_counts;
    std::map<std::string, enchantment_character_count_query> nearby_characters;
    std::vector<std::string> hit_points;
    std::vector<std::string> max_hit_points;
    std::vector<std::string> known_proficiencies;
    bool calorie_reserves = false;
    std::vector<std::string> species;
    std::vector<std::string> wielded_skills;
    std::vector<std::string> wielded_categories;
    std::vector<std::string> wielded_ammunition;
    std::vector<std::string> encumbrance;
    bool identity = false;
    bool stat_bonuses = false;
    bool artifact_resonance = false;
    std::map<std::string, std::vector<std::string>> body_part_effect_intensities;
    std::map<std::string, double> global_variable_defaults;
    std::map<std::string, enchantment_calorie_query> calorie_history;
    std::vector<std::string> active_traits;
    std::vector<std::string> wielded_damage;
    std::map<std::string, std::vector<std::string>> body_part_armor;
    bool attack_speed = false;
    std::vector<std::string> character_strings;
    bool mana = false;
};
std::optional<bool> invoke_enchantment_condition_handler(
    std::string_view mod_id, std::string_view enchantment,
    std::string_view scope, std::string_view target,
    std::string_view handler_id, const const_dialogue &dialogue,
    const std::optional<enchantment_character_inputs> &load_character_inputs = std::nullopt,
    const std::optional<enchantment_vision_target_inputs> &target_inputs = std::nullopt );
std::optional<double> invoke_enchantment_number_handler(
    std::string_view mod_id, std::string_view enchantment,
    std::string_view scope, std::string_view target,
    std::string_view part, std::string_view handler_id,
    const const_dialogue &dialogue,
    const std::optional<std::vector<std::string>> &load_skills = std::nullopt,
    const std::optional<std::vector<std::string>> &load_spell_levels = std::nullopt,
    const std::optional<enchantment_character_inputs> &load_character_inputs = std::nullopt );
std::optional<bool> invoke_spell_condition_handler(
    std::string_view mod_id, std::string_view spell_id_value,
    std::string_view phase, std::string_view handler_id,
    const const_dialogue &dialogue );
std::optional<double> invoke_spell_stat_handler(
    std::string_view mod_id, std::string_view spell_id_value,
    std::string_view stat, std::string_view handler_id,
    const const_dialogue &dialogue );
void invoke_spell_effect_handler(
    std::string_view mod_id, std::string_view spell_id_value,
    std::string_view handler_id, const spell &cast_spell,
    Creature &caster, const tripoint_bub_ms &target );
std::optional<bool> invoke_mission_condition_handler(
    std::string_view mod_id, std::string_view mission_type,
    std::string_view phase, std::string_view handler_id,
    const const_dialogue &dialogue );
std::optional<std::int64_t> invoke_mission_deadline_handler(
    std::string_view mod_id, std::string_view mission_type,
    std::string_view handler_id, const const_dialogue &dialogue );
std::optional<bool> invoke_mission_place_handler(
    std::string_view mod_id, std::string_view mission_type,
    std::string_view handler_id, const tripoint_abs_omt &position );
void invoke_mission_phase_handler(
    std::string_view mod_id, std::string_view mission_type,
    std::string_view phase, std::string_view handler_id,
    mission *active_mission, Character &character );
void invoke_mutation_lifecycle_handler(
    std::string_view mod_id, std::string_view mutation_id, std::string_view phase,
    std::string_view handler_id, Character &character );
std::optional<bool> invoke_mutation_condition_handler(
    std::string_view mod_id, std::string_view mutation_id,
    std::string_view handler_id, const const_dialogue &dialogue );
bool invoke_ordered_dialogue_predicate(
    std::string_view mod_id, std::string_view handler_id,
    const const_dialogue &dialogue );
void invoke_ordered_dialogue_action(
    std::string_view mod_id, std::string_view handler_id,
    ::dialogue &dialogue );
std::string invoke_ordered_dialogue_line(
    std::string_view mod_id, std::string_view handler_id,
    ::dialogue &dialogue );

void start_runtime_event_bridge( ccb::sim::WorldRuntime *world );
void stop_runtime_event_bridge( ccb::sim::WorldRuntime *world = nullptr );
void freeze_and_dispatch_hooks( ccb::sim::WorldRuntime *world );
void clear_orphan_runtime_records();

void install_runtime_callback_api( const std::shared_ptr<runtime> &value,
                                   sol::state &lua, sol::table &ccb );
void install_runtime_state_task_api( const std::shared_ptr<runtime> &value,
                                     sol::state &lua, sol::table &ccb );
void install_runtime_dialogue_presentation_api(
    const std::shared_ptr<runtime> &value, sol::state &lua, sol::table &ccb );

} // namespace detail

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM

#endif // CATA_SRC_LUA_PLATFORM_RUNTIME_INTERNAL_H
