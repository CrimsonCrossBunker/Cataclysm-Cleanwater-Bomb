#pragma once
#ifndef CATA_SRC_DOMAINS_DIALOGUE_DIALOGUE_INTERNAL_H
#define CATA_SRC_DOMAINS_DIALOGUE_DIALOGUE_INTERNAL_H

#include "domains/systems/type_id.h" // IWYU pragma: export
#include <algorithm> // IWYU pragma: export
#include <array> // IWYU pragma: export
#include <climits> // IWYU pragma: export
#include <cmath> // IWYU pragma: export
#include <cstddef> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <exception> // IWYU pragma: export
#include <filesystem> // IWYU pragma: export
#include <functional> // IWYU pragma: export
#include <initializer_list> // IWYU pragma: export
#include <iterator> // IWYU pragma: export
#include <limits> // IWYU pragma: export
#include <list> // IWYU pragma: export
#include <map> // IWYU pragma: export
#include <memory> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <ostream> // IWYU pragma: export
#include <set> // IWYU pragma: export
#include <sstream> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <string_view> // IWYU pragma: export
#include <type_traits> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <unordered_set> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/achievement.h" // IWYU pragma: export
#include "domains/game/action.h" // IWYU pragma: export
#include "activities/activity_actor_definitions.h" // IWYU pragma: export
#include "domains/items/auto_pickup.h" // IWYU pragma: export
#include "domains/camp/basecamp.h" // IWYU pragma: export
#include "domains/character/bionics.h" // IWYU pragma: export
#include "domains/character/bodypart.h" // IWYU pragma: export
#include "domains/systems/cached_options.h" // IWYU pragma: export
#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/cata_lazy.h" // IWYU pragma: export
#include "domains/systems/cata_path.h" // IWYU pragma: export
#include "domains/systems/cata_scope_helpers.h" // IWYU pragma: export
#include "domains/systems/cata_utility.h" // IWYU pragma: export
#include "domains/systems/catacharset.h" // IWYU pragma: export
#include "domains/character/character_action_guard.h" // IWYU pragma: export
#include "domains/character/character_id.h" // IWYU pragma: export
#include "domains/character/character_martial_arts.h" // IWYU pragma: export
#include "domains/worldgen/city.h" // IWYU pragma: export
#include "domains/map/clzones.h" // IWYU pragma: export
#include "domains/systems/color.h" // IWYU pragma: export
#include "domains/dialogue/condition.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/creatures/creature.h" // IWYU pragma: export
#include "domains/creatures/creature_tracker.h" // IWYU pragma: export
#include "domains/map/current_map.h" // IWYU pragma: export
#include "domains/combat/damage.h" // IWYU pragma: export
#include "domains/systems/debug.h" // IWYU pragma: export
#include "domains/dialogue/dialogue.h" // IWYU pragma: export
#include "domains/dialogue/dialogue_chatbin.h" // IWYU pragma: export
#include "domains/dialogue/dialogue_helpers.h" // IWYU pragma: export
#include "domains/systems/enum_conversions.h" // IWYU pragma: export
#include "domains/systems/enum_traits.h" // IWYU pragma: export
#include "domains/systems/enums.h" // IWYU pragma: export
#include "domains/systems/event.h" // IWYU pragma: export
#include "domains/systems/event_bus.h" // IWYU pragma: export
#include "domains/combat/explosion.h" // IWYU pragma: export
#include "domains/npc/faction.h" // IWYU pragma: export
#include "domains/camp/faction_camp.h" // IWYU pragma: export
#include "domains/items/fault.h" // IWYU pragma: export
#include "domains/map/field.h" // IWYU pragma: export
#include "domains/systems/filesystem.h" // IWYU pragma: export
#include "domains/items/flag.h" // IWYU pragma: export
#include "domains/systems/flat_set.h" // IWYU pragma: export
#include "domains/systems/flexbuffer_json.h" // IWYU pragma: export
#include "domains/creatures/fungal_effects.h" // IWYU pragma: export
#include "domains/systems/generic_factory.h" // IWYU pragma: export
#include "domains/systems/global_vars.h" // IWYU pragma: export
#include "domains/items/gun_mode.h" // IWYU pragma: export
#include "domains/systems/help.h" // IWYU pragma: export
#include "domains/systems/input_enums.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/items/item_category.h" // IWYU pragma: export
#include "domains/items/item_group.h" // IWYU pragma: export
#include "domains/items/item_location.h" // IWYU pragma: export
#include "domains/items/itype.h" // IWYU pragma: export
#include "domains/systems/json.h" // IWYU pragma: export
#include "domains/combat/kill_statistics.h" // IWYU pragma: export
#include "domains/map/line.h" // IWYU pragma: export
#include "domains/systems/localized_comparator.h" // IWYU pragma: export
#include "domains/systems/magic.h" // IWYU pragma: export
#include "domains/systems/magic_teleporter_list.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/map/map_iterator.h" // IWYU pragma: export
#include "domains/map/map_scale_constants.h" // IWYU pragma: export
#include "domains/map/map_selector.h" // IWYU pragma: export
#include "domains/map/mapbuffer.h" // IWYU pragma: export
#include "domains/worldgen/mapgen_functions.h" // IWYU pragma: export
#include "domains/systems/mapgendata.h" // IWYU pragma: export
#include "domains/character/martialarts.h" // IWYU pragma: export
#include "domains/systems/math_parser_diag_value.h" // IWYU pragma: export
#include "domains/systems/math_parser_type.h" // IWYU pragma: export
#include "domains/systems/memory_fast.h" // IWYU pragma: export
#include "domains/systems/memorial_logger.h" // IWYU pragma: export
#include "domains/systems/messages.h" // IWYU pragma: export
#include "domains/missions/mission.h" // IWYU pragma: export
#include "domains/missions/mission_dialogue.h" // IWYU pragma: export
#include "domains/creatures/mongroup.h" // IWYU pragma: export
#include "domains/creatures/monster.h" // IWYU pragma: export
#include "domains/creatures/mtype.h" // IWYU pragma: export
#include "domains/character/mutation.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/npc/npc_class.h" // IWYU pragma: export
#include "domains/npc/npc_opinion.h" // IWYU pragma: export
#include "domains/npc/npctalk.h" // IWYU pragma: export
#include "domains/npc/npctalk_rules.h" // IWYU pragma: export
#include "domains/npc/npctrade.h" // IWYU pragma: export
#include "domains/systems/options.h" // IWYU pragma: export
#include "domains/systems/output_text.h" // IWYU pragma: export
#include "domains/worldgen/overmap.h" // IWYU pragma: export
#include "domains/systems/overmapbuffer.h" // IWYU pragma: export
#include "domains/systems/path_info.h" // IWYU pragma: export
#include "domains/items/pickup.h" // IWYU pragma: export
#include "domains/character/pimpl.h" // IWYU pragma: export
#include "activities/player_activity.h" // IWYU pragma: export
#include "domains/items/pocket_type.h" // IWYU pragma: export
#include "domains/map/point.h" // IWYU pragma: export
#include "domains/character/proficiency.h" // IWYU pragma: export
#include "domains/crafting/recipe.h" // IWYU pragma: export
#include "domains/crafting/recipe_dictionary.h" // IWYU pragma: export
#include "domains/crafting/recipe_groups.h" // IWYU pragma: export
#include "domains/systems/ret_val.h" // IWYU pragma: export
#include "domains/systems/rng.h" // IWYU pragma: export
#include "domains/map/simple_pathfinding.h" // IWYU pragma: export
#include "domains/character/skill.h" // IWYU pragma: export
#include "domains/systems/sounds.h" // IWYU pragma: export
#include "domains/character/stomach.h" // IWYU pragma: export
#include "domains/systems/string_formatter.h" // IWYU pragma: export
#include "domains/map/submap.h" // IWYU pragma: export
#include "domains/dialogue/talker.h" // IWYU pragma: export
#include "domains/dialogue/talker_topic.h" // IWYU pragma: export
#include "domains/combat/teleport.h" // IWYU pragma: export
#include "domains/systems/text_snippets.h" // IWYU pragma: export
#include "domains/map/tileray.h" // IWYU pragma: export
#include "domains/systems/timed_event.h" // IWYU pragma: export
#include "domains/systems/translation.h" // IWYU pragma: export
#include "domains/systems/translation_gendered.h" // IWYU pragma: export
#include "domains/systems/translations.h" // IWYU pragma: export
#include "domains/map/trap.h" // IWYU pragma: export
#include "domains/systems/units.h" // IWYU pragma: export
#include "domains/systems/units_utility.h" // IWYU pragma: export
#include "domains/systems/value_ptr.h" // IWYU pragma: export
#include "domains/vehicles/veh_type.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export
#include "domains/game/viewer.h" // IWYU pragma: export
#include "domains/items/visitable.h" // IWYU pragma: export
#include "domains/character/vitamin.h" // IWYU pragma: export
#include "domains/vehicles/vpart_position.h" // IWYU pragma: export
#include "domains/vehicles/vpart_range.h" // IWYU pragma: export
#include "domains/worldgen/weather.h" // IWYU pragma: export
#include "domains/systems/weighted_list.h" // IWYU pragma: export

