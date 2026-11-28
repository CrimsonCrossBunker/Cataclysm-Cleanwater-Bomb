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
#include "dialogue.h"
#include "legacy_frontends/menus/dialogue_win.h"
#include "game.h"
#include "game_inventory.h"
#include "legacy_frontends/input/input_context.h"
#include "input_enums.h"
#include "item_location.h"
#include "json.h"
#include "legacy_frontends/menus/mp_prompts.h"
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
        return ccb::legacy_frontends::menus::confirm_mp_yn(
                   "mp_inventory_activity::dialogue_confirm_hostile", msg );
    }
    if( option.confirm_helpless ) {
        const std::string msg = _( "You'll be helpless!  Proceed?" );
        return ccb::legacy_frontends::menus::confirm_mp_yn(
                   "mp_inventory_activity::dialogue_confirm_helpless", msg );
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

    if( ccb::legacy_frontends::menus::is_mp_prompt_headless() ) {
        std::vector<ccb::legacy_frontends::menus::mp_menu_option> options;
        options.reserve( prompt.options.size() );
        for( std::size_t i = 0; i < prompt.options.size(); ++i ) {
            options.emplace_back(
                static_cast<int>( i ),
                std::to_string( i ),
                prompt.options[i].text,
                prompt.options[i].selectable );
        }
        ccb::legacy_frontends::menus::mp_menu_config cfg;
        cfg.title = prompt.speaker_name;
        cfg.allow_cancel = true;
        const int chosen = ccb::legacy_frontends::menus::choose_mp_menu(
                               "mp_inventory_activity::dialogue_prompt", cfg, options );
        if( chosen < 0 ||
            static_cast<std::size_t>( chosen ) >= prompt.options.size() ||
            !prompt.options[static_cast<std::size_t>( chosen )].selectable ||
            !confirm_dialogue_option_risk( prompt.options[static_cast<std::size_t>( chosen )] ) ) {
            inventory_activity_client_state &view = g->multiplayer_session().client_inventory_activity;
            view.cancel_requested = true;
            send_inventory_activity( "cancel" );
            return;
        }
        client_choose_dialogue_response( prompt.session_id, prompt.response_revision,
                                         static_cast<std::size_t>( chosen ) );
        return;
    }

    std::vector<ccb::legacy_frontends::menus::mp_dialogue_prompt_option> ui_options;
    ui_options.reserve( prompt.options.size() );
    for( const dialogue_view_option &opt : prompt.options ) {
        ui_options.push_back( { opt.text, opt.color, opt.selectable, opt.quit_candidate } );
    }
    const ccb::legacy_frontends::menus::mp_dialogue_prompt_result res =
        ccb::legacy_frontends::menus::run_mp_dialogue_prompt_ui(
            d_win,
            prompt.speaker_name,
            ui_options,
    []() {
        return get_avatar().is_dead_state();
    },
    [&prompt]( const std::size_t idx ) {
        return confirm_dialogue_option_risk( prompt.options[idx] );
    } );
    if( res.cancelled ) {
        inventory_activity_client_state &view =
            g->multiplayer_session().client_inventory_activity;
        view.cancel_requested = true;
        send_inventory_activity( "cancel" );
        return;
    }
    if( !res.special_action.empty() ) {
        client_dialogue_special_action( prompt.session_id, prompt.response_revision,
                                        res.special_action );
        return;
    }

    client_choose_dialogue_response( prompt.session_id, prompt.response_revision,
                                     res.selected_index );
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
        get_avatar().mind().activity.set_to_null();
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
            if( ccb::legacy_frontends::menus::is_mp_prompt_headless() ) {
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
                const bool replace = ccb::legacy_frontends::menus::confirm_mp_yn(
                                         "mp_inventory_activity::npc_item_offer_replace",
                                         offer->replacement_question );
                send_choice( [&]( JsonOut & out ) {
                    out.member( "npc_item_offer" );
                    out.start_object();
                    out.member( "id", offer->id );
                    out.member( "replace_armor", replace );
                    out.end_object();
                } );
            } else {
                avatar &who = get_avatar();
                const item_location item = ccb::legacy_frontends::menus::is_mp_prompt_headless() ?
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
            text = ccb::legacy_frontends::menus::prompt_mp_text_imgui(
                       "mp_inventory_activity::construction_text", 60,
                       view.construction_prompt ).value_or( std::string() );
        } else {
            answer = ccb::legacy_frontends::menus::confirm_mp_yn(
                         "mp_inventory_activity::construction_confirm",
                         view.construction_prompt );
        }
        if( !answer && ( view.construction_decision == "deconstruct" ||
                         view.construction_decision == "exhume" ) &&
            !get_avatar().mind().backlog.empty() &&
            get_avatar().mind().backlog.front().id() == ACT_MULTIPLE_CONSTRUCTION ) {
            // These choices cancel native work; do not immediately ask again.
            get_avatar().mind().backlog.front().auto_resume = false;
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
