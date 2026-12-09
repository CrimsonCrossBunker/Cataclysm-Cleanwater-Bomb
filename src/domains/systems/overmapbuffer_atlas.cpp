#include "domains/systems/overmapbuffer.h"

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "domains/map/cube_direction.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer_split_internal.h"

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
    const int stories = low + static_cast<int>( std::hash<point_abs_omt> {}( anchor ) % spread );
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
                                      bool relax_city )
{
    const point_abs_omt base = project_to<coords::omt>( om.pos() );
    const point_rel_omt delta = center.xy() - base;
    const point_om_omt start( std::clamp( delta.x(), 0, OMAPX - 1 ),
                              std::clamp( delta.y(), 0, OMAPY - 1 ) );
    for( const point_om_omt &p : closest_points_first( start, 0,
            std::min( OMAPX, anchor_range ) ) ) {
        if( p.x() < 0 || p.y() < 0 || p.x() >= OMAPX || p.y() >= OMAPY ||
            square_dist( center.xy(), project_combine( om.pos(), p ) ) >= anchor_range ) {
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
} // namespace

bool overmapbuffer::place_required_atlas_special( const overmap_special &special,
        const overmap_special_id &special_id, const tripoint_abs_omt &center, int rad )
{
    const int anchor_range = rad - special.longest_side() + 1;
    if( anchor_range <= 0 ) {
        return false;
    }
    for( overmap *om : get_overmaps_near( project_to<coords::sm>( center ),
                                          omt_to_sm_copy( rad ) ) ) {
        if( place_required_site_on_overmap( *om, special, center, anchor_range, false ) ||
            place_required_site_on_overmap( *om, special, center, anchor_range, true ) ) {
            return true;
        }
    }
    const point_abs_om origin = project_to<coords::om>( center.xy() );
    for( const point_abs_om &p : closest_points_first( origin, 0, 1 ) ) {
        const point_abs_omt base = project_to<coords::omt>( p );
        const point_rel_omt delta = center.xy() - base;
        if( has( p ) || delta.x() < -anchor_range || delta.y() < -anchor_range ||
            delta.x() >= OMAPX + anchor_range || delta.y() >= OMAPY + anchor_range ) {
            continue;
        }
        overmap &om = get( p );
        if( contains_unique_special( special_id ) ||
            place_required_site_on_overmap( om, special, center, anchor_range, false ) ||
            place_required_site_on_overmap( om, special, center, anchor_range, true ) ) {
            return true;
        }
    }
    return false;
}
