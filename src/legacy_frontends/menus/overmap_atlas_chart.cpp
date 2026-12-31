#include "legacy_frontends/menus/overmap_atlas_chart.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/map/coordinate_conversions.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/regional_climate.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

namespace
{

struct atlas_projected_point {
    double east = 0.0;
    double north = 0.0;
};

class atlas_utm
{
    public:
        explicit atlas_utm( int zone ) : meridian( 6.0 * zone - 183.0 ) {}

        std::optional<atlas_projected_point> project( regional_climate::coordinates geo ) const {
            const double delta = std::remainder( geo.longitude - meridian, 360.0 );
            if( geo.latitude < 0 || geo.latitude > 84 || std::abs( delta ) > 95 ) {
                return std::nullopt;
            }
            const double phi = geo.latitude * radians;
            const double lambda = delta * radians;
            const double tau = std::sinh( std::asinh( std::tan( phi ) ) -
                                          eccentricity * std::atanh( eccentricity * std::sin( phi ) ) );
            const double xi = std::atan2( tau, std::cos( lambda ) );
            const double eta = std::asinh( std::sin( lambda ) / std::hypot( tau, std::cos( lambda ) ) );
            if( std::abs( eta ) > 1.65 ) {
                return std::nullopt;
            }
            const atlas_projected_point correction = series( alpha, xi, eta );
            return atlas_projected_point{
                false_easting + scale * correction.east, scale *correction.north
            };
        }

        std::optional<regional_climate::coordinates> unproject( atlas_projected_point p ) const {
            const double xi = p.north / scale;
            const double eta = ( p.east - false_easting ) / scale;
            if( xi < 0 || xi > 1.65 || std::abs( eta ) > 1.65 ) {
                return std::nullopt;
            }
            const atlas_projected_point sphere = series( beta, xi, eta );
            const double cos_xi = std::cos( sphere.north );
            const double sinh_eta = std::sinh( sphere.east );
            const double lambda = std::atan2( sinh_eta, cos_xi ) / radians;
            const double psi = std::asinh( std::sin( sphere.north ) / std::hypot( sinh_eta, cos_xi ) );
            double phi = std::atan( std::sinh( psi ) );
            for( int i = 0; i < 5; ++i ) {
                phi = std::atan( std::sinh( psi + eccentricity *
                                            std::atanh( eccentricity * std::sin( phi ) ) ) );
            }
            const double lat = phi / radians;
            if( lat < 0 || lat > 84 || std::abs( lambda ) > 95 ) {
                return std::nullopt;
            }
            return regional_climate::coordinates{ lat, std::remainder( meridian + lambda, 360.0 ) };
        }

        static int zone_at( regional_climate::coordinates geo ) {
            return std::clamp( 1 + static_cast<int>( std::floor( ( geo.longitude + 180 ) / 6 ) ), 1, 60 );
        }

    private:
        // Fourth-order Kruger series on WGS84. Use one central meridian for the entire viewport.
        static constexpr double radians = 0.017453292519943295;
        static constexpr double flattening = 1.0 / 298.257223563;
        static constexpr double eccentricity = 0.0818191908426215;
        static constexpr double n = flattening / ( 2 - flattening );
        static constexpr double n2 = n * n;
        static constexpr double n3 = n2 * n;
        static constexpr double n4 = n2 * n2;
        static constexpr double false_easting = 500000;
        static constexpr double scale = 0.9996 * 6378137 / ( 1 + n ) * ( 1 + n2 / 4 + n4 / 64 );
        static constexpr std::array<double, 4> alpha = {
            n / 2 - 2 * n2 / 3 + 5 * n3 / 16 + 41 * n4 / 180,
            13 * n2 / 48 - 3 * n3 / 5 + 557 * n4 / 1440,
            61 * n3 / 240 - 103 * n4 / 140, 49561 * n4 / 161280
        };
        static constexpr std::array<double, 4> beta = {
            -( n / 2 - 2 * n2 / 3 + 37 * n3 / 96 - n4 / 360 ),
                -( n2 / 48 + n3 / 15 - 437 * n4 / 1440 ),
                -( 17 * n3 / 480 - 37 * n4 / 840 ), -4397 * n4 / 161280
            };
        double meridian;

