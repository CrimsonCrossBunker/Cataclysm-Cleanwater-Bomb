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
static const oter_str_id oter_hayfield_straight_east( "hayfield_straight_east" );
static const oter_str_id oter_hayfield_straight_north( "hayfield_straight_north" );

namespace
{

unsigned long long splitmix64_mix( unsigned long long x )
{
    x += 0x9E3779B97F4A7C15ULL;
    x = ( x ^ ( x >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
    x = ( x ^ ( x >> 27 ) ) * 0x94D049BB133111EBULL;
    return x ^ ( x >> 31 );
}

double smooth_value_noise( double x, double y, unsigned long long seed )
{
    const int ix = static_cast<int>( std::floor( x ) );
    const int iy = static_cast<int>( std::floor( y ) );
    const double fx = x - ix;
    const double fy = y - iy;
    const double ux = fx * fx * ( 3.0 - 2.0 * fx );
    const double uy = fy * fy * ( 3.0 - 2.0 * fy );
    const double a = north_america::detail::hash2d_unit( ix, iy, seed ) * 2.0 - 1.0;
    const double b = north_america::detail::hash2d_unit( ix + 1, iy, seed ) * 2.0 - 1.0;
    const double c = north_america::detail::hash2d_unit( ix, iy + 1, seed ) * 2.0 - 1.0;
    const double d = north_america::detail::hash2d_unit( ix + 1, iy + 1, seed ) * 2.0 - 1.0;
    return ( a * ( 1.0 - ux ) + b * ux ) * ( 1.0 - uy ) +
           ( c * ( 1.0 - ux ) + d * ux ) * uy;
}

double calibrated_clearing_score( double ocx, double ocy, point key )
{
    static constexpr std::array<double, 19> knots_p = {
        0.0, 0.01, 0.03, 0.06, 0.10, 0.15, 0.22, 0.30, 0.40, 0.50,
        0.60, 0.70, 0.78, 0.85, 0.90, 0.94, 0.97, 0.99, 1.0
    };
    static constexpr std::array<double, 19> knots_z = {
        -0.98819, -0.69782, -0.60234, -0.51774, -0.44029, -0.36640, -0.27751, -0.19161,
        -0.09356, -0.00318, 0.09070, 0.18996, 0.27806, 0.36661, 0.43964, 0.51661,
        0.60152, 0.70267, 0.96993
    };
    const double wx = smooth_value_noise( ocx / 32.0, ocy / 32.0, 0x5741525031ULL ) * 8.0;
    const double wy = smooth_value_noise( ocx / 32.0, ocy / 32.0, 0x5741525032ULL ) * 8.0;
    const double sx = ocx + wx;
    const double sy = ocy + wy;
    const double n1 = smooth_value_noise( sx / 68.0, sy / 68.0, 0x4D4143524FULL );
    const double n2 = smooth_value_noise( sx / 26.0, sy / 26.0, 0x4D45534F31ULL );
    const double up = north_america::detail::hash2d_unit( key.x, key.y, 0x5041524345ULL ) * 2.0 - 1.0;
    const double z = 0.72 * n1 + 0.24 * n2 + 0.10 * up;
    if( z <= knots_z.front() ) {
        return 0.0;
    }
    if( z >= knots_z.back() ) {
        return 1.0;
    }
    for( std::size_t i = 0; i + 1 < knots_z.size(); ++i ) {
        if( z <= knots_z[i + 1] ) {
            const double t = ( z - knots_z[i] ) / ( knots_z[i + 1] - knots_z[i] );
            return knots_p[i] + t * ( knots_p[i + 1] - knots_p[i] );
        }
    }
    return 1.0;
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
             false, false, false, detail::hash2d_unit( pkey.x, pkey.y, 0x48415946ULL ) < 0.22 };
}

double effective_cropland_fraction( point_abs_omt pos, point_abs_ms center,
                                    const detail::farm_style &style )
{
    const double wx = smooth_value_noise( pos.x() / 28.0, pos.y() / 28.0, 0x43524F505731ULL ) * 168.0;
    const double wy = smooth_value_noise( pos.x() / 28.0, pos.y() / 28.0, 0x43524F505732ULL ) * 168.0;
    const point_abs_ms warped = center + point( static_cast<int>( std::lround( wx ) ),
                                                static_cast<int>( std::lround( wy ) ) );
    const int warped_cov = cropland_coverage_at( warped );
    if( warped_cov <= 0 ) {
        return 0.0;
    }
    const double smoothed = std::max( 0.0, cropland_fraction_at( warped ) );
    double crops = warped_cov < 5
                   ? std::min( 0.08, 0.5 * ( warped_cov / 100.0 ) + 0.5 * smoothed )
                   : smoothed;
    const ground_profile ground = mapped_ground_at( center );
    if( ground.wetland == 'W' ) {
        return 0.0;
    }
    if( std::string_view( "BFSM" ).find( ground.wetland ) != std::string_view::npos ) {
        if( cropland_coverage_at( center ) < 70 ) {
            return 0.0;
        }
        crops *= 0.25;
    }
    if( ground.bedrock_depth_m == 1 && cropland_coverage_at( center ) < 30 ) {
        return 0.0;
    }
    if( permafrost_coverage_at( center ) >= 40 ) {
        crops *= 0.25;
    }
    const double slope = dem_slope_at( center );
    const double slope_lo = style.contour ? 0.030 : 0.020;
    const double slope_hi = style.contour ? 0.075 : 0.055;
    if( slope >= slope_hi ) {
        return 0.0;
    }
    if( slope > slope_lo ) {
        const double t = ( slope - slope_lo ) / ( slope_hi - slope_lo );
        crops *= 1.0 - t * t * ( 3.0 - 2.0 * t );
    }
    return crops;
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
                     hash2d_unit( kx, ky, 0x4F524945ULL ) < 0.5,
                     hash2d_unit( kx, ky, 0x48415946ULL ) < 0.14 };
        }
    }
    if( std::abs( style.angle ) > 1e-4 ) {
        return rotated_ribbon_plot( style, x, y, c, s );
    }
    const int mw = std::clamp( static_cast<int>( std::lround(
                                   std::max( style.parcel.x, style.parcel.y ) * 1.38 ) ), 12, 34 );
    const int mh = mw;
    const int mx = static_cast<int>( std::floor( x / mw ) );
    const int my = static_cast<int>( std::floor( y / mh ) );
    const double lx = x - mx * mw;
    const double ly = y - my * mh;
    const int h = static_cast<int>( hash2d_unit( mx, my, 0x53554244ULL ) * 1000.0 );
    const parcel_split sp = subdivide_macro_section( mw, mh, mx, my, lx, ly, h );
    const point pkey( mx * 4 + ( sp.sub_id & 3 ), my * 4 + ( h % 6 ) );
    const double cxs = mx * mw + ( lx - sp.rx + sp.sw * 0.5 );
    const double cys = my * mh + ( ly - sp.ry + sp.sh * 0.5 );
    const bool horiz = ( sp.sw > sp.sh * 1.15 ) ||
                       ( !( sp.sh > sp.sw * 1.15 ) &&
                         hash2d_unit( pkey.x, pkey.y, 0x4F524945ULL ) < 0.5 );
    const double hay_prob = mw <= 18 ? 0.25 : 0.16;
    return { pkey, sp.rx, sp.ry, sp.sw, sp.sh,
             cxs * c - cys * s, cys * c + cxs * s,
             lx, ly, mw, mh, point( mx, my ), false, false, horiz,
             hash2d_unit( pkey.x, pkey.y, 0x48415946ULL ) < hay_prob };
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
    const point_abs_ms center = project_to<coords::ms>( pos ) + point( SEEX, SEEY );
    const farm_style &style = farm_style_at( pos );
    const double crops = effective_cropland_fraction( pos, center, style );
    if( crops <= 0.0 ) {
        return std::nullopt;
    }
    const farm_plot plot = farm_plot_at( style, center );
    if( calibrated_clearing_score( plot.center_omt_x, plot.center_omt_y, plot.key ) >= crops ) {
        return std::nullopt;
    }
    if( plot.pivot && plot.pivot_outer ) {
        return oter_field.is_valid() ? std::optional<oter_id>( oter_field.id() ) : std::nullopt;
    }
    const oter_str_id &field = plot.hayfield
                               ? ( plot.horizontal_rows ? oter_hayfield_straight_east
                                   : oter_hayfield_straight_north )
                               : ( plot.horizontal_rows ? oter_farmland_straight_east
                                   : oter_farmland_straight_north );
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
        const oter_str_id &fallback = plot.hayfield
                                      ? ( plot.horizontal_rows ? oter_hayfield_straight_east
                                          : oter_hayfield_straight_north )
                                      : ( plot.horizontal_rows ? oter_farmland_straight_east
                                          : oter_farmland_straight_north );
        return fallback.is_valid() ? fallback.id() : original;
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
