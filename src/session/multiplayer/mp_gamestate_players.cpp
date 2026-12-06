#include "session/multiplayer/mp_internal.h"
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
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/cata_path.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/creature.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/character/effect.h"
#include "domains/systems/filesystem.h"
#include "domains/items/inventory.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc_opinion.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/game/worldfactory.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_combat_result.h"
#include "session/multiplayer/mp_player_store.h"
#include "session/multiplayer/mp_log.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/type_id.h"

#include "domains/map/current_map.h"
#include "protocol/handles.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_sim_ops.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static cata_path world_base_save_path( const ccb::sim::WorldRuntime &rt )
{
    WORLD *cur = rt.current_world();
    return cur != nullptr ? cur->folder_path() : PATH_INFO::savedir_path();
}

static cata_path mp_npc_cleanup_path( const ccb::sim::WorldRuntime &rt )
{
    return world_base_save_path( rt ) / "mp_npc_cleanup.json";
}

static void release_guest_seat( npc &guest )
{
    if( !guest.body_state().in_vehicle || guest.world() == nullptr ||
        guest.world()->active_map_context() == nullptr ) {
        return;
    }
    map &here = guest.world()->current_map();
    const auto seat = here.veh_at( guest.pos_bub( here ) ).part_with_feature( VPFLAG_BOARDABLE,
        false );
    if( seat && seat->part().passenger_id == guest.getID() ) {
        if( const auto *ops = guest.world()->session_domain_ops() ) {
            ops->unboard_vehicle_seat( here, *seat, &guest );
        }
    }
}

static player_store &world_players( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    if( !session.players ) {
        auto players = std::make_unique<player_store>( world_base_save_path( rt ) );
        auto *sim = rt.sim_ops();
        for( character_id id : players->actor_ids() ) {
            if( sim != nullptr ) {
                sim->observe_npc_id_raw( id.get_value() );
            }
        }
        session.players = std::move( players );
    }
    return *session.players;
}

static std::string serialize_player( const npc &remote )
{
    std::ostringstream output;
    JsonOut json( output );
    remote.serialize( json );
    return output.str();
}

static bool save_remote_player( ccb::sim::WorldRuntime &rt,
                                remote_player_session &recipient )
{
    if( !recipient.connected || recipient.awaiting_character ) {
        return true;
    }
    const npc *remote = recipient.actor.retained( *rt.npc_lifetimes() );
    if( !remote ) {
        return false;
    }
    try {
        world_players( rt ).save( recipient.credentials, serialize_player( *remote ) );
        return true;
    } catch( const std::exception & ) {
        // A malformed record may contain private credentials in its parser
        // excerpt. Keep the on-screen failure actionable without exposing it.
        ccb::sim::messages::push( &rt, m_bad,
                 _( "Could not save the multiplayer character.  Keep the world open and check the save directory." ) );
        return false;
    }
}

static std::optional<std::string> restore_player( ccb::sim::WorldRuntime &rt,
        const player_credentials &player )
{
    player_store &store = world_players( rt );
    auto saved = store.load( player );
    const auto legacy = saved ? std::vector<cata_path>() : store.legacy_records();
    if( !legacy.empty() ) {
        const std::string prompt_text =
            _( "This profile has no character in this world.  Only choose an old save if it belongs to this player.  Original files will be kept." );
        std::vector<ccb::protocol::ChoiceOption> options;
        options.reserve( legacy.size() + 1 );
        options.push_back( { "new_character", _( "Create a new character" ), true } );
        for( size_t i = 0; i < legacy.size(); ++i ) {
            options.push_back( {
                "legacy_" + std::to_string( i ),
                legacy[i].get_relative_path().filename().u8string(),
                true
            } );
        }
        const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                &rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "mp::restore_player", prompt_text, std::move( options ) ) );
        const int chosen_ret = ( ans != nullptr && !ans->cancelled && ans->selected_index )
                               ? *ans->selected_index : -1;
        if( chosen_ret < 0 ) {
            throw std::runtime_error( "Host cancelled legacy association" );
        }
        if( chosen_ret > 0 && static_cast<size_t>( chosen_ret ) <= legacy.size() ) {
            const auto &source = legacy[chosen_ret - 1];
            JsonValue legacy_val = json_loader::from_path( source );
            legacy_val.bind_world( &rt );
            const JsonObject legacy_json = legacy_val.get_object();
            legacy_json.allow_omitted_members();
            const character_id id( legacy_json.get_int( "id" ) );
            if( id == rt.u().getID() || rt.creatures()->critter_by_id<npc>( id ) ||
                rt.overmaps()->find_npc( id ) ) {
                throw std::runtime_error( "Legacy actor ID is still occupied; association refused" );
            }
            store.import_legacy( player, source );
            saved = store.load( player );
        }
    }
    return saved;
}

