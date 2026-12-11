#include "legacy_frontends/render3d/render3d_distant_terrain.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <list>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/player_session_state.h"
#include "domains/game/worldfactory.h"
#include "domains/map/current_map.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_memory.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/map/tinymap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/omdata.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render3d/render3d_entity_tint.h"
#include "legacy_frontends/render3d/render3d_postprocess.h"
#include "session/multiplayer/mp_gamestate.h"

namespace render3d::detail
{

namespace
{

constexpr size_t FAR_TERRAIN_CACHE_MAX_SUBMAPS = 32768;
constexpr size_t FAR_SOURCE_WORK_PER_FRAME = 4;
constexpr double FAR_SOURCE_TIME_BUDGET_MS = 2.0;

using distant_lru_list = std::list<tripoint_abs_sm>;

struct distant_terrain_snapshot {
    std::vector<ter_id> terrain;
    ter_id uniform_terrain;
    std::pair<uint64_t, uint64_t> geometry_stamp;
    distant_lru_list::iterator lru_order;
    uint64_t last_used = 0;
    bool open_air = false;

    ter_id terrain_at( const point_sm_ms &p ) const {
        return terrain.empty() ? uniform_terrain : terrain[p.y() * SEEX + p.x()];
    }
};

struct structure_traits {
    sprite_info ground_sprite;
    sprite_info object_sprite;
    std::array<float, 3> ground_color{};
    std::array<float, 3> object_color{};
    bool no_floor = false;
    bool draw_floor = false;
    bool floor_overlay = false;
    bool is_tree = false;
    bool is_shrub = false;
    bool is_wall = false;
};

struct structure_traits_cache {
    std::vector<std::optional<structure_traits>> entries;

    const structure_traits &get_or_build( cata_tiles *tiles, const ter_t &t,
                                          const tripoint_bub_ms &p ) {
        const ter_id id( t.id );
        const size_t index = static_cast<size_t>( id.to_i() );
        if( index >= entries.size() ) {
            entries.resize( index + 1 );
        }
        std::optional<structure_traits> &cached = entries[index];
        if( cached ) {
            return *cached;
        }
        structure_traits traits;
        traits.no_floor = t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
        traits.draw_floor = !traits.no_floor && !skip_untextured_terrain_surface( t );
        traits.is_tree = t.has_flag( "TREE" );
        traits.is_shrub = t.has_flag( "SHRUB" );
        const bool is_panel = door_or_window( t ) || wall_opening( t );
        const bool is_fence = !is_panel && t.has_flag( "THIN_OBSTACLE" );
        const bool is_upright = upright_equipment_terrain( t );
        traits.is_wall = !traits.is_tree && !traits.is_shrub && !is_panel && !is_fence &&
                         !is_upright && t.movecost == 0;
        const int subtile = traits.is_wall ? SUBTILE_EDGE : -1;
        const int rota = traits.is_wall ? 1 : 0;
        sprite_lookup_3d layers;
        lookup_sprite_layers_3d( tiles, id.id().str(), TILE_CATEGORY::TERRAIN, p,
                                 subtile, rota, traits.is_wall, layers );
        traits.ground_sprite = layers.bg_tex ? layers.bg : layers.fg;
        traits.ground_sprite.u0 = traits.ground_sprite.gu0;
        traits.ground_sprite.v0 = traits.ground_sprite.gv0;
        traits.ground_sprite.u1 = traits.ground_sprite.gu1;
        traits.ground_sprite.v1 = traits.ground_sprite.gv1;
        traits.object_sprite = layers.fg;
        const auto color_for = [&t]( const sprite_info & spr ) {
            const float base = spr.atlas ? 1.0f : 0.45f;
            std::array<float, 3> color{ base * 0.78f, base * 0.88f, base };
            if( !spr.atlas ) {
                grade_fallback_color( t.color_grading, color[0], color[1], color[2] );
            }
            return color;
        };
        traits.ground_color = color_for( traits.ground_sprite );
        traits.object_color = color_for( traits.object_sprite );
        const bool plain_floor = traits.draw_floor && !traits.is_tree && !traits.is_shrub &&
                                 !is_panel && !is_fence && !is_upright && !traits.is_wall;
        traits.floor_overlay = plain_floor && layers.bg_tex && layers.fg_tex;
        cached.emplace( std::move( traits ) );
        return *cached;
    }
};

struct gray_los_cache {
    const WORLD *world = nullptr;
    std::string dimension;
    std::optional<tripoint_abs_ms> origin;
    uint64_t generation = 0;
    std::unordered_map<tripoint_abs_ms, bool> results;

