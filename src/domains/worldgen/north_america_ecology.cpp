#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_ecology_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/mapgendata.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/systems/weighted_list.h"

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_grass_long( "t_grass_long" );
static const ter_str_id ter_t_grass_tall( "t_grass_tall" );
static const ter_str_id ter_t_tree_blue_oak( "t_tree_blue_oak" );
static const ter_str_id ter_t_tree_bur_oak( "t_tree_bur_oak" );
static const ter_str_id ter_t_tree_gumbo_limbo( "t_tree_gumbo_limbo" );
static const ter_str_id ter_t_tree_montezuma_pine( "t_tree_montezuma_pine" );
static const ter_str_id ter_t_tree_netleaf_oak( "t_tree_netleaf_oak" );
static const ter_str_id ter_t_tree_oregon_white_oak( "t_tree_oregon_white_oak" );
static const ter_str_id ter_t_tree_pacific_madrone( "t_tree_pacific_madrone" );
static const ter_str_id ter_t_tree_paper_birch( "t_tree_paper_birch" );
static const ter_str_id ter_t_tree_ponderosa_pine( "t_tree_ponderosa_pine" );
static const ter_str_id ter_t_tree_shagbark_hickory( "t_tree_shagbark_hickory" );
static const ter_str_id ter_t_tree_southern_live_oak( "t_tree_southern_live_oak" );
static const ter_str_id ter_t_tree_spanish_cedar( "t_tree_spanish_cedar" );
static const ter_str_id ter_t_tree_texas_mesquite( "t_tree_texas_mesquite" );
static const ter_str_id ter_t_tree_white_spruce( "t_tree_white_spruce" );

namespace north_america
{
namespace
{

using detail::biome_settings;
using detail::ecology_profile;
using detail::habitat_surface;
using detail::plant;

struct ecology_sample {
    int index = -1;
    double weight = 0;
};

struct ecology_atlas {
    point origin;
    int step = 1;
    int width = 0;
    int height = 0;
    std::vector<size_t> cells;
    std::vector<uint8_t> population;
    std::vector<uint8_t> forest_cover;
    std::vector<ecology_profile> profiles;

    ecology_atlas() {
        std::map<std::string, biome_settings> biomes;
        std::vector<plant> species;
        if( !read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_ecology_profiles.json",
        [&]( const JsonValue & value ) {
        const JsonObject definitions = value.get_object();
            for( const JsonMember entry : definitions.get_object( "biomes" ) ) {
                const JsonArray data = entry.get_array();
                biomes.emplace( entry.name(), biome_settings{ static_cast<float>( data.get_float( 0 ) ),
                                ter_str_id( data.get_string( 1 ) ), data.get_int( 2 ) } );
            }
            for( const JsonValue entry : definitions.get_array( "species" ) ) {
                const JsonObject data = entry.get_object();
                data.allow_omitted_members();
                const bool shrub = data.get_string( "kind" ) == "S";
                species.push_back( { ter_str_id( ( shrub ? "t_shrub_" : "t_tree_" ) +
                                                 data.get_string( "id" ) ), data.get_int( "weight" ), shrub } );
            }
            // The bake uses this table to match CEC codes to gameplay profiles.
            definitions.get_object( "regions" ).allow_omitted_members();
        } ) ) {
            return;
        }
        const bool loaded = read_from_file_json( PATH_INFO::datadir_path() / "raw" /
        "north_america.ecology", [&]( const JsonValue & value ) {
            const JsonObject root = value.get_object();
            const JsonArray grid = root.get_array( "grid" );
            origin = point( grid.get_int( 0 ), grid.get_int( 1 ) );
            step = grid.get_int( 2 );
            width = grid.get_int( 3 );
            height = grid.get_int( 4 );
            if( root.get_int( "version" ) != 1 || step <= 0 ||
                width <= 0 || height <= 0 || width > 4000 || height > 4000 ) {
                root.throw_error( "Invalid North America ecology atlas dimensions or version" );
            }
            for( const JsonValue entry : root.get_array( "profiles" ) ) {
                ecology_profile profile;
                if( !entry.test_null() ) {
                    const JsonArray data = entry.get_array();
                    profile.ecoregion = data.get_string( 0 );
                    profile.biome = biomes.at( data.get_string( 1 ) );
                    for( const JsonValue index : data.get_array( 2 ) ) {
                        profile.plants.push_back( species.at( index.get_int() ) );
                    }
                }
                profiles.push_back( std::move( profile ) );
            }
            cells.resize( width * height );
            population.resize( width * height );
            forest_cover.resize( width * height );
            const auto fill_runs = [&]( const JsonArray & runs, auto & dest, int limit ) {
                for( const JsonValue entry : runs ) {
                    const JsonArray run = entry.get_array();
                    const int x = run.get_int( 0 );
                    const int y = run.get_int( 1 );
                    const int length = run.get_int( 2 );
                    const int index = run.get_int( 3 );
                    if( x < 0 || y < 0 || x >= width || y >= height ||
                        length < 1 || length > width - x || index < 1 || index >= limit ) {
                        run.throw_error( "Invalid North America ecology atlas run" );
                    }
                    std::fill_n( dest.begin() + y * width + x, length, index );
                }
            };
            fill_runs( root.get_array( "runs" ), cells, profiles.size() );
            fill_runs( root.get_array( "population" ), population, 8 );
            fill_runs( root.get_array( "forest_cover" ), forest_cover, 7 );
        } );
        if( !loaded ) {
            cells.clear();
        }
    }

