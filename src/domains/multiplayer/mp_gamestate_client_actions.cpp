#include "domains/multiplayer/mp_internal.h"
#include "mp_gamestate.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <exception>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "coordinates.h"
#include "game.h"
#include "json.h"
#include "json_loader.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "string_formatter.h"
#include "translations.h"
#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "creature_tracker.h"
#include "creature.h"
#include "effect.h"
#include "inventory.h"
#include "item_location.h"
#include "item_source.h"
#include "sim/world/choice_session.h"
#include "map_viewpoint.h"
#include "monster.h"
#include "pickup.h"
#include "output.h"
#include "sleep.h"
#include "mp_firearm.h"
#include "mp_melee.h"
#include "mp_throw.h"
#include "mp_log.h"
#include "type_id.h"

#include "sling.h"
#include "domains/items/item_firearm_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
item_location client_firearm_weapon( const ccb::sim::WorldRuntime &rt )
{
    avatar &who = rt.u();
    item_location weapon;
    if( who.mind().activity && who.mind().activity.actor &&
        who.mind().activity.actor->resolve_aim_weapon( who, weapon ) ) {
        return weapon;
    }
    return who.get_wielded_item();
}
} // namespace

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void set_client_turn_activity( world_session &session, const std::string &activity_id_str )
{
    session.client_turn.client_turn_activity = activity_id_str;
}

// WAVE2-CROSS-SHARD
void set_client_turn_activity( const std::string &activity_id_str )
{
    if( g != nullptr ) {
        set_client_turn_activity( g->multiplayer_session(), activity_id_str );
    }
}

const std::string &get_client_turn_activity( const world_session &session )
{
    return session.client_turn.client_turn_activity;
}

character_id get_host_npc_character_id( const world_session &session )
{
    return session.client_host_actor.id();
}

// STEP3-LEGACY-WRAPPER
character_id get_host_npc_character_id()
{
    return g != nullptr ? get_host_npc_character_id( g->multiplayer_session() ) : character_id();
}

std::vector<player_light> player_lights( const ccb::sim::WorldRuntime &rt )
{
    std::vector<player_light> result;
    const world_session &session = *rt.multiplayer_session();
    if( is_client_mode( session ) ) {
        const npc *host = mp_host_view_actor( rt );
        if( host && session.host_observation.mp_host_luminance > 0 ) {
            result.push_back( { host->pos_bub(), session.host_observation.mp_host_luminance } );
        }
        for( const auto &entry : session.client_player_views ) {
            const npc *actor = mp_loaded_actor( rt, entry.second->actor );
            const float luminance = entry.second->observation.mp_remote_player_luminance;
            if( actor && luminance > 0 ) {
                result.push_back( { actor->pos_bub(), luminance } );
            }
        }
    }
    return result;
}

// WAVE2-CROSS-SHARD
std::vector<player_light> player_lights()
{
    return g != nullptr ? player_lights( g->runtime() ) : std::vector<player_light> {};
}

bool client_uses_firearm_intents( const ccb::sim::WorldRuntime &rt, const item &weapon )
{
    const item_location current = client_firearm_weapon( rt );
    return is_client_mode( *rt.multiplayer_session() ) && current && &*current == &weapon &&
           supports_firearm_intents( weapon );
}

// WAVE2-CROSS-SHARD
bool client_uses_firearm_intents( const item &weapon )
{
    return g != nullptr && client_uses_firearm_intents( g->runtime(), weapon );
}

void client_start_firearm_activity( ccb::sim::WorldRuntime &rt, unsigned int bionic_uid )
{
    const item_location weapon = client_firearm_weapon( rt );
    if( weapon ) {
        world_session &session = *rt.multiplayer_session();
        const int64_t next_request = session.client_firearm.next_request;
        session.client_firearm = {};
        firearm_view_state &view = session.client_firearm;
        const item *installed = bionic_uid ? bionic_firearm_source( rt.u(),
            bionic_uid ) : nullptr;
        view.weapon = installed ? installed->uid().get_value() : weapon->uid().get_value();
        view.phase = firearm_view_phase::preparing;
        view.bionic = bionic_uid;
        view.next_request = next_request;
    }
}

// WAVE2-CROSS-SHARD
void client_start_firearm_activity( unsigned int bionic_uid )
{
    if( g != nullptr ) {
        client_start_firearm_activity( g->runtime(), bionic_uid );
    }
}

