#include "map_internal.h"
#include "domains/map/tinymap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/game/world_ops.h"

static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock( "t_rock" );

// Map stack methods.
map_stack::iterator map_stack::erase( map_stack::const_iterator it )
{
    return myorigin->i_rem( location, it );
}


void map_stack::insert( map &, const item &newitem )
{
    myorigin->add_item_or_charges( location, newitem );
}


void map_stack::insert( const item &newitem )
{
    myorigin->add_item_or_charges( location, newitem );
}


units::volume map_stack::max_volume() const
{
    if( !myorigin->inbounds( location ) ) {
        return 0_ml;
    } else if( myorigin->has_furn( location ) ) {
        return myorigin->furn( location ).obj().max_volume;
    }
    return myorigin->ter( location ).obj().max_volume;
}


// Map class methods.

map::map( int mapsize, bool zlev ) :
    grid_view_( mapsize, zlev, -OVERMAP_DEPTH, OVERMAP_HEIGHT, SEEX, SEEY )
{
    dbg( D_INFO ) << "map::map(): my_MAPSIZE: " << grid_view_.mapsize()
                  << " z-levels enabled:" << grid_view_.zlevels();
    indices_.traplocs.resize( trap::count() );
}


map::~map()
{
    cache_state_.context_lifetime_.reset();
    ccb::sim::WorldRuntime *const rt = world();
    if( ( ( cache_state_._main_requires_cleanup && !cache_state_._main_cleanup_override ) ||
          ( cache_state_._main_cleanup_override && *cache_state_._main_cleanup_override ) ) &&
        rt != nullptr && rt->primary_map() != nullptr ) {
        map &bubble = bubble_map();

        ccb::domains::maps::reset_vehicles_sm_pos( bubble );
        ccb::domains::maps::rebuild_vehicle_level_caches( bubble );
        ccb::domains::game::load_npcs( *rt );
    }
}

// NOLINTNEXTLINE(performance-noexcept-move-constructor)
map::map( map && ) = default;

// NOLINTNEXTLINE(performance-noexcept-move-constructor)
map &map::operator=( map && ) = default;


namespace
{
struct cache_pool_state {
    ccb::sim::OpaqueMutex mutex;
    std::list<std::unique_ptr<level_cache>> free_caches;
};

cache_pool_state &cache_pool()
{
    static cache_pool_state *const instance = new cache_pool_state();
    return *instance;
}

template<typename WalkFn>
void reconcile_grid_submap_items( map &m, const int mapsize,
                                  const int zmin, const int zmax, WalkFn &&walk_recursive )
{
    for( int gridx = 0; gridx < mapsize; gridx++ ) {
        for( int gridy = 0; gridy < mapsize; gridy++ ) {
            for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                submap *const sm = m.get_submap_at_grid( tripoint_rel_sm{ gridx, gridy, gridz } );
                if( sm == nullptr || sm->is_uniform() ) {
                    continue;
                }
                for( int sx = 0; sx < SEEX; ++sx ) {
                    for( int sy = 0; sy < SEEY; ++sy ) {
                        for( item &it : sm->get_items( { sx, sy } ) ) {
                            const tripoint_bub_ms p( sx + gridx * SEEX,
                                                     sy + gridy * SEEY, gridz );
                            item_location loc( map_cursor( m, m.get_abs( p ) ), &it );
                            walk_recursive( walk_recursive, loc );
                        }
                    }
                }
            }
        }
    }
}

void cleanup_loaded_submap_vehicles(
    map &m, submap &sm, const tripoint_abs_sm &abs_sub, const point_bub_sm &grid,
    const int z, const bool main_inbounds, bool &main_requires_cleanup )
{
    auto &veh_vec = sm.vehicles;
    for( auto iter = veh_vec.begin(); iter != veh_vec.end(); ) {
        vehicle *veh = iter->get();
        if( veh->part_count() > 0 ) {
            veh->sm_pos = abs_sub.xy() + tripoint_rel_sm{ rebase_rel( grid ), z };
            veh->bind_world( m.world() );
            ++iter;
            if( main_inbounds ) {
                main_requires_cleanup = true;
            }
        } else {
            if( veh->tracking_on ) {
                m.overmaps().remove_vehicle( veh );
            }
            m.dirty_vehicle_list.erase( veh );
            iter = veh_vec.erase( iter );
        }
    }
}
} // namespace

