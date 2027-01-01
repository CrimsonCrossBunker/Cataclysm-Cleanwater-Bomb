#include "domains/map/map_lazy_z.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_extras.h"
#include "domains/map/map_internal.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/map/tinymap.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/coordinates_algorithms.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/omdata_oter.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"

namespace ccb::domains::maps
{

namespace
{

static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock( "t_rock" );

bool ter_opens_below( const ter_t &ter )
{
    return ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
           ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER ) ||
           ter.has_flag( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR );
}

bool omt_level_has_open_floor_in_buffer( mapbuffer &mb, const point_abs_sm &sm_base,
        const int zlev )
{
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            const submap *const sm =
                mb.get_submap_if_loaded( tripoint_abs_sm( sm_base + point( gx, gy ), zlev ) );
            if( sm == nullptr || sm->is_deferred_mapgen() ) {
                continue;
            }
            if( sm->is_uniform() ) {
                if( ter_opens_below( sm->get_ter( point_sm_ms::zero ).obj() ) ) {
                    return true;
                }
                continue;
            }
            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    if( ter_opens_below( sm->get_ter( point_sm_ms( sx, sy ) ).obj() ) ) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool is_water_column_type( const oter_type_str_id &type )
{
    static const oter_type_str_id oter_type_lake_water_cube( "lake_water_cube" );
    static const oter_type_str_id oter_type_ocean_water_cube( "ocean_water_cube" );
    static const oter_type_str_id oter_type_lake_bed( "lake_bed" );
    static const oter_type_str_id oter_type_ocean_bed( "ocean_bed" );
    static const oter_type_str_id oter_type_deep_rock( "deep_rock" );
    static const oter_type_str_id oter_type_rock( "rock" );
    return type == oter_type_lake_water_cube || type == oter_type_ocean_water_cube ||
           type == oter_type_lake_bed || type == oter_type_ocean_bed ||
           type == oter_type_deep_rock || type == oter_type_rock;
}

bool omt_level_all_resident( mapbuffer &mb, const tripoint_abs_sm &level_base )
{
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            if( mb.get_submap_if_loaded( level_base + point_rel_sm{ gx, gy } ) == nullptr ) {
                return false;
            }
        }
    }
    return true;
}

struct OmtSavedClassification {
    bool any_present = false;
    bool all_present = true;
    bool missing_active_nonuniform = false;
    std::vector<std::pair<int, oter_id>> missing_uniform_zs;
    std::vector<int> missing_deferrable_zs;
};

OmtSavedClassification classify_saved_omt_levels(
    map &here, mapbuffer &mb, const tripoint_abs_omt &grid_abs_omt,
    const std::optional<int> lazy_focus_z )
{
    OmtSavedClassification out;
    ccb::sim::WorldRuntime *const wr = here.world();
    if( wr == nullptr || wr->overmaps() == nullptr ) {
        out.all_present = false;
        out.missing_active_nonuniform = true;
        return out;
    }
    overmapbuffer &omb = *wr->overmaps();
    const tripoint_abs_sm grid_sm_base = project_to<coords::sm>( grid_abs_omt );
    for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; ++gridz ) {
        const tripoint_abs_sm level_base( grid_sm_base.xy(), gridz );
        const bool level_present = omt_level_all_resident( mb, level_base ) ||
                                   mb.submap_exists_approx( level_base );
        if( level_present ) {
            out.any_present = true;
            continue;
        }
        out.all_present = false;
        const tripoint_abs_omt omt_z( grid_abs_omt.xy(), gridz );
        const oter_id terrain_type = omb.ter( omt_z );
        if( can_fast_skip_featureless_level( wr, omb, grid_abs_omt, gridz, terrain_type ) &&
            terrain_type->get_uniform_terrain().has_value() ) {
            out.missing_uniform_zs.emplace_back( gridz, terrain_type );
        } else if( lazy_focus_z.has_value() &&
                   can_defer_omt_z_level( gridz, *lazy_focus_z, terrain_type ) ) {
            out.missing_deferrable_zs.push_back( gridz );
        } else {
            out.missing_active_nonuniform = true;
            return out;
        }
    }
    return out;
}

bool has_any_deferred_in_omt_z( mapbuffer &mb, const tripoint_abs_omt &omt_pos )
{
    const tripoint_abs_sm base = project_to<coords::sm>( omt_pos );
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            const submap *const sm = mb.get_submap_if_loaded( base + point_rel_sm{ gx, gy } );
            if( sm != nullptr && sm->is_deferred_mapgen() ) {
                return true;
            }
        }
    }
    return false;
}

