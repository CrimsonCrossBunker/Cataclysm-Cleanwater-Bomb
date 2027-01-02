#include "domains/systems/overmapbuffer.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/map/cube_direction.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer_internal.h"

static const oter_str_id oter_deep_rock( "deep_rock" );
static const oter_str_id oter_open_air( "open_air" );

using ccb::internal::overmapbuffer_split::omt_to_sm_copy;

const oter_id &overmapbuffer::cache_atlas_terrain( const oter_id &id )
{
    oter_id &slot = atlas_terrain_cache_[id.to_i()];
    slot = id;
    return slot;
}

const oter_id *overmapbuffer::atlas_outlying_terrain( int z )
{
    if( ( z >= -OVERMAP_DEPTH && z <= OVERMAP_HEIGHT ) ||
        !north_america::elevation_active( world() ) ) {
        return nullptr;
    }
    return &cache_atlas_terrain( z < 0 ? oter_deep_rock.id() : oter_open_air.id() );
}

std::optional<oter_id> overmapbuffer::atlas_tower_terrain(
    const overmap_with_local_coords &where, const tripoint_abs_omt &p ) const
{
    if( !where.om || p.z() < 2 || p.z() > 66 || !north_america::elevation_active( world() ) ) {
        return std::nullopt;
    }
    const tripoint_om_omt ground( where.local.xy(), 0 );
    const std::optional<overmap_special_id> special = where.om->overmap_special_at( ground );
    if( !special ) {
        return std::nullopt;
    }
    const std::string_view id = special->str();
    const bool hotel = id.substr( 0, 17 ) == "atlas_tall_hotel_";
    if( !hotel && id.substr( 0, 18 ) != "atlas_tall_office_" ) {
        return std::nullopt;
    }
    const oter_id base = where.om->ter( ground );
    const std::string_view base_id = base->get_type_id().str();
    const std::string_view prefix = hotel ? "hotel_tower_1_" : "loffice_tower_";
    if( base_id.size() != prefix.size() + 1 || base_id.substr( 0, prefix.size() ) != prefix ) {
        return std::nullopt;
    }
    const int part = base_id.back() - '0';
    if( hotel ? part < 4 || part > 9 : part < 5 || part > 8 ) {
        return std::nullopt;
    }
    const point offset = hotel ? point( 2 - ( part - 1 ) % 3, ( part - 1 ) / 3 ) :
                         point( ( 8 - part ) % 2, ( 8 - part ) / 2 );
    const om_direction::type rotation = static_cast<om_direction::type>(
                                            ( base->get_rotation() + ( hotel ? 0 : 2 ) ) % 4 );
    const point_abs_omt anchor = p.xy() - om_direction::rotate( offset, rotation );
    const int low = id.back() == '3' ? 34 : id.back() == '2' ? 20 : 12;
    const int spread = id.back() == '3' ? 31 : id.back() == '2' ? 17 : 9;
    std::uint64_t h = static_cast<std::uint64_t>( static_cast<std::int64_t>( anchor.x() ) );
    h = ( h * 0x9E3779B97F4A7C15ULL ) ^
        ( static_cast<std::uint64_t>( static_cast<std::int64_t>( anchor.y() ) ) *
          0xBF58476D1CE4E5B9ULL );
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27;
    const int stories = low + static_cast<int>( h % static_cast<std::uint64_t>( spread ) );
    const int roof = hotel ? stories : stories / 2 * 2 + 1;
    if( p.z() > roof + 1 ) {
        return std::nullopt;
    }
    std::string donor;
    if( hotel ) {
        if( p.z() == roof + 1 && part < 7 ) {
            return std::nullopt;
        }
        donor = p.z() == roof + 1 ? "hotel_tower_6_1_" :
                p.z() == roof ? "hotel_tower_roof_1_" :
                p.z() == roof - 1 ? "hotel_tower_flr4_1_" : "hotel_tower_flr3_1_";
        donor += std::to_string( part ) + "_north";
    } else {
        const int group = p.z() == roof + 1 ? 12 : p.z() == roof ? 8 : 4;
        donor = "loffice_tower_" + std::to_string( part + group );
        if( p.z() < roof && p.z() % 2 == 0 && part <= 6 ) {
            donor += 'b';
        }
        donor += "_south";
    }
    const oter_str_id terrain( donor );
    return terrain.is_valid() ? std::optional<oter_id>( terrain->get_rotated(
                rotation ) ) : std::nullopt;
}