namespace ccb::domains::maps
{
struct MapOobScratch {
    cata::colony<item> items;
    field fld;
    std::unique_ptr<submap> sm;
    std::unique_ptr<level_cache> cache;
};
} // namespace ccb::domains::maps

ccb::domains::maps::MapCacheState::MapCacheState() = default;
ccb::domains::maps::MapCacheState::~MapCacheState() = default;
ccb::domains::maps::MapCacheState::MapCacheState( MapCacheState && ) noexcept = default;
ccb::domains::maps::MapCacheState &ccb::domains::maps::MapCacheState::operator=(
    MapCacheState && ) noexcept = default;

void ccb::domains::maps::MapCacheState::level_cache_free::operator()( level_cache *cache ) const
{
    ccb::sim::OpaqueLock lock( cache_pool().mutex );
    cache_pool().free_caches.emplace_back( cache );
}

std::unique_ptr<level_cache, ccb::domains::maps::MapCacheState::level_cache_free>
ccb::domains::maps::MapCacheState::alloc_cache()
{
    std::unique_ptr<level_cache, level_cache_free> cache;
    {
        ccb::sim::OpaqueLock lock( cache_pool().mutex );
        if( !cache_pool().free_caches.empty() ) {
            cache.reset( cache_pool().free_caches.front().release() );
            cache_pool().free_caches.pop_front();
        }
    }
    if( cache ) {
        cache->clear();
    } else {
        cache.reset( new level_cache{} );
    }
    return cache;
}

cata::colony<item> &ccb::domains::maps::MapCacheState::oob_items() const
{
    if( !oob_scratch_ ) {
        oob_scratch_ = std::make_unique<MapOobScratch>();
    }
    oob_scratch_->items.clear();
    return oob_scratch_->items;
}

field &ccb::domains::maps::MapCacheState::oob_field() const
{
    if( !oob_scratch_ ) {
        oob_scratch_ = std::make_unique<MapOobScratch>();
    }
    oob_scratch_->fld = field();
    return oob_scratch_->fld;
}

submap &ccb::domains::maps::MapCacheState::oob_submap() const
{
    if( !oob_scratch_ ) {
        oob_scratch_ = std::make_unique<MapOobScratch>();
    }
    if( !oob_scratch_->sm || !oob_scratch_->sm->is_uniform() ) {
        oob_scratch_->sm = std::make_unique<submap>();
    }
    return *oob_scratch_->sm;
}

level_cache &ccb::domains::maps::MapCacheState::oob_cache() const
{
    if( !oob_scratch_ ) {
        oob_scratch_ = std::make_unique<MapOobScratch>();
    }
    if( !oob_scratch_->cache ) {
        oob_scratch_->cache = std::make_unique<level_cache>();
    } else {
        oob_scratch_->cache->clear();
    }
    return *oob_scratch_->cache;
}


void map::save( const map_simulation_regions *regions )
{
    const int bottom = grid_view_.zlevels() ? min_z() : abs_sub.z();
    const int top = grid_view_.zlevels() ? max_z() : abs_sub.z();
    for( int gridx = 0; gridx < grid_view_.mapsize(); ++gridx ) {
        for( int gridy = 0; gridy < grid_view_.mapsize(); ++gridy ) {
            for( int gridz = bottom; gridz <= top; ++gridz ) {
                const tripoint_abs_sm absolute = abs_sub.xy() + tripoint_rel_sm( gridx, gridy, gridz );
                if( !regions || regions->owns( *this, absolute ) ) {
                    saven( { gridx, gridy, gridz } );
                }
            }
        }
    }
}


