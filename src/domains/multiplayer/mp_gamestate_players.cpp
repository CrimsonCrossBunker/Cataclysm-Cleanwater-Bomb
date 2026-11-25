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
#include "character.h"
#include "coordinates.h"
#include "game.h"
#include "json.h"
#include "json_loader.h"
#include "map.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "npc.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "cata_path.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "creature.h"
#include "dialogue_chatbin.h"
#include "effect.h"
#include "filesystem.h"
#include "inventory.h"
#include "map_simulation_regions.h"
#include "monster.h"
#include "npc_opinion.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "uilist.h"
#include "trap.h"
#include "vehicle.h"
#include "veh_type.h"
#include "worldfactory.h"
#include "mp_actor_binding.h"
#include "mp_combat_result.h"
#include "mp_player_store.h"
#include "mp_log.h"
#include "memory_fast.h"
#include "type_id.h"

#include "current_map.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static cata_path mp_npc_cleanup_path()
{
    return PATH_INFO::world_base_save_path() / "mp_npc_cleanup.json";
}

static void release_guest_seat( npc &guest )
{
    if( !guest.in_vehicle ) {
        return;
    }
    map &here = get_map();
    const auto seat = here.veh_at( guest.pos_bub( here ) ).part_with_feature( VPFLAG_BOARDABLE,
        false );
    if( seat && seat->part().passenger_id == guest.getID() ) {
        here.unboard_vehicle( *seat, &guest );
    }
}

static player_store &world_players()
{
    if( !mp_session().players ) {
        auto players = std::make_unique<player_store>( PATH_INFO::world_base_save_path() );
        for( character_id id : players->actor_ids() ) {
            g->observe_npc_id( id );
        }
        mp_session().players = std::move( players );
    }
    return *mp_session().players;
}

static std::string serialize_player( const npc &remote )
{
    std::ostringstream output;
    JsonOut json( output );
    remote.serialize( json );
    return output.str();
}

static bool save_remote_player( remote_player_session &recipient )
{
    if( !recipient.connected || recipient.awaiting_character ) {
        return true;
    }
    const npc *remote = recipient.actor.retained( g->npc_lifetimes() );
    if( !remote ) {
        return false;
    }
    try {
        world_players().save( recipient.credentials, serialize_player( *remote ) );
        return true;
    } catch( const std::exception & ) {
        // A malformed record may contain private credentials in its parser
        // excerpt. Keep the on-screen failure actionable without exposing it.
        add_msg( m_bad,
                 _( "Could not save the multiplayer character.  Keep the world open and check the save directory." ) );
        return false;
    }
}