bool has_any_deferred_in_omt_column( mapbuffer &mb, const tripoint_abs_omt &omt_xy )
{
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        if( has_any_deferred_in_omt_z( mb, tripoint_abs_omt( omt_xy.xy(), z ) ) ) {
            return true;
        }
    }
    return false;
}

bool attach_materialized_submap_on_map( map &target, const tripoint_abs_sm &sm_pos,
                                        submap *const fresh_sm, const bool main_inbounds,
                                        bool &main_requires_cleanup )
{
    const tripoint_abs_sm abs_sub = target.get_abs_sub();
    const int gx = sm_pos.x() - abs_sub.x();
    const int gy = sm_pos.y() - abs_sub.y();
    const int z = sm_pos.z();
    if( gx < 0 || gx >= target.getmapsize() || gy < 0 || gy >= target.getmapsize() ||
        !target.inbounds_z( z ) ) {
        return false;
    }
    const tripoint_rel_sm rel_grid{ gx, gy, z };
    submap *const cur = target.get_submap_at_grid( rel_grid );
    if( cur == nullptr ) {
        return false;
    }
    const point_bub_sm grid( gx, gy );
    if( cur != fresh_sm ) {
        const size_t idx = target.get_nonant( rel_grid );
        target.setsubmap( idx, fresh_sm );
    }
    target.invalidate_map_cache( z );
    target.cache_state().bump_memory_dirty_revision();
    if( target.inbounds_z( z - 1 ) ) {
        ccb::domains::maps::set_lightmap_cache_dirty_below( target, z );
    }
    const bool replica = ccb::internal::map_split::is_replica_window( target );
    ccb::internal::map_split::attach_loaded_submap_at_grid(
        target, grid, z, fresh_sm, /*update_vehicles=*/true, /*already_active=*/false,
        replica, main_inbounds, main_requires_cleanup );
    if( !replica ) {
        target.actualize( rel_grid );
        if( target.supports_zlevels() && z + 1 <= target.max_z() ) {
            const tripoint_rel_sm above_grid{ gx, gy, z + 1 };
            const submap *const above = target.get_submap_at_grid( above_grid );
            if( above != nullptr && !above->is_deferred_mapgen() ) {
                ccb::domains::maps::add_tree_tops( target, above_grid );
            }
        }
    }
    return !fresh_sm->vehicles.empty();
}

void attach_omt_level_on_live_maps( map &here, const tripoint_abs_omt &omt_pos )
{
    mapbuffer &mb = here.submaps();
    const tripoint_abs_sm sm_base = project_to<coords::sm>( omt_pos );
    ccb::sim::WorldRuntime *const wr = here.world();
    map *const primary = wr != nullptr ? wr->primary_map() : nullptr;
    bool here_has_vehicles = false;
    bool primary_has_vehicles = false;

    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            const tripoint_abs_sm sm_pos = sm_base + point_rel_sm{ gx, gy };
            submap *const fresh_sm = mb.lookup_submap( sm_pos );
            if( fresh_sm == nullptr ) {
                continue;
            }
            bool dummy_cleanup = false;
            here_has_vehicles |= attach_materialized_submap_on_map(
                                     here, sm_pos, fresh_sm, false, dummy_cleanup );
            if( primary != nullptr && primary != &here ) {
                bool main_cleanup = false;
                primary_has_vehicles |= attach_materialized_submap_on_map(
                                            *primary, sm_pos, fresh_sm, true, main_cleanup );
            }
        }
    }
    if( here_has_vehicles ) {
        ccb::domains::maps::rebuild_vehicle_level_caches( here, /*notify_moved=*/false );
    }
    if( primary != nullptr && primary != &here && primary_has_vehicles ) {
        ccb::domains::maps::rebuild_vehicle_level_caches( *primary, /*notify_moved=*/false );
    }
}

