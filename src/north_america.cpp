#include "north_america.h"

#include <weighted_list.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "cata_path.h"
#include "cata_utility.h"
#include "city.h"
#include "coordinates.h"
#include "filesystem.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "lru_cache.h"
#include "map.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "mapgendata.h"
#include "mongroup.h"
#include "mp_client_conn.h"
#include "north_america_elevation.h"
#include "north_america_transport.h"
#include "omdata.h"
#include "options.h"
#include "path_info.h"
#include "point.h"
#include "regional_climate.h"
#include "regional_settings.h"
#include "submap.h"
#include "type_id.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "worldfactory.h"

static const dimension_id dimension_world_default( "default" );

static const furn_str_id furn_f_region_water_plant( "f_region_water_plant" );
static const furn_str_id furn_f_street_light( "f_street_light" );

static const mtype_id mon_zombie_marine( "mon_zombie_marine" );
static const mtype_id mon_zombie_marine_ca( "mon_zombie_marine_ca" );
static const mtype_id mon_zombie_marine_mx( "mon_zombie_marine_mx" );
static const mtype_id mon_zombie_marine_upgrade( "mon_zombie_marine_upgrade" );
static const mtype_id mon_zombie_marine_upgrade_ca( "mon_zombie_marine_upgrade_ca" );
static const mtype_id mon_zombie_marine_upgrade_mx( "mon_zombie_marine_upgrade_mx" );
static const mtype_id mon_zombie_swat( "mon_zombie_swat" );
static const mtype_id mon_zombie_swat_ca( "mon_zombie_swat_ca" );
static const mtype_id mon_zombie_swat_mx( "mon_zombie_swat_mx" );

static const oter_str_id oter_deep_rock( "deep_rock" );

static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_guardrail( "t_guardrail" );
static const ter_str_id ter_t_rock( "t_rock" );
static const ter_str_id ter_t_sidewalk( "t_sidewalk" );
static const ter_str_id ter_t_swater_dp( "t_swater_dp" );
static const ter_str_id ter_t_swater_sh( "t_swater_sh" );
static const ter_str_id ter_t_water_dp( "t_water_dp" );
static const ter_str_id ter_t_water_moving_dp( "t_water_moving_dp" );
static const ter_str_id ter_t_water_moving_sh( "t_water_moving_sh" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );

namespace north_america
{
struct regional_loot_table {
    std::unordered_map<item_group_id, item_group_id> groups;
    std::string civic_flag;

    void add_groups( const JsonArray &ids, const std::string &suffix ) {
        for( const JsonValue value : ids ) {
            const std::string base = value.get_string();
            std::string regional = base;
            regional += '-';
            regional += suffix;
            groups.emplace( item_group_id( base ), item_group_id( std::move( regional ) ) );
        }
    }
};

namespace
{

constexpr double pi = 3.14159265358979323846;
constexpr double radians = pi / 180.0;
constexpr double bedford_latitude = 42.47 * radians;
constexpr double bedford_longitude = -71.2894;
constexpr double earth_radius = 6371000.0;
constexpr int tile_metres = coords::map_squares_per( coords::scale::overmap_terrain );

struct bounds {
    point min;
    point max;

    bool intersects( const bounds &other ) const {
        return min.x <= other.max.x && max.x >= other.min.x &&
               min.y <= other.max.y && max.y >= other.min.y;
    }
};

bounds extent( const std::vector<point> &path )
{
    bounds result{ path.front(), path.front() };
    for( const point &p : path ) {
        result.min.x = std::min( result.min.x, p.x );
        result.min.y = std::min( result.min.y, p.y );
        result.max.x = std::max( result.max.x, p.x );
        result.max.y = std::max( result.max.y, p.y );
    }
    return result;
}

std::vector<point> read_path( const JsonArray &vertices )
{
    std::vector<point> result;
    result.reserve( vertices.size() );
    for( const JsonValue value : vertices ) {
        const JsonArray vertex = value.get_array();
        result.emplace_back( vertex.get_int( 0 ), vertex.get_int( 1 ) );
    }
    return result;
}

struct feature {
    std::vector<std::vector<point>> paths;
    bounds box;
    std::unordered_map<int, std::vector<std::pair<point, point>>> edges_by_band;
};

// Horizontal scanlines only need edges in their latitude band. Index by
// projected metres, including bands west/north of the atlas origin.
constexpr int edge_band_width = 8192;
int edge_band( int y )
{
    return y / edge_band_width - ( y % edge_band_width < 0 ? 1 : 0 );
}

void index_edges( feature &polygon )
{
    for( const auto &ring : polygon.paths ) {
        for( std::size_t i = 1; i < ring.size(); ++i ) {
            const point a = ring[i - 1];
            const point b = ring[i];
            if( a.y == b.y ) {
                continue;
            }
            for( int band = edge_band( std::min( a.y, b.y ) );
                 band <= edge_band( std::max( a.y, b.y ) - 1 ); ++band ) {
                polygon.edges_by_band[band].emplace_back( a, b );
            }
        }
    }
}

constexpr int atlas_cell_size = 65536;

point atlas_cell( point p )
{
    const auto index = []( int metres ) {
        return metres / atlas_cell_size - ( metres % atlas_cell_size < 0 ? 1 : 0 );
    };
    return point( index( p.x ), index( p.y ) );
}

template<int LayerTag>
struct feature_index {
    std::unordered_map<point, std::vector<std::size_t>> cells;

    void build( const std::vector<feature> &items ) {
        cells.clear();
        for( std::size_t idx = 0; idx < items.size(); ++idx ) {
            const bounds &box = items[idx].box;
            const point lo = atlas_cell( box.min );
            const point hi = atlas_cell( box.max );
            for( int y = lo.y; y <= hi.y; ++y ) {
                for( int x = lo.x; x <= hi.x; ++x ) {
                    cells[point( x, y )].push_back( idx );
                }
            }
        }
    }

    template<typename Fn>
    void for_each( const std::vector<feature> &items, const bounds &query, point padding,
                   Fn &&fn ) const {
        const bounds expanded{ query.min - padding, query.max + padding };
        const point lo = atlas_cell( expanded.min );
        const point hi = atlas_cell( expanded.max );
        const point extent = hi - lo + point::south_east;
        if( extent.x > 64 || extent.y > 64 || static_cast<std::int64_t>( extent.x ) * extent.y > 64 ) {
            for( const feature &f : items ) {
                if( !fn( f ) ) {
                    return;
                }
            }
            return;
        }
        if( lo == hi ) {
            const auto found = cells.find( lo );
            if( found == cells.end() ) {
                return;
            }
            for( std::size_t idx : found->second ) {
                if( !fn( items[idx] ) ) {
                    return;
                }
            }
            return;
        }
        static thread_local std::vector<std::uint32_t> stamp;
        static thread_local std::uint32_t epoch = 0;
        if( stamp.size() < items.size() ) {
            stamp.resize( items.size(), 0 );
        }
        if( ++epoch == 0 ) {
            std::fill( stamp.begin(), stamp.end(), 0 );
            epoch = 1;
        }
        for( int y = lo.y; y <= hi.y; ++y ) {
            for( int x = lo.x; x <= hi.x; ++x ) {
                const auto found = cells.find( point( x, y ) );
                if( found == cells.end() ) {
                    continue;
                }
                for( std::size_t idx : found->second ) {
                    if( stamp[idx] == epoch ) {
                        continue;
                    }
                    stamp[idx] = epoch;
                    if( !fn( items[idx] ) ) {
                        return;
                    }
                }
            }
        }
    }
};

struct atlas {
    std::vector<feature> land;
    std::vector<feature> lakes;
    std::vector<feature> rivers;
    feature_index<0> land_index;
    feature_index<1> lake_index;
    feature_index<2> river_index;
    std::vector<place> cities;
    std::unordered_map<point_abs_om, std::vector<std::size_t>> cities_by_overmap;
    bool loaded = false;

    template<typename Fn>
    void for_each_land( const bounds &query, Fn &&fn ) const {
        land_index.for_each( land, query, point::zero, std::forward<Fn>( fn ) );
    }

    template<typename Fn>
    void for_each_lake( const bounds &query, Fn &&fn ) const {
        lake_index.for_each( lakes, query, point::zero, std::forward<Fn>( fn ) );
    }

    template<typename Fn>
    void for_each_river( const bounds &query, point padding, Fn &&fn ) const {
        river_index.for_each( rivers, query, padding, std::forward<Fn>( fn ) );
    }