void client_finish_firearm_activity( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    const int64_t next_request = session.client_firearm.next_request;
    session.client_firearm = {};
    session.client_firearm.next_request = next_request;
}

// WAVE2-CROSS-SHARD
void client_finish_firearm_activity()
{
    if( g != nullptr ) {
        client_finish_firearm_activity( g->runtime() );
    }
}

void client_apply_firearm_preview( ccb::sim::WorldRuntime &rt, aim_activity_actor &aim )
{
    world_session &session = *rt.multiplayer_session();
    firearm_view_state &view = session.client_firearm;
    if( is_client_mode( session ) && view.bionic_preview && view.bionic == aim.bionic_source() ) {
        aim.update_bionic_weapon( view.bionic, *view.bionic_preview );
        view.bionic_preview.reset();
    }
}

// WAVE2-CROSS-SHARD
void client_apply_firearm_preview( aim_activity_actor &aim )
{
    if( g != nullptr ) {
        client_apply_firearm_preview( g->runtime(), aim );
    }
}

firearm_view_phase client_firearm_phase( const world_session &session )
{
    return session.client_firearm.phase;
}

// WAVE2-CROSS-SHARD
firearm_view_phase client_firearm_phase()
{
    return g != nullptr ? client_firearm_phase( g->multiplayer_session() ) :
           firearm_view_phase::inactive;
}

void client_finish_ready_firearm_activity( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    avatar &u = rt.u();
    if( !is_client_mode( session ) ) {
        return;
    }
    const firearm_view_phase firearm_phase = client_firearm_phase( session );
    firearm_view_state &view = session.client_firearm;
    if( view.bionic_preview && u.mind().activity && u.mind().activity.actor &&
        u.mind().activity.actor->apply_bionic_weapon_preview( view.bionic, *view.bionic_preview ) ) {
        view.bionic_preview.reset();
    }
    const item_location weapon = client_firearm_weapon( rt );
    if( weapon && is_sling_launcher( *weapon ) &&
        session.client_firearm.weapon == weapon->uid().get_value() ) {
        if( firearm_phase == firearm_view_phase::finished ||
            firearm_phase == firearm_view_phase::rejected ) {
            client_finish_firearm_activity( rt );
        } else if( !is_client_waiting_for_ack( session ) && u.get_moves() > 0 ) {
            if( firearm_phase == firearm_view_phase::preparing ) {
                client_request_firearm( rt, u.pos_bub(), "prepare" );
            } else if( firearm_phase == firearm_view_phase::aiming ) {
                aim_sling( u );
            }
        }
        return;
    }
    if( u.mind().activity.id() == activity_id( "ACT_AIM" ) && u.mind().activity.actor &&
        ( firearm_phase == firearm_view_phase::finished ||
          firearm_phase == firearm_view_phase::rejected ) ) {
        // Finalize only the local aiming view, outside packet parsing and
        // even with no AP. The server has already paid for the shot; this
        // must not turn into another compatibility wait on the next grant.
        u.mind().activity.actor->finish( u.mind().activity, u );
        set_client_turn_activity( session, u.mind().activity ? u.mind().activity.id().str() : "" );
    }
}

// STEP3-LEGACY-WRAPPER
void client_finish_ready_firearm_activity()
{
    if( g != nullptr ) {
        client_finish_ready_firearm_activity( g->runtime() );
    }
}

void client_request_firearm( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &target,
                             const std::string &action )
{
    client_request_firearm( rt, target, action, item_location() );
}

// WAVE2-CROSS-SHARD
void client_request_firearm( const tripoint_bub_ms &target, const std::string &action )
{
    if( g != nullptr ) {
        client_request_firearm( g->runtime(), target, action );
    }
}

void client_cancel_firearm_activity( ccb::sim::WorldRuntime &rt, bool unload_ras )
{
    world_session &session = *rt.multiplayer_session();
    const int64_t weapon = session.client_firearm.weapon;
    if( !is_client_mode( session ) || weapon == 0 || session.client_firearm.next_request <= 0 ||
        session.client_firearm.next_request == std::numeric_limits<int64_t>::max() ) {
        return;
    }
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_object();
    out.member( "type", "action" );
    out.member( "action", "firearm_cancel" );
    out.member( "weapon", weapon );
    out.member( "bionic", session.client_firearm.bionic );
    out.member( "request", session.client_firearm.next_request++ );
    out.member( "unload_ras", unload_ras );
    out.end_object();
    client_send( session, encoded.str() );
    rt.u().set_moves( 0 );
    client_mark_action_sent( session );
}