bool materialize_deferred_impl( map &here, const tripoint_abs_omt &omt_pos,
                                const bool all_deferred )
{
    mapbuffer &mb = here.submaps();
    if( all_deferred ) {
        if( !has_any_deferred_in_omt_column( mb, omt_pos ) ) {
            return false;
        }
    } else if( !has_any_deferred_in_omt_z( mb, omt_pos ) ) {
        return false;
    }

    time_point gen_time = calendar::now( here.world() );
    const tripoint_abs_sm sm_base = project_to<coords::sm>( omt_pos );
    bool found_time = false;
    const int z_lo = all_deferred ? -OVERMAP_DEPTH : omt_pos.z();
    const int z_hi = all_deferred ? OVERMAP_HEIGHT : omt_pos.z();
    for( int z = z_lo; z <= z_hi && !found_time; ++z ) {
        for( int gx = 0; gx <= 1 && !found_time; ++gx ) {
            for( int gy = 0; gy <= 1; ++gy ) {
                const submap *const sm =
                    mb.get_submap_if_loaded( tripoint_abs_sm( sm_base.xy() + point( gx, gy ), z ) );
                if( sm != nullptr && sm->is_deferred_mapgen() ) {
                    gen_time = sm->deferred_gen_time();
                    found_time = true;
                    break;
                }
            }
        }
    }

    std::vector<int> materialized_zs;
    for( int z = z_lo; z <= z_hi; ++z ) {
        if( has_any_deferred_in_omt_z( mb, tripoint_abs_omt( omt_pos.xy(), z ) ) ) {
            materialized_zs.push_back( z );
        }
    }
    {
        smallmap tmp_map( here.world() );
        swap_map swap( *tmp_map.cast_to_map() );
        tmp_map.main_cleanup_override( false );
        const std::optional<int> filter_z =
            all_deferred ? std::nullopt : std::optional<int>( omt_pos.z() );
        tmp_map.cast_to_map()->generate( omt_pos, gen_time, /*save_results=*/true,
                                         /*run_post_process=*/true, filter_z,
                                         /*replace_deferred=*/true );
    }

    for( const int z : materialized_zs ) {
        const tripoint_abs_omt level_omt( omt_pos.xy(), z );
        attach_omt_level_on_live_maps( here, level_omt );
        if( z - 1 >= -OVERMAP_DEPTH &&
            has_any_deferred_in_omt_z( mb, tripoint_abs_omt( omt_pos.xy(), z - 1 ) ) ) {
            // Check open-floor openings looking downward from freshly materialized level.
            bool needs_below = false;
            for( int gx = 0; gx <= 1 && !needs_below; ++gx ) {
                for( int gy = 0; gy <= 1 && !needs_below; ++gy ) {
                    const submap *const sm = mb.get_submap_if_loaded(
                                                 tripoint_abs_sm( sm_base.xy() + point( gx, gy ), z ) );
                    if( sm == nullptr || sm->is_uniform() ) {
                        continue;
                    }
                    for( int sx = 0; sx < SEEX && !needs_below; ++sx ) {
                        for( int sy = 0; sy < SEEY; ++sy ) {
                            const ter_t &ter = sm->get_ter( point_sm_ms( sx, sy ) ).obj();
                            if( ter_opens_below( ter ) ) {
                                needs_below = true;
                                break;
                            }
                        }
                    }
                }
            }
            if( needs_below && !all_deferred ) {
                materialize_deferred_omt_z( here, tripoint_abs_omt( omt_pos.xy(), z - 1 ) );
            }
        }
    }
    return !materialized_zs.empty();
}

} // namespace

bool can_fast_skip_featureless_level( const ccb::sim::WorldRuntime *const wr,
                                      overmapbuffer &omb, const tripoint_abs_omt &p,
                                      const int gridz, const oter_id &terrain_type )
{
    if( gridz == 0 || !terrain_type->has_uniform_terrain() ) {
        return false;
    }
    const oter_type_str_id &type = terrain_type->get_type_id();
    static const oter_type_str_id oter_type_bridge( "bridge" );
    static const oter_type_str_id oter_type_atlas_raised_bridge_deck(
        "atlas_raised_bridge_deck" );
    if( gridz == 1 ) {
        if( type == oter_type_atlas_raised_bridge_deck ) {
            return false;
        }
        if( north_america::active( wr ) &&
            north_america::wide_highway_at( wr, p.xy(), true, true ) ) {
            return false;
        }
    } else if( gridz < 0 && ( type == oter_type_bridge || is_water_column_type( type ) ) ) {
        return false;
    }
    if( !terrain_type->get_post_process_generators().empty() ||
        terrain_type->has_flag( oter_flags::pp_generate_riot_damage ) ||
        terrain_type->has_flag( oter_flags::pp_generate_ruined ) ||
        ( terrain_type->has_flag( oter_flags::road ) &&
          omb.is_in_city( { p.xy(), gridz } ) ) ) {
        return false;
    }
    if( terrain_type->get_static_spawns().group ) {
        return false;
    }
    const region_settings_map_extras &settings_mx =
        omb.get_settings( p ).get_settings_map_extras();
    if( settings_mx.extras.find(
            map_extra_collection_id( terrain_type->get_extras() ) ) !=
        settings_mx.extras.end() ) {
        return false;
    }
    return !ccb::sim::scripting::domain_script_port( wr ).has_mapgen_postprocess_for(
               terrain_type.id().str(), gridz );
}