    void sync_frame( const WORLD *cur_world, const std::string &cur_dim,
                     const tripoint_abs_ms &cur_origin, const uint64_t seen_gen ) {
        if( world == cur_world && dimension == cur_dim &&
            origin == cur_origin && generation == seen_gen ) {
            return;
        }
        world = cur_world;
        dimension = cur_dim;
        origin = cur_origin;
        generation = seen_gen;
        results.clear();
    }

    bool is_visible( const map &here, const avatar &you, const tripoint_bub_ms &observer_pos,
                     const tripoint_abs_ms &target ) {
        if( you.sight_range( here.ambient_light_at( observer_pos ) ) < MAX_VIEW_DISTANCE ) {
            return false;
        }
        const auto cached = results.find( target );
        if( cached != results.end() ) {
            ++g_profile.far_los_hits;
            return cached->second;
        }
        ++g_profile.far_los_calls;
        const tripoint_bub_ms target_bub = here.get_bub( target );
        const point d( target_bub.x() - observer_pos.x(), target_bub.y() - observer_pos.y() );
        const int steps = std::max( std::abs( d.x ), std::abs( d.y ) );
        if( steps == 0 ) {
            return results.emplace( target, true ).first->second;
        }
        const level_cache &sight_cache = here.get_cache_ref( observer_pos.z() );
        for( int i = 1; i <= steps; ++i ) {
            const point xy( observer_pos.x() + static_cast<int>( std::lround(
                                static_cast<double>( d.x ) * i / steps ) ),
                            observer_pos.y() + static_cast<int>( std::lround(
                                        static_cast<double>( d.y ) * i / steps ) ) );
            const point relative = xy - point( observer_pos.x(), observer_pos.y() );
            if( relative.x * relative.x + relative.y * relative.y > VIEW_RADIUS * VIEW_RADIUS ) {
                break;
            }
            const tripoint_bub_ms p( xy.x, xy.y, observer_pos.z() );
            if( !here.inbounds( p ) ||
                ( sight_cache.seen_cache[xy.x][xy.y] <= 0.0f &&
                  sight_cache.camera_cache[xy.x][xy.y] <= 0.0f ) ) {
                return results.emplace( target, false ).first->second;
            }
        }
        return results.emplace( target, true ).first->second;
    }
};

struct far_terrain_state {
    uint64_t frame = 0;
    const WORLD *cache_world = nullptr;
    std::string cache_dimension;
    std::unordered_map<tripoint_abs_sm, distant_terrain_snapshot> cache;
    distant_lru_list lru;
    std::list<tripoint_abs_sm> pending;
    std::unordered_set<tripoint_abs_sm> pending_set;
    std::unordered_set<tripoint_abs_sm> missing;
    uint64_t missing_revision = 0;
    tripoint_abs_sm queue_center;
    bool queue_center_valid = false;

    void begin_frame( const WORLD *current_world, const std::string &current_dimension ) {
        ++frame;
        if( cache_world != current_world || cache_dimension != current_dimension ) {
            cache_world = current_world;
            cache_dimension = current_dimension;
            cache.clear();
            lru.clear();
            pending.clear();
            pending_set.clear();
            missing.clear();
            missing_revision = 0;
            queue_center_valid = false;
        }
        const uint64_t buffer_revision = MAPBUFFER.content_revision();
        if( missing_revision != buffer_revision ) {
            missing_revision = buffer_revision;
            missing.clear();
        }
    }

    template<typename Iter>
    void touch_snapshot( Iter entry ) {
        entry->second.last_used = frame;
        lru.splice( lru.end(), lru, entry->second.lru_order );
    }

