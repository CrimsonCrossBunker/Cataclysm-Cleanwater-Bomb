#include "domains/worldgen/north_america_ecology.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/map/line.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/native_file_path.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/omdata.h"

namespace north_america
{
namespace
{

void urban_skip_ws( const char *&p, const char *end )
{
    while( p < end && ( *p == ' ' || *p == '\t' || *p == '\n' || *p == '\r' ) ) {
        ++p;
    }
}

bool urban_take_ch( const char *&p, const char *end, char ch )
{
    urban_skip_ws( p, end );
    if( p >= end || *p != ch ) {
        return false;
    }
    ++p;
    return true;
}

bool urban_take_lit( const char *&p, const char *end, std::string_view lit )
{
    urban_skip_ws( p, end );
    if( static_cast<std::size_t>( end - p ) < lit.size() ||
        std::memcmp( p, lit.data(), lit.size() ) != 0 ) {
        return false;
    }
    p += lit.size();
    return true;
}

bool urban_parse_int( const char *&p, const char *end, int &out )
{
    urban_skip_ws( p, end );
    const std::from_chars_result res = std::from_chars( p, end, out );
    if( res.ec != std::errc{} || res.ptr == p ) {
        return false;
    }
    if( res.ptr < end && ( *res.ptr == '.' || *res.ptr == 'e' || *res.ptr == 'E' ) ) {
        return false;
    }
    p = res.ptr;
    return true;
}

bool read_urban_file_bytes( const cata_path &path, std::string &text )
{
    std::ifstream input( native_file_path( path.get_unrelative_path() ),
                         std::ios::binary | std::ios::ate );
    if( !input ) {
        return false;
    }
    const std::streamoff sz = input.tellg();
    if( sz <= 0 ) {
        return false;
    }
    text.resize( static_cast<std::size_t>( sz ) );
    input.seekg( 0 );
    return static_cast<bool>( input.read( text.data(), sz ) );
}

struct urban_atlas {
    int step = 1;
    std::unordered_set<point> footprints;
    std::unordered_map<point_abs_om, std::vector<urban_district>> overmaps;
    std::unordered_map<point_abs_om, std::size_t> max_city_by_om;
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
                    const int dist_sq = square_dist( zone.center, other.center );
                    if( dist_sq > 0 ) {
                        zone.radius = std::min( zone.radius, dist_sq / 2 );
                    }
                }
            }
        }
        return zones;
    }

    bool try_read_urban_fast( const cata_path &path, const std::vector<place> &places,
                              std::vector<std::vector<point_abs_omt>> &centers ) {
        std::string text;
        if( !read_urban_file_bytes( path, text ) ) {
            return false;
        }
        const char *p = text.data();
        const char *const end = p + text.size();
        int ver = 0;
        if( !urban_take_ch( p, end, '{' ) || !urban_take_lit( p, end, "\"version\"" ) ||
            !urban_take_ch( p, end, ':' ) || !urban_parse_int( p, end, ver ) || ver != 1 ||
            !urban_take_ch( p, end, ',' ) || !urban_take_lit( p, end, "\"district_size\"" ) ||
            !urban_take_ch( p, end, ':' ) || !urban_parse_int( p, end, step ) ||
            step < 3 || step > OMAPX || !urban_take_ch( p, end, ',' ) ||
            !urban_take_lit( p, end, "\"districts\"" ) || !urban_take_ch( p, end, ':' ) ||
            !urban_take_ch( p, end, '[' ) ) {
            return false;
        }
        urban_skip_ws( p, end );
        if( p < end && *p != ']' ) {
            for( ;; ) {
                int gx = 0;
                int gy = 0;
                int idx = 0;
                if( !urban_take_ch( p, end, '[' ) || !urban_parse_int( p, end, gx ) ||
                    !urban_take_ch( p, end, ',' ) || !urban_parse_int( p, end, gy ) ||
                    !urban_take_ch( p, end, ',' ) || !urban_parse_int( p, end, idx ) ||
                    !urban_take_ch( p, end, ']' ) || idx < 0 ||
                    static_cast<std::size_t>( idx ) >= places.size() ) {
                    return false;
                }
                add( point( gx, gy ), static_cast<std::size_t>( idx ), centers );
                urban_skip_ws( p, end );
                if( p < end && *p == ',' ) {
                    ++p;
                    continue;
                }
                break;
            }
        }
        if( !urban_take_ch( p, end, ']' ) || !urban_take_ch( p, end, '}' ) ) {
            return false;
        }
        urban_skip_ws( p, end );
        return p == end;
    }

    urban_atlas() {
        const auto &places = cities();
        std::vector<std::vector<point_abs_omt>> centers( places.size() );
        footprints.reserve( 131072 );
        overmaps.reserve( 32768 );
        const cata_path urban_path = PATH_INFO::datadir_path() / "raw" / "north_america.urban";
        if( !try_read_urban_fast( urban_path, places, centers ) ) {
            step = 1;
            footprints.clear();
            overmaps.clear();
            for( auto &c : centers ) {
                c.clear();
            }
            if( !read_from_file_json( urban_path,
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
        max_city_by_om.reserve( overmaps.size() );
        for( auto &entry : overmaps ) {
            std::size_t best_city = 0;
            int best_pop = -1;
            for( urban_district &district : entry.second ) {
                if( district.city_index < places.size() &&
                    places[district.city_index].population > best_pop ) {
                    best_pop = places[district.city_index].population;
                    best_city = district.city_index;
                }
                const point grid = divide_xy_round_to_minus_infinity( district.center.raw(), step );
                for( std::size_t i = 0; i < district_neighbors.size(); ++i ) {
                    if( !footprints.count( grid + district_neighbors[i] ) ) {
                        district.open_edges |= 1U << i;
                    }
                }
            }
            if( best_pop >= 0 ) {
                max_city_by_om.emplace( entry.first, best_city );
            }
        }
    }
};

const urban_atlas &get_urban_atlas()
{
    static const urban_atlas data;
    return data;
}

} // namespace

const std::vector<urban_district> &urban_districts_in( point_abs_om pos )
{
    static const std::vector<urban_district> empty;
    const auto &overmaps = get_urban_atlas().overmaps;
    const auto district = overmaps.find( pos );
    return district == overmaps.end() ? empty : district->second;
}

std::optional<std::size_t> max_urban_city_in( point_abs_om pos )
{
    const auto &max_cities = get_urban_atlas().max_city_by_om;
    const auto found = max_cities.find( pos );
    return found == max_cities.end() ? std::optional<std::size_t>() : std::optional<std::size_t>(
               found->second );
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
    return urban_footprint_intersects_box( pos, pos, margin );
}

bool urban_footprint_intersects_box( point_abs_omt lo_omt, point_abs_omt hi_omt, int margin )
{
    const urban_atlas &atlas = get_urban_atlas();
    const point min_raw( std::min( lo_omt.x(), hi_omt.x() ), std::min( lo_omt.y(), hi_omt.y() ) );
    const point max_raw( std::max( lo_omt.x(), hi_omt.x() ), std::max( lo_omt.y(), hi_omt.y() ) );
    const point offset( margin, margin );
    const point lo = divide_xy_round_to_minus_infinity( min_raw - offset, atlas.step );
    const point hi = divide_xy_round_to_minus_infinity( max_raw + offset, atlas.step );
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

} // namespace north_america
