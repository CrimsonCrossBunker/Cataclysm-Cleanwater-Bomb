#include "domains/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "mp_inventory_activity.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "avatar.h"
#include "character_action_guard.h"
#include "coordinates.h"
#include "game.h"
#include "item_location.h"
#include "json.h"
#include "messages.h"
#include "mp_gamestate.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "safe_reference.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "translations.h"
#include "type_id.h"
#include "clzones.h"
#include "zone_edit.h"
#include "construction.h"
#include "crafting.h"
#include "disassembly.h"
#include "flag.h"
#include "magic.h"
#include "monster.h"
#include "mp_actor_binding.h"
#include "mp_client_conn.h"
#include "mp_combat_result.h"
#include "mp_npc_trade.h"
#include "mp_player_view.h"
#include "radio_car_control.h"
#include "recipe.h"
#include "remote_vehicle_activity.h"
#include "repair_activity.h"
#include "spell_casting_choice.h"
#include "talker.h"
#include "vertical_movement.h"
#include "cata_scope_helpers.h"
#include "output.h"
#include "catacharset.h"

#include "mtype.h"
#include "vehicle_control.h"
#include "domains/character/char_progression_social_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static bool submit_dialogue_start( ccb::sim::WorldRuntime &rt,
                                   const std::function<void( JsonOut & )> &write_target )
{
    world_session &session = *rt.multiplayer_session();
    if( is_client_waiting_for_ack( session ) || rt.u().get_moves() <= 0 ||
        session.client_inventory_activity.active ) {
        return false;
    }
    player_activity view{ invoke_item_activity_actor( item_location(), std::string() ) };
    view.set_execution( activity_execution::presentation );
    if( !begin_client_inventory_activity( rt, view ) ) {
        return false;
    }
    send_inventory_activity( rt, "start", [&]( JsonOut & out ) {
        out.member( "kind", "dialogue" );
        write_target( out );
    } );
    return true;
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

bool begin_client_inventory_activity( ccb::sim::WorldRuntime &rt, const player_activity &activity )
{
    world_session &session = *rt.multiplayer_session();
    inventory_activity_client_state &view = session.client_inventory_activity;
    if( view.active || !is_client_mode( session ) || is_client_waiting_for_ack( session ) ||
        rt.u().get_moves() <= 0 ) {
        return false;
    }
    view.active = true;
    view.finished = false;
    view.cancel_requested = false;
    view.needs_placement = false;
    view.item_use_progress.clear();
    view.liquid_source_uid = 0;
    view.remote_security_prompt = false;
    view.tree_direction_prompt = false;
    view.smash_prompt.clear();
    view.repair_prompt.reset();
    view.disassembly_prompt.reset();
    view.spell_prompt.reset();
    view.zone_editor.reset();
    view.peek.reset();
    view.pending_automove.reset();
    view.automatic_mining = false;
    view.automatic_mining_succeeded = false;
    view.spellbook_ready = false;
    view.spellbook_recast = false;
    view.remote_vehicle_target = 0;
    view.remote_controller = {};
    view.remote_controller_preview.reset();
    view.craft_decision.clear();
    view.construction_decision.clear();
    view.construction_prompt.clear();
    view.construction_text = false;
    view.dialogue_prompt.reset();
    ccb::sim::session::clear_mp_dialogue_view();
    view.activity.clear();
    rt.u().assign_activity( activity );
    return true;
}

bool begin_client_inventory_activity( ccb::sim::WorldRuntime &rt, const activity_actor &actor )
{
    return begin_client_inventory_activity( rt, player_activity( actor ) );
}

void send_inventory_activity( ccb::sim::WorldRuntime &rt, const std::string &operation,
                              const std::function<void( JsonOut & )> &fields )
{
    world_session &session = *rt.multiplayer_session();
    inventory_activity_client_state &view = session.client_inventory_activity;
    if( !is_client_mode( session ) || !view.active || view.pending_request != 0 ||
        view.next_request == std::numeric_limits<int64_t>::max() ) {
        return;
    }
    if( operation != "cancel" && ( rt.u().get_moves() <= 0 ||
                                   is_client_waiting_for_ack( session ) ) ) {
        return;
    }
    std::ostringstream stream;
    JsonOut out( stream );
    out.start_object();
    out.member( "type", "action" );
    out.member( "action", operation == "cancel" ? "inventory_activity_cancel" : "inventory_activity" );
    out.member( "operation", operation );
    out.member( "request", ++view.next_request );
    out.member( "activity", view.activity );
    out.member( "inventory_revision", session.client_pickup.revision );
    out.member( "grant_seq", session.client_turn.client_last_grant_seq );
    if( fields ) {
        fields( out );
    }
    out.end_object();
    view.pending_request = view.next_request;
    client_send( session, stream.str() );
    rt.u().set_moves( 0 );
    client_mark_action_sent( session );
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void dialogue_view_option::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "text", text );
    out.member( "color", color );
    out.member( "selectable", selectable );
    out.member( "confirm_hostile", confirm_hostile );
    out.member( "confirm_helpless", confirm_helpless );
    out.member( "quit_candidate", quit_candidate );
    out.end_object();
}