    const distant_terrain_snapshot *capture_snapshot( const tripoint_abs_sm &p, const submap &sm ) {
        auto existing = cache.find( p );
        const std::pair<uint64_t, uint64_t> stamp = sm.geometry_stamp();
        if( existing != cache.end() && existing->second.geometry_stamp == stamp ) {
            touch_snapshot( existing );
            return &existing->second;
        }
        if( existing == cache.end() && cache.size() >= FAR_TERRAIN_CACHE_MAX_SUBMAPS ) {
            const auto oldest = lru.begin();
            if( oldest == lru.end() ) {
                return nullptr;
            }
            const auto cached = cache.find( *oldest );
            if( cached == cache.end() || cached->second.last_used == frame ) {
                return nullptr;
            }
            cache.erase( cached );
            lru.erase( oldest );
        }
        if( existing == cache.end() ) {
            existing = cache.try_emplace( p ).first;
            lru.push_back( p );
            existing->second.lru_order = std::prev( lru.end() );
        }
        distant_terrain_snapshot &snapshot = existing->second;
        snapshot.geometry_stamp = stamp;
        snapshot.terrain.clear();
        snapshot.open_air = false;
        if( sm.is_uniform() ) {
            snapshot.uniform_terrain = sm.get_ter( point_sm_ms::zero );
            snapshot.open_air = snapshot.uniform_terrain &&
                                snapshot.uniform_terrain->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
        } else {
            snapshot.terrain.resize( SEEX * SEEY );
            for( int y = 0; y < SEEY; ++y ) {
                for( int x = 0; x < SEEX; ++x ) {
                    snapshot.terrain[y * SEEX + x] = sm.get_ter( point_sm_ms( x, y ) );
                }
            }
        }
        missing.erase( p );
        touch_snapshot( existing );
        return &snapshot;
    }

    const distant_terrain_snapshot *snapshot_for( const map &here, const tripoint_abs_sm &p ) {
        const auto cached = cache.find( p );
        if( cached != cache.end() && !here.has_loaded_submap( p ) ) {
            touch_snapshot( cached );
            return &cached->second;
        }
        const submap *resident = MAPBUFFER.get_submap_if_loaded( p );
        if( resident && ( cached == cache.end() ||
                          cached->second.geometry_stamp != resident->geometry_stamp() ) ) {
            return capture_snapshot( p, *resident );
        }
        if( cached != cache.end() ) {
            touch_snapshot( cached );
            return &cached->second;
        }
        return nullptr;
    }

    void queue_source( const tripoint_abs_sm &p ) {
        if( cache.count( p ) == 0 && missing.count( p ) == 0 &&
            pending_set.insert( p ).second ) {
            pending.push_back( p );
        }
    }

    void refresh_queue_for_center( const tripoint_abs_sm &center_sm,
                                   const tripoint_abs_ms &center_abs,
                                   const int far_z_min, const int far_z_max ) {
        if( queue_center_valid && queue_center == center_sm ) {
            return;
        }
        queue_center = center_sm;
        queue_center_valid = true;
        for( auto it = pending.begin(); it != pending.end(); ) {
            const tripoint_abs_ms abs = project_to<coords::ms>( *it );
            const point d( abs.x() - center_abs.x(), abs.y() - center_abs.y() );
            const int range2 = d.x * d.x + d.y * d.y;
            if( cache.count( *it ) != 0 || missing.count( *it ) != 0 ||
                it->z() < far_z_min || it->z() > far_z_max ||
                range2 <= VIEW_RADIUS * VIEW_RADIUS ||
                range2 > FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS ) {
                pending_set.erase( *it );
                it = pending.erase( it );
            } else {
                ++it;
            }
        }
        const auto queue_distance = [&]( const tripoint_abs_sm & p ) {
            const tripoint_abs_ms abs = project_to<coords::ms>( p );
            const point d( abs.x() - center_abs.x(), abs.y() - center_abs.y() );
            return d.x * d.x + d.y * d.y;
        };
        pending.sort( [&]( const tripoint_abs_sm & a, const tripoint_abs_sm & b ) {
            const int a_distance = queue_distance( a );
            const int b_distance = queue_distance( b );
            if( a_distance != b_distance ) {
                return a_distance < b_distance;
            }
            if( ( a.z() == 0 ) != ( b.z() == 0 ) ) {
                return a.z() == 0;
            }
            if( a.z() != b.z() ) {
                return a.z() < b.z();
            }
            if( a.x() != b.x() ) {
                return a.x() < b.x();
            }
            return a.y() < b.y();
        } );
    }

    void capture_omt_column_snapshots( const tripoint_abs_sm &quad_base ) {
        for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
            for( int dx = 0; dx <= 1; ++dx ) {
                for( int dy = 0; dy <= 1; ++dy ) {
                    const tripoint_abs_sm pos = quad_base + tripoint_rel_sm( dx, dy, z );
                    if( const submap *loaded = MAPBUFFER.get_submap_if_loaded( pos ) ) {
                        capture_snapshot( pos, *loaded );
                    }
                }
            }
        }
    }

