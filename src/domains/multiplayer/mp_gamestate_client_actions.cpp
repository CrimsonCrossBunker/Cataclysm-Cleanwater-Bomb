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
item_location client_firearm_weapon()
{
    avatar &who = g->runtime().u();
    item_location weapon;
    if( who.mind().activity && who.mind().activity.actor && who.mind().activity.actor->resolve_aim_weapon( who, weapon ) ) {
        return weapon;
    }
    return who.get_wielded_item();
}
} // namespace

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void set_client_turn_activity( const std::string &activity_id_str )
{
    mp_session().client_turn.client_turn_activity = activity_id_str;
}

const std::string &get_client_turn_activity()
{
    return mp_session().client_turn.client_turn_activity;
}

character_id get_host_npc_character_id()
{
    return mp_session().client_host_actor.id();
}

std::vector<player_light> player_lights()
{
    std::vector<player_light> result;
    if( is_client_mode() ) {
        const npc *host = mp_host_view_actor();
        if( host && mp_session().host_observation.mp_host_luminance > 0 ) {
            result.push_back( { host->pos_bub(), mp_session().host_observation.mp_host_luminance } );
        }
        for( const auto &entry : mp_session().client_player_views ) {
            const npc *actor = mp_loaded_actor( entry.second->actor );
            const float luminance = entry.second->observation.mp_remote_player_luminance;
            if( actor && luminance > 0 ) {
                result.push_back( { actor->pos_bub(), luminance } );
            }
        }
    }
    return result;
}

bool client_uses_firearm_intents( const item &weapon )
{
    const item_location current = client_firearm_weapon();
    return is_client_mode() && current && &*current == &weapon && supports_firearm_intents( weapon );
}

void client_start_firearm_activity( unsigned int bionic_uid )
{
    const item_location weapon = client_firearm_weapon();
    if( weapon ) {
        const int64_t next_request = mp_session().client_firearm.next_request;
        mp_session().client_firearm = {};
        firearm_view_state &view = mp_session().client_firearm;
        const item *installed = bionic_uid ? bionic_firearm_source( g->runtime().u(),
            bionic_uid ) : nullptr;
        view.weapon = installed ? installed->uid().get_value() : weapon->uid().get_value();
        view.phase = firearm_view_phase::preparing;
        view.bionic = bionic_uid;
        view.next_request = next_request;
    }
}

void client_finish_firearm_activity()
{
    const int64_t next_request = mp_session().client_firearm.next_request;
    mp_session().client_firearm = {};
    mp_session().client_firearm.next_request = next_request;
}

void client_apply_firearm_preview( aim_activity_actor &aim )
{
    firearm_view_state &view = mp_session().client_firearm;
    if( is_client_mode() && view.bionic_preview && view.bionic == aim.bionic_source() ) {
        aim.update_bionic_weapon( view.bionic, *view.bionic_preview );
        view.bionic_preview.reset();
    }
}

firearm_view_phase client_firearm_phase()
{
    return mp_session().client_firearm.phase;
}