void dialogue_view_option::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "text", text, true );
    data.read( "color", color, true );
    data.read( "selectable", selectable, true );
    data.read( "confirm_hostile", confirm_hostile, true );
    data.read( "confirm_helpless", confirm_helpless, true );
    data.read( "quit_candidate", quit_candidate, true );
}

void npc_seminar_prompt::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "id", id );
    out.member( "status", status );
    out.member( "candidates", candidates );
    out.end_object();
}

void npc_seminar_prompt::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "id", id, true );
    data.read( "status", status, true );
    data.read( "candidates", candidates, true );
}

void npc_item_offer_prompt::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "id", id );
    out.member( "replacement_question", replacement_question );
    out.end_object();
}

void npc_item_offer_prompt::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "id", id, true );
    data.read( "replacement_question", replacement_question, true );
}

void dialogue_view_prompt::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "session_id", session_id );
    out.member( "response_revision", response_revision );
    out.member( "speaker_name", speaker_name );
    out.member( "speaker_color", speaker_color );
    out.member( "challenge", challenge );
    out.member( "player_response", player_response );
    out.member( "remote_name", remote_name );
    out.member( "is_computer", is_computer );
    out.member( "is_not_conversation", is_not_conversation );
    out.member( "is_remote", is_remote );
    out.member( "append_challenge", append_challenge );
    out.member( "options", options );
    if( trade ) {
        out.member( "trade", *trade );
    }
    if( seminar ) {
        out.member( "seminar", *seminar );
    }
    if( item_offer ) {
        out.member( "item_offer", *item_offer );
    }
    out.end_object();
}

void dialogue_view_prompt::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "session_id", session_id, true );
    data.read( "response_revision", response_revision, true );
    data.read( "speaker_name", speaker_name, true );
    data.read( "speaker_color", speaker_color, true );
    data.read( "challenge", challenge, true );
    data.read( "player_response", player_response, true );
    data.read( "remote_name", remote_name, true );
    data.read( "is_computer", is_computer, true );
    data.read( "is_not_conversation", is_not_conversation, true );
    data.read( "is_remote", is_remote, true );
    data.read( "append_challenge", append_challenge, true );
    data.read( "options", options, true );
    if( data.has_object( "trade" ) ) {
        auto snapshot = std::make_shared<npc_trade_prompt>();
        data.read( "trade", *snapshot, true );
        trade = std::move( snapshot );
    } else {
        trade.reset();
    }
    if( data.has_object( "seminar" ) ) {
        data.read( "seminar", seminar.emplace(), true );
    } else {
        seminar.reset();
    }
    if( data.has_object( "item_offer" ) ) {
        data.read( "item_offer", item_offer.emplace(), true );
    } else {
        item_offer.reset();
    }
}

