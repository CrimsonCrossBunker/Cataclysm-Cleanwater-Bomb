#include "legacy_frontends/menus/legacy_prompt_ports.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_type.h"
#include "auto_note.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "bodygraph.h"
#include "cached_options.h"
#include "color.h"
#include "coordinates.h"
#include "debug_menu.h"
#include "dialogue.h"
#include "diary.h"
#include "distraction_manager.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/combat/combat_internal.h"
#include "domains/multiplayer/mp_internal.h"
#include "end_screen.h"
#include "faction.h"
#include "game.h"
#include "help.h"
#include "item_location.h"
#include "iuse_software.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/dialogue_win.h"
#include "legacy_frontends/menus/mp_prompts.h"
#include "legacy_frontends/menus/gameplay_prompts.h"
#include "legacy_frontends/menus/panels.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "legacy_frontends/worldfactory_ui.h"
#include "magic.h"
#include "martial_style_selection.h"
#include "messages.h"
#include "morale.h"
#include "mp_gamestate.h"
#include "mp_inventory_activity.h"
#include "npctalk_rules.h"
#include "options.h"
#include "output.h"
#include "point.h"
#include "ranged.h"
#include "safemode_ui.h"
#include "scores_ui.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/prompts/session_prompt_port.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "translations.h"
#include "type_id.h"
#include "view_action.h"
#include "worldfactory.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/sdl_gamepad.h"
#endif

namespace ccb::legacy_frontends::menus
{
namespace
{

namespace sp = ccb::sim::prompts;
using ccb::protocol::world_coord;

tripoint_bub_ms to_bub( const world_coord &wc )
{
    return tripoint_bub_ms( wc.x, wc.y, wc.z );
}

template<typename PointT>
world_coord to_wc( const PointT &pt )
{
    return world_coord{ pt.x(), pt.y(), pt.z() };
}

class LegacySessionPromptPort final : public sp::ISessionPromptPort
{
    public:
        sp::TurnInputSessionId open_turn_input_session( const bool deathcam_mode ) override {
            std::shared_ptr<input_context> ctxt;
            if( deathcam_mode ) {
                ctxt = std::make_shared<input_context>(
                           "DEFAULTMODE", keyboard_mode::keycode );
                ctxt->set_iso( true );
                ccb::internal::combat_split::register_deathcam_actions( *ctxt );
            } else {
                ctxt = std::make_shared<input_context>( get_default_mode_input_context() );
            }
            const sp::TurnInputSessionId id = next_turn_input_id_++;
            turn_inputs_.emplace( id, std::move( ctxt ) );
            return id;
        }

        void close_turn_input_session( const sp::TurnInputSessionId session_id ) override {
            turn_inputs_.erase( session_id );
        }

        std::string poll_turn_input_action(
            const sp::TurnInputSessionId session_id, const int timeout_ms ) override {
            const auto it = turn_inputs_.find( session_id );
            if( it == turn_inputs_.end() || !it->second ) {
                return "TIMEOUT";
            }
            return timeout_ms < 0
                   ? it->second->handle_input()
                   : it->second->handle_input( timeout_ms );
        }

        void set_turn_input_timeout(
            const sp::TurnInputSessionId session_id, const int timeout_ms ) override {
            const auto it = turn_inputs_.find( session_id );
            if( it != turn_inputs_.end() && it->second ) {
                it->second->set_timeout( timeout_ms );
            }
        }

        void reset_turn_input_timeout( const sp::TurnInputSessionId session_id ) override {
            const auto it = turn_inputs_.find( session_id );
            if( it != turn_inputs_.end() && it->second ) {
                it->second->reset_timeout();
            }
        }

        std::string get_turn_input_category( const sp::TurnInputSessionId session_id ) override {
#if defined(__ANDROID__)
            const auto it = turn_inputs_.find( session_id );
            if( it != turn_inputs_.end() && it->second ) {
                return it->second->get_category();
            }
#else
            ( void )session_id;
#endif
            return {};
        }

        std::string get_turn_input_desc(
            const sp::TurnInputSessionId session_id, const std::string &action_id_str ) override {
            const auto it = turn_inputs_.find( session_id );
            if( it != turn_inputs_.end() && it->second ) {
                return it->second->get_desc( action_id_str );
            }
            return {};
        }