    int index( point_abs_omt pos ) const {
        if( cells.empty() ) {
            return -1;
        }
        const point offset = project_to<coords::ms>( pos ).raw() - origin;
        if( offset.x < 0 || offset.y < 0 || offset.x >= width * step || offset.y >= height * step ) {
            return -1;
        }
        return offset.y / step * width + offset.x / step;
    }

    std::array<ecology_sample, 4> samples_at( point_abs_omt pos ) const {
        std::array<ecology_sample, 4> result{};
        if( index( pos ) < 0 ) {
            return result;
        }
        // Atlas values describe cell centres, not cell corners. Interpolate only
        // between adjacent centres so a mountain rain shadow can remain narrow.
        const point offset = project_to<coords::ms>( pos ).raw() + point( SEEX, SEEY ) - origin;
        const double gx = static_cast<double>( offset.x ) / step - 0.5;
        const double gy = static_cast<double>( offset.y ) / step - 0.5;
        const int x0 = static_cast<int>( std::floor( gx ) );
        const int y0 = static_cast<int>( std::floor( gy ) );
        const auto smooth = []( double t ) {
            return t * t * ( 3 - 2 * t );
        };
        const double tx = smooth( gx - x0 );
        const double ty = smooth( gy - y0 );
        for( int y = 0; y < 2; ++y ) {
            for( int x = 0; x < 2; ++x ) {
                const int cx = std::clamp( x0 + x, 0, width - 1 );
                const int cy = std::clamp( y0 + y, 0, height - 1 );
                const int i = cy * width + cx;
                if( cells[i] != 0 ) {
                    result[y * 2 + x] = { i, ( x ? tx : 1 - tx ) * ( y ? ty : 1 - ty ) };
                }
            }
        }
        return result;
    }
};

const ecology_atlas &get_ecology()
{
    static const ecology_atlas data;
    return data;
}

struct urban_atlas {
    int step = 1;
    std::unordered_set<point> footprints;
    std::unordered_map<point_abs_om, std::vector<urban_district>> overmaps;
    std::vector<std::array<city_zone_center, 4>> land_use;

    void add( point grid, std::size_t city_index,
              std::vector<std::vector<point_abs_omt>> &centers ) {
        if( !footprints.insert( grid ).second ) {
            return;
        }
        const point_abs_omt first( grid * step );
        const point_abs_omt center = first + point( step / 2, step / 2 );
        centers[city_index].push_back( center );
        const point_abs_om lo = project_to<coords::om>( first );
        const point_abs_om hi = project_to<coords::om>( first + point( step - 1, step - 1 ) );
        for( int y = lo.y(); y <= hi.y(); ++y ) {
            for( int x = lo.x(); x <= hi.x(); ++x ) {
                overmaps[point_abs_om( x, y )].push_back( { center, city_index } );
            }
        }
    }