static bool guest_spawn_tile_is_free( const map &here, const tripoint_abs_ms &pos )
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

static std::optional<tripoint_abs_ms> find_guest_spawn( const map &here,
        const tripoint_abs_ms &host_pos, const std::optional<tripoint_abs_ms> &saved_pos )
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
                const tripoint_abs_ms candidate = host_pos + tripoint( dx, dy, 0 );
                if( guest_spawn_tile_is_free( here, candidate ) ) {
                    return candidate;
                }
            }
        }
    }
    return std::nullopt;
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void mp_save_npc_ids( const ccb::sim::WorldRuntime &rt )
{
    const world_session &session = *rt.multiplayer_session();
    if( is_client_mode( session ) ) {
        return;
    }
    std::vector<int> ids;
    std::vector<std::string> names;
    for( const auto &entry : session.remote_players ) {
        cata_mp::remote_player_session &recipient = *entry.second;
        if( recipient.actor.id().is_valid() ) {
            ids.push_back( recipient.actor.id().get_value() );
            npc *rn = mp_remote_actor( rt, recipient );
            if( rn && !rn->identity().name.empty() ) {
                names.push_back( rn->identity().name );
            }
        }
    }
    if( ids.empty() && names.empty() ) {
        remove_file( mp_npc_cleanup_path( rt ) );
        return;
    }
    write_to_file( mp_npc_cleanup_path( rt ), [&]( std::ostream & fout ) {
        JsonOut jo( fout );
        jo.start_object();
        jo.member( "ids" );
        jo.start_array();
        for( int id : ids ) {
            jo.write( id );
        }
        jo.end_array();
        jo.member( "names" );
        jo.start_array();
        for( const std::string &nm : names ) {
            jo.write( nm );
        }
        jo.end_array();
        jo.end_object();
    }, "mp npc cleanup list" );
}

void mp_cleanup_stale_npcs( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    if( session.stale_proxy_cleanup_done ) {
        return;
    }
    session.stale_proxy_cleanup_done = true;
    // Only explicit ownership tags authorize removal, never names or IDs
    // copied from a cleanup file.
    std::vector<character_id> active;
    auto *sim = rt.sim_ops();
    for( npc &candidate : rt.creatures()->all_npcs() ) {
        if( is_player_proxy( candidate ) ) {
            release_guest_seat( candidate );
            if( sim != nullptr ) {
                sim->remove_npc_follower( candidate.getID().get_value() );
            }
            active.push_back( candidate.getID() );
        }
    }
    for( character_id id : active ) {
        if( sim != nullptr ) {
            sim->remove_npc( id.get_value() );
        }
    }
    std::vector<character_id> stored;
    overmapbuffer &omb = *rt.overmaps();
    for( const auto &candidate : omb.get_npcs_near_player( 500 ) ) {
        if( candidate && is_player_proxy( *candidate ) ) {
            release_guest_seat( *candidate );
            if( sim != nullptr ) {
                sim->remove_npc_follower( candidate->getID().get_value() );
            }
            stored.push_back( candidate->getID() );
        }
    }
    for( character_id id : stored ) {
        omb.remove_npc( id );
    }
    if( !active.empty() || !stored.empty() ) {
        if( const auto *ops = rt.session_domain_ops() ) {
            ops->cleanup_dead( rt );
        }
    }
    remove_file( mp_npc_cleanup_path( rt ) );
}

