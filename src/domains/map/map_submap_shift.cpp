#include "map_internal.h"
#include <chrono>
#include <cstdlib>
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle.h"
#include "domains/worldgen/north_america_elevation.h"

static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const ter_str_id ter_t_tree_maple_tapped( "t_tree_maple_tapped" );


void ccb::domains::maps::shift_traps( map &map_self,  const point_rel_sm &shift )
{
    // Offset needs to have sign opposite to shift direction
    const tripoint_rel_ms offset( -shift.x() * SEEX, -shift.y() * SEEY, 0 );
    std::set<tripoint_bub_ms> shifted_crops;
    for( const tripoint_bub_ms &p : map_self.indices().crop_locs ) {
        if( map_self.inbounds( p + offset ) ) {
            shifted_crops.insert( p + offset );
        }
    }
    map_self.indices().crop_locs.swap( shifted_crops );
    for( auto iter = map_self.indices().field_furn_locs.begin();
         iter != map_self.indices().field_furn_locs.end(); ) {
        tripoint_bub_ms &pos = *iter;
        pos += offset;
        if( map_self.inbounds( pos ) ) {
            ++iter;
        } else {
            iter = map_self.indices().field_furn_locs.erase( iter );
        }
    }
    for( auto iter = map_self.indices().field_ter_locs.begin();
         iter != map_self.indices().field_ter_locs.end(); ) {
        tripoint_bub_ms &pos = *iter;
        pos += offset;
        if( map_self.inbounds( pos ) ) {
            ++iter;
        } else {
            iter = map_self.indices().field_ter_locs.erase( iter );
        }
    }
    for( auto &traps : map_self.indices().traplocs ) {
        for( auto iter = traps.begin(); iter != traps.end(); ) {
            tripoint_bub_ms &pos = *iter;
            pos += offset;
            if( map_self.inbounds( pos ) ) {
                ++iter;
            } else {
                // Theoretical enhancement: if this is not the last entry of the vector,
                // move the last entry into pos and remove the last entry instead of iter.
                // This would avoid moving all the remaining entries.
                iter = traps.erase( iter );
            }
        }
    }
}


template<int SIZE, int MULTIPLIER>
void shift_bitset_cache( std::bitset<SIZE *SIZE> &cache, const point_rel_sm &s )
{
    // sx shifts by MULTIPLIER rows, sy shifts by MULTIPLIER columns.
    int shift_amount = s.x() * MULTIPLIER + s.y() * SIZE * MULTIPLIER;
    if( shift_amount > 0 ) {
        cache >>= static_cast<size_t>( shift_amount );
    } else if( shift_amount < 0 ) {
        cache <<= static_cast<size_t>( -shift_amount );
    }
    // Shifting in the y direction shifted in 0 values, no no additional clearing is necessary, but
    // a shift in the x direction makes values "wrap" to the next row, and they need to be zeroed.
    if( s.x() == 0 ) {
        return;
    }
    const size_t x_offset = s.x() > 0 ? SIZE - MULTIPLIER : 0;
    for( size_t y = 0; y < SIZE; ++y ) {
        size_t y_offset = y * SIZE;
        for( size_t x = 0; x < MULTIPLIER; ++x ) {
            cache.reset( y_offset + x_offset + x );
        }
    }
}


template void
shift_bitset_cache<MAPSIZE_X, SEEX>( std::bitset<MAPSIZE_X *MAPSIZE_X> &cache,
                                     const point_rel_sm &s );


namespace
{
void reset_caches_for_shift( map &map_self, const int zmin, const int zmax, const point_rel_sm &sp )
{
    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        level_cache *const cache = map_self.get_cache_lazy( gridz );
        if( cache == nullptr ) {
            continue;
        }
        for( vehicle *veh : cache->vehicle_list ) {
            veh->zones_dirty = true;
        }
    }
    ccb::domains::maps::clear_vehicle_level_caches( map_self );
    for( int gridz = zmin; gridz <= zmax; gridz++ ) {
        ccb::domains::maps::clear_vehicle_list( map_self, gridz );
        if( level_cache *const cache = map_self.get_cache_lazy( gridz ) ) {
            shift_bitset_cache<MAPSIZE_X, SEEX>( cache->map_memory_cache_dec, sp );
            shift_bitset_cache<MAPSIZE_X, SEEX>( cache->map_memory_cache_ter, sp );
            shift_bitset_cache<MAPSIZE_X, SEEX>( cache->map_memory_cache_itm, sp );
        }
    }
    map_self.cache_state().bump_memory_dirty_revision();
}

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

