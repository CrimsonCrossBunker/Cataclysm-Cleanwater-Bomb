#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <cmath>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "protocol/handles.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_player_store.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

bool session_has_host_avatar( const ccb::sim::WorldRuntime &rt )
{
    const world_session &session = *rt.multiplayer_session();
    if( is_server_mode( session ) ) {
        return false;
    }
    const auto srv = get_active_server( session );
    return !srv || srv->host_has_avatar();
}

bool guest_spawn_tile_is_free( const map &here, const tripoint_abs_ms &pos )
{
    const tripoint_bub_ms local = here.get_bub( pos );
    const ccb::sim::WorldRuntime *const world = here.world();
    const auto *ops = world != nullptr ? world->session_domain_ops() : nullptr;
    return here.has_loaded_submap( local ) && !here.impassable( local ) &&
           ops != nullptr &&
           ops->map_has_floor_or_water(
               here, ccb::protocol::world_coord{ local.x(), local.y(), local.z() } ) &&
           world->creatures() != nullptr &&
           !world->creatures()->creature_at<Creature>( pos );
}

std::optional<tripoint_abs_ms> find_guest_spawn( const map &here,
        const tripoint_abs_ms &anchor, const std::optional<tripoint_abs_ms> &saved_pos )
{
    if( saved_pos && guest_spawn_tile_is_free( here, *saved_pos ) ) {
        return saved_pos;
    }
    for( int radius = 1; radius <= 20; ++radius ) {
        for( int dy = -radius; dy <= radius; ++dy ) {
            for( int dx = -radius; dx <= radius; ++dx ) {
                if( std::abs( dx ) != radius && std::abs( dy ) != radius ) {
                    continue;
                }
                const tripoint_abs_ms candidate = anchor + tripoint( dx, dy, 0 );
                if( guest_spawn_tile_is_free( here, candidate ) ) {
                    return candidate;
                }
            }
        }
    }
    return std::nullopt;
}

shared_ptr_fast<npc> build_remote_player_actor( ccb::sim::WorldRuntime &rt, const Character &u,
        const std::optional<std::string> &saved, const JsonObject *initial,
        bool &saved_in_current_dimension )
{
    shared_ptr_fast<npc> remote = make_shared_fast<npc>();
    remote->bind_world( &rt );
    if( saved ) {
        JsonValue saved_val = json_loader::from_string( *saved );
        saved_val.bind_world( &rt );
        const JsonObject record = saved_val.get_object();
        remote->deserialize( record );
        const std::string dimension = remote->get_value( "mp_saved_dimension" ).str();
        auto *sim = rt.sim_ops();
        saved_in_current_dimension = dimension.empty() ||
                                     ( sim != nullptr && dimension == sim->dimension_prefix_str() );
        const bool check_u = session_has_host_avatar( rt );
        if( remote->is_dead_state() || !remote->getID().is_valid() ||
            ( check_u && remote->getID() == u.getID() ) ||
            rt.overmaps()->find_npc( remote->getID() ) ||
            rt.creatures()->critter_by_id<npc>( remote->getID() ) ) {
            throw std::runtime_error( "Saved multiplayer actor ID is already in use" );
        }
        if( sim != nullptr ) {
            sim->observe_npc_id_raw( remote->getID().get_value() );
        }
        mp_log( "[ccb-mp] restored persistent actor=" + std::to_string( remote->getID().get_value() ) );
    } else {
        remote->normalize();
        remote->load_player_state( *initial );
        if( remote->is_dead_state() || remote->identity().name.empty() ) {
            throw std::runtime_error( "Initial player character is dead or unnamed" );
        }
    }
    return remote;
}

tripoint_abs_ms select_remote_spawn_position( ccb::sim::WorldRuntime &rt, const Character &u,
        map &primary, const player_credentials &player, const npc &remote,
        const bool saved_in_current_dimension, map *&spawn_map, bool &created_region )
{
    world_session &session = *rt.multiplayer_session();
    std::optional<tripoint_abs_ms> spawn_pos;
    if( saved_in_current_dimension && primary.inbounds_z( remote.posz() ) ) {
        const tripoint_abs_ms saved_pos = remote.pos_abs();
        if( is_hosting( session ) && !primary.has_loaded_submap( remote.pos_abs_sm() ) ) {
            created_region = !session.find_region( player.id );
            spawn_map = session.load_region( rt, primary, player.id,
                                             remote.pos_abs_sm() ).terrain.get();
            const swap_map context( *spawn_map );
            if( const auto *ops = rt.session_domain_ops() ) {
                ops->load_npcs( rt, spawn_map );
            }
        }
        spawn_pos = find_guest_spawn( *spawn_map, saved_pos, saved_pos );
    }
    if( !spawn_pos ) {
        if( created_region ) {
            session.retire_region( primary, player.id );
            if( const auto *ops = rt.session_domain_ops() ) {
                ops->unload_creatures_outside_resident_maps( rt );
            }
            created_region = false;
        }
        spawn_map = &primary;
        spawn_pos = find_guest_spawn( primary, u.pos_abs(), std::nullopt );
        if( !spawn_pos && !session_has_host_avatar( rt ) ) {
            spawn_pos = find_guest_spawn(
                            primary, primary.get_abs( tripoint_bub_ms( 60, 60, 0 ) ), std::nullopt );
        }
    }
    if( !spawn_pos ) {
        throw std::runtime_error( session_has_host_avatar( rt )
                                  ? "No free spawn tile near the host"
                                  : "No free spawn tile on the starting map" );
    }
    return *spawn_pos;
}

