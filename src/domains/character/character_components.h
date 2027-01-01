#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHARACTER_COMPONENTS_H
#define CATA_SRC_DOMAINS_CHARACTER_CHARACTER_COMPONENTS_H

#include <bitset>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/worldgen/city.h"
#include "domains/systems/compatibility.h"
#include "domains/systems/coordinates.h"
#include "core/character_fwd.h"
#include "core/monster_fwd.h"
#include "domains/character/character_types.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/game_constants.h"
#include "domains/movement/grab.h"
#include "domains/items/item_location.h"
#include "domains/combat/kill_statistics.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "sim/creatures/body/creature_body_port.h"
#include "domains/character/script_persistent_state.h"
#include "sim/stats/modifier_stack.h"
#include "domains/character/sleep.h"
#include "domains/character/stomach.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/weighted_list.h"

class Creature;
class JsonObject;
class JsonOut;
class SkillLevelMap;
class addiction;
class bionic_collection;
class character_martial_arts;
class craft_command;
class enchant_cache;
class faction;
class inventory;
class known_magic;
class mission;
struct pathfinding_settings;
enum class creature_size : int;
class player_morale;
class profession;
class proficiency_set;
class recipe_subset;
struct mutation_variant;
struct player_control_state;
class temp_crafting_inventory;

namespace ccb::domains::character
{

struct PlayerSessionState;

struct CharacterTraitData {
    int corrupted = 0;
    bool powered = false;
    char key = ' ';
    time_duration charge = 0_turns;
    bool show_sprite = true;
    const mutation_variant *variant = nullptr;

    void serialize( JsonOut &json ) const;
    void deserialize( const JsonObject &data );

    CharacterTraitData() = default;
    explicit CharacterTraitData( const mutation_variant *chosen ) : variant( chosen ) {}
};

using CharacterCachedMoncam = std::pair<monster const *, tripoint_abs_ms>;
using CharacterMoncamCache = cata::flat_set<CharacterCachedMoncam>;
using CharacterTrapMap = std::map<tripoint_abs_ms, std::string>;

struct CharacterCraftingCache {
    CharacterCraftingCache();
    ~CharacterCraftingCache();
    CharacterCraftingCache( CharacterCraftingCache && ) noexcept;
    CharacterCraftingCache &operator=( CharacterCraftingCache && ) noexcept;
    CharacterCraftingCache( const CharacterCraftingCache & ) = delete;
    CharacterCraftingCache &operator=( const CharacterCraftingCache & ) = delete;

    bool valid = false;
    time_point time;
    int moves = 0;
    tripoint_bub_ms position;
    int radius = 0;
    uint64_t reservation_generation = 0;
    uint64_t zone_revision = 0;
    pimpl<temp_crafting_inventory> crafting_inventory;
};

struct CharacterInvSearchCache {
    itype_id type;
    flag_id type_flag;
    bool ( item::*filter_func )() const = nullptr;
    std::list<item_location> items;
};

struct CharacterIdentity {
    CharacterIdentity();
    ~CharacterIdentity();
    CharacterIdentity( CharacterIdentity && ) noexcept( map_is_noexcept );
    CharacterIdentity &operator=( CharacterIdentity && ) noexcept( list_is_noexcept );
    CharacterIdentity( const CharacterIdentity & ) = delete;
    CharacterIdentity &operator=( const CharacterIdentity & ) = delete;

