#include "domains/game/game_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_item_handling.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "butchery.h"
#include "calendar.h"
#include "cata_utility.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "flexbuffer_json-inl.h"
#include "game.h"
#include "gates.h"
#include "iexamine.h"
#include "inventory.h"
#include "item_activation.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_disposition.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_search.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "line.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "map_simulation_regions.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "messages.h"
#include "mission.h"
#include "monexamine.h"
#include "mongroup.h"
#include "monster.h"
#include "monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "mtype.h"
#include "npc_lifetime.h"
#include "npctrade.h"
#include "omdata.h"
#include "options.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "power_network.h"
#include "profession.h"
#include "recipe.h"
#include "rng.h"
#include "safe_reference.h"
#include "save_snapshot.h"
#include "scent_map.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "uistate.h"
#include "veh_appliance.h"
#include "veh_type.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "weakpoint.h"
#include "weather.h"
#include "weather_type.h"
#include "worldfactory.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/game/sim_world.h"

bool game::travel_to_dimension( dimension_id dimension_destination,
                                const std::vector<npc *> &npc_travellers,
                                const std::vector<item_location> &item_travellers,
                                const std::optional<tripoint_bub_ms> item_travellers_location,
                                vehicle *veh )
{
    if( runtime().mp_hooks() != nullptr && runtime().mp_hooks()->is_client_mode( runtime() ) ) {
        return false;
    }
    if( runtime().mp_hooks() != nullptr && runtime().mp_hooks()->is_hosting( runtime() ) &&
        runtime().mp_hooks()->has_remote_players( runtime() ) ) {
        ccb::sim::messages::push( ( veh != nullptr ? veh->world() : nullptr ),  m_info,
                                  _( "Close the co-op room before travelling to another dimension." ) );
        return false;
    }
    // Keep the last complete save before this trip writes source maps.  The
    // later safety checkpoint must not replace the player's quickload target.
    ensure_dimension_rollback_snapshot();
    WORLD *cur = runtime().current_world();
    if( cur != nullptr &&
        !cur->world_saves.empty() &&
        !save_snapshot::begin_dimension_transition( cur->folder_path() ) ) {
        return false;
    }
    map &here = runtime().current_map();
    avatar &player = sim_world().u;
    overmapbuffer &omb = *runtime().overmaps();
    std::vector<npc_ptr> moving_npcs;
    moving_npcs.reserve( npc_travellers.size() );
    if( !npc_travellers.empty() ) {
        int traveller_count = npc_travellers.size();
        overmap &old_om = omb.get( project_to<coords::om>( player.pos_abs().xy() ) );
        for( auto it = sim_world().critter_tracker->active_npc.begin(); it != sim_world().critter_tracker->active_npc.end(); ) {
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
                it = sim_world().critter_tracker->active_npc.erase( it );
            } else {
                if( const npc_ptr ptr = old_om.erase_npc( ( *it++ )->getID() ) ) {
                    moving_npcs.push_back( ptr );
                }
            }
        }
    } else {
        unload_npcs();
    }

    std::vector<item> place_items;
    place_items.reserve( item_travellers.size() );
    for( item_location il : item_travellers ) {
        item *it = il.get_item();
        if( it ) {
            place_items.push_back( *it );
            il.remove_item();
        }
    }

    for( monster &critter : all_monsters() ) {
        despawn_monster( critter );
    }
    bool controlling_vehicle = player.body_state().controlling_vehicle;
    if( player.body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here,  player.pos_bub() );
    }
    std::unique_ptr<vehicle> vehicle_ref;
    if( veh != nullptr ) {
        vehicle_ref = ccb::domains::maps::detach_vehicle( here,  veh );
    }
    // Make sure we don't mess up savedata if for some reason maps can't be saved
    if( !save_maps() || !save_dimension_data() ) {
        return false;
    }
    player.save_map_memory();
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
        ccb::domains::maps::clear_vehicle_list( here,  z );
    }
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
    // Inputting an empty string to the text input EOC fails
    // so i'm using 'default' as empty/main dimension
    dimension_id previous_dimension = sim_world().dimension_prefix;
    sim_world().dimension_prefix = dimension_destination;
    // Clear the previous dimension before loading the destination's global state.
    omb.clear();
    // Load in data specific to the dimension (like weather)
    load_dimension_data();

    // Clear the immediate game area around the player
    runtime().submaps()->clear();
    // hack to prevent crashes from temperature checks
    // This returns to false in 'on_turn()' so it should be fine?
    sim_world().swapping_dimensions = true;
    omb.init_region_layout();
    // load/create new overmap
    overmap &new_om = omb.get( project_to<coords::om>( player.pos_abs().xy() ) );
    // insert travelled NPCs
    for( const npc_ptr &guy : moving_npcs ) {
        new_om.insert_npc( guy );
    }
    // clear map memory from the previous dimension
    player.clear_map_memory();
    // Load map memory in new dimension, if there is any
    player.load_map_memory();
    // Loads submaps and invalidate related caches
    here.load( tripoint_abs_sm( here.get_abs_sub() ), false );

    here.invalidate_visibility_cache();
    bool undo_shift = false;
    if( vehicle_ref ) {
        undo_shift = here.place_vehicle( std::move( vehicle_ref ) );
    }
    // Without this vehicles only load in after walking around a bit
    ccb::domains::maps::reset_vehicles_sm_pos( here );
    if( here.veh_at( player.pos_bub() ) ) {
        ccb::domains::maps::board_vehicle( here,  player.pos_bub(), &player );
        player.body_state().controlling_vehicle = controlling_vehicle;
    }
    if( !place_items.empty() && !undo_shift ) {
        tripoint_bub_ms item_center = item_travellers_location.value_or( player.pos_bub( here ) );
        for( const item &it : place_items ) {
            here.add_item_or_charges( item_center, it );
        }
    }
    load_npcs();
    // Handle static monsters
    here.spawn_monsters( true, true );
    // updates the weather, if the weather settings are different in the new world
    sim_world().weather.weather_override = WEATHER_NULL;
    sim_world().weather.set_nextweather( calendar::now( runtime() ) );
    update_overmap_seen();
    if( undo_shift ) {
        travel_to_dimension( previous_dimension, npc_travellers, {}, std::nullopt, veh );
        if( !place_items.empty() ) {
            tripoint_bub_ms item_center = item_travellers_location.value_or( player.pos_bub( here ) );
            for( const item &it : place_items ) {
                here.add_item_or_charges( item_center, it );
            }
        }
    }
    game::mon_info_update();
    sim_world().dimension_checkpoint_pending = true;
    runtime().events()->send<event_type::dimension_travel>( player.getID(), previous_dimension,
            sim_world().dimension_prefix );
    return true;
}
bool game::vertical_shift( const int z_after )
{
    map &here = runtime().current_map();

    if( z_after < -OVERMAP_DEPTH || z_after > OVERMAP_HEIGHT ) {
        debugmsg( "Tried to get z-level %d outside allowed range of %d-%d",
                  z_after, -OVERMAP_DEPTH, OVERMAP_HEIGHT );
        return false;
    }

    sim_world().scent.reset();

    const int z_before = sim_world().u.posz();
    sim_world().u.move_to( tripoint_abs_ms( sim_world().u.pos_abs().xy(), z_after ) );

    // Shift the map itself
    ccb::domains::maps::vertical_shift( here,  z_after );

    vertical_notes( z_before, z_after );

    return z_before != z_after;
}