bool is_omt_already_generated_for_pregen( map &here, mapbuffer &mb, const tripoint_abs_omt &omt,
        const std::optional<int> lazy_focus_z )
{
    const OmtSavedClassification cls = classify_saved_omt_levels( here, mb, omt, lazy_focus_z );
    return cls.all_present || ( cls.any_present && !cls.missing_active_nonuniform );
}

bool restore_saved_omt_missing_levels_without_mapgen(
    map &here, mapbuffer &mb, const tripoint_abs_omt &grid_abs_omt,
    const std::optional<int> lazy_focus_z )
{
    const OmtSavedClassification cls =
        classify_saved_omt_levels( here, mb, grid_abs_omt, lazy_focus_z );
    if( cls.all_present ) {
        return true;
    }
    if( !cls.any_present || cls.missing_active_nonuniform ) {
        return false;
    }
    ccb::sim::WorldRuntime *const wr = here.world();
    const time_point now = calendar::now( wr );
    const tripoint_abs_sm grid_sm_base = project_to<coords::sm>( grid_abs_omt );
    for( const auto &[gridz, terrain_type] : cls.missing_uniform_zs ) {
        const std::optional<ter_str_id> base_ter = terrain_type->get_uniform_terrain();
        if( !base_ter ) {
            continue;
        }
        const ter_str_id final_ter =
            ( gridz < 0 && north_america::active( wr ) )
            ? north_america::resolve_native_underground_soil_uniform(
                wr, grid_abs_omt.xy(), gridz, *base_ter )
            : *base_ter;
        const tripoint_abs_sm level_base( grid_sm_base.xy(), gridz );
        for( int gx = 0; gx <= 1; ++gx ) {
            for( int gy = 0; gy <= 1; ++gy ) {
                const tripoint_abs_sm sm_pos = level_base + point_rel_sm{ gx, gy };
                if( mb.get_submap_if_loaded( sm_pos ) == nullptr ) {
                    mb.generate_uniform_known_missing( sm_pos, final_ter );
                }
            }
        }
    }
    for( const int gridz : cls.missing_deferrable_zs ) {
        const tripoint_abs_sm level_base( grid_sm_base.xy(), gridz );
        const ter_id proxy_ter = ( gridz < 0 ? ter_t_rock : ter_t_open_air ).id();
        for( int gx = 0; gx <= 1; ++gx ) {
            for( int gy = 0; gy <= 1; ++gy ) {
                const tripoint_abs_sm sm_pos = level_base + point_rel_sm{ gx, gy };
                if( mb.get_submap_if_loaded( sm_pos ) != nullptr ) {
                    continue;
                }
                std::unique_ptr<submap> sm = std::make_unique<submap>();
                sm->make_uniform( proxy_ter );
                sm->last_touched = now;
                sm->mark_deferred_mapgen( now );
                mb.add_submap( sm_pos, sm );
            }
        }
    }
    if( lazy_focus_z.has_value() && !cls.missing_deferrable_zs.empty() ) {
        const int start_z = std::min( OVERMAP_HEIGHT, *lazy_focus_z + 1 );
        for( int z = start_z; z > -OVERMAP_DEPTH; --z ) {
            const tripoint_abs_omt below_omt( grid_abs_omt.xy(), z - 1 );
            if( has_any_deferred_in_omt_z( mb, below_omt ) &&
                omt_level_has_open_floor_in_buffer( mb, grid_sm_base.xy(), z ) ) {
                materialize_deferred_omt_z( here, below_omt );
            }
        }
    }
    return true;
}