namespace
{
bool place_required_site_on_overmap( overmap &om, const overmap_special &special,
                                     const tripoint_abs_omt &center, int anchor_range,
                                     int min_distance, bool relax_city )
{
    const point_abs_omt base = project_to<coords::omt>( om.pos() );
    const point_rel_omt delta = center.xy() - base;
    const point_om_omt start( std::clamp( delta.x(), 0, OMAPX - 1 ),
                              std::clamp( delta.y(), 0, OMAPY - 1 ) );
    for( const point_om_omt &p : closest_points_first( start, 0,
            std::min( OMAPX, anchor_range ) ) ) {
        if( p.x() < 0 || p.y() < 0 || p.x() >= OMAPX || p.y() >= OMAPY ) {
            continue;
        }
        const int dist = square_dist( center.xy(), project_combine( om.pos(), p ) );
        if( dist < min_distance || dist >= anchor_range ) {
            continue;
        }
        const tripoint_om_omt anchor( p, 0 );
        const city &nearest = om.get_nearest_city( anchor );
        if( !relax_city && !special.can_belong_to_city( anchor, nearest, om ) ) {
            continue;
        }
        const om_direction::type rotation = om.random_special_rotation( special, anchor, true );
        if( rotation != om_direction::type::invalid ) {
            om.place_special( special, anchor, rotation, nearest, true, false );
            return true;
        }
    }
    return false;
}

bool place_required_on_overmaps( const std::vector<overmap *> &nearby,
                                 const overmap_special &special, const tripoint_abs_omt &center,
                                 int anchor_range, int min_distance, bool allow_relax_city )
{
    for( overmap *om : nearby ) {
        if( place_required_site_on_overmap( *om, special, center, anchor_range, min_distance,
                                            false ) ) {
            return true;
        }
    }
    if( !allow_relax_city ) {
        return false;
    }
    for( overmap *om : nearby ) {
        if( place_required_site_on_overmap( *om, special, center, anchor_range, min_distance,
                                            true ) ) {
            return true;
        }
    }
    return false;
}

std::vector<overmap *> collect_existing_overmaps_in_range(
    overmapbuffer &omb, const tripoint_abs_omt &center, int rad )
{
    const point_abs_om origin = project_to<coords::om>( center.xy() );
    const point_abs_om low = project_to<coords::om>( center.xy() - point( rad, rad ) );
    const point_abs_om high = project_to<coords::om>( center.xy() + point( rad, rad ) );
    const int om_radius = rad / OMAPX + 1;
    std::vector<overmap *> result;
    for( const point_abs_om &p : closest_points_first( origin, 0, om_radius ) ) {
        if( p.x() < low.x() || p.x() > high.x() || p.y() < low.y() || p.y() > high.y() ) {
            continue;
        }
        if( overmap *om = omb.get_existing( p ) ) {
            result.push_back( om );
        }
    }
    return result;
}
bool overmap_has_special_in_range( const overmap &om, const overmap_special_id &special_id,
                                   const tripoint_abs_omt &center, int anchor_range,
                                   int min_distance )
{
    const point_abs_omt base = project_to<coords::omt>( om.pos() );
    const int min_x = std::max( 0, center.x() - anchor_range - base.x() );
    const int max_x = std::min( OMAPX - 1, center.x() + anchor_range - base.x() );
    const int min_y = std::max( 0, center.y() - anchor_range - base.y() );
    const int max_y = std::min( OMAPY - 1, center.y() + anchor_range - base.y() );
    for( int y = min_y; y <= max_y; ++y ) {
        for( int x = min_x; x <= max_x; ++x ) {
            const tripoint_om_omt local( x, y, center.z() );
            if( !om.check_overmap_special_type( special_id, local ) ) {
                continue;
            }
            const point_abs_omt global_pt = base + point( x, y );
            const int dist = square_dist( center.xy(), global_pt );
            if( dist >= min_distance && dist <= anchor_range ) {
                return true;
            }
        }
    }
    return false;
}

bool place_required_on_adjacent_overmaps( overmapbuffer &omb, const overmap_special &special,
        const overmap_special_id &special_id, const tripoint_abs_omt &center,
        int anchor_range, int min_distance )
{
    const point_abs_om origin = project_to<coords::om>( center.xy() );
    for( const point_abs_om &p : closest_points_first( origin, 0, 1 ) ) {
        const point_abs_omt base = project_to<coords::omt>( p );
        const point_rel_omt delta = center.xy() - base;
        if( omb.has( p ) || delta.x() < -anchor_range || delta.y() < -anchor_range ||
            delta.x() >= OMAPX + anchor_range || delta.y() >= OMAPY + anchor_range ) {
            continue;
        }
        const auto count_it = omb.global_state.unique_special_count.find( special_id );
        const int count_before = count_it != omb.global_state.unique_special_count.end() ?
                                 count_it->second : 0;
        overmap &om = omb.get( p );
        const auto after_it = omb.global_state.unique_special_count.find( special_id );
        const int count_after = after_it != omb.global_state.unique_special_count.end() ?
                                after_it->second : 0;
        if( omb.contains_unique_special( special_id ) ||
            ( special.has_flag( "OVERMAP_UNIQUE" ) && count_after > count_before ) ||
            overmap_has_special_in_range( om, special_id, center, anchor_range, min_distance ) ||
            place_required_site_on_overmap( om, special, center, anchor_range, min_distance, false ) ||
            place_required_site_on_overmap( om, special, center, anchor_range, min_distance, true ) ) {
            return true;
        }
    }
    return false;
}
} // namespace

