#include "domains/map/finite_water.h"
#include "domains/map/finite_water_split_internal.h"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <set>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/weather.h"
#include "domains/items/item_thermal_ops.h"

namespace finite_water
{

namespace
{

using namespace finite_water::split;

const itype_id itype_water( "water" );
const itype_id itype_salt_water( "salt_water" );
const itype_id itype_water_murky( "water_murky" );

struct connection_state {
    bool saw_fresh = false;
    bool saw_salt = false;
    bool fresh_found = false;
    bool salt_found = false;
};

bool is_waterway_tile( tile_water_kind kind )
{
    return kind == tile_water_kind::channel_fresh || kind == tile_water_kind::channel_salt ||
           kind == tile_water_kind::channel_dry || kind == tile_water_kind::pond_water ||
           kind == tile_water_kind::pond_dry || kind == tile_water_kind::salt_pond_water ||
           kind == tile_water_kind::salt_pond_dry;
}

void record_kind( connection_state &state, tile_water_kind kind )
{
    switch( kind ) {
        case tile_water_kind::channel_fresh:
            state.saw_fresh = true;
            break;
        case tile_water_kind::channel_salt:
            state.saw_salt = true;
            break;
        case tile_water_kind::pond_water:
        case tile_water_kind::pond_dry:
            state.saw_fresh = true;
            break;
        case tile_water_kind::salt_pond_water:
        case tile_water_kind::salt_pond_dry:
            state.saw_salt = true;
            break;
        case tile_water_kind::natural_fresh:
            state.fresh_found = true;
            break;
        case tile_water_kind::natural_salt:
            state.salt_found = true;
            break;
        case tile_water_kind::not_water:
        case tile_water_kind::natural_other:
        case tile_water_kind::channel_dry:
        case tile_water_kind::other_water:
        case tile_water_kind::other_dry:
            break;
    }
}

water_source_kind finish_connection( const connection_state &state )
{
    const bool any_fresh = state.fresh_found || state.saw_fresh;
    const bool any_salt = state.salt_found || state.saw_salt;
    if( any_fresh && any_salt ) {
        return water_source_kind::conflict;
    }
    if( state.fresh_found ) {
        return water_source_kind::fresh_infinite;
    }
    if( state.salt_found ) {
        return water_source_kind::salt_infinite;
    }
    if( state.saw_fresh ) {
        return water_source_kind::fresh_finite;
    }
    if( state.saw_salt ) {
        return water_source_kind::salt_finite;
    }
    return water_source_kind::none;
}

std::vector<tripoint_abs_ms> collect_finite_tiles( map &here, const tripoint_abs_ms &p,
        bool connect_target, const itype_id &liquid_id )
{
    tile_classifier tiles( here );
    std::vector<tripoint_abs_ms> result;
    std::deque<tripoint_abs_ms> queue;
    std::set<tripoint_abs_ms> visited;

    const auto seed = [&]( const tripoint_abs_ms & candidate ) {
        const tile_water_kind kind = tiles.get( candidate );
        if( belongs_to_finite_body( here, candidate, kind, liquid_id ) ) {
            if( visited.insert( candidate ).second ) {
                queue.push_back( candidate );
            }
        }
    };
    if( connect_target ) {
        for( const point &offset : four_adjacent_offsets ) {
            seed( p + offset );
        }
    } else {
        seed( p );
    }

    while( !queue.empty() ) {
        const tripoint_abs_ms current = queue.front();
        queue.pop_front();
        result.push_back( current );
        for( const point &offset : four_adjacent_offsets ) {
            seed( current + offset );
        }
    }
    std::sort( result.begin(), result.end() );
    return result;
}

int body_total( map &here, const std::vector<tripoint_abs_ms> &tiles )
{
    int total = 0;
    for( const tripoint_abs_ms &tile : tiles ) {
        total += tile_water_charges( here, tile );
    }
    return total;
}

bool rebalance_body( map &here, const std::vector<tripoint_abs_ms> &tiles, int requested_total,
                     const itype_id &liquid_id, const tripoint_abs_ms *preferred = nullptr )
{
    if( tiles.empty() ) {
        return requested_total == 0;
    }

    std::vector<int> capacities;
    std::vector<int> previous_amounts;
    capacities.reserve( tiles.size() );
    previous_amounts.reserve( tiles.size() );
    int maximum_depth = 0;
    int total_capacity = 0;
    for( const tripoint_abs_ms &tile : tiles ) {
        const int capacity = capacity_at( here, tile );
        capacities.push_back( capacity );
        previous_amounts.push_back( tile_water_charges( here, tile ) );
        maximum_depth = std::max( maximum_depth, capacity );
        total_capacity += capacity;
    }
    const int target_total = std::clamp( requested_total, 0, total_capacity );

    // All connected squares share one surface height.  A shallow square has a
    // higher bottom than a deep square, so it loses water first as that common
    // surface falls.  This prevents one bucket from making a lone dry hole in
    // an otherwise full pond.
    const auto volume_at_level = [&]( int level ) {
        int volume = 0;
        for( const int capacity : capacities ) {
            const int bottom = maximum_depth - capacity;
            volume += std::clamp( level - bottom, 0, capacity );
        }
        return volume;
    };

    int low = 0;
    int high = maximum_depth;
    while( low < high ) {
        const int middle = low + ( high - low + 1 ) / 2;
        if( volume_at_level( middle ) <= target_total ) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }

    const int common_level = low;
    std::vector<int> amounts;
    amounts.reserve( tiles.size() );
    int assigned = 0;
    for( const int capacity : capacities ) {
        const int bottom = maximum_depth - capacity;
        const int amount = std::clamp( common_level - bottom, 0, capacity );
        amounts.push_back( amount );
        assigned += amount;
    }
    int remainder = target_total - assigned;
    std::vector<size_t> remainder_candidates;
    remainder_candidates.reserve( tiles.size() );
    for( size_t i = 0; i < tiles.size(); ++i ) {
        const int bottom = maximum_depth - capacities[i];
        if( common_level >= bottom && amounts[i] < capacities[i] ) {
            remainder_candidates.push_back( i );
        }
    }
    std::stable_sort( remainder_candidates.begin(), remainder_candidates.end(),
    [&]( size_t lhs, size_t rhs ) {
        const bool lhs_wet = previous_amounts[lhs] > 0;
        const bool rhs_wet = previous_amounts[rhs] > 0;
        if( lhs_wet != rhs_wet ) {
            return lhs_wet;
        }
        if( preferred != nullptr ) {
            const int lhs_distance = std::abs( tiles[lhs].x() - preferred->x() ) +
                                     std::abs( tiles[lhs].y() - preferred->y() );
            const int rhs_distance = std::abs( tiles[rhs].x() - preferred->x() ) +
                                     std::abs( tiles[rhs].y() - preferred->y() );
            if( lhs_distance != rhs_distance ) {
                return lhs_distance < rhs_distance;
            }
        }
        if( previous_amounts[lhs] != previous_amounts[rhs] ) {
            return previous_amounts[lhs] > previous_amounts[rhs];
        }
        return tiles[lhs] < tiles[rhs];
    } );
    for( const size_t index : remainder_candidates ) {
        if( remainder <= 0 ) {
            break;
        }
        ++amounts[index];
        --remainder;
    }

    bool success = remainder == 0;
    for( size_t i = 0; i < tiles.size(); ++i ) {
        success = set_water_charges( here, tiles[i], amounts[i], liquid_id ) && success;
    }
    return success;
}

int normalize_body( map &here, const std::vector<tripoint_abs_ms> &tiles,
                    const itype_id &liquid_id,
                    const tripoint_abs_ms *preferred = nullptr )
{
    const int total = body_total( here, tiles );
    rebalance_body( here, tiles, total, liquid_id, preferred );
    return total;
}

water_source_kind check_connection_on_map( const map &here, const tripoint_abs_ms &p,
        bool connect_target )
{
    tile_classifier tiles( here );
    connection_state state;
    std::deque<tripoint_abs_ms> queue;
    std::set<tripoint_abs_ms> visited;

    const auto visit = [&]( const tripoint_abs_ms & candidate ) {
        const tile_water_kind kind = tiles.get( candidate );
        record_kind( state, kind );
        if( is_waterway_tile( kind ) && visited.insert( candidate ).second ) {
            queue.push_back( candidate );
        }
    };
    if( connect_target ) {
        // The proposed tile is an excavated connector regardless of its
        // current terrain.  Once visited, all adjoining dry or wet channel
        // sections belong to the same open route.
        visited.insert( p );
        queue.push_back( p );
    } else {
        visit( p );
    }

    while( !queue.empty() ) {
        const tripoint_abs_ms current = queue.front();
        queue.pop_front();
        for( const point &offset : four_adjacent_offsets ) {
            visit( current + offset );
        }
    }
    return finish_connection( state );
}

int pour_into_finite_water_impl( map &here, const tripoint_abs_ms &p, item &liquid,
                                 const itype_id &liquid_id )
{
    if( canonical_liquid_id( liquid.typeId() ) != canonical_liquid_id( liquid_id ) ) {
        ccb::sim::messages::push( here.world(),  m_warning, _( "You can't pour %s into this water." ),
                                  liquid.tname() );
        return 0;
    }

    const std::vector<tripoint_abs_ms> tiles = collect_finite_tiles( here, p, false, liquid_id );
    if( tiles.empty() ) {
        return 0;
    }

    const int stored = normalize_body( here, tiles, liquid_id, &p );
    int total_capacity = 0;
    for( const tripoint_abs_ms &tile : tiles ) {
        total_capacity += capacity_at( here, tile );
    }
    const int free_space = total_capacity - stored;
    if( free_space <= 0 ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "The water is already full." ) );
        return 0;
    }

