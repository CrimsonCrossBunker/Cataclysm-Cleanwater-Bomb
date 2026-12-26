#include "domains/savegame/savegame_overmap_internal.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <zstd/common/xxhash.h>

#include "domains/camp/basecamp.h"
#include "domains/npc/npc.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/json.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/regional_settings.h"

namespace ccb::internal::overmap_save_split
{

struct dynamic_digest_accumulator::impl {
    XXH64_state_t *state = nullptr;
};

dynamic_digest_accumulator::dynamic_digest_accumulator()
    : impl_( std::make_unique<impl>() )
{
    impl_->state = XXH64_createState();
    if( impl_->state != nullptr ) {
        XXH64_reset( impl_->state, kOvermapContentHashSeed );
    }
}

dynamic_digest_accumulator::~dynamic_digest_accumulator()
{
    if( impl_ != nullptr && impl_->state != nullptr ) {
        XXH64_freeState( impl_->state );
    }
}

void dynamic_digest_accumulator::feed_slice( const std::string &buf,
        const std::size_t start ) noexcept
{
    static constexpr char kSep = '\x1f';
    const std::size_t len = buf.size() >= start ? ( buf.size() - start ) : 0U;
    if( impl_ != nullptr && impl_->state != nullptr ) {
        if( len > 0 ) {
            XXH64_update( impl_->state, buf.data() + start, len );
        }
        XXH64_update( impl_->state, &kSep, 1 );
    }
    bytes_ += len;
}

std::uint64_t dynamic_digest_accumulator::digest() const noexcept
{
    if( impl_ == nullptr || impl_->state == nullptr ) {
        return 0;
    }
    return XXH64_digest( impl_->state );
}

void write_overmap_cities_value( JsonOut &json, const std::vector<city> &cities )
{
    json.start_array();
    for( const city &i : cities ) {
        json.start_object();
        json.member( "name", i.name );
        json.member( "id", i.id );
        json.member( "database_id", i.database_id );
        json.member( "pos_om", i.pos_om );
        json.member( "pos", i.pos );
        json.member( "population", i.population );
        json.member( "size", i.size );
        json.end_object();
    }
    json.end_array();
}

void write_overmap_rivers_value( JsonOut &json, const std::vector<overmap_river_node> &rivers )
{
    json.start_array();
    for( const overmap_river_node &i : rivers ) {
        json.start_object();
        json.member( "entry", i.river_start );
        json.member( "exit", i.river_end );
        json.member( "size", i.size );
        if( !i.control_p1.is_invalid() ) {
            json.member( "control1", i.control_p1 );
        }
        if( !i.control_p2.is_invalid() ) {
            json.member( "control2", i.control_p2 );
        }
        json.end_object();
    }
    json.end_array();
}

void write_overmap_radios_value( JsonOut &json, const std::vector<radio_tower> &radios )
{
    json.start_array();
    for( const radio_tower &i : radios ) {
        json.start_object();
        json.member( "x", i.pos.x() );
        json.member( "y", i.pos.y() );
        json.member( "strength", i.strength );
        json.member( "type", radio_type_names[i.type] );
        json.member( "message", i.message );
        json.member( "frequency", i.frequency );
        json.end_object();
    }
    json.end_array();
}

void write_overmap_tracked_vehicles_value(
    JsonOut &json, const std::map<int, om_vehicle> &vehicles )
{
    json.start_array();
    for( const auto &i : vehicles ) {
        json.start_object();
        json.member( "id", i.first );
        json.member( "name", i.second.name );
        json.member( "x", i.second.p.x() );
        json.member( "y", i.second.p.y() );
        json.end_object();
    }
    json.end_array();
}

void write_overmap_scent_traces_value(
    JsonOut &json, const std::unordered_map<tripoint_abs_omt, scent_trace> &scents )
{
    json.start_array();
    for( const auto &scent : scents ) {
        json.start_object();
        json.member( "pos", scent.first );
        json.member( "time", scent.second.creation_time );
        json.member( "strength", scent.second.initial_strength );
        json.end_object();
    }
    json.end_array();
}

void write_overmap_npcs_value( JsonOut &json, const std::vector<shared_ptr_fast<npc>> &npcs )
{
    json.start_array();
    for( const auto &i : npcs ) {
        // Authenticated guests persist through the world player store.
        if( !i->is_mp_player_proxy() ) {
            json.write( *i );
        }
    }
    json.end_array();
}

void write_overmap_camps_value( JsonOut &json, const std::map<point_abs_omt, basecamp> &camps )
{
    json.start_array();
    for( const auto &i : camps ) {
        json.write( i.second );
    }
    json.end_array();
}

} // namespace ccb::internal::overmap_save_split

void overmap::compute_dynamic_digest( std::uint64_t &hash_out, std::size_t &size_out ) const
{
    namespace omsg = ccb::internal::overmap_save_split;
    std::string buf;
    buf.reserve( 4096U );
    omsg::dynamic_digest_accumulator acc;

    auto hash_value = [&]( auto &&fn ) {
        buf.clear();
        JsonOut sub( buf, false );
        fn( sub );
        acc.feed_slice( buf, 0 );
    };

    hash_value( [&]( JsonOut & j ) {
        j.write( settings->id );
    } );
    hash_value( [&]( JsonOut & j ) {
        omsg::write_overmap_cities_value( j, cities );
    } );
    hash_value( [&]( JsonOut & j ) {
        omsg::write_overmap_rivers_value( j, rivers );
    } );
    hash_value( [&]( JsonOut & j ) {
        j.write( highway_connections );
    } );
    hash_value( [&]( JsonOut & j ) {
        j.write( connections_out );
    } );
    hash_value( [&]( JsonOut & j ) {
        omsg::write_overmap_radios_value( j, radios );
    } );
    hash_value( [&]( JsonOut & j ) {
        omsg::write_overmap_tracked_vehicles_value( j, vehicles );
    } );
    hash_value( [&]( JsonOut & j ) {
        omsg::write_overmap_scent_traces_value( j, scents );
    } );
    hash_value( [&]( JsonOut & j ) {
        omsg::write_overmap_npcs_value( j, npcs );
    } );
    hash_value( [&]( JsonOut & j ) {
        omsg::write_overmap_camps_value( j, camps );
    } );

    hash_out = acc.digest();
    size_out = acc.bytes();
}
