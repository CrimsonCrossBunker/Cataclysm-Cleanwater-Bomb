#include "domains/worldgen/overmap_internal.h"

#include <cstdlib>

#include "domains/game/world_ops.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_speculative_prefetch.h"
#include "sim/world/world_runtime.h"
static const mongroup_id GROUP_SUBWAY_CITY( "GROUP_SUBWAY_CITY" );

static const oter_str_id oter_empty_rock( "empty_rock" );
static const oter_str_id oter_field( "field" );
static const oter_str_id oter_forest( "forest" );
static const oter_str_id oter_forest_thick( "forest_thick" );
static const oter_str_id oter_forest_water( "forest_water" );
static const oter_str_id oter_sewer_end_north( "sewer_end_north" );
static const oter_str_id oter_sewer_isolated( "sewer_isolated" );
static const oter_str_id oter_sewer_sub_station( "sewer_sub_station" );
static const oter_str_id oter_solid_earth( "solid_earth" );
static const oter_str_id oter_subway_end_north( "subway_end_north" );
static const oter_str_id oter_subway_isolated( "subway_isolated" );
static const oter_str_id oter_underground_sub_station( "underground_sub_station" );

static const oter_type_str_id oter_type_atlas_raised_bridge_deck( "atlas_raised_bridge_deck" );
static const oter_type_str_id oter_type_bridge( "bridge" );
static const oter_type_str_id oter_type_bridge_road( "bridge_road" );
static const oter_type_str_id oter_type_microlab_sub_connector( "microlab_sub_connector" );
static const oter_type_str_id oter_type_railroad( "railroad" );
static const oter_type_str_id oter_type_railroad_bridge( "railroad_bridge" );
static const oter_type_str_id oter_type_road_nesw_manhole( "road_nesw_manhole" );
static const oter_type_str_id oter_type_sewer_connector( "sewer_connector" );
static const oter_type_str_id oter_type_sub_station( "sub_station" );

#define dbg(x) DebugLog((x),D_MAP_GEN) << __FILE__ << ":" << __LINE__ << ": "

namespace
{
std::uint64_t mix_worldgen_seed( const std::uint64_t world_seed, const point_abs_om &loc ) noexcept
{
    std::uint64_t h = world_seed ^ 0x9E3779B97F4A7C15ULL;
    h ^= static_cast<std::uint64_t>( static_cast<std::uint32_t>( loc.x() ) ) *
         0xBF58476D1CE4E5B9ULL;
    h ^= static_cast<std::uint64_t>( static_cast<std::uint32_t>( loc.y() ) ) *
         0x94D049BB133111EBULL;
    h = ( h ^ ( h >> 30 ) ) * 0xBF58476D1CE4E5B9ULL;
    h = ( h ^ ( h >> 27 ) ) * 0x94D049BB133111EBULL;
    return h ^ ( h >> 31 );
}

class ScopedOvermapGenContext
{
    public:
        ScopedOvermapGenContext( overmap_gen_scratch **slot, const ccb::sim::WorldRuntime *wr,
                                 const point_abs_om &loc, bool atlas,
                                 const std::unordered_map<tripoint_om_omt, overmap_special_id> &existing,
                                 const std::unordered_set<tripoint_om_omt> &existing_safe )
            : slot_( slot ), prev_scratch_( *slot ) {
            for( const auto &kv : existing ) {
                scratch_.placed_special_ids.insert( kv.second );
            }
            scratch_.placed_specials_valid = true;
            scratch_.rebuild_safe_worldgen( existing_safe );
            *slot_ = &scratch_;
            if( !atlas ) {
                return;
            }
            const std::uint64_t world_seed = wr != nullptr ? ccb::domains::game::get_seed(
                                                 *wr ) : rng_get_first_seed();
            const std::uint64_t mixed = mix_worldgen_seed( world_seed, loc );
            om_rng_.emplace( static_cast<unsigned int>( mixed ^ ( mixed >> 32 ) ) );
            rng_guard_.emplace( *om_rng_ );
        }
        ~ScopedOvermapGenContext() {
            *slot_ = prev_scratch_;
        }
        ScopedOvermapGenContext( const ScopedOvermapGenContext & ) = delete;
        ScopedOvermapGenContext &operator=( const ScopedOvermapGenContext & ) = delete;

    private:
        overmap_gen_scratch scratch_;
        overmap_gen_scratch **slot_ = nullptr;
        overmap_gen_scratch *prev_scratch_ = nullptr;
        std::optional<cata_default_random_engine> om_rng_;
        std::optional<ccb::sim::random::ScopedEngineOverride> rng_guard_;
};
} // namespace

