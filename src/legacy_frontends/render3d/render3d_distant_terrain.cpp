#include "legacy_frontends/render3d/render3d_distant_terrain.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <vector>

#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/submap.h"
#include "domains/map/tinymap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/omdata.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render3d/render3d_far_sidecar.h"
#include "legacy_frontends/render3d/render3d_math_geometry.h"
#include "legacy_frontends/render3d/render3d_scene_uploads.h"
#include "sim/world/world_runtime.h"

namespace render3d::detail
{

namespace
{

void touch_snapshot( far_terrain_store &st, const far_snapshot_cache::iterator entry )
{
    entry->second.last_used = st.frame;
    st.lru.splice( st.lru.end(), st.lru, entry->second.lru_order );
}

distant_terrain_snapshot *store_snapshot( far_terrain_store &st, const tripoint_abs_sm &p,
        distant_terrain_snapshot &&snapshot )
{
    auto existing = st.cache.find( p );
    if( existing == st.cache.end() && st.cache.size() >= FAR_TERRAIN_CACHE_MAX_SUBMAPS ) {
        const auto oldest = st.lru.begin();
        if( oldest == st.lru.end() ) {
            return nullptr;
        }
        const auto cached = st.cache.find( *oldest );
        if( cached == st.cache.end() || cached->second.last_used == st.frame ) {
            return nullptr;
        }
        st.cache.erase( cached );
        st.lru.erase( oldest );
    }
    if( existing == st.cache.end() ) {
        existing = st.cache.try_emplace( p ).first;
        st.lru.push_back( p );
        existing->second.lru_order = std::prev( st.lru.end() );
    }
    const distant_lru_list::iterator order = existing->second.lru_order;
    existing->second = std::move( snapshot );
    existing->second.lru_order = order;
    st.missing.erase( p );
    touch_snapshot( st, existing );
    return &existing->second;
}

const distant_terrain_snapshot *capture_snapshot(
    far_terrain_store &st, const map &here, const tripoint_abs_sm &p, const submap &sm,
    std::unordered_set<tripoint_abs_omt> &dirty_columns )
{
    const auto existing = st.cache.find( p );
    const std::pair<uint64_t, uint64_t> stamp = sm.geometry_stamp();
    if( existing != st.cache.end() && !existing->second.from_sidecar &&
        existing->second.geometry_stamp == stamp ) {
        touch_snapshot( st, existing );
        return &existing->second;
    }
    distant_terrain_snapshot snapshot;
    snapshot.geometry_stamp = stamp;
    if( sm.is_uniform() ) {
        snapshot.uniform_terrain = sm.get_ter( point_sm_ms::zero );
        snapshot.open_air = snapshot.uniform_terrain &&
                            snapshot.uniform_terrain->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
    } else {
        snapshot.terrain.resize( SEEX * SEEY );
        snapshot.grades.resize( SEEX * SEEY );
        bool any_grade = false;
        for( int y = 0; y < SEEY; ++y ) {
            for( int x = 0; x < SEEX; ++x ) {
                const point_sm_ms local( x, y );
                snapshot.terrain[y * SEEX + x] = sm.get_ter( local );
                const graded_surface *grade = sm.get_grade( local );
                snapshot.grades[y * SEEX + x] = grade ? *grade :
                                                graded_surface{ std::numeric_limits<int>::min(), 0 };
                any_grade = any_grade || grade;
            }
        }
        if( !any_grade ) {
            snapshot.grades.clear();
        }
    }
    distant_terrain_snapshot *stored = store_snapshot( st, p, std::move( snapshot ) );
    if( stored && here.has_loaded_submap( p ) ) {
        dirty_columns.insert( project_to<coords::omt>( p ) );
    }
    return stored;
}

bool far_column_complete( const far_terrain_store &st, const tripoint_abs_omt &om_addr )
{
    if( st.cache.size() < FAR_SIDECAR_SUBMAPS ) {
        return false;
    }
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        for( int slot = 0; slot < 4; ++slot ) {
            if( st.cache.count( far_sidecar_submap( om_addr, z, slot ) ) == 0 ) {
                return false;
            }
        }
    }
    return true;
}

void sync_far_sidecar( far_terrain_store &st, const tripoint_abs_omt &om_addr )
{
    if( !far_column_complete( st, om_addr ) ) {
        return;
    }
    std::vector<uint8_t> payload;
    payload.reserve( 4096 );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        for( int slot = 0; slot < 4; ++slot ) {
            far_sidecar_encode_submap( payload,
                                       st.cache.at( far_sidecar_submap( om_addr, z, slot ) ) );
        }
    }
    const uint64_t hash = far_sidecar_hash( payload );
    const auto known = st.sidecar_hashes.find( om_addr.xy() );
    if( known != st.sidecar_hashes.end() && known->second == hash ) {
        return;
    }
    if( far_sidecar_write( om_addr, payload ) ) {
        st.sidecar_hashes[om_addr.xy()] = hash;
        st.sidecar_absent.erase( om_addr.xy() );
        ++g_profile.far_sidecar_write;
    }
}