struct ShiftProfiler {
    double slow_ms = slow_turn_threshold_ms();
    std::chrono::steady_clock::time_point started;
    std::chrono::steady_clock::time_point stage_start;
    double unload_ms = 0.0;
    double copy_ms = 0.0;
    double loadn_ms = 0.0;
    int loadn_cols = 0;
    double veh_cache_ms = 0.0;
    double actualize_ms = 0.0;
    double reconcile_ms = 0.0;

    ShiftProfiler() {
        if( slow_ms > 0.0 ) {
            started = std::chrono::steady_clock::now();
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
    ~ShiftProfiler() {
        if( slow_ms <= 0.0 ) {
            return;
        }
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - started ).count();
        if( total_ms < slow_ms ) {
            return;
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow shift_detail: total_ms=" << total_ms
                << " unload_ms=" << unload_ms
                << " copy_ms=" << copy_ms
                << " loadn_ms=" << loadn_ms
                << " loadn_cols=" << loadn_cols
                << " veh_cache_ms=" << veh_cache_ms
                << " actualize_ms=" << actualize_ms
                << " reconcile_ms=" << reconcile_ms;
    }
};
bool can_skip_uniform_actualize( const submap &tmpsub )
{
    if( !tmpsub.is_uniform() || !tmpsub.vehicles.empty() ||
        tmpsub.field_count != 0 || !tmpsub.active_items.empty() ) {
        return false;
    }
    const ter_t &ter = tmpsub.get_ter( point_sm_ms::zero ).obj();
    return ter.emissions.empty() && ter.trap == tr_null &&
           !ter.has_flag( ter_furn_flag::TFLAG_HARVESTED ) &&
           ter.id != ter_t_tree_maple_tapped && !ter.terrain_growth;
}
} // namespace

void map::shift( const point_rel_sm &sp, const map_simulation_regions *regions )
{
    if( !grid_view_.zlevels() ) {
        debugmsg( "map::shift called from map that doesn't support Z levels" );
        return;
    }

    // Special case of 0-shift; refresh the map
    if( sp == point_rel_sm::zero ) {
        return; // Skip this?
    }

    if( std::abs( sp.x() ) > 1 || std::abs( sp.y() ) > 1 ) {
        debugmsg( "map::shift called with a shift of more than one submap" );
        return;
    }

    ShiftProfiler prof;
    const tripoint_abs_sm abs = get_abs_sub();
    std::vector<tripoint_rel_sm> loaded_grids;

    const int zmin = min_z();
    const int zmax = max_z();

    const int x_start = sp.x() >= 0 ? 0 : grid_view_.mapsize() - 1;
    const int x_stop = sp.x() >= 0 ? grid_view_.mapsize() : -1;
    const int x_step = sp.x() >= 0 ? 1 : -1;
    const int y_start = sp.y() >= 0 ? 0 : grid_view_.mapsize() - 1;
    const int y_stop = sp.y() >= 0 ? grid_view_.mapsize() : -1;
    const int y_step = sp.y() >= 0 ? 1 : -1;

    // Have to run on_unload before changing the abs_sub for the map.
    // Replica scrolling only changes the visible window.
    const bool replica = ccb::internal::map_split::is_replica_window( *this );
    for( int gridx = x_start; gridx != x_stop; gridx += x_step ) {
        for( int gridy = y_start; gridy != y_stop; gridy += y_step ) {
            if( replica || ( ( !sp.x() || gridx != x_start ) && ( !sp.y() || gridy != y_start ) ) ) {
                continue;
            }
            for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                const tripoint_rel_sm grid( gridx, gridy, gridz );
                if( !regions || !regions->loaded_elsewhere( *this, abs.xy() + grid ) ) {
                    if( regions && get_submap_at_grid( grid ) ) {
                        saven( rebase_bub( grid ) );
                    } else {
                        on_unload( grid );
                    }
                }
            }
        }
    }
    set_abs_sub( abs + sp );