// WAVE2-CROSS-SHARD
void client_cancel_firearm_activity( bool unload_ras )
{
    if( g != nullptr ) {
        client_cancel_firearm_activity( g->runtime(), unload_ras );
    }
}

void client_request_firearm( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &target,
                             const std::string &action, const item_location &ammo, int burst_rounds )
{
    world_session &session = *rt.multiplayer_session();
    avatar &who = rt.u();
    const item_location weapon = client_firearm_weapon( rt );
    if( !is_client_mode( session ) || who.get_moves() <= 0 || is_client_waiting_for_ack( session ) ||
        !weapon || !client_uses_firearm_intents( rt, *weapon ) ) {
        return;
    }
    firearm_view_state &view = session.client_firearm;
    const item *installed = view.bionic ? bionic_firearm_source( who, view.bionic ) : nullptr;
    const int64_t source = installed ? installed->uid().get_value() : weapon->uid().get_value();
    if( view.weapon != source || view.phase == firearm_view_phase::inactive ||
        view.next_request <= 0 || view.next_request == std::numeric_limits<int64_t>::max() ) {
        return;
    }
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_object();
    out.member( "type", "action" );
    out.member( "action", "firearm" );
    out.member( "operation", action );
    out.member( "weapon", view.weapon );
    out.member( "bionic", view.bionic );
    view.pending_request = view.next_request++;
    out.member( "request", view.pending_request );
    out.member( "mode", ccb::domains::items::gun_get_mode_id( *(weapon) ) );
    if( burst_rounds != 0 ) {
        out.member( "burst_rounds", burst_rounds );
    }
    if( ammo ) {
        out.member( "ammo", capture_item_source( who, ammo ) );
    }
    out.member( "origin", who.pos_abs() );
    const map &here = rt.current_map();
    out.member( "target", here.get_abs( target ) );
    out.member( "inventory_revision", session.client_pickup.revision );
    out.member( "grant_seq", session.client_turn.client_last_grant_seq );
    out.end_object();
    view.phase = firearm_view_phase::pending;
    client_send( session, encoded.str() );
    who.set_moves( 0 );
    client_mark_action_sent( session );
}

// STEP3-LEGACY-WRAPPER
void client_request_firearm( const tripoint_bub_ms &target, const std::string &action,
                             const item_location &ammo, int burst_rounds )
{
    if( g != nullptr ) {
        client_request_firearm( g->runtime(), target, action, ammo, burst_rounds );
    }
}

void client_close_peek( ccb::sim::WorldRuntime &rt, int64_t request )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) || request <= 0 ) {
        return;
    }
    client_send( session, R"({"type":"action","action":"peek_close","request":)" +
                 std::to_string( request ) + "}" );
}

bool client_name_monster( ccb::sim::WorldRuntime &rt, const monster &subject,
                          const tripoint_abs_ms &origin, const std::string &name,
                          const std::optional<map_viewpoint> &observation )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) || origin != rt.u().pos_abs() || name.size() > 1024 ) {
        return false;
    }
    const uint32_t nid = session.replication.client.monsters.known_id( subject );
    if( nid == 0 ) {
        return false;
    }
    int64_t request = 0;
    if( observation ) {
        const auto peek = client_peek_authorization( rt );
        if( !peek || peek->origin != origin || peek->viewpoint != observation->position ) {
            return false;
        }
        request = peek->request;
    }
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "action" );
    out.member( "action", "monster_name" );
    out.member( "subject", nid );
    out.member( "origin", origin );
    out.member( "target", subject.pos_abs() );
    out.member( "peek_request", request );
    out.member( "name", name );
    out.end_object();
    client_send( session, text.str() );
    return true;
}

