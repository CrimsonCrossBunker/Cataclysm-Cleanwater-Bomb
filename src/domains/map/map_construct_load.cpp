#include "map_internal.h"
#include <chrono>
#include <cstdlib>
#include <unordered_set>
#include "domains/systems/cata_scope_helpers.h"
#include "domains/map/tinymap.h"
#include "domains/map/map_lazy_z.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/game/world_ops.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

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
    delete cache;
}

std::unique_ptr<level_cache, ccb::domains::maps::MapCacheState::level_cache_free>
ccb::domains::maps::MapCacheState::alloc_cache()
{
    return std::unique_ptr<level_cache, level_cache_free>( new level_cache{} );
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


namespace
{
void dirty_loaded_map_z_caches( map &self, const int zmin, const int zmax )
{
    for( int z = zmin; z <= zmax; ++z ) {
        self.set_transparency_cache_dirty( z );
        self.set_seen_cache_dirty( z );
        self.set_outside_cache_dirty( z );
        self.set_floor_cache_dirty( z );
        ccb::domains::maps::set_lightmap_cache_dirty_below( self, z );
        self.set_pathfinding_cache_dirty( z );
    }
    self.cache_state().bump_memory_dirty_revision();
}

void log_map_load_profile_if_enabled(
    const bool enabled, const int mapsize, const int zmin, const int zmax,
    const std::chrono::steady_clock::time_point t0,
    const std::chrono::steady_clock::time_point t1,
    const std::chrono::steady_clock::time_point t2,
    const std::chrono::steady_clock::time_point t3 )
{
    if( !enabled || mapsize < 11 ) {
        return;
    }
    const auto ms = []( std::chrono::steady_clock::time_point a,
    std::chrono::steady_clock::time_point b ) {
        return std::chrono::duration<double, std::milli>( b - a ).count();
    };
    DebugLog( D_WARNING, D_MAIN )
            << "[load_profile] map::load(size=" << mapsize << ",z=" << zmin << ".." << zmax
            << "): preload_ms=" << ms( t0, t1 )
            << " loadn_ms=" << ms( t1, t2 )
            << " actualize_ms=" << ms( t2, t3 )
            << " reconcile_ms=" << ms( t3, std::chrono::steady_clock::now() );
}
} // namespace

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
            if( cache ) {
                cache->dirty = true;
            }
        }
        cache_state_.max_populated_zlev.reset();
        cache_state_.vertical_origin = next_origin;
        grid_view_ = ccb::sim::SubmapGridView<submap>(
                         grid_view_.mapsize(), grid_view_.zlevels(),
                         min_z(), max_z(), SEEX, SEEY );
        set_draw_points_cache_dirty();
    }
    set_abs_sub( w );
    std::fill( grid_view_.raw_grid().begin(), grid_view_.raw_grid().end(), nullptr );
    ccb::domains::maps::clear_vehicle_level_caches( *this );
    for( int z = min_z(); z <= max_z(); ++z ) {
        ccb::domains::maps::clear_vehicle_list( *this,  z );
    }
    static const bool profile_load = std::getenv( "CCB_LOAD_PROFILE" ) != nullptr;
    using pclock = std::chrono::steady_clock;
    const pclock::time_point t_m0 = profile_load ? pclock::now() : pclock::time_point{};
    const int preload_zmin = grid_view_.zlevels() ? min_z() : abs_sub.z();
    const int preload_zmax = grid_view_.zlevels() ? max_z() : abs_sub.z();
    submaps().preload_quads_batch( abs_sub, grid_view_.mapsize(), preload_zmin, preload_zmax );
    const pclock::time_point t_m1 = profile_load ? pclock::now() : pclock::time_point{};
    dirty_loaded_map_z_caches( *this, preload_zmin, preload_zmax );
    std::unordered_set<point_abs_omt> restored_omts;
    restored_omts.reserve( 64 );
    cache_state_.active_load_restored_omts = &restored_omts;
    cache_state_.active_load_caches_dirtied = true;
    on_out_of_scope clear_preparsed( [this]() {
        cache_state_.active_load_restored_omts = nullptr;
        cache_state_.active_load_caches_dirtied = false;
        submaps().clear_preparsed_quads();
    } );
    for( int gridx = 0; gridx < grid_view_.mapsize(); gridx++ ) {
        for( int gridy = 0; gridy < grid_view_.mapsize(); gridy++ ) {
            loadn( { gridx, gridy }, update_vehicle, regions );
            if( pump_events ) {
                ccb::sim::session::pump_input_events();
            }
        }
        if( is_reality_bubble() && ccb::sim::session::on_sim_thread() ) {
            ccb::sim::session::update_loading_progress_if_active( gridx + 1, grid_view_.mapsize() );
        }
    }
    ccb::domains::maps::rebuild_vehicle_level_caches( *this );
    const pclock::time_point t_m2 = profile_load ? pclock::now() : pclock::time_point{};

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
    const pclock::time_point t_m3 = profile_load ? pclock::now() : pclock::time_point{};

    // A view load cannot clear claims made in other active maps.
    if( !ccb::internal::map_split::is_replica_window( *this ) ) {
        const bool is_main_map = world() != nullptr && world()->active_map_context() != nullptr &&
                                 this == &world()->current_map();
        reconcile_loaded_items( !regions && is_main_map
                                ? reconcile_scope::full_rebuild
                                : reconcile_scope::additive );
    }
    log_map_load_profile_if_enabled( profile_load, grid_view_.mapsize(),
                                     preload_zmin, preload_zmax, t_m0, t_m1, t_m2, t_m3 );
}