    if( ( !regions || is_reality_bubble() ) && world() != nullptr ) {
        ccb::domains::game::shift_destination_preview( *world(), { -sp.x() * SEEX, -sp.y() * SEEY } );
    }

    ccb::domains::maps::shift_traps( *this,  sp );
    reset_caches_for_shift( *this, zmin, zmax, sp );
    prof.mark( prof.unload_ms );

    for( int gridx = x_start; gridx != x_stop; gridx += x_step ) {
        for( int gridy = y_start; gridy != y_stop; gridy += y_step ) {
            if( gridx + sp.x() != x_stop && gridy + sp.y() != y_stop ) {
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    const tripoint_rel_sm grid( gridx, gridy, gridz );
                    copy_grid( grid, grid + sp );
                    submap *const cur_submap = get_submap_at_grid( grid );
                    if( cur_submap == nullptr ) {
                        debugmsg( "Tried to update vehicle list at %s but the submap is not loaded", grid.to_string() );
                        continue;
                    }
                    ccb::domains::maps::update_vehicle_list( *this,  cur_submap, gridz );
                }
            } else {
                prof.mark( prof.copy_ms );
                loadn( { gridx, gridy }, true, regions );
                ++prof.loadn_cols;
                prof.mark( prof.loadn_ms );
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    loaded_grids.emplace_back( gridx, gridy, gridz );
                }
            }
        }
    }
    prof.mark( prof.copy_ms );

    ccb::domains::maps::rebuild_vehicle_level_caches( *this, /*notify_moved=*/false );
    prof.mark( prof.veh_cache_ms );

    if( !support_cache_dirty.empty() ) {
        std::set<tripoint_bub_ms> old_cache = std::move( support_cache_dirty );
        support_cache_dirty.clear();
        for( const tripoint_bub_ms &pt : old_cache ) {
            support_cache_dirty.insert( pt + point( -sp.x() * SEEX, -sp.y() * SEEY ) );
        }
    }
    // actualize after loading all submaps to prevent errors
    // with entities at the edges
    for( tripoint_rel_sm loaded_grid : loaded_grids ) {
        actualize( loaded_grid, regions );
    }
    prof.mark( prof.actualize_ms );
    if( !replica && !loaded_grids.empty() ) {
        // A shift walks the bubble it now has, so the crafts it scrolled away from are
        // not seen and must keep the claims their leases still cover. Only newly scrolled-in
        // submaps need reconciliation during shifts.
        ccb::internal::map_split::reconcile_loaded_submaps( *this, loaded_grids );
    }
    prof.mark( prof.reconcile_ms );
}


void ccb::domains::maps::vertical_shift( map &map_self,  const int newz )
{
    if( !map_self.supports_zlevels() ) {
        debugmsg( "Called map::vertical_shift in a non-z-level world" );
        return;
    }

    if( newz < map_self.min_z() || newz > map_self.max_z() ) {
        debugmsg( "Tried to get z-level %d outside allowed range of %d-%d",
                  newz, map_self.min_z(), map_self.max_z() );
        return;
    }

    tripoint_abs_sm trp = map_self.get_abs_sub();
    map_self.set_abs_sub( tripoint_abs_sm( trp.xy(), newz ) );

    // TODO: Remove the function when it's safe
}


void map::index_submap_location( const submap &sm, const point_sm_ms &local,
                                 const tripoint_bub_ms &p )
{
    const ter_t &ter = sm.get_ter( local ).obj();
    const furn_t &furn = *sm.get_furn( local );
    if( !furn.emissions.empty() ) {
        indices_.field_furn_locs.push_back( p );
    }
    if( furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        indices_.crop_locs.insert( p );
    }
    if( !ter.emissions.empty() ) {
        indices_.field_ter_locs.push_back( p );
    }
    const trap_id tr = ter.trap == tr_null ? sm.get_trap( local ) : ter.trap;
    if( tr != tr_null ) {
        indices_.traplocs[tr.to_i()].push_back( p );
    }
}


