#include "domains/worldgen/overmap_connection.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <unordered_map>

#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/worldgen/overmap_location.h"

namespace
{

generic_factory<overmap_connection> connections( "overmap connection" );

} // namespace

generic_factory<overmap_connection> &
ccb::domains::registries::overmap_connection_registry()
{
    return connections;
}

static const std::unordered_map<std::string, overmap_connection::subtype::flag>
connection_subtype_flag_map = {
    { "ORTHOGONAL", overmap_connection::subtype::flag::orthogonal },
    { "PERPENDICULAR_CROSSING", overmap_connection::subtype::flag::perpendicular_crossing }
};

template<>
bool string_id<overmap_connection>::is_valid() const
{
    return connections.is_valid( *this );
}

template<>
const overmap_connection &string_id<overmap_connection>::obj() const
{
    return connections.obj( *this );
}

bool overmap_connection::subtype::allows_terrain( const int_id<oter_t> &oter ) const
{
    if( oter->type_is( terrain ) ) {
        return true;    // Can be built on similar terrains.
    }

    return std::any_of( locations.cbegin(),
    locations.cend(), [&oter]( const string_id<overmap_location> &elem ) {
        return elem->test( oter );
    } );
}

void overmap_connection::subtype::load( const JsonObject &jo )
{
    const auto flag_reader =
        make_flag_reader( connection_subtype_flag_map, "connection subtype flag" );

    mandatory( jo, false, "terrain", terrain );
    mandatory( jo, false, "locations", locations );

    optional( jo, false, "basic_cost", basic_cost, 0 );
    optional( jo, false, "flags", flags, flag_reader );
    orthogonal_cached = flags.count( flag::orthogonal ) != 0;
    perpendicular_crossing_cached = flags.count( flag::perpendicular_crossing ) != 0;
}

void overmap_connection::subtype::deserialize( const JsonObject &jo )
{
    load( jo );
}

const overmap_connection::subtype *overmap_connection::pick_subtype_for(
    const int_id<oter_t> &ground ) const
{
    if( !ground ) {
        return nullptr;
    }

    const size_t cache_index = ground.to_i();
    if( cache_index < cached_subtype_indices.size() ) {
        const int idx = cached_subtype_indices[cache_index];
        return idx >= 0 && static_cast<std::size_t>( idx ) < subtypes.size()
               ? &subtypes[idx] : nullptr;
    }

    const auto iter = std::find_if( subtypes.cbegin(),
    subtypes.cend(), [&ground]( const subtype & elem ) {
        return elem.allows_terrain( ground );
    } );

    return iter != subtypes.cend() ? &*iter : nullptr;
}

bool overmap_connection::has( const int_id<oter_t> &oter ) const
{
    const size_t cache_index = oter.to_i();
    if( cache_index < cached_has.size() ) {
        return cached_has[cache_index] != 0;
    }
    return std::find_if( subtypes.cbegin(), subtypes.cend(), [&oter]( const subtype & elem ) {
        return oter->type_is( elem.terrain );
    } ) != subtypes.cend();
}

void overmap_connection::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, false, "subtypes", subtypes );
}

void overmap_connection::check() const
{
    if( subtypes.empty() ) {
        debugmsg( "Overmap connection \"%s\" doesn't have subtypes.", id.c_str() );
    }
    for( const overmap_connection::subtype &subtype : subtypes ) {
        if( !subtype.terrain.is_valid() ) {
            debugmsg( "In overmap connection \"%s\", terrain \"%s\" is invalid.", id.c_str(),
                      subtype.terrain.c_str() );
        }
        for( const auto &location : subtype.locations ) {
            if( !location.is_valid() ) {
                debugmsg( "In overmap connection \"%s\", location \"%s\" is invalid.", id.c_str(),
                          location.c_str() );
            }
        }
    }
}

void overmap_connection::finalize()
{
    for( subtype &elem : subtypes ) {
        elem.orthogonal_cached = elem.flags.count( subtype::flag::orthogonal ) != 0;
        elem.perpendicular_crossing_cached =
            elem.flags.count( subtype::flag::perpendicular_crossing ) != 0;
    }
    const std::vector<oter_t> &all_ters = overmap_terrains::get_all();
    cached_subtype_indices.assign( all_ters.size(), -1 );
    cached_has.assign( all_ters.size(), 0 );
    for( const oter_t &ter : all_ters ) {
        const int_id<oter_t> oid = ter.id.id();
        const std::size_t idx = oid.to_i();
        if( idx >= cached_subtype_indices.size() ) {
            continue;
        }
        const auto iter = std::find_if( subtypes.cbegin(), subtypes.cend(),
        [&oid]( const subtype & elem ) {
            return elem.allows_terrain( oid );
        } );
        cached_subtype_indices[idx] =
            iter != subtypes.cend() ? static_cast<int>( iter - subtypes.cbegin() ) : -1;
        cached_has[idx] = std::any_of( subtypes.cbegin(), subtypes.cend(),
        [&oid]( const subtype & elem ) {
            return oid->type_is( elem.terrain );
        } ) ? 1U : 0U;
    }
}

void overmap_connections::load( const JsonObject &jo, const std::string &src )
{
    connections.load( jo, src );
}

void overmap_connections::finalize()
{
    connections.finalize();
}

void overmap_connections::check_consistency()
{
    connections.check();
}

void overmap_connections::reset()
{
    connections.reset();
}

string_id<overmap_connection> overmap_connections::guess_for( const int_id<oter_t> &oter_id )
{
    const auto &all = connections.get_all();
    const auto iter = std::find_if( all.cbegin(),
    all.cend(), [&oter_id]( const overmap_connection & elem ) {
        return elem.pick_subtype_for( oter_id ) != nullptr;
    } );

    return iter != all.cend() ? iter->id : string_id<overmap_connection>::NULL_ID();
}

string_id<overmap_connection> overmap_connections::guess_for( const int_id<oter_type_t> &oter_id )
{
    return guess_for( oter_id->get_first() );
}
