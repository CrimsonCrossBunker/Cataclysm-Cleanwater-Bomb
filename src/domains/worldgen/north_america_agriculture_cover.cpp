#include "domains/worldgen/north_america_agriculture_internal.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_ecology_internal.h"
#include "domains/worldgen/mapgen_functions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include "domains/items/item_stack.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "item.h"
#include "sim/world/world_runtime.h"

static const oter_str_id oter_hayfield_straight_east( "hayfield_straight_east" );
static const oter_str_id oter_hayfield_straight_north( "hayfield_straight_north" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_dirtmound( "t_dirtmound" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_grass_long( "t_grass_long" );
static const ter_str_id ter_t_grass_tall( "t_grass_tall" );

namespace north_america
{
namespace
{

bool crop_terrain( const oter_id &terrain )
{
    return terrain->get_travel_cost_type() == oter_travel_cost_type::crop_field ||
           terrain->get_type_id().str().compare( 0, 8, "hayfield" ) == 0;
}

bool clear_belt_cell( mapgendata &dat, const point_bub_ms &p, const point_abs_ms &absolute,
                      const detail::farm_style &style, bool horizontal_belt,
                      const weighted_int_list<ter_id> &trees,
                      const weighted_int_list<ter_id> &shrubs )
{
    const double across = horizontal_belt ? p.y() : p.x();
    const int along = horizontal_belt ? absolute.x() : absolute.y();
    const double first_row = 11.5 - ( style.belt_rows - 1 ) * 1.5;
    bool in_row = false;
    for( int row = 0; row < style.belt_rows; ++row ) {
        if( std::abs( across - first_row - row * 3 ) <= 0.6 &&
            modulo( along + row * 2, 4 ) == 0 ) {
            in_row = true;
        }
    }
    const bool entrance = modulo( along, 192 ) >= 72 && modulo( along, 192 ) < 96;
    if( in_row && !entrance ) {
        if( const ter_id *replacement = trees.pick( ccb::sim::random::bits( dat.m.world() ) ) ) {
            dat.m.ter_set( p, *replacement );
            return false;
        }
    }
    if( !entrance && std::abs( across - 11.5 ) < style.belt_rows * 1.5 + 1 &&
        modulo( along, 3 ) == 0 ) {
        if( const ter_id *replacement = shrubs.pick( ccb::sim::random::bits( dat.m.world() ) ) ) {
            dat.m.ter_set( p, *replacement );
            return false;
        }
    }
    return true;
}

std::array<oter_id, 4> world_cardinal_neighbors( const mapgendata &dat )
{
    const oter_id &terrain = dat.terrain_type();
    const int rotation = terrain->has_flag( oter_flags::ignore_rotation_for_adjacency ) ?
                         0 : terrain->get_rotation();
    return {
        dat.t_nesw[( 0 + 4 - rotation ) % 4],
        dat.t_nesw[( 1 + 4 - rotation ) % 4],
        dat.t_nesw[( 2 + 4 - rotation ) % 4],
        dat.t_nesw[( 3 + 4 - rotation ) % 4]
    };
}

bool should_convert_crop_tile_to_grass( const mapgendata &dat,
                                        const std::array<oter_id, 4> &world_neighbors,
                                        const point_abs_ms &absolute,
                                        const std::array<int, 4> &edge_distance,
                                        const std::array<bool, 4> &neighbors,
                                        const detail::farm_style &style, double variation,
                                        bool generated, bool contour_strips,
                                        double slope_mag )
{
    bool grass = false;
    for( int side = 0; side < 4; ++side ) {
        if( !neighbors[side] ) {
            const oter_id &adjacent = world_neighbors[side];
            const double width = adjacent->is_water() ? 8.0 : adjacent->is_road() ? 1.5 :
                                 std::clamp( 0.6 * style.margin + 0.5 * variation, 1.5, 4.5 );
            grass = grass || edge_distance[side] < width;
        }
    }
    if( generated ) {
        const detail::farm_plot plot = detail::farm_plot_at( style, absolute );
        const double omt_tiles = 2.0 * SEEX;
        // Keep internal parcel divides narrow (1-2 tiles across the seam) while leaving
        // slightly wider headlands on macro block borders for windbreaks and access lanes.
        const double internal_margin = 0.75 / omt_tiles;
        const double macro_margin = std::clamp( style.margin * 0.45, 1.0, 3.0 ) / omt_tiles;
        const bool on_internal_edge =
            std::min( plot.x, plot.width - plot.x ) < internal_margin ||
            std::min( plot.y, plot.height - plot.y ) < internal_margin;
        const bool on_macro_edge =
            ( plot.macro_w >= 12 &&
              std::min( plot.macro_x, plot.macro_w - plot.macro_x ) < macro_margin ) ||
            ( plot.macro_h >= 12 &&
              std::min( plot.macro_y, plot.macro_h - plot.macro_y ) < macro_margin );
        grass = grass || on_internal_edge || on_macro_edge;
        if( plot.pivot ) {
            const double dx = ( plot.x - plot.width / 2.0 ) / ( plot.width / 2.0 );
            const double dy = ( plot.y - plot.height / 2.0 ) / ( plot.height / 2.0 );
            grass = grass || dx * dx + dy * dy > 0.83;
        }
    }
    if( contour_strips ) {
        const double height = land_elevation( dat.m.world(), absolute ).value_or( 0 );
        const double interval = std::max( 1.5, slope_mag * std::max( 48, style.strip_width ) );
        const double phase = height - std::floor( height / interval ) * interval;
        grass = grass || phase < interval * 0.12;
    }
    return grass;
}

void clear_crop_tile_to_grass( mapgendata &dat, const point_bub_ms &p, bool planted )
{
    if( planted ) {
        dat.m.furn_set( p, furn_str_id::NULL_ID().id() );
        auto items = dat.m.i_at( p );
        for( auto it = items.begin(); it != items.end(); ) {
            it = it->is_seed() ? items.erase( it ) : std::next( it );
        }
    }
    dat.m.ter_set( p, ter_t_grass.id() );
}

void plant_perimeter_windbreak( mapgendata &dat, const point_bub_ms &p,
                              const std::array<int, 4> &edge_distance,
                              const detail::farm_style &style, const detail::farm_plot &plot_omt,
                              point_abs_omt field,
                              const weighted_int_list<ter_id> &trees,
                              const weighted_int_list<ter_id> &shrubs )
{
    static constexpr std::array<std::string_view, 4> side_names = {
        "north", "east", "south", "west"
    };
    const int width = std::min( 2, style.belt_rows );
    if( width <= 0 ) {
        return;
    }
    const double wb_prob = detail::windbreak_probability( field );
    for( int side = 0; side < 4; ++side ) {
        if( edge_distance[side] >= width ) {
            continue;
        }
        const bool on_macro =
            ( side == 0 && plot_omt.macro_y < 1.0 ) ||
            ( side == 1 && plot_omt.macro_w - plot_omt.macro_x <= 1.0 ) ||
            ( side == 2 && plot_omt.macro_h - plot_omt.macro_y <= 1.0 ) ||
            ( side == 3 && plot_omt.macro_x < 1.0 );
        if( !on_macro ) {
            continue;
        }
        const bool windward = std::any_of( style.windward.begin(), style.windward.end(),
        [&]( const std::string &w ) {
            return w == side_names[side];
        } );
        if( !windward ) {
            continue;
        }
        const int along = ( side == 0 || side == 2 ) ? p.x() : p.y();
        if( along >= 10 && along < 14 ) {
            continue;
        }
        const double macro_roll = detail::hash2d_unit( plot_omt.macro_key.x + side * 131,
                                               plot_omt.macro_key.y, 0x57494E44ULL );
        if( macro_roll >= wb_prob ) {
            continue;
        }
        const unsigned int roll = ccb::sim::random::bits( dat.m.world() );
        const ter_id *plant = nullptr;
        if( !trees.empty() && roll % 100 < 62 ) {
            plant = trees.pick( ccb::sim::random::bits( dat.m.world() ) );
        } else if( !shrubs.empty() && roll % 100 < 88 ) {
            plant = shrubs.pick( ccb::sim::random::bits( dat.m.world() ) );
        }
        dat.m.ter_set( p, plant != nullptr ? *plant : ter_t_grass.id() );
        if( dat.m.has_furn( p ) ) {
            dat.m.furn_set( p, furn_str_id::NULL_ID().id() );
        }
        return;
    }
}

void collect_farm_vegetation( point_abs_omt field, weighted_int_list<ter_id> &trees,
                              weighted_int_list<ter_id> &shrubs )
{
    if( const detail::ecology_profile *ecology = detail::ecology_profile_at( field ) ) {
        for( const detail::plant &species : ecology->plants ) {
            if( species.weight > 0 && species.terrain.is_valid() ) {
                ( species.shrub ? shrubs : trees ).add( species.terrain.id(), species.weight );
            }
        }
    }
}

} // namespace

void place_native_farm_cover( mapgendata &dat )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    if( !active( world ) || dat.zlevel() != 0 ) {
        return;
    }
    const oter_id terrain = dat.terrain_type();
    const bool crops = crop_terrain( terrain );
    const std::string &type = terrain->get_type_id().str();
    const bool belt = type == "special_forest_thick" || type == "special_forest_thick_isherwood";
    const bool forest = type == "forest" || type == "forest_thick" ||
                        type.compare( 0, 9, "na_biome_" ) == 0;
    const std::array<oter_id, 4> world_neighbors = world_cardinal_neighbors( dat );
    const std::array<bool, 4> neighbors = {
        crop_terrain( world_neighbors[0] ), crop_terrain( world_neighbors[1] ),
        crop_terrain( world_neighbors[2] ), crop_terrain( world_neighbors[3] )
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
    const detail::farm_style &style = detail::farm_style_at( field );
    const point_abs_ms origin = project_to<coords::ms>( field );
    const detail::farm_plot plot_omt = detail::farm_plot_at( style, origin + point( SEEX, SEEY ) );
    overmapbuffer *const omb = world != nullptr ? world->overmaps() : nullptr;
    const bool authored = omb != nullptr && omb->overmap_special_at( dat.pos() ).has_value() &&
                          !is_regionalizable_farm_field_type( type );
    const bool generated = crops && !authored &&
                           !is_detailed_crop_class( detailed_cropland_class_at( field ) );
    weighted_int_list<ter_id> trees;
    weighted_int_list<ter_id> shrubs;
    collect_farm_vegetation( field, trees, shrubs );
    const bool narrow_belt = horizontal_belt != vertical_belt;
    const double slope_x = road_edge_grade( world, field, field + point::east );
    const double slope_y = road_edge_grade( world, field, field + point::south );
    const double slope_mag = std::hypot( slope_x, slope_y );
    const bool contour_strips = style.contour && slope_mag > 0.025;
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            const point_bub_ms p( x, y );
            const point_abs_ms absolute = origin + point( x, y );
            const ter_id original = dat.m.ter( p );
            const ter_id canonical = canonical_soil( original );
            const bool tree = original->has_flag( ter_furn_flag::TFLAG_TREE ) ||
                              original->has_flag( ter_furn_flag::TFLAG_YOUNG ) ||
                              original->has_flag( ter_furn_flag::TFLAG_SHRUB );
            const bool planted = dat.m.furn( p )->has_flag( ter_furn_flag::TFLAG_PLANT );
            const bool earth = canonical == ter_t_dirt || canonical == ter_t_grass ||
                               canonical == ter_t_grass_long || canonical == ter_t_grass_tall ||
                               canonical == ter_t_dirtmound;
            if( ( crops && authored && !planted && canonical != ter_t_dirtmound ) ||
                ( !earth && !( tree && ( narrow_belt || forest ) ) ) ||
                ( dat.m.has_furn( p ) && !planted ) ) {
                continue;
            }
            const std::array<int, 4> edge_distance = { y, 2 * SEEX - 1 - x, 2 * SEEY - 1 - y, x };
            if( generated ) {
                plant_perimeter_windbreak( dat, p, edge_distance, style, plot_omt,
                                           field, trees, shrubs );
                if( dat.m.ter( p ) != original ) {
                    continue;
                }
            }
            const double variation = 1.5 * std::sin( absolute.x() / 19.0 ) *
                                     std::sin( absolute.y() / 23.0 );
            bool grass = false;
            if( narrow_belt ) {
                grass = clear_belt_cell( dat, p, absolute, style, horizontal_belt, trees, shrubs );
            } else if( forest ) {
                for( int side = 0; side < 4; ++side ) {
                    if( neighbors[side] && edge_distance[side] < 7 + variation && tree &&
                        detail::habitat_roll( point_abs_omt( absolute.raw() ), 0x65646765 ) >
                        edge_distance[side] / 8.0 ) {
                        grass = true;
                    }
                }
            } else if( crops ) {
                grass = should_convert_crop_tile_to_grass(
                            dat, world_neighbors, absolute, edge_distance, neighbors, style,
                            variation, generated, contour_strips, slope_mag );
            }
            if( grass ) {
                clear_crop_tile_to_grass( dat, p, planted );
            }
        }
    }
}

bool draw_regional_farm_field( mapgendata &dat )
{
    if( !active( dat.m.world() ) || dat.zlevel() != 0 ) {
        return false;
    }
    const std::string &type = dat.terrain_type()->get_type_id().str();
    if( !is_regionalizable_farm_field_type( type ) ||
        type == "farmland_straight" || type == "hayfield_straight" ) {
        return false;
    }
    const point_abs_omt field = dat.pos().xy();
    const point_abs_ms center = project_to<coords::ms>( field ) + point( SEEX, SEEY );
    const detail::farm_plot plot = detail::farm_plot_at( detail::farm_style_at( field ), center );
    const bool force_hay = type.rfind( "hayfield_", 0 ) == 0;
    const oter_str_id &target = force_hay
                                ? ( plot.horizontal_rows ? oter_hayfield_straight_east
                                    : oter_hayfield_straight_north )
                                : detail::row_crop_terrain( plot );
    if( !target.is_valid() ) {
        return false;
    }
    mapgendata regional_dat( dat, target.id() );
    return run_mapgen_func( target->get_mapgen_id(), regional_dat );
}

} // namespace north_america
