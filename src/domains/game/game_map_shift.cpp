#include "domains/game/game_internal.h"
#include "domains/map/map_lazy_z.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_item_handling.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/map/power_network.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/savegame/save_snapshot.h"
#include "domains/creatures/scent_map.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

namespace ccb::domains::game
{

namespace
{

struct dimension_shift_cargo {
    std::vector<npc_ptr> moving_npcs;
    std::vector<item> place_items;
    std::unique_ptr<vehicle> vehicle_ref;
    bool controlling_vehicle = false;
};

bool prepare_source_dimension_for_shift( ccb::sim::WorldRuntime &wr,
        const std::vector<npc *> &npc_travellers,
        const std::vector<item_location> &item_travellers,
        vehicle *const veh,
        dimension_shift_cargo &out )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    Character &player = sw.u;
    overmapbuffer &omb = *wr.overmaps();

    out.moving_npcs.reserve( npc_travellers.size() );
    if( !npc_travellers.empty() ) {
        int traveller_count = npc_travellers.size();
        overmap &old_om = omb.get( project_to<coords::om>( player.pos_abs().xy() ) );
        for( auto it = sw.critter_tracker->active_npc.begin(); it != sw.critter_tracker->active_npc.end();
           ) {
            // skip unloading a traveller
            bool skip = false;
            if( traveller_count > 0 ) {
                for( npc *guy : npc_travellers ) {
                    if( guy->getID() == ( *it )->getID() ) {
                        skip = true;
                        traveller_count--;
                        break;
                    }
                }
            }
            if( !skip ) {
                ( *it )->on_unload();
                it = sw.critter_tracker->active_npc.erase( it );
                sw.critter_tracker->bump_npc_revision();
            } else {
                if( const npc_ptr ptr = old_om.erase_npc( ( *it++ )->getID() ) ) {
                    out.moving_npcs.push_back( ptr );
                }
            }
        }
    } else {
        unload_npcs( wr );
    }

    out.place_items.reserve( item_travellers.size() );
    for( item_location il : item_travellers ) {
        item *it = il.get_item();
        if( it ) {
            out.place_items.push_back( *it );
            il.remove_item();
        }
    }

    for( monster &critter : all_monsters( wr ) ) {
        despawn_monster( wr, critter );
    }
    out.controlling_vehicle = player.body_state().controlling_vehicle;
    if( player.body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here, player.pos_bub() );
    }
    if( veh != nullptr ) {
        out.vehicle_ref = ccb::domains::maps::detach_vehicle( here, veh );
    }
    // Make sure we don't mess up savedata if for some reason maps can't be saved
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ||
        !save_maps( wr ) || !save_dimension_data( wr ) ||
        !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        return false;
    }
    bool saved_memory = false;
    try {
        saved_memory = ccb::domains::character::save_map_memory( player );
    } catch( const std::exception &err ) {
        debugmsg( "Failed to save map memory before dimension travel: %s", err.what() );
    }
    if( !saved_memory ) {
        wr.transient_state().save_loading_failed = true;
        ccb::internal::game_split::sim_world_ref( wr ).uquit = QUIT_NOSAVED;
        return false;
    }
    for( int z = here.min_z(); z <= here.max_z(); z++ ) {
        ccb::domains::maps::clear_vehicle_list( here, z );
    }
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
    return true;
}

} // namespace