namespace
{
void apply_loaded_submap_phase_changes( map &here, const submap &sm, const tripoint_abs_sm &pos_sm )
{
    if( ( sm.get_actualize_feature_mask() & ccb::domains::maps::SMF_TER_PHASE_CHANGE ) == 0 ) {
        return;
    }
    if( here.world() == nullptr || here.world()->weather() == nullptr ) {
        return;
    }
    const weather_generator &wgen = here.world()->weather()->get_cur_weather_gen();
    const tripoint_abs_ms sm_abs_ms = project_to<coords::ms>( pos_sm );
    const tripoint_bub_ms sm_origin = here.get_bub( sm_abs_ms );
    for( int sx = 0; sx < SEEX; ++sx ) {
        for( int sy = 0; sy < SEEY; ++sy ) {
            ccb::domains::maps::temp_based_phase_change_at( here, sm_origin + point( sx, sy ), wgen );
        }
    }
}
} // namespace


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
    const int start_z = grid_view_.zlevels() ? min_z() : abs_sub.z();
    const int stop_z = grid_view_.zlevels() ? max_z() : abs_sub.z();

    // A leading-edge slot can still point into the old window. Clear it
    // before storage access, including when map generation fails.
    if( !cache_state_.active_load_caches_dirtied ) {
        for( int z = start_z; z <= stop_z; ++z ) {
            grid_view_.raw_grid()[get_nonant( tripoint_rel_sm( grid.x(), grid.y(), z ) )] = nullptr;
        }
    }

    ccb::sim::WorldRuntime *const rt = world();
    const map *const primary = rt != nullptr ? rt->primary_map() : nullptr;

    bool const main_inbounds =
        primary != nullptr && this != primary &&
        primary->inbounds( project_to<coords::ms>( grid_abs_sub ) );

    mapbuffer &mb = submaps();
    const bool replica = ccb::internal::map_split::is_replica_window( *this );
    const std::optional<int> lazy_focus_z =
        ( is_reality_bubble() && grid_view_.zlevels() && !regions && !replica )
        ? std::optional<int>( abs_sub.z() ) : std::nullopt;
    const bool intersects_original_levels = start_z <= OVERMAP_HEIGHT && stop_z >= -OVERMAP_DEPTH;
    std::unordered_set<point_abs_omt> *const restored_omts = cache_state_.active_load_restored_omts;
    if( intersects_original_levels &&
        ( restored_omts == nullptr ||
          restored_omts->find( grid_abs_omt.xy() ) == restored_omts->end() ) ) {
        const bool map_incomplete =
            !ccb::domains::maps::restore_saved_omt_missing_levels_without_mapgen(
                *this, mb, grid_abs_omt, lazy_focus_z );
        if( map_incomplete &&
            !ccb::internal::map_split::generate_incomplete_omt(
                *this, mb, grid_abs_omt, main_inbounds,
                cache_state_._main_requires_cleanup, lazy_focus_z ) ) {
            return;
        }
        if( restored_omts != nullptr ) {
            restored_omts->insert( grid_abs_omt.xy() );
        }
        if( !is_reality_bubble() ) {
            ccb::domains::maps::materialize_deferred_omt_all_z( *this, grid_abs_omt );
        }
    }

    for( int z = start_z; z <= stop_z; z++ ) {
        const tripoint_abs_sm pos = { grid_abs_sub.xy(), z };
        if( !cache_state_.active_load_caches_dirtied ) {
            // New submap changes the content of the map and all caches must be recalculated
            set_transparency_cache_dirty( z );
            set_seen_cache_dirty( z );
            set_outside_cache_dirty( z );
            set_floor_cache_dirty( z );
            ccb::domains::maps::set_lightmap_cache_dirty_below( *this, z );
            set_pathfinding_cache_dirty( z );
            cache_state_.bump_memory_dirty_revision();
        }
        if( ( z < -OVERMAP_DEPTH || z > OVERMAP_HEIGHT ) && !mb.submap_exists( pos ) ) {
            const tripoint_abs_omt omt( grid_abs_omt.xy(), z );
            const oter_id terrain = overmaps().ter_existing( omt );
            if( z > OVERMAP_HEIGHT && terrain && !terrain->has_uniform_terrain() &&
                north_america::elevation_active( world() ) ) {
                tinymap tower( world() );
                swap_map swap( *tower.cast_to_map() );
                tower.cast_to_map()->generate_atlas_tower_floor( omt );
            } else {
                mb.generate_uniform_known_missing( pos, z < 0 ? ter_t_rock : ter_t_open_air );
            }
        }
        submap *tmpsub = mb.lookup_submap( pos );
        if( !tmpsub && z >= -OVERMAP_DEPTH && z <= OVERMAP_HEIGHT ) {
            if( ccb::internal::map_split::generate_incomplete_omt( *this, mb, grid_abs_omt,
                    main_inbounds, cache_state_._main_requires_cleanup, lazy_focus_z ) ) {
                tmpsub = mb.lookup_submap( pos );
            }
        }
        const size_t index = get_nonant( tripoint_rel_sm( grid.x(), grid.y(), z ) );
        if( !tmpsub ) {
            debugmsg( "Failed to load submap at %s", pos.to_string() );
            continue;
        }
        setsubmap( index, tmpsub );
        const bool already_active = regions && regions->loaded_elsewhere( *this, pos );
        ccb::internal::map_split::attach_loaded_submap_at_grid(
            *this, grid, z, tmpsub, update_vehicles, already_active, replica, main_inbounds,
            cache_state_._main_requires_cleanup );
    }
}