    size_t load_non_resident_submap( map &here, const tripoint_abs_sm &sm_pos ) {
        const tripoint_abs_omt om_addr = project_to<coords::omt>( sm_pos );
        const tripoint_abs_sm quad_base = project_to<coords::sm>( om_addr );
        std::array<bool, 4> was_loaded{};
        for( int i = 0; i < 4; ++i ) {
            const tripoint_abs_sm pos = quad_base + point_rel_sm( i % 2, i / 2 );
            was_loaded[i] = MAPBUFFER.get_submap_if_loaded( pos ) != nullptr;
        }
        const submap *sm = MAPBUFFER.lookup_saved_submap( sm_pos );
        bool generated = false;
        if( !sm && sm_pos.z() == 0 ) {
            const oter_id &om_ter = overmap_buffer.ter_existing( om_addr );
            if( om_ter->has_uniform_terrain() ) {
                MAPBUFFER.generate_uniform_omt( sm_pos, om_ter );
                sm = MAPBUFFER.get_submap_if_loaded( sm_pos );
            }
            if( !sm && !here.inbounds( om_addr ) ) {
                smallmap tmp_map( here.world() );
                {
                    swap_map swap( *tmp_map.cast_to_map() );
                    tmp_map.main_cleanup_override( false );
                    tmp_map.generate( om_addr, calendar::turn, true );
                }
                generated = true;
                sm = MAPBUFFER.get_submap_if_loaded( sm_pos );
            }
        }
        const bool source_found = sm != nullptr;
        if( !source_found ) {
            missing.insert( sm_pos );
        }
        if( generated ) {
            capture_omt_column_snapshots( quad_base );
            MAPBUFFER.save_and_evict_omt_column( om_addr, here );
            return FAR_SOURCE_WORK_PER_FRAME;
        }
        for( int i = 0; i < 4; ++i ) {
            const tripoint_abs_sm pos = quad_base + point_rel_sm( i % 2, i / 2 );
            if( const submap *loaded = MAPBUFFER.get_submap_if_loaded( pos ) ) {
                capture_snapshot( pos, *loaded );
            }
            if( !was_loaded[i] ) {
                MAPBUFFER.evict_unmodified_submap( pos, here );
            }
        }
        return 1;
    }