    const int poured = std::min( free_space, liquid.charges );
    if( poured <= 0 || !rebalance_body( here, tiles, stored + poured, liquid_id, &p ) ) {
        return 0;
    }
    liquid.charges -= poured;
    if( poured > 0 ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "You pour some %s into the water." ),
                                  liquid.tname() );
    }
    if( liquid.charges > 0 && poured == free_space ) {
        ccb::sim::messages::push( here.world(),  m_info,
                                  _( "It can't hold any more, so some %s remains in your container." ),
                                  liquid.tname() );
    }
    return poured;
}

item finite_liquid_from_on_map( map &here, const tripoint_abs_ms &p,
                                std::vector<tripoint_abs_ms> *body_tiles )
{
    if( body_tiles != nullptr ) {
        body_tiles->clear();
    }
    const tile_water_kind kind = classify_uncached( here, p );
    const itype_id liquid_id = finite_liquid_id_at( here, p, kind );
    if( liquid_id.is_null() ) {
        return item();
    }

    std::vector<tripoint_abs_ms> local_tiles;
    std::vector<tripoint_abs_ms> &tiles = body_tiles != nullptr ? *body_tiles : local_tiles;
    tiles = collect_finite_tiles( here, p, false, liquid_id );
    const int total = body_total( here, tiles );
    if( total <= 0 ) {
        return item();
    }
    if( tile_water_charges( here, p ) <= 0 ) {
        return item();
    }
    const ter_t &source_terrain = terrain_at( here, p ).obj();
    item result( source_terrain.liquid_source_item_id, calendar::now( here.world() ) );
    result.charges = total;
    tile_location loc;
    const units::temperature minimum = units::from_celsius( source_terrain.liquid_source_min_temp );
    const units::temperature temp =
        locate_tile( here, p, loc ) && loc.in_bubble && here.world() != nullptr &&
        here.world()->weather() != nullptr ?
        std::max( here.world()->weather()->get_temperature( loc.bub ), minimum ) : minimum;
    ccb::domains::items::set_item_temperature( result, temp );
    return result;
}