        action_id display_turn_keybindings_menu(
            const sp::TurnInputSessionId session_id, const bool permit_execute_action ) override {
            const auto it = turn_inputs_.find( session_id );
            if( it != turn_inputs_.end() && it->second ) {
                return it->second->display_menu( permit_execute_action );
            }
            return ACTION_NULL;
        }

        std::optional<world_coord> get_turn_terrain_mouse_coord(
            const sp::TurnInputSessionId session_id,
            const int offset_x,
            const int offset_y,
            const bool center_cursor ) override {
            const auto it = turn_inputs_.find( session_id );
            if( g == nullptr || it == turn_inputs_.end() || !it->second ) {
                return std::nullopt;
            }
            const std::optional<tripoint_bub_ms> res = get_terrain_mouse_coordinates(
                        *g, *it->second, point( offset_x, offset_y ), center_cursor );
            if( !res.has_value() ) {
                return std::nullopt;
            }
            return to_wc( *res );
        }

        void log_turn_unknown_command( const sp::TurnInputSessionId session_id ) override {
            const auto it = turn_inputs_.find( session_id );
            if( it != turn_inputs_.end() && it->second ) {
                ccb::internal::combat_split::log_unknown_command( *it->second );
            }
        }

        std::optional<world_coord> get_active_gamepad_stick_delta() override {
#if defined(TILES)
            if( gamepad::is_active() ) {
                const gamepad::direction dir = gamepad::get_left_stick_direction();
                if( dir != gamepad::direction::NONE ) {
                    const tripoint offset = gamepad::direction_to_offset( dir );
                    return world_coord{ offset.x, offset.y, 0 };
                }
            }
#endif
            return std::nullopt;
        }

        std::string poll_default_mode_action( const int timeout_ms ) override {
            input_context ctxt = get_default_mode_input_context();
            return ctxt.handle_input( timeout_ms );
        }

        action_id display_keybindings_menu( const bool permit_execute_action ) override {
            input_context ctxt = get_default_mode_input_context();
            return ctxt.display_menu( permit_execute_action );
        }

        void inv_map_splice_item_into(
            const std::function<bool( const item & )> &filter,
            const std::string &title,
            const int radius,
            const std::string &none_message,
            item_location &out_selected ) override {
            out_selected = g ? g->inv_map_splice( filter, title, radius, none_message ) :
                           item_location();
        }

        void inv_map_splice_loc_into(
            const std::function<bool( const item_location & )> &filter,
            const std::string &title,
            const int radius,
            const std::string &none_message,
            item_location &out_selected ) override {
            out_selected = g ? g->inv_map_splice( filter, title, radius, none_message ) :
                           item_location();
        }

        void reload_item_menu() override {
            if( g ) {
                g->reload_item();
            }
        }

        void item_action_menu_default() override {
            if( g ) {
                open_item_action_menu( get_avatar() );
            }
        }

        void item_action_menu_for( const item_location &loc ) override {
            if( g ) {
                open_item_action_menu( get_avatar(), loc );
            }
        }

        std::vector<world_coord> run_target_ui( const sp::TargetUiRequest &req ) override {
            ccb::internal::combat_split::target_ui ui;
            ui.you = req.you;
            ui.mode = static_cast<ccb::internal::combat_split::target_ui::TargetMode>( req.mode );
            ui.targeting_Mode =
                static_cast<ccb::internal::combat_split::target_ui::LegalTargets>(
                    req.legal_targets );
            ui.relevant = req.relevant;
            ui.defer_target_effects = req.defer_target_effects;
            ui.abort_if_no_targets = req.abort_if_no_targets;
            ui.range = req.range;
            ui.sling_moves = req.sling_moves;
            ui.ammo = req.ammo;
            ui.turret = req.turret;
            ui.vturrets = req.vturrets;
            ui.veh = req.veh;
            ui.casting = req.casting;
            ui.no_fail = req.no_fail;
            ui.no_mana = req.no_mana;
            ui.activity = req.activity;
            ui.sweeping = req.sweeping;
            const target_handler::trajectory traj = ui.run();
            if( req.out_selected_sweep != nullptr ) {
                *req.out_selected_sweep = ui.selected_sweep;
            }
            std::vector<world_coord> out;
            out.reserve( traj.size() );
            for( const tripoint_bub_ms &pt : traj ) {
                out.push_back( to_wc( pt ) );
            }
            return out;
        }