void client_request_throw( ccb::sim::WorldRuntime &rt, const throw_intent &intent )
{
    world_session &session = *rt.multiplayer_session();
    avatar &who = rt.u();
    const auto peek = client_peek_authorization( rt );
    if( !is_client_mode( session ) || who.get_moves() <= 0 ||
        is_client_waiting_for_ack( session ) ||
        ( intent.peek_request > 0 && ( !peek || peek->request != intent.peek_request ||
                                       peek->origin != intent.origin || !intent.blind_from ||
                                       peek->viewpoint != *intent.blind_from ) ) ) {
        return;
    }
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_object();
    out.member( "type", "action" );
    out.member( "action", "throw" );
    out.member( "method", intent.method == throw_method::sling ? "sling" : "hand" );
    out.member( "origin", intent.origin );
    out.member( "target", intent.target );
    out.member( "blind_from", intent.blind_from );
    out.member( "peek_request", intent.peek_request );
    out.member( "source", intent.item.kind );
    out.member( "source_position", intent.item.position );
    out.member( "path", intent.item.path );
    out.member( "wielded", intent.wielded );
    out.member( "allow_theft", intent.allow_theft );
    if( intent.disposition ) {
        out.member( "disposition" );
        out.start_object();
        out.member( "action", intent.disposition->action );
        out.member( "container", intent.disposition->container );
        out.member( "pocket", intent.disposition->pocket );
        out.end_object();
    }
    out.member( "inventory_revision", session.client_pickup.revision );
    out.member( "grant_seq", session.client_turn.client_last_grant_seq );
    out.end_object();
    client_send( session, encoded.str() );
    who.set_moves( 0 );
    client_mark_action_sent( session );
}

// WAVE2-CROSS-SHARD
void client_request_throw( const throw_intent &intent )
{
    if( g != nullptr ) {
        client_request_throw( g->runtime(), intent );
    }
}

void client_request_melee( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &target,
                           melee_action action, const matec_id &technique )
{
    world_session &session = *rt.multiplayer_session();
    avatar &who = rt.u();
    if( !is_client_mode( session ) || who.get_moves() <= 0 || is_client_waiting_for_ack( session ) ) {
        return;
    }
    bool collateral = false;
    if( action == melee_action::reach ) {
        auto path = line_to( who.pos_bub(), target );
        if( !path.empty() ) {
            path.pop_back();
        }
        for( const tripoint_bub_ms &point : path ) {
            const Creature *other = rt.creatures()->creature_at( point, true );
            const npc *other_npc = other != nullptr ? other->as_npc() : nullptr;
            if( other && ( other->has_effect( efftype_id( "pet" ) ) ||
                           ( other_npc != nullptr && other_npc->is_friendly( who ) ) ) ) {
                const std::string msg = _( "Your attack may cause accidental injury, continue?" );
                const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active( &rt,
                        ccb::protocol::ChoiceSpec::confirm( "mp::melee_collateral", msg ) );
                collateral = ans != nullptr && ans->confirmed && !ans->cancelled;
                if( !collateral ) {
                    return;
                }
                break;
            }
        }
    }
    std::ostringstream text;
    JsonOut out( text );
    out.start_object();
    out.member( "type", "action" );
    out.member( "action", "melee" );
    out.member( "mode", action == melee_action::reach ? "reach" :
                action == melee_action::technique ? "technique" : "strike" );
    out.member( "origin", who.pos_abs() );
    const map &here = rt.current_map();
    out.member( "target", here.get_abs( target ) );
    out.member( "technique", technique.str() );
    out.member( "allow_collateral", collateral );
    out.member( "grant_seq", session.client_turn.client_last_grant_seq );
    out.member( "inventory_revision", session.client_pickup.revision );
    if( Creature *victim = rt.creatures()->creature_at( target, true ) ) {
        if( monster *mon = victim->as_monster() ) {
            const uint32_t id = session.replication.client.monsters.known_id( *mon );
            if( id == 0 ) {
                return; // Wait for an identified host snapshot before targeting it.
            }
            out.member( "target_monster", id );
        } else if( const std::optional<int> char_id = victim->character_stable_id() ) {
            const player_id id = partner_identity( rt, character_id( *char_id ) );
            if( id.valid() ) {
                out.member( "target_player", id.str() );
            } else {
                out.member( "target_npc", *char_id );
            }
        }
    }
    out.end_object();
    client_send( session, text.str() );
    who.set_moves( 0 );
    client_mark_action_sent( session );
}

// WAVE2-CROSS-SHARD
void client_request_melee( const tripoint_bub_ms &target, melee_action action,
                           const matec_id &technique )
{
    if( g != nullptr ) {
        client_request_melee( g->runtime(), target, action, technique );
    }
}