void mp_cull_local_npcs( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_client_mode( session ) ) {
        return;
    }
    const auto is_synced_view = [&rt, &session]( const npc & candidate ) {
        if( session.client_host_actor.owns_instance( &candidate, *rt.npc_lifetimes() ) ) {
            return true;
        }
        for( const auto &entry : session.client_player_views ) {
            if( entry.second && entry.second->actor.owns_instance( &candidate, *rt.npc_lifetimes() ) ) {
                return true;
            }
        }
        for( const auto &entry : session.client_npc_views ) {
            if( entry.second && entry.second->actor.owns_instance( &candidate, *rt.npc_lifetimes() ) ) {
                return true;
            }
        }
        return false;
    };
    std::vector<character_id> to_remove;
    for( npc &n : rt.creatures()->all_npcs() ) {
        if( is_synced_view( n ) ) {
            continue;
        }
        to_remove.push_back( n.getID() );
    }
    overmapbuffer &omb = *rt.overmaps();
    auto *sim = rt.sim_ops();
    for( const character_id &id : to_remove ) {
        if( const npc *n = rt.creatures()->critter_by_id<npc>( id ) ) {
            mp_log( "[cdda-mp] CLI-NPC-CULL-LOCAL: id=" +
                    std::to_string( id.get_value() ) + " name=\"" + n->identity().name + "\"" );
        }
        if( sim != nullptr ) {
            sim->remove_npc( id.get_value() ); // active (loaded) copy
        }
        omb.remove_npc( id ); // overmap copy, so it can't re-load
    }
    if( !to_remove.empty() ) {
        if( const auto *ops = rt.session_domain_ops() ) {
            ops->cleanup_dead( rt );
        }
    }
}

