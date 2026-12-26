#include "domains/worldgen/overmap_speculative_prefetch.h"

#include <atomic>
#include <filesystem>
#include <utility>

#include "domains/camp/basecamp.h"
#include "domains/character/character.h"
#include "domains/game/world_ops.h"
#include "domains/map/map.h"
#include "domains/map/point.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_internal.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/regional_settings.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"

bool overmap_speculative_ctx::contains_unique_special( const overmap_special_id &id ) const
{
    return placed_unique_specials.find( id ) != placed_unique_specials.end();
}

void overmap_speculative_ctx::add_unique_special( const overmap_special_id &id )
{
    if( placed_unique_specials.emplace( id ).second ) {
        added_unique_specials.push_back( id );
    }
}

void overmap_speculative_ctx::log_unique_special( const overmap_special_id &id )
{
    logged_unique_specials.push_back( id );
}

unique_special_deck_state &overmap_speculative_ctx::get_deck_state(
    const overmap_special_id &id, int successes, int deck_size )
{
    auto [it, inserted] = unique_special_decks.try_emplace( id );
    unique_special_deck_state &deck = it->second;
    if( inserted || deck.successes != successes || deck.deck_size != deck_size ||
        deck.cards_remain <= 0 || deck.successes_remain > deck.cards_remain ||
        deck.successes_remain > successes || deck.to_place < 0 ) {
        deck.successes = successes;
        deck.deck_size = deck_size;
        deck.successes_remain = successes;
        deck.cards_remain = deck_size;
        if( inserted ) {
            deck.to_place = 0;
        }
    }
    return deck;
}

void overmap_speculative_ctx::consume_deck_placement( const overmap_special_id &id )
{
    auto it = unique_special_decks.find( id );
    if( it != unique_special_decks.end() && it->second.to_place > 0 ) {
        it->second.to_place--;
    }
}

bool overmap_speculative_ctx::is_neighbor_safe_worldgen_tile( const tripoint_abs_omt &p ) const
{
    return neighbor_safe_worldgen_tiles.find( p ) != neighbor_safe_worldgen_tiles.end();
}

