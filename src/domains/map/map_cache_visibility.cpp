#include "map_internal.h"
#include "domains/map/map_cache_vehicle_overlay.h"
#include <chrono>
#include <cstdlib>
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/creatures/monster.h"

static const efftype_id effect_haslight( "haslight" );
static const efftype_id effect_onfire( "onfire" );


const_maptile map::maptile_at( const tripoint_bub_ms &p ) const
{
    static const submap empty_submap;
    if( !inbounds( p ) ) {
        return const_maptile( &empty_submap, point_sm_ms::zero );
    }

    return ccb::domains::maps::maptile_at_internal( *this,  p );
}


maptile map::maptile_at( const tripoint_bub_ms &p )
{
    if( !inbounds( p ) ) {
        return maptile( &cache_state_.oob_submap(), point_sm_ms::zero );
    }

    return ccb::domains::maps::maptile_at_internal( *this,  p );
}


const_maptile ccb::domains::maps::maptile_at_internal( const map &map_self,
        const tripoint_bub_ms &p )
{
    point_sm_ms l;
    const submap *const sm = map_self.get_submap_at( p, l );

    return const_maptile( sm, l );
}


maptile ccb::domains::maps::maptile_at_internal( map &map_self,  const tripoint_bub_ms &p )
{
    point_sm_ms l;
    submap *const sm = map_self.get_submap_at( p, l );

    return maptile( sm, l );
}


namespace
{
bool is_open_floor_terrain( const ter_t &terrain )
{
    return terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
           terrain.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER ) ||
           terrain.has_flag( ter_furn_flag::TFLAG_GOES_DOWN ) ||
           terrain.has_flag( ter_furn_flag::TFLAG_TRANSPARENT_FLOOR );
}

template<typename PaddedMdArray>
void mark_uniform_indoors_padded( PaddedMdArray &padded_cache, const int smx, const int smy )
{
    for( int px = smx * SEEX; px < smx * SEEX + SEEX + 2; ++px ) {
        std::fill_n( &padded_cache[px][smy * SEEY], SEEY + 2, false );
    }
}

void mark_nonuniform_floor_gaps( const submap &cur_submap, const submap *const below_submap,
                                 const int smx, const int smy,
                                 cata::mdarray<bool, point_bub_ms> &floor_cache,
                                 bool &no_floor_gaps )
{
    for( int sx = 0; sx < SEEX; ++sx ) {
        for( int sy = 0; sy < SEEY; ++sy ) {
            const point_sm_ms sp( sx, sy );
            if( !is_open_floor_terrain( cur_submap.get_ter( sp ).obj() ) ) {
                continue;
            }
            if( below_submap != nullptr &&
                below_submap->get_furn( sp ).obj().has_flag( ter_furn_flag::TFLAG_SUN_ROOF_ABOVE ) ) {
                continue;
            }
            floor_cache[sx + smx * SEEX][sy + smy * SEEY] = false;
            no_floor_gaps = false;
        }
    }
}
} // namespace