void overmap::load_pregenerated_overmap_if_configured()
{
    const oter_id omt_outside_defined_omap = static_cast<oter_id>
            ( options_manager::get_option<std::string>( world() != nullptr ? world()->options() : nullptr,
                    "OUTSIDE_DEFINED_OMAP_OMT" ) );
    const std::string overmap_pregenerated_path =
        options_manager::get_option<std::string>( world() != nullptr ? world()->options() : nullptr,
                "OVERMAP_PREGENERATED_PATH" );
    if( overmap_pregenerated_path.empty() ) {
        return;
    }
    // HACK: For some reason gz files are automatically unpacked and renamed during Android build process
#if defined(__ANDROID__)
    static const std::string fname = "%s/overmap_%d_%d.omap";
#else
    static const std::string fname = "%s/overmap_%d_%d.omap.gz";
#endif
    const cata_path fpath = PATH_INFO::moddir() / string_format( fname,
                            overmap_pregenerated_path, pos().x(), pos().y() );
    dbg( D_INFO ) << "trying" << fpath;
    if( !read_from_file_optional_json( fpath, [this, &fpath]( const JsonValue & jv ) {
    unserialize_omap( jv, fpath );
    } ) ) {
        dbg( D_INFO ) << "failed" << fpath;
        int z = 0;
        for( int j = 0; j < OMAPY; j++ ) {
            // NOLINTNEXTLINE(modernize-loop-convert)
            for( int i = 0; i < OMAPX; i++ ) {
                set_passable( project_combine( loc, tripoint_om_omt( i, j, z ) ),
                              omt_outside_defined_omap->get_type_id()->default_map_data );
                layer[z + OVERMAP_DEPTH].terrain[i][j] = omt_outside_defined_omap;
            }
        }
    }
}

void overmap::finalize_generated_layers_and_spawns( bool atlas )
{
    // Always need at least one sublevel, but how many more
    int z = -1;
    bool requires_sub = false;
    do {
        requires_sub = generate_sub( z );
    } while( requires_sub && ( --z >= -OVERMAP_DEPTH ) );

    // Always need at least one overlevel, but how many more
    z = 1;
    bool requires_over = false;
    do {
        requires_over = generate_over( z );
    } while( requires_over && ( ++z <= OVERMAP_HEIGHT ) );

    if( atlas ) {
        const point_abs_omt origin = global_base_point();
        for( int y = 0; y < OMAPY; ++y ) {
            for( int x = 0; x < OMAPX; ++x ) {
                const tripoint_om_omt p( x, y, 0 );
                if( is_atlas_road_reserved( p ) ) {
                    continue;
                }
                const oter_id original = ter( p );
                const auto special_it = overmap_special_placements.find( p );
                if( special_it != overmap_special_placements.end() ) {
                    bool release_special = false;
                    const oter_id replaced = north_america::regional_rural_farm_terrain(
                                                 world(), origin + p.xy().raw(), original,
                                                 special_it->second, release_special );
                    if( replaced != original ) {
                        ter_set( p, replaced );
                    }
                    if( release_special ) {
                        release_special_tile( p );
                    }
                    continue;
                }
                const oter_id habitat = north_america::wilderness_terrain( origin + p.xy().raw(), original,
                                        world() );
                if( habitat != original ) {
                    ter_set( p, habitat );
                }
            }
        }
        if( settings->place_roads ) {
            place_atlas_field_access();
        }
    }
    release_orphaned_special_metadata();

    // Place the monsters, now that the terrain is laid out
    place_mongroups();
    place_radios();
}

