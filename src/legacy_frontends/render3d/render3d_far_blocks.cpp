#include "legacy_frontends/render3d/render3d_far_blocks.h"

#if defined(TILES)

#include <algorithm>
#include <cstring>
#include <unordered_set>

#include "avatar.h"
#include "domains/character/player_session_state.h"
#include "domains/map/map.h"
#include "domains/map/map_memory.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render3d/render3d_distant_terrain.h"
#include "legacy_frontends/render3d/render3d_math_geometry.h"
#include "legacy_frontends/render3d/render3d_scene_uploads.h"
#include "legacy_frontends/render3d/render3d_terrain_height.h"
#include "legacy_frontends/render3d/render3d_terrain_traits.h"

namespace render3d::detail
{

namespace
{

constexpr size_t INSTANCE_FLOATS = INSTANCE_STRIDE / sizeof( float );

struct far_block_store {
    far_block_cache cache;
    int center_z = 0;
    uint64_t generation = 0;
};

struct far_capture {
    std::vector<size_t> bucket_sizes;
    size_t cells = 0;
};

uint64_t far_snapshot_stamp( const distant_terrain_snapshot *snapshot )
{
    if( !snapshot ) {
        return 0;
    }
    return ( snapshot->geometry_stamp.first ^ 0x9e3779b97f4a7c15ULL ) * TERRAIN_GRID_HASH_PRIME +
           snapshot->geometry_stamp.second;
}

uint64_t far_memory_signature( const avatar &you, const tripoint_abs_ms &sm_abs )
{
    uint64_t signature = TERRAIN_GRID_HASH_BASIS;
    const auto mix = [&signature]( const uint64_t value ) {
        signature = ( signature ^ value ) * TERRAIN_GRID_HASH_PRIME;
    };
    for( int ly = 0; ly < SEEY; ++ly ) {
        for( int lx = 0; lx < SEEX; ++lx ) {
            const memorized_tile &mem = ccb::domains::character::get_memorized_tile(
                                            you, sm_abs + point_rel_ms( lx, ly ) );
            mix( std::hash<std::string> {}( mem.get_ter_id() ) );
            mix( std::hash<std::string> {}( mem.get_dec_id() ) );
            mix( static_cast<uint64_t>( mem.get_ter_subtile() ) );
            mix( static_cast<uint64_t>( mem.get_ter_rotation() ) );
            mix( static_cast<uint64_t>( mem.get_dec_subtile() ) );
            mix( static_cast<uint64_t>( mem.get_dec_rotation() ) );
        }
    }
    return signature;
}

uint16_t far_block_bucket( far_block &block, const int mode, SDL_Texture *atlas )
{
    for( size_t i = 0; i < block.buckets.size(); ++i ) {
        if( block.buckets[i].mode == mode && block.buckets[i].atlas == atlas ) {
            return static_cast<uint16_t>( i );
        }
    }
    block.buckets.push_back( { mode, atlas } );
    return static_cast<uint16_t>( block.buckets.size() - 1 );
}

void evict_far_blocks( far_block_cache &block_cache )
{
    std::vector<far_block_cache::iterator> entries;
    entries.reserve( block_cache.size() );
    for( auto it = block_cache.begin(); it != block_cache.end(); ++it ) {
        entries.push_back( it );
    }
    const size_t drop = std::min( entries.size(), std::max<size_t>( 1, entries.size() / 4 ) );
    std::nth_element( entries.begin(), entries.begin() + drop, entries.end(),
    []( const far_block_cache::iterator & a, const far_block_cache::iterator & b ) {
        return a->second.last_used < b->second.last_used;
    } );
    for( size_t i = 0; i < drop; ++i ) {
        block_cache.erase( entries[i] );
    }
    g_profile.far_block_evict += drop;
}

void capture_begin( const std::vector<instance_bucket> &buckets, far_capture &capture )
{
    capture.bucket_sizes.resize( buckets.size() );
    for( size_t i = 0; i < buckets.size(); ++i ) {
        capture.bucket_sizes[i] = buckets[i].data.size();
    }
    capture.cells = g_terrain_grid.cells.size();
}

void capture_end( const std::vector<instance_bucket> &buckets, const far_capture &capture,
                  far_block &block, const point &smd, const float level_z, const bool height )
{
    for( size_t i = 0; i < buckets.size(); ++i ) {
        const size_t before = i < capture.bucket_sizes.size() ? capture.bucket_sizes[i] : 0;
        const std::vector<float> &data = buckets[i].data;
        for( size_t at = before; at + INSTANCE_FLOATS <= data.size(); at += INSTANCE_FLOATS ) {
            far_block::instance inst;
            inst.bucket = far_block_bucket( block, buckets[i].mode, buckets[i].atlas );
            std::memcpy( inst.data, data.data() + at, sizeof( inst.data ) );
            inst.data[0] -= static_cast<float>( smd.x );
            inst.data[1] -= static_cast<float>( smd.y );
            inst.data[2] -= level_z;
            inst.height = height;
            block.instances.push_back( inst );
        }
    }
    constexpr Uint32 grid_size = static_cast<Uint32>( TERRAIN_HEIGHT_SIZE );
    for( size_t i = capture.cells; i < g_terrain_grid.cells.size(); ++i ) {
        const Uint32 cell = g_terrain_grid.cells[i];
        far_block::cell c;
        c.lx = static_cast<uint8_t>( static_cast<int>( cell % grid_size ) + TERRAIN_HEIGHT_ORIGIN - smd.x );
        c.ly = static_cast<uint8_t>( static_cast<int>( cell / grid_size ) + TERRAIN_HEIGHT_ORIGIN - smd.y );
        c.atlas = g_terrain_grid.cell_atlases[i];
        std::memcpy( c.material,
                     g_terrain_grid.materials.data() +
                     static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS,
                     sizeof( c.material ) );
        c.height = height;
        block.cells.push_back( c );
    }
}

void replay_far_block( const far_block &block, const point &smd, const float level_z,
                       const bool gray_visible, const far_gather_callbacks &cb, int &count )
{
    const float ref_delta = static_cast<float>(
                                ( block.reference_m - g_terrain_height.reference_m ) *
                                TERRAIN_HEIGHT_VERTICAL_SCALE );
    for( size_t index = 0; index < block.tiles.size(); ++index ) {
        const far_block::tile &t = block.tiles[index];
        const point d = smd + point( static_cast<int>( index ) % SEEX,
                                     static_cast<int>( index ) / SEEX );
        const int range2 = d.x * d.x + d.y * d.y;
        if( range2 <= VIEW_RADIUS * VIEW_RADIUS || range2 > FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS ) {
            continue;
        }
        const bool use_memory = block.has_memory && t.memory_tile &&
                                range2 <= FAR_MEMORY_RADIUS * FAR_MEMORY_RADIUS;
        const bool use_structure = gray_visible && !use_memory;
        const uint32_t inst_begin = t.first_instance + ( use_memory ? 0 : t.memory_instances );
        const uint32_t inst_end = inst_begin + ( use_memory ? t.memory_instances :
                                  ( use_structure ? t.structure_instances : 0 ) );
        for( uint32_t i = inst_begin; i < inst_end; ++i ) {
            const far_block::instance &in = block.instances[i];
            const far_block::bucket_ref &b = block.buckets[in.bucket];
            std::vector<float> &v = cb.bucket_for( b.mode, b.atlas );
            const size_t first = v.size();
            v.resize( first + INSTANCE_FLOATS );
            float *out = v.data() + first;
            std::memcpy( out, in.data, sizeof( in.data ) );
            out[0] += static_cast<float>( smd.x );
            out[1] += static_cast<float>( smd.y );
            out[2] += level_z + ( in.height ? ref_delta : 0.0f );
            out[20] = level_z;
            ++count;
            if( static_cast<int>( out[14] ) & WATER_FLAG ) {
                ++g_water_instances;
            }
        }
        const uint32_t cell_begin = t.first_cell + ( use_memory ? 0 : t.memory_cells );
        const uint32_t cell_end = cell_begin + ( use_memory ? t.memory_cells :
                                  ( use_structure ? t.structure_cells : 0 ) );
        for( uint32_t i = cell_begin; i < cell_end; ++i ) {
            const far_block::cell &c = block.cells[i];
            const point grid_pos = smd + point( c.lx, c.ly ) -
                                   point( TERRAIN_HEIGHT_ORIGIN, TERRAIN_HEIGHT_ORIGIN );
            if( grid_pos.x < 0 || grid_pos.y < 0 ||
                grid_pos.x + 1 >= TERRAIN_HEIGHT_SIZE || grid_pos.y + 1 >= TERRAIN_HEIGHT_SIZE ) {
                continue;
            }
            const Uint32 cell = static_cast<Uint32>( grid_pos.y * TERRAIN_HEIGHT_SIZE + grid_pos.x );
            float *out = g_terrain_grid.materials.data() +
                         static_cast<size_t>( cell ) * TERRAIN_GRID_MATERIAL_FLOATS;
            std::memcpy( out, c.material, sizeof( c.material ) );
            if( c.height && out[13] > 0.5f ) {
                out[12] += ref_delta;
            }
            commit_grid_cell( cell, c.atlas, true );
            ++g_profile.height_instances;
        }
        ++g_profile.far_tiles;
    }
}

struct submap_neighbors {
    far_terrain_store &st;
    const map &here;
    const tripoint_abs_sm &sm_pos;
    const distant_terrain_snapshot *snapshot;
    const distant_terrain_snapshot *ground_snapshot;
    std::unordered_set<tripoint_abs_omt> &dirty_columns;
    std::array<const distant_terrain_snapshot *, 4> snaps{};
    std::array<bool, 4> searched{};