void map::load( const tripoint_abs_sm &w, const bool update_vehicle,
                const bool pump_events, const map_simulation_regions *regions,
                const std::optional<int> z_origin_override )
{
    cache_state_.context_lifetime_.reset();
    cache_state_.viewpoint_.reset();
    cache_state_.previous_visibility_observer.reset();
    invalidate_visibility_cache();
    // It used to be unsafe to load a map that overlaps with the primary map;
    // Show an info line in tests to help track new errors
    if( test_mode && world() != nullptr && world()->active_map_context() != nullptr ) {
        map &main_map = world()->current_map();
        if( this != &main_map && main_map.inbounds( project_to<coords::ms>( w ) ) ) {
            DebugLog( D_INFO, DC_ALL )
                    << "loading non-main map at " << w.to_string()
                    << " which overlaps with main map (abs_sub = " << main_map.abs_sub.to_string() << ")";
        }
    }
    for( auto &traps : indices_.traplocs ) {
        traps.clear();
    }
    indices_.field_furn_locs.clear();
    indices_.field_ter_locs.clear();
    indices_.crop_locs.clear();
    support_cache_dirty.clear();
    indices_.submaps_with_active_items.clear();
    indices_.submaps_with_active_items_dirty.clear();
    const int next_origin = ccb::domains::maps::altitude_window::resolve_next_origin(
                                world(), w, z_origin_override );
    if( cache_state_.vertical_origin != next_origin ) {
        cache_state_.skew_vision_cache.clear();
        cache_state_.skew_vision_wo_fields_cache.clear();
        for( auto &cache : cache_state_.caches ) {
            cache.reset();
        }
        for( auto &cache : cache_state_.pathfinding_caches ) {
            cache->dirty = true;
        }
        cache_state_.max_populated_zlev.reset();
        cache_state_.vertical_origin = next_origin;
        grid_view_ = ccb::sim::SubmapGridView<submap>(
                         grid_view_.mapsize(), grid_view_.zlevels(),
                         min_z(), max_z(), SEEX, SEEY );
    }
    set_abs_sub( w );
    std::fill( grid_view_.raw_grid().begin(), grid_view_.raw_grid().end(), nullptr );
    ccb::domains::maps::clear_vehicle_level_caches( *this );
    for( int z = min_z(); z <= max_z(); ++z ) {
        ccb::domains::maps::clear_vehicle_list( *this,  z );
    }
    for( int gridx = 0; gridx < grid_view_.mapsize(); gridx++ ) {
        for( int gridy = 0; gridy < grid_view_.mapsize(); gridy++ ) {
            loadn( { gridx, gridy }, update_vehicle, regions );
            if( pump_events ) {
                ccb::sim::session::pump_input_events();
            }
        }
    }
    ccb::domains::maps::rebuild_vehicle_level_caches( *this );

    if( !explosion_handler::explosion_processing_active( world() ) ) {
        // actualize after loading all submaps to prevent errors
        // with entities at the edges
        for( int gridx = 0; gridx < grid_view_.mapsize(); gridx++ ) {
            for( int gridy = 0; gridy < grid_view_.mapsize(); gridy++ ) {
                const int zmin = grid_view_.zlevels() ? min_z() : abs_sub.z();
                const int zmax = grid_view_.zlevels() ? max_z() : abs_sub.z();
                for( int gridz = zmin; gridz <= zmax; gridz++ ) {
                    actualize( { gridx, gridy, gridz }, regions );
                    if( pump_events ) {
                        ccb::sim::session::pump_input_events();
                    }
                }
            }
        }
    }

    // A view load cannot clear claims made in other active maps.
    if( !ccb::internal::map_split::is_replica_window( *this ) ) {
        const bool is_main_map = world() != nullptr && world()->active_map_context() != nullptr &&
                                 this == &world()->current_map();
        reconcile_loaded_items( !regions && is_main_map
                                ? reconcile_scope::full_rebuild
                                : reconcile_scope::additive );
    }
}


namespace
{
void reconcile_loaded_craft_location( item_location &loc,
                                      ccb::sim::WorldRuntime *const wr,
                                      craft_reservation_index *const index,
                                      std::vector<int64_t> &seen )
{
    item *const it = loc.get_item();
    if( it == nullptr || !it->is_craft() ) {
        return;
    }
    // On the token as well as the live step: the stale branch keeps the token and
    // clears passive_started_at, and that record still needs cleaning.
    const bool live = ccb::domains::items::get_passive_started_at( *it ) !=
                      calendar::before_time_starts;
    const int64_t token = ccb::domains::items::peek_reservation_owner_token( *it );
    if( !live && token == 0 ) {
        return;
    }
    // A pre-feature save was stamped before reservations existed, so nothing
    // would ever call acquisition and the step would run unreserved to
    // completion.  The wakeup rebuild below picks up the cursor set here.
    if( live && token == 0 &&
        ccb::domains::items::get_env_check_at( *it ) == calendar::before_time_starts ) {
        ccb::domains::items::set_env_check_at( *it, calendar::now( wr ) );
    }
    if( index != nullptr ) {
        index->rebuild_for_craft( loc );
    }
    const int64_t updated_token = ccb::domains::items::peek_reservation_owner_token( *it );
    if( updated_token != 0 ) {
        seen.push_back( updated_token );
    }
}

bool omt_submaps_complete( mapbuffer &mb, const tripoint_abs_sm &grid_sm_base )
{
    // It might be possible to just check the (0, 0) submap as we should never have
    // a case where only one submap is missing from an OMT level.
    for( int gridx = 0; gridx <= 1; gridx++ ) {
        for( int gridy = 0; gridy <= 1; gridy++ ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
                const tripoint grid_pos( gridx, gridy, gridz );
                if( !mb.submap_exists( grid_sm_base.xy() + grid_pos ) ) {
                    return false;
                }
            }
        }
    }
    return true;
}

