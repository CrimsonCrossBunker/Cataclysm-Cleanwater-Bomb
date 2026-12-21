#include "map_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/creatures/monster.h"

static const efftype_id effect_haslight( "haslight" );
static const efftype_id effect_onfire( "onfire" );


void map::set_transparency_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        if( level_cache *const cache = get_cache_lazy( zlev ) ) {
            cache->transparency_cache_dirty.set();
        }
        ++cache_state_.lightmap_revision_;
        ccb::domains::maps::set_lightmap_cache_dirty_below( *this,  zlev );
    }
}


void map::set_transparency_cache_dirty( const tripoint_bub_ms &p, bool field )
{
    if( inbounds( p ) ) {
        const tripoint_bub_sm smp = coords::project_to<coords::sm>( p );
        if( level_cache *const cache = get_cache_lazy( smp.z() ) ) {
            cache->transparency_cache_dirty.set( smp.x() * MAPSIZE + smp.y() );
        }
        ++cache_state_.lightmap_revision_;
        ccb::domains::maps::set_lightmap_cache_dirty_below( *this,  smp.z() );
        if( !field && world() != nullptr && world()->creatures() != nullptr ) {
            world()->creatures()->invalidate_reachability_cache();
        }
    }
}


void map::set_seen_cache_dirty( const tripoint_bub_ms &change_location )
{
    if( inbounds( change_location ) ) {
        level_cache *const cache = get_cache_lazy( change_location.z() );
        if( cache == nullptr || cache->seen_cache_dirty ) {
            return;
        }
        if( cache->seen_cache[change_location.x()][change_location.y()] != 0.0 ||
            cache->camera_cache[change_location.x()][change_location.y()] != 0.0 ) {
            cache->seen_cache_dirty = true;
        }
    }
}


void map::set_seen_cache_dirty( const int zlevel )
{
    if( inbounds_z( zlevel ) ) {
        level_cache &cache = get_cache( zlevel );
        cache.seen_cache_dirty = true;
    }
}


void map::set_draw_points_cache_dirty()
{
    // Saturation keeps all observers dirty instead of wrapping to a version
    // they may have already acknowledged.
    if( cache_state_.draw_cache_revision_ != std::numeric_limits<uint64_t>::max() ) {
        ++cache_state_.draw_cache_revision_;
    }
}


void map::set_outside_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        if( level_cache *const cache = get_cache_lazy( zlev ) ) {
            cache->outside_cache_dirty = true;
        }
        ccb::domains::maps::set_lightmap_cache_dirty_below( *this,  zlev );
    }
}


void map::set_floor_cache_dirty( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        get_cache( zlev ).floor_cache_dirty = true;
        ccb::domains::maps::set_lightmap_cache_dirty_below( *this,  zlev );
    }
}


void ccb::domains::maps::set_lightmap_cache_dirty( map &map_self,  const int zlev )
{
    if( map_self.inbounds_z( zlev ) ) {
        if( level_cache *const cache = map_self.get_cache_lazy( zlev ) ) {
            cache->lightmap_dirty = true;
            ++map_self.cache_state().lightmap_revision_;
        }
    }
}


void ccb::domains::maps::set_lightmap_cache_dirty_below( map &map_self,  const int zlev )
{
    for( int z = zlev; z >= map_self.min_z(); z-- ) {
        if( map_self.inbounds_z( z ) ) {
            if( level_cache *const cache = map_self.get_cache_lazy( z ) ) {
                cache->lightmap_dirty = true;
                ++map_self.cache_state().lightmap_revision_;
            }
        }
    }
}


bool ccb::domains::maps::memory_cache_dec_is_dirty( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_dec_is_dirty called on out of bounds position" );
        return true;
    }
    const level_cache *const cache = map_self.get_cache_lazy( p.z() );
    return cache == nullptr || !cache->map_memory_cache_dec[p.x() + p.y() * MAPSIZE_Y];
}