namespace
{

shared_ptr_fast<npc> build_remote_player_actor( ccb::sim::WorldRuntime &rt, const Character &u,
        const std::optional<std::string> &saved, const JsonObject *initial,
        bool &saved_in_current_dimension )
{
    shared_ptr_fast<npc> remote = make_shared_fast<npc>();
    remote->bind_world( u.world() );
    if( saved ) {
        JsonValue saved_val = json_loader::from_string( *saved );
        saved_val.bind_world( &rt );
        const JsonObject record = saved_val.get_object();
        remote->deserialize( record );
        const std::string dimension = remote->get_value( "mp_saved_dimension" ).str();
        auto *sim = rt.sim_ops();
        saved_in_current_dimension = dimension.empty() ||
                                     ( sim != nullptr && dimension == sim->dimension_prefix_str() );
        if( remote->is_dead_state() || !remote->getID().is_valid() || remote->getID() == u.getID() ||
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
    }
    if( !spawn_pos ) {
        throw std::runtime_error( "No free spawn tile near the host" );
    }
    return *spawn_pos;
}

void publish_and_sync_remote_player( ccb::sim::WorldRuntime &rt,
                                     remote_player_session &recipient,
                                     std::unique_ptr<remote_player_session> pending,
                                     const shared_ptr_fast<npc> &remote, map &primary,
                                     map *spawn_map, const peer_admission &admission,
                                     bool &published )
{
    world_session &session = *rt.multiplayer_session();
    npc *rn = mp_remote_actor( rt, recipient );
    if( rn ) {
        rn->set_attitude( NPCATT_FOLLOW );
        rn->set_fac( faction_id( "your_followers" ) );
        rn->chatbin.first_topic = "TALK_FRIEND";
        rn->op_of_u.trust = 10;
        rn->op_of_u.value = 10;
        if( auto *sim = rt.sim_ops() ) {
            sim->add_npc_follower( rn->getID().get_value() );
        }
    }
    recipient.admission = admission;
    recipient.connected = true;
    recipient.turn.grant_seq = ++session.grant_sequence;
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

} // namespace

void spawn_remote_player( ccb::sim::WorldRuntime &rt, const std::string &name,
                          const peer_admission &admission,
                          const player_credentials &player, const JsonObject *initial )
{
    world_session &session = *rt.multiplayer_session();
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
    const auto saved = restore_player( rt, player );
    auto pending = std::make_unique<remote_player_session>();
    cata_mp::remote_player_session &recipient = *pending;
    recipient.admission = admission;
    recipient.credentials = player;
    if( !saved && !initial ) {
        recipient.connected = true;
        recipient.awaiting_character = true;
        recipient.turn.client_acted_this_turn = true;
        recipient.observation.partner_name_cached = name;
        session.remote_players.emplace( admission.peer_id(), std::move( pending ) );
        if( const auto server = get_active_server( session ) ) {
            server->post_send( admission, "{\"type\":\"player_create_request\"}\n" );
        }
        return;
    }

    Character &u = rt.u();
    map &primary = u.world() != nullptr ? u.bubble_map() : *rt.primary_map();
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
    omb.insert_npc( remote );
    if( ops != nullptr ) {
        ops->load_npcs( rt, spawn_map );
    }
    if( !rt.creatures()->shared_from( *remote ) ) {
        throw std::runtime_error( "Could not activate the multiplayer actor at its selected tile" );
    }

    recipient.actor.bind_player( *remote, player.id, *rt.npc_lifetimes(), std::move( control ) );
    world_players( rt ).save( player, serialize_player( *remote ) );
    mp_log( "[cdda-mp] spawn: remote_player_npc_id=" +
            std::to_string( recipient.actor.id().get_value() ) +
            " valid=" + std::to_string( recipient.actor.id().is_valid() ) +
            " tagged mp_proxy=1" );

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
        release_guest_seat( *remote );
        if( auto *sim = rt.sim_ops() ) {
            sim->remove_npc_follower( remote->getID().get_value() );
            // Clean despawn — the partner quit/disconnected, they are NOT dead.
            // die() drops a corpse carrying all their gear (a pickup-able loot dupe).
            sim->remove_npc( recipient.actor.id().get_value() );
        }
    }
    // Remove from overmap buffer so the NPC doesn't get written back into the
    // world save, which would cause a stale NPC to appear on next load.
    // Guard with find_npc(): the proxy is normally an in-bubble ACTIVE npc
    // (already despawned by remove_npc above) and was never registered as an
    // overmap NPC, so an unconditional remove_npc() hits its internal "NPC not
    // found" debugmsg — a BLOCKING modal popup on the host EVERY time the client
    // disconnects ("client quit drags the host down", 2026-06-21). find_npc()
    // returns null without complaint, so we only remove when it's actually there.
    overmapbuffer &omb = *rt.overmaps();
    const auto retained = omb.find_npc( recipient.actor.id() );
    if( recipient.actor.owns_instance( retained.get(), *rt.npc_lifetimes() ) ) {
        omb.remove_npc( recipient.actor.id() );
    }

    recipient.connected = false;
    recipient.admission = {};
    recipient.credentials = {};
    recipient.detach_pending = false;
    recipient.actor.reset();
    recipient.turn.proxy_was_alive = false;
    // Do NOT reset g_grant_seq here.  It must stay monotonically increasing so
    // that a reconnecting client (which resets g_client_last_grant_seq=0 via the
    // join path) always sees seq > 0 and accepts the first new grant.  Resetting
    // to 0 here caused a deadlock: client last_seq=N, server restarts at seq=1..N
    // which were all skipped as "old seq".
    for( auto it = session.remote_players.begin(); it != session.remote_players.end();
         ++it ) {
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
    if( !save_remote_player( rt, recipient ) ) {
        // Retain ownership and freeze NPC AI until an explicit world-save retry
        // succeeds. The departed peer must no longer receive turns or actions.
        recipient.admission = {};
        recipient.detach_pending = true;
        return;
    }
    release_remote_player( rt, recipient );
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void mp_cleanup_stale_npcs_after_load( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    WORLD *cur = rt.current_world();
    if( is_client_mode( session ) || session.stale_proxy_cleanup_done || cur == nullptr ) {
        return;
    }

    const std::string &worldname = cur->world_name;
    if( worldname.empty() || !ccb::internal::mp_split::mp_world_has_history( rt.worlds(),
            worldname ) ) {
        // A world with no co-op marker or legacy MP state cannot contain one of
        // our saved proxy NPCs.  Latch the migration for this load without
        // scanning the active NPC list or nearby overmaps.
        session.stale_proxy_cleanup_done = true;
        return;
    }

    // Reserve disconnected players as well, before solo play can allocate a
    // new NPC ID. Corrupt ownership data must be repaired, never overwritten.
    world_players( rt );
    mp_cleanup_stale_npcs( rt );
}

void mp_on_world_exit( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    mp_clear_pending_host_start( session );
    Character &u = rt.u();
    const auto *const ops = rt.session_domain_ops();
    if( ops != nullptr && ops->has_guest_map_memory( u ) ) {
        if( !ops->save_map_memory( u ) ) {
            mp_log_client( "Could not save this player's map memory before disconnect" );
        }
    }
    if( ops != nullptr ) {
        ops->use_local_map_memory( u );
    }
    // One owner stops/joins producers before discarding simulation and UI state.
    session.reset();
}

bool mp_save_remote_player( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    bool saved = true;
    for( auto it = session.remote_players.begin(); it != session.remote_players.end(); ) {
        cata_mp::remote_player_session &recipient = *it++->second;
        // Successful retry may release a disconnected actor and erase its entry.
        if( !save_remote_player( rt, recipient ) ) {
            saved = false;
        } else if( recipient.detach_pending ) {
            release_remote_player( rt, recipient );
        }
    }
    return saved;
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