void ccb::domains::maps::build_outside_cache( map &map_self,  const int zlev )
{
    level_cache &ch = map_self.get_cache( zlev );
    if( !ch.outside_cache_dirty ) {
        return;
    }
    ch.vehicle_overlay_dirty = true;

    // Make a bigger cache to avoid bounds checking
    // We will later copy it to our regular cache
    const size_t padded_w = MAPSIZE_X + 2;
    const size_t padded_h = MAPSIZE_Y + 2;
    cata::mdarray<bool, point_bub_ms, padded_w, padded_h> padded_cache;

    auto &outside_cache = ch.outside_cache;
    if( zlev < 0 ) {
        std::uninitialized_fill_n(
            &outside_cache[0][0], MAPSIZE_X * MAPSIZE_Y, false );
        ch.outside_cache_dirty = false;
        return;
    }

    padded_cache.fill( true );

    for( int smx = 0; smx < map_self.getmapsize(); ++smx ) {
        for( int smy = 0; smy < map_self.getmapsize(); ++smy ) {
            const submap *cur_submap = map_self.get_submap_at_grid( tripoint_rel_sm{ smx, smy, zlev } );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to build outside cache at (%d,%d,%d) but the submap is not loaded", smx, smy,
                          zlev );
                continue;
            }
            if( cur_submap->is_uniform() ) {
                if( cur_submap->get_ter( point_sm_ms::zero ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) ) {
                    mark_uniform_indoors_padded( padded_cache, smx, smy );
                }
                continue;
            }

            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    point_sm_ms sp( sx, sy );
                    if( cur_submap->get_ter( sp ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) ||
                        cur_submap->get_furn( sp ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) ) {
                        const point p( sx + smx * SEEX, sy + smy * SEEY );
                        // Add 1 to both coordinates, because we're operating on the padded cache
                        for( int dx = 0; dx <= 2; dx++ ) {
                            for( int dy = 0; dy <= 2; dy++ ) {
                                padded_cache[p.x + dx][p.y + dy] = false;
                            }
                        }
                    }
                }
            }
        }
    }

    // Copy the padded cache back to the proper one, but with no padding
    for( int x = 0; x < SEEX * map_self.getmapsize(); x++ ) {
        std::copy_n( &padded_cache[x + 1][1], SEEX * map_self.getmapsize(), &outside_cache[x][0] );
    }

    ch.outside_cache_dirty = false;
}


void ccb::domains::maps::build_obstacle_cache( map &map_self,
        const tripoint_bub_ms &start, const tripoint_bub_ms &end,
        cata::mdarray<fragment_cloud, point_bub_ms> &obstacle_cache )
{
    const point_sm_ms min_submap{ std::max( 0, start.x() / SEEX ), std::max( 0, start.y() / SEEY ) };
    const point_sm_ms max_submap{
        std::min( map_self.getmapsize() - 1, end.x() / SEEX ), std::min( map_self.getmapsize() - 1, end.y() / SEEY ) };
    // Find and cache all the map obstacles.
    // For now setting obstacles to be extremely dense and fill their squares.
    // In future, scale effective obstacle density by the thickness of the obstacle.
    // Also consider modelling partial obstacles.
    // TODO: Support z-levels.
    for( int smx = min_submap.x(); smx <= max_submap.x(); ++smx ) {
        for( int smy = min_submap.y(); smy <= max_submap.y(); ++smy ) {
            const submap *cur_submap = map_self.get_submap_at_grid( tripoint_rel_sm{ smx, smy, start.z()} );
            if( cur_submap == nullptr ) {
                debugmsg( "Tried to build obstacle cache at (%d,%d,%d) but the submap is not loaded", smx, smy,
                          start.z() );
                continue;
            }

            // TODO: Init indices to prevent iterating over unused submap sections.
            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    const point_sm_ms sp( sx, sy );
                    int ter_move = cur_submap->get_ter( sp ).obj().movecost;
                    int furn_move = cur_submap->get_furn( sp ).obj().movecost;
                    const point p2( sx + smx * SEEX, sy + smy * SEEY );
                    if( ter_move == 0 || furn_move < 0 || ter_move + furn_move == 0 ) {
                        obstacle_cache[p2.x][p2.y].velocity = 1000.0f;
                        obstacle_cache[p2.x][p2.y].density = 0.0f;
                    } else {
                        // Magic number warning, this is the density of air at sea level at
                        // some nominal temp and humidity.
                        // TODO: figure out if our temp/altitude/humidity variation is
                        // sufficient to bother setting this differently.
                        obstacle_cache[p2.x][p2.y].velocity = 1.2f;
                        obstacle_cache[p2.x][p2.y].density = 1.0f;
                    }
                }
            }
        }
    }
    VehicleList vehs = map_self.get_vehicles( start, end );
    const inclusive_cuboid<tripoint_bub_ms> bounds( start, end );
    // Cache all the vehicle stuff in one loop
    for( wrapped_vehicle &v : vehs ) {
        for( const vpart_reference &vp : v.v->get_all_parts() ) {
            tripoint_bub_ms p { v.pos + vp.part().precalc[0].raw()};
            if( p.z() != start.z() ) {
                break;
            }
            if( !bounds.contains( p ) ) {
                continue;
            }

            if( vp.obstacle_at_part() ) {
                obstacle_cache[p.x()][p.y()].velocity = 1000.0f;
                obstacle_cache[p.x()][p.y()].density = 0.0f;
            }
        }
    }
    // Iterate over creatures and set them to block their squares relative to their size.
    if( creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures()
                                            : nullptr ) {
        for( Creature &critter : creatures->all_creatures() ) {
            const tripoint_bub_ms loc = critter.pos_bub( map_self );
            if( loc.z() != start.z() || !map_self.inbounds( loc ) ) {
                continue;
            }
            // TODO: scale this with expected creature "thickness".
            obstacle_cache[loc.x()][loc.y()].velocity = 1.2f;
            // ranged_target_size is "proportion of square that is blocked", and density needs to be
            // "transmissivity of square", so we need the reciprocal.
            obstacle_cache[loc.x()][loc.y()].density = 1.0 - critter.ranged_target_size();
        }
    }
}


