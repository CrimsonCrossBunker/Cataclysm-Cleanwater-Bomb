#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/north_america_ecology_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/weighted_list.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/regional_climate.h"

static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_grass( "t_grass" );
static const ter_str_id ter_t_grass_long( "t_grass_long" );
static const ter_str_id ter_t_grass_tall( "t_grass_tall" );
static const ter_str_id ter_t_atlas_bare_rock( "t_atlas_bare_rock" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );
static const oter_type_str_id oter_type_field( "field" );
static const oter_type_str_id oter_type_forest( "forest" );
static const oter_type_str_id oter_type_forest_thick( "forest_thick" );
static const oter_type_str_id oter_type_forest_water( "forest_water" );

namespace north_america
{
namespace
{

using detail::habitat_surface;
using detail::plant;

struct habitat {
    oter_str_id terrain;
    oter_str_id base;
    std::vector<std::string> regions;
    // Longitude west, latitude south, longitude east, latitude north.
    std::array<double, 4> bounds = { -180, -90, 180, 90 };
    std::vector<std::array<double, 3>> groves;
    std::vector<regional_climate::coordinates> corridor;
    double corridor_width_km = 0;
    double minimum_m = -altitude_limit_m;
    double maximum_m = altitude_limit_m;
    double treeline_minimum_m = -2 * altitude_limit_m;
    double treeline_maximum_m = 2 * altitude_limit_m;
    double transition_m = 100;
    double transition_km = 3;
    bool wet_only = false;
    std::string deposits;
    std::string wetlands;
    int maximum_bedrock_depth_m = -1;
    int tree_percent = 0;
    int shrub_percent = 0;
    int rock_percent = 0;
    int water_percent = 0;
    std::vector<plant> plants;
    std::vector<std::pair<ter_str_id, int>> ground;
};

struct treeline_zone {
    std::vector<std::string> regions;
    std::array<double, 4> bounds{};
    std::vector<std::pair<double, double>> heights;
};

bool contains_location( const std::array<double, 4> &bounds,
                        regional_climate::coordinates location )
{
    return location.longitude >= bounds[0] && location.latitude >= bounds[1] &&
           location.longitude <= bounds[2] && location.latitude <= bounds[3];
}

std::array<double, 4> habitat_bounds_array( const JsonObject &jo )
{
    const JsonArray bounds = jo.get_array( "bounds" );
    if( bounds.size() != 4 || bounds.get_float( 0 ) >= bounds.get_float( 2 ) ||
        bounds.get_float( 1 ) >= bounds.get_float( 3 ) ) {
        jo.throw_error_at( "bounds", "Expected west, south, east, north bounds" );
    }
    return { bounds.get_float( 0 ), bounds.get_float( 1 ),
             bounds.get_float( 2 ), bounds.get_float( 3 ) };
}

void read_treeline_zones( const JsonObject &root, std::vector<treeline_zone> &treelines )
{
    for( const JsonObject jo : root.get_array( "treelines" ) ) {
        treeline_zone zone;
        zone.bounds = habitat_bounds_array( jo );
        jo.read( "regions", zone.regions );
        for( const JsonArray knot : jo.get_array( "heights" ) ) {
            const double latitude = knot.get_float( 0 );
            if( !zone.heights.empty() && latitude <= zone.heights.back().first ) {
                knot.throw_error( "Treeline latitudes must increase" );
            }
            zone.heights.emplace_back( latitude, knot.get_float( 1 ) );
        }
        if( zone.heights.empty() ) {
            jo.throw_error_at( "heights", "At least one treeline height is required" );
        }
        treelines.push_back( std::move( zone ) );
    }
}

void read_height_range( const JsonObject &jo, const char *key, double &low, double &high )
{
    if( !jo.has_member( key ) ) {
        return;
    }
    const JsonArray range = jo.get_array( key );
    if( range.size() != 2 || range.get_float( 0 ) >= range.get_float( 1 ) ) {
        jo.throw_error_at( key, "Expected an increasing height range in metres" );
    }
    low = range.get_float( 0 );
    high = range.get_float( 1 );
}

habitat read_habitat_entry( const JsonObject &jo )
{
    habitat entry;
    entry.terrain = oter_str_id( jo.get_string( "overmap" ) );
    entry.base = oter_str_id( jo.get_string( "base" ) );
    jo.read( "regions", entry.regions );
    if( jo.has_member( "bounds" ) ) {
        entry.bounds = habitat_bounds_array( jo );
    }
    read_height_range( jo, "elevation_m", entry.minimum_m, entry.maximum_m );
    read_height_range( jo, "relative_to_treeline_m", entry.treeline_minimum_m,
                       entry.treeline_maximum_m );
    entry.transition_m = std::max( 1.0, jo.get_float( "transition_m", 100 ) );
    entry.transition_km = std::max( 0.01, jo.get_float( "transition_km", 3 ) );
    entry.wet_only = jo.get_bool( "wet_only", false );
    entry.deposits = jo.get_string( "deposits", "" );
    entry.wetlands = jo.get_string( "wetlands", "" );
    entry.maximum_bedrock_depth_m = jo.get_int( "maximum_bedrock_depth_m", -1 );
    entry.tree_percent = jo.get_int( "tree_percent", 0 );
    entry.shrub_percent = jo.get_int( "shrub_percent", 0 );
    entry.rock_percent = jo.get_int( "rock_percent", 0 );
    entry.water_percent = jo.get_int( "water_percent", 0 );
    for( const int percent : {
             entry.tree_percent, entry.shrub_percent,
             entry.rock_percent, entry.water_percent
         } ) {
        if( percent < 0 || percent > 100 ) {
            jo.throw_error( "Habitat cover percentages must be between zero and 100" );
        }
    }
    for( const JsonArray grove : jo.get_array( "groves" ) ) {
        entry.groves.push_back( { grove.get_float( 0 ), grove.get_float( 1 ),
                                  grove.get_float( 2 ) } );
    }
    for( const JsonArray vertex : jo.get_array( "corridor" ) ) {
        entry.corridor.push_back( { vertex.get_float( 1 ), vertex.get_float( 0 ) } );
    }
    entry.corridor_width_km = jo.get_float( "corridor_width_km", 0 );
    for( const JsonArray definition : jo.get_array( "plants" ) ) {
        const std::string kind = definition.get_string( 2 );
        if( kind != "tree" && kind != "shrub" ) {
            definition.throw_error( "Habitat plants must be trees or shrubs" );
        }
        entry.plants.push_back( { ter_str_id( definition.get_string( 0 ) ),
                                  definition.get_int( 1 ), kind == "shrub" } );
    }
    for( const JsonArray ground : jo.get_array( "ground" ) ) {
        entry.ground.emplace_back( ter_str_id( ground.get_string( 0 ) ), ground.get_int( 1 ) );
    }
    return entry;
}

struct habitat_atlas {
    std::vector<habitat> habitats;
    std::vector<treeline_zone> treelines;