static void apply_activity_view_prompts( avatar &u, inventory_activity_client_state &view,
        const JsonObject &response )
{
    view.item_use_progress = response.get_string( "item_use_progress", "" );
    view.liquid_source_uid = 0;
    response.read( "liquid_source_uid", view.liquid_source_uid );
    view.remote_security_prompt = response.get_bool( "remote_security_prompt", false );
    view.tree_direction_prompt = response.get_bool( "tree_direction_prompt", false );
    view.smash_prompt = response.get_string( "smash_prompt", "" );
    view.repair_prompt.reset();
    view.disassembly_prompt.reset();
    if( response.has_object( "disassembly_prompt" ) ) {
        view.disassembly_prompt = std::make_shared<disassembly_selection>();
        response.read( "disassembly_prompt", *view.disassembly_prompt, true );
    }
    view.spellbook_ready = response.get_bool( "spellbook_ready", false );
    view.spellbook_recast = response.get_bool( "spellbook_recast", false );
    view.peek.reset();
    if( response.has_object( "peek" ) ) {
        view.peek.emplace();
        response.read( "peek", *view.peek, true );
    }
    view.vertical_prompt.reset();
    if( response.has_object( "vertical_prompt" ) ) {
        view.vertical_prompt = std::make_shared<vertical_move_prompt>();
        response.read( "vertical_prompt", *view.vertical_prompt, true );
    }
    view.spell_prompt.reset();
    if( response.has_object( "spell_prompt" ) ) {
        view.spell_prompt = std::make_shared<spell_casting_prompt>();
        response.read( "spell_prompt", *view.spell_prompt, true );
    }
    if( response.has_object( "repair_prompt" ) ) {
        view.repair_prompt = std::make_shared<repair_activity_actor>();
        view.repair_prompt->read( response.get_object( "repair_prompt" ) );
    }
    view.remote_vehicle_target = 0;
    response.read( "remote_vehicle_target", view.remote_vehicle_target );
    view.remote_controller = {};
    response.read( "remote_controller", view.remote_controller );
    view.remote_controller_preview.reset();
    if( response.has_object( "remote_controller_preview" ) ) {
        view.remote_controller_preview = std::make_shared<item>();
        response.read( "remote_controller_preview", *view.remote_controller_preview, true );
    }
    view.craft_decision = response.get_string( "craft_decision", "" );
    view.construction_decision = response.get_string( "construction_decision", "" );
    view.construction_prompt = response.get_string( "construction_prompt", "" );
    view.construction_text = response.get_bool( "construction_text", false );
    if( u.mind().activity && u.mind().activity.actor ) {
        u.mind().activity.actor->apply_client_view_progress( response );
    }
    for( const char *const key : {
             "preview", "craft_preview", "liquid_preview"
         } ) {
        if( response.has_object( key ) ) {
            view.preview = std::make_shared<item>();
            response.read( key, *view.preview, true );
        }
    }
    if( view.craft_decision == "repeat" ) {
        response.read( "craft_recipe", view.craft_recipe, true );
        response.read( "craft_batch", view.craft_batch, true );
        response.read( "craft_location", view.craft_location );
    }
}