void overmap::generate( const std::vector<const overmap *> &neighbor_overmaps,
                        overmap_special_batch &enabled_specials )
{
    dbg( D_INFO ) << "overmap::generate start…";
    invalidate_save_caches();
    atlas_road_reservations.clear();
    load_pregenerated_overmap_if_configured();

    const bool atlas = north_america::active( world() );
    const ScopedOvermapGenContext gen_ctx( &gen_scratch_, world(), loc, atlas,
                                           overmap_special_placements, safe_at_worldgen );

    std::vector<north_america::terrain> atlas_water;
    const bool atlas_transport = settings->place_roads || settings->overmap_highway;
    if( atlas && !place_north_american_water( atlas_water ) ) {
        // A single crossing can span multiple overmaps with no dry tiles.
        if( atlas_transport ) {
            place_atlas_roads( north_america::road_network(
                                   world(), global_base_point(), OMAPX, OMAPY, false ), atlas_water );
        }
        place_atlas_railroads( atlas_water );
        generate_over( 1 );
        return;
    }
    std::vector<Highway_path> highway_paths;
    if( !atlas ) {
        calculate_urbanity();
        calculate_forestosity();
    }
    if( settings->neighbor_connections ) {
        populate_connections_out_from_neighbors( neighbor_overmaps );
    }
    if( !atlas && settings->overmap_river ) {
        place_rivers( neighbor_overmaps );
    }
    if( !atlas && settings->overmap_lake ) {
        place_lakes( neighbor_overmaps );
    }
    if( !atlas && settings->overmap_ocean ) {
        place_oceans( neighbor_overmaps );
    }
    if( settings->overmap_forest ) {
        place_forests();
    }
    if( settings->overmap_forest && settings->place_swamps ) {
        place_swamps();
    }
    if( !atlas && settings->overmap_ravine ) {
        place_ravines();
    }
    if( !atlas && settings->overmap_river ) {
        // Polish rivers now so highways get the correct predecessors rather than river_center
        polish_river( neighbor_overmaps );
    }
    if( settings->overmap_highway && !atlas ) {
        highway_paths = place_highways( neighbor_overmaps );
    }
    const std::vector<north_america::road_cell> atlas_streets = atlas &&
            ( atlas_transport || settings->city_spec ) ?
            north_america::road_network( world(), global_base_point(), OMAPX, OMAPY ) :
            std::vector<north_america::road_cell> {};
    if( !atlas_streets.empty() ) {
        if( atlas_transport ) {
            atlas_road_reservations = north_america::mapped_road_footprint( global_base_point(),
                                      OMAPX, OMAPY, settings->place_roads ? 0 : 4 );
        }
        if( settings->city_spec && settings->get_settings_city().city_size > 0 ) {
            place_atlas_campuses( atlas_streets, atlas_water );
        }
        place_atlas_roads( atlas_streets, atlas_water );
    }
    place_atlas_railroads( atlas_water );
    if( settings->city_spec ) {
        place_cities();
    }
    if( settings->overmap_highway && !atlas ) {
        place_highway_interchanges( highway_paths );
    }
    if( settings->city_spec ) {
        build_cities();
    }
    if( settings->forest_trail ) {
        place_forest_trails();
    }
    if( settings->place_railroads_before_roads ) {
        if( !atlas && settings->place_railroads ) {
            place_railroads( neighbor_overmaps );
        }
        if( settings->place_roads ) {
            place_roads( neighbor_overmaps, atlas_streets );
        }
    } else {
        if( settings->place_roads ) {
            place_roads( neighbor_overmaps, atlas_streets );
        }
        if( !atlas && settings->place_railroads ) {
            place_railroads( neighbor_overmaps );
        }
    }
    if( settings->place_specials ) {
        place_specials( enabled_specials );
    }
    if( settings->overmap_highway && !atlas ) {
        finalize_highways( highway_paths );
    }
    if( settings->forest_trail ) {
        place_forest_trailheads();
    }
    reconcile_road_links( atlas_streets.empty() ? nullptr : &atlas_streets );
    if( atlas && settings->city_spec ) {
        // Give scenario and mission sites first choice of the space between streets.
        const overmap_connection &local_road = *settings->overmap_connection.intra_city_road_connection;
        build_atlas_neighborhoods( local_road, atlas_streets );
        flood_fill_city_tiles();
    }
    if( settings->overmap_river ) {
        polish_river( neighbor_overmaps ); // Polish again for placed specials
    }

    finalize_generated_layers_and_spawns( atlas );
    dbg( D_INFO ) << "overmap::generate done";
}

bool overmap::generate_sub( const int z )
{
    cata_assert( z < 0 );

    //TODO: This forces every sub level to generate, otherwise this function doesn't get called for anything below -2 currently.
    bool requires_sub = true;
    std::vector<point_om_omt> subway_points;
    std::vector<point_om_omt> sewer_points;

    std::vector<city> ant_points;
    std::vector<city> goo_points;

    const oter_id default_z = settings->default_oter[OVERMAP_DEPTH + z].id();
    const oter_id default_above = settings->default_oter[OVERMAP_DEPTH + z + 1].id();
    const oter_id default_ground = settings->default_oter[OVERMAP_DEPTH].id();
    const bool check_sub_station = ( z == -1 || z == -2 );
    const bool fast_skip =
        default_z->get_type_id() != oter_type_sewer_connector &&
        default_z->get_type_id() != oter_type_microlab_sub_connector &&
        default_above->get_type_id() != oter_type_road_nesw_manhole &&
        ( !check_sub_station || default_ground->get_type_id() != oter_type_sub_station );

    for( int i = 0; i < OMAPX; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            tripoint_om_omt p( i, j, z );
            const oter_id oter_id_here = ter_unsafe( p );
            const oter_id oter_above = ter_unsafe( p + tripoint::above );
            const oter_id oter_ground = ter_unsafe( tripoint_om_omt( p.xy(), 0 ) );
            if( fast_skip && oter_id_here == default_z && oter_above == default_above &&
                ( !check_sub_station || oter_ground == default_ground ) ) {
                continue;
            }
            const oter_t &oter_here = *oter_id_here;

            if( oter_here.get_type_id() == oter_type_sewer_connector ) {
                om_direction::type rotation = oter_here.get_dir();
                ter_set( p, oter_sewer_end_north.id()->get_rotated( rotation ) );
                sewer_points.emplace_back( p.xy() );
            }

            if( oter_here.get_type_id() == oter_type_microlab_sub_connector ) {
                om_direction::type rotation = oter_here.get_dir();
                ter_set( p, oter_subway_end_north.id()->get_rotated( rotation ) );
                subway_points.emplace_back( p.xy() );
            }

            if( oter_ground->get_type_id() == oter_type_sub_station ) {
                if( z == -1 ) {
                    ter_set( p, oter_sewer_sub_station.id() );
                    requires_sub = true;
                    continue;
                } else if( z == -2 ) {
                    ter_set( p, oter_subway_isolated.id() );
                    subway_points.emplace_back( i, j - 1 );
                    subway_points.emplace_back( i, j );
                    subway_points.emplace_back( i, j + 1 );
                    continue;
                }
            }

            if( oter_above->get_type_id() == oter_type_road_nesw_manhole ) {
                ter_set( p, oter_sewer_isolated.id() );
                sewer_points.emplace_back( p.xy() );
            }
        }
    }
    const overmap_connection_id &overmap_connection_sewer_tunnel =
        settings->overmap_connection.sewer_connection;
    connect_closest_points( sewer_points, z, *overmap_connection_sewer_tunnel );

    const overmap_connection_id &overmap_connection_subway_tunnel =
        settings->overmap_connection.subway_connection;
    connect_closest_points( subway_points, z, *overmap_connection_subway_tunnel );

    for( auto &i : subway_points ) {
        if( ( ter( tripoint_om_omt( i, z + 2 ) )->get_type_id() == oter_type_sub_station ) ) {
            ter_set( tripoint_om_omt( i, z ), oter_underground_sub_station.id() );
        }
    }

    for( city &i : cities ) {
        tripoint_om_omt omt_pos( i.pos, z );
        tripoint_om_sm sm_pos = project_to<coords::sm>( omt_pos );
        tripoint_abs_sm abs_pos = project_combine( pos(), sm_pos );
        // Normal subways are present at z == -2, but filtering for the terrain would be much nicer
        if( z == -2 ) {
            spawn_mon_group( mongroup( GROUP_SUBWAY_CITY, abs_pos, i.size * i.size * 2 ),
                             i.size * 2 );
        }
    }

    return requires_sub;
}