        static atlas_projected_point series( const std::array<double, 4> &coeffs, double xi,
                                             double eta ) {
            atlas_projected_point result{ eta, xi };
            for( std::size_t i = 0; i < coeffs.size(); ++i ) {
                const double harmonic = 2.0 * ( i + 1 );
                result.north += coeffs[i] * std::sin( harmonic * xi ) * std::cosh( harmonic * eta );
                result.east += coeffs[i] * std::cos( harmonic * xi ) * std::sinh( harmonic * eta );
            }
            return result;
        }
};

struct atlas_chart_cell {
    std::optional<point_abs_ms> position;
    regional_climate::coordinates geo{};
    bool known = false;
    north_america::terrain surface = north_america::terrain::ocean;
    unsigned lanes = 0;
    bool railroad = false;
    std::optional<double> metres;
    char glyph = ' ';
    nc_color color = c_dark_gray;
};

struct chart_scale_bar {
    int columns = 0;
    std::string label;
    std::string per_column;
};

struct atlas_chart_view {
    regional_climate::coordinates start{};
    regional_climate::coordinates center{};
    int stride = 512;
    bool elevation = false;
    bool refresh = true;
    double cell_width = 0.0;
    double cell_height = 0.0;
    int zone = 1;
    std::vector<atlas_chart_cell> cells;
    std::string location;
    std::unordered_map<std::string_view, bool> discovered;
};

double atlas_cell_aspect()
{
#if defined(TILES)
    return static_cast<double>( std::max( 1, fontheight ) ) / std::max( 1, fontwidth );
#else
    return 2.0;
#endif
}

void color_atlas_cell( atlas_chart_cell &cell, bool elevation )
{
    using north_america::terrain;
    if( cell.surface != terrain::ocean ) {
        cell.glyph = '.';
    }
    if( !cell.known ) {
        return;
    }
    cell.color = c_green;
    if( cell.surface == terrain::lake || cell.surface == terrain::river ) {
        cell.glyph = '~';
        cell.color = c_light_blue;
    }
    if( elevation && cell.metres ) {
        const double metres = *cell.metres;
        if( metres < 0 ) {
            cell.glyph = ':';
            cell.color = c_cyan;
        } else if( metres < 250 ) {
            cell.glyph = '.';
            cell.color = c_light_green;
        } else if( metres < 1000 ) {
            cell.glyph = ';';
            cell.color = c_yellow;
        } else if( metres < 2500 ) {
            cell.glyph = '^';
            cell.color = c_brown;
        } else {
            cell.glyph = 'A';
            cell.color = c_white;
        }
    } else if( cell.lanes >= 4 ) {
        cell.glyph = '=';
        cell.color = c_yellow;
    } else if( cell.railroad ) {
        cell.glyph = '#';
        cell.color = c_light_red;
    } else if( cell.lanes > 0 ) {
        cell.glyph = '-';
        cell.color = c_light_gray;
    }
}

chart_scale_bar build_chart_scale_bar( double cell_width, int max_width )
{
    constexpr double metre_per_foot = 0.3048;
    constexpr double metre_per_mile = 1609.344;
    const bool metric = get_option<std::string>( "DISTANCE_UNITS" ) == "metric";
    const std::string per_column = metric ?
                                   ( cell_width >= 1000.0 ? string_format( _( "%.1f km/col" ), cell_width / 1000.0 ) :
                                     string_format( _( "%.0f m/col" ), cell_width ) ) :
                                   ( cell_width >= metre_per_mile * 0.5 ?
                                     string_format( _( "%.2f mi/col" ), cell_width / metre_per_mile ) :
                                     string_format( _( "%.0f ft/col" ), cell_width / metre_per_foot ) );

    struct stop_spec {
        double metres = 0.0;
        std::string label;
    };
    std::vector<stop_spec> stops;
    if( metric ) {
        for( const int m : {
                 100, 200, 500
             } ) {
            stops.push_back( { static_cast<double>( m ), string_format( _( "%d m" ), m ) } );
        }
        for( const int km : {
                 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000
             } ) {
            stops.push_back( { km * 1000.0, string_format( _( "%d km" ), km ) } );
        }
    } else {
        for( const int ft : {
                 500, 1000, 2000
             } ) {
            stops.push_back( { ft * metre_per_foot, string_format( _( "%d ft" ), ft ) } );
        }
        stops.push_back( { 0.5 * metre_per_mile, _( "0.5 mi" ) } );
        for( const int mi : {
                 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000
             } ) {
            stops.push_back( { mi * metre_per_mile, string_format( _( "%d mi" ), mi ) } );
        }
    }

    const int max_cols = std::clamp( max_width / 4, 8, 22 );
    const int min_cols = std::min( 6, max_cols );
    const int target_cols = std::clamp( max_width / 6, min_cols, max_cols );
    int best_cols = min_cols;
    std::string best_label = stops.front().label;
    double best_score = 1e9;
    for( const stop_spec &stop : stops ) {
        const int cols = static_cast<int>( std::lround( stop.metres / std::max( 1.0, cell_width ) ) );
        if( cols < min_cols || cols > max_cols ) {
            continue;
        }
        const double err = std::abs( cols * cell_width - stop.metres ) / stop.metres;
        const double score = err + 0.015 * std::abs( cols - target_cols );
        if( score < best_score ) {
            best_score = score;
            best_cols = cols;
            best_label = stop.label;
        }
    }
    return { best_cols, best_label, per_column };
}

bool is_jurisdiction_known( atlas_chart_view &view, std::string_view jurisdiction,
                            bool reveal_all )
{
    if( reveal_all || jurisdiction.empty() ) {
        return reveal_all;
    }
    auto [entry, inserted] = view.discovered.try_emplace( jurisdiction );
    if( inserted ) {
        entry->second = static_cast<bool>( get_avatar().maybe_get_value(
                                               north_america::chart_discovery_key( jurisdiction ) ) );
    }
    return entry->second;
}

std::optional<point> project_to_screen( const atlas_utm &projection,
                                        const atlas_projected_point &midpoint,
                                        const point &cursor, int width, int height,
                                        double cell_width, double cell_height,
                                        regional_climate::coordinates geo )
{
    const std::optional<atlas_projected_point> p = projection.project( geo );
    if( !p ) {
        return std::nullopt;
    }
    const point screen = cursor + point(
                             static_cast<int>( std::lround( ( p->east - midpoint.east ) / cell_width ) ),
                             -static_cast<int>( std::lround( ( p->north - midpoint.north ) / cell_height ) ) );
    if( screen.x < 0 || screen.x >= width || screen.y < 0 || screen.y >= height ) {
        return std::nullopt;
    }
    return screen;
}

void project_atlas_lines( std::vector<atlas_chart_cell> &cells, int width, int height,
                          const atlas_utm &projection, const atlas_projected_point &midpoint,
                          const point &cursor, double cell_width, double cell_height,
                          const point_abs_omt &origin, int source_width, int source_height,
                          int source_stride, int omt_metres,
                          const std::vector<north_america::terrain> &water,
                          const std::vector<unsigned> &roads,
                          const std::vector<unsigned char> &rails )
{
    for( int y = 0; y < source_height; ++y ) {
        for( int x = 0; x < source_width; ++x ) {
            const int index = y * source_width + x;
            if( !roads[index] && !rails[index] && water[index] != north_america::terrain::river ) {
                continue;
            }
            const point_abs_omt pos = origin + point( x, y ) * source_stride;
            const point_abs_ms sample = project_to<coords::ms>( pos ) +
                                        point( omt_metres / 2, omt_metres / 2 );
            const std::optional<point> target = project_to_screen(
                                                    projection, midpoint, cursor, width, height, cell_width, cell_height,
                                                    north_america::location( sample ) );
            if( !target ) {
                continue;
            }
            atlas_chart_cell &cell = cells[target->y * width + target->x];
            if( !cell.known ) {
                continue;
            }
            cell.lanes = std::max( cell.lanes, roads[index] );
            cell.railroad = cell.railroad || rails[index] != 0;
            if( water[index] == north_america::terrain::river ) {
                cell.surface = north_america::terrain::river;
            }
        }
    }
}

void overlay_atlas_cities( atlas_chart_view &view, const atlas_utm &projection,
                           const atlas_projected_point &midpoint, const point &cursor,
                           int width, int height, bool center_known, bool reveal_all )
{
    int center_population = -1;
    for( const north_america::place &city : north_america::cities() ) {
        if( view.stride >= 512 && city.population < 500000 ) {
            continue;
        }
        const point_abs_ms pos = project_to<coords::ms>( city.position );
        const std::optional<point> p = project_to_screen(
                                           projection, midpoint, cursor, width, height, view.cell_width, view.cell_height,
                                           north_america::location( pos ) );
        if( !p || !is_jurisdiction_known( view, north_america::jurisdiction_at( pos ), reveal_all ) ) {
            continue;
        }
        atlas_chart_cell &cell = view.cells[p->y * width + p->x];
        if( !cell.known ) {
            continue;
        }
        cell.glyph = 'o';
        cell.color = c_white;
        if( *p == cursor && center_known && city.population > center_population ) {
            view.location = city.name;
            center_population = city.population;
        }
    }
}

void refresh_atlas_cells( atlas_chart_view &view, const point &cursor, int width, int height,
                          bool reveal_all )
{
    constexpr int omt_metres = coords::map_squares_per( coords::scale::overmap_terrain );
    view.refresh = false;
    view.cells.assign( width * height, atlas_chart_cell{} );
    view.cell_width = static_cast<double>( view.stride ) * omt_metres;
    view.cell_height = view.cell_width * atlas_cell_aspect();
    view.zone = view.stride >= 1024 && atlas_utm( 14 ).project( view.center ) ? 14 :
                atlas_utm::zone_at( view.center );
    const atlas_utm projection( view.zone );
    const std::optional<atlas_projected_point> midpoint = projection.project( view.center );
    const point_abs_ms center_pos = north_america::position_at( view.center );
    const std::string_view code = north_america::jurisdiction_at( center_pos );
    const bool center_known = is_jurisdiction_known( view, code, reveal_all );
    view.location = center_known ? std::string( code ) :
                    _( "Read a regional road map to reveal details." );
    if( !midpoint ) {
        return;
    }
    point min_omt = project_to<coords::omt>( center_pos ).raw();
    point max_omt = min_omt;
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const std::optional<regional_climate::coordinates> geo = projection.unproject( {
                midpoint->east + ( x - cursor.x ) * view.cell_width,
                midpoint->north - ( y - cursor.y ) * view.cell_height
            } );
            if( !geo ) {
                continue;
            }
            const point_abs_ms pos = north_america::position_at( *geo );
            const point omt = project_to<coords::omt>( pos ).raw();
            atlas_chart_cell &cell = view.cells[y * width + x];
            cell.position = pos;
            cell.geo = *geo;
            cell.known = is_jurisdiction_known( view, north_america::jurisdiction_at( pos ), reveal_all );
            min_omt.x = std::min( min_omt.x, omt.x );
            min_omt.y = std::min( min_omt.y, omt.y );
            max_omt.x = std::max( max_omt.x, omt.x );
            max_omt.y = std::max( max_omt.y, omt.y );
        }
    }
    const point extent = max_omt - min_omt;
    const int source_stride = std::max( { 1, view.stride / 2, std::max( extent.x, extent.y ) / 512 + 1 } );
    const point_abs_omt origin( min_omt );
    const point rounding( source_stride / 2, source_stride / 2 );
    const int source_width = extent.x / source_stride + 3;
    const int source_height = extent.y / source_stride + 3;
    const std::vector<north_america::terrain> water = north_america::raster(
                origin, source_width, source_height, source_stride, true );
    const std::vector<unsigned> roads = view.elevation ? std::vector<unsigned>() :
                                        north_america::chart_roads( &g->runtime(), origin, source_width, source_height, source_stride );
    const std::vector<unsigned char> rails = view.elevation ? std::vector<unsigned char>() :
            north_america::chart_railroads( origin, source_width, source_height, source_stride );
    for( atlas_chart_cell &cell : view.cells ) {
        if( !cell.position ) {
            continue;
        }
        const point source = ( ( project_to<coords::omt>( *cell.position ) - origin ).raw() +
                               rounding ) / source_stride;
        const int index = source.y * source_width + source.x;
        cell.surface = water[index];
        if( view.elevation && cell.known && cell.surface == north_america::terrain::land ) {
            cell.metres = north_america::land_elevation( &g->runtime(), cell.geo );
        }
    }
    // Project thin lines forward as well, so pixel resampling does not break them up.
    if( !view.elevation ) {
        project_atlas_lines( view.cells, width, height, projection, *midpoint, cursor,
                             view.cell_width, view.cell_height, origin, source_width,
                             source_height, source_stride, omt_metres, water, roads, rails );
    }
    for( atlas_chart_cell &cell : view.cells ) {
        color_atlas_cell( cell, view.elevation );
    }
    if( !view.elevation ) {
        overlay_atlas_cities( view, projection, *midpoint, cursor, width, height, center_known,
                              reveal_all );
    } else if( const std::optional<double> metres = view.cells[cursor.y * width + cursor.x].metres ) {
        view.location = string_format( _( "%s  %.0f m" ), view.location, *metres );
    }
}

