#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_SESSION_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_SESSION_PROMPT_PORT_H

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/character_fwd.h"
#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

class aim_activity_actor;
class color_manager;
class diary;
class end_screen_data;
class faction_manager;
class help;
class item;
class item_location;
class known_magic;
class player_morale;
class safemode;
class spell;
class turret_data;
class vehicle;
struct dialogue;
struct firearm_sweep;
struct itype;
struct talk_topic;
struct vehicle_part;
struct view_action;
enum action_id : int;
enum peek_act : int;

namespace auto_pickup
{
class npc_settings;
} // namespace auto_pickup

namespace cata_mp
{
struct dialogue_view_prompt;
} // namespace cata_mp

namespace ccb::sim::prompts
{

enum class TargetUiMode : int {
    Fire = 0,
    Throw,
    ThrowBlind,
    Turrets,
    TurretManual,
    Reach,
    Spell,
    SelectOnly
};

enum class TargetUiLegalTargets : int {
    Creatures = 0,
    Vehicles,
    Both
};

struct TargetUiRequest {
    Character *you = nullptr;
    TargetUiMode mode = TargetUiMode::Fire;
    TargetUiLegalTargets legal_targets = TargetUiLegalTargets::Creatures;
    item *relevant = nullptr;
    bool defer_target_effects = false;
    bool abort_if_no_targets = false;
    int range = 0;
    int sling_moves = 0;
    const itype *ammo = nullptr;
    turret_data *turret = nullptr;
    const std::vector<vehicle_part *> *vturrets = nullptr;
    vehicle *veh = nullptr;
    spell *casting = nullptr;
    bool no_fail = false;
    bool no_mana = false;
    aim_activity_actor *activity = nullptr;
    bool sweeping = false;
    std::optional<firearm_sweep> *out_selected_sweep = nullptr;
};

struct LookAroundRequest {
    bool show_window = true;
    ccb::protocol::world_coord center_bub;
    ccb::protocol::world_coord start_point_bub;
    bool has_first_point = false;
    bool select_zone = false;
    bool peeking = false;
    bool is_moving_zone = false;
    ccb::protocol::world_coord end_point_bub;
    bool change_lv = true;
};

struct LookAroundResponse {
    std::optional<ccb::protocol::world_coord> position_bub;
    std::optional<peek_act> peek_action;
};

struct DialogueSessionUiConfig {
    bool is_computer = false;
    bool is_not_conversation = false;
    std::string remote_name;
};

// action values: 0 = select, 1 = toggle_hands_free, 2 = toggle_auto, 3 = cancel
struct MartialStyleChoiceDto {
    int action = 3;
    std::string style_id;
};

struct WorldgenPromptData {
    std::string world_name;
    bool advanced_mode = false;
    std::vector<std::string> active_mod_ids;
    std::map<std::string, std::string> world_option_values;
};

/**
 * Pure-L1 session, targeting, dialogue-window, turn-input, and modal-screen
 * prompt port. Registered when interactive legacy menus are active; unregistered
 * runs safely fall back to non-blocking defaults.
 */
class ISessionPromptPort
{
    public:
        virtual ~ISessionPromptPort() = default;

        // Turn input and keybindings
        virtual TurnInputSessionId open_turn_input_session( bool deathcam_mode ) = 0;
        virtual void close_turn_input_session( TurnInputSessionId session_id ) = 0;
        virtual std::string poll_turn_input_action(
            TurnInputSessionId session_id, int timeout_ms ) = 0;
        virtual void set_turn_input_timeout(
            TurnInputSessionId session_id, int timeout_ms ) = 0;
        virtual void reset_turn_input_timeout( TurnInputSessionId session_id ) = 0;
        virtual std::string get_turn_input_category( TurnInputSessionId session_id ) = 0;
        virtual std::string get_turn_input_desc(
            TurnInputSessionId session_id, const std::string &action_id_str ) = 0;
        virtual action_id display_turn_keybindings_menu(
            TurnInputSessionId session_id, bool permit_execute_action ) = 0;
        virtual std::optional<ccb::protocol::world_coord> get_turn_terrain_mouse_coord(
            TurnInputSessionId session_id,
            int offset_x,
            int offset_y,
            bool center_cursor ) = 0;
        virtual void log_turn_unknown_command( TurnInputSessionId session_id ) = 0;
        virtual std::optional<ccb::protocol::world_coord> get_active_gamepad_stick_delta() = 0;
        virtual std::string poll_default_mode_action( int timeout_ms ) = 0;
        virtual action_id display_keybindings_menu( bool permit_execute_action ) = 0;

