#include "session/multiplayer/mp_session_hooks_impl.h"

#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/systems/enums.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/map/map_simulation_regions.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_firearm.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_melee.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "session/multiplayer/mp_throw.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/character/player_identity.h"
#include "session/multiplayer/mp_command_bridge.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/message_sink.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vehicle_control.h"

namespace ccb::session::mp
{
namespace
{

protocol::world_coord to_wc( const tripoint_abs_ms &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

protocol::world_coord to_wc( const tripoint_abs_omt &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

tripoint_abs_ms to_abs( const protocol::world_coord &c ) noexcept
{
    return tripoint_abs_ms{ c.x, c.y, c.z };
}

tripoint_bub_ms to_bub( const protocol::world_coord &c ) noexcept
{
    return tripoint_bub_ms{ c.x, c.y, c.z };
}

} // namespace

scent_map *MpSessionHooksImpl::scent_for_active_map( const sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() != nullptr && rt.multiplayer_session()->has_regions() ) {
        return rt.multiplayer_session()->scent_for( rt.current_map() );
    }
    return nullptr;
}

void MpSessionHooksImpl::bind_world_session( sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        rt.multiplayer_session()->bind_world( &rt );
    }
}

bool MpSessionHooksImpl::is_client_mode( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::is_client_mode( *rt.multiplayer_session() );
}

bool MpSessionHooksImpl::is_hosting( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::is_hosting( *rt.multiplayer_session() );
}

bool MpSessionHooksImpl::client_suppress_self_gravity( const Character &who ) const
{
    return cata_mp::client_suppress_self_gravity( who );
}

bool MpSessionHooksImpl::client_ctrl_veh( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::client_ctrl_veh( *rt.multiplayer_session() );
}

protocol::world_coord MpSessionHooksImpl::client_ctrl_veh_abs(
    const sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return {};
    }
    return to_wc( cata_mp::client_ctrl_veh_abs( *rt.multiplayer_session() ) );
}

protocol::world_coord MpSessionHooksImpl::mp_client_spawn_omt(
    const sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return {};
    }
    return to_wc( cata_mp::mp_client_spawn_omt( *rt.multiplayer_session() ) );
}

void MpSessionHooksImpl::mp_client_prepare_spawn( sim::WorldRuntime &rt ) const
{
    cata_mp::mp_client_prepare_spawn( rt );
}

void MpSessionHooksImpl::mp_on_world_exit( sim::WorldRuntime &rt ) const
{
    cata_mp::mp_on_world_exit( rt );
}

void MpSessionHooksImpl::prepare_for_world_load( sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        rt.multiplayer_session()->prepare_for_world_load();
    }
}

void MpSessionHooksImpl::refresh_resident_regions(
    sim::WorldRuntime &rt, const bool before_primary_relocation ) const
{
    cata_mp::refresh_resident_regions( rt, before_primary_relocation );
}

void MpSessionHooksImpl::host_broadcast_vehicle_step( sim::WorldRuntime &rt ) const
{
    cata_mp::host_broadcast_vehicle_step( rt );
}

void MpSessionHooksImpl::mp_log( const std::string &msg ) const
{
    cata_mp::mp_log( msg );
}

void MpSessionHooksImpl::mp_log_safemode_check(
    const sim::WorldRuntime &rt, const int newseen,
    const int mostseen, const int safe_mode ) const
{
    cata_mp::mp_log_safemode_check( rt, newseen, mostseen, safe_mode );
}

bool MpSessionHooksImpl::has_regions( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr && rt.multiplayer_session()->has_regions();
}

bool MpSessionHooksImpl::has_remote_players( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr &&
           !rt.multiplayer_session()->remote_players.empty();
}

map *MpSessionHooksImpl::loaded_map_at_sm(
    const sim::WorldRuntime &rt, map &primary, const protocol::world_coord &sm_abs ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return nullptr;
    }
    return rt.multiplayer_session()->loaded_map_at(
               primary, tripoint_abs_sm( sm_abs.x, sm_abs.y, sm_abs.z ) );
}

map &MpSessionHooksImpl::map_for_sm(
    const sim::WorldRuntime &rt, map &primary, const protocol::world_coord &sm_abs ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return primary;
    }
    return rt.multiplayer_session()->map_for(
               primary, tripoint_abs_sm( sm_abs.x, sm_abs.y, sm_abs.z ) );
}

void MpSessionHooksImpl::visit_resident_maps(
    const sim::WorldRuntime &rt, map &primary,
    const std::function<void( map & )> &visitor ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        rt.multiplayer_session()->visit_resident_maps( primary, visitor );
    }
}