    void fill_missing_footprint( const place &city, std::size_t city_index,
                                 std::vector<std::vector<point_abs_omt>> &centers ) {
        const point grid = divide_xy_round_to_minus_infinity( city.position.raw(), step );
        const int radius = std::clamp( static_cast<int>( std::sqrt( city.population ) / 175 ),
                                       2, 4 );
        const int diameter = 2 * radius + 1;
        const point first = grid - point( radius, radius );
        const point_abs_omt first_center( first * step + point( step / 2, step / 2 ) );
        const std::vector<terrain> terrain_samples = raster( first_center, diameter, diameter, step );
        for( int y = -radius; y <= radius; ++y ) {
            for( int x = -radius; x <= radius; ++x ) {
                const int sample = ( y + radius ) * diameter + x + radius;
                if( x * x + y * y <= radius * radius && terrain_samples[sample] == terrain::land ) {
                    add( grid + point( x, y ), city_index, centers );
                }
            }
        }
    }

    std::array<city_zone_center, 4> plan_city( const place &city,
            const std::vector<point_abs_omt> &districts ) const {
        std::array<city_zone_center, 4> zones{};
        if( districts.empty() ) {
            return zones;
        }
        const int span = std::clamp( static_cast<int>( std::sqrt( districts.size() ) * step / 2 ),
                                     step, 220 );
        const int core_radius = std::clamp( static_cast<int>( std::sqrt( city.population ) / 45 ),
                                            9, 60 );
        const point side = ( city.position.x() + city.position.y() ) % 2 ? point::east : point::west;
        zones = {{
                { city.position, core_radius, urban_zone::downtown },
                { city.position + side *( span / 2 ), core_radius / 2 + 5, urban_zone::commercial },
                { city.position + point::north *( span / 2 ), core_radius / 2 + 4, urban_zone::institutional },
                {
                    city.position - side *span + point::south *( span / 3 ), core_radius / 2 + 7,
                    urban_zone::industrial
                }
            }
        };
        for( std::size_t z = 0; z < zones.size(); ++z ) {
            const point_abs_omt target = zones[z].center;
            int lowest_cost = std::numeric_limits<int>::max();
            for( const point_abs_omt &district : districts ) {
                for( int y : {
                         -1, 0, 1
                         } ) {
                    for( int x : {
                             -1, 0, 1
                             } ) {
                        const point_abs_omt candidate = district + point( x, y ) * ( step / 3 );
                        int cost = square_dist( target, candidate );
                        for( std::size_t prev = 0; prev < z; ++prev ) {
                            const int separation = square_dist( zones[prev].center, candidate );
                            const int required = zones[prev].radius + zones[z].radius;
                            if( separation == 0 ) {
                                cost += 100'000;
                            } else if( separation < required ) {
                                cost += ( required - separation ) * 4;
                            }
                        }
                        if( cost < lowest_cost ) {
                            lowest_cost = cost;
                            zones[z].center = candidate;
                        }
                    }
                }
            }
        }
        for( city_zone_center &zone : zones ) {
            for( const city_zone_center &other : zones ) {
                if( zone.zone != other.zone ) {
                    zone.radius = std::min( zone.radius, square_dist( zone.center, other.center ) / 2 );
                }
            }
        }
        return zones;
    }