void client_request_pickup( ccb::sim::WorldRuntime &rt, const Pickup::selection &selection )
{
    world_session &session = *rt.multiplayer_session();
    avatar &who = rt.u();
    if( !is_client_mode( session ) || who.get_moves() <= 0 || is_client_waiting_for_ack( session ) ) {
        return;
    }
    const map &here = rt.current_map();
    const auto request = make_pickup_request( selection, here, session.client_pickup );
    if( !request ) {
        if( !selection.targets.empty() ) {
            ccb::sim::messages::push( &rt, m_info, _( "The selected items could not be picked up." ) );
        }
        return;
    }
    mp_log( "[cdda-mp] mp_dispatch act=pickup path=SEND" );
    client_send( session, client_enrich_action( rt, *request ) );
    who.set_moves( 0 );
    client_mark_action_sent( session );
}

// WAVE2-CROSS-SHARD
void client_request_pickup( const Pickup::selection &selection )
{
    if( g != nullptr ) {
        client_request_pickup( g->runtime(), selection );
    }
}

void client_mark_action_sent( world_session &session )
{
    mp_log( "[cdda-mp] CLI-ACK-SET: ack guard SET, was=" + std::to_string(
                session.client_turn.client_waiting_for_ack ) +
            " last_seq=" + std::to_string( session.client_turn.client_last_grant_seq ) );
    session.client_turn.client_waiting_for_ack = true;
    session.client_turn.ack_set_time = std::chrono::steady_clock::now();
}

// WAVE2-CROSS-SHARD
void client_mark_action_sent()
{
    if( g != nullptr ) {
        client_mark_action_sent( g->multiplayer_session() );
    }
}

bool is_client_waiting_for_ack( const world_session &session )
{
    return session.client_turn.client_waiting_for_ack;
}

// WAVE2-CROSS-SHARD
bool is_client_waiting_for_ack()
{
    return g != nullptr && is_client_waiting_for_ack( g->multiplayer_session() );
}

void mp_client_post_action( ccb::sim::WorldRuntime &rt, int pre_moves )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) || is_client_waiting_for_ack( session ) ||
        session.client_inventory_activity.active ) {
        // Intent-based actions already sent their request. In particular the
        // fire UI also handles reach attacks, which send their own request.
        return;
    }
    avatar &u = rt.u();
    if( u.get_moves() >= pre_moves ) {
        return;
    }
    client_send( session, client_enrich_action( rt, R"({"type":"action","action":"wait"})" ) );
    u.set_moves( 0 );
    client_mark_action_sent( session );
}

// STEP3-LEGACY-WRAPPER
void mp_client_post_action( int pre_moves )
{
    if( g != nullptr ) {
        mp_client_post_action( g->runtime(), pre_moves );
    }
}

int ms_since_last_grant( const world_session &session )
{
    using namespace std::chrono;
    return static_cast<int>(
               duration_cast<milliseconds>( steady_clock::now() -
                                            session.client_turn.last_grant_time ).count() );
}

bool client_render_can_throttle( const ccb::sim::WorldRuntime &rt )
{
    return is_client_mode( *rt.multiplayer_session() ) &&
           static_cast<bool>( rt.u().mind().activity );
}

bool client_ctrl_veh( const world_session &session )
{
    return session.client_turn.client_ctrl_veh;
}

// STEP3-LEGACY-WRAPPER
bool client_ctrl_veh()
{
    return g != nullptr && client_ctrl_veh( g->multiplayer_session() );
}

void set_client_ctrl_veh( world_session &session, bool b )
{
    session.client_turn.client_ctrl_veh = b;
    if( !b ) {
        session.client_turn.client_ctrl_veh_abs = tripoint_abs_ms{ 0, 0, 0 };
    }
}

tripoint_abs_ms client_ctrl_veh_abs( const world_session &session )
{
    return session.client_turn.client_ctrl_veh_abs;
}

