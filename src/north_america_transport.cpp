#include "north_america_transport.h"

#include <weighted_list.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "cata_path.h"
#include "cata_utility.h"
#include "coordinates.h"
#include "flexbuffer_json.h"
#include "line.h"
#include "lru_cache.h"
#include "map.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "mapgen.h"
#include "mapgen_functions.h"
#include "mapgendata.h"
#include "north_america.h"
#include "north_america_ecology.h"
#include "north_america_elevation.h"
#include "omdata.h"
#include "overmap.h"
#include "overmap_location.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "point.h"
#include "regional_settings.h"
#include "rng.h"
#include "submap.h"
#include "type_id.h"

static const furn_str_id furn_f_street_light( "f_street_light" );

static const nested_mapgen_id
nested_mapgen_24x24_road_four_way_crossroad_vehicles_city( "24x24_road_four_way_crossroad_vehicles_city" );
static const nested_mapgen_id
nested_mapgen_24x24_road_straight_vehicles_city( "24x24_road_straight_vehicles_city" );
static const nested_mapgen_id
nested_mapgen_24x24_road_straight_vehicles_city_ew( "24x24_road_straight_vehicles_city_ew" );

static const oter_str_id oter_atlas_avenue_flank_ew( "atlas_avenue_flank_ew" );
static const oter_str_id oter_atlas_avenue_flank_ns( "atlas_avenue_flank_ns" );
static const oter_str_id oter_atlas_highway_east_west( "atlas_highway_east_west" );
static const oter_str_id oter_atlas_highway_north_south( "atlas_highway_north_south" );
static const oter_str_id oter_road_ew( "road_ew" );
static const oter_str_id oter_road_ns( "road_ns" );

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_bridge_road( "bridge_road" );
static const oter_type_str_id oter_type_bridgehead_ground( "bridgehead_ground" );
static const oter_type_str_id oter_type_bridgehead_ramp( "bridgehead_ramp" );
static const oter_type_str_id oter_type_road( "road" );

static const overmap_location_id overmap_location_land( "land" );

static const overmap_special_id overmap_special_Gas_Station( "Gas Station" );
static const overmap_special_id overmap_special_Rest_Area( "Rest_Area" );
static const overmap_special_id overmap_special_Rural_Gas_Station( "Rural Gas Station" );
static const overmap_special_id overmap_special_s_lot( "s_lot" );