int withdraw_finite_liquid_on_map( map &here, const tripoint_abs_ms &p, int amount,
                                   bool *source_has_liquid,
                                   const std::vector<tripoint_abs_ms> *body_tiles )
{
    if( source_has_liquid != nullptr ) {
        *source_has_liquid = false;
    }
    if( amount <= 0 ) {
        return 0;
    }
    const tile_water_kind kind = classify_uncached( here, p );
    const itype_id liquid_id = finite_liquid_id_at( here, p, kind );
    if( liquid_id.is_null() ) {
        return 0;
    }

    std::vector<tripoint_abs_ms> local_tiles;
    if( body_tiles == nullptr ) {
        local_tiles = collect_finite_tiles( here, p, false, liquid_id );
        body_tiles = &local_tiles;
    }
    const std::vector<tripoint_abs_ms> &tiles = *body_tiles;
    const int total = body_total( here, tiles );
    if( tile_water_charges( here, p ) <= 0 ) {
        return 0;
    }
    const int withdrawn = std::min( amount, total );
    if( withdrawn > 0 && !rebalance_body( here, tiles, total - withdrawn, liquid_id, &p ) ) {
        return 0;
    }
    if( source_has_liquid != nullptr ) {
        *source_has_liquid = tile_water_charges( here, p ) > 0;
    }
    return withdrawn;
}