    void process_source_queue( map &here, const avatar &you, const tripoint_bub_ms &observer_pos,
                              const tripoint_abs_ms &center_abs, const int cz,
                              const int far_z_min, const int far_z_max,
                              const view_frustum &frustum, gray_los_cache &los ) {
        size_t source_work = 0;
        const Uint64 source_begin = profile_ticks( true );
        for( auto next = pending.begin();
             next != pending.end() && source_work < FAR_SOURCE_WORK_PER_FRAME &&
             profile_ms( source_begin, profile_ticks( true ) ) < FAR_SOURCE_TIME_BUDGET_MS; ) {
            const tripoint_abs_sm sm_pos = *next;
            next = pending.erase( next );
            pending_set.erase( sm_pos );
            if( cache.count( sm_pos ) != 0 || missing.count( sm_pos ) != 0 ) {
                continue;
            }
            const tripoint_abs_ms sm_abs = project_to<coords::ms>( sm_pos );
            const point smd( sm_abs.x() - center_abs.x(), sm_abs.y() - center_abs.y() );
            const int range2 = smd.x * smd.x + smd.y * smd.y;
            const float wz = ( sm_pos.z() - cz ) * LEVEL_HEIGHT;
            if( sm_pos.z() < far_z_min || sm_pos.z() > far_z_max ||
                range2 <= VIEW_RADIUS * VIEW_RADIUS ||
                range2 > FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS ||
                !bounds_in_frustum( frustum, static_cast<float>( smd.x ),
                                    static_cast<float>( smd.y ),
                                    static_cast<float>( smd.x + SEEX ),
                                    static_cast<float>( smd.y + SEEY ), wz ) ||
                !los.is_visible( here, you, observer_pos,
                                 sm_abs + point_rel_ms( SEEX / 2, SEEY / 2 ) ) ) {
                continue;
            }
            if( const submap *resident = MAPBUFFER.get_submap_if_loaded( sm_pos ) ) {
                capture_snapshot( sm_pos, *resident );
                ++source_work;
                continue;
            }
            source_work += load_non_resident_submap( here, sm_pos );
        }
        missing_revision = MAPBUFFER.content_revision();
        g_profile.far_source_ms = profile_ms( source_begin, profile_ticks( true ) );
        g_profile.far_pending = pending.size();
        g_profile.far_cache_size = cache.size();
    }
};

bool gather_structure_tile( cata_tiles *tiles, structure_traits_cache &traits_cache,
                            bucket_collector &collector, const ter_t &t,
                            const tripoint_bub_ms &p, const point d, const float wz,
                            int &count )
{
    const structure_traits &traits = traits_cache.get_or_build( tiles, t, p );
    if( traits.no_floor && !traits.is_tree && !traits.is_shrub ) {
        return false;
    }
    bool drew = false;
    if( traits.draw_floor && count < MAX_DRAW_INSTANCES ) {
        const auto &color = traits.ground_color;
        std::vector<float> &v = collector.for_mode( MODE_BOX, traits.ground_sprite.atlas );
        push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                           wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK,
                           traits.ground_sprite, color[0], color[1], color[2], true );
        ++count;
        drew = true;
    }
    if( traits.floor_overlay && count < MAX_DRAW_INSTANCES ) {
        const auto &color = traits.object_color;
        std::vector<float> &v = collector.for_mode( MODE_FLATQUAD, traits.object_sprite.atlas );
        push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                           wz + 0.004f, 1.0f, 1.0f, 1.0f, traits.object_sprite,
                           color[0], color[1], color[2] );
        ++count;
        drew = true;
    }
    if( traits.is_wall && count < MAX_DRAW_INSTANCES ) {
        const auto &color = traits.object_color;
        std::vector<float> &v = collector.for_mode( MODE_BOX, traits.object_sprite.atlas );
        push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ), wz,
                           1.0f, 1.0f, WALL_HEIGHT, traits.object_sprite,
                           color[0], color[1], color[2], true );
        mark_same_level_wall( v, wz == 0.0f );
        ++count;
        drew = true;
    }
    if( ( traits.is_tree || traits.is_shrub ) && count < MAX_DRAW_INSTANCES ) {
        const float height = traits.is_shrub ? SHRUB_HEIGHT : TREE_HEIGHT;
        const auto &color = traits.object_color;
        std::vector<float> &v = collector.for_mode( MODE_XQUAD, traits.object_sprite.atlas );
        push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                           wz - height * traits.object_sprite.base_drop, 1.0f, 1.0f, height,
                           traits.object_sprite, color[0], color[1], color[2],
                           traits.object_sprite.atlas == nullptr );
        ++count;
        drew = true;
    }
    return drew;
}

void gather_distant_submap(
    cata_tiles *tiles, map &here, const avatar &you, far_terrain_state &state,
    structure_traits_cache &traits_cache, bucket_collector &collector,
    const distant_memory_tile_fn &emit_memory_tile, const view_frustum &frustum,
    const tripoint_abs_sm &sm_pos, const point smd, const int cz, const float wz,
    const uint8_t frustum_state, const bool gray_visible, const bool memory_visible,
    const bool memory_possible, int &count )
{
    ++g_profile.far_submaps;
    const tripoint_abs_ms sm_abs = project_to<coords::ms>( sm_pos );
    const distant_terrain_snapshot *snapshot = state.snapshot_for( here, sm_pos );
    if( !snapshot && gray_visible ) {
        state.queue_source( sm_pos );
    }
    const bool uniform_open_air = snapshot && snapshot->open_air;
    const bool has_memory = memory_visible && memory_possible &&
                            ccb::domains::character::has_map_memory_in_region(
                                you, sm_abs, sm_abs + point_rel_ms( SEEX - 1, SEEY - 1 ) );
    if( ( !snapshot || uniform_open_air ) && !has_memory ) {
        return;
    }
    const bool with_mem_furniture = sm_pos.z() <= cz;
    for( int ly = 0; ly < SEEY; ++ly ) {
        for( int lx = 0; lx < SEEX; ++lx ) {
            if( count >= MAX_DRAW_INSTANCES ) {
                return;
            }
            const point d = smd + point( lx, ly );
            const int range2 = d.x * d.x + d.y * d.y;
            if( range2 <= VIEW_RADIUS * VIEW_RADIUS ||
                range2 > FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS ) {
                continue;
            }
            if( frustum_state == 1 && !tile_in_frustum( frustum, d, wz ) ) {
                continue;
            }
            ++g_profile.far_tiles;
            const tripoint_abs_ms abs_p = sm_abs + point_rel_ms( lx, ly );
            if( has_memory && range2 <= FAR_MEMORY_RADIUS * FAR_MEMORY_RADIUS ) {
                const memorized_tile &mem = ccb::domains::character::get_memorized_tile(
                                                you, abs_p );
                if( !mem.get_ter_id().empty() || !mem.get_dec_id().empty() ) {
                    emit_memory_tile( here.get_bub( abs_p ), d, wz, with_mem_furniture );
                    continue;
                }
            }
            if( gray_visible && snapshot && !uniform_open_air ) {
                const ter_id t = snapshot->terrain_at( point_sm_ms( lx, ly ) );
                if( t ) {
                    gather_structure_tile( tiles, traits_cache, collector, t.obj(),
                                           here.get_bub( abs_p ), d, wz, count );
                }
            }
        }
    }
}

