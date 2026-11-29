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
#include "game.h"
#include "item_location.h"
#include "json.h"
#include "sim/prompts/dialogue_prompt_port.h"
#include "sim/prompts/inventory_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/prompts/session_prompt_port.h"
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

namespace
{
static bool confirm_dialogue_option_risk( const dialogue_view_option &option )
{
    if( option.confirm_hostile ) {
        const std::string msg = _( "You may be attacked!  Proceed?" );
        return ccb::sim::prompts::confirm_mp_yn(
                   "mp_inventory_activity::dialogue_confirm_hostile", msg );
    }
    if( option.confirm_helpless ) {
        const std::string msg = _( "You'll be helpless!  Proceed?" );
        return ccb::sim::prompts::confirm_mp_yn(
                   "mp_inventory_activity::dialogue_confirm_helpless", msg );
    }
    return true;
}

static void query_client_dialogue_prompt(
    const ccb::sim::prompts::DialogueSessionId session_id,
    const dialogue_view_prompt &prompt )
{
    if( prompt.options.empty() ) {
        inventory_activity_client_state &view = g->multiplayer_session().client_inventory_activity;
        view.cancel_requested = true;
        send_inventory_activity( "cancel" );
        return;
    }

    if( ccb::sim::prompts::dialogue_prompt_port() == nullptr ||
        ccb::sim::prompts::active_scripted_prompt_driver() != nullptr ) {
        std::vector<ccb::sim::prompts::PromptMenuOption> options;
        options.reserve( prompt.options.size() );
        for( std::size_t i = 0; i < prompt.options.size(); ++i ) {
            options.emplace_back(
                static_cast<int>( i ),
                std::to_string( i ),
                prompt.options[i].text,
                prompt.options[i].selectable );
        }
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.title = prompt.speaker_name;
        cfg.allow_cancel = true;
        const int chosen = ccb::sim::prompts::choose_mp_menu(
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

    std::vector<ccb::sim::prompts::MpDialoguePromptOption> ui_options;
    ui_options.reserve( prompt.options.size() );
    for( const dialogue_view_option &opt : prompt.options ) {
        ui_options.push_back( { opt.text, opt.color, opt.selectable, opt.quit_candidate } );
    }
    const ccb::sim::prompts::MpDialoguePromptResult res =
        ccb::sim::prompts::run_mp_dialogue_prompt_ui(
            session_id,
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
} // namespace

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
        if( view.dialogue_ui_session == 0 ) {
            ccb::sim::prompts::DialogueSessionUiConfig ui_cfg;
            ui_cfg.is_computer = view.dialogue_prompt->is_computer;
            ui_cfg.is_not_conversation = view.dialogue_prompt->is_not_conversation;
            ui_cfg.remote_name = view.dialogue_prompt->remote_name;
            view.dialogue_ui_session = ccb::sim::prompts::open_dialogue_ui_session( ui_cfg );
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
            if( ccb::sim::prompts::dialogue_prompt_port() == nullptr ||
                ccb::sim::prompts::active_scripted_prompt_driver() != nullptr ) {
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
                const bool replace = ccb::sim::prompts::confirm_mp_yn(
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
                item_location item;
                if( ccb::sim::prompts::dialogue_prompt_port() != nullptr &&
                    ccb::sim::prompts::active_scripted_prompt_driver() == nullptr ) {
                    ccb::sim::prompts::inv_titled_menu_into(
                        who, _( "Offer what?" ), _( "You have no items to offer." ), item );
                }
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
            query_client_dialogue_prompt( view.dialogue_ui_session, *prompt );
        }
    } else if( handle_client_pre_construction_prompts( view ) ) {
        return;
    } else if( !view.construction_decision.empty() && !is_client_waiting_for_ack() ) {
        const restore_on_out_of_scope restore_rng( rng_get_engine() );
        std::string text;
        bool answer = false;
        if( view.construction_text ) {
            text = ccb::sim::prompts::prompt_mp_text(
                       "mp_inventory_activity::construction_text", 60,
                       view.construction_prompt ).value_or( std::string() );
        } else {
            answer = ccb::sim::prompts::confirm_mp_yn(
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