    atlas() {
        loaded = read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america.atlas",
        [this]( const JsonValue & value ) {
            const JsonObject root = value.get_object();
            if( root.get_int( "version" ) != 1 ) {
                root.throw_error( "Unknown North America atlas version" );
            }
            for( const auto &layer : {
                     std::make_pair( "land", &land ),
                     std::make_pair( "lakes", &lakes )
                 } ) {
                for( const JsonValue polygon : root.get_array( layer.first ) ) {
                    feature f;
                    for( const JsonValue ring : polygon.get_array() ) {
                        auto path = read_path( ring.get_array() );
                        if( path.size() >= 4 ) {
                            f.paths.push_back( std::move( path ) );
                        }
                    }
                    if( !f.paths.empty() ) {
                        f.box = extent( f.paths.front() );
                        index_edges( f );
                        layer.second->push_back( std::move( f ) );
                    }
                }
            }
            for( const JsonValue line : root.get_array( "rivers" ) ) {
                auto path = read_path( line.get_array() );
                if( path.size() >= 2 ) {
                    feature f;
                    f.box = extent( path );
                    f.paths.push_back( std::move( path ) );
                    rivers.push_back( std::move( f ) );
                }
            }
            land_index.build( land );
            lake_index.build( lakes );
            river_index.build( rivers );
            for( const JsonValue value : root.get_array( "cities" ) ) {
                const JsonArray entry = value.get_array();
                const point_abs_ms p( entry.get_int( 3 ), entry.get_int( 4 ) );
                cities.push_back( { entry.get_string( 0 ), entry.get_string( 1 ),
                                    entry.get_string( 2 ), project_to<coords::omt>( p ),
                                    entry.get_int( 5 ) } );
                cities_by_overmap[project_to<coords::om>( cities.back().position )].push_back(
                    cities.size() - 1 );
            }
        } );
    }
};

const atlas &get_atlas()
{
    static const atlas instance;
    return instance;
}

bool contains( const feature &area, point p )
{
    if( !area.box.intersects( { p, p } ) ) {
        return false;
    }
    const auto edges = area.edges_by_band.find( edge_band( p.y ) );
    if( edges == area.edges_by_band.end() ) {
        return false;
    }
    bool inside = false;
    for( const auto &[a, b] : edges->second ) {
        if( ( a.y > p.y ) == ( b.y > p.y ) ) {
            continue;
        }
        const double x = a.x + static_cast<double>( b.x - a.x ) * ( p.y - a.y ) / ( b.y - a.y );
        if( p.x < x ) {
            inside = !inside;
        }
    }
    return inside;
}

bool contains_land( const atlas &data, point p )
{
    bool inside = false;
    data.for_each_land( bounds{ p, p }, [&]( const feature & land ) {
        if( contains( land, p ) ) {
            inside = true;
            return false;
        }
        return true;
    } );
    return inside;
}

struct jurisdiction_polygon {
    std::string code;
    feature area;

    bool contains( point p ) const {
        return north_america::contains( area, p );
    }
};

constexpr int jurisdiction_cell_size = 131072;

point jurisdiction_cell( point p )
{
    const auto index = []( int metres ) {
        return metres / jurisdiction_cell_size - ( metres % jurisdiction_cell_size < 0 ? 1 : 0 );
    };
    return point( index( p.x ), index( p.y ) );
}

struct jurisdiction_index {
    std::vector<jurisdiction_polygon> polygons;
    std::unordered_map<point, std::vector<std::size_t>> cells;
};

const jurisdiction_index &jurisdictions()
{
    static const jurisdiction_index index = [] {
        jurisdiction_index result;
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america.jurisdictions",
                             [&]( const JsonValue & value )
        {
            const JsonObject root = value.get_object();
            if( root.get_int( "version" ) != 1 ) {
                root.throw_error( "Unknown North America jurisdictions version" );
            }
            for( const JsonValue row : root.get_array( "polygons" ) ) {
                const JsonArray entry = row.get_array();
                feature area;
                for( const JsonValue ring : entry.get_array( 1 ) ) {
                    auto path = read_path( ring.get_array() );
                    if( path.size() >= 4 && path.front() == path.back() ) {
                        area.paths.push_back( std::move( path ) );
                    }
                }
                if( !area.paths.empty() ) {
                    area.box = extent( area.paths.front() );
                    index_edges( area );
                    // Queries use only the indexed edges and the bounding box.
                    area.paths.clear();
                    const point low = jurisdiction_cell( area.box.min );
                    const point high = jurisdiction_cell( area.box.max );
                    for( int x = low.x; x <= high.x; ++x ) {
                        for( int y = low.y; y <= high.y; ++y ) {
                            result.cells[point( x, y )].push_back( result.polygons.size() );
                        }
                    }
                    result.polygons.push_back( { entry.get_string( 0 ), std::move( area ) } );
                }
            }
        } );
        return result;
    }();
    return index;
}

const std::unordered_map<std::string, regional_loot_table> &regional_loot_tables()
{
    static const auto tables = [] {
        std::unordered_map<std::string, regional_loot_table> result;
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_loot.json",
                             [&]( const JsonValue & value )
        {
            const JsonObject root = value.get_object();
            const JsonArray state_groups = root.get_array( "state_groups" );
            const JsonArray firearm_groups = root.get_array( "firearm_groups" );
            const JsonArray uniform_groups = root.get_array( "uniform_groups" );
            for( const JsonValue row : root.get_array( "jurisdictions" ) ) {
                const JsonArray entry = row.get_array();
                const std::string code = entry.get_string( 0 );
                const std::string firearm_profile = entry.get_string( 1 );
                const std::string uniform_profile = entry.get_string( 2 );
                regional_loot_table &table = result[code];
                table.add_groups( state_groups, code );
                table.add_groups( firearm_groups, firearm_profile );
                table.add_groups( uniform_groups, uniform_profile );
            }
            // These keys are consumed by the offline data generator.
            root.allow_omitted_members();
        } );
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_supplies.json",
                             [&]( const JsonValue & value )
        {
            const JsonObject root = value.get_object();
            const JsonArray state_groups = root.get_array( "regional_groups" );
            const JsonArray map_groups = root.get_array( "atlas_map_groups" );
            const JsonArray service_groups = root.get_array( "service_groups" );
            const JsonArray service_apparel = root.get_array( "service_apparel_groups" );
            const JsonObject flags = root.get_object( "civic_flags" );
            for( const JsonValue row : root.get_array( "jurisdictions" ) ) {
                const std::string code = row.get_array().get_string( 0 );
                const std::string country = code.substr( 0, 2 );
                regional_loot_table &table = result[code];
                table.add_groups( state_groups, code );
                table.add_groups( map_groups, code );
                if( flags.has_string( country ) ) {
                    table.civic_flag = flags.get_string( country );
                    table.add_groups( service_groups, country );
                    table.add_groups( service_apparel, country );
                }
            }
            root.allow_omitted_members();
        } );
        return result;
    }();
    return tables;
}

thread_local const regional_loot_table *current_loot_table = nullptr;

class water_grid
{
    public:
        water_grid( point_abs_omt origin, int width, int height, int stride )
            : water_grid( project_to<coords::ms>( origin ).raw() +
                          point( tile_metres / 2, tile_metres / 2 ), width, height,
                          stride * tile_metres ) {}

        water_grid( point first_sample, int width, int height, int spacing )
            : tiles( width * height, terrain::ocean ), crossings( height ), width( width ),
              height( height ), step( spacing ), first( first_sample ),
              box{ first, first + point( ( width - 1 ) * step, ( height - 1 ) * step ) } {}

        const bounds &area() const {
            return box;
        }

        void paint( const feature &polygon, terrain type ) {
            if( !box.intersects( polygon.box ) ) {
                return;
            }
            int active_begin = height;
            int active_end = 0;
            for( int band = edge_band( first.y ); band <= edge_band( box.max.y ); ++band ) {
                const auto entry = polygon.edges_by_band.find( band );
                if( entry == polygon.edges_by_band.end() ) {
                    continue;
                }
                const int band_begin = row( band * edge_band_width );
                const int band_end = row( ( band + 1 ) * edge_band_width );
                for( const auto &[a, b] : entry->second ) {
                    const int begin = std::max( band_begin, row( std::min( a.y, b.y ) ) );
                    const int end = std::min( band_end, row( std::max( a.y, b.y ) ) );
                    if( begin < end ) {
                        active_begin = std::min( active_begin, begin );
                        active_end = std::max( active_end, end );
                        for( int y = begin; y < end; ++y ) {
                            const double t = static_cast<double>( first.y + y * step - a.y ) / ( b.y - a.y );
                            crossings[y].push_back( a.x + t * ( b.x - a.x ) );
                        }
                    }
                }
            }
            for( int y = active_begin; y < active_end; ++y ) {
                auto &xs = crossings[y];
                if( !xs.empty() ) {
                    std::sort( xs.begin(), xs.end() );
                    for( std::size_t i = 1; i < xs.size(); i += 2 ) {
                        // Even/odd fill uses all rings, preserving holes and islands.
                        std::fill( tiles.begin() + y * width + column( xs[i - 1] ),
                                   tiles.begin() + y * width + column( xs[i] ), type );
                    }
                    xs.clear();
                }
            }
        }