        std::optional<world_coord> look_around_simple() override {
            if( !g ) {
                return std::nullopt;
            }
            const std::optional<tripoint_bub_ms> res = g->look_around();
            if( !res.has_value() ) {
                return std::nullopt;
            }
            return to_wc( *res );
        }

        void look_around_ext_into(
            sp::LookAroundRequest &req,
            sp::LookAroundResponse &out_res,
            std::optional<view_action> *const out_selection ) override {
            out_res = sp::LookAroundResponse{};
            if( !g ) {
                return;
            }
            tripoint_bub_ms center = to_bub( req.center_bub );
            const look_around_result res = g->look_around(
                req.show_window,
                center,
                to_bub( req.start_point_bub ),
                req.has_first_point,
                req.select_zone,
                req.peeking,
                req.is_moving_zone,
                to_bub( req.end_point_bub ),
                req.change_lv );
            req.center_bub = to_wc( center );
            if( res.position.has_value() ) {
                out_res.position_bub = to_wc( *res.position );
            }
            out_res.peek_action = res.peek_action;
            if( out_selection != nullptr ) {
                *out_selection = res.selection;
            }
        }

        void run_dialogue_conversation_loop(
            dialogue &d, const sp::DialogueSessionUiConfig &cfg ) override {
            dialogue_window d_win;
            d_win.is_computer = cfg.is_computer;
            d_win.is_not_conversation = cfg.is_not_conversation;
            if( !cfg.remote_name.empty() ) {
                d_win.is_remote = true;
                d_win.remote_name = cfg.remote_name;
            }
            while( !d.done && d.prepare_topic() ) {
                const talk_topic next = d.opt( d_win, d.topic_stack.back() );
                if( !d.advance_conversation( next ) ) {
                    break;
                }
            }
        }

        sp::DialogueSessionId open_dialogue_ui_session(
            const sp::DialogueSessionUiConfig &cfg ) override {
            return register_legacy_dialogue_window(
                       menus::create_owned_dialogue_window(
                           cfg.is_computer, cfg.is_not_conversation, cfg.remote_name ) );
        }

        void close_dialogue_ui_session( const sp::DialogueSessionId session_id ) override {
            release_legacy_dialogue_window( session_id );
        }

        void run_dialogue_opt_into(
            dialogue &d,
            const sp::DialogueSessionId session_id,
            const talk_topic &topic,
            talk_topic &out_next ) override {
            const std::shared_ptr<dialogue_window> &d_win =
                lookup_legacy_dialogue_window( session_id );
            if( d_win ) {
                out_next = d.opt( *d_win, topic );
            }
        }

        void update_mp_dialogue_session(
            const sp::DialogueSessionId session_id,
            const bool reset,
            const cata_mp::dialogue_view_prompt &prompt ) override {
            std::shared_ptr<dialogue_window> &ui = lookup_legacy_dialogue_window( session_id );
            if( ui ) {
                menus::update_client_dialogue_window( ui, reset, prompt );
            }
        }

        void query_mp_client_dialogue_prompt(
            const sp::DialogueSessionId session_id,
            const cata_mp::dialogue_view_prompt &prompt ) override {
            ( void )session_id;
            ( void )prompt;
        }

        spell *select_known_spell_ptr( known_magic &km, Character &guy ) override {
            return &km.select_spell( guy );
        }

        std::optional<sp::MartialStyleChoiceDto> query_martial_style_choice_dto(
            const Character &who, const std::optional<unsigned int> activating_bionic ) override {
            const std::optional<martial_style_choice> choice =
                ::query_martial_style_choice( who, activating_bionic );
            if( !choice.has_value() ) {
                return std::nullopt;
            }
            return sp::MartialStyleChoiceDto{
                static_cast<int>( choice->action ),
                choice->style.str()
            };
        }

        std::optional<world_coord> choose_teleport_location(
            const std::vector<std::pair<world_coord, std::string>> &known_teleporters ) override {
            std::map<tripoint_abs_omt, std::string> mapped;
            for( const auto &entry : known_teleporters ) {
                mapped.emplace(
                    tripoint_abs_omt( entry.first.x, entry.first.y, entry.first.z ),
                    entry.second );
            }
            const std::optional<tripoint_abs_omt> dest =
                choose_teleport_location_from_map( mapped );
            if( !dest.has_value() ) {
                return std::nullopt;
            }
            return to_wc( *dest );
        }