bool apply_inventory_activity_result( ccb::sim::WorldRuntime &rt, const JsonObject &response )
{
    if( response.get_string( "type", "" ) != "inventory_activity_result" ) {
        return false;
    }
    response.bind_world( &rt );
    world_session &session = *rt.multiplayer_session();
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( &rt ) );
    inventory_activity_client_state &view = session.client_inventory_activity;
    avatar &u = rt.u();

    JsonObject combat = response.get_object( "combat" );
    combat.allow_omitted_members();
    if( !apply_combat_result( u, combat, session.client_pickup ) ) {
        return true;
    }
    if( response.has_object( "casting_state" ) ) {
        u.progression().magic->load_casting_state( response.get_object( "casting_state" ) );
    }
    if( response.read( "controlling_vehicle", u.body_state().controlling_vehicle ) ) {
        set_client_ctrl_veh( session, u.body_state().controlling_vehicle );
    }
    response.read( "in_vehicle", u.body_state().in_vehicle );
    if( response.has_object( "radio_car" ) ) {
        apply_radio_car_binding( u, response.get_object( "radio_car" ) );
    }
    if( response.has_object( "remote_vehicle" ) ) {
        apply_remote_vehicle_binding( u, response.get_object( "remote_vehicle" ) );
    }
    if( response.has_member( "lua_character_state" ) ) {
        response.read( "lua_character_state", u.identity().lua_character_state, true );
    }
    if( response.has_object( "needs" ) ) {
        ccb::domains::character::load_needs_state( u,  response.get_object( "needs" ) );
    }
    if( response.has_object( "body" ) ) {
        u.load_turn_state( response.get_object( "body" ) );
        ccb::domains::character::load_practice_state( u,  response.get_object( "practice" ) );
    }
    if( response.has_object( "missions" ) ) {
        apply_mission_view( response.get_object( "missions" ), u );
    }
    if( response.has_array( "radio_contacts" ) ) {
        apply_radio_contacts( response.get_array( "radio_contacts" ),
                              session.client_radio_contacts );
    }
    if( view.active && response.get_int64( "request" ) == view.pending_request ) {
        view.pending_request = 0;
        if( response.has_object( "dialogue_prompt" ) ) {
            auto prompt = std::make_shared<dialogue_view_prompt>();
            response.read( "dialogue_prompt", *prompt, true );
            const bool reset_ui = !view.dialogue_prompt ||
                                  view.dialogue_prompt->session_id != prompt->session_id;
            ccb::sim::session::sync_mp_dialogue_view( reset_ui, *prompt );
            view.dialogue_prompt = std::move( prompt );
        } else {
            view.dialogue_prompt.reset();
            ccb::sim::session::clear_mp_dialogue_view();
        }
        view.zone_action_menu = response.get_bool( "zone_actions", false );
        view.zone_editor = response.has_object( "zone_editor" ) ?
                           zone_edit_session::read_view( u, response.get_object( "zone_editor" ) ) : nullptr;
        const std::string next_activity = response.get_string( "activity" );
        view.finished = next_activity.empty();
        if( view.finished && view.automatic_mining && view.pending_automove && !view.cancel_requested &&
            response.has_member( "automatic_mining_destination" ) ) {
            tripoint_abs_ms destination;
            response.read( "automatic_mining_destination", destination, true );
            view.automatic_mining_succeeded = destination == view.pending_automove->target;
        }
        const bool retain_activity = u.mind().activity && u.mind().activity.actor &&
                                     u.mind().activity.actor->retain_client_activity_id_on_finish();
        // Keep the accepted construction generation until the view is cleared:
        // an empty first reply rejects a start, while an empty later reply ends work.
        if( !view.finished || !retain_activity ) {
            view.activity = next_activity;
        }
        view.needs_placement = response.get_bool( "needs_placement" );
        view.can_wield = response.get_bool( "can_wield", false );
        view.preview.reset();
        apply_activity_view_prompts( u, view, response );
        if( inventory_activity_view( u.mind().activity ) ) {
            u.mind().activity.moves_total = response.get_int( "moves_total" );
            u.mind().activity.moves_left = response.get_int( "moves_left" );
        }
    }
    return true;
}