void ccb::internal::map_split::attach_loaded_submap_at_grid(
    map &m, const point_bub_sm &grid, const int z, submap *const tmpsub,
    const bool update_vehicles, const bool already_active, const bool replica,
    const bool main_inbounds, bool &main_requires_cleanup )
{
    const tripoint_abs_sm grid_abs_sub = m.get_abs_sub() + rebase_rel( grid );
    const tripoint_abs_sm pos = { grid_abs_sub.xy(), z };
    if( !tmpsub->active_items.empty() ) {
        m.indices().submaps_with_active_items_dirty.emplace( pos );
    }
    if( !already_active ) {
        cleanup_loaded_submap_vehicles( m, *tmpsub, m.get_abs_sub(), grid, z, main_inbounds,
                                        main_requires_cleanup );
    }
    if( update_vehicles && !tmpsub->vehicles.empty() ) {
        level_cache &map_cache = m.get_cache( z );
        for( const auto &veh : tmpsub->vehicles ) {
            if( veh->part_count() > 0 ) {
                veh->sim_sleeping = false;
                veh->support_check_dirty = true;
                ccb::internal::map_split::add_vehicle_to_list( map_cache, veh.get() );
            }
        }
    }
    if( already_active || replica ) {
        return;
    }
    if( m.supports_zlevels() ) {
        ccb::domains::maps::add_tree_tops( m, { grid.x(), grid.y(), z } );
    }
    if( !tmpsub->is_deferred_mapgen() ) {
        apply_loaded_submap_phase_changes( m, *tmpsub, pos );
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
