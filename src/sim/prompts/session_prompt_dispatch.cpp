#include "sim/prompts/session_prompt_port.h"

#include <utility>

#include "sim/prompts/prompt_port_registry.h"

namespace ccb::sim::prompts
{

TurnInputSessionId open_turn_input_session( const bool deathcam_mode )
{
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->open_turn_input_session( deathcam_mode );
    }
    return 0;
}

void close_turn_input_session( const TurnInputSessionId session_id )
{
    if( session_id == 0 ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->close_turn_input_session( session_id );
    }
}

std::string poll_turn_input_action(
    const TurnInputSessionId session_id, const int timeout_ms )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            return port->poll_turn_input_action( session_id, timeout_ms );
        }
    }
    return "TIMEOUT";
}

void set_turn_input_timeout( const TurnInputSessionId session_id, const int timeout_ms )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            port->set_turn_input_timeout( session_id, timeout_ms );
        }
    }
}

void reset_turn_input_timeout( const TurnInputSessionId session_id )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            port->reset_turn_input_timeout( session_id );
        }
    }
}

std::string get_turn_input_category( const TurnInputSessionId session_id )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            return port->get_turn_input_category( session_id );
        }
    }
    return {};
}

std::string get_turn_input_desc(
    const TurnInputSessionId session_id, const std::string &action_id_str )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            return port->get_turn_input_desc( session_id, action_id_str );
        }
    }
    return {};
}

action_id display_turn_keybindings_menu(
    const TurnInputSessionId session_id, const bool permit_execute_action )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            return port->display_turn_keybindings_menu( session_id, permit_execute_action );
        }
    }
    return static_cast<action_id>( 0 );
}

std::optional<ccb::protocol::world_coord> get_turn_terrain_mouse_coord(
    const TurnInputSessionId session_id,
    const int offset_x,
    const int offset_y,
    const bool center_cursor )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            return port->get_turn_terrain_mouse_coord(
                       session_id, offset_x, offset_y, center_cursor );
        }
    }
    return std::nullopt;
}

void log_turn_unknown_command( const TurnInputSessionId session_id )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            port->log_turn_unknown_command( session_id );
        }
    }
}

std::optional<ccb::protocol::world_coord> get_active_gamepad_stick_delta()
{
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->get_active_gamepad_stick_delta();
    }
    return std::nullopt;
}

std::string poll_default_mode_action( const int timeout_ms )
{
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->poll_default_mode_action( timeout_ms );
    }
    return "TIMEOUT";
}

action_id display_keybindings_menu( const bool permit_execute_action )
{
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->display_keybindings_menu( permit_execute_action );
    }
    return static_cast<action_id>( 0 );
}

void inv_map_splice_item_into(
    const std::function<bool( const item & )> &filter,
    const std::string &title,
    const int radius,
    const std::string &none_message,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->inv_map_splice_item_into( filter, title, radius, none_message, out_selected );
    }
}

void inv_map_splice_loc_into(
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const int radius,
    const std::string &none_message,
    item_location &out_selected )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->inv_map_splice_loc_into( filter, title, radius, none_message, out_selected );
    }
}

void reload_item_menu()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->reload_item_menu();
    }
}

void item_action_menu_default()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->item_action_menu_default();
    }
}

void item_action_menu_for( const item_location &loc )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->item_action_menu_for( loc );
    }
}

std::vector<ccb::protocol::world_coord> run_target_ui( const TargetUiRequest &req )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return {};
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->run_target_ui( req );
    }
    return {};
}

std::optional<ccb::protocol::world_coord> look_around_simple()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->look_around_simple();
    }
    return std::nullopt;
}

void look_around_ext_into(
    LookAroundRequest &req,
    LookAroundResponse &out_res,
    std::optional<view_action> *const out_selection )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        ( void )out_selection;
        out_res = LookAroundResponse{};
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->look_around_ext_into( req, out_res, out_selection );
        return;
    }
    ( void )out_selection;
    out_res = LookAroundResponse{};
}

void run_dialogue_conversation_loop(
    dialogue &d, const DialogueSessionUiConfig &cfg )
{
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->run_dialogue_conversation_loop( d, cfg );
    }
}

DialogueSessionId open_dialogue_ui_session( const DialogueSessionUiConfig &cfg )
{
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->open_dialogue_ui_session( cfg );
    }
    return 0;
}

void close_dialogue_ui_session( const DialogueSessionId session_id )
{
    if( session_id == 0 ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->close_dialogue_ui_session( session_id );
    }
}

void run_dialogue_opt_into(
    dialogue &d, const DialogueSessionId session_id,
    const talk_topic &topic, talk_topic &out_next )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            port->run_dialogue_opt_into( d, session_id, topic, out_next );
        }
    }
}

void update_mp_dialogue_session(
    const DialogueSessionId session_id,
    const bool reset,
    const cata_mp::dialogue_view_prompt &prompt )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            port->update_mp_dialogue_session( session_id, reset, prompt );
        }
    }
}

