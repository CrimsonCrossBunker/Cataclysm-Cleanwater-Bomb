#include "domains/worldgen/north_america.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/systems/coordinates.h"

namespace north_america
{
namespace
{

constexpr int tile_metres = coords::map_squares_per( coords::scale::overmap_terrain );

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
              min_bound( first ), max_bound( first + point( ( width - 1 ) * step, ( height - 1 ) * step ) ) {}

        point min_point() const {
            return min_bound;
        }
        point max_point() const {
            return max_bound;
        }

        void paint( const detail::feature &polygon, terrain type ) {
            const auto [pmin, pmax] = detail::feature_bounds( polygon );
            if( pmax.x < min_bound.x || pmin.x > max_bound.x ||
                pmax.y < min_bound.y || pmin.y > max_bound.y ) {
                return;
            }
            int active_begin = height;
            int active_end = 0;
            for( int band = detail::edge_band_for_y( first.y );
                 band <= detail::edge_band_for_y( max_bound.y ); ++band ) {
                collect_band_crossings( polygon, band, active_begin, active_end );
            }
            for( int y = active_begin; y < active_end; ++y ) {
                auto &xs = crossings[y];
                if( xs.empty() ) {
                    continue;
                }
                std::sort( xs.begin(), xs.end() );
                for( std::size_t i = 1; i < xs.size(); i += 2 ) {
                    std::fill( tiles.begin() + y * width + column( xs[i - 1] ),
                               tiles.begin() + y * width + column( xs[i] ), type );
                }
                xs.clear();
            }
        }

        void paint_river( const detail::feature &river, bool chart ) {
            const int radius = std::max( 3 * tile_metres / 2, chart ? step / 2 : 0 );
            const auto [rmin, rmax] = detail::feature_bounds( river );
            if( rmax.x + radius < min_bound.x || rmin.x - radius > max_bound.x ||
                rmax.y + radius < min_bound.y || rmin.y - radius > max_bound.y ) {
                return;
            }
            const auto &line = detail::feature_paths( river ).front();
            for( std::size_t i = 1; i < line.size(); ++i ) {
                const point a = line[i - 1];
                const point b = line[i];
                if( std::max( a.x, b.x ) + radius < min_bound.x ||
                    std::min( a.x, b.x ) - radius > max_bound.x ||
                    std::max( a.y, b.y ) + radius < min_bound.y ||
                    std::min( a.y, b.y ) - radius > max_bound.y ) {
                    continue;
                }
                const point delta = b - a;
                const double dx = delta.x;
                const double dy = delta.y;
                const double len_sq = dx * dx + dy * dy;
                if( len_sq > 0 ) {
                    paint_river_segment( a, dx, dy, len_sq, radius );
                }
            }
        }

        std::vector<terrain> tiles;

    private:
        void collect_band_crossings( const detail::feature &polygon, int band,
                                     int &active_begin, int &active_end ) {
            const auto *edges = detail::feature_band_edges( polygon, band );
            if( edges == nullptr ) {
                return;
            }
            const int band_begin = row( band * 8192 );
            const int band_end = row( ( band + 1 ) * 8192 );
            for( const auto &[a, b] : *edges ) {
                const int begin = std::max( band_begin, row( std::min( a.y, b.y ) ) );
                const int end = std::min( band_end, row( std::max( a.y, b.y ) ) );
                if( begin < end ) {
                    active_begin = std::min( active_begin, begin );
                    active_end = std::max( active_end, end );
                }
                for( int y = begin; y < end; ++y ) {
                    const double t = static_cast<double>( first.y + y * step - a.y ) / ( b.y - a.y );
                    crossings[y].push_back( a.x + t * ( b.x - a.x ) );
                }
            }
        }

        void paint_river_segment( point a, double dx, double dy, double len_sq, int radius ) {
            const double b_x = a.x + dx;
            const double b_y = a.y + dy;
            const int x0 = column( std::min( static_cast<double>( a.x ), b_x ) - radius );
            const int x1 = column( std::max( static_cast<double>( a.x ), b_x ) + radius + 1 );
            const int y0 = row( std::min( static_cast<double>( a.y ), b_y ) - radius );
            const int y1 = row( std::max( static_cast<double>( a.y ), b_y ) + radius + 1 );
            if( x0 >= x1 || y0 >= y1 ) {
                return;
            }
            const double radius_sq = static_cast<double>( radius ) * radius;
            const double px_start = static_cast<double>( first.x ) + static_cast<double>( x0 ) * step - a.x;
            for( int y = y0; y < y1; ++y ) {
                const double py = static_cast<double>( first.y ) + static_cast<double>( y ) * step - a.y;
                const double py_dy = py * dy;
                terrain *const row_ptr = tiles.data() + static_cast<std::size_t>( y ) * width;
                double px = px_start;
                for( int x = x0; x < x1; ++x, px += step ) {
                    terrain &cell = row_ptr[x];
                    if( cell != terrain::land ) {
                        continue;
                    }
                    const double t = std::clamp( ( px * dx + py_dy ) / len_sq, 0.0, 1.0 );
                    const double ex = px - t * dx;
                    const double ey = py - t * dy;
                    if( ex * ex + ey * ey <= radius_sq ) {
                        cell = terrain::river;
                    }
                }
            }
        }