        bool play_videogame_ui(
            const std::string &function_name,
            std::map<std::string, std::string> &game_data,
            int &score ) override {
            return ::play_videogame( function_name, game_data, score );
        }

        void show_character_info( Character &who, const bool customize_character ) override {
            who.disp_info( customize_character );
        }

        bool show_medical_menu( Character &who ) override {
            return ccb::domains::character::disp_medical( who );
        }

        void show_power_bionics( Character &who ) override {
            who.power_bionics();
        }

        void show_power_mutations( Character &who ) override {
            who.power_mutations();
        }

        void show_missions_list() override {
            if( g ) {
                g->list_missions();
            }
        }

        void show_morale_ui(
            player_morale &morale,
            const int focus_eq,
            const int pain_penalty,
            const int sleepiness_penalty ) override {
            morale.display( focus_eq, pain_penalty, sleepiness_penalty );
        }

        void show_factions_ui( const faction_manager &mgr ) override {
            mgr.display();
        }

        void show_diary_ui( diary *const d ) override {
            diary::show_diary_ui( d );
        }

        void show_help_ui( const help &h ) override {
            h.display_help();
        }

        void show_scores_ui() override {
            ::show_scores_ui();
        }

        std::string show_end_screen_ui( end_screen_data &es, const bool actually_dead ) override {
            return es.draw_end_screen_ui( actually_dead );
        }

        void poll_activity_interrupt_ui( const int timeout ) override {
            if( test_mode || ccb::core::has_active_ui_prompt_hook() ) {
                return;
            }
            avatar &u = get_avatar();
            const bool has_unfinished_activity = u.mind().activity && (
                    u.mind().activity.id()->based_on() == based_on_type::NEITHER
                    || u.mind().activity.moves_left > 0 );
            if( has_unfinished_activity || u.has_destination()
                || cata_mp::is_host_waiting_for_client() ) {
                input_context ctxt = get_default_mode_input_context();
                const std::string action = ctxt.handle_input( timeout );
                if( cata_mp::is_hosting() && cata_mp::is_host_waiting_for_client() &&
                    !action.empty() && action != "ANY_INPUT" && action != "TIMEOUT" ) {
                    cata_mp::mp_log( "[cdda-mp] HOST-LOCKED-INPUT: action=\"" + action + "\"" );
                }
                if( cata_mp::is_client_mode() &&
                    !action.empty() && action != "ANY_INPUT" && action != "TIMEOUT" ) {
                    cata_mp::mp_log( "[cdda-mp] CLI-LOCKED-INPUT: action=\"" + action + "\"" );
                }
                bool refresh = true;
                if( action == "pause" ) {
                    if( u.mind().activity.is_interruptible_with_kb() ) {
                        if( cata_mp::is_client_mode() ) {
                            u.cancel_activity();
                            ccb::domains::character::abort_automove( u );
                            u.resume_backlog_activity();
                        } else {
                            g->cancel_activity_query( _( "Confirm:" ) );
                        }
                    }
                } else if( action == "zoom_in" ) {
                    g->zoom_in();
                    g->mark_main_ui_adaptor_resize();
                } else if( action == "zoom_out" ) {
                    g->zoom_out();
                    g->mark_main_ui_adaptor_resize();
                } else if( action == "map" ) {
                    sp::omap_display();
                } else if( action == "player_data" ) {
                    u.disp_info( true );
                } else if( action == "morale" ) {
                    ccb::domains::character::disp_morale( u );
                } else if( action == "messages" ) {
                    Messages::display_messages();
                } else if( action == "help" ) {
                    get_help().display_help();
                } else if( action == "coop_chat" ) {
                    cata_mp::mp_open_chat();
                } else if( action == "coop_session" ) {
                    cata_mp::mp_open_session_menu();
                } else if( action != "HELP_KEYBINDINGS" ) {
                    refresh = false;
                }
                if( refresh ) {
                    ui_manager::redraw();
                    refresh_display();
                }
            } else {
                refresh_display();
                inp_mngr.pump_events();
            }
        }

