#include "cata_catch.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/cata_scope_helpers.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mapgendata.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_structures.h"
#include "overmap_test_helpers.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/worldgen/regional_climate.h"
#include "domains/map/tinymap.h"
#include "domains/systems/type_id.h"

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_atlas_road_bridge( "atlas_road_bridge" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_shelter( "shelter" );
static const oter_type_str_id oter_type_shelter_roof( "shelter_roof" );
static const oter_type_str_id oter_type_shelter_under( "shelter_under" );

static const overmap_special_id
overmap_special_house_regional_cape_cod( "house_regional_cape_cod" );

static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock( "t_rock" );
static const ter_str_id ter_t_water_moving_dp( "t_water_moving_dp" );

TEST_CASE( "atlas_elevation_distinguishes_sea_level_from_local_storeys", "[north_america]" )
{
    const auto boston = north_america::dem_elevation( regional_climate::coordinates{ 42.47, -71.2894 } );
    const auto denver = north_america::dem_elevation( regional_climate::coordinates{ 39.74, -104.99 } );
    const auto mexico = north_america::dem_elevation( regional_climate::coordinates{ 19.43, -99.13 } );
    REQUIRE( boston );
    REQUIRE( denver );
    REQUIRE( mexico );
    CHECK( *boston < 100.0 );
    CHECK( *denver > 1500.0 );
    CHECK( *mexico > 2100.0 );

    const tripoint_abs_ms ground( 0, 0, 0 );
    const double elevation = north_america::altitude_at( &g->runtime(), ground );
    CHECK( north_america::altitude_at( &g->runtime(), tripoint_abs_ms( ground.xy(), -3 ) ) ==
           Approx( elevation - 12.0 ) );
    CHECK( north_america::altitude_at( &g->runtime(), tripoint_abs_ms( ground.xy(), 2 ) ) ==
           Approx( elevation + 8.0 ) );
    CHECK( north_america::temperature_delta_at_height( *denver, *denver ) == 0 );
    CHECK( north_america::temperature_delta_at_height( *denver + 1000, *denver ) ==
           Approx( -6.5 ) );
    CHECK( north_america::pressure_ratio_at_height( *mexico ) < 0.8 );
    CHECK( north_america::grade_move_multiplier( 0.03 ) == 1 );
    CHECK( north_america::grade_move_multiplier( 0.30 ) >
           north_america::grade_move_multiplier( -0.30 ) );
}

TEST_CASE( "atlas_elevation_navigation_extends_past_the_structural_layers", "[north_america]" )
{
    const point_abs_omt city_site = point_abs_omt::zero;
    const double ground = north_america::altitude_at( &g->runtime(),
                          tripoint_abs_omt( city_site, 0 ) );
    const auto underground = north_america::overmap_at_altitude( &g->runtime(), city_site,
                             ground - 97.0 );
    const auto in_air = north_america::overmap_at_altitude( &g->runtime(), city_site, ground + 97.0 );
    REQUIRE( underground );
    REQUIRE( in_air );
    CHECK( underground->z() == -24 );
    CHECK( in_air->z() == 24 );
    CHECK( north_america::altitude_at( &g->runtime(), *underground ) == Approx( ground - 96.0 ) );
    CHECK( north_america::minimum_overmap_z( &g->runtime(), city_site ) < -OVERMAP_DEPTH );
    CHECK( north_america::maximum_overmap_z( &g->runtime(), city_site ) > OVERMAP_HEIGHT );
    CHECK_FALSE( north_america::overmap_at_altitude( &g->runtime(), city_site,
                 north_america::altitude_limit_m + 1 ) );
}

TEST_CASE( "atlas_extended_map_window_loads_original_rock_and_air", "[north_america][worldgen]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    g->sim_world().north_america_world = true;
    smallmap sample( &g->runtime() );
    map &window = *sample.cast_to_map();
    const point_abs_sm site( 9876, 23456 );
    const point_bub_ms middle( SEEX, SEEY );

    window.load( tripoint_abs_sm( site, -30 ), false, false );
    REQUIRE( window.inbounds_z( -30 ) );
    CHECK( window.ter( tripoint_bub_ms( middle, -30 ) ) == ter_t_rock.id() );
    CHECK( !window.inbounds_z( 0 ) );
    REQUIRE( window.ensure_z_in_window( tripoint_bub_ms( middle, -41 ) ) );
    CHECK( window.get_abs_sub().z() == -30 );
    CHECK( window.ter( tripoint_bub_ms( middle, -41 ) ) == ter_t_rock.id() );

    window.load( tripoint_abs_sm( site, 30 ), false, false );
    REQUIRE( window.inbounds_z( 30 ) );
    CHECK( window.ter( tripoint_bub_ms( middle, window.min_z() ) ) == ter_t_open_air.id() );
    CHECK( window.ter( tripoint_bub_ms( middle, 30 ) ) == ter_t_open_air.id() );
    CHECK( !window.inbounds_z( -30 ) );
    REQUIRE( window.ensure_z_in_window( tripoint_bub_ms( middle, 41 ) ) );
    CHECK( window.get_abs_sub().z() == 30 );
    CHECK( window.ter( tripoint_bub_ms( middle, 41 ) ) == ter_t_open_air.id() );
    CHECK( window.ter( tripoint_bub_ms( middle, window.min_z() ) ) == ter_t_open_air.id() );
}

TEST_CASE( "atlas_diagonal_slopes_have_visible_relief", "[north_america]" )
{
    CHECK( north_america::surface_relief_shade( point::zero ) == 0 );
    CHECK( north_america::surface_relief_shade( point( 25, -25 ) ) != 0 );
    CHECK( north_america::surface_relief_shade( point( -25, 25 ) ) != 0 );
    CHECK( north_america::surface_relief_shade( point( 25, 25 ) ) >
           north_america::surface_relief_shade( point( -25, -25 ) ) );
}

TEST_CASE( "atlas_george_washington_bridge_crosses_the_water_overmap_seam", "[north_america]" )
{
    const point_abs_omt left( -9361, 7354 );
    constexpr int span = 20;
    const point_abs_omt origin = left - point( 0, span / 2 );
    const auto water = north_america::raster( origin, 2, span );
    const auto west = north_america::road_network( &g->runtime(), origin, 1, span, false );
    const auto east = north_america::road_network( &g->runtime(), origin + point::east, 1, span,
                      false );
    bool crosses = false;
    for( int i = 0; i < span; ++i ) {
        if( west[i].lanes >= 8 && east[i].lanes >= 8 &&
            water[i * 2] != north_america::terrain::land &&
            water[i * 2 + 1] != north_america::terrain::land &&
            om_lines::has_segment( west[i].mapped_connections, om_direction::type::east ) &&
            om_lines::has_segment( east[i].mapped_connections, om_direction::type::west ) ) {
            crosses = true;
        }
    }
    CHECK( crosses );
}

TEST_CASE( "atlas_curved_bridge_deck_is_generated_above_water", "[north_america][worldgen]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    g->sim_world().north_america_world = true;
    const point_abs_omt crossing( -9361, 7361 );
    const std::unique_ptr<overmap> om = std::make_unique<overmap>(
                                            overmap_buffer, project_to<coords::om>( crossing ) );
    REQUIRE( overmap_test_helper::generate_atlas_streets_and_buildings( *om ) );

    const tripoint_om_omt local( project_remain<coords::om>( crossing ).remainder, 0 );
    const std::size_t ew_links = om_lines::set_segment(
                                     om_lines::set_segment( 0, om_direction::type::east ),
                                     om_direction::type::west );
    CHECK( om->ter( local )->get_type_id() == oter_type_bridge );
    CHECK( om->ter( local + tripoint::above ) ==
           oter_type_atlas_raised_bridge_deck->get_linear( ew_links ) );

    // Also exercise curved raised bridge deck generation above water deterministically.
    const auto curve_om = std::make_unique<overmap>( overmap_buffer, point_abs_om( 200, 200 ) );
    std::vector<north_america::terrain> coast(
        ( OMAPX + 2 ) * ( OMAPY + 2 ), north_america::terrain::land );
    const auto set_water = [&coast]( int x, int y ) {
        coast[( y + 1 ) * ( OMAPX + 2 ) + x + 1] = north_america::terrain::river;
    };
    set_water( 40, 40 );
    std::vector<north_america::road_cell> network( OMAPX * OMAPY );
    const std::size_t ne_links = om_lines::set_segment(
                                     om_lines::set_segment( 0, om_direction::type::north ),
                                     om_direction::type::east );
    auto &corner_cell = network[40 * OMAPX + 40];
    corner_cell.lanes = 6;
    corner_cell.connections = corner_cell.mapped_connections = corner_cell.mapped_wide_connections =
                                  ne_links;
    overmap_test_helper::place_atlas_roads_on_coast( *curve_om, network, coast );
    CHECK( curve_om->ter( tripoint_om_omt( 40, 40, 0 ) )->get_type_id() == oter_type_bridge );
    CHECK( curve_om->ter( tripoint_om_omt( 40, 40, 1 ) ) ==
           oter_type_atlas_raised_bridge_deck->get_linear( ne_links ) );
}

TEST_CASE( "atlas_start_clearance_measures_from_the_city_edge", "[north_america][worldgen]" )
{
    const point_abs_om winnipeg = project_to<coords::om>( point_abs_omt( -76078, -46705 ) );
    const int district_width = north_america::urban_district_size();
    std::optional<point_abs_omt> city_edge;
    for( const point_abs_om &om : closest_points_first( winnipeg, 2 ) ) {
        for( const north_america::urban_district &district : north_america::urban_districts_in( om ) ) {
            const point_abs_omt east = district.center + point( district_width - district_width / 2, 0 );
            if( !north_america::in_urban_footprint( east ) ) {
                city_edge = east - point::east;
                break;
            }
        }
        if( city_edge ) {
            break;
        }
    }
    REQUIRE( city_edge );
    const point_abs_omt just_outside = *city_edge + point::east;
    CHECK_FALSE( north_america::in_urban_footprint( just_outside ) );
    CHECK( north_america::in_urban_footprint( just_outside, 11 ) );
    const point_abs_omt beyond_buffer = *city_edge + point::east * 12;
    CHECK_FALSE( north_america::in_urban_footprint( beyond_buffer, 11 ) );
}

TEST_CASE( "outskirts_shelter_can_be_added_beyond_the_existing_city", "[north_america][worldgen]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    g->sim_world().north_america_world = false;
    const auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om( 200, 200 ) );
    const point_om_omt town( OMAPX / 2, OMAPY / 2 );
    om->cities.emplace_back( "Start test", town, 6 );
    const oter_id field( "field" );
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            om->ter_set( tripoint_om_omt( x, y, 0 ), field );
        }
    }

    const tripoint_om_omt shelter = om->place_outskirts_shelter();
    REQUIRE_FALSE( shelter.is_invalid() );
    CHECK( square_dist( town.raw(), shelter.xy().raw() ) >= 18 );
    CHECK( om->is_far_from_city( shelter ) );
    CHECK( om->ter( shelter )->get_type_id() == oter_type_shelter );
    CHECK( om->ter( shelter + tripoint::below )->get_type_id() == oter_type_shelter_under );
    CHECK( om->ter( shelter + tripoint::above )->get_type_id() == oter_type_shelter_roof );
}