static std::optional<std::string> restore_player( const player_credentials &player )
{
    player_store &store = world_players();
    auto saved = store.load( player );
    const auto legacy = saved ? std::vector<cata_path>() : store.legacy_records();
    if( !legacy.empty() ) {
        const std::string title = _( "Associate an old multiplayer character" );
        int chosen_ret = UILIST_CANCEL;
        if( ccb::core::has_active_ui_prompt_hook() ) {
            std::vector<ccb::core::ui_prompt_option> options;
            options.reserve( legacy.size() + 1 );
            options.push_back( { 0, "new_character", _( "Create a new character" ), true } );
            for( size_t i = 0; i < legacy.size(); ++i ) {
                options.push_back( {
                    static_cast<int>( i + 1 ),
                    "legacy_" + std::to_string( i ),
                    legacy[i].get_relative_path().filename().u8string(),
                    true
                } );
            }
            if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                    "mp_gamestate::restore_player", title, options, true ) ) {
                if( *chosen >= 0 && *chosen <= static_cast<int>( legacy.size() ) ) {
                    chosen_ret = *chosen;
                }
            }
        } else {
            uilist choice;
            choice.title = title;
            choice.text =
                _( "This profile has no character in this world.  Only choose an old save if it belongs to this player.  Original files will be kept." );
            choice.entries.emplace_back( 0, true, 'n', _( "Create a new character" ) );
            for( size_t i = 0; i < legacy.size(); ++i ) {
                choice.entries.emplace_back( i + 1, true, -1,
                                             legacy[i].get_relative_path().filename().u8string() );
            }
            choice.query();
            chosen_ret = choice.ret;
        }
        if( chosen_ret < 0 ) {
            throw std::runtime_error( "Host cancelled legacy association" );
        }
        if( chosen_ret > 0 && static_cast<size_t>( chosen_ret ) <= legacy.size() ) {
            const auto &source = legacy[chosen_ret - 1];
            const JsonObject legacy_json = json_loader::from_path( source ).get_object();
            legacy_json.allow_omitted_members();
            const character_id id( legacy_json.get_int( "id" ) );
            if( id == get_avatar().getID() || g->critter_by_id<npc>( id ) ||
                overmap_buffer.find_npc( id ) ) {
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
    return here.has_loaded_submap( local ) && !here.impassable( local ) &&
           here.has_floor_or_water( local ) && !get_creature_tracker().creature_at<Creature>( pos );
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

void mp_save_npc_ids()
{
    if( is_client_mode() ) {
        return;
    }
    std::vector<int> ids;
    std::vector<std::string> names;
    for( const auto &entry : mp_session().remote_players ) {
        cata_mp::remote_player_session &recipient = *entry.second;
        if( recipient.actor.id().is_valid() ) {
            ids.push_back( recipient.actor.id().get_value() );
            npc *rn = mp_remote_actor( recipient );
            if( rn && !rn->name.empty() ) {
                names.push_back( rn->name );
            }
        }
    }
    if( ids.empty() && names.empty() ) {
        remove_file( mp_npc_cleanup_path() );
        return;
    }
    write_to_file( mp_npc_cleanup_path(), [&]( std::ostream & fout ) {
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

void mp_cleanup_stale_npcs()
{
    if( mp_session().stale_proxy_cleanup_done ) {
        return;
    }
    mp_session().stale_proxy_cleanup_done = true;
    // Only explicit ownership tags authorize removal, never names or IDs
    // copied from a cleanup file.
    std::vector<character_id> active;
    for( npc &candidate : g->all_npcs() ) {
        if( is_player_proxy( candidate ) ) {
            release_guest_seat( candidate );
            g->remove_npc_follower( candidate.getID() );
            active.push_back( candidate.getID() );
        }
    }
    for( character_id id : active ) {
        g->remove_npc( id );
    }
    std::vector<character_id> stored;
    for( const auto &candidate : overmap_buffer.get_npcs_near_player( 500 ) ) {
        if( candidate && is_player_proxy( *candidate ) ) {
            release_guest_seat( *candidate );
            g->remove_npc_follower( candidate->getID() );
            stored.push_back( candidate->getID() );
        }
    }
    for( character_id id : stored ) {
        overmap_buffer.remove_npc( id );
    }
    if( !active.empty() || !stored.empty() ) {
        g->cleanup_dead();
    }
    remove_file( mp_npc_cleanup_path() );
}

void mp_cull_local_npcs()
{
    if( !is_client_mode() ) {
        return;
    }
    const auto is_synced_view = []( const npc & candidate ) {
        if( mp_session().client_host_actor.owns_instance( &candidate, g->npc_lifetimes() ) ) {
            return true;
        }
        for( const auto &entry : mp_session().client_player_views ) {
            if( entry.second && entry.second->actor.owns_instance( &candidate, g->npc_lifetimes() ) ) {
                return true;
            }
        }
        for( const auto &entry : mp_session().client_npc_views ) {
            if( entry.second && entry.second->actor.owns_instance( &candidate, g->npc_lifetimes() ) ) {
                return true;
            }
        }
        return false;
    };
    std::vector<character_id> to_remove;
    for( npc &n : g->all_npcs() ) {
        if( is_synced_view( n ) ) {
            continue;
        }
        to_remove.push_back( n.getID() );
    }
    for( const character_id &id : to_remove ) {
        if( const npc *n = g->critter_by_id<npc>( id ) ) {
            mp_log( "[cdda-mp] CLI-NPC-CULL-LOCAL: id=" +
                    std::to_string( id.get_value() ) + " name=\"" + n->name + "\"" );
        }
        g->remove_npc( id );             // active (loaded) copy
        overmap_buffer.remove_npc( id ); // overmap copy, so it can't re-load
    }
    if( !to_remove.empty() ) {
        g->cleanup_dead();
    }
}

void spawn_remote_player( const std::string &name, const peer_admission &admission,
                          const player_credentials &player, const JsonObject *initial )
{
    if( mp_session().remote_players.count( admission.peer_id() ) != 0 ) {
        throw std::runtime_error( "A live or unsaved multiplayer actor already owns this slot" );
    }
    // Legacy association can write a record while restoring. Refuse a player
    // already owned by this world before any such side effect or prompt.
    if( g->player_controls().is_reserved( player.id ) ) {
        throw std::runtime_error( "Player already has a controller in this world" );
    }
    for( const auto &entry : mp_session().remote_players ) {
        if( entry.second->credentials.id == player.id ) {
            throw std::runtime_error( "Player already has a pending admission" );
        }
    }
    const auto saved = restore_player( player );
    auto pending = std::make_unique<remote_player_session>();
    cata_mp::remote_player_session &recipient = *pending;
    recipient.admission = admission;
    recipient.credentials = player;
    if( !saved && !initial ) {
        // No actor is published, advanced or saved until its complete initial
        // state arrives. A disconnect here leaves no blank character record.
        recipient.connected = true;
        recipient.awaiting_character = true;
        recipient.turn.client_acted_this_turn = true;
        recipient.observation.partner_name_cached = name;
        mp_session().remote_players.emplace( admission.peer_id(), std::move( pending ) );
        if( const auto server = get_active_server() ) {
            server->post_send( admission, "{\"type\":\"player_create_request\"}\n" );
        }
        return;
    }

    avatar &u = get_avatar();
    map &primary = reality_bubble();

    shared_ptr_fast<npc> remote = make_shared_fast<npc>();
    bool saved_in_current_dimension = false;

    if( saved ) {
        const JsonObject record = json_loader::from_string( *saved ).get_object();
        remote->deserialize( record );
        const std::string dimension = remote->get_value( "mp_saved_dimension" ).str();
        saved_in_current_dimension = dimension.empty() || dimension == g->get_dimension_prefix().str();
        if( remote->is_dead_state() || !remote->getID().is_valid() || remote->getID() == u.getID() ||
            overmap_buffer.find_npc( remote->getID() ) || g->critter_by_id<npc>( remote->getID() ) ) {
            throw std::runtime_error( "Saved multiplayer actor ID is already in use" );
        }
        g->observe_npc_id( remote->getID() );
        mp_log( "[ccb-mp] restored persistent actor=" + std::to_string( remote->getID().get_value() ) );
    } else {
        remote->normalize();
        remote->load_player_state( *initial );
        if( remote->is_dead_state() || remote->name.empty() ) {
            throw std::runtime_error( "Initial player character is dead or unnamed" );
        }
    }
    recipient.player_state_initialized = true;
    // Cache the partner's name so the Co-op panel has a stable fallback even
    // if the NPC pointer briefly becomes unresolvable (load/unload races).
    recipient.observation.partner_name_cached = remote->name;

    map *spawn_map = &primary;
    bool created_region = false;
    bool published = false;
    const on_out_of_scope retire_failed_region( [&]() {
        if( created_region && !published ) {
            try {
                mp_session().retire_region( primary, player.id );
                g->unload_creatures_outside_resident_maps();
            } catch( const std::exception &error ) {
                mp_log_host( std::string( "[ccb-mp] could not retire failed guest region: " ) + error.what() );
            }
        }
    } );
    std::optional<tripoint_abs_ms> spawn_pos;
    if( saved_in_current_dimension && primary.inbounds_z( remote->posz() ) ) {
        const tripoint_abs_ms saved_pos = remote->pos_abs();
        if( is_hosting() && !primary.has_loaded_submap( remote->pos_abs_sm() ) ) {
            created_region = !mp_session().find_region( player.id );
            spawn_map = mp_session().load_region( *g, primary, player.id, remote->pos_abs_sm() ).terrain.get();
            const swap_map context( *spawn_map );
            g->load_npcs( spawn_map );
        }
        spawn_pos = find_guest_spawn( *spawn_map, saved_pos, saved_pos );
    }
    if( !spawn_pos ) {
        if( created_region ) {
            mp_session().retire_region( primary, player.id );
            g->unload_creatures_outside_resident_maps();
            created_region = false;
        }
        spawn_map = &primary;
        spawn_pos = find_guest_spawn( primary, u.pos_abs(), std::nullopt );
    }
    if( !spawn_pos ) {
        throw std::runtime_error( "No free spawn tile near the host" );
    }

    // Ensure the NPC has a valid character_id before inserting into the world.
    // make_shared_fast<npc>() + normalize() never calls setID(), so we must
    // assign one explicitly here. Loaded NPCs may already have a valid id from
    // their save file; assign_npc_id() is safe to call regardless.
    if( !remote->getID().is_valid() ) {
        remote->setID( g->assign_npc_id() );
    }
    remote->in_vehicle = false;
    remote->controlling_vehicle = false;
    remote->spawn_at_precise( *spawn_pos );

    // Commit the identity/actor binding before inserting the live proxy. An I/O
    // failure rejects the join instead of creating an unpersisted character.
    // Reserve control before publishing or saving the actor. A duplicate local
    // or remote player cannot acquire a second character through admission.
    // The world advances the admitted player's native body/effect/AP phases;
    // commands supply actions, while the NPC representation never runs AI.
    player_control control = g->player_controls().claim( player.id, *remote );
    remote->set_value( "mp_player_id", player.id.str() );
    remote->set_value( "mp_proxy", std::string( "1" ) );
    remote->set_value( "mp_saved_dimension", g->get_dimension_prefix().str() );
    recipient.credentials = player;

    const on_out_of_scope rollback( [&]() {
        if( !published ) {
            if( g->shared_from( *remote ) ) {
                g->remove_npc( remote->getID() );
            }
            if( overmap_buffer.find_npc( remote->getID() ).get() == remote.get() ) {
                overmap_buffer.remove_npc( remote->getID() );
            }
        }
    } );
    overmap_buffer.insert_npc( remote );
    g->load_npcs( spawn_map );
    if( !g->shared_from( *remote ) ) {
        throw std::runtime_error( "Could not activate the multiplayer actor at its selected tile" );
    }

    recipient.actor.bind_player( *remote, player.id, g->npc_lifetimes(),
                                 std::move( control ) );
    world_players().save( player, serialize_player( *remote ) );
    mp_log( "[cdda-mp] spawn: remote_player_npc_id=" +
            std::to_string( recipient.actor.id().get_value() ) +
            " valid=" + std::to_string( recipient.actor.id().is_valid() ) +
            " tagged mp_proxy=1" );

    // Co-op partner: apply ally status AFTER load_npcs so the NPC pointer is
    // fully wired into the game state (faction manager, critter tracker, etc.).
    npc *rn = mp_remote_actor( recipient );
    if( rn ) {
        rn->set_attitude( NPCATT_FOLLOW );
        rn->set_fac( faction_id( "your_followers" ) );
        rn->chatbin.first_topic = "TALK_FRIEND";
        rn->op_of_u.trust = 10;
        rn->op_of_u.value = 10;
        g->add_npc_follower( rn->getID() );
    }
    recipient.admission = admission;
    recipient.connected = true;
    recipient.turn.grant_seq = ++mp_session().grant_sequence;
    mp_session().remote_players.emplace( admission.peer_id(), std::move( pending ) );
    published = true;
    if( spawn_map != &primary ) {
        const map_simulation_regions regions = mp_session().simulation_regions( primary );
        const swap_map context( *spawn_map );
        spawn_map->spawn_monsters( true, true, &regions );
    }
    recipient.turn.remote_moves = rn ? rn->get_speed() : 100;  // grant first turn immediately
    recipient.turn.client_acted_this_turn = false;
    recipient.turn.last_forwarded_msg_count =
        Messages::size();  // don't forward pre-connect history
    mp_save_npc_ids();  // persist ID so next session can clean it up

    add_msg( m_good, _( "%s has connected and joined the game." ), remote->name );
    // Establish the authoritative body and inventory before queued legacy
    // uploads can run. Existing records retain their saved state, including
    // records made before full character bootstrap was implemented.
    const std::string resumed = rn ? make_player_resume_result( *rn, recipient.pickup ) : "";
    auto srv = get_active_server();
    if( srv ) {
        const std::string terrain = build_map_sync( recipient, true );
        if( !terrain.empty() ) {
            srv->post_send( recipient.admission, terrain + "\n" );
        }
        if( !resumed.empty() ) {
            srv->post_send( recipient.admission, resumed + "\n" );
        }
        srv->post_send( recipient.admission, serialize_remote_player_state( recipient ) + "\n" );
    }

    // Templates wire-sync: send host's local template list so the client can
    // request any it doesn't already have.  Cheap one-shot exchange — the
    // client sends its own list independently on its side.
    mp_templates_sync_on_join( admission );
}

void release_remote_player( remote_player_session &recipient )
{
    if( !recipient.connected ) {
        return;
    }
    npc *remote = mp_remote_actor( recipient );
    if( remote ) {
        const swap_map context( remote_actor_map( recipient, *remote ) );
        release_guest_seat( *remote );
        g->remove_npc_follower( remote->getID() );
        // Clean despawn — the partner quit/disconnected, they are NOT dead.
        // die() drops a corpse carrying all their gear (a pickup-able loot dupe).
        g->remove_npc( recipient.actor.id() );
    }
    // Remove from overmap buffer so the NPC doesn't get written back into the
    // world save, which would cause a stale NPC to appear on next load.
    // Guard with find_npc(): the proxy is normally an in-bubble ACTIVE npc
    // (already despawned by g->remove_npc above) and was never registered as an
    // overmap NPC, so an unconditional remove_npc() hits its internal "NPC not
    // found" debugmsg — a BLOCKING modal popup on the host EVERY time the client
    // disconnects ("client quit drags the host down", 2026-06-21). find_npc()
    // returns null without complaint, so we only remove when it's actually there.
    const auto retained = overmap_buffer.find_npc( recipient.actor.id() );
    if( recipient.actor.owns_instance( retained.get(), g->npc_lifetimes() ) ) {
        overmap_buffer.remove_npc( recipient.actor.id() );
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
    for( auto it = mp_session().remote_players.begin(); it != mp_session().remote_players.end();
         ++it ) {
        if( it->second.get() == &recipient ) {
            mp_session().remote_players.erase( it );
            break;
        }
    }
    mp_save_npc_ids();
    mp_cancel_help_if_partner_done();
    add_msg( m_bad, _( "The other player has disconnected." ) );
    std::cout << "[cdda-mp] Remote player removed from world." << std::endl;
}

void remove_remote_player( remote_player_session &recipient )
{
    if( !recipient.connected ) {
        return;
    }
    if( !save_remote_player( recipient ) ) {
        // Retain ownership and freeze NPC AI until an explicit world-save retry
        // succeeds. The departed peer must no longer receive turns or actions.
        recipient.admission = {};
        recipient.detach_pending = true;
        return;
    }
    release_remote_player( recipient );
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void mp_cleanup_stale_npcs_after_load()
{
    if( is_client_mode() || mp_session().stale_proxy_cleanup_done || !world_generator ||
        !world_generator->active_world ) {
        return;
    }

    const std::string &worldname = world_generator->active_world->world_name;
    if( worldname.empty() || !mp_world_has_history( worldname ) ) {
        // A world with no co-op marker or legacy MP state cannot contain one of
        // our saved proxy NPCs.  Latch the migration for this load without
        // scanning the active NPC list or nearby overmaps.
        mp_session().stale_proxy_cleanup_done = true;
        return;
    }

    // Reserve disconnected players as well, before solo play can allocate a
    // new NPC ID. Corrupt ownership data must be repaired, never overwritten.
    world_players();
    mp_cleanup_stale_npcs();
}

void mp_on_world_exit()
{
    mp_clear_pending_host_start();
    if( get_avatar().has_guest_map_memory() ) {
        if( !get_avatar().save_map_memory() ) {
            mp_log_client( "Could not save this player's map memory before disconnect" );
        }
    }
    get_avatar().use_local_map_memory();
    // One owner stops/joins producers before discarding simulation and UI state.
    mp_session().reset();
}

bool mp_save_remote_player()
{
    bool saved = true;
    for( auto it = mp_session().remote_players.begin(); it != mp_session().remote_players.end(); ) {
        cata_mp::remote_player_session &recipient = *it++->second;
        // Successful retry may release a disconnected actor and erase its entry.
        if( !save_remote_player( recipient ) ) {
            saved = false;
        } else if( recipient.detach_pending ) {
            release_remote_player( recipient );
        }
    }
    return saved;
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