void client_dispatch_wait_for_activity( ccb::sim::WorldRuntime &rt,
                                        const activity_id &pre_id, bool force_idle )
{
    world_session &session = *rt.multiplayer_session();
    if( session.client_inventory_activity.active ) {
        // An owned activity sends step/cancel intents, including the frame
        // where its local view has just been canceled. Never append a wait.
        return;
    }

    if( !is_client_mode( session ) || session.client_turn.client_last_grant_seq == 0 ||
        session.client_turn.client_waiting_for_ack ) {
        mp_log( "[cdda-mp] dispatch_wait: ack pending, skip" );
        return;
    }
    const player_activity &pact = rt.u().mind().activity;
    const activity_id &id = pact ? pact.id() : pre_id;
    if( !id && !force_idle ) {
        mp_log( "[cdda-mp] dispatch_wait: no activity, skip" );
        return;
    }
    mp_log( "[cdda-mp] dispatch_wait: SEND wait for act=" + ( id ? id.str() : "idle" ) );
    client_send( session, client_enrich_action( rt, R"({"type":"action","action":"wait"})" ) );
    client_mark_action_sent( session );
}

// STEP3-LEGACY-WRAPPER
void client_dispatch_wait_for_activity( const activity_id &pre_id, bool force_idle )
{
    if( g != nullptr ) {
        client_dispatch_wait_for_activity( g->runtime(), pre_id, force_idle );
    }
}

// Signal-only lifecycle markers.  Bypass enrich (no stat blob needed) and do
// NOT set the ack guard — these are out-of-band notifications that don't
// participate in the grant/wait/ack cycle.  The host treats them as pure
// state-machine inputs that flip g_partner_activity.
void client_send_activity_start( world_session &session, const std::string &activity_id_str )
{
    if( ( activity_id_str == "ACT_RELOAD" || activity_id_str == "ACT_UNLOAD" ||
          activity_id_str == "ACT_INSERT_ITEM" || activity_id_str == "ACT_CONSUME" ||
          activity_id_str == "ACT_FIRSTAID" || activity_id_str == "ACT_CRAFT" ||
          activity_id_str == "ACT_CRAFT_WAIT" || activity_id_str == "ACT_BUILD" ||
          is_rest_activity( activity_id_str ) ) &&
        session.client_inventory_activity.active ) {
        return;
    }

    if( !is_client_mode( session ) || activity_id_str.empty() ) {
        return;
    }
    const std::string json = "{\"type\":\"action\",\"action\":\"activity_start\","
                             "\"activity_id\":\"" + activity_id_str + "\"}";
    if( session.world() != nullptr ) {
        const avatar &u = session.world()->u();
        const player_activity &cur = u.mind().activity;
        mp_log( "[cdda-mp] ACT-START SEND: id=" + activity_id_str
                + " g_client_turn_activity=" + session.client_turn.client_turn_activity
                + " av.activity=" + ( cur ? cur.id().str() : "none" )
                + " moves=" + std::to_string( u.get_moves() ) );
    }
    client_send( session, json );
}

// WAVE2-CROSS-SHARD
void client_send_activity_start( const std::string &activity_id_str )
{
    if( g != nullptr ) {
        client_send_activity_start( g->multiplayer_session(), activity_id_str );
    }
}

void client_send_activity_end( world_session &session, const std::string &activity_id_str )
{
    if( ( activity_id_str == "ACT_RELOAD" || activity_id_str == "ACT_UNLOAD" ||
          activity_id_str == "ACT_INSERT_ITEM" || activity_id_str == "ACT_CONSUME" ||
          activity_id_str == "ACT_FIRSTAID" || activity_id_str == "ACT_CRAFT" ||
          activity_id_str == "ACT_CRAFT_WAIT" || activity_id_str == "ACT_BUILD" ||
          is_rest_activity( activity_id_str ) ) &&
        session.client_inventory_activity.active ) {
        return;
    }

    if( !is_client_mode( session ) ) {
        return;
    }
    const std::string json = "{\"type\":\"action\",\"action\":\"activity_end\","
                             "\"activity_id\":\"" + activity_id_str + "\"}";
    if( session.world() != nullptr ) {
        const avatar &u = session.world()->u();
        const player_activity &cur = u.mind().activity;
        mp_log( "[cdda-mp] ACT-END SEND: id=" + activity_id_str
                + " g_client_turn_activity=" + session.client_turn.client_turn_activity
                + " av.activity=" + ( cur ? cur.id().str() : "none" )
                + " ack=" + std::to_string( session.client_turn.client_waiting_for_ack )
                + " moves=" + std::to_string( u.get_moves() ) );
    }
    client_send( session, json );
}

// WAVE2-CROSS-SHARD
void client_send_activity_end( const std::string &activity_id_str )
{
    if( g != nullptr ) {
        client_send_activity_end( g->multiplayer_session(), activity_id_str );
    }
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