void ccb::domains::maps::memory_cache_dec_set_dirty( const map &map_self,  const tripoint_bub_ms &p,
        bool value )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_dec_set_dirty called on out of bounds position" );
        return;
    }
    level_cache *const cache = value ? map_self.get_cache_lazy( p.z() ) : &map_self.get_cache( p.z() );
    if( cache != nullptr ) {
        cache->map_memory_cache_dec[p.x() + p.y() * MAPSIZE_Y] = !value;
    }
}


bool ccb::domains::maps::memory_cache_ter_is_dirty( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_ter_is_dirty called on out of bounds position" );
        return true;
    }
    const level_cache *const cache = map_self.get_cache_lazy( p.z() );
    return cache == nullptr || !cache->map_memory_cache_ter[p.x() + p.y() * MAPSIZE_Y];
}


void ccb::domains::maps::memory_cache_ter_set_dirty( const map &map_self,  const tripoint_bub_ms &p,
        bool value )
{
    if( !map_self.inbounds( p ) ) {
        debugmsg( "memory_cache_ter_set_dirty called on out of bounds position" );
        return;
    }
    level_cache *const cache = value ? map_self.get_cache_lazy( p.z() ) : &map_self.get_cache( p.z() );
    if( cache != nullptr ) {
        cache->map_memory_cache_ter[p.x() + p.y() * MAPSIZE_Y] = !value;
    }
}


void ccb::domains::maps::memory_clear_vehicle_points( const map &map_self,  const vehicle &veh )
{
    Character *const player_character = map_self.world() != nullptr ? map_self.world()->primary_avatar()
                                        : nullptr;
    if( player_character == nullptr ) {
        return;
    }
    for( const tripoint_abs_ms &p : veh.get_points() ) {
        if( !map_self.inbounds( p ) ) {
            continue;
        }
        ccb::domains::maps::memory_cache_dec_set_dirty( map_self,  map_self.get_bub( p ), true );
        ccb::domains::character::memorize_clear_decoration( *player_character, p, "vp_" );
    }
}


void map::invalidate_map_cache( const int zlev )
{
    if( inbounds_z( zlev ) ) {
        level_cache &ch = get_cache( zlev );
        ch.floor_cache_dirty = true;
        ch.seen_cache_dirty = true;
        ch.outside_cache_dirty = true;
        ch.lightmap_dirty = true;
        ++cache_state_.lightmap_revision_;
        set_transparency_cache_dirty( zlev );
    }
}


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
    auto *ch_lazy = map_self.get_cache_lazy( zlev );
    if( !ch_lazy || !ch_lazy->outside_cache_dirty ) {
        return;
    }
    level_cache &ch = *ch_lazy;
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
    auto *ch_lazy = map_self.get_cache_lazy( zlev );
    if( !ch_lazy || !ch_lazy->floor_cache_dirty ) {
        return false;
    }
    level_cache &ch = *ch_lazy;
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
    return map_self.supports_zlevels();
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


static void vehicle_caching_internal( level_cache &zch, const vpart_reference &vp, vehicle &v,
                                      const tripoint_bub_ms &part_pos )
{
    auto &outside_cache = zch.outside_cache;
    auto &transparency_cache = zch.transparency_cache;
    auto &floor_cache = zch.floor_cache;

    const size_t part = vp.part_index();

    bool vehicle_is_opaque = vp.has_feature( VPFLAG_OPAQUE ) && !vp.part().is_broken();

    if( vehicle_is_opaque ) {
        int dpart = v.part_with_feature( part, VPFLAG_OPENABLE, true );
        if( dpart < 0 || !v.part( dpart ).open ) {
            transparency_cache[part_pos.x()][part_pos.y()] = LIGHT_TRANSPARENCY_SOLID;
        } else {
            vehicle_is_opaque = false;
        }
    }

    if( vehicle_is_opaque || vp.is_inside() ) {
        outside_cache[part_pos.x()][part_pos.y()] = false;
    }

    if( ( vp.has_feature( VPFLAG_BOARDABLE ) && !vp.part().is_broken() ) ||
        ( v.is_subtile() && v.can_stand_on_part( static_cast<int>( vp.part_index() ) ) ) ) {
        if( v.is_subtile() ) {
            zch.vehicle_roof_cache[part_pos.x()][part_pos.y()] = true;
        } else {
            floor_cache[part_pos.x()][part_pos.y()] = true;
        }
    }
}