// If this ever shows up on profiling, maybe prepopulate one of these in the map cache for each level.
std::bitset<OVERMAP_LAYERS> ccb::domains::maps::get_inter_level_visibility( const map &map_self,
        const int origin_zlevel )
{
    std::bitset<OVERMAP_LAYERS> seen_levels;
    if( !map_self.inbounds_z( origin_zlevel ) ) {
        return seen_levels;
    }
    seen_levels.set( map_self.layer_for_z( origin_zlevel ) );
    for( int z = origin_zlevel + 1; z <= map_self.max_z(); ++z ) {
        if( map_self.get_cache_ref( z ).no_floor_gaps ) {
            break;
        } else {
            seen_levels.set( map_self.layer_for_z( z ) );
        }
    }
    for( int z = origin_zlevel; z > map_self.min_z(); --z ) {
        if( map_self.get_cache_ref( z ).no_floor_gaps ) {
            break;
        } else {
            // No floor means we can see the *lower* level.
            seen_levels.set( map_self.layer_for_z( z - 1 ) );
        }
    }
    return seen_levels;
}


bool ccb::domains::maps::build_floor_cache( map &map_self,  const int zlev )
{
    level_cache &ch = map_self.get_cache( zlev );
    if( !ch.floor_cache_dirty ) {
        return false;
    }
    ch.vehicle_overlay_dirty = true;

    auto &floor_cache = ch.floor_cache;
    std::uninitialized_fill_n(
        &floor_cache[0][0], MAPSIZE_X * MAPSIZE_Y, true );
    bool &no_floor_gaps = ch.no_floor_gaps;
    no_floor_gaps = true;

    bool lowest_z_lev = zlev <= map_self.min_z();

    for( int smx = 0; smx < map_self.getmapsize(); ++smx ) {
        for( int smy = 0; smy < map_self.getmapsize(); ++smy ) {
            const submap *cur_submap = map_self.get_submap_at_grid( tripoint_rel_sm{ smx, smy, zlev } );
            const submap *below_submap = !lowest_z_lev ? map_self.get_submap_at_grid( tripoint_rel_sm{ smx, smy, zlev - 1 } ) :
                                         nullptr;

            if( cur_submap == nullptr ) {
                debugmsg( "Tried to build floor cache at (%d,%d,%d) but the submap is not loaded", smx, smy, zlev );
                continue;
            }
            if( !lowest_z_lev && below_submap == nullptr ) {
                debugmsg( "Tried to build floor cache at (%d,%d,%d) but the submap is not loaded", smx, smy,
                          zlev - 1 );
                continue;
            }
            if( cur_submap->is_uniform() ) {
                if( !is_open_floor_terrain( cur_submap->get_ter( point_sm_ms::zero ).obj() ) ) {
                    continue;
                }
                if( lowest_z_lev || below_submap->is_uniform() ) {
                    for( int sx = 0; sx < SEEX; ++sx ) {
                        std::fill_n( &floor_cache[smx * SEEX + sx][smy * SEEY], SEEY, false );
                    }
                    no_floor_gaps = false;
                    continue;
                }
            }
            mark_nonuniform_floor_gaps( *cur_submap, below_submap, smx, smy, floor_cache,
                                        no_floor_gaps );
        }
    }

    ch.floor_cache_dirty = false;
    if( map_self.supports_zlevels() ) {
        ch.seen_cache_dirty = true;
        return true;
    }
    return false;
}