static const ter_str_id ter_t_atlas_bridge_white( "t_atlas_bridge_white" );
static const ter_str_id ter_t_atlas_pavement_white( "t_atlas_pavement_white" );
static const ter_str_id ter_t_concrete( "t_concrete" );
static const ter_str_id ter_t_concrete_wall( "t_concrete_wall" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtfloor_no_roof( "t_dirtfloor_no_roof" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_guardrail_hw_air( "t_guardrail_hw_air" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_pavement( "t_pavement" );
static const ter_str_id ter_t_pavement_hw_air( "t_pavement_hw_air" );
static const ter_str_id ter_t_pavement_y( "t_pavement_y" );
static const ter_str_id ter_t_pavement_y_hw_air( "t_pavement_y_hw_air" );
static const ter_str_id ter_t_railroad_rubble( "t_railroad_rubble" );
static const ter_str_id ter_t_ramp_down_high( "t_ramp_down_high" );
static const ter_str_id ter_t_ramp_down_low( "t_ramp_down_low" );
static const ter_str_id ter_t_ramp_up_high( "t_ramp_up_high" );
static const ter_str_id ter_t_ramp_up_low( "t_ramp_up_low" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_sidewalk_hw_air( "t_sidewalk_hw_air" );
static const ter_str_id ter_t_water_moving_dp( "t_water_moving_dp" );
static const ter_str_id ter_t_zebra( "t_zebra" );

namespace north_america
{
namespace
{
constexpr int bucket_width = 256;
constexpr int road_span = 2 * SEEX;
constexpr int wide_highway_halo = 4;
constexpr int highway_shoulder = 2;

std::uint32_t street_hash( std::uint32_t value )
{
    value ^= value >> 16;
    value *= 0x7feb352dU;
    value ^= value >> 15;
    value *= 0x846ca68bU;
    return value ^ ( value >> 16 );
}

struct street_axis {
    int block = 5;
    int arterial_every = 5;
    int variation = 1;
    int sector_shift = 0;
    bool stagger = false;
    std::uint32_t seed = 0;

    int superblock_span() const {
        return std::max( 2, arterial_every ) * std::max( 4, block );
    }

    // Whole-arterial parallel offset keeps every major avenue strictly straight cardinal
    // while giving neighborhood spacing organic variation across blocks.
    int arterial_coord( int index ) const {
        const int span = superblock_span();
        if( index == 0 || variation <= 0 || span < 16 ) {
            return index * span;
        }
        const int mag = std::min( variation, 2 );
        const int shift = static_cast<int>( street_hash( static_cast<std::uint32_t>( index ) ^ seed ^
                                            0x91e10da5U ) % ( 2 * mag + 1 ) ) - mag;
        return index * span + shift;
    }

    int sector_at( int c ) const {
        const int span = superblock_span();
        int k = divide_round_to_minus_infinity( c, span );
        while( arterial_coord( k + 1 ) <= c ) {
            ++k;
        }
        while( arterial_coord( k ) > c ) {
            --k;
        }
        return k;
    }

    std::array<int, 8> interior_streets( int sector_index, int cross_sector, int &out_count ) const {
        std::array<int, 8> lines{};
        out_count = 0;
        const int a0 = arterial_coord( sector_index );
        const int a1 = arterial_coord( sector_index + 1 );
        const int sub = std::clamp( arterial_every, 2, 7 );
        const int usable_start = a0 + 1;
        const int usable_span = a1 - usable_start;
        if( usable_span < 7 ) {
            return lines;
        }
        const std::uint32_t sec_hash = street_hash(
                                           ( static_cast<std::uint32_t>( sector_index ) * 0x9e3779b1U ) ^
                                           ( static_cast<std::uint32_t>( cross_sector ) * 0x85ebca6bU ) ^
                                           seed );
        const int mid_idx = sub / 2;
        int prev = usable_start;
        for( int m = 1; m < sub; ++m ) {
            const int lo = std::max( prev + 3, usable_start + 3 );
            const int hi = a1 - 3 * ( sub - m );
            if( lo > hi ) {
                break;
            }
            const int base = usable_start + ( usable_span * m + sub / 2 ) / sub;
            int shift = 0;
            if( sector_shift > 0 && m != mid_idx ) {
                const int mag = std::min( sector_shift, 2 );
                shift = static_cast<int>( street_hash( sec_hash ^ static_cast<std::uint32_t>( m ) ) %
                                          ( 2 * mag + 1 ) ) - mag;
            } else if( sector_shift > 0 && m == mid_idx ) {
                shift = static_cast<int>( street_hash( sec_hash ^ 0x517cc1b7U ) % 3U ) - 1;
            } else if( stagger && ( m == 1 || m == sub - 1 ) ) {
                shift = m == 1 ? 1 : -1;
            }
            const int pos = std::clamp( base + shift, lo, hi );
            lines[out_count++] = pos;
            prev = pos;
        }
        return lines;
    }

    int collector_coord( int sector_index, int cross_sector ) const {
        int count = 0;
        const auto lines = interior_streets( sector_index, cross_sector, count );
        if( count <= 0 ) {
            const int a0 = arterial_coord( sector_index );
            return ( a0 + arterial_coord( sector_index + 1 ) ) / 2;
        }
        return lines[count / 2];
    }

    urban_road classify_in_sector( int line, int sector_index, int cross_sector,
                                   bool allow_infill ) const {
        const int a0 = arterial_coord( sector_index );
        if( line == a0 ) {
            return urban_road::arterial;
        }
        const int a1 = arterial_coord( sector_index + 1 );
        if( line < a0 || line >= a1 ) {
            return urban_road::none;
        }
        int count = 0;
        const auto lines = interior_streets( sector_index, cross_sector, count );
        const int collector_slot = count / 2;
        for( int i = 0; i < count; ++i ) {
            if( line == lines[i] ) {
                return i == collector_slot ? urban_road::collector : urban_road::local;
            }
        }
        if( allow_infill ) {
            for( int i = 0; i <= count; ++i ) {
                const int left = i == 0 ? a0 + 1 : lines[i - 1];
                const int right = i == count ? a1 : lines[i];
                if( right - left >= 6 && line == ( left + right ) / 2 ) {
                    return urban_road::local;
                }
            }
        }
        return urban_road::none;
    }

    int quadrant_at( int c, int cross_sector ) const {
        const int sec = sector_at( c );
        return sec * 2 + ( c >= collector_coord( sec, cross_sector ) ? 1 : 0 );
    }
};

struct street_layout {
    street_axis rows;
    street_axis columns;
    int core_radius = 12;
    bool suburban_loops = false;
    bool dense_core_infill = false;
};

street_layout layout_for( const place &city )
{
    const std::string_view region = city.region;
    const std::string_view name = city.name;
    // Manhattan/NYC & dense Hudson urban core: narrow crosstowns paired with long avenue blocks.
    if( name == "New York" ||
        ( region == "New Jersey" && city.population >= 150000 ) ) {
        return { { 4, 4, 0, 0, false }, { 7, 4, 1, 1, false }, 28, false, true };
    }
    // Classic Great Lakes grid metros: strict cardinal section/mile arterials and dense cores.
    if( name == "Chicago" || name == "Milwaukee" || name == "Toronto" ||
        name == "Hamilton" || name == "Detroit" ) {
        return { { 4, 5, 0, 0, false }, { 6, 5, 1, 0, false }, 22, true, true };
    }
    // Winnipeg: prairie orthogonal grid with clean Red/Assiniboine river sector T-junctions.
    if( name == "Winnipeg" ) {
        return { { 4, 5, 1, 0, false }, { 6, 5, 1, 1, true }, 16, true, false };
    }
    // Montreal: narrow long triplex blocks aligned orthogonally without staircase distortion.
    if( name == "Montr\u00e9al" || name == "Montreal" ) {
        return { { 4, 5, 1, 1, true }, { 7, 5, 1, 1, false }, 18, true, true };
    }
    // Compact Pacific & Bay Area grids (Portland 200-ft blocks, SF, Vancouver, Seattle).
    if( name == "San Francisco" || name == "Portland" || name == "Vancouver" ||
        name == "Seattle" || name == "Victoria" ) {
        return { { 4, 4, 0, 1, false }, { 5, 5, 1, 1, false }, 16, true, name == "San Francisco" };
    }
    // New England & Maritime Canada: historic irregular block depths and organic T-junctions.
    if( region == "Massachusetts" || region == "Rhode Island" || region == "Maine" ||
        region == "New Hampshire" || region == "Vermont" || region == "Connecticut" ||
        region == "Nova Scotia" || region == "New Brunswick" ||
        region == "Prince Edward Island" || region == "Newfoundland and Labrador" ) {
        return { { 4, 4, 1, 2, true }, { 5, 4, 1, 2, true }, 12, true, false };
    }
    // Quebec & Ontario outside Montreal/Toronto: structured streetcars/subdivisions with sector offsets.
    if( region == "Qu\u00e9bec" || region == "Quebec" || region == "Ontario" ) {
        return { { 4, 5, 1, 1, false }, { 6, 5, 1, 1, true }, 14, true, false };
    }
    // Mid-Atlantic Eastern Seaboard: compact walkable urban blocks & tight neighborhood rows.
    if( region == "Pennsylvania" || region == "Maryland" || region == "District of Columbia" ||
        region == "Delaware" || region == "New Jersey" || region == "Virginia" ||
        region == "West Virginia" ) {
        const bool big_core = name == "Philadelphia" || name == "Baltimore" ||
                              region == "District of Columbia";
        return { { 4, 4, 1, 1, false }, { 5, 5, 1, 1, region == "Pennsylvania" || region == "West Virginia" },
            15, true, big_core };
    }
    // Mexico: dense Spanish Colonial grid downtown transitioning cleanly outward.
    if( city.country == "Mexico" ) {
        return { { 4, 4, 0, 0, false }, { 4, 5, 1, 1, false }, 20, false, true };
    }
    // Sunbelt & SoCal/Desert West: wide 1-mile arterial supergrids enclosing suburban blocks.
    if( region == "California" || region == "Arizona" || region == "Nevada" ) {
        return { { 5, 6, 1, 2, true }, { 6, 6, 1, 2, true }, 10, true, false };
    }
    // Florida & Texas: clean cardinal supergrids with suburban outer subdivisions.
    if( region == "Florida" || region == "Texas" ) {
        return { { 4, 6, 0, 1, false }, { 6, 5, 1, 2, true }, 12, true, false };
    }
    // Deep South & Piedmont: crescent/piedmont urban core with looser wooded suburban cells.
    if( region == "Louisiana" || region == "Georgia" || region == "South Carolina" ||
        region == "North Carolina" || region == "Alabama" || region == "Mississippi" ||
        region == "Tennessee" ) {
        return { { 4, 5, 1, 2, true }, { 5, 5, 1, 2, true }, region == "Louisiana" ? 14 : 11, true, false };
    }
    // Prairie Provinces, Great Plains & Interior Midwest: crisp Jeffersonian section grids.
    if( region == "Manitoba" || region == "Alberta" || region == "Saskatchewan" ||
        region == "North Dakota" || region == "South Dakota" || region == "Nebraska" ||
        region == "Kansas" || region == "Iowa" || region == "Minnesota" ||
        region == "Wisconsin" || region == "Illinois" || region == "Indiana" ||
        region == "Michigan" || region == "Ohio" || region == "Missouri" ||
        region == "Oklahoma" || region == "Colorado" || region == "Utah" ) {
        return { { 5, 5, 1, 0, false }, { 6, 5, 1, 0, false }, 12, true, false };
    }
    return { { 5, 5, 1, 1, false }, { 6, 5, 1, 1, false }, 11, true, false };
}

// The caller supplies the north or west endpoint, so adjacent windows agree.
urban_road urban_link( const street_layout &layout, point p, bool east )
{
    const street_axis &main = east ? layout.rows : layout.columns;
    const street_axis &cross = east ? layout.columns : layout.rows;
    const int along = east ? p.x : p.y;
    const int across = east ? p.y : p.x;
    const int cross_sector = cross.sector_at( along );
    const int main_sector = main.sector_at( across );
    const bool in_core = std::hypot( p.x, p.y ) <= layout.core_radius;
    const urban_road street = main.classify_in_sector( across, main_sector, cross_sector,
                              layout.dense_core_infill && in_core );
    if( street != urban_road::local || !layout.suburban_loops || in_core ) {
        return street;
    }
    const int q_main = main.quadrant_at( across, cross_sector );
    const int q_cross = cross.quadrant_at( along, main_sector );
    const point quadrant = east ? point( q_cross, q_main ) : point( q_main, q_cross );
    const std::uint32_t qhash = street_hash(
                                    ( static_cast<std::uint32_t>( quadrant.x ) * 0x9e3779b1U ) ^
                                    ( static_cast<std::uint32_t>( quadrant.y ) * 0x85ebca6bU ) ^
                                    layout.rows.seed ^ layout.columns.seed );
    const int pattern = static_cast<int>( qhash % 6U );
    if( pattern == 2 || pattern == 3 ) {
        // E-W residential parallel streets running cleanly between N-S arterials/collectors.
        return east ? urban_road::local : urban_road::none;
    }
    if( pattern == 4 ) {
        // N-S residential parallel streets running cleanly between E-W arterials/collectors.
        return east ? urban_road::none : urban_road::local;
    }
    if( pattern == 5 && !east ) {
        // Form a clean T-junction subdivision loop meeting the E-W local road inside this quadrant.
        int ew_count = 0;
        const int sy = layout.rows.sector_at( p.y );
        const int sx = layout.columns.sector_at( p.x );
        const auto ew_lines = layout.rows.interior_streets( sy, sx, ew_count );
        const int mid = ew_count / 2;
        const bool south_half = p.y >= layout.rows.collector_coord( sy, sx );
        const int target_idx = south_half ? ( ew_count > mid + 1 ? mid + 1 : -1 ) :
                               ( mid > 0 ? mid - 1 : -1 );
        if( target_idx >= 0 ) {
            const int ew_mid = ew_lines[target_idx];
            if( ( qhash & 16U ) != 0 ? p.y < ew_mid : p.y >= ew_mid ) {
                return urban_road::none;
            }
        }
    }
    return urban_road::local;
}

struct road_segment {
    point begin;
    point end;
    unsigned lanes;

    point min() const {
        return { std::min( begin.x, end.x ), std::min( begin.y, end.y ) };
    }
    point max() const {
        return { std::max( begin.x, end.x ), std::max( begin.y, end.y ) };
    }
};

int highway_half_width( unsigned lanes )
{
    return std::clamp( static_cast<int>( lanes ), 4, 12 ) * SEEX / 2 - highway_shoulder;
}

ter_id highway_lane_surface( unsigned lanes, int stripe, bool dashed, bool controlled,
                             bool elevated = false, int half_width = 0, bool ramp = false,
                             bool auxiliary = false, double exact_distance = -1.0,
                             double step_major = 1.0, bool suppress_stripes = false,
                             bool clear_median = false )
{
    if( half_width == 0 ) {
        half_width = highway_half_width( lanes );
    }
    const ter_id asphalt = ( elevated ? ter_t_pavement_hw_air : ter_t_pavement ).id();
    const ter_id stripe_white = ( elevated ? ter_t_atlas_bridge_white :
                                  ter_t_atlas_pavement_white ).id();
    const auto on_line = [&]( int target_stripe ) {
        if( stripe != target_stripe ) {
            return false;
        }
        if( exact_distance < 0.0 || step_major >= 0.999 ) {
            return true;
        }
        return std::abs( exact_distance - ( target_stripe + 0.5 ) ) <= 0.5 * step_major + 1e-6;
    };
    if( suppress_stripes && clear_median ) {
        return asphalt;
    }
    if( auxiliary ) {
        if( !suppress_stripes &&
            ( on_line( half_width - 1 ) || ( on_line( 0 ) && dashed ) ) ) {
            return stripe_white;
        }
        return asphalt;
    }
    if( ramp ) {
        if( !suppress_stripes &&
            ( on_line( half_width - 1 ) || ( half_width >= 4 && on_line( 0 ) && dashed ) ) ) {
            return stripe_white;
        }
        return asphalt;
    }
    const int median = controlled ? 2 : 0;
    if( stripe < median ) {
        return elevated ? ter_t_guardrail_hw_air.id() :
               stripe == 0 ? ter_t_guardrail.id() : ter_t_grass.id();
    }
    if( suppress_stripes ) {
        return asphalt;
    }
    if( on_line( median ) ) {
        return ( elevated ? ter_t_pavement_y_hw_air : ter_t_pavement_y ).id();
    }
    // Double paved road lane count at identical road width so lanes match 1:1 vehicle scale.
    const int lanes_per_direction = std::max( 2, static_cast<int>( lanes ) );
    const int lane_width = std::max( 2, ( half_width - median ) / lanes_per_direction );
    const int across = stripe - median;
    const bool white = dashed && across > 0 && across % lane_width == 0 &&
                       across <= lane_width * ( lanes_per_direction - 1 ) &&
                       stripe < half_width - 1 && on_line( stripe );
    return white ? stripe_white : asphalt;
}

struct wide_route {
    point begin;
    point end;
    unsigned lanes;
    bool controlled_access;
    int half_width = 0;
    bool ramp = false;
    bool local_access = false;
    bool auxiliary = false;
    bool square_begin = false;
    bool square_end = false;
};

struct highway_stroke {
    double east;
    double south;
    double length;
    int half_width;
    bool vertical;
};

highway_stroke make_highway_stroke( const wide_route &segment )
{
    const point delta = segment.end - segment.begin;
    const double length = std::hypot( delta.x, delta.y );
    const int width = segment.half_width > 0 ? segment.half_width : highway_half_width( segment.lanes );
    if( length == 0 ) {
        return { 0, 0, 0, width, false };
    }
    return { delta.x / length, delta.y / length, length,
             width, std::abs( delta.y ) > std::abs( delta.x ) };
}

point highway_alignment( const road_segment &route )
{
    return route.lanes % 4 == 0 ? point( SEEX, SEEY ) : point::zero;
}

double highway_distance( const highway_stroke &stroke, double east, double south )
{
    const double along = std::clamp( east * stroke.east + south * stroke.south, 0.0,
                                     stroke.length );
    return std::hypot( east - stroke.east * along, south - stroke.south * along );
}

struct active_corridor {
    wide_route route;
    highway_stroke stroke;
};

struct route_projection {
    double raw_along = 0.0;
    double distance = 0.0;
    double perp = 0.0;
    bool on_segment = false;
};

route_projection project_to_corridor( const highway_stroke &stroke, double east, double south,
                                      bool square_begin = false, bool square_end = false )
{
    const double raw_along = east * stroke.east + south * stroke.south;
    const double clamped = std::clamp( raw_along, 0.0, stroke.length );
    const double perp = std::abs( south * stroke.east - east * stroke.south );
    double distance = std::hypot( east - stroke.east * clamped,
                                  south - stroke.south * clamped );
    if( ( square_begin && raw_along < 0.0 ) || ( square_end && raw_along > stroke.length ) ) {
        const double overshoot = raw_along < 0.0 ? -raw_along : raw_along - stroke.length;
        if( overshoot > highway_shoulder + 0.5 ) {
            distance = std::numeric_limits<double>::max();
        } else {
            const double side_excess = std::max( 0.0, perp - stroke.half_width );
            distance = stroke.half_width + std::hypot( side_excess, overshoot );
        }
    }
    return { raw_along, distance, perp, raw_along >= 0.0 && raw_along <= stroke.length };
}

bool corridor_preferred( bool paved, const wide_route &cand, double cand_dist, double cand_perp,
                         bool has_chosen, bool chosen_paved, const wide_route &chosen,
                         double chosen_dist, double chosen_perp )
{
    if( !has_chosen ) {
        return true;
    }
    if( paved != chosen_paved ) {
        return paved;
    }
    if( cand.controlled_access != chosen.controlled_access ) {
        return cand.controlled_access;
    }
    if( cand.lanes != chosen.lanes ) {
        return cand.lanes > chosen.lanes;
    }
    if( std::abs( cand_dist - chosen_dist ) > 1e-4 ) {
        return cand_dist < chosen_dist;
    }
    return cand_perp < chosen_perp;
}

struct marking_adjustment {
    double stripe_distance = 0.0;
    double step_major = 1.0;
    bool suppress_stripes = false;
    bool clear_median = false;
};

std::optional<std::pair<point, point>> clip_highway_stroke( const wide_route &route,
                                    const highway_stroke &stroke, point low, point high )
{
    double first = 0;
    double last = stroke.length;
    for( int axis = 0; axis < 2; ++axis ) {
        const double start = axis == 0 ? route.begin.x : route.begin.y;
        const double direction = axis == 0 ? stroke.east : stroke.south;
        const int minimum = axis == 0 ? low.x : low.y;
        const int maximum = axis == 0 ? high.x : high.y;
        if( std::abs( direction ) < 1e-12 ) {
            if( start < minimum || start > maximum ) {
                return std::nullopt;
            }
            continue;
        }
        const double a = ( minimum - start ) / direction;
        const double b = ( maximum - start ) / direction;
        first = std::max( first, std::min( a, b ) );
        last = std::min( last, std::max( a, b ) );
        if( first > last ) {
            return std::nullopt;
        }
    }
    return std::make_pair( route.begin + point( std::lround( first * stroke.east ),
                           std::lround( first * stroke.south ) ),
                           route.begin + point( std::lround( last * stroke.east ),
                                   std::lround( last * stroke.south ) ) );
}

template<typename Visitor>
void visit_road_raster( point begin, point end, point low, point high, const Visitor &visit )
{
    const point delta = end - begin;
    const point extent = delta.abs();
    const int length = std::max( extent.x, extent.y );
    if( length == 0 ) {
        visit( begin, begin );
        return;
    }
    const point direction( ( delta.x > 0 ) - ( delta.x < 0 ),
                           ( delta.y > 0 ) - ( delta.y < 0 ) );
    const bool east_west = extent.x >= extent.y;
    const int start = east_west ? begin.x : begin.y;
    const int sign = east_west ? direction.x : direction.y;
    const int minimum = east_west ? low.x : low.y;
    const int maximum = east_west ? high.x : high.y;
    const int first = std::max( 0, sign > 0 ? minimum - start : start - maximum );
    const int last = std::min( length, sign > 0 ? maximum - start : start - minimum );
    const int short_axis = std::min( extent.x, extent.y );
    const auto at = [begin, length, short_axis, direction, east_west]( int step ) {
        if( length == short_axis ) {
            return begin + direction * step;
        }
        // Preserve the native t=0 Bresenham phase when skipping distant points.
        const int minor = step == 0 ? 0 : static_cast<int>(
                              ( static_cast<std::int64_t>( short_axis ) * ( step - 1 ) + length - 1 ) / length );
        return begin + ( east_west ? point( direction.x * step, direction.y * minor ) :
                         point( direction.x * minor, direction.y * step ) );
    };
    for( int step = first; step <= last; ++step ) {
        visit( at( std::max( 0, step - 1 ) ), at( step ) );
    }
}

class highway_route_index
{
    public:
        static constexpr int cell_size = 64;
        std::vector<highway_stroke> strokes;

        highway_route_index( const std::vector<wide_route> &routes, point low, point high,
                             int radius = 0 ) :
            low_( low ), high_( high ) {
            strokes.reserve( routes.size() );
            for( std::size_t i = 0; i < routes.size(); ++i ) {
                const wide_route &route = routes[i];
                const highway_stroke stroke = make_highway_stroke( route );
                strokes.push_back( stroke );
                const int padding = stroke.half_width + radius + 1;
                const point first( std::max( low.x, std::min( route.begin.x, route.end.x ) - padding ),
                                   std::max( low.y, std::min( route.begin.y, route.end.y ) - padding ) );
                const point last( std::min( high.x, std::max( route.begin.x, route.end.x ) + padding ),
                                  std::min( high.y, std::max( route.begin.y, route.end.y ) + padding ) );
                if( first.x > last.x || first.y > last.y ) {
                    continue;
                }
                const point from = divide_xy_round_to_minus_infinity( first, cell_size );
                const point to = divide_xy_round_to_minus_infinity( last, cell_size );
                for( int y = from.y; y <= to.y; ++y ) {
                    for( int x = from.x; x <= to.x; ++x ) {
                        const point offset = point( x, y ) * cell_size + point( cell_size / 2,
                                             cell_size / 2 ) - route.begin;
                        if( highway_distance( stroke, offset.x, offset.y ) <=
                            padding + std::hypot( cell_size / 2, cell_size / 2 ) ) {
                            cells_[point( x, y )].push_back( i );
                        }
                    }
                }
            }
        }

        const std::vector<std::size_t> &nearby_routes( point position ) const {
            static const std::vector<std::size_t> empty;
            const auto found = cells_.find( divide_xy_round_to_minus_infinity( position, cell_size ) );
            return found == cells_.end() ? empty : found->second;
        }

        std::set<std::size_t> crossing_candidates( const wide_route &route,
                const highway_stroke &stroke ) const {
            std::set<std::size_t> result;
            const auto segment = clip_highway_stroke( route, stroke, low_, high_ );
            if( !segment ) {
                return result;
            }
            const point first = divide_xy_round_to_minus_infinity( segment->first, cell_size );
            const point last = divide_xy_round_to_minus_infinity( segment->second, cell_size );
            const auto collect = [this, &result]( point cell ) {
                for( int y = -2; y <= 2; ++y ) {
                    for( int x = -2; x <= 2; ++x ) {
                        if( const auto found = cells_.find( cell + point( x, y ) ); found != cells_.end() ) {
                            result.insert( found->second.begin(), found->second.end() );
                        }
                    }
                }
            };
            collect( first );
            for( const point &cell : line_to( first, last ) ) {
                collect( cell );
            }
            return result;
        }

    private:
        point low_;
        point high_;
        std::unordered_map<point, std::vector<std::size_t>> cells_;
};

struct transport_atlas {
    std::vector<road_segment> segments;
    std::unordered_map<point, std::vector<std::size_t>> buckets;
    std::unordered_map<point, std::vector<std::size_t>> endpoint_segments;

    void add_segment( const road_segment &segment ) {
        const std::size_t id = segments.size();
        const point lo = divide_xy_round_to_minus_infinity( segment.min(), bucket_width );
        const point hi = divide_xy_round_to_minus_infinity( segment.max(), bucket_width );
        for( int y = lo.y; y <= hi.y; ++y ) {
            for( int x = lo.x; x <= hi.x; ++x ) {
                buckets[point( x, y )].push_back( id );
            }
        }
        endpoint_segments[segment.begin].push_back( id );
        if( segment.end != segment.begin ) {
            endpoint_segments[segment.end].push_back( id );
        }
        segments.push_back( segment );
    }

    void join_highway_gaps() {
        // Natural Earth's generalized junctions can stop a freeway short of its continuation.
        constexpr int max_gap = 16;
        std::map<std::pair<point, point>, unsigned> links;
        for( const auto &[endpoint, incident] : endpoint_segments ) {
            if( incident.size() != 1 ) {
                continue;
            }
            const road_segment &source = segments[incident.front()];
            if( source.lanes < 4 ) {
                continue;
            }
            const point outward = endpoint - ( source.begin == endpoint ? source.end : source.begin );
            const double source_length = std::hypot( outward.x, outward.y );
            const point lo = divide_xy_round_to_minus_infinity( endpoint - point( max_gap, max_gap ),
                             bucket_width );
            const point hi = divide_xy_round_to_minus_infinity( endpoint + point( max_gap, max_gap ),
                             bucket_width );
            std::optional<point> destination;
            double nearest = max_gap;
            unsigned lanes = 0;
            for( int y = lo.y; y <= hi.y; ++y ) {
                for( int x = lo.x; x <= hi.x; ++x ) {
                    const auto bucket = buckets.find( point( x, y ) );
                    if( bucket == buckets.end() ) {
                        continue;
                    }
                    for( std::size_t id : bucket->second ) {
                        const road_segment &other = segments[id];
                        if( other.lanes < 4 ) {
                            continue;
                        }
                        for( const point &target : {
                                 other.begin, other.end
                             } ) {
                            const point gap = target - endpoint;
                            const double distance = std::hypot( gap.x, gap.y );
                            if( distance == 0 || distance > nearest ||
                                ( destination && distance == nearest && *destination < target ) ||
                                gap.x * outward.x + gap.y * outward.y < 0.95 * distance * source_length ) {
                                continue;
                            }
                            const point onward = ( other.begin == target ? other.end : other.begin ) - target;
                            if( gap.x * onward.x + gap.y * onward.y <
                                0.9 * distance * std::hypot( onward.x, onward.y ) ) {
                                continue;
                            }
                            const unsigned joined_lanes = std::min( source.lanes, other.lanes );
                            lanes = destination && *destination == target ? std::max( lanes, joined_lanes ) :
                                    joined_lanes;
                            destination = target;
                            nearest = distance;
                        }
                    }
                }
            }
            if( destination ) {
                const std::pair<point, point> endpoints = std::minmax( endpoint, *destination );
                links[endpoints] = std::max( links[endpoints], lanes );
            }
        }
        // Index repairs only after selecting them, so loading order cannot affect the result.
        for( const auto &[endpoints, lanes] : links ) {
            add_segment( { endpoints.first, endpoints.second, lanes } );
        }
    }

    transport_atlas() {
        const auto load_segments = [this]( const JsonValue & value ) {
            for( const JsonValue row : value.get_array() ) {
                const JsonArray entry = row.get_array();
                const road_segment segment{ { entry.get_int( 1 ), entry.get_int( 2 ) },
                    { entry.get_int( 3 ), entry.get_int( 4 ) },
                    static_cast<unsigned>( entry.get_int( 0 ) )
                };
                add_segment( segment );
            }
        };
        const cata_path raw = PATH_INFO::datadir_path() / "raw";
        read_from_file_json( raw / "north_america.transport", load_segments );
        read_from_file_json( raw / "north_america_nyc.transport", load_segments );
        join_highway_gaps();
    }
};

constexpr int terrain_route_margin = 24;

const transport_atlas &get_transport_atlas()
{
    static const transport_atlas atlas;
    return atlas;
}

std::vector<road_segment> contour_road_section( const road_segment &segment )
{
    const point low = segment.min() - point( terrain_route_margin, terrain_route_margin );
    const point extent = segment.max() - low +
                         point( terrain_route_margin + 1, terrain_route_margin + 1 );
    const auto index = [low, extent]( point p ) {
        const point local = p - low;
        return local.y * extent.x + local.x;
    };
    constexpr double preferred_grade = 0.08;
    point previous = segment.begin;
    bool steep = false;
    for( const point &p : line_to( segment.begin, segment.end ) ) {
        steep |= road_edge_grade( point_abs_omt( previous ), point_abs_omt( p ) ) > preferred_grade;
        previous = p;
    }
    if( !steep ) {
        return { segment };
    }
    const auto water = raster( point_abs_omt( low ), extent.x, extent.y );
    previous = segment.begin;
    for( const point &p : line_to( segment.begin, segment.end ) ) {
        if( water[index( p )] != terrain::land || water[index( previous )] != terrain::land ) {
            return { segment };
        }
        previous = p;
    }
    const int size = extent.x * extent.y;
    std::vector<double> costs( size, std::numeric_limits<double>::max() );
    std::vector<int> parents( size, -1 );
    using candidate = std::pair<double, int>;
    std::priority_queue<candidate, std::vector<candidate>, std::greater<>> pending;
    const int source = index( segment.begin );
    const int target = index( segment.end );
    costs[source] = 0.0;
    pending.emplace( manhattan_dist( segment.begin, segment.end ), source );
    const auto position = [low, extent]( int i ) {
        return low + point( i % extent.x, i / extent.x );
    };
    int expanded = 0;
    while( !pending.empty() ) {
        const auto [priority, current] = pending.top();
        pending.pop();
        const point p = position( current );
        if( priority > costs[current] + manhattan_dist( p, segment.end ) ) {
            continue;
        }
        if( current == target ) {
            break;
        }
        if( ++expanded > 512 ) {
            return { segment };
        }
        for( const point &step : four_cardinal_directions ) {
            const point next = p + step;
            const point local = next - low;
            if( local.x < 0 || local.y < 0 || local.x >= extent.x || local.y >= extent.y ) {
                continue;
            }
            const int next_index = index( next );
            if( water[next_index] != terrain::land ) {
                continue;
            }
            const double grade = road_edge_grade( point_abs_omt( p ), point_abs_omt( next ) );
            const double excess = std::max( 0.0, grade / preferred_grade - 1.0 );
            const double cost = costs[current] + 1.0 + 4.0 * excess * excess +
                                80.0 * std::max( 0.0, grade - 0.12 );
            if( cost < costs[next_index] ) {
                costs[next_index] = cost;
                parents[next_index] = current;
                pending.emplace( cost + manhattan_dist( next, segment.end ), next_index );
            }
        }
    }
    if( parents[target] < 0 ) {
        return { segment };
    }
    std::vector<point> path;
    for( int i = target; i != source; i = parents[i] ) {
        path.push_back( position( i ) );
    }
    path.push_back( segment.begin );
    std::reverse( path.begin(), path.end() );
    std::vector<road_segment> result;
    point direction;
    for( std::size_t i = 1; i < path.size(); ++i ) {
        const point step = path[i] - path[i - 1];
        if( !result.empty() && step == direction ) {
            result.back().end = path[i];
        } else {
            result.push_back( { path[i - 1], path[i], segment.lanes } );
            direction = step;
        }
    }
    return result;
}

std::shared_ptr<const std::vector<road_segment>> contour_road( std::size_t id, int section,
        const road_segment &segment )
{
    static lru_cache<tripoint, std::shared_ptr<const std::vector<road_segment>>> cache;
    const tripoint key( static_cast<int>( id ), section, 0 );
    auto cached = cache.get( key, {} );
    if( cached ) {
        return cached;
    }
    cached = std::make_shared<const std::vector<road_segment>>( contour_road_section( segment ) );
    cache.insert( 16384, key, cached );
    return cached;
}

template<typename Visitor>
void visit_road_indices( point search_from, point search_to, const Visitor &visit )
{
    const transport_atlas &atlas = get_transport_atlas();
    const point lo = divide_xy_round_to_minus_infinity( search_from, bucket_width );
    const point hi = divide_xy_round_to_minus_infinity( search_to, bucket_width );
    if( ( hi.x - lo.x + 1 ) * ( hi.y - lo.y + 1 ) > 256 ) {
        for( std::size_t id = 0; id < atlas.segments.size(); ++id ) {
            visit( id );
        }
        return;
    }
    std::vector<std::size_t> relevant;
    for( int y = lo.y; y <= hi.y; ++y ) {
        for( int x = lo.x; x <= hi.x; ++x ) {
            const auto bucket = atlas.buckets.find( point( x, y ) );
            if( bucket != atlas.buckets.end() ) {
                relevant.insert( relevant.end(), bucket->second.begin(), bucket->second.end() );
            }
        }
    }
    std::sort( relevant.begin(), relevant.end() );
    relevant.erase( std::unique( relevant.begin(), relevant.end() ), relevant.end() );
    for( std::size_t index : relevant ) {
        visit( index );
    }
}

template<typename Visitor>
void visit_roads( point from, point to, const Visitor &visit, unsigned minimum_lanes = 0,
                  bool refine = true )
{
    const transport_atlas &atlas = get_transport_atlas();
    const bool contours = refine && elevation_active() &&
                          to.x - from.x <= 512 && to.y - from.y <= 512;
    const point margin( terrain_route_margin, terrain_route_margin );
    const point search_from = contours ? from - margin : from;
    const point search_to = contours ? to + margin : to;
    const auto intersects = [&from, &to]( const road_segment & segment ) {
        const point lo = segment.min();
        const point hi = segment.max();
        return lo.x <= to.x && lo.y <= to.y && hi.x >= from.x && hi.y >= from.y;
    };

    const auto visit_segment = [&]( std::size_t id ) {
        const road_segment &segment = atlas.segments[id];
        if( segment.lanes < minimum_lanes ) {
            return;
        }
        if( contours && segment.lanes < 4 ) {
            if( segment.min().x > search_to.x || segment.min().y > search_to.y ||
                segment.max().x < search_from.x || segment.max().y < search_from.y ) {
                return;
            }
            // Clip before planning: a local query must never refine the entire source route.
            const point delta = segment.end - segment.begin;
            double first = 0.0;
            double last = 1.0;
            for( int axis = 0; axis < 2; ++axis ) {
                const int start = axis == 0 ? segment.begin.x : segment.begin.y;
                const int step = axis == 0 ? delta.x : delta.y;
                const int low = axis == 0 ? search_from.x : search_from.y;
                const int high = axis == 0 ? search_to.x : search_to.y;
                if( step == 0 ) {
                    if( start < low || start > high ) {
                        return;
                    }
                } else {
                    const double a = static_cast<double>( low - start ) / step;
                    const double b = static_cast<double>( high - start ) / step;
                    first = std::max( first, std::min( a, b ) );
                    last = std::min( last, std::max( a, b ) );
                }
            }
            if( first > last ) {
                return;
            }
            const int sections = std::max( 1, ( std::max( std::abs( delta.x ),
                                                std::abs( delta.y ) ) + 31 ) / 32 );
            const int begin = std::max( 0, static_cast<int>( std::floor( first * sections ) ) - 1 );
            const int end = std::min( sections - 1,
                                      static_cast<int>( std::floor( last * sections ) ) + 1 );
            const auto at = [&]( int i ) {
                const double fraction = static_cast<double>( i ) / sections;
                return segment.begin + point( std::lround( delta.x * fraction ),
                                              std::lround( delta.y * fraction ) );
            };
            for( int i = begin; i <= end; ++i ) {
                const road_segment section{ at( i ), at( i + 1 ), segment.lanes };
                for( const road_segment &part : *contour_road( id, i, section ) ) {
                    if( intersects( part ) ) {
                        visit( part );
                    }
                }
            }
        } else if( intersects( segment ) ) {
            visit( segment );
        }
    };
    visit_road_indices( search_from, search_to, visit_segment );
}

template<typename Visitor>
void visit_all_roads( const Visitor &visit )
{
    const transport_atlas &atlas = get_transport_atlas();
    for( const road_segment &segment : atlas.segments ) {
        visit( segment );
    }
}

} // namespace

static std::vector<road_cell> road_network_impl( point_abs_omt origin, int width, int height,
        bool include_local_streets, unsigned minimum_mapped_lanes );

static std::vector<wide_route> highway_connection_routes( point_abs_omt origin, int width,
        int height,
        bool city_streets );

static bool is_viaduct_underpass( point_abs_omt tile, const oter_id &ground )
{
    if( !ground || ( ground->get_type_id() != oter_type_bridge &&
                     ground->get_type_id() != oter_type_road &&
                     ground->get_type_id() != oter_type_atlas_road_bridge ) ) {
        return false;
    }
    const oter_id &deck = overmap_buffer.ter_existing( tripoint_abs_omt( tile, 1 ) );
    return deck && deck->get_type_id() == oter_type_atlas_raised_bridge_deck &&
           raster( tile, 1, 1 ).front() == terrain::land;
}

template<typename Visitor>
static void visit_wide_routes( point_abs_omt origin, int width, int height, bool mapped,
                               bool arterials, bool use_placed_streets, const Visitor &visit,
                               bool connections = true )
{
    const point first = origin.raw();
    if( mapped ) {
        if( connections ) {
            for( const wide_route &route : highway_connection_routes( origin, width, height, arterials ) ) {
                visit( route );
            }
        }
        visit_roads( first, first + point( width - 1, height - 1 ), [&]( const road_segment & route ) {
            if( route.lanes >= 4 && route.begin != route.end ) {
                const point offset = point( SEEX, SEEY ) + highway_alignment( route );
                visit( wide_route{ route.begin * road_span + offset, route.end * road_span + offset,
                                   route.lanes, true } );
            }
        }, 4, false );
    }
    if( !arterials ) {
        return;
    }
    const std::vector<road_cell> streets = road_network_impl( origin, width, height, true, 4 );
    for( int row = 0; row < height; ++row ) {
        for( int column = 0; column < width; ++column ) {
            const road_cell &cell = streets[row * width + column];
            const point_abs_omt tile = origin + point( column, row );
            std::size_t links = cell.arterial_connections;
            bool underpass = false;
            if( use_placed_streets ) {
                const oter_id &terrain = overmap_buffer.ter_existing( tripoint_abs_omt( tile, 0 ) );
                if( terrain ) {
                    underpass = is_viaduct_underpass( tile, terrain );
                    const oter_type_str_id type = terrain->get_type_id();
                    if( type == oter_type_road ) {
                        links &= terrain->get_line();
                    } else if( type == oter_type_bridgehead_ground || type == oter_type_bridgehead_ramp ) {
                        std::size_t connected = 0;
                        for( const om_direction::type dir : om_direction::all ) {
                            if( !om_lines::has_segment( links, dir ) ) {
                                continue;
                            }
                            const oter_id &neighbor = overmap_buffer.ter_existing(
                                                          tripoint_abs_omt( tile + om_direction::displace( dir ), 0 ) );
                            if( !neighbor || neighbor->is_road() || neighbor->has_flag( oter_flags::bridge ) ||
                                is_avenue_flank( neighbor ) || neighbor == oter_atlas_highway_north_south ||
                                neighbor == oter_atlas_highway_east_west ) {
                                connected = om_lines::set_segment( connected, dir );
                            }
                        }
                        links = connected;
                    } else if( terrain != oter_atlas_highway_north_south &&
                               terrain != oter_atlas_highway_east_west &&
                               terrain != oter_atlas_avenue_flank_ns &&
                               terrain != oter_atlas_avenue_flank_ew &&
                               type != oter_type_atlas_road_bridge &&
                               type != oter_type_bridge ) {
                        links = 0;
                    }
                }
            }
            const point center = tile.raw() * road_span +
                                 point( SEEX, SEEY ) * 2;
            std::array<point, 4> edges;
            std::array<om_direction::type, 4> dirs{};
            int count = 0;
            for( const om_direction::type dir : om_direction::all ) {
                // A diagonal freeway's raster links can share an arm with the street below.
                // They are separate roads when the freeway is on the raised deck.
                if( om_lines::has_segment( links, dir ) &&
                    ( underpass || !om_lines::has_segment( cell.mapped_wide_connections, dir ) ) ) {
                    edges[count] = center + om_direction::displace( dir ).raw() * SEEX;
                    dirs[count] = dir;
                    ++count;
                }
            }
            const auto emit = [&]( point a, point b, bool sq_a, bool sq_b ) {
                if( b < a ) {
                    std::swap( a, b );
                    std::swap( sq_a, sq_b );
                }
                visit( wide_route{ a, b, 4, false, 0, false, cell.mapped_wide_connections != 0,
                                   false, sq_a, sq_b } );
            };
            // Join collinear opposite edge points across straight segments; keep L-corners
            // anchored through the tile center and finish dead ends with compact square curbs.
            if( count == 2 && ( edges[0].x == edges[1].x || edges[0].y == edges[1].y ) ) {
                emit( edges[0], edges[1], false, false );
            } else if( count == 1 && !use_placed_streets ) {
                emit( center, edges[0], false, false );
            } else if( count == 1 ) {
                const point step = om_direction::displace( dirs[0] ).raw();
                emit( center + step * 2, edges[0], true, false );
            } else {
                for( int i = 0; i < count; ++i ) {
                    emit( center, edges[i], false, false );
                }
            }
        }
    }
}

static double highway_tile_distance( const wide_route &route, const highway_stroke &stroke,
                                     point tile )
{
    const point low = tile * road_span;
    const point high = low + point( road_span, road_span );
    if( clip_highway_stroke( route, stroke, low, high ) ) {
        return 0.0;
    }
    const auto endpoint_distance = [low, high]( point endpoint ) {
        return std::hypot( endpoint.x - std::clamp( endpoint.x, low.x, high.x ),
                           endpoint.y - std::clamp( endpoint.y, low.y, high.y ) );
    };
    double distance = std::min( endpoint_distance( route.begin ), endpoint_distance( route.end ) );
    // Project the corners themselves: projecting the tile center can miss diagonal shoulders.
    for( const point &corner : {
             low, point( low.x, high.y ), point( high.x, low.y ), high
         } ) {
        const point offset = corner - route.begin;
        distance = std::min( distance, highway_distance( stroke, offset.x, offset.y ) );
    }
    return distance;
}

static std::vector<unsigned char> highway_footprint( point_abs_omt origin, int width, int height,
        bool mapped, bool arterials, bool controlled_only )
{
    std::vector<unsigned char> result( width * height );
    const point first = origin.raw();
    const point halo( wide_highway_halo, wide_highway_halo );
    visit_wide_routes( origin - halo, width + 2 * halo.x, height + 2 * halo.y, mapped, arterials, false,
    [&]( const wide_route & route ) {
        if( controlled_only && !route.controlled_access && !route.ramp && !route.auxiliary ) {
            return;
        }
        const highway_stroke stroke = make_highway_stroke( route );
        const int corridor = stroke.half_width + highway_shoulder;
        const int offset = ( corridor + SEEX - 1 ) / road_span + 1;
        const auto stamp = [&]( point sample ) {
            const point local = sample - first;
            for( int row = std::max( 0, local.y - offset );
                 row <= std::min( height - 1, local.y + offset ); ++row ) {
                for( int column = std::max( 0, local.x - offset );
                     column <= std::min( width - 1, local.x + offset ); ++column ) {
                    if( highway_tile_distance( route, stroke, first + point( column, row ) ) < corridor ) {
                        unsigned char &cell = result[row * width + column];
                        const unsigned eff_lanes = ( route.ramp || route.auxiliary ) ?
                                                   std::max<unsigned>( 3U, route.lanes ) : route.lanes;
                        const unsigned char footprint = static_cast<unsigned char>( eff_lanes * 2 + stroke.vertical );
                        cell = std::max( footprint, cell );
                    }
                }
            }
        };
        const point begin = divide_xy_round_to_minus_infinity( route.begin, road_span );
        const point end = divide_xy_round_to_minus_infinity( route.end, road_span );
        visit_road_raster( begin, end, first - point( offset, offset ),
                           first + point( width - 1 + offset, height - 1 + offset ),
        [&stamp]( point, point sample ) {
            stamp( sample );
        } );
    } );
    return result;
}

std::vector<unsigned char> wide_highway_footprint( point_abs_omt origin, int width, int height,
        bool mapped, bool arterials )
{
    return highway_footprint( origin, width, height, mapped, arterials, false );
}

static unsigned char highway_footprint_at( point_abs_omt tile, bool mapped, bool city_streets,
        bool controlled_only )
{
    constexpr int side = 64;
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), side ) * side;
    const tripoint key( bucket, ( mapped ? 1 : 0 ) | ( city_streets ? 2 : 0 ) |
                        ( controlled_only ? 4 : 0 ) );
    static lru_cache<tripoint, std::shared_ptr<const std::vector<unsigned char>>> cache;
    auto cells = cache.get( key, {} );
    if( !cells ) {
        cells = std::make_shared<const std::vector<unsigned char>>(
                    highway_footprint( point_abs_omt( bucket ), side, side, mapped, city_streets,
                                       controlled_only ) );
        cache.insert( 512, key, cells );
    }
    const point local = tile.raw() - bucket;
    return ( *cells )[local.y * side + local.x];
}

bool controlled_highway_at( point_abs_omt tile, bool city_streets )
{
    return highway_footprint_at( tile, true, city_streets, true ) != 0;
}

bool wide_highway_at( point_abs_omt tile, bool mapped, bool city_streets )
{
    return highway_footprint_at( tile, mapped, city_streets, false ) != 0;
}

bool highway_service_connection_at( point_abs_omt tile, bool city_streets )
{
    for( const highway_service_site &site : highway_services( tile - point( 2, 2 ), 5, 5,
            city_streets ) ) {
        for( const point_abs_omt &lot : site.lots ) {
            if( lot + site.facing == tile &&
                std::find( site.lots.begin(), site.lots.end(), tile ) == site.lots.end() ) {
                return true;
            }
        }
    }
    return false;
}

oter_id wide_highway_flank( bool north_south )
{
    return ( north_south ? oter_atlas_highway_north_south : oter_atlas_highway_east_west ).id();
}

namespace
{
struct wide_bridge_span {
    bool overpass = false;
    bool follow_terrain = false;
    bool has_low_ramp = true;
    bool has_high_ramp = true;
    double clearance = 5.0;
    std::vector<wide_route> connections;
    std::vector<highway_service_site> service_sites;
    std::vector<highway_ramp_outlet> ramp_outlets;
    double east = 1;
    double south = 0;
    double low = 0;
    double high = 0;
    double across_low = 0;
    double across_high = 0;
    double low_height = 0;
    double high_height = 0;
    double deck_height = 0;
    double low_approach = road_span;
    double high_approach = road_span;

    bool carries( const wide_route &route ) const {
        const highway_stroke stroke = make_highway_stroke( route );
        if( !overpass ) {
            const double s0 = station( route.begin );
            const double s1 = station( route.end );
            const double r_lo = std::min( s0, s1 );
            const double r_hi = std::max( s0, s1 );
            const double s_lo = low - ( has_low_ramp ? low_approach : 0.0 );
            const double s_hi = high + ( has_high_ramp ? high_approach : 0.0 );
            return std::abs( stroke.east * east + stroke.south * south ) > 0.995 &&
                   std::abs( across( route.begin ) - ( across_low + across_high ) / 2.0 ) < 2.0 &&
                   r_hi >= s_lo - 2.0 && r_lo <= s_hi + 2.0;
        }
        if( route.ramp || ( follow_terrain && !route.controlled_access ) ) {
            return false;
        }
        const double alignment = std::abs( stroke.east * east + stroke.south * south );
        const point offset = at( ( low + high ) / 2 ) - route.begin;
        const double along_route = offset.x * stroke.east + offset.y * stroke.south;
        const double reach = ( high - low ) / 2.0 + std::max( low_approach, high_approach ) + road_span;
        return alignment > 0.995 &&
               along_route >= -reach && along_route <= stroke.length + reach &&
               std::abs( offset.y * stroke.east - offset.x * stroke.south ) < stroke.half_width;
    }

    double across( point p ) const {
        return p.y * east - p.x * south;
    }

    double ramp_distance( point p ) const {
        const double along = station( p );
        const double d_low = has_low_ramp ? ( along - low ) :
                             ( along >= low ? std::max( 4.0, along - low ) : -1.0 );
        const double d_high = has_high_ramp ? ( high - along ) :
                              ( along <= high ? std::max( 4.0, high - along ) : -1.0 );
        const double longitudinal = std::min( d_low, d_high );
        return longitudinal;
    }

    double station( point p ) const {
        return p.x * east + p.y * south;
    }

    point at( double along ) const {
        const double across = ( across_low + across_high ) / 2;
        return point( std::lround( along * east - across * south ),
                      std::lround( along * south + across * east ) );
    }

    double deck_at( double along ) const {
        if( !overpass ) {
            return deck_height;
        }
        if( follow_terrain ) {
            return surface_elevation( point_abs_ms( at( std::clamp( along, low, high ) ) ) ) + clearance;
        }
        const double fraction = std::clamp( ( along - low ) / std::max( 1.0, high - low ), 0.0, 1.0 );
        return std::max( deck_height, low_height + fraction * ( high_height - low_height ) );
    }

    double height_at( point p, double ground ) const {
        const auto smooth = []( double t ) {
            const double c = std::clamp( t, 0.0, 1.0 );
            return c * c * ( 3.0 - 2.0 * c );
        };
        const double along = station( p );
        if( follow_terrain ) {
            double height = ground + clearance;
            if( has_low_ramp && low_approach > 0.0 && along < low ) {
                const double fraction = smooth( ( along - low + low_approach ) / low_approach );
                height = ground + fraction * clearance;
            } else if( has_high_ramp && high_approach > 0.0 && along > high ) {
                const double fraction = smooth( ( high + high_approach - along ) / high_approach );
                height = ground + fraction * clearance;
            }
            return height;
        }
        double height = deck_at( along );
        if( has_low_ramp && low_approach > 0.0 && along < low ) {
            const double fraction = smooth( ( along - low + low_approach ) / low_approach );
            height = ground + fraction * ( deck_at( low ) - ground );
        } else if( has_high_ramp && high_approach > 0.0 && along > high ) {
            const double fraction = smooth( ( high + high_approach - along ) / high_approach );
            height = ground + fraction * ( deck_at( high ) - ground );
        }
        return height;
    }

    bool contains( point p, double margin = 0 ) const {
        if( high < low ) {
            return false;
        }
        const double along = station( p );
        const double normal = across( p );
        // Include half-tile offset tolerance (<= 0.71) so diagonal outer guardrails
        // tested at tile center match the span consistently with project_to_corridor.
        const double side_margin = 0.75;
        const double ext_low = has_low_ramp ? low_approach : 0.0;
        const double ext_high = has_high_ramp ? high_approach : 0.0;
        return along >= low - ext_low - margin && along <= high + ext_high + margin &&
               normal >= across_low - side_margin - margin &&
               normal <= across_high + side_margin + margin;
    }
};

terrain atlas_terrain_at( point_abs_omt tile )
{
    constexpr int chunk_side = 64;
    const point chunk_origin = divide_xy_round_to_minus_infinity( tile.raw(), chunk_side ) * chunk_side;
    using chunk_owner = std::shared_ptr<const std::vector<terrain>>;
    static lru_cache<point, chunk_owner> cache;
    chunk_owner grid = cache.get( chunk_origin, {} );
    if( !grid ) {
        grid = std::make_shared<const std::vector<terrain>>(
                   raster( point_abs_omt( chunk_origin ), chunk_side, chunk_side ) );
        cache.insert( 256, chunk_origin, grid );
    }
    const point local = tile.raw() - chunk_origin;
    return ( *grid )[local.y * chunk_side + local.x];
}

bool atlas_shore_wet_at( point sample )
{
    const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( sample ) );
    if( atlas_terrain_at( tile ) != terrain::land ) {
        return true;
    }
    struct shore_entry {
        bool near_water = false;
        std::array<terrain, road_span *road_span> kinds{};
    };
    using shore_owner = std::shared_ptr<const shore_entry>;
    static lru_cache<point_abs_omt, shore_owner> cache;
    shore_owner entry = cache.get( tile, {} );
    if( !entry ) {
        auto created = std::make_shared<shore_entry>();
        created->near_water = shoreline_water_tiles( tile, created->kinds );
        cache.insert( 2048, tile, created );
        entry = std::move( created );
    }
    if( !entry->near_water ) {
        return false;
    }
    const point local = sample - project_to<coords::ms>( tile ).raw();
    if( local.x < 0 || local.y < 0 || local.x >= road_span || local.y >= road_span ) {
        return false;
    }
    return entry->kinds[local.y * road_span + local.x] != terrain::land;
}

template<typename WetTileFn>
bool span_cross_section_wet( point p, double east, double south, double half_width,
                             bool check_shore, const WetTileFn &wet_tile )
{
    for( std::int64_t offset = 0; static_cast<double>( offset ) <= 2.0 * half_width; offset += 2 ) {
        const double across = static_cast<double>( offset ) - half_width;
        const point sample = p + point( std::lround( -across * south ),
                                        std::lround( across * east ) );
        if( wet_tile( sample, check_shore ) ) {
            return true;
        }
    }
    return false;
}

wide_route mapped_route_from_segment( const road_segment &road )
{
    const point offset = point( SEEX, SEEY ) +
                         ( road.lanes >= 4 ? highway_alignment( road ) : point::zero );
    return wide_route{ road.begin *road_span + offset, road.end *road_span + offset,
                       road.lanes, road.lanes >= 4, road.lanes < 4 ? 8 : 0 };
}

struct oriented_mapped_segment {
    std::size_t seg_id = 0;
    wide_route route;
    highway_stroke stroke;
    double dir_east = 1.0;
    double dir_south = 0.0;
    double half_width = 0.0;
    point p_lo;
    point p_hi;
    point omt_lo;
    point omt_hi;
    double st_lo = 0.0;
    double st_hi = 0.0;
};

oriented_mapped_segment make_oriented_mapped_segment( std::size_t seg_id, const road_segment &road )
{
    oriented_mapped_segment os;
    os.seg_id = seg_id;
    os.route = mapped_route_from_segment( road );
    os.stroke = make_highway_stroke( os.route );
    os.dir_east = os.stroke.east;
    os.dir_south = os.stroke.south;
    if( std::abs( os.dir_east ) >= std::abs( os.dir_south ) ? os.dir_east < 0.0 : os.dir_south < 0.0 ) {
        os.dir_east = -os.dir_east;
        os.dir_south = -os.dir_south;
    }
    os.half_width = os.stroke.half_width + highway_shoulder;
    os.p_lo = os.route.begin;
    os.p_hi = os.route.end;
    os.omt_lo = road.begin;
    os.omt_hi = road.end;
    os.st_lo = os.p_lo.x * os.dir_east + os.p_lo.y * os.dir_south;
    os.st_hi = os.p_hi.x * os.dir_east + os.p_hi.y * os.dir_south;
    if( os.st_hi < os.st_lo ) {
        std::swap( os.p_lo, os.p_hi );
        std::swap( os.omt_lo, os.omt_hi );
        std::swap( os.st_lo, os.st_hi );
    }
    return os;
}

struct bridge_cross_junction {
    double lo;
    double hi;
    bool local;
};

template<typename OnLand>
void append_cross_junction( std::vector<bridge_cross_junction> &out, const wide_bridge_span &span,
                            const wide_route &jr, const highway_stroke &other, bool is_local,
                            const OnLand &on_land )
{
    if( std::abs( other.east * span.east + other.south * span.south ) >= 0.7 ) {
        return;
    }
    const double j_ac_lo = std::min( span.across( jr.begin ), span.across( jr.end ) ) -
                           other.half_width - highway_shoulder;
    const double j_ac_hi = std::max( span.across( jr.begin ), span.across( jr.end ) ) +
                           other.half_width + highway_shoulder;
    if( j_ac_hi < span.across_low || j_ac_lo > span.across_high ||
        ( !on_land( jr.begin ) && !on_land( jr.end ) ) ) {
        return;
    }
    const double s0 = span.station( jr.begin );
    const double s1 = span.station( jr.end );
    const double pad = other.half_width + highway_shoulder + 2.0;
    out.push_back( { std::min( s0, s1 ) - pad, std::max( s0, s1 ) + pad, is_local } );
}

void append_procedural_junction_roads( point_abs_omt origin, int width, int height,
                                       const std::vector<road_cell> &roads,
                                       std::vector<wide_route> &junction_roads,
                                       std::vector<bool> &junction_is_local )
{
    for( int y = 1; y < height - 1; ++y ) {
        for( int x = 1; x < width - 1; ++x ) {
            const road_cell &cell = roads[y * width + x];
            for( const om_direction::type dir : {
                     om_direction::type::east, om_direction::type::south
                 } ) {
                if( !om_lines::has_segment( cell.street_connections, dir ) ) {
                    continue;
                }
                const point next = point( x, y ) + om_direction::displace( dir ).raw();
                const road_cell &ncell = roads[next.y * width + next.x];
                const bool arterial = om_lines::has_segment( cell.arterial_connections, dir ) &&
                                      om_lines::has_segment( ncell.arterial_connections,
                                              om_direction::opposite( dir ) );
                const point center = ( origin.raw() + point( x, y ) ) * road_span +
                                     point( SEEX, SEEY ) * ( arterial ? 2 : 1 );
                const point step = om_direction::displace( dir ).raw() * road_span;
                junction_roads.push_back( { center, center + step,
                                            arterial ? 4U : 2U, false, arterial ? 0 : 8 } );
                junction_is_local.push_back( !arterial );
            }
        }
    }
}

bool bridge_portal_junction_blocked( const std::vector<bridge_cross_junction> &cross_juncs,
                                     double along, bool low_end, bool include_local )
{
    const double portal_dir = low_end ? 1.0 : -1.0;
    for( const double probe_s : {
             along, along + portal_dir * 4.0, along + portal_dir * 12.0
         } ) {
        for( const bridge_cross_junction &cj : cross_juncs ) {
            if( !include_local && cj.local ) {
                continue;
            }
            if( probe_s >= cj.lo - 6.0 && probe_s <= cj.hi + 6.0 ) {
                return true;
            }
        }
    }
    return false;
}

template<typename WetFn>
bool bridge_portal_clear( const wide_bridge_span &span,
                          const std::vector<bridge_cross_junction> &cross_juncs,
                          double half_width, double along, bool low_end, bool include_local,
                          const WetFn &wet )
{
    const double portal_dir = low_end ? 1.0 : -1.0;
    for( const double probe_s : {
             along, along + portal_dir * 4.0
         } ) {
        if( wet( span.at( probe_s ), span.east, span.south, half_width, true ) ) {
            return false;
        }
    }
    return !bridge_portal_junction_blocked( cross_juncs, along, low_end, include_local );
}

double bridge_min_safe_run( const wide_bridge_span &span, double portal )
{
    constexpr double max_delayed_approach_grade = 0.25;
    const double g = surface_elevation( point_abs_ms( span.at( portal ) ) );
    const double rise = std::max( 0.0, span.deck_height - g );
    return std::max<double>( road_span, 1.5 * rise / max_delayed_approach_grade );
}

bool bridge_crowds_major( const wide_bridge_span &span,
                          const std::vector<bridge_cross_junction> &cross_juncs,
                          double portal, bool low_end )
{
    const double mr = bridge_min_safe_run( span, portal );
    return std::any_of( cross_juncs.begin(), cross_juncs.end(),
    [&]( const bridge_cross_junction & cj ) {
        if( cj.local ) {
            return false;
        }
        return low_end ? ( cj.hi <= portal && portal - cj.hi < mr ) :
               ( cj.lo >= portal && cj.lo - portal < mr );
    } );
}

template<typename WetFn>
bool push_portal_onto_bank( wide_bridge_span &span,
                            const std::vector<bridge_cross_junction> &cross_juncs,
                            double half_width, bool low_end, double min_station, double max_station,
                            const WetFn &wet )
{
    double &portal = low_end ? span.low : span.high;
    const double step_delta = low_end ? -6.0 : 6.0;
    for( int step = 0; step < 64 && !bridge_portal_clear( span, cross_juncs, half_width,
            portal, low_end, false, wet ); ++step ) {
        const double next = portal + step_delta;
        if( low_end ? ( next < min_station ) : ( next > max_station ) ) {
            break;
        }
        portal = next;
    }
    return bridge_portal_clear( span, cross_juncs, half_width, portal, low_end, false, wet );
}

template<typename WetFn>
void refine_bridge_portal( wide_bridge_span &span,
                           const std::vector<bridge_cross_junction> &cross_juncs,
                           double half_width, bool low_end, bool mapped,
                           double min_station, double max_station, const WetFn &wet )
{
    double &portal = low_end ? span.low : span.high;
    const double step_delta = low_end ? -6.0 : 6.0;
    if( bridge_crowds_major( span, cross_juncs, portal, low_end ) ) {
        double cand = portal;
        for( int step = 0; step < 16; ++step ) {
            cand += step_delta;
            if( low_end ? ( cand < min_station ) : ( cand > max_station ) ) {
                break;
            }
            const double span_len = low_end ? ( span.high - cand ) : ( cand - span.low );
            if( !wet( span.at( cand ), span.east, span.south, half_width, true ) &&
                bridge_portal_clear( span, cross_juncs, half_width, cand, low_end, false, wet ) &&
                !bridge_crowds_major( span, cross_juncs, cand, low_end ) &&
                ( mapped || span_len <= 40 * road_span ) ) {
                portal = cand;
                break;
            }
        }
    }
    const double setback_cand = portal + ( low_end ? -12.0 : 12.0 );
    if( ( low_end ? ( setback_cand >= min_station ) : ( setback_cand <= max_station ) ) &&
        bridge_portal_clear( span, cross_juncs, half_width, setback_cand, low_end, true, wet ) &&
        !wet( span.at( setback_cand ), span.east, span.south, half_width, true ) ) {
        const double mr = bridge_min_safe_run( span, setback_cand );
        const bool ok = std::none_of( cross_juncs.begin(), cross_juncs.end(),
        [&]( const bridge_cross_junction & cj ) {
            const double cur_gap = low_end ? ( portal - cj.hi ) : ( cj.lo - portal );
            const double next_gap = low_end ? ( setback_cand - cj.hi ) : ( cj.lo - setback_cand );
            return cur_gap >= mr && next_gap < mr;
        } );
        if( ok ) {
            portal = setback_cand;
        }
    }
}

void compute_bridge_approach( wide_bridge_span &span,
                              const std::vector<bridge_cross_junction> &cross_juncs,
                              bool low_end )
{
    double &approach = low_end ? span.low_approach : span.high_approach;
    double &end_height = low_end ? span.low_height : span.high_height;
    const double portal = low_end ? span.low : span.high;
    const double sign = low_end ? -1.0 : 1.0;
    for( int pass = 0; pass < 3; ++pass ) {
        end_height = surface_elevation( point_abs_ms( span.at( portal + sign * approach ) ) );
        approach = std::max( approach, 1.5 * std::abs( span.deck_height - end_height ) / 0.08 );
    }
    const double mr = bridge_min_safe_run( span, portal );
    for( const bridge_cross_junction &cj : cross_juncs ) {
        if( low_end ? ( cj.hi <= portal ) : ( cj.lo >= portal ) ) {
            const double gap = low_end ? ( portal - cj.hi ) : ( cj.lo - portal );
            if( ( !cj.local && gap >= 8.0 ) || ( cj.local && gap >= mr ) ) {
                approach = std::min( approach, gap );
            }
        }
    }
}

void add_unique_bridge_span( std::vector<wide_bridge_span> &result, wide_bridge_span &&span )
{
    if( std::none_of( result.begin(), result.end(), [&]( const wide_bridge_span & other ) {
    return std::abs( other.low - span.low ) < 1.0 &&
               std::abs( other.high - span.high ) < 1.0 &&
               std::abs( other.across_low - span.across_low ) < 1.0 &&
               std::abs( other.east - span.east ) < 0.001 &&
               std::abs( other.south - span.south ) < 0.001;
    } ) ) {
        result.push_back( std::move( span ) );
    }
}

bool bridge_span_overlaps_window( const wide_bridge_span &span, point ms_min, point ms_max )
{
    const double ext_lo = span.low - ( span.has_low_ramp ? span.low_approach : 0.0 );
    const double ext_hi = span.high + ( span.has_high_ramp ? span.high_approach : 0.0 );
    double min_x = std::numeric_limits<double>::max();
    double max_x = std::numeric_limits<double>::lowest();
    double min_y = std::numeric_limits<double>::max();
    double max_y = std::numeric_limits<double>::lowest();
    for( const double al : {
             ext_lo, ext_hi
         } ) {
        for( const double ac : {
                 span.across_low, span.across_high
             } ) {
            const double x = span.east * al - span.south * ac;
            const double y = span.south * al + span.east * ac;
            min_x = std::min( min_x, x );
            max_x = std::max( max_x, x );
            min_y = std::min( min_y, y );
            max_y = std::max( max_y, y );
        }
    }
    return max_x >= ms_min.x - road_span && min_x <= ms_max.x + road_span &&
           max_y >= ms_min.y - road_span && min_y <= ms_max.y + road_span;
}

bool has_collinear_atlas_neighbor( const transport_atlas &atlas, std::size_t seg_id,
                                   point vertex, double out_east, double out_south,
                                   unsigned lanes )
{
    const auto it = atlas.endpoint_segments.find( vertex );
    if( it == atlas.endpoint_segments.end() ) {
        return false;
    }
    for( std::size_t other_id : it->second ) {
        if( other_id == seg_id ) {
            continue;
        }
        const road_segment &other = atlas.segments[other_id];
        if( other.lanes != lanes ) {
            continue;
        }
        const point far_end = other.begin == vertex ? other.end : other.begin;
        const point delta = far_end - vertex;
        const double len = std::hypot( delta.x, delta.y );
        if( len >= 1.0 && ( delta.x * out_east + delta.y * out_south ) / len > 0.995 ) {
            return true;
        }
    }
    return false;
}

struct mapped_water_component {
    std::vector<std::size_t> segment_ids;
    std::vector<wide_bridge_span> spans;
};

using mapped_water_component_owner = std::shared_ptr<const mapped_water_component>;

mapped_water_component_owner resolve_mapped_water_component( std::size_t seed_seg, bool arterials )
{
    static lru_cache<std::uint64_t, mapped_water_component_owner> cache;
    const auto make_key = [arterials]( std::size_t seg_id ) {
        return ( static_cast<std::uint64_t>( seg_id ) << 1 ) | ( arterials ? 1ULL : 0ULL );
    };
    if( const mapped_water_component_owner found = cache.get( make_key( seed_seg ), {} ) ) {
        return found;
    }

    const transport_atlas &atlas = get_transport_atlas();
    const auto global_wet_tile = []( point sample, bool check_shore ) {
        if( check_shore ) {
            return atlas_shore_wet_at( sample );
        }
        return atlas_terrain_at( project_to<coords::omt>( point_abs_ms( sample ) ) ) != terrain::land;
    };
    const auto global_wet = [&global_wet_tile]( point p, double east, double south, double half_width,
    bool check_shore ) {
        return span_cross_section_wet( p, east, south, half_width, check_shore, global_wet_tile );
    };

    struct analyzed_segment {
        oriented_mapped_segment os;
        std::vector<point> samples;
        std::vector<std::pair<std::size_t, std::size_t>> wet_intervals;
        bool wet_begin = false;
        bool wet_end = false;
        bool shore_near_begin = false;
        bool shore_near_end = false;
    };
    const auto analyze_seg = [&]( std::size_t seg_id ) {
        analyzed_segment res;
        res.os = make_oriented_mapped_segment( seg_id, atlas.segments[seg_id] );
        if( res.os.stroke.length < 1.0 ) {
            return res;
        }
        res.samples.push_back( res.os.p_lo );
        for( std::int64_t offset = 6; static_cast<double>( offset ) < res.os.stroke.length; offset += 6 ) {
            const double t = static_cast<double>( offset );
            res.samples.push_back( res.os.p_lo + point( std::lround( t * res.os.dir_east ),
                                   std::lround( t * res.os.dir_south ) ) );
        }
        res.samples.push_back( res.os.p_hi );
        for( std::size_t i = 0; i < res.samples.size(); ) {
            if( !global_wet( res.samples[i], res.os.dir_east, res.os.dir_south, res.os.half_width, false ) ) {
                ++i;
                continue;
            }
            const std::size_t first = i;
            while( i < res.samples.size() &&
                   global_wet( res.samples[i], res.os.dir_east, res.os.dir_south, res.os.half_width, false ) ) {
                ++i;
            }
            res.wet_intervals.emplace_back( first, i );
        }
        if( !res.wet_intervals.empty() ) {
            res.wet_begin = res.wet_intervals.front().first == 0;
            res.wet_end = res.wet_intervals.back().second == res.samples.size();
            res.shore_near_begin = res.wet_intervals.front().first <= 4 &&
                                   global_wet( res.os.p_lo, res.os.dir_east, res.os.dir_south,
                                               res.os.half_width, true );
            res.shore_near_end = ( res.samples.size() - res.wet_intervals.back().second ) <= 4 &&
                                 global_wet( res.os.p_hi, res.os.dir_east, res.os.dir_south,
                                             res.os.half_width, true );
        }
        return res;
    };

    const road_segment &seed_raw = atlas.segments[seed_seg];
    const bool want_wide = seed_raw.lanes >= 4;
    const point seed_mid = ( seed_raw.begin + seed_raw.end ) / 2;
    std::vector<std::size_t> comp_segs;
    std::unordered_map<std::size_t, analyzed_segment> analyzed;
    std::queue<std::size_t> pending;
    std::unordered_set<std::size_t> seen{ seed_seg };
    pending.push( seed_seg );
    while( !pending.empty() ) {
        const std::size_t cur_id = pending.front();
        pending.pop();
        comp_segs.push_back( cur_id );
        analyzed_segment a = analyze_seg( cur_id );
        const bool lo_expand = a.wet_begin || a.shore_near_begin;
        const bool hi_expand = a.wet_end || a.shore_near_end;
        const point lo_v = a.os.omt_lo;
        const point hi_v = a.os.omt_hi;
        analyzed.emplace( cur_id, std::move( a ) );
        const auto enqueue_vertex = [&]( point vertex ) {
            const auto ep_it = atlas.endpoint_segments.find( vertex );
            if( ep_it == atlas.endpoint_segments.end() ) {
                return;
            }
            for( std::size_t other_id : ep_it->second ) {
                if( seen.size() >= 256 || seen.count( other_id ) ) {
                    continue;
                }
                const road_segment &other = atlas.segments[other_id];
                if( ( other.lanes >= 4 ) != want_wide ) {
                    continue;
                }
                const point mid = ( other.begin + other.end ) / 2;
                if( std::max( std::abs( mid.x - seed_mid.x ), std::abs( mid.y - seed_mid.y ) ) > 1024 ) {
                    continue;
                }
                seen.insert( other_id );
                pending.push( other_id );
            }
        };
        if( lo_expand ) {
            enqueue_vertex( lo_v );
        }
        if( hi_expand ) {
            enqueue_vertex( hi_v );
        }
    }
    std::sort( comp_segs.begin(), comp_segs.end() );

    std::unordered_map<point, int> vertex_comp_deg;
    for( std::size_t id : comp_segs ) {
        const analyzed_segment &a = analyzed.at( id );
        ++vertex_comp_deg[a.os.omt_lo];
        if( a.os.omt_hi != a.os.omt_lo ) {
            ++vertex_comp_deg[a.os.omt_hi];
        }
    }

    const auto portal_cross_junctions = [&]( const wide_bridge_span & span,
    const oriented_mapped_segment & os, double along ) {
        std::vector<bridge_cross_junction> result;
        const point center_ms = span.at( along );
        const point_abs_omt center_omt = project_to<coords::omt>( point_abs_ms( center_ms ) );
        const point box_from = center_omt.raw() - point( 28, 28 );
        const point box_to = center_omt.raw() + point( 28, 28 );
        std::vector<wide_route> j_roads;
        std::vector<bool> j_local;
        const auto is_highway_elbow = [&]( const road_segment & other, point vertex ) {
            if( ( other.begin != vertex && other.end != vertex ) ||
                ( ( other.lanes >= 4 ) != ( os.route.lanes >= 4 ) ) ) {
                return false;
            }
            const auto ep_it = atlas.endpoint_segments.find( vertex );
            if( ep_it == atlas.endpoint_segments.end() ) {
                return false;
            }
            int same_deg = 0;
            for( std::size_t adj_id : ep_it->second ) {
                if( ( atlas.segments[adj_id].lanes >= 4 ) == ( os.route.lanes >= 4 ) ) {
                    ++same_deg;
                }
            }
            return same_deg == 2;
        };
        visit_road_indices( box_from, box_to, [&]( std::size_t j_id ) {
            if( j_id == os.seg_id ) {
                return;
            }
            const road_segment &road = atlas.segments[j_id];
            const point lo = road.min();
            const point hi = road.max();
            if( lo.x > box_to.x || lo.y > box_to.y || hi.x < box_from.x || hi.y < box_from.y ) {
                return;
            }
            if( is_highway_elbow( road, os.omt_lo ) || is_highway_elbow( road, os.omt_hi ) ) {
                return;
            }
            j_roads.push_back( mapped_route_from_segment( road ) );
            j_local.push_back( road.lanes < 4 );
        } );
        if( arterials && in_urban_footprint( center_omt, 32 ) ) {
            const point_abs_omt local_origin( box_from );
            constexpr int jside = 57;
            const auto roads = road_network_impl( local_origin, jside, jside, true, 4 );
            append_procedural_junction_roads( local_origin, jside, jside, roads, j_roads, j_local );
        }
        const auto on_land = []( point p ) {
            return atlas_terrain_at( project_to<coords::omt>( point_abs_ms( p ) ) ) == terrain::land;
        };
        for( std::size_t idx = 0; idx < j_roads.size(); ++idx ) {
            const wide_route &jr = j_roads[idx];
            append_cross_junction( result, span, jr, make_highway_stroke( jr ), j_local[idx], on_land );
        }
        return result;
    };

    struct comp_candidate {
        std::size_t seg_id = 0;
        wide_bridge_span span;
        point omt_lo;
        point omt_hi;
        double st_lo = 0.0;
        double st_hi = 0.0;
        bool collinear_lo = false;
        bool collinear_hi = false;
        std::vector<bridge_cross_junction> cross_juncs;
        bool drop = false;
    };
    std::vector<comp_candidate> cands;
    for( std::size_t seg_id : comp_segs ) {
        const analyzed_segment &a = analyzed.at( seg_id );
        const oriented_mapped_segment &os = a.os;
        if( os.stroke.length < 1.0 ) {
            continue;
        }
        const bool lo_has_nbr = vertex_comp_deg[os.omt_lo] > 1;
        const bool hi_has_nbr = vertex_comp_deg[os.omt_hi] > 1;
        const bool collinear_lo = has_collinear_atlas_neighbor(
                                      atlas, seg_id, os.omt_lo, -os.dir_east, -os.dir_south, os.route.lanes );
        const bool collinear_hi = has_collinear_atlas_neighbor(
                                      atlas, seg_id, os.omt_hi, os.dir_east, os.dir_south, os.route.lanes );
        const double miter_pad = os.half_width;
        for( const auto &iv : a.wet_intervals ) {
            const std::size_t first = iv.first;
            const std::size_t end = iv.second;
            const bool has_low_ramp = first > 0;
            const bool has_high_ramp = end < a.samples.size();
            if( ( !has_low_ramp && !lo_has_nbr ) || ( !has_high_ramp && !hi_has_nbr ) ) {
                continue;
            }
            comp_candidate cand;
            cand.seg_id = seg_id;
            cand.omt_lo = os.omt_lo;
            cand.omt_hi = os.omt_hi;
            cand.st_lo = os.st_lo;
            cand.st_hi = os.st_hi;
            cand.collinear_lo = collinear_lo;
            cand.collinear_hi = collinear_hi;
            cand.span.east = os.dir_east;
            cand.span.south = os.dir_south;
            cand.span.has_low_ramp = has_low_ramp;
            cand.span.has_high_ramp = has_high_ramp;
            cand.span.low = has_low_ramp ? cand.span.station( a.samples[first - 1] ) : ( os.st_lo - miter_pad );
            cand.span.high = has_high_ramp ? cand.span.station( a.samples[end] ) : ( os.st_hi + miter_pad );
            if( !has_low_ramp ) {
                cand.span.low_approach = 0.0;
            }
            if( !has_high_ramp ) {
                cand.span.high_approach = 0.0;
            }
            const double center = cand.span.across( os.p_lo );
            cand.span.across_low = center - os.half_width;
            cand.span.across_high = center + os.half_width;

            auto merge_juncs = [&]( double portal ) {
                std::vector<bridge_cross_junction> local_j = portal_cross_junctions( cand.span, os, portal );
                cand.cross_juncs.insert( cand.cross_juncs.end(), local_j.begin(), local_j.end() );
            };
            if( has_low_ramp ) {
                merge_juncs( cand.span.low );
            }
            if( has_high_ramp ) {
                merge_juncs( cand.span.high );
            }

            const double low_floor = collinear_lo ? std::numeric_limits<double>::lowest() : os.st_lo;
            const double high_ceil = collinear_hi ? std::numeric_limits<double>::max() : os.st_hi;
            if( has_low_ramp &&
                !push_portal_onto_bank( cand.span, cand.cross_juncs, os.half_width, true,
                                        low_floor, cand.span.high, global_wet ) &&
                ( bridge_portal_junction_blocked( cand.cross_juncs, cand.span.low, true, false ) ||
                  global_wet( cand.span.at( os.st_lo ), cand.span.east, cand.span.south,
                              os.half_width, false ) ) ) {
                continue;
            }
            if( has_high_ramp &&
                !push_portal_onto_bank( cand.span, cand.cross_juncs, os.half_width, false,
                                        cand.span.low, high_ceil, global_wet ) &&
                ( bridge_portal_junction_blocked( cand.cross_juncs, cand.span.high, false, false ) ||
                  global_wet( cand.span.at( os.st_hi ), cand.span.east, cand.span.south,
                              os.half_width, false ) ) ) {
                continue;
            }
            cands.push_back( std::move( cand ) );
        }
    }

    // Iteratively drop spans whose unramped water end is no longer joined to another surviving span.
    bool pruned = false;
    do {
        pruned = false;
        const auto touches_vertex = [&]( std::size_t idx, point vertex ) {
            const comp_candidate &other = cands[idx];
            return ( !other.span.has_low_ramp && other.omt_lo == vertex ) ||
                   ( !other.span.has_high_ramp && other.omt_hi == vertex );
        };
        for( std::size_t i = 0; i < cands.size(); ++i ) {
            if( cands[i].drop ) {
                continue;
            }
            auto has_partner = [&]( point vertex ) {
                for( std::size_t j = 0; j < cands.size(); ++j ) {
                    if( j != i && !cands[j].drop && touches_vertex( j, vertex ) ) {
                        return true;
                    }
                }
                return false;
            };
            if( ( !cands[i].span.has_low_ramp && !has_partner( cands[i].omt_lo ) ) ||
                ( !cands[i].span.has_high_ramp && !has_partner( cands[i].omt_hi ) ) ) {
                cands[i].drop = true;
                pruned = true;
            }
        }
    } while( pruned );

    // Group surviving spans across shared unramped water joints and require >= 2 grounded ramps.
    auto result = std::make_shared<mapped_water_component>();
    result->segment_ids = std::move( comp_segs );
    std::vector<bool> grouped( cands.size(), false );
    for( std::size_t i = 0; i < cands.size(); ++i ) {
        if( cands[i].drop || grouped[i] ) {
            continue;
        }
        std::vector<std::size_t> group;
        std::queue<std::size_t> q;
        q.push( i );
        grouped[i] = true;
        int ramp_count = 0;
        while( !q.empty() ) {
            const std::size_t cur = q.front();
            q.pop();
            group.push_back( cur );
            ramp_count += ( cands[cur].span.has_low_ramp ? 1 : 0 ) +
                          ( cands[cur].span.has_high_ramp ? 1 : 0 );
            const auto link_at = [&]( point vertex ) {
                for( std::size_t j = 0; j < cands.size(); ++j ) {
                    if( !cands[j].drop && !grouped[j] &&
                        ( ( !cands[j].span.has_low_ramp && cands[j].omt_lo == vertex ) ||
                          ( !cands[j].span.has_high_ramp && cands[j].omt_hi == vertex ) ) ) {
                        grouped[j] = true;
                        q.push( j );
                    }
                }
            };
            if( !cands[cur].span.has_low_ramp ) {
                link_at( cands[cur].omt_lo );
            }
            if( !cands[cur].span.has_high_ramp ) {
                link_at( cands[cur].omt_hi );
            }
        }
        if( ramp_count < 2 ) {
            continue;
        }

        const auto compute_group_deck_height = [&]() {
            double deck = std::numeric_limits<double>::lowest();
            for( std::size_t idx : group ) {
                const wide_bridge_span &sp = cands[idx].span;
                if( sp.has_low_ramp ) {
                    deck = std::max( deck, surface_elevation( point_abs_ms( sp.at( sp.low ) ) ) );
                }
                if( sp.has_high_ramp ) {
                    deck = std::max( deck, surface_elevation( point_abs_ms( sp.at( sp.high ) ) ) );
                }
                const double t_lo = std::max( sp.low, cands[idx].st_lo );
                const double t_hi = std::min( sp.high, cands[idx].st_hi );
                for( std::int64_t offset = 0; t_lo + static_cast<double>( offset ) <= t_hi; offset += 6 ) {
                    const double t = t_lo + static_cast<double>( offset );
                    if( const auto level = generated_water_surface( point_abs_ms( sp.at( t ) ) ) ) {
                        deck = std::max( deck, level->metres + sp.clearance );
                    }
                }
                if( const auto level = generated_water_surface( point_abs_ms( sp.at( t_hi ) ) ) ) {
                    deck = std::max( deck, level->metres + sp.clearance );
                }
            }
            return deck;
        };
        double unified_deck = compute_group_deck_height();
        for( std::size_t idx : group ) {
            comp_candidate &c = cands[idx];
            c.span.deck_height = unified_deck;
            const analyzed_segment &a = analyzed.at( c.seg_id );
            const double low_floor = c.collinear_lo ? std::numeric_limits<double>::lowest() : c.st_lo;
            const double high_ceil = c.collinear_hi ? std::numeric_limits<double>::max() : c.st_hi;
            if( c.span.has_low_ramp ) {
                refine_bridge_portal( c.span, c.cross_juncs, a.os.half_width, true, true,
                                      low_floor, c.span.high, global_wet );
            }
            if( c.span.has_high_ramp ) {
                refine_bridge_portal( c.span, c.cross_juncs, a.os.half_width, false, true,
                                      c.span.low, high_ceil, global_wet );
            }
        }
        unified_deck = compute_group_deck_height();
        for( std::size_t idx : group ) {
            comp_candidate &c = cands[idx];
            wide_bridge_span &sp = c.span;
            sp.deck_height = unified_deck;
            if( sp.has_low_ramp ) {
                compute_bridge_approach( sp, c.cross_juncs, true );
                if( !c.collinear_lo ) {
                    sp.low_approach = std::min( sp.low_approach, std::max( 1.0, sp.low - c.st_lo ) );
                }
                sp.low_height = surface_elevation( point_abs_ms( sp.at( sp.low - sp.low_approach ) ) );
            } else {
                sp.low_approach = 0.0;
                sp.low_height = unified_deck;
            }
            if( sp.has_high_ramp ) {
                compute_bridge_approach( sp, c.cross_juncs, false );
                if( !c.collinear_hi ) {
                    sp.high_approach = std::min( sp.high_approach, std::max( 1.0, c.st_hi - sp.high ) );
                }
                sp.high_height = surface_elevation( point_abs_ms( sp.at( sp.high + sp.high_approach ) ) );
            } else {
                sp.high_approach = 0.0;
                sp.high_height = unified_deck;
            }
            const analyzed_segment &a = analyzed.at( c.seg_id );
            wide_route crossing = a.os.route;
            const double cross_lo = sp.has_low_ramp ?
                                    ( c.collinear_lo ? ( sp.low - sp.low_approach ) :
                                      std::max( c.st_lo, sp.low - sp.low_approach ) ) :
                                    c.st_lo;
            const double cross_hi = sp.has_high_ramp ?
                                    ( c.collinear_hi ? ( sp.high + sp.high_approach ) :
                                      std::min( c.st_hi, sp.high + sp.high_approach ) ) :
                                    c.st_hi;
            crossing.begin = sp.at( cross_lo );
            crossing.end = sp.at( cross_hi );
            sp.connections.push_back( crossing );
            add_unique_bridge_span( result->spans, std::move( sp ) );
        }
    }

    for( std::size_t id : result->segment_ids ) {
        cache.insert( 1024, make_key( id ), result );
    }
    return result;
}

std::vector<wide_bridge_span> collect_wide_bridge_spans( point_abs_omt bucket,
        bool mapped, bool arterials )
{
    constexpr int reach = 64;
    constexpr int side = 3 * reach;
    const point_abs_omt origin = bucket - point( reach, reach );
    const auto water = raster( origin, side, side );
    if( std::all_of( water.begin(), water.end(), []( terrain t ) {
    return t == terrain::land;
} ) ) {
        return {};
    }
    struct crossing_path {
        std::optional<std::size_t> seg_id;
        wide_route route;
        std::vector<point> points;
        bool mapped = false;
    };
    std::vector<crossing_path> paths;
    std::vector<wide_route> junction_roads;
    std::vector<bool> junction_is_local;
    const point box_from = origin.raw();
    const point box_to = origin.raw() + point( side - 1, side - 1 );
    const point clip_min = origin.raw() * road_span;
    const point clip_max = ( origin.raw() + point( side, side ) ) * road_span - point::south_east;
    if( mapped ) {
        const transport_atlas &atlas = get_transport_atlas();
        visit_road_indices( box_from, box_to, [&]( std::size_t id ) {
            const road_segment &road = atlas.segments[id];
            const point lo = road.min();
            const point hi = road.max();
            if( lo.x > box_to.x || lo.y > box_to.y || hi.x < box_from.x || hi.y < box_from.y ) {
                return;
            }
            const wide_route route = mapped_route_from_segment( road );
            junction_roads.push_back( route );
            junction_is_local.push_back( false );
            const auto clipped = clip_highway_stroke( route, make_highway_stroke( route ),
                                 clip_min, clip_max );
            if( clipped && clipped->first != clipped->second ) {
                paths.push_back( { id, route, { clipped->first, clipped->second }, true } );
            }
        } );
    }
    if( arterials ) {
        const auto roads = road_network_impl( origin, side, side, true, 4 );
        append_procedural_junction_roads( origin, side, side, roads, junction_roads, junction_is_local );
        std::set<std::size_t> owners;
        const point_abs_om lo = project_to<coords::om>( origin );
        const point_abs_om hi = project_to<coords::om>( origin + point( side - 1, side - 1 ) );
        for( int y = lo.y(); y <= hi.y(); ++y ) {
            for( int x = lo.x(); x <= hi.x(); ++x ) {
                for( const urban_district &district : urban_districts_in( point_abs_om( x, y ) ) ) {
                    owners.insert( district.city_index );
                }
            }
        }
        for( const std::size_t id : owners ) {
            const place &city = cities()[id];
            street_layout layout = layout_for( city );
            layout.rows.seed = street_hash( city.position.x() );
            layout.columns.seed = street_hash( city.position.y() );
            const point first = origin.raw() - city.position.raw();
            const auto add_axis = [&]( const street_axis & axis, bool vertical ) {
                const int begin = vertical ? first.y : first.x;
                const int end = begin + side;
                const int across = vertical ? first.x : first.y;
                const int k_lo = axis.sector_at( across );
                const int k_hi = axis.sector_at( across + side );
                // Space unmapped urban river crossings at realistic ~70-90 OMT intervals
                // instead of building a bridge on every single arterial grid line.
                const int bridge_stride = std::max( 2, ( 65 + axis.superblock_span() - 1 ) /
                                                    axis.superblock_span() );
                for( int k = k_lo; k <= k_hi + 1; ++k ) {
                    if( std::abs( k ) % bridge_stride != 0 ) {
                        continue;
                    }
                    const int line = axis.arterial_coord( k );
                    if( line < across || line >= across + side ) {
                        continue;
                    }
                    std::vector<point> path;
                    const auto flush = [&]() {
                        if( path.size() > 1 ) {
                            paths.push_back( { std::nullopt, { path.front(), path.back(), 4, false }, path, false } );
                        }
                        path.clear();
                    };
                    for( int t = begin; t < end; ++t ) {
                        const point relative = vertical ? point( line, t ) : point( t, line );
                        const point cell = relative - first;
                        if( cell.x < 0 || cell.y < 0 || cell.x >= side || cell.y >= side ||
                            !om_lines::has_segment( roads[cell.y * side + cell.x].arterial_connections,
                                                    vertical ? om_direction::type::south : om_direction::type::east ) ) {
                            flush();
                            continue;
                        }
                        path.push_back( ( city.position.raw() + relative ) * road_span +
                                        point( 2 * SEEX, 2 * SEEY ) );
                    }
                    flush();
                }
            };
            add_axis( layout.rows, false );
            add_axis( layout.columns, true );
        }
    }
    const highway_route_index junctions( junction_roads, origin.raw() * road_span,
                                         ( origin.raw() + point( side, side ) ) * road_span, 6 );
    std::vector<wide_bridge_span> result;
    std::unordered_map<point_abs_omt, std::array<terrain, road_span *road_span>> shore_cache;
    std::unordered_map<point_abs_omt, bool> shore_near_cache;
    std::unordered_set<std::size_t> handled_component_segs;
    const auto shore_wet_tile = [&]( point sample ) {
        const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( sample ) );
        const point cell = tile.raw() - origin.raw();
        if( cell.x < 0 || cell.y < 0 || cell.x >= side || cell.y >= side ) {
            return true;
        }
        if( water[cell.y * side + cell.x] != terrain::land ) {
            return true;
        }
        auto near_it = shore_near_cache.find( tile );
        if( near_it == shore_near_cache.end() ) {
            std::array<terrain, road_span *road_span> kinds{};
            const bool near_water = shoreline_water_tiles( tile, kinds );
            near_it = shore_near_cache.emplace( tile, near_water ).first;
            if( near_water ) {
                shore_cache.emplace( tile, kinds );
            }
        }
        if( !near_it->second ) {
            return false;
        }
        const point local = sample - project_to<coords::ms>( tile ).raw();
        if( local.x < 0 || local.y < 0 || local.x >= road_span || local.y >= road_span ) {
            return false;
        }
        return shore_cache[tile][local.y * road_span + local.x] != terrain::land;
    };
    const auto local_wet_tile = [&]( point sample, bool check_shore ) {
        const point cell = project_to<coords::omt>( point_abs_ms( sample ) ).raw() - origin.raw();
        if( cell.x < 0 || cell.y < 0 || cell.x >= side || cell.y >= side ||
            water[cell.y * side + cell.x] != terrain::land ) {
            return true;
        }
        return check_shore && shore_wet_tile( sample );
    };
    const auto emit_component = [&]( std::size_t seg_id ) {
        const mapped_water_component_owner comp = resolve_mapped_water_component( seg_id, arterials );
        handled_component_segs.insert( comp->segment_ids.begin(), comp->segment_ids.end() );
        for( const wide_bridge_span &sp : comp->spans ) {
            if( bridge_span_overlaps_window( sp, clip_min, clip_max ) ) {
                wide_bridge_span copy = sp;
                add_unique_bridge_span( result, std::move( copy ) );
            }
        }
    };
    const auto on_land = [&]( point p ) {
        const point c = project_to<coords::omt>( point_abs_ms( p ) ).raw() - origin.raw();
        return c.x >= 0 && c.y >= 0 && c.x < side && c.y < side &&
               water[c.y * side + c.x] == terrain::land;
    };

    for( const crossing_path &path : paths ) {
        if( path.seg_id && handled_component_segs.count( *path.seg_id ) ) {
            continue;
        }
        const highway_stroke stroke = make_highway_stroke( path.route );
        if( stroke.length < 1.0 ) {
            continue;
        }
        const std::set<std::size_t> path_junctions = junctions.crossing_candidates( path.route, stroke );
        const double half_width = stroke.half_width + highway_shoulder;
        const auto wet = [&]( point p, double east, double south, double hw, bool check_shore ) {
            return span_cross_section_wet( p, east, south, hw, check_shore, local_wet_tile );
        };
        std::vector<point> samples;
        samples.push_back( path.points.front() );
        if( path.mapped ) {
            const point start = path.points.front() - path.route.begin;
            const point end = path.points.back() - path.route.begin;
            const double first = start.x * stroke.east + start.y * stroke.south;
            const double last = end.x * stroke.east + end.y * stroke.south;
            // Anchor the sampling phase to the source, not the query's clipped boundary.
            for( std::int64_t offset = static_cast<std::int64_t>( std::ceil( first / 6.0 ) ) * 6;
                 static_cast<double>( offset ) < last; offset += 6 ) {
                const double t = static_cast<double>( offset );
                samples.push_back( path.route.begin + point( std::lround( t * stroke.east ),
                                   std::lround( t * stroke.south ) ) );
            }
            samples.push_back( path.points.back() );
        }
        for( std::size_t i = 1; !path.mapped && i < path.points.size(); ++i ) {
            const point delta = path.points[i] - path.points[i - 1];
            const int steps = std::max( 1, static_cast<int>( std::ceil( std::hypot( delta.x,
                                        delta.y ) / 6.0 ) ) );
            for( int step = 1; step <= steps; ++step ) {
                samples.push_back( path.points[i - 1] + point( std::lround( delta.x * step / static_cast<double>
                                   ( steps ) ),
                                   std::lround( delta.y * step / static_cast<double>( steps ) ) ) );
            }
        }
        double dir_east = stroke.east;
        double dir_south = stroke.south;
        if( std::abs( dir_east ) >= std::abs( dir_south ) ? dir_east < 0.0 : dir_south < 0.0 ) {
            dir_east = -dir_east;
            dir_south = -dir_south;
        }
        if( path.mapped && path.seg_id &&
            ( wet( samples.front(), dir_east, dir_south, half_width, false ) ||
              wet( samples.back(), dir_east, dir_south, half_width, false ) ) ) {
            emit_component( *path.seg_id );
            continue;
        }
        for( std::size_t i = 0; i < samples.size(); ) {
            if( !wet( samples[i], dir_east, dir_south, half_width, false ) ) {
                ++i;
                continue;
            }
            const std::size_t first = i;
            while( i < samples.size() && wet( samples[i], dir_east, dir_south, half_width, false ) ) {
                ++i;
            }
            if( first == 0 || i == samples.size() ) {
                continue; // An incomplete crossing must not acquire a ramp at a cache boundary.
            }
            const point a = samples[first - 1];
            const point b = samples[i];
            wide_bridge_span span;
            span.east = dir_east;
            span.south = dir_south;
            const double st_a = span.station( a );
            const double st_b = span.station( b );
            span.low = std::min( st_a, st_b );
            span.high = std::max( st_a, st_b );
            if( !path.mapped && ( span.high - span.low ) > 36 * road_span ) {
                continue;
            }
            const double center = span.across( path.route.begin );
            span.across_low = center - half_width;
            span.across_high = center + half_width;
            std::vector<bridge_cross_junction> cross_juncs;
            for( const std::size_t index : path_junctions ) {
                const wide_route &jr = junction_roads[index];
                append_cross_junction( cross_juncs, span, jr, junctions.strokes[index],
                                       junction_is_local[index], on_land );
            }
            constexpr double unbounded_lo = std::numeric_limits<double>::lowest();
            constexpr double unbounded_hi = std::numeric_limits<double>::max();
            // Put the layer transition between major intersections on dry bank.
            if( !push_portal_onto_bank( span, cross_juncs, half_width, true, unbounded_lo, span.high, wet ) ||
                !push_portal_onto_bank( span, cross_juncs, half_width, false, span.low, unbounded_hi, wet ) ) {
                if( path.mapped && path.seg_id ) {
                    emit_component( *path.seg_id );
                    break;
                }
                continue;
            }
            const auto compute_deck_height = [&]() {
                double h = std::max( surface_elevation( point_abs_ms( span.at( span.low ) ) ),
                                     surface_elevation( point_abs_ms( span.at( span.high ) ) ) );
                for( std::int64_t offset = 0; span.low + static_cast<double>( offset ) <= span.high; offset += 6 ) {
                    const double t = span.low + static_cast<double>( offset );
                    const point_abs_ms p( span.at( t ) );
                    if( const auto level = generated_water_surface( p ) ) {
                        h = std::max( h, level->metres + span.clearance );
                    }
                }
                return h;
            };
            span.deck_height = compute_deck_height();
            refine_bridge_portal( span, cross_juncs, half_width, true, path.mapped,
                                  unbounded_lo, span.high, wet );
            refine_bridge_portal( span, cross_juncs, half_width, false, path.mapped,
                                  span.low, unbounded_hi, wet );
            span.deck_height = compute_deck_height();
            compute_bridge_approach( span, cross_juncs, true );
            compute_bridge_approach( span, cross_juncs, false );
            span.low_height = surface_elevation( point_abs_ms( span.at( span.low - span.low_approach ) ) );
            span.high_height = surface_elevation( point_abs_ms( span.at( span.high + span.high_approach ) ) );
            wide_route crossing = path.route;
            crossing.begin = span.at( span.low - span.low_approach );
            crossing.end = span.at( span.high + span.high_approach );
            span.connections.push_back( crossing );
            add_unique_bridge_span( result, std::move( span ) );
        }
    }
    return result;
}

namespace
{
std::optional<std::size_t> dominant_urban_city( point_abs_omt tile )
{
    const point_abs_om center_om = project_to<coords::om>( tile );
    const auto &all_cities = cities();
    std::optional<std::size_t> best;
    int best_pop = -1;
    for( int dy = -1; dy <= 1; ++dy ) {
        for( int dx = -1; dx <= 1; ++dx ) {
            for( const urban_district &district : urban_districts_in( center_om + point( dx, dy ) ) ) {
                if( district.city_index >= all_cities.size() ) {
                    continue;
                }
                const int pop = all_cities[district.city_index].population;
                if( pop > best_pop ) {
                    best_pop = pop;
                    best = district.city_index;
                }
            }
        }
    }
    return best;
}

bool urban_viaduct_for_city( std::size_t city_index, bool vertical )
{
    const bool ns_elevated = ( street_hash( static_cast<std::uint32_t>( city_index ) * 0x9e3779b1U ^
                                            0x517cc1b7U ) & 1U ) != 0;
    return vertical ? ns_elevated : !ns_elevated;
}

int city_interchange_cap( std::size_t city_index )
{
    const auto &all_cities = cities();
    if( city_index >= all_cities.size() ) {
        return 2;
    }
    const int pop = all_cities[city_index].population;
    if( pop >= 500000 ) {
        return 4;
    }
    if( pop >= 100000 ) {
        return 3;
    }
    if( pop >= 25000 ) {
        return 2;
    }
    return 1;
}

constexpr double urban_viaduct_grade = 0.055;
constexpr double urban_viaduct_ramp = 5.0 / urban_viaduct_grade;
constexpr double max_urban_viaduct_chunk = 60.0 * road_span;

struct urban_viaduct_entry {
    wide_bridge_span span;
    wide_route route;
    point center;
};

struct urban_viaduct_registry {
    std::unordered_map<point, std::vector<urban_viaduct_entry>> by_bucket;
    std::map<std::pair<point, point>, std::vector<std::pair<double, double>>> intervals_by_route;
};

std::pair<point, point> canonical_route_endpoints( const wide_route &route )
{
    return route.end < route.begin ? std::make_pair( route.end, route.begin ) :
           std::make_pair( route.begin, route.end );
}

const urban_viaduct_registry &get_urban_viaduct_registry()
{
    static const urban_viaduct_registry registry = [] {
        urban_viaduct_registry result;
        std::vector<wide_route> routes;
        std::vector<highway_stroke> strokes;
        visit_all_roads( [&]( const road_segment & seg )
        {
            if( seg.lanes < 4 || seg.begin == seg.end ) {
                return;
            }
            const point offset = point( SEEX, SEEY ) + highway_alignment( seg );
            wide_route route{ seg.begin *road_span + offset, seg.end *road_span + offset,
                              seg.lanes, true };
            if( route.end < route.begin ) {
                std::swap( route.begin, route.end );
            }
            const highway_stroke st = make_highway_stroke( route );
            if( st.length < 1.0 ) {
                return;
            }
            const int check_steps = std::max( 1,
                                              static_cast<int>( std::ceil( st.length / ( road_span / 2.0 ) ) ) );
            bool touches_urban = false;
            for( int s = 0; s <= check_steps; ++s ) {
                const double along = std::min( s * ( road_span / 2.0 ), st.length );
                const point pt = route.begin + point( std::lround( along * st.east ),
                                                      std::lround( along * st.south ) );
                if( in_urban_footprint( project_to<coords::omt>( point_abs_ms( pt ) ), 4 ) ) {
                    touches_urban = true;
                    break;
                }
            }
            if( touches_urban ) {
                routes.push_back( route );
                strokes.push_back( st );
            }
        } );

        const std::size_t n = routes.size();
        struct seg_link {
            std::size_t other;
            bool aligned;
            bool touches_other_begin;
        };
        std::vector<std::vector<seg_link>> links_begin( n );
        std::vector<std::vector<seg_link>> links_end( n );
        std::unordered_map<point, std::vector<std::size_t>> ep_grid;
        constexpr int ep_cell = 64;
        for( std::size_t i = 0; i < n; ++i )
        {
            ep_grid[divide_xy_round_to_minus_infinity( routes[i].begin, ep_cell )].push_back( i );
            const point c_end = divide_xy_round_to_minus_infinity( routes[i].end, ep_cell );
            if( c_end != divide_xy_round_to_minus_infinity( routes[i].begin, ep_cell ) ) {
                ep_grid[c_end].push_back( i );
            }
        }
        std::set<std::pair<std::size_t, std::size_t>> linked_pairs;
        for( std::size_t i = 0; i < n; ++i )
        {
            for( const point &ep : {
                     routes[i].begin, routes[i].end
                 } ) {
                const point cell = divide_xy_round_to_minus_infinity( ep, ep_cell );
                for( int dy = -1; dy <= 1; ++dy ) {
                    for( int dx = -1; dx <= 1; ++dx ) {
                        const auto found = ep_grid.find( cell + point( dx, dy ) );
                        if( found == ep_grid.end() ) {
                            continue;
                        }
                        for( std::size_t k : found->second ) {
                            if( k <= i || !linked_pairs.emplace( i, k ).second ) {
                                continue;
                            }
                            const bool aligned = std::abs( strokes[i].east * strokes[k].east +
                                                           strokes[i].south * strokes[k].south ) > 0.995;
                            struct ep_pair {
                                bool i_begin;
                                bool k_begin;
                                double dist;
                            };
                            const std::array<ep_pair, 4> pairs{{
                                    { true, true, std::hypot( routes[i].begin.x - routes[k].begin.x, routes[i].begin.y - routes[k].begin.y ) },
                                    { true, false, std::hypot( routes[i].begin.x - routes[k].end.x, routes[i].begin.y - routes[k].end.y ) },
                                    { false, true, std::hypot( routes[i].end.x - routes[k].begin.x, routes[i].end.y - routes[k].begin.y ) },
                                    { false, false, std::hypot( routes[i].end.x - routes[k].end.x, routes[i].end.y - routes[k].end.y ) }
                                }};
                            const ep_pair &best = *std::min_element( pairs.begin(), pairs.end(),
                            []( const ep_pair & a, const ep_pair & b ) {
                                return a.dist < b.dist;
                            } );
                            if( best.dist <= 20.0 ) {
                                ( best.i_begin ? links_begin[i] : links_end[i] ).push_back( { k, aligned, best.k_begin } );
                                ( best.k_begin ? links_begin[k] : links_end[k] ).push_back( { i, aligned, best.i_begin } );
                            }
                        }
                    }
                }
            }
        }

        std::map<std::pair<std::size_t, std::size_t>, bool> chain_city_elevated;
        const auto route_touches_city = [&]( std::size_t idx, std::size_t city_idx )
        {
            const highway_stroke &st = strokes[idx];
            const int check_steps = std::max( 1,
                                              static_cast<int>( std::ceil( st.length / ( road_span / 2.0 ) ) ) );
            for( int s = 0; s <= check_steps; ++s ) {
                const double along = std::min( s * ( road_span / 2.0 ), st.length );
                const point pt = routes[idx].begin + point( std::lround( along * st.east ),
                                 std::lround( along * st.south ) );
                const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( pt ) );
                if( in_urban_footprint( tile, 4 ) && dominant_urban_city( tile ) == city_idx ) {
                    return true;
                }
            }
            return false;
        };
        const auto corridor_elevated_at = [&]( std::size_t idx, point_abs_omt tile )
        {
            const std::optional<std::size_t> city = dominant_urban_city( tile );
            if( !city ) {
                return false;
            }
            const auto cached = chain_city_elevated.find( { idx, *city } );
            if( cached != chain_city_elevated.end() ) {
                return cached->second;
            }
            std::vector<std::size_t> comp{ idx };
            std::unordered_set<std::size_t> visited{ idx };
            for( std::size_t cur = 0; cur < comp.size(); ++cur ) {
                const std::size_t u = comp[cur];
                const highway_stroke &su = strokes[u];
                const auto explore = [&]( const std::vector<seg_link> &adj ) {
                    for( const seg_link &lk : adj ) {
                        if( visited.count( lk.other ) ) {
                            continue;
                        }
                        const highway_stroke &sv = strokes[lk.other];
                        if( std::abs( su.east * sv.east + su.south * sv.south ) > 0.5 &&
                            route_touches_city( lk.other, *city ) ) {
                            visited.insert( lk.other );
                            comp.push_back( lk.other );
                        }
                    }
                };
                explore( links_begin[u] );
                explore( links_end[u] );
            }
            std::sort( comp.begin(), comp.end(), [&]( std::size_t a_idx, std::size_t b_idx ) {
                return std::tie( routes[a_idx].begin, routes[a_idx].end ) <
                       std::tie( routes[b_idx].begin, routes[b_idx].end );
            } );
            double sum_dx = 0.0;
            double sum_dy = 0.0;
            for( std::size_t member : comp ) {
                const double dx = routes[member].end.x - routes[member].begin.x;
                const double dy = routes[member].end.y - routes[member].begin.y;
                const double sign = ( sum_dx * dx + sum_dy * dy < 0.0 ) ? -1.0 : 1.0;
                sum_dx += sign * dx;
                sum_dy += sign * dy;
            }
            const bool elevated = urban_viaduct_for_city( *city, std::abs( sum_dy ) > std::abs( sum_dx ) );
            for( std::size_t member : comp ) {
                chain_city_elevated[ { member, *city }] = elevated;
            }
            return elevated;
        };

        std::vector<std::vector<std::pair<double, double>>> seg_intervals( n );
        for( std::size_t i = 0; i < n; ++i )
        {
            const wide_route &route = routes[i];
            const highway_stroke &stroke = strokes[i];
            constexpr double step_len = road_span / 2.0;
            const int steps = std::max( 1, static_cast<int>( std::ceil( stroke.length / step_len ) ) );
            bool inside = false;
            double run_start = 0.0;
            int gap_steps = 0;
            for( int s = 0; s <= steps; ++s ) {
                const double along = std::min( s * step_len, stroke.length );
                const point pt = route.begin + point( std::lround( along * stroke.east ),
                                                      std::lround( along * stroke.south ) );
                const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( pt ) );
                const bool active = in_urban_footprint( tile, 2 ) && corridor_elevated_at( i, tile );
                if( active ) {
                    if( !inside ) {
                        inside = true;
                        run_start = along;
                    }
                    gap_steps = 0;
                } else if( inside ) {
                    ++gap_steps;
                    if( gap_steps > 6 ) {
                        const double run_end = std::max( run_start, ( s - gap_steps ) * step_len );
                        if( run_end - run_start >= 4.0 * road_span ) {
                            seg_intervals[i].emplace_back( run_start, run_end );
                        }
                        inside = false;
                    }
                }
            }
            if( inside ) {
                seg_intervals[i].emplace_back( run_start, stroke.length );
            }
        }

        const auto endpoint_has_deck = [&]( std::size_t idx, bool at_begin )
        {
            const double len = strokes[idx].length;
            for( const auto &iv : seg_intervals[idx] ) {
                if( at_begin ? ( iv.first <= 1.0 ) : ( iv.second >= len - 1.0 ) ) {
                    return true;
                }
            }
            return false;
        };
        const auto continues_elevated_at = [&]( std::size_t idx, bool at_begin )
        {
            const auto &adj = at_begin ? links_begin[idx] : links_end[idx];
            return std::any_of( adj.begin(), adj.end(), [&]( const seg_link & lk ) {
                return endpoint_has_deck( lk.other, lk.touches_other_begin );
            } );
        };
        const auto has_angled_neighbor = [&]( std::size_t idx, bool at_begin )
        {
            const auto &adj = at_begin ? links_begin[idx] : links_end[idx];
            return std::any_of( adj.begin(), adj.end(), []( const seg_link & lk ) {
                return !lk.aligned;
            } );
        };

        for( int pass = 0; pass < 32; ++pass )
        {
            bool changed = false;
            for( std::size_t i = 0; i < n; ++i ) {
                if( seg_intervals[i].empty() ) {
                    continue;
                }
                const highway_stroke &stroke = strokes[i];
                const double bend_margin = urban_viaduct_ramp + stroke.half_width + highway_shoulder + road_span;
                const bool cont_beg = continues_elevated_at( i, true );
                const bool cont_end = continues_elevated_at( i, false );
                const bool angled_beg = has_angled_neighbor( i, true );
                const bool angled_end = has_angled_neighbor( i, false );
                std::vector<std::pair<double, double>> kept;
                for( auto iv : seg_intervals[i] ) {
                    const auto orig = iv;
                    const bool at_beg = iv.first <= 1.0 && cont_beg;
                    const bool at_end = iv.second >= stroke.length - 1.0 && cont_end;
                    if( !at_beg && angled_beg && iv.first < bend_margin ) {
                        iv.first = bend_margin;
                    }
                    if( !at_end && angled_end && iv.second > stroke.length - bend_margin ) {
                        iv.second = stroke.length - bend_margin;
                    }
                    const double min_len = ( at_beg || at_end ) ? road_span : 2.0 * road_span;
                    if( iv.second - iv.first >= min_len ) {
                        kept.push_back( iv );
                        if( std::abs( iv.first - orig.first ) > 0.5 || std::abs( iv.second - orig.second ) > 0.5 ) {
                            changed = true;
                        }
                    } else {
                        changed = true;
                    }
                }
                seg_intervals[i] = std::move( kept );
            }
            if( !changed ) {
                break;
            }
        }

        for( std::size_t i = 0; i < n; ++i )
        {
            const wide_route &route = routes[i];
            const highway_stroke &stroke = strokes[i];
            const auto rkey = canonical_route_endpoints( route );
            for( const auto &iv : seg_intervals[i] ) {
                const bool cont_low = iv.first <= 1.0 && continues_elevated_at( i, true );
                const bool cont_high = iv.second >= stroke.length - 1.0 && continues_elevated_at( i, false );
                const double miter_pad = stroke.half_width + highway_shoulder;
                const double base_low = cont_low ? -miter_pad : iv.first;
                const double base_high = cont_high ? stroke.length + miter_pad : iv.second;
                const double total_len = base_high - base_low;
                const int chunks = std::max( 1,
                                             static_cast<int>( std::ceil( total_len / max_urban_viaduct_chunk ) ) );
                const double chunk_len = total_len / chunks;
                for( int c = 0; c < chunks; ++c ) {
                    const bool first_chunk = c == 0;
                    const bool last_chunk = c + 1 == chunks;
                    const double c_low = base_low + c * chunk_len - ( first_chunk ? 0.0 : 2.0 );
                    const double c_high = base_low + ( c + 1 ) * chunk_len + ( last_chunk ? 0.0 : 2.0 );
                    wide_bridge_span vspan;
                    vspan.overpass = true;
                    vspan.follow_terrain = true;
                    vspan.clearance = 5.0;
                    vspan.east = stroke.east;
                    vspan.south = stroke.south;
                    const double s_origin = vspan.station( route.begin );
                    const double normal = vspan.across( route.begin );
                    vspan.low = s_origin + c_low;
                    vspan.high = s_origin + c_high;
                    vspan.across_low = normal - stroke.half_width - highway_shoulder;
                    vspan.across_high = normal + stroke.half_width + highway_shoulder;
                    vspan.has_low_ramp = first_chunk && !cont_low;
                    vspan.has_high_ramp = last_chunk && !cont_high;
                    vspan.low_approach = vspan.has_low_ramp ? urban_viaduct_ramp : 0.0;
                    vspan.high_approach = vspan.has_high_ramp ? urban_viaduct_ramp : 0.0;
                    const point mid_pt = vspan.at( ( vspan.low + vspan.high ) / 2.0 );
                    const point mid_omt = project_to<coords::omt>( point_abs_ms( mid_pt ) ).raw();
                    const point mid_bucket = divide_xy_round_to_minus_infinity( mid_omt, 64 ) * 64;
                    result.intervals_by_route[rkey].emplace_back( vspan.low, vspan.high );
                    result.by_bucket[mid_bucket].push_back( { std::move( vspan ), route, mid_pt } );
                }
            }
        }
        return result;
    }();
    return registry;
}
} // namespace