void map::actualize( const tripoint_rel_sm &grid, const map_simulation_regions *regions )
{
    submap *const tmpsub = get_submap_at_grid( grid );
    if( tmpsub == nullptr ) {
        debugmsg( "Actualize called on null submap (%d,%d,%d)", grid.x(), grid.y(), grid.z() );
        return;
    }
    const bool already_active = regions && regions->loaded_elsewhere( *this, abs_sub.xy() + grid );
    const tripoint_bub_ms origin = rebase_bub( project_to<coords::ms>( grid ) );
    if( already_active || ccb::internal::map_split::is_replica_window( *this ) ) {
        if( ( tmpsub->get_actualize_feature_mask() & ccb::domains::maps::SMF_INDEX_LOCATION_MASK ) == 0 ) {
            return;
        }
        // Only the authoritative simulation owner catches up a submap.
        for( int x = 0; x < SEEX; ++x ) {
            for( int y = 0; y < SEEY; ++y ) {
                const point_sm_ms local( x, y );
                index_submap_location( *tmpsub, local, origin + local.raw() );
            }
        }
        return;
    }

    if( can_skip_uniform_actualize( *tmpsub ) ) {
        tmpsub->last_touched = calendar::now( world() );
        return;
    }

    for( const std::unique_ptr<vehicle> &veh : tmpsub->vehicles ) {
        if( !veh->actualize_overflow_checked ) {
            // spill out items too large, MIGRATION pockets etc from vehicle parts
            bool any_checked = false;
            for( const vpart_reference &vp : veh->get_all_parts() ) {
                const item &base_const = vp.part().get_base();
                if( !base_const.get_contents().empty() ||
                    base_const.get_contents().has_pocket_type( pocket_type::MIGRATION ) ) {
                    ccb::domains::items::overflow(
                        const_cast<item &>( base_const ), *this, vp.pos_bub( *this ) );
                    any_checked = true;
                }
            }
            if( any_checked || veh->insides_dirty || veh->relative_parts.empty() ) {
                veh->refresh();
            }
            veh->actualize_overflow_checked = true;
        }
    }

    const time_duration time_since_last_actualize = calendar::now( world() ) - tmpsub->last_touched;
    const bool do_funnels = grid.z() >= 0;

    // check spoiled stuff, and fill up funnels while we're at it
    if( !tmpsub->vehicles.empty() ) {
        ccb::domains::maps::process_items_in_vehicles( *this, *tmpsub, true );
    }
    if( !tmpsub->active_items.empty() ) {
        ccb::domains::maps::process_items_in_submap( *this, *tmpsub, grid, true );
    }
    if( world() != nullptr && ( !tmpsub->vehicles.empty() || !tmpsub->active_items.empty() ) ) {
        explosion_handler::process_explosions( *world() );
    }
    const bool has_elapsed = time_since_last_actualize > 0_turns;
    const bool has_fields = tmpsub->field_count > 0;
    const std::uint16_t feature_mask = tmpsub->get_actualize_feature_mask();
    if( ( feature_mask & ccb::domains::maps::SMF_ACTUALIZE_TILE_SCAN_MASK ) != 0 ||
        ( has_elapsed && has_fields ) ) {
        for( int x = 0; x < SEEX; x++ ) {
            for( int y = 0; y < SEEY; y++ ) {
                const point_sm_ms local( x, y );
                const tripoint_bub_ms pnt = origin + local.raw();
                const ter_id tid = tmpsub->get_ter( local );
                const ter_t &ter = tid.obj();
                const furn_id fid = tmpsub->get_furn( local );
                const furn_t &furn = *fid;
                if( ( furn.actualize_feature_mask & ccb::domains::maps::SMF_FURN_SMOKING_RACK ) != 0 ) {
                    smoking_rack::reconcile( *this, pnt );
                }
                index_submap_location( *tmpsub, local, pnt );
                if( do_funnels && ( ter.trap != tr_null || tmpsub->get_trap( local ) != tr_null ) ) {
                    ccb::domains::maps::fill_funnels( *this,  pnt, tmpsub->last_touched );
                }
                if( furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
                    ccb::domains::maps::grow_plant( *this,  pnt );
                }
                if( ter.terrain_growth ) {
                    ccb::domains::maps::grow_terrain_plant( *this,  pnt );
                }
                if( ter.has_flag( ter_furn_flag::TFLAG_HARVESTED ) ) {
                    ccb::domains::maps::restock_fruits( *this,  pnt, time_since_last_actualize );
                }
                if( has_elapsed && tid == ter_t_tree_maple_tapped ) {
                    ccb::domains::maps::produce_sap( *this,  pnt, time_since_last_actualize );
                }
                if( has_elapsed && tmpsub->get_radiation( local ) > 0 ) {
                    ccb::domains::maps::rad_scorch( *this,  pnt, time_since_last_actualize );
                }
                if( has_elapsed && has_fields &&
                    std::as_const( *tmpsub ).get_field( local ).field_count() > 0 ) {
                    ccb::domains::maps::decay_cosmetic_fields( *this,  pnt, time_since_last_actualize );
                }
            }
        }
    }

    // the last time we touched the submap, is right now.
    tmpsub->last_touched = calendar::now( world() );
}


