#include "mp_inventory_activity.h"
#include "domains/multiplayer/mp_internal.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "activity_type.h"
#include "avatar.h"
#include "cata_scope_helpers.h"
#include "character_id.h"
#include "color.h"
#include "core/ui_prompt_hook.h"
#include "dialogue.h"
#include "dialogue_win.h"
#include "game.h"
#include "game_inventory.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "item_location.h"
#include "json.h"
#include "mp_gamestate.h"
#include "mp_item_source.h"
#include "mp_npc_trade.h"
#include "mp_world_session.h"
#include "npctalk.h"
#include "output.h"
#include "player_activity.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "ui_manager.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );

namespace ccb::internal::mp_split
{
using namespace cata_mp;

std::shared_ptr<dialogue_window> create_owned_dialogue_window(
    bool is_computer, bool is_not_conversation, const std::string &remote_name )
{
    auto window = std::make_shared<dialogue_window>();
    window->is_computer = is_computer;
    window->is_not_conversation = is_not_conversation;
    if( !remote_name.empty() ) {
        window->is_remote = true;
        window->remote_name = remote_name;
    }
    return window;
}

std::string dialogue_speaker_name( dialogue &session, const dialogue_window &window )
{
    return session.speaker_name( window );
}

bool dialogue_window_is_computer( const dialogue_window &window )
{
    return window.is_computer;
}

const std::string &dialogue_window_remote_name( const dialogue_window &window )
{
    return window.remote_name;
}

bool dialogue_window_is_not_conversation( const dialogue_window &window )
{
    return window.is_not_conversation;
}

bool dialogue_window_is_remote( const dialogue_window &window )
{
    return window.is_remote;
}

std::optional<talk_topic> dialogue_select_special_talk(
    dialogue &session, const std::string &action, uint64_t revision, dialogue_window &window )
{
    return session.select_special_talk( action, revision, window );
}

void update_client_dialogue_window( std::shared_ptr<dialogue_window> &ui, bool reset,
                                    const dialogue_view_prompt &prompt )
{
    if( reset ) {
        ui = std::make_shared<dialogue_window>();
    }
    ui->is_computer = prompt.is_computer;
    ui->is_not_conversation = prompt.is_not_conversation;
    ui->is_remote = prompt.is_remote;
    ui->remote_name = prompt.remote_name;
    if( !prompt.player_response.empty() ) {
        ui->add_history_separator();
        ui->add_to_history( prompt.player_response, _( "You" ), c_light_blue );
    }
    if( prompt.append_challenge ) {
        ui->add_history_separator();
        std::string challenge = prompt.challenge;
        if( challenge.empty() || ( challenge.front() != '*' && challenge.front() != '&' ) ) {
            challenge = string_format( _( "\"%s\"" ), challenge );
        }
        challenge = uppercase_first_letter( challenge );
        ui->clear_history_highlights();
        if( !challenge.empty() && challenge.front() == '&' ) {
            ui->add_to_history( challenge.substr( 1 ) );
        } else if( !challenge.empty() && challenge.front() == '*' ) {
            ui->add_to_history(
                string_format( pgettext( "npc does something", "%s %s" ),
                               prompt.speaker_name, challenge.substr( 1 ) ) );
        } else {
            ui->add_to_history(
                challenge, prompt.speaker_name,
                color_from_string( prompt.speaker_color, report_color_error::no ) );
        }
    }
}

namespace
{
static bool confirm_dialogue_option_risk( const dialogue_view_option &option )
{
    if( option.confirm_hostile ) {
        const std::string msg = _( "You may be attacked!  Proceed?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "mp_inventory_activity::dialogue_confirm_hostile", msg );
        return ans ? *ans : query_yn( msg );
    }
    if( option.confirm_helpless ) {
        const std::string msg = _( "You'll be helpless!  Proceed?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "mp_inventory_activity::dialogue_confirm_helpless", msg );
        return ans ? *ans : query_yn( msg );
    }
    return true;
}
} // namespace

void query_client_dialogue_prompt( dialogue_window &d_win,
                                   const dialogue_view_prompt &prompt )
{
    if( prompt.options.empty() ) {
        inventory_activity_client_state &view = g->multiplayer_session().client_inventory_activity;
        view.cancel_requested = true;
        send_inventory_activity( "cancel" );
        return;
    }

    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        options.reserve( prompt.options.size() );
        for( std::size_t i = 0; i < prompt.options.size(); ++i ) {
            options.push_back( {
                static_cast<int>( i ),
                std::to_string( i ),
                prompt.options[i].text,
                prompt.options[i].selectable
            } );
        }
        const std::optional<int> chosen = ccb::core::try_headless_choose(
                                              "mp_inventory_activity::dialogue_prompt",
                                              prompt.speaker_name, options, true );
        if( !chosen || *chosen < 0 ||
            static_cast<std::size_t>( *chosen ) >= prompt.options.size() ||
            !prompt.options[static_cast<std::size_t>( *chosen )].selectable ||
            !confirm_dialogue_option_risk( prompt.options[static_cast<std::size_t>( *chosen )] ) ) {
            inventory_activity_client_state &view = g->multiplayer_session().client_inventory_activity;
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
            return;
        }
        client_choose_dialogue_response( prompt.session_id, prompt.response_revision,
                                         static_cast<std::size_t>( *chosen ) );
        return;
    }

    ui_adaptor ui;
    const auto resize_cb = [&]( ui_adaptor & ui ) {
        d_win.resize( ui );
    };
    ui.on_screen_resize( resize_cb );
    resize_cb( ui );

    input_context ctxt( "DIALOGUE_CHOOSE_RESPONSE" );
    d_win.set_up_scrolling( ctxt );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "ANY_INPUT" );
    ctxt.register_action( "QUIT" );