std::vector<point> rural_ramp_road( point terminal, const wide_route &highway,
                                    point_abs_omt origin, int width, const std::vector<road_cell> &network,
                                    const std::vector<terrain> &water )
{
    const highway_stroke axis = make_highway_stroke( highway );
    const point from_highway = terminal - highway.begin;
    const double side = from_highway.y * axis.east - from_highway.x * axis.south;
    const double clearance = axis.half_width + highway_shoulder + road_span;
    const point start = project_to<coords::omt>( point_abs_ms( terminal ) ).raw() - origin.raw();
    constexpr int radius = 64;
    const auto index = [width]( point p ) {
        return p.y * width + p.x;
    };
    if( start.x < 1 || start.y < 1 || start.x >= width - 1 || start.y >= width - 1 ||
        water[index( start )] != terrain::land ) {
        return {};
    }
    const auto center = [origin]( point p ) {
        return ( origin.raw() + p ) * road_span + point( SEEX, SEEY );
    };
    const int min_x = std::max( 1, start.x - radius );
    const int max_x = std::min( width - 2, start.x + radius );
    const int min_y = std::max( 1, start.y - radius );
    const int max_y = std::min( width - 2, start.y + radius );
    const int win_w = max_x - min_x + 1;
    const int win_h = max_y - min_y + 1;
    const auto windex = [min_x, min_y, win_w]( point p ) {
        return ( p.y - min_y ) * win_w + ( p.x - min_x );
    };
    const auto in_window = [min_x, max_x, min_y, max_y]( point p ) {
        return p.x >= min_x && p.x <= max_x && p.y >= min_y && p.y <= max_y;
    };
    std::vector<unsigned char> state( win_w * win_h, 0 );
    bool has_target = false;
    for( int y = min_y; y <= max_y; ++y ) {
        for( int x = min_x; x <= max_x; ++x ) {
            const point p( x, y );
            const int pidx = index( p );
            const road_cell &cell = network[pidx];
            if( water[pidx] != terrain::land || cell.mapped_wide_connections != 0 ) {
                continue;
            }
            const point offset = center( p ) - highway.begin;
            const double across = offset.y * axis.east - offset.x * axis.south;
            if( across * side <= 0 || highway_distance( axis, offset.x, offset.y ) < clearance ) {
                continue;
            }
            const bool is_target = ( cell.street_connections | cell.mapped_narrow_connections ) != 0;
            state[( y - min_y ) * win_w + ( x - min_x )] = is_target ? 2 : 1;
            has_target = has_target || is_target;
        }
    }
    if( !has_target ) {
        return {};
    }
    const bool grade_roads = elevation_active();
    constexpr int inf = std::numeric_limits<int>::max();
    std::vector<int> best_g( win_w * win_h, inf );
    std::vector<int> previous( win_w * win_h, -1 );
    std::vector<unsigned char> closed( win_w * win_h, 0 );
    const auto search_graded = [&]( double max_grade, bool enforce_grade,
    bool & grade_blocked ) -> std::vector<point> {
        struct ramp_node {
            point pos;
            point prev_step;
            int g;

            bool operator<( const ramp_node & rhs ) const {
                return g > rhs.g;
            }
        };
        std::fill( best_g.begin(), best_g.end(), inf );
        std::fill( previous.begin(), previous.end(), -1 );
        std::fill( closed.begin(), closed.end(), 0 );
        std::priority_queue<ramp_node> pending;
        const int start_widx = windex( start );
        best_g[start_widx] = 0;
        previous[start_widx] = start_widx;
        pending.push( { start, point::zero, 0 } );

        while( !pending.empty() )
        {
            const ramp_node cur = pending.top();
            pending.pop();
            const point p = cur.pos;
            const int pidx = windex( p );
            if( closed[pidx] ) {
                continue;
            }
            closed[pidx] = 1;
            if( state[pidx] == 2 ) {
                std::vector<point> path;
                for( point next = p; next != start; ) {
                    path.push_back( center( next ) );
                    const int parent = previous[windex( next )];
                    next = point( min_x + parent % win_w, min_y + parent / win_w );
                }
                path.push_back( center( start ) );
                path.push_back( terminal );
                std::reverse( path.begin(), path.end() );
                if( path.back() != center( p ) ) {
                    path.push_back( center( p ) );
                }
                std::vector<point> simplified;
                for( const point &next : path ) {
                    if( simplified.size() >= 2 ) {
                        const point a = simplified.back() - simplified[simplified.size() - 2];
                        const point b = next - simplified.back();
                        if( a.x * b.y == a.y * b.x && a.x * b.x + a.y * b.y > 0 ) {
                            simplified.pop_back();
                        }
                    }
                    if( simplified.empty() || simplified.back() != next ) {
                        simplified.push_back( next );
                    }
                }
                return simplified;
            }
            for( const tripoint &offset : eight_horizontal_neighbors ) {
                const point step = offset.xy();
                const point next = p + step;
                if( !in_window( next ) ) {
                    continue;
                }
                const int nidx = windex( next );
                if( state[nidx] == 0 || closed[nidx] ||
                    ( step.x != 0 && step.y != 0 &&
                      ( state[windex( p + point( step.x, 0 ) )] == 0 ||
                        state[windex( p + point( 0, step.y ) )] == 0 ) ) ) {
                    continue;
                }
                int step_cost = step.x != 0 && step.y != 0 ? 14 : 10;
                if( cur.prev_step != point::zero && cur.prev_step != step ) {
                    step_cost += 6;
                }
                if( grade_roads ) {
                    const double grade = road_edge_grade( origin + p, origin + next );
                    if( enforce_grade && grade > max_grade ) {
                        grade_blocked = true;
                        continue;
                    }
                    step_cost += static_cast<int>( std::lround( std::min( 40000.0, grade * grade * 12000.0 ) ) );
                }
                if( cur.g <= inf - step_cost && cur.g + step_cost < best_g[nidx] ) {
                    best_g[nidx] = cur.g + step_cost;
                    previous[nidx] = pidx;
                    pending.push( { next, step, best_g[nidx] } );
                }
            }
        }
        return {};
    };
    if( grade_roads ) {
        bool grade_blocked = false;
        if( std::vector<point> gentle = search_graded( 0.12, true, grade_blocked ); !gentle.empty() ) {
            return gentle;
        }
        if( !grade_blocked ) {
            return {};
        }
        grade_blocked = false;
        if( std::vector<point> steeper = search_graded( 0.22, true, grade_blocked ); !steeper.empty() ) {
            return steeper;
        }
        if( !grade_blocked ) {
            return {};
        }
    }
    bool unused_blocked = false;
    return search_graded( 10.0, false, unused_blocked );
}

