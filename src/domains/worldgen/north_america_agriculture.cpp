#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_ecology_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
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

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtmound( "t_dirtmound" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_grass_long( "t_grass_long" );
static const ter_str_id ter_t_grass_tall( "t_grass_tall" );

namespace north_america
{
namespace
{

struct farm_style {
    std::vector<std::string> jurisdictions;
    std::array<double, 4> bounds = { -180, -90, 180, 90 };
    point parcel = point( 6, 10 );
    double angle = 0;
    double margin = 5;
    std::string shape;
    double pivot_fraction = 0;
    bool contour = false;
    std::vector<std::string> windward;
    int belt_rows = 1;
    int belt_spacing = 12;
    int strip_width = 0;
};

struct farm_plot {
    point key;
    double x = 0;
    double y = 0;
    bool pivot = false;
};

struct agriculture_atlas {
    std::vector<farm_style> styles;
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
                farm_style style;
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

const farm_style &farm_style_at( point_abs_omt pos )
{
    const auto &styles = get_agriculture().styles;
    const point_abs_ms center = project_to<coords::ms>( pos ) + point( SEEX, SEEY );
    const std::string_view jurisdiction = jurisdiction_at( center );
    const regional_climate::coordinates geo = location( center );
    for( const farm_style &style : styles ) {
        if( detail::contains_location( style.bounds, geo ) &&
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
    double x = px * std::cos( style.angle ) + py * std::sin( style.angle );
    double y = py * std::cos( style.angle ) - px * std::sin( style.angle );
    if( style.shape == "irregular" ) {
        x += 1.3 * std::sin( py / 13.0 ) + 0.7 * std::sin( py / 5.0 );
        y += 1.1 * std::sin( px / 17.0 );
    }
    const point key( static_cast<int>( std::floor( x / style.parcel.x ) ),
                     static_cast<int>( std::floor( y / style.parcel.y ) ) );
    return { key, x - key.x * style.parcel.x, y - key.y * style.parcel.y,
             style.shape == "pivot" &&
             detail::habitat_roll( point_abs_omt( key ), 0x7069766f ) < style.pivot_fraction };
}

double windbreak_probability( point_abs_omt pos )
{
    const std::string jurisdiction( jurisdiction_at( project_to<coords::ms>( pos ) ) );
    const std::string country = jurisdiction.substr( 0, 2 );
    const agriculture_atlas &data = get_agriculture();
    const auto rate = [&]( const std::map<std::string, double> &rates ) {
        const auto state = rates.find( jurisdiction );
        const auto fallback = rates.find( country );
        return state != rates.end() ? state->second :
               fallback != rates.end() ? fallback->second : 0;
    };
    if( country == "CA" ) {
        return rate( data.canadian_belts ) / 100.0;
    }
    // The US windbreak survey's denominator is agroforestry operations, not all farms.
    return country == "US" ? rate( data.us_agroforestry ) * rate( data.us_belts ) / 10000.0 : 0.0;
}

bool farm_belt_at( const farm_style &style, const farm_plot &plot, point_abs_omt pos )
{
    if( plot.pivot ||
        detail::habitat_roll( point_abs_omt( plot.key ), 0x62656c74 ) >=
        windbreak_probability( pos ) ) {
        return false;
    }
    const auto near_line = [&]( double coordinate ) {
        return std::fmod( coordinate, style.belt_spacing ) < 1;
    };
    // A full tile gap at intervals admits combines, access lanes and drainage.
    const auto gap = []( double coordinate ) {
        return std::fmod( coordinate, 8.0 ) >= 3 && std::fmod( coordinate, 8.0 ) < 4;
    };
    for( const std::string &edge : style.windward ) {
        if( ( edge == "west" && near_line( plot.x ) && !gap( plot.y ) ) ||
            ( edge == "east" && style.parcel.x - plot.x <= 1 && !gap( plot.y ) ) ||
            ( edge == "north" && near_line( plot.y ) && !gap( plot.x ) ) ||
            ( edge == "south" && style.parcel.y - plot.y <= 1 && !gap( plot.x ) ) ) {
            return true;
        }
    }
    return false;
}

bool crop_terrain( const oter_id &terrain )
{
    return terrain->get_travel_cost_type() == oter_travel_cost_type::crop_field ||
           terrain->get_type_id().str().compare( 0, 8, "hayfield" ) == 0;
}

struct farm_cover_context {
    mapgendata &dat;
    const farm_style &style;
    point_abs_ms origin;
    std::array<bool, 4> neighbors{};
    double slope_x = 0;
    double slope_y = 0;
    weighted_int_list<ter_id> trees;
    weighted_int_list<ter_id> shrubs;
    bool crops = false;
    bool forest = false;
    bool generated = false;
    bool horizontal_belt = false;
    bool vertical_belt = false;
    bool planned_belt = false;
    bool narrow_belt = false;
    bool contour_strips = false;
};

bool apply_narrow_belt_tile( const farm_cover_context &ctx, const point_bub_ms &p,
                             point_abs_ms absolute )
{
    double across = ctx.horizontal_belt ? p.y() : p.x();
    int along = ctx.horizontal_belt ? absolute.x() : absolute.y();
    if( ctx.planned_belt ) {
        const farm_plot plot = farm_plot_at( ctx.style, absolute );
        const farm_plot center = farm_plot_at( ctx.style, ctx.origin + point( SEEX, SEEY ) );
        const bool vertical = std::fmod( center.x, ctx.style.belt_spacing ) < 1 ||
                              ctx.style.parcel.x - center.x <= 1;
        const double coordinate = vertical ? plot.x : plot.y;
        const double center_coordinate = vertical ? center.x : center.y;
        across = ( coordinate - std::floor( center_coordinate / ctx.style.belt_spacing ) *
                   ctx.style.belt_spacing ) * ( 2 * SEEX );
        if( ( vertical && ctx.style.parcel.x - center.x <= 1 ) ||
            ( !vertical && ctx.style.parcel.y - center.y <= 1 ) ) {
            across = ( coordinate - ( vertical ? ctx.style.parcel.x : ctx.style.parcel.y ) + 1 ) *
                     ( 2 * SEEX );
        }
        along = static_cast<int>( std::floor( ( vertical ? plot.y : plot.x ) * ( 2 * SEEX ) ) );
    }
    const double first_row = 11.5 - ( ctx.style.belt_rows - 1 ) * 1.5;
    bool in_row = false;
    for( int row = 0; row < ctx.style.belt_rows; ++row ) {
        if( std::abs( across - first_row - row * 3 ) <= 0.6 &&
            modulo( along + row * 2, 4 ) == 0 ) {
            in_row = true;
        }
    }
    const bool entrance = modulo( along, 192 ) >= 72 && modulo( along, 192 ) < 96;
    if( in_row && !entrance ) {
        if( const ter_id *replacement =
                ctx.trees.pick( ccb::sim::random::bits( ctx.dat.m.world() ) ) ) {
            ctx.dat.m.ter_set( p, *replacement );
            return true;
        }
    }
    if( !entrance && std::abs( across - 11.5 ) < ctx.style.belt_rows * 1.5 + 1 &&
        modulo( along, 3 ) == 0 ) {
        if( const ter_id *replacement =
                ctx.shrubs.pick( ccb::sim::random::bits( ctx.dat.m.world() ) ) ) {
            ctx.dat.m.ter_set( p, *replacement );
            return true;
        }
    }
    return false;
}

bool is_crop_margin_tile( const farm_cover_context &ctx,
                          const std::array<int, 4> &edge_distance,
                          point_abs_ms absolute, double variation )
{
    bool grass = false;
    for( int side = 0; side < 4; ++side ) {
        if( !ctx.neighbors[side] ) {
            const oter_id adjacent = ctx.dat.t_nesw[side];
            const double width = adjacent->is_water() ? 8 : adjacent->is_road() ? 3 :
                                 ctx.style.margin + variation;
            grass = grass || edge_distance[side] < width;
        }
    }
    if( ctx.generated ) {
        const farm_plot plot = farm_plot_at( ctx.style, absolute );
        const double margin = ctx.style.margin / ( 2 * SEEX );
        grass = grass || std::min( plot.x, ctx.style.parcel.x - plot.x ) < margin ||
                std::min( plot.y, ctx.style.parcel.y - plot.y ) < margin;
        if( plot.pivot ) {
            const double dx = ( plot.x - ctx.style.parcel.x / 2.0 ) / ( ctx.style.parcel.x / 2.0 );
            const double dy = ( plot.y - ctx.style.parcel.y / 2.0 ) / ( ctx.style.parcel.y / 2.0 );
            grass = grass || dx * dx + dy * dy > 0.95;
        }
    }
    if( ctx.contour_strips ) {
        const double height = land_elevation( ctx.dat.m.world(), absolute ).value_or( 0 );
        const double interval = std::max( 1.5, std::hypot( ctx.slope_x, ctx.slope_y ) *
                                          std::max( 48, ctx.style.strip_width ) );
        const double phase = height - std::floor( height / interval ) * interval;
        grass = grass || phase < interval * 0.12;
    }
    return grass;
}

bool is_forest_margin_tile( const farm_cover_context &ctx,
                            const std::array<int, 4> &edge_distance,
                            point_abs_ms absolute, double variation, bool tree )
{
    if( !tree ) {
        return false;
    }
    for( int side = 0; side < 4; ++side ) {
        if( ctx.neighbors[side] && edge_distance[side] < 7 + variation &&
            detail::habitat_roll( point_abs_omt( absolute.raw() ), 0x65646765 ) >
            edge_distance[side] / 8.0 ) {
            return true;
        }
    }
    return false;
}

void update_farm_cover_tile( const farm_cover_context &ctx, const point_bub_ms &p )
{
    const ter_id original = ctx.dat.m.ter( p );
    const ter_id canonical = canonical_soil( original );
    const bool tree = original->has_flag( ter_furn_flag::TFLAG_TREE ) ||
                      original->has_flag( ter_furn_flag::TFLAG_YOUNG ) ||
                      original->has_flag( ter_furn_flag::TFLAG_SHRUB );
    const bool planted = ctx.dat.m.furn( p )->has_flag( ter_furn_flag::TFLAG_PLANT );
    const bool earth = canonical == ter_t_dirt || canonical == ter_t_grass ||
                       canonical == ter_t_grass_long || canonical == ter_t_grass_tall ||
                       canonical == ter_t_dirtmound;
    const bool authored = ctx.crops && !ctx.generated;
    if( authored && !planted && canonical != ter_t_dirtmound ) {
        return;
    }
    if( ( !earth && !( tree && ( ctx.narrow_belt || ctx.forest ) ) ) ||
        ( ctx.dat.m.has_furn( p ) && !planted ) ) {
        return;
    }
    const point_abs_ms absolute = ctx.origin + point( p.x(), p.y() );
    const std::array<int, 4> edge_distance = {
        p.y(), 2 * SEEX - 1 - p.x(), 2 * SEEY - 1 - p.y(), p.x()
    };
    const double variation = 1.5 * std::sin( absolute.x() / 19.0 ) *
                             std::sin( absolute.y() / 23.0 );
    bool grass = false;
    if( ctx.narrow_belt ) {
        if( apply_narrow_belt_tile( ctx, p, absolute ) ) {
            return;
        }
        grass = true;
    } else if( ctx.forest ) {
        grass = is_forest_margin_tile( ctx, edge_distance, absolute, variation, tree );
    } else if( ctx.crops ) {
        grass = is_crop_margin_tile( ctx, edge_distance, absolute, variation );
    }
    if( !grass ) {
        return;
    }
    if( planted ) {
        ctx.dat.m.furn_set( p, furn_str_id::NULL_ID().id() );
        auto items = ctx.dat.m.i_at( p );
        for( auto it = items.begin(); it != items.end(); ) {
            it = it->is_seed() ? items.erase( it ) : std::next( it );
        }
    }
    ctx.dat.m.ter_set( p, ter_t_grass.id() );
}

} // namespace

namespace detail
{
std::optional<oter_id> wilderness_farm_terrain( point_abs_omt pos )
{
    const point_abs_ms center = project_to<coords::ms>( pos ) + point( SEEX, SEEY );
    const double crops = cropland_fraction_at( center );
    const ground_profile ground = mapped_ground_at( center );
    const bool observed = cropland_coverage_at( center ) >= 12;
    const bool suitable = observed || ( permafrost_coverage_at( center ) < 30 &&
                                        ground.bedrock_depth_m != 1 &&
                                        std::string_view( "BFSMW" ).find( ground.wetland ) == std::string_view::npos );
    const farm_style &style = farm_style_at( pos );
    const farm_plot plot = farm_plot_at( style, center );
    if( suitable && crops > 0.03 &&
        habitat_roll( point_abs_omt( plot.key ), 0x63726f70 ) < crops ) {
        const double dx = ( plot.x - style.parcel.x / 2.0 ) / ( style.parcel.x / 2.0 );
        const double dy = ( plot.y - style.parcel.y / 2.0 ) / ( style.parcel.y / 2.0 );
        if( !plot.pivot || dx * dx + dy * dy < 1.05 ) {
            const oter_str_id belt( "special_forest_thick" );
            if( farm_belt_at( style, plot, pos ) && belt.is_valid() ) {
                return belt.id();
            }
            const oter_str_id field( style.parcel.x > style.parcel.y ?
                                     "farmland_straight_east" : "farmland_straight_north" );
            if( field.is_valid() ) {
                return field.id();
            }
        }
    }
    return std::nullopt;
}
} // namespace detail

bool farm_boundary_at( point_abs_omt pos )
{
    const farm_style &style = farm_style_at( pos );
    const farm_plot plot = farm_plot_at( style, project_to<coords::ms>( pos ) + point( SEEX, SEEY ) );
    return std::min( plot.x, style.parcel.x - plot.x ) < 1 ||
           std::min( plot.y, style.parcel.y - plot.y ) < 1;
}

void place_native_farm_cover( mapgendata &dat )
{
    if( !active( dat.m.world() ) || dat.zlevel() != 0 ) {
        return;
    }
    const oter_id terrain = dat.terrain_type();
    const bool crops = crop_terrain( terrain );
    const std::string &type = terrain->get_type_id().str();
    const bool belt = type == "special_forest_thick" || type == "special_forest_thick_isherwood";
    const bool forest = type == "forest" || type == "forest_thick" ||
                        detail::is_habitat_terrain( terrain );
    const std::array<bool, 4> neighbors = { crop_terrain( dat.north() ),
                                            crop_terrain( dat.east() ), crop_terrain( dat.south() ),
                                            crop_terrain( dat.west() )
                                          };
    const bool horizontal_belt = belt && neighbors[0] && neighbors[2];
    const bool vertical_belt = belt && neighbors[1] && neighbors[3];
    if( !crops && !belt &&
    ( !forest || std::none_of( neighbors.begin(), neighbors.end(), []( bool farm ) {
    return farm;
} ) ) ) {
        return;
    }
    const point_abs_omt field = dat.pos().xy();
    if( mapped_road_footprint( field, 1, 1, 0 ).front() ) {
        return;
    }
    const farm_style &style = farm_style_at( field );
    overmapbuffer *const omb = dat.m.world() != nullptr ? dat.m.world()->overmaps() : nullptr;
    const bool authored = omb != nullptr && omb->overmap_special_at( dat.pos() ).has_value();
    const double slope_x = road_edge_grade( dat.m.world(), field, field + point::east );
    const double slope_y = road_edge_grade( dat.m.world(), field, field + point::south );
    farm_cover_context ctx{
        dat, style, project_to<coords::ms>( field ), neighbors, slope_x, slope_y,
        {}, {}, crops, forest, crops && !authored, horizontal_belt, vertical_belt,
        belt && !authored, ( belt && !authored ) || ( horizontal_belt != vertical_belt ),
        style.contour &&std::hypot( slope_x, slope_y ) > 0.025
    };
    if( const detail::ecology_profile *ecology = detail::ecology_profile_at( field ) ) {
        for( const detail::plant &species : ecology->plants ) {
            if( species.weight > 0 && species.terrain.is_valid() ) {
                ( species.shrub ? ctx.shrubs : ctx.trees ).add( species.terrain.id(), species.weight );
            }
        }
    }
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            update_farm_cover_tile( ctx, point_bub_ms( x, y ) );
        }
    }
}

} // namespace north_america