TEST_CASE( "atlas_city_development_tapers_and_rounds_the_fringe", "[north_america]" )
{
    const point_abs_omt center( -76080, -46704 );
    const int radius = north_america::urban_district_size() / 2;
    // North, east and northeast border open country.
    const north_america::urban_district fringe{ center, 0, 0b00010011 };
    const int near_edge = north_america::urban_density( fringe, center + point( 0, 5 - radius ) );
    const int inner_fringe = north_america::urban_density( fringe, center + point( 0, 13 - radius ) );
    CHECK( north_america::urban_density( fringe, center ) == 100 );
    CHECK( near_edge < inner_fringe );
    CHECK( inner_fringe < 100 );
    CHECK( north_america::urban_density( fringe, center + point( radius - 3, 5 - radius ) ) <
           near_edge );
}

TEST_CASE( "atlas_curving_bridge_has_one_continuous_deck", "[north_america][worldgen]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    g->sim_world().north_america_world = true;
    clear_map();
    map &here = get_map();
    const mapgendata base( here, mapgendata::dummy_settings );
    const std::size_t links = om_lines::set_segment(
                                  om_lines::set_segment( 0, om_direction::type::north ), om_direction::type::east );
    mapgendata corner( base, oter_type_atlas_road_bridge->get_linear( links ) );
    REQUIRE( north_america::draw_mapped_road( corner ) );

    for( int i = 0; i < SEEX; ++i ) {
        CHECK( here.ter( tripoint_bub_ms( SEEX, i, 0 ) ) != ter_t_water_moving_dp.id() );
        CHECK( here.ter( tripoint_bub_ms( SEEX + i, SEEY, 0 ) ) != ter_t_water_moving_dp.id() );
    }
    CHECK( here.ter( tripoint_bub_ms( SEEX, 2 * SEEY - 1, 0 ) ) == ter_t_water_moving_dp.id() );
    CHECK( here.ter( tripoint_bub_ms( 0, SEEY, 0 ) ) == ter_t_water_moving_dp.id() );
}