        // Interactive item/reload menus on active play session
        virtual void inv_map_splice_item_into(
            const std::function<bool( const item & )> &filter,
            const std::string &title,
            int radius,
            const std::string &none_message,
            item_location &out_selected ) = 0;
        virtual void inv_map_splice_loc_into(
            const std::function<bool( const item_location & )> &filter,
            const std::string &title,
            int radius,
            const std::string &none_message,
            item_location &out_selected ) = 0;
        virtual void reload_item_menu() = 0;
        virtual void item_action_menu_default() = 0;
        virtual void item_action_menu_for( const item_location &loc ) = 0;

        // Targeting and look-around
        virtual std::vector<ccb::protocol::world_coord> run_target_ui(
            const TargetUiRequest &req ) = 0;
        virtual std::optional<ccb::protocol::world_coord> look_around_simple() = 0;
        virtual void look_around_ext_into(
            LookAroundRequest &req,
            LookAroundResponse &out_res,
            std::optional<view_action> *out_selection ) = 0;

        // Dialogue and multiplayer dialogue sessions
        virtual void run_dialogue_conversation_loop(
            dialogue &d, const DialogueSessionUiConfig &cfg ) = 0;
        virtual DialogueSessionId open_dialogue_ui_session(
            const DialogueSessionUiConfig &cfg ) = 0;
        virtual void close_dialogue_ui_session( DialogueSessionId session_id ) = 0;
        virtual void run_dialogue_opt_into(
            dialogue &d,
            DialogueSessionId session_id,
            const talk_topic &topic,
            talk_topic &out_next ) = 0;
        virtual void update_mp_dialogue_session(
            DialogueSessionId session_id,
            bool reset,
            const cata_mp::dialogue_view_prompt &prompt ) = 0;
        virtual void query_mp_client_dialogue_prompt(
            DialogueSessionId session_id, const cata_mp::dialogue_view_prompt &prompt ) = 0;