void append_highway_overpasses( std::vector<wide_bridge_span> &spans, point_abs_omt bucket,
                                bool city_streets )
{
    constexpr int side = 224;
    const point_abs_omt origin = bucket - point( 80, 80 );
    std::vector<wide_route> routes;
    visit_wide_routes( origin, side, side, true, false, false,
    [&routes]( wide_route route ) {
        if( route.end < route.begin ) {
            std::swap( route.begin, route.end );
        }
        routes.push_back( route );
    }, false );
    if( std::none_of( routes.begin(), routes.end(), []( const wide_route & route ) {
    return route.controlled_access;
} ) ) {
        return;
    }
    const highway_route_index highways( routes, origin.raw() * road_span - point( 128, 128 ),
                                        ( origin.raw() + point( side, side ) ) * road_span + point( 128, 128 ), 256 );
    if( city_streets ) {
        visit_wide_routes( origin, side, side, false, true, false,
        [&routes, &highways]( const wide_route & route ) {
            if( !highways.nearby_routes( ( route.begin + route.end ) / 2 ).empty() ) {
                routes.push_back( route );
            }
        }, false );
    }
    const std::size_t mapped_count = routes.size();
    const auto water = raster( origin, side, side );
    const auto dry = [origin, &water]( point p ) {
        const point tile = project_to<coords::omt>( point_abs_ms( p ) ).raw() - origin.raw();
        return tile.x >= 16 && tile.y >= 16 && tile.x < side - 16 && tile.y < side - 16 &&
               water[tile.y * side + tile.x] == terrain::land;
    };
    // Crossings use mapped routes; ramp outlets may also connect to city streets.
    const auto network = road_network( origin, side, side, city_streets );
    for( int y = 0; y < side; ++y ) {
        for( int x = 0; x < side; ++x ) {
            const road_cell &cell = network[y * side + x];
            const std::size_t links = cell.mapped_narrow_connections & ~cell.arterial_connections;
            const point_abs_omt omt_pos = origin + point( x, y );
            if( links == 0 || in_urban_footprint( omt_pos, 2 ) ) {
                continue;
            }
            const point center = omt_pos.raw() * road_span + point( SEEX, SEEY );
            if( highways.nearby_routes( center ).empty() ) {
                continue;
            }
            for( const om_direction::type dir : om_direction::all ) {
                if( om_lines::has_segment( links, dir ) ) {
                    const point edge = center + om_direction::displace( dir ).raw() * SEEX;
                    routes.push_back( { std::min( center, edge ), std::max( center, edge ), 2, false, 8,
                                        false, false } );
                }
            }
        }
    }
    std::map<point, wide_route> service_routes;
    constexpr int service_spacing = 3200 * road_span;
    for( std::size_t i = 0; i < mapped_count; ++i ) {
        const wide_route route = routes[i];
        if( !route.controlled_access ) {
            continue;
        }
        const highway_stroke stroke = make_highway_stroke( route );
        const bool vertical = std::abs( stroke.south ) > std::abs( stroke.east );
        const int first = vertical ? route.begin.y : route.begin.x;
        const int last = vertical ? route.end.y : route.end.x;
        const auto segment = clip_highway_stroke( route, stroke, origin.raw() * road_span,
                             ( origin.raw() + point( side, side ) ) * road_span );
        if( !segment ) {
            continue;
        }
        const int clipped_first = vertical ? segment->first.y : segment->first.x;
        const int clipped_last = vertical ? segment->second.y : segment->second.x;
        const int lo = std::min( clipped_first, clipped_last );
        const int hi = std::max( clipped_first, clipped_last );
        const int start = static_cast<int>( std::floor( static_cast<double>( lo ) / service_spacing ) ) - 1;
        const int finish = static_cast<int>( std::floor( static_cast<double>( hi ) / service_spacing ) ) +
                           1;
        for( int index = start; index <= finish; ++index ) {
            const int station = index * service_spacing + static_cast<int>( street_hash(
                                    static_cast<std::uint32_t>( index ) ^ ( vertical ? 0x7d1aU : 0x3bc9U ) ) %
                                ( service_spacing / 2 ) ) - service_spacing / 4;
            if( station <= lo || station > hi || first == last ) {
                continue;
            }
            const double t = static_cast<double>( station - first ) / ( last - first );
            const point center( std::lround( route.begin.x + t * ( route.end.x - route.begin.x ) ),
                                std::lround( route.begin.y + t * ( route.end.y - route.begin.y ) ) );
            const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( center ) );
            if( in_urban_footprint( tile, 4 ) ||
                project_to<coords::om>( tile - point( 16, 16 ) ) != project_to<coords::om>( tile + point( 16,
                        16 ) ) ||
                !dry( center ) ||
                std::min( t, 1.0 - t ) * stroke.length < 360.0 ||
                !service_routes.emplace( center, route ).second ) {
                continue;
            }
        }
    }

    // Track crossing/viaduct metadata aligned 1:1 with `spans`.
    struct span_meta {
        point center;
        wide_route a{};
        wide_route b{};
        int local_sides = 0;
        bool is_viaduct = false;
        bool connections_only = false;
        bool permit_ramps = false;
        bool is_perimeter_exit = false;
    };
    std::vector<span_meta> meta;
    const auto push_span = [&]( wide_bridge_span s, const span_meta & m ) {
        spans.push_back( std::move( s ) );
        meta.push_back( m );
    };

    // Use the atlas-wide precomputed urban viaduct plan so corridor orientation, multi-chunk splits,
    // and ramp transitions never disagree across local 64-OMT bucket boundaries.
    constexpr double viaduct_ramp = urban_viaduct_ramp;
    const urban_viaduct_registry &viaduct_reg = get_urban_viaduct_registry();
    if( const auto found = viaduct_reg.by_bucket.find( bucket.raw() );
        found != viaduct_reg.by_bucket.end() ) {
        for( const urban_viaduct_entry &entry : found->second ) {
            span_meta vmeta;
            vmeta.center = entry.center;
            vmeta.a = entry.route;
            vmeta.b = entry.route;
            vmeta.is_viaduct = true;
            push_span( entry.span, vmeta );
        }
    }
    const auto covered_by_viaduct = [&]( std::size_t route_idx, point p, double extra_margin = 0.0 ) {
        const auto it = viaduct_reg.intervals_by_route.find(
                            canonical_route_endpoints( routes[route_idx] ) );
        if( it == viaduct_reg.intervals_by_route.end() ) {
            return false;
        }
        const highway_stroke st = make_highway_stroke( routes[route_idx] );
        const double stn = p.x * st.east + p.y * st.south;
        for( const auto &[v_low, v_high] : it->second ) {
            const double low_bound = extra_margin > 0.0 ?
                                     ( v_low - viaduct_ramp * 0.5 - extra_margin ) : ( v_low + 4.0 );
            const double high_bound = extra_margin > 0.0 ?
                                      ( v_high + viaduct_ramp * 0.5 + extra_margin ) : ( v_high - 4.0 );
            if( stn >= low_bound && stn <= high_bound ) {
                return true;
            }
        }
        return false;
    };

    // Select 1-4 outer-city perimeter interchanges OUTSIDE urban footprints for each city touched
    // by a controlled-access freeway, preferring existing mapped crossroads before adding exits.
    struct exit_candidate {
        point center;
        std::size_t highway_idx;
        std::size_t city_idx;
        double dist_to_city;
        bool synthetic = true;
    };
    std::map<std::size_t, std::vector<exit_candidate>> city_exits;
    const highway_route_index initial_highways( routes, origin.raw() * road_span - point( 128, 128 ),
            ( origin.raw() + point( side, side ) ) * road_span + point( 128, 128 ), 256 );
    for( std::size_t i = 0; i < mapped_count; ++i ) {
        const wide_route &route = routes[i];
        if( !route.controlled_access ) {
            continue;
        }
        const highway_stroke &a = initial_highways.strokes[i];
        for( const std::size_t j : initial_highways.crossing_candidates( route, a ) ) {
            if( routes[j].controlled_access ) {
                continue;
            }
            const highway_stroke &b = initial_highways.strokes[j];
            const double cross = a.east * b.south - a.south * b.east;
            if( std::abs( cross ) < 0.35 ) {
                continue;
            }
            const point offset = routes[j].begin - route.begin;
            const double along_a = ( offset.x * b.south - offset.y * b.east ) / cross;
            const double along_b = ( offset.x * a.south - offset.y * a.east ) / cross;
            if( along_a < -1 || along_b < -2 * road_span || along_a > a.length + 1 ||
                along_b > b.length + 2 * road_span ) {
                continue;
            }
            const point center = route.begin + point( std::lround( along_a * a.east ),
                                 std::lround( along_a * a.south ) );
            const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( center ) );
            if( in_urban_footprint( tile, 1 ) || !in_urban_footprint( tile, 28 ) || !dry( center ) ) {
                continue;
            }
            if( const std::optional<std::size_t> c_idx = dominant_urban_city( tile ) ) {
                const auto &all_cities = cities();
                const double d = *c_idx < all_cities.size() ?
                                 std::hypot( tile.x() - all_cities[*c_idx].position.x(),
                                             tile.y() - all_cities[*c_idx].position.y() ) : 0.0;
                city_exits[*c_idx].push_back( { center, i, *c_idx, d, false } );
            }
        }
    }
    for( std::size_t i = 0; i < mapped_count; ++i ) {
        const wide_route &route = routes[i];
        if( !route.controlled_access ) {
            continue;
        }
        const highway_stroke stroke = make_highway_stroke( route );
        if( stroke.length < 4.0 * road_span ) {
            continue;
        }
        constexpr double scan_step = road_span;
        const int steps = static_cast<int>( std::floor( stroke.length / scan_step ) );
        bool prev_inside = false;
        const auto record_outer_candidate = [&]( double start_along, int dir ) {
            for( int k = 5; k <= 16; ++k ) {
                const double cand_s = start_along + dir * k * road_span;
                if( cand_s < 260.0 || cand_s > stroke.length - 260.0 ) {
                    break;
                }
                const point cand = route.begin + point( std::lround( cand_s * stroke.east ),
                                                        std::lround( cand_s * stroke.south ) );
                const point_abs_omt tile = project_to<coords::omt>( point_abs_ms( cand ) );
                if( !in_urban_footprint( tile, 4 ) && in_urban_footprint( tile, 28 ) && dry( cand ) &&
                    !covered_by_viaduct( i, cand, viaduct_ramp ) ) {
                    const point_abs_omt edge_tile = project_to<coords::omt>( point_abs_ms(
                                                        route.begin + point( std::lround( start_along * stroke.east ),
                                                                std::lround( start_along * stroke.south ) ) ) );
                    if( const std::optional<std::size_t> c_idx = dominant_urban_city( edge_tile ) ) {
                        const auto &all_cities = cities();
                        const double d = *c_idx < all_cities.size() ?
                                         std::hypot( tile.x() - all_cities[*c_idx].position.x(),
                                                     tile.y() - all_cities[*c_idx].position.y() ) : 0.0;
                        city_exits[*c_idx].push_back( { cand, i, *c_idx, d, true } );
                    }
                    break;
                }
            }
        };
        for( int s = 0; s <= steps; ++s ) {
            const double along = s * scan_step;
            const point pt = route.begin + point( std::lround( along * stroke.east ),
                                                  std::lround( along * stroke.south ) );
            const bool now_in = in_urban_footprint( project_to<coords::omt>( point_abs_ms( pt ) ), 3 );
            if( now_in && !prev_inside && s > 0 ) {
                record_outer_candidate( along, -1 );
            } else if( !now_in && prev_inside ) {
                record_outer_candidate( ( s - 1 ) * scan_step, 1 );
            }
            prev_inside = now_in;
        }
    }
    struct outer_exit_spec {
        point center;
        std::size_t city_idx;
        bool synthetic;
    };
    struct synthetic_exit_plan {
        int city_side;
        point target_road;
    };
    std::vector<outer_exit_spec> chosen_perimeter_exits;
    std::set<point> approved_perimeter_ramps;
    std::map<point, synthetic_exit_plan> synthetic_exits;
    for( auto &pair : city_exits ) {
        const std::size_t c_idx = pair.first;
        const int cap = city_interchange_cap( c_idx );
        auto &cands = pair.second;
        std::sort( cands.begin(), cands.end(), []( const exit_candidate & l, const exit_candidate & r ) {
            if( l.synthetic != r.synthetic ) {
                return !l.synthetic; // Prefer real mapped crossroads before synthesized exits
            }
            if( l.dist_to_city != r.dist_to_city ) {
                return l.dist_to_city < r.dist_to_city;
            }
            return l.center < r.center;
        } );
        int count = 0;
        for( const exit_candidate &cand : cands ) {
            if( count >= cap ) {
                break;
            }
            const bool too_close = std::any_of( chosen_perimeter_exits.begin(),
            chosen_perimeter_exits.end(), [&]( const outer_exit_spec & ex ) {
                return std::hypot( ex.center.x - cand.center.x, ex.center.y - cand.center.y ) < 30.0 * road_span;
            } );
            if( too_close ) {
                continue;
            }
            if( cand.synthetic ) {
                bool near_mapped_cross = false;
                for( const std::size_t k : initial_highways.nearby_routes( cand.center ) ) {
                    const highway_stroke &st_cand = make_highway_stroke( routes[cand.highway_idx] );
                    const highway_stroke &st_other = initial_highways.strokes[k];
                    const double cross = st_cand.east * st_other.south - st_cand.south * st_other.east;
                    if( std::abs( cross ) >= 0.35 ) {
                        const point off = cand.center - routes[k].begin;
                        if( highway_distance( st_other, off.x, off.y ) < 22.0 * road_span ) {
                            near_mapped_cross = true;
                            break;
                        }
                    }
                }
                if( near_mapped_cross ) {
                    continue;
                }
                // Connect synthetic perimeter exits directly to the nearest dry city street or road
                // instead of floating dead-end bridge stubs in empty farmland.
                const highway_stroke st = make_highway_stroke( routes[cand.highway_idx] );
                const point_abs_omt cand_omt = project_to<coords::omt>( point_abs_ms( cand.center ) );
                constexpr int search_r = 28;
                const point_abs_omt win_org = cand_omt - point( search_r, search_r );
                const int win_side = 2 * search_r + 1;
                const auto local_net = road_network( win_org, win_side, win_side, city_streets );
                std::optional<point> best_target;
                int best_tier = 99;
                double best_score = std::numeric_limits<double>::max();
                const double min_clear = st.half_width + 7.5 * road_span;
                for( int ly = 0; ly < win_side; ++ly ) {
                    for( int lx = 0; lx < win_side; ++lx ) {
                        const road_cell &rc = local_net[ly * win_side + lx];
                        if( rc.connections == 0 || rc.lanes >= 4 || rc.mapped_wide_connections != 0 ) {
                            continue;
                        }
                        const point_abs_omt t_omt = win_org + point( lx, ly );
                        const point t_pt = t_omt.raw() * road_span + point( SEEX, SEEY );
                        if( !dry( t_pt ) || covered_by_viaduct( cand.highway_idx, t_pt ) ) {
                            continue;
                        }
                        const point offset_st = t_pt - routes[cand.highway_idx].begin;
                        if( highway_distance( st, offset_st.x, offset_st.y ) < min_clear ) {
                            continue;
                        }
                        const double dist = std::hypot( t_pt.x - cand.center.x, t_pt.y - cand.center.y );
                        if( dist > search_r * road_span ) {
                            continue;
                        }
                        const int tier = ( rc.arterial_connections != 0 || rc.mapped_connections != 0 ) ? 0 : 1;
                        const bool same_city = dominant_urban_city( t_omt ) == c_idx;
                        const double score = dist - ( same_city ? 6.0 * road_span : 0.0 );
                        if( tier < best_tier || ( tier == best_tier && score < best_score ) ) {
                            bool hw_blocked = false;
                            for( const std::size_t k : initial_highways.nearby_routes( t_pt ) ) {
                                if( routes[k].controlled_access ) {
                                    const highway_stroke &ost = initial_highways.strokes[k];
                                    const point off_o = t_pt - routes[k].begin;
                                    if( highway_distance( ost, off_o.x, off_o.y ) < ost.half_width + 4.0 * road_span ) {
                                        hw_blocked = true;
                                        break;
                                    }
                                }
                            }
                            if( hw_blocked ) {
                                continue;
                            }
                            best_tier = tier;
                            best_score = score;
                            best_target = t_pt;
                        }
                    }
                }
                if( !best_target ) {
                    continue;
                }
                const int city_side = ( ( best_target->y - cand.center.y ) * st.east -
                                        ( best_target->x - cand.center.x ) * st.south ) < 0 ? -1 : 1;
                const double half_reach = st.half_width + 200;
                const point reach( std::lround( -st.south * half_reach ),
                                   std::lround( st.east * half_reach ) );
                routes.push_back( { cand.center - reach, cand.center + reach, 2, false, 8 } );
                synthetic_exits.emplace( cand.center, synthetic_exit_plan{ city_side, *best_target } );
            }
            chosen_perimeter_exits.push_back( { cand.center, c_idx, cand.synthetic } );
            approved_perimeter_ramps.insert( cand.center );
            ++count;
        }
    }

    const highway_route_index route_index( routes, origin.raw() * road_span - point( 128, 128 ),
                                           ( origin.raw() + point( side, side ) ) * road_span + point( 128, 128 ) );
    const auto through = [&routes, &route_index]( point center, const highway_stroke & axis ) {
        int connected = 0;
        for( const int side : {
                 -1, 1
                 } ) {
            const point sample = center + point( std::lround( side * 120 * axis.east ),
                                                 std::lround( side * 120 * axis.south ) );
            const auto &nearby = route_index.nearby_routes( sample );
            if( std::any_of( nearby.begin(), nearby.end(), [&axis, sample, &routes,
                   &route_index]( std::size_t index ) {
            const wide_route &route = routes[index];
                const highway_stroke &stroke = route_index.strokes[index];
                const point offset = sample - route.begin;
                return std::abs( stroke.east * axis.east + stroke.south * axis.south ) > 0.9 &&
                       highway_distance( stroke, offset.x, offset.y ) < stroke.half_width;
            } ) ) {
                connected |= side < 0 ? 1 : 2;
            }
        }
        return connected;
    };
    struct corridor_crossing {
        point center;
        highway_stroke main_axis;
    };
    std::vector<corridor_crossing> kept_crossings;
    std::vector<std::size_t> candidate_j;
    for( int pass = 0; pass < 2; ++pass ) {
        for( std::size_t i = 0; i < mapped_count; ++i ) {
            if( !routes[i].controlled_access ) {
                continue;
            }
            const highway_stroke &a = route_index.strokes[i];
            for( const std::size_t j : route_index.crossing_candidates( routes[i], a ) ) {
                if( j <= i ) {
                    continue;
                }
                const highway_stroke &b = route_index.strokes[j];
                const double cross = a.east * b.south - a.south * b.east;
                if( std::abs( cross ) < 0.35 ) {
                    continue;
                }
                const bool priority = routes[j].controlled_access ||
                                      ( routes[j].lanes >= 4 && std::abs( cross ) >= 0.85 );
                if( ( pass == 0 ) != priority ) {
                    continue;
                }
                const point offset = routes[j].begin - routes[i].begin;
                const double along_a = ( offset.x * b.south - offset.y * b.east ) / cross;
                const double along_b = ( offset.x * a.south - offset.y * a.east ) / cross;
                const int extension = routes[j].controlled_access ? 1 : 2 * road_span;
                if( along_a < -1 || along_b < -extension || along_a > a.length + 1 ||
                    along_b > b.length + extension ) {
                    continue;
                }
                const point center = routes[i].begin + point( std::lround( along_a * a.east ),
                                     std::lround( along_a * a.south ) );
                if( !dry( center ) ) {
                    continue;
                }
                const int local_sides = through( center, b );
                if( through( center, a ) != 3 || local_sides != 3 ) {
                    continue;
                }
                const point_abs_omt center_omt = project_to<coords::omt>( point_abs_ms( center ) );
                const bool urban_interior = in_urban_footprint( center_omt, 2 );
                const bool is_perim_exit = std::any_of( approved_perimeter_ramps.begin(),
                approved_perimeter_ramps.end(), [&center]( const point & p ) {
                    return std::hypot( center.x - p.x, center.y - p.y ) < 8.0;
                } );
                if( !routes[j].controlled_access && !is_perim_exit ) {
                    const double min_sep = urban_interior ? 18.0 * road_span : 28.0 * road_span;
                    const bool too_dense = std::any_of( kept_crossings.begin(), kept_crossings.end(),
                    [&]( const corridor_crossing & kept ) {
                        if( std::abs( kept.main_axis.east * a.east + kept.main_axis.south * a.south ) < 0.85 ) {
                            return false;
                        }
                        const double lateral = std::abs( ( kept.center.y - center.y ) * a.east -
                                                         ( kept.center.x - center.x ) * a.south );
                        return lateral < a.half_width + road_span &&
                               std::hypot( kept.center.x - center.x, kept.center.y - center.y ) < min_sep;
                    } );
                    if( too_dense ) {
                        continue;
                    }
                    kept_crossings.push_back( { center, a } );
                    const double cross_span = ( a.half_width + highway_shoulder +
                                                ( b.half_width + highway_shoulder ) *
                                                std::abs( a.east * b.east + a.south * b.south ) ) / std::abs( cross );
                    if( covered_by_viaduct( i, center, viaduct_ramp * 0.5 + 2.0 * road_span + cross_span ) ) {
                        // Elevated viaduct (or its ramp approach) already handles grade separation here.
                        continue;
                    }
                }
                const bool elev_i = covered_by_viaduct( i, center );
                const bool elev_j = routes[j].controlled_access && covered_by_viaduct( j, center );
                const bool lift_a = routes[j].controlled_access && (
                                        elev_i != elev_j ? elev_i :
                                        ( routes[i].lanes > routes[j].lanes ||
                                          ( routes[i].lanes == routes[j].lanes &&
                                            std::tie( routes[i].begin, routes[i].end ) < std::tie( routes[j].begin, routes[j].end ) ) ) );
                const highway_stroke &upper = lift_a ? a : b;
                const highway_stroke &lower = lift_a ? b : a;
                const double dot = upper.east * lower.east + upper.south * lower.south;
                const double half_length =
                    ( lower.half_width + highway_shoulder +
                      ( upper.half_width + highway_shoulder ) * std::abs( dot ) ) / std::abs( cross ) +
                    road_span;
                if( routes[j].controlled_access && ( elev_i != elev_j ) ) {
                    // Viaduct already separates levels; emit a connections-only holder span for slip ramps.
                    wide_bridge_span conn_span;
                    conn_span.overpass = true;
                    conn_span.east = upper.east;
                    conn_span.south = upper.south;
                    const double st = conn_span.station( center );
                    const double nm = conn_span.across( center );
                    conn_span.low = st + 1.0;
                    conn_span.high = st - 1.0;
                    conn_span.across_low = nm;
                    conn_span.across_high = nm;
                    span_meta cmeta;
                    cmeta.center = center;
                    cmeta.a = routes[i];
                    cmeta.b = routes[j];
                    cmeta.local_sides = local_sides;
                    cmeta.connections_only = true;
                    push_span( std::move( conn_span ), cmeta );
                    continue;
                }
                constexpr double overpass_grade = 0.055;
                const auto recompute_approaches = []( wide_bridge_span & target ) {
                    target.low_approach = std::max( target.low_approach, 5.0 / overpass_grade );
                    target.high_approach = std::max( target.high_approach, 5.0 / overpass_grade );
                    for( int pass = 0; pass < 3; ++pass ) {
                        target.low_height = surface_elevation( point_abs_ms( target.at( target.low -
                                                               target.low_approach ) ) );
                        target.high_height = surface_elevation( point_abs_ms( target.at( target.high +
                                                                target.high_approach ) ) );
                        target.low_approach = std::max( target.low_approach,
                                                        ( target.deck_at( target.low ) - target.low_height ) / overpass_grade );
                        target.high_approach = std::max( target.high_approach,
                                                         ( target.deck_at( target.high ) - target.high_height ) / overpass_grade );
                    }
                    target.low_height = surface_elevation( point_abs_ms( target.at( target.low -
                                                           target.low_approach ) ) );
                    target.high_height = surface_elevation( point_abs_ms( target.at( target.high +
                                                            target.high_approach ) ) );
                };
                bool merged = false;
                bool blocked = false;
                for( std::size_t k = 0; k < spans.size(); ++k ) {
                    if( meta[k].is_viaduct || meta[k].connections_only ) {
                        continue;
                    }
                    const double dist = std::hypot( center.x - meta[k].center.x, center.y - meta[k].center.y );
                    wide_bridge_span &existing = spans[k];
                    const double mid_across = ( existing.across_low + existing.across_high ) / 2.0;
                    const bool same_axis = std::abs( existing.east * upper.east + existing.south * upper.south ) > 0.995
                                           &&
                                           std::abs( existing.across( center ) - mid_across ) <
                                           upper.half_width + highway_shoulder;
                    const double st = existing.station( center );
                    const double existing_mid = ( existing.low + existing.high ) / 2.0;
                    const double existing_half = ( existing.high - existing.low ) / 2.0;
                    if( same_axis && std::abs( st - existing_mid ) < existing_half + half_length + road_span ) {
                        existing.low = std::min( existing.low, st - half_length );
                        existing.high = std::max( existing.high, st + half_length );
                        existing.deck_height = std::max( existing.deck_height,
                                                         surface_elevation( point_abs_ms( center ) ) + 5.0 );
                        meta[k].is_perimeter_exit = meta[k].is_perimeter_exit || is_perim_exit;
                        meta[k].local_sides |= local_sides;
                        recompute_approaches( existing );
                        if( !routes[j].controlled_access && !meta[k].b.controlled_access &&
                            synthetic_exits.find( meta[k].center ) == synthetic_exits.end() ) {
                            const double low_end = ( ( meta[k].local_sides & 1 ) != 0 )
                                                   ? existing.low - existing.low_approach - 2 * road_span : existing.low;
                            const double high_end = ( ( meta[k].local_sides & 2 ) != 0 )
                                                    ? existing.high + existing.high_approach + 2 * road_span : existing.high;
                            existing.connections.clear();
                            existing.connections.push_back( { existing.at( low_end ), existing.at( high_end ),
                                                              routes[j].lanes, false, upper.half_width } );
                        }
                        merged = true;
                        break;
                    }
                    if( dist < 2 * road_span ) {
                        blocked = true;
                        break;
                    }
                }
                if( merged || blocked ) {
                    continue;
                }
                wide_bridge_span span;
                span.overpass = true;
                span.east = upper.east;
                span.south = upper.south;
                const double station = span.station( center );
                const double normal = span.across( center );
                span.low = station - half_length;
                span.high = station + half_length;
                span.across_low = normal - upper.half_width - highway_shoulder;
                span.across_high = normal + upper.half_width + highway_shoulder;
                span.deck_height = surface_elevation( point_abs_ms( center ) ) + 5;
                recompute_approaches( span );
                if( !routes[j].controlled_access ) {
                    const auto syn_it = synthetic_exits.find( center );
                    if( syn_it != synthetic_exits.end() ) {
                        const int cs = syn_it->second.city_side;
                        const double half_span_l = ( span.high - span.low ) * 0.5;
                        const double city_dist = half_span_l + ( cs < 0 ? span.low_approach : span.high_approach ) + 34.0;
                        const double opp_dist = half_span_l + ( cs < 0 ? span.high_approach : span.low_approach ) + 34.0;
                        const double mid_s = ( span.low + span.high ) * 0.5;
                        const point city_local = span.at( mid_s + cs * city_dist );
                        const point opp_local = span.at( mid_s - cs * opp_dist );
                        span.connections.push_back( { opp_local, city_local, routes[j].lanes, false,
                                                      upper.half_width } );
                        const point target_pt = syn_it->second.target_road;
                        const point elbow_a( target_pt.x, city_local.y );
                        const point elbow_b( city_local.x, target_pt.y );
                        const auto seg_clear = [&]( point p0, point p1 ) {
                            for( int s = 1; s <= 4; ++s ) {
                                const double frac = s / 4.0;
                                const point sp( std::lround( p0.x + frac * ( p1.x - p0.x ) ),
                                                std::lround( p0.y + frac * ( p1.y - p0.y ) ) );
                                if( !dry( sp ) ) {
                                    return false;
                                }
                                const point off = sp - routes[i].begin;
                                if( highway_distance( a, off.x, off.y ) < a.half_width + highway_shoulder + 12.0 ) {
                                    return false;
                                }
                            }
                            return true;
                        };
                        const bool orth_ok_a = std::abs( city_local.x - target_pt.x ) > 12 &&
                                               std::abs( city_local.y - target_pt.y ) > 12 &&
                                               seg_clear( city_local, elbow_a ) && seg_clear( elbow_a, target_pt );
                        const bool orth_ok_b = std::abs( city_local.x - target_pt.x ) > 12 &&
                                               std::abs( city_local.y - target_pt.y ) > 12 &&
                                               seg_clear( city_local, elbow_b ) && seg_clear( elbow_b, target_pt );
                        if( orth_ok_a || orth_ok_b ) {
                            const point elbow = ( !orth_ok_b || ( orth_ok_a &&
                                                                  std::hypot( elbow_a.x - center.x, elbow_a.y - center.y ) >=
                                                                  std::hypot( elbow_b.x - center.x, elbow_b.y - center.y ) ) ) ?
                                                elbow_a : elbow_b;
                            span.connections.push_back( { city_local, elbow, 2, false, upper.half_width } );
                            span.connections.push_back( { elbow, target_pt, 2, false, upper.half_width } );
                        } else {
                            span.connections.push_back( { city_local, target_pt, 2, false, upper.half_width } );
                        }
                    } else {
                        const double low_end = ( ( local_sides & 1 ) != 0 )
                                               ? span.low - span.low_approach - 2 * road_span : span.low;
                        const double high_end = ( ( local_sides & 2 ) != 0 )
                                                ? span.high + span.high_approach + 2 * road_span : span.high;
                        span.connections.push_back( { span.at( low_end ), span.at( high_end ),
                                                      routes[j].lanes, false, upper.half_width } );
                    }
                }
                span_meta smeta;
                smeta.center = center;
                smeta.a = routes[i];
                smeta.b = routes[j];
                smeta.local_sides = local_sides;
                smeta.is_perimeter_exit = is_perim_exit;
                push_span( std::move( span ), smeta );
            }
        }
    }
    const auto append_bezier_ramp = []( std::vector<wide_route> &out, const point & p0,
                                        const point & p1, const point & p2, const point & p3,
    int half_width, int segments ) {
        point previous = p0;
        for( int step = 1; step <= segments; ++step ) {
            const double t = static_cast<double>( step ) / segments;
            const double u = 1.0 - t;
            const point next(
                std::lround( u * u * u * p0.x + 3.0 * u * u * t * p1.x +
                             3.0 * u * t * t * p2.x + t * t * t * p3.x ),
                std::lround( u * u * u * p0.y + 3.0 * u * u * t * p1.y +
                             3.0 * u * t * t * p2.y + t * t * t * p3.y ) );
            if( previous != next ) {
                out.push_back( { previous, next, 2, false, half_width, true, false, false } );
            }
            previous = next;
        }
    };
    const auto append_auxiliary_taper = []( std::vector<wide_route> &out, const point & center,
                                            const highway_stroke & axis, double station_anchor,
                                            int along, int normal_side, int aux_half_width,
    double parallel_len, double taper_len ) {
        const auto pt = [&]( double along_s, double across_n ) {
            return center + point(
                       std::lround( along_s * axis.east - across_n * axis.south ),
                       std::lround( along_s * axis.south + across_n * axis.east ) );
        };
        // Smooth outer acceleration / deceleration auxiliary lane hugging the mainline edge.
        const double outer_offset = normal_side * ( axis.half_width + aux_half_width - 2 );
        const double inner_offset = normal_side * std::max( 3, axis.half_width - 2 );
        const point nose = pt( station_anchor, outer_offset );
        const point parallel_end = pt( station_anchor + along * parallel_len, outer_offset );
        const point taper_end = pt( station_anchor + along * ( parallel_len + taper_len ),
                                    inner_offset );
        if( nose != parallel_end ) {
            out.push_back( { nose, parallel_end, 2, false, aux_half_width, true, false, true } );
        }
        if( parallel_end != taper_end ) {
            out.push_back( { parallel_end, taper_end, 2, false, std::max( 3, aux_half_width - 1 ),
                             true, false, true } );
        }
        return nose;
    };
    for( std::size_t i = 0; i < spans.size(); ++i ) {
        wide_bridge_span &span = spans[i];
        const span_meta &smeta = meta[i];
        if( smeta.is_viaduct ) {
            continue;
        }
        const point center = smeta.center;
        if( smeta.b.controlled_access ) {
            // System interchange between two n*24 controlled-access freeways:
            // build four sweeping outer directional slip ramps plus inner cloverleaf loops
            // with acceleration/deceleration auxiliary lanes on both freeways.
            const highway_stroke main_a = make_highway_stroke( smeta.a );
            const highway_stroke main_b = make_highway_stroke( smeta.b );
            const double cross_ab = main_a.east * main_b.south - main_a.south * main_b.east;
            if( std::abs( cross_ab ) < 0.35 ) {
                continue;
            }
            const double span_len = smeta.connections_only ?
                                    ( 2.0 * ( std::max( main_a.half_width, main_b.half_width ) +
                                              highway_shoulder + road_span / 2.0 ) / std::abs( cross_ab ) ) :
                                    ( span.high - span.low );
            const double overpass_clear = ( smeta.connections_only ? ( 5.0 / 0.055 ) :
                                            std::max( span.low_approach, span.high_approach ) ) +
                                          span_len / 2.0 + 28.0;
            const double slip_anchor = std::max( 165.0, overpass_clear );
            const double loop_anchor = std::max( 95.0,
                                                 span_len / 2.0 +
                                                 std::max( main_a.half_width, main_b.half_width ) + 32.0 );
            for( const int sa : {
                     -1, 1
                     } ) {
                for( const int sb : {
                         -1, 1
                         } ) {
                    // Normal side of axis A facing toward +sb * main_b
                    const double b_on_a_normal = sb * ( main_b.south * main_a.east -
                                                        main_b.east * main_a.south );
                    const int na = b_on_a_normal < 0 ? -1 : 1;
                    // Normal side of axis B facing toward +sa * main_a
                    const double a_on_b_normal = sa * ( main_a.south * main_b.east -
                                                        main_a.east * main_b.south );
                    const int nb = a_on_b_normal < 0 ? -1 : 1;
                    const point nose_a = append_auxiliary_taper(
                                             span.connections, center, main_a, sa * slip_anchor, sa, na, 5, 48.0, 36.0 );
                    const point nose_b = append_auxiliary_taper(
                                             span.connections, center, main_b, sb * slip_anchor, sb, nb, 5, 48.0, 36.0 );
                    const point ctrl_a = nose_a - point( std::lround( sa * 85.0 * main_a.east ),
                                                         std::lround( sa * 85.0 * main_a.south ) );
                    const point ctrl_b = nose_b - point( std::lround( sb * 85.0 * main_b.east ),
                                                         std::lround( sb * 85.0 * main_b.south ) );
                    const point mid( ( nose_a.x + ctrl_a.x + ctrl_b.x + nose_b.x ) / 4,
                                     ( nose_a.y + ctrl_a.y + ctrl_b.y + nose_b.y ) / 4 );
                    if( dry( mid ) ) {
                        append_bezier_ramp( span.connections, nose_a, ctrl_a, ctrl_b, nose_b, 5, 24 );
                    }

                    // Inner cloverleaf loop in alternate quadrants for full left-turn transitions.
                    if( sa * sb > 0 ) {
                        const double loop_r = 56.0;
                        const point lp_a = center + point(
                                               std::lround( sa * loop_anchor * main_a.east -
                                                            na * ( main_a.half_width + 3 ) * main_a.south ),
                                               std::lround( sa * loop_anchor * main_a.south +
                                                            na * ( main_a.half_width + 3 ) * main_a.east ) );
                        const point lp_b = center + point(
                                               std::lround( sb * loop_anchor * main_b.east -
                                                            nb * ( main_b.half_width + 3 ) * main_b.south ),
                                               std::lround( sb * loop_anchor * main_b.south +
                                                            nb * ( main_b.half_width + 3 ) * main_b.east ) );
                        const point apex = center + point(
                                               std::lround( sa * ( loop_anchor + loop_r ) * main_a.east +
                                                            sb * ( loop_anchor + loop_r ) * main_b.east ),
                                               std::lround( sa * ( loop_anchor + loop_r ) * main_a.south +
                                                            sb * ( loop_anchor + loop_r ) * main_b.south ) );
                        if( dry( apex ) ) {
                            const point l_ctrl1 = lp_a + point(
                                                      std::lround( sa * 44.0 * main_a.east - na * 24.0 * main_a.south ),
                                                      std::lround( sa * 44.0 * main_a.south + na * 24.0 * main_a.east ) );
                            const point l_ctrl2 = apex + point(
                                                      std::lround( sb * 28.0 * main_b.east ),
                                                      std::lround( sb * 28.0 * main_b.south ) );
                            const point l_ctrl3 = apex + point(
                                                      std::lround( sa * 28.0 * main_a.east ),
                                                      std::lround( sa * 28.0 * main_a.south ) );
                            const point l_ctrl4 = lp_b + point(
                                                      std::lround( sb * 44.0 * main_b.east - nb * 24.0 * main_b.south ),
                                                      std::lround( sb * 44.0 * main_b.south + nb * 24.0 * main_b.east ) );
                            append_bezier_ramp( span.connections, lp_a, l_ctrl1, l_ctrl2, apex, 4, 16 );
                            append_bezier_ramp( span.connections, apex, l_ctrl3, l_ctrl4, lp_b, 4, 16 );
                        }
                    }
                }
            }
            if( !in_urban_footprint( project_to<coords::omt>( point_abs_ms( center ) ), 2 ) ) {
                const double access_station = slip_anchor + 220.0;
                for( const int normal_side : {
                         -1, 1
                         } ) {
                    const double offset = normal_side * ( main_a.half_width + 120.0 );
                    const point local = center + point(
                                            std::lround( access_station * main_a.east - offset * main_a.south ),
                                            std::lround( access_station * main_a.south + offset * main_a.east ) );
                    const auto road = rural_ramp_road( local, smeta.a, origin, side, network, water );
                    if( road.empty() ) {
                        continue;
                    }
                    span.ramp_outlets.push_back( {
                        project_to<coords::omt>( point_abs_ms( local ) ),
                        point_abs_ms( local ), true
                    } );
                    for( std::size_t step = 1; step < road.size(); ++step ) {
                        span.connections.push_back( { road[step - 1], road[step], 2, false, 8 } );
                    }
                    for( const int along : {
                             -1, 1
                             } ) {
                        const double station = access_station + along * 110.0;
                        const point nose = append_auxiliary_taper( span.connections, center, main_a,
                                           station, along, normal_side, 5, 36.0, 72.0 );
                        const point control = nose - point( std::lround( along * 70.0 * main_a.east ),
                                                            std::lround( along * 70.0 * main_a.south ) );
                        const point approach = local + point( std::lround( along * 35.0 * main_a.east ),
                                                              std::lround( along * 35.0 * main_a.south ) );
                        append_bezier_ramp( span.connections, nose, control, approach, local, 5, 20 );
                    }
                }
            }
            continue;
        }
        const highway_stroke main = make_highway_stroke( smeta.a );
        const point_abs_omt center_tile = project_to<coords::omt>( point_abs_ms( center ) );
        const bool in_city = in_urban_footprint( center_tile, 2 );
        const bool in_outer_ring = !in_city && in_urban_footprint( center_tile, 28 );
        // Inside cities: zero freeway-to-street ramp interchanges.
        // City outer ring: only the 1-4 selected perimeter exits per city.
        // Rural countryside: spaced mapped rural crossroads + highway service sites.
        if( in_city ) {
            continue;
        }
        bool ramps = true;
        if( in_outer_ring ) {
            ramps = smeta.is_perimeter_exit;
        } else {
            constexpr int spacing = 128;
            const point tile = center_tile.raw();
            const point cell = divide_xy_round_to_minus_infinity( tile, spacing ) * spacing;
            const point target = ( cell + point( spacing / 2, spacing / 2 ) ) * road_span;
            const double score = std::hypot( center.x - target.x, center.y - target.y );
            for( std::size_t j = 0; j < spans.size(); ++j ) {
                if( i == j || meta[j].is_viaduct || meta[j].connections_only || meta[j].b.controlled_access ) {
                    continue;
                }
                const highway_stroke other = make_highway_stroke( meta[j].a );
                const point other_tile = project_to<coords::omt>( point_abs_ms( meta[j].center ) ).raw();
                const double other_score = std::hypot( meta[j].center.x - target.x,
                                                       meta[j].center.y - target.y );
                const double across = ( meta[j].center.y - center.y ) * main.east - ( meta[j].center.x -
                                      center.x ) * main.south;
                if( std::abs( main.east * other.east + main.south * other.south ) > 0.99 &&
                    std::abs( across ) < main.half_width &&
                    divide_xy_round_to_minus_infinity( other_tile, spacing ) * spacing == cell &&
                    ( other_score < score || ( other_score == score && meta[j].center < center ) ) ) {
                    ramps = false;
                    break;
                }
            }
        }
        if( !ramps ) {
            continue;
        }
        const int sides_mask = smeta.local_sides;
        for( const int exit_side : {
                 -1, 1
                 } ) {
            if( exit_side < 0 ? ( sides_mask & 1 ) == 0 : ( sides_mask & 2 ) == 0 ) {
                continue;
            }
            const double local_distance = ( span.high - span.low ) / 2 +
                                          ( exit_side < 0 ? span.low_approach : span.high_approach ) + 34;
            const point local = span.at( ( span.low + span.high ) / 2 + exit_side * local_distance );
            const std::vector<point> road = rural_ramp_road( local, smeta.a, origin, side,
                                            network, water );
            if( dry( local ) ) {
                span.ramp_outlets.push_back( {
                    project_to<coords::omt>( point_abs_ms( local ) ),
                    point_abs_ms( local ), false
                } );
            }
            // Both terminals already share the crossing road. A missing extension must not
            // delete one half of the interchange when only the other side has nearby streets.
            for( std::size_t step = 1; step < road.size(); ++step ) {
                span.connections.push_back( { road[step - 1], road[step], 2, false, 8 } );
            }
            const int normal_side = ( ( local.y - center.y ) * main.east - ( local.x - center.x ) * main.south )
                                    < 0 ? -1 : 1;
            const double local_station = ( local.x - center.x ) * main.east + ( local.y - center.y ) *
                                         main.south;
            const double bridge_half = ( span.high - span.low ) * 0.5;
            const double min_nose_offset = bridge_half * std::abs( main.east * span.east +
                                           main.south * span.south ) + 95.0;
            const double nose_offset = std::max( 165.0, min_nose_offset );
            for( const int along : {
                     -1, 1
                     } ) {
                const double anchor_s = along < 0 ?
                                        std::min( local_station - 165.0, -nose_offset ) :
                                        std::max( local_station + 165.0, nose_offset );
                const point nose = append_auxiliary_taper(
                                       span.connections, center, main, anchor_s,
                                       along, normal_side, 4, 48.0, 32.0 );
                // Offset ramp terminal slightly along the mainline axis and flare smoothly
                // into the crossing local road so incoming and outgoing ramps don't pinch head-on.
                const point terminal = local + point( std::lround( along * 5.0 * main.east ),
                                                      std::lround( along * 5.0 * main.south ) );
                const point control_a = nose - point( std::lround( along * 72.0 * main.east ),
                                                      std::lround( along * 72.0 * main.south ) );
                const point control_b = terminal + point(
                                            std::lround( along * 46.0 * main.east + normal_side * 12.0 * main.south ),
                                            std::lround( along * 46.0 * main.south - normal_side * 12.0 * main.east ) );
                append_bezier_ramp( span.connections, nose, control_a, control_b, terminal, 4, 24 );
                // Flared junction apron joining the ramp terminal cleanly into the local road.
                span.connections.push_back( { terminal, local, 2, false, 5, true, false, false } );
            }
        }
    }
    for( const auto &service_route : service_routes ) {
        const point &center = service_route.first;
        const highway_stroke main = make_highway_stroke( service_route.second );
        if( std::any_of( spans.begin(), spans.end(), [&center]( const wide_bridge_span & span ) {
        return span.contains( center, 360.0 );
        } ) ) {
            continue;
        }
        for( const int side : {
                 -1, 1
                 } ) {
            const point normal( std::lround( -main.south * side ),
                                std::lround( main.east * side ) );
            const point facing = std::abs( main.south ) > std::abs( main.east ) ?
                                 point( normal.x > 0 ? -1 : 1, 0 ) :
                                 point( 0, normal.y > 0 ? -1 : 1 );
            const double setback = main.half_width + 4.0 * road_span;
            const point plot = center + point( std::lround( -main.south * side * setback ),
                                               std::lround( main.east * side * setback ) );
            const point_abs_omt lot = project_to<coords::omt>( point_abs_ms( plot ) );
            const std::uint32_t key = static_cast<std::uint32_t>( center.x ) ^
                                      street_hash( static_cast<std::uint32_t>( center.y ) );
            static const std::array<overmap_special_id, 4> buildings = {
                overmap_special_Gas_Station, overmap_special_Rural_Gas_Station,
                overmap_special_Rest_Area, overmap_special_s_lot
            };
            const overmap_special_id &building = buildings[( street_hash( key ) + side ) % buildings.size()];
            const bool large = building.str() == "Gas Station" || building.str() == "Rest_Area";
            const int plot_width = large ? 2 : 1;
            const int aisle = building.str() == "Gas Station" ? 24 :
                              building.str() == "Rest_Area" ? 18 :
                              building.str() == "s_lot" ? 11 : 2;
            const om_direction::type rotation = facing.x > 0 ? om_direction::type::east :
                                                facing.x < 0 ? om_direction::type::west :
                                                facing.y > 0 ? om_direction::type::south : om_direction::type::north;
            const point corner = facing.x > 0 ? point( road_span - 1, 0 ) :
                                 facing.x < 0 ? point( 0, road_span - 1 ) :
                                 facing.y > 0 ? point( road_span - 1, road_span - 1 ) : point::zero;
            const auto absolute = [&]( point local ) {
                return project_to<coords::ms>( lot ) + corner + om_direction::rotate( local, rotation );
            };
            highway_service_site site{ lot, facing, building, {}, {
                    absolute( point( 0, aisle ) ), absolute( point( plot_width * road_span - 1, aisle ) )
                } };
            for( int y = 0; y < plot_width; ++y ) {
                for( int x = 0; x < plot_width; ++x ) {
                    site.lots.push_back( lot + om_direction::rotate( point( x, y ), rotation ) );
                }
            }
            wide_bridge_span service;
            service.overpass = true;
            service.east = main.east;
            service.south = main.south;
            const double station = service.station( center );
            service.low = station + 1.0;
            service.high = station - 1.0;
            service.across_low = service.across_high = service.across( center );
            const point plot_axis( -facing.y, facing.x );
            const double alignment = plot_axis.x * main.east + plot_axis.y * main.south;
            for( const int along : {
                     -1, 1
                     } ) {
                const int mouth = along * alignment > 0 ? 1 : 0;
                const point terminal = site.mouths[mouth].raw();
                const point outward = plot_axis * ( mouth == 0 ? -1 : 1 );
                const point nose = append_auxiliary_taper( service.connections, center, main,
                                   along * 240.0, along, side, 3, 64.0, 48.0 );
                const point control_a = nose - point( std::lround( along * 80.0 * main.east ),
                                                      std::lround( along * 80.0 * main.south ) );
                const point control_b = terminal + outward * 64;
                append_bezier_ramp( service.connections, nose, control_a, control_b, terminal, 3, 32 );
            }
            const bool dry_access = std::all_of( service.connections.begin(), service.connections.end(),
            [&dry]( const wide_route & access ) {
                return dry( access.begin ) && dry( access.end );
            } );
            if( !dry_access || !std::all_of( site.lots.begin(), site.lots.end(),
            [&dry]( point_abs_omt tile ) {
            return dry( project_to<coords::ms>( tile ).raw() + point( SEEX, SEEY ) );
            } ) ) {
                continue;
            }
            service.service_sites.push_back( std::move( site ) );
            spans.push_back( std::move( service ) );
        }
    }
}