        void paint_river( const feature &river, bool chart ) {
            // The source supplies centerlines. A three-tile corridor preserves connectivity
            // at this resolution, including on diagonals and across overmap boundaries.
            const int radius = std::max( 3 * tile_metres / 2, chart ? step / 2 : 0 );
            const point padding( radius, radius );
            if( !box.intersects( { river.box.min - padding, river.box.max + padding } ) ) {
                return;
            }
            const auto &line = river.paths.front();
            for( std::size_t i = 1; i < line.size(); ++i ) {
                const point &a = line[i - 1];
                const point &b = line[i];
                const point delta = b - a;
                const double dx = delta.x;
                const double dy = delta.y;
                const double length_squared = dx * dx + dy * dy;
                if( length_squared == 0 ) {
                    continue;
                }
                const int x0 = column( std::min( a.x, b.x ) - radius );
                const int x1 = column( std::max( a.x, b.x ) + radius + 1 );
                const int y0 = row( std::min( a.y, b.y ) - radius );
                const int y1 = row( std::max( a.y, b.y ) + radius + 1 );
                for( int y = y0; y < y1; ++y ) {
                    const double py = first.y + y * step - a.y;
                    for( int x = x0; x < x1; ++x ) {
                        terrain &cell = tiles[y * width + x];
                        if( cell != terrain::land ) {
                            continue;
                        }
                        const double px = first.x + x * step - a.x;
                        const double t = std::clamp( ( px * dx + py * dy ) / length_squared, 0.0, 1.0 );
                        const double ex = px - t * dx;
                        const double ey = py - t * dy;
                        if( ex * ex + ey * ey <= radius * radius ) {
                            cell = terrain::river;
                        }
                    }
                }
            }
        }

        std::vector<terrain> tiles;

    private:
        std::vector<std::vector<double>> crossings;
        int column( double x ) const {
            return std::clamp( static_cast<int>( std::ceil( ( x - first.x ) / step ) ), 0, width );
        }
        int row( int y ) const {
            return std::clamp( static_cast<int>( std::ceil(
                    ( y - static_cast<double>( first.y ) ) / step ) ), 0, height );
        }

        int width;
        int height;
        int step;
        point first;
        bounds box;
};

} // namespace

bool available()
{
    return get_option<std::string>( "WORLD_MAP_GENERATION" ) == "north_america" &&
           get_option<std::string>( "OVERMAP_PREGENERATED_PATH" ).empty() &&
           get_option<std::string>( "DEFAULT_REGION" ) == "default" && city::get_all().empty() &&
           get_atlas().loaded;
}

bool active()
{
    return g && g->north_america_world && g->get_dimension_prefix() == dimension_world_default;
}

std::string_view jurisdiction_at( point_abs_ms position )
{
    const jurisdiction_index &index = jurisdictions();
    const auto candidates = index.cells.find( jurisdiction_cell( position.raw() ) );
    if( candidates == index.cells.end() ) {
        return {};
    }
    for( std::size_t candidate : candidates->second ) {
        const jurisdiction_polygon &polygon = index.polygons[candidate];
        if( polygon.contains( position.raw() ) ) {
            return polygon.code;
        }
    }
    return {};
}

std::string jurisdiction_name_at( point_abs_ms position )
{
    static const std::unordered_map<std::string, std::string> names = [] {
        std::unordered_map<std::string, std::string> result;
        std::unordered_set<std::string> known_regions;
        for( const place &city : cities() )
        {
            const std::string region_key = city.country + "/" + city.region;
            if( city.region.empty() || known_regions.count( region_key ) ) {
                continue;
            }
            const std::string_view code = jurisdiction_at( project_to<coords::ms>( city.position ) );
            if( !code.empty() ) {
                result.emplace( std::string( code ), city.region );
                known_regions.insert( region_key );
            }
        }
        return result;
    }();
    const std::string code( jurisdiction_at( position ) );
    const auto name = names.find( code );
    return name == names.end() ? code : name->second;
}

std::string chart_discovery_key( std::string_view jurisdiction )
{
    return "north_america_chart_" + std::string( jurisdiction );
}

scoped_regional_loot::scoped_regional_loot( point_abs_ms position ) :
    previous( current_loot_table )
{
    current_loot_table = nullptr;
    if( active() ) {
        const auto &tables = regional_loot_tables();
        const auto found = tables.find( std::string( jurisdiction_at( position ) ) );
        if( found != tables.end() ) {
            current_loot_table = &found->second;
        }
    }
}

scoped_regional_loot::~scoped_regional_loot()
{
    current_loot_table = previous;
}

const item_group_id *regional_item_group( const item_group_id &base )
{
    if( current_loot_table ) {
        const auto found = current_loot_table->groups.find( base );
        if( found != current_loot_table->groups.end() ) {
            return &found->second;
        }
    }
    return nullptr;
}

const std::string &civic_flag_variant()
{
    static const std::string original;
    return current_loot_table ? current_loot_table->civic_flag : original;
}

mtype_id regional_monster( const mtype_id &type, point_abs_ms position )
{
    if( ( type != mon_zombie_swat && type != mon_zombie_marine &&
          type != mon_zombie_marine_upgrade ) || !active() ) {
        return type;
    }
    const std::string_view code = jurisdiction_at( position );
    const bool canada = code.substr( 0, 3 ) == "CA-";
    if( !canada && code.substr( 0, 3 ) != "MX-" ) {
        return type;
    }
    const mtype_id &variant = type == mon_zombie_swat ? ( canada ? mon_zombie_swat_ca :
                              mon_zombie_swat_mx ) :
                              type == mon_zombie_marine ? ( canada ? mon_zombie_marine_ca : mon_zombie_marine_mx ) :
                              ( canada ? mon_zombie_marine_upgrade_ca : mon_zombie_marine_upgrade_mx );
    return variant.is_valid() && !MonsterGroupManager::monster_is_blacklisted( variant ) ?
           variant : type;
}

bool offer_starting_city()
{
    return !cata_mp::is_client_mode() && world_generator && world_generator->active_world &&
           world_generator->active_world->world_saves.empty() && available();
}

const std::vector<place> &cities()
{
    return get_atlas().cities;
}

const std::vector<std::size_t> &cities_in( point_abs_om overmap )
{
    static const std::vector<std::size_t> empty;
    const auto &index = get_atlas().cities_by_overmap;
    const auto it = index.find( overmap );
    return it == index.end() ? empty : it->second;
}

bool suitable_for_highway_intersection( point_abs_om overmap )
{
    // Sample the whole overmap on a coarse lattice. This is a planning hint;
    // the actual route still sees the full-resolution terrain and water.
    constexpr int samples = 9;
    constexpr int stride = OMAPX / samples;
    const point_abs_omt start = project_to<coords::omt>( overmap );
    const auto water = raster( start + point( stride / 2, stride / 2 ), samples, samples, stride );
    return std::count( water.begin(), water.end(), terrain::land ) > samples * samples / 2;
}

bool military_base_region( point_abs_om overmap, unsigned seed )
{
    static const auto spacing = [] {
        std::unordered_map<std::string, unsigned> result;
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_military_density.json",
                             [&]( const JsonValue & value )
        {
            for( JsonMember member : value.get_object() ) {
                const int one_in_overmaps = member.get_int();
                if( one_in_overmaps > 0 ) {
                    result.emplace( member.name(), static_cast<unsigned>( one_in_overmaps ) );
                }
            }
        } );
        return result;
    }();
    const point_abs_ms position = project_to<coords::ms>( overmap ) +
                                  point( OMAPX * tile_metres / 2, OMAPY * tile_metres / 2 );
    const std::string jurisdiction( jurisdiction_at( position ) );
    auto entry = spacing.find( jurisdiction );
    if( entry == spacing.end() ) {
        entry = spacing.find( jurisdiction.substr( 0, 2 ) );
    }
    if( entry == spacing.end() ) {
        return false;
    }
    unsigned hash = static_cast<unsigned>( overmap.x() ) * 3619419497U ^
                    static_cast<unsigned>( overmap.y() ) * 19349663U ^ seed;
    hash ^= hash >> 16;
    hash *= 0x7feb352dU;
    hash ^= hash >> 15;
    return hash % entry->second == 0;
}