void draw_atlas_chart_screen( const catacurses::window &chart, const atlas_chart_view &view,
                              const input_context &controls, const point &cursor,
                              int width, int height )
{
    const bool overview = view.stride >= 1024 && view.zone == 14;
    const std::string title = view.elevation ? _( "North America elevation" ) :
                              _( "North America transport" );
    mvwprintz( chart, point::zero, c_white,
               overview ? _( "%s / Extended UTM %dN" ) : _( "%s / UTM %dN" ),
               title, view.zone );
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const atlas_chart_cell &cell = view.cells[y * width + x];
            mvwputch( chart, point( x, y + 1 ), cell.color, cell.glyph );
        }
    }
    mvwputch( chart, cursor + point::south, c_white, '+' );
    const chart_scale_bar scale = build_chart_scale_bar( view.cell_width, width );
    int draw_x = 0;
    if( scale.columns >= 4 && width >= scale.columns + utf8_width( scale.label ) + 4 ) {
        const int mid = scale.columns / 2;
        mvwputch( chart, point( draw_x, height + 1 ), c_white, '|' );
        for( int col = 1; col < scale.columns; ++col ) {
            const char glyph = col == mid ? '+' : ( col < mid ? '=' : '-' );
            const nc_color col_color = col == mid ? c_white : ( col < mid ? c_yellow : c_light_gray );
            mvwputch( chart, point( draw_x + col, height + 1 ), col_color, glyph );
        }
        mvwputch( chart, point( draw_x + scale.columns, height + 1 ), c_white, '|' );
        draw_x += scale.columns + 2;
        mvwprintz( chart, point( draw_x, height + 1 ), c_white, "%s", scale.label );
        draw_x += utf8_width( scale.label ) + 2;
    }
    if( draw_x < width ) {
        const std::string footer = string_format( _( "(%s)  %s" ), scale.per_column, view.location );
        mvwprintz( chart, point( draw_x, height + 1 ), c_light_gray, "%s",
                   trim_by_length( footer, std::max( 0, width - draw_x ) ) );
    }
    mvwprintz( chart, point( 0, height + 2 ), c_light_gray,
               view.elevation ? _( ": <0  . 0+  ; 250+  ^ 1000+  A 2500+ m  [%s] Overmap" ) :
               _( "= Highway  # Rail  - Road  ~ Water  o City  [%s] Elevation" ),
               controls.get_desc( "NORTH_AMERICA_ATLAS" ) );
}