bool load_far_sidecar( far_terrain_store &st, const tripoint_abs_omt &om_addr )
{
    std::vector<uint8_t> payload;
    uint64_t hash = 0;
    if( !far_sidecar_read( om_addr, payload, hash ) ) {
        return false;
    }
    far_sidecar_reader reader{ payload.data(), payload.data() + payload.size() };
    std::array<distant_terrain_snapshot, FAR_SIDECAR_SUBMAPS> decoded;
    for( distant_terrain_snapshot &snapshot : decoded ) {
        if( !far_sidecar_decode_submap( reader, snapshot ) ) {
            return false;
        }
        snapshot.from_sidecar = true;
        snapshot.geometry_stamp = { 0, hash };
    }
    if( reader.at != reader.end ) {
        return false;
    }
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        for( int slot = 0; slot < 4; ++slot ) {
            const tripoint_abs_sm pos = far_sidecar_submap( om_addr, z, slot );
            const auto cached = st.cache.find( pos );
            if( cached != st.cache.end() && !cached->second.from_sidecar ) {
                continue;
            }
            store_snapshot( st, pos,
                            std::move( decoded[static_cast<size_t>( z + OVERMAP_DEPTH ) * 4 + slot] ) );
        }
    }
    st.sidecar_hashes[om_addr.xy()] = hash;
    ++g_profile.far_sidecar;
    return true;
}

bool read_far_submap( far_terrain_store &st, const map &here, const tripoint_abs_sm &pos,
                      std::unordered_set<tripoint_abs_omt> &dirty_columns )
{
    const bool was_loaded = MAPBUFFER.get_submap_if_loaded( pos ) != nullptr;
    const submap *sm = MAPBUFFER.lookup_saved_submap( pos );
    if( !sm ) {
        return false;
    }
    ++g_profile.far_disk;
    capture_snapshot( st, here, pos, *sm, dirty_columns );
    if( !was_loaded ) {
        MAPBUFFER.evict_unmodified_submap( pos, here );
    }
    return true;
}

void read_far_column( far_terrain_store &st, const map &here, const tripoint_abs_omt &om_addr,
                      std::unordered_set<tripoint_abs_omt> &dirty_columns )
{
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        for( int slot = 0; slot < 4; ++slot ) {
            const tripoint_abs_sm pos = far_sidecar_submap( om_addr, z, slot );
            if( st.cache.count( pos ) != 0 || read_far_submap( st, here, pos, dirty_columns ) ) {
                continue;
            }
            const oter_id &om_ter = overmap_buffer.ter_existing( tripoint_abs_omt( om_addr.xy(), z ) );
            if( z >= 0 && om_ter->has_uniform_terrain() ) {
                MAPBUFFER.generate_uniform_omt( pos, om_ter );
                if( const submap *uniform = MAPBUFFER.get_submap_if_loaded( pos ) ) {
                    capture_snapshot( st, here, pos, *uniform, dirty_columns );
                    MAPBUFFER.evict_unmodified_submap( pos, here );
                    continue;
                }
            }
            distant_terrain_snapshot placeholder;
            placeholder.from_sidecar = true;
            placeholder.geometry_stamp = { 0, 0 };
            store_snapshot( st, pos, std::move( placeholder ) );
        }
    }
    sync_far_sidecar( st, om_addr );
}