bool travel_to_dimension( ccb::sim::WorldRuntime &wr, dimension_id dimension_destination,
                          const std::vector<npc *> &npc_travellers,
                          const std::vector<item_location> &item_travellers,
                          const std::optional<tripoint_bub_ms> item_travellers_location,
                          vehicle *veh )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        ccb::sim::messages::push( &wr, m_warning,
                                  _( "Could not flush pending saves before dimension travel." ) );
        return false;
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_client_mode( wr ) ) {
        return false;
    }
    if( wr.mp_hooks() != nullptr && wr.mp_hooks()->is_hosting( wr ) &&
        wr.mp_hooks()->has_remote_players( wr ) ) {
        ccb::sim::messages::push( ( veh != nullptr ? veh->world() : nullptr ),  m_info,
                                  _( "Close the co-op room before travelling to another dimension." ) );
        return false;
    }
    // Keep the last complete save before this trip writes source maps.  The
    // later safety checkpoint must not replace the player's quickload target.
    ensure_dimension_rollback_snapshot( wr );
    WORLD *cur = wr.current_world();
    if( cur != nullptr &&
        !cur->world_saves.empty() &&
        !save_snapshot::begin_dimension_transition( cur->folder_path() ) ) {
        return false;
    }
    map &here = wr.current_map();
    Character &player = sw.u;
    overmapbuffer &omb = *wr.overmaps();
    dimension_shift_cargo cargo;
    if( !prepare_source_dimension_for_shift( wr, npc_travellers, item_travellers, veh, cargo ) ) {
        return false;
    }
    std::vector<npc_ptr> &moving_npcs = cargo.moving_npcs;
    std::vector<item> &place_items = cargo.place_items;
    std::unique_ptr<vehicle> &vehicle_ref = cargo.vehicle_ref;
    const bool controlling_vehicle = cargo.controlling_vehicle;
    // Inputting an empty string to the text input EOC fails
    // so i'm using 'default' as empty/main dimension
    dimension_id previous_dimension = sw.dimension_prefix;
    sw.dimension_prefix = dimension_destination;
    // Clear the previous dimension before loading the destination's global state.
    omb.clear();
    // Load in data specific to the dimension (like weather)
    load_dimension_data( wr, true );
    if( wr.transient_state().save_loading_failed ) {
        sw.uquit = QUIT_NOSAVED;
        return false;
    }

    // Clear the immediate game area around the player
    wr.submaps()->clear();
    // hack to prevent crashes from temperature checks
    // This returns to false in 'on_turn()' so it should be fine?
    sw.swapping_dimensions = true;
    omb.init_region_layout();
    // load/create new overmap
    overmap &new_om = omb.get( project_to<coords::om>( player.pos_abs().xy() ) );
    // insert travelled NPCs
    for( const npc_ptr &guy : moving_npcs ) {
        new_om.insert_npc( guy );
    }
    // clear map memory from the previous dimension
    ccb::domains::character::clear_map_memory( player );
    // Load map memory in new dimension, if there is any
    ccb::domains::character::load_map_memory( player );
    // Loads submaps and invalidate related caches
    here.load( tripoint_abs_sm( here.get_abs_sub() ), false );

    here.invalidate_visibility_cache();
    bool undo_shift = false;
    if( vehicle_ref ) {
        undo_shift = here.place_vehicle( std::move( vehicle_ref ) );
    }
    // Without this vehicles only load in after walking around a bit
    ccb::domains::maps::reset_vehicles_sm_pos( here );
    if( here.veh_at( player.pos_bub() ).part_with_feature( VPFLAG_BOARDABLE, true ) ) {
        ccb::domains::maps::board_vehicle( here,  player.pos_bub(), &player );
        player.body_state().controlling_vehicle = controlling_vehicle;
    }
    if( !place_items.empty() && !undo_shift ) {
        tripoint_bub_ms item_center = item_travellers_location.value_or( player.pos_bub( here ) );
        for( const item &it : place_items ) {
            here.add_item_or_charges( item_center, it );
        }
    }
    load_npcs( wr );
    // Handle static monsters
    here.spawn_monsters( true, true );
    // updates the weather, if the weather settings are different in the new world
    sw.weather.weather_override = WEATHER_NULL;
    sw.weather.set_nextweather( calendar::now( wr ) );
    update_overmap_seen( wr );
    if( undo_shift ) {
        travel_to_dimension( wr, previous_dimension, npc_travellers, {}, std::nullopt, veh );
        if( !place_items.empty() ) {
            tripoint_bub_ms item_center = item_travellers_location.value_or( player.pos_bub( here ) );
            for( const item &it : place_items ) {
                here.add_item_or_charges( item_center, it );
            }
        }
    }
    mon_info_update( wr );
    sw.dimension_checkpoint_pending = true;
    wr.events()->send<event_type::dimension_travel>( player.getID(), previous_dimension,
            sw.dimension_prefix );
    return true;
}
bool vertical_shift( ccb::sim::WorldRuntime &wr, const int z_after )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    if( !here.inbounds_z( z_after ) ) {
        debugmsg( "Tried to get z-level %d outside allowed range of %d-%d",
                  z_after, here.min_z(), here.max_z() );
        return false;
    }

    sw.scent.reset();

    const int z_before = sw.u.posz();
    ccb::domains::maps::materialize_deferred_around_focus(
        here, tripoint_bub_ms( sw.u.pos_bub( here ).xy(), z_after ), 2, true );
    sw.u.move_to( tripoint_abs_ms( sw.u.pos_abs().xy(), z_after ) );

    // Shift the map itself
    ccb::domains::maps::vertical_shift( here,  z_after );

    vertical_notes( wr, z_before, z_after );

    return z_before != z_after;
}