using bridge_spans = std::vector<wide_bridge_span>;
using bridge_span_owner = std::shared_ptr<const bridge_spans>;

bridge_span_owner highway_plans_at( point_abs_omt bucket, bool city_streets )
{
    static lru_cache<tripoint, bridge_span_owner> cache;
    const tripoint key( bucket.raw(), city_streets ? 1 : 0 );
    if( const auto found = cache.get( key, {} ) ) {
        return found;
    }
    std::vector<wide_bridge_span> plans;
    append_highway_overpasses( plans, bucket, city_streets );
    plans.erase( std::remove_if( plans.begin(), plans.end(), [bucket]( const wide_bridge_span & span ) {
        const point center = project_to<coords::omt>( point_abs_ms( span.at( (
                                 span.low + span.high ) / 2 ) ) ).raw();
        return divide_xy_round_to_minus_infinity( center, 64 ) * 64 != bucket.raw();
    } ), plans.end() );
    const bridge_span_owner result = std::make_shared<bridge_spans>( std::move( plans ) );
    cache.insert( 512, key, result );
    return result;
}

bridge_span_owner wide_bridge_spans_at( point_abs_omt tile,
                                        bool mapped, bool arterials )
{
    static lru_cache<tripoint, bridge_span_owner> cache;
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), 64 ) * 64;
    const tripoint key( bucket, static_cast<int>( mapped ) + 2 * static_cast<int>( arterials ) );
    if( const auto found = cache.get( key, {} ) ) {
        return found;
    }
    auto spans = collect_wide_bridge_spans( point_abs_omt( bucket ), mapped, arterials );
    if( mapped ) {
        for( int y = -64; y <= 64; y += 64 ) {
            for( int x = -64; x <= 64; x += 64 ) {
                const bridge_span_owner plans = highway_plans_at( point_abs_omt( bucket + point( x, y ) ),
                                                arterials );
                spans.insert( spans.end(), plans->begin(), plans->end() );
            }
        }
    }
    const bridge_span_owner result = std::make_shared<bridge_spans>( std::move( spans ) );
    cache.insert( 256, key, result );
    return result;
}

constexpr double embankment_skirt_width = 16.0;

struct centerline_bridge_sample {
    bool covered = false;
    double height = 0.0;
    double ramp = std::numeric_limits<double>::max();
};

struct wide_bridge_query {
    bridge_span_owner owner;
    std::vector<const wide_bridge_span *> candidates;
    std::vector<const wide_bridge_span *> skirt_candidates;

    wide_bridge_query( point_abs_omt tile, bool mapped, bool arterials ) :
        owner( wide_bridge_spans_at( tile, mapped, arterials ) ) {
        const point center = project_to<coords::ms>( tile ).raw() + point( SEEX, SEEY );
        const double candidate_radius = std::hypot( SEEX, SEEY ) + 2.0;
        const double skirt_radius = candidate_radius + embankment_skirt_width;
        for( const wide_bridge_span &span : *owner ) {
            if( span.contains( center, candidate_radius ) ) {
                candidates.push_back( &span );
            }
            if( span.contains( center, skirt_radius ) ) {
                skirt_candidates.push_back( &span );
            }
        }
    }

    centerline_bridge_sample centerline_sample( const wide_route &route, point p,
            double ground ) const {
        centerline_bridge_sample result{ false, ground, std::numeric_limits<double>::max() };
        std::optional<double> elevation;
        for( const wide_bridge_span *span : skirt_candidates ) {
            if( !span->contains( p ) || !span->carries( route ) ) {
                continue;
            }
            const double h = span->height_at( p, ground );
            if( !elevation || h > *elevation ) {
                elevation = h;
            }
            const double band = std::abs( span->east ) + std::abs( span->south );
            const double along = span->station( p );
            double end_dist = std::numeric_limits<double>::max();
            if( span->has_low_ramp ) {
                end_dist = std::min( end_dist, ( along - span->low ) / band );
            }
            if( span->has_high_ramp ) {
                end_dist = std::min( end_dist, ( span->high - along ) / band );
            }
            result.ramp = std::min( result.ramp, end_dist );
        }
        if( elevation ) {
            result.covered = true;
            result.height = *elevation;
        }
        return result;
    }

    double ramp_distance( const wide_route &route, point p ) const {
        double result = std::numeric_limits<double>::lowest();
        for( const wide_bridge_span *span : candidates ) {
            if( span->contains( p ) && span->carries( route ) ) {
                const double band = std::abs( span->east ) + std::abs( span->south );
                result = std::max( result, span->ramp_distance( p ) / band );
            }
        }
        return result;
    }

    bool replaces( const wide_route &route, const highway_stroke &stroke, point p ) const {
        if( std::any_of( candidates.begin(), candidates.end(), [&]( const wide_bridge_span * span ) {
        return span->contains( p ) && span->carries( route );
        } ) ) {
            return false;
        }
        return std::any_of( candidates.begin(), candidates.end(), [&]( const wide_bridge_span * span ) {
            const double mid = ( span->across_low + span->across_high ) * 0.5;
            const double half = ( span->across_high - span->across_low ) * 0.5;
            return !span->overpass && span->contains( p ) && !span->carries( route ) &&
                   std::abs( span->across( route.begin ) - mid ) < half &&
                   std::abs( stroke.east * span->east + stroke.south * span->south ) > 0.7;
        } );
    }
};

std::size_t masked_diagonal_bridge_links( point_abs_omt tile, std::size_t links,
        const road_cell &cell, const std::vector<const wide_bridge_span *> &spans,
        std::size_t *elbow_only = nullptr )
{
    if( elbow_only != nullptr ) {
        *elbow_only = 0;
    }
    const std::size_t narrow = links & cell.mapped_narrow_connections;
    if( narrow == 0 || spans.empty() ) {
        return links;
    }
    const point center = tile.raw() * road_span + point( SEEX, SEEY );
    std::size_t masked = links;
    for( const om_direction::type dir : om_direction::all ) {
        if( !om_lines::has_segment( narrow, dir ) ) {
            continue;
        }
        const point_abs_omt neighbor_tile = tile + om_direction::displace( dir );
        const point nbr_center = neighbor_tile.raw() * road_span + point( SEEX, SEEY );
        // Test the shared edge midpoint symmetrically so both OMT endpoints agree on masking.
        const point midpoint = ( center + nbr_center ) / 2;
        for( const wide_bridge_span *span : spans ) {
            if( span->overpass || std::abs( span->east ) <= 0.05 ||
                std::abs( span->south ) <= 0.05 ) {
                continue;
            }
            if( !span->contains( center, road_span ) || !span->contains( nbr_center, road_span ) ) {
                continue;
            }
            if( span->contains( midpoint, 4.0 ) ||
                ( span->contains( center, 2.0 ) && span->contains( nbr_center, 2.0 ) ) ) {
                masked &= ~om_lines::set_segment( 0, dir );
                break;
            }
            const bool tile_in = span->contains( center, 2.0 );
            const bool nbr_in = span->contains( nbr_center, 2.0 );
            if( tile_in == nbr_in ) {
                continue;
            }
            // Also mask off-axis Manhattan staircase elbows wrapping around a diagonal bridge span.
            const double ext_low = span->has_low_ramp ? span->low_approach : 0.0;
            const double ext_high = span->has_high_ramp ? span->high_approach : 0.0;
            const double mid_st = span->station( midpoint );
            if( mid_st < span->low - ext_low + road_span * 0.5 ||
                mid_st > span->high + ext_high - road_span * 0.5 ) {
                continue;
            }
            const point_abs_omt outer_omt = tile_in ? neighbor_tile : tile;
            const point_abs_omt inner_omt = tile_in ? tile : neighbor_tile;
            const om_direction::type to_inner = tile_in ? om_direction::opposite( dir ) : dir;
            const std::size_t outer_narrow =
                ( outer_omt == tile ? cell : road_network( outer_omt, 1, 1 ).front() ).mapped_narrow_connections;
            if( !om_lines::has_segment( outer_narrow, to_inner ) ||
                om_lines::has_segment( outer_narrow, om_direction::opposite( to_inner ) ) ) {
                continue;
            }
            const om_direction::type perp_a = om_direction::turn_left( to_inner );
            const om_direction::type perp_b = om_direction::turn_right( to_inner );
            const auto partner_in_span = [&]( om_direction::type perp_dir ) {
                if( !om_lines::has_segment( outer_narrow, perp_dir ) ) {
                    return false;
                }
                const point partner = ( outer_omt + om_direction::displace( perp_dir ) ).raw() * road_span +
                                      point( SEEX, SEEY );
                return ( outer_omt + om_direction::displace( perp_dir ) ) != inner_omt &&
                       span->contains( partner, 2.0 );
            };
            if( partner_in_span( perp_a ) || partner_in_span( perp_b ) ) {
                const std::size_t bit = om_lines::set_segment( 0, dir );
                masked &= ~bit;
                if( elbow_only != nullptr && !tile_in ) {
                    *elbow_only |= bit;
                }
                break;
            }
        }
    }
    return masked;
}

template<typename Visitor>
void visit_local_road_routes( point_abs_omt origin, int width, int height,
                              bool mapped, bool city_streets, bool use_placed_streets,
                              const Visitor &visit )
{
    const auto network = road_network( origin, width, height, city_streets );
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const road_cell &cell = network[y * width + x];
            std::size_t links = ( cell.street_connections | cell.mapped_narrow_connections ) &
                                ~cell.arterial_connections;
            const point_abs_omt tile = origin + point( x, y );
            if( use_placed_streets ) {
                const oter_id &terrain = overmap_buffer.ter_existing( tripoint_abs_omt( tile, 0 ) );
                if( terrain ) {
                    const oter_type_str_id type = terrain->get_type_id();
                    if( type == oter_type_road || type == oter_type_atlas_road_bridge ) {
                        links = terrain->get_line() & ~cell.arterial_connections;
                        if( !is_viaduct_underpass( tile, terrain ) ) {
                            links &= ~cell.mapped_wide_connections;
                        }
                    } else if( type == oter_type_bridge ) {
                        links = 0;
                    } else {
                        std::size_t connected = 0;
                        for( const om_direction::type dir : om_direction::all ) {
                            if( !om_lines::has_segment( links, dir ) ) {
                                continue;
                            }
                            const point_abs_omt nbr_tile = tile + om_direction::displace( dir );
                            const oter_id &neighbor = overmap_buffer.ter_existing(
                                                          tripoint_abs_omt( nbr_tile, 0 ) );
                            if( neighbor &&
                                ( neighbor->get_type_id() == oter_type_road ||
                                  neighbor->get_type_id() == oter_type_atlas_road_bridge ) &&
                                om_lines::has_segment( neighbor->get_line(), om_direction::opposite( dir ) ) ) {
                                connected = om_lines::set_segment( connected, dir );
                            }
                        }
                        links = connected;
                    }
                    if( mapped && ( links & cell.mapped_narrow_connections ) != 0 ) {
                        const bridge_span_owner owner = wide_bridge_spans_at( tile, mapped, city_streets );
                        if( !owner->empty() ) {
                            const point tile_center = tile.raw() * road_span + point( SEEX, SEEY );
                            std::vector<const wide_bridge_span *> spans;
                            for( const wide_bridge_span &s : *owner ) {
                                if( s.contains( tile_center, road_span ) ) {
                                    spans.push_back( &s );
                                }
                            }
                            links = masked_diagonal_bridge_links( tile, links, cell, spans );
                        }
                    }
                }
            }
            const point center = tile.raw() * road_span + point( SEEX, SEEY );
            int link_count = 0;
            for( const om_direction::type dir : om_direction::all ) {
                if( om_lines::has_segment( links, dir ) ) {
                    ++link_count;
                }
            }
            for( const om_direction::type dir : om_direction::all ) {
                if( om_lines::has_segment( links, dir ) ) {
                    const point edge = center + om_direction::displace( dir ).raw() * SEEX;
                    const bool dead_end = use_placed_streets && link_count == 1;
                    visit( wide_route{ std::min( center, edge ), std::max( center, edge ), 2, false, 8,
                                       false, false, false,
                                       dead_end &&center < edge, dead_end &&edge < center } );
                }
            }
        }
    }
}

double wide_road_height( point_abs_ms center, point_abs_ms position, bool mapped, bool arterials,
                         const wide_route *route = nullptr, const wide_bridge_query *query = nullptr )
{
    const double ground = surface_elevation( center );
    const auto height = [position, route,
              ground]( const wide_bridge_span & span ) -> std::optional<double> {
        if( span.contains( position.raw() ) && ( route ? span.carries( *route ) : !span.overpass ) )
        {
            return span.height_at( position.raw(), ground );
        }
        return std::nullopt;
    };
    std::optional<double> elevation;
    if( query ) {
        for( const wide_bridge_span *span : query->candidates ) {
            if( const auto result = height( *span ) ) {
                elevation = elevation ? std::max( *elevation, *result ) : *result;
            }
        }
    } else {
        const bridge_span_owner spans = wide_bridge_spans_at( project_to<coords::omt>( position ), mapped,
                                        arterials );
        for( const wide_bridge_span &span : *spans ) {
            if( const auto result = height( span ) ) {
                elevation = elevation ? std::max( *elevation, *result ) : *result;
            }
        }
    }
    return elevation.value_or( ground );
}

struct embankment_sample {
    double sum = 0.0;
    double weight = 0.0;
    double max_inf = 0.0;
    double lift_sum = 0.0;
    double lift_weight = 0.0;
    double max_lift_inf = 0.0;

    bool accumulate( point absolute, const wide_route &route, const highway_stroke &stroke,
                     double distance, int corridor, const wide_bridge_query &query ) {
        const double along = std::clamp( ( absolute.x + 0.5 - route.begin.x ) * stroke.east +
                                         ( absolute.y + 0.5 - route.begin.y ) * stroke.south,
                                         0.0, stroke.length );
        const point projected = route.begin + point( std::lround( along * stroke.east ),
                                std::lround( along * stroke.south ) );
        const double proj_ground = surface_elevation( point_abs_ms( projected ) );
        // Sample bridge elevation and ramp distance on the centerline so lateral falloff
        // outside the deck tracks the deck's ramp state rather than off-deck non-coverage.
        const centerline_bridge_sample bridge =
            query.centerline_sample( route, projected, proj_ground );
        if( bridge.covered && bridge.ramp >= 2.0 ) {
            if( distance < corridor ||
                bridge.ramp >= 2.0 + embankment_skirt_width / 1.35 ) {
                return false;
            }
        }
        const double h = bridge.height;
        const double lift = h - proj_ground;
        const double lateral_excess = std::max( 0.0, distance - corridor );
        const double ramp_excess = bridge.covered ?
                                   std::max( 0.0, ( bridge.ramp - 2.0 ) * 1.35 ) : 0.0;
        const double edge_dist = std::hypot( lateral_excess, ramp_excess );
        if( edge_dist >= embankment_skirt_width ) {
            return false;
        }
        const double t = 1.0 - edge_dist / embankment_skirt_width;
        const double inf = t * t * ( 3.0 - 2.0 * t );
        const double bw = inf / ( edge_dist + 0.25 );
        if( distance < corridor && std::abs( lift ) > 0.01 ) {
            max_lift_inf = std::max( max_lift_inf, 1.0 );
            lift_sum += bw * lift;
            lift_weight += bw;
            return false;
        }
        if( std::abs( lift ) > 0.01 ) {
            max_lift_inf = std::max( max_lift_inf, inf );
            lift_sum += bw * lift;
            lift_weight += bw;
        }
        max_inf = std::max( max_inf, inf );
        sum += bw * h;
        weight += bw;
        return true;
    }

    double blended_elevation( point absolute ) const {
        const double ground_h = surface_elevation( point_abs_ms( absolute ) );
        return ground_h + max_inf * ( sum / weight - ground_h );
    }

    double lift_offset() const {
        return lift_weight > 0.0 ? max_lift_inf * ( lift_sum / lift_weight ) : 0.0;
    }
};

template<typename InsideFn>
int count_open_rail_sides( point p, const wide_route &chosen_route,
                           const highway_stroke &chosen_stroke, const InsideFn &inside )
{
    const int chosen_corridor = chosen_stroke.half_width + highway_shoulder;
    int open = 0;
    for( const point &step : four_cardinal_directions ) {
        const point next = p + step;
        if( inside( next ) ) {
            continue;
        }
        const point offset = next - chosen_route.begin;
        if( highway_distance( chosen_stroke, offset.x + 0.5, offset.y + 0.5 ) < chosen_corridor ) {
            continue;
        }
        ++open;
    }
    return open;
}
} // namespace

static std::vector<wide_route> highway_connection_routes( point_abs_omt origin, int width,
        int height,
        bool city_streets )
{
    std::vector<wide_route> result;
    std::set<std::tuple<point, point, int, bool, bool>> seen;
    const point first = divide_xy_round_to_minus_infinity( origin.raw() - point( 128, 128 ), 64 ) * 64;
    const point last = divide_xy_round_to_minus_infinity( origin.raw() + point( width + 128,
                       height + 128 ), 64 ) * 64;
    const point low = origin.raw() * road_span - point( 12, 12 );
    const point high = ( origin.raw() + point( width, height ) ) * road_span + point( 12, 12 );
    for( int y = first.y; y <= last.y; y += 64 ) {
        for( int x = first.x; x <= last.x; x += 64 ) {
            const bridge_span_owner plans = highway_plans_at( point_abs_omt( x, y ), city_streets );
            for( const wide_bridge_span &span : *plans ) {
                for( const wide_route &route : span.connections ) {
                    if( std::max( route.begin.x, route.end.x ) >= low.x &&
                        std::min( route.begin.x, route.end.x ) <= high.x &&
                        std::max( route.begin.y, route.end.y ) >= low.y &&
                        std::min( route.begin.y, route.end.y ) <= high.y &&
                        seen.emplace( route.begin, route.end, route.half_width, route.ramp,
                                      route.auxiliary ).second ) {
                        result.push_back( route );
                    }
                }
            }
        }
    }
    return result;
}

std::vector<highway_service_site> highway_services( point_abs_omt origin, int width, int height,
        bool city_streets )
{
    std::vector<highway_service_site> result;
    std::set<point_abs_omt> seen;
    const point first = divide_xy_round_to_minus_infinity( origin.raw() - point( 16, 16 ), 64 ) * 64;
    const point last = divide_xy_round_to_minus_infinity( origin.raw() + point( width + 15,
                       height + 15 ),
                       64 ) * 64;
    for( int y = first.y; y <= last.y; y += 64 ) {
        for( int x = first.x; x <= last.x; x += 64 ) {
            const bridge_span_owner plans = highway_plans_at( point_abs_omt( x, y ), city_streets );
            for( const wide_bridge_span &span : *plans ) {
                for( const highway_service_site &site : span.service_sites ) {
                    const point offset = site.position.raw() - origin.raw();
                    if( offset.x >= 0 && offset.y >= 0 && offset.x < width && offset.y < height &&
                        seen.insert( site.position ).second ) {
                        result.push_back( site );
                    }
                }
            }
        }
    }
    return result;
}

std::vector<highway_ramp_outlet> highway_ramp_outlets( point_abs_omt origin, int width, int height,
        bool city_streets )
{
    std::vector<highway_ramp_outlet> result;
    std::set<point_abs_omt> seen;
    const point first = divide_xy_round_to_minus_infinity( origin.raw() - point( 16, 16 ), 64 ) * 64;
    const point last = divide_xy_round_to_minus_infinity( origin.raw() + point( width + 15,
                       height + 15 ),
                       64 ) * 64;
    for( int y = first.y; y <= last.y; y += 64 ) {
        for( int x = first.x; x <= last.x; x += 64 ) {
            const bridge_span_owner plans = highway_plans_at( point_abs_omt( x, y ), city_streets );
            for( const wide_bridge_span &span : *plans ) {
                for( const highway_ramp_outlet &outlet : span.ramp_outlets ) {
                    const point offset = outlet.tile.raw() - origin.raw();
                    if( offset.x >= 0 && offset.y >= 0 && offset.x < width && offset.y < height &&
                        seen.insert( outlet.tile ).second ) {
                        result.push_back( outlet );
                    }
                }
            }
        }
    }
    return result;
}

static bool tile_intersects_rotated_box( point box_min, double east, double south,
        double st_lo, double st_hi, double ac_lo, double ac_hi )
{
    if( st_hi < st_lo || ac_hi < ac_lo ) {
        return false;
    }
    constexpr double half_tile = 0.5 * ( road_span - 1 );
    const double cx = box_min.x + half_tile;
    const double cy = box_min.y + half_tile;
    const double u0 = cx * east + cy * south;
    const double v0 = cy * east - cx * south;
    const double uc = 0.5 * ( st_lo + st_hi );
    const double hu = 0.5 * ( st_hi - st_lo );
    const double vc = 0.5 * ( ac_lo + ac_hi );
    const double hv = 0.5 * ( ac_hi - ac_lo );
    const double du = uc - u0;
    const double dv = vc - v0;
    const double dx = east * du - south * dv;
    const double dy = south * du + east * dv;
    const double ae = std::abs( east );
    const double as = std::abs( south );
    return std::abs( dx ) <= half_tile + ae * hu + as * hv &&
           std::abs( dy ) <= half_tile + as * hu + ae * hv &&
           std::abs( du ) <= hu + half_tile * ( ae + as ) &&
           std::abs( dv ) <= hv + half_tile * ( ae + as );
}