regional_climate::coordinates location( point_abs_ms position )
{
    const double east = position.x();
    const double north = -static_cast<double>( position.y() );
    const double distance = std::hypot( east, north );
    if( distance == 0 ) {
        return { bedford_latitude / radians, bedford_longitude };
    }
    const double arc = distance / earth_radius;
    const double sin_arc = std::sin( arc );
    const double cos_arc = std::cos( arc );
    const double sin_lat = std::sin( bedford_latitude );
    const double cos_lat = std::cos( bedford_latitude );
    const double latitude = std::asin( std::clamp( cos_arc * sin_lat +
                                       ( north / distance ) * sin_arc * cos_lat, -1.0, 1.0 ) );
    const double longitude = std::atan2( east * sin_arc,
                                         distance * cos_lat * cos_arc - north * sin_lat * sin_arc );
    return { latitude / radians, std::remainder( bedford_longitude + longitude / radians, 360.0 ) };
}

const std::vector<point_abs_omt> &public_campuses_in( point_abs_om overmap )
{
    static const auto campuses = [] {
        std::unordered_map<point_abs_om, std::vector<point_abs_omt>> result;
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_campuses.json",
                             [&]( const JsonValue & data )
        {
            for( const JsonValue row : data.get_array() ) {
                const JsonArray campus = row.get_array();
                const point_abs_omt position = project_to<coords::omt>(
                position_at( { campus.get_float( 1 ), campus.get_float( 2 ) } ) );
                result[project_to<coords::om>( position )].push_back( position );
            }
        } );
        return result;
    }();
    static const std::vector<point_abs_omt> empty;
    const auto found = campuses.find( overmap );
    return found == campuses.end() ? empty : found->second;
}

point_abs_ms position_at( regional_climate::coordinates geo )
{
    const double lat = geo.latitude * radians;
    const double lon = std::remainder( geo.longitude - bedford_longitude, 360.0 ) * radians;
    const double east = std::cos( lat ) * std::sin( lon );
    const double north = std::cos( bedford_latitude ) * std::sin( lat ) -
                         std::sin( bedford_latitude ) * std::cos( lat ) * std::cos( lon );
    const double horizontal = std::hypot( east, north );
    if( horizontal < 1e-12 ) {
        return point_abs_ms( 0, 0 );
    }
    const double dot = std::sin( bedford_latitude ) * std::sin( lat ) +
                       std::cos( bedford_latitude ) * std::cos( lat ) * std::cos( lon );
    const double factor = earth_radius * std::atan2( horizontal, dot ) / horizontal;
    return point_abs_ms( static_cast<int>( std::lround( east * factor ) ),
                         static_cast<int>( std::lround( -north * factor ) ) );
}

namespace
{
struct lake_reference {
    double elevation;
    double mean_depth;
    double maximum_depth;
};

const std::unordered_map<const feature *, lake_reference> &lake_references()
{
    static const auto references = [] {
        std::unordered_map<const feature *, lake_reference> result;
        const cata_path path = PATH_INFO::datadir_path() / "raw" / "north_america.hydrology";
        if( !file_exist( path ) )
        {
            return result;
        }
        read_from_file_json( path, [&]( const JsonValue & value )
        {
            const JsonObject root = value.get_object();
            if( root.get_int( "version" ) != 1 ) {
                root.throw_error( "Unknown North America hydrology version" );
            }
            // Provenance and basin geometry belong to the generator; runtime uses the lake table.
            for( const char *member : {
                     "source_date", "atlas_sha256", "source_sha256",
                     "elevation_source", "vertical_datum", "depth_source", "wbd_source", "watersheds"
                 } ) {
                static_cast<void>( root.get_member_opt( member ) );
            }
            const auto &lakes = get_atlas().lakes;
            for( const JsonValue entry : root.get_array( "lakes" ) ) {
                const JsonArray row = entry.get_array();
                const int index = row.get_int( 0 );
                const JsonArray anchor = row.get_array( 1 );
                if( index >= 0 && static_cast<std::size_t>( index ) < lakes.size() &&
                    lakes[index].paths.front().front() == point( anchor.get_int( 0 ), anchor.get_int( 1 ) ) ) {
                    result.emplace( &lakes[index], lake_reference{ row.get_float( 2 ),
                                    row.get_float( 3 ), row.get_float( 4 ) } );
                }
            }
        } );
        return result;
    }();
    return references;
}

double shore_distance( const feature &lake, point p )
{
    double nearest = std::numeric_limits<double>::max();
    for( const auto &ring : lake.paths ) {
        for( std::size_t i = 1; i < ring.size(); ++i ) {
            const double dx = ring[i].x - ring[i - 1].x;
            const double dy = ring[i].y - ring[i - 1].y;
            const double length = dx * dx + dy * dy;
            if( length == 0 ) {
                continue;
            }
            const double px = p.x - ring[i - 1].x;
            const double py = p.y - ring[i - 1].y;
            const double t = std::clamp( ( px * dx + py * dy ) / length, 0.0, 1.0 );
            nearest = std::min( nearest, std::hypot( px - t * dx, py - t * dy ) );
        }
    }
    return nearest;
}

double lake_height( const feature &lake, bool reference )
{
    if( reference ) {
        const auto &references = lake_references();
        if( const auto known = references.find( &lake ); known != references.end() ) {
            return known->second.elevation;
        }
    }
    static thread_local std::unordered_map<const feature *, double> heights;
    const auto [level, insert] = heights.try_emplace( &lake, 0.0 );
    if( insert ) {
        std::optional<double> lowest;
        for( const point &vertex : lake.paths.front() ) {
            if( const auto elevation = land_elevation( point_abs_ms( vertex ) ) ) {
                lowest = lowest ? std::min( *lowest, *elevation ) : *elevation;
            }
        }
        level->second = lowest.value_or( 0.0 );
    }
    return level->second;
}
} // namespace

