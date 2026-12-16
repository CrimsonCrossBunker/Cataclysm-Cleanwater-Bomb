#include "domains/creatures/monster_scent_batch.h"

#include <algorithm>
#include <memory>
#include <new>
#include <system_error>

#include "domains/creatures/monster_batch_policy.h"
#include "domains/creatures/scent_map.h"
#include "domains/map/map.h"
#include "domains/map/map_iterator.h"
#include "session/thread_pool.h"
#include "sim/world/world_runtime.h"

namespace
{
constexpr std::size_t max_sources = 16384;

struct scent_batch_state {
    monster_scent_batch *current = nullptr;
    monster_batch_policy policy;
};

scent_batch_state &state_for( const ccb::sim::WorldRuntime &world )
{
    std::shared_ptr<void> slot = world.get_or_init_cache_slot(
    ccb::sim::WorldDomainSlot::monster_scent_batch, []() -> std::shared_ptr<void> {
        return std::make_shared<scent_batch_state>();
    } );
    return *static_cast<scent_batch_state *>( slot.get() );
}
} // namespace

bool monster_scent_batch::should_observe_serial( const map &here )
{
    const ccb::sim::WorldRuntime *const world = here.world();
    return world != nullptr && state_for( *world ).policy.should_observe( 0 );
}

void monster_scent_batch::observe_serial( const map &here, double microseconds )
{
    if( const ccb::sim::WorldRuntime *const world = here.world() ) {
        state_for( *world ).policy.observe( 0, microseconds );
    }
}

bool monster_scent_batch::worth_collecting( const ccb::sim::WorldRuntime &world,
        std::size_t population )
{
    return state_for( world ).policy.worth_collecting( 0, std::min( population, max_sources ), 512,
            20.0 );
}

monster_scent_batch::~monster_scent_batch()
{
    if( world_ == nullptr ) {
        return;
    }
    scent_batch_state &state = state_for( *world_ );
    if( attempted_ ) {
        state.policy.finish( 0, task_count_, overhead_, used_count_ * serial_cost_ );
    }
    for( auto **link = &state.current; *link; link = &( *link )->previous_ ) {
        if( *link == this ) {
            *link = previous_;
            break;
        }
    }
}

void monster_scent_batch::add( const tripoint_bub_ms &position )
{
    if( published_ || indices_.size() >= max_sources ) {
        return;
    }
    indices_.emplace( position, indices_.size() );
}

void monster_scent_batch::prepare( const map &here, const scent_map &scents )
try
{
    static_assert( SCENT_MAP_Z_REACH == 1 );
    const ccb::sim::WorldRuntime *const world = here.world();
    if( world == nullptr || published_ || attempted_ || indices_.size() < 512 ||
        is_pool_worker_thread() || get_thread_pool().num_workers() < 2 ) {
        return;
    }
    scent_batch_state &state = state_for( *world );
    if( !state.policy.begin( 0, indices_.size(), 512, 20.0 ) ) {
        return;
    }
    serial_cost_ = state.policy.estimate( 0 );
    const std::size_t chunks = monster_batch_policy::chunks( indices_.size(),
                               get_thread_pool().num_workers(), 256, serial_cost_ );
    if( chunks < 2 ) {
        return;
    }
    world_ = world;
    attempted_ = true;
    task_count_ = indices_.size();
    monster_batch_timer preparation( overhead_ );
    monster_scent_snapshot snapshot;
    snapshot.width = MAPSIZE_X;
    snapshot.height = MAPSIZE_Y;
    snapshot.z = here.get_abs_sub().z();
    snapshot.values = scents.snapshot_values();
    entries_.resize( indices_.size() );
    for( const auto &source : indices_ ) {
        const auto range = here.points_in_radius( source.first, 1, SCENT_MAP_Z_REACH );
        auto &entry = entries_[source.second];
        entry.min = range.min();
        entry.max = range.max();
    }
    map_ = &here;
    scents_ = &scents;
    origin_ = here.get_abs_sub();
    revision_ = scents.revision();
    parallel_for( 0, static_cast<int>( chunks ),
    [&]( int chunk ) {
        const std::size_t end = entries_.size() * ( chunk + 1 ) / chunks;
        for( std::size_t i = entries_.size() * chunk / chunks; i < end; ++i ) {
            auto &entry = entries_[i];
            entry.ranking = rank_monster_scent( snapshot, entry.min, entry.max );
        }
    } );
    previous_ = state.current;
    state.current = this;
    published_ = true;
} catch( const std::bad_alloc & )
{
    entries_.clear();
    indices_.clear();
} catch( const std::system_error & )
{
    entries_.clear();
    indices_.clear();
}

std::optional<std::vector<tripoint_bub_ms>> monster_scent_batch::directions(
            const map &here, const scent_map &scents, const tripoint_bub_ms &position, int minimum )
{
    const ccb::sim::WorldRuntime *const world = here.world();
    if( world == nullptr ) {
        return std::nullopt;
    }
    auto *batch = state_for( *world ).current;
    while( batch && batch->map_ != &here ) {
        batch = batch->previous_;
    }
    if( !batch || batch->map_ != &here || batch->scents_ != &scents || minimum <= 0 ||
        batch->origin_ != here.get_abs_sub() || batch->revision_ != scents.revision() ) {
        return std::nullopt;
    }
    const auto found = batch->indices_.find( position );
    if( found == batch->indices_.end() ) {
        return std::nullopt;
    }
    monster_batch_timer validation( batch->overhead_ );
    ++batch->used_count_;
    return select_monster_scent( batch->entries_[found->second].ranking, minimum,
    [&]( const tripoint_bub_ms & candidate ) {
        return scents.inbounds( candidate );
    } );
}