void apply_loaded_submap_phase_changes( map &here, const tripoint_abs_sm &pos_sm )
{
    if( here.world() == nullptr || here.world()->weather() == nullptr ) {
        return;
    }
    const weather_generator &wgen = here.world()->weather()->get_cur_weather_gen();
    const tripoint_abs_ms sm_abs_ms = project_to<coords::ms>( pos_sm );
    const tripoint_bub_ms sm_origin = here.get_bub( sm_abs_ms );
    for( int sx = 0; sx < SEEX; ++sx ) {
        for( int sy = 0; sy < SEEX; ++sy ) {
            ccb::domains::maps::temp_based_phase_change_at( here, sm_origin + point( sx, sy ), wgen );
        }
    }
}
} // namespace

void map::reconcile_loaded_items( const reconcile_scope scope )
{
    item_wakeup_manager *const wakeups = world() != nullptr ? world()->item_wakeups() : nullptr;
    craft_reservation_index *const index = world() != nullptr ? &get_craft_reservations( *world() )
                                           : nullptr;
    if( scope == reconcile_scope::full_rebuild && index != nullptr ) {
        index->clear();
    }

    std::vector<int64_t> seen;
    ccb::sim::WorldRuntime *const wr = world();
    auto reconcile_one = [wr, wakeups, index, &seen]( item_location loc ) {
        if( loc.get_item() == nullptr ) {
            return;
        }
        reconcile_loaded_craft_location( loc, wr, index, seen );
        if( wakeups != nullptr ) {
            wakeups->rebuild_for_item( loc );
        }
    };

    auto walk_recursive = [&reconcile_one]( auto & self, item_location loc ) -> void {
        if( !loc || loc.get_item() == nullptr )
        {
            return;
        }
        reconcile_one( loc );
        for( item *child : loc.get_item()->all_items_top() )
        {
            self( self, item_location( loc, child ) );
        }
    };

    // Submaps rather than tiles, and the z range guarded by zlevels: get_nonant drops the z
    // index on a map that does not support z levels, so every level would alias the one the
    // map holds and the walk would repeat itself once per level.
    const int zmin = grid_view_.zlevels() ? min_z() : abs_sub.z();
    const int zmax = grid_view_.zlevels() ? max_z() : abs_sub.z();
    reconcile_grid_submap_items( *this, grid_view_.mapsize(), zmin, zmax, walk_recursive );

    // Every part that holds items, not only the cargo part a tile resolves to, or a second
    // cargo part at the same mount is never walked.
    for( wrapped_vehicle &wv : get_vehicles() ) {
        if( wv.v == nullptr ) {
            continue;
        }
        for( const vpart_reference &vpr : wv.v->get_all_parts() ) {
            vehicle_part &vp = wv.v->part( vpr.part_index() );
            for( item &it : wv.v->get_items( vp ) ) {
                item_location loc( vehicle_cursor( *wv.v, vpr.part_index() ), &it );
                walk_recursive( walk_recursive, loc );
            }
        }
    }

    auto walk_character = [&reconcile_one]( Character & c ) {
        // all_items_loc() is already recursive; reconcile per location directly.
        for( item_location &loc : c.all_items_loc() ) {
            if( loc && loc.get_item() != nullptr ) {
                reconcile_one( loc );
            }
        }
    };
    if( world() != nullptr ) {
        if( Character *const u = world()->primary_avatar() ) {
            walk_character( *u );
        }
        if( creature_tracker *const creatures = world()->creatures() ) {
            for( npc &n : creatures->all_npcs() ) {
                walk_character( n );
            }
        }
    }

    // Crafts this pass did not walk are left alone: the index retains earlier entries.
    for( const int64_t token : seen ) {
        const craft_reservation_index::record *rec = index->find( token );
        if( rec != nullptr && rec->empty() ) {
            index->erase( token );
        }
    }
}