void vertical_notes( ccb::sim::WorldRuntime &wr, int z_before, int z_after )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    if( z_before == z_after ||
        !options_manager::get_option<bool>( wr.options(), "AUTO_NOTES" ) ||
        !options_manager::get_option<bool>( wr.options(), "AUTO_NOTES_STAIRS" ) ) {
        return;
    }

    if( !here.inbounds_z( z_before ) || !here.inbounds_z( z_after ) ) {
        debugmsg( "game::vertical_notes invalid arguments: z_before == %d, z_after == %d",
                  z_before, z_after );
        return;
    }
    // Figure out where we know there are up/down connectors
    // Fill in all the tiles we know about (e.g. subway stations)
    static const int REVEAL_RADIUS = 40;
    overmapbuffer &omb = *wr.overmaps();
    for( const tripoint_abs_omt &p : points_in_radius( sw.u.pos_abs_omt(), REVEAL_RADIUS ) ) {
        const tripoint_abs_omt cursp_before( p.xy(), z_before );
        const tripoint_abs_omt cursp_after( p.xy(), z_after );

        if( omb.seen( cursp_before ) == om_vision_level::unseen ) {
            continue;
        }
        if( omb.has_note( cursp_after ) ) {
            // Already has a note -> never add an AUTO-note
            continue;
        }
        const oter_id &ter = omb.ter( cursp_before );
        const oter_id &ter2 = omb.ter( cursp_after );
        if( z_after > z_before && ter->has_flag( oter_flags::known_up ) &&
            !ter2->has_flag( oter_flags::known_down ) ) {
            omb.set_seen( cursp_after, om_vision_level::full );
            omb.add_note( cursp_after, string_format( ">:W;%s", _( "AUTO: goes down" ) ) );
        } else if( z_after < z_before && ter->has_flag( oter_flags::known_down ) &&
                   !ter2->has_flag( oter_flags::known_up ) ) {
            omb.set_seen( cursp_after, om_vision_level::full );
            omb.add_note( cursp_after, string_format( "<:W;%s", _( "AUTO: goes up" ) ) );
        }
    }
}

point_rel_sm update_map( ccb::sim::WorldRuntime &wr, Character &p, bool z_level_changed )
{
    point_bub_ms p2( p.pos_bub().xy() );
    return update_map( wr, p2.x(), p2.y(), z_level_changed );
}

} // namespace ccb::domains::game

