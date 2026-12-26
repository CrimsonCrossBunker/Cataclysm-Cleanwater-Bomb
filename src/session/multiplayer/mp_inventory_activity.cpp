#include "session/multiplayer/mp_inventory_activity.h"
#include "domains/dialogue/dialogue_internal.h"
#include "session/multiplayer/mp_internal.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "activities/activity_type.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/items/item_location.h"
#include "sim/world/choice_session.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_item_source.h"
#include "session/multiplayer/mp_npc_trade.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/npc/npctalk.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/npc/npc.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );

namespace ccb::internal::mp_split
{
using namespace cata_mp;

namespace
{
static bool confirm_dialogue_option_risk( ccb::sim::WorldRuntime &rt,
        const dialogue_view_option &option )
{
    if( option.confirm_hostile ) {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm(
                    "mp::dialogue_confirm_hostile", _( "You may be attacked!  Proceed?" ) ) );
        return ans != nullptr && ans->confirmed && !ans->cancelled;
    }
    if( option.confirm_helpless ) {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm(
                    "mp::dialogue_confirm_helpless", _( "You'll be helpless!  Proceed?" ) ) );
        return ans != nullptr && ans->confirmed && !ans->cancelled;
    }
    return true;
}

static void query_client_dialogue_prompt( ccb::sim::WorldRuntime &rt,
        const dialogue_view_prompt &prompt )
{
    if( prompt.options.empty() ) {
        inventory_activity_client_state &view = rt.multiplayer_session()->client_inventory_activity;
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
        return;
    }

    std::vector<ccb::protocol::ChoiceOption> ui_options;
    ui_options.reserve( prompt.options.size() );
    for( std::size_t i = 0; i < prompt.options.size(); ++i ) {
        ui_options.push_back( {
            std::to_string( i ), prompt.options[i].text, prompt.options[i].selectable
        } );
    }
    const std::string title = !prompt.speaker_name.empty() ? prompt.speaker_name : prompt.remote_name;
    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::select_one(
                                         "mp::dialogue_choice", title, std::move( ui_options ) );
    spec.default_text = ccb::domains::dialogue_choice::encode_ui_flags( {
        prompt.is_computer, prompt.is_not_conversation, prompt.is_remote
    } );
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
            std::move( spec ) );
    if( ans == nullptr || ans->cancelled ) {
        inventory_activity_client_state &view =
            rt.multiplayer_session()->client_inventory_activity;
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
        return;
    }
    if( const std::optional<std::string> special =
            ccb::domains::dialogue_choice::parse_special_choice_id( ans->selected_id ) ) {
        client_dialogue_special_action( rt, prompt.session_id, prompt.response_revision, *special );
        return;
    }
    if( !ans->selected_index || *ans->selected_index < 0 ||
        static_cast<std::size_t>( *ans->selected_index ) >= prompt.options.size() ) {
        inventory_activity_client_state &view =
            rt.multiplayer_session()->client_inventory_activity;
        view.cancel_requested = true;
        send_inventory_activity( rt, "cancel" );
        return;
    }
    const std::size_t idx = static_cast<std::size_t>( *ans->selected_index );
    if( !confirm_dialogue_option_risk( rt, prompt.options[idx] ) ) {
        return;
    }
    client_choose_dialogue_response( rt, prompt.session_id, prompt.response_revision, idx );
}

template<typename WriteChoice>
static void send_client_dialogue_choice( ccb::sim::WorldRuntime &rt,
        inventory_activity_client_state &view,
        const std::shared_ptr<dialogue_view_prompt> &prompt,
        const WriteChoice &write_choice )
{
    if( view.active && !view.cancel_requested && view.pending_request == 0 &&
        view.dialogue_prompt == prompt ) {
        send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
            out.member( "dialogue_session", static_cast<int64_t>( prompt->session_id ) );
            out.member( "response_revision", static_cast<int64_t>( prompt->response_revision ) );
            write_choice( out );
        } );
    }
}

static void handle_client_seminar_prompt( ccb::sim::WorldRuntime &rt,
        inventory_activity_client_state &view,
        const std::shared_ptr<dialogue_view_prompt> &prompt,
        const npc_seminar_prompt &seminar )
{
    std::vector<std::string> names;
    names.reserve( seminar.candidates.size() );
    for( const auto &candidate : seminar.candidates ) {
        names.push_back( candidate.second );
    }
    const auto selected = ccb::internal::dialogue_split::npcs_select_menu(
                              &rt, names,
                              seminar.status.empty() ? _( "Who should participate?" ) : seminar.status );
    std::vector<character_id> participants;
    participants.reserve( selected.size() );
    for( const int index : selected ) {
        participants.push_back( seminar.candidates[index].first );
    }
    send_client_dialogue_choice( rt, view, prompt, [&]( JsonOut & out ) {
        out.member( "npc_seminar" );
        out.start_object();
        out.member( "id", seminar.id );
        out.member( "participants", participants );
        out.end_object();
    } );
}