void gather_distant_column(
    cata_tiles *tiles, map &here, const avatar &you, far_terrain_state &state,
    structure_traits_cache &traits_cache, gray_los_cache &los, bucket_collector &collector,
    const distant_memory_tile_fn &emit_memory_tile, const view_frustum &frustum,
    const tripoint_bub_ms &observer_pos, const tripoint_abs_ms &center_abs,
    const tripoint_abs_sm &column_pos, const int cz, const int far_z_min, const int far_z_max,
    const bool memory_visible, int &count )
{
    const tripoint_abs_ms column_abs = project_to<coords::ms>( column_pos );
    const point smd( column_abs.x() - center_abs.x(), column_abs.y() - center_abs.y() );
    int max_corner_range2 = 0;
    for( const int x : { smd.x, smd.x + SEEX - 1 } ) {
        for( const int y : { smd.y, smd.y + SEEY - 1 } ) {
            max_corner_range2 = std::max( max_corner_range2, x * x + y * y );
        }
    }
    if( max_corner_range2 <= VIEW_RADIUS * VIEW_RADIUS ) {
        return;
    }
    const point nearest( std::clamp( 0, smd.x, smd.x + SEEX - 1 ),
                         std::clamp( 0, smd.y, smd.y + SEEY - 1 ) );
    if( nearest.x * nearest.x + nearest.y * nearest.y > FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS ) {
        return;
    }
    ++g_profile.far_columns;
    std::array<uint8_t, OVERMAP_LAYERS> z_frustum{};
    bool any_in_frustum = false;
    for( int zlev = far_z_min; zlev <= far_z_max; ++zlev ) {
        const float wz = ( zlev - cz ) * LEVEL_HEIGHT;
        if( !bounds_in_frustum( frustum, static_cast<float>( smd.x ),
                                static_cast<float>( smd.y ),
                                static_cast<float>( smd.x + SEEX ),
                                static_cast<float>( smd.y + SEEY ), wz ) ) {
            continue;
        }
        z_frustum[zlev - far_z_min] = bounds_fully_in_frustum(
                                          frustum, static_cast<float>( smd.x ),
                                          static_cast<float>( smd.y ),
                                          static_cast<float>( smd.x + SEEX ),
                                          static_cast<float>( smd.y + SEEY ), wz ) ? 2 : 1;
        any_in_frustum = true;
    }
    if( !any_in_frustum ) {
        return;
    }
    const bool memory_possible =
        nearest.x * nearest.x + nearest.y * nearest.y <= FAR_MEMORY_RADIUS * FAR_MEMORY_RADIUS;
    const bool gray_visible = los.is_visible(
                                  here, you, observer_pos,
                                  column_abs + point_rel_ms( SEEX / 2, SEEY / 2 ) );
    if( !gray_visible && !memory_possible ) {
        return;
    }
    for( int zlev = far_z_min; zlev <= far_z_max; ++zlev ) {
        if( count >= MAX_DRAW_INSTANCES ) {
            return;
        }
        const uint8_t frustum_state = z_frustum[zlev - far_z_min];
        if( frustum_state == 0 ) {
            continue;
        }
        const float wz = ( zlev - cz ) * LEVEL_HEIGHT;
        const tripoint_abs_sm sm_pos( column_pos.x(), column_pos.y(), zlev );
        gather_distant_submap( tiles, here, you, state, traits_cache, collector,
                               emit_memory_tile, frustum, sm_pos, smd, cz, wz, frustum_state,
                               gray_visible, memory_visible, memory_possible, count );
    }
}

} // namespace