void ccb::domains::maps::build_floor_caches( map &map_self )
{
    CATA_PROFILE_SCOPE();
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : map_self.abs_sub.z();
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : map_self.abs_sub.z();
    for( int z = minz; z <= maxz; z++ ) {
        ccb::domains::maps::build_floor_cache( map_self,  z );
    }
}

namespace
{
void update_character_light_cache( map &map_self, const Character &player_character )
{
    CATA_PROFILE_SCOPE_NAMED( "map.character_light_cache" );
    map_self.cache_state().current_char_lights.clear();
    const auto record_light = [&map_self]( const Character & ch ) {
        const float held_luminance = ccb::domains::character::active_light( ch );
        float light = 0.0f;
        if( ch.has_effect( effect_onfire ) ) {
            light = 8.0f;
        } else if( ch.has_effect( effect_haslight ) ) {
            light = 4.0f;
        }
        // Match apply_character_light(): sub-threshold items (<= LIGHT_AMBIENT_LOW)
        // emit no light source and must not dirty the lightmap when walking.
        if( held_luminance > LIGHT_AMBIENT_LOW ) {
            light = std::max( light, held_luminance );
        }
        if( light > 0.0f ) {
            map_self.cache_state().current_char_lights.push_back( { light, ch.pos_bub() } );
        }
    };

    record_light( player_character );
    if( creature_tracker *const creatures = map_self.world()->creatures() ) {
        for( const npc &guy : creatures->all_npcs() ) {
            record_light( guy );
        }
    }
    auto &prev_lights = map_self.cache_state().cached_char_lights;
    auto &cur_lights = map_self.cache_state().current_char_lights;
    if( cur_lights != prev_lights ) {
        const bool same_size = cur_lights.size() == prev_lights.size();
        for( std::size_t i = 0; i < prev_lights.size(); ++i ) {
            const auto &s = prev_lights[i];
            if( same_size && cur_lights[i] == s ) {
                continue;
            }
            ccb::domains::maps::set_lightmap_cache_dirty( map_self, s.pos.z() );
        }
        for( std::size_t i = 0; i < cur_lights.size(); ++i ) {
            const auto &s = cur_lights[i];
            if( same_size && prev_lights[i] == s ) {
                continue;
            }
            ccb::domains::maps::set_lightmap_cache_dirty( map_self, s.pos.z() );
        }
        prev_lights.swap( cur_lights );
    }
}

double map_cache_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        if( raw == nullptr || raw[0] == '\0' ) {
            return 0.0;
        }
        char *end = nullptr;
        const double val = std::strtod( raw, &end );
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }
    ();
    return threshold;
}

template<typename Fn>
double timed_cache_ms( const double slow_ms, Fn &&fn )
{
    if( slow_ms <= 0.0 ) {
        fn();
        return 0.0;
    }
    const auto t0 = std::chrono::steady_clock::now();
    fn();
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - t0 ).count();
}

struct MapCacheDetailProbe {
    double slow_ms = map_cache_slow_threshold_ms();
    std::chrono::steady_clock::time_point t0 = slow_ms > 0.0 ? std::chrono::steady_clock::now()
            : std::chrono::steady_clock::time_point{};
    double outside_ms = 0.0;
    double transp_ms = 0.0;
    double floor_ms = 0.0;
    double veh_ov_ms = 0.0;
    double vtransp_ms = 0.0;
    double seen_ms = 0.0;
    double lightmap_ms = 0.0;
    std::size_t dirty_transp_sm = 0;
    int dirty_seen = 0;
    int dirty_floor = 0;
    bool dirty_vtransp = false;
    bool dirty_obs = false;
    bool dirty_lm = false;

