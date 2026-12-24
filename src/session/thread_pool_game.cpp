#include "session/thread_pool.h"
#include "sim/world/opaque_sync.h"

#include <algorithm>
#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>

#include "domains/systems/crash.h"
#include "domains/game/init.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_id_utils.h"

namespace
{
void initialize_game_worker()
{
    // Windows installs signal handlers per-thread for hardware exception signals
    // (SIGSEGV, SIGFPE, SIGILL).  Re-run the crash handler setup so that crashes
    // on worker threads are caught and logged the same way as main-thread crashes.
    // On POSIX the signal disposition is process-wide, so this is a no-op.
    init_crash_handlers();

    // Legacy workers use a separate RNG. Value-only kernels must not consume
    // any RNG; their outcomes must be independent of scheduling and worker IDs.
    // Mix thread ID with current time for a unique-ish seed per worker.
    const unsigned int seed =
        static_cast<unsigned int>( std::hash<std::thread::id> {}( std::this_thread::get_id() ) ) ^
        static_cast<unsigned int>(
            std::chrono::high_resolution_clock::now().time_since_epoch().count() );
    rng_set_worker_seed( seed );

}

unsigned compute_workers()
{
    const unsigned hardware = std::thread::hardware_concurrency();
    if( hardware <= 1 ) {
        return 0;
    }
    // The safe value-only domains have independent enable/admission options.
    // The legacy switch still controls only generic parallel_for callers.
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    if( options_manager::has_option( opts, "MULTITHREADING_ENABLED" ) &&
        options_manager::get_option<bool>( opts, "MULTITHREADING_ENABLED" ) ) {
        const int requested = options_manager::get_option<int>( opts, "THREAD_POOL_WORKERS" );
        if( requested > 0 ) {
            return static_cast<unsigned>( requested );
        }
        return hardware - 1;
    }
    return std::min( hardware - 1, 7U );
}
} // namespace

std::shared_ptr<cata_thread_pool> get_compute_pool()
{
    // One process-lifetime executor; frames retain only their own input/output
    // buffers. Every domain drains its accepted tasks before releasing a lease.
    static auto pool = std::make_shared<cata_thread_pool>( compute_workers(), 64,
                       initialize_game_worker );
    return pool;
}

cata_thread_pool &get_thread_pool()
{
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    static const bool enabled = options_manager::has_option( opts, "MULTITHREADING_ENABLED" ) &&
                                options_manager::get_option<bool>( opts, "MULTITHREADING_ENABLED" );
    if( !enabled ) {
        static cata_thread_pool serial( 0 );
        return serial;
    }
    return *get_compute_pool();
}

namespace ccb::sim
{

void parallel_for_indices( const int count, const std::function<void( int )> &fn )
{
    if( count <= 0 || !fn ) {
        return;
    }
    ccb::systems::scoped_parallel_string_id_lookup parallel_lookup_guard;
    parallel_for( 0, count, fn );
}

void parallel_for_compute_indices( const int count, const std::function<void( int )> &fn )
{
    if( count <= 0 || !fn ) {
        return;
    }
    ccb::systems::scoped_parallel_string_id_lookup parallel_lookup_guard;
    parallel_for_compute( 0, count, fn );
}

void parallel_for_compute_dynamic( const int count, const std::function<void( int )> &fn )
{
    if( count <= 0 || !fn ) {
        return;
    }
    ccb::systems::scoped_parallel_string_id_lookup parallel_lookup_guard;
    ::parallel_for_compute_dynamic( 0, count, fn );
}

bool submit_background_compute_task( std::function<void()> task )
{
    if( !task || is_pool_worker_thread() ) {
        return false;
    }
    const std::shared_ptr<cata_thread_pool> pool = get_compute_pool();
    if( !pool || pool->num_workers() == 0 ) {
        return false;
    }
    auto parallel_lookup_guard =
        std::make_shared<ccb::systems::scoped_parallel_string_id_lookup>();
    pool->submit( [inner = std::move( task ),
          guard = std::move( parallel_lookup_guard )]() mutable {
        struct scope_reset {
            std::shared_ptr<ccb::systems::scoped_parallel_string_id_lookup> &g;
            ~scope_reset() noexcept {
                g.reset();
            }
        } reset_on_exit{ guard };
        inner();
    } );
    return true;
}

} // namespace ccb::sim