    void read_all() {
        for( int dir = 0; dir < 4; ++dir ) {
            const tripoint_abs_sm pos = sm_pos + point_rel_sm( offsets[dir].x, offsets[dir].y );
            snaps[dir] = far_snapshot_for( st, here, pos, dirty_columns );
            searched[dir] = true;
            if( !snaps[dir] ) {
                far_queue_source( st, pos );
            }
        }
    }

    uint64_t signature() const {
        uint64_t sig = far_snapshot_stamp( ground_snapshot );
        for( const distant_terrain_snapshot *neighbor : snaps ) {
            sig = ( sig ^ far_snapshot_stamp( neighbor ) ) * TERRAIN_GRID_HASH_PRIME;
        }
        return sig;
    }

    ter_id terrain_at( const int dir, const int lx, const int ly ) {
        const point offset = offsets[dir];
        const int nx = lx + offset.x;
        const int ny = ly + offset.y;
        if( nx >= 0 && nx < SEEX && ny >= 0 && ny < SEEY ) {
            return snapshot->terrain_at( point_sm_ms( nx, ny ) );
        }
        if( !searched[dir] ) {
            searched[dir] = true;
            const tripoint_abs_sm pos = sm_pos + point_rel_sm( offset.x, offset.y );
            snaps[dir] = far_snapshot_for( st, here, pos, dirty_columns );
            if( !snaps[dir] ) {
                far_queue_source( st, pos );
            }
        }
        const distant_terrain_snapshot *neighbor = snaps[dir];
        if( !neighbor ) {
            return t_null;
        }
        return neighbor->terrain_at( point_sm_ms( ( nx + SEEX ) % SEEX, ( ny + SEEY ) % SEEY ) );
    }
};

struct far_block_gen_ctx {
    far_terrain_store &st;
    far_block_cache &block_cache;
    map &here;
    avatar &you;
    int cz;
    uint64_t generation;
    uint64_t buffer_revision;
    std::vector<instance_bucket> &buckets;
    int &count;
    const far_gather_callbacks &cb;
    std::unordered_set<tripoint_abs_omt> &dirty_columns;
    int &generated_blocks;
    Uint64 budget_begin;
};

far_block build_far_block(
    far_block_gen_ctx &gctx, submap_neighbors &nbrs, const tripoint_abs_ms &sm_abs,
    const point &smd, const int zlev, const float wz, const bool has_memory_region,
    const bool uniform_open_air )
{
    far_block fresh;
    fresh.tiles.resize( SEEX * SEEY );
    fresh.reference_m = g_terrain_height.reference_m;
    fresh.has_memory = has_memory_region;
    fresh.memory_epoch = g_far_memory_epoch;
    fresh.validated_frame = gctx.st.frame;
    fresh.validated_revision = gctx.buffer_revision;
    nbrs.read_all();
    fresh.neighbor_signature = nbrs.signature();
    if( has_memory_region ) {
        fresh.memory_signature = far_memory_signature( gctx.you, sm_abs );
    }

    far_capture capture;
    capture_begin( gctx.buckets, capture );
    const std::vector<size_t> start_sizes = capture.bucket_sizes;
    const size_t start_cells = capture.cells;
    std::vector<size_t> grid_bucket_sizes;
    grid_bucket_sizes.reserve( g_terrain_grid.buckets.size() );
    for( const terrain_grid_bucket &bucket : g_terrain_grid.buckets ) {
        grid_bucket_sizes.push_back( bucket.indices.size() );
    }
    const int count_before = gctx.count;
    const uint64_t water_before = g_water_instances;
    const uint64_t height_before = g_profile.height_instances;
    const uint64_t tiles_before = g_profile.far_tiles;
    const uint64_t grid_tiles = g_terrain_grid.tiles;
    const uint64_t grid_hash = g_terrain_grid.hash;
    const point grid_min( g_terrain_grid.min_x, g_terrain_grid.min_y );
    const point grid_max( g_terrain_grid.max_x, g_terrain_grid.max_y );
    const bool height = terrain_height_enabled() && zlev >= 0;

    for( int ly = 0; ly < SEEY; ++ly ) {
        for( int lx = 0; lx < SEEX; ++lx ) {
            const point d = smd + point( lx, ly );
            const tripoint_abs_ms abs_p = sm_abs + point_rel_ms( lx, ly );
            const graded_surface *grade = nbrs.snapshot ? nbrs.snapshot->grade_at( point_sm_ms( lx, ly ) ) :
                                          nullptr;
            if( !grade && zlev > 0 && nbrs.ground_snapshot ) {
                grade = nbrs.ground_snapshot->grade_at( point_sm_ms( lx, ly ) );
            }
            far_block::tile &t = fresh.tiles[ly * SEEX + lx];
            t.first_instance = static_cast<uint32_t>( fresh.instances.size() );
            t.first_cell = static_cast<uint32_t>( fresh.cells.size() );
            if( has_memory_region ) {
                const memorized_tile &mem = ccb::domains::character::get_memorized_tile( gctx.you, abs_p );
                if( !mem.get_ter_id().empty() || !mem.get_dec_id().empty() ) {
                    t.memory_tile = true;
                    capture_begin( gctx.buckets, capture );
                    gctx.cb.gather_memory_tile( gctx.here.get_bub( abs_p ), d, wz, zlev <= gctx.cz, grade );
                    capture_end( gctx.buckets, capture, fresh, smd, wz, height );
                }
            }
            t.memory_instances = static_cast<uint8_t>( fresh.instances.size() - t.first_instance );
            t.memory_cells = static_cast<uint8_t>( fresh.cells.size() - t.first_cell );
            if( nbrs.snapshot && !uniform_open_air ) {
                const ter_id t_id = nbrs.snapshot->terrain_at( point_sm_ms( lx, ly ) );
                if( t_id ) {
                    std::array<ter_id, 4> neighborhood;
                    for( int dir = 0; dir < 4; ++dir ) {
                        neighborhood[dir] = nbrs.terrain_at( dir, lx, ly );
                    }
                    capture_begin( gctx.buckets, capture );
                    gctx.cb.gather_structure_tile( t_id.obj(), gctx.here.get_bub( abs_p ), d, wz, grade,
                                                   neighborhood );
                    capture_end( gctx.buckets, capture, fresh, smd, wz, height );
                }
            }
            t.structure_instances = static_cast<uint8_t>(
                                        fresh.instances.size() - t.first_instance - t.memory_instances );
            t.structure_cells = static_cast<uint8_t>(
                                    fresh.cells.size() - t.first_cell - t.memory_cells );
        }
    }

    for( size_t i = 0; i < gctx.buckets.size(); ++i ) {
        gctx.buckets[i].data.resize( i < start_sizes.size() ? start_sizes[i] : 0 );
    }
    for( size_t i = 0; i < g_terrain_grid.buckets.size(); ++i ) {
        g_terrain_grid.buckets[i].indices.resize(
            i < grid_bucket_sizes.size() ? grid_bucket_sizes[i] : 0 );
    }
    g_terrain_grid.cells.resize( start_cells );
    g_terrain_grid.cell_atlases.resize( start_cells );
    g_terrain_grid.tiles = grid_tiles;
    g_terrain_grid.hash = grid_hash;
    g_terrain_grid.min_x = grid_min.x;
    g_terrain_grid.min_y = grid_min.y;
    g_terrain_grid.max_x = grid_max.x;
    g_terrain_grid.max_y = grid_max.y;
    gctx.count = count_before;
    g_water_instances = water_before;
    g_profile.height_instances = height_before;
    g_profile.far_tiles = tiles_before;
    return fresh;
}

void process_far_submap_level(
    far_block_gen_ctx &gctx, const tripoint_abs_sm &column_pos, const point &smd,
    const int zlev, const bool memory_visible, const bool gray_visible,
    const distant_terrain_snapshot *ground_snapshot )
{
    ++g_profile.far_submaps;
    const float wz = ( zlev - gctx.cz ) * LEVEL_HEIGHT;
    const tripoint_abs_sm sm_pos( column_pos.x(), column_pos.y(), zlev );
    const tripoint_abs_ms sm_abs = project_to<coords::ms>( sm_pos );
    const distant_terrain_snapshot *snapshot =
        far_snapshot_for( gctx.st, gctx.here, sm_pos, gctx.dirty_columns );
    if( !snapshot && gray_visible ) {
        far_queue_source( gctx.st, sm_pos );
    }
    const bool uniform_open_air = snapshot && snapshot->open_air;
    const bool has_memory_region = memory_visible &&
                                   ccb::domains::character::has_map_memory_in_region(
                                       gctx.you, sm_abs, sm_abs + point_rel_ms( SEEX - 1, SEEY - 1 ) );
    if( ( !snapshot || uniform_open_air ) && !has_memory_region ) {
        return;
    }

    submap_neighbors nbrs{
        gctx.st, gctx.here, sm_pos, snapshot, ground_snapshot, gctx.dirty_columns
    };
    const far_block *block = nullptr;
    const far_block_key key{ sm_pos, far_snapshot_stamp( snapshot ), gctx.generation,
                             has_memory_region };
    if( const auto cached = gctx.block_cache.find( key ); cached != gctx.block_cache.end() ) {
        far_block &entry = cached->second;
        bool valid = true;
        if( entry.has_memory && entry.memory_epoch != g_far_memory_epoch ) {
            if( far_memory_signature( gctx.you, sm_abs ) == entry.memory_signature ) {
                entry.memory_epoch = g_far_memory_epoch;
            } else {
                valid = false;
            }
        }
        if( valid && ( gctx.st.frame - entry.validated_frame >= FAR_BLOCK_REVALIDATE_FRAMES ||
                       entry.validated_revision != gctx.buffer_revision ) ) {
            nbrs.read_all();
            if( nbrs.signature() == entry.neighbor_signature ) {
                entry.validated_frame = gctx.st.frame;
                entry.validated_revision = gctx.buffer_revision;
            } else {
                valid = false;
            }
        }
        if( valid ) {
            block = &entry;
            entry.last_used = gctx.st.frame;
        } else {
            gctx.block_cache.erase( cached );
        }
    }
    if( !block && gctx.generated_blocks < FAR_BLOCK_GENERATE_PER_FRAME &&
        ( gctx.generated_blocks == 0 ||
          SDL_GetTicks() - gctx.budget_begin < FAR_BLOCK_TIME_BUDGET_MS ) ) {
        far_block fresh = build_far_block( gctx, nbrs, sm_abs, smd, zlev, wz,
                                           has_memory_region, uniform_open_air );
        if( gctx.block_cache.size() >= FAR_BLOCK_CACHE_MAX ) {
            evict_far_blocks( gctx.block_cache );
        }
        fresh.last_used = gctx.st.frame;
        const auto inserted = gctx.block_cache.emplace( key, std::move( fresh ) );
        block = &inserted.first->second;
        ++gctx.generated_blocks;
        ++g_profile.far_block_gen;
    }
    if( block ) {
        replay_far_block( *block, smd, wz, gray_visible, gctx.cb, gctx.count );
        return;
    }
    ++g_profile.far_block_skip;
}

bool gather_far_column(
    far_block_gen_ctx &gctx, const tripoint_abs_sm &column_pos, const tripoint_abs_ms &center_abs,
    const int far_z_min, const int far_z_max, const bool memory_visible,
    const view_frustum &frustum, const view_frustum *caster_frustum )
{
    const tripoint_abs_ms column_abs = project_to<coords::ms>( column_pos );
    const point smd( column_abs.x() - center_abs.x(), column_abs.y() - center_abs.y() );
    int max_corner_range2 = 0;
    for( const int x : {
             smd.x, smd.x + SEEX - 1
         } ) {
        for( const int y : {
                 smd.y, smd.y + SEEY - 1
             } ) {
            max_corner_range2 = std::max( max_corner_range2, x * x + y * y );
        }
    }
    if( max_corner_range2 <= VIEW_RADIUS * VIEW_RADIUS ) {
        return true;
    }
    const point nearest( std::clamp( 0, smd.x, smd.x + SEEX - 1 ),
                         std::clamp( 0, smd.y, smd.y + SEEY - 1 ) );
    if( nearest.x * nearest.x + nearest.y * nearest.y > FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS ) {
        return true;
    }
    ++g_profile.far_columns;
    float column_z0 = ( far_z_min - gctx.cz ) * LEVEL_HEIGHT - CULL_Z_BELOW;
    float column_z1 = ( far_z_max - gctx.cz ) * LEVEL_HEIGHT + CULL_Z_ABOVE;
    if( terrain_height_enabled() ) {
        column_z0 += std::min( 0.0f, g_terrain_height.min_z );
        column_z1 += std::max( 0.0f, g_terrain_height.max_z );
    }
    const vec3 column_min{ static_cast<float>( smd.x ) - CULL_XY_MARGIN,
                           static_cast<float>( smd.y ) - CULL_XY_MARGIN, column_z0 };
    const vec3 column_max{ static_cast<float>( smd.x + SEEX ) + CULL_XY_MARGIN,
                           static_cast<float>( smd.y + SEEY ) + CULL_XY_MARGIN, column_z1 };
    if( !aabb_in_frustum( frustum, column_min, column_max ) &&
        !( caster_frustum && aabb_in_frustum( *caster_frustum, column_min, column_max ) ) ) {
        return true;
    }
    std::array<uint8_t, OVERMAP_LAYERS> z_frustum{};
    bool any_in_frustum = false;
    for( int zlev = far_z_min; zlev <= far_z_max; ++zlev ) {
        const float wz = ( zlev - gctx.cz ) * LEVEL_HEIGHT;
        if( !bounds_in_frusta( frustum, caster_frustum, static_cast<float>( smd.x ),
                               static_cast<float>( smd.y ), static_cast<float>( smd.x + SEEX ),
                               static_cast<float>( smd.y + SEEY ), wz ) ) {
            continue;
        }
        const bool full = bounds_fully_in_frustum( frustum, static_cast<float>( smd.x ),
                          static_cast<float>( smd.y ), static_cast<float>( smd.x + SEEX ),
                          static_cast<float>( smd.y + SEEY ), wz ) ||
                          ( caster_frustum && bounds_fully_in_frustum( *caster_frustum,
                                  static_cast<float>( smd.x ), static_cast<float>( smd.y ),
                                  static_cast<float>( smd.x + SEEX ),
                                  static_cast<float>( smd.y + SEEY ), wz ) );
        z_frustum[zlev - far_z_min] = full ? 2 : 1;
        any_in_frustum = true;
    }
    if( !any_in_frustum ) {
        return true;
    }
    const bool memory_possible =
        nearest.x * nearest.x + nearest.y * nearest.y <= FAR_MEMORY_RADIUS * FAR_MEMORY_RADIUS;
    const bool gray_visible = gctx.cb.gray_los_visible(
                                  column_abs + point_rel_ms( SEEX / 2, SEEY / 2 ) );
    if( !gray_visible && !memory_possible ) {
        return true;
    }
    const distant_terrain_snapshot *ground_snapshot = far_z_min <= 0 ?
            far_snapshot_for( gctx.st, gctx.here,
                              tripoint_abs_sm( column_pos.x(), column_pos.y(), 0 ),
                              gctx.dirty_columns ) : nullptr;
    for( int zlev = far_z_min; zlev <= far_z_max; ++zlev ) {
        g_shadow_only_gather = g_same_level_only && zlev > gctx.cz;
        if( gctx.count >= MAX_DRAW_INSTANCES ) {
            return false;
        }
        if( z_frustum[zlev - far_z_min] == 0 ) {
            continue;
        }
        process_far_submap_level( gctx, column_pos, smd, zlev, memory_visible, gray_visible,
                                  ground_snapshot );
    }
    return true;
}

} // namespace

bool gather_distant_terrain(
    map &here, avatar &you, const tripoint_bub_ms &center, const tripoint_bub_ms &upos,
    const WORLD *current_world, const std::string &current_dimension,
    std::vector<instance_bucket> &buckets, int &count,
    const view_frustum &frustum, const view_frustum *caster_frustum,
    const far_gather_callbacks &cb )
{
    const bool far_profile = profiling_enabled();
    const Uint64 far_begin = profile_ticks( far_profile );
    const int far_count_start = count;
    const int cz = center.z();
    const int far_z_min = upos.z() >= 0 ? 0 : std::min( cz, 0 );
    const int far_z_max = upos.z() >= 0 ? OVERMAP_HEIGHT : far_z_min;
    const tripoint_abs_ms center_abs = here.get_abs( center );
    const tripoint_abs_sm center_sm = project_to<coords::sm>( center_abs );

    far_terrain_store &st = far_store();
    ++st.frame;
    const uint64_t buffer_revision = MAPBUFFER.content_revision();
    reset_far_store_if_world_changed( st, current_world, current_dimension, buffer_revision );
    std::unordered_set<tripoint_abs_omt> dirty_columns;

    const bool memory_visible = ccb::domains::character::should_show_map_memory( you );
    static far_block_store bstore;
    uint64_t generation = 0;
    const auto mix_generation = [&generation]( const uint64_t value ) {
        generation = ( generation ^ value ) * TERRAIN_GRID_HASH_PRIME;
    };
    mix_generation( terrain_height_enabled() ? 1 : 0 );
    mix_generation( g_same_level_only ? 1 : 0 );
    mix_generation( memory_visible ? 1 : 0 );
    mix_generation( reinterpret_cast<uintptr_t>( sprite_cache_tileset().get() ) );
    if( bstore.center_z != cz || bstore.generation != generation ) {
        bstore.cache.clear();
        bstore.center_z = cz;
        bstore.generation = generation;
    }

    int generated_blocks = 0;
    far_block_gen_ctx gctx{
        st, bstore.cache, here, you, cz, generation, buffer_revision, buckets, count,
        cb, dirty_columns, generated_blocks, SDL_GetTicks()
    };
    constexpr int far_radius_sm = ( FAR_SUBMAP_RADIUS + SEEX - 1 ) / SEEX;
    for( int smy = -far_radius_sm; smy <= far_radius_sm; ++smy ) {
        for( int smx = -far_radius_sm; smx <= far_radius_sm; ++smx ) {
            if( count >= MAX_DRAW_INSTANCES ) {
                return false;
            }
            if( !gather_far_column( gctx, center_sm + point_rel_sm( smx, smy ), center_abs,
                                    far_z_min, far_z_max, memory_visible, frustum,
                                    caster_frustum ) ) {
                return false;
            }
        }
    }

    process_far_source_queues( st, here, center_abs, center_sm, cz, far_z_min, far_z_max,
                               buffer_revision, frustum, caster_frustum, cb.gray_los_visible,
                               dirty_columns );
    g_profile.far_instances = count - far_count_start;
    if( far_profile ) {
        g_profile.far_ms = profile_ms( far_begin, profile_ticks( true ) );
        g_profile.far_max_ms = g_profile.far_ms;
    }
    return true;
}

} // namespace render3d::detail

#endif // TILES