void MpSessionHooksImpl::for_each_active_map(
    const sim::WorldRuntime &rt, map &primary,
    const std::function<void( map & )> &visitor ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return;
    }
    for( const auto &entry : rt.multiplayer_session()->active_maps( primary ) ) {
        visitor( entry.get() );
    }
}

void MpSessionHooksImpl::insert_pending_support(
    sim::WorldRuntime &rt, const protocol::world_coord &abs_ms ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        rt.multiplayer_session()->pending_support.insert( to_abs( abs_ms ) );
    }
}

std::vector<protocol::world_coord> MpSessionHooksImpl::take_pending_support(
    sim::WorldRuntime &rt ) const
{
    std::vector<protocol::world_coord> out;
    if( rt.multiplayer_session() == nullptr ) {
        return out;
    }
    auto due = std::exchange( rt.multiplayer_session()->pending_support, {} );
    out.reserve( due.size() );
    for( const tripoint_abs_ms &p : due ) {
        out.push_back( to_wc( p ) );
    }
    return out;
}

void MpSessionHooksImpl::shift_map_with_regions(
    const sim::WorldRuntime &rt, map &here, const int dx, const int dy ) const
{
    std::optional<map_simulation_regions> regions;
    if( rt.multiplayer_session() != nullptr &&
        rt.multiplayer_session()->has_regions() && here.is_reality_bubble() ) {
        regions.emplace( rt.multiplayer_session()->simulation_regions( here ) );
    }
    const inclusive_rectangle<point_rel_sm> size_1( { -1, -1 }, { 1, 1 } );
    point_rel_sm remaining_shift( dx, dy );
    while( remaining_shift != point_rel_sm::zero ) {
        const point_rel_sm this_shift = clamp( remaining_shift, size_1 );
        here.shift( this_shift, regions ? &*regions : nullptr );
        remaining_shift -= this_shift;
    }
}

void MpSessionHooksImpl::spawn_monsters_with_regions(
    const sim::WorldRuntime &rt, map &here ) const
{
    if( rt.multiplayer_session() != nullptr && rt.multiplayer_session()->has_regions() ) {
        const map_simulation_regions regions =
            rt.multiplayer_session()->simulation_regions( here );
        here.spawn_monsters( true, false, &regions );
    } else {
        here.spawn_monsters( true );
    }
}

void MpSessionHooksImpl::mp_relay_shout(
    sim::WorldRuntime &rt, const int volume, const bool is_order ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::mp_relay_shout( *rt.multiplayer_session(), volume, is_order );
    }
}

std::optional<std::string> MpSessionHooksImpl::queue_player_feedback_msg(
    const npc &actor, const int msg_type, const std::string &text ) const
{
    const game_message_params params( static_cast<game_message_type>( msg_type ) );
    const std::optional<cata_mp::player_id> owner =
        cata_mp::queue_player_feedback( actor, params, text );
    if( owner ) {
        return owner->str();
    }
    return std::nullopt;
}

void MpSessionHooksImpl::broadcast_observer_message_excl(
    sim::WorldRuntime &rt, const sim::MessageSpec &spec,
    const std::string &subject_name, const std::string &target_name,
    const std::optional<std::string> &exclude_player_id ) const
{
    std::optional<cata_mp::player_id> exclude;
    if( exclude_player_id ) {
        exclude = cata_mp::player_id( *exclude_player_id );
    }
    cata_mp::broadcast_observer_message( rt, spec, subject_name, target_name, exclude );
}

void MpSessionHooksImpl::notify_craft_owner(
    sim::WorldRuntime &rt, const int owner_id, const std::string &message,
    const bool alarm ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::notify_craft_owner(
            *rt.multiplayer_session(), character_id( owner_id ), message, alarm );
    }
}

bool MpSessionHooksImpl::is_partner_npc(
    const sim::WorldRuntime &rt, const int char_id ) const
{
    return cata_mp::is_partner_npc( rt, character_id( char_id ) );
}

bool MpSessionHooksImpl::is_partner_helping(
    const sim::WorldRuntime &rt, const int helper_id, const int worker_id ) const
{
    return cata_mp::is_partner_helping(
               rt, character_id( helper_id ), character_id( worker_id ) );
}

bool MpSessionHooksImpl::is_partner_in_wait_activity(
    const sim::WorldRuntime &rt, const int target_id ) const
{
    return cata_mp::is_partner_in_wait_activity( rt, character_id( target_id ) );
}