bool overmapbuffer::place_required_atlas_special( const overmap_special &special,
        const overmap_special_id &special_id, const tripoint_abs_omt &center, int rad )
{
    const int anchor_range = rad - special.longest_side() + 1;
    if( anchor_range <= 0 ) {
        return false;
    }
    const std::vector<overmap *> nearby =
        get_overmaps_near( project_to<coords::sm>( center ), omt_to_sm_copy( rad ) );
    if( place_required_on_overmaps( nearby, special, center, anchor_range, 0, true ) ) {
        return true;
    }
    return place_required_on_adjacent_overmaps( *this, special, special_id, center, anchor_range,
            0 );
}

namespace ccb::internal::overmapbuffer_split
{

bool place_mission_special( overmapbuffer &omb, const overmap_special_id &special_id,
                            const tripoint_abs_omt &center, int radius, int min_distance )
{
    if( min_distance <= 0 ) {
        return omb.place_special( special_id, center, radius );
    }
    const overmap_special *found = nullptr;
    for( const overmap_special &elem : overmap_specials::get_all() ) {
        if( elem.id == special_id ) {
            found = &elem;
            break;
        }
    }
    if( found == nullptr ) {
        return false;
    }
    const int rad = radius ? radius : default_search_range;
    const int anchor_range = rad - found->longest_side() + 1;
    if( anchor_range <= 0 || min_distance >= anchor_range ) {
        return false;
    }
    const bool atlas = north_america::active( omb.world() );
    const std::vector<overmap *> nearby = collect_existing_overmaps_in_range( omb, center, rad );
    if( place_required_on_overmaps( nearby, *found, center, anchor_range, min_distance, atlas ) ) {
        return true;
    }
    if( atlas && special_id.str() != "sunken_helicopter" ) {
        return place_required_on_adjacent_overmaps( omb, *found, special_id, center, anchor_range,
                min_distance );
    }
    return false;
}

} // namespace ccb::internal::overmapbuffer_split
