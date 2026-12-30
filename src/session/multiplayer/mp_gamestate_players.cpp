#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <exception>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/worldfactory.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/messages.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "session/multiplayer/mp_actor_binding.h"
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

cata_path world_base_save_path( const ccb::sim::WorldRuntime &rt )
{
    WORLD *cur = rt.current_world();
    return cur != nullptr ? cur->folder_path() : PATH_INFO::savedir_path();
}

cata_path mp_npc_cleanup_path( const ccb::sim::WorldRuntime &rt )
{
    return world_base_save_path( rt ) / "mp_npc_cleanup.json";
}

} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void mp_release_guest_seat( npc &guest )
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

player_store &mp_world_players( ccb::sim::WorldRuntime &rt )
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

std::optional<std::string> mp_restore_player_record( ccb::sim::WorldRuntime &rt,
        const player_credentials &player )
{
    const world_session &session = *rt.multiplayer_session();
    const auto srv = get_active_server( session );
    const bool host_has_avatar = !is_server_mode( session ) && ( !srv || srv->host_has_avatar() );
    player_store &store = mp_world_players( rt );
    auto saved = store.load( player );
    const auto legacy = saved ? std::vector<cata_path>() : store.legacy_records();
    if( legacy.empty() || !host_has_avatar ) {
        return saved;
    }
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
    return saved;
}

std::string mp_serialize_player_json( const npc &remote )
{
    std::ostringstream output;
    JsonOut json( output );
    remote.serialize( json );
    return output.str();
}

bool mp_save_remote_player_session( ccb::sim::WorldRuntime &rt,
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
        mp_world_players( rt ).save( recipient.credentials, mp_serialize_player_json( *remote ) );
        return true;
    } catch( const std::exception & ) {
        ccb::sim::messages::push( &rt, m_bad,
                                  _( "Could not save the multiplayer character.  Keep the world open and check the save directory." ) );
        return false;
    }
}

void mp_save_npc_ids( const ccb::sim::WorldRuntime &rt )
{
    const world_session &session = *rt.multiplayer_session();
    if( is_client_mode( session ) ) {
        return;
    }
    std::vector<int> ids;
    std::vector<std::string> names;
    for( const auto &entry : session.remote_players ) {
        remote_player_session &recipient = *entry.second;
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
    std::vector<character_id> active;
    auto *sim = rt.sim_ops();
    for( npc &candidate : rt.creatures()->all_npcs() ) {
        if( is_player_proxy( candidate ) ) {
            mp_release_guest_seat( candidate );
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
            mp_release_guest_seat( *candidate );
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
        if( !is_synced_view( n ) ) {
            to_remove.push_back( n.getID() );
        }
    }
    overmapbuffer &omb = *rt.overmaps();
    auto *sim = rt.sim_ops();
    for( const character_id &id : to_remove ) {
        if( const npc *n = rt.creatures()->critter_by_id<npc>( id ) ) {
            mp_log( "[cdda-mp] CLI-NPC-CULL-LOCAL: id=" +
                    std::to_string( id.get_value() ) + " name=\"" + n->identity().name + "\"" );
        }
        if( sim != nullptr ) {
            sim->remove_npc( id.get_value() );
        }
        omb.remove_npc( id );
    }
    if( !to_remove.empty() ) {
        if( const auto *ops = rt.session_domain_ops() ) {
            ops->cleanup_dead( rt );
        }
    }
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
    if( worldname.empty() ||
        !ccb::internal::mp_split::mp_world_has_history( rt.worlds(), worldname ) ) {
        session.stale_proxy_cleanup_done = true;
        return;
    }
    mp_world_players( rt );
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
    session.reset();
}

bool mp_save_remote_player( ccb::sim::WorldRuntime &rt )
{
    world_session &session = *rt.multiplayer_session();
    bool saved = true;
    for( auto it = session.remote_players.begin(); it != session.remote_players.end(); ) {
        remote_player_session &recipient = *it++->second;
        if( !mp_save_remote_player_session( rt, recipient ) ) {
            saved = false;
        } else if( recipient.detach_pending ) {
            release_remote_player( rt, recipient );
        }
    }
    return saved;
}

} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