// Queue background reads of the submap quads just beyond the leading edge of the
// reality bubble in the direction of travel, so the next boundary crossing can
// skip the synchronous disk read. Called after the bubble has already shifted,
// so `here.get_abs_sub()` is the post-shift top-left grid submap.
static void prefetch_leading_edge( const map &here, mapbuffer &mb, const point_rel_sm &shift,
                                   const options_manager *opts )
{
    const int distance = options_manager::get_option<int>( opts, "SUBMAP_PREFETCH_DISTANCE" );
    if( distance <= 0 || shift == point_rel_sm::zero ) {
        return;
    }

    const point_abs_sm base = here.get_abs_sub().xy();
    const int player_z = here.get_abs_sub().z();
    // Bubble center in submap coords, used both for read priority (nearest first)
    // and for locality-based eviction of stale buffered quads.
    const point_abs_sm center = base + point( MAPSIZE / 2, MAPSIZE / 2 );
    const tripoint_abs_omt center_omt =
        project_to<coords::omt>( tripoint_abs_sm{ center, player_z } );

    // Bubble occupies [base, base + MAPSIZE) on each axis. Expand the scan rect
    // outward by `distance` only on the axis/axes we're moving along.
    const int x_lo = base.x() - ( shift.x() < 0 ? distance : 0 );
    const int x_hi = base.x() + MAPSIZE - 1 + ( shift.x() > 0 ? distance : 0 );
    const int y_lo = base.y() - ( shift.y() < 0 ? distance : 0 );
    const int y_hi = base.y() + MAPSIZE - 1 + ( shift.y() > 0 ? distance : 0 );

    // Restrict the z-sweep to the player's own z-level. Measurement showed that
    // sweeping a few levels around the player queued ~92% non-existent quads
    // (empty sky above, unexplored deep underground below): the worker then burned
    // its time on file_exist checks for dead z-levels while the one live leading
    // edge we are about to cross waited behind them in the queue, so the
    // synchronous read still hit on the boundary frame. Horizontal crossings keep
    // the player's z fixed, so queuing only that level lets the worker reach the
    // real edge immediately. Cost: a z-change (stairs) gets no prefetch, but that
    // is rare and one level at a time. Widen this if vertical travel needs it.
    constexpr int Z_RADIUS = 0;
    const int z_lo = std::max( here.min_z(), player_z - Z_RADIUS );
    const int z_hi = std::min( here.max_z(), player_z + Z_RADIUS );

    // Free any previously buffered quads the player has now moved away from, so a
    // turn or reversal doesn't leave a stale frontier pinned in memory and the
    // near edges of the new direction always win the worker's attention.
    // evict_beyond measures distance in OMTs (quad_dist compares OMT coords), so
    // convert the submap-space radius (half-bubble + prefetch distance) to OMTs
    // (1 OMT = 2 submaps), rounding up so we never evict a quad still in range.
    const int evict_dist_sm = MAPSIZE / 2 + distance + 1;
    mb.prefetch_evict_beyond( center_omt, ( evict_dist_sm + 1 ) / 2 );

    // Collect unique OMT quads (2x2 submaps share one .map file) outside the bubble,
    // each tagged with its submap-distance from the player so nearer edges are read
    // first.
    std::map<tripoint_abs_omt, int> quads;
    for( int z = z_lo; z <= z_hi; z++ ) {
        for( int sx = x_lo; sx <= x_hi; sx++ ) {
            for( int sy = y_lo; sy <= y_hi; sy++ ) {
                // Skip submaps already inside the bubble; only prefetch new edges.
                const bool inside_x = sx >= base.x() && sx < base.x() + MAPSIZE;
                const bool inside_y = sy >= base.y() && sy < base.y() + MAPSIZE;
                if( inside_x && inside_y ) {
                    continue;
                }
                const tripoint_abs_omt om =
                    project_to<coords::omt>( tripoint_abs_sm{ sx, sy, z } );
                const int dist = std::max( std::abs( sx - center.x() ),
                                           std::abs( sy - center.y() ) );
                // Keep the smallest distance seen for this quad (a quad spans 2x2
                // submaps, so several submaps map to it).
                const auto it = quads.find( om );
                if( it == quads.end() ) {
                    quads.emplace( om, dist );
                } else if( dist < it->second ) {
                    it->second = dist;
                }
            }
        }
    }

    for( const auto &entry : quads ) {
        mb.prefetch_quad( entry.first, entry.second );
    }

    // TODO: preload_omt() was planned as a thread-pool-based direct
    // deserialisation path but was never implemented in mapbuffer.  The
    // existing submap_prefetcher (prefetch_quad above) already handles
    // background loading via its own dedicated worker thread.
    // cata_thread_pool &pool = get_thread_pool();
    // if( pool.num_workers() > 0 ) {
    //     for( const auto &entry : quads ) {
    //         pool.submit( [omt = entry.first]() {
    //             MAPBUFFER.preload_omt( omt );
    //         } );
    //     }
    // }
}

namespace
{

double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

struct UpdateMapProfiler {
    ccb::sim::WorldRuntime &wr_;
    double slow_ms = slow_turn_threshold_ms();
    std::chrono::steady_clock::time_point started;
    std::chrono::steady_clock::time_point stage_start;
    double shift_ms = 0.0;
    double entities_ms = 0.0;
    double cache_ms = 0.0;
    double spawn_ms = 0.0;
    double om_seen_ms = 0.0;

    explicit UpdateMapProfiler( ccb::sim::WorldRuntime &wr )
        : wr_( wr ), started( std::chrono::steady_clock::now() ) {
        if( slow_ms > 0.0 ) {
            stage_start = started;
        }
    }
    void mark( double &slot ) {
        if( slow_ms > 0.0 ) {
            const auto now = std::chrono::steady_clock::now();
            slot += std::chrono::duration<double, std::milli>( now - stage_start ).count();
            stage_start = now;
        }
    }
    ~UpdateMapProfiler() {
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - started ).count();
        wr_.transient_state().turn_map_shift_gen_ms += total_ms;
        if( slow_ms <= 0.0 || total_ms < slow_ms ) {
            return;
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow update_map_detail: total_ms=" << total_ms
                << " shift_ms=" << shift_ms
                << " entities_ms=" << entities_ms
                << " cache_ms=" << cache_ms
                << " spawn_ms=" << spawn_ms
                << " om_seen_ms=" << om_seen_ms;
    }
};

} // namespace