    character_id id;
    std::string name;
    std::optional<std::string> play_name;
    std::optional<std::string> play_name_suffix;
    std::string custom_profession;
    bool male = false;
    int init_age = 25;
    int init_height = 175;
    const profession *prof = nullptr;
    std::set<const profession *> hobbies;
    bool start_outskirts = true;
    std::optional<city> starting_city;
    std::optional<point_abs_om> world_origin;
    bool random_start_location = true;
    start_location_id start_location;
    int faction_api_version = 2;
    faction_id fac_id;
    faction *my_fac = nullptr;
    std::set<character_id> faction_representatives;
    mutable std::map<faction_id, std::pair<int, time_point>> warning_record;
    std::vector<mission *> active_missions;
    std::vector<mission *> completed_missions;
    std::vector<mission *> failed_missions;
    mission *active_mission = nullptr;
    std::set<tripoint_abs_omt> camps;
    int cash = 0;
    bool death_drops = true;
    time_point time_died = calendar::before_time_starts;
    int kill_xp = 0;
    kill_statistics kill_statistics_;
    std::vector<std::string> death_eocs;
    ccb::sim::scripting::character_script_state lua_character_state;
    std::string lua_platform_death_mod;
    std::string lua_platform_death_handler;
    std::vector<lua_turn_task> lua_turn_tasks;
    std::weak_ptr<player_control_state> player_control_; // NOLINT(cata-serialize)
};

struct CharacterBody {
    CharacterBody();
    ~CharacterBody();
    CharacterBody( CharacterBody && ) noexcept( map_is_noexcept );
    CharacterBody &operator=( CharacterBody && ) noexcept( list_is_noexcept );
    CharacterBody( const CharacterBody & ) = delete;
    CharacterBody &operator=( const CharacterBody & ) = delete;

    static std::vector<ccb::sim::body::body_part_state> read_sim_parts( const Character &actor );
    static float capability_factor( const Character &actor, ccb::sim::body::body_part_tag tag );

    int str_max = 8;
    int dex_max = 8;
    int int_max = 8;
    int per_max = 8;
    ccb::sim::ModifierStack stat_modifiers;
    int enchantment_speed_bonus = 0;
    std::vector<speed_bonus_effect> speed_bonus_effects;
    int ppen_str = 0;
    int ppen_dex = 0;
    int ppen_int = 0;
    int ppen_per = 0;
    int ppen_spd = 0;
    creature_size size_class;
    float cached_organic_size = 1.0f;
    int volume = 0;
    blood_type my_blood_type = blood_type::blood_O;
    bool blood_rh_factor = false;
    int avg_nat_bpm = 80;
    float heart_rate_index = 1.0f;
    float blood_vol_index = 1.0f;
    float respiration_rate = 1.0f;
    float circulation = 1.0f;
    float circulation_resistance = 1.0f;
    int bp_effect_mod = 0;
    int heart_rate_effect_mod = 0;
    int resp_rate_effect_mod = 0;
    int scent = 0;
    scenttype_id type_of_scent;
    mutable std::optional<bool> cached_dead_state;
    std::optional<recent_damage_record> last_damage_record;
    std::uint64_t damage_record_generation = 0;
    bool check_encumbrance = true;
    std::map<bodypart_id, std::pair<int, time_point>> temp_message_record;
    mutable time_point next_climate_control_check = calendar::before_time_starts;
    mutable bool last_climate_control_ret = false;

    pimpl<bionic_collection> my_bionics;
    units::energy power_level;
    units::energy max_power_level_cached;
    units::energy max_power_level_modifier;
    bionic_uid weapon_bionic_uid = 0;
    mutable bionic_uid next_bionic_uid = 0; // NOLINT(cata-serialize)
    mutable std::unordered_map<json_character_flag, bool> bio_flag_cache;
    int arms_power_use = 0;
    int legs_power_use = 0;
    float arms_stam_mult = 1.0f;
    float legs_stam_mult = 1.0f;

    std::unordered_map<trait_id, CharacterTraitData> my_mutations;
    std::unordered_set<trait_id> my_traits;
    std::unordered_set<trait_id> my_intrinsic_mutations;
    std::unordered_map<trait_id, CharacterTraitData> cached_mutations;
    std::unordered_map<trait_id, CharacterTraitData> my_mutations_dirty;
    std::set<trait_id> mutations_to_remove;
    std::set<trait_id> mutations_to_add;
    std::map<mutation_category_id, int> mutation_category_level;
    mutable std::unordered_map<json_character_flag, bool> trait_flag_cache;
    pimpl<enchant_cache> old_mutation_cache;
    pimpl<enchant_cache> new_mutation_cache;