        int column( double x ) const {
            return std::clamp( static_cast<int>( std::ceil( ( x - first.x ) / step ) ), 0, width );
        }
        int row( int y ) const {
            return std::clamp( static_cast<int>( std::ceil(
                    ( y - static_cast<double>( first.y ) ) / step ) ), 0, height );
        }

        std::vector<std::vector<double>> crossings;
        int width;
        int height;
        int step;
        point first;
        point min_bound;
        point max_bound;
};

void horizontal_water_scan( const std::vector<terrain> &mask, int width, int height,
                            std::vector<int> &costs, std::vector<int> &source_x )
{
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
}

void vertical_water_column( int x, int width, int height, int infinity,
                            const std::vector<int> &costs, const std::vector<int> &source_x,
                            std::vector<int> &sites, std::vector<double> &borders,
                            std::vector<point> &result )
{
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
        return;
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

} // namespace

namespace detail
{
void paint_water_mask( point first_sample, int width, int height, int spacing,
                       std::vector<terrain> &tiles )
{
    water_grid grid_view( first_sample, width, height, spacing );
    const point river_padding( 3 * tile_metres / 2, 3 * tile_metres / 2 );
    detail::for_each_land_in( grid_view.min_point(), grid_view.max_point(),
    [&]( const feature & land ) {
        grid_view.paint( land, terrain::land );
        return true;
    } );
    detail::for_each_lake_in( grid_view.min_point(), grid_view.max_point(),
    [&]( const feature & lake ) {
        grid_view.paint( lake, terrain::lake );
        return true;
    } );
    detail::for_each_river_in( grid_view.min_point(), grid_view.max_point(), river_padding,
    [&]( const feature & river ) {
        grid_view.paint_river( river, false );
        return true;
    } );
    tiles = std::move( grid_view.tiles );
}

std::vector<point> nearest_water_cells( const std::vector<terrain> &mask, int width, int height )
{
    constexpr int infinity = 1000000000;
    std::vector<int> costs( width * height, infinity );
    std::vector<int> source_x( width * height, -1 );
    horizontal_water_scan( mask, width, height, costs, source_x );

    std::vector<point> result( width * height, point::north_west );
    std::vector<int> sites( height );
    std::vector<double> borders( height + 1 );
    for( int x = 0; x < width; ++x ) {
        vertical_water_column( x, width, height, infinity, costs, source_x, sites, borders, result );
    }
    return result;
}
} // namespace detail

bool suitable_for_highway_intersection( point_abs_om overmap )
{
    constexpr int samples = 9;
    constexpr int stride = OMAPX / samples;
    const point_abs_omt start = project_to<coords::omt>( overmap );
    const auto water = raster( start + point( stride / 2, stride / 2 ), samples, samples, stride );
    return std::count( water.begin(), water.end(), terrain::land ) > samples * samples / 2;
}

std::vector<terrain> raster( point_abs_omt origin, int width, int height, int stride, bool chart )
{
    water_grid grid_view( origin, width, height, stride );
    const int step = stride * tile_metres;
    const point river_padding( std::max( 3 * tile_metres / 2, chart ? step / 2 : 0 ),
                               std::max( 3 * tile_metres / 2, chart ? step / 2 : 0 ) );
    detail::for_each_land_in( grid_view.min_point(), grid_view.max_point(),
    [&]( const detail::feature & polygon ) {
        grid_view.paint( polygon, terrain::land );
        return true;
    } );
    detail::for_each_lake_in( grid_view.min_point(), grid_view.max_point(),
    [&]( const detail::feature & polygon ) {
        grid_view.paint( polygon, terrain::lake );
        return true;
    } );
    detail::for_each_river_in( grid_view.min_point(), grid_view.max_point(), river_padding,
    [&]( const detail::feature & river ) {
        grid_view.paint_river( river, chart );
        return true;
    } );
    return std::move( grid_view.tiles );
}

} // namespace north_america