static void handle_client_item_offer_prompt( ccb::sim::WorldRuntime &rt,
        inventory_activity_client_state &view,
        const std::shared_ptr<dialogue_view_prompt> &prompt,
        const npc_item_offer_prompt &offer )
{
    if( !offer.replacement_question.empty() ) {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::confirm(
                    "mp::npc_item_offer_replace", offer.replacement_question ) );
        const bool replace = ans != nullptr && ans->confirmed && !ans->cancelled;
        send_client_dialogue_choice( rt, view, prompt, [&]( JsonOut & out ) {
            out.member( "npc_item_offer" );
            out.start_object();
            out.member( "id", offer.id );
            out.member( "replace_armor", replace );
            out.end_object();
        } );
        return;
    }

    Character &who = rt.u();
    std::vector<item_location> candidates = who.all_items_loc();
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( candidates.size() );
    for( std::size_t i = 0; i < candidates.size(); ++i ) {
        opts.push_back( { std::to_string( i ), candidates[i]->display_name(), true } );
    }
    item_location item;
    if( !opts.empty() ) {
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "mp::npc_item_offer_item", _( "Offer what?" ), std::move( opts ) ) );
        if( ans != nullptr && !ans->cancelled && ans->selected_index &&
            *ans->selected_index >= 0 &&
            static_cast<std::size_t>( *ans->selected_index ) < candidates.size() ) {
            item = candidates[*ans->selected_index];
        }
    }
    const item_source source = item ? capture_item_source( who, item ) : item_source{};
    send_client_dialogue_choice( rt, view, prompt, [&]( JsonOut & out ) {
        out.member( "npc_item_offer" );
        out.start_object();
        out.member( "id", offer.id );
        if( source.kind == "carried" ) {
            out.member( "source", source );
        } else {
            out.member( "cancel", true );
        }
        out.end_object();
    } );
}

static void handle_client_dialogue_prompt( ccb::sim::WorldRuntime &rt,
        inventory_activity_client_state &view )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    const auto prompt = view.dialogue_prompt;
    if( prompt->trade ) {
        if( const auto choice = choose_npc_trade( &rt, *prompt->trade ) ) {
            send_client_dialogue_choice( rt, view, prompt, [&]( JsonOut & out ) {
                out.member( "npc_trade", *choice );
            } );
        }
    } else if( prompt->seminar ) {
        handle_client_seminar_prompt( rt, view, prompt, *prompt->seminar );
    } else if( prompt->item_offer ) {
        handle_client_item_offer_prompt( rt, view, prompt, *prompt->item_offer );
    } else {
        query_client_dialogue_prompt( rt, *prompt );
    }
}
} // namespace

} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void client_step_inventory_activity( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    const inventory_activity_client_state &view = session.client_inventory_activity;
    if( !is_client_mode( session ) || !view.active ) {
        rt.u().mind().activity.set_to_null();
        return;
    }
    if( ccb::internal::mp_split::inventory_activity_needs_input( view ) ) {
        client_update_inventory_activity_view( rt );
    } else if( !view.activity.empty() ) {
        send_inventory_activity( rt, "step" );
    }
    if( session.client_inventory_activity.pending_request != 0 ) {
        rt.u().set_moves( 0 );
    }
}

void client_cancel_inventory_activity( ccb::sim::WorldRuntime &rt )
{
    rt.multiplayer_session()->client_inventory_activity.cancel_requested = true;
}

void client_update_inventory_activity_view( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    inventory_activity_client_state &view = session.client_inventory_activity;
    if( !is_client_mode( session ) ) {
        return;
    }
    flush_client_craft_notices( rt, view );
    if( !view.active || view.pending_request != 0 ) {
        return;
    }
    if( view.finished ) {
        handle_finished_client_inventory_activity( rt, view );
    } else if( view.cancel_requested ) {
        send_inventory_activity( rt, "cancel" );
    } else if( view.dialogue_prompt && !is_client_waiting_for_ack( session ) &&
               rt.u().get_moves() > 0 ) {
        handle_client_dialogue_prompt( rt, view );
    } else if( handle_client_pre_construction_prompts( rt, view ) ) {
        return;
    } else if( !view.construction_decision.empty() && !is_client_waiting_for_ack( session ) ) {
        const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
        std::string text;
        bool answer = false;
        if( view.construction_text ) {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                    ccb::protocol::ChoiceSpec::text_input(
                        "mp::construction_text", view.construction_prompt ) );
            if( ans != nullptr && !ans->cancelled ) {
                text = ans->text_value;
            }
        } else {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                    ccb::protocol::ChoiceSpec::confirm(
                        "mp::construction_confirm", view.construction_prompt ) );
            answer = ans != nullptr && ans->confirmed && !ans->cancelled;
        }
        if( !answer && ( view.construction_decision == "deconstruct" ||
                         view.construction_decision == "exhume" ) &&
            !rt.u().mind().backlog.empty() &&
            rt.u().mind().backlog.front().id() == ACT_MULTIPLE_CONSTRUCTION ) {
            // These choices cancel native work; do not immediately ask again.
            rt.u().mind().backlog.front().auto_resume = false;
        }
        send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
            out.member( "decision", view.construction_decision );
            if( view.construction_text ) {
                out.member( "text", text );
            } else {
                out.member( "answer", answer );
            }
        } );
    } else {
        handle_client_post_construction_prompts( rt, view );
    }
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