// saven saves a single nonant.  worldx and worldy are used for the file
// name and specifies where in the world this nonant is.  gridx and gridy are
// the offset from the top left nonant:
// 0,0 1,0 2,0
// 0,1 1,1 2,1
// 0,2 1,2 2,2
// (worldx,worldy,worldz) denotes the absolute coordinate of the submap
// in grid[0].
void map::saven( const tripoint_bub_sm &grid )
{
    dbg( D_INFO ) << "map::saven(worldx[" << abs_sub.x() << "], worldy[" << abs_sub.y()
                  << "], worldz[" << abs_sub.z()
                  << "], gridx[" << grid.x() << "], gridy[" << grid.y() << "], gridz[" << grid.z() << "])";
    const int gridn = get_nonant( rebase_rel( grid ) );
    submap *submap_to_save = getsubmap( gridn );
    if( submap_to_save == nullptr ) {
        debugmsg( "Tried to save submap node (%d) but it's not loaded", gridn );
        return;
    }

    tripoint_rel_sm relative_origin = rebase_rel( grid );
    on_unload( relative_origin );
    const tripoint_abs_sm abs = abs_sub.xy() + relative_origin;

    if( !grid_view_.zlevels() && grid.z() != abs_sub.z() ) {
        debugmsg( "Tried to save submap (%d,%d,%d) as (%d,%d,%d), which isn't supported in non-z-level builds",
                  abs.x(), abs.y(), abs_sub.z(), abs.x(), abs.y(), grid.z() );
    }

    dbg( D_INFO ) << "map::saven abs: " << abs
                  << "  gridn: " << gridn;
    submap_to_save->last_touched = calendar::now( world() );
    submaps().add_submap( abs, submap_to_save );
}