    void sample_dirty_inputs( const map &map_self, const int zlev,
                              const int minz, const int maxz ) {
        dirty_lm = map_self.get_cache_lazy( zlev ) != nullptr &&
                   map_self.get_cache_lazy( zlev )->lightmap_dirty;
        if( slow_ms <= 0.0 ) {
            return;
        }
        for( int z = minz; z <= maxz; z++ ) {
            if( const level_cache *const lc = map_self.get_cache_lazy( z ) ) {
                dirty_transp_sm += lc->transparency_cache_dirty.count();
                dirty_seen += lc->seen_cache_dirty ? 1 : 0;
                dirty_floor += lc->floor_cache_dirty ? 1 : 0;
            }
        }
    }

    void report( const int zlev, const bool skip_lightmap ) const {
        if( slow_ms <= 0.0 ) {
            return;
        }
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - t0 ).count();
        if( total_ms < slow_ms ) {
            return;
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow map_cache_detail: z=" << zlev
                << " skip_lm=" << skip_lightmap
                << " total_ms=" << total_ms
                << " outside_ms=" << outside_ms
                << " transp_ms=" << transp_ms
                << " floor_ms=" << floor_ms
                << " veh_ov_ms=" << veh_ov_ms
                << " vtransp_ms=" << vtransp_ms
                << " seen_ms=" << seen_ms
                << " lightmap_ms=" << lightmap_ms
                << " dirty_transp_sm=" << dirty_transp_sm
                << " dirty_seen=" << dirty_seen
                << " dirty_floor=" << dirty_floor
                << " dirty_vtransp=" << dirty_vtransp
                << " dirty_obs=" << dirty_obs
                << " dirty_lm=" << dirty_lm;
    }
};

void update_map_cache_visibility_and_lights( map &map_self, const int zlev,
        bool seen_cache_dirty, MapCacheDetailProbe &probe )
{
    Character &u = map_self.world()->u();
    Character::moncam_cache_t mcache = ccb::domains::character::get_active_moncams( u );
    Character::moncam_cache_t diff;
    std::set_symmetric_difference( u.body_state().moncam_cache.begin(),
                                   u.body_state().moncam_cache.end(), mcache.begin(),
                                   mcache.end(), std::inserter( diff, diff.end() ) );
    bool camera_cache_dirty = !diff.empty();
    const Character &player_character = map_self.world()->player();
    const tripoint_abs_ms p = map_self.get_abs( ccb::domains::maps::observer_position( map_self,
                              player_character ) );
    const int sr = ccb::domains::character::unimpaired_range( u );
    const auto observer = std::make_pair( p, sr );
    probe.dirty_obs = !map_self.cache_state().previous_visibility_observer ||
                      *map_self.cache_state().previous_visibility_observer != observer ||
                      camera_cache_dirty;
    seen_cache_dirty |= probe.dirty_obs;
    probe.seen_ms = timed_cache_ms( probe.slow_ms, [&]() {
        if( seen_cache_dirty ) {
            if( map_self.inbounds( p ) ) {
                ccb::domains::maps::build_seen_cache( map_self, map_self.get_bub( p ), zlev, sr );
            }
            map_self.cache_state().previous_visibility_observer = observer;
            camera_cache_dirty = true;
            map_self.set_draw_points_cache_dirty();
        }
        if( camera_cache_dirty ) {
            u.body_state().moncam_cache = mcache;
            bool cumulative = seen_cache_dirty;
            for( Character::cached_moncam const &mon : u.body_state().moncam_cache ) {
                if( map_self.inbounds( mon.second ) ) {
                    const int range = mon.first->type->vision_day;
                    ccb::domains::maps::build_seen_cache( map_self, map_self.get_bub( mon.second ), mon.second.z(),
                                                          range, cumulative,
                                                          true, std::max( MAX_VIEW_DISTANCE - range, 0 ) );
                    cumulative = true;
                }
            }
        }
        update_character_light_cache( map_self, player_character );
    } );
}
} // namespace