void ccb::domains::maps::add_tree_tops( map &map_self,  const tripoint_rel_sm &grid )
{
    if( !map_self.supports_zlevels() ) {
        // Can't add things on the level above when the map doesn't contain that level.
        return;
    }

    submap *const sub_here = map_self.get_submap_at_grid( grid );
    if( sub_here == nullptr ) {
        debugmsg( "Tried to add tree tops on null submap on %d,%d,%d",
                  grid.x(), grid.y(), grid.z() );
        return;
    }

    const bool check_tree_tops = grid.z() > map_self.min_z();
    // A resident window edge is not the bottom of the world. In particular,
    // looking upwards must not seal the air at its new lower edge with rock.
    if( !check_tree_tops && ( map_self.z_origin() != 0 ||
                              north_america::elevation_active( map_self.world() ) ) ) {
        return;
    }

    submap *const sub_below = check_tree_tops ? map_self.get_submap_at_grid(
                                  grid + tripoint_rel_sm::below ) :
                              nullptr;

    if( check_tree_tops && sub_below == nullptr ) {
        debugmsg( "Tried to add tree tops to sm at %d,%d,%d, but sm below doesn't exist",
                  grid.x(), grid.y(), grid.z() );
        return;
    }

    if( sub_here->is_deferred_mapgen() || ( check_tree_tops && sub_below->is_deferred_mapgen() ) ) {
        return;
    }

    if( sub_here->is_uniform() ) {
        const ter_id &ter_here = sub_here->get_ter( point_sm_ms::zero );
        if( !ter_here.id()->has_flag( "EMPTY_SPACE" ) ) {
            return;
        }
        if( check_tree_tops && sub_below->is_uniform() ) {
            const ter_t &ter_below = sub_below->get_ter( point_sm_ms::zero ).obj();
            const bool has_tree_roof = ter_below.has_flag( "TREE" ) && ter_below.roof;
            const bool has_ug_roof = ter_here.id() == ter_t_open_air &&
                                     ter_below.has_flag( "NATURAL_UNDERGROUND" );
            if( !has_tree_roof && !has_ug_roof ) {
                return;
            }
        }
    }

    for( int x = 0; x < SEEX; x++ ) {
        for( int y = 0; y < SEEY; y++ ) {
            const ter_id &ter_here = sub_here->get_ter( { x, y } );

            if( !ter_here.id()->has_flag( "EMPTY_SPACE" ) ) {
                continue;
            }

            if( !check_tree_tops ) {
                // Make sure we don't have empty space at lowest z-level
                sub_here->set_ter( { x, y }, ter_t_rock_floor );
                continue;
            }

            const ter_t &ter_below = sub_below->get_ter( { x, y } ).obj();
            if( ter_below.has_flag( "TREE" ) && ter_below.roof ) {
                sub_here->set_ter( { x, y }, ter_below.roof.id() );
            } else
                // This code is needed to handle bashing during mapgen, because the Z level below
                // hasn't yet been generated when the bashing occurs.
                if( ter_here.id() == ter_t_open_air ) {
                    if( ter_below.has_flag( "NATURAL_UNDERGROUND" ) ) {
                        sub_here->set_ter( {x, y}, ter_below.roof );
                    }
                }
        }
    }
}