std::vector<wide_bridge_cell> wide_bridge_footprint( point_abs_omt origin, int width, int height,
        bool mapped, bool arterials, const std::vector<unsigned char> &roads )
{
    std::vector<wide_bridge_cell> result( width * height );
    const auto network = mapped ? road_network( origin, width, height, arterials ) :
                         std::vector<road_cell> {};
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const point_abs_omt tile = origin + point( x, y );
            const point box_min = project_to<coords::ms>( tile ).raw();
            const point center = ( project_to<coords::ms>( tile ) + point( SEEX, SEEY ) ).raw();
            const std::array<point, 4> corners{
                box_min,
                box_min + point( road_span - 1, 0 ),
                box_min + point( 0, road_span - 1 ),
                box_min + point( road_span - 1, road_span - 1 )
            };
            const bridge_span_owner spans = wide_bridge_spans_at( tile, mapped, arterials );
            const bool has_road = roads[y * width + x] != 0;
            int best_score = -1;
            std::vector<const wide_bridge_span *> diag_spans;
            for( const wide_bridge_span &span : *spans ) {
                if( span.high < span.low ) {
                    continue;
                }
                double min_station = std::numeric_limits<double>::max();
                double max_station = std::numeric_limits<double>::lowest();
                double min_across = std::numeric_limits<double>::max();
                double max_across = std::numeric_limits<double>::lowest();
                for( const point &c : corners ) {
                    min_station = std::min( min_station, span.station( c ) );
                    max_station = std::max( max_station, span.station( c ) );
                    min_across = std::min( min_across, span.across( c ) );
                    max_across = std::max( max_across, span.across( c ) );
                }
                if( !span.overpass && std::abs( span.east ) > 0.05 &&
                    std::abs( span.south ) > 0.05 && span.contains( center, road_span ) ) {
                    diag_spans.push_back( &span );
                }
                const bool span_underpass = max_station >= span.low + 2.0 && min_station <= span.high - 2.0 &&
                                            max_across >= span.across_low - road_span &&
                                            min_across <= span.across_high + road_span &&
                                            span.ramp_distance( center ) >= 4.0;
                if( span_underpass ) {
                    result[y * width + x].elevated_underpass = true;
                }
                if( !span.overpass && !span_underpass &&
                    max_across >= span.across_low - 1.0 && min_across <= span.across_high + 1.0 ) {
                    const bool span_vertical = std::abs( span.south ) > std::abs( span.east );
                    const double mid_st = 0.5 * ( min_station + max_station );
                    const double ext_lo = span.low - ( span.has_low_ramp ? span.low_approach : 0.0 );
                    const double ext_hi = span.high + ( span.has_high_ramp ? span.high_approach : 0.0 );
                    bool steep_approach = false;
                    for( const double s_probe : {
                             std::clamp( mid_st - 6.0, min_station, max_station ),
                             mid_st,
                             std::clamp( mid_st + 6.0, min_station, max_station )
                         } ) {
                        if( s_probe < ext_lo || s_probe > ext_hi ) {
                            continue;
                        }
                        if( s_probe >= span.low - 2.0 && s_probe <= span.high + 2.0 ) {
                            steep_approach = true;
                            break;
                        }
                        if( elevation_active() ) {
                            const point sp = span.at( s_probe );
                            const double g = surface_elevation( point_abs_ms( sp ) );
                            if( std::abs( span.height_at( sp, g ) - g ) > 0.40 ) {
                                steep_approach = true;
                                break;
                            }
                        }
                    }
                    if( steep_approach ) {
                        if( span_vertical ) {
                            result[y * width + x].block_local_ew = true;
                        } else {
                            result[y * width + x].block_local_ns = true;
                        }
                    }
                }
                if( !span.overpass && tile_intersects_rotated_box(
                        box_min, span.east, span.south, span.low - SEEX, span.high + SEEX,
                        span.across_low - road_span, span.across_high + road_span ) ) {
                    result[y * width + x].covered_by_span = true;
                }
                // Test true rotated rectangle intersection over the paved roadway so a diagonal
                // bridge's extreme outer shoulder corner cannot turn an adjacent block into a bridge.
                const double ac_inset = std::max( 0.0, std::min<double>( highway_shoulder,
                                                  0.5 * ( span.across_high - span.across_low ) - 1.0 ) );
                const double paved_lo = span.across_low + ac_inset;
                const double paved_hi = span.across_high - ac_inset;
                const bool deck_touches_tile = tile_intersects_rotated_box(
                                                   box_min, span.east, span.south, span.low - 1.0, span.high + 1.0,
                                                   paved_lo, paved_hi );
                if( !deck_touches_tile || ( span.overpass && !has_road &&
                                            !( max_across >= span.across_low && min_across <= span.across_high ) ) ) {
                    continue;
                }
                const double along = span.station( center );
                const bool vertical = std::abs( span.south ) > std::abs( span.east );
                const bool lower_end = along < ( span.low + span.high ) / 2;
                const bool portal_low = span.has_low_ramp && tile_intersects_rotated_box(
                                            box_min, span.east, span.south, span.low - 1.0, span.low + 3.0,
                                            paved_lo, paved_hi );
                const bool portal_high = span.has_high_ramp && tile_intersects_rotated_box(
                                             box_min, span.east, span.south, span.high - 3.0, span.high + 1.0,
                                             paved_lo, paved_hi );
                const bool approach = portal_low || portal_high;
                const int score = ( !approach ? 4 : 2 ) + ( span.overpass ? 1 : 0 );
                if( score > best_score ) {
                    best_score = score;
                    const bool keep_underpass = result[y * width + x].elevated_underpass;
                    const bool keep_block_ns = result[y * width + x].block_local_ns;
                    const bool keep_block_ew = result[y * width + x].block_local_ew;
                    const bool keep_covered = result[y * width + x].covered_by_span;
                    result[y * width + x] = { true, approach, vertical, lower_end, keep_underpass,
                                              keep_block_ns, keep_block_ew, keep_covered, 0
                                            };
                }
            }
            if( mapped && !result[y * width + x].present && !diag_spans.empty() ) {
                const road_cell &cell = network[y * width + x];
                if( cell.mapped_narrow_connections != 0 ) {
                    std::size_t elbow_links = 0;
                    masked_diagonal_bridge_links( tile, cell.mapped_narrow_connections, cell, diag_spans,
                                                  &elbow_links );
                    result[y * width + x].masked_diagonal_links = elbow_links;
                }
            }
        }
    }
    return result;
}

std::vector<unsigned char> building_blocked_road_footprint( point_abs_omt origin, int width,
        int height, bool mapped, bool arterials )
{
    std::vector<unsigned char> result = mapped ?
                                        highway_footprint( origin, width, height, true, false, false ) :
                                        std::vector<unsigned char>( width * height, 0 );
    const std::vector<unsigned char> controlled =
        highway_footprint( origin, width, height, mapped, arterials, true );
    for( std::size_t i = 0; i < result.size(); ++i ) {
        if( controlled[i] != 0 ) {
            result[i] = std::max( result[i], controlled[i] );
        }
    }
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            if( result[y * width + x] != 0 ) {
                continue;
            }
            const point_abs_omt tile = origin + point( x, y );
            const bridge_span_owner spans = wide_bridge_spans_at( tile, mapped, arterials );
            if( spans->empty() ) {
                continue;
            }
            const point box_min = project_to<coords::ms>( tile ).raw();
            const std::array<point, 4> corners{
                box_min,
                box_min + point( road_span - 1, 0 ),
                box_min + point( 0, road_span - 1 ),
                box_min + point( road_span - 1, road_span - 1 )
            };
            for( const wide_bridge_span &span : *spans ) {
                if( span.overpass || span.high < span.low ) {
                    continue;
                }
                double min_station = std::numeric_limits<double>::max();
                double max_station = std::numeric_limits<double>::lowest();
                double min_across = std::numeric_limits<double>::max();
                double max_across = std::numeric_limits<double>::lowest();
                for( const point &c : corners ) {
                    min_station = std::min( min_station, span.station( c ) );
                    max_station = std::max( max_station, span.station( c ) );
                    min_across = std::min( min_across, span.across( c ) );
                    max_across = std::max( max_across, span.across( c ) );
                }
                const double ext_lo = span.low - ( span.has_low_ramp ? span.low_approach : 0.0 );
                const double ext_hi = span.high + ( span.has_high_ramp ? span.high_approach : 0.0 );
                if( max_station > ext_lo && min_station < ext_hi &&
                    max_across > span.across_low && min_across < span.across_high ) {
                    result[y * width + x] = 1;
                    break;
                }
            }
        }
    }
    return result;
}

bool building_blocked_road_at( point_abs_omt tile, bool mapped, bool city_streets )
{
    constexpr int side = 64;
    const point bucket = divide_xy_round_to_minus_infinity( tile.raw(), side ) * side;
    const int flags = ( mapped ? 1 : 0 ) | ( city_streets ? 2 : 0 );
    const tripoint key( bucket, flags );
    static lru_cache<tripoint, std::shared_ptr<const std::vector<unsigned char>>> cache;
    auto cells = cache.get( key, {} );
    if( !cells ) {
        cells = std::make_shared<const std::vector<unsigned char>>(
                    building_blocked_road_footprint( point_abs_omt( bucket ), side, side,
                            mapped, city_streets ) );
        cache.insert( 512, key, cells );
    }
    const point local = tile.raw() - bucket;
    return ( *cells )[local.y * side + local.x] != 0;
}

namespace
{
enum class crosswalk_tile : unsigned char { none, asphalt, stop_line, zebra, junction };

struct crossing_arm {
    std::vector<point> path;
    int half_width;
};

struct crossing_frame {
    double x;
    double y;
    double east;
    double south;
    double left = 0;
    double right = 0;
};

struct planned_crosswalk {
    crossing_frame frame;
    double distance;
};
} // namespace

static std::optional<crossing_frame> crossing_at( const crossing_arm &arm, double distance )
{
    for( std::size_t i = 1; i < arm.path.size(); ++i ) {
        const point delta = arm.path[i] - arm.path[i - 1];
        const double length = std::hypot( delta.x, delta.y );
        if( length > 0 && distance <= length ) {
            return crossing_frame{ arm.path[i - 1].x + distance *delta.x / length,
                                   arm.path[i - 1].y + distance *delta.y / length,
                                   delta.x / length, delta.y / length };
        }
        distance -= length;
    }
    return std::nullopt;
}

static double distance_to_crossing_arm( const crossing_arm &arm, double x, double y,
                                        double *station = nullptr )
{
    double distance = std::numeric_limits<double>::max();
    double walked = 0;
    for( std::size_t i = 1; i < arm.path.size(); ++i ) {
        const point delta = arm.path[i] - arm.path[i - 1];
        const double length_squared = static_cast<double>( delta.x ) * delta.x +
                                      static_cast<double>( delta.y ) * delta.y;
        if( length_squared == 0 ) {
            continue;
        }
        const double along = std::clamp( ( ( x - arm.path[i - 1].x ) * delta.x +
                                           ( y - arm.path[i - 1].y ) * delta.y ) / length_squared, 0.0, 1.0 );
        const double length = std::sqrt( length_squared );
        const double candidate = std::hypot( x - arm.path[i - 1].x - along * delta.x,
                                             y - arm.path[i - 1].y - along * delta.y );
        if( candidate < distance ) {
            distance = candidate;
            if( station ) {
                *station = walked + along * length;
            }
        }
        walked += length;
    }
    return distance;
}

static std::optional<planned_crosswalk> plan_crosswalk( const std::vector<crossing_arm> &arms,
        std::size_t index )
{
    const crossing_arm &arm = arms[index];
    std::optional<crossing_frame> crossing;
    double crossing_distance = 0;
    for( int distance = 1; distance < 6 * road_span; ++distance ) {
        auto frame = crossing_at( arm, distance );
        if( !frame ) {
            break;
        }
        const auto before = crossing_at( arm, std::max( 0, distance - SEEX ) );
        const auto after = crossing_at( arm, distance + SEEX );
        if( before && after ) {
            const double east = after->x - before->x;
            const double south = after->y - before->y;
            const double length = std::hypot( east, south );
            if( length > 0 ) {
                frame->east = east / length;
                frame->south = south / length;
            }
        }
        // Find both curbs in the actual union of the bent approach strokes.
        bool curbs = true;
        for( const int side : {
                 -1, 1
                 } ) {
            double edge = 0;
            for( const double offset : {
                     -2.0, 0.0, 2.0
                     } ) {
                double across = 0;
                for( int step = 0; ; ++step ) {
                    across = step * 0.5;
                    if( across > 2 * arm.half_width + highway_shoulder ) {
                        break;
                    }
                    const double px = frame->x + offset * frame->east - side * across * frame->south;
                    const double py = frame->y + offset * frame->south + side * across * frame->east;
                    if( std::none_of( arms.begin(), arms.end(), [px, py]( const crossing_arm & other ) {
                    return distance_to_crossing_arm( other, px, py ) < other.half_width;
                    } ) ) {
                        break;
                    }
                }
                curbs = curbs && across <= 2 * arm.half_width + highway_shoulder;
                edge = std::max( edge, across );
            }
            ( side < 0 ? frame->left : frame->right ) = edge;
        }
        if( !curbs ) {
            continue;
        }
        bool clear = true;
        for( std::size_t other = 0; other < arms.size() && clear; ++other ) {
            if( index == other ) {
                continue;
            }
            for( int step = 0; clear; ++step ) {
                const double across = -frame->left + step * 2.0;
                if( across > frame->right ) {
                    break;
                }
                for( const double offset : {
                         -2.0, 2.0
                         } ) {
                    if( distance_to_crossing_arm( arms[other], frame->x + offset * frame->east - frame->south * across,
                                                  frame->y + offset * frame->south + frame->east * across ) < arms[other].half_width + 2 ) {
                        clear = false;
                        break;
                    }
                }
            }
        }
        if( clear ) {
            crossing = frame;
            crossing_distance = distance;
            break;
        }
    }
    if( !crossing ) {
        return std::nullopt;
    }
    return planned_crosswalk{ *crossing, crossing_distance };
}

using crossing_plans = std::vector<std::optional<planned_crosswalk>>;

static std::shared_ptr<const crossing_plans> crosswalk_layouts( const std::vector<crossing_arm>
        &arms )
{
    static lru_cache<std::string, std::shared_ptr<const crossing_plans>> cache;
    std::string key;
    for( const crossing_arm &arm : arms ) {
        key += std::to_string( arm.half_width );
        key += ':';
        for( const point &p : arm.path ) {
            key += std::to_string( p.x );
            key += ',';
            key += std::to_string( p.y );
            key += ';';
        }
        key += '|';
    }
    if( const auto found = cache.get( key, {} ) ) {
        return found;
    }
    auto result = std::make_shared<crossing_plans>();
    result->reserve( arms.size() );
    for( std::size_t i = 0; i < arms.size(); ++i ) {
        result->push_back( plan_crosswalk( arms, i ) );
    }
    cache.insert( 512, key, result );
    return result;
}

static std::array<crosswalk_tile, road_span *road_span> wide_urban_crosswalks(
    const tripoint_abs_omt &omt, bool mapped, bool arterials )
{
    std::array<crosswalk_tile, road_span *road_span> marks{};
    std::array<bool, road_span *road_span> clear_markings{};
    if( !arterials ) {
        return marks;
    }
    constexpr int radius = max_road_flanks + 1;
    constexpr int side = 2 * radius + 1;
    const point_abs_omt origin = omt.xy() - point( radius, radius );
    const auto network = road_network( origin, side, side );
    std::map<point, std::vector<point>> paths;
    visit_wide_routes( omt.xy() - point( 2 * radius + 2, 2 * radius + 2 ),
                       4 * radius + 5, 4 * radius + 5, mapped, arterials, true,
    [&paths]( const wide_route & route ) {
        if( !route.controlled_access ) {
            paths[route.begin].push_back( route.end );
            paths[route.end].push_back( route.begin );
        }
    } );
    const point local_origin = project_to<coords::ms>( omt.xy() ).raw();
    for( int y = 0; y < side; ++y ) {
        for( int x = 0; x < side; ++x ) {
            const road_cell &cell = network[y * side + x];
            if( !cell.arterial_connections || ( mapped && cell.mapped_wide_connections ) ) {
                continue;
            }
            const tripoint_abs_omt junction( origin + point( x, y ), omt.z() );
            const oter_id &terrain = overmap_buffer.ter_existing( junction );
            if( !terrain || ( terrain->get_type_id() != oter_type_road &&
                              terrain != oter_atlas_highway_north_south &&
                              terrain != oter_atlas_highway_east_west &&
                              !is_avenue_flank( terrain ) ) ) {
                continue;
            }
            const std::size_t junc_links = terrain->get_type_id() == oter_type_road ?
                                           terrain->get_line() : cell.connections;
            const int connections = static_cast<int>( std::count_if( om_direction::all.begin(),
            om_direction::all.end(), [junc_links]( om_direction::type direction ) {
                return om_lines::has_segment( junc_links, direction );
            } ) );
            if( connections < 3 ) {
                continue;
            }
            point center = project_to<coords::ms>( junction.xy() ).raw() + point( 2 * SEEX, 2 * SEEY );
            auto adjacent = paths.find( center );
            if( adjacent == paths.end() ) {
                std::optional<std::pair<point, point>> segment;
                point projected;
                double nearest = highway_half_width( 4 ) / 2.0;
                for( const auto &entry : paths ) {
                    for( const point &end : entry.second ) {
                        const point delta = end - entry.first;
                        const double length_squared = delta.x * delta.x + delta.y * delta.y;
                        if( length_squared == 0 ) {
                            continue;
                        }
                        const point offset = center - entry.first;
                        const double fraction = ( offset.x * delta.x + offset.y * delta.y ) / length_squared;
                        if( fraction <= 0 || fraction >= 1 ) {
                            continue;
                        }
                        const double distance = std::hypot( offset.x - fraction * delta.x,
                                                            offset.y - fraction * delta.y );
                        const point candidate = entry.first + point( std::lround( fraction * delta.x ),
                                                std::lround( fraction * delta.y ) );
                        if( candidate == entry.first || candidate == end ) {
                            continue;
                        }
                        if( distance < nearest ) {
                            nearest = distance;
                            projected = candidate;
                            segment = std::make_pair( entry.first, end );
                        }
                    }
                }
                if( segment ) {
                    center = projected;
                    for( const auto &ends : {
                             *segment, std::make_pair( segment->second, segment->first )
                         } ) {
                        auto &neighbors = paths[ends.first];
                        neighbors.erase( std::remove( neighbors.begin(), neighbors.end(), ends.second ),
                                         neighbors.end() );
                        neighbors.push_back( center );
                    }
                    paths[center] = { segment->first, segment->second };
                    adjacent = paths.find( center );
                }
            }
            if( adjacent == paths.end() ) {
                continue;
            }
            std::vector<crossing_arm> arms;
            for( const point &first : adjacent->second ) {
                crossing_arm arm{ { center, first }, highway_half_width( 4 ) };
                while( arm.path.size() < 16 ) {
                    const point current = arm.path.back();
                    const auto next = paths.find( current );
                    if( next == paths.end() ) {
                        break;
                    }
                    const point previous = arm.path[arm.path.size() - 2];
                    std::optional<point> continuation;
                    for( const point &candidate : next->second ) {
                        if( candidate != previous ) {
                            if( continuation && *continuation != candidate ) {
                                continuation.reset();
                                break;
                            }
                            continuation = candidate;
                        }
                    }
                    if( !continuation ||
                        std::find( arm.path.begin(), arm.path.end(), *continuation ) != arm.path.end() ) {
                        break;
                    }
                    arm.path.push_back( *continuation );
                }
                arms.push_back( std::move( arm ) );
            }
            for( const om_direction::type direction : om_direction::all ) {
                if( om_lines::has_segment( terrain->get_line(), direction ) &&
                    !om_lines::has_segment( cell.arterial_connections, direction ) ) {
                    arms.push_back( { {
                            center, center + om_direction::displace( direction ).raw() *
                            4 * road_span
                        }, 8 } );
                }
            }
            if( arms.size() < 3 ) {
                continue;
            }
            // Clear markings only in the overlap of the actual approach corridors.
            for( int row = 0; row < road_span; ++row ) {
                for( int col = 0; col < road_span; ++col ) {
                    const point p = local_origin + point( col, row );
                    const int overlapping = static_cast<int>( std::count_if( arms.begin(), arms.end(),
                    [p]( const crossing_arm & arm ) {
                        return distance_to_crossing_arm( arm, p.x + 0.5, p.y + 0.5 ) < arm.half_width;
                    } ) );
                    if( overlapping >= 2 ) {
                        clear_markings[row * road_span + col] = true;
                    }
                }
            }
            const auto layouts = crosswalk_layouts( arms );
            for( std::size_t index = 0; index < arms.size(); ++index ) {
                const crossing_arm &arm = arms[index];
                const auto &planned = ( *layouts )[index];
                if( !planned ) {
                    continue;
                }
                const crossing_frame *crossing = &planned->frame;
                const double crossing_distance = planned->distance;
                for( int row = 0; row < road_span; ++row ) {
                    for( int col = 0; col < road_span; ++col ) {
                        const point p = local_origin + point( col, row );
                        double station = 0;
                        if( distance_to_crossing_arm( arm, p.x + 0.5, p.y + 0.5, &station ) < arm.half_width &&
                            station <= crossing_distance + 5 ) {
                            clear_markings[row * road_span + col] = true;
                        }
                        const double east = local_origin.x + col + 0.5 - crossing->x;
                        const double south = local_origin.y + row + 0.5 - crossing->y;
                        const double along = east * crossing->east + south * crossing->south;
                        const double across = south * crossing->east - east * crossing->south;
                        if( across <= -crossing->left || across >= crossing->right ) {
                            continue;
                        }
                        crosswalk_tile &mark = marks[row * road_span + col];
                        if( along >= -1 && along < 1 ) {
                            const crosswalk_tile stripe = modulo( static_cast<int>( std::floor(
                                    across + crossing->left ) ), 2 ) ?
                                                          crosswalk_tile::zebra : crosswalk_tile::asphalt;
                            mark = std::max( mark, stripe );
                        } else if( along >= 3 && along < 4 ) {
                            mark = std::max( mark, across < -1 ? crosswalk_tile::stop_line :
                                             crosswalk_tile::asphalt );
                        }
                    }
                }
            }
        }
    }
    for( std::size_t i = 0; i < marks.size(); ++i ) {
        if( clear_markings[i] && marks[i] == crosswalk_tile::none ) {
            marks[i] = crosswalk_tile::junction;
        }
    }
    return marks;
}

namespace
{
marking_adjustment resolve_corridor_markings( const std::vector<active_corridor> &corridors,
        std::size_t chosen_idx, point absolute, const route_projection &chosen_proj,
        const wide_bridge_query *bridges, int zlevel )
{
    const active_corridor &chosen = corridors[chosen_idx];
    const highway_stroke &stroke = chosen.stroke;
    const double step_major = std::max( std::abs( stroke.east ), std::abs( stroke.south ) );
    double stripe_distance = chosen_proj.distance;
    bool suppress_stripes = false;
    bool clear_median = false;

    const auto on_level = [&]( std::size_t idx ) {
        if( !bridges ) {
            return zlevel == 0;
        }
        const double r = bridges->ramp_distance( corridors[idx].route, absolute );
        return zlevel == 0 ? r < 2.0 : r >= 0.0;
    };

    if( !chosen_proj.on_segment ) {
        const point ep = chosen_proj.raw_along < 0.0 ? chosen.route.begin : chosen.route.end;
        bool continues = false;
        for( std::size_t j = 0; j < corridors.size(); ++j ) {
            if( j == chosen_idx || !on_level( j ) ) {
                continue;
            }
            const wide_route &other = corridors[j].route;
            if( other.auxiliary || other.ramp ||
                other.controlled_access != chosen.route.controlled_access ) {
                continue;
            }
            const double d0 = std::hypot( other.begin.x - ep.x, other.begin.y - ep.y );
            const double d1 = std::hypot( other.end.x - ep.x, other.end.y - ep.y );
            if( std::min( d0, d1 ) <= 4.0 ) {
                continues = true;
                break;
            }
        }
        if( continues ) {
            // Extrapolate bend stripes linearly so they miter neatly along the angle bisector.
            stripe_distance = chosen_proj.perp;
        } else {
            // Suppress lane rings on true dead-end circular caps.
            suppress_stripes = true;
        }
    }

    if( !suppress_stripes && !chosen.route.auxiliary && !chosen.route.ramp ) {
        for( std::size_t j = 0; j < corridors.size(); ++j ) {
            if( j == chosen_idx || !on_level( j ) ) {
                continue;
            }
            const active_corridor &other = corridors[j];
            if( other.route.auxiliary || other.route.ramp ) {
                continue;
            }
            const route_projection op = project_to_corridor( other.stroke,
                                        absolute.x + 0.5 - other.route.begin.x,
                                        absolute.y + 0.5 - other.route.begin.y,
                                        other.route.square_begin, other.route.square_end );
            if( op.distance >= other.stroke.half_width ) {
                continue;
            }
            const double dot = stroke.east * other.stroke.east + stroke.south * other.stroke.south;
            if( std::abs( dot ) >= 0.94 ) {
                continue;
            }
            const double ep_sep = std::min( {
                std::hypot( chosen.route.begin.x - other.route.begin.x, chosen.route.begin.y - other.route.begin.y ),
                std::hypot( chosen.route.begin.x - other.route.end.x, chosen.route.begin.y - other.route.end.y ),
                std::hypot( chosen.route.end.x - other.route.begin.x, chosen.route.end.y - other.route.begin.y ),
                std::hypot( chosen.route.end.x - other.route.end.x, chosen.route.end.y - other.route.end.y )
            } );
            if( chosen.route.controlled_access == other.route.controlled_access &&
                ( chosen.route.lanes == other.route.lanes || chosen.route.controlled_access ) &&
                ep_sep <= 4.0 ) {
                continue;
            }
            suppress_stripes = true;
            clear_median = true;
            break;
        }
    }
    return { stripe_distance, step_major, suppress_stripes, clear_median };
}

bool is_highway_omt( const oter_id &omt )
{
    if( !omt ) {
        return false;
    }
    const std::string &tid = omt->get_type_id().str();
    return tid.find( "highway" ) != std::string::npos ||
           tid.find( "hw_" ) != std::string::npos;
}
} // namespace

void place_wide_highway_surface( mapgendata &dat )
{
    const oter_id terrain = dat.terrain_type();
    if( !active() || dat.zlevel() != 0 ) {
        return;
    }
    const bool ordinary_road = terrain->get_type_id() == oter_type_road;
    const oter_id above = ordinary_road ?
                          overmap_buffer.ter_existing( dat.pos() + tripoint::above ) : oter_id();
    const bool street_underpass = ordinary_road && above &&
                                  above->get_type_id() == oter_type_atlas_raised_bridge_deck;
    const bool highway_flank = terrain == oter_atlas_highway_north_south ||
                               terrain == oter_atlas_highway_east_west;
    const bool natural_corridor = !ordinary_road && !highway_flank && !terrain->is_water() &&
                                  !overmap_buffer.overmap_special_at( dat.pos() ) &&
                                  ( overmap_location_land->test( terrain ) ||
                                    terrain->get_type_id().str().compare( 0, 9, "na_biome_" ) == 0 );
    if( !ordinary_road && !highway_flank && !natural_corridor ) {
        return;
    }
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    if( natural_corridor ) {
        bool near_highway = false;
        if( mapped || arterials ) {
            // Include neighboring tiles for the embankment skirt without querying bridge grades
            // throughout every forest or native habitat.
            for( int y = -1; y <= 1 && !near_highway; ++y ) {
                for( int x = -1; x <= 1 && !near_highway; ++x ) {
                    near_highway = highway_footprint_at( dat.pos().xy() + point( x, y ), mapped,
                                                         arterials, false ) != 0;
                }
            }
        }
        if( !near_highway ) {
            return;
        }
    }
    struct lane_sample {
        unsigned lanes = 0;
        int half_width = 0;
        double distance = 0;
        double perp = 0;
        double raw_along = 0;
        double along = 0;
        bool on_segment = false;
        point_abs_ms center;
        bool controlled_access = false;
        bool ramp = false;
        bool auxiliary = false;
        std::size_t route_index = 0;
    };
    std::array<lane_sample, road_span *road_span> surface{};
    std::array<double, road_span *road_span> grade_sum{};
    std::array<double, road_span *road_span> grade_weight{};
    const point halo( wide_highway_halo, wide_highway_halo );
    const road_cell road = ordinary_road ? road_network( dat.pos().xy(), 1, 1 ).front() : road_cell{};
    const bool mapped_narrow_road = mapped && road.mapped_narrow_connections != 0;
    const std::size_t wide_links = ( arterials ? road.arterial_connections : 0 ) |
                                   ( mapped ? road.mapped_wide_connections : 0 );
    const bool only_wide_links = wide_links != 0 && ( terrain->get_line() & ~wide_links ) == 0;
    const bool urban = terrain->has_flag( oter_flags::has_sidewalk ) ||
                       in_urban_footprint( dat.pos().xy() ) || overmap_buffer.is_in_city( dat.pos() ) ||
                       road.street != urban_road::none;
    const bool grade_surface = elevation_active();
    std::optional<wide_bridge_query> bridge_grades;
    if( grade_surface ) {
        bridge_grades.emplace( dat.pos().xy(), mapped, arterials );
    }
    std::array<north_america::terrain, road_span *road_span> shore_kinds{};
    const bool near_shore = shoreline_water_tiles( dat.pos().xy(), shore_kinds );
    const bool road_end_clean = [&]() {
        if( !ordinary_road || !urban ) {
            return false;
        }
        const std::size_t links = terrain->get_line();
        if( links == 0 || ( links & ( links - 1 ) ) != 0 ) {
            return false;
        }
        if( near_shore || ( bridge_grades && !bridge_grades->candidates.empty() ) ) {
            return true;
        }
        for( const om_direction::type dir : om_direction::all ) {
            if( om_lines::has_segment( links, dir ) ) {
                continue;
            }
            const oter_id &neighbor = overmap_buffer.ter_existing(
                                          dat.pos() + om_direction::displace( dir ) );
            if( !neighbor ) {
                continue;
            }
            if( neighbor->is_water() || neighbor->is_road() ||
                neighbor->has_flag( oter_flags::bridge ) ||
                is_avenue_flank( neighbor ) || is_highway_omt( neighbor ) ) {
                return true;
            }
        }
        return false;
    }
    ();
    std::vector<active_corridor> corridors;
    std::array<embankment_sample, road_span *road_span> embankments{};
    bool found = false;
    bool has_embankment = false;
    const auto sample_route = [&dat, &corridors, &surface, &grade_sum, &grade_weight,
                                     &embankments, &bridge_grades, &found, &has_embankment,
          grade_surface]( const wide_route & route ) {
        const highway_stroke stroke = make_highway_stroke( route );
        const point offset = dat.pos().xy().raw() * road_span - route.begin;
        const int corridor = stroke.half_width + highway_shoulder;
        const double sample_radius = corridor + ( grade_surface ? embankment_skirt_width : 0.0 );
        if( highway_distance( stroke, offset.x + SEEX, offset.y + SEEY ) >=
            sample_radius + std::hypot( SEEX, SEEY ) ) {
            return;
        }
        corridors.push_back( { route, stroke } );
        for( int row = 0; row < road_span; ++row ) {
            for( int column = 0; column < road_span; ++column ) {
                const double east = offset.x + column + 0.5;
                const double south = offset.y + row + 0.5;
                const route_projection proj = project_to_corridor( stroke, east, south,
                                              route.square_begin, route.square_end );
                const double distance = proj.distance;
                if( distance >= sample_radius ) {
                    continue;
                }
                const point absolute = dat.pos().xy().raw() * road_span + point( column, row );
                if( bridge_grades && bridge_grades->replaces( route, stroke, absolute ) ) {
                    continue;
                }
                const double ramp = bridge_grades ? bridge_grades->ramp_distance( route, absolute ) : -1.0;
                const std::size_t idx = row * road_span + column;
                if( distance >= corridor || ramp >= 2 ) {
                    if( grade_surface &&
                        embankments[idx].accumulate( absolute, route, stroke, distance, corridor,
                                                     *bridge_grades ) ) {
                        has_embankment = true;
                    }
                    continue;
                }
                lane_sample &cell = surface[idx];
                const bool paved = distance < stroke.half_width;
                const bool existing_paved = cell.lanes > 0 && cell.distance < cell.half_width;
                const bool preferred = cell.lanes == 0 ||
                                       corridor_preferred( paved, route, distance, proj.perp,
                                               true, existing_paved,
                                               corridors[cell.route_index].route,
                                               cell.distance, cell.perp );
                const double along = std::clamp( proj.raw_along, 0.0, stroke.length );
                const point center = route.begin + point(
                                         static_cast<int>( std::lround( along * stroke.east ) ),
                                         static_cast<int>( std::lround( along * stroke.south ) ) );
                if( grade_surface ) {
                    const double weight = ( corridor - distance ) * ( corridor - distance );
                    grade_sum[idx] += weight * surface_elevation( point_abs_ms( center ) );
                    grade_weight[idx] += weight;
                    embankments[idx].accumulate( absolute, route, stroke, distance, corridor,
                                                 *bridge_grades );
                }
                if( preferred ) {
                    cell = { route.lanes, stroke.half_width, distance, proj.perp, proj.raw_along,
                             proj.raw_along + route.begin.x *stroke.east + route.begin.y * stroke.south,
                             proj.on_segment, point_abs_ms( center ), route.controlled_access,
                             route.ramp, route.auxiliary, corridors.size() - 1
                           };
                }
                found = true;
            }
        }
    };
    const point origin = project_to<coords::ms>( dat.pos().xy() ).raw();
    visit_wide_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1, mapped, arterials, true,
                       sample_route );
    const bool had_wide_route = found;
    bool had_ramp_outlet = false;
    if( ordinary_road && mapped && !in_urban_footprint( dat.pos().xy(), 2 ) ) {
        const point tile_center = origin + point( SEEX, SEEY );
        for( const highway_ramp_outlet &outlet : highway_ramp_outlets( dat.pos().xy(), 1, 1, arterials ) ) {
            if( outlet.tile == dat.pos().xy() && outlet.terminal.raw() != tile_center ) {
                sample_route( { outlet.terminal.raw(), tile_center, 2, false, 8 } );
                had_ramp_outlet = true;
            }
        }
    }
    if( bridge_grades ) {
        for( const wide_bridge_span *span : bridge_grades->candidates ) {
            if( !span->overpass ) {
                for( const wide_route &route : span->connections ) {
                    sample_route( route );
                }
            }
        }
    }
    const std::size_t raw_local_links = ordinary_road ? ( terrain->get_line() & ~wide_links ) : 0;
    const std::size_t local_links = ( ordinary_road && mapped && bridge_grades ) ?
                                    masked_diagonal_bridge_links( dat.pos().xy(), raw_local_links, road,
                                            bridge_grades->candidates ) :
                                    raw_local_links;
    const bool superseded_corner = ordinary_road && raw_local_links != 0 && local_links == 0 &&
                                   wide_links == 0;
    const bool had_bridge_connection = ( found && !had_wide_route ) || had_ramp_outlet;
    if( !found && !has_embankment && !road_end_clean && !superseded_corner &&
        ( ordinary_road || natural_corridor ) &&
        !( bridge_grades && !bridge_grades->candidates.empty() ) ) {
        return;
    }
    const auto is_verge_open_ground = []( const ter_id ground_ter ) {
        return ground_ter != ter_t_railroad_rubble &&
               !ground_ter->has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) &&
               !ground_ter->has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER ) &&
               !ground_ter->has_flag( ter_furn_flag::TFLAG_WATER_CUBE ) &&
               !ground_ter->has_flag( ter_furn_flag::TFLAG_ROAD ) &&
               !ground_ter->has_flag( ter_furn_flag::TFLAG_RAIL ) &&
               !ground_ter->has_flag( ter_furn_flag::TFLAG_WALL );
    };
    const auto is_natural_verge = [&is_verge_open_ground]( const ter_id ground_ter ) {
        if( ground_ter == ter_t_grass || ground_ter == ter_t_sidewalk ||
            ground_ter == ter_t_dirt ) {
            return true;
        }
        return is_verge_open_ground( ground_ter ) &&
               ground_ter->has_flag( ter_furn_flag::TFLAG_DIGGABLE );
    };
    const auto is_sidewalk_verge = [&is_verge_open_ground, &is_natural_verge,
                           natural_corridor]( const ter_id ground_ter ) {
        if( is_natural_verge( ground_ter ) ) {
            return true;
        }
        return natural_corridor && is_verge_open_ground( ground_ter ) &&
               ( ground_ter->has_flag( ter_furn_flag::TFLAG_SHRUB ) ||
                 ground_ter->has_flag( ter_furn_flag::TFLAG_TREE ) ||
                 ground_ter->has_flag( ter_furn_flag::TFLAG_YOUNG ) ||
                 ground_ter->has_flag( ter_furn_flag::TFLAG_FLOWER ) );
    };
    if( !had_wide_route && !had_bridge_connection && !road_end_clean && !superseded_corner &&
        ( ordinary_road || natural_corridor ) ) {
        if( street_underpass && bridge_grades && !bridge_grades->candidates.empty() ) {
            // draw_wide_bridge already generated and graded this underpass tile.
            return;
        }
        // Only grade nearby embankment skirts around vanilla/curved roads; do not overwrite them
        // with local wide-route segments.
        if( grade_surface && ( has_embankment || found ) ) {
            for( int row = 0; row < road_span; ++row ) {
                for( int column = 0; column < road_span; ++column ) {
                    const point_bub_ms pos( column, row );
                    const std::size_t idx = row * road_span + column;
                    const ter_id ground_ter = dat.m.ter( pos );
                    if( near_shore && shore_kinds[idx] != terrain::land ) {
                        continue;
                    }
                    if( embankments[idx].weight > 0 && is_natural_verge( ground_ter ) ) {
                        const double elevation = embankments[idx].blended_elevation( origin + pos.raw() );
                        dat.m.set_surface_grade( tripoint_bub_ms( pos, 0 ), {
                            static_cast<int>( std::lround( elevation * 100.0 ) ), 0
                        } );
                    } else if( std::abs( embankments[idx].lift_offset() ) > 0.01 &&
                               ( ground_ter->has_flag( ter_furn_flag::TFLAG_ROAD ) ||
                                 ground_ter == ter_t_sidewalk ) ) {
                        const double elevation = altitude_at( dat.m, tripoint_bub_ms( pos, 0 ) ) +
                                                 embankments[idx].lift_offset();
                        dat.m.set_surface_grade( tripoint_bub_ms( pos, 0 ), {
                            static_cast<int>( std::lround( elevation * 100.0 ) ), 0
                        } );
                    }
                }
            }
        }
        return;
    }
    visit_local_road_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
                             mapped, arterials, true, sample_route );
    if( !natural_corridor && ordinary_road ) {
        const point center = dat.pos().xy().raw() * road_span + point( SEEX, SEEY );
        int local_count = 0;
        for( const om_direction::type dir : om_direction::all ) {
            if( om_lines::has_segment( local_links, dir ) ) {
                ++local_count;
            }
        }
        const bool dead_end = local_count == 1 && road.arterial_connections == 0 && !had_ramp_outlet;
        for( const om_direction::type dir : om_direction::all ) {
            if( om_lines::has_segment( local_links, dir ) ) {
                const point edge = center + om_direction::displace( dir ).raw() * SEEX;
                sample_route( wide_route{ std::min( center, edge ), std::max( center, edge ), 2, false, 8,
                                          false, false, false,
                                          dead_end &&center < edge, dead_end &&edge < center } );
            }
        }
    }
    if( !found && !has_embankment && !superseded_corner ) {
        return;
    }
    const bool clean_vanilla_road = ordinary_road && ( only_wide_links || had_wide_route ||
                                    had_bridge_connection || road_end_clean || superseded_corner );
    const bool needs_crosswalks = urban && std::any_of( surface.begin(), surface.end(),
    []( const lane_sample & sample ) {
        return sample.lanes > 0 && !sample.controlled_access && !sample.ramp &&
               sample.distance < sample.half_width;
    } );
    const auto crosswalks = needs_crosswalks ? wide_urban_crosswalks( dat.pos(), mapped, arterials ) :
                            std::array<crosswalk_tile, road_span *road_span> {};
    const auto inside = [&corridors, &bridge_grades]( point p ) {
        return std::any_of( corridors.begin(), corridors.end(),
        [p, &bridge_grades]( const active_corridor & entry ) {
            const wide_route &route = entry.route;
            if( !route.controlled_access && !route.ramp && !route.auxiliary ) {
                return false;
            }
            if( bridge_grades && bridge_grades->replaces( route, entry.stroke, p ) ) {
                return false;
            }
            if( bridge_grades && bridge_grades->ramp_distance( route, p ) >= 2 ) {
                return false;
            }
            const point offset = p - route.begin;
            return project_to_corridor( entry.stroke, offset.x + 0.5, offset.y + 0.5,
                                        route.square_begin, route.square_end ).distance <
                   entry.stroke.half_width + highway_shoulder;
        } );
    };
    for( int row = 0; row < road_span; ++row ) {
        for( int column = 0; column < road_span; ++column ) {
            const point_bub_ms pos( column, row );
            const std::size_t idx = row * road_span + column;
            const lane_sample &sample = surface[idx];
            const point absolute = origin + pos.raw();
            const double ramp = ( sample.lanes > 0 && bridge_grades ) ?
                                bridge_grades->ramp_distance( corridors[sample.route_index].route,
                                        absolute ) : -1.0;
            if( near_shore && !mapped_narrow_road && shore_kinds[idx] != terrain::land && ramp < 0 ) {
                const ter_id ground = dat.m.ter( pos );
                if( ground == ter_t_pavement || ground == ter_t_pavement_y ||
                    ground == ter_t_atlas_pavement_white || ground == ter_t_sidewalk ||
                    ground == ter_t_zebra || ground == ter_t_guardrail ) {
                    dat.m.ter_set( pos, ter_t_grass.id() );
                    if( dat.m.has_furn( pos ) ) {
                        dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
                    }
                }
                continue;
            }
            if( clean_vanilla_road && ( sample.lanes == 0 ||
                                        sample.distance >= sample.half_width ) ) {
                const ter_id ground = dat.m.ter( pos );
                if( ground == ter_t_pavement || ground == ter_t_pavement_y ||
                    ground == ter_t_atlas_pavement_white || ground == ter_t_sidewalk ) {
                    dat.m.ter_set( pos, ter_t_grass.id() );
                }
                if( sample.lanes == 0 && dat.m.has_furn( pos ) &&
                    dat.m.furn( pos ) != furn_f_street_light ) {
                    dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
                }
            }
            if( sample.lanes == 0 ) {
                if( grade_surface && embankments[idx].weight > 0 ) {
                    const ter_id ground_ter = dat.m.ter( pos );
                    if( is_natural_verge( ground_ter ) ) {
                        const double elevation = embankments[idx].blended_elevation( origin + pos.raw() );
                        dat.m.set_surface_grade( tripoint_bub_ms( pos, 0 ), {
                            static_cast<int>( std::lround( elevation * 100.0 ) ), 0
                        } );
                    }
                }
                continue;
            }
            const int half_width = sample.half_width;
            double elevation = ( grade_weight[idx] > 0 ?
                                 grade_sum[idx] / grade_weight[idx] :
                                 surface_elevation( point_abs_ms( absolute ) ) ) +
                               embankments[idx].lift_offset();
            if( ramp >= 0 ) {
                // The structural ramp must have the same height on both layers.
                elevation = wide_road_height( sample.center, point_abs_ms( absolute ), mapped,
                                              arterials, &corridors[sample.route_index].route, &*bridge_grades );
            }
            const int stripe = static_cast<int>( sample.distance );
            const tripoint_bub_ms tile( pos, 0 );
            if( natural_corridor && !dat.m.has_flag_ter( ter_furn_flag::TFLAG_ROAD, pos ) ) {
                dat.m.i_clear( pos );
                dat.m.remove_trap( tile );
                dat.m.clear_fields( tile );
            }
            if( stripe >= half_width && ( sample.controlled_access || sample.ramp ) ) {
                const active_corridor &route_entry = corridors[sample.route_index];
                const int open_sides = count_open_rail_sides( absolute, route_entry.route,
                                       route_entry.stroke, inside );
                const bool place_rail = ( open_sides >= 1 ) &&
                                        !( sample.auxiliary && open_sides == 1 && stripe == half_width );
                dat.m.ter_set( pos, ( place_rail ? ter_t_guardrail : ter_t_pavement ).id() );
                if( dat.m.has_furn( pos ) ) {
                    dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
                }
                if( grade_surface ) {
                    dat.m.set_surface_grade( tile, {
                        static_cast<int>( std::lround( elevation * 100.0 ) ), 0
                    } );
                }
                continue;
            }
            if( stripe >= half_width ) {
                const ter_id ground = dat.m.ter( pos );
                const bool verge = urban ? is_sidewalk_verge( ground ) : is_natural_verge( ground );
                if( urban && verge ) {
                    dat.m.ter_set( pos, ter_t_sidewalk.id() );
                    if( ( clean_vanilla_road || natural_corridor ) && dat.m.has_furn( pos ) &&
                        dat.m.furn( pos ) != furn_f_street_light ) {
                        dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
                    }
                }
                if( grade_surface && ( verge || urban ) ) {
                    dat.m.set_surface_grade( tile, {
                        static_cast<int>( std::lround( elevation * 100.0 ) ), 0
                    } );
                }
                const int marker = static_cast<int>( std::floor( sample.along ) );
                const int period = urban ? road_span : 2 * road_span;
                if( !sample.ramp && stripe == half_width + ( urban ? 1 : 0 ) && marker % period == 0 &&
                    verge && !dat.m.has_furn( pos ) ) {
                    dat.m.furn_set( pos, furn_f_street_light.id() );
                }
                continue;
            }
            const bool dashed = static_cast<int>( std::abs( sample.along ) ) % 6 < 3;
            const crosswalk_tile crossing = sample.controlled_access ? crosswalk_tile::none :
                                            crosswalks[idx];
            const route_projection chosen_proj{ sample.raw_along, sample.distance, sample.perp,
                                                sample.on_segment };
            const marking_adjustment mark = resolve_corridor_markings( corridors, sample.route_index,
                                            absolute, chosen_proj,
                                            bridge_grades ? &*bridge_grades : nullptr, 0 );
            const int paint_stripe = static_cast<int>( mark.stripe_distance );
            ter_id pavement = crossing == crosswalk_tile::zebra ? ter_t_zebra.id() :
                              crossing == crosswalk_tile::stop_line ? ter_t_atlas_pavement_white.id() :
                              crossing != crosswalk_tile::none ? ter_t_pavement.id() :
                              highway_lane_surface( sample.lanes, paint_stripe, dashed,
                                                    sample.controlled_access, false, sample.half_width,
                                                    sample.ramp, sample.auxiliary,
                                                    mark.stripe_distance, mark.step_major,
                                                    mark.suppress_stripes, mark.clear_median );
            if( ramp >= 0 && ramp < 2 && !( sample.controlled_access && paint_stripe < 2 ) ) {
                pavement = ( ramp < 1 ? ter_t_ramp_up_low : ter_t_ramp_up_high ).id();
            }
            if( ( sample.controlled_access || clean_vanilla_road || natural_corridor ) ?
                dat.m.has_furn( pos ) : dat.m.furn( pos ) == furn_f_street_light ) {
                dat.m.furn_set( pos, furn_str_id::NULL_ID().id() );
            }
            dat.m.ter_set( pos, pavement );
            if( grade_surface ) {
                dat.m.set_surface_grade( tile, {
                    static_cast<int>( std::lround( elevation * 100.0 ) ), 0
                } );
            }
        }
    }
}

