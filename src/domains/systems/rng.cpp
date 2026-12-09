#include "domains/systems/rng.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <unordered_map>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/units.h"

namespace ccb::sim::random
{

unsigned int bits( const WorldRuntime *const world )
{
    // Whole uint range.
    std::uniform_int_distribution<unsigned int> rng_uint_dist;
    return rng_uint_dist( engine( world ) );
}

int range( const WorldRuntime *const world, int lo, int hi )
{
    std::uniform_int_distribution<int> rng_int_dist;
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    return rng_int_dist( engine( world ), std::uniform_int_distribution<>::param_type( lo, hi ) );
}

bool chance( const WorldRuntime *const world, const int n )
{
    return n <= 1 || range( world, 0, n - 1 ) == 0;
}

bool ratio( const WorldRuntime *const world, const double x, const double y )
{
    return rng_float( world, 0.0, 1.0 ) <= x / y;
}

} // namespace ccb::sim::random

namespace
{
struct visual_rng_registry {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<std::uint64_t, std::mt19937> by_thread;
};

std::atomic<std::chrono::high_resolution_clock::rep> g_first_rng_seed{ 0 };

visual_rng_registry &visual_rng_map()
{
    static visual_rng_registry *const instance = new visual_rng_registry();
    return *instance;
}
} // namespace

int rng_visual( int lo, int hi )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    visual_rng_registry &reg = visual_rng_map();
    ccb::sim::OpaqueLock lock( reg.mutex );
    const std::uint64_t tid = ccb::sim::current_thread_token();
    auto it = reg.by_thread.find( tid );
    if( it == reg.by_thread.end() ) {
        it = reg.by_thread.emplace( tid, std::mt19937( static_cast<unsigned int>(
                                        std::chrono::steady_clock::now().time_since_epoch().count() ) ) ).first;
    }
    return std::uniform_int_distribution<int>( lo, hi )( it->second );
}

double rng_float( const ccb::sim::WorldRuntime *const world, double lo, double hi )
{
    std::uniform_real_distribution<double> rng_real_dist;
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    if( std::isfinite( lo ) && std::isfinite( hi ) ) {
        return rng_real_dist( ccb::sim::random::engine( world ),
                              std::uniform_real_distribution<>::param_type( lo, hi ) );
    }
    debugmsg( "rng_float called with nan/inf" );
    return 0;
}

units::angle random_direction( const ccb::sim::WorldRuntime *const world )
{
    return rng_float( world, 0_pi_radians, 2_pi_radians );
}

// Returns the area under a curve with provided standard deviation and center
// from difficulty to positive infinity. That is, the chance that a normal roll on
// said curve will return a value of difficulty or greater.
float normal_roll_chance( float center, float stddev, float difficulty )
{
    cata_assert( stddev >= 0.f );
    // We're going to be using them a lot, so let's name our variables.
    // M = the given "center" of the curve
    // S = the given standard deviation of the curve
    // A = the difficulty
    // So, the equation of the normal curve is...
    // y = (1.f/(S*std::sqrt(2 * M_PI))) * exp(-(std::pow(x - M, 2))/(2 * std::pow(S, 2)))
    // Thanks to wolfram alpha, we know the integral of that from A to B to be
    // 0.5 * (erf((M-A)/(std::sqrt(2) * S)) - erf((M-B)/(std::sqrt(2) * S)))
    // And since we know B to be infinity, we can simplify that to
    // 0.5 * (erfc((A-m)/(std::sqrt(2)* S))+sgn(S)-1) (as long as S != 0)
    // Wait a second, what are erf, erfc and sgn?
    // Oh, those are the error function, complementary error function, and sign function
    // Luckily, erf() is provided to us in math.h, and erfc is just 1 - erf
    // Sign is pretty obvious x > 0 ? x == 0 ? 0 : 1 : -1;
    // Since we know S will always be > 0, that term vanishes.

    // With no standard deviation, we will always return center
    if( stddev == 0.f ) {
        return ( center > difficulty ) ? 1.f : 0.f;
    }

    float numerator = difficulty - center;
    float denominator = std::sqrt( 2 ) * stddev;
    float compl_erf = 1.f - std::erf( numerator / denominator );
    return 0.5 * compl_erf;
}

double normal_roll( const ccb::sim::WorldRuntime *const world, double mean, double stddev )
{
    std::normal_distribution<double> rng_normal_dist( mean, stddev );
    return rng_normal_dist( ccb::sim::random::engine( world ) );
}

double exponential_roll( const ccb::sim::WorldRuntime *const world, double lambda )
{
    std::exponential_distribution<double> rng_exponential_dist( lambda );
    return rng_exponential_dist( ccb::sim::random::engine( world ) );
}

double chi_squared_roll( const ccb::sim::WorldRuntime *const world, double trial_num )
{
    std::chi_squared_distribution<double> rng_chi_squared_dist( trial_num );
    return rng_chi_squared_dist( ccb::sim::random::engine( world ) );
}

double rng_exponential( const ccb::sim::WorldRuntime *const world, double min, double mean )
{
    const double adjusted_mean = mean - min;
    if( adjusted_mean <= 0.0 ) {
        return 0.0;
    }
    // lambda = 1 / mean
    return min + exponential_roll( world, 1.0 / adjusted_mean );
}

bool one_turn_in( const ccb::sim::WorldRuntime *const world, const time_duration &duration )
{
    return ccb::sim::random::chance( world, to_turns<int>( duration ) );
}