static std::optional<water_level> uncached_water_surface_elevation( point_abs_ms position,
        bool use_reference )
{
    struct river_segment {
        point from;
        point to;
        double upstream;
        double downstream;
        std::array<const feature *, 2> lakes{};
        std::array<bool, 2> sea{};
        std::array<point, 2> endpoints{};
    };
    constexpr int river_radius = 3 * tile_metres / 2;
    const atlas &data = get_atlas();
    const point p = position.raw();
    std::optional<water_level> lake_hit;
    data.for_each_lake( bounds{ p, p }, [&]( const feature & lake ) {
        if( !contains( lake, p ) ) {
            return true;
        }
        if( use_reference ) {
            const auto &references = lake_references();
            if( const auto known = references.find( &lake ); known != references.end() ) {
                const lake_reference &reference = known->second;
                std::optional<double> bed;
                if( reference.maximum_depth > 0 ) {
                    const double radius = std::max( 1.0, std::min( lake.box.max.x - lake.box.min.x,
                                                    lake.box.max.y - lake.box.min.y ) / 2.0 );
                    const double depth = std::min( reference.maximum_depth,
                                                   3.0 * reference.mean_depth * shore_distance( lake, p ) / radius );
                    bed = reference.elevation - std::max( 0.5, depth );
                }
                lake_hit = water_level{ reference.elevation, true, bed };
                return false;
            }
        }
        lake_hit = water_level{ lake_height( lake, false ), true };
        return false;
    } );
    if( lake_hit ) {
        return lake_hit;
    }

    // Fit a downhill centreline profile and index the nearby segments. Local
    // bank caps below keep the fitted waterline within the surrounding terrain.
    static const auto rivers = [&data] {
        std::unordered_map<point, std::vector<river_segment>> result;
        for( const feature &river : data.rivers )
        {
            auto path = river.paths.front();
            const auto height_at = []( point vertex ) {
                return land_elevation( point_abs_ms( vertex ) ).value_or( 0.0 );
            };
            if( height_at( path.front() ) < height_at( path.back() ) ) {
                std::reverse( path.begin(), path.end() );
            }
            const std::array<point, 2> endpoints{{ path.front(), path.back() }};
            std::array<const feature *, 2> lakes{};
            std::array<bool, 2> sea{};
            for( std::size_t end = 0; end < endpoints.size(); ++end ) {
                const point p = endpoints[end];
                double nearest = 2 * tile_metres;
                data.for_each_lake( bounds{ p - point( 2 * tile_metres, 2 * tile_metres ),
                                            p + point( 2 * tile_metres, 2 * tile_metres ) },
                [&]( const feature & lake ) {
                    const point padding( 2 * tile_metres, 2 * tile_metres );
                    if( !bounds{ lake.box.min - padding, lake.box.max + padding }.intersects( { p, p } ) ) {
                        return true;
                    }
                    const double distance = contains( lake, p ) ? 0.0 : shore_distance( lake, p );
                    if( distance < nearest ) {
                        nearest = distance;
                        lakes[end] = &lake;
                    }
                    return true;
                } );
                sea[end] = !lakes[end] && !contains_land( data, p );
            }
            struct average {
                double sum;
                std::size_t count;
            };
            std::vector<average> profile;
            for( const point &vertex : path ) {
                profile.push_back( { height_at( vertex ), 1 } );
                while( profile.size() > 1 ) {
                    const average tail = profile.back();
                    average &earlier = profile[profile.size() - 2];
                    if( earlier.sum / earlier.count >= tail.sum / tail.count ) {
                        break;
                    }
                    earlier.sum += tail.sum;
                    earlier.count += tail.count;
                    profile.pop_back();
                }
            }
            std::vector<double> levels;
            for( const average &block : profile ) {
                levels.insert( levels.end(), block.count, block.sum / block.count );
            }
            for( std::size_t i = 1; i < path.size(); ++i ) {
                const point a = path[i - 1];
                const point b = path[i];
                const point lo = jurisdiction_cell( { std::min( a.x, b.x ) - river_radius,
                                                      std::min( a.y, b.y ) - river_radius } );
                const point hi = jurisdiction_cell( { std::max( a.x, b.x ) + river_radius,
                                                      std::max( a.y, b.y ) + river_radius } );
                for( int y = lo.y; y <= hi.y; ++y ) {
                    for( int x = lo.x; x <= hi.x; ++x ) {
                        result[point( x, y )].push_back( { a, b, levels[i - 1], levels[i], lakes, sea, endpoints } );
                    }
                }
            }
        }
        return result;
    }();
    if( const auto bucket = rivers.find( jurisdiction_cell( p ) ); bucket != rivers.end() ) {
        double nearest = river_radius * river_radius + ( use_reference ? 0.01 : 0.0 );
        std::optional<double> level;
        for( const river_segment &segment : bucket->second ) {
            const point offset = p - segment.from;
            const point delta = segment.to - segment.from;
            const double dx = delta.x;
            const double dy = delta.y;
            const double length_squared = dx * dx + dy * dy;
            if( length_squared == 0 ) {
                continue;
            }
            const double t = std::clamp( ( offset.x * dx + offset.y * dy ) / length_squared, 0.0, 1.0 );
            const double x = offset.x - t * dx;
            const double y = offset.y - t * dy;
            const double distance = x * x + y * y;
            if( distance < nearest ) {
                nearest = distance;
                double height = segment.upstream + t * ( segment.downstream - segment.upstream );
                const double length = std::sqrt( length_squared );
                const point center( std::lround( segment.from.x + t * dx ),
                                    std::lround( segment.from.y + t * dy ) );
                // Coarse DEM fits must not put a non-flooded river above either bank.
                for( const int side : {
                         -1, 1
                         } ) {
                    const point bank = center + point( std::lround( -dy / length * 2 * river_radius * side ),
                                                       std::lround( dx / length * 2 * river_radius * side ) );
                    if( const auto elevation = land_elevation( point_abs_ms( bank ) ) ) {
                        height = std::min( height, *elevation - 0.25 );
                    }
                }
                if( use_reference ) {
                    double distance = 128.0;
                    std::optional<double> mouth_height;
                    for( std::size_t end = 0; end < segment.endpoints.size(); ++end ) {
                        if( const feature *lake = segment.lakes[end] ) {
                            const point padding( 128, 128 );
                            if( bounds{ lake->box.min - padding, lake->box.max + padding }.intersects( { center, center } ) ) {
                                const double shore = contains( *lake, center ) ? 0.0 : shore_distance( *lake, center );
                                if( shore < distance ) {
                                    distance = shore;
                                    mouth_height = lake_height( *lake, true );
                                }
                            }
                        } else if( segment.sea[end] ) {
                            const point delta = center - segment.endpoints[end];
                            const double shore = std::hypot( delta.x, delta.y );
                            if( shore < distance ) {
                                distance = shore;
                                mouth_height = 0.0;
                            }
                        }
                    }
                    if( mouth_height ) {
                        const double t = distance / 128.0;
                        const double blend = t * t * ( 3.0 - 2.0 * t );
                        height = *mouth_height + blend * ( height - *mouth_height );
                    }
                }
                level = height;
            }
        }
        if( level ) {
            // No surveyed river depth is bundled. Keep a modest, smooth channel estimate.
            const double depth = std::max( 0.5, 4.0 * ( 1.0 - nearest /
                                           ( river_radius * river_radius ) ) );
            return water_level{ *level, false, *level - depth };
        }
    }
    if( const auto bed = dem_elevation( position ); bed && *bed < 0 && !contains_land( data, p ) ) {
        return water_level{ 0.0, true, bed };
    }
    return std::nullopt;
}

template<bool Reference>
static std::optional<water_level> cached_water_surface( point_abs_ms position )
{
    struct sample {
        point_abs_ms position;
        std::optional<water_level> level;
        bool initialized = false;
    };
    static thread_local std::array<sample, 65536> cache;
    sample &entry = cache[std::hash<point_abs_ms> {}( position ) % cache.size()];
    if( !entry.initialized || entry.position != position ) {
        entry = { position, uncached_water_surface_elevation( position, Reference ), true };
    }
    return entry.level;
}

std::optional<water_level> water_surface_elevation( point_abs_ms position )
{
    return cached_water_surface<false>( position );
}

std::optional<water_level> generated_water_surface( point_abs_ms position )
{
    return cached_water_surface<true>( position );
}

static terrain water_kind_at( point_abs_omt position )
{
    struct sample {
        point_abs_omt position;
        terrain kind = terrain::land;
        bool initialized = false;
    };
    static thread_local std::array<sample, 65536> cache;
    sample &entry = cache[std::hash<point_abs_omt> {}( position ) % cache.size()];
    if( !entry.initialized || entry.position != position ) {
        entry = { position, raster( position, 1, 1 ).front(), true };
    }
    return entry.kind;
}

static int bed_layer_from_metres( double bed_metres, double surface_metres )
{
    const double bed = std::max( -altitude_limit_m, bed_metres );
    return std::min( -1, static_cast<int>( std::floor( ( bed - surface_metres ) / floor_height_m ) ) );
}

static std::array<bool, 4> saved_submaps( const mapgendata &dat )
{
    const tripoint_abs_sm origin = project_to<coords::sm>( dat.pos() );
    std::array<bool, 4> result{};
    for( int y = 0; y < 2; ++y ) {
        for( int x = 0; x < 2; ++x ) {
            result[y * 2 + x] = MAPBUFFER.submap_exists( origin + point( x, y ) );
        }
    }
    return result;
}

bool is_ocean_at( point_abs_ms position )
{
    const atlas &data = get_atlas();
    if( !data.loaded ) {
        return false;
    }
    return !contains_land( data, position.raw() );
}

std::optional<int> water_bed_layer( point_abs_omt position )
{
    struct sample {
        point_abs_omt position;
        std::optional<int> layer;
        bool initialized = false;
    };
    static thread_local std::array<sample, 65536> cache;
    sample &entry = cache[std::hash<point_abs_omt> {}( position ) % cache.size()];
    if( !entry.initialized || entry.position != position ) {
        const auto level = generated_water_surface( project_to<coords::ms>( position ) +
                           point( SEEX, SEEY ) );
        std::optional<int> layer;
        if( level && level->bed_metres && water_kind_at( position ) != terrain::land ) {
            // Water's existing z=0 is its local datum, not global sea level.
            layer = bed_layer_from_metres( *level->bed_metres, level->metres );
        }
        entry = { position, layer, true };
    }
    return entry.layer;
}