bool overmap::generate_over( const int z )
{
    bool requires_over = false;
    std::vector<point_om_omt> bridge_points;
    std::vector<point_om_omt> railroad_bridge_points;

    // These are so common that it's worth checking first as int.
    const oter_id id_empty_rock = oter_empty_rock.id();
    const oter_id id_forest = oter_forest.id();
    const oter_id id_field = oter_field.id();
    const oter_id id_forest_thick = oter_forest_thick.id();
    const oter_id id_forest_water = oter_forest_water.id();
    const oter_id id_solid_earth = oter_solid_earth.id();

    if( z == 1 ) {
        for( int i = 0; i < OMAPX; i++ ) {
            for( int j = 0; j < OMAPY; j++ ) {
                tripoint_om_omt p( i, j, z );
                const oter_id oter_below = ter( p + tripoint::below );

                // implicitly skip skip_below oter_ids
                if( oter_below == id_empty_rock || oter_below == id_field ||
                    oter_below == id_forest || oter_below == id_forest_thick ||
                    oter_below == id_forest_water || oter_below == id_solid_earth ) {
                    continue;
                }
                const oter_id oter_ground = ter( tripoint_om_omt( p.xy(), 0 ) );

                if( oter_ground->get_type_id() == oter_type_bridge ) {
                    if( north_america::active( world() ) &&
                        ( ter( p )->get_type_id() == oter_type_bridge_road ||
                          ter( p )->get_type_id() == oter_type_atlas_raised_bridge_deck ) ) {
                        continue;
                    }
                    ter_set( p, oter_id( "bridge_road" + oter_get_rotation_string( oter_ground ) ) );
                    bridge_points.push_back( p.xy() );
                    tripoint_om_omt support_point = p + tripoint::below;
                    int support_z = 0;
                    // place the rest of the support columns
                    while( ter( support_point ) -> is_water() && --support_z >= -OVERMAP_DEPTH ) {
                        ter_set( support_point, oter_id( "bridge" + oter_get_rotation_string( oter_ground ) ) );
                        support_point += tripoint::below;
                    }
                }
                if( oter_ground->get_type_id() == oter_type_railroad_bridge ) {
                    ter_set( p, oter_id( "railroad_bridge_overpass" + oter_get_rotation_string( oter_ground ) ) );
                    railroad_bridge_points.push_back( p.xy() );
                    tripoint_om_omt support_point = p + tripoint::below;
                    int support_z = 0;
                    while( ter( support_point )->is_water() && --support_z >= -OVERMAP_DEPTH ) {
                        ter_set( support_point,
                                 oter_id( "railroad_bridge" + oter_get_rotation_string( oter_ground ) ) );
                        support_point += tripoint::below;
                    }
                }
            }
        }
    }

    generate_bridgeheads( bridge_points, oter_type_bridge,
                          "bridgehead_ground", "bridgehead_ramp" );
    generate_bridgeheads( railroad_bridge_points, oter_type_railroad_bridge,
                          "railroad_bridgehead_ground", "railroad_bridgehead_ramp" );

    return requires_over;
}