// NOLINTNEXTLINE(misc-use-internal-linkage): extern template instantiation of non-anon-ns template
extern template struct value_or_var<diag_value, eoc_math, string_mutator<translation>>;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::dialogue_split
{

using item_menu = std::function<item_location( const item_location_filter & )>;
using item_menu_mul = std::function<drop_locations( const item_location_filter & )>;
using diag_value_or_var = value_or_var<diag_value, eoc_math, string_mutator<translation>>;

struct item_search_data {
    std::vector<str_or_var> id;
    std::vector<str_or_var> id_blacklist;
    std::vector<str_or_var> category;
    std::vector<str_or_var> material;
    std::vector<str_or_var> flags;
    std::vector<str_or_var> excluded_flags;
    std::optional<bool> uses_energy;
    std::optional<bool> is_chargeable;
    bool worn_only;
    bool wielded_only;
    bool held_only;

    std::function<bool( const_dialogue const & )> condition;
    bool has_condition = false;

    explicit item_search_data( const JsonObject &jo );
    bool check( const Character *guy, const item_location &loc, const_dialogue const &d );
};

struct eoc_entry {
    effect_on_condition_id id;
    std::optional<str_or_var> var;
};

struct span_param {
    bool has_min;
    dbl_or_var min;
    bool has_max;
    dbl_or_var max;
};

struct eoc_menu_choice {
    int retval;
    bool enabled;
    std::optional<int> hotkey;
    std::string name;
    std::string description;
};

struct string_var_input_params {
    int width = 0;
    std::string label;
    std::string default_text;
    std::string description;
    std::string identifier;
};

struct training_option_entry {
    std::string id;
    std::string label;
    bool enabled = false;
};

struct temp_order_entry_data {
    int retval = 0;
    char hotkey = 0;
    std::string label;
};

struct chat_activity_entry_data {
    int retval = 0;
    char hotkey = 0;
    std::string label;
};

struct chat_menu_entry_data {
    int retval = 0;
    bool enabled = false;
    char hotkey = 0;
    std::string label;
};

struct game_chat_context {
    std::vector<Creature *> available;
    std::vector<npc *> followers;
    std::vector<npc *> guards;
    std::vector<npc *> available_for_activities;
    std::vector<vehicle *> animal_vehicles;
    std::vector<vehicle *> following_vehicles;
    std::vector<vehicle *> magic_vehicles;
    std::vector<vehicle *> magic_following_vehicles;
    std::vector<chat_menu_entry_data> chat_entries;
    int volume = 0;
};

struct vehicle_part_install_candidate {
    item_location location;
    bool supplied_by_mechanic = false;
    int item_cost = 0;
    int labor_cost = 0;
    int total_cost = 0;
};

enum npc_chat_menu {
    NPC_CHAT_DONE,
    NPC_CHAT_TALK,
    NPC_CHAT_YELL,
    NPC_CHAT_EMOTE,
    NPC_CHAT_START_SEMINAR,
    NPC_CHAT_SENTENCE,
    NPC_CHAT_GUARD,
    NPC_CHAT_MOVE_TO_POS,
    NPC_CHAT_FOLLOW,
    NPC_CHAT_AWAKE,
    NPC_CHAT_MOUNT,
    NPC_CHAT_DISMOUNT,
    NPC_CHAT_DANGER,
    NPC_CHAT_ORDERS,
    NPC_CHAT_NO_GUNS,
    NPC_CHAT_PULP,
    NPC_CHAT_FOLLOW_CLOSE,
    NPC_CHAT_MOVE_FREELY,
    NPC_CHAT_SLEEP,
    NPC_CHAT_FORBID_ENGAGE,
    NPC_CHAT_CLEAR_OVERRIDES,
    NPC_CHAT_ANIMAL_VEHICLE_FOLLOW,
    NPC_CHAT_ANIMAL_VEHICLE_STOP_FOLLOW,
    NPC_CHAT_COMMAND_MAGIC_VEHICLE_FOLLOW,
    NPC_CHAT_COMMAND_MAGIC_VEHICLE_STOP_FOLLOW,
    NPC_CHAT_ACTIVITIES,
    NPC_CHAT_ACTIVITIES_MOVE_LOOT,
    NPC_CHAT_ACTIVITIES_BUTCHERY,
    NPC_CHAT_ACTIVITIES_CHOP_PLANKS,
    NPC_CHAT_ACTIVITIES_CHOP_TREES,
    NPC_CHAT_ACTIVITIES_CONSTRUCTION,
    NPC_CHAT_ACTIVITIES_CRAFT,
    NPC_CHAT_ACTIVITIES_DISASSEMBLY,
    NPC_CHAT_ACTIVITIES_FARMING,
    NPC_CHAT_ACTIVITIES_FISHING,
    NPC_CHAT_ACTIVITIES_MINING,
    NPC_CHAT_ACTIVITIES_MOPPING,
    NPC_CHAT_ACTIVITIES_READ_REPEATEDLY,
    NPC_CHAT_ACTIVITIES_STUDY,
    NPC_CHAT_ACTIVITIES_VEHICLE_DECONSTRUCTION,
    NPC_CHAT_ACTIVITIES_VEHICLE_REPAIR,
    NPC_CHAT_ACTIVITIES_UNASSIGN
};

// Shared state and helpers defined in dialogue_helpers.cpp
std::map<std::string, json_talk_topic> &talk_topics_map();
bool friendly_teacher( const Character &student, const Character &teacher );
void run_eoc_vector( const std::vector<effect_on_condition_id> &eocs, const dialogue &d );
std::vector<effect_on_condition_id> load_eoc_vector( const JsonObject &jo, std::string_view member,
        std::string_view src );
std::vector<eoc_entry> load_eoc_vector_id_and_var( const JsonObject &jo, std::string_view member,
        std::string_view src );
void process_eoc( const effect_on_condition_id &eoc, dialogue &d, time_duration time_in_future );
void queue_eocs( const std::vector<eoc_entry> &eocs, dialogue &d, dialogue newDialog,
                 const duration_or_var &dov_time, bool random_time );
void run_eocs( const std::vector<eoc_entry> &eocs, dialogue &d, dialogue newDialog,
               const std::optional<dbl_or_var> &iterations,
               const std::optional<std::function<bool( dialogue & )>> &cond );

std::unique_ptr<talker> get_talker( const dialogue &d, const std::optional<str_or_var> &var,
                                    std::optional<var_info> loc, bool parent_beta );
Character *get_character_from_id( const std::string &id_str, ccb::sim::WorldRuntime *world );
void run_item_eocs( const dialogue &d, bool is_npc, const std::vector<item_location> &items,
                    std::string_view option, const std::vector<effect_on_condition_id> &true_eocs,
                    const std::vector<effect_on_condition_id> &false_eocs,
                    const std::vector<item_search_data> &data,
                    const item_menu &f, const item_menu_mul &f_mul );
void expand_dialogue_variable_tags( std::string &text, const dialogue &d );
void popup_dialogue_message( ccb::sim::WorldRuntime *world, const std::string &message,
                             PopupFlags flags );
std::string bye_message( const npc *npc_actor );
int topic_category( const talk_topic &the_topic );
const talk_topic &special_talk( const std::string &action );
int total_price( const_talker const &seller, const itype_id &item_type );
int parse_mod( const_dialogue const &d, const std::string &attribute, int factor );
talk_topic load_inline_topic( const JsonObject &jo, std::string_view src );
void translate_linked_items( visitable &items, const tripoint_rel_ms &offset );
void translate_submap_linked_items( submap &sm, const tripoint_rel_ms &offset );
talk_effect_fun_t::func apply_dialogue_map_update( mission_target_params target_params,
        std::vector<str_or_var> update_ids, std::optional<var_info> target_var,
        duration_or_var dov_time_in_future, str_or_var key );
void map_add_item( map &here, item &it, tripoint_abs_ms target_pos );
void receive_item( const itype_id &item_id, int count, const itype_id &container_id,
                   const dialogue &d, bool suppress_message,
                   const std::vector<std::string> &flags, bool add_talker = true,
                   const tripoint_abs_ms &p = tripoint_abs_ms::zero, bool force_equip = false );
void receive_item_group( const item_group_id &group_id, const dialogue &d, bool suppress_message,
                         const std::vector<std::string> &flags, bool add_talker = true,
                         const tripoint_abs_ms &p = tripoint_abs_ms::zero, bool force_equip = false );

// Chat helpers defined in dialogue_chat.cpp
std::vector<training_option_entry> build_training_options( const Character &c );
std::string build_temp_orders_footer( const std::vector<npc *> &npc_list );
std::vector<temp_order_entry_data> build_temp_order_entries( const npc &guy );
bool apply_temp_order_choice( int chosen_ret, const std::vector<npc *> &npc_list );
const std::vector<chat_activity_entry_data> &get_npc_activity_entries();
bool build_game_chat_context( ccb::sim::WorldRuntime &world,
                              const std::optional<tripoint_bub_ms> &p, game_chat_context &ctx );
void start_seminar_for_selection( Character &player_character, const std::vector<npc *> &followers,
                                  const std::string &t );
bool apply_game_chat_move_to_pos( ccb::sim::WorldRuntime &world,
                                  const std::vector<npc *> &followers, int npcselect,
                                  const tripoint_bub_ms &pos, std::string &yell_msg );
void apply_game_chat_guard( const std::vector<npc *> &followers, int npcselect,
                            std::string &yell_msg );
void apply_game_chat_follow( const std::vector<npc *> &guards, int npcselect,
                             std::string &yell_msg );
void apply_game_chat_simple_team_order( int menu_ret, const std::vector<npc *> &followers,
                                        std::string &yell_msg );
void apply_game_chat_vehicle_order( ccb::sim::WorldRuntime &world, int menu_ret );
void apply_game_chat_activity( int activity, const std::vector<npc *> &available_for_activities,
                               const std::vector<int> &npcs_selected );
void finalize_game_chat( ccb::sim::WorldRuntime &world, const std::string &message,
                         const std::string &yell_msg, const std::string &emote_msg,
                         bool is_order, int volume );

// UI prompt wrappers implemented in src/npctalk.cpp
void notify_or_popup_dialogue( const ccb::sim::WorldRuntime *world, const std::string &source,
                               const std::string &msg, PopupFlags flags = PF_NONE );
std::vector<int> npcs_select_menu( ccb::sim::WorldRuntime *world,
                                   const std::vector<std::string> &names,
                                   const std::string &prompt,
                                   const std::vector<bool> &enabled = {} );
int prompt_pick_bodypart( ccb::sim::WorldRuntime *world, const std::string &title,
                          const std::vector<bodypart_id> &final_bp, bool allow_cancel );
std::optional<tripoint_bub_ms> prompt_query_tile( ccb::sim::WorldRuntime *world, bool is_avatar,
        const std::string &type, tripoint_bub_ms center, const std::string &message, int range,
        bool z_level );
std::optional<tripoint_abs_omt> prompt_query_omt( ccb::sim::WorldRuntime *world, bool is_avatar,
        const std::string &message, const tripoint_abs_omt &target_pos, int distance );
std::optional<std::string> prompt_set_string_var( ccb::sim::WorldRuntime *world,
        const string_var_input_params &params );
item_location prompt_inv_pick_map_item( ccb::sim::WorldRuntime *world,
                                        Character &guy, const std::string &title,
                                        const tripoint_bub_ms &center, int min_radius,
                                        int max_radius, bool accessible,
                                        const item_location_filter &filter );
drop_locations prompt_inv_multipick_map_items( ccb::sim::WorldRuntime *world,
        Character &guy, const std::string &title,
        const tripoint_bub_ms &center, int min_radius,
        int max_radius, bool accessible,
        const item_location_filter &filter );

// UI prompt and vehicle service helpers between src/npctalk_funcs.cpp and npctalk_funcs_*.cpp
void notify_or_popup_funcs( const ccb::sim::WorldRuntime *world, const std::string &source,
                            const std::string &msg );
npc *pick_follower_npc( ccb::sim::WorldRuntime *world );
std::optional<std::string> choose_vehicle_part_variant_prompt( ccb::sim::WorldRuntime *world,
        const vpart_info &part );
std::optional<int> choose_vehicle_part_direction_prompt( map &here, vehicle &veh,
        const tripoint_rel_ms &mount, const vpart_info &part );
std::optional<vehicle_part_install_candidate> choose_vehicle_part_source_prompt(
    ccb::sim::WorldRuntime *world,
    const std::vector<vehicle_part_install_candidate> &candidates,
    const time_duration &install_time );
std::vector<vehicle_part_install_candidate> choose_vehicle_part_batch_sources_prompt(
    const ccb::sim::WorldRuntime *world,
    const std::vector<vehicle_part_install_candidate> &candidates, size_t count );

vehicle *marked_vehicle_part_repair_target( map &here );
bool vehicle_part_repair_is_selectable( const vehicle_part &part );
void execute_vehicle_part_repair_service( map &here, npc &p, Character &player_character,
        vehicle &veh, const std::string &vehicle_snapshot, int part_index );
void execute_vehicle_part_remove_service( map &here, npc &p, Character &player_character,
        vehicle &veh, const std::string &vehicle_snapshot, int part_index );
void execute_vehicle_part_install_service( map &here, npc &p, Character &player_character,
        vehicle &veh, const std::string &vehicle_snapshot,
        const trade_item_locations &trade_items, const vpart_id &part_id, bool batch,
        const point_rel_ms &mount, const std::vector<point_rel_ms> &batch_mounts,
        int mount_level );

namespace talk_effect_fun
{
talk_effect_fun_t::func f_companion_mission( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_add_effect( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc );
talk_effect_fun_t::func f_remove_effect( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_trait( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc );
talk_effect_fun_t::func f_activate_trait( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_deactivate_trait( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_remove_trait( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc );
talk_effect_fun_t::func f_remove_category( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_remove_mutation_type( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_learn_martial_art( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_forget_martial_art( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_mutate( const JsonObject &jo, std::string_view member,
                                  std::string_view, bool is_npc );
talk_effect_fun_t::func f_mutate_category( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_mutate_towards( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_set_trait_purifiability( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_bionic( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc );
talk_effect_fun_t::func f_lose_bionic( const JsonObject &jo, std::string_view member,
                                       std::string_view, bool is_npc );
talk_effect_fun_t::func f_pick_bodypart( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_wound( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc );
talk_effect_fun_t::func f_recalculate_enchantment_cache( const JsonObject &, std::string_view,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_remove_wound( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_var( const JsonObject &jo, std::string_view member,
                                   std::string_view, bool is_npc );
talk_effect_fun_t::func f_remove_var( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc );
talk_effect_fun_t f_spawn_item( const JsonObject &jo, std::string_view member,
                                std::string_view );
talk_effect_fun_t::func f_quote_npc_trade_item( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_u_buy_item( const JsonObject &jo, std::string_view member,
                                      std::string_view src );
talk_effect_fun_t::func f_u_sell_item( const JsonObject &jo, std::string_view member,
                                       std::string_view src );
talk_effect_fun_t::func f_consume_item( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc );
talk_effect_fun_t::func f_consume_item_sum( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_remove_item_with( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_u_spend_cash( const JsonObject &jo, std::string_view member,
                                        std::string_view src );
talk_effect_fun_t::func f_npc_change_faction( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_npc_change_class( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_change_faction_rep( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_add_debt( const JsonObject &jo, std::string_view member,
                                    std::string_view );
talk_effect_fun_t::func f_npc_rules_menu();
talk_effect_fun_t::func f_toggle_npc_rule( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_set_npc_rule( const JsonObject &jo, std::string_view member,
                                        std::string_view );
talk_effect_fun_t::func f_clear_npc_rule( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_npc_engagement_rule( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_npc_aim_rule( const JsonObject &jo, std::string_view member,
                                        std::string_view );
talk_effect_fun_t::func f_npc_cbm_reserve_rule( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_npc_cbm_recharge_rule( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_location_variable( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_dimension_name( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_location_variable_adjust( const JsonObject &jo,
        std::string_view member, std::string_view );
talk_effect_fun_t::func f_transform_radius( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_explosion( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc );
talk_effect_fun_t::func f_query_tile( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc );
talk_effect_fun_t::func f_query_omt( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc );
talk_effect_fun_t::func f_choose_adjacent_highlight( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_mirror_coordinates( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_transform_line( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_place_override( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_clear_dimension( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_mapgen_update( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_alter_timed_events( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_revert_location( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_copy_location( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_npc_goal( const JsonObject &jo, std::string_view member,
                                    std::string_view src, bool is_npc );
talk_effect_fun_t::func f_guard_pos( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc );
talk_effect_fun_t::func f_bulk_trade_accept( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_npc_gets_item( bool to_use );
talk_effect_fun_t::func f_add_mission( const JsonObject &jo, std::string_view member,
                                       std::string_view );
talk_effect_fun_t::func f_u_buy_monster( const JsonObject &jo, std::string_view member,
        std::string_view src );
talk_effect_fun_t::func f_level_spell_class( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_learn_recipe( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc );
talk_effect_fun_t::func f_forget_recipe( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_turn_cost( const JsonObject &jo, std::string_view member,
                                     std::string_view );
talk_effect_fun_t::func f_npc_first_topic( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_message( const JsonObject &jo, std::string_view member,
                                   std::string_view, bool is_npc );
talk_effect_fun_t::func f_assign_activity( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_wet( const JsonObject &jo, std::string_view member,
                                   std::string_view, bool is_npc );
talk_effect_fun_t::func f_open_dialogue( const JsonObject &jo, std::string_view member,
        std::string_view src );
talk_effect_fun_t::func f_take_control( const JsonObject &jo, std::string_view,
                                        std::string_view src );
talk_effect_fun_t::func f_take_control_menu();
talk_effect_fun_t::func f_make_radio_representative( bool is_beta );
talk_effect_fun_t::func f_sound_effect( const JsonObject &jo, std::string_view member,
                                        std::string_view );
talk_effect_fun_t::func f_give_achievment( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_signal_hordes( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_cast_spell( const JsonObject &jo, std::string_view member,
                                      std::string_view src, bool is_npc );
talk_effect_fun_t::func f_attack( const JsonObject &jo, std::string_view member,
                                  std::string_view, bool is_npc );
talk_effect_fun_t::func f_ranged_attack( bool is_npc );
talk_effect_fun_t::func f_die( bool is_npc );
talk_effect_fun_t::func f_die_advanced( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc );
talk_effect_fun_t::func f_cancel_activity( bool is_npc );
talk_effect_fun_t::func f_prevent_death( bool is_npc );
talk_effect_fun_t::func f_lightning();
talk_effect_fun_t::func f_next_weather();
talk_effect_fun_t::func f_copy_var( const JsonObject &jo, std::string_view member,
                                    std::string_view );
talk_effect_fun_t::func f_set_string_var( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_sample_range( const JsonObject &jo, std::string_view member,
                                        std::string_view );
talk_effect_fun_t::func f_set_condition( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_set_item_category_spawn_rates( const JsonObject &jo,
        std::string_view member, std::string_view );
talk_effect_fun_t::func f_assign_mission( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_finish_mission( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_remove_active_mission( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_offer_mission( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_set_flag( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc );
talk_effect_fun_t::func f_unset_flag( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc );
talk_effect_fun_t::func f_set_fault( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc );
talk_effect_fun_t::func f_set_random_fault_of_type( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_activate( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc );
talk_effect_fun_t::func f_math( const JsonObject &jo, std::string_view member,
                                std::string_view );
talk_effect_fun_t::func f_transform_item( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_set_browsed( const JsonObject &jo, std::string_view member,
                                       std::string_view );
talk_effect_fun_t::func f_make_sound( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc );
talk_effect_fun_t::func f_run_eocs( const JsonObject &jo, std::string_view member,
                                    std::string_view src );
talk_effect_fun_t::func f_run_eoc_selector( const JsonObject &jo, std::string_view member,
        std::string_view src );
talk_effect_fun_t::func f_run_npc_eocs( const JsonObject &jo, std::string_view member,
                                        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_run_monster_eocs( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_run_vehicle_eocs( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_run_fixed_zone_eocs( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_run_inv_eocs( const JsonObject &jo, std::string_view member,
                                        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_map_run_item_eocs( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_map_run_eocs( const JsonObject &jo, std::string_view member,
                                        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_set_talker( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc );
talk_effect_fun_t::func f_weighted_list_eocs( const JsonObject &jo, std::string_view member,
        std::string_view src );
talk_effect_fun_t::func f_if( const JsonObject &jo, std::string_view member,
                              std::string_view src );
talk_effect_fun_t::func f_switch( const JsonObject &jo, std::string_view member,
                                  std::string_view src );
talk_effect_fun_t::func f_foreach( const JsonObject &jo, std::string_view member,
                                   std::string_view src );
talk_effect_fun_t::func f_roll_remainder( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_set_fac_relation( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_morale( const JsonObject &jo, std::string_view member,
                                      std::string_view, bool is_npc );
talk_effect_fun_t::func f_lose_morale( const JsonObject &jo, std::string_view member,
                                       std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_addiction( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_lose_addiction( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_vomit( bool is_npc );
talk_effect_fun_t::func f_fall_asleep( const JsonObject &jo, std::string_view member,
                                       std::string_view, bool is_npc );
talk_effect_fun_t::func f_heal_all( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc );
talk_effect_fun_t::func f_hurt_all( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc );
talk_effect_fun_t::func f_fill_stomach( const JsonObject &jo, std::string_view member,
                                        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_marlossify( bool is_npc,
                                      const std::optional<var_info> &target_var = std::nullopt );
talk_effect_fun_t::func f_marlossify_location( const JsonObject &jo, std::string_view member,
        std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_memorial( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc );
talk_effect_fun_t::func f_add_faction_trust( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_custom_light_level( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_knockback( const JsonObject &jo, std::string_view member,
                                     std::string_view, bool is_npc );
talk_effect_fun_t::func f_give_equipment( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_deal_damage( const JsonObject &jo, std::string_view member,
                                       std::string_view, bool is_npc );
talk_effect_fun_t::func f_spawn_monster( const JsonObject &jo, std::string_view member,
        std::string_view src, bool is_npc );
talk_effect_fun_t::func f_spawn_npc( const JsonObject &jo, std::string_view member,
                                     std::string_view src, bool is_npc );
talk_effect_fun_t::func f_set_trap( const JsonObject &jo, std::string_view member,
                                    std::string_view );
talk_effect_fun_t::func f_set_terrain( const JsonObject &jo, std::string_view member,
                                       std::string_view );
talk_effect_fun_t::func f_set_furniture( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_field( const JsonObject &jo, std::string_view member,
                                 std::string_view, bool is_npc );
talk_effect_fun_t::func f_emit( const JsonObject &jo, std::string_view member,
                                std::string_view, bool is_npc );
talk_effect_fun_t::func f_reveal_map( const JsonObject &jo, std::string_view member,
                                      std::string_view );
talk_effect_fun_t::func f_reveal_route( const JsonObject &jo, std::string_view member,
                                        std::string_view );
talk_effect_fun_t::func f_closest_city( const JsonObject &jo, std::string_view member,
                                        std::string_view );
talk_effect_fun_t::func f_pickup_items( const JsonObject &jo, std::string_view member,
                                        std::string_view, bool is_npc );
talk_effect_fun_t::func f_teleport( const JsonObject &jo, std::string_view member,
                                    std::string_view, bool is_npc );
talk_effect_fun_t::func f_travel_to_dimension( const JsonObject &jo, std::string_view member,
        std::string_view );
talk_effect_fun_t::func f_wants_to_talk( bool is_npc );
talk_effect_fun_t::func f_trigger_event( const JsonObject &jo, std::string_view member,
        std::string_view );
} // namespace talk_effect_fun

mission *resolve_live_mission( const ccb::sim::WorldRuntime *world,
                               const mission_dialogue::mission_selection_identity &identity );

} // namespace ccb::internal::dialogue_split

namespace mission_dialogue
{
bool clear_mission_for_character( npc &p, Character &u, mission *miss, dialogue *d,
                                  bool update_legacy_selection = true );
talk_function::teach_domain selected_training_domain( const dialogue &conversation, const npc &p );
} // namespace mission_dialogue

#endif // CATA_SRC_DOMAINS_DIALOGUE_DIALOGUE_INTERNAL_H