void game::vertical_notes( int z_before, int z_after )
{
    map &here = runtime().current_map();

    if( z_before == z_after ||
        !options_manager::get_option<bool>( runtime().options(), "AUTO_NOTES" ) ||
        !options_manager::get_option<bool>( runtime().options(), "AUTO_NOTES_STAIRS" ) ) {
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
    overmapbuffer &omb = *runtime().overmaps();
    for( const tripoint_abs_omt &p : points_in_radius( sim_world().u.pos_abs_omt(), REVEAL_RADIUS ) ) {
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

point_rel_sm game::update_map( Character &p, bool z_level_changed )
{
    point_bub_ms p2( p.pos_bub().xy() );
    return update_map( p2.x(), p2.y(), z_level_changed );
}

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
    const int z_lo = std::max( -OVERMAP_DEPTH, player_z - Z_RADIUS );
    const int z_hi = std::min( OVERMAP_HEIGHT, player_z + Z_RADIUS );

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

point_rel_sm game::update_map( int &x, int &y, bool z_level_changed )
{
    map &here = runtime().current_map();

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
        sim_world().u.setpos( here, tripoint_bub_ms( x, y, here.get_abs_sub().z() ) );
        if( z_level_changed ) {
            // Update what parts of the world map we can see
            // We may be able to see farther now that the z-level has changed.
            update_overmap_seen();
        }
        // Not actually shifting the submaps, all the stuff below would do nothing
        return point_rel_sm::zero;
    }

    // this handles loading/unloading submaps that have scrolled on or off the viewport
    const ccb::sim::session::IMpSessionHooks *const hooks = runtime().mp_hooks();
    const bool has_regions = hooks != nullptr && hooks->has_regions( runtime() ) && here.is_reality_bubble();
    if( hooks != nullptr ) {
        hooks->shift_map_with_regions( runtime(), here, shift.x(), shift.y() );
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
    prefetch_leading_edge( here, *runtime().submaps(), shift, runtime().options() );

    // Shift monsters
    shift_monsters( { shift, 0 } );
    const point_rel_ms shift_ms = coords::project_to<coords::ms>( shift );
    ccb::domains::character::shift_destination( sim_world().u,  -shift_ms );

    // Shift NPCs
    for( auto it = sim_world().critter_tracker->active_npc.begin(); it != sim_world().critter_tracker->active_npc.end(); ) {
        npc &actor = **it;
        if( has_regions ) {
            const tripoint_abs_sm sm_pos = actor.pos_abs_sm();
            if( map *const owner = hooks->loaded_map_at_sm(
                    runtime(), here,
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
            it = sim_world().critter_tracker->active_npc.erase( it );
        } else {
            ++it;
        }
    }

    sim_world().scent.shift( shift_ms );

    // Also ensure the player is on current z-level
    // m.get_abs_sub().z should later be removed, when there is no longer such a thing
    // as "current z-level"
    sim_world().u.setpos( here, tripoint_bub_ms( x, y, here.get_abs_sub().z() ) );

    // Only do the loading after all coordinates have been shifted.

    // Check for overmap saved npcs that should now come into view.
    // Put those in the active list.
    load_npcs();

    // Make sure map cache is consistent since it may have shifted.
    for( int zlev = -OVERMAP_DEPTH; zlev <= OVERMAP_HEIGHT; ++zlev ) {
        here.invalidate_map_cache( zlev );
    }
    ccb::domains::maps::build_map_cache( here,  here.get_abs_sub().z() );

    // Spawn monsters if appropriate
    // This call will generate new monsters in addition to loading, so it's placed after NPC loading
    if( has_regions ) {
        std::vector<std::reference_wrapper<const map>> region_maps;
        hooks->for_each_active_map( runtime(), here, [&]( map & view ) {
            region_maps.emplace_back( view );
        } );
        const map_simulation_regions regions( std::move( region_maps ) );
        here.spawn_monsters( false, false, &regions ); // Static monsters
    } else {
        here.spawn_monsters( false, false, nullptr ); // Static monsters
    }

    // Update what parts of the world map we can see
    update_overmap_seen();

    return shift;
}

void game::update_overmap_seen()
{
    const tripoint_abs_omt ompos = sim_world().u.pos_abs_omt();
    const int dist = ccb::domains::character::overmap_modified_sight_range( sim_world().u,  light_level( sim_world().u.posz() ) );
    const int dist_squared = dist * dist;
    overmapbuffer &omb = *runtime().overmaps();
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
}
void game::shift_destination_preview( const point_rel_ms &delta )
{
    for( tripoint_bub_ms &p : destination_preview ) {
        p += delta.raw(); // TODO: Make += etc. work with corresponding relative coordinates
    }
}