namespace
{
std::uint64_t mix_camp_seed( const std::uint64_t world_seed, const tripoint_abs_omt &loc ) noexcept
{
    std::uint64_t h = world_seed ^ 0xD1B54A32D192ED03ULL;
    h ^= static_cast<std::uint64_t>( static_cast<std::uint32_t>( loc.x() ) ) *
         0xBF58476D1CE4E5B9ULL;
    h ^= static_cast<std::uint64_t>( static_cast<std::uint32_t>( loc.y() ) ) *
         0x94D049BB133111EBULL;
    h ^= static_cast<std::uint64_t>( static_cast<std::uint32_t>( loc.z() ) ) *
         0x9E3779B97F4A7C15ULL;
    h = ( h ^ ( h >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
    h = ( h ^ ( h >> 27 ) ) * 0x94D049BB133111EBULL;
    return h ^ ( h >> 31 );
}

void place_special_camp_now(
    ccb::sim::WorldRuntime *const wr, overmapbuffer &omb,
    const tripoint_abs_omt &camp_loc, const faction_id &owner, const std::string &name )
{
    const std::uint64_t world_seed =
        wr != nullptr ? ccb::domains::game::get_seed( *wr ) : rng_get_first_seed();
    const std::uint64_t mixed = mix_camp_seed( world_seed, camp_loc );
    cata_default_random_engine camp_rng( static_cast<unsigned int>( mixed ^ ( mixed >> 32 ) ) );
    const ccb::sim::random::ScopedEngineOverride rng_guard( camp_rng );
    if( wr != nullptr && wr->active_map_context() != nullptr ) {
        map &here = wr->current_map();
        here.add_camp( camp_loc, "faction_camp", false );
    } else {
        basecamp temp_camp( "faction_camp", camp_loc, wr );
        omb.add_camp( temp_camp );
        if( wr != nullptr && wr->primary_character() != nullptr ) {
            wr->primary_character()->identity().camps.insert( camp_loc );
        }
    }
    std::optional<basecamp *> bcp = omb.find_camp( camp_loc.xy() );
    if( !bcp ) {
        debugmsg( "Camp placement during special generation failed at %s", camp_loc.to_string() );
        return;
    }
    basecamp *const temp_camp = *bcp;
    temp_camp->set_owner( owner );
    temp_camp->set_name( name );
    temp_camp->define_camp( camp_loc, "faction_base_bare_bones_NPC_camp_0", false );
}
} // namespace

namespace ccb::internal::overmap_speculative
{

struct speculative_overmap_entry {
    std::unique_ptr<overmap> om;
    overmap_speculative_ctx ctx;
};

struct SpeculativeOvermapState {
    ccb::sim::OpaqueMutex mutex;
    std::atomic<bool> cancel{ false };
    std::atomic<int> in_flight{ 0 };
    std::unordered_set<point_abs_om> queued;
    std::unordered_map<point_abs_om, speculative_overmap_entry> ready;
};

namespace
{

constexpr std::array<point, 8> surrounding_om_offsets{{
        point( -1, -1 ), point( 0, -1 ), point( 1, -1 ), point( -1, 0 ),
        point( 1, 0 ), point( -1, 1 ), point( 0, 1 ), point( 1, 1 )
    }};

struct SpeculativeInFlightGuard {
    std::shared_ptr<SpeculativeOvermapState> state;
    point_abs_om target_om;

    ~SpeculativeInFlightGuard() {
        if( state ) {
            {
                ccb::sim::OpaqueLock lock( state->mutex );
                state->queued.erase( target_om );
            }
            state->in_flight.fetch_sub( 1, std::memory_order_acq_rel );
        }
    }
};

void populate_speculative_snapshot( overmapbuffer &omb, const point_abs_om &target_om,
                                    overmap_speculative_ctx &ctx )
{
    ctx.target_om = target_om;
    ctx.region = omb.get_overmap_region( tripoint_abs_om( target_om, 0 ) );
    ctx.worldgen_state_gen = omb.worldgen_state_generation();
    ctx.neighbor_mask = 0;
    for( std::size_t i = 0; i < four_adjacent_offsets.size(); ++i ) {
        const overmap *const nb = omb.get_existing( target_om + four_adjacent_offsets[i] );
        if( nb != nullptr ) {
            ctx.neighbor_mask |= static_cast<std::uint8_t>( 1U << i );
            ctx.neighbor_connections_out[i] = nb->connections_out;
        }
    }
    for( std::size_t i = 0; i < surrounding_om_offsets.size(); ++i ) {
        const overmap *const nb = omb.get_existing( target_om + surrounding_om_offsets[i] );
        if( nb == nullptr ) {
            ctx.surrounding_exists[i] = false;
            ctx.surrounding_special_counts[i] = 0;
            continue;
        }
        ctx.surrounding_exists[i] = true;
        ctx.surrounding_special_counts[i] = nb->overmap_special_placements.size();
        const point_abs_omt nb_base = nb->global_base_point();
        for( const auto &kv : nb->overmap_special_placements ) {
            if( kv.second.obj().has_flag( "SAFE_AT_WORLDGEN" ) ) {
                ctx.neighbor_safe_worldgen_tiles.emplace( nb_base + kv.first.xy().raw(), kv.first.z() );
            }
        }
    }
    ctx.snapshot_placed_unique_specials = omb.global_state.placed_unique_specials;
    ctx.placed_unique_specials = ctx.snapshot_placed_unique_specials;
    ctx.snapshot_unique_special_decks = omb.global_state.unique_special_decks;
    ctx.unique_special_decks = ctx.snapshot_unique_special_decks;
}

bool snapshot_still_valid( overmapbuffer &omb, const point_abs_om &target_om,
                           const speculative_overmap_entry &entry )
{
    if( entry.ctx.aborted || !entry.om ) {
        return false;
    }
    if( entry.ctx.worldgen_state_gen != omb.worldgen_state_generation() ) {
        return false;
    }
    if( entry.ctx.region != omb.get_overmap_region( tripoint_abs_om( target_om, 0 ) ) ) {
        return false;
    }
    if( has_saved_or_pending_overmap_file( omb.world(), target_om ) ) {
        return false;
    }
    for( std::size_t i = 0; i < four_adjacent_offsets.size(); ++i ) {
        const overmap *const nb = omb.get_existing( target_om + four_adjacent_offsets[i] );
        const bool had = ( entry.ctx.neighbor_mask & static_cast<std::uint8_t>( 1U << i ) ) != 0;
        if( ( nb != nullptr ) != had ) {
            return false;
        }
        if( nb != nullptr && nb->connections_out != entry.ctx.neighbor_connections_out[i] ) {
            return false;
        }
    }
    std::unordered_set<tripoint_abs_omt> current_safe_tiles;
    for( std::size_t i = 0; i < surrounding_om_offsets.size(); ++i ) {
        const overmap *const nb = omb.get_existing( target_om + surrounding_om_offsets[i] );
        if( ( nb != nullptr ) != entry.ctx.surrounding_exists[i] ) {
            return false;
        }
        if( nb == nullptr ) {
            continue;
        }
        if( nb->overmap_special_placements.size() != entry.ctx.surrounding_special_counts[i] ) {
            return false;
        }
        const point_abs_omt nb_base = nb->global_base_point();
        for( const auto &kv : nb->overmap_special_placements ) {
            if( kv.second.obj().has_flag( "SAFE_AT_WORLDGEN" ) ) {
                current_safe_tiles.emplace( nb_base + kv.first.xy().raw(), kv.first.z() );
            }
        }
    }
    if( current_safe_tiles != entry.ctx.neighbor_safe_worldgen_tiles ) {
        return false;
    }
    if( entry.ctx.snapshot_placed_unique_specials != omb.global_state.placed_unique_specials ||
        entry.ctx.snapshot_unique_special_decks != omb.global_state.unique_special_decks ) {
        return false;
    }
    return true;
}

void evict_stale_or_excess_ready( SpeculativeOvermapState &state, const point_abs_om &keep )
{
    while( state.ready.size() >= 2 ) {
        auto victim = state.ready.begin();
        if( victim->first == keep ) {
            ++victim;
        }
        if( victim == state.ready.end() ) {
            break;
        }
        state.ready.erase( victim );
    }
}

void run_speculative_generation( ccb::sim::WorldRuntime *const wr,
                                 const std::shared_ptr<SpeculativeOvermapState> &state,
                                 speculative_overmap_entry entry )
{
    if( !state || state->cancel.load( std::memory_order_acquire ) || wr == nullptr ) {
        return;
    }
    const point_abs_om target_om = entry.ctx.target_om;
    entry.om = std::make_unique<overmap>( wr, entry.ctx.region, target_om );
    entry.om->generate_speculative( entry.ctx );
    if( entry.ctx.aborted || state->cancel.load( std::memory_order_acquire ) ) {
        return;
    }
    ccb::sim::OpaqueLock lock( state->mutex );
    if( state->cancel.load( std::memory_order_acquire ) ) {
        return;
    }
    evict_stale_or_excess_ready( *state, target_om );
    state->ready.insert_or_assign( target_om, std::move( entry ) );
}

} // namespace

std::shared_ptr<SpeculativeOvermapState> create_speculative_state()
{
    return std::make_shared<SpeculativeOvermapState>();
}

bool has_saved_or_pending_overmap_file(
    ccb::sim::WorldRuntime *const wr, const point_abs_om &loc )
{
    if( wr == nullptr ) {
        return false;
    }
    ccb::domains::savegame::async_save_writer *const writer =
        ccb::domains::savegame::find_async_save_writer( wr );
    const std::string terfilename = overmapbuffer::terrain_filename( loc );
    const WORLD *const cur_world = wr->current_world();
    const bool compressed = cur_world != nullptr && cur_world->has_compression_enabled();
    if( compressed ) {
        const std::filesystem::path terfilename_path = std::filesystem::u8path( terfilename );
        const cata_path zzip_path = PATH_INFO::current_dimension_save_path( wr ) /
                                    zzip_overmap_directory / terfilename_path + zzip_suffix;
        if( writer != nullptr ) {
            std::shared_ptr<const std::string> pending_ter;
            const ccb::domains::savegame::pending_lookup_status pstatus =
                writer->lookup_pending( zzip_path.get_unrelative_path(), terfilename_path, pending_ter );
            if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready ||
                ( pstatus != ccb::domains::savegame::pending_lookup_status::pending_delete &&
                  writer->has_pending_path( zzip_path.get_unrelative_path() ) ) ) {
                return true;
            }
        }
        return file_exist( zzip_path );
    }
    const cata_path terpath = PATH_INFO::current_dimension_save_path( wr ) / terfilename;
    if( writer != nullptr ) {
        std::shared_ptr<const std::string> pending_ter;
        const ccb::domains::savegame::pending_lookup_status pstatus =
            writer->lookup_pending( terpath.get_unrelative_path(), {}, pending_ter );
        if( pstatus == ccb::domains::savegame::pending_lookup_status::payload_ready ||
            ( pstatus != ccb::domains::savegame::pending_lookup_status::pending_delete &&
              writer->has_pending_path( terpath.get_unrelative_path() ) ) ) {
            return true;
        }
    }
    return file_exist( terpath );
}

void queue_speculative_overmap_impl(
    overmapbuffer &omb, const std::shared_ptr<SpeculativeOvermapState> &state,
    bool &destroy_hook_registered, const point_abs_om &target_om )
{
    ccb::sim::WorldRuntime *const wr = omb.world();
    if( !state || state->cancel.load( std::memory_order_acquire ) || wr == nullptr ||
        !north_america::active( wr ) ) {
        return;
    }
    if( ccb::sim::scripting::domain_script_port( wr ).has_overmap_special_handlers() ) {
        return;
    }
    if( !options_manager::get_option<std::string>( wr->options(),
            "OVERMAP_PREGENERATED_PATH" ).empty() ) {
        return;
    }
    if( omb.get_existing( target_om ) != nullptr ||
        has_saved_or_pending_overmap_file( wr, target_om ) ) {
        return;
    }
    if( !destroy_hook_registered ) {
        destroy_hook_registered = true;
        wr->register_destroy_hook( [state]( std::uint64_t ) {
            drain_speculative_overmap_state( state );
        } );
    }

    auto entry = std::make_shared<speculative_overmap_entry>();
    populate_speculative_snapshot( omb, target_om, entry->ctx );

    {
        ccb::sim::OpaqueLock lock( state->mutex );
        if( state->queued.count( target_om ) != 0 ) {
            return;
        }
        const auto ready_it = state->ready.find( target_om );
        if( ready_it != state->ready.end() ) {
            if( snapshot_still_valid( omb, target_om, ready_it->second ) ) {
                return;
            }
            state->ready.erase( ready_it );
        }
        if( state->in_flight.load( std::memory_order_acquire ) >= 1 ) {
            return;
        }
        evict_stale_or_excess_ready( *state, target_om );
        state->queued.insert( target_om );
        state->in_flight.fetch_add( 1, std::memory_order_acq_rel );
    }

    const bool submitted = ccb::sim::submit_background_compute_task(
    [wr, state, target_om, entry = std::move( entry )]() mutable {
        SpeculativeInFlightGuard guard{ state, target_om };
        run_speculative_generation( wr, state, std::move( *entry ) );
    } );
    if( !submitted ) {
        ccb::sim::OpaqueLock lock( state->mutex );
        state->queued.erase( target_om );
        state->in_flight.fetch_sub( 1, std::memory_order_acq_rel );
    }
}

void wait_for_speculative_overmap_impl(
    const std::shared_ptr<SpeculativeOvermapState> &state, const point_abs_om &target_om )
{
    if( !state ) {
        return;
    }
    for( ;; ) {
        if( state->cancel.load( std::memory_order_acquire ) ) {
            return;
        }
        {
            ccb::sim::OpaqueLock lock( state->mutex );
            if( state->queued.count( target_om ) == 0 ) {
                return;
            }
        }
        ccb::sim::sleep_for_ms( 1 );
    }
}

bool has_ready_speculative_overmap_impl(
    const std::shared_ptr<SpeculativeOvermapState> &state, const point_abs_om &target_om )
{
    if( !state ) {
        return false;
    }
    ccb::sim::OpaqueLock lock( state->mutex );
    return state->ready.count( target_om ) != 0;
}

bool try_take_speculative_overmap_impl(
    overmapbuffer &omb, const std::shared_ptr<SpeculativeOvermapState> &state,
    const point_abs_om &target_om, std::unique_ptr<overmap> &out_om,
    overmap_speculative_ctx &out_ctx )
{
    if( !state || state->cancel.load( std::memory_order_acquire ) ) {
        return false;
    }
    wait_for_speculative_overmap_impl( state, target_om );
    speculative_overmap_entry taken;
    {
        ccb::sim::OpaqueLock lock( state->mutex );
        const auto it = state->ready.find( target_om );
        if( it == state->ready.end() ) {
            return false;
        }
        if( !snapshot_still_valid( omb, target_om, it->second ) ) {
            state->ready.erase( it );
            return false;
        }
        taken = std::move( it->second );
        state->ready.erase( it );
    }
    out_om = std::move( taken.om );
    out_ctx = std::move( taken.ctx );
    return true;
}

void drain_speculative_overmap_state( const std::shared_ptr<SpeculativeOvermapState> &state )
{
    if( !state ) {
        return;
    }
    state->cancel.store( true, std::memory_order_release );
    while( state->in_flight.load( std::memory_order_acquire ) > 0 ) {
        ccb::sim::sleep_for_ms( 1 );
    }
    {
        ccb::sim::OpaqueLock lock( state->mutex );
        state->queued.clear();
        state->ready.clear();
    }
    state->cancel.store( false, std::memory_order_release );
}

void apply_speculative_commit_state( overmapbuffer &omb, const overmap_speculative_ctx &ctx )
{
    for( const overmap_special_id &id : ctx.added_unique_specials ) {
        omb.add_unique_special( id );
    }
    for( const overmap_special_id &id : ctx.logged_unique_specials ) {
        omb.log_unique_special( id );
    }
    omb.global_state.unique_special_decks = ctx.unique_special_decks;
    ccb::sim::WorldRuntime *const wr = omb.world();
    if( ctx.deferred_camps.empty() || wr == nullptr ) {
        return;
    }
    for( const deferred_camp_placement &dc : ctx.deferred_camps ) {
        place_special_camp_now( wr, omb, dc.loc, dc.owner, dc.name );
    }
}

} // namespace ccb::internal::overmap_speculative

void place_or_defer_special_camp(
    overmap &om, const tripoint_abs_omt &camp_loc,
    const faction_id &owner, const std::string &name )
{
    if( om.speculative_ctx() != nullptr ) {
        om.speculative_ctx()->deferred_camps.push_back(
            deferred_camp_placement{ camp_loc, owner, name } );
        return;
    }
    ccb::sim::WorldRuntime *const wr = om.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr &&
                 wr->overmaps() != nullptr );
    place_special_camp_now( wr, *wr->overmaps(), camp_loc, owner, name );
}

void overmapbuffer::queue_speculative_overmap( const point_abs_om &p )
{
    ccb::internal::overmap_speculative::queue_speculative_overmap_impl(
        *this, speculative_state_, speculative_destroy_hook_registered_, p );
}

void overmapbuffer::wait_for_speculative_overmap( const point_abs_om &p )
{
    ccb::internal::overmap_speculative::wait_for_speculative_overmap_impl(
        speculative_state_, p );
}

bool overmapbuffer::has_ready_speculative_overmap( const point_abs_om &p ) const
{
    return ccb::internal::overmap_speculative::has_ready_speculative_overmap_impl(
               speculative_state_, p );
}

void overmapbuffer::drain_speculative_overmaps()
{
    ccb::internal::overmap_speculative::drain_speculative_overmap_state( speculative_state_ );
}
