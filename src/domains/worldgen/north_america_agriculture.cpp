#include "domains/worldgen/north_america_agriculture_internal.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_ecology_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/items/item_stack.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/regional_climate.h"
#include "item.h"
#include "sim/world/world_runtime.h"

static const oter_str_id oter_farmland_straight_east( "farmland_straight_east" );
static const oter_str_id oter_farmland_straight_north( "farmland_straight_north" );
static const oter_str_id oter_field( "field" );

namespace
{

unsigned long long splitmix64_mix( unsigned long long x )
{
    x += 0x9E3779B97F4A7C15ULL;
    x = ( x ^ ( x >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
    x = ( x ^ ( x >> 27 ) ) * 0x94D049BB133111EBULL;
    return x ^ ( x >> 31 );
}

double dem_slope_at( point_abs_ms center )
{
    const std::optional<double> e = north_america::dem_elevation( center + point( 48, 0 ) );
    const std::optional<double> w = north_america::dem_elevation( center + point( -48, 0 ) );
    const std::optional<double> n = north_america::dem_elevation( center + point( 0, -48 ) );
    const std::optional<double> s = north_america::dem_elevation( center + point( 0, 48 ) );
    if( !e || !w || !n || !s ) {
        return 0.0;
    }
    return std::hypot( ( *e - *w ) / 96.0, ( *s - *n ) / 96.0 );
}

} // namespace
namespace north_america
{
namespace
{

struct agriculture_atlas {
    std::vector<detail::farm_style> styles;
    std::map<std::string, double> canadian_belts;
    std::map<std::string, double> us_agroforestry;
    std::map<std::string, double> us_belts;

    agriculture_atlas() {
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_agriculture.json",
        [this]( const JsonValue & value ) {
            const JsonObject root = value.get_object();
            root.allow_omitted_members();
            if( root.get_int( "version" ) != 1 ) {
                root.throw_error( "Unsupported North America agriculture atlas version" );
            }
            root.read( "canada_farms_with_windbreaks_percent", canadian_belts );
            root.read( "us_farms_with_agroforestry_percent", us_agroforestry );
            root.read( "us_windbreaks_among_agroforestry_percent", us_belts );
            for( const JsonObject jo : root.get_array( "profiles" ) ) {
                jo.allow_omitted_members();
                detail::farm_style style;
                jo.read( "jurisdictions", style.jurisdictions );
                if( jo.has_member( "bounds" ) ) {
                    style.bounds = detail::habitat_bounds( jo );
                }
                const JsonArray parcel = jo.get_array( "parcel" );
                style.parcel = point( parcel.get_int( 0 ), parcel.get_int( 1 ) );
                style.angle = jo.get_float( "angle", 0 ) * 0.0174532925199433;
                style.margin = jo.get_float( "margin", 5 );
                style.shape = jo.get_string( "shape", "" );
                style.pivot_fraction = jo.get_float( "pivot_fraction", 0 );
                style.contour = jo.get_bool( "contour", false );
                jo.read( "windward", style.windward );
                style.belt_rows = jo.get_int( "belt_rows", 1 );
                style.belt_spacing = jo.get_int( "belt_spacing", 12 );
                style.strip_width = jo.get_int( "strip_width", 0 );
                if( style.parcel.x < 3 || style.parcel.y < 3 || style.belt_spacing < 3 ||
                    style.belt_rows < 1 || style.belt_rows > 3 || style.margin < 0 ) {
                    jo.throw_error( "Invalid regional field dimensions" );
                }
                styles.push_back( std::move( style ) );
            }
        } );
        if( styles.empty() ) {
            styles.emplace_back();
        }
    }
};

const agriculture_atlas &get_agriculture()
{
    static const agriculture_atlas data;
    return data;
}

bool contains_geo( const std::array<double, 4> &bounds, regional_climate::coordinates geo )
{
    return geo.longitude >= bounds[0] && geo.latitude >= bounds[1] &&
           geo.longitude <= bounds[2] && geo.latitude <= bounds[3];
}

struct parcel_split {
    int sub_id = 0;
    double rx = 0;
    double ry = 0;
    int sw = 1;
    int sh = 1;
};

parcel_split subdivide_macro_section( int mw, int mh, int /*mx*/, int /*my*/, double lx, double ly,
                                      int h )
{
    const int scheme = h % 6;
    const int jx = ( ( h / 6 ) % 3 - 1 ) * std::max( 1, mw / 12 );
    const int jy = ( ( h / 18 ) % 3 - 1 ) * std::max( 1, mh / 12 );
    const int sx = mw / 2 + jx;
    const int sy = mh / 2 + jy;
    switch( scheme ) {
        case 0:
            return { 0, lx, ly, mw, mh };
        case 1:
            return lx >= sx ? parcel_split{ 1, lx - sx, ly, mw - sx, mh }
                   : parcel_split{ 0, lx, ly, sx, mh };
        case 2:
            return ly >= sy ? parcel_split{ 2, lx, ly - sy, mw, mh - sy }
                   : parcel_split{ 0, lx, ly, mw, sy };
        case 3: {
            const bool right = lx >= sx;
            const bool bot = ly >= sy;
            return { ( bot ? 2 : 0 ) + ( right ? 1 : 0 ), right ? lx - sx : lx,
                     bot ? ly - sy : ly, right ? mw - sx : sx, bot ? mh - sy : sy };
        }
        case 4:
            if( lx < sx ) {
                return { 0, lx, ly, sx, mh };
            }
            return ly >= sy ? parcel_split{ 2, lx - sx, ly - sy, mw - sx, mh - sy }
                   : parcel_split{ 1, lx - sx, ly, mw - sx, sy };
        default:
            if( ly < sy ) {
                return { 0, lx, ly, mw, sy };
            }
            return lx >= sx ? parcel_split{ 2, lx - sx, ly - sy, mw - sx, mh - sy }
                   : parcel_split{ 1, lx, ly - sy, sx, mh - sy };
    }
}

detail::farm_plot rotated_ribbon_plot( const detail::farm_style &style, double x, double y,
                                        double c, double s )
{
    const int kx = static_cast<int>( std::floor( x / style.parcel.x ) );
    const int ky = static_cast<int>( std::floor( y / style.parcel.y ) );
    const double lx = x - kx * style.parcel.x;
    const double ly = y - ky * style.parcel.y;
    int sub = 0;
    double ry = ly;
    int sh = style.parcel.y;
    if( style.parcel.y >= 12 && detail::hash2d_unit( kx, ky, 0x4C4F4E47ULL ) < 0.45 ) {
        const int sy = style.parcel.y / 2;
        if( ly >= sy ) {
            sub = 1;
            ry = ly - sy;
            sh = style.parcel.y - sy;
        } else {
            sh = sy;
        }
    }
    const double cx = ( kx + 0.5 ) * style.parcel.x;
    const double cy = ky * style.parcel.y + ( sub == 1 ? style.parcel.y / 2 + sh * 0.5 : sh * 0.5 );
    const point pkey( kx * 2 + sub, ky );
    return { pkey, lx, ry, style.parcel.x, sh, cx * c - cy * s, cy * c + cx * s,
             lx, ly, style.parcel.x, style.parcel.y, point( kx, ky ),
             false, false, false };
}

double cultivation_suitability( point_abs_ms center, int coverage, const detail::farm_style &style )
{
    const ground_profile ground = mapped_ground_at( center );
    // Agricultural observations can overlap drained wetlands such as the Carrot Valley.
    if( ground.wetland == 'W' ||
        ( coverage < 70 && std::string_view( "BFSM" ).find( ground.wetland ) != std::string_view::npos ) ||
        ( coverage < 30 && ground.bedrock_depth_m == 1 ) ) {
        return 0.0;
    }
    const double frozen = permafrost_coverage_at( center ) >= 40 ? 0.25 : 1.0;
    const double slope = dem_slope_at( center );
    const double slope_lo = style.contour ? 0.030 : 0.020;
    const double slope_hi = style.contour ? 0.075 : 0.055;
    if( slope >= slope_hi ) {
        return 0.0;
    }
    if( slope > slope_lo ) {
        const double t = ( slope - slope_lo ) / ( slope_hi - slope_lo );
        return frozen * ( 1.0 - t * t * ( 3.0 - 2.0 * t ) );
    }
    return frozen;
}

double agricultural_tract_rank( const detail::farm_plot &plot )
{
    // Adjacent parcels share a smoothly varying selection rank on the scale of
    // several fields. Normalize the blend so the rank keeps a similar spread
    // near lattice corners and between them.
    constexpr double spacing = 64;
    const double x = plot.center_omt_x / spacing;
    const double y = plot.center_omt_y / spacing;
    const int ix = static_cast<int>( std::floor( x ) );
    const int iy = static_cast<int>( std::floor( y ) );
    const double fx = x - ix;
    const double fy = y - iy;
    const double sx = fx * fx * ( 3 - 2 * fx );
    const double sy = fy * fy * ( 3 - 2 * fy );
    const std::array<double, 4> weights = {
        ( 1 - sx ) * ( 1 - sy ), sx * ( 1 - sy ), ( 1 - sx ) * sy, sx * sy
    };
    double combined = 0.0;
    double weight_squared = 0.0;
    for( std::size_t i = 0; i < weights.size(); ++i ) {
        const int corner = static_cast<int>( i );
        const double sample = detail::hash2d_unit( ix + corner % 2, iy + corner / 2,
                              0x43524F5054524143ULL );
        combined += weights[i] * ( sample - 0.5 );
        weight_squared += weights[i] * weights[i];
    }
    return 0.5 + combined / std::sqrt( weight_squared );
}

bool plot_has_headland( const detail::farm_plot &plot )
{
    // One overmap cell on just one side of a broad field divide. Keep narrow
    // ribbon lots and circular pivot edges free of this rectangular margin.
    return !plot.pivot && ( ( plot.width >= 12 && plot.x < 0.8 ) ||
                            ( plot.height >= 12 && plot.y < 0.8 ) );
}

} // namespace

namespace detail
{

double hash2d_unit( int ix, int iy, unsigned long long seed )
{
    const unsigned long long key =
        ( static_cast<unsigned long long>( static_cast<unsigned int>( ix ) ) |
          ( static_cast<unsigned long long>( static_cast<unsigned int>( iy ) ) << 32 ) ) ^ seed;
    const unsigned long long mixed = splitmix64_mix( key );
    return static_cast<double>( mixed >> 11 ) * ( 1.0 / 9007199254740992.0 );
}

const farm_style &farm_style_at( point_abs_omt pos )
{
    const auto &styles = get_agriculture().styles;
    const point_abs_ms center = project_to<coords::ms>( pos ) + point( SEEX, SEEY );
    const std::string_view jurisdiction = jurisdiction_at( center );
    const auto geo = location( center );
    for( const farm_style &style : styles ) {
        if( contains_geo( style.bounds, geo ) &&
            ( style.jurisdictions.empty() || std::any_of( style.jurisdictions.begin(),
        style.jurisdictions.end(), [&]( const std::string & code ) {
            return jurisdiction == code ||
                   ( code.size() == 2 && jurisdiction.substr( 0, 2 ) == code );
        } ) ) ) {
            return style;
        }
    }
    return styles.back();
}

farm_plot farm_plot_at( const farm_style &style, point_abs_ms pos )
{
    const double px = pos.x() / static_cast<double>( 2 * SEEX );
    const double py = pos.y() / static_cast<double>( 2 * SEEY );
    const double c = std::cos( style.angle );
    const double s = std::sin( style.angle );
    double x = px * c + py * s;
    double y = py * c - px * s;
    if( style.shape == "irregular" ) {
        x += 1.0 * std::sin( py / 13.0 ) + 0.55 * std::sin( py / 5.0 );
        y += 0.85 * std::sin( px / 17.0 );
    }
    if( style.shape == "pivot" ) {
        const int kx = static_cast<int>( std::floor( x / style.parcel.x ) );
        const int ky = static_cast<int>( std::floor( y / style.parcel.y ) );
        const double lx = x - kx * style.parcel.x;
        const double ly = y - ky * style.parcel.y;
        const point key( kx, ky );
        if( hash2d_unit( kx, ky, 0x7069766fULL ) < style.pivot_fraction ) {
            const double dx = lx - 0.5 * style.parcel.x;
            const double dy = ly - 0.5 * style.parcel.y;
            const double r = 0.45 * std::min( style.parcel.x, style.parcel.y );
            const double cxs = ( kx + 0.5 ) * style.parcel.x;
            const double cys = ( ky + 0.5 ) * style.parcel.y;
            return { key, lx, ly, style.parcel.x, style.parcel.y,
                     cxs * c - cys * s, cys * c + cxs * s,
                     lx, ly, style.parcel.x, style.parcel.y, key,
                     true, dx * dx + dy * dy > r * r,
                     hash2d_unit( kx, ky, 0x4F524945ULL ) < 0.5 };
        }
    }
    const bool ribbon = std::min( style.parcel.x, style.parcel.y ) * 2 <
                        std::max( style.parcel.x, style.parcel.y );
    if( ribbon && std::abs( style.angle ) > 1e-4 ) {
        return rotated_ribbon_plot( style, x, y, c, s );
    }
    const int mw = std::clamp( style.parcel.x * 4 / 3, 6, 34 );
    const int mh = std::clamp( style.parcel.y * 4 / 3, 8, 34 );
    const int mx = static_cast<int>( std::floor( x / mw ) );
    const int my = static_cast<int>( std::floor( y / mh ) );
    const double lx = x - mx * mw;
    const double ly = y - my * mh;
    const int h = static_cast<int>( hash2d_unit( mx, my, 0x53554244ULL ) * 1000.0 );
    const parcel_split sp = subdivide_macro_section( mw, mh, mx, my, lx, ly, h );
    const point pkey( mx * 4 + ( sp.sub_id & 3 ), my * 4 + ( h % 6 ) );
    const double cxs = mx * mw + ( lx - sp.rx + sp.sw * 0.5 );
    const double cys = my * mh + ( ly - sp.ry + sp.sh * 0.5 );
    const bool rows_along_x = ( sp.sw > sp.sh * 1.15 ) ||
                              ( !( sp.sh > sp.sw * 1.15 ) &&
                                hash2d_unit( pkey.x, pkey.y, 0x4F524945ULL ) < 0.5 );
    const bool horiz = rows_along_x == ( std::abs( c ) >= std::abs( s ) );
    return { pkey, sp.rx, sp.ry, sp.sw, sp.sh,
             cxs * c - cys * s, cys * c + cxs * s,
             lx, ly, mw, mh, point( mx, my ), false, false, horiz };
}

const oter_str_id &row_crop_terrain( const farm_plot &plot )
{
    return plot.horizontal_rows ? oter_farmland_straight_east : oter_farmland_straight_north;
}

double windbreak_probability( point_abs_omt pos )
{
    const std::string jurisdiction( jurisdiction_at( project_to<coords::ms>( pos ) ) );
    const std::string country = jurisdiction.substr( 0, 2 );
    const agriculture_atlas &data = get_agriculture();
    const auto rate = [&]( const std::map<std::string, double> &rates ) {
        const auto state = rates.find( jurisdiction );
        const auto fallback = rates.find( country );
        return state != rates.end() ? state->second : fallback != rates.end() ? fallback->second : 0;
    };
    if( country == "CA" ) {
        return rate( data.canadian_belts ) / 100.0;
    }
    // The US windbreak survey's denominator is agroforestry operations, not all farms.
    return country == "US" ? rate( data.us_agroforestry ) * rate( data.us_belts ) / 10000.0 : 0.0;
}

std::optional<oter_id> cropland_terrain_at( const ccb::sim::WorldRuntime *const /*world*/,
                                            point_abs_omt pos, const oter_id &/*original*/ )
{
    const char observed = detailed_cropland_class_at( pos );
    if( observed == 'H' || observed == 'P' || observed == 'G' ) {
        return oter_field.is_valid() ? std::optional<oter_id>( oter_field.id() ) : std::nullopt;
    }
    if( observed == 'N' ) {
        return std::nullopt;
    }
    const point_abs_ms center = project_to<coords::ms>( pos ) + point( SEEX, SEEY );
    const bool mapped_crop = is_detailed_crop_class( observed );
    const int coverage = mapped_crop ? 100 : cropland_coverage_at( center );
    if( coverage <= 0 ) {
        return std::nullopt;
    }
    const farm_style &style = farm_style_at( pos );
    const double suitability = cultivation_suitability( center, coverage, style );
    if( suitability <= 0.0 ) {
        return std::nullopt;
    }
    const farm_plot plot = farm_plot_at( style, center );
    const oter_str_id &field = row_crop_terrain( plot );
    if( mapped_crop ) {
        // A crop classification can merge several neighboring fields of the
        // same crop. Add regional divides only inside such continuous patches.
        if( oter_field.is_valid() && plot_has_headland( plot ) &&
            std::all_of( four_cardinal_directions.begin(), four_cardinal_directions.end(),
        [&]( point offset ) {
            return detailed_cropland_class_at( pos + offset ) == observed;
        } ) ) {
            return oter_field.id();
        }
        return field.is_valid() ? std::optional<oter_id>( field.id() ) : std::nullopt;
    }
    // First select tracts of open agricultural land, then reserve a portion
    // inside the tract for fallow and headlands rather than native vegetation.
    const point_abs_ms parcel_center( static_cast<int>( std::lround( plot.center_omt_x * 2 * SEEX ) ),
                                      static_cast<int>( std::lround( plot.center_omt_y * 2 * SEEY ) ) );
    const double fraction = cropland_fraction_at( parcel_center );
    const double crops = ( fraction >= 0 ? fraction : coverage / 100.0 ) * suitability;
    constexpr double planted_share = 0.88;
    if( crops <= 0.0 || ( crops < planted_share &&
                         agricultural_tract_rank( plot ) >= crops / planted_share ) ) {
        return std::nullopt;
    }
    if( plot.pivot_outer || plot_has_headland( plot ) ||
        hash2d_unit( plot.key.x, plot.key.y, 0x46414C4C4F57ULL ) >= planted_share ) {
        return oter_field.is_valid() ? std::optional<oter_id>( oter_field.id() ) : std::nullopt;
    }
    if( field.is_valid() ) {
        return field.id();
    }
    return std::nullopt;
}

} // namespace detail

bool is_regionalizable_farm_field_type( std::string_view type_id )
{
    static constexpr std::array<std::string_view, 32> field_types = {
        "farmland_straight", "farmland_turn", "farmland_turn_inside", "farmland_U",
        "hayfield_straight", "hayfield_turnL", "hayfield_turnR", "hayfield_end",
        "2farm_9", "2farm_10", "2farm_13", "2farm_14", "2farm_15", "2farm_16",
        "2farm_17", "2farm_18", "2farm_19", "2farm_20", "2farm_21", "2farm_22",
        "2farm_23", "2farm_24",
        "farm_1", "farm_4", "farm_5", "farm_6", "farm_7", "farm_8", "farm_9",
        "farm_isherwood_1", "farm_isherwood_4", "farm_isherwood_5"
    };
    static constexpr std::array<std::string_view, 4> extra_isherwood_fields = {
        "farm_isherwood_6", "farm_isherwood_7", "farm_isherwood_8", "farm_isherwood_9"
    };
    return std::find( field_types.begin(), field_types.end(), type_id ) != field_types.end() ||
           std::find( extra_isherwood_fields.begin(), extra_isherwood_fields.end(),
                      type_id ) != extra_isherwood_fields.end();
}

oter_id regional_rural_farm_terrain( const ccb::sim::WorldRuntime *const world, point_abs_omt pos,
                                     const oter_id &original, std::string_view special_id,
                                     bool &release_special )
{
    release_special = false;
    if( special_id != "Farm Mutable" && special_id != "Isherwood Farm Mutable" &&
        special_id != "Horse Farm Mutable" ) {
        return original;
    }
    const std::string &type = original->get_type_id().str();
    if( type == "farm_isherwood_1" || type == "farm_isherwood_6" ) {
        // Preserve quest/camp target OMT ids; mapgen still regionalizes the field surface.
        return original;
    }
    if( type.rfind( "hayfield_", 0 ) == 0 ) {
        return original;
    }
    if( type == "farm_isherwood_4" || type == "farm_isherwood_5" ||
        type == "farm_isherwood_7" || type == "farm_isherwood_8" ||
        type == "farm_isherwood_9" ) {
        release_special = true;
        if( const std::optional<oter_id> mapped =
                detail::cropland_terrain_at( world, pos, oter_field.id() ) ) {
            return *mapped;
        }
        const detail::farm_plot plot = detail::farm_plot_at(
                                           detail::farm_style_at( pos ),
                                           project_to<coords::ms>( pos ) + point( SEEX, SEEY ) );
        const oter_str_id &fallback = detail::row_crop_terrain( plot );
        return fallback.is_valid() ? fallback.id() : original;
    }
    if( type.rfind( "farmland_", 0 ) == 0 ) {
        const point_abs_ms center = project_to<coords::ms>( pos ) + point( SEEX, SEEY );
        const int coverage = cropland_coverage_at( center );
        const detail::farm_style &style = detail::farm_style_at( pos );
        if( coverage > 0 && cultivation_suitability( center, coverage, style ) > 0.0 ) {
            const oter_str_id &crop = detail::row_crop_terrain( detail::farm_plot_at( style, center ) );
            return crop.is_valid() ? crop.id() : original;
        }
    }
    const bool is_mutable_windbreak =
        ( special_id == "Farm Mutable" || special_id == "Isherwood Farm Mutable" ) &&
        ( type == "special_forest_thick" || type == "special_forest_thick_isherwood" );
    if( is_mutable_windbreak || is_regionalizable_farm_field_type( type ) ) {
        release_special = true;
        return wilderness_terrain( pos, oter_field.id(), world );
    }
    return original;
}

bool farm_boundary_at( point_abs_omt pos )
{
    const char observed = detailed_cropland_class_at( pos );
    if( is_detailed_crop_class( observed ) &&
        std::any_of( four_cardinal_directions.begin(), four_cardinal_directions.end(),
        [&]( point offset ) {
            const char next = detailed_cropland_class_at( pos + offset );
            return next != '.' && next != observed;
        } ) ) {
        return true;
    }
    const detail::farm_style &style = detail::farm_style_at( pos );
    const detail::farm_plot plot =
        detail::farm_plot_at( style, project_to<coords::ms>( pos ) + point( SEEX, SEEY ) );
    const bool sub_edge = plot.width <= 6
                          ? ( plot.x < 1.0 || plot.y < 1.0 )
                          : ( std::min( plot.x, plot.width - plot.x ) < 1.0 ||
                              std::min( plot.y, plot.height - plot.y ) < 1.0 );
    const bool macro_edge = plot.macro_x < 1.0 || plot.macro_y < 1.0 ||
                            plot.macro_w - plot.macro_x <= 1.0 ||
                            plot.macro_h - plot.macro_y <= 1.0;
    return sub_edge || macro_edge;
}

} // namespace north_america