void activate_remote_actor( ccb::sim::WorldRuntime &rt, remote_player_session &recipient,
                            const shared_ptr_fast<npc> &remote, const player_credentials &player,
                            map *spawn_map, const tripoint_abs_ms &spawn_pos )
{
    auto *sim = rt.sim_ops();
    const auto *ops = rt.session_domain_ops();
    if( !remote->getID().is_valid() && ops != nullptr && sim != nullptr ) {
        ops->set_npc_id( *remote, sim->assign_npc_id_raw() );
    }
    remote->body_state().in_vehicle = false;
    remote->body_state().controlling_vehicle = false;
    remote->spawn_at_precise( spawn_pos );

    player_control control = rt.controls()->claim( player.id, *remote );
    remote->set_value( "mp_player_id", player.id.str() );
    remote->set_value( "mp_proxy", std::string( "1" ) );
    remote->set_value( "mp_saved_dimension",
                       sim != nullptr ? sim->dimension_prefix_str() : std::string() );
    recipient.credentials = player;

    overmapbuffer &omb = *rt.overmaps();
    omb.insert_npc( remote );
    if( ops != nullptr ) {
        ops->load_npcs( rt, spawn_map );
    }
    if( !rt.creatures()->shared_from( *remote ) ) {
        throw std::runtime_error( "Could not activate the multiplayer actor at its selected tile" );
    }
    recipient.actor.bind_player( *remote, player.id, *rt.npc_lifetimes(), std::move( control ) );
    mp_world_players( rt ).save( player, mp_serialize_player_json( *remote ) );
    mp_log( "[cdda-mp] spawn: remote_player_npc_id=" +
            std::to_string( recipient.actor.id().get_value() ) +
            " valid=" + std::to_string( recipient.actor.id().is_valid() ) +
            " tagged mp_proxy=1" );
}

void publish_and_sync_remote_player( ccb::sim::WorldRuntime &rt,
                                     remote_player_session &recipient,
                                     std::unique_ptr<remote_player_session> pending,
                                     const shared_ptr_fast<npc> &remote, map &primary,
                                     map *spawn_map, const peer_admission &admission,
                                     bool &published )
{
    world_session &session = *rt.multiplayer_session();
    const bool host_has_avatar = session_has_host_avatar( rt );
    npc *rn = mp_remote_actor( rt, recipient );
    if( rn ) {
        rn->set_attitude( host_has_avatar ? NPCATT_FOLLOW : NPCATT_NULL );
        rn->set_fac( faction_id( "your_followers" ) );
        rn->chatbin.first_topic = "TALK_FRIEND";
        rn->op_of_u.trust = 10;
        rn->op_of_u.value = 10;
        if( host_has_avatar ) {
            if( auto *sim = rt.sim_ops() ) {
                sim->add_npc_follower( rn->getID().get_value() );
            }
        }
    }
    recipient.admission = admission;
    recipient.connected = true;
    recipient.turn.grant_seq = ++session.grant_sequence;
    recipient.wait_started_at = std::chrono::steady_clock::now();
    session.remote_players.emplace( admission.peer_id(), std::move( pending ) );
    published = true;
    if( spawn_map != &primary ) {
        const map_simulation_regions regions = session.simulation_regions( primary );
        const swap_map context( *spawn_map );
        spawn_map->spawn_monsters( true, true, &regions );
    }
    recipient.turn.remote_moves = rn ? rn->get_speed() : 100;
    recipient.turn.client_acted_this_turn = false;
    mp_save_npc_ids( rt );

    ccb::sim::messages::push( &rt, m_good, _( "%s has connected and joined the game." ),
                              remote->identity().name );
    const std::string resumed = rn ? make_player_resume_result( *rn, recipient.pickup ) : "";
    auto srv = get_active_server( session );
    if( srv ) {
        const std::string terrain = build_map_sync( rt, recipient, true );
        if( !terrain.empty() ) {
            srv->post_send( recipient.admission, terrain + "\n" );
        }
        if( !resumed.empty() ) {
            srv->post_send( recipient.admission, resumed + "\n" );
        }
        srv->post_send( recipient.admission, serialize_remote_player_state( rt, recipient ) + "\n" );
    }
    mp_templates_sync_on_join( session, admission );
}