    std::vector<talk_data> response_lines;
    std::vector<input_event> response_hotkeys;
    const auto generate_response_lines = [&]() {
#if defined(__ANDROID__)
        ctxt.get_registered_manual_keys().clear();
#endif
        const hotkey_queue &queue = hotkey_queue::alphabets();
        response_lines.clear();
        response_hotkeys.clear();
        input_event evt = ctxt.first_unassigned_hotkey( queue );
        for( const dialogue_view_option &opt : prompt.options ) {
            talk_data td;
            td.color = color_from_string( opt.color, report_color_error::no );
            td.hotkey_desc = evt.short_description();
            td.text = opt.text;
            response_lines.push_back( td );
            response_hotkeys.push_back( evt );
#if defined(__ANDROID__)
            ctxt.register_manual_key( evt.get_first_input(), td.text );
#endif
            evt = ctxt.next_unassigned_hotkey( queue, evt );
        }
        d_win.set_responses( response_lines );
    };
    generate_response_lines();

    ui.on_redraw( [&]( const ui_adaptor & ) {
        d_win.draw( prompt.speaker_name );
    } );

    const auto best_quit_response = [&]() -> std::size_t {
        if( prompt.options.size() == 1 && prompt.options[0].selectable )
        {
            return 0;
        }
        for( std::size_t i = 0; i < prompt.options.size(); ++i )
        {
            if( prompt.options[i].selectable && prompt.options[i].quit_candidate ) {
                return i;
            }
        }
        return prompt.options.size();
    };

    std::size_t response_ind = response_hotkeys.size();
    bool okay = false;
    do {
        std::string action;
        do {
            ui_manager::redraw();
            action = ctxt.handle_input();
            if( get_avatar().is_dead_state() ) {
                inventory_activity_client_state &view =
                    g->multiplayer_session().client_inventory_activity;
                view.cancel_requested = true;
                send_inventory_activity( "cancel" );
                return;
            }
            const input_event evt = ctxt.get_raw_input();
            if( evt.type == input_event_t::error || evt.type == input_event_t::timeout ) {
                continue;
            }
            d_win.handle_scrolling( action, ctxt );
            if( !d_win.is_computer && !d_win.is_not_conversation && !d_win.is_remote &&
                ( action == "LOOK_AT" || action == "SIZE_UP_STATS" ||
                  action == "ASSESS_PERSONALITY" || action == "YELL" ||
                  action == "CHECK_OPINION" ) ) {
                client_dialogue_special_action( prompt.session_id, prompt.response_revision, action );
                return;
            }
            if( action == "HELP_KEYBINDINGS" ) {
                generate_response_lines();
            } else if( action == "CONFIRM" ) {
                response_ind = d_win.sel_response;
                if( response_ind >= prompt.options.size() ||
                    !prompt.options[response_ind].selectable ) {
                    action = "NONE";
                }
            } else if( action == "ANY_INPUT" ) {
                const auto hotkey_it = std::find( response_hotkeys.begin(),
                                                  response_hotkeys.end(), evt );
                response_ind = std::distance( response_hotkeys.begin(), hotkey_it );
                if( response_ind >= prompt.options.size() ||
                    !prompt.options[response_ind].selectable ) {
                    action = "NONE";
                }
            } else if( action == "QUIT" ) {
                response_ind = best_quit_response();
            }
        } while( response_ind >= response_hotkeys.size() ||
                 ( action != "ANY_INPUT" && action != "QUIT" && action != "CONFIRM" ) );
        okay = confirm_dialogue_option_risk( prompt.options[response_ind] );
    } while( !okay );

    client_choose_dialogue_response( prompt.session_id, prompt.response_revision, response_ind );
}

} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void client_step_inventory_activity()
{
    const inventory_activity_client_state &view =
        g->multiplayer_session().client_inventory_activity;
    if( !is_client_mode() || !view.active ) {
        get_avatar().activity.set_to_null();
        return;
    }
    if( ccb::internal::mp_split::inventory_activity_needs_input( view ) ) {
        client_update_inventory_activity_view();
    } else if( !view.activity.empty() ) {
        send_inventory_activity( "step" );
    }
    if( g->multiplayer_session().client_inventory_activity.pending_request != 0 ) {
        get_avatar().set_moves( 0 );
    }
}

void client_cancel_inventory_activity()
{
    g->multiplayer_session().client_inventory_activity.cancel_requested = true;
}