    urban_atlas() {
        const auto &places = cities();
        std::vector<std::vector<point_abs_omt>> centers( places.size() );
        if( !read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america.urban",
        [&]( const JsonValue & value ) {
        const JsonObject root = value.get_object();
            step = root.get_int( "district_size" );
            if( root.get_int( "version" ) != 1 || step < 3 || step > OMAPX ) {
                root.throw_error( "Invalid urban footprint atlas" );
            }
            for( const JsonValue row : root.get_array( "districts" ) ) {
                const JsonArray record = row.get_array();
                const point grid( record.get_int( 0 ), record.get_int( 1 ) );
                const int index = record.get_int( 2 );
                if( index < 0 || static_cast<std::size_t>( index ) >= places.size() ) {
                    record.throw_error( "Invalid urban district city" );
                }
                add( grid, static_cast<std::size_t>( index ), centers );
            }
        } ) ) {
            return;
        }
        land_use.resize( places.size() );
        for( std::size_t index = 0; index < places.size(); ++index ) {
            const place &city = places[index];
            // The atlas already has the Sinaloa city and its real footprint.
            // Do not synthesize a second Mazatlan from the erroneous Sonora record.
            const bool duplicate_mazatlan = city.country == "Mexico" && city.region == "Sonora" &&
                                            city.name == "Mazatl\u00e1n";
            if( centers[index].empty() && city.population >= minimum_zoned_population &&
                !duplicate_mazatlan ) {
                fill_missing_footprint( city, index, centers );
            }
            land_use[index] = plan_city( city, centers[index] );
        }
        static constexpr std::array<point, 8> district_neighbors{{
                point::north, point::east, point::south, point::west,
                point::north_east, point::south_east, point::south_west, point::north_west
            }};
        for( auto &entry : overmaps ) {
            for( urban_district &district : entry.second ) {
                const point grid = divide_xy_round_to_minus_infinity( district.center.raw(), step );
                for( std::size_t i = 0; i < district_neighbors.size(); ++i ) {
                    if( !footprints.count( grid + district_neighbors[i] ) ) {
                        district.open_edges |= 1U << i;
                    }
                }
            }
        }
    }
};

const urban_atlas &get_urban_atlas()
{
    static const urban_atlas data;
    return data;
}

const ecology_profile *nearest_profile_at( point_abs_omt pos )
{
    const ecology_atlas &data = get_ecology();
    const int i = data.index( pos );
    if( i < 0 ) {
        return nullptr;
    }
    if( data.cells[i] != 0 ) {
        return &data.profiles[data.cells[i]];
    }
    // The coarse cell center can be offshore even when a map tile is on land.
    const int x = i % data.width;
    const int y = i / data.width;
    for( const point &delta : {
             point( 0, -1 ), point( -1, 0 ), point( 1, 0 ), point( 0, 1 )
         } ) {
        const point neighbor = point( x, y ) + delta;
        if( neighbor.x < 0 || neighbor.x >= data.width || neighbor.y < 0 || neighbor.y >= data.height ) {
            continue;
        }
        const size_t profile = data.cells[neighbor.y * data.width + neighbor.x];
        if( profile != 0 ) {
            return &data.profiles[profile];
        }
    }
    return nullptr;
}

const ecology_profile *profile_at( point_abs_omt pos )
{
    const ecology_atlas &data = get_ecology();
    const auto samples = data.samples_at( pos );
    double total = 0;
    for( const ecology_sample &sample : samples ) {
        total += sample.weight;
    }
    double roll = detail::habitat_roll( pos, 0x9e3779b9U ) * total;
    for( const ecology_sample &sample : samples ) {
        if( roll < sample.weight ) {
            return &data.profiles[data.cells[sample.index]];
        }
        roll -= sample.weight;
    }
    return nearest_profile_at( pos );
}

} // namespace

float forest_adjustment( point_abs_omt pos )
{
    const ecology_atlas &data = get_ecology();
    double adjustment = 0;
    double total = 0;
    for( const ecology_sample &sample : data.samples_at( pos ) ) {
        if( sample.weight <= 0 ) {
            continue;
        }
        const float biome = data.profiles[data.cells[sample.index]].biome.forest_adjustment;
        const int cover = data.forest_cover[sample.index];
        adjustment += sample.weight * ( biome + ( cover == 0 ? 0 : ( cover - 3 ) * 0.085f ) );
        total += sample.weight;
    }
    if( total > 0 ) {
        return static_cast<float>( adjustment / total );
    }
    const ecology_profile *profile = nearest_profile_at( pos );
    return profile ? profile->biome.forest_adjustment : 0;
}