namespace ccb::domains::game
{

static void shift_map_submaps( ccb::sim::WorldRuntime &wr, map &here,
                               const ccb::sim::session::IMpSessionHooks *const hooks,
                               const point_rel_sm &shift )
{
    if( hooks != nullptr ) {
        hooks->shift_map_with_regions( wr, here, shift.x(), shift.y() );
    } else {
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        const inclusive_rectangle<point_rel_sm> size_1( {-1, -1}, { 1, 1 } );
        point_rel_sm remaining_shift = shift;
        while( remaining_shift != point_rel_sm::zero ) {
            const point_rel_sm this_shift = clamp( remaining_shift, size_1 );
            here.shift( this_shift, nullptr );
            remaining_shift -= this_shift;
        }
    }
    // Asynchronously prefetch the submaps just beyond the leading edge of the
    // reality bubble in the direction we're moving, so a subsequent shift can
    // skip the synchronous disk read. Only already-existing chunks are queued;
    // missing terrain is still generated on the main thread when reached.
    prefetch_leading_edge( here, *wr.submaps(), shift, wr.options() );
}

point_rel_sm update_map( ccb::sim::WorldRuntime &wr, int &x, int &y, bool z_level_changed )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    point_rel_sm shift;

    while( x < HALF_MAPSIZE_X ) {
        x += SEEX;
        shift.x()--;
    }
    while( x >= HALF_MAPSIZE_X + SEEX ) {
        x -= SEEX;
        shift.x()++;
    }
    while( y < HALF_MAPSIZE_Y ) {
        y += SEEY;
        shift.y()--;
    }
    while( y >= HALF_MAPSIZE_Y + SEEY ) {
        y -= SEEY;
        shift.y()++;
    }

    if( shift == point_rel_sm::zero ) {
        // adjust player position
        sw.u.setpos( here, tripoint_bub_ms( x, y, here.get_abs_sub().z() ) );
        if( z_level_changed ) {
            // Update what parts of the world map we can see
            // We may be able to see farther now that the z-level has changed.
            update_overmap_seen( wr );
        }
        // Not actually shifting the submaps, all the stuff below would do nothing
        return point_rel_sm::zero;
    }

    // this handles loading/unloading submaps that have scrolled on or off the viewport
    UpdateMapProfiler prof( wr );
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool has_regions = hooks != nullptr && hooks->has_regions( wr ) && here.is_reality_bubble();
    shift_map_submaps( wr, here, hooks, shift );
    prof.mark( prof.shift_ms );

    // Shift monsters
    shift_monsters( wr, { shift, 0 } );
    const point_rel_ms shift_ms = coords::project_to<coords::ms>( shift );
    ccb::domains::character::shift_destination( sw.u,  -shift_ms );

    // Shift NPCs
    for( auto it = sw.critter_tracker->active_npc.begin(); it != sw.critter_tracker->active_npc.end();
       ) {
        npc &actor = **it;
        if( has_regions ) {
            const tripoint_abs_sm sm_pos = actor.pos_abs_sm();
            if( map *const owner = hooks->loaded_map_at_sm(
                                       wr, here,
                                       ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } ) ) {
                actor.update_ai_map_origin( *owner );
                ++it;
                continue;
            }
        } else {
            actor.shift( shift );
        }
        const tripoint_bub_ms pos = actor.pos_bub( here );