bool MpSessionHooksImpl::partner_activity_accepts_help(
    const sim::WorldRuntime &rt, const int target_id ) const
{
    return cata_mp::partner_activity_accepts_help( rt, character_id( target_id ) );
}

bool MpSessionHooksImpl::tap_waiting_partner(
    const Character &who, Character &target ) const
{
    return cata_mp::tap_waiting_partner( who, target );
}

bool MpSessionHooksImpl::start_helping_partner(
    sim::WorldRuntime &rt, const int target_id ) const
{
    return cata_mp::start_helping_partner( rt, character_id( target_id ) );
}

void MpSessionHooksImpl::mark_partner_swap_pending(
    sim::WorldRuntime &rt, const int target_id ) const
{
    cata_mp::mark_partner_swap_pending( rt, character_id( target_id ) );
}

void MpSessionHooksImpl::mark_partner_push_pending(
    sim::WorldRuntime &rt, const int target_id ) const
{
    cata_mp::mark_partner_push_pending( rt, character_id( target_id ) );
}

void MpSessionHooksImpl::client_send_partner_action(
    sim::WorldRuntime &rt, const std::string &action, const int target_id ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return;
    }
    cata_mp::client_send(
        *rt.multiplayer_session(),
        cata_mp::client_partner_action( rt, action, character_id( target_id ) ) );
    cata_mp::client_mark_action_sent( *rt.multiplayer_session() );
}

void MpSessionHooksImpl::mp_handle_pass_item(
    sim::WorldRuntime &rt, const int target_id ) const
{
    cata_mp::mp_handle_pass_item( rt, character_id( target_id ) );
}

void MpSessionHooksImpl::mp_high_five(
    sim::WorldRuntime &rt, const int target_id ) const
{
    cata_mp::mp_high_five( rt, character_id( target_id ) );
}

std::optional<bool> MpSessionHooksImpl::client_start_dialogue(
    sim::WorldRuntime &rt, const talker &target, const bool radio_contact,
    const bool is_computer, const bool is_not_conversation,
    const std::string &remote_name ) const
{
    return cata_mp::client_start_dialogue(
               rt, target, radio_contact, is_computer, is_not_conversation, remote_name );
}

bool MpSessionHooksImpl::execute_throw_cmd(
    Character &actor, map &here, const protocol::ThrowCmd &cmd,
    const cata_mp::peek_authorization *const peek ) const
{
    return cata_mp::execute_throw_intent( actor, here, from_throw_cmd( cmd ), peek );
}

cata_mp::firearm_outcome MpSessionHooksImpl::execute_firearm_cmd(
    Character &actor, map &here, cata_mp::firearm_state &state,
    const protocol::FirearmActionCmd &cmd ) const
{
    return cata_mp::execute_firearm_intent( actor, here, state, from_firearm_cmd( cmd ) );
}

cata_mp::firearm_outcome MpSessionHooksImpl::execute_firearm_cmd_stateless(
    Character &actor, map &here, const protocol::FirearmActionCmd &cmd ) const
{
    cata_mp::firearm_state ephemeral;
    return cata_mp::execute_firearm_intent( actor, here, ephemeral, from_firearm_cmd( cmd ) );
}

void MpSessionHooksImpl::finish_firearm_activity(
    Character &who, cata_mp::firearm_state &state,
    const bool canceled, const bool unload_ras ) const
{
    cata_mp::finish_firearm_activity( who, state, canceled, unload_ras );
}

std::string MpSessionHooksImpl::execute_pickup_request(
    Character &who, map &here, const JsonObject &request,
    cata_mp::pickup_host_state &state ) const
{
    return cata_mp::execute_pickup_request( who, here, request, state );
}

bool MpSessionHooksImpl::execute_equipment_intent_json(
    Character &who, map &here, const std::string &raw_intent_json,
    std::string &out_operation ) const
{
    JsonValue jv = json_loader::from_string( raw_intent_json );
    JsonObject jo = jv.get_object();
    jo.allow_omitted_members();
    cata_mp::equipment_intent intent;
    intent.deserialize( jo );
    out_operation = intent.operation;
    return cata_mp::execute_equipment_intent( who, here, intent );
}

std::string MpSessionHooksImpl::execute_give_request(
    Character &giver, Character *const receiver, const JsonObject &request,
    cata_mp::pickup_host_state &state, bool &out_transferred ) const
{
    const cata_mp::give_result res =
        cata_mp::execute_give_request( giver, receiver, request, state );
    out_transferred = res.transferred;
    return res.response;
}