void ccb::domains::maps::build_map_cache( map &map_self, const int zlev, bool skip_lightmap )
{
    CATA_PROFILE_SCOPE();
    MapCacheDetailProbe probe;
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : zlev;
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : zlev;
    probe.sample_dirty_inputs( map_self, zlev, minz, maxz );
    bool seen_cache_dirty = false;
    bool transparency_cache_was_dirty = false;
    std::array<std::bitset<MAPSIZE *MAPSIZE>, OVERMAP_LAYERS> dirty_transp_sm{};
    std::array<bool, OVERMAP_LAYERS> pre_veh_ov_dirty{};
    std::array<bool, OVERMAP_LAYERS> pre_outside_dirty{};
    std::array<bool, OVERMAP_LAYERS> floor_was_dirty{};
    for( int z = minz; z <= maxz; z++ ) {
        const int layer = map_self.layer_for_z( z );
        const level_cache *const pre_ch = map_self.get_cache_lazy( z );
        if( layer >= 0 && layer < OVERMAP_LAYERS ) {
            if( pre_ch != nullptr ) {
                dirty_transp_sm[layer] = pre_ch->transparency_cache_dirty;
                pre_veh_ov_dirty[layer] = pre_ch->vehicle_overlay_dirty;
                pre_outside_dirty[layer] = pre_ch->outside_cache_dirty;
                floor_was_dirty[layer] = pre_ch->floor_cache_dirty;
            } else {
                dirty_transp_sm[layer].set();
                pre_veh_ov_dirty[layer] = true;
                pre_outside_dirty[layer] = true;
                floor_was_dirty[layer] = true;
            }
        }
        probe.outside_ms += timed_cache_ms( probe.slow_ms, [&]() {
            ccb::domains::maps::build_outside_cache( map_self, z );
        } );
        probe.transp_ms += timed_cache_ms( probe.slow_ms, [&]() {
            transparency_cache_was_dirty |= ccb::domains::maps::build_transparency_cache( map_self, z );
        } );
        bool floor_cache_was_dirty = false;
        probe.floor_ms += timed_cache_ms( probe.slow_ms, [&]() {
            floor_cache_was_dirty = ccb::domains::maps::build_floor_cache( map_self, z );
        } );
        if( layer >= 0 && layer < OVERMAP_LAYERS ) {
            floor_was_dirty[layer] = floor_was_dirty[layer] || floor_cache_was_dirty;
        }
        seen_cache_dirty |= floor_cache_was_dirty || map_self.get_cache( z ).seen_cache_dirty;
    }
    bool vehicle_overlay_changed = false;
    probe.veh_ov_ms = timed_cache_ms( probe.slow_ms, [&]() {
        vehicle_overlay_changed = ccb::internal::map_split::update_vehicle_overlays_for_cache(
                                      map_self, minz, maxz, dirty_transp_sm,
                                      pre_veh_ov_dirty, pre_outside_dirty, floor_was_dirty );
    } );
    seen_cache_dirty |= vehicle_overlay_changed;
    probe.vtransp_ms = timed_cache_ms( probe.slow_ms, [&]() {
        for( int z = minz; z <= maxz; z++ ) {
            const bool vt = ccb::domains::maps::build_vision_transparency_cache( map_self, z );
            probe.dirty_vtransp |= vt;
            seen_cache_dirty |= vt;
        }
    } );
    if( seen_cache_dirty || transparency_cache_was_dirty ) {
        map_self.cache_state().skew_vision_cache.clear();
        map_self.cache_state().skew_vision_wo_fields_cache.clear();
    }
    if( map_self.world() != nullptr && map_self.world()->primary_avatar() != nullptr &&
        map_self.world()->primary_character() != nullptr ) {
        update_map_cache_visibility_and_lights( map_self, zlev, seen_cache_dirty, probe );
    }
    if( !skip_lightmap ) {
        probe.lightmap_ms = timed_cache_ms( probe.slow_ms, [&]() {
            ccb::domains::maps::generate_lightmap( map_self, zlev );
        } );
    }
    probe.report( zlev, skip_lightmap );
}