static std::vector<road_cell> road_network_impl( point_abs_omt origin, int width, int height,
        bool include_local_streets, unsigned minimum_mapped_lanes )
{
    std::vector<road_cell> roads( width * height );
    const auto set_link = [&roads, width, height]( point p, point q, unsigned lanes,
    urban_road street = urban_road::none ) {
        if( p.x < 0 || p.y < 0 || p.x >= width || p.y >= height ) {
            return;
        }
        const point delta = q - p;
        const om_direction::type direction = delta.x > 0 ? om_direction::type::east :
                                             delta.x < 0 ? om_direction::type::west :
                                             delta.y > 0 ? om_direction::type::south : om_direction::type::north;
        road_cell &cell = roads[p.y * width + p.x];
        cell.connections = om_lines::set_segment( cell.connections, direction );
        if( street == urban_road::none ) {
            cell.lanes = std::max( cell.lanes, lanes );
            cell.mapped_connections = om_lines::set_segment( cell.mapped_connections, direction );
            if( lanes >= 4 ) {
                cell.mapped_wide_connections = om_lines::set_segment( cell.mapped_wide_connections, direction );
                unsigned &road_lanes = cell.mapped_lanes[static_cast<std::size_t>( direction )];
                road_lanes = std::max( road_lanes, lanes );
            } else {
                cell.mapped_narrow_connections = om_lines::set_segment( cell.mapped_narrow_connections, direction );
            }
        } else {
            cell.street_connections = om_lines::set_segment( cell.street_connections, direction );
            cell.street = std::max( cell.street, street );
            if( street == urban_road::arterial ) {
                cell.arterial_connections = om_lines::set_segment( cell.arterial_connections, direction );
            }
        }
    };
    const point first = origin.raw();
    visit_roads( first - point::south_east, first + point( width,
    height ), [&]( const road_segment & s ) {
        visit_road_raster( s.begin, s.end, first - point::south_east,
        first + point( width, height ), [&]( point previous_absolute, point next_absolute ) {
            point previous = previous_absolute - first;
            const point next = next_absolute - first;
            if( next == previous ) {
                return;
            }
            if( next.x != previous.x && next.y != previous.y ) {
                const point corner( next.x, previous.y );
                set_link( previous, corner, s.lanes );
                set_link( corner, previous, s.lanes );
                previous = corner;
            }
            set_link( previous, next, s.lanes );
            set_link( next, previous, s.lanes );
        } );
    }, minimum_mapped_lanes );
    if( !include_local_streets ) {
        return roads;
    }
    // Cache ownership across the one-tile halo. Its geometry has to agree with
    // the separately generated overmap on the other side of every seam.
    const int stride = width + 2;
    struct urban_tile {
        const place *owner = nullptr;
        int density = 0;
    };
    std::vector<urban_tile> tiles( stride * ( height + 2 ) );
    const auto index = [stride]( point p ) {
        return ( p.y + 1 ) * stride + p.x + 1;
    };
    const point_abs_omt halo_origin = origin - point::south_east;
    const point_abs_om lo = project_to<coords::om>( halo_origin );
    const point_abs_om hi = project_to<coords::om>( origin + point( width, height ) );
    const int district_size = urban_district_size();
    const int radius = district_size / 2;
    std::unordered_map<const place *, street_layout> layouts;
    for( int y = lo.y(); y <= hi.y(); ++y ) {
        for( int x = lo.x(); x <= hi.x(); ++x ) {
            for( const urban_district &district : urban_districts_in( point_abs_om( x, y ) ) ) {
                const place *owner = &cities()[district.city_index];
                const point start = district.center.raw() - first - point( radius, radius );
                const point end = start + point( district_size, district_size );
                if( end.x <= -1 || end.y <= -1 || start.x > width || start.y > height ) {
                    continue;
                }
                if( layouts.find( owner ) == layouts.end() ) {
                    street_layout layout = layout_for( *owner );
                    layout.rows.seed = street_hash( owner->position.x() );
                    layout.columns.seed = street_hash( owner->position.y() );
                    layouts.emplace( owner, layout );
                }
                for( int row = std::max( start.y, -1 ); row < std::min( end.y, height + 1 ); ++row ) {
                    for( int col = std::max( start.x, -1 ); col < std::min( end.x, width + 1 ); ++col ) {
                        const point p( col, row );
                        tiles[index( p )] = { owner, urban_density( district, origin + p ) };
                    }
                }
            }
        }
    }
    if( layouts.empty() ) {
        return roads;
    }
    const bool grade_streets = elevation_active();
    const std::vector<terrain> water = grade_streets ? raster( halo_origin, stride, height + 2 ) :
                                       std::vector<terrain> {};
    for( int y = -1; y < height; ++y ) {
        for( int x = -1; x < width; ++x ) {
            const point p( x, y );
            const place *owner = tiles[index( p )].owner;
            if( !owner ) {
                continue;
            }
            for( const point &delta : {
                     point::east, point::south
                 } ) {
                const point q = p + delta;
                const place *other = tiles[index( q )].owner;
                if( !other ) {
                    continue;
                }
                const bool east = delta.x != 0;
                const point absolute = first + p;
                urban_road street = urban_link( layouts.at( owner ), absolute - owner->position.raw(), east );
                if( owner != other ) {
                    street = std::max( street, urban_link( layouts.at( other ), absolute - other->position.raw(),
                                                           east ) );
                }
                const int density = std::min( tiles[index( p )].density, tiles[index( q )].density );
                const int minimum = street == urban_road::arterial ? 6 :
                                    street == urban_road::collector ? 13 : 24;
                if( street != urban_road::none && density >= minimum ) {
                    if( grade_streets && water[index( p )] == terrain::land &&
                        water[index( q )] == terrain::land &&
                        road_edge_grade( origin + p, origin + q ) > 0.12 ) {
                        continue;
                    }
                    set_link( p, q, 0, street );
                    set_link( q, p, 0, street );
                }
            }
        }
    }
    return roads;
}

std::vector<road_cell> road_network( point_abs_omt origin, int width, int height,
                                     bool include_local_streets )
{
    return road_network_impl( origin, width, height, include_local_streets, 0 );
}

std::vector<unsigned> chart_roads( point_abs_omt origin, int width, int height, int stride )
{
    std::vector<unsigned> screen( width * height );
    const point first = origin.raw();
    const auto stamp = [&screen, width, height]( point p, unsigned lanes ) {
        if( p.x >= 0 && p.y >= 0 && p.x < width && p.y < height ) {
            unsigned &value = screen[p.y * width + p.x];
            value = std::max( value, lanes );
        }
    };
    visit_roads( first, first + point( width * stride - 1, height * stride - 1 ),
    [&]( const road_segment & s ) {
        if( stride >= 256 && s.lanes < 4 ) {
            return;
        }
        const point a = divide_xy_round_to_minus_infinity( s.begin - first, stride );
        const point b = divide_xy_round_to_minus_infinity( s.end - first, stride );
        stamp( a, s.lanes );
        for( const point &p : line_to( a, b ) ) {
            stamp( p, s.lanes );
        }
    }, stride >= 256 ? 4 : 0, false );
    return screen;
}

oter_id avenue_flank( bool north_south )
{
    return ( north_south ? oter_atlas_avenue_flank_ns : oter_atlas_avenue_flank_ew ).id();
}

bool is_avenue_flank( const oter_id &terrain )
{
    return terrain == avenue_flank( true ) || terrain == avenue_flank( false );
}

static const oter_id &road_neighbor( const mapgendata &dat, om_direction::type direction )
{
    return dat.neighbor_at( static_cast<om_direction::type>(
                                modulo( static_cast<int>( direction ) - dat.terrain_type()->get_rotation(), 4 ) ) );
}

static int taper_width( int edge, int interior, int distance, int length )
{
    const double t = std::clamp( static_cast<double>( distance ) / length, 0.0, 1.0 );
    return static_cast<int>( std::lround( edge + ( interior - edge ) * t * t * ( 3 - 2 * t ) ) );
}

static void spawn_atlas_street_vehicles( mapgendata &dat, bool north_south, bool east_west )
{
    if( !( north_south || east_west ) || !x_in_y( 67, 100 ) ) {
        return;
    }
    const nested_mapgen_id &pattern = north_south && east_west ?
                                      nested_mapgen_24x24_road_four_way_crossroad_vehicles_city :
                                      north_south ? nested_mapgen_24x24_road_straight_vehicles_city :
                                      nested_mapgen_24x24_road_straight_vehicles_city_ew;
    const auto it = nested_mapgens.find( pattern );
    if( it != nested_mapgens.end() ) {
        if( const auto *recipe = it->second.funcs().pick() ) {
            ( *recipe )->nest( dat, tripoint_rel_ms::zero, "atlas street vehicles" );
        }
    }
}

static bool draw_wide_avenue( mapgendata &dat )
{
    const oter_id terrain = dat.terrain_type();
    const bool flank = is_avenue_flank( terrain );
    const bool vertical = terrain == oter_road_ns || terrain == avenue_flank( true );
    if( !flank && terrain != oter_road_ns && terrain != oter_road_ew ) {
        return false;
    }
    const oter_id side = avenue_flank( vertical );
    const oter_id spine = vertical ? oter_road_ns : oter_road_ew;
    const point across_step = vertical ? point::east : point::south;
    const point along_step = vertical ? point::south : point::east;
    tripoint_abs_omt base = dat.pos();
    int offset = 0;
    if( flank ) {
        for( const int direction : {
                 -1, 1
                 } ) {
            for( int distance = 1; distance <= max_road_flanks; ++distance ) {
                const int from_flank = direction * distance;
                const tripoint_abs_omt candidate = dat.pos() + across_step * from_flank;
                const oter_id terrain_at = overmap_buffer.ter_existing( candidate );
                if( terrain_at == spine ) {
                    base = candidate;
                    offset = -from_flank;
                    break;
                }
                if( terrain_at != side ) {
                    break;
                }
            }
            if( offset != 0 ) {
                break;
            }
        }
    }
    const auto cross_section = [&]( const tripoint_abs_omt & p ) {
        std::array<int, 2> limits{};
        if( overmap_buffer.ter_existing( p ) == spine ) {
            for( int i = 0; i < 2; ++i ) {
                const int direction = i == 0 ? -1 : 1;
                while( std::abs( limits[i] ) < max_road_flanks &&
                       overmap_buffer.ter_existing( p + across_step * ( limits[i] + direction ) ) == side ) {
                    limits[i] += direction;
                }
            }
        }
        return limits;
    };
    const auto limits = cross_section( base );
    const auto same_width = [&]( int along ) {
        return cross_section( base + along_step * along ) == limits;
    };
    const int columns = limits[1] - limits[0] + 1;
    const bool highway = columns >= 3;
    const bool sidewalks = !highway || in_urban_footprint( dat.pos().xy() );
    const bool grade_surface = elevation_active();
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    if( columns == 1 ) {
        if( flank ) {
            dat.m.draw_fill_background( ter_t_grass.id() );
        }
        return flank;
    }
    const bool continues_before = same_width( -1 );
    const bool continues_after = same_width( 1 );
    constexpr int span = SEEX * 2;
    constexpr int taper = span / 2 - 1;
    const int full_middle = ( limits[0] + limits[1] + 1 ) * span / 2;
    const int full_half_width = highway ? columns * span / 2 - 2 : 17;
    const int lanes_per_direction = ( highway ? columns : 2 ) * 2;
    const bool alternating = ( vertical ? base.y() : base.x() ) % 2 == 0;
    std::array<north_america::terrain, span *span> shore_kinds{};
    const bool near_shore = shoreline_water_tiles( dat.pos().xy(), shore_kinds );
    for( int along = 0; along < span; ++along ) {
        const int before = continues_before ? taper : along;
        const int after = continues_after ? taper : span - 1 - along;
        const int expansion = std::min( { taper, before, after } );
        // A contiguous wide cross-section. Each end tapers to the curb lines
        // and center stripe of the single-tile intersection it meets.
        const int middle = taper_width( SEEX, full_middle, expansion, taper );
        const int half_width = taper_width( 8, full_half_width, expansion, taper );
        const int pavement_start = middle - half_width;
        const int pavement_end = middle + half_width;
        const int lane_width = std::max( 2,
                                         ( full_half_width - ( highway ? 2 : 0 ) ) / lanes_per_direction );
        const point_abs_ms centerline = origin + across_step * ( middle - offset * span ) +
                                        along_step * along;
        const int altitude = grade_surface ?
                             static_cast<int>( std::lround( surface_elevation( centerline ) * 100.0 ) ) : 0;
        for( int across = 0; across < span; ++across ) {
            const point_bub_ms tile = vertical ? point_bub_ms( across, along ) :
                                      point_bub_ms( along, across );
            if( near_shore && shore_kinds[tile.y() * span + tile.x()] != terrain::land ) {
                dat.m.ter_set( tile, ter_t_grass.id() );
                continue;
            }
            const int position = across + offset * span;
            const int from_middle = std::abs( position - middle );
            ter_id ground = ter_t_grass.id();
            if( position >= pavement_start && position < pavement_end ) {
                if( position == middle - 1 || ( highway && position == middle ) ) {
                    ground = ter_t_pavement_y.id();
                } else if( from_middle > 0 && from_middle <= lane_width * ( lanes_per_direction - 1 ) &&
                           from_middle < half_width - 1 && from_middle % lane_width == 0 &&
                           along % 6 < 3 ) {
                    ground = ter_t_atlas_pavement_white.id();
                } else {
                    ground = ter_t_pavement.id();
                }
            } else if( sidewalks && position >= pavement_start - 3 && position < pavement_end + 3 ) {
                ground = ter_t_sidewalk.id();
            }
            dat.m.ter_set( tile, ground );
            if( grade_surface && ground != ter_t_grass ) {
                dat.m.set_surface_grade( tripoint_bub_ms( tile, 0 ), { altitude, 0 } );
            }
        }
        if( expansion == taper && along == ( alternating ? 11 : 12 ) ) {
            const int curb = ( alternating ? pavement_start - 1 : pavement_end ) - offset * span;
            if( curb >= 0 && curb < span ) {
                const point_bub_ms lamp = vertical ? point_bub_ms( curb, along ) :
                                          point_bub_ms( along, curb );
                if( ( !near_shore || shore_kinds[lamp.y() * span + lamp.x()] == terrain::land ) &&
                    !dat.m.has_furn( lamp ) ) {
                    dat.m.furn_set( lamp, furn_f_street_light.id() );
                }
            }
        }
    }
    // The second tile shares the carriageway but generates separately.
    if( !flank && !highway ) {
        spawn_atlas_street_vehicles( dat, vertical, !vertical );
    }
    return true;
}

static std::vector<point> deck_centerline( std::size_t links )
{
    constexpr int center = SEEX;
    std::vector<point> endpoints;
    for( const auto direction : om_direction::all ) {
        if( om_lines::has_segment( links, direction ) ) {
            endpoints.push_back( point( center, center ) + center * om_direction::displace(
                                     direction ).raw() );
        }
    }
    const point middle( center, center );
    std::vector<point> curve;
    // Edge midpoints and tangents agree with vanilla decks and bridgehead ramps.
    if( endpoints.size() == 2 && endpoints[0] + endpoints[1] != 2 * middle ) {
        for( int i = 0; i <= 32; ++i ) {
            const double t = i / 32.0;
            const double a = ( 1.0 - t ) * ( 1.0 - t );
            const double b = 2.0 * t * ( 1.0 - t );
            const double c = t * t;
            curve.emplace_back( std::lround( a * endpoints[0].x + b * center + c * endpoints[1].x ),
                                std::lround( a * endpoints[0].y + b * center + c * endpoints[1].y ) );
        }
    } else {
        for( const point &endpoint : endpoints ) {
            curve.insert( curve.end(), 1, middle );
            const auto arm = line_to( middle, endpoint );
            curve.insert( curve.end(), arm.begin(), arm.end() );
        }
    }
    return curve;
}

static void draw_bridge_water( mapgendata &dat )
{
    if( dat.has_predecessor() && dat.last_predecessor()->is_water() ) {
        const oter_id predecessor = dat.last_predecessor();
        mapgendata water_dat( dat, predecessor );
        water_dat.pop_last_predecessor();
        if( run_mapgen_func( predecessor->get_mapgen_id(), water_dat ) ) {
            return;
        }
    }
    dat.m.draw_fill_background( ter_t_water_moving_dp.id() );
}

static void draw_curve_support( mapgendata &dat, const oter_id &deck )
{
    draw_bridge_water( dat );
    const auto curve = deck_centerline( deck->get_line() );
    if( !curve.empty() ) {
        const point pier = curve[curve.size() / 2];
        dat.m.draw_square_ter( ter_t_concrete_wall.id(), point_bub_ms( pier - point::south_east ),
                               point_bub_ms( pier + point::south_east ), dat.zlevel() );
    }
}

static void draw_raised_deck( mapgendata &dat )
{
    constexpr int span = 2 * SEEX;
    const auto curve = deck_centerline( dat.terrain_type()->get_line() );
    dat.m.draw_fill_background( ter_t_open_air.id() );
    for( int y = 0; y < span; ++y ) {
        for( int x = 0; x < span; ++x ) {
            const point tile( x, y );
            int distance = span * span;
            for( const point &sample : curve ) {
                const point offset = sample - tile;
                distance = std::min( distance, offset.x * offset.x + offset.y * offset.y );
            }
            if( distance <= 100 ) {
                const ter_str_id &terrain = distance == 0 && ( x + y ) % 6 < 3 ?
                                            ter_t_pavement_y_hw_air : distance < 81 ? ter_t_pavement_hw_air :
                                            distance < 93 ? ter_t_sidewalk_hw_air : ter_t_guardrail_hw_air;
                dat.m.ter_set( point_bub_ms( tile ), terrain.id() );
            }
        }
    }
}

static bool draw_wide_bridge( mapgendata &dat )
{
    if( dat.zlevel() < 0 || dat.zlevel() > 1 ) {
        return false;
    }
    const oter_type_str_id type = dat.terrain_type()->get_type_id();
    const oter_id above = dat.zlevel() == 0 && type == oter_type_road ?
                          overmap_buffer.ter_existing( dat.pos() + tripoint::above ) : oter_id();
    const bool street_underpass = dat.zlevel() == 0 && type == oter_type_road &&
                                  above && above->get_type_id() == oter_type_atlas_raised_bridge_deck;
    const bool bridge = type == oter_type_bridge || type == oter_type_bridge_road ||
                        type == oter_type_atlas_raised_bridge_deck ||
                        type == oter_type_bridgehead_ground || type == oter_type_bridgehead_ramp ||
                        street_underpass;
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    if( !bridge ) {
        // A wilderness overmap label must not hide an existing freeway span plan.
        if( dat.zlevel() == 1 && dat.terrain_type()->get_uniform_terrain() != ter_t_open_air ) {
            return false;
        }
        const tripoint_abs_omt ground_pos( dat.pos().xy(), 0 );
        const oter_id ground = dat.zlevel() == 0 ? dat.terrain_type() :
                               overmap_buffer.ter_existing( ground_pos );
        if( !ground || ground->is_water() ||
            overmap_buffer.overmap_special_at( ground_pos ) ||
            ( ground->get_type_id() != oter_type_road &&
              ground != oter_atlas_highway_north_south && ground != oter_atlas_highway_east_west &&
              !overmap_location_land->test( ground ) &&
              ground->get_type_id().str().compare( 0, 9, "na_biome_" ) != 0 ) ||
            !wide_highway_at( dat.pos().xy(), mapped, arterials ) ) {
            return false;
        }
        const std::vector<unsigned char> roads{ highway_footprint_at( dat.pos().xy(), mapped,
                                                arterials, false ) };
        if( !wide_bridge_footprint( dat.pos().xy(), 1, 1, mapped, arterials, roads ).front().present ) {
            return false;
        }
    }
    const wide_bridge_query bridges( dat.pos().xy(), mapped, arterials );
    if( bridges.candidates.empty() ) {
        return false;
    }
    std::vector<active_corridor> corridors;
    const point halo( wide_highway_halo, wide_highway_halo );
    const bool grade_surface = elevation_active();
    const double collect_pad = std::hypot( SEEX, SEEY ) +
                               ( dat.zlevel() == 0 && grade_surface ? embankment_skirt_width : 0.0 );
    const auto collect = [&corridors, &dat, collect_pad]( const wide_route & route ) {
        const highway_stroke stroke = make_highway_stroke( route );
        const point local = dat.pos().xy().raw() * road_span - route.begin;
        if( highway_distance( stroke, local.x + SEEX, local.y + SEEY ) <
            stroke.half_width + highway_shoulder + collect_pad ) {
            corridors.push_back( { route, stroke } );
        }
    };
    visit_wide_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
                       mapped, arterials, true, collect );
    visit_local_road_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
                             mapped, arterials, true, collect );
    for( const wide_bridge_span *span : bridges.candidates ) {
        if( !span->overpass ) {
            for( const wide_route &route : span->connections ) {
                collect( route );
            }
        }
    }
    if( corridors.empty() ) {
        return false;
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const bool dry_ground = dat.zlevel() == 0 &&
                            raster( dat.pos().xy(), 1, 1 ).front() == terrain::land;
    std::array<terrain, road_span *road_span> shore_kinds{};
    const bool near_shore = dry_ground && type == oter_type_bridgehead_ground &&
                            shoreline_water_tiles( dat.pos().xy(), shore_kinds );
    if( dat.zlevel() == 1 ) {
        dat.m.draw_fill_background( ter_t_open_air.id() );
    } else if( !dry_ground ) {
        draw_bridge_water( dat );
    } else {
        dat.m.draw_fill_background( ter_t_grass.id() );
    }
    const auto allowed = [&bridges, &dat, dry_ground]( const active_corridor & entry, point p ) {
        const double ramp = bridges.ramp_distance( entry.route, p );
        return !bridges.replaces( entry.route, entry.stroke, p ) &&
               ( dat.zlevel() == 0 ? ramp < 2 && ( dry_ground || ramp >= 0 ) : ramp >= 0 );
    };
    const auto inside = [&corridors, &allowed]( point p, bool highway_only ) {
        return std::any_of( corridors.begin(), corridors.end(),
        [p, highway_only, &allowed]( const active_corridor & entry ) {
            if( highway_only && !entry.route.controlled_access && !entry.route.ramp &&
                !entry.route.auxiliary ) {
                return false;
            }
            if( !allowed( entry, p ) ) {
                return false;
            }
            const point offset = p - entry.route.begin;
            return project_to_corridor( entry.stroke, offset.x + 0.5, offset.y + 0.5,
                                        entry.route.square_begin, entry.route.square_end ).distance <
                   entry.stroke.half_width + highway_shoulder;
        } );
    };
    for( int y = 0; y < road_span; ++y ) {
        for( int x = 0; x < road_span; ++x ) {
            const point absolute = origin.raw() + point( x, y );
            const std::size_t idx = y * road_span + x;
            std::optional<std::size_t> chosen_idx;
            route_projection chosen_proj{};
            double ground_sum = 0;
            double ground_weight = 0;
            embankment_sample embankment;
            for( std::size_t r_idx = 0; r_idx < corridors.size(); ++r_idx ) {
                const wide_route &route = corridors[r_idx].route;
                const highway_stroke &stroke = corridors[r_idx].stroke;
                const point offset = absolute - route.begin;
                const route_projection proj = project_to_corridor( stroke, offset.x + 0.5, offset.y + 0.5,
                                              route.square_begin, route.square_end );
                const double distance = proj.distance;
                const double corridor = stroke.half_width + highway_shoulder;
                if( bridges.replaces( route, stroke, absolute ) ) {
                    continue;
                }
                if( distance >= corridor || !allowed( corridors[r_idx], absolute ) ) {
                    if( dry_ground && grade_surface ) {
                        embankment.accumulate( absolute, route, stroke, distance, corridor,
                                               bridges );
                    }
                    continue;
                }
                if( grade_surface && distance < corridor ) {
                    const double along = std::clamp( proj.raw_along, 0.0, stroke.length );
                    const point projected = route.begin + point( std::lround( along * stroke.east ),
                                            std::lround( along * stroke.south ) );
                    const double weight = ( corridor - distance ) * ( corridor - distance );
                    ground_sum += weight * surface_elevation( point_abs_ms( projected ) );
                    ground_weight += weight;
                    if( dry_ground ) {
                        embankment.accumulate( absolute, route, stroke, distance, corridor,
                                               bridges );
                    }
                }
                const bool paved = distance < stroke.half_width;
                const bool existing_paved = chosen_idx &&
                                            chosen_proj.distance < corridors[*chosen_idx].stroke.half_width;
                const bool preferred = !chosen_idx ||
                                       corridor_preferred( paved, route, distance, proj.perp,
                                               true, existing_paved,
                                               corridors[*chosen_idx].route,
                                               chosen_proj.distance, chosen_proj.perp );
                if( distance < corridor && preferred ) {
                    chosen_idx = r_idx;
                    chosen_proj = proj;
                }
            }
            const tripoint_bub_ms p( x, y, dat.zlevel() );
            if( !chosen_idx ) {
                if( dry_ground && dat.zlevel() == 0 && embankment.weight == 0 ) {
                    const bool has_pier = std::any_of( bridges.candidates.begin(), bridges.candidates.end(),
                    [&absolute]( const wide_bridge_span * span ) {
                        if( !span->overpass || span->ramp_distance( absolute ) < 5.0 ) {
                            return false;
                        }
                        const double cx = absolute.x + 0.5;
                        const double cy = absolute.y + 0.5;
                        const double st_c = cx * span->east + cy * span->south;
                        const double ac_c = cy * span->east - cx * span->south;
                        constexpr double bent_spacing = 24.0;
                        const double bent_st = std::round( st_c / bent_spacing ) * bent_spacing;
                        if( bent_st < span->low + 3.0 || bent_st > span->high - 3.0 ||
                            std::abs( st_c - bent_st ) > 1.0 ) {
                            return false;
                        }
                        const double mid = ( span->across_low + span->across_high ) * 0.5;
                        const double half_span = ( span->across_high - span->across_low ) * 0.5;
                        const double inset = std::min( 5.0, half_span * 0.35 );
                        const double outer = std::max( 0.0, half_span - inset );
                        const auto hits_col = [ac_c]( double target_ac ) {
                            return std::abs( ac_c - std::round( target_ac ) ) <= 1.0;
                        };
                        if( half_span <= 11.5 ) {
                            return hits_col( mid - outer ) || hits_col( mid + outer );
                        }
                        const int side_cols = std::max( 1, static_cast<int>( std::round( outer / 11.0 ) ) );
                        const double step = outer / side_cols;
                        for( int k = -side_cols; k <= side_cols; ++k ) {
                            if( hits_col( mid + k * step ) ) {
                                return true;
                            }
                        }
                        return false;
                    } );
                    if( has_pier ) {
                        dat.m.ter_set( p, ter_t_concrete_wall.id() );
                    }
                }
                if( dry_ground && grade_surface && embankment.weight > 0 ) {
                    const double height = embankment.blended_elevation( absolute );
                    dat.m.set_surface_grade( p, { static_cast<int>( std::lround( height * 100 ) ), 0 } );
                }
                continue;
            }
            const wide_route *chosen = &corridors[*chosen_idx].route;
            const highway_stroke &stroke = corridors[*chosen_idx].stroke;
            const double ramp = bridges.ramp_distance( *chosen, absolute );
            if( near_shore && shore_kinds[idx] != terrain::land && ramp < 0 ) {
                continue;
            }
            const int stripe = static_cast<int>( chosen_proj.distance );
            const bool roadway = stripe < stroke.half_width;
            const bool elevated = dat.zlevel() == 1;
            const bool highway = chosen->controlled_access || chosen->ramp;
            const int open_sides = !roadway ? count_open_rail_sides( absolute, *chosen, stroke,
            [&inside, highway]( point next ) {
                return inside( next, highway );
            } ) : 0;
            const bool rail = !roadway && open_sides > 0 && ( elevated || highway ) &&
                              !( chosen->auxiliary && open_sides == 1 && stripe == stroke.half_width );
            ter_id ground = ter_t_open_air.id();
            int paint_stripe = stripe;
            if( rail ) {
                ground = ( elevated ? ter_t_guardrail_hw_air : ter_t_guardrail ).id();
            } else if( !roadway ) {
                ground = ( highway ? ( elevated ? ter_t_pavement_hw_air : ter_t_pavement ) :
                           ( elevated ? ter_t_sidewalk_hw_air : ter_t_sidewalk ) ).id();
            } else {
                const marking_adjustment mark = resolve_corridor_markings( corridors, *chosen_idx,
                                                absolute, chosen_proj, &bridges, dat.zlevel() );
                paint_stripe = static_cast<int>( mark.stripe_distance );
                const bool dashed = static_cast<int>( std::abs( ( absolute.x + 0.5 ) * stroke.east +
                                                      ( absolute.y + 0.5 ) * stroke.south ) ) % 6 < 3;
                ground = highway_lane_surface( chosen->lanes, paint_stripe, dashed,
                                               chosen->controlled_access, elevated, stroke.half_width,
                                               chosen->ramp, chosen->auxiliary,
                                               mark.stripe_distance, mark.step_major,
                                               mark.suppress_stripes, mark.clear_median );
            }
            if( ramp >= 0 && ramp < 2 && !rail &&
                !( chosen->controlled_access && paint_stripe < 2 ) ) {
                const bool low = ramp < 1;
                ground = ( elevated ? ( low ? ter_t_ramp_down_low : ter_t_ramp_down_high ) :
                           ( low ? ter_t_ramp_up_low : ter_t_ramp_up_high ) ).id();
            }
            dat.m.ter_set( p, ground );
            if( grade_surface ) {
                double height = ( ground_weight > 0 ? ground_sum / ground_weight :
                                  surface_elevation( point_abs_ms( absolute ) ) ) +
                                embankment.lift_offset();
                if( ramp >= 0 ) {
                    const point offset = absolute - chosen->begin;
                    const double along = std::clamp( ( offset.x + 0.5 ) * stroke.east +
                                                     ( offset.y + 0.5 ) * stroke.south, 0.0, stroke.length );
                    const point projected = chosen->begin + point( std::lround( along * stroke.east ),
                                            std::lround( along * stroke.south ) );
                    height = wide_road_height( point_abs_ms( projected ), point_abs_ms( absolute ),
                                               mapped, arterials, chosen, &bridges );
                }
                height -= dat.zlevel() * floor_height_m;
                dat.m.set_surface_grade( p, { static_cast<int>( std::lround( height * 100 ) ), 0 } );
            }
        }
    }
    return true;
}

static std::optional<double> mapped_crossing_height( point_abs_omt tile )
{
    static lru_cache<point_abs_omt, double> cache;
    const double missing = std::numeric_limits<double>::lowest();
    const double cached = cache.get( tile, std::numeric_limits<double>::quiet_NaN() );
    if( !std::isnan( cached ) ) {
        return cached == missing ? std::nullopt : std::optional<double>( cached );
    }
    constexpr int radius = 32;
    constexpr int side = 2 * radius + 1;
    const point_abs_omt origin = tile - point( radius, radius );
    const auto water = raster( origin, side, side );
    const auto roads = road_network( origin, side, side );
    const auto links = [&roads]( int i ) {
        return roads[i].mapped_connections | roads[i].arterial_connections;
    };
    int seed = radius * side + radius;
    if( water[seed] == terrain::land ) {
        bool found = false;
        for( const om_direction::type dir : om_direction::all ) {
            const point step = om_direction::displace( dir ).raw();
            const int next = seed + step.y * side + step.x;
            if( om_lines::has_segment( links( seed ), dir ) && water[next] != terrain::land ) {
                seed = next;
                found = true;
                break;
            }
        }
        if( !found ) {
            cache.insert( 2048, tile, missing );
            return std::nullopt;
        }
    }
    std::vector<int> pending{ seed };
    std::set<int> seen{ seed };
    std::set<int> banks;
    double deck = missing;
    for( std::size_t i = 0; i < pending.size(); ++i ) {
        const int key = pending[i];
        const point p( key % side, key / side );
        if( p.x == 0 || p.y == 0 || p.x == side - 1 || p.y == side - 1 ) {
            cache.insert( 2048, tile, missing );
            return std::nullopt;
        }
        const point_abs_ms center = project_to<coords::ms>( origin + p ) + point( SEEX, SEEY );
        const std::optional<water_level> level = generated_water_surface( center );
        deck = std::max( deck, ( level ? level->metres : surface_elevation( center ) ) + 5.0 );
        for( const om_direction::type dir : om_direction::all ) {
            if( !om_lines::has_segment( links( key ), dir ) ) {
                continue;
            }
            const point next = p + om_direction::displace( dir ).raw();
            const int n = next.y * side + next.x;
            if( !om_lines::has_segment( links( n ), om_direction::opposite( dir ) ) ) {
                continue;
            }
            if( water[n] == terrain::land ) {
                banks.insert( n );
                deck = std::max( deck, surface_elevation(
                                     project_to<coords::ms>( origin + next ) + point( SEEX, SEEY ) +
                                     om_direction::displace( dir ).raw() * SEEX ) );
            } else if( seen.insert( n ).second ) {
                pending.push_back( n );
            }
        }
    }
    if( banks.size() < 2 ) {
        cache.insert( 2048, tile, missing );
        return std::nullopt;
    }
    for( const int key : seen ) {
        cache.insert( 2048, origin + point( key % side, key / side ), deck );
    }
    for( const int key : banks ) {
        cache.insert( 2048, origin + point( key % side, key / side ), deck );
    }
    return deck;
}