void pan_atlas_chart( atlas_chart_view &view, const tripoint_rel_omt &direction )
{
    const atlas_utm projection( view.zone );
    const std::optional<atlas_projected_point> pos = projection.project( view.center );
    if( !pos ) {
        return;
    }
    const std::optional<regional_climate::coordinates> next = projection.unproject( {
        pos->east + direction.x() * view.cell_width * 3,
        pos->north - direction.y() * view.cell_height * 3
    } );
    if( !next ) {
        return;
    }
    const point omt = project_to<coords::omt>( north_america::position_at( *next ) ).raw();
    if( std::abs( omt.x ) <= 450000 && std::abs( omt.y ) <= 450000 ) {
        view.center = *next;
    }
}

} // namespace

namespace overmap_ui
{

void show_north_america_chart( point_abs_omt initial_center, bool reveal_all )
{
    input_context controls( "OVERMAP" );
    for( const char *act : {
             "zoom_in", "zoom_out", "CENTER", "NORTH_AMERICA_ATLAS", "QUIT", "HELP_KEYBINDINGS"
         } ) {
        controls.register_action( act );
    }
    controls.register_directions();

    atlas_chart_view view;
    view.start = north_america::location( project_to<coords::ms>( initial_center ) );
    view.center = view.start;
    view.zone = atlas_utm::zone_at( view.center );

    catacurses::window chart;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & adaptor ) {
        chart = catacurses::newwin( TERMY, TERMX, point::zero );
        adaptor.position_from_window( chart );
        view.refresh = true;
    } );
    ui.mark_resize();

    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( chart );
        const int width = getmaxx( chart );
        const int height = getmaxy( chart ) - 3;
        if( width < 1 || height < 1 ) {
            wnoutrefresh( chart );
            return;
        }
        const point cursor( width / 2, height / 2 );
        if( view.refresh ) {
            refresh_atlas_cells( view, cursor, width, height, reveal_all );
        }
        draw_atlas_chart_screen( chart, view, controls, cursor, width, height );
        wnoutrefresh( chart );
    } );

    while( true ) {
        ui.invalidate_ui();
        ui_manager::redraw();
        const std::string action = controls.handle_input();
        if( action == "QUIT" || ( action == "NORTH_AMERICA_ATLAS" && view.elevation ) ) {
            return;
        }
        if( action == "NORTH_AMERICA_ATLAS" ) {
            view.elevation = true;
        } else if( const std::optional<tripoint_rel_omt> direction = controls.get_direction_rel_omt(
                       action ) ) {
            pan_atlas_chart( view, *direction );
        } else if( action == "zoom_in" ) {
            view.stride = std::max( 8, view.stride / 2 );
        } else if( action == "zoom_out" ) {
            view.stride = std::min( 8192, view.stride * 2 );
        } else if( action == "CENTER" ) {
            view.center = view.start;
        } else {
            continue;
        }
        view.refresh = true;
    }
}

} // namespace overmap_ui