bool can_defer_omt_z_level( const int gridz, const int focus_z, const oter_id &terrain_type )
{
    if( gridz >= focus_z && gridz <= focus_z + 1 ) {
        return false;
    }
    return terrain_type && !terrain_type->has_uniform_terrain();
}

bool omt_level_has_open_floor( const map &m, const int zlev )
{
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            const submap *const sm = m.get_submap_at_grid( tripoint_rel_sm{ gx, gy, zlev } );
            if( sm == nullptr ) {
                continue;
            }
            if( sm->is_uniform() ) {
                if( ter_opens_below( sm->get_ter( point_sm_ms::zero ).obj() ) ) {
                    return true;
                }
                continue;
            }
            for( int x = 0; x < SEEX; ++x ) {
                for( int y = 0; y < SEEY; ++y ) {
                    if( ter_opens_below( sm->get_ter( point_sm_ms( x, y ) ).obj() ) ) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool all_omt_submaps_uniform( const map &m, const int zlev )
{
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            const submap *const sm = m.get_submap_at_grid( tripoint_rel_sm{ gx, gy, zlev } );
            if( sm == nullptr || !sm->is_uniform() ) {
                return false;
            }
        }
    }
    return true;
}

void mark_omt_level_deferred_proxy( map &m, const int gridz, const time_point &when,
                                    const ter_id &uniform_ter )
{
    for( int gx = 0; gx <= 1; ++gx ) {
        for( int gy = 0; gy <= 1; ++gy ) {
            submap *const sm = m.getsubmap( m.get_nonant( tripoint_rel_sm{ gx, gy, gridz } ) );
            if( sm != nullptr ) {
                sm->make_uniform( uniform_ter );
                sm->last_touched = when;
                sm->mark_deferred_mapgen( when );
            }
        }
    }
}

bool save_or_replace_omt_submap(
    map &m, const tripoint_abs_omt &omt_p, const tripoint_bub_sm &grid,
    const time_point &when, const bool replace_deferred )
{
    if( !replace_deferred ) {
        m.saven( grid );
        return true;
    }
    const int gridn = m.get_nonant( rebase_rel( grid ) );
    submap *const fresh = m.getsubmap( gridn );
    if( fresh == nullptr ) {
        return false;
    }
    fresh->clear_deferred_mapgen();
    fresh->last_touched = when;
    const tripoint_abs_sm sm_pos = project_to<coords::sm>( omt_p.xy() ) +
                                   tripoint_rel_sm{ grid.x(), grid.y(), grid.z() };
    std::unique_ptr<submap> fresh_uptr( fresh );
    if( m.submaps().materialize_deferred_submap_in_place( sm_pos, fresh_uptr ) ) {
        return true;
    }
    // Fallback if not deferred (fresh_uptr remains intact when in-place replacement declines).
    return m.submaps().add_submap( sm_pos, fresh_uptr );
}

void prepare_mapgen_canvas_submaps(
    map &m, const tripoint_abs_omt &p, const tripoint_abs_sm &p_sm_base, const int mapsize,
    const bool save_results, const std::optional<int> lazy_focus_z, const bool replace_deferred,
    const ter_id &rock_id, const ter_id &air_id, std::vector<bool> &generated )
{
    ccb::sim::WorldRuntime *const wr = m.world();
    overmapbuffer &omb = *wr->overmaps();
    const time_point now = calendar::now( wr );
    for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; ++gridz ) {
        const std::optional<ter_str_id> ter = omb.ter( { p.xy(), gridz } )->get_uniform_terrain();
        for( int gridx = 0; gridx < mapsize; ++gridx ) {
            for( int gridy = 0; gridy < mapsize; ++gridy ) {
                const tripoint_rel_sm pos( gridx, gridy, gridz );
                const size_t grid_pos = m.get_nonant( pos );
                const bool exists = m.submaps().submap_exists( p_sm_base.xy() + pos );
                submap *const existing = exists ? m.submaps().lookup_submap( p_sm_base.xy() + pos ) : nullptr;
                const bool replace_proxy = save_results && replace_deferred &&
                                           gridx <= 1 && gridy <= 1 &&
                                           existing != nullptr && existing->is_deferred_mapgen() &&
                                           ( !lazy_focus_z.has_value() || gridz == *lazy_focus_z );
                generated[grid_pos] = exists && !replace_proxy;
                if( !exists || !save_results || replace_proxy ) {
                    submap *const sm = new submap();
                    m.setsubmap( grid_pos, sm );
                    if( ter ) {
                        sm->set_all_ter( *ter, true );
                        sm->last_touched = now;
                    } else if( replace_proxy ) {
                        sm->set_all_ter( gridz < 0 ? rock_id : air_id, true );
                        sm->last_touched = now;
                    }
                } else {
                    m.setsubmap( grid_pos, existing );
                }
            }
        }
    }
}