void overmap::generate_bridgeheads( const std::vector<point_om_omt> &bridge_points,
                                    const oter_type_str_id bridge_type,
                                    const std::string &bridgehead_ground,
                                    const std::string &bridgehead_ramp )
{
    const bool is_rail_atlas = bridge_type == oter_type_railroad_bridge &&
                               north_america::active( world() );
    const std::vector<std::size_t> rail_halo = is_rail_atlas
            ? north_america::rail_network( global_base_point() - point::south_east,
                                           OMAPX + 2, OMAPY + 2 )
            : std::vector<std::size_t> {};
    const auto nbr_bridge = [&]( const point_om_omt & bp, const om_direction::type dir,
    const bool expect_ns, const bool strict_axis ) {
        const tripoint_om_omt nbr = tripoint_om_omt( bp, 0 ) + om_direction::displace( dir );
        if( !overmap::inbounds( nbr ) ) {
            if( is_rail_atlas ) {
                const int idx = ( nbr.y() + 1 ) * ( OMAPX + 2 ) + ( nbr.x() + 1 );
                return om_lines::has_segment( rail_halo[idx], om_direction::opposite( dir ) );
            }
            const oter_id self_ter = ter( tripoint_om_omt( bp, 0 ) );
            return ( oter_get_rotation( self_ter ) % 2 == 0 ) == expect_ns;
        }
        const oter_id nt = ter( nbr );
        return nt->get_type_id() == bridge_type &&
               ( !strict_axis || ( oter_get_rotation( nt ) % 2 == 0 ) == expect_ns );
    };
    std::vector<std::pair<point_om_omt, std::string>> bridgehead_points;
    for( const point_om_omt &bp : bridge_points ) {
        const bool is_bridge_north = nbr_bridge( bp, om_direction::type::north, true, !is_rail_atlas );
        const bool is_bridge_south = nbr_bridge( bp, om_direction::type::south, true, !is_rail_atlas );
        const bool is_bridge_east = nbr_bridge( bp, om_direction::type::east, false, !is_rail_atlas );
        const bool is_bridge_west = nbr_bridge( bp, om_direction::type::west, false, !is_rail_atlas );
        if( is_rail_atlas && !is_bridge_north && !is_bridge_south &&
            !is_bridge_east && !is_bridge_west ) {
            const bool ns = oter_get_rotation( ter( tripoint_om_omt( bp, 0 ) ) ) % 2 == 0;
            const om_direction::type d0 = ns ? om_direction::type::north : om_direction::type::west;
            const om_direction::type d1 = om_direction::opposite( d0 );
            const tripoint_om_omt p0 = tripoint_om_omt( bp, 0 ) + om_direction::displace( d0 );
            const tripoint_om_omt p1 = tripoint_om_omt( bp, 0 ) + om_direction::displace( d1 );
            if( overmap::inbounds( p0 ) && !overmap_special_placements.count( p0 ) &&
                ter( p0 )->get_type_id() == oter_type_railroad ) {
                bridgehead_points.emplace_back( p0.xy(), ns ? "_north" : "_west" );
            }
            if( overmap::inbounds( p1 ) && !overmap_special_placements.count( p1 ) &&
                ter( p1 )->get_type_id() == oter_type_railroad ) {
                bridgehead_points.emplace_back( p1.xy(), ns ? "_south" : "_east" );
            }
            continue;
        }
        if( ( is_bridge_north ^ is_bridge_south ) != ( is_bridge_east ^ is_bridge_west ) ) {
            const char *ramp_facing = is_bridge_north ? "_south" :
                                      ( is_bridge_south ? "_north" :
                                        ( is_bridge_east ? "_west" : "_east" ) );
            bridgehead_points.emplace_back( bp, ramp_facing );
        }
    }
    for( const std::pair<point_om_omt, std::string> &bhp : bridgehead_points ) {
        tripoint_om_omt p( bhp.first, 0 );
        ter_set( p, oter_id( bridgehead_ground + bhp.second ) );
        ter_set( p + tripoint::above, oter_id( bridgehead_ramp + bhp.second ) );
    }
}