void ccb::domains::maps::do_vehicle_caching( map &map_self,  int z )
{
    level_cache *ch = map_self.get_cache_lazy( z );
    if( !ch ) {
        return;
    }
    for( vehicle *v : ch->vehicle_list ) {
        for( const vpart_reference &vp : v->get_all_parts_with_fakes() ) {
            const tripoint_bub_ms part_pos = v->bub_part_pos( map_self, vp.part() );
            if( !map_self.inbounds( part_pos.xy() ) ) {
                continue;
            }
            vehicle_caching_internal( map_self.get_cache( part_pos.z() ), vp, *v, part_pos );
            if( part_pos.z() < map_self.max_z() &&
                ( vp.has_feature( VPFLAG_ROOF ) || vp.has_feature( VPFLAG_OPAQUE ) ) ) {
                level_cache &above = map_self.get_cache( part_pos.z() + 1 );
                if( v->is_subtile() ) {
                    above.vehicle_roof_cache[part_pos.x()][part_pos.y()] = true;
                } else {
                    above.floor_cache[part_pos.x()][part_pos.y()] = true;
                }
            }
        }
    }
}


namespace
{
bool collect_vehicle_overlay_dirty( map &map_self, const int minz, const int maxz,
                                    std::size_t &vehicle_index )
{
    bool dirty = false;
    auto &versions = map_self.cache_state().vehicle_overlay_versions_;
    for( int z = minz; z <= maxz; z++ ) {
        const level_cache *cache = map_self.get_cache_lazy( z );
        if( !cache ) {
            dirty = true;
            continue;
        }
        dirty |= cache->vehicle_overlay_dirty || cache->outside_cache_dirty ||
                 cache->floor_cache_dirty || cache->transparency_cache_dirty.any();
        for( const vehicle *veh : cache->vehicle_list ) {
            const auto version = std::make_pair( veh, veh->map_cache_revision );
            if( vehicle_index == versions.size() ) {
                versions.push_back( version );
                dirty = true;
            } else if( versions[vehicle_index] != version ) {
                versions[vehicle_index] = version;
                dirty = true;
            }
            dirty |= veh->map_cache_revision == UINT64_MAX;
            ++vehicle_index;
        }
    }
    return dirty;
}

void update_character_light_cache( map &map_self, const Character &player_character )
{
    CATA_PROFILE_SCOPE_NAMED( "map.character_light_cache" );
    map_self.cache_state().current_char_lights.clear();
    const auto record_light = [&map_self]( const Character & ch ) {
        float light = ccb::domains::character::active_light( ch );
        if( ch.has_effect( effect_onfire ) ) {
            light += 8.0f;
        } else if( ch.has_effect( effect_haslight ) ) {
            light += 4.0f;
        }
        // A non-emitting character cannot change the lightmap by moving.
        // Still track all emitting characters so movement and extinction invalidate it.
        if( light != 0.0f ) {
            map_self.cache_state().current_char_lights.push_back( { light, ch.pos_bub() } );
        }
    };

    record_light( player_character );
    if( creature_tracker *const creatures = map_self.world()->creatures() ) {
        for( const npc &guy : creatures->all_npcs() ) {
            record_light( guy );
        }
    }
    if( map_self.cache_state().current_char_lights != map_self.cache_state().cached_char_lights ) {
        for( const ccb::domains::maps::MapCacheState::char_light_state &s :
             map_self.cache_state().cached_char_lights ) {
            ccb::domains::maps::set_lightmap_cache_dirty( map_self, s.pos.z() );
        }
        for( const ccb::domains::maps::MapCacheState::char_light_state &s :
             map_self.cache_state().current_char_lights ) {
            ccb::domains::maps::set_lightmap_cache_dirty( map_self, s.pos.z() );
        }
        map_self.cache_state().cached_char_lights.swap( map_self.cache_state().current_char_lights );
    }
}
} // namespace