void map::on_unload( const tripoint_rel_sm &loc )
{
    // Look up the existing map data summary entry, if it's already dynamic we don't
    // need to check all the submaps, just update it.
    tripoint_abs_sm submap_abs_origin = get_abs_sub().xy() + loc;
    tripoint_abs_omt omt_abs_origin;
    point_omt_sm offset_within_omt;
    std::tie( omt_abs_origin, offset_within_omt ) = project_remain<coords::omt>( submap_abs_origin );
    // uuuugh this should be const?
    if( world() == nullptr || world()->overmaps() == nullptr ) {
        return;
    }
    overmapbuffer &omb = *world()->overmaps();
    std::shared_ptr<const map_data_summary> const_summary = omb.get_omt_summary( omt_abs_origin );
    if( !const_summary ) {
        return;
    }
    bool adjusted = !const_summary->placeholder;


    if( !adjusted ) {
        const tripoint_rel_sm sm_origin = project_to<coords::sm>( omt_abs_origin ) -
                                          get_abs_sub().xy();
        std::vector<point_rel_sm> offsets;
        offsets.reserve( 4 );
        offsets.push_back( point_rel_sm::zero );
        offsets.push_back( point_rel_sm::south );
        offsets.push_back( point_rel_sm::east );
        offsets.push_back( point_rel_sm::south_east );
        for( const point_rel_sm &offset : offsets ) {
            tripoint_rel_sm submap_offset = sm_origin + offset;
            // Is there a better option than this manual check?
            if( submap_offset.x() < 0 || submap_offset.x() >= grid_view_.mapsize() ||
                submap_offset.y() < 0 || submap_offset.y() >= grid_view_.mapsize() ||
                submap_offset.z() < min_z() || submap_offset.z() > max_z() ) {
                continue;
            }
            // Handle null submap ptr, it can definitely happen and we just ignore it.
            if( submap *sm = get_submap_at_grid( submap_offset ); sm && sm->player_adjusted_map ) {
                adjusted = true;
                break;
            }

        }
    }
    // Update just the quadrant of the map_data_summary matching the current submap.
    if( adjusted ) {
        // Just the passable data for now, in future might want to copy the whole thing.
        // TODO: The interface here should be "retrieve writable summary" that handles returning a
        // new summary if the existing one is a placeholder.
        std::shared_ptr<map_data_summary> new_summary = std::make_shared<map_data_summary>
                ( const_summary->passable );
        tripoint_bub_ms submap_origin = get_bub( project_to<coords::ms>( submap_abs_origin ) );
        point summary_origin = offset_within_omt.raw();
        for( point cursor; cursor.y < 12; cursor.y++ ) {
            int y_component = summary_origin.y * 12 + cursor.y;
            for( cursor.x = 0; cursor.x < 12; cursor.x++ ) {
                int x_component = summary_origin.x * 12 + cursor.x;
                bool passable_value = passable( submap_origin + cursor );
                new_summary->passable.set( ( y_component * 24 ) + x_component, passable_value );
            }
        }
        // TODO: minimize copying?
        omb.set_passable( omt_abs_origin, new_summary->passable );
    }
}


void map::copy_grid( const tripoint_rel_sm &to, const tripoint_rel_sm &from )
{
    submap *smap = get_submap_at_grid( from );
    if( smap == nullptr ) {
        debugmsg( "Tried to copy grid from (%d,%d,%d) but the submap is not loaded", from.x(), from.y(),
                  from.z() );
        return;
    }
    setsubmap( get_nonant( to ), smap );
    for( auto &it : smap->vehicles ) {
        it->sm_pos = abs_sub.xy() + to;
    }
}