TEST_CASE( "atlas_highways_reserve_multiple_overmap_columns", "[north_america][worldgen]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    g->sim_world().north_america_world = true;
    const point_abs_omt corridor_site( -28800, -6450 );
    const point_abs_om location = project_to<coords::om>( corridor_site );
    const point_abs_omt origin = project_to<coords::omt>( location );
    const auto om = std::make_unique<overmap>( overmap_buffer, location );
    REQUIRE( overmap_test_helper::generate_atlas_streets_and_buildings( *om ) );

    const std::vector<unsigned char> footprint = north_america::wide_highway_footprint(
                &g->runtime(), origin, OMAPX, OMAPY, true, false );
    const oter_id hw_flank_ns = north_america::wide_highway_flank( true );
    const oter_id hw_flank_ew = north_america::wide_highway_flank( false );
    REQUIRE( hw_flank_ns );
    REQUIRE( hw_flank_ew );

    int max_footprint_span = 0;
    int max_ter_span = 0;
    for( int y = 0; y < OMAPY; ++y ) {
        for( int x = 0; x < OMAPX; ++x ) {
            const unsigned char cell = footprint[y * OMAPX + x];
            if( cell < 12 ) {
                continue;
            }
            const bool vertical = ( cell % 2 ) != 0;
            const point across = vertical ? point::east : point::south;
            int fp_span = 1;
            int ter_span = 1;
            const oter_id target_flank = vertical ? hw_flank_ns : hw_flank_ew;
            const auto is_corridor_ter = [&]( const tripoint_om_omt & p ) {
                if( !overmap::inbounds( p ) ) {
                    return false;
                }
                const oter_id &t = om->ter( p );
                return t == target_flank || t->is_road() || t->get_type_id() == oter_type_bridge;
            };
            if( is_corridor_ter( tripoint_om_omt( x, y, 0 ) ) ) {
                for( const int dir : {
                         -1, 1
                         } ) {
                    for( int step = 1; step <= north_america::max_road_flanks * 2; ++step ) {
                        const point q = point( x, y ) + across * ( dir * step );
                        if( q.x < 0 || q.y < 0 || q.x >= OMAPX || q.y >= OMAPY ||
                            footprint[q.y * OMAPX + q.x] < 8 ) {
                            break;
                        }
                        ++fp_span;
                        if( is_corridor_ter( tripoint_om_omt( q.x, q.y, 0 ) ) ) {
                            ++ter_span;
                        }
                    }
                }
                max_footprint_span = std::max( max_footprint_span, fp_span );
                max_ter_span = std::max( max_ter_span, ter_span );
            }
        }
    }
    CHECK( max_footprint_span >= 3 );
    CHECK( max_ter_span >= 3 );
}