void generate_far_omt_column( far_terrain_store &st, const map &here,
                              const tripoint_abs_omt &om_addr,
                              std::unordered_set<tripoint_abs_omt> &dirty_columns )
{
    ccb::sim::WorldRuntime *runtime = here.world();
    if( runtime == nullptr && g ) {
        runtime = &g->runtime();
    }
    if( runtime == nullptr || runtime->active_map_context() == nullptr ) {
        return;
    }
    smallmap tmp_map( runtime );
    {
        swap_map swap( *tmp_map.cast_to_map() );
        tmp_map.main_cleanup_override( false );
        tmp_map.generate( om_addr, calendar::turn, true );
    }
    const tripoint_abs_sm quad_base = project_to<coords::sm>( om_addr );
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        for( int dx = 0; dx <= 1; ++dx ) {
            for( int dy = 0; dy <= 1; ++dy ) {
                const tripoint_abs_sm pos = quad_base + tripoint_rel_sm( dx, dy, z );
                if( const submap *loaded = MAPBUFFER.get_submap_if_loaded( pos ) ) {
                    capture_snapshot( st, here, pos, *loaded, dirty_columns );
                }
            }
        }
    }
    MAPBUFFER.save_and_evict_omt_column( om_addr, here );
    sync_far_sidecar( st, om_addr );
}

void refresh_far_pending_queue( far_terrain_store &st, const tripoint_abs_ms &center_abs,
                                const tripoint_abs_sm &center_sm,
                                const int far_z_min, const int far_z_max )
{
    if( st.queue_center_valid && st.queue_center == center_sm ) {
        return;
    }
    st.queue_center = center_sm;
    st.queue_center_valid = true;
    for( auto it = st.pending.begin(); it != st.pending.end(); ) {
        if( st.cache.count( *it ) != 0 || st.missing.count( *it ) != 0 ||
            it->z() < far_z_min || it->z() > far_z_max || !in_far_band( center_abs, *it ) ) {
            st.pending_set.erase( *it );
            it = st.pending.erase( it );
        } else {
            ++it;
        }
    }
    const auto queue_distance = [&]( const tripoint_abs_sm & p ) {
        const tripoint_abs_ms abs = project_to<coords::ms>( p );
        const point d( abs.x() - center_abs.x(), abs.y() - center_abs.y() );
        return d.x * d.x + d.y * d.y;
    };
    st.pending.sort( [&]( const tripoint_abs_sm & a, const tripoint_abs_sm & b ) {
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
        return a.x() != b.x() ? a.x() < b.x() : a.y() < b.y();
    } );
}

struct far_drain_ctx {
    far_terrain_store &st;
    map &here;
    const tripoint_abs_ms &center_abs;
    int cz;
    int far_z_min;
    int far_z_max;
    const view_frustum &frustum;
    const view_frustum *caster_frustum;
    const std::function<bool( const tripoint_abs_ms & )> &gray_los_visible;
    std::unordered_set<tripoint_abs_omt> &dirty_columns;
    bool heavy_allowed;
    bool &frame_heavy_done;
};

void execute_heavy_far_source( const far_drain_ctx &ctx, const tripoint_abs_sm &sm_pos,
                               const tripoint_abs_omt &om_addr )
{
    const Uint64 heavy_begin = profile_ticks( true );
    bool generated = false;
    bool took_heavy = false;
    const bool column_ready = read_far_submap( ctx.st, ctx.here, sm_pos, ctx.dirty_columns ) ||
                              ( sm_pos.z() == 0 &&
                                overmap_buffer.ter_existing( om_addr )->has_uniform_terrain() );
    if( column_ready ) {
        read_far_column( ctx.st, ctx.here, om_addr, ctx.dirty_columns );
        took_heavy = true;
    } else if( sm_pos.z() != 0 || ctx.here.inbounds( om_addr ) ) {
        ctx.st.missing.insert( sm_pos );
    } else {
        generate_far_omt_column( ctx.st, ctx.here, om_addr, ctx.dirty_columns );
        generated = true;
        took_heavy = true;
    }
    if( took_heavy ) {
        const double heavy_ms = profile_ms( heavy_begin, profile_ticks( true ) );
        ctx.st.activity.last_heavy_tick = SDL_GetTicks();
        ctx.st.activity.last_heavy_ms = heavy_ms;
        ctx.frame_heavy_done = true;
    }
    if( generated ) {
        const double omt_ms = profile_ms( heavy_begin, profile_ticks( true ) );
        ++g_profile.far_omt;
        g_profile.far_omt_ms += omt_ms;
        g_profile.far_omt_max_ms = std::max( g_profile.far_omt_max_ms, omt_ms );
    }
}

