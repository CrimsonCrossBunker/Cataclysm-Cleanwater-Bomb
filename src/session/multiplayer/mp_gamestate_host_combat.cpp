#include "session/multiplayer/mp_internal.h"
#include "sim/session/viewport_presentation_port.h"
#include "session/multiplayer/mp_gamestate.h"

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

#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/creature.h"
#include "domains/items/inventory.h"
#include "domains/items/item_disposition.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "session/multiplayer/mp_command_bridge.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_command_context.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_firearm.h"
#include "session/multiplayer/mp_melee.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "session/multiplayer/mp_throw.h"
#include "session/multiplayer/mp_pickup.h"
#include "session/multiplayer/mp_log.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/type_id.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace ccb::internal::mp_split
{
using namespace cata_mp;

namespace
{

void handle_remote_firearm_cancel( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                                   npc *&remote, const JsonObject &jo )
{
    // Cancellation can arrive while AP is exhausted; the owned preparation
    // identity makes retries harmless, without accepting client mutations.
    const firearm_state &aim = recipient.firearm;
    const int64_t source = aim.weapon ? aim.weapon :
                           aim.bionic_weapon_source;
    if( source > 0 && source == ( jo.has_member( "weapon" ) ? jo.get_int64( "weapon" ) : 0 ) &&
        aim.bionic == ( jo.has_member( "bionic" ) ? jo.get_int64( "bionic" ) : 0 ) &&
        ( jo.has_member( "request" ) ? jo.get_int64( "request" ) : 0 ) > aim.last_request ) {
        recipient.firearm.last_request = jo.get_int64( "request" );
        remote->set_moves( recipient.turn.remote_moves );
        ccb::sim::CommandDispatcher &commands = rt.commands();
        ccb::sim::WorldMutationLog action_log;
        ccb::sim::WorldCommandExecContext ctx;
        ctx.actor_override = remote;
        ctx.firearm_state = &recipient.firearm;
        const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
        ccb::protocol::FirearmActionCmd cancel_payload;
        cancel_payload.action = "cancel";
        cancel_payload.weapon = source;
        cancel_payload.bionic = static_cast<std::uint32_t>( aim.bionic );
        cancel_payload.request = recipient.firearm.last_request;
        cancel_payload.burst_rounds = jo.get_bool( "unload_ras", false ) ? 1 : 0;
        const ccb::protocol::WorldCommand cancel_cmd{
            0,
            ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
            ccb::protocol::command_authority::player,
            std::move( cancel_payload )
        };
        commands.dispatch( rt, action_log, cancel_cmd );
        publish_mutation_log( rt, action_log );
        remote = mp_remote_actor( rt, recipient );
        if( !remote ) {
            return;
        }
        recipient.turn.remote_moves = remote->get_moves();
        recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
        recipient.observation.partner_activity.clear();
    }
    const std::string result = make_combat_result( *remote, recipient.pickup );
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        server->post_send( recipient.admission, result + "\n" );
        std::string state = serialize_remote_player_state( rt, recipient );
        if( !recipient.turn.client_acted_this_turn && recipient.turn.granted_this_turn &&
            !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
}

void handle_remote_pickup( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                           npc *remote, const JsonObject &jo )
{
    // An intent must not first apply client tile/inventory mutations.
    // Resolve exact source identities against the authoritative map.
    try {
        remote->set_moves( recipient.turn.remote_moves );
        const int64_t previous = recipient.pickup.last_request;
        ccb::sim::WorldMutationLog action_log;
        ccb::sim::WorldCommandExecContext ctx;
        ctx.actor_override = remote;
        ctx.pickup_state = &recipient.pickup;
        const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
        ccb::protocol::PickupCmd pickup_payload;
        pickup_payload.raw_request_json = jo.str();
        const ccb::protocol::WorldCommand pickup_cmd{
            0,
            ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
            ccb::protocol::command_authority::player,
            std::move( pickup_payload )
        };
        rt.commands().dispatch( rt, action_log, pickup_cmd );
        publish_mutation_log( rt, action_log );
        if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
            srv->post_send( recipient.admission, ctx.raw_response );
        }
        if( previous != recipient.pickup.last_request ) {
            rt.multiplayer_session()->presentation.last_client_action_label = "pickup";
            srv_emit_ack( rt, recipient, "pickup" );
        }
    } catch( const JsonError & ) {
        if( const auto srv = get_active_server( *rt.multiplayer_session() ) ) {
            srv->post_reject( recipient.admission,
                              "Invalid pickup request; reconnect to resynchronize." );
        }
    }
}

void handle_remote_give_item( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                              npc *remote, const JsonObject &jo )
{
    try {
        Character *target = resolve_partner_target( rt, recipient, jo );
        remote_player_session *other = target ? rt.multiplayer_session()->find_remote(
                                           target->getID() ) : nullptr;
        if( other && other->pickup.revision >= std::numeric_limits<int64_t>::max() - 1 ) {
            target = nullptr;
        }
        const int64_t previous = recipient.pickup.last_request;
        remote->set_moves( recipient.turn.remote_moves );
        ccb::sim::WorldMutationLog action_log;
        ccb::sim::WorldCommandExecContext ctx;
        ctx.actor_override = remote;
        ctx.pickup_state = &recipient.pickup;
        ctx.partner_target = target;
        const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
        ccb::protocol::PartnerActionCmd give_payload;
        give_payload.operation = "give_item";
        give_payload.raw_request_json = jo.str();
        const ccb::protocol::WorldCommand give_cmd{
            0,
            ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
            ccb::protocol::command_authority::player,
            std::move( give_payload )
        };
        rt.commands().dispatch( rt, action_log, give_cmd );
        publish_mutation_log( rt, action_log );
        if( ctx.partner_transferred && other ) {
            publish_inventory_update( rt, *other );
        }
        if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
            server->post_send( recipient.admission, ctx.raw_response + "\n" );
        }
        if( previous != recipient.pickup.last_request ) {
            srv_emit_ack( rt, recipient, "give_item" );
        }
    } catch( const std::exception & ) {
        if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
            server->post_reject( recipient.admission, "Invalid inventory request; reconnect to synchronize." );
        }
    }
}