void grade_water_crossing( mapgendata &dat )
{
    if( !elevation_active() || dat.zlevel() < 0 || dat.zlevel() > 1 ) {
        return;
    }
    const oter_id terrain = dat.terrain_type();
    const oter_type_str_id type = terrain->get_type_id();
    const bool approach = type == oter_type_bridgehead_ground || type == oter_type_bridgehead_ramp;
    const bool deck_tile = type == oter_type_bridge_road || type == oter_type_atlas_raised_bridge_deck;
    const bool ground_bridge = dat.zlevel() == 0 && type == oter_type_atlas_road_bridge;
    std::vector<point> water_directions;
    if( dat.zlevel() == 0 && type == oter_type_road && dat.region.place_roads ) {
        const road_cell road = road_network( dat.pos().xy(), 1, 1 ).front();
        for( const om_direction::type dir : om_direction::all ) {
            if( om_lines::has_segment( road.mapped_narrow_connections, dir ) &&
                road_neighbor( dat, dir )->get_type_id() == oter_type_atlas_road_bridge ) {
                water_directions.push_back( om_direction::displace( dir ).raw() );
            }
        }
    }
    const bool narrow_bank = !water_directions.empty();
    const bool narrow_crossing = ground_bridge || narrow_bank;
    if( !approach && !narrow_crossing && !( deck_tile && dat.zlevel() == 1 ) ) {
        return;
    }
    if( !narrow_crossing && dat.m.get_surface_grade( tripoint_bub_ms( SEEX, SEEY, dat.zlevel() ) ) ) {
        return;
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    std::optional<double> deck = mapped_crossing_height( dat.pos().xy() );
    if( !deck && narrow_crossing ) {
        const point water = narrow_bank ? water_directions.front() * road_span : point::zero;
        if( const auto level = generated_water_surface( origin + point( SEEX, SEEY ) + water ) ) {
            deck = level->metres + 5.0;
        }
    }
    if( !deck ) {
        return;
    }
    const point outward = approach ? om_direction::displace( terrain->get_dir() ).raw() :
                          narrow_bank ? -water_directions.front() : point::zero;
    const double land = approach || narrow_bank ? surface_elevation( origin + point( SEEX, SEEY ) +
                        outward * SEEX ) : *deck;
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const tripoint_bub_ms p( x, y, dat.zlevel() );
            const ter_id id = dat.m.ter( p );
            if( ( !narrow_crossing && dat.m.get_surface_grade( p ) ) ||
                !( id->has_flag( ter_furn_flag::TFLAG_ROAD ) ||
                   id->has_flag( ter_furn_flag::TFLAG_RAMP ) ||
                   id->has_flag( ter_furn_flag::TFLAG_RAMP_UP ) ||
                   id->has_flag( ter_furn_flag::TFLAG_RAMP_DOWN ) || id == ter_t_guardrail ||
                   id == ter_t_guardrail_hw_air ) ) {
                continue;
            }
            double fraction = approach ? std::clamp( 0.5 -
                                    ( ( x - SEEX ) * outward.x + ( y - SEEY ) * outward.y ) /
                                    static_cast<double>( road_span ), 0.0, 1.0 ) : 1.0;
            if( narrow_bank ) {
                fraction = 0;
                for( const point &direction : water_directions ) {
                    fraction = std::max( fraction, std::clamp( 0.5 +
                                         ( ( x - SEEX ) * direction.x + ( y - SEEY ) * direction.y ) /
                                         static_cast<double>( road_span ), 0.0, 1.0 ) );
                }
            }
            const double height = land + fraction * ( *deck - land );
            dat.m.set_surface_grade( p, {
                static_cast<int>( std::lround( ( height - dat.zlevel() * floor_height_m ) * 100 ) ), 0
            } );
        }
    }
}

bool draw_mapped_road( mapgendata &dat )
{
    if( !active() ) {
        return false;
    }
    const oter_type_str_id type = dat.terrain_type()->get_type_id();
    if( draw_wide_bridge( dat ) ) {
        return true;
    }
    if( dat.zlevel() == 1 && type == oter_type_atlas_raised_bridge_deck ) {
        draw_raised_deck( dat );
        return true;
    }
    if( dat.zlevel() <= 0 && type == oter_type_bridge ) {
        const oter_id deck = overmap_buffer.ter_existing( tripoint_abs_omt( dat.pos().xy(), 1 ) );
        if( deck->get_type_id() == oter_type_atlas_raised_bridge_deck ) {
            draw_curve_support( dat, deck );
            return true;
        }
    }
    if( dat.zlevel() != 0 ) {
        return false;
    }
    if( dat.terrain_type() == oter_atlas_highway_north_south ||
        dat.terrain_type() == oter_atlas_highway_east_west ) {
        dat.m.draw_fill_background( ter_t_grass.id() );
        return true;
    }
    if( draw_wide_avenue( dat ) ) {
        return true;
    }
    if( type != oter_type_atlas_road_bridge ) {
        return false;
    }
    const auto neighbors = road_network( dat.pos().xy() - point::south_east, 3, 3 );
    const road_cell &cell = neighbors[4];
    const std::size_t links = dat.terrain_type()->get_line();
    draw_bridge_water( dat );

    const auto width_for = []( const road_cell & c ) {
        if( c.street == urban_road::arterial && c.lanes <= 4 ) {
            return 9;
        }
        if( c.lanes < 4 ) {
            return 8;
        }
        return static_cast<int>( c.lanes ) * ( c.lanes == 12 ? 2 : 3 ) / 2;
    };
    const bool north = om_lines::has_segment( links, om_direction::type::north );
    const bool east = om_lines::has_segment( links, om_direction::type::east );
    const bool south = om_lines::has_segment( links, om_direction::type::south );
    const bool west = om_lines::has_segment( links, om_direction::type::west );
    constexpr int center = SEEX;
    const int half_width = std::min( width_for( cell ), center - 3 );
    const int lanes_per_dir = std::max( 2, static_cast<int>( std::max( cell.lanes, 2U ) ) );
    const int lane_width = std::max( 2, half_width / lanes_per_dir );
    constexpr int sidewalk_width = 2;
    std::array<int, 4> edge_width{};
    for( const auto dir : om_direction::all ) {
        const point delta = om_direction::displace( dir ).raw();
        const road_cell &other = neighbors[4 + delta.y * 3 + delta.x];
        const oter_id &adjacent = road_neighbor( dat, dir );
        int width = 8;
        // Match the original 16-tile street and the narrow end of an avenue.
        // Keep the wider cross-section across uninterrupted highway or bridge spans.
        if( adjacent->get_type_id() == oter_type_atlas_road_bridge ) {
            width = std::min( half_width, width_for( other ) );
        }
        edge_width[static_cast<int>( dir )] = width;
    }
    const bool junction = static_cast<int>( north ) + east + south + west >= 3;
    const auto surface = [&]( int across, int along, int width ) {
        if( junction &&
            ( along == 2 || along == 2 * center - 3 ) && across % 2 == 0 ) {
            return ter_t_zebra.id();
        }
        if( across == center - 1 ) {
            return ter_t_pavement_y.id();
        }
        if( across > center - width && across < center + width - 1 && across != center &&
            ( across - center ) % lane_width == 0 && along % 6 < 3 ) {
            return ter_t_atlas_pavement_white.id();
        }
        return ter_t_pavement.id();
    };
    const auto in_arm = []( int across, int along, int width, bool negative, bool positive ) {
        return across >= center - width && across < center + width &&
               ( ( negative && along < center + width ) || ( positive && along >= center - width ) );
    };
    std::array<int, 2 * SEEY> vertical_width{};
    std::array<int, 2 * SEEX> horizontal_width{};
    for( int i = 0; i < center; ++i ) {
        vertical_width[i] = taper_width( edge_width[0], half_width, i, center - 1 );
        vertical_width[2 * center - 1 - i] = taper_width( edge_width[2], half_width, i, center - 1 );
        horizontal_width[i] = taper_width( edge_width[3], half_width, i, center - 1 );
        horizontal_width[2 * center - 1 - i] = taper_width( edge_width[1], half_width, i, center - 1 );
    }
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const int vy = vertical_width[y];
            const int hx = horizontal_width[x];
            const bool vertical = in_arm( x, y, vy, north, south );
            const bool horizontal = in_arm( y, x, hx, west, east );
            const bool has_sidewalk = in_arm( x, y, vy + sidewalk_width, north, south ) ||
                                      in_arm( y, x, hx + sidewalk_width, west, east );
            const int barrier = sidewalk_width + 1;
            const bool has_rail = in_arm( x, y, vy + barrier, north, south ) ||
                                  in_arm( y, x, hx + barrier, west, east );
            if( vertical || horizontal || has_sidewalk || has_rail ) {
                const ter_id ground = vertical && horizontal ? ter_t_pavement.id() :
                                      vertical ? surface( x, y, vy ) : horizontal ? surface( y, x, hx ) :
                                      has_sidewalk ? ter_t_sidewalk.id() : ter_t_guardrail.id();
                dat.m.ter_set( point_bub_ms( x, y ), ground );
            }
        }
    }
    return true;
}

static bool connect_highway_service_mouths( mapgendata &dat )
{
    const auto special = overmap_buffer.overmap_special_at( dat.pos() );
    if( !special ) {
        return false;
    }
    const bool city_streets = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    for( const highway_service_site &site : highway_services( dat.pos().xy() - point( 2, 2 ),
            5, 5, city_streets ) ) {
        if( site.building != *special ||
            std::find( site.lots.begin(), site.lots.end(), dat.pos().xy() ) == site.lots.end() ) {
            continue;
        }
        const point origin = project_to<coords::ms>( dat.pos().xy() ).raw();
        for( int mouth = 0; mouth < 2; ++mouth ) {
            if( project_to<coords::omt>( site.mouths[mouth] ) != dat.pos().xy() ) {
                continue;
            }
            const point delta = site.mouths[1 - mouth].raw() - site.mouths[mouth].raw();
            const point inward( ( delta.x > 0 ) - ( delta.x < 0 ),
                                ( delta.y > 0 ) - ( delta.y < 0 ) );
            const point across( -inward.y, inward.x );
            const point start = site.mouths[mouth].raw() - origin;
            constexpr int blend = 6;
            const double road_height = wide_road_height( site.mouths[mouth], site.mouths[mouth],
                                       true, city_streets );
            for( int lane = -3; lane <= 3; ++lane ) {
                const point end = start + inward * blend + across * lane;
                if( end.x < 0 || end.y < 0 || end.x >= road_span || end.y >= road_span ) {
                    continue;
                }
                const double lot_height = altitude_at( dat.m, tripoint_bub_ms( end.x, end.y, 0 ) );
                for( int depth = 0; depth <= blend; ++depth ) {
                    const point p = start + inward * depth + across * lane;
                    if( p.x < 0 || p.y < 0 || p.x >= road_span || p.y >= road_span ) {
                        continue;
                    }
                    const point_bub_ms local( p );
                    const ter_id ground = dat.m.ter( local );
                    if( dat.m.has_furn( local ) ||
                        ( ground != ter_t_pavement && ground != ter_t_pavement_y &&
                          ground != ter_t_atlas_pavement_white && ground != ter_t_sidewalk &&
                          ground != ter_t_concrete ) ) {
                        continue;
                    }
                    dat.m.ter_set( local, ter_t_pavement.id() );
                    if( elevation_active() ) {
                        const double fraction = static_cast<double>( depth ) / blend;
                        dat.m.set_surface_grade( tripoint_bub_ms( p.x, p.y, 0 ), {
                            static_cast<int>( std::lround( ( road_height + fraction *
                                                             ( lot_height - road_height ) ) * 100 ) ), 0
                        } );
                    }
                }
            }
        }
        return true;
    }
    return false;
}

void connect_wide_road_driveways( mapgendata &dat )
{
    const oter_id terrain = dat.terrain_type();
    if( !active() || dat.zlevel() != 0 || terrain->has_flag( oter_flags::bridge ) ) {
        return;
    }
    if( connect_highway_service_mouths( dat ) ) {
        return;
    }
    const auto paved = []( ter_id ground ) {
        return ground == ter_t_pavement || ground == ter_t_pavement_y ||
               ground == ter_t_atlas_pavement_white || ground == ter_t_zebra;
    };
    const auto is_dirt_surface = []( ter_id ground ) {
        return ground == ter_t_dirt || ground == ter_t_dirtfloor_no_roof ||
               ground == ter_t_railroad_rubble;
    };
    const auto is_rural_driveway_lot = []( const oter_id & omt ) {
        if( !omt || omt->is_road() || is_avenue_flank( omt ) || omt->is_water() ||
            omt->has_flag( oter_flags::bridge ) ) {
            return false;
        }
        const std::string &tid = omt->get_type_id().str();
        const std::string &mid = omt->get_mapgen_id();
        const auto has_key = []( std::string_view s ) {
            static constexpr std::array<std::string_view, 8> keys = {{
                    "farm", "ranch", "dairy", "cabin", "cottage", "camp",
                    "trailhead", "rural"
                }
            };
            return std::any_of( keys.begin(), keys.end(), [&s]( std::string_view k ) {
                return s.find( k ) != std::string::npos;
            } );
        };
        return has_key( tid ) || has_key( mid );
    };
    const auto is_driveway_lot = []( const oter_id & omt ) {
        if( !omt || omt->is_road() || is_avenue_flank( omt ) || omt->is_water() ||
            omt->has_flag( oter_flags::bridge ) ) {
            return false;
        }
        const std::string &tid = omt->get_type_id().str();
        const std::string &mid = omt->get_mapgen_id();
        const auto has_key = []( std::string_view s ) {
            static constexpr std::array<std::string_view, 23> keys = {{
                    "parking", "s_lot", "s_gas", "restaurant", "diner", "fast",
                    "store", "supermarket", "megastore", "mall", "shopping",
                    "plaza", "cardealer", "garage", "motel", "bank", "drive",
                    "warehouse", "factory", "hospital", "police", "fire_station",
                    "school"
                }
            };
            return std::any_of( keys.begin(), keys.end(), [&s]( std::string_view k ) {
                return s.find( k ) != std::string::npos;
            } );
        };
        return has_key( tid ) || has_key( mid );
    };
    const auto is_pure_lot_fallback = []( const oter_id & omt ) {
        if( !omt ) {
            return false;
        }
        const std::string &tid = omt->get_type_id().str();
        const std::string &mid = omt->get_mapgen_id();
        const auto has_key = []( std::string_view s ) {
            return s.find( "parking" ) != std::string::npos ||
                   s.find( "s_lot" ) != std::string::npos ||
                   s.find( "s_gas" ) != std::string::npos;
        };
        return has_key( tid ) || has_key( mid );
    };
    const auto clearable_road_curb = [&paved]( const oter_id & road_omt,
    ter_id ground, furn_id furn ) {
        const bool furn_ok = !furn || !furn->has_flag( ter_furn_flag::TFLAG_WALL );
        if( !furn_ok ) {
            return false;
        }
        if( paved( ground ) || ground == ter_t_sidewalk || ground == ter_t_concrete ||
            ground->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
            ground->has_flag( ter_furn_flag::TFLAG_TREE ) ||
            ground->has_flag( ter_furn_flag::TFLAG_SHRUB ) ) {
            return true;
        }
        return !is_highway_omt( road_omt ) && ground == ter_t_guardrail;
    };
    const auto clearable_lot_curb = [&paved]( ter_id ground, furn_id furn, int depth ) {
        const bool furn_ok = !furn || ( depth <= 2 && furn == furn_f_street_light );
        if( !furn_ok ) {
            return false;
        }
        return paved( ground ) || ground == ter_t_sidewalk || ground == ter_t_concrete ||
               ( ground->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) &&
                 !ground->has_flag( ter_furn_flag::TFLAG_TREE ) &&
                 !ground->has_flag( ter_furn_flag::TFLAG_SHRUB ) &&
                 ground->movecost > 0 );
    };
    const auto submap_tile = []( const tripoint_abs_omt & omt, point local ) ->
    std::pair<submap *, point_sm_ms> {
        if( local.x < 0 || local.x >= road_span || local.y < 0 || local.y >= road_span )
        {
            return { nullptr, point_sm_ms::zero };
        }
        const tripoint_abs_sm sm_pos = project_to<coords::sm>( omt ) +
                                       point( local.x / SEEX, local.y / SEEY );
        return { MAPBUFFER.get_submap_if_loaded( sm_pos ), point_sm_ms( local.x % SEEX, local.y % SEEY ) };
    };
    const bool mapped = dat.region.place_roads || dat.region.overmap_highway.has_value();
    const bool arterials = dat.region.city_spec && dat.region.get_settings_city().city_size > 0;
    const point halo( wide_highway_halo, wide_highway_halo );
    auto load_streets = [&]() {
        std::vector<wide_route> streets;
        if( !mapped && !arterials ) {
            return streets;
        }
        visit_wide_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
        mapped, arterials, true, [&streets]( const wide_route & route ) {
            if( !route.controlled_access && !route.ramp && !route.auxiliary ) {
                streets.push_back( route );
            }
        } );
        visit_local_road_routes( dat.pos().xy() - halo, 2 * halo.x + 1, 2 * halo.y + 1,
        mapped, arterials, true, [&streets]( const wide_route & route ) {
            streets.push_back( route );
        } );
        return streets;
    };
    const auto road_elevation_near = [&]( const std::vector<wide_route> &streets,
    point_abs_ms road_tile_abs ) {
        const point outside = road_tile_abs.raw();
        double nearest = std::numeric_limits<double>::max();
        std::optional<point> road_center;
        for( const wide_route &route : streets ) {
            const highway_stroke stroke = make_highway_stroke( route );
            const point offset = outside - route.begin;
            const double distance = highway_distance( stroke, offset.x, offset.y );
            if( distance < stroke.half_width + highway_shoulder && distance < nearest ) {
                nearest = distance;
                const double along = std::clamp( offset.x * stroke.east + offset.y * stroke.south,
                                                 0.0, stroke.length );
                road_center = route.begin + point( std::lround( along * stroke.east ),
                                                   std::lround( along * stroke.south ) );
            }
        }
        if( !road_center ) {
            const point_abs_omt omt = project_to<coords::omt>( road_tile_abs );
            const point center = project_to<coords::ms>( omt ).raw() + point( SEEX, SEEY );
            road_center = center;
        }
        return wide_road_height( point_abs_ms( *road_center ), road_tile_abs, mapped, arterials );
    };

    const bool is_road_tile = terrain->is_road() || is_avenue_flank( terrain );
    if( is_road_tile ) {
        if( ( mapped && controlled_highway_at( dat.pos().xy(), arterials ) ) ||
            is_highway_omt( terrain ) ) {
            return;
        }
        bool modified_neighbor = false;
        const std::vector<wide_route> streets = load_streets();
        for( const om_direction::type direction : om_direction::all ) {
            const point outward = om_direction::displace( direction ).raw();
            const tripoint_abs_omt n_omt( dat.pos().xy() + outward, 0 );
            const oter_id &neighbor = overmap_buffer.ter_existing( n_omt );
            if( !neighbor || neighbor->is_road() || is_avenue_flank( neighbor ) ||
                neighbor->is_water() || neighbor->has_flag( oter_flags::bridge ) ) {
                continue;
            }
            const auto at_road = [outward]( int across, int depth ) {
                return outward.x ? point( outward.x < 0 ? depth : road_span - 1 - depth, across ) :
                       point( across, outward.y < 0 ? depth : road_span - 1 - depth );
            };
            const auto at_lot = [outward]( int across, int depth ) {
                return outward.x ? point( outward.x > 0 ? depth : road_span - 1 - depth, across ) :
                       point( across, outward.y > 0 ? depth : road_span - 1 - depth );
            };
            std::array<int, road_span> road_entry{};
            std::array<int, road_span> lot_entry{};
            std::array<bool, road_span> lot_is_dirt{};
            std::array<bool, road_span> lot_packed_dirt{};
            road_entry.fill( -1 );
            lot_entry.fill( -1 );
            const bool neighbor_is_dirt_road = is_dirt_road_omt( neighbor );
            const bool allow_dirt = neighbor_is_dirt_road || is_rural_driveway_lot( neighbor );
            bool neighbor_loaded = true;
            for( int across = 0; across < road_span; ++across ) {
                // Probe road apron depth inward toward main carriageway.
                for( int depth = 0; depth <= 6; ++depth ) {
                    const point p = at_road( across, depth );
                    const ter_id ground = dat.m.ter( point_bub_ms( p ) );
                    const furn_id furn = dat.m.furn( point_bub_ms( p ) );
                    if( paved( ground ) && !furn ) {
                        road_entry[across] = depth;
                        break;
                    }
                    if( !clearable_road_curb( terrain, ground, furn ) ) {
                        break;
                    }
                }
                // Check neighbor lot if already generated in RAM to match exact driveways.
                for( int depth = 0; depth <= 6 && neighbor_loaded; ++depth ) {
                    auto [sm, lp] = submap_tile( n_omt, at_lot( across, depth ) );
                    if( sm == nullptr ) {
                        neighbor_loaded = false;
                        break;
                    }
                    if( depth + 2 > 6 ) {
                        break;
                    }
                    auto [sm1, lp1] = submap_tile( n_omt, at_lot( across, depth + 1 ) );
                    auto [sm2, lp2] = submap_tile( n_omt, at_lot( across, depth + 2 ) );
                    if( sm1 == nullptr || sm2 == nullptr ) {
                        neighbor_loaded = false;
                        break;
                    }
                    const ter_id g0 = sm->get_ter( lp );
                    const furn_id f0 = sm->get_furn( lp );
                    if( !clearable_lot_curb( g0, f0, depth ) ) {
                        break;
                    }
                    const ter_id g1 = sm1->get_ter( lp1 );
                    const ter_id g2 = sm2->get_ter( lp2 );
                    const bool paved_match = paved( g0 ) && paved( g1 ) && paved( g2 );
                    const bool dirt_match = allow_dirt && is_dirt_surface( g0 ) &&
                                            is_dirt_surface( g1 ) && is_dirt_surface( g2 );
                    if( ( paved_match || dirt_match ) &&
                        clearable_lot_curb( g1, sm1->get_furn( lp1 ), depth + 1 ) &&
                        clearable_lot_curb( g2, sm2->get_furn( lp2 ), depth + 2 ) ) {
                        lot_entry[across] = depth + 2;
                        lot_is_dirt[across] = !paved_match;
                        lot_packed_dirt[across] = !paved_match &&
                                                  ( g0 != ter_t_dirt || g1 != ter_t_dirt || g2 != ter_t_dirt );
                        break;
                    }
                }
            }
            const auto carve_band = [&]( int begin, int end, bool use_lot_apron, bool dirt_apron ) {
                const auto is_apron_surface = [&]( ter_id id ) {
                    return paved( id ) || ( dirt_apron && is_dirt_surface( id ) );
                };
                for( int across = begin; across < end; ++across ) {
                    if( road_entry[across] < 0 || ( use_lot_apron && lot_entry[across] < 0 ) ) {
                        continue;
                    }
                    const int r_depth_end = road_entry[across];
                    const point inside_road = at_road( across, r_depth_end );
                    const double road_h = altitude_at( dat.m, tripoint_bub_ms( inside_road.x, inside_road.y, 0 ) );
                    double lot_h = road_h;
                    int l_depth_end = use_lot_apron ? lot_entry[across] : -1;
                    if( l_depth_end >= 0 ) {
                        int ref_depth = l_depth_end;
                        for( int d = l_depth_end + 1; d <= 6; ++d ) {
                            auto [sm_d, lp_d] = submap_tile( n_omt, at_lot( across, d ) );
                            if( sm_d == nullptr || !is_apron_surface( sm_d->get_ter( lp_d ) ) ) {
                                break;
                            }
                            ref_depth = d;
                        }
                        auto [sm_in, lp_in] = submap_tile( n_omt, at_lot( across, ref_depth ) );
                        if( sm_in != nullptr ) {
                            if( const graded_surface *g = sm_in->get_grade( lp_in ) ) {
                                lot_h = g->centimetres / 100.0;
                            }
                        }
                        l_depth_end = ref_depth;
                    } else if( neighbor_loaded ) {
                        auto [sm_edge, lp_edge] = submap_tile( n_omt, at_lot( across, 0 ) );
                        if( sm_edge != nullptr ) {
                            if( const graded_surface *g = sm_edge->get_grade( lp_edge ) ) {
                                lot_h = g->centimetres / 100.0;
                            }
                        }
                    } else {
                        ( void )road_elevation_near;
                    }
                    const int total_span = r_depth_end + 1 + ( l_depth_end >= 0 ? l_depth_end + 1 : 0 );
                    for( int depth = 0; depth <= r_depth_end; ++depth ) {
                        const point_bub_ms p( at_road( across, depth ) );
                        if( !dirt_apron ) {
                            dat.m.ter_set( p, ter_t_pavement.id() );
                        } else if( !paved( dat.m.ter( p ) ) ) {
                            dat.m.ter_set( p, ter_t_dirt.id() );
                        }
                        if( dat.m.has_furn( p ) ) {
                            dat.m.furn_set( p, furn_str_id::NULL_ID().id() );
                        }
                        if( elevation_active() && total_span > 1 ) {
                            const int step = r_depth_end - depth;
                            const double fraction = static_cast<double>( step ) / total_span;
                            dat.m.set_surface_grade( tripoint_bub_ms( p.x(), p.y(), 0 ), {
                                static_cast<int>( std::lround( ( road_h + fraction * ( lot_h - road_h ) ) * 100 ) ), 0
                            } );
                        }
                    }
                    if( l_depth_end >= 0 ) {
                        for( int depth = 0; depth <= l_depth_end; ++depth ) {
                            auto [sm, lp] = submap_tile( n_omt, at_lot( across, depth ) );
                            if( sm == nullptr ) {
                                continue;
                            }
                            if( !dirt_apron ) {
                                if( sm->get_ter( lp ) != ter_t_pavement.id() ) {
                                    sm->set_ter( lp, ter_t_pavement.id() );
                                    modified_neighbor = true;
                                }
                            } else if( !is_dirt_surface( sm->get_ter( lp ) ) && !paved( sm->get_ter( lp ) ) ) {
                                sm->set_ter( lp, ter_t_dirt.id() );
                                modified_neighbor = true;
                            }
                            if( sm->get_furn( lp ) != furn_str_id::NULL_ID().id() ) {
                                sm->set_furn( lp, furn_str_id::NULL_ID().id() );
                                modified_neighbor = true;
                            }
                            if( elevation_active() && total_span > 1 ) {
                                const int step = r_depth_end + 1 + depth;
                                const double fraction = static_cast<double>( step ) / total_span;
                                sm->set_grade( lp, {
                                    static_cast<int>( std::lround( ( road_h + fraction * ( lot_h - road_h ) ) * 100 ) ), 0
                                } );
                            }
                        }
                    }
                }
            };
            const bool dirt_road_fallback = !neighbor_loaded && neighbor_is_dirt_road &&
                                            ( ( neighbor->is_linear() &&
                                                om_lines::has_segment( neighbor->get_line(),
                                                        om_direction::opposite( direction ) ) ) ||
                                              neighbor->get_type_id().str() == "dirt_road_farm_parking" );
            if( neighbor_loaded ) {
                for( int first = 0; first < road_span; ) {
                    if( lot_entry[first] < 0 || road_entry[first] < 0 ) {
                        ++first;
                        continue;
                    }
                    const bool is_dirt = lot_is_dirt[first];
                    bool has_packed = lot_packed_dirt[first];
                    int end = first;
                    while( end < road_span && lot_entry[end] >= 0 && road_entry[end] >= 0 &&
                           lot_is_dirt[end] == is_dirt ) {
                        has_packed = has_packed || lot_packed_dirt[end];
                        ++end;
                    }
                    const int band_len = end - first;
                    first = end;
                    if( band_len < 3 ) {
                        continue;
                    }
                    if( is_dirt && !neighbor_is_dirt_road && !has_packed && band_len > 10 ) {
                        continue;
                    }
                    const int width = std::min( 6, band_len );
                    const int begin = ( end - band_len ) + ( band_len - width ) / 2;
                    carve_band( begin, begin + width, true, is_dirt );
                }
            } else if( is_pure_lot_fallback( neighbor ) || dirt_road_fallback ) {
                constexpr int cut_begin = 9;
                constexpr int cut_end = 15;
                int hits = 0;
                for( int across = cut_begin; across < cut_end; ++across ) {
                    if( road_entry[across] >= 0 ) {
                        ++hits;
                    }
                }
                if( hits >= 3 ) {
                    carve_band( cut_begin, cut_end, false, dirt_road_fallback );
                }
            }
        }
        if( modified_neighbor ) {
            reality_bubble().invalidate_map_cache( 0 );
        }
        return;
    }

    const bool this_dirt_road = is_dirt_road_omt( terrain );
    const bool allow_dirt_lot = this_dirt_road || is_rural_driveway_lot( terrain );
    bool has_driveway = false;
    for( int y = 0; y < road_span && !has_driveway; ++y ) {
        for( int x = 0; x < road_span && !has_driveway; ++x ) {
            const ter_id t = dat.m.ter( point_bub_ms( x, y ) );
            has_driveway = paved( t ) || ( allow_dirt_lot && is_dirt_surface( t ) );
        }
    }
    if( !has_driveway || ( !mapped && !arterials ) ) {
        return;
    }
    const std::vector<wide_route> streets = load_streets();
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const bool pure_lot = is_pure_lot_fallback( terrain );
    ( void )is_driveway_lot;
    bool modified_road = false;
    for( const om_direction::type direction : om_direction::all ) {
        const point outward = om_direction::displace( direction ).raw();
        const tripoint_abs_omt n_omt( dat.pos().xy() + outward, 0 );
        const oter_id &neighbor = overmap_buffer.ter_existing( n_omt );
        if( !neighbor || ( !neighbor->is_road() && !is_avenue_flank( neighbor ) ) ||
            neighbor->has_flag( oter_flags::bridge ) ||
            ( mapped && controlled_highway_at( n_omt.xy(), arterials ) ) ||
            is_highway_omt( neighbor ) ) {
            continue;
        }
        const auto at = [outward]( int across, int depth ) {
            return outward.x ? point( outward.x < 0 ? depth : road_span - 1 - depth, across ) :
                   point( across, outward.y < 0 ? depth : road_span - 1 - depth );
        };
        const auto at_road = [outward]( int across, int depth ) {
            return outward.x ? point( outward.x > 0 ? depth : road_span - 1 - depth, across ) :
                   point( across, outward.y > 0 ? depth : road_span - 1 - depth );
        };
        std::array<int, road_span> entry;
        std::array<bool, road_span> entry_dirt{};
        std::array<bool, road_span> entry_packed{};
        entry.fill( -1 );
        for( int across = 0; across < road_span; ++across ) {
            for( int depth = 0; depth <= 6; ++depth ) {
                const point p0 = at( across, depth );
                const tripoint_bub_ms t0( p0.x, p0.y, 0 );
                if( !clearable_lot_curb( dat.m.ter( t0 ), dat.m.furn( t0 ), depth ) ) {
                    break;
                }
                if( depth + 2 > 6 ) {
                    break;
                }
                const point p1 = at( across, depth + 1 );
                const point p2 = at( across, depth + 2 );
                const tripoint_bub_ms t1( p1.x, p1.y, 0 );
                const tripoint_bub_ms t2( p2.x, p2.y, 0 );
                const ter_id g0 = dat.m.ter( t0 );
                const ter_id g1 = dat.m.ter( t1 );
                const ter_id g2 = dat.m.ter( t2 );
                const bool paved_match = paved( g0 ) && paved( g1 ) && paved( g2 );
                const bool dirt_match = allow_dirt_lot && is_dirt_surface( g0 ) &&
                                        is_dirt_surface( g1 ) && is_dirt_surface( g2 );
                if( ( paved_match || dirt_match ) &&
                    clearable_lot_curb( g1, dat.m.furn( t1 ), depth + 1 ) &&
                    clearable_lot_curb( g2, dat.m.furn( t2 ), depth + 2 ) ) {
                    entry[across] = depth + 2;
                    entry_dirt[across] = !paved_match;
                    entry_packed[across] = !paved_match &&
                                           ( g0 != ter_t_dirt || g1 != ter_t_dirt || g2 != ter_t_dirt );
                    break;
                }
            }
        }
        const auto apply_cut = [&]( int begin, int end, bool dirt_apron ) {
            const int width = end - begin;
            if( width < 3 ) {
                return;
            }
            const auto is_apron_surface = [&]( ter_id id ) {
                return paved( id ) || ( dirt_apron && is_dirt_surface( id ) );
            };
            const point outside = origin.raw() + at( begin + width / 2, 0 ) + outward * 4;
            const double road_height = road_elevation_near( streets, point_abs_ms( outside ) );
            for( int across = begin; across < begin + width; ++across ) {
                const int interior = entry[across];
                if( interior < 0 ) {
                    continue;
                }
                // Check if adjacent road submaps are resident so we can also clear its sidewalk strip.
                int road_apron = -1;
                for( int rdepth = 0; rdepth <= 6; ++rdepth ) {
                    auto [sm, lp] = submap_tile( n_omt, at_road( across, rdepth ) );
                    if( sm == nullptr ) {
                        road_apron = -1;
                        break;
                    }
                    const ter_id rg = sm->get_ter( lp );
                    const furn_id rf = sm->get_furn( lp );
                    if( paved( rg ) && !rf ) {
                        road_apron = rdepth;
                        break;
                    }
                    if( !clearable_road_curb( neighbor, rg, rf ) ) {
                        road_apron = -1;
                        break;
                    }
                }
                int ramp_end = interior;
                for( int d = interior + 1; d <= 6; ++d ) {
                    const point pd = at( across, d );
                    const tripoint_bub_ms td( pd.x, pd.y, 0 );
                    if( !clearable_lot_curb( dat.m.ter( td ), dat.m.furn( td ), d ) ||
                        !is_apron_surface( dat.m.ter( td ) ) ) {
                        break;
                    }
                    ramp_end = d;
                }
                const point inside = at( across, ramp_end );
                const double lot_height = altitude_at( dat.m, tripoint_bub_ms( inside.x, inside.y, 0 ) );
                const int ramp_pad = road_apron >= 0 ? road_apron + 1 : 4;
                const int total_span = ramp_end + ramp_pad;
                for( int depth = 0; depth <= interior; ++depth ) {
                    const point p = at( across, depth );
                    const point_bub_ms bp( p );
                    if( !dirt_apron ) {
                        dat.m.ter_set( bp, ter_t_pavement.id() );
                    } else if( !is_dirt_surface( dat.m.ter( bp ) ) && !paved( dat.m.ter( bp ) ) ) {
                        dat.m.ter_set( bp, ter_t_dirt.id() );
                    }
                    if( dat.m.has_furn( bp ) ) {
                        dat.m.furn_set( bp, furn_str_id::NULL_ID().id() );
                    }
                }
                if( elevation_active() && total_span > 0 ) {
                    double start_road_h = road_height;
                    if( road_apron >= 0 ) {
                        auto [sm_in, lp_in] = submap_tile( n_omt, at_road( across, road_apron ) );
                        if( sm_in != nullptr ) {
                            if( const graded_surface *g = sm_in->get_grade( lp_in ) ) {
                                start_road_h = g->centimetres / 100.0;
                            }
                        }
                    }
                    for( int depth = 0; depth <= ramp_end; ++depth ) {
                        const point p = at( across, depth );
                        const double fraction = static_cast<double>( depth + ramp_pad ) / total_span;
                        dat.m.set_surface_grade( tripoint_bub_ms( p.x, p.y, 0 ), {
                            static_cast<int>( std::lround( ( start_road_h + fraction *
                                                             ( lot_height - start_road_h ) ) * 100 ) ), 0
                        } );
                    }
                }
                if( road_apron >= 0 ) {
                    double actual_road_h = road_height;
                    auto [sm_in, lp_in] = submap_tile( n_omt, at_road( across, road_apron ) );
                    if( sm_in != nullptr ) {
                        if( const graded_surface *g = sm_in->get_grade( lp_in ) ) {
                            actual_road_h = g->centimetres / 100.0;
                        }
                    }
                    const ter_id road_fill = dirt_apron ? ter_t_dirt.id() : ter_t_pavement.id();
                    for( int rdepth = 0; rdepth < road_apron; ++rdepth ) {
                        auto [sm, lp] = submap_tile( n_omt, at_road( across, rdepth ) );
                        if( sm == nullptr ) {
                            continue;
                        }
                        if( sm->get_ter( lp ) != road_fill ) {
                            sm->set_ter( lp, road_fill );
                            modified_road = true;
                        }
                        if( sm->get_furn( lp ) != furn_str_id::NULL_ID().id() ) {
                            sm->set_furn( lp, furn_str_id::NULL_ID().id() );
                            modified_road = true;
                        }
                        if( elevation_active() && total_span > 0 ) {
                            const int step = road_apron - 1 - rdepth;
                            const double fraction = static_cast<double>( step ) / total_span;
                            sm->set_grade( lp, {
                                static_cast<int>( std::lround( ( actual_road_h + fraction *
                                                                 ( lot_height - actual_road_h ) ) * 100 ) ), 0
                            } );
                        }
                    }
                }
            }
        };
        if( pure_lot &&
        std::count_if( entry.begin() + 9, entry.begin() + 15, []( int v ) {
        return v >= 0;
    } ) >= 4 ) {
            apply_cut( 9, 15, false );
            continue;
        }
        for( int first = 0; first < road_span; ) {
            if( entry[first] < 0 ) {
                ++first;
                continue;
            }
            const bool is_dirt = entry_dirt[first];
            bool has_packed = entry_packed[first];
            int end = first;
            while( end < road_span && entry[end] >= 0 && entry_dirt[end] == is_dirt ) {
                has_packed = has_packed || entry_packed[end];
                ++end;
            }
            const int band_len = end - first;
            const int width = std::min( 6, band_len );
            const int begin = first + ( band_len - width ) / 2;
            first = end;
            if( width < 3 ) {
                continue;
            }
            if( is_dirt && !this_dirt_road && !has_packed && band_len > 10 ) {
                continue;
            }
            apply_cut( begin, begin + width, is_dirt );
        }
    }
    if( modified_road ) {
        reality_bubble().invalidate_map_cache( 0 );
    }
}

} // namespace north_america