std::optional<int> ocean_bed_layer( point_abs_omt position )
{
    struct sample {
        point_abs_omt position;
        std::optional<int> layer;
        bool initialized = false;
    };
    static thread_local std::array<sample, 65536> cache;
    sample &entry = cache[std::hash<point_abs_omt> {}( position ) % cache.size()];
    if( !entry.initialized || entry.position != position ) {
        const point_abs_ms center = project_to<coords::ms>( position ) + point( SEEX, SEEY );
        const point p = center.raw();
        constexpr int river_radius = 3 * tile_metres / 2;
        const point padding( river_radius, river_radius );
        bool near_river = false;
        get_atlas().for_each_river( bounds{ p, p }, padding, [&]( const feature & river ) {
            if( bounds{ river.box.min - padding, river.box.max + padding }.intersects( { p, p } ) ) {
                near_river = true;
                return false;
            }
            return true;
        } );
        std::optional<int> layer;
        if( near_river ) {
            layer = water_bed_layer( position );
        } else if( const auto bed = dem_elevation( center ); bed && *bed < 0 ) {
            layer = bed_layer_from_metres( *bed, 0.0 );
        }
        entry = { position, layer, true };
    }
    return entry.layer;
}

std::optional<oter_id> underwater_terrain( const tripoint_abs_omt &position )
{
    if( position.z() >= 0 || !elevation_active() ) {
        return std::nullopt;
    }
    const auto bed = water_bed_layer( position.xy() );
    if( !bed ) {
        return std::nullopt;
    }
    const terrain kind = water_kind_at( position.xy() );
    if( kind == terrain::land ) {
        return std::nullopt;
    }
    if( position.z() < *bed ) {
        return oter_deep_rock.id();
    }
    const bool ocean = kind == terrain::ocean;
    return oter_str_id( position.z() == *bed ? ( ocean ? "ocean_bed" : "lake_bed" ) :
                        ( ocean ? "ocean_water_cube" : "lake_water_cube" ) ).id();
}

void grade_water_column( mapgendata &dat )
{
    if( dat.zlevel() >= 0 || !elevation_active() ) {
        return;
    }
    const std::string &type = dat.terrain_type()->get_type_id().str();
    if( type != "lake_water_cube" && type != "ocean_water_cube" && type != "lake_bed" &&
        type != "ocean_bed" && type != "deep_rock" && type != "rock" ) {
        return;
    }
    if( !water_bed_layer( dat.pos().xy() ) ) {
        return;
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const bool salt = water_kind_at( dat.pos().xy() ) == terrain::ocean;
    const auto saved = saved_submaps( dat );
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const tripoint_bub_ms p( x, y, dat.zlevel() );
            const ter_id current = dat.m.ter( p );
            if( saved[y / SEEY * 2 + x / SEEX] || dat.m.get_surface_grade( p ) || dat.m.veh_at( p ) ||
                ( !current->has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) &&
                  !current->has_flag( ter_furn_flag::TFLAG_NATURAL_UNDERGROUND ) ) ) {
                continue;
            }
            const auto level = generated_water_surface( origin + point( x, y ) );
            if( !level || !level->bed_metres ) {
                continue;
            }
            const double bed = std::max( -altitude_limit_m, *level->bed_metres );
            const int bed_layer = bed_layer_from_metres( bed, level->metres );
            if( dat.zlevel() < bed_layer ) {
                dat.m.ter_set( p, ter_t_rock );
                continue;
            }
            const bool bottom = dat.zlevel() == bed_layer;
            dat.m.ter_set( p, ter_str_id( bottom ? ( salt ? "t_ocean_bed" : "t_lake_bed" ) :
                                          ( salt ? "t_saltwater_cube" : "t_water_cube" ) ) );
            const double grade = bottom ? bed - dat.zlevel() * floor_height_m : level->metres;
            if( std::abs( grade - surface_elevation( origin + point( x, y ) ) ) >= 0.005 ) {
                dat.m.set_surface_grade( p, { static_cast<int>( std::lround( grade * 100 ) ), 0 } );
            }
        }
    }
}

std::vector<terrain> raster( point_abs_omt origin, int width, int height, int stride, bool chart )
{
    const atlas &data = get_atlas();
    water_grid grid( origin, width, height, stride );
    const int step = stride * tile_metres;
    const point river_padding( std::max( 3 * tile_metres / 2, chart ? step / 2 : 0 ),
                               std::max( 3 * tile_metres / 2, chart ? step / 2 : 0 ) );
    data.for_each_land( grid.area(), [&]( const feature & polygon ) {
        grid.paint( polygon, terrain::land );
        return true;
    } );
    data.for_each_lake( grid.area(), [&]( const feature & polygon ) {
        grid.paint( polygon, terrain::lake );
        return true;
    } );
    data.for_each_river( grid.area(), river_padding, [&]( const feature & river ) {
        grid.paint_river( river, chart );
        return true;
    } );
    return std::move( grid.tiles );
}

namespace
{
constexpr int bank_radius = 96;

struct shore_square {
    terrain kind = terrain::land;
    terrain water_kind = terrain::land;
    point_abs_ms nearest_water;
    double distance = bank_radius + 1;
    bool shallow = false;
};

struct shore_plan {
    bool near_water = false;
    std::array<shore_square, 4 * SEEX *SEEY> squares;
};

// Exact squared Euclidean distance transform, with source coordinates retained.
std::vector<point> nearest_water( const std::vector<terrain> &mask, int width, int height )
{
    constexpr int infinity = 1000000000;
    std::vector<int> costs( width * height, infinity );
    std::vector<int> source_x( width * height, -1 );
    for( int y = 0; y < height; ++y ) {
        int seed = -1;
        for( int x = 0; x < width; ++x ) {
            const int index = y * width + x;
            if( mask[index] != terrain::land ) {
                seed = x;
            }
            if( seed >= 0 ) {
                costs[index] = ( x - seed ) * ( x - seed );
                source_x[index] = seed;
            }
        }
        seed = width;
        for( int x = width - 1; x >= 0; --x ) {
            const int index = y * width + x;
            if( mask[index] != terrain::land ) {
                seed = x;
            }
            const int cost = ( seed - x ) * ( seed - x );
            if( seed < width && cost < costs[index] ) {
                costs[index] = cost;
                source_x[index] = seed;
            }
        }
    }
    std::vector<point> result( width * height, point::north_west );
    std::vector<int> sites( height );
    std::vector<double> borders( height + 1 );
    for( int x = 0; x < width; ++x ) {
        int count = 0;
        for( int y = 0; y < height; ++y ) {
            if( costs[y * width + x] == infinity ) {
                continue;
            }
            double crossing = -std::numeric_limits<double>::infinity();
            while( count > 0 ) {
                const int previous = sites[count - 1];
                crossing = static_cast<double>( costs[y * width + x] + y * y -
                                                costs[previous * width + x] - previous * previous ) /
                           ( 2 * ( y - previous ) );
                if( crossing > borders[count - 1] ) {
                    break;
                }
                --count;
            }
            sites[count] = y;
            borders[count] = count == 0 ? -std::numeric_limits<double>::infinity() : crossing;
            ++count;
            borders[count] = std::numeric_limits<double>::infinity();
        }
        if( count == 0 ) {
            continue;
        }
        int site = 0;
        for( int y = 0; y < height; ++y ) {
            while( site + 1 < count && borders[site + 1] < y ) {
                ++site;
            }
            const int row = sites[site];
            result[y * width + x] = point( source_x[row * width + x], row );
        }
    }
    return result;
}

std::shared_ptr<const shore_plan> shore_plan_at( point_abs_omt position )
{
    static thread_local lru_cache<point_abs_omt, std::shared_ptr<const shore_plan>> cache;
    static const std::shared_ptr<const shore_plan> empty_land_plan = std::make_shared<shore_plan>();
    if( auto found = cache.get( position, nullptr ) ) {
        return found;
    }
    constexpr int radius = ( bank_radius + tile_metres - 1 ) / tile_metres + 1;
    const auto coarse = raster( position - point( radius, radius ), radius * 2 + 1,
                                radius * 2 + 1 );
    if( std::all_of( coarse.begin(), coarse.end(), []( terrain t ) {
    return t == terrain::land;
} ) ) {
        cache.insert( 256, position, empty_land_plan );
        return empty_land_plan;
    }
    auto plan = std::make_shared<shore_plan>();
    constexpr int halo = bank_radius + 2;
    constexpr int width = SEEX * 2 + halo * 2;
    constexpr int height = SEEY * 2 + halo * 2;
    const point origin = project_to<coords::ms>( position ).raw() - point( halo, halo );
    water_grid grid( origin, width, height, 1 );
    const atlas &data = get_atlas();
    const point river_padding( 3 * tile_metres / 2, 3 * tile_metres / 2 );
    data.for_each_land( grid.area(), [&]( const feature & land ) {
        grid.paint( land, terrain::land );
        return true;
    } );
    data.for_each_lake( grid.area(), [&]( const feature & lake ) {
        grid.paint( lake, terrain::lake );
        return true;
    } );
    data.for_each_river( grid.area(), river_padding, [&]( const feature & river ) {
        grid.paint_river( river, false );
        return true;
    } );
    const auto mask = grid.tiles;
    constexpr std::array<int, 5> weights{{ 1, 4, 6, 4, 1 }};
    std::vector<int> wet_rows( width * height );
    for( int y = 0; y < height; ++y ) {
        for( int x = 2; x < width - 2; ++x ) {
            for( int dx = -2; dx <= 2; ++dx ) {
                if( mask[y * width + x + dx] != terrain::land ) {
                    wet_rows[y * width + x] += weights[dx + 2];
                }
            }
        }
    }
    for( int y = 2; y < height - 2; ++y ) {
        for( int x = 2; x < width - 2; ++x ) {
            int wet = 0;
            for( int dy = -2; dy <= 2; ++dy ) {
                wet += weights[dy + 2] * wet_rows[( y + dy ) * width + x];
            }
            terrain &kind = grid.tiles[y * width + x];
            if( wet <= 128 ) {
                kind = terrain::land;
            } else if( kind == terrain::land ) {
                int nearest = 9;
                for( int dy = -2; dy <= 2; ++dy ) {
                    for( int dx = -2; dx <= 2; ++dx ) {
                        const terrain neighbor = mask[( y + dy ) * width + x + dx];
                        if( neighbor != terrain::land && dx * dx + dy * dy < nearest ) {
                            nearest = dx * dx + dy * dy;
                            kind = neighbor;
                        }
                    }
                }
            }
        }
    }
    const auto nearest = nearest_water( grid.tiles, width, height );
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const point p( x + halo, y + halo );
            const int index = p.y * width + p.x;
            shore_square &square = plan->squares[y * 2 * SEEX + x];
            square.kind = grid.tiles[index];
            if( nearest[index].x < 0 ) {
                continue;
            }
            const point delta = p - nearest[index];
            square.distance = std::hypot( delta.x, delta.y );
            square.nearest_water = point_abs_ms( origin + nearest[index] );
            square.water_kind = grid.tiles[nearest[index].y * width + nearest[index].x];
            plan->near_water |= square.distance <= bank_radius;
            if( square.kind != terrain::land ) {
                for( int dy = -3; dy <= 3 && !square.shallow; ++dy ) {
                    for( int dx = -3; dx <= 3; ++dx ) {
                        if( dx * dx + dy * dy <= 9 &&
                            grid.tiles[( p.y + dy ) * width + p.x + dx] == terrain::land ) {
                            square.shallow = true;
                            break;
                        }
                    }
                }
            }
        }
    }
    cache.insert( 256, position, plan );
    return plan;
}

