#include "domains/worldgen/city.h"

#include "domains/map/point.h"
#include "domains/systems/string_id.h"
#include <algorithm>
#include <climits>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/text_snippets.h"

#include "sim/world/world_runtime.h"
generic_factory<city> &get_city_factory()
{
    static generic_factory<city> city_factory( "city" );
    return city_factory;
}

generic_factory<city> &
ccb::domains::registries::city_registry()
{
    return get_city_factory();
}

/** @relates string_id */
template<>
const city &string_id<city>::obj() const
{
    return get_city_factory().obj( *this );
}

/** @relates string_id */
template<>
bool string_id<city>::is_valid() const
{
    return get_city_factory().is_valid( *this );
}

void city::load_city( const JsonObject &jo, const std::string &src )
{
    get_city_factory().load( jo, src );
}

void city::finalize( const ccb::sim::WorldRuntime *world )
{
    if( name.empty() ) {
        name = SNIPPET.expand( "<city_name>", world );
    }
    if( population == 0 ) {
        population = ccb::sim::random::range( world,  1, INT_MAX );
    }
    if( size == -1 ) {
        size = ccb::sim::random::range( world,  1, 16 );
    }
}

void city::finalize_all()
{
    get_city_factory().finalize();
}

void city::check_consistency()
{
    get_city_factory().check();
}

const std::vector<city> &city::get_all()
{
    return get_city_factory().get_all();
}

void city::reset()
{
    get_city_factory().reset();
}

void city::load( const JsonObject &jo, std::string_view )
{

    mandatory( jo, was_loaded, "id", id );
    mandatory( jo, was_loaded, "database_id", database_id );
    optional( jo, was_loaded, "name", name );
    optional( jo, was_loaded, "population", population );
    optional( jo, was_loaded, "size", size );
    mandatory( jo, was_loaded, "pos_om", pos_om );
    mandatory( jo, was_loaded, "pos", pos );
}

void city::check() const
{
    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                           "SELECT_STARTING_CITY" ) && city::get_all().empty() ) {
        debugmsg( "Overmap cities need to be defined when `SELECT_STARTING_CITY` option is set to `true`!" );
    }
}

city::city( const point_om_omt &P, int const S, const ccb::sim::WorldRuntime *world )
    : city( SNIPPET.expand( "<city_name>", world ), P, S )
{
}

city::city( const std::string &N, const point_om_omt &P, int const S )
    : pos( P )
    , size( S )
    , name( N )
{
}

int city::get_distance_from( const tripoint_om_omt &p ) const
{
    return std::max( static_cast<int>( trig_dist( p, tripoint_om_omt{ pos, 0 } ) ) - size, 0 );
}