void client_finish_ready_firearm_activity()
{
    avatar &u = g->runtime().u();
    if( !is_client_mode() ) {
        return;
    }
    const firearm_view_phase firearm_phase = client_firearm_phase();
    firearm_view_state &view = mp_session().client_firearm;
    if( view.bionic_preview && u.mind().activity && u.mind().activity.actor &&
        u.mind().activity.actor->apply_bionic_weapon_preview( view.bionic, *view.bionic_preview ) ) {
        view.bionic_preview.reset();
    }
    const item_location weapon = client_firearm_weapon();
    if( weapon && is_sling_launcher( *weapon ) &&
        mp_session().client_firearm.weapon == weapon->uid().get_value() ) {
        if( firearm_phase == firearm_view_phase::finished ||
            firearm_phase == firearm_view_phase::rejected ) {
            client_finish_firearm_activity();
        } else if( !is_client_waiting_for_ack() && u.get_moves() > 0 ) {
            if( firearm_phase == firearm_view_phase::preparing ) {
                client_request_firearm( u.pos_bub(), "prepare" );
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
        set_client_turn_activity( u.mind().activity ? u.mind().activity.id().str() : "" );
    }
}

void client_request_firearm( const tripoint_bub_ms &target, const std::string &action )
{
    client_request_firearm( target, action, item_location() );
}

void client_cancel_firearm_activity( bool unload_ras )
{
    const int64_t weapon = mp_session().client_firearm.weapon;
    if( !is_client_mode() || weapon == 0 || mp_session().client_firearm.next_request <= 0 ||
        mp_session().client_firearm.next_request == std::numeric_limits<int64_t>::max() ) {
        return;
    }
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_object();
    out.member( "type", "action" );
    out.member( "action", "firearm_cancel" );
    out.member( "weapon", weapon );
    out.member( "bionic", mp_session().client_firearm.bionic );
    out.member( "request", mp_session().client_firearm.next_request++ );
    out.member( "unload_ras", unload_ras );
    out.end_object();
    client_send( encoded.str() );
    g->runtime().u().set_moves( 0 );
    client_mark_action_sent();
}

void client_request_firearm( const tripoint_bub_ms &target, const std::string &action,
                             const item_location &ammo, int burst_rounds )
{
    avatar &who = g->runtime().u();
    const item_location weapon = client_firearm_weapon();
    if( !is_client_mode() || who.get_moves() <= 0 || is_client_waiting_for_ack() ||
        !weapon || !client_uses_firearm_intents( *weapon ) ) {
        return;
    }
    firearm_view_state &view = mp_session().client_firearm;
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
    const map &here = ( who.world() != nullptr &&
                        who.world()->active_map_context() != nullptr ) ? who.world()->current_map() :
                      g->runtime().current_map();
    out.member( "target", here.get_abs( target ) );
    out.member( "inventory_revision", mp_session().client_pickup.revision );
    out.member( "grant_seq", mp_session().client_turn.client_last_grant_seq );
    out.end_object();
    view.phase = firearm_view_phase::pending;
    client_send( encoded.str() );
    who.set_moves( 0 );
    client_mark_action_sent();
}

void client_close_peek( int64_t request )
{
    if( !is_client_mode() || request <= 0 ) {
        return;
    }
    client_send( R"({"type":"action","action":"peek_close","request":)" +
                 std::to_string( request ) + "}" );
}

bool client_name_monster( const monster &subject, const tripoint_abs_ms &origin,
                          const std::string &name, const std::optional<map_viewpoint> &observation )
{
    if( !is_client_mode() || origin != g->runtime().u().pos_abs() || name.size() > 1024 ) {
        return false;
    }
    const uint32_t nid = mp_session().replication.client.monsters.known_id( subject );
    if( nid == 0 ) {
        return false;
    }
    int64_t request = 0;
    if( observation ) {
        const auto peek = client_peek_authorization();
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
    client_send( text.str() );
    return true;
}

void client_request_throw( const throw_intent &intent )
{
    avatar &who = g->runtime().u();
    const auto peek = client_peek_authorization();
    if( !is_client_mode() || who.get_moves() <= 0 ||
        is_client_waiting_for_ack() ||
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
    out.member( "inventory_revision", mp_session().client_pickup.revision );
    out.member( "grant_seq", mp_session().client_turn.client_last_grant_seq );
    out.end_object();
    client_send( encoded.str() );
    who.set_moves( 0 );
    client_mark_action_sent();
}

void client_request_melee( const tripoint_bub_ms &target, melee_action action,
                           const matec_id &technique )
{
    avatar &who = g->runtime().u();
    if( !is_client_mode() || who.get_moves() <= 0 || is_client_waiting_for_ack() ) {
        return;
    }
    bool collateral = false;
    if( action == melee_action::reach ) {
        auto path = line_to( who.pos_bub(), target );
        if( !path.empty() ) {
            path.pop_back();
        }
        for( const tripoint_bub_ms &point : path ) {
            const Creature *other = g->runtime().creatures()->creature_at( point, true );
            const npc *other_npc = other != nullptr ? other->as_npc() : nullptr;
            if( other && ( other->has_effect( efftype_id( "pet" ) ) ||
                           ( other_npc != nullptr && other_npc->is_friendly( who ) ) ) ) {
                const std::string msg = _( "Your attack may cause accidental injury, continue?" );
                const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                        who.world() != nullptr ? who.world() : ( g != nullptr ? &g->runtime() : nullptr ),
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
    const map &here = ( who.world() != nullptr &&
                        who.world()->active_map_context() != nullptr ) ? who.world()->current_map() :
                      g->runtime().current_map();
    out.member( "target", here.get_abs( target ) );
    out.member( "technique", technique.str() );
    out.member( "allow_collateral", collateral );
    out.member( "grant_seq", mp_session().client_turn.client_last_grant_seq );
    out.member( "inventory_revision", mp_session().client_pickup.revision );
    if( Creature *victim = g->runtime().creatures()->creature_at( target, true ) ) {
        if( monster *mon = victim->as_monster() ) {
            const uint32_t id = mp_session().replication.client.monsters.known_id( *mon );
            if( id == 0 ) {
                return; // Wait for an identified host snapshot before targeting it.
            }
            out.member( "target_monster", id );
        } else if( const std::optional<int> char_id = victim->character_stable_id() ) {
            const player_id id = partner_identity( character_id( *char_id ) );
            if( id.valid() ) {
                out.member( "target_player", id.str() );
            } else {
                out.member( "target_npc", *char_id );
            }
        }
    }
    out.end_object();
    client_send( text.str() );
    who.set_moves( 0 );
    client_mark_action_sent();
}

void client_request_pickup( const Pickup::selection &selection )
{
    avatar &who = g->runtime().u();
    if( !is_client_mode() || who.get_moves() <= 0 || is_client_waiting_for_ack() ) {
        return;
    }
    const map &here = ( who.world() != nullptr &&
                        who.world()->active_map_context() != nullptr ) ? who.world()->current_map() :
                      g->runtime().current_map();
    const auto request = make_pickup_request( selection, here, mp_session().client_pickup );
    if( !request ) {
        if( !selection.targets.empty() ) {
            ccb::sim::messages::push( who.world(),  m_info, _( "The selected items could not be picked up." ) );
        }
        return;
    }
    mp_log( "[cdda-mp] mp_dispatch act=pickup path=SEND" );
    client_send( client_enrich_action( *request ) );
    who.set_moves( 0 );
    client_mark_action_sent();
}

void client_mark_action_sent()
{
    mp_log( "[cdda-mp] CLI-ACK-SET: ack guard SET, was=" + std::to_string(
                mp_session().client_turn.client_waiting_for_ack ) +
            " last_seq=" + std::to_string( mp_session().client_turn.client_last_grant_seq ) );
    mp_session().client_turn.client_waiting_for_ack = true;
    mp_session().client_turn.ack_set_time = std::chrono::steady_clock::now();
}

bool is_client_waiting_for_ack()
{
    return mp_session().client_turn.client_waiting_for_ack;
}

void mp_client_post_action( int pre_moves )
{
    if( !is_client_mode() || is_client_waiting_for_ack() ||
        mp_session().client_inventory_activity.active ) {
        // Intent-based actions already sent their request. In particular the
        // fire UI also handles reach attacks, which send their own request.
        return;
    }
    avatar &u = g->runtime().u();
    if( u.get_moves() >= pre_moves ) {
        return;
    }
    client_send( client_enrich_action( R"({"type":"action","action":"wait"})" ) );
    u.set_moves( 0 );
    client_mark_action_sent();
}

int ms_since_last_grant()
{
    using namespace std::chrono;
    return static_cast<int>(
               duration_cast<milliseconds>( steady_clock::now() -
                                            mp_session().client_turn.last_grant_time ).count() );
}

bool client_render_can_throttle()
{
    return is_client_mode() && static_cast<bool>( g->runtime().u().mind().activity );
}

bool client_ctrl_veh()
{
    return mp_session().client_turn.client_ctrl_veh;
}

void set_client_ctrl_veh( bool b )
{
    mp_session().client_turn.client_ctrl_veh = b;
    if( !b ) {
        mp_session().client_turn.client_ctrl_veh_abs = tripoint_abs_ms{ 0, 0, 0 };
    }
}

tripoint_abs_ms client_ctrl_veh_abs()
{
    return mp_session().client_turn.client_ctrl_veh_abs;
}

void client_dispatch_wait_for_activity( const activity_id &pre_id, bool force_idle )
{
    if( mp_session().client_inventory_activity.active ) {
        // An owned activity sends step/cancel intents, including the frame
        // where its local view has just been canceled. Never append a wait.
        return;
    }

    if( !is_client_mode() || mp_session().client_turn.client_last_grant_seq == 0 ||
        mp_session().client_turn.client_waiting_for_ack ) {
        mp_log( "[cdda-mp] dispatch_wait: ack pending, skip" );
        return;
    }
    const player_activity &pact = g->runtime().u().mind().activity;
    const activity_id &id = pact ? pact.id() : pre_id;
    if( !id && !force_idle ) {
        mp_log( "[cdda-mp] dispatch_wait: no activity, skip" );
        return;
    }
    mp_log( "[cdda-mp] dispatch_wait: SEND wait for act=" + ( id ? id.str() : "idle" ) );
    client_send( client_enrich_action( R"({"type":"action","action":"wait"})" ) );
    client_mark_action_sent();
}

// Signal-only lifecycle markers.  Bypass enrich (no stat blob needed) and do
// NOT set the ack guard — these are out-of-band notifications that don't
// participate in the grant/wait/ack cycle.  The host treats them as pure
// state-machine inputs that flip g_partner_activity.
void client_send_activity_start( const std::string &activity_id_str )
{
    if( ( activity_id_str == "ACT_RELOAD" || activity_id_str == "ACT_UNLOAD" ||
          activity_id_str == "ACT_INSERT_ITEM" || activity_id_str == "ACT_CONSUME" ||
          activity_id_str == "ACT_FIRSTAID" || activity_id_str == "ACT_CRAFT" ||
          activity_id_str == "ACT_CRAFT_WAIT" || activity_id_str == "ACT_BUILD" ||
          is_rest_activity( activity_id_str ) ) &&
        mp_session().client_inventory_activity.active ) {
        return;
    }

    if( !is_client_mode() || activity_id_str.empty() ) {
        return;
    }
    const std::string json = "{\"type\":\"action\",\"action\":\"activity_start\","
                             "\"activity_id\":\"" + activity_id_str + "\"}";
    const avatar &u = g->runtime().u();
    const player_activity &cur = u.mind().activity;
    mp_log( "[cdda-mp] ACT-START SEND: id=" + activity_id_str
            + " g_client_turn_activity=" + mp_session().client_turn.client_turn_activity
            + " av.activity=" + ( cur ? cur.id().str() : "none" )
            + " moves=" + std::to_string( u.get_moves() ) );
    client_send( json );
}

void client_send_activity_end( const std::string &activity_id_str )
{
    if( ( activity_id_str == "ACT_RELOAD" || activity_id_str == "ACT_UNLOAD" ||
          activity_id_str == "ACT_INSERT_ITEM" || activity_id_str == "ACT_CONSUME" ||
          activity_id_str == "ACT_FIRSTAID" || activity_id_str == "ACT_CRAFT" ||
          activity_id_str == "ACT_CRAFT_WAIT" || activity_id_str == "ACT_BUILD" ||
          is_rest_activity( activity_id_str ) ) &&
        mp_session().client_inventory_activity.active ) {
        return;
    }

    if( !is_client_mode() ) {
        return;
    }
    const std::string json = "{\"type\":\"action\",\"action\":\"activity_end\","
                             "\"activity_id\":\"" + activity_id_str + "\"}";
    const avatar &u = g->runtime().u();
    const player_activity &cur = u.mind().activity;
    mp_log( "[cdda-mp] ACT-END SEND: id=" + activity_id_str
            + " g_client_turn_activity=" + mp_session().client_turn.client_turn_activity
            + " av.activity=" + ( cur ? cur.id().str() : "none" )
            + " ack=" + std::to_string( mp_session().client_turn.client_waiting_for_ack )
            + " moves=" + std::to_string( u.get_moves() ) );
    client_send( json );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