const std::vector<urban_district> &urban_districts_in( point_abs_om pos )
{
    static const std::vector<urban_district> empty;
    const auto &overmaps = get_urban_atlas().overmaps;
    const auto district = overmaps.find( pos );
    return district == overmaps.end() ? empty : district->second;
}

int urban_district_size()
{
    return get_urban_atlas().step;
}

const std::array<city_zone_center, 4> &city_zone_centers( std::size_t city_index )
{
    static const std::array<city_zone_center, 4> empty{};
    const auto &zones = get_urban_atlas().land_use;
    return city_index < zones.size() ? zones[city_index] : empty;
}

bool in_urban_footprint( point_abs_omt pos, int margin )
{
    const urban_atlas &atlas = get_urban_atlas();
    const point offset( margin, margin );
    const point lo = divide_xy_round_to_minus_infinity( pos.raw() - offset, atlas.step );
    const point hi = divide_xy_round_to_minus_infinity( pos.raw() + offset, atlas.step );
    for( int y = lo.y; y <= hi.y; ++y ) {
        for( int x = lo.x; x <= hi.x; ++x ) {
            if( atlas.footprints.count( point( x, y ) ) ) {
                return true;
            }
        }
    }
    return false;
}

int urban_density( const urban_district &district, point_abs_omt pos )
{
    if( !district.open_edges ) {
        return 100;
    }
    const int step = urban_district_size();
    const point p = pos.raw() - district.center.raw() + point( step / 2, step / 2 );
    const std::array<int, 4> distance{{ p.y, step - 1 - p.x, step - 1 - p.y, p.x }};
    constexpr int fringe = 20;
    int depth = fringe + 5;
    for( int i = 0; i < 4; ++i ) {
        const int next = ( i + 1 ) % 4;
        const bool open = district.open_edges & ( 1U << i );
        if( open ) {
            depth = std::min( depth, distance[i] );
        }
        if( open && ( district.open_edges & ( 1U << next ) ) ) {
            // Cut back the square corners where two exposed sides meet.
            depth = std::min( depth, ( distance[i] + distance[next] - 14 ) * 3 / 4 );
        }
        if( district.open_edges & ( 1U << ( i + 4 ) ) ) {
            depth = std::min( depth, ( distance[i] + distance[next] ) * 3 / 4 );
        }
    }
    // A low-frequency edge varies at neighborhood scale and is continuous at district seams.
    const auto wave = []( int coordinate, int period ) {
        const int phase = modulo( coordinate, period );
        return std::min( phase, period - phase );
    };
    const int variation = ( wave( pos.x(), 39 ) + wave( pos.y(), 53 ) ) / 4 - 5;
    return std::clamp( ( depth + variation - 2 ) * 100 / fringe, 0, 100 );
}

int population_band( point_abs_omt pos )
{
    const ecology_atlas &data = get_ecology();
    const int i = data.index( pos );
    return i >= 0 ? data.population[i] : 0;
}

int rural_population_band( point_abs_omt pos )
{
    return in_urban_footprint( pos ) ? 0 : population_band( pos );
}

double rural_city_multiplier( point_abs_om pos )
{
    static constexpr std::array<double, 8> town_frequency{
        0.0, 0.012, 0.05, 0.14, 0.30, 0.55, 0.85, 1.1
    };
    const point_abs_omt origin = project_to<coords::omt>( pos );
    double sum = 0.0;
    constexpr int samples = 4;
    for( int y = 0; y < samples; ++y ) {
        for( int x = 0; x < samples; ++x ) {
            const point offset( ( 2 * x + 1 ) * OMAPX / ( 2 * samples ),
                                ( 2 * y + 1 ) * OMAPY / ( 2 * samples ) );
            sum += town_frequency[rural_population_band( origin + offset )];
        }
    }
    return sum / ( samples * samples );
}

int named_city_size( int population )
{
    return std::clamp( 2 + static_cast<int>( std::sqrt( std::max( 0, population ) / 220.0 ) ), 2, 55 );
}