        // Character, magic, martial arts, teleport, videogame, and session dialogs
        virtual spell *select_known_spell_ptr( known_magic &km, Character &guy ) = 0;
        virtual std::optional<MartialStyleChoiceDto> query_martial_style_choice_dto(
            const Character &who, std::optional<unsigned int> activating_bionic ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_teleport_location(
            const std::vector<std::pair<ccb::protocol::world_coord, std::string>> &known_teleporters ) = 0;
        virtual bool play_videogame_ui(
            const std::string &function_name,
            std::map<std::string, std::string> &game_data,
            int &score ) = 0;
        virtual void show_character_info( Character &who, bool customize_character ) = 0;
        virtual bool show_medical_menu( Character &who ) = 0;
        virtual void show_power_bionics( Character &who ) = 0;
        virtual void show_power_mutations( Character &who ) = 0;
        virtual void show_missions_list() = 0;
        virtual void show_morale_ui(
            player_morale &morale, int focus_eq, int pain_penalty, int sleepiness_penalty ) = 0;
        virtual void show_factions_ui( const faction_manager &mgr ) = 0;
        virtual void show_diary_ui( diary *d ) = 0;
        virtual void show_help_ui( const help &h ) = 0;
        virtual void show_scores_ui() = 0;
        virtual std::string show_end_screen_ui( end_screen_data &es, bool actually_dead ) = 0;
        virtual void poll_activity_interrupt_ui( int timeout_ms ) = 0;
        virtual void show_bodygraph( const Character &u, const std::string &bg_id ) = 0;
        virtual void show_follower_rules_ui( npc *guy ) = 0;
        virtual void show_safemode_ui( safemode &sm ) = 0;
        virtual void show_safemode_custom_ui(
            safemode &sm, const std::string &custom_name, bool is_safemode ) = 0;
        virtual void show_auto_pickup_player_ui() = 0;
        virtual void show_auto_pickup_npc_ui(
            auto_pickup::npc_settings &settings, const std::string &name ) = 0;
        virtual void show_auto_note_ui() = 0;
        virtual void show_color_manager_ui( color_manager &cm ) = 0;
        virtual void show_distraction_manager_ui() = 0;
        virtual void show_panel_adm_ui() = 0;
        virtual std::string show_options_ui(
            bool ingame, bool world_options_only, bool with_tabs ) = 0;
        virtual void show_active_world_mods_ui(
            const std::vector<std::string> &mod_ids ) = 0;
        virtual void show_debug_menu() = 0;
        virtual void open_mp_chat() = 0;
        virtual void open_mp_session_menu() = 0;
        virtual void cycle_option_next_by_name( const std::string &option_name ) = 0;
        virtual bool prompt_worldgen_setup( WorldgenPromptData &data ) = 0;
};

TurnInputSessionId open_turn_input_session( bool deathcam_mode );
void close_turn_input_session( TurnInputSessionId session_id );
std::string poll_turn_input_action( TurnInputSessionId session_id, int timeout_ms = -1 );
void set_turn_input_timeout( TurnInputSessionId session_id, int timeout_ms );
void reset_turn_input_timeout( TurnInputSessionId session_id );
std::string get_turn_input_category( TurnInputSessionId session_id );
std::string get_turn_input_desc(
    TurnInputSessionId session_id, const std::string &action_id_str );
action_id display_turn_keybindings_menu(
    TurnInputSessionId session_id, bool permit_execute_action = true );
std::optional<ccb::protocol::world_coord> get_turn_terrain_mouse_coord(
    TurnInputSessionId session_id,
    int offset_x,
    int offset_y,
    bool center_cursor = true );
void log_turn_unknown_command( TurnInputSessionId session_id );
std::optional<ccb::protocol::world_coord> get_active_gamepad_stick_delta();
std::string poll_default_mode_action( int timeout_ms );
action_id display_keybindings_menu( bool permit_execute_action = false );

void inv_map_splice_item_into(
    const std::function<bool( const item & )> &filter,
    const std::string &title,
    int radius,
    const std::string &none_message,
    item_location &out_selected );
void inv_map_splice_loc_into(
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    int radius,
    const std::string &none_message,
    item_location &out_selected );
void reload_item_menu();
void item_action_menu_default();
void item_action_menu_for( const item_location &loc );

std::vector<ccb::protocol::world_coord> run_target_ui( const TargetUiRequest &req );
std::optional<ccb::protocol::world_coord> look_around_simple();
void look_around_ext_into(
    LookAroundRequest &req,
    LookAroundResponse &out_res,
    std::optional<view_action> *out_selection = nullptr );

void run_dialogue_conversation_loop(
    dialogue &d, const DialogueSessionUiConfig &cfg );
DialogueSessionId open_dialogue_ui_session( const DialogueSessionUiConfig &cfg );
void close_dialogue_ui_session( DialogueSessionId session_id );
void run_dialogue_opt_into(
    dialogue &d, DialogueSessionId session_id, const talk_topic &topic, talk_topic &out_next );
void update_mp_dialogue_session(
    DialogueSessionId session_id,
    bool reset,
    const cata_mp::dialogue_view_prompt &prompt );
void query_mp_client_dialogue_prompt(
    DialogueSessionId session_id, const cata_mp::dialogue_view_prompt &prompt );

spell *select_known_spell_ptr( known_magic &km, Character &guy );
std::optional<MartialStyleChoiceDto> query_martial_style_choice_dto(
    const Character &who, std::optional<unsigned int> activating_bionic = std::nullopt );
std::optional<ccb::protocol::world_coord> choose_teleport_location(
    const std::vector<std::pair<ccb::protocol::world_coord, std::string>> &known_teleporters );
bool play_videogame_ui(
    const std::string &function_name,
    std::map<std::string, std::string> &game_data,
    int &score );
void show_character_info( Character &who, bool customize_character = false );
bool show_medical_menu( Character &who );
void show_power_bionics( Character &who );
void show_power_mutations( Character &who );
void show_missions_list();
void show_morale_ui(
    player_morale &morale, int focus_eq, int pain_penalty, int sleepiness_penalty );
void show_factions_ui( const faction_manager &mgr );
void show_diary_ui( diary *d );
void show_help_ui( const help &h );
void show_scores_ui();
std::string show_end_screen_ui( end_screen_data &es, bool actually_dead = true );
void poll_activity_interrupt_ui( int timeout_ms = 0 );
void show_bodygraph( const Character &u, const std::string &bg_id = {} );
void show_follower_rules_ui( npc *guy );
void show_safemode_ui( safemode &sm );
void show_safemode_custom_ui(
    safemode &sm, const std::string &custom_name, bool is_safemode );
void show_auto_pickup_player_ui();
void show_auto_pickup_npc_ui(
    auto_pickup::npc_settings &settings, const std::string &name );
void show_auto_note_ui();
void show_color_manager_ui( color_manager &cm );
void show_distraction_manager_ui();
void show_panel_adm_ui();
std::string show_options_ui(
    bool ingame = false, bool world_options_only = false, bool with_tabs = true );
void show_active_world_mods_ui( const std::vector<std::string> &mod_ids );
void show_debug_menu();
void open_mp_chat();
void open_mp_session_menu();
void cycle_option_next_by_name( const std::string &option_name );
bool prompt_worldgen_setup( WorldgenPromptData &data );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_SESSION_PROMPT_PORT_H