TEST_CASE( "atlas_city_building_can_be_placed_at_an_overmap_edge",
           "[north_america][worldgen]" )
{
    const auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    const tripoint_om_omt edge( 0, OMAPY / 2, 0 );
    const overmap_special_id &house = overmap_special_house_regional_cape_cod;
    const city town( "" );
    const om_direction::type facing = om_direction::type::north;
    REQUIRE( house.is_valid() );
    om->ter_set( edge, oter_id( "field" ) );

    CHECK_FALSE( om->can_place_special( *house, edge, facing, false ) );
    REQUIRE( om->can_place_special( *house, edge, facing, false, 0 ) );
    const auto occupied = om->place_special( *house, edge, facing, town, false, false, 0 );
    CHECK( occupied.size() == 2 );
    CHECK( om->ter( edge ) == oter_id( "house_regional_cape_cod_north" ) );
    CHECK( om->ter( edge + tripoint::above ) == oter_id( "house_regional_cape_cod_roof_north" ) );
}

TEST_CASE( "atlas_overmap_overlay_queries_handle_layers_without_stored_metadata",
           "[north_america][worldgen]" )
{
    const auto om = std::make_unique<overmap>( overmap_buffer, point_abs_om::zero );
    const tripoint_om_omt marked( OMAPX / 2, OMAPY / 2, 0 );
    om->add_note( marked, "Danger" );
    om->mark_note_dangerous( marked, 1, true );
    REQUIRE( om->is_marked_dangerous( marked ) );
    for( const int z : {
             -OVERMAP_DEPTH - 1, OVERMAP_HEIGHT + 1
             } ) {
        const tripoint_om_omt outside( marked.xy(), z );
        CAPTURE( z );
        CHECK_FALSE( om->is_marked_dangerous( outside ) );
        CHECK( om->find_notes( z, "" ).empty() );
        CHECK( om->find_extras( z, "" ).empty() );
        CHECK_FALSE( om->get_omt_summary( outside ) );
    }
}