void overmap::populate_connections_out_from_neighbors( const std::vector<const overmap *>
        &neighbor_overmaps )
{
    const auto populate_for_side =
        [&]( const std::map<string_id<overmap_connection>, std::vector<tripoint_om_omt>> *conn_out,
             const std::function<bool( const tripoint_om_omt & )> &should_include,
    const std::function<tripoint_om_omt( const tripoint_om_omt & )> &build_point ) {
        if( conn_out == nullptr ) {
            return;
        }
        for( const auto &kv : *conn_out ) {
            std::vector<tripoint_om_omt> &out = connections_out[kv.first];
            for( const tripoint_om_omt &p : kv.second ) {
                if( should_include( p ) ) {
                    out.push_back( build_point( p ) );
                }
            }
        }
    };
    using conn_map_ptr =
        const std::map<string_id<overmap_connection>, std::vector<tripoint_om_omt>> *;
    const auto side_connections = [&]( const om_direction::type dir ) -> conn_map_ptr {
        const std::size_t idx = static_cast<std::size_t>( dir );
        if( spec_ctx_ != nullptr )
        {
            return ( spec_ctx_->neighbor_mask & static_cast<std::uint8_t>( 1U << idx ) ) != 0 ?
            &spec_ctx_->neighbor_connections_out[idx] : nullptr;
        }
        return neighbor_overmaps[idx] != nullptr ? &neighbor_overmaps[idx]->connections_out : nullptr;
    };

    populate_for_side( side_connections( om_direction::type::north ), [](
    const tripoint_om_omt & p ) {
        return p.y() == OMAPY - 1;
    }, []( const tripoint_om_omt & p ) {
        return tripoint_om_omt( p.x(), 0, p.z() );
    } );
    populate_for_side( side_connections( om_direction::type::west ), [](
    const tripoint_om_omt & p ) {
        return p.x() == OMAPX - 1;
    }, []( const tripoint_om_omt & p ) {
        return tripoint_om_omt( 0, p.y(), p.z() );
    } );
    populate_for_side( side_connections( om_direction::type::south ), [](
    const tripoint_om_omt & p ) {
        return p.y() == 0;
    }, []( const tripoint_om_omt & p ) {
        return tripoint_om_omt( p.x(), OMAPY - 1, p.z() );
    } );
    populate_for_side( side_connections( om_direction::type::east ), [](
    const tripoint_om_omt & p ) {
        return p.x() == 0;
    }, []( const tripoint_om_omt & p ) {
        return tripoint_om_omt( OMAPX - 1, p.y(), p.z() );
    } );
}

std::vector<tripoint_om_omt> overmap::get_neighbor_border( const point_rel_om &direction, int z,
        int distance_corner )
{
    const int OMAPX_edge = OMAPX - 1;
    const int OMAPY_edge = OMAPY - 1;

    tripoint_om_omt edges( direction.x() >= 0 ? 0 : OMAPX_edge, direction.y() >= 0 ? 0 : OMAPY_edge,
                           0 );
    bool iterx = direction.x() == 0;
    int corner_upper = iterx ? OMAPX_edge - distance_corner : OMAPY_edge - distance_corner;

    return iterx ?
           line_to( tripoint_om_omt( distance_corner, edges.y(), 0 ), tripoint_om_omt( corner_upper, edges.y(),
                    z ) ) :
           line_to( tripoint_om_omt( edges.x(), distance_corner, 0 ), tripoint_om_omt( edges.x(), corner_upper,
                    z ) );
}

std::vector<tripoint_om_omt> overmap::get_border( const point_rel_om &direction, int z,
        int distance_corner )
{
    point_rel_om flip_direction( -direction.x(), -direction.y() );
    return get_neighbor_border( flip_direction, z, distance_corner );
}

std::vector<tripoint_om_omt> overmap::get_border( const om_direction::type direction, int z,
        int distance_corner )
{
    return get_border( point_rel_om( four_adjacent_offsets[static_cast<int>( direction )] ), z,
                       distance_corner );
}

void overmap::calculate_forestosity()
{
    if( !settings->overmap_forest ) {
        forest_size_adjust = 0;
        forestosity = 0;
        return;
    }
    const region_settings_forest &settings_forest = settings->get_settings_forest();
    float northern_forest_increase = settings_forest.forest_increase[static_cast<int>
                                     ( om_direction::type::north )];
    float eastern_forest_increase = settings_forest.forest_increase[static_cast<int>
                                    ( om_direction::type::east )];
    float western_forest_increase = settings_forest.forest_increase[static_cast<int>
                                    ( om_direction::type::west )];
    float southern_forest_increase = settings_forest.forest_increase[static_cast<int>
                                     ( om_direction::type::south )];
    const point_abs_om this_om = pos();
    if( western_forest_increase != 0 && this_om.x() < 0 ) {
        forest_size_adjust -= this_om.x() * western_forest_increase;
    }
    if( northern_forest_increase != 0 && this_om.y() < 0 ) {
        forest_size_adjust -= this_om.y() * northern_forest_increase;
    }
    if( eastern_forest_increase != 0 && this_om.x() > 0 ) {
        forest_size_adjust += this_om.x() * eastern_forest_increase;
    }
    if( southern_forest_increase != 0 && this_om.y() > 0 ) {
        forest_size_adjust += this_om.y() * southern_forest_increase;
    }
    forestosity = forest_size_adjust * 25.0f;
    //debugmsg( "forestosity = %1.2f at OM %i, %i", forestosity, this_om.x(), this_om.y() );
    // make sure forest size never totally overwhelms the map
    forest_size_adjust = std::min<float>( forest_size_adjust,
                                          settings_forest.max_forest - settings_forest.noise_threshold_forest );
}