int pour_into_finite_water_on_map( map &here, const tripoint_abs_ms &p, item &liquid )
{
    const tile_water_kind kind = classify_uncached( here, p );
    if( kind != tile_water_kind::channel_dry && kind != tile_water_kind::channel_fresh &&
        kind != tile_water_kind::channel_salt && kind != tile_water_kind::pond_water &&
        kind != tile_water_kind::pond_dry && kind != tile_water_kind::salt_pond_water &&
        kind != tile_water_kind::salt_pond_dry && kind != tile_water_kind::other_water &&
        kind != tile_water_kind::other_dry ) {
        ccb::sim::messages::push( here.world(),  m_info, _( "You can't pour that there." ) );
        return 0;
    }
    itype_id liquid_id = finite_liquid_id_at( here, p, kind );
    if( kind == tile_water_kind::channel_dry ) {
        liquid_id = canonical_liquid_id( liquid.typeId() );
        if( liquid_id != itype_water && liquid_id != itype_salt_water ) {
            ccb::sim::messages::push( here.world(),  m_warning,
                                      _( "That liquid does not belong in a water channel." ) );
            return 0;
        }
    }
    const water_source_kind connected = check_connection_on_map( here, p, false );
    const bool connected_fresh = connected == water_source_kind::fresh_infinite ||
                                 connected == water_source_kind::fresh_finite;
    const bool connected_salt = connected == water_source_kind::salt_infinite ||
                                connected == water_source_kind::salt_finite;
    if( connected == water_source_kind::conflict ||
        ( liquid_id == itype_salt_water && connected_fresh ) ||
        ( liquid_id == itype_water && connected_salt ) ) {
        ccb::sim::messages::push( here.world(),  m_warning,
                                  _( "That would mix fresh water and salt water." ) );
        return 0;
    }
    return pour_into_finite_water_impl( here, p, liquid, liquid_id );
}

void refresh_connected_water_on_map( map &here, const tripoint_abs_ms &p )
{
    const water_source_kind source = check_connection_on_map( here, p, false );
    const bool salt = source == water_source_kind::salt_infinite ||
                      source == water_source_kind::salt_finite;
    if( source == water_source_kind::conflict || source == water_source_kind::none ) {
        return;
    }
    const itype_id liquid_id = salt ? itype_salt_water : itype_water;
    const std::vector<tripoint_abs_ms> tiles = collect_finite_tiles( here, p, false, liquid_id );
    if( source == water_source_kind::fresh_finite || source == water_source_kind::salt_finite ) {
        normalize_body( here, tiles, liquid_id, &p );
        set_channel_flow_state( here, tiles, false, salt );
        return;
    }
    int total_capacity = 0;
    for( const tripoint_abs_ms &tile : tiles ) {
        total_capacity += capacity_at( here, tile );
    }
    rebalance_body( here, tiles, total_capacity, liquid_id, &p );
    set_channel_flow_state( here, tiles, true, salt );
}