    move_mode_id move_mode;
    move_mode_id desired_move_mode;
    bool in_vehicle = false;
    bool controlling_vehicle = false;
    tripoint_rel_ms grab_point;
    object_type grab_type = object_type::NONE;
    std::optional<grabbed_object> grab_target;
    uint64_t grab_generation_ = 0;
    shared_ptr_fast<monster> mounted_creature;
    int mounted_creature_id = 0;
    float mounted_charge_stab_multiplier_ = 1.0f;
    damage_type_id mounted_charge_damage_type_ = damage_type_id::NULL_ID();

    int dodges_left = 1;
    int free_dodges_left = 0;
    int blocks_left = 1;
    double recoil = MAX_RECOIL;
    bool reach_attacking = false;
    struct weighted_int_list<std::string> melee_miss_reasons;

    std::bitset<NUM_VISION_MODES> vision_mode_cache;
    int sight_max = 0;
    bool nv_cached = false;
    bool nv_goggles_cached_val = false;
    std::map<mtype_id, int> moncams;
    CharacterMoncamCache moncam_cache;
};

struct CharacterMetabolism {
    CharacterMetabolism();
    ~CharacterMetabolism();
    CharacterMetabolism( CharacterMetabolism && ) noexcept( map_is_noexcept );
    CharacterMetabolism &operator=( CharacterMetabolism && ) noexcept( list_is_noexcept );
    CharacterMetabolism( const CharacterMetabolism & ) = delete;
    CharacterMetabolism &operator=( const CharacterMetabolism & ) = delete;

    stomach_contents stomach;
    stomach_contents guts;
    std::list<consumption_event> consumption_history;
    int stored_calories = 0;
    int healthy_calories = 0;
    int hunger = 0;
    int thirst = 0;
    int stamina = 0;
    int cardio_acc = 1000;
    int base_cardio_acc = 1000;
    std::map<vitamin_id, int> vitamin_levels;
    std::map<vitamin_id, std::pair<int, int>> daily_vitamins;
    int lifestyle = 0;
    int daily_health = 0;
    int health_tally = 0;
    int sensitive = 100;
    int sensitive_mod = 100;
    int oxygen = 0;
    int radiation = 0;
    int slow_rad = 0;
    int stim = 0;
    int pkill = 0;
    time_duration daily_sleep = 0_turns;
    time_duration continuous_sleep = 0_turns;
    int sleepiness = 0;
    int sleep_deprivation = 0;
    bool bio_soporific_powered_at_last_sleep_check = false;
    time_point last_sleep_check = calendar::turn_zero;
    comfort_data::response comfort_cache;
    activity_tracker activity_history;
    int old_weary_level = 0;
    std::vector<addiction> addictions;
    std::vector<delayed_effect> queued_effects;
    std::map<int, time_point> last_addiction_dream;
};

struct CharacterInventoryAndWorn {
    CharacterInventoryAndWorn();
    ~CharacterInventoryAndWorn();
    CharacterInventoryAndWorn( CharacterInventoryAndWorn && ) noexcept( map_is_noexcept );
    CharacterInventoryAndWorn &operator=( CharacterInventoryAndWorn && ) noexcept( list_is_noexcept );
    CharacterInventoryAndWorn( const CharacterInventoryAndWorn & ) = delete;
    CharacterInventoryAndWorn &operator=( const CharacterInventoryAndWorn & ) = delete;

