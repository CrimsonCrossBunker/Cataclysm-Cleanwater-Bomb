#include "sim/world/world_runtime.h"

#include <algorithm>
#include <utility>

namespace ccb::sim
{

TurnClock::TurnClock( const std::int64_t initial_turn ) noexcept : turn_( initial_turn )
{
}

void TurnClock::bind_external( const read_hook reader, const write_hook writer,
                               void *const ctx ) noexcept
{
    reader_ = reader;
    writer_ = writer;
    ctx_ = ctx;
}

std::int64_t TurnClock::current_turn() const noexcept
{
    if( reader_ != nullptr ) {
        return reader_( ctx_ );
    }
    return turn_;
}

void TurnClock::set_turn( const std::int64_t turn ) noexcept
{
    turn_ = turn;
    if( writer_ != nullptr ) {
        writer_( ctx_, turn );
    }
}

void TurnClock::advance( const std::int64_t delta ) noexcept
{
    set_turn( current_turn() + delta );
}

SeededRandomSource::SeededRandomSource( const std::uint64_t seed ) : engine_( seed )
{
}

void SeededRandomSource::reseed( const std::uint64_t seed )
{
    engine_.seed( seed );
}

std::uint64_t SeededRandomSource::next_u64()
{
    return engine_();
}

int SeededRandomSource::range( int lo, int hi )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    std::uniform_int_distribution<int> dist( lo, hi );
    return dist( engine_ );
}

bool SeededRandomSource::chance_one_in( const int chance )
{
    if( chance <= 1 ) {
        return chance == 1;
    }
    return range( 0, chance - 1 ) == 0;
}

bool SeededRandomSource::chance_x_in_y( const double x, const double y )
{
    if( y <= 0.0 || x <= 0.0 ) {
        return false;
    }
    if( x >= y ) {
        return true;
    }
    std::uniform_real_distribution<double> dist( 0.0, 1.0 );
    return dist( engine_ ) < ( x / y );
}

WorldRuntime::WorldRuntime( WorldRuntimeServices services, const std::uint64_t seed ) :
    services_( services ), default_rng_( seed ),
    sim_rng_engine_( seed != 0 ? static_cast<SimRandomEngine::result_type>( seed ) : 1U )
{
}

WorldRuntime WorldRuntime::create_standalone(
    const ContentDatabase &content, const SimConfig &config, const std::uint64_t seed )
{
    WorldRuntimeServices services;
    services.content = &content;
    services.config = &config;
    return WorldRuntime( services, seed );
}

const ContentDatabase &WorldRuntime::content() const noexcept
{
    return services_.content != nullptr ? *services_.content : ContentDatabase::empty();
}

const SimConfig &WorldRuntime::config() const noexcept
{
    static const SimConfig default_config = SimConfig::defaults();
    return services_.config != nullptr ? *services_.config : default_config;
}

IScriptHookRegistry *WorldRuntime::script_hooks() const noexcept
{
    return services_.script_hooks != nullptr ? services_.script_hooks :
           default_script_hook_registry();
}

void WorldRuntime::set_script_hooks( IScriptHookRegistry *const hooks ) noexcept
{
    services_.script_hooks = hooks;
}

void WorldRuntime::set_random( RandomSource *const rng ) noexcept
{
    rng_ = rng != nullptr ? rng : &default_rng_;
}

} // namespace ccb::sim