int dice( const ccb::sim::WorldRuntime *const world, int number, int sides )
{
    int ret = 0;
    for( int i = 0; i < number; i++ ) {
        ret += ccb::sim::random::range( world, 1, sides );
    }
    return ret;
}

// probabilistically round a double to an int
// 1.3 has a 70% chance of rounding to 1, 30% chance to 2.
int roll_remainder( const ccb::sim::WorldRuntime *const world, double value )
{
    double integ;
    double frac = modf( value, &integ );
    if( value > 0.0 && value > integ && ccb::sim::random::ratio( world, frac, 1.0 ) ) {
        integ++;
    } else if( value < 0.0 && value < integ && ccb::sim::random::ratio( world, -frac, 1.0 ) ) {
        integ--;
    }

    return integ;
}

// http://www.cse.yorku.ca/~oz/hash.html
// for world seeding.
int djb2_hash( const unsigned char *input )
{
    unsigned int hash = 5381;
    unsigned char c = *input++;
    while( c != '\0' ) {
        hash = ( ( hash << 5 ) + hash ) + c; /* hash * 33 + c */
        c = *input++;
    }
    return hash;
}

std::vector<int> rng_sequence( size_t count, int lo, int hi, int seed )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }
    std::vector<int> result;
    result.reserve( count );

    // NOLINTNEXTLINE(cata-determinism)
    cata_default_random_engine eng( seed );
    std::uniform_int_distribution<int> rng_int_dist;
    const std::uniform_int_distribution<int>::param_type param( lo, hi );
    for( size_t i = 0; i < count; i++ ) {
        result.push_back( rng_int_dist( eng, param ) );
    }
    return result;
}

double rng_normal( const ccb::sim::WorldRuntime *const world, double lo, double hi )
{
    if( lo > hi ) {
        std::swap( lo, hi );
    }

    const double range = ( hi - lo ) / 4;
    if( range == 0.0 ) {
        return hi;
    }
    double val = normal_roll( world, ( hi + lo ) / 2, range );
    return clamp( val, lo, hi );
}

cata_default_random_engine::result_type rng_get_first_seed()
{
    using rep = std::chrono::high_resolution_clock::rep;
    rep seed = g_first_rng_seed.load( std::memory_order_acquire );
    if( seed == 0 ) {
        const rep now = std::chrono::high_resolution_clock::now().time_since_epoch().count();
        if( !g_first_rng_seed.compare_exchange_strong( seed, now, std::memory_order_acq_rel ) ) {
            seed = g_first_rng_seed.load( std::memory_order_acquire );
        } else {
            seed = now;
        }
    }
    return static_cast<cata_default_random_engine::result_type>( seed );
}

namespace
{
struct worker_rng_registry {
    ccb::sim::OpaqueMutex mutex;
    std::atomic<std::size_t> count{ 0 };
    std::unordered_map<std::uint64_t, cata_default_random_engine> by_thread;
};

struct detached_fallback_registry {
    ccb::sim::OpaqueMutex mutex;
    std::unique_ptr<cata_default_random_engine> engine;
};

worker_rng_registry &worker_rng_map()
{
    static worker_rng_registry *const instance = new worker_rng_registry();
    return *instance;
}

detached_fallback_registry &detached_fallback_map()
{
    static detached_fallback_registry *const instance = new detached_fallback_registry();
    return *instance;
}
} // namespace

void rng_set_worker_seed( unsigned int seed )
{
    worker_rng_registry &reg = worker_rng_map();
    ccb::sim::OpaqueLock lock( reg.mutex );
    const std::uint64_t tid = ccb::sim::current_thread_token();
    const auto [it, inserted] = reg.by_thread.emplace( tid, cata_default_random_engine( seed ) );
    if( !inserted ) {
        it->second.seed( seed );
    } else {
        reg.count.fetch_add( 1, std::memory_order_release );
    }
}

cata_default_random_engine &ccb::sim::random::engine( const WorldRuntime *const world )
{
    if( world != nullptr ) {
        return world->rng_engine();
    }
    worker_rng_registry &reg = worker_rng_map();
    if( reg.count.load( std::memory_order_acquire ) > 0 ) {
        ccb::sim::OpaqueLock lock( reg.mutex );
        const auto it = reg.by_thread.find( ccb::sim::current_thread_token() );
        if( it != reg.by_thread.end() ) {
            return it->second;
        }
    }
    detached_fallback_registry &fallback = detached_fallback_map();
    ccb::sim::OpaqueLock lock( fallback.mutex );
    if( !fallback.engine ) {
        fallback.engine = std::make_unique<cata_default_random_engine>(
                              rng_get_first_seed() );
    }
    return *fallback.engine;
}

void ccb::sim::random::seed( const WorldRuntime *const world, const unsigned int s )
{
    if( s != 0 ) {
        engine( world ).seed( s );
    }
}

std::string random_string( const ccb::sim::WorldRuntime *const world, size_t length )
{
    auto randchar = [world]() -> char {
        // NOLINTNEXTLINE(modernize-avoid-c-arrays)
        static constexpr char charset[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        "abcdefghijklmnopqrstuvwxyz";
        static constexpr size_t num_chars = sizeof( charset ) - 1;
        return charset[ccb::sim::random::range( world, 0, num_chars - 1 )];
    };
    std::string str( length, 0 );
    std::generate_n( str.begin(), length, randchar );
    return str;
}