void fill_channel_at_on_map( map &here, const tripoint_abs_ms &p )
{
    const water_source_kind kind = check_connection_on_map( here, p, false );
    switch( kind ) {
        case water_source_kind::fresh_infinite:
        case water_source_kind::salt_infinite:
        case water_source_kind::fresh_finite:
        case water_source_kind::salt_finite:
            refresh_connected_water_on_map( here, p );
            if( is_salt_channel_ter( terrain_at( here, p ) ) ) {
                ccb::sim::messages::push( here.world(),  m_good, _( "The open channels fill with salt water." ) );
            } else if( is_fresh_channel_ter( terrain_at( here, p ) ) ) {
                ccb::sim::messages::push( here.world(),  m_good, _( "Water flows through the open channels." ) );
            } else {
                ccb::sim::messages::push( here.world(),  m_info,
                                          _( "The channel is open, but the connected source is too low to reach it." ) );
            }
            break;
        case water_source_kind::conflict:
            ccb::sim::messages::push( here.world(),  m_warning,
                                      _( "Fresh and salt water would mix here, so the channel stays dry." ) );
            break;
        case water_source_kind::none:
            ccb::sim::messages::push( here.world(),  m_info,
                                      _( "The channel isn't connected to any water source and stays dry." ) );
            break;
    }
}

void refresh_adjacent_waterways_on_map( map &here, const tripoint_abs_ms &p )
{
    for( const point &offset : four_adjacent_offsets ) {
        const tripoint_abs_ms adjacent = p + offset;
        const ter_id tid = terrain_at( here, adjacent );
        if( is_channel_ter( tid ) || is_pond_or_pool_ter( tid ) ) {
            refresh_connected_water_on_map( here, adjacent );
        }
    }
}

bool can_pour_into_on_map( const map &here, const tripoint_abs_ms &p )
{
    const ter_id tid = terrain_at( here, p );
    if( is_channel_ter( tid ) || is_pond_or_pool_ter( tid ) || is_legacy_pool_ter( tid ) ) {
        return true;
    }
    const tile_water_kind kind = classify_uncached_readonly( here, p );
    return kind == tile_water_kind::channel_dry || kind == tile_water_kind::channel_fresh ||
           kind == tile_water_kind::channel_salt || kind == tile_water_kind::pond_water ||
           kind == tile_water_kind::pond_dry || kind == tile_water_kind::salt_pond_water ||
           kind == tile_water_kind::salt_pond_dry || kind == tile_water_kind::other_water ||
           kind == tile_water_kind::other_dry;
}

bool manages_liquid_source_on_map( const map &here, const tripoint_abs_ms &p )
{
    const tile_water_kind kind = classify_uncached_readonly( here, p );
    return kind == tile_water_kind::natural_fresh || kind == tile_water_kind::natural_salt ||
           kind == tile_water_kind::channel_fresh || kind == tile_water_kind::channel_salt ||
           kind == tile_water_kind::channel_dry || kind == tile_water_kind::pond_water ||
           kind == tile_water_kind::pond_dry || kind == tile_water_kind::salt_pond_water ||
           kind == tile_water_kind::salt_pond_dry || kind == tile_water_kind::other_water ||
           kind == tile_water_kind::other_dry;
}


} // namespace

water_source_kind check_connection( const map &here, const tripoint_abs_ms &p,
                                    bool connect_target )
{
    return check_connection_on_map( here, p, connect_target );
}

item finite_liquid_from( map &here, const tripoint_abs_ms &p,
                         std::vector<tripoint_abs_ms> *body_tiles )
{
    return finite_liquid_from_on_map( here, p, body_tiles );
}

int withdraw_finite_liquid( map &here, const tripoint_abs_ms &p, int amount,
                            bool *source_has_liquid,
                            const std::vector<tripoint_abs_ms> *body_tiles )
{
    return withdraw_finite_liquid_on_map( here, p, amount, source_has_liquid, body_tiles );
}

int pour_into_finite_water( map &here, const tripoint_abs_ms &p, item &liquid )
{
    return pour_into_finite_water_on_map( here, p, liquid );
}

void refresh_connected_water( map &here, const tripoint_abs_ms &p )
{
    refresh_connected_water_on_map( here, p );
}

void fill_channel_at( map &here, const tripoint_abs_ms &p )
{
    fill_channel_at_on_map( here, p );
}

void refresh_adjacent_waterways( map &here, const tripoint_abs_ms &p )
{
    refresh_adjacent_waterways_on_map( here, p );
}

bool can_pour_into( const map &here, const tripoint_abs_ms &p )
{
    return can_pour_into_on_map( here, p );
}

bool manages_liquid_source( const map &here, const tripoint_abs_ms &p )
{
    return manages_liquid_source_on_map( here, p );
}

} // namespace finite_water
