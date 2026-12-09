#include "domains/worldgen/north_america.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/worldgen/city.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/sim_world.h"
#include "domains/game/init.h"
#include "domains/creatures/mongroup.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "sim/world/opaque_sync.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/game/worldfactory.h"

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
} // namespace

namespace detail
{
struct feature {
    std::vector<std::vector<point>> paths;
    bounds box;
    std::unordered_map<int, std::vector<std::pair<point, point>>> edges_by_band;
};
} // namespace detail

namespace
{
using feature = detail::feature;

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
        if( extent.x > 64 || extent.y > 64 ||
            static_cast<std::int64_t>( extent.x ) * extent.y > 64 ) {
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
        std::unordered_set<std::size_t> seen;
        for( int y = lo.y; y <= hi.y; ++y ) {
            for( int x = lo.x; x <= hi.x; ++x ) {
                const auto found = cells.find( point( x, y ) );
                if( found == cells.end() ) {
                    continue;
                }
                for( std::size_t idx : found->second ) {
                    if( seen.insert( idx ).second && !fn( items[idx] ) ) {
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
    static const auto index = [] {
        jurisdiction_index result;
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america.jurisdictions",
        [&]( const JsonValue & value ) {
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
        [&]( const JsonValue & value ) {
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

struct regional_loot_registry {
    ccb::sim::OpaqueMutex mutex;
    std::unordered_map<std::uint64_t, const regional_loot_table *> by_thread;
};

regional_loot_registry &loot_registry()
{
    return []() -> regional_loot_registry & {
        // Thread-indexed handle table for active scoped_regional_loot guards; entries hold only const table pointers.
        struct Holder {
            regional_loot_registry reg;
        };
        static const std::unique_ptr<Holder> holder = std::make_unique<Holder>();
        return holder->reg;
    }();
}

const regional_loot_table *current_regional_loot_table()
{
    regional_loot_registry &reg = loot_registry();
    const std::uint64_t tid = ccb::sim::current_thread_token();
    ccb::sim::OpaqueLock lock( reg.mutex );
    const auto it = reg.by_thread.find( tid );
    return it != reg.by_thread.end() ? it->second : nullptr;
}

const regional_loot_table *swap_regional_loot_table( const regional_loot_table *next )
{
    regional_loot_registry &reg = loot_registry();
    const std::uint64_t tid = ccb::sim::current_thread_token();
    ccb::sim::OpaqueLock lock( reg.mutex );
    const auto it = reg.by_thread.find( tid );
    const regional_loot_table *const prev = it != reg.by_thread.end() ? it->second : nullptr;
    if( next != nullptr ) {
        reg.by_thread[tid] = next;
    } else if( it != reg.by_thread.end() ) {
        reg.by_thread.erase( it );
    }
    return prev;
}

const item_group_id *lookup_regional_item_group( const item_group_id &base,
        const regional_loot_table *table )
{
    if( table != nullptr ) {
        const auto found = table->groups.find( base );
        if( found != table->groups.end() ) {
            return &found->second;
        }
    }
    return nullptr;
}

const std::string &lookup_civic_flag_variant( const regional_loot_table *table )
{
    static const std::string original;
    return table != nullptr ? table->civic_flag : original;
}
} // namespace

bool available()
{
    const options_manager *const opts = DynamicDataLoader::get_instance().options();
    return options_manager::get_option<std::string>( opts, "WORLD_MAP_GENERATION" ) == "north_america" &&
           options_manager::get_option<std::string>( opts, "OVERMAP_PREGENERATED_PATH" ).empty() &&
           options_manager::get_option<std::string>( opts, "DEFAULT_REGION" ) == "default" &&
           city::get_all().empty() &&
           get_atlas().loaded;
}

bool active( const ccb::sim::WorldRuntime *world )
{
    static const dimension_id earth( "default" );
    return world != nullptr && world->sim_world() != nullptr &&
           world->sim_world()->north_america_world &&
           world->sim_world()->dimension_prefix == earth;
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

scoped_regional_loot::scoped_regional_loot( const ccb::sim::WorldRuntime *const world,
        point_abs_ms position ) :
    previous( nullptr )
{
    const regional_loot_table *next = nullptr;
    if( active( world ) ) {
        const auto &tables = regional_loot_tables();
        const auto found = tables.find( std::string( jurisdiction_at( position ) ) );
        if( found != tables.end() ) {
            next = &found->second;
        }
    }
    previous = swap_regional_loot_table( next );
}

scoped_regional_loot::~scoped_regional_loot()
{
    swap_regional_loot_table( previous );
}

const item_group_id *regional_item_group( const item_group_id &base )
{
    return lookup_regional_item_group( base, current_regional_loot_table() );
}

const std::string &civic_flag_variant()
{
    return lookup_civic_flag_variant( current_regional_loot_table() );
}

mtype_id regional_monster( const ccb::sim::WorldRuntime *const world, const mtype_id &type,
                           point_abs_ms position )
{
    static const mtype_id swat( "mon_zombie_swat" );
    static const mtype_id marine( "mon_zombie_marine" );
    static const mtype_id stalker( "mon_zombie_marine_upgrade" );
    static const mtype_id swat_ca( "mon_zombie_swat_ca" );
    static const mtype_id swat_mx( "mon_zombie_swat_mx" );
    static const mtype_id marine_ca( "mon_zombie_marine_ca" );
    static const mtype_id marine_mx( "mon_zombie_marine_mx" );
    static const mtype_id stalker_ca( "mon_zombie_marine_upgrade_ca" );
    static const mtype_id stalker_mx( "mon_zombie_marine_upgrade_mx" );
    if( ( type != swat && type != marine && type != stalker ) || !active( world ) ) {
        return type;
    }
    const std::string_view code = jurisdiction_at( position );
    const bool canada = code.substr( 0, 3 ) == "CA-";
    if( !canada && code.substr( 0, 3 ) != "MX-" ) {
        return type;
    }
    const mtype_id &variant = type == swat ? ( canada ? swat_ca : swat_mx ) :
                             type == marine ? ( canada ? marine_ca : marine_mx ) :
                             ( canada ? stalker_ca : stalker_mx );
    return variant.is_valid() && !MonsterGroupManager::monster_is_blacklisted( variant ) ?
           variant : type;
}

bool offer_starting_city( const ccb::sim::WorldRuntime *world )
{
    const WORLD *cur = world != nullptr ? world->current_world() : nullptr;
    const bool is_client = world != nullptr && world->mp_hooks() != nullptr &&
                           world->mp_hooks()->is_client_mode( *world );
    return !is_client && cur != nullptr &&
           cur->world_saves.empty() && available();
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

namespace detail
{
const std::vector<feature> &atlas_lakes()
{
    return get_atlas().lakes;
}
std::size_t atlas_lake_count()
{
    return get_atlas().lakes.size();
}
const feature &atlas_lake_at( std::size_t index )
{
    return get_atlas().lakes[index];
}
const std::vector<feature> &atlas_rivers()
{
    return get_atlas().rivers;
}
std::size_t atlas_river_count()
{
    return get_atlas().rivers.size();
}
const feature &atlas_river_at( std::size_t index )
{
    return get_atlas().rivers[index];
}
const std::vector<std::vector<point>> &feature_paths( const feature &f )
{
    return f.paths;
}
const std::vector<std::pair<point, point>> *feature_band_edges( const feature &f, int band )
{
    const auto it = f.edges_by_band.find( band );
    return it == f.edges_by_band.end() ? nullptr : &it->second;
}
std::pair<point, point> feature_bounds( const feature &f )
{
    return { f.box.min, f.box.max };
}
int edge_band_for_y( int y )
{
    return edge_band( y );
}
bool feature_contains( const feature &f, point p )
{
    return contains( f, p );
}
bool atlas_loaded()
{
    return get_atlas().loaded;
}
bool atlas_contains_land( point p )
{
    return contains_land( get_atlas(), p );
}
void for_each_land_in( point min, point max, const std::function<bool( const feature & )> &fn )
{
    get_atlas().for_each_land( bounds{ min, max }, fn );
}
void for_each_lake_in( point min, point max, const std::function<bool( const feature & )> &fn )
{
    get_atlas().for_each_lake( bounds{ min, max }, fn );
}
void for_each_lake_at( point p, const std::function<bool( const feature & )> &fn )
{
    get_atlas().for_each_lake( bounds{ p, p }, fn );
}
void for_each_lake_near( point p, point padding, const std::function<bool( const feature & )> &fn )
{
    get_atlas().for_each_lake( bounds{ p - padding, p + padding }, fn );
}
void for_each_river_in( point min, point max, point padding,
                        const std::function<bool( const feature & )> &fn )
{
    get_atlas().for_each_river( bounds{ min, max }, padding, fn );
}
bool river_near( point p, int radius )
{
    const point padding( radius, radius );
    bool found = false;
    get_atlas().for_each_river( bounds{ p, p }, padding, [&]( const feature & river ) {
        if( bounds{ river.box.min - padding, river.box.max + padding }.intersects( { p, p } ) ) {
            found = true;
            return false;
        }
        return true;
    } );
    return found;
}
point water_bucket_cell( point p )
{
    return jurisdiction_cell( p );
}
} // namespace detail

} // namespace north_america
