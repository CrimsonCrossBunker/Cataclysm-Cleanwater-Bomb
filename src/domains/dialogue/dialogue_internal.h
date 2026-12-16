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
#include "domains/dialogue/dialogue_predicates.h" // IWYU pragma: export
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

namespace ccb::internal::dialogue_split
{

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
Character *get_character_from_id( const std::string &id_str, ccb::sim::WorldRuntime *world );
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