void map::loadn( const point_bub_sm &grid, bool update_vehicles,
                 const map_simulation_regions *regions )
{
    dbg( D_INFO ) << "map::loadn(world[" << world() << "], worldx[" << abs_sub.x()
                  << "], worldy[" << abs_sub.y() << "], grid " << grid << ")";

    const tripoint_abs_sm grid_abs_sub = abs_sub + rebase_rel( grid );
    const tripoint_abs_omt grid_abs_omt = project_to<coords::omt>( grid_abs_sub );
    // Get the base submap "grid" is an offset from.
    const tripoint_abs_sm grid_sm_base = project_to<coords::sm>( grid_abs_omt );
    const int start_z = grid_view_.zlevels() ? min_z() : abs_sub.z();
    const int stop_z = grid_view_.zlevels() ? max_z() : abs_sub.z();

    // A leading-edge slot can still point into the old window. Clear it
    // before storage access, including when map generation fails.
    for( int z = start_z; z <= stop_z; ++z ) {
        grid_view_.raw_grid()[get_nonant( tripoint_rel_sm( grid.x(), grid.y(), z ) )] = nullptr;
    }

    ccb::sim::WorldRuntime *const rt = world();
    const map *const primary = rt != nullptr ? rt->primary_map() : nullptr;

    bool const main_inbounds =
        primary != nullptr && this != primary &&
        primary->inbounds( project_to<coords::ms>( grid_abs_sub ) );

    mapbuffer &mb = submaps();
    const bool replica = ccb::internal::map_split::is_replica_window( *this );
    const bool intersects_original_levels = start_z <= OVERMAP_HEIGHT && stop_z >= -OVERMAP_DEPTH;
    const bool map_incomplete = intersects_original_levels && !omt_submaps_complete( mb, grid_sm_base );
    if( map_incomplete ) {
        smallmap tmp_map( world() );
        swap_map swap( *tmp_map.cast_to_map() );
        tmp_map.main_cleanup_override( false );
        const tripoint_abs_omt generation_point( grid_abs_omt.xy(),
                std::clamp( grid_abs_omt.z(), -OVERMAP_DEPTH, OVERMAP_HEIGHT ) );
        tmp_map.generate( generation_point, calendar::now( world() ), true );
        cache_state_._main_requires_cleanup |= main_inbounds && tmp_map.is_main_cleanup_queued();

        for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; gridz++ ) {
            const tripoint_abs_sm pos = {grid_sm_base.xy(), gridz };
            if( !mb.submap_exists( pos ) ) {
                dbg( D_ERROR ) << "failed to generate a submap at " << pos;
                debugmsg( "failed to generate a submap at %s", pos.to_string() );
                return;
            }
        }
    }

    for( int z = start_z; z <= stop_z; z++ ) {
        const tripoint_abs_sm pos = { grid_abs_sub.xy(), z };
        // New submap changes the content of the map and all caches must be recalculated
        set_transparency_cache_dirty( z );
        set_seen_cache_dirty( z );
        set_outside_cache_dirty( z );
        set_floor_cache_dirty( z );
        set_pathfinding_cache_dirty( z );
        if( ( z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT ) && !mb.submap_exists( pos ) ) {
            const tripoint_abs_omt omt( grid_abs_omt.xy(), z );
            const oter_id terrain = overmaps().ter_existing( omt );
            if( z > OVERMAP_HEIGHT && terrain && !terrain->has_uniform_terrain() &&
                north_america::elevation_active( world() ) ) {
                tinymap tower( world() );
                swap_map swap( *tower.cast_to_map() );
                tower.cast_to_map()->generate_atlas_tower_floor( omt );
            } else {
                mb.generate_uniform( pos, z < 0 ? ter_t_rock : ter_t_open_air );
            }
        }
        submap *const tmpsub = mb.lookup_submap( pos );
        const size_t index = get_nonant( tripoint_rel_sm( grid.x(), grid.y(), z ) );
        if( !tmpsub ) {
            debugmsg( "Failed to load submap at %s", pos.to_string() );
            continue;
        }
        setsubmap( index, tmpsub );
        if( !tmpsub->active_items.empty() ) {
            indices_.submaps_with_active_items_dirty.emplace( pos );
        }
        const bool already_active = regions && regions->loaded_elsewhere( *this, pos );

        if( !already_active ) {
            cleanup_loaded_submap_vehicles( *this, *tmpsub, abs_sub, grid, z, main_inbounds,
                                            cache_state_._main_requires_cleanup );
        }

        // Update vehicle data
        if( update_vehicles ) {
            level_cache &map_cache = get_cache( z );
            for( const auto &veh : tmpsub->vehicles ) {
                if( veh->part_count() > 0 ) {
                    ccb::internal::map_split::add_vehicle_to_list( map_cache, veh.get() );
                }
            }
        }

        if( already_active || replica ) {
            continue;
        }
        if( grid_view_.zlevels() ) {
            ccb::domains::maps::add_tree_tops( *this,  { grid.x(), grid.y(), z } );
        }
        // When a submap is loaded into the reality bubble, apply
        // temperature-based phase changes
        apply_loaded_submap_phase_changes( *this, { grid_abs_sub.xy(), z } );
    }
}



safe_reference<map> map::get_context_reference()
{
    return cache_state_.context_lifetime_.reference_to( this );
}


void map::queue_main_cleanup()
{
    if( !is_reality_bubble() ) {
        cache_state_._main_requires_cleanup = true;
    }
}


bool map::is_main_cleanup_queued() const
{
    return cache_state_._main_requires_cleanup;
}


void map::main_cleanup_override( bool over )
{
    cache_state_._main_cleanup_override = over;
}


namespace
{
template<typename Service>
Service &require_world_service( const ccb::sim::WorldRuntime *rt,
                                Service * ( ccb::sim::WorldRuntime::*getter )() const noexcept )
{
    cata_assert( rt != nullptr );
    Service *const service = ( rt->*getter )();
    cata_assert( service != nullptr );
    return *service;
}
} // namespace

map &map::bubble_map() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::primary_map );
}


bool map::is_reality_bubble() const
{
    ccb::sim::WorldRuntime *const rt = world();
    return rt != nullptr && rt->primary_map() == this;
}


mapbuffer &map::submaps() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::submaps );
}


overmapbuffer &map::overmaps() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::overmaps );
}


creature_tracker &map::creatures() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::creatures );
}


weather_manager &map::weather() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::weather );
}


event_bus &map::events() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::events );
}


zone_manager &map::zones() const
{
    return require_world_service( world(), &ccb::sim::WorldRuntime::zones );
}