void drain_far_sources( const far_drain_ctx &ctx, std::list<tripoint_abs_sm> &pending,
                        std::unordered_set<tripoint_abs_sm> &pending_set,
                        const bool require_visible, const bool allow_heavy,
                        const size_t scan_limit )
{
    size_t scanned = 0;
    const Uint64 drain_begin = profile_ticks( true );
    for( auto next = pending.begin();
         next != pending.end() && scanned < scan_limit && !ctx.frame_heavy_done &&
         profile_ms( drain_begin, profile_ticks( true ) ) < FAR_SOURCE_TIME_BUDGET_MS; ) {
        const tripoint_abs_sm sm_pos = *next;
        next = pending.erase( next );
        pending_set.erase( sm_pos );
        ++scanned;
        if( ctx.st.cache.count( sm_pos ) != 0 || ctx.st.missing.count( sm_pos ) != 0 ) {
            continue;
        }
        const tripoint_abs_ms sm_abs = project_to<coords::ms>( sm_pos );
        const point smd( sm_abs.x() - ctx.center_abs.x(), sm_abs.y() - ctx.center_abs.y() );
        const float wz = ( sm_pos.z() - ctx.cz ) * LEVEL_HEIGHT;
        if( sm_pos.z() < ctx.far_z_min || sm_pos.z() > ctx.far_z_max ||
            !in_far_band( ctx.center_abs, sm_pos ) ||
            ( require_visible &&
              ( !bounds_in_frusta( ctx.frustum, ctx.caster_frustum, static_cast<float>( smd.x ),
                                   static_cast<float>( smd.y ), static_cast<float>( smd.x + SEEX ),
                                   static_cast<float>( smd.y + SEEY ), wz ) ||
                !ctx.gray_los_visible( sm_abs + point_rel_ms( SEEX / 2, SEEY / 2 ) ) ) ) ) {
            continue;
        }
        if( const submap *resident = MAPBUFFER.get_submap_if_loaded( sm_pos ) ) {
            capture_snapshot( ctx.st, ctx.here, sm_pos, *resident, ctx.dirty_columns );
            continue;
        }
        const tripoint_abs_omt om_addr = project_to<coords::omt>( sm_pos );
        if( !allow_heavy && ctx.st.sidecar_absent.count( om_addr.xy() ) != 0 ) {
            pending.insert( next, sm_pos );
            pending_set.insert( sm_pos );
            continue;
        }
        if( load_far_sidecar( ctx.st, om_addr ) ) {
            if( ctx.st.cache.count( sm_pos ) == 0 ) {
                ctx.st.missing.insert( sm_pos );
            }
            continue;
        }
        if( !allow_heavy || !ctx.heavy_allowed ) {
            if( !allow_heavy ) {
                ctx.st.sidecar_absent.insert( om_addr.xy() );
            }
            pending.insert( next, sm_pos );
            pending_set.insert( sm_pos );
            continue;
        }
        execute_heavy_far_source( ctx, sm_pos, om_addr );
    }
}

const std::vector<point_rel_sm> &far_disc_offsets()
{
    static const std::vector<point_rel_sm> order = []() {
        constexpr int radius = ( FAR_SUBMAP_RADIUS + SEEX - 1 ) / SEEX;
        std::vector<point_rel_sm> out;
        for( int y = -radius; y <= radius; ++y ) {
            for( int x = -radius; x <= radius; ++x ) {
                if( x * x + y * y <= radius * radius ) {
                    out.emplace_back( x, y );
                }
            }
        }
        std::sort( out.begin(), out.end(),
        []( const point_rel_sm & a, const point_rel_sm & b ) {
            return a.x() * a.x() + a.y() * a.y() < b.x() * b.x() + b.y() * b.y();
        } );
        return out;
    }
    ();
    return order;
}

void capture_live_omt_column( far_terrain_store &st, const map &here,
                              const tripoint_abs_omt &om_addr,
                              std::unordered_set<tripoint_abs_omt> &dirty_columns )
{
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
        for( int slot = 0; slot < 4; ++slot ) {
            const tripoint_abs_sm pos = far_sidecar_submap( om_addr, z, slot );
            if( !here.has_loaded_submap( pos ) ) {
                continue;
            }
            if( const submap *live = MAPBUFFER.get_submap_if_loaded( pos ) ) {
                capture_snapshot( st, here, pos, *live, dirty_columns );
            }
        }
    }
}

