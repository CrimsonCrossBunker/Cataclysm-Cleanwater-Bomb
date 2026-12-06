#include "session/multiplayer/mp_session_hooks_impl.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/map/map.h"
#include "domains/map/map_simulation_regions.h"
#include "session/multiplayer/mp_actor_binding.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/npc/npc.h"
#include "domains/character/player_identity.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_runtime.h"

namespace ccb::session::mp
{

bool MpSessionHooksImpl::is_server_mode( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::is_server_mode( *rt.multiplayer_session() );
}

bool MpSessionHooksImpl::is_mp_mode( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::is_mp_mode( *rt.multiplayer_session() );
}

bool MpSessionHooksImpl::is_session_active( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::is_session_active( *rt.multiplayer_session() );
}

bool MpSessionHooksImpl::is_client_waiting_for_ack( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() != nullptr &&
           cata_mp::is_client_waiting_for_ack( *rt.multiplayer_session() );
}

bool MpSessionHooksImpl::should_advance_calendar( const sim::WorldRuntime &rt ) const
{
    return rt.multiplayer_session() == nullptr ||
           cata_mp::should_advance_calendar( *rt.multiplayer_session() );
}

void MpSessionHooksImpl::wait_for_client_action( sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::wait_for_client_action( rt );
    }
}

void MpSessionHooksImpl::notify_client_host_died( sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::notify_client_host_died( *rt.multiplayer_session() );
    }
}

std::string MpSessionHooksImpl::client_exit_reason( const sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return {};
    }
    return rt.multiplayer_session()->client_turn.exit_reason;
}

std::optional<std::string> MpSessionHooksImpl::client_item_use_progress(
    const sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return std::nullopt;
    }
    return rt.multiplayer_session()->client_inventory_activity.item_use_progress;
}

bool MpSessionHooksImpl::prepare_remote_character_turn( npc &actor ) const
{
    if( actor.world() == nullptr || actor.world()->multiplayer_session() == nullptr ) {
        return false;
    }
    return cata_mp::prepare_remote_character_turn( actor );
}

void MpSessionHooksImpl::mp_tick_proxy_activity( npc &guy ) const
{
    cata_mp::mp_tick_proxy_activity( guy );
}

void MpSessionHooksImpl::finish_remote_character_turn( npc &actor ) const
{
    if( actor.world() != nullptr && actor.world()->multiplayer_session() != nullptr ) {
        cata_mp::finish_remote_character_turn( actor );
    }
}

bool MpSessionHooksImpl::is_player_proxy( const npc &actor ) const
{
    return cata_mp::is_player_proxy( actor );
}

void MpSessionHooksImpl::mp_cleanup_stale_npcs_after_load( sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        cata_mp::mp_cleanup_stale_npcs_after_load( rt );
    }
}

bool MpSessionHooksImpl::mp_save_remote_player( sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return true;
    }
    return cata_mp::mp_save_remote_player( rt );
}

std::string MpSessionHooksImpl::mp_game_report_section( const sim::WorldRuntime &rt ) const
{
    if( rt.multiplayer_session() != nullptr ) {
        return cata_mp::mp_game_report_section( *rt.multiplayer_session() );
    }
    return cata_mp::mp_game_report_section( cata_mp::world_session{} );
}

std::string MpSessionHooksImpl::partner_identity_str(
    const sim::WorldRuntime &rt, const int actor_id ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        if( rt.primary_character() != nullptr &&
            character_id( actor_id ) == rt.u().getID() &&
            rt.session_domain_ops() != nullptr ) {
            return rt.session_domain_ops()->get_player_id_str( rt.u() );
        }
        return {};
    }
    return cata_mp::partner_identity( rt, character_id( actor_id ) ).str();
}

std::vector<sim::session::PlayerLight> MpSessionHooksImpl::player_lights(
    const sim::WorldRuntime &rt ) const
{
    std::vector<sim::session::PlayerLight> out;
    if( rt.multiplayer_session() == nullptr ) {
        return out;
    }
    const std::vector<cata_mp::player_light> raw = cata_mp::player_lights( rt );
    out.reserve( raw.size() );
    for( const cata_mp::player_light &entry : raw ) {
        out.push_back( {
            protocol::world_coord{ entry.position.x(), entry.position.y(), entry.position.z() },
            entry.luminance
        } );
    }
    return out;
}

std::vector<std::reference_wrapper<map>> MpSessionHooksImpl::active_maps(
    const sim::WorldRuntime &rt, map &primary ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return { std::ref( primary ) };
    }
    return rt.multiplayer_session()->active_maps( primary );
}

void MpSessionHooksImpl::with_simulation_regions(
    const sim::WorldRuntime &rt, map &primary,
    const std::function<void( const map_simulation_regions * )> &visitor ) const
{
    if( rt.multiplayer_session() != nullptr && rt.multiplayer_session()->has_regions() ) {
        const map_simulation_regions regions =
            rt.multiplayer_session()->simulation_regions( primary );
        visitor( &regions );
        return;
    }
    visitor( nullptr );
}

void MpSessionHooksImpl::for_each_active_region(
    const sim::WorldRuntime &rt,
    const std::function<void( const sim::session::ResidentRegionView & )> &visitor ) const
{
    if( rt.multiplayer_session() == nullptr ) {
        return;
    }
    for( const auto &entry : rt.multiplayer_session()->active_regions() ) {
        cata_mp::resident_region &region = entry.get();
        visitor( {
            region.player.str(),
            region.terrain.get(),
            region.scent.get()
        } );
    }
}

} // namespace ccb::session::mp