int rural_town_size( point_abs_omt pos )
{
    static constexpr std::array<int, 8> size_by_density{ 0, 2, 2, 3, 4, 5, 7, 10 };
    int size = size_by_density[rural_population_band( pos )];
    if( size <= 2 ) {
        return size;
    }
    // The footprint is incomplete around small remote towns. Keep nearby
    // procedural settlements below the size of the recorded local centre.
    constexpr int proximity = 1400; // 33.6 km
    for( const place &settlement : cities() ) {
        if( settlement.population < 20000 &&
            square_dist( settlement.position.raw(), pos.raw() ) <= proximity ) {
            size = std::min( size, std::max( 2, named_city_size( settlement.population ) - 1 ) );
        }
    }
    return size;
}

namespace detail
{
const ecology_profile *ecology_profile_at( point_abs_omt pos )
{
    return profile_at( pos );
}
} // namespace detail

std::string ecoregion_code( point_abs_omt pos )
{
    const ecology_profile *profile = nearest_profile_at( pos );
    return profile ? profile->ecoregion : std::string();
}

ter_id street_tree_at( point_abs_omt pos )
{
    const ecology_profile *profile = profile_at( pos );
    if( !profile ) {
        return ter_str_id::NULL_ID().id();
    }

    static const std::unordered_set<ter_str_id> street_species = {
        ter_t_tree_paper_birch, ter_t_tree_oregon_white_oak,
        ter_t_tree_blue_oak, ter_t_tree_southern_live_oak,
        ter_t_tree_bur_oak, ter_t_tree_shagbark_hickory,
        ter_t_tree_pacific_madrone, ter_t_tree_netleaf_oak,
        ter_t_tree_texas_mesquite, ter_t_tree_gumbo_limbo,
        ter_t_tree_spanish_cedar, ter_t_tree_montezuma_pine,
        ter_t_tree_white_spruce, ter_t_tree_ponderosa_pine
    };
    weighted_int_list<ter_id> trees;
    for( const plant &species : profile->plants ) {
        if( !species.shrub && species.weight > 0 && street_species.count( species.terrain ) &&
            species.terrain.is_valid() ) {
            trees.add( species.terrain.id(), species.weight );
        }
    }
    std::uint32_t hash = static_cast<std::uint32_t>( pos.x() ) * 3619419497U ^
                         static_cast<std::uint32_t>( pos.y() ) * 19349663U;
    hash ^= hash >> 16;
    hash *= 0x7feb352dU;
    hash ^= hash >> 15;
    const ter_id *tree = trees.pick( hash );
    return tree ? *tree : ter_str_id::NULL_ID().id();
}