void ccb::domains::maps::build_map_cache( map &map_self, const int zlev, bool skip_lightmap )
{
    CATA_PROFILE_SCOPE();
    const int minz = map_self.supports_zlevels() ? map_self.min_z() : zlev;
    const int maxz = map_self.supports_zlevels() ? map_self.max_z() : zlev;
    bool seen_cache_dirty = false;
    bool transparency_cache_was_dirty = false;
    bool camera_cache_dirty = false;
    std::size_t vehicle_index = 0;
    bool vehicle_overlay_dirty = collect_vehicle_overlay_dirty(
                                     map_self, minz, maxz, vehicle_index );
    for( int z = minz; z <= maxz; z++ ) {
        ccb::domains::maps::build_outside_cache( map_self, z );
        transparency_cache_was_dirty |= ccb::domains::maps::build_transparency_cache( map_self, z );
        bool floor_cache_was_dirty = ccb::domains::maps::build_floor_cache( map_self, z );
        vehicle_overlay_dirty |= map_self.get_cache( z ).vehicle_overlay_dirty;
        seen_cache_dirty |= floor_cache_was_dirty;
        seen_cache_dirty |= map_self.get_cache( z ).seen_cache_dirty;
    }
    auto &versions = map_self.cache_state().vehicle_overlay_versions_;
    vehicle_overlay_dirty |= vehicle_index != versions.size();
    versions.resize( vehicle_index );
    // Reapply overlays after all terrain caches, including floors on adjacent levels.
    if( vehicle_overlay_dirty ) {
        for( int z = minz; z <= maxz; z++ ) {
            map_self.get_cache( z ).vehicle_roof_cache.fill( false );
        }
        for( int z = minz; z <= maxz; z++ ) {
            ccb::domains::maps::do_vehicle_caching( map_self, z );
        }
        for( int z = minz; z <= maxz; z++ ) {
            map_self.get_cache( z ).vehicle_overlay_dirty = false;
        }
    }
    for( int z = minz; z <= maxz; z++ ) {
        seen_cache_dirty |= ccb::domains::maps::build_vision_transparency_cache( map_self,  z );
    }

    if( seen_cache_dirty || transparency_cache_was_dirty ) {
        map_self.cache_state().skew_vision_cache.clear();
        map_self.cache_state().skew_vision_wo_fields_cache.clear();
    }
    if( map_self.world() == nullptr || map_self.world()->primary_avatar() == nullptr ||
        map_self.world()->primary_character() == nullptr ) {
        if( !skip_lightmap ) {
            ccb::domains::maps::generate_lightmap( map_self, zlev );
        }
        return;
    }
    Character &u = map_self.world()->u();
    Character::moncam_cache_t mcache = ccb::domains::character::get_active_moncams( u );
    Character::moncam_cache_t diff;
    std::set_symmetric_difference( u.body_state().moncam_cache.begin(),
                                   u.body_state().moncam_cache.end(), mcache.begin(),
                                   mcache.end(), std::inserter( diff, diff.end() ) );
    camera_cache_dirty |= !diff.empty();
    const Character &player_character = map_self.world()->player();
    const tripoint_abs_ms p = map_self.get_abs( ccb::domains::maps::observer_position( map_self,
                              player_character ) );
    int const sr = ccb::domains::character::unimpaired_range( u );
    const auto observer = std::make_pair( p, sr );
    seen_cache_dirty |= !map_self.cache_state().previous_visibility_observer ||
                        *map_self.cache_state().previous_visibility_observer != observer || camera_cache_dirty;
    if( seen_cache_dirty ) {
        if( map_self.inbounds( p ) ) {
            ccb::domains::maps::build_seen_cache( map_self,  map_self.get_bub( p ), zlev, sr );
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
                int const range = mon.first->type->vision_day;
                ccb::domains::maps::build_seen_cache( map_self,  map_self.get_bub( mon.second ), mon.second.z(),
                                                      range, cumulative,
                                                      true, std::max( MAX_VIEW_DISTANCE - range, 0 ) );
                cumulative = true;
            }
        }
    }
    // Detect character/NPC light changes reactively.
    // Covers equipment, effects, trade/dialogue mutations, and position changes.
    update_character_light_cache( map_self, player_character );

    if( !skip_lightmap ) {
        ccb::domains::maps::generate_lightmap( map_self,  zlev );
    }
}
