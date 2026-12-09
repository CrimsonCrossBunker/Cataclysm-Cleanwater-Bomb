#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_DEBUG_MENU_SPLIT_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_DEBUG_MENU_SPLIT_INTERNAL_H

#include "domains/systems/debug_menu.h"

#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/menus/overmap_sidebar_ui.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <iterator>
#include <list>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/game/action.h"
#include "activities/activity_tracker.h"
#include "avatar.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "legacy_frontends/menus/calendar_ui.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/debug_actions_table.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/cata_shader.h"

    #include "legacy_frontends/sdl/sdl_utils.h"
    #include "legacy_frontends/sdl/sdltiles.h"
    #include "legacy_frontends/sdl/shader_tint_self_test.h"
    #include "legacy_frontends/sdl/tile_tint.h"
#endif
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/color.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/display.h"
#include "domains/character/player_session_state.h"
#include "domains/character/effect.h"
#include "domains/systems/end_screen.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion_light.h"
#include "domains/npc/faction.h"
#include "domains/systems/filesystem.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/items/game_inventory.h"
#include "domains/systems/global_vars.h"
#include "imgui/imgui.h"
#include "legacy_frontends/imgui/imgui_demo.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/list.h"
#include "domains/systems/localized_comparator.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_loader.h"
#include "scripting/lua_platform/lua_platform_runtime.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_extras.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/mapgen.h"
#include "domains/systems/mapgendata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_class.h"
#include "domains/npc/npc_opinion.h"
#include "domains/npc/npctalk.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/tgz_archiver.h"
#include "domains/systems/timed_event.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/combat/vfx_emit.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/weighted_list.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/game/worldfactory.h"
#include "domains/systems/zzip.h"
#include "domains/systems/zzip_stack.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/sdl_wrappers.h"
#endif

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "


namespace debug_menu
{

inline const achievement_id achievement_achievement_arcade_mode( "achievement_arcade_mode" );

inline const bodypart_str_id body_part_no_a_real_part( "no_a_real_part" );

inline const efftype_id effect_asthma( "asthma" );
inline const efftype_id effect_bleed( "bleed" );

inline const faction_id faction_no_faction( "no_faction" );
inline const faction_id faction_your_followers( "your_followers" );

inline const itype_id itype_architect_cube( "architect_cube" );
inline const itype_id itype_debug_backpack( "debug_backpack" );

inline const matype_id style_none( "style_none" );

inline const mongroup_id GROUP_DEBUG_EXACTLY_ONE( "GROUP_DEBUG_EXACTLY_ONE" );

inline const morale_type morale_perm_debug( "morale_perm_debug" );

inline const mtype_id mon_generator( "mon_generator" );

inline const trait_id trait_ASTHMA( "ASTHMA" );
inline const trait_id trait_DEBUG_BIONICS( "DEBUG_BIONICS" );
inline const trait_id trait_DEBUG_CLAIRVOYANCE( "DEBUG_CLAIRVOYANCE" );
inline const trait_id trait_DEBUG_CLOAK( "DEBUG_CLOAK" );
inline const trait_id trait_DEBUG_HS( "DEBUG_HS" );
inline const trait_id trait_DEBUG_LIGHT( "DEBUG_LIGHT" );
inline const trait_id trait_DEBUG_LS( "DEBUG_LS" );
inline const trait_id trait_DEBUG_MANA( "DEBUG_MANA" );
inline const trait_id trait_DEBUG_MIND_CONTROL( "DEBUG_MIND_CONTROL" );
inline const trait_id trait_DEBUG_NODMG( "DEBUG_NODMG" );
inline const trait_id trait_DEBUG_NOTEMP( "DEBUG_NOTEMP" );
inline const trait_id trait_DEBUG_SPEED( "DEBUG_SPEED" );
inline const trait_id trait_DEBUG_STAMINA( "DEBUG_STAMINA" );
inline const trait_id trait_NONE( "NONE" );


class mission_debug
{
    private:
        // Doesn't actually "destroy" the mission, just removes assignments
        static void remove_mission( mission &m );
    public:
        static void edit_mission( mission &m );
        static void edit( Character &who );
        static void edit_player();
        static void edit_npc( npc &who );
        static std::string describe( const mission &m );
};


void prompt_map_reveal( const std::optional<tripoint_abs_omt> &p );
int player_uilist();
tripoint_abs_ms player_picks_tile();
void monster_ammo_edit( monster &mon );
std::string query_var_value_text();
void edit_vars( std::string const &title, global_variables::impl_t &vars );
void run_eoc_menu( Creature * = nullptr, bool = false );
int creature_uilist();
void monster_edit_menu();
int info_uilist();
int game_uilist();
int vehicle_uilist();
int teleport_uilist();
int spawning_uilist();
int map_uilist();
int quick_setup_uilist();
int faction_uilist();
int dialogue_uilist();
std::optional<debug_menu_index> debug_menu_uilist();
void spell_description( std::tuple<spell_type, int, std::string> &spl_data, int width, Character &chrc );
void change_spells( Character &character );
void spawn_artifact();
void teleport_short();
void teleport_long();
void teleport_overmap( bool specific_coordinates = false );
void teleport_city();
void spawn_nested_mapgen();
void control_npc_menu();
void character_edit_stats_menu( Character &you );
void character_edit_needs_menu( Character &you );
void character_edit_hp_menu( Character &you );
void character_edit_opinion_menu( npc *np );
void character_edit_personality_menu( npc *np );
void character_edit_desc_menu( Character &you );
faction *select_faction();
void character_edit_menu();
void faction_edit_opinion_menu( faction *fac );
void faction_edit_larder_menu( faction *fac );
void faction_edit_menu();
std::string mission_status_string( mission::mission_status status );
void add_header( uilist &mmenu, const std::string &str );
bool remove_from_vec( std::vector<mission *> &vec, mission *m );
void draw_benchmark( int max_difference );
#if defined(TILES)
void run_shader_tint_self_test();
#endif
void debug_menu_game_state();
void debug_menu_spawn_vehicle();
void display_talk_topic();
void debug_menu_force_temperature();
npc *select_follower_to_export();
cata_path prepare_export_dir_and_find_unused_name( const std::string &character_name );
void bleed_self();
void change_weather();
void damage_self();
void game_report();
void generate_effect_list();
void gen_sound();
void vfx_preview();
void import_folower();
void kill_area();
void map_extra();
void print_npc_magic();
void show_sound();
void set_automove();
void spawn_npc();
void spawn_npc_follower();
void spawn_named_npc();
void unlock_all();
void vehicle_battery_charge();
void vehicle_export();
void vehicle_effects();
void wind_direction();
void wind_speed();
void print_overmaps();
void run_imgui_demo();
void write_city_list();
void write_global_vars();

void append_debug_actions_part_1( std::vector<debug_action_entry> &out );
void append_debug_actions_part_2( std::vector<debug_action_entry> &out );
void append_debug_actions_part_3( std::vector<debug_action_entry> &out );
void append_debug_actions_part_4( std::vector<debug_action_entry> &out );
void append_debug_actions_part_5( std::vector<debug_action_entry> &out );
void append_debug_actions_part_6( std::vector<debug_action_entry> &out );
void append_debug_actions_part_7( std::vector<debug_action_entry> &out );
void append_debug_actions_part_8( std::vector<debug_action_entry> &out );
void append_debug_actions_part_9( std::vector<debug_action_entry> &out );
void append_debug_actions_part_10( std::vector<debug_action_entry> &out );
void append_debug_actions_part_11( std::vector<debug_action_entry> &out );

} // namespace debug_menu

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_DEBUG_MENU_SPLIT_INTERNAL_H