static void replace_rural_tile_vegetation( map &here, const point_bub_ms &pos,
                                    const std::string &terrain, bool field,
                                    bool rural_site, bool keep_eastern_harvests,
                                    bool sparse_canopy, const ter_id &groundcover,
                                    const ter_id &null_terrain,
                                    const weighted_int_list<ter_id> &trees,
                                    const weighted_int_list<ter_id> &shrubs,
                                    int open_shrub_percent )
{
    static const std::array<ter_id, 4> ground{
        ter_t_grass.id(), ter_t_grass_long.id(), ter_t_grass_tall.id(), ter_t_dirt.id()
    };
    const ter_id original = here.ter( pos );
    if( original->has_flag( ter_furn_flag::TFLAG_TREE ) ||
        original->has_flag( ter_furn_flag::TFLAG_YOUNG ) ) {
        if( ( rural_site && terrain.find( "orchard" ) != std::string::npos ) ||
            ( keep_eastern_harvests && ccb::sim::random::chance( here.world(), 2 ) ) ) {
            return;
        }
        if( const ter_id *replacement = trees.pick( ccb::sim::random::bits( here.world() ) ) ) {
            here.ter_set( pos, *replacement );
        } else if( sparse_canopy && groundcover != null_terrain ) {
            here.ter_set( pos, groundcover );
        }
        return;
    }
    if( original->has_flag( ter_furn_flag::TFLAG_SHRUB ) ) {
        if( keep_eastern_harvests && ccb::sim::random::chance( here.world(), 2 ) ) {
            return;
        }
        if( const ter_id *replacement = shrubs.pick( ccb::sim::random::bits( here.world() ) ) ) {
            here.ter_set( pos, *replacement );
        }
        return;
    }
    if( field && !here.has_furn( pos ) &&
        std::find( ground.begin(), ground.end(), original ) != ground.end() ) {
        if( ccb::sim::random::ratio( here.world(), open_shrub_percent, 100 ) ) {
            if( const ter_id *replacement = shrubs.pick( ccb::sim::random::bits( here.world() ) ) ) {
                here.ter_set( pos, *replacement );
                return;
            }
        }
        if( groundcover != null_terrain && ccb::sim::random::chance( here.world(), 2 ) ) {
            here.ter_set( pos, groundcover );
        }
        return;
    }
    const bool rural_grass = rural_site && !here.has_furn( pos ) &&
                             !here.veh_at( tripoint_bub_ms( pos, here.get_abs_sub().z() ) ) &&
                             ( original == ter_t_grass.id() ||
                               original == ter_t_grass_long.id() ||
                               original == ter_t_grass_tall.id() );
    if( rural_grass && groundcover != null_terrain && groundcover != ter_t_grass.id() &&
        ccb::sim::random::chance( here.world(), 2 ) ) {
        here.ter_set( pos, groundcover );
    }
}

void place_native_vegetation( mapgendata &dat )
{
    if( dat.zlevel() != 0 || !active( dat.m.world() ) ) {
        return;
    }
    if( detail::draw_habitat_margin_for_tile( dat, habitat_surface::wilderness ) ) {
        return;
    }
    const std::string &terrain = dat.terrain_type()->get_type_id().str();
    const bool field = terrain == "field";
    const bool forest = terrain == "forest" || terrain == "forest_thick" ||
                        terrain == "forest_water";
    const bool road = dat.terrain_type()->is_road() && !dat.terrain_type()->is_water() &&
                      !in_urban_footprint( dat.pos().xy() );
    const bool natural_feature = terrain == "stream" || terrain == "stream_end" ||
                                 terrain == "stream_corner" || terrain == "pond_field" ||
                                 terrain == "cave" || terrain == "cave_rat" ||
                                 terrain == "c_cave_entrance" || dat.terrain_type()->is_lake_shore();
    if( road || natural_feature ) {
        detail::draw_habitat_margin_for_tile( dat,
                                              road ? habitat_surface::roadside :
                                              habitat_surface::natural_margin );
        return;
    }
    const bool rural_site = !field && !forest && !dat.terrain_type()->is_water() &&
                            !dat.terrain_type()->has_flag( oter_flags::bridge ) &&
                            !in_urban_footprint( dat.pos().xy() );
    if( !field && !forest && !rural_site ) {
        return;
    }
    const ecology_profile *profile = profile_at( dat.pos().xy() );
    if( !profile ) {
        return;
    }

    weighted_int_list<ter_id> trees;
    weighted_int_list<ter_id> shrubs;
    for( const plant &p : profile->plants ) {
        if( p.weight > 0 && p.terrain.is_valid() ) {
            ( p.shrub ? shrubs : trees ).add( p.terrain.id(), p.weight );
        }
    }
    const ter_id groundcover = profile->biome.groundcover.id();
    const ter_id null_terrain = ter_str_id::NULL_ID().id();
    const bool keep_eastern_harvests = !rural_site &&
                                       ( profile->ecoregion == "5.3" || profile->ecoregion == "8.1" );
    const bool sparse_canopy = profile->biome.forest_adjustment < -0.30f;
    map &here = dat.m;
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            replace_rural_tile_vegetation( here, point_bub_ms( x, y ), terrain, field,
                                           rural_site, keep_eastern_harvests, sparse_canopy,
                                           groundcover, null_terrain, trees, shrubs,
                                           profile->biome.open_shrub_percent );
        }
    }
}

} // namespace north_america