void overmap::calculate_urbanity()
{
    int op_city_size = settings->get_settings_city().city_size;
    if( op_city_size <= 0 ) {
        return;
    }
    int northern_urban_increase = settings->urban_increase[static_cast<int>
                                  ( om_direction::type::north )];
    int eastern_urban_increase = settings->urban_increase[static_cast<int>( om_direction::type::east )];
    int western_urban_increase = settings->urban_increase[static_cast<int>( om_direction::type::west )];
    int southern_urban_increase = settings->urban_increase[static_cast<int>
                                  ( om_direction::type::south )];
    if( northern_urban_increase == 0 && eastern_urban_increase == 0 && western_urban_increase == 0 &&
        southern_urban_increase == 0 ) {
        return;
    }
    float urbanity_adj = 0.0f;

    const point_abs_om this_om = pos();
    if( northern_urban_increase != 0 && this_om.y() < 0 ) {
        urbanity_adj -= this_om.y() * northern_urban_increase / 10.0f;
        // add some falloff to the sides, keeping cities larger but breaking up the megacity a bit.
        // Doesn't apply if we expect megacity in those directions as well.
        if( this_om.x() < 0 && western_urban_increase == 0 ) {
            urbanity_adj /=  std::max( this_om.x() / -2.0f, 1.0f );
        }
        if( this_om.x() > 0 && eastern_urban_increase == 0 ) {
            urbanity_adj /=  std::max( this_om.x() / 2.0f, 1.0f );
        }
    }
    if( eastern_urban_increase != 0 && this_om.x() > 0 ) {
        urbanity_adj += this_om.x() * eastern_urban_increase / 10.0f;
        if( this_om.y() < 0 && northern_urban_increase == 0 ) {
            urbanity_adj /=  std::max( this_om.y() / -2.0f, 1.0f );
        }
        if( this_om.y() > 0 && southern_urban_increase == 0 ) {
            urbanity_adj /= std::max( this_om.y() / 2.0f, 1.0f );
        }
    }
    if( western_urban_increase != 0 && this_om.x() < 0 ) {
        urbanity_adj -= this_om.x() * western_urban_increase / 10.0f;
        if( this_om.y() < 0 && northern_urban_increase == 0 ) {
            urbanity_adj /=  std::max( this_om.y() / -2.0f, 1.0f );
        }
        if( this_om.y() > 0 && southern_urban_increase == 0 ) {
            urbanity_adj /=  std::max( this_om.y() / 2.0f, 1.0f );
        }
    }
    if( southern_urban_increase != 0 && this_om.y() > 0 ) {
        urbanity_adj += this_om.y() * southern_urban_increase / 10.0f;
        if( this_om.x() < 0 && western_urban_increase == 0 ) {
            urbanity_adj /=  std::max( this_om.x() / -2.0f, 1.0f );
        }
        if( this_om.x() > 0 && eastern_urban_increase == 0 ) {
            urbanity_adj /=  std::max( this_om.x() / 2.0f, 1.0f );
        }
    }
    urbanity = static_cast<int>( urbanity_adj );
    //debugmsg( "urbanity = %i at OM %i, %i", urbanity, this_om.x(), this_om.y() );
}

void overmap::polish_river( const std::vector<const overmap *> &neighbor_overmaps )
{
    for( int x = 0; x < OMAPX; x++ ) {
        for( int y = 0; y < OMAPY; y++ ) {
            build_river_shores( neighbor_overmaps, { x, y, 0 } );
        }
    }
}

void overmap::place_radios()
{
    auto strength = [this]() {
        return ccb::sim::random::range( world(), RADIO_MIN_STRENGTH, RADIO_MAX_STRENGTH );
    };
    std::string message;
    for( int i = 0; i < OMAPX; i++ ) {
        for( int j = 0; j < OMAPY; j++ ) {
            tripoint_om_omt pos_omt( i, j, 0 );
            point_om_sm pos_sm = project_to<coords::sm>( pos_omt.xy() );
            // Since location have id such as "radio_tower_1_north", we must check the beginning of the id
            if( is_ot_match( "radio_tower", ter( pos_omt ), ot_match_type::prefix ) ) {
                if( ccb::sim::random::chance( world(), 3 ) ) {
                    radios.emplace_back( pos_sm, strength(), "", radio_type::WEATHER_RADIO, world() );
                } else {
                    message = SNIPPET.expand( SNIPPET.random_from_category( "radio_archive", world() ).value_or(
                                                  translation() ).translated(), world() );
                    radios.emplace_back( pos_sm, strength(), message, radio_type::MESSAGE_BROADCAST, world() );
                }
            } else if( is_ot_match( "lmoe", ter( pos_omt ), ot_match_type::prefix ) ) {
                message = string_format( _( "This is automated emergency shelter beacon %d%d."
                                            "  Supplies, amenities and shelter are stocked." ), i, j );
                radios.emplace_back( pos_sm, strength() / 2, message, radio_type::MESSAGE_BROADCAST, world() );
            } else if( is_ot_match( "fema_entrance", ter( pos_omt ), ot_match_type::prefix ) ) {
                message = string_format( _( "This is FEMA camp %d%d."
                                            "  Supplies are limited, please bring supplemental food, water, and bedding."
                                            "  This is FEMA camp %d%d.  A designated long-term emergency shelter." ), i, j, i, j );
                radios.emplace_back( pos_sm, strength(), message, radio_type::MESSAGE_BROADCAST, world() );
            }
        }
    }
}