        // TODO: This could probably be replaced by an inbounds check.
        if( pos.x() < 0 || pos.x() >= MAPSIZE_X ||
            pos.y() < 0 || pos.y() >= MAPSIZE_Y ) {
            //Remove the npc from the active list. It remains in the overmap list.
            actor.on_unload();
            it = sw.critter_tracker->active_npc.erase( it );
            sw.critter_tracker->bump_npc_revision();
        } else {
            ++it;
        }
    }

    sw.scent.shift( shift_ms );

    // Also ensure the player is on current z-level
    // m.get_abs_sub().z should later be removed, when there is no longer such a thing
    // as "current z-level"
    sw.u.setpos( here, tripoint_bub_ms( x, y, here.get_abs_sub().z() ) );
    ccb::domains::maps::materialize_deferred_around_focus(
        here, sw.u.pos_bub( here ), 1, false );

    // Only do the loading after all coordinates have been shifted.

    // Check for overmap saved npcs that should now come into view.
    // Put those in the active list.
    load_npcs( wr );
    prof.mark( prof.entities_ms );

    // Make sure map cache is consistent since it may have shifted.
    for( int zlev = here.min_z(); zlev <= here.max_z(); ++zlev ) {
        here.invalidate_map_cache( zlev );
    }
    ccb::domains::maps::build_map_cache( here,  here.get_abs_sub().z() );
    prof.mark( prof.cache_ms );

    // Spawn monsters if appropriate
    // This call will generate new monsters in addition to loading, so it's placed after NPC loading
    if( has_regions ) {
        std::vector<std::reference_wrapper<const map>> region_maps;
        hooks->for_each_active_map( wr, here, [&]( map & view ) {
            region_maps.emplace_back( view );
        } );
        const map_simulation_regions regions( std::move( region_maps ) );
        here.spawn_monsters( false, false, &regions ); // Static monsters
    } else {
        here.spawn_monsters( false, false, nullptr ); // Static monsters
    }
    prof.mark( prof.spawn_ms );

    // Update what parts of the world map we can see
    update_overmap_seen( wr );
    prof.mark( prof.om_seen_ms );

    return shift;
}

void update_overmap_seen( ccb::sim::WorldRuntime &wr )
{
    const ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const tripoint_abs_omt ompos = sw.u.pos_abs_omt();
    const int dist = ccb::domains::character::overmap_modified_sight_range( sw.u,  light_level( wr,
                     sw.u.posz() ) );
    const int dist_squared = dist * dist;
    overmapbuffer &omb = *wr.overmaps();
    // We can always see where we're standing
    omb.set_seen( ompos, om_vision_level::full );
    for( const tripoint_abs_omt &p : points_in_radius( ompos, dist ) ) {
        const point_rel_omt delta = p.xy() - ompos.xy();
        const int h_squared = delta.x() * delta.x() + delta.y() * delta.y();
        if( trigdist && h_squared > dist_squared ) {
            continue;
        }
        if( delta == point_rel_omt() ) {
            // 1. This case is already handled outside of the loop
            // 2. Calculating multiplier would cause division by zero
            continue;
        }
        // If circular distances are enabled, scale overmap distances by the diagonality of the sight line.
        point_rel_omt abs_delta = delta.abs();
        int max_delta = std::max( abs_delta.x(), abs_delta.y() );
        const float multiplier = trigdist ? std::sqrt( h_squared ) / max_delta : 1;
        const std::vector<tripoint_abs_omt> line = line_to( ompos, p );
        float sight_points = dist;
        for( auto it = line.begin();
             it != line.end() && sight_points >= 0; ++it ) {
            const oter_id &ter = omb.ter( *it );
            sight_points -= static_cast<int>( ter->get_see_cost() ) * multiplier;
        }
        if( sight_points < 0 ) {
            continue;
        }
        const auto set_seen = [&omb]( const tripoint_abs_omt & p, om_vision_level level ) {
            tripoint_abs_omt seen( p );
            do {
                omb.set_seen( seen, level );
                --seen.z();
            } while( seen.z() >= 0 );
        };
        int tiles_from = rl_dist( p, ompos );
        if( tiles_from < std::floor( dist / 2 ) ) {
            set_seen( p, om_vision_level::full );
        } else if( tiles_from < dist ) {
            set_seen( p, om_vision_level::details );
        } else if( tiles_from < dist * 2 ) {
            set_seen( p, om_vision_level::outlines );
        } else {
            set_seen( p, om_vision_level::vague );
        }
    }
    north_america::maybe_prefetch_adjacent_overmap( wr, ompos.xy() );
}

void shift_destination_preview( ccb::sim::WorldRuntime &wr, const point_rel_ms &delta )
{
    for( tripoint_bub_ms &p : ccb::internal::game_split::sim_world_ref( wr ).destination_preview ) {
        p += delta.raw(); // TODO: Make += etc. work with corresponding relative coordinates
    }
}

} // namespace ccb::domains::game