bool distant_terrain_enabled()
{
    return get_option<bool>( "RENDER3D_FAR_TERRAIN" ) && !cata_mp::is_session_active();
}

void prepare_distant_memory_window( map &here, avatar &you,
                                    const tripoint_bub_ms &center )
{
    const tripoint_bub_ms upos = you.pos_bub();
    if( distant_terrain_enabled() ) {
        const tripoint_abs_ms center_abs = here.get_abs( center );
        const tripoint_abs_ms player_abs = here.get_abs( upos );
        const point min_xy( std::min( center_abs.x(), player_abs.x() ) - FAR_MEMORY_RADIUS,
                            std::min( center_abs.y(), player_abs.y() ) - FAR_MEMORY_RADIUS );
        const point max_xy( std::max( center_abs.x(), player_abs.x() ) + FAR_MEMORY_RADIUS,
                            std::max( center_abs.y(), player_abs.y() ) + FAR_MEMORY_RADIUS );
        ccb::domains::character::prepare_map_memory_region(
            you,
            tripoint_abs_ms( min_xy.x, min_xy.y, here.z_origin() ),
            tripoint_abs_ms( max_xy.x, max_xy.y, here.z_origin() ) );
    } else {
        ccb::domains::character::prepare_map_memory_region(
            you,
            here.get_abs( tripoint_bub_ms( 0, 0, here.z_origin() ) ),
            here.get_abs( tripoint_bub_ms( MAPSIZE_X - 1, MAPSIZE_Y - 1, here.z_origin() ) ) );
    }
}

void gather_distant_terrain(
    cata_tiles *tiles, map &here, const avatar &you, const tripoint_bub_ms &center,
    const tripoint_bub_ms &observer_pos, const tripoint_bub_ms &upos,
    const view_frustum &frustum, bucket_collector &collector,
    const distant_memory_tile_fn &emit_memory_tile, int &count )
{
    if( !distant_terrain_enabled() ) {
        return;
    }
    const bool far_profile = profiling_enabled();
    const Uint64 far_begin = profile_ticks( far_profile );
    const int far_count_start = count;
    const int cz = center.z();
    const int far_z_min = upos.z() >= 0 ? 0 : std::min( cz, 0 );
    const int far_z_max = g_same_level_only ? cz :
                          ( upos.z() >= 0 ? OVERMAP_HEIGHT : far_z_min );
    const tripoint_abs_ms center_abs = here.get_abs( center );
    const tripoint_abs_sm center_sm = project_to<coords::sm>( center_abs );

    static far_terrain_state state;
    static gray_los_cache los;
    const WORLD *current_world = world_generator ? world_generator->current_world : nullptr;
    const std::string current_dimension = g ? g->get_dimension_prefix().str() : std::string();
    state.begin_frame( current_world, current_dimension );
    los.sync_frame( current_world, current_dimension, here.get_abs( observer_pos ),
                    here.seen_generation() );

    structure_traits_cache traits_cache;
    const bool memory_visible = ccb::domains::character::should_show_map_memory( you );
    constexpr int far_radius_sm = ( FAR_SUBMAP_RADIUS + SEEX - 1 ) / SEEX;
    for( int smy = -far_radius_sm; smy <= far_radius_sm; ++smy ) {
        for( int smx = -far_radius_sm; smx <= far_radius_sm; ++smx ) {
            if( count >= MAX_DRAW_INSTANCES ) {
                return;
            }
            const tripoint_abs_sm column_pos = center_sm + point_rel_sm( smx, smy );
            gather_distant_column( tiles, here, you, state, traits_cache, los, collector,
                                   emit_memory_tile, frustum, observer_pos, center_abs,
                                   column_pos, cz, far_z_min, far_z_max, memory_visible, count );
        }
    }

    state.refresh_queue_for_center( center_sm, center_abs, far_z_min, far_z_max );
    state.process_source_queue( here, you, observer_pos, center_abs, cz, far_z_min,
                                far_z_max, frustum, los );
    g_profile.far_instances = count - far_count_start;
    if( far_profile ) {
        g_profile.far_ms = profile_ms( far_begin, profile_ticks( true ) );
    }
}

} // namespace render3d::detail

#endif // TILES