bool client_start_radio_dialogue( ccb::sim::WorldRuntime &rt, const character_id target )
{
    return is_client_mode( *rt.multiplayer_session() ) && target.is_valid() &&
    submit_dialogue_start( rt, [&]( JsonOut & out ) {
        out.member( "target_npc", target.get_value() );
        out.member( "radio_contact", true );
    } );
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool client_start_radio_dialogue( const character_id target )
{
    return g != nullptr && client_start_radio_dialogue( g->runtime(), target );
}

std::optional<bool> client_start_dialogue( ccb::sim::WorldRuntime &rt, const talker &target,
        bool radio_contact, bool is_computer, bool is_not_conversation,
        const std::string &remote_name )
{
    if( !is_client_mode( *rt.multiplayer_session() ) ) {
        return std::nullopt;
    }
    const npc *guy = target.get_const_npc();
    const monster *mon = target.get_const_monster();
    if( !guy && !mon ) {
        return std::nullopt;
    }
    if( guy && ( guy->is_dead() || guy->is_hallucination() ||
                 is_player_proxy( *guy ) ) ) {
        return false;
    }
    if( mon && ( mon->is_dead() || !mon->has_flag( mon_flag_CONVERSATION ) ||
                 mon->type->chat_topics.empty() || radio_contact ) ) {
        return false;
    }
    if( radio_contact && guy ) {
        return client_start_radio_dialogue( rt, host_npc_identity( *guy ) );
    }
    return submit_dialogue_start( rt, [&]( JsonOut & out ) {
        out.member( "is_computer", is_computer );
        out.member( "is_not_conversation", is_not_conversation );
        out.member( "remote_name", remote_name );
        if( guy ) {
            out.member( "target_npc", host_npc_identity( *guy ) );
            out.member( "target", guy->pos_abs() );
        } else if( mon ) {
            out.member( "target", mon->pos_abs() );
        }
    } );
}

// WAVE2-CROSS-SHARD
std::optional<bool> client_start_dialogue( const talker &target, bool radio_contact,
        bool is_computer, bool is_not_conversation, const std::string &remote_name )
{
    if( g == nullptr ) {
        return std::nullopt;
    }
    return client_start_dialogue( g->runtime(), target, radio_contact, is_computer,
                                  is_not_conversation, remote_name );
}

bool client_choose_dialogue_response( ccb::sim::WorldRuntime &rt, uint64_t session_id,
                                      uint64_t response_revision, std::size_t index )
{
    world_session &session = *rt.multiplayer_session();
    inventory_activity_client_state &view = session.client_inventory_activity;
    if( !is_client_mode( session ) || !view.active || view.pending_request != 0 ||
        !view.dialogue_prompt || view.dialogue_prompt->session_id != session_id ||
        view.dialogue_prompt->response_revision != response_revision ||
        is_client_waiting_for_ack( session ) || rt.u().get_moves() <= 0 ||
        index >= view.dialogue_prompt->options.size() ||
        !view.dialogue_prompt->options[index].selectable ) {
        return false;
    }
    send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( session_id ) );
        out.member( "response_revision", static_cast<int64_t>( response_revision ) );
        out.member( "response_index", static_cast<int>( index ) );
    } );
    return view.pending_request != 0;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool client_choose_dialogue_response( uint64_t session_id, uint64_t response_revision,
                                      std::size_t index )
{
    return g != nullptr && client_choose_dialogue_response( g->runtime(), session_id,
            response_revision, index );
}

bool client_dialogue_special_action( ccb::sim::WorldRuntime &rt, uint64_t session_id,
                                     uint64_t response_revision, const std::string &action )
{
    world_session &session = *rt.multiplayer_session();
    inventory_activity_client_state &view = session.client_inventory_activity;
    if( !is_client_mode( session ) || !view.active || view.pending_request != 0 ||
        !view.dialogue_prompt || view.dialogue_prompt->session_id != session_id ||
        view.dialogue_prompt->response_revision != response_revision ||
        is_client_waiting_for_ack( session ) || rt.u().get_moves() <= 0 ||
        action.empty() ) {
        return false;
    }
    send_inventory_activity( rt, "choose", [&]( JsonOut & out ) {
        out.member( "dialogue_session", static_cast<int64_t>( session_id ) );
        out.member( "response_revision", static_cast<int64_t>( response_revision ) );
        out.member( "special_action", action );
    } );
    return view.pending_request != 0;
}

// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool client_dialogue_special_action( uint64_t session_id, uint64_t response_revision,
                                     const std::string &action )
{
    return g != nullptr && client_dialogue_special_action( g->runtime(), session_id,
            response_revision, action );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
