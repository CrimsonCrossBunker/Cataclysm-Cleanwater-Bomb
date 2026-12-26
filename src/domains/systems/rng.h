#pragma once
#ifndef CATA_SRC_RNG_H
#define CATA_SRC_RNG_H

#include <array>
#include <cstddef>
#include <functional>
#include <iterator>
#include <optional>
#include <random>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/map/coords_fwd.h"
#include "domains/systems/units.h"

class map;
class time_duration;
template<typename Tripoint>
class tripoint_range;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

using cata_default_random_engine = std::minstd_rand0;
cata_default_random_engine::result_type rng_get_first_seed();
void rng_set_worker_seed( unsigned int seed );

namespace ccb::sim::random
{
class ScopedEngineOverride
{
    public:
        explicit ScopedEngineOverride( cata_default_random_engine &engine );
        ~ScopedEngineOverride();
        ScopedEngineOverride( const ScopedEngineOverride & ) = delete;
        ScopedEngineOverride &operator=( const ScopedEngineOverride & ) = delete;
        ScopedEngineOverride( ScopedEngineOverride && ) = delete;
        ScopedEngineOverride &operator=( ScopedEngineOverride && ) = delete;

    private:
        cata_default_random_engine *previous_ = nullptr;
};

cata_default_random_engine &engine( const WorldRuntime *world );
void seed( const WorldRuntime *world, unsigned int s );
unsigned int bits( const WorldRuntime *world );
int range( const WorldRuntime *world, int lo, int hi );
bool chance( const WorldRuntime *world, int n );
bool ratio( const WorldRuntime *world, double x, double y );
} // namespace ccb::sim::random

// Thread-local presentation choices only. Never use this stream for gameplay,
// persisted content selection, or authoritative network decisions.
int rng_visual( int lo, int hi );
double rng_float( const ccb::sim::WorldRuntime *world, double lo, double hi );

template<typename U>
units::quantity<double, U> rng_float( const ccb::sim::WorldRuntime *world,
                                      units::quantity<double, U> lo,
                                      units::quantity<double, U> hi )
{
    return { rng_float( world, lo.value(), hi.value() ), U{} };
}

units::angle random_direction( const ccb::sim::WorldRuntime *world );

bool one_turn_in( const ccb::sim::WorldRuntime *world, const time_duration &duration );
int dice( const ccb::sim::WorldRuntime *world, int number, int sides );

// Returns x + x_in_y( x-int(x), 1 )
int roll_remainder( const ccb::sim::WorldRuntime *world, double value );
inline int roll_remainder( const ccb::sim::WorldRuntime *world, float value )
{
    return roll_remainder( world, static_cast<double>( value ) );
}

int djb2_hash( const unsigned char *input );

// Generates a deterministic sequence of uniform ints.
// Note that this doesn't use or modify the global rng state but uses the seed given as parameter.
// @param count length of sequence to generate
// @param lo minimum value in sequence
// @param hi maximum value in sequence
// @param seed seed to use
// @returns deterministic vector of uniform ints
std::vector<int> rng_sequence( size_t count, int lo, int hi, int seed = 42 );

double rng_normal( const ccb::sim::WorldRuntime *world, double lo, double hi );

inline double rng_normal( const ccb::sim::WorldRuntime *world, double hi )
{
    return rng_normal( world, 0.0, hi );
}

float normal_roll_chance( float center, float stddev, float difficulty );

double normal_roll( const ccb::sim::WorldRuntime *world, double mean, double stddev );

double chi_squared_roll( const ccb::sim::WorldRuntime *world, double trial_num );

double rng_exponential( const ccb::sim::WorldRuntime *world, double min, double mean );

inline double rng_exponential( const ccb::sim::WorldRuntime *world, double mean )
{
    return rng_exponential( world, 0.0, mean );
}

double exponential_roll( const ccb::sim::WorldRuntime *world, double lambda );

// Return a random string of [A-Za-z] characters of the given length
std::string random_string( const ccb::sim::WorldRuntime *world, size_t length );

/**
 * Returns a random entry in the container.
 * The container must have a `size()` function and must support iterators as usual.
 * For empty containers it returns the given default object.
 * `C` is the container type,
 * `D` is the type of the default value (which may differ from the return type)
 * `V` is the type of the elements in the container.
 * Note that this function does not return a reference because the default value could be
 * a temporary object that is not valid after this function has left:
 * \code random_entry( world, vect, std::string("default") ); \endcode
 */