    outfit worn;
    pimpl<inventory> inv;
    item weapon;
    item_location ammo_location;
    itype_id last_item;
    time_point last_pocket_noise = time_point( 0 );
    bool hauling = false;
    bool autohaul = false;
    bool suppress_autohaul = false;
    std::string hauling_filter;
    std::vector<item_location> haul_list;
    std::unordered_set<itype_id> items_identified;
    mutable std::optional<units::mass> cached_weight_carried = std::nullopt;
    bool cache_inventory_is_valid = false;
    mutable bool using_lifting_assist = false;
    float leak_level = 0.0f;
    bool leak_level_dirty = true;
    mutable bool pseudo_items_valid = false;
    mutable std::vector<const item *> pseudo_items;
    mutable std::unordered_map<std::string, CharacterInvSearchCache> inv_search_caches;
    mutable CharacterCraftingCache crafting_cache;
    pimpl<craft_command> last_craft;
    recipe_id lastrecipe;
    int last_batch = 0;
    mutable time_point cached_recipe_turn;
    pimpl<recipe_subset> cached_recipe_subset;
    std::vector<item_location> may_activity_occupancy_after_end_items_loc;
};

struct CharacterProgression {
    CharacterProgression();
    ~CharacterProgression();
    CharacterProgression( CharacterProgression && ) noexcept( map_is_noexcept );
    CharacterProgression &operator=( CharacterProgression && ) noexcept( list_is_noexcept );
    CharacterProgression( const CharacterProgression & ) = delete;
    CharacterProgression &operator=( const CharacterProgression & ) = delete;

    pimpl<SkillLevelMap> _skills;
    pimpl<proficiency_set> _proficiencies;
    pimpl<character_martial_arts> martial_arts_data;
    pimpl<known_magic> magic;
    mutable pimpl<recipe_subset> learned_recipes;
    mutable decltype( _skills ) valid_autolearn_skills;
    std::map<itype_id, int> book_chapters;
    std::set<mtype_id> known_monsters;
    CharacterTrapMap known_traps;
    std::unordered_map<point_abs_omt, time_duration> overmap_time;
    std::unordered_set<tripoint_abs_omt> map_revealed_omts;
};

struct CharacterMind {
    CharacterMind();
    ~CharacterMind();
    CharacterMind( CharacterMind && ) noexcept( map_is_noexcept );
    CharacterMind &operator=( CharacterMind && ) noexcept( list_is_noexcept );
    CharacterMind( const CharacterMind & ) = delete;
    CharacterMind &operator=( const CharacterMind & ) = delete;

    pimpl<player_morale> morale;
    int focus_pool = 0;
    int mental_metric_guilt_kills = 0;
    int mental_metric_human_dissections = 0;
    int mental_metric_cannibalism = 0;
    player_activity activity;
    std::list<player_activity> backlog;
    player_activity stashed_outbounds_activity;
    player_activity stashed_outbounds_backlog;
    player_activity destination_activity;
    int activity_vehicle_part_index = -1;
    std::vector<tripoint_bub_ms> auto_move_route;
    std::optional<tripoint_abs_ms> destination_point;
    uint64_t destination_generation_ = 0;
    std::optional<tripoint_bub_ms> next_expected_position;
    std::vector<tripoint_abs_omt> omt_path;
    mutable pimpl<pathfinding_settings> path_settings;
    weak_ptr_fast<Creature> last_target;
    std::optional<tripoint_abs_ms> last_target_pos;
    std::optional<tripoint_abs_ms> last_magic_target_pos;
    mutable tripoint_rel_ms view_offset;
    bool manual_examine = false;
    time_point melee_warning_turn = calendar::turn_zero;
    mutable std::map<std::string, double> cached_info;
    std::unique_ptr<PlayerSessionState> player_session; // NOLINT(cata-serialize)

    PlayerSessionState *player_session_ptr() noexcept {
        return player_session.get();
    }
    const PlayerSessionState *player_session_ptr() const noexcept {
        return player_session.get();
    }
    PlayerSessionState &ensure_player_session();
};

} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHARACTER_COMPONENTS_H