void query_mp_client_dialogue_prompt(
    const DialogueSessionId session_id, const cata_mp::dialogue_view_prompt &prompt )
{
    if( session_id != 0 ) {
        if( ISessionPromptPort *const port = session_prompt_port() ) {
            port->query_mp_client_dialogue_prompt( session_id, prompt );
        }
    }
}

spell *select_known_spell_ptr( known_magic &km, Character &guy )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return nullptr;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->select_known_spell_ptr( km, guy );
    }
    return nullptr;
}

std::optional<MartialStyleChoiceDto> query_martial_style_choice_dto(
    const Character &who, const std::optional<unsigned int> activating_bionic )
{
    if( IScriptedPromptDriver *const driver = active_scripted_prompt_driver() ) {
        ScriptedPromptCall call;
        call.kind = ScriptedPromptKind::choose_option;
        call.source = "session::martial_style";
        call.allow_cancel = true;
        const ScriptedPromptDecision dec = driver->handle_prompt( call );
        if( dec.handled ) {
            if( dec.cancelled ) {
                return std::nullopt;
            }
            if( !dec.selected_id.empty() ) {
                return MartialStyleChoiceDto{ 0, dec.selected_id };
            }
            if( dec.selected_retval >= 1 && dec.selected_retval <= 3 ) {
                return MartialStyleChoiceDto{ dec.selected_retval, {} };
            }
            return std::nullopt;
        }
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->query_martial_style_choice_dto( who, activating_bionic );
    }
    return std::nullopt;
}

std::optional<ccb::protocol::world_coord> choose_teleport_location(
    const std::vector<std::pair<ccb::protocol::world_coord, std::string>> &known_teleporters )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return std::nullopt;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->choose_teleport_location( known_teleporters );
    }
    return std::nullopt;
}

bool play_videogame_ui(
    const std::string &function_name,
    std::map<std::string, std::string> &game_data,
    int &score )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->play_videogame_ui( function_name, game_data, score );
    }
    return false;
}

void show_character_info( Character &who, const bool customize_character )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_character_info( who, customize_character );
    }
}

bool show_medical_menu( Character &who )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return false;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->show_medical_menu( who );
    }
    return false;
}

void show_power_bionics( Character &who )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_power_bionics( who );
    }
}

void show_power_mutations( Character &who )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_power_mutations( who );
    }
}

void show_missions_list()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_missions_list();
    }
}

void show_morale_ui(
    player_morale &morale,
    const int focus_eq,
    const int pain_penalty,
    const int sleepiness_penalty )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_morale_ui( morale, focus_eq, pain_penalty, sleepiness_penalty );
    }
}

void show_factions_ui( const faction_manager &mgr )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_factions_ui( mgr );
    }
}

void show_diary_ui( diary *const d )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_diary_ui( d );
    }
}

void show_help_ui( const help &h )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_help_ui( h );
    }
}

void show_scores_ui()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_scores_ui();
    }
}

std::string show_end_screen_ui( end_screen_data &es, const bool actually_dead )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return {};
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->show_end_screen_ui( es, actually_dead );
    }
    return {};
}

void poll_activity_interrupt_ui( const int timeout_ms )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->poll_activity_interrupt_ui( timeout_ms );
    }
}

void show_bodygraph( const Character &u, const std::string &bg_id )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_bodygraph( u, bg_id );
    }
}

void show_follower_rules_ui( npc *const guy )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_follower_rules_ui( guy );
    }
}

void show_safemode_ui( safemode &sm )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_safemode_ui( sm );
    }
}

void show_safemode_custom_ui(
    safemode &sm, const std::string &custom_name, const bool is_safemode )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_safemode_custom_ui( sm, custom_name, is_safemode );
    }
}

void show_auto_pickup_player_ui()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_auto_pickup_player_ui();
    }
}

void show_auto_pickup_npc_ui(
    auto_pickup::npc_settings &settings, const std::string &name )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_auto_pickup_npc_ui( settings, name );
    }
}

void show_auto_note_ui()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_auto_note_ui();
    }
}

void show_color_manager_ui( color_manager &cm )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_color_manager_ui( cm );
    }
}

void show_distraction_manager_ui()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_distraction_manager_ui();
    }
}

void show_panel_adm_ui()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_panel_adm_ui();
    }
}

std::string show_options_ui(
    const bool ingame,
    const bool world_options_only,
    const bool with_tabs )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return {};
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->show_options_ui( ingame, world_options_only, with_tabs );
    }
    return {};
}

void show_active_world_mods_ui( const std::vector<std::string> &mod_ids )
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_active_world_mods_ui( mod_ids );
    }
}

void show_debug_menu()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->show_debug_menu();
    }
}

void open_mp_chat()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->open_mp_chat();
    }
}

void open_mp_session_menu()
{
    if( active_scripted_prompt_driver() != nullptr ) {
        return;
    }
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->open_mp_session_menu();
    }
}

void cycle_option_next_by_name( const std::string &option_name )
{
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        port->cycle_option_next_by_name( option_name );
    }
}

bool prompt_worldgen_setup( WorldgenPromptData &data )
{
    if( ISessionPromptPort *const port = session_prompt_port() ) {
        return port->prompt_worldgen_setup( data );
    }
    return false;
}

} // namespace ccb::sim::prompts