tripoint_abs_sm farthest_ground_submap( const tripoint_abs_omt &om_addr,
                                        const tripoint_abs_ms &center_abs )
{
    tripoint_abs_sm ground = far_sidecar_submap( om_addr, 0, 0 );
    int ground_range2 = -1;
    for( int slot = 0; slot < 4; ++slot ) {
        const tripoint_abs_sm candidate = far_sidecar_submap( om_addr, 0, slot );
        const tripoint_abs_ms candidate_abs = project_to<coords::ms>( candidate );
        const point d( candidate_abs.x() - center_abs.x(), candidate_abs.y() - center_abs.y() );
        const int candidate_range2 = d.x * d.x + d.y * d.y;
        if( candidate_range2 > ground_range2 ) {
            ground_range2 = candidate_range2;
            ground = candidate;
        }
    }
    return ground;
}

void scan_passive_far_disc( const far_drain_ctx &ctx, const tripoint_abs_sm &center_sm,
                            const uint64_t buffer_revision )
{
    const bool verify_bubble = buffer_revision != ctx.st.verified_revision ||
                               calendar::turn != ctx.st.verified_turn;
    ctx.st.pregen.clear();
    ctx.st.pregen_set.clear();
    int acted = 0;
    for( const point_rel_sm &offset : far_disc_offsets() ) {
        if( acted >= FAR_SCAN_COLUMNS_PER_FRAME ) {
            break;
        }
        const tripoint_abs_omt om_addr = project_to<coords::omt>( center_sm + offset );
        if( ctx.here.inbounds( om_addr ) ) {
            if( verify_bubble ) {
                capture_live_omt_column( ctx.st, ctx.here, om_addr, ctx.dirty_columns );
            }
            continue;
        }
        if( ctx.st.sidecar_hashes.count( om_addr.xy() ) != 0 ) {
            continue;
        }
        if( load_far_sidecar( ctx.st, om_addr ) ) {
            ++acted;
            continue;
        }
        if( far_column_complete( ctx.st, om_addr ) ) {
            sync_far_sidecar( ctx.st, om_addr );
            ++acted;
            continue;
        }
        const tripoint_abs_sm ground = farthest_ground_submap( om_addr, ctx.center_abs );
        if( !in_far_band( ctx.center_abs, ground ) ) {
            continue;
        }
        if( ctx.st.pregen_set.insert( ground ).second ) {
            ctx.st.pregen.push_back( ground );
        }
        ++acted;
    }
    ctx.st.verified_revision = buffer_revision;
    ctx.st.verified_turn = calendar::turn;
    drain_far_sources( ctx, ctx.st.pregen, ctx.st.pregen_set, false, true, SIZE_MAX );
}

} // namespace

far_terrain_store &far_store()
{
    static far_terrain_store store;
    return store;
}

void reset_far_store_if_world_changed( far_terrain_store &st, const WORLD *current_world,
                                       const std::string &current_dimension,
                                       const uint64_t buffer_revision )
{
    if( st.world != current_world || st.dimension != current_dimension ) {
        st.world = current_world;
        st.dimension = current_dimension;
        st.cache.clear();
        st.lru.clear();
        st.pending.clear();
        st.pending_set.clear();
        st.pregen.clear();
        st.pregen_set.clear();
        st.missing.clear();
        st.missing_revision = 0;
        st.queue_center_valid = false;
        st.sidecar_hashes.clear();
        st.sidecar_absent.clear();
    }
    if( st.missing_revision != buffer_revision ) {
        st.missing_revision = buffer_revision;
        st.missing.clear();
    }
}

const distant_terrain_snapshot *far_snapshot_for(
    far_terrain_store &st, const map &here, const tripoint_abs_sm &p,
    std::unordered_set<tripoint_abs_omt> &dirty_columns )
{
    const auto cached = st.cache.find( p );
    if( cached != st.cache.end() && !here.has_loaded_submap( p ) ) {
        touch_snapshot( st, cached );
        return &cached->second;
    }
    const submap *resident = MAPBUFFER.get_submap_if_loaded( p );
    if( resident && ( cached == st.cache.end() || cached->second.from_sidecar ||
                      cached->second.geometry_stamp != resident->geometry_stamp() ) ) {
        return capture_snapshot( st, here, p, *resident, dirty_columns );
    }
    if( cached != st.cache.end() ) {
        touch_snapshot( st, cached );
        return &cached->second;
    }
    return nullptr;
}