void finalize_mapgen_generated_submaps(
    map &m, const tripoint_abs_omt &omt_p, const int mapsize, const std::vector<bool> &generated,
    const time_point &when, const bool replace_deferred )
{
    for( int gridx = 0; gridx < mapsize; ++gridx ) {
        for( int gridy = 0; gridy < mapsize; ++gridy ) {
            for( int gridz = -OVERMAP_DEPTH; gridz <= OVERMAP_HEIGHT; ++gridz ) {
                const tripoint_rel_sm pos( gridx, gridy, gridz );
                const size_t grid_pos = m.get_nonant( pos );
                if( !generated.at( grid_pos ) ) {
                    if( gridx <= 1 && gridy <= 1 ) {
                        save_or_replace_omt_submap(
                            m, omt_p, { gridx, gridy, gridz }, when, replace_deferred );
                    } else {
                        delete m.getsubmap( grid_pos );
                    }
                }
            }
        }
    }
}

bool materialize_deferred_omt_z( map &here, const tripoint_abs_omt &omt_pos )
{
    return materialize_deferred_impl( here, omt_pos, false );
}

bool materialize_deferred_at_bub( map &here, const tripoint_bub_ms &p )
{
    const submap *const sm = here.unsafe_get_submap_at( p );
    if( sm == nullptr || !sm->is_deferred_mapgen() ) {
        return false;
    }
    return materialize_deferred_omt_z( here, project_to<coords::omt>( here.get_abs( p ) ) );
}

void materialize_deferred_omt_all_z( map &here, const tripoint_abs_omt &omt_xy )
{
    materialize_deferred_impl( here, omt_xy, true );
}

void materialize_deferred_around_focus( map &here, const tripoint_bub_ms &center,
                                        const int radius_omt, const bool force_center_adjacent )
{
    if( !here.supports_zlevels() ) {
        return;
    }
    const tripoint_abs_omt center_omt = project_to<coords::omt>( here.get_abs( center ) );
    for( int dx = -radius_omt; dx <= radius_omt; ++dx ) {
        for( int dy = -radius_omt; dy <= radius_omt; ++dy ) {
            const point_abs_omt oxy = center_omt.xy() + point( dx, dy );
            for( int dz : {
                     0, 1
                 } ) {
                const int z = center.z() + dz;
                if( z >= -OVERMAP_DEPTH && z <= OVERMAP_HEIGHT ) {
                    materialize_deferred_omt_z( here, tripoint_abs_omt( oxy, z ) );
                }
            }
        }
    }
    if( force_center_adjacent ) {
        for( int dz : {
                 -1, 1, 2
                 } ) {
            const int tz = center.z() + dz;
            if( tz >= -OVERMAP_DEPTH && tz <= OVERMAP_HEIGHT ) {
                materialize_deferred_omt_z( here, tripoint_abs_omt( center_omt.xy(), tz ) );
            }
        }
        return;
    }
    // Check nearby stairs or open floor within 4 tiles so Z-transitions stay ready.
    for( const tripoint_bub_ms &pt : here.points_in_radius( center, 4 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pt ) ||
            here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, pt ) ||
            here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER, pt ) ||
            here.has_flag( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR, pt ) ) {
            const int tz = pt.z() - 1;
            if( tz >= -OVERMAP_DEPTH ) {
                materialize_deferred_omt_z(
                    here, tripoint_abs_omt( project_to<coords::omt>( here.get_abs( pt ) ).xy(), tz ) );
            }
        }
        if( here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pt ) ) {
            const point_abs_omt pt_oxy = project_to<coords::omt>( here.get_abs( pt ) ).xy();
            for( int dz : {
                     1, 2
                 } ) {
                const int tz = pt.z() + dz;
                if( tz <= OVERMAP_HEIGHT ) {
                    materialize_deferred_omt_z( here, tripoint_abs_omt( pt_oxy, tz ) );
                }
            }
        }
    }
}

} // namespace ccb::domains::maps