    habitat_atlas() {
        read_from_file_json( PATH_INFO::datadir_path() / "raw" / "north_america_habitats.json",
        [this]( const JsonValue & value ) {
            const JsonObject root = value.get_object();
            root.allow_omitted_members();
            if( root.get_int( "version" ) != 1 ) {
                root.throw_error( "Unsupported North America habitat atlas version" );
            }
            read_treeline_zones( root, treelines );
            for( const JsonObject jo : root.get_array( "habitats" ) ) {
                habitats.push_back( read_habitat_entry( jo ) );
            }
        } );
    }
};

const habitat_atlas &get_habitats()
{
    static const habitat_atlas data;
    return data;
}

bool matches_region( const std::vector<std::string> &regions, std::string_view code )
{
    return regions.empty() || std::find( regions.begin(), regions.end(), code ) != regions.end();
}

double treeline_at( regional_climate::coordinates location, std::string_view region )
{
    for( const treeline_zone &zone : get_habitats().treelines ) {
        if( !contains_location( zone.bounds, location ) || !matches_region( zone.regions, region ) ) {
            continue;
        }
        const auto &heights = zone.heights;
        for( std::size_t i = 1; i < heights.size(); ++i ) {
            if( location.latitude < heights[i].first ) {
                const double fraction = std::clamp( ( location.latitude - heights[i - 1].first ) /
                                                    ( heights[i].first - heights[i - 1].first ), 0.0, 1.0 );
                return heights[i - 1].second + fraction * ( heights[i].second - heights[i - 1].second );
            }
        }
        return heights.back().second;
    }
    return 4000;
}

double horizontal_distance_km( regional_climate::coordinates location,
                               double longitude, double latitude )
{
    const double east = ( location.longitude - longitude ) * 111.32 *
                        std::cos( location.latitude * 0.0174532925199433 );
    const double north = ( location.latitude - latitude ) * 111.32;
    return std::hypot( east, north );
}

double corridor_distance_km( const habitat &entry, regional_climate::coordinates location )
{
    double distance = std::numeric_limits<double>::max();
    const double scale = std::cos( location.latitude * 0.0174532925199433 );
    for( std::size_t i = 1; i < entry.corridor.size(); ++i ) {
        const auto &a = entry.corridor[i - 1];
        const auto &b = entry.corridor[i];
        const double dx = ( b.longitude - a.longitude ) * scale;
        const double dy = b.latitude - a.latitude;
        const double length_squared = dx * dx + dy * dy;
        const double fraction = length_squared > 0 ? std::clamp(
                                    ( ( location.longitude - a.longitude ) * scale * dx +
                                      ( location.latitude - a.latitude ) * dy ) / length_squared, 0.0, 1.0 ) : 0;
        distance = std::min( distance, horizontal_distance_km( location,
                             a.longitude + fraction * ( b.longitude - a.longitude ),
                             a.latitude + fraction * dy ) );
    }
    return distance;
}

double habitat_horizontal_weight( const habitat &entry, regional_climate::coordinates geo )
{
    const double east_scale = 111.32 * std::cos( geo.latitude * 0.0174532925199433 );
    const double width = ( entry.bounds[2] - entry.bounds[0] ) * east_scale;
    const double height = ( entry.bounds[3] - entry.bounds[1] ) * 111.32;
    const double transition = std::max( 0.01, std::min( { entry.transition_km, width / 4,
                                        height / 4 } ) );
    const double margin = std::min( { ( geo.longitude - entry.bounds[0] ) * east_scale,
                                      ( entry.bounds[2] - geo.longitude ) * east_scale,
                                      ( geo.latitude - entry.bounds[1] ) * 111.32,
                                      ( entry.bounds[3] - geo.latitude ) * 111.32 } );
    double weight = std::clamp( margin / transition, 0.0, 1.0 );
    if( !entry.groves.empty() ) {
        double grove_weight = 0;
        for( const auto &grove : entry.groves ) {
            const double fringe = std::max( 0.01, std::min( entry.transition_km, grove[2] / 2 ) );
            const double grove_margin = grove[2] - horizontal_distance_km( geo, grove[0], grove[1] );
            grove_weight = std::max( grove_weight, std::clamp( grove_margin / fringe, 0.0, 1.0 ) );
        }
        weight *= grove_weight;
    }
    if( !entry.corridor.empty() ) {
        const double fringe = std::max( 0.01, std::min( entry.transition_km,
                                        entry.corridor_width_km / 2 ) );
        weight *= std::clamp( ( entry.corridor_width_km - corridor_distance_km( entry, geo ) ) /
                              fringe, 0.0, 1.0 );
    }
    return weight;
}

bool has_mapped_ground( const habitat &entry )
{
    return !entry.deposits.empty() || !entry.wetlands.empty() ||
           entry.maximum_bedrock_depth_m >= 0;
}

double mapped_habitat_weight( const habitat &entry,
                              const std::array<ground_sample, 4> &samples )
{
    double weight = 0;
    for( const ground_sample &sample : samples ) {
        const ground_profile &ground = sample.ground;
        if( ( entry.deposits.empty() || entry.deposits.find( ground.deposit ) != std::string::npos ) &&
            ( entry.wetlands.empty() || entry.wetlands.find( ground.wetland ) != std::string::npos ) &&
            ( entry.maximum_bedrock_depth_m < 0 ||
              ( ground.bedrock_depth_m >= 0 &&
                ground.bedrock_depth_m <= entry.maximum_bedrock_depth_m ) ) ) {
            weight += sample.weight;
        }
    }
    return weight;
}

const habitat *habitat_at( point_abs_omt pos, std::string_view region, bool wet )
{
    const point_abs_ms center = project_to<coords::ms>( pos ) + point( SEEX, SEEY );
    const regional_climate::coordinates geo = location( center );
    std::optional<double> height;
    std::optional<std::array<ground_sample, 4>> substrate;
    double treeline_height = 0;
    double roll = detail::habitat_roll( pos );
    for( const habitat &entry : get_habitats().habitats ) {
        if( ( entry.wet_only && !wet ) ||
            ( wet && entry.base.str() != "forest_water" && entry.deposits.empty() ) ||
            !contains_location( entry.bounds, geo ) ||
            !matches_region( entry.regions, region ) ) {
            continue;
        }
        double ground_weight = 1;
        if( has_mapped_ground( entry ) ) {
            if( !substrate ) {
                substrate = mapped_ground_samples_at( center );
            }
            ground_weight = mapped_habitat_weight( entry, *substrate );
            if( ground_weight <= 0 || cropland_coverage_at( center ) >= 25 ) {
                continue;
            }
        }
        if( !height ) {
            height = land_elevation( geo ).value_or( 0 );
            treeline_height = treeline_at( geo, region );
        }
        const double above_treeline = *height - treeline_height;
        const double margin = std::min( { *height - entry.minimum_m, entry.maximum_m - *height,
                                          above_treeline - entry.treeline_minimum_m,
                                          entry.treeline_maximum_m - above_treeline } );
        const double weight = ground_weight * std::clamp( margin / entry.transition_m, 0.0, 1.0 ) *
                              habitat_horizontal_weight( entry, geo );
        if( roll < weight ) {
            return &entry;
        }
        roll -= weight;
    }
    return nullptr;
}

const habitat *habitat_by_terrain( const oter_id &terrain )
{
    if( !terrain.is_valid() ||
        terrain->get_type_id().str().compare( 0, 9, "na_biome_" ) != 0 ) {
        return nullptr;
    }
    const oter_type_str_id &type_id = terrain->get_type_id();
    for( const habitat &entry : get_habitats().habitats ) {
        if( entry.terrain.is_valid() && entry.terrain->get_type_id() == type_id ) {
            return &entry;
        }
    }
    return nullptr;
}

bool habitat_soil_replaceable( const ter_id &original_id )
{
    const ter_id soil = canonical_soil( original_id );
    return soil == ter_t_dirt || soil == ter_t_grass ||
           soil == ter_t_grass_tall || soil == ter_t_grass_long;
}

bool percent_chance( const ccb::sim::WorldRuntime *world, double percent )
{
    const int scaled = static_cast<int>( std::lround( std::clamp( percent, 0.0, 100.0 ) * 100.0 ) );
    return scaled > 0 && ccb::sim::random::ratio( world, scaled, 10000 );
}

void draw_habitat_tile( mapgendata &dat, const habitat &entry, habitat_surface surface,
                        const weighted_int_list<ter_id> &trees,
                        const weighted_int_list<ter_id> &shrubs,
                        const weighted_int_list<ter_id> &ground,
                        const point_abs_ms &origin, const point_bub_ms &pos, double blend )
{
    const ccb::sim::WorldRuntime *const world = dat.m.world();
    if( blend < 1.0 && !percent_chance( world, blend * 100.0 ) ) {
        return;
    }
    const ter_id original_id = dat.m.ter( pos );
    const ter_t &original = *original_id;
    if( ( surface != habitat_surface::wilderness && !habitat_soil_replaceable( original_id ) ) ||
        original.has_flag( ter_furn_flag::TFLAG_ROAD ) ||
        original.has_flag( ter_furn_flag::TFLAG_RAIL ) ||
        original.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
        original.has_flag( ter_furn_flag::TFLAG_WALL ) ||
        original.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
        dat.m.has_furn( pos ) ) {
        return;
    }
    const ter_id *replacement = ground.pick( ccb::sim::random::bits( world ) );
    if( !replacement ) {
        return;
    }
    // Low-frequency patches keep wet ground, scree and shrubs from looking like confetti.
    const double patch = 0.65 + 0.35 * std::sin( ( origin.x() + pos.x() ) * 0.23 ) *
                         std::sin( ( origin.y() + pos.y() ) * 0.19 );
    const double shrub_scale = surface == habitat_surface::natural_margin ? 0.35 : 1.0;
    if( surface == habitat_surface::wilderness && percent_chance( world, entry.tree_percent ) ) {
        if( const ter_id *tree = trees.pick( ccb::sim::random::bits( world ) ) ) {
            replacement = tree;
        }
    } else if( surface != habitat_surface::roadside &&
               percent_chance( world, entry.shrub_percent * patch * shrub_scale ) ) {
        if( const ter_id *shrub = shrubs.pick( ccb::sim::random::bits( world ) ) ) {
            replacement = shrub;
        }
    } else if( surface == habitat_surface::wilderness &&
               percent_chance( world, entry.water_percent * patch ) ) {
        replacement = nullptr;
        dat.m.ter_set( pos, ter_t_water_sh.id() );
    } else if( percent_chance( world, entry.rock_percent * patch ) ) {
        replacement = nullptr;
        dat.m.ter_set( pos, ter_t_atlas_bare_rock.id() );
    }
    if( replacement ) {
        dat.m.ter_set( pos, *replacement );
    }
}

void draw_habitat_cover( mapgendata &dat, const habitat &entry, habitat_surface surface )
{
    weighted_int_list<ter_id> trees;
    weighted_int_list<ter_id> shrubs;
    weighted_int_list<ter_id> ground;
    for( const plant &p : entry.plants ) {
        if( p.weight > 0 && p.terrain.is_valid() ) {
            ( p.shrub ? shrubs : trees ).add( p.terrain.id(), p.weight );
        }
    }
    for( const auto &[terrain, weight] : entry.ground ) {
        if( weight > 0 && terrain.is_valid() ) {
            ground.add( terrain.id(), weight );
        }
    }
    const point_abs_ms origin = project_to<coords::ms>( dat.pos().xy() );
    const double blend = has_mapped_ground( entry ) ? mapped_habitat_weight( entry,
                         mapped_ground_samples_at( origin + point( SEEX, SEEY ) ) ) : 1.0;
    for( int y = 0; y < 2 * SEEY; ++y ) {
        for( int x = 0; x < 2 * SEEX; ++x ) {
            draw_habitat_tile( dat, entry, surface, trees, shrubs, ground, origin,
                               point_bub_ms( x, y ), blend );
        }
    }
}

} // namespace

namespace detail
{
std::array<double, 4> habitat_bounds( const JsonObject &jo )
{
    return habitat_bounds_array( jo );
}

double habitat_roll( point_abs_omt pos, std::uint32_t salt )
{
    std::uint32_t hash = static_cast<std::uint32_t>( pos.x() ) * 3619419497U ^
                         static_cast<std::uint32_t>( pos.y() ) * 19349663U ^ salt;
    hash ^= hash >> 16;
    hash *= 0x7feb352dU;
    hash ^= hash >> 15;
    return ( hash % 10000 + 0.5 ) / 10000.0;
}

bool draw_habitat_margin_for_tile( mapgendata &dat, habitat_surface surface )
{
    if( const habitat *local = habitat_by_terrain( dat.terrain_type() ) ) {
        mapgendata base( dat, local->base.id() );
        place_native_vegetation( base );
        draw_habitat_cover( dat, *local, habitat_surface::wilderness );
        return true;
    }
    if( surface == habitat_surface::wilderness ) {
        return false;
    }
    const ecology_profile *profile = ecology_profile_at( dat.pos().xy() );
    const std::string_view region = profile ? std::string_view( profile->ecoregion ) :
                                    std::string_view();
    if( const habitat *local = habitat_at( dat.pos().xy(), region, false ) ) {
        draw_habitat_cover( dat, *local, surface );
    } else if( profile && surface == habitat_surface::natural_margin ) {
        draw_profile_habitat_cover( dat, *profile, surface );
    }
    return true;
}

void draw_profile_habitat_cover( mapgendata &dat, const ecology_profile &profile,
                                 habitat_surface surface )
{
    habitat margin;
    margin.ground.emplace_back( profile.biome.groundcover, 1 );
    margin.plants = profile.plants;
    margin.shrub_percent = profile.biome.open_shrub_percent;
    draw_habitat_cover( dat, margin, surface );
}
} // namespace detail

namespace
{
oter_id native_habitat_terrain_unchecked( point_abs_omt pos, const oter_id &original,
        bool is_forest_water )
{
    const detail::ecology_profile *profile = detail::ecology_profile_at( pos );
    const habitat *local = habitat_at( pos, profile ? std::string_view( profile->ecoregion ) :
                                       std::string_view(), is_forest_water );
    return local && local->terrain.is_valid() ? local->terrain.id() : original;
}
} // namespace

oter_id native_habitat_terrain( point_abs_omt pos, const oter_id &original )
{
    const oter_type_str_id &type = original->get_type_id();
    const bool is_forest_water = type == oter_type_forest_water;
    if( !is_forest_water && type != oter_type_field && type != oter_type_forest &&
        type != oter_type_forest_thick ) {
        return original;
    }
    if( in_urban_footprint( pos ) ) {
        return original;
    }
    return native_habitat_terrain_unchecked( pos, original, is_forest_water );
}

oter_id wilderness_terrain( point_abs_omt pos, const oter_id &original,
                            const ccb::sim::WorldRuntime *const world )
{
    const oter_type_str_id &type = original->get_type_id();
    const bool is_forest_water = type == oter_type_forest_water;
    if( !is_forest_water && type != oter_type_field && type != oter_type_forest &&
        type != oter_type_forest_thick ) {
        return original;
    }
    if( in_urban_footprint( pos ) ) {
        return original;
    }
    if( !is_forest_water ) {
        if( const std::optional<oter_id> farm = detail::cropland_terrain_at( world, pos, original ) ) {
            return *farm;
        }
    }
    return native_habitat_terrain_unchecked( pos, original, is_forest_water );
}

oter_id canonical_wilderness_terrain( const oter_id &oter )
{
    if( const habitat *local = habitat_by_terrain( oter ) ) {
        return local->base.is_valid() ? local->base.id() : oter;
    }
    const std::string &type = oter->get_type_id().str();
    if( type == "farmland_straight" || type == "hayfield_straight" ) {
        static const oter_str_id oter_field( "field" );
        return oter_field.id();
    }
    return oter;
}

oter_id habitat_base_terrain( const oter_id &terrain )
{
    if( !terrain.is_valid() ) {
        return terrain;
    }
    const habitat *local = habitat_by_terrain( terrain );
    return local && local->base.is_valid() ? local->base.id() : terrain;
}

bool draw_native_habitat( mapgendata &dat )
{
    if( !active( dat.m.world() ) || dat.zlevel() != 0 ) {
        return false;
    }
    const habitat *local = habitat_by_terrain( dat.terrain_type() );
    if( !local || !local->base.is_valid() ) {
        return false;
    }
    mapgendata base( dat, local->base.id() );
    for( oter_id &neighbor : base.t_nesw ) {
        if( const habitat *adjacent = habitat_by_terrain( neighbor ) ) {
            neighbor = adjacent->base.id();
        }
    }
    return run_mapgen_func( local->base->get_mapgen_id(), base );
}

} // namespace north_america