void validate_remote_spawn_slots( const world_session &session, const ccb::sim::WorldRuntime &rt,
                                  const peer_admission &admission, const player_credentials &player )
{
    if( session.remote_players.count( admission.peer_id() ) != 0 ) {
        throw std::runtime_error( "A live or unsaved multiplayer actor already owns this slot" );
    }
    if( rt.controls()->is_reserved( player.id ) ) {
        throw std::runtime_error( "Player already has a controller in this world" );
    }
    for( const auto &entry : session.remote_players ) {
        if( entry.second->credentials.id == player.id ) {
            throw std::runtime_error( "Player already has a pending admission" );
        }
    }
}

} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void spawn_remote_player( ccb::sim::WorldRuntime &rt, const std::string &name,
                          const peer_admission &admission,
                          const player_credentials &player, const JsonObject *initial )
{
    world_session &session = *rt.multiplayer_session();
    validate_remote_spawn_slots( session, rt, admission, player );
    const auto saved = mp_restore_player_record( rt, player );
    auto pending = std::make_unique<remote_player_session>();
    remote_player_session &recipient = *pending;
    recipient.admission = admission;
    recipient.credentials = player;
    if( !saved && !initial ) {
        recipient.connected = true;
        recipient.awaiting_character = true;
        recipient.turn.client_acted_this_turn = true;
        recipient.observation.partner_name_cached = name;
        recipient.wait_started_at = std::chrono::steady_clock::now();
        session.remote_players.emplace( admission.peer_id(), std::move( pending ) );
        if( const auto server = get_active_server( session ) ) {
            server->post_send( admission, "{\"type\":\"player_create_request\"}\n" );
        }
        return;
    }

    Character &u = rt.u();
    map &primary = ( session_has_host_avatar( rt ) && u.world() != nullptr )
                   ? u.bubble_map() : *rt.primary_map();
    bool saved_in_current_dimension = false;
    shared_ptr_fast<npc> remote =
        build_remote_player_actor( rt, u, saved, initial, saved_in_current_dimension );
    recipient.player_state_initialized = true;
    recipient.observation.partner_name_cached = remote->identity().name;

    map *spawn_map = &primary;
    bool created_region = false;
    bool published = false;
    const on_out_of_scope retire_failed_region( [&]() {
        if( created_region && !published ) {
            try {
                session.retire_region( primary, player.id );
                if( const auto *ops = rt.session_domain_ops() ) {
                    ops->unload_creatures_outside_resident_maps( rt );
                }
            } catch( const std::exception &error ) {
                mp_log_host( std::string( "[ccb-mp] could not retire failed guest region: " ) + error.what() );
            }
        }
    } );
    const tripoint_abs_ms spawn_pos = select_remote_spawn_position(
                                          rt, u, primary, player, *remote, saved_in_current_dimension,
                                          spawn_map, created_region );
    auto *sim = rt.sim_ops();
    overmapbuffer &omb = *rt.overmaps();
    const on_out_of_scope rollback( [&]() {
        if( !published ) {
            if( rt.creatures()->shared_from( *remote ) && sim != nullptr ) {
                sim->remove_npc( remote->getID().get_value() );
            }
            if( omb.find_npc( remote->getID() ).get() == remote.get() ) {
                omb.remove_npc( remote->getID() );
            }
        }
    } );
    activate_remote_actor( rt, recipient, remote, player, spawn_map, spawn_pos );
    publish_and_sync_remote_player( rt, recipient, std::move( pending ), remote, primary, spawn_map,
                                    admission, published );
}

void release_remote_player( ccb::sim::WorldRuntime &rt, remote_player_session &recipient )
{
    if( !recipient.connected ) {
        return;
    }
    world_session &session = *rt.multiplayer_session();
    npc *remote = mp_remote_actor( rt, recipient );
    if( remote ) {
        const swap_map context( remote_actor_map( rt, recipient, *remote ) );
        mp_release_guest_seat( *remote );
        if( auto *sim = rt.sim_ops() ) {
            sim->remove_npc_follower( remote->getID().get_value() );
            sim->remove_npc( recipient.actor.id().get_value() );
        }
    }
    overmapbuffer &omb = *rt.overmaps();
    const auto retained = omb.find_npc( recipient.actor.id() );
    if( recipient.actor.owns_instance( retained.get(), *rt.npc_lifetimes() ) ) {
        omb.remove_npc( recipient.actor.id() );
    }

    recipient.connected = false;
    recipient.admission = {};
    recipient.credentials = {};
    recipient.detach_pending = false;
    recipient.pending_choice.reset();
    recipient.actor.reset();
    recipient.turn.proxy_was_alive = false;
    for( auto it = session.remote_players.begin(); it != session.remote_players.end(); ++it ) {
        if( it->second.get() == &recipient ) {
            session.remote_players.erase( it );
            break;
        }
    }
    mp_save_npc_ids( rt );
    mp_cancel_help_if_partner_done( rt );
    ccb::sim::messages::push( &rt, m_bad, _( "The other player has disconnected." ) );
    std::cout << "[cdda-mp] Remote player removed from world." << std::endl;
}

void remove_remote_player( ccb::sim::WorldRuntime &rt, remote_player_session &recipient )
{
    if( !recipient.connected ) {
        return;
    }
    if( !mp_save_remote_player_session( rt, recipient ) ) {
        recipient.admission = {};
        recipient.detach_pending = true;
        return;
    }
    release_remote_player( rt, recipient );
}

} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