bool overmap::cached_controlled_highway( point_abs_omt abs_tile, bool city_streets ) const
{
    const point local = abs_tile.raw() - global_base_point().raw();
    if( gen_scratch_ == nullptr || local.x < 0 || local.y < 0 ||
        local.x >= OMAPX || local.y >= OMAPY ) {
        return north_america::controlled_highway_at( world(), abs_tile, city_streets );
    }
    const std::size_t slot = city_streets ? 1U : 0U;
    if( !gen_scratch_->controlled_highway_ready[slot] ) {
        gen_scratch_->controlled_highway_grid[slot] =
            north_america::controlled_highway_footprint(
                world(), global_base_point(), OMAPX, OMAPY, city_streets );
        gen_scratch_->controlled_highway_ready[slot] = true;
    }
    return gen_scratch_->controlled_highway_grid[slot][local.y * OMAPX + local.x] != 0;
}

bool overmap::cached_building_blocked_road( point_abs_omt abs_tile, bool mapped,
        bool city_streets ) const
{
    const point local = abs_tile.raw() - global_base_point().raw();
    if( gen_scratch_ == nullptr || local.x < 0 || local.y < 0 ||
        local.x >= OMAPX || local.y >= OMAPY ) {
        return north_america::building_blocked_road_at( world(), abs_tile, mapped, city_streets );
    }
    const std::size_t slot = ( mapped ? 1U : 0U ) | ( city_streets ? 2U : 0U );
    if( !gen_scratch_->building_blocked_ready[slot] ) {
        gen_scratch_->building_blocked_grid[slot] = std::make_shared<std::vector<unsigned char>>(
                    north_america::building_blocked_road_footprint(
                        world(), global_base_point(), OMAPX, OMAPY, mapped, city_streets ) );
        gen_scratch_->building_blocked_ready[slot] = true;
    }
    return ( *gen_scratch_->building_blocked_grid[slot] )[local.y * OMAPX + local.x] != 0;
}

std::shared_ptr<const std::vector<unsigned char>> overmap::cached_building_blocked_road_grid(
            bool mapped, bool city_streets ) const
{
    if( gen_scratch_ == nullptr ) {
        return std::make_shared<std::vector<unsigned char>>(
                   north_america::building_blocked_road_footprint(
                       world(), global_base_point(), OMAPX, OMAPY, mapped, city_streets ) );
    }
    const std::size_t slot = ( mapped ? 1U : 0U ) | ( city_streets ? 2U : 0U );
    if( !gen_scratch_->building_blocked_ready[slot] ) {
        gen_scratch_->building_blocked_grid[slot] = std::make_shared<std::vector<unsigned char>>(
                    north_america::building_blocked_road_footprint(
                        world(), global_base_point(), OMAPX, OMAPY, mapped, city_streets ) );
        gen_scratch_->building_blocked_ready[slot] = true;
    }
    return gen_scratch_->building_blocked_grid[slot];
}

double overmap::cached_surface_elevation_center( point_om_omt local_pt ) const
{
    const point_abs_omt origin = global_base_point();
    if( gen_scratch_ == nullptr || !inbounds( local_pt ) ) {
        return north_america::surface_elevation(
                   world(), project_to<coords::ms>( origin + local_pt.raw() ) + point( SEEX, SEEY ) );
    }
    if( !gen_scratch_->surface_corners_ready ) {
        north_america::fill_surface_corners(
            world(), origin, OMAPX + 1, OMAPY + 1, gen_scratch_->surface_corners );
        gen_scratch_->surface_corners_ready = true;
    }
    return north_america::surface_elevation_from_corners(
               gen_scratch_->surface_corners.data(), OMAPX + 1, local_pt.raw() );
}

double overmap::cached_cardinal_edge_grade( point_om_omt from, point_om_omt to ) const
{
    const point_abs_omt origin = global_base_point();
    const int delta = std::abs( from.x() - to.x() ) + std::abs( from.y() - to.y() );
    if( gen_scratch_ == nullptr || !inbounds( from ) || !inbounds( to ) || delta != 1 ) {
        return north_america::road_edge_grade( world(), origin + from.raw(), origin + to.raw() );
    }
    if( !gen_scratch_->surface_corners_ready ) {
        north_america::fill_surface_corners(
            world(), origin, OMAPX + 1, OMAPY + 1, gen_scratch_->surface_corners );
        gen_scratch_->surface_corners_ready = true;
    }
    return north_america::cardinal_edge_grade_from_corners(
               gen_scratch_->surface_corners.data(), OMAPX + 1, from.raw(), to.raw() );
}