TEST_CASE( "atlas_shifted_z_window_guards_caches_and_invalidates_draw_revision",
           "[north_america][worldgen]" )
{
    const restore_on_out_of_scope saved_mode( g->sim_world().north_america_world );
    g->sim_world().north_america_world = true;
    smallmap sample( &g->runtime() );
    map &window = *sample.cast_to_map();
    const point_abs_sm site( 9876, 23456 );
    const point_bub_ms middle( SEEX, SEEY );

    window.load( tripoint_abs_sm( site, 0 ), false, false );
    REQUIRE( window.z_origin() == 0 );
    const uint64_t rev_initial = window.draw_cache_revision();

    REQUIRE( window.ensure_z_in_window( tripoint_bub_ms( middle, OVERMAP_HEIGHT + 1 ) ) );
    CHECK( window.z_origin() > 0 );
    CHECK( window.inbounds_z( OVERMAP_HEIGHT + 1 ) );
    CHECK_FALSE( window.inbounds_z( -OVERMAP_DEPTH ) );
    CHECK( window.draw_cache_revision() != rev_initial );
    CHECK( window.get_cache_lazy( -OVERMAP_DEPTH ) == nullptr );
    CHECK( window.get_cache_lazy( window.max_z() + 1 ) == nullptr );
    CHECK( &window.get_cache_ref( -OVERMAP_DEPTH ) ==
           &window.get_cache_ref( window.max_z() + 1 ) );
    window.update_visibility_cache( -OVERMAP_DEPTH );

    const uint64_t rev_upper = window.draw_cache_revision();
    REQUIRE( window.ensure_z_in_window( tripoint_bub_ms( middle, -OVERMAP_DEPTH - 1 ) ) );
    CHECK( window.z_origin() < 0 );
    CHECK( window.inbounds_z( -OVERMAP_DEPTH - 1 ) );
    CHECK_FALSE( window.inbounds_z( OVERMAP_HEIGHT ) );
    CHECK( window.draw_cache_revision() != rev_upper );
    CHECK( window.get_cache_lazy( OVERMAP_HEIGHT ) == nullptr );
    CHECK( &window.get_cache_ref( OVERMAP_HEIGHT ) ==
           &window.get_cache_ref( window.min_z() - 1 ) );
    window.update_visibility_cache( OVERMAP_HEIGHT );
}