void far_queue_source( far_terrain_store &st, const tripoint_abs_sm &p )
{
    if( st.cache.count( p ) == 0 && st.missing.count( p ) == 0 &&
        st.pending_set.insert( p ).second ) {
        st.pending.push_back( p );
    }
}

bool in_far_band( const tripoint_abs_ms &center_abs, const tripoint_abs_sm &p )
{
    const tripoint_abs_ms abs = project_to<coords::ms>( p );
    const point d( abs.x() - center_abs.x(), abs.y() - center_abs.y() );
    int max_corner_range2 = 0;
    for( const int x : {
             d.x, d.x + SEEX - 1
         } ) {
        for( const int y : {
                 d.y, d.y + SEEY - 1
             } ) {
            max_corner_range2 = std::max( max_corner_range2, x * x + y * y );
        }
    }
    if( max_corner_range2 <= VIEW_RADIUS * VIEW_RADIUS ) {
        return false;
    }
    const point nearest( std::clamp( 0, d.x, d.x + SEEX - 1 ),
                         std::clamp( 0, d.y, d.y + SEEY - 1 ) );
    return nearest.x * nearest.x + nearest.y * nearest.y <=
           FAR_SUBMAP_RADIUS * FAR_SUBMAP_RADIUS;
}

void sync_far_dirty_columns( far_terrain_store &st,
                             const std::unordered_set<tripoint_abs_omt> &dirty_columns )
{
    for( const tripoint_abs_omt &om_addr : dirty_columns ) {
        sync_far_sidecar( st, om_addr );
    }
    st.missing_revision = MAPBUFFER.content_revision();
}

void process_far_source_queues(
    far_terrain_store &st, map &here, const tripoint_abs_ms &center_abs,
    const tripoint_abs_sm &center_sm, const int cz, const int far_z_min, const int far_z_max,
    const uint64_t buffer_revision, const view_frustum &frustum, const view_frustum *caster_frustum,
    const std::function<bool( const tripoint_abs_ms & )> &gray_los_visible,
    std::unordered_set<tripoint_abs_omt> &dirty_columns )
{
    refresh_far_pending_queue( st, center_abs, center_sm, far_z_min, far_z_max );
    const Uint64 source_now = SDL_GetTicks();
    if( st.activity.center != center_abs.xy() ) {
        st.activity.center = center_abs.xy();
        st.activity.last_move_tick = source_now;
    }
    const Uint64 idle_ms = source_now - st.activity.last_move_tick;
    const bool passive = idle_ms >= FAR_SOURCE_PASSIVE_MS;
    const Uint64 heavy_gap = std::max<Uint64>( FAR_SOURCE_HEAVY_GAP_MS,
                             static_cast<Uint64>( st.activity.last_heavy_ms * FAR_SOURCE_HEAVY_DUTY ) );
    const bool heavy_allowed = passive &&
                               ( idle_ms >= FAR_SOURCE_FULL_DUTY_MS ||
                                 source_now - st.activity.last_heavy_tick >= heavy_gap );
    g_profile.far_idle_ms = static_cast<double>( idle_ms );

    const Uint64 source_begin = profile_ticks( true );
    bool frame_heavy_done = false;
    const far_drain_ctx ctx{
        st, here, center_abs, cz, far_z_min, far_z_max, frustum, caster_frustum,
        gray_los_visible, dirty_columns, heavy_allowed, frame_heavy_done
    };
    drain_far_sources( ctx, st.pending, st.pending_set, true, passive,
                       passive ? SIZE_MAX : FAR_SOURCE_SCAN_PER_FRAME );
    if( passive ) {
        scan_passive_far_disc( ctx, center_sm, buffer_revision );
    }
    sync_far_dirty_columns( st, dirty_columns );
    g_profile.far_source_ms = profile_ms( source_begin, profile_ticks( true ) );
    g_profile.far_pending = st.pending.size() + st.pregen.size();
    g_profile.far_cache_size = st.cache.size();
}

} // namespace render3d::detail

#endif // TILES