std::optional<water_level> shore_water_level( point_abs_ms position, terrain kind )
{
    if( kind == terrain::ocean ) {
        return water_level{ 0.0, true };
    }
    auto level = generated_water_surface( position );
    for( int dy = -2; dy <= 2 && !level; ++dy ) {
        for( int dx = -2; dx <= 2 && !level; ++dx ) {
            level = generated_water_surface( position + point( dx, dy ) );
        }
    }
    return level;
}

bool natural_shore_furniture( const furn_id &id )
{
    if( !id ) {
        return false;
    }
    const furn_t &furniture = id.obj();
    if( !furniture.base_item.is_null() ) {
        return false;
    }
    const std::string &name = id.id().str();
    const bool harvestable = std::any_of( furniture.harvest_by_season.begin(),
    furniture.harvest_by_season.end(), []( const harvest_id & harvest ) {
        return !harvest.is_null();
    } );
    return furniture.has_flag( ter_furn_flag::TFLAG_FLOWER ) ||
           ( furniture.has_flag( ter_furn_flag::TFLAG_ORGANIC ) &&
             furniture.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ) ||
           ( furniture.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) && harvestable ) ||
           name.compare( 0, 10, "f_boulder_" ) == 0 || name.compare( 0, 7, "f_rock_" ) == 0;
}

std::uint32_t shore_plant_seed( point_abs_ms position )
{
    std::uint32_t seed = static_cast<std::uint32_t>( position.x() ) * 3619419497U ^
                         static_cast<std::uint32_t>( position.y() ) * 19349663U ^
                         static_cast<std::uint32_t>( g->get_seed() );
    seed ^= seed >> 16;
    seed *= 0x7feb352dU;
    seed ^= seed >> 15;
    return seed;
}
bool all_land_halo( point_abs_omt position )
{
    constexpr int bucket_size = 64;
    constexpr int margin = 2;
    constexpr int set_count = 128;
    constexpr int way_count = 4;
    struct land_bucket {
        point position;
        unsigned long long stamp = 0;
        bool valid = false;
        std::array<unsigned char, bucket_size * bucket_size> dry{};
    };
    static std::vector<land_bucket> buckets( set_count * way_count );
    static unsigned long long tick = 0;
    static const land_bucket *last_bucket = nullptr;

    const point bucket(
        position.x() >= 0 ? position.x() / bucket_size : ( position.x() - bucket_size + 1 ) / bucket_size,
        position.y() >= 0 ? position.y() / bucket_size : ( position.y() - bucket_size + 1 ) / bucket_size );
    const point local = position.raw() - bucket * bucket_size;
    const int index = local.y * bucket_size + local.x;

    if( last_bucket != nullptr && last_bucket->valid && last_bucket->position == bucket ) {
        return last_bucket->dry[index] != 0;
    }

    const std::size_t set_idx =
        ( static_cast<unsigned int>( bucket.x ) * 73856093u ^
          static_cast<unsigned int>( bucket.y ) * 19349663u ) & ( set_count - 1 );
    const std::size_t base = set_idx * way_count;
    land_bucket *target = &buckets[base];
    for( int w = 0; w < way_count; ++w ) {
        land_bucket &slot = buckets[base + w];
        if( slot.valid && slot.position == bucket ) {
            slot.stamp = ++tick;
            last_bucket = &slot;
            return slot.dry[index] != 0;
        }
        if( !slot.valid || ( target->valid && slot.stamp < target->stamp ) ) {
            target = &slot;
        }
    }

    // Check a 5x5 OMT halo so smoothed river/lake corners inside shore_plan_at never slip between
    // 24 m OMT center samples.
    constexpr int grid_side = bucket_size + margin * 2;
    const point_abs_omt bucket_origin( bucket * bucket_size );
    const std::vector<terrain> grid = raster( bucket_origin - point( margin, margin ),
                                              grid_side, grid_side );
    for( int gy = 0; gy < bucket_size; ++gy ) {
        for( int gx = 0; gx < bucket_size; ++gx ) {
            bool dry = true;
            for( int dy = 0; dy <= margin * 2 && dry; ++dy ) {
                const std::size_t row = ( gy + dy ) * grid_side + gx;
                for( int dx = 0; dx <= margin * 2; ++dx ) {
                    if( grid[row + dx] != terrain::land ) {
                        dry = false;
                        break;
                    }
                }
            }
            target->dry[gy * bucket_size + gx] = dry ? 1 : 0;
        }
    }
    target->position = bucket;
    target->stamp = ++tick;
    target->valid = true;
    last_bucket = target;
    return target->dry[index] != 0;
}

template<typename Predicate>
bool dry_site( point_abs_omt position, lru_cache<point_abs_omt, int> &cache, Predicate &&predicate )
{
    if( all_land_halo( position ) ) {
        return true;
    }
    const int found = cache.get( position, -1 );
    if( found >= 0 ) {
        return found != 0;
    }
    const auto plan = shore_plan_at( position );
    const bool dry = predicate( *plan );
    cache.insert( 16384, position, dry ? 1 : 0 );
    return dry;
}
} // namespace

bool dry_building_site( point_abs_omt position )
{
    static thread_local lru_cache<point_abs_omt, int> cache;
    return dry_site( position, cache, []( const shore_plan & plan ) {
        return std::all_of( plan.squares.begin(), plan.squares.end(),
        []( const shore_square & square ) {
            return square.kind == terrain::land && square.distance >= 4.0;
        } );
    } );
}