void client_update_inventory_activity_view()
{
    inventory_activity_client_state &view = g->multiplayer_session().client_inventory_activity;
    if( !is_client_mode() ) {
        return;
    }
    flush_client_craft_notices( view );
    if( !view.active || view.pending_request != 0 ) {
        return;
    }
    if( view.finished ) {
        handle_finished_client_inventory_activity( view );
    } else if( view.cancel_requested ) {
        send_inventory_activity( "cancel" );
    } else if( view.dialogue_prompt && !is_client_waiting_for_ack() &&
               get_avatar().get_moves() > 0 ) {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        if( !view.dialogue_ui ) {
            view.dialogue_ui = std::make_shared<dialogue_window>();
        }
        const auto prompt = view.dialogue_prompt;
        const auto send_choice = [&]( const auto & write_choice ) {
            if( view.active && !view.cancel_requested && view.pending_request == 0 &&
                view.dialogue_prompt == prompt ) {
                send_inventory_activity( "choose", [&]( JsonOut & out ) {
                    out.member( "dialogue_session", static_cast<int64_t>( prompt->session_id ) );
                    out.member( "response_revision", static_cast<int64_t>( prompt->response_revision ) );
                    write_choice( out );
                } );
            }
        };
        if( prompt->trade ) {
            if( ccb::core::has_active_ui_prompt_hook() ) {
                view.cancel_requested = true;
                send_inventory_activity( "cancel" );
            } else if( const auto choice = choose_npc_trade( *prompt->trade ) ) {
                send_choice( [&]( JsonOut & out ) {
                    out.member( "npc_trade", *choice );
                } );
            }
        } else if( const auto &seminar = prompt->seminar ) {
            std::vector<std::string> names;
            names.reserve( seminar->candidates.size() );
            for( const auto &candidate : seminar->candidates ) {
                names.push_back( candidate.second );
            }
            const auto selected = npcs_select_menu( names,
                                                    seminar->status.empty() ? _( "Who should participate?" ) : seminar->status );
            std::vector<character_id> participants;
            participants.reserve( selected.size() );
            for( const int index : selected ) {
                participants.push_back( seminar->candidates[index].first );
            }
            send_choice( [&]( JsonOut & out ) {
                out.member( "npc_seminar" );
                out.start_object();
                out.member( "id", seminar->id );
                out.member( "participants", participants );
                out.end_object();
            } );
        } else if( const auto &offer = prompt->item_offer ) {
            if( !offer->replacement_question.empty() ) {
                const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                    "mp_inventory_activity::npc_item_offer_replace",
                                                    offer->replacement_question );
                const bool replace = ans ? *ans : query_yn( offer->replacement_question );
                send_choice( [&]( JsonOut & out ) {
                    out.member( "npc_item_offer" );
                    out.start_object();
                    out.member( "id", offer->id );
                    out.member( "replace_armor", replace );
                    out.end_object();
                } );
            } else {
                avatar &who = get_avatar();
                const item_location item = ccb::core::has_active_ui_prompt_hook() ?
                                           item_location() :
                                           game_menus::inv::titled_menu(
                                               who, _( "Offer what?" ), _( "You have no items to offer." ) );
                const item_source source = item ? capture_item_source( who, item ) : item_source{};
                send_choice( [&]( JsonOut & out ) {
                    out.member( "npc_item_offer" );
                    out.start_object();
                    out.member( "id", offer->id );
                    if( source.kind == "carried" ) {
                        out.member( "source", source );
                    } else {
                        out.member( "cancel", true );
                    }
                    out.end_object();
                } );
            }
        } else {
            query_client_dialogue_prompt( *view.dialogue_ui, *prompt );
        }
    } else if( handle_client_pre_construction_prompts( view ) ) {
        return;
    } else if( !view.construction_decision.empty() && !is_client_waiting_for_ack() ) {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        std::string text;
        bool answer = false;
        if( view.construction_text ) {
            if( ccb::core::has_active_ui_prompt_hook() ) {
                if( const std::optional<std::string> res = ccb::core::try_headless_text_input(
                        "mp_inventory_activity::construction_text", view.construction_prompt ) ) {
                    text = *res;
                }
            } else {
                string_input_popup_imgui popup( 60 );
                popup.set_label( view.construction_prompt );
                text = popup.query();
            }
        } else {
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "mp_inventory_activity::construction_confirm",
                                                view.construction_prompt );
            answer = ans ? *ans : get_avatar().query_yn( "%s", view.construction_prompt );
        }
        if( !answer && ( view.construction_decision == "deconstruct" ||
                         view.construction_decision == "exhume" ) &&
            !get_avatar().backlog.empty() &&
            get_avatar().backlog.front().id() == ACT_MULTIPLE_CONSTRUCTION ) {
            // These choices cancel native work; do not immediately ask again.
            get_avatar().backlog.front().auto_resume = false;
        }
        send_inventory_activity( "choose", [&]( JsonOut & out ) {
            out.member( "decision", view.construction_decision );
            if( view.construction_text ) {
                out.member( "text", text );
            } else {
                out.member( "answer", answer );
            }
        } );
    } else {
        handle_client_post_construction_prompts( view );
    }
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
