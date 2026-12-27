#include "session/multiplayer/mp_world_session.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <stdexcept>
#include <utility>

#include "domains/systems/coordinates.h"
#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/creatures/scent_map.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_world_ops.h"

namespace cata_mp
{
namespace
{

bool probe_map_submap( const map *terrain, const ccb::protocol::world_coord &sm )
{
    return terrain != nullptr &&
           terrain->has_loaded_submap( tripoint_abs_sm( sm.x, sm.y, sm.z ) );
}

ccb::protocol::world_coord to_world_coord( const tripoint_abs_sm &pos ) noexcept
{
    return ccb::protocol::world_coord{ pos.x(), pos.y(), pos.z() };
}

} // namespace

resident_region::resident_region( ccb::sim::WorldRuntime &world, const player_id &identity ) :
    player( identity ), terrain( std::make_unique<map>() ),
    scent( std::make_unique<scent_map>( &world ) ),
    region( ccb::sim::ObserverId{ identity.str(), false } )
{
    terrain->bind_world( &world );
    terrain->main_cleanup_override( false );
    scent->reset();
}

resident_region::~resident_region() = default;

world_session::world_session() = default;

world_session::~world_session()
{
    reset();
}

void world_session::reset()
{
    reset_state( false );
}

void world_session::prepare_for_world_load()
{
    reset_state( true );
}

remote_player_session *world_session::find_remote( const peer_admission &admission ) const
{
    const auto found = remote_players.find( admission.peer_id() );
    if( found == remote_players.end() || !found->second->connected ||
        !found->second->admission.matches( admission ) ) {
        return nullptr;
    }
    // Retirement stops network delivery immediately. Events already queued
    // before disconnect remain ordered and valid until owner-thread detach.
    return found->second.get();
}

remote_player_session *world_session::find_remote( character_id actor ) const
{
    for( const auto &entry : remote_players ) {
        if( entry.second->connected && entry.second->actor.id() == actor ) {
            return entry.second.get();
        }
    }
    return nullptr;
}

bool world_session::accepts_remote_event( const peer_admission &admission ) const
{
    return find_remote( admission ) != nullptr;
}

resident_region &world_session::load_region( ccb::sim::WorldRuntime &world, map &primary,
        const player_id &player, const tripoint_abs_sm &center )
{
    if( !player.valid() ) {
        throw std::invalid_argument( "A resident region requires a player identity" );
    }
    if( resident_region *existing = find_region( player ) ) {
        return *existing;
    }
    auto region = std::make_unique<resident_region>( world, player );
    map &terrain = *region->terrain;
    const tripoint_abs_sm origin = center - point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
    // Shared submaps are already live and must not age twice.
    const map_simulation_regions loaded = simulation_regions( primary );
    {
        std::optional<swap_map> context;
        if( terrain.world() != nullptr && terrain.world()->active_map_context() != nullptr ) {
            context.emplace( *terrain.world()->active_map_context(), terrain );
        }
        terrain.load( origin, true, false, &loaded );
    }
    if( !terrain.has_loaded_submap( center ) ) {
        throw std::runtime_error( "Could not load the center of the resident region" );
    }
    region->region.bind( region->terrain.get(), region->scent.get(),
                         to_world_coord( terrain.get_abs_sub() ),
                         terrain.getmapsize(), true, &probe_map_submap );
    return *regions_.emplace( player, std::move( region ) ).first->second;
}

resident_region *world_session::find_region( const player_id &player ) const
{
    const auto found = regions_.find( player );
    return found == regions_.end() ? nullptr : found->second.get();
}

void world_session::recenter_region( map &primary, resident_region &region,
                                     const tripoint_abs_sm &center )
{
    map &terrain = *region.terrain;
    if( terrain.world() == nullptr && primary.world() != nullptr ) {
        terrain.bind_world( primary.world() );
    }
    const tripoint_abs_sm origin = center - point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
    const point_rel_sm displacement = origin.xy() - terrain.get_abs_sub().xy();
    std::optional<swap_map> context;
    if( terrain.world() != nullptr && terrain.world()->active_map_context() != nullptr ) {
        context.emplace( *terrain.world()->active_map_context(), terrain );
    }
    const map_simulation_regions loaded = simulation_regions( primary );
    if( std::abs( displacement.x() ) >= MAPSIZE || std::abs( displacement.y() ) >= MAPSIZE ) {
        // Preserve the old window until its cells have been stamped. The
        // existing map object then takes ownership of the newly loaded window.
        terrain.save( &loaded );
        terrain.load( origin, true, false, &loaded );
        region.scent->reset();
        region.region.set_origin( to_world_coord( terrain.get_abs_sub() ) );
        return;
    }
    for( point_rel_sm remaining = displacement; remaining != point_rel_sm::zero; ) {
        const point_rel_sm step( std::clamp( remaining.x(), -1, 1 ),
                                 std::clamp( remaining.y(), -1, 1 ) );
        terrain.shift( step, &loaded );
        remaining -= step;
    }
    if( displacement != point_rel_sm::zero ) {
        region.scent->shift( project_to<coords::ms>( displacement ) );
    }
    if( terrain.get_abs_sub().z() != center.z() ) {
        ccb::domains::maps::vertical_shift( terrain,  center.z() );
        region.scent->reset();
    }
    region.region.set_origin( to_world_coord( terrain.get_abs_sub() ) );
}

void world_session::retire_region( map &primary, const player_id &player )
{
    const auto retiring = regions_.find( player );
    if( retiring == regions_.end() ) {
        return;
    }
    map &terrain = *retiring->second->terrain;
    std::vector<std::reference_wrapper<const map>> views;
    views.reserve( 1 + regions_.size() );
    visit_resident_maps( primary, [&]( const map & view ) {
        if( &view != &terrain ) {
            views.emplace_back( view );
        }
    } );
    // Only stamp storage no longer covered by any other active window.
    views.emplace_back( terrain );
    const map_simulation_regions remaining( std::move( views ) );
    terrain.save( &remaining );
    retiring->second->region.deactivate();
    regions_.erase( retiring );
}

scent_map *world_session::scent_for( const map &terrain ) const
{
    for( const auto &entry : regions_ ) {
        if( entry.second->region.raw_map() == &terrain ) {
            return entry.second->region.scent();
        }
    }
    return nullptr;
}

std::vector<std::reference_wrapper<resident_region>> world_session::active_regions() const
{
    std::vector<std::reference_wrapper<resident_region>> result;
    result.reserve( regions_.size() );
    for( const auto &entry : regions_ ) {
        result.emplace_back( *entry.second );
    }
    return result;
}

std::vector<ccb::sim::SimulationRegion *> world_session::active_simulation_regions(
    map &primary, scent_map *const primary_scent ) const
{
    if( !primary_region_.is_primary() ) {
        primary_region_.set_observer( ccb::sim::ObserverId::primary() );
    }
    primary_region_.bind( &primary, primary_scent, to_world_coord( primary.get_abs_sub() ),
                          primary.getmapsize(), true, &probe_map_submap );
    std::vector<ccb::sim::SimulationRegion *> result;
    result.reserve( 1 + regions_.size() );
    result.push_back( &primary_region_ );
    for( const auto &entry : regions_ ) {
        result.push_back( &entry.second->region );
    }
    return result;
}

std::vector<std::reference_wrapper<map>> world_session::active_maps( map &primary ) const
{
    std::vector<std::reference_wrapper<map>> result;
    const std::vector<ccb::sim::SimulationRegion *> sim_regions = active_simulation_regions( primary );
    result.reserve( sim_regions.size() );
    for( ccb::sim::SimulationRegion *region : sim_regions ) {
        if( map *terrain = region->raw_map() ) {
            result.emplace_back( *terrain );
        }
    }
    return result;
}

map_simulation_regions world_session::simulation_regions( const map &primary ) const
{
    std::vector<std::reference_wrapper<const map>> views{ std::cref( primary ) };
    views.reserve( 1 + regions_.size() );
    for( const auto &entry : regions_ ) {
        views.emplace_back( *entry.second->terrain );
    }
    return map_simulation_regions( std::move( views ) );
}

map *world_session::loaded_map_at( map &primary, const tripoint_abs_sm &position ) const
{
    const ccb::protocol::world_coord coord = to_world_coord( position );
    for( ccb::sim::SimulationRegion *region : active_simulation_regions( primary ) ) {
        if( region->covers_submap( coord ) ) {
            return region->raw_map();
        }
    }
    return nullptr;
}

map &world_session::map_for( map &primary, const tripoint_abs_sm &position ) const
{
    map *const owner = loaded_map_at( primary, position );
    return owner ? *owner : primary;
}

bool world_session::has_regions() const
{
    return !regions_.empty();
}

void world_session::reset_state( bool preserve_pending_client )
{
    const bool keep_admission = preserve_pending_client && client.pending_admission();
    client_apply_watchdog.stop();
    hosting.stop();
    host_info = {};
    if( preserve_pending_client ) {
        client.prepare_for_world_load();
    } else {
        client.reset();
        server_mode = false;
        host_mode = false;
    }
    // Only a successful, unjoined probe may cross initial setup. Loaded-world
    // replication, timers, interaction continuations and UI never cross it.
    if( !keep_admission ) {
        admission = {};
    }
    replication = {};
    remote_players.clear();
    regions_.clear();
    primary_region_.deactivate();
    pending_support.clear();
    host_waiting_for_clients = false;
    last_monmove_ms = 0;
    host_wait_elapsed_ms = 0;
    grant_sequence = 0;
    client_turn = {};
    client_feedback_sequence = 0;
    client_observer_message_sequence = 0;
    client_pickup = {};
    client_firearm = {};
    client_inventory_activity = {};
    host_observation = {};
    presentation = session_presentation();
    ccb::sim::session::reset_mp_hud();
    last_marked_world.clear();
    local_player.reset();
    players.reset();
    client_host_actor.reset();
    client_host_player_id = {};
    client_player_views.clear();
    client_npc_views.clear();
    client_radio_contacts.clear();
    client_host_spawned = false;
    stale_proxy_cleanup_done = false;
    initial_state_culled = false;
    client_host_has_avatar = true;
    client_reject_code.clear();
    client_roster.clear();
    client_choice_resolver = {};
    next_action_seq = 0;
    choice_sequence = 0;
    last_action_ack_seq = 0;
    last_action_ack_status.clear();
    last_action_ack_reason.clear();
    if( !pending_host_start.has_value() ) {
        pending_wait_hooks = {};
    }
}
} // namespace cata_mp