void handle_remote_equipment( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                              npc *&remote, const JsonObject &jo )
{
    remote->set_moves( recipient.turn.remote_moves );
    ccb::sim::WorldMutationLog action_log;
    try {
        if( recipient.firearm.weapon == 0 &&
            pickup_inventory_revision_matches( jo, recipient.pickup ) ) {
            const JsonObject eq_obj = jo.get_object( "equipment" );
            eq_obj.allow_omitted_members();
            ccb::protocol::EquipItemCmd eq_payload;
            eq_payload.raw_intent_json = eq_obj.str();
            const ccb::protocol::WorldCommand eq_cmd{
                0,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                std::move( eq_payload )
            };
            ccb::sim::WorldCommandExecContext ctx;
            ctx.actor_override = remote;
            const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
            rt.commands().dispatch( rt, action_log, eq_cmd );
        }
    } catch( const JsonError &error ) {
        mp_log( std::string( "[ccb-mp] rejected equipment intent: " ) + error.what() );
    }
    publish_mutation_log( rt, action_log );
    remote = mp_remote_actor( rt, recipient );
    if( !remote ) {
        return;
    }
    recipient.turn.remote_moves = remote->get_moves();
    recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
    const std::string result = make_combat_result( *remote, recipient.pickup );
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        server->post_send( recipient.admission, result + "\n" );
        std::string state = serialize_remote_player_state( rt, recipient );
        if( !recipient.turn.client_acted_this_turn && !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
    ccb::sim::session::invalidate_main_ui();
}

void handle_remote_throw( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                          npc *&remote, const JsonObject &jo )
{
    remote->set_moves( recipient.turn.remote_moves );
    const auto paid_peek = std::exchange( recipient.inventory_activity.peek, std::nullopt );
    ccb::sim::WorldMutationLog action_log;
    try {
        throw_intent intent;
        const std::string method = jo.get_string( "method", "hand" );
        if( method != "hand" && method != "sling" ) {
            jo.throw_error_at( "method", "Unknown throwing method" );
        }
        intent.method = method == "sling" ? throw_method::sling : throw_method::hand;
        jo.read( "origin", intent.origin, true );
        jo.read( "target", intent.target, true );
        jo.read( "blind_from", intent.blind_from, true );
        intent.item.kind = jo.get_string( "source" );
        jo.read( "source_position", intent.item.position, true );
        jo.read( "path", intent.item.path, true );
        intent.wielded = jo.get_int64( "wielded" );
        intent.peek_request = ( jo.has_member( "peek_request" ) ? jo.get_int64( "peek_request" ) : 0 );
        intent.allow_theft = jo.get_bool( "allow_theft", false );
        if( jo.has_object( "disposition" ) ) {
            const JsonObject choice = jo.get_object( "disposition" );
            intent.disposition = item_disposition{ choice.get_string( "action" ),
                                                   choice.get_int64( "container" ), choice.get_int64( "pocket" ) };
        }
        if( pickup_inventory_revision_matches( jo, recipient.pickup ) ) {
            const bool prepared = intent.method != throw_method::sling ||
                                  ( recipient.firearm.weapon == intent.wielded &&
                                    !recipient.firearm.activity_started );
            if( prepared ) {
                const ccb::protocol::WorldCommand throw_cmd{
                    0,
                    ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                    ccb::protocol::command_authority::player,
                    ccb::session::mp::to_throw_cmd( intent )
                };
                ccb::sim::WorldCommandExecContext ctx;
                ctx.actor_override = remote;
                ctx.peek = paid_peek ? &*paid_peek : nullptr;
                const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
                if( rt.commands().dispatch( rt, action_log, throw_cmd ).status ==
                    ccb::protocol::CommandStatus::applied &&
                    intent.method == throw_method::sling ) {
                    const int64_t cursor = recipient.firearm.last_request;
                    recipient.firearm = {};
                    recipient.firearm.last_request = cursor;
                }
            }
        }
    } catch( const JsonError &error ) {
        mp_log( std::string( "[ccb-mp] rejected throw intent: " ) + error.what() );
    }
    publish_mutation_log( rt, action_log );
    std::vector<tripoint_abs_ms> dirty_tiles;
    dirty_tiles.reserve( action_log.dirty_tiles().size() );
    for( const ccb::protocol::world_coord &coord : action_log.dirty_tiles() ) {
        dirty_tiles.emplace_back( coord.x, coord.y, coord.z );
    }
    remote = mp_remote_actor( rt, recipient );
    if( !remote ) {
        return;
    }
    recipient.turn.remote_moves = remote->get_moves();
    recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
    const std::string result = make_combat_result( *remote, recipient.pickup );
    if( const auto *ops = rt.session_domain_ops() ) {
        ops->cleanup_dead( rt );
    }
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        server->post_send( recipient.admission, result + "\n" );
        std::string state = serialize_remote_player_state( rt, recipient, dirty_tiles );
        if( !recipient.turn.client_acted_this_turn && !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
    ccb::sim::session::invalidate_main_ui();
}

void handle_remote_firearm( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                            npc *&remote, const JsonObject &jo )
{
    const int budget = recipient.turn.remote_moves;
    remote->set_moves( budget );
    firearm_intent intent;
    firearm_outcome outcome = firearm_outcome::rejected;
    ccb::sim::WorldMutationLog action_log;
    try {
        intent.action = jo.get_string( "operation" );
        intent.weapon = jo.get_int64( "weapon" );
        jo.read( "bionic", intent.bionic );
        intent.request = jo.get_int64( "request" );
        intent.mode = gun_mode_id( jo.get_string( "mode" ) );
        intent.burst_rounds = jo.get_int( "burst_rounds", 0 );
        jo.read( "ammo", intent.ammo, false );
        jo.read( "origin", intent.origin, true );
        jo.read( "target", intent.target, true );
        if( intent.request > 0 && pickup_inventory_revision_matches( jo, recipient.pickup ) ) {
            const ccb::protocol::WorldCommand fire_cmd{
                0,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                ccb::session::mp::to_firearm_cmd( intent )
            };
            ccb::sim::WorldCommandExecContext ctx;
            ctx.actor_override = remote;
            ctx.firearm_state = &recipient.firearm;
            const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
            rt.commands().dispatch( rt, action_log, fire_cmd );
            outcome = ctx.firearm_result;
        }
    } catch( const JsonError &error ) {
        mp_log( std::string( "[ccb-mp] rejected firearm intent: " ) + error.what() );
    }
    publish_mutation_log( rt, action_log );
    std::vector<tripoint_abs_ms> dirty_tiles;
    dirty_tiles.reserve( action_log.dirty_tiles().size() );
    for( const ccb::protocol::world_coord &coord : action_log.dirty_tiles() ) {
        dirty_tiles.emplace_back( coord.x, coord.y, coord.z );
    }
    remote = mp_remote_actor( rt, recipient );
    if( !remote ) {
        return;
    }
    recipient.turn.remote_moves = remote->get_moves();
    recipient.turn.client_acted_this_turn = recipient.turn.remote_moves <= 0;
    recipient.observation.partner_activity = outcome == firearm_outcome::aiming ? "ACT_AIM" : "";
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_object();
    out.member( "type", "firearm_result" );
    out.member( "weapon", intent.weapon );
    out.member( "bionic", intent.bionic );
    out.member( "request", intent.request );
    if( intent.bionic && recipient.firearm.bionic == intent.bionic && recipient.firearm.bionic_weapon &&
        ( intent.action == "prepare" || intent.ammo || outcome != firearm_outcome::aiming ) ) {
        out.member( "bionic_preview", *recipient.firearm.bionic_weapon );
    }
    out.member( "outcome", static_cast<int>( outcome ) );
    // Aiming a firearm changes recoil/AP only. Avoid serializing every
    // carried item on each ten-move aim adjustment.
    if( outcome != firearm_outcome::aiming || intent.action == "prepare" || intent.ammo ) {
        const std::string combat = make_combat_result( *remote, recipient.pickup );
        out.member( "combat" );
        *out.get_stream() << combat;
        out.set_need_separator();
    } else {
        ++recipient.pickup.revision;
    }
    out.member( "inventory_revision", recipient.pickup.revision );
    out.member( "recoil", remote->body_state().recoil );
    out.end_object();
    if( const auto *ops = rt.session_domain_ops() ) {
        ops->cleanup_dead( rt );
    }
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        server->post_send( recipient.admission, encoded.str() + "\n" );
        std::string state = serialize_remote_player_state( rt, recipient, dirty_tiles );
        if( !recipient.turn.client_acted_this_turn && !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
    ccb::sim::session::invalidate_main_ui();
}

void handle_remote_melee( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                          npc *remote, const JsonObject &jo )
{
    const int budget = recipient.turn.remote_moves;
    remote->set_moves( budget );
    ccb::sim::WorldMutationLog action_log;
    try {
        melee_intent intent;
        jo.read( "origin", intent.origin, true );
        jo.read( "target", intent.target, true );
        const std::string mode = jo.get_string( "mode" );
        if( mode != "strike" && mode != "reach" && mode != "technique" ) {
            jo.throw_error_at( "mode", "Unknown melee action" );
        }
        intent.action = mode == "reach" ? melee_action::reach :
                        mode == "technique" ? melee_action::technique : melee_action::strike;
        intent.technique = matec_id( jo.get_string( "technique", "" ) );
        intent.allow_collateral = jo.get_bool( "allow_collateral", false );
        map &here = ( remote != nullptr && remote->world() != nullptr &&
                      remote->world()->active_map_context() != nullptr ) ? remote->world()->current_map() :
                    rt.current_map();
        creature_tracker &tracker = *( ( remote != nullptr && remote->world() != nullptr ) ?
                                       remote->world()->creatures() : rt.creatures() );
        Creature *target = here.inbounds( intent.target ) ?
                           tracker.creature_at( here.get_bub( intent.target ), true ) : nullptr;
        const std::string player = jo.get_string( "target_player", "" );
        const int64_t monster_id = jo.has_int( "target_monster" ) ?
                                   jo.get_int64( "target_monster" ) : 0;
        const int npc_id = jo.get_int( "target_npc", -1 );
        bool identity_matches = false;
        if( jo.has_member( "target_monster" ) ) {
            identity_matches = monster_id > 0 && monster_id <= std::numeric_limits<uint32_t>::max() &&
                               target && target == rt.multiplayer_session()->replication.entity_ids.find_monster(
                                   static_cast<uint32_t>( monster_id ), tracker );
        } else if( !player.empty() ) {
            const std::optional<int> target_id = target != nullptr ? target->character_stable_id() : std::nullopt;
            identity_matches = target_id.has_value() &&
                               partner_identity( rt, character_id( *target_id ) ).str() == player;
        } else if( npc_id >= 0 ) {
            identity_matches = target != nullptr &&
                               target->can_converse_with_player() &&
                               target->has_multi_part_anatomy() &&
                               target->character_stable_id() == npc_id;
        } else {
            identity_matches = intent.action == melee_action::reach;
        }
        if( identity_matches && pickup_inventory_revision_matches( jo, recipient.pickup ) ) {
            const ccb::protocol::WorldCommand melee_cmd{
                0,
                ccb::protocol::ActorRef::from_character( remote->getID().get_value() ),
                ccb::protocol::command_authority::player,
                ccb::session::mp::to_melee_cmd( intent )
            };
            ccb::sim::WorldCommandExecContext ctx;
            ctx.actor_override = remote;
            const ccb::sim::ScopedWorldCommandExecContext bind_ctx( rt, &ctx );
            rt.commands().dispatch( rt, action_log, melee_cmd );
        }
    } catch( const JsonError &error ) {
        mp_log( std::string( "[ccb-mp] rejected melee intent: " ) + error.what() );
    }
    publish_mutation_log( rt, action_log );
    std::vector<tripoint_abs_ms> dirty_tiles;
    dirty_tiles.reserve( action_log.dirty_tiles().size() );
    for( const ccb::protocol::world_coord &coord : action_log.dirty_tiles() ) {
        dirty_tiles.emplace_back( coord.x, coord.y, coord.z );
    }
    recipient.observation.partner_activity.clear();
    const bool spent = remote->get_moves() < budget;
    recipient.turn.remote_moves = spent ? remote->get_moves() : budget;
    const bool turn_ended = recipient.turn.remote_moves <= 0;
    recipient.turn.client_acted_this_turn = turn_ended;
    const std::string result = make_combat_result( *remote, recipient.pickup );
    // Cleanup may delete an attacker killed by retaliation; do not use it afterward.
    if( const auto *ops = rt.session_domain_ops() ) {
        ops->cleanup_dead( rt );
    }
    if( const auto server = get_active_server( *rt.multiplayer_session() ) ) {
        server->post_send( recipient.admission, result + "\n" );
        std::string state = serialize_remote_player_state( rt, recipient, dirty_tiles );
        if( !turn_ended && !state.empty() && state.back() == '}' ) {
            state.insert( state.size() - 1, ",\"free\":true" );
        }
        server->post_send( recipient.admission, state + "\n" );
    }
    ccb::sim::session::invalidate_main_ui();
}

} // namespace

bool handle_remote_combat_action( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                                  npc *&remote, const std::string &action, const JsonObject &jo )
{
    jo.bind_world( &rt );
    if( action == "firearm_cancel" ) {
        handle_remote_firearm_cancel( rt, recipient, remote, jo );
        return true;
    }
    if( action == "pickup" ) {
        handle_remote_pickup( rt, recipient, remote, jo );
        return true;
    }
    if( action == "give_item" ) {
        handle_remote_give_item( rt, recipient, remote, jo );
        return true;
    }
    if( action == "equipment" ) {
        handle_remote_equipment( rt, recipient, remote, jo );
        return true;
    }
    if( action == "throw" ) {
        handle_remote_throw( rt, recipient, remote, jo );
        return true;
    }
    if( action == "firearm" ) {
        handle_remote_firearm( rt, recipient, remote, jo );
        return true;
    }
    if( action == "melee" ) {
        handle_remote_melee( rt, recipient, remote, jo );
        return true;
    }
    return false;
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