        void show_bodygraph( const Character &u, const std::string &bg_id ) override {
            ::display_bodygraph(
                u, bg_id.empty() ? bodygraph_id::NULL_ID() : bodygraph_id( bg_id ) );
        }

        void show_follower_rules_ui( npc *const guy ) override {
            follower_rules_ui ui;
            ui.draw_follower_rules_ui( guy );
        }

        void show_safemode_ui( safemode &sm ) override {
            sm.show();
        }

        void show_safemode_custom_ui(
            safemode &sm, const std::string &custom_name, const bool is_safemode ) override {
            sm.show( custom_name, is_safemode );
        }

        void show_auto_pickup_player_ui() override {
            get_auto_pickup().show();
        }

        void show_auto_pickup_npc_ui(
            auto_pickup::npc_settings &settings, const std::string &name ) override {
            settings.show( name );
        }

        void show_auto_note_ui() override {
            get_auto_notes_settings().show_gui();
        }

        void show_color_manager_ui( color_manager &cm ) override {
            cm.show_gui();
        }

        void show_distraction_manager_ui() override {
            get_distraction_manager().show();
        }

        void show_panel_adm_ui() override {
            panel_manager::get_manager().show_adm();
        }

        std::string show_options_ui(
            const bool ingame,
            const bool world_options_only,
            const bool with_tabs ) override {
            return get_options().show( ingame, world_options_only, with_tabs );
        }

        void show_active_world_mods_ui( const std::vector<std::string> &mod_ids ) override {
            if( !world_generator ) {
                return;
            }
            std::vector<mod_id> converted;
            converted.reserve( mod_ids.size() );
            for( const std::string &id : mod_ids ) {
                converted.emplace_back( id );
            }
            worldfactory_ui::show_active_world_mods( *world_generator, converted );
        }

        void show_debug_menu() override {
            debug_menu::debug();
        }

        void open_mp_chat() override {
            cata_mp::mp_open_chat();
        }

        void open_mp_session_menu() override {
            cata_mp::mp_open_session_menu();
        }

        void cycle_option_next_by_name( const std::string &option_name ) override {
            options_manager &opts = get_options();
            options_manager::cOpt &opt = opts.get_option( option_name );
            opt.setNext();
            opts.save();
            add_msg( _( "Set %s to %s." ), opt.getMenuText(), opt.getValueName() );
        }

        bool prompt_worldgen_setup( sp::WorldgenPromptData &data ) override {
            if( !world_generator ) {
                return false;
            }
            WORLD draft( data.world_name );
            draft.active_mod_order.clear();
            draft.active_mod_order.reserve( data.active_mod_ids.size() );
            for( const std::string &mod_str : data.active_mod_ids ) {
                draft.active_mod_order.emplace_back( mod_str );
            }
            for( const auto &[opt_name, opt_val] : data.world_option_values ) {
                auto it = draft.WORLD_OPTIONS.find( opt_name );
                if( it != draft.WORLD_OPTIONS.end() ) {
                    it->second.setValue( opt_val );
                }
            }
            const int rc = data.advanced_mode
                           ? worldfactory_ui::show_worldgen_advanced( *world_generator, &draft )
                           : worldfactory_ui::show_worldgen_basic( *world_generator, &draft );
            if( rc < 0 ) {
                return false;
            }
            data.world_name = draft.world_name;
            data.active_mod_ids.clear();
            data.active_mod_ids.reserve( draft.active_mod_order.size() );
            for( const mod_id &mid : draft.active_mod_order ) {
                data.active_mod_ids.push_back( mid.str() );
            }
            data.world_option_values.clear();
            for( const auto &[opt_name, opt_obj] : draft.WORLD_OPTIONS ) {
                data.world_option_values[opt_name] = opt_obj.getValue( true );
            }
            return true;
        }

    private:
        sp::TurnInputSessionId next_turn_input_id_ = 1;
        std::unordered_map<sp::TurnInputSessionId, std::shared_ptr<input_context>> turn_inputs_;
};

LegacySessionPromptPort session_port_instance;

} // namespace

void register_legacy_prompt_ports_session() noexcept
{
    sp::register_session_prompt_port( &session_port_instance );
}

} // namespace ccb::legacy_frontends::menus