std::string MpSessionHooksImpl::execute_inventory_activity_request(
    Character &who, map &here, const JsonObject &request,
    cata_mp::inventory_activity_host_state &state,
    cata_mp::pickup_host_state &inventory, const bool authorized ) const
{
    return cata_mp::execute_inventory_activity_request(
               who, here, request, state, inventory, authorized );
}

void MpSessionHooksImpl::do_owned_wear_json(
    player_activity &activity, Character &who, std::string &selection_json ) const
{
    JsonValue jv = json_loader::from_string( selection_json );
    std::vector<cata_mp::equipment_intent> pending;
    for( const JsonValue &elem : jv.get_array() ) {
        JsonObject eo = elem.get_object();
        eo.allow_omitted_members();
        cata_mp::equipment_intent entry;
        entry.deserialize( eo );
        pending.push_back( std::move( entry ) );
    }
    cata_mp::do_owned_wear( activity, who, pending );
    std::ostringstream os;
    JsonOut jsout( os );
    jsout.start_array();
    for( const cata_mp::equipment_intent &entry : pending ) {
        entry.serialize( jsout );
    }
    jsout.end_array();
    selection_json = os.str();
}

sim::session::FirearmViewPhase MpSessionHooksImpl::client_firearm_phase(
    const sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return sim::session::FirearmViewPhase::inactive;
    }
    switch( cata_mp::client_firearm_phase( *rt.multiplayer_session() ) ) {
        case cata_mp::firearm_view_phase::inactive:
            return sim::session::FirearmViewPhase::inactive;
        case cata_mp::firearm_view_phase::preparing:
            return sim::session::FirearmViewPhase::preparing;
        case cata_mp::firearm_view_phase::pending:
            return sim::session::FirearmViewPhase::pending;
        case cata_mp::firearm_view_phase::aiming:
            return sim::session::FirearmViewPhase::aiming;
        case cata_mp::firearm_view_phase::finished:
            return sim::session::FirearmViewPhase::finished;
        case cata_mp::firearm_view_phase::rejected:
            return sim::session::FirearmViewPhase::rejected;
    }
    return sim::session::FirearmViewPhase::inactive;
}

bool MpSessionHooksImpl::client_uses_firearm_intents(
    const sim::WorldRuntime &rt, const item &weapon ) const
{
    return cata_mp::client_uses_firearm_intents( rt, weapon );
}

void MpSessionHooksImpl::client_start_firearm_activity(
    sim::WorldRuntime &rt, const unsigned int bionic_uid ) const
{
    cata_mp::client_start_firearm_activity( rt, bionic_uid );
}

void MpSessionHooksImpl::client_request_firearm(
    sim::WorldRuntime &rt, const protocol::world_coord &target_bub,
    const std::string &action ) const
{
    cata_mp::client_request_firearm( rt, to_bub( target_bub ), action );
}

void MpSessionHooksImpl::client_apply_firearm_preview(
    sim::WorldRuntime &rt, aim_activity_actor &aim ) const
{
    cata_mp::client_apply_firearm_preview( rt, aim );
}

void MpSessionHooksImpl::client_cancel_firearm_activity(
    sim::WorldRuntime &rt, const bool unload_ras ) const
{
    cata_mp::client_cancel_firearm_activity( rt, unload_ras );
}

void MpSessionHooksImpl::client_finish_firearm_activity( sim::WorldRuntime &rt ) const
{
    cata_mp::client_finish_firearm_activity( rt );
}

const item *MpSessionHooksImpl::bionic_firearm_source(
    const Character &who, const unsigned int uid ) const
{
    return cata_mp::bionic_firearm_source( who, uid );
}

void MpSessionHooksImpl::client_step_inventory_activity( sim::WorldRuntime &rt ) const
{
    cata_mp::client_step_inventory_activity( rt );
}

void MpSessionHooksImpl::client_cancel_inventory_activity( sim::WorldRuntime &rt ) const
{
    cata_mp::client_cancel_inventory_activity( rt );
}

void MpSessionHooksImpl::set_client_turn_activity(
    sim::WorldRuntime &rt, const std::string &activity_id_str ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::set_client_turn_activity( *rt.multiplayer_session(), activity_id_str );
    }
}

void MpSessionHooksImpl::client_send_activity_start(
    sim::WorldRuntime &rt, const std::string &activity_id_str ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::client_send_activity_start( *rt.multiplayer_session(), activity_id_str );
    }
}

std::unique_ptr<sim::session::IMpSessionHooks> create_mp_session_hooks()
{
    return std::make_unique<MpSessionHooksImpl>();
}

} // namespace ccb::session::mp