bool dry_road_site( point_abs_omt position )
{
    static thread_local lru_cache<point_abs_omt, int> cache;
    return dry_site( position, cache, []( const shore_plan & plan ) {
        constexpr int span = 2 * SEEX;
        for( int y = 0; y < span; ++y ) {
            for( int x = 0; x < span; ++x ) {
                const shore_square &square = plan.squares[y * span + x];
                if( square.kind != terrain::land ) {
                    return false;
                }
                // Keep paved street carriageways and sidewalks clear of smoothed banks.
                if( x >= 2 && x < span - 2 && y >= 2 && y < span - 2 && square.distance < 2.0 ) {
                    return false;
                }
            }
        }
        return true;
    } );
}

bool shoreline_water_tiles( point_abs_omt position,
                            std::array<terrain, 2 * SEEX * 2 * SEEY> &kinds,
                            std::array<double, 2 * SEEX * 2 * SEEY> *distances )
{
    const auto plan = shore_plan_at( position );
    if( !plan->near_water ) {
        return false;
    }
    for( std::size_t i = 0; i < plan->squares.size(); ++i ) {
        kinds[i] = plan->squares[i].kind;
        if( distances ) {
            ( *distances )[i] = plan->squares[i].distance;
        }
    }
    return true;
}

void shape_shoreline( mapgendata &dat )
{
    const bool bridgehead = dat.terrain_type()->get_type_id().str() == "bridgehead_ground";
    if( dat.zlevel() != 0 || !active() ||
        ( dat.terrain_type()->has_flag( oter_flags::bridge ) && !bridgehead ) ||
        dat.terrain_type()->is_highway_special() ) {
        return;
    }
    const auto plan = shore_plan_at( dat.pos().xy() );
    if( !plan->near_water ) {
        return;
    }
    const auto saved = saved_submaps( dat );
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const weighted_int_list<furn_id> *water_plants = nullptr;
    for( const auto &mapping : dat.region.get_settings_terrain_furniture().ter_furn ) {
        if( mapping->replaced_furn_id == furn_f_region_water_plant.id() ) {
            water_plants = &mapping->furniture;
            break;
        }
    }
    if( !bridgehead && dat.terrain_type()->is_road() &&
        !dat.terrain_type()->has_flag( oter_flags::bridge ) ) {
        // Road mapgen runs before shoreline smoothing and can spawn cars on tiles
        // whose bank is reclaimed as water; clear non-watercraft wrecks before flooding.
        for( int y = 0; y < 2 * SEEY; ++y ) {
            for( int x = 0; x < 2 * SEEX; ++x ) {
                if( saved[y / SEEY * 2 + x / SEEX] ||
                    plan->squares[y * 2 * SEEX + x].kind == terrain::land ) {
                    continue;
                }
                if( const optional_vpart_position vp = dat.m.veh_at( tripoint_bub_ms( x, y, 0 ) ) ) {
                    if( !vp->vehicle().is_watercraft() ) {
                        dat.m.destroy_vehicle( &vp->vehicle() );
                    }
                }
            }
        }
    }
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const tripoint_bub_ms p( x, y, 0 );
            const shore_square &square = plan->squares[y * 2 * SEEX + x];
            const ter_id current = dat.m.ter( p );
            const bool water = current->has_flag( ter_furn_flag::TFLAG_SWIMMABLE );
            const bool natural = water || current->has_flag( ter_furn_flag::TFLAG_DIGGABLE ) ||
                                 current->has_flag( ter_furn_flag::TFLAG_TREE ) ||
                                 current->has_flag( ter_furn_flag::TFLAG_YOUNG ) ||
                                 current->has_flag( ter_furn_flag::TFLAG_SHRUB );
            const bool road_apron = !bridgehead &&
                                    ( current->has_flag( ter_furn_flag::TFLAG_ROAD ) ||
                                      current == ter_t_sidewalk.id() || current == ter_t_guardrail.id() );
            const terrain target = square.kind;
            const graded_surface *grade = dat.m.get_surface_grade( p );
            const furn_id furniture = dat.m.furn( p );
            const bool clear_furn = !furniture || natural_shore_furniture( furniture ) ||
                                    ( road_apron && furniture == furn_f_street_light.id() );
            const bool reclaim_water = target != terrain::land && ( natural || road_apron );
            const bool shape_bank = target == terrain::land && natural;
            if( saved[y / SEEY * 2 + x / SEEX] ||
                ( !reclaim_water && !shape_bank ) ||
                ( !road_apron && current->has_flag( ter_furn_flag::TFLAG_ROAD ) ) ||
                current->has_flag( ter_furn_flag::TFLAG_RAMP ) ||
                current->has_flag( ter_furn_flag::TFLAG_RAMP_UP ) ||
                current->has_flag( ter_furn_flag::TFLAG_RAMP_DOWN ) ||
                current->has_flag( ter_furn_flag::TFLAG_RAIL ) ||
                current->has_flag( ter_furn_flag::TFLAG_INDOORS ) ||
                current->has_flag( ter_furn_flag::TFLAG_WALL ) ||
                ( grade && ( grade->built_at > 0 || target == terrain::land ) ) ||
                dat.m.veh_at( p ) || !clear_furn ) {
                continue;
            }
            if( target == terrain::land ) {
                if( water ) {
                    dat.m.ter_set( p, ter_t_grass );
                    dat.m.furn_set( p, furn_str_id::NULL_ID() );
                }
                if( elevation_active() && square.distance <= bank_radius && square.distance > 0 ) {
                    if( const auto level = shore_water_level( square.nearest_water, square.water_kind ) ) {
                        const point_abs_ms absolute = origin + point( x, y );
                        const point normal = absolute.raw() - square.nearest_water.raw();
                        const point inland( std::lround( normal.x * bank_radius / square.distance ),
                                            std::lround( normal.y * bank_radius / square.distance ) );
                        const double reference = surface_elevation( square.nearest_water + inland );
                        const double bank_width = std::clamp( 1.5 * std::abs( reference - level->metres ) / 0.15,
                                                              24.0, static_cast<double>( bank_radius ) );
                        if( square.distance < bank_width ) {
                            const double natural_height = surface_elevation( absolute );
                            double blend = std::clamp( ( square.distance - 1.0 ) / ( bank_width - 1.0 ), 0.0, 1.0 );
                            blend = blend * blend * ( 3.0 - 2.0 * blend );
                            const double height = level->metres + 0.25 +
                                                  blend * ( natural_height - level->metres - 0.25 );
                            if( std::abs( height - natural_height ) >= 0.005 ) {
                                dat.m.set_surface_grade( p, { static_cast<int>( std::lround( height * 100 ) ), 0 } );
                            }
                        }
                    }
                }
                continue;
            }
            const bool shallow = square.shallow;
            const ter_str_id &id = target == terrain::ocean ?
                                   ( shallow ? ter_t_swater_sh : ter_t_swater_dp ) :
                                   target == terrain::river ? ( shallow ? ter_t_water_moving_sh : ter_t_water_moving_dp ) :
                                   ( shallow ? ter_t_water_sh : ter_t_water_dp );
            dat.m.ter_set( p, id );
            dat.m.furn_set( p, furn_str_id::NULL_ID() );
            if( shallow && target != terrain::ocean && water_plants ) {
                const point_abs_ms absolute = origin + point( x, y );
                const std::uint32_t seed = shore_plant_seed( absolute );
                const double px = absolute.x();
                const double py = absolute.y();
                const double patch = std::sin( px / 19.0 ) * std::cos( py / 23.0 ) +
                                     0.5 * std::sin( ( px + py ) / 37.0 );
                if( patch > 0.0 && seed % 4 == 0 ) {
                    if( const furn_id *plant = water_plants->pick( seed >> 2 ) ) {
                        dat.m.furn_set( p, *plant );
                    }
                }
            }
            if( elevation_active() ) {
                const point_abs_ms absolute = origin + point( x, y );
                const auto level = shore_water_level( absolute, target );
                if( level && ( grade || std::abs( level->metres - surface_elevation( absolute ) ) >= 0.005 ) ) {
                    // Store the waterline itself, never the interpolated bank or riverbed.
                    dat.m.set_surface_grade( p, { static_cast<int>( std::lround( level->metres * 100 ) ), 0 } );
                }
            }
        }
    }
}

} // namespace north_america