template<typename C, typename D, typename V = typename C::value_type>
inline V random_entry( const ccb::sim::WorldRuntime *world, const C &container, D default_value )
{
    if( container.empty() ) {
        return default_value;
    }
    auto iter = container.begin();
    std::advance( iter, ccb::sim::random::range( world, 0, container.size() - 1 ) );
    return *iter;
}
/**
 * Same as above but returns a reference to the chosen entry (if the container
 * is not empty) or an empty `optional` object (if the container is empty).
 * This function handles empty containers without requiring an instance of the
 * contained type when container is empty.
 */
template<typename C>
inline auto random_entry_opt( const ccb::sim::WorldRuntime *world, C &container ) ->
std::optional<decltype( std::ref( *container.begin() ) )>
{
    if( container.empty() ) {
        return std::nullopt;
    }
    auto iter = container.begin();
    std::advance( iter, ccb::sim::random::range( world, 0, container.size() - 1 ) );
    return std::ref( *iter );
}
/**
 * Same as above, but returns a default constructed value if the container
 * is empty.
 */
template<typename C, typename V = typename C::value_type>
inline V random_entry( const ccb::sim::WorldRuntime *world, const C &container )
{
    if( container.empty() ) {
        return V();
    }
    typename C::const_iterator iter = container.begin();
    std::advance( iter, ccb::sim::random::range( world, 0, container.size() - 1 ) );
    return *iter;
}

template<typename ...T>
class is_std_array_helper : public std::false_type
{
};
template<typename T, std::size_t N>
class is_std_array_helper<std::array<T, N>> : public std::true_type
{
};
template<typename T>
class is_std_array : public is_std_array_helper<std::decay_t<T>>
{
};

/**
 * Same as above, but with a statically allocated default value (using the default
 * constructor). This allows to return a reference, either into the given container
 * or to the default value.
 */
template<typename C, typename V = typename C::value_type>
inline std::enable_if_t < !is_std_array<C>::value,
       const V & > random_entry_ref( const ccb::sim::WorldRuntime *world, const C &container )
{
    if( container.empty() ) {
        static const V default_value = V();
        return default_value;
    }
    auto iter = container.begin();
    std::advance( iter, ccb::sim::random::range( world, 0, container.size() - 1 ) );
    return *iter;
}
template<typename V, std::size_t N>
inline const V &random_entry_ref( const ccb::sim::WorldRuntime *world,
                                  const std::array<V, N> &container )
{
    static_assert( N > 0, "Need a non-empty array to get a random value from it" );
    return container[ccb::sim::random::range( world, 0, N - 1 )];
}
/**
 * Returns a random entry in the container and removes it from the container.
 * The container must not be empty!
 */
template<typename C, typename V = typename C::value_type>
inline V random_entry_removed( const ccb::sim::WorldRuntime *world, C &container )
{
    auto iter = container.begin();
    std::advance( iter, ccb::sim::random::range( world, 0, container.size() - 1 ) );
    V result = std::move( *iter ); // Copy because the original is removed and thereby destroyed
    container.erase( iter );
    return result;
}

/// Returns a range enclosing all valid points of the map.
tripoint_range<tripoint_bub_ms> points_in_range_bub( const map &m );
// Restricts the points to the specified Z level.
tripoint_range<tripoint_bub_ms> points_in_level_range( const map &m, int z );
/// Returns a random point in the given range that satisfies the given predicate ( if any ).
std::optional<tripoint_bub_ms> random_point( const ccb::sim::WorldRuntime *world,
        const tripoint_range<tripoint_bub_ms> &range,
        const std::function<bool( const tripoint_bub_ms & )> &predicate );
/// Same as other random_point with a range enclosing all valid points of the map.
std::optional<tripoint_bub_ms> random_point( const map &m,
        const std::function<bool( const tripoint_bub_ms & )> &predicate );
std::optional<tripoint_bub_ms> random_point_on_level( const map &m, int z,
        const std::function<bool( const tripoint_bub_ms & )> &predicate );

// A random coordinate within a map, excluding a border
int rng_map_coord( const ccb::sim::WorldRuntime *world, int border );
template<typename Point>
// A random point within a map, excluding a border
Point rng_map_point( const ccb::sim::WorldRuntime *world, int border = 0 )
{
    return { rng_map_coord( world, border ), rng_map_coord( world, border ) };
}
// A random tripoint within a map, with a given z coordinate, excluding a border
template<typename Tripoint>
Tripoint rng_map_point( const ccb::sim::WorldRuntime *world, int border, int z )
{
    return { rng_map_coord( world, border ), rng_map_coord( world, border ), z };
}


#endif // CATA_SRC_RNG_H
