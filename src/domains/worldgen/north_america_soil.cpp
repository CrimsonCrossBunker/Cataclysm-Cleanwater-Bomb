#include "domains/worldgen/north_america_soil.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/map/map.h"
#include "domains/map/map_query_ops.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/mapgendata.h"
#include "domains/systems/path_info.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/regional_climate.h"
#include "sim/map/map_world_access.h"
#include "sim/world/opaque_sync.h"

namespace north_america
{
namespace
{

const ter_str_id dirt( "t_dirt" );
const ter_str_id dirtmound( "t_dirtmound" );
constexpr std::string_view soil_prefix = "t_atlas_soil_";

const std::array<std::pair<std::string_view, ter_str_id>, 9> soil_forms = {{
        { "", dirt }, { "_tilled", dirtmound },
        { "_long_grass", ter_str_id( "t_grass_long" ) },
        { "_tall_grass", ter_str_id( "t_grass_tall" ) }, { "_dead_grass", ter_str_id( "t_grass_dead" ) },
        { "_grazed_grass", ter_str_id( "t_grass_grazed" ) }, { "_grass", ter_str_id( "t_grass" ) },
        { "_forest_floor", ter_str_id( "t_forestfloor" ) }, { "_moss", ter_str_id( "t_moss" ) }
    }
};

const std::pair<std::string_view, ter_str_id> *soil_form( std::string_view id )
{
    if( id.substr( 0, soil_prefix.size() ) != soil_prefix ) {
        return nullptr;
    }
    for( const auto &form : soil_forms ) {
        const auto suffix = form.first;
        if( !suffix.empty() && id.size() > suffix.size() &&
            id.substr( id.size() - suffix.size() ) == suffix ) {
            return &form;
        }
    }
    return &soil_forms.front();
}

struct soil_atlas {
    double west = -180;
    double north = 90;
    double step = 0;
    std::vector<ter_str_id> types;
    std::vector<std::string> rows;

    char cell( int x, int y ) const {
        return y >= 0 && y < static_cast<int>( rows.size() ) &&
               x >= 0 && x < static_cast<int>( rows[y].size() ) ? rows[y][x] : '.';
    }

    char sample( regional_climate::coordinates location ) const {
        if( rows.empty() || step <= 0 ) {
            return '.';
        }
        const int y = static_cast<int>( std::floor( ( north - location.latitude ) / step ) );
        const int x = static_cast<int>( std::floor( ( location.longitude - west ) / step ) );
        return cell( x, y );
    }

    struct sample_point {
        regional_climate::coordinates location;
        double weight;
    };

    std::array<sample_point, 4> samples_at( regional_climate::coordinates geo ) const {
        std::array<sample_point, 4> result{};
        if( rows.empty() || step <= 0 ) {
            return result;
        }
        const double gx = ( geo.longitude - west ) / step - 0.5;
        const double gy = ( north - geo.latitude ) / step - 0.5;
        const int x0 = static_cast<int>( std::floor( gx ) );
        const int y0 = static_cast<int>( std::floor( gy ) );
        const auto smooth = []( double t ) {
            return t * t * ( 3 - 2 * t );
        };
        const double tx = smooth( gx - x0 );
        const double ty = smooth( gy - y0 );
        for( int y = 0; y < 2; ++y ) {
            for( int x = 0; x < 2; ++x ) {
                result[y * 2 + x] = {
                    { north - ( y0 + y + 0.5 ) *step, west + ( x0 + x + 0.5 ) *step },
                    ( x ? tx : 1 - tx ) *( y ? ty : 1 - ty )
                };
            }
        }
        return result;
    }
};

std::string decode_rle_row( const JsonArray &runs, int width )
{
    if( runs.size() % 2 != 0 ) {
        runs.throw_error( "Incomplete ground atlas run" );
    }
    std::string decoded;
    decoded.reserve( std::max( 0, width ) );
    for( std::size_t i = 0; i < runs.size(); i += 2 ) {
        const int count = runs.get_int( i );
        const std::string cell = runs.get_string( i + 1 );
        if( count <= 0 || cell.size() != 1 ||
            count > width - static_cast<int>( decoded.size() ) ) {
            runs.throw_error( "Invalid ground atlas run" );
        }
        decoded.append( count, cell.front() );
    }
    if( static_cast<int>( decoded.size() ) != width ) {
        runs.throw_error( "Invalid ground atlas row width" );
    }
    return decoded;
}

soil_atlas load_grid( const char *file )
{
    soil_atlas result;
    read_from_file_json( PATH_INFO::datadir_path() / "raw" / file, [&]( const JsonValue & value ) {
        const JsonObject root = value.get_object();
        if( root.get_int( "version" ) != 1 ) {
            root.throw_error( "Unknown North America ground atlas version" );
        }
        result.west = root.get_float( "west" );
        result.north = root.get_float( "north" );
        result.step = root.get_float( "step" );
        if( result.step <= 0 ) {
            root.throw_error( "North America ground atlas has no cell size" );
        }
        if( root.has_member( "types" ) ) {
            for( const JsonValue type : root.get_array( "types" ) ) {
                result.types.emplace_back( "t_atlas_soil_" + type.get_string() );
            }
        }
        const bool rle = root.get_string( "encoding", "" ) == "rle";
        const int width = root.get_int( "width", 0 );
        for( const JsonValue row : root.get_array( "rows" ) ) {
            result.rows.push_back( rle ? decode_rle_row( row.get_array(), width ) : row.get_string() );
        }
    } );
    return result;
}

const soil_atlas &get_bedrock_atlas()
{
    static const soil_atlas atlas = load_grid( "north_america.bedrock" );
    return atlas;
}

const soil_atlas &get_surficial_atlas()
{
    static const soil_atlas atlas = load_grid( "north_america.surficial" );
    return atlas;
}

const soil_atlas &get_wetlands_atlas()
{
    static const soil_atlas atlas = load_grid( "north_america.wetlands" );
    return atlas;
}

ground_profile sample_ground_profile( regional_climate::coordinates geo )
{
    static constexpr std::array<int, 9> depth_m = { 1, 2, 4, 8, 16, 32, 64, 128, 100000 };
    const int depth = get_bedrock_atlas().sample( geo ) - 'A';
    return { depth >= 0 && depth < static_cast<int>( depth_m.size() ) ? depth_m[depth] : -1,
             get_surficial_atlas().sample( geo ), get_wetlands_atlas().sample( geo ) };
}

const soil_atlas &get_cropland_atlas()
{
    static const soil_atlas atlas = load_grid( "north_america.cropland" );
    return atlas;
}

struct crop_detail_region {
    point origin;
    int width = 0;
    std::vector<std::string> rows;

    char sample( point_abs_omt position ) const {
        const point local = position.raw() - origin;
        return local.x >= 0 && local.x < width && local.y >= 0 &&
               local.y < static_cast<int>( rows.size() ) ? rows[local.y][local.x] : '.';
    }
};

const std::vector<crop_detail_region> &crop_detail_regions()
{
    static const std::vector<crop_detail_region> regions = [] {
        std::vector<crop_detail_region> result;
        read_from_file_optional_json( PATH_INFO::datadir_path() / "raw" / "north_america.crop_detail",
                                      [&]( const JsonValue & value )
        {
            const JsonObject root = value.get_object();
            if( root.get_int( "version" ) != 1 ) {
                root.throw_error( "Unknown North America crop detail atlas version" );
            }
            for( const JsonObject region : root.get_array( "regions" ) ) {
                region.allow_omitted_members();
                const JsonArray origin = region.get_array( "origin" );
                crop_detail_region grid;
                grid.origin = point( origin.get_int( 0 ), origin.get_int( 1 ) );
                grid.width = region.get_int( "width" );
                for( const JsonArray row : region.get_array( "rows" ) ) {
                    grid.rows.push_back( decode_rle_row( row, grid.width ) );
                }
                result.push_back( std::move( grid ) );
            }
        } );
        return result;
    }();
    return regions;
}

int detailed_cropland_coverage( point_abs_ms position )
{
    const char detail = detailed_cropland_class_at( project_to<coords::omt>( position ) );
    if( detail == '.' ) {
        return -1;
    }
    return is_detailed_crop_class( detail ) || detail == 'P' || detail == 'H' ? 100 : 0;
}

void paint_underground_soil_submap( map &m, int zlevel, int smx, int smy,
                                    bool frozen, bool bedrock, int bedrock_depth_m )
{
    static const ter_str_id rock( "t_rock" );
    static const ter_str_id sediment( "t_soil" );
    static const ter_str_id frozen_earth( "t_atlas_permafrost" );
    static const ter_str_id frozen_rock( "t_atlas_frozen_bedrock" );
    submap *const sm = m.get_submap_at_grid( tripoint_rel_sm( smx, smy, zlevel ) );
    if( sm != nullptr && sm->is_uniform() ) {
        const ter_id original = sm->get_ter( point_sm_ms::zero );
        if( original != rock && original != sediment ) {
            return;
        }
        const bool solid_rock = bedrock_depth_m >= 0 ? bedrock : original == rock;
        const ter_id target = frozen ? ( solid_rock ? frozen_rock : frozen_earth ).id() :
                              ( bedrock_depth_m >= 0 ? ( solid_rock ? rock : sediment ).id() : original );
        if( target != original ) {
            sm->set_all_ter( target, true );
        }
        return;
    }
    for( int sx = 0; sx < SEEX; ++sx ) {
        for( int sy = 0; sy < SEEY; ++sy ) {
            const point_bub_ms pos( smx * SEEX + sx, smy * SEEY + sy );
            const ter_id original = ccb::domains::maps::ter( m, pos );
            if( original != rock && original != sediment ) {
                continue;
            }
            // Convert only unexcavated substrate; rooms, tunnels and foundations survive.
            const bool solid_rock = bedrock_depth_m >= 0 ? bedrock : original == rock;
            const ter_id target = frozen ? ( solid_rock ? frozen_rock : frozen_earth ).id() :
                                  ( bedrock_depth_m >= 0 ? ( solid_rock ? rock : sediment ).id() : original );
            if( target != original ) {
                ccb::domains::maps::ter_set( m, pos, target );
            }
        }
    }
}

bool apply_underground_soil_column( map &m, point_abs_omt omt_xy, int zlevel,
                                    point_abs_ms center )
{
    const ground_profile ground = mapped_ground_at( center );
    const int coverage = permafrost_coverage_at( center );
    if( ground.bedrock_depth_m < 0 && coverage == 0 ) {
        return true;
    }
    // Patch size approximates continuous pockets without consuming the worldgen RNG.
    const point patch = divide_xy_round_to_minus_infinity( omt_xy.raw(), 8 );
    std::uint32_t hash = ( static_cast<std::uint32_t>( patch.x ) * 3619419497U ) ^
                         ( static_cast<std::uint32_t>( patch.y ) * 19349663U );
    hash ^= hash >> 16;
    hash *= 0x7feb352dU;
    hash ^= hash >> 15;
    if( cached_terrain_rect( ccb::sim::map_world( m ), omt_xy, 1, 1 ).front() != terrain::land ) {
        return true;
    }
    const bool frozen = hash % 100 < static_cast<unsigned>( coverage );
    const bool bedrock = ground.bedrock_depth_m >= 0 &&
                         -zlevel * 4 >= ground.bedrock_depth_m;
    for( int smx = 0; smx < 2; ++smx ) {
        for( int smy = 0; smy < 2; ++smy ) {
            paint_underground_soil_submap( m, zlevel, smx, smy, frozen, bedrock,
                                           ground.bedrock_depth_m );
        }
    }
    return true;
}

bool place_native_underground_soil( mapgendata &dat, point_abs_ms center )
{
    return apply_underground_soil_column( dat.m, dat.pos().xy(), dat.zlevel(), center );
}

} // namespace

ter_str_id mapped_soil_at( point_abs_ms position )
{
    const regional_climate::coordinates geo = location( position );
    const ground_profile ground = sample_ground_profile( geo );
    if( ground.wetland == 'B' || ground.wetland == 'F' ) {
        return ter_str_id( "t_atlas_soil_organic" );
    }

    // The local soil can develop over a different parent material.
    static const soil_atlas atlas = load_grid( "north_america.soils" );
    const int type = atlas.sample( geo ) - 'A';
    if( type >= 0 && type < static_cast<int>( atlas.types.size() ) &&
        atlas.types[type].is_valid() ) {
        return atlas.types[type];
    }

    if( ground.deposit == 'O' ) {
        return ter_str_id( "t_atlas_soil_organic" );
    }
    if( ground.deposit == 'L' ) {
        return ter_str_id( "t_atlas_soil_heavy_clay" );
    }
    if( ground.deposit == 'S' ||
        ( ground.bedrock_depth_m >= 0 && ground.bedrock_depth_m <= 2 ) ) {
        return ter_str_id( "t_atlas_soil_gravelly" );
    }
    return dirt;
}

ground_profile mapped_ground_at( point_abs_ms position )
{
    return sample_ground_profile( location( position ) );
}

std::array<ground_sample, 4> mapped_ground_samples_at( point_abs_ms position )
{
    std::array<ground_sample, 4> result{};
    const auto samples = get_surficial_atlas().samples_at( location( position ) );
    for( std::size_t i = 0; i < samples.size(); ++i ) {
        const auto &sample = samples[i];
        result[i] = { sample_ground_profile( sample.location ), sample.weight };
    }
    return result;
}

char detailed_cropland_class_at( point_abs_omt position )
{
    for( const crop_detail_region &region : crop_detail_regions() ) {
        const char value = region.sample( position );
        if( value != '.' ) {
            return value;
        }
    }
    return '.';
}

int cropland_coverage_at( point_abs_ms position )
{
    const int detail = detailed_cropland_coverage( position );
    if( detail >= 0 ) {
        return detail;
    }
    const soil_atlas &atlas = get_cropland_atlas();
    static constexpr std::array<int, 7> coverage = { 0, 3, 12, 30, 50, 70, 90 };
    const int index = atlas.sample( location( position ) ) - 'A';
    return index >= 0 && index < static_cast<int>( coverage.size() ) ? coverage[index] : -1;
}

double cropland_fraction_at( point_abs_ms position )
{
    const int detail = detailed_cropland_coverage( position );
    if( detail >= 0 ) {
        return detail / 100.0;
    }
    const soil_atlas &atlas = get_cropland_atlas();
    static constexpr std::array<double, 7> coverage = { 0, 0.03, 0.12, 0.30, 0.50, 0.70, 0.90 };
    const regional_climate::coordinates geo = location( position );
    const int observation = atlas.sample( geo ) - 'A';
    if( observation < 0 || observation >= static_cast<int>( coverage.size() ) ) {
        return -1;
    }
    double sum = 0;
    double weight = 0;
    for( const auto &sample : atlas.samples_at( geo ) ) {
        const int value = atlas.sample( sample.location ) - 'A';
        if( value >= 0 && value < static_cast<int>( coverage.size() ) ) {
            sum += sample.weight * coverage[value];
            weight += sample.weight;
        }
    }
    return weight > 0 ? sum / weight : -1;
}

int permafrost_coverage_at( point_abs_ms position )
{
    static const soil_atlas atlas = load_grid( "north_america.permafrost" );
    switch( atlas.sample( location( position ) ) ) {
        case 'C':
            return 100;
        case 'D':
            return 70;
        case 'S':
            return 30;
        case 'I':
            return 5;
        default:
            return 0;
    }
}

underground_soil_column prepare_underground_soil_column( const ccb::sim::WorldRuntime *wr,
        point_abs_omt omt_xy )
{
    underground_soil_column col;
    if( !active( wr ) ) {
        return col;
    }
    const point_abs_ms center = project_to<coords::ms>( omt_xy ) + point( SEEX, SEEY );
    const ground_profile ground = mapped_ground_at( center );
    const int coverage = permafrost_coverage_at( center );
    if( ground.bedrock_depth_m < 0 && coverage == 0 ) {
        return col;
    }
    const point patch = divide_xy_round_to_minus_infinity( omt_xy.raw(), 8 );
    std::uint32_t hash = ( static_cast<std::uint32_t>( patch.x ) * 3619419497U ) ^
                         ( static_cast<std::uint32_t>( patch.y ) * 19349663U );
    hash ^= hash >> 16;
    hash *= 0x7feb352dU;
    hash ^= hash >> 15;
    if( cached_terrain_rect( wr, omt_xy, 1, 1 ).front() != terrain::land ) {
        return col;
    }
    col.bedrock_depth_m = ground.bedrock_depth_m;
    col.frozen = hash % 100 < static_cast<unsigned>( coverage );
    col.applicable = true;
    return col;
}

void place_native_underground_soil_uniform( map &m, int gridz,
        const underground_soil_column &col )
{
    if( gridz >= 0 || !col.applicable ) {
        return;
    }
    const bool bedrock = col.bedrock_depth_m >= 0 && -gridz * 4 >= col.bedrock_depth_m;
    for( int smx = 0; smx < 2; ++smx ) {
        for( int smy = 0; smy < 2; ++smy ) {
            paint_underground_soil_submap( m, gridz, smx, smy, col.frozen, bedrock,
                                           col.bedrock_depth_m );
        }
    }
}

void place_native_underground_soil_uniform( map &m, point_abs_omt omt_xy, int gridz )
{
    if( gridz >= 0 || !active( ccb::sim::map_world( m ) ) ) {
        return;
    }
    const underground_soil_column col =
        prepare_underground_soil_column( ccb::sim::map_world( m ), omt_xy );
    place_native_underground_soil_uniform( m, gridz, col );
}

ter_str_id resolve_native_underground_soil_uniform( const ccb::sim::WorldRuntime *wr,
        point_abs_omt omt_xy, int gridz, const ter_str_id &original )
{
    static const ter_str_id rock( "t_rock" );
    static const ter_str_id sediment( "t_soil" );
    static const ter_str_id frozen_earth( "t_atlas_permafrost" );
    static const ter_str_id frozen_rock( "t_atlas_frozen_bedrock" );
    if( gridz >= 0 || !active( wr ) || ( original != rock && original != sediment ) ) {
        return original;
    }
    const point_abs_ms center = project_to<coords::ms>( omt_xy ) + point( SEEX, SEEY );
    const ground_profile ground = mapped_ground_at( center );
    const int coverage = permafrost_coverage_at( center );
    if( ground.bedrock_depth_m < 0 && coverage == 0 ) {
        return original;
    }
    const point patch = divide_xy_round_to_minus_infinity( omt_xy.raw(), 8 );
    std::uint32_t hash = ( static_cast<std::uint32_t>( patch.x ) * 3619419497U ) ^
                         ( static_cast<std::uint32_t>( patch.y ) * 19349663U );
    hash ^= hash >> 16;
    hash *= 0x7feb352dU;
    hash ^= hash >> 15;
    if( cached_terrain_rect( wr, omt_xy, 1, 1 ).front() !=
        terrain::land ) {
        return original;
    }
    const bool frozen = hash % 100 < static_cast<unsigned>( coverage );
    const bool bedrock = ground.bedrock_depth_m >= 0 &&
                         -gridz * 4 >= ground.bedrock_depth_m;
    const bool solid_rock = ground.bedrock_depth_m >= 0 ? bedrock : original == rock;
    return frozen ? ( solid_rock ? frozen_rock : frozen_earth ) :
           ( ground.bedrock_depth_m >= 0 ? ( solid_rock ? rock : sediment ) : original );
}

void prewarm_soil_atlases()
{
    ( void )get_bedrock_atlas();
    ( void )get_surficial_atlas();
    ( void )get_wetlands_atlas();
    ( void )mapped_soil_at( point_abs_ms::zero );
    ( void )permafrost_coverage_at( point_abs_ms::zero );
    ( void )cropland_coverage_at( point_abs_ms::zero );
    ( void )detailed_cropland_class_at( point_abs_omt::zero );
}

void prewarm_soil_atlases_async()
{
    ( void )ccb::sim::submit_background_compute_task( []() {
        ( void )get_bedrock_atlas();
    } );
    ( void )ccb::sim::submit_background_compute_task( []() {
        ( void )get_surficial_atlas();
        ( void )mapped_soil_at( point_abs_ms::zero );
    } );
    ( void )ccb::sim::submit_background_compute_task( []() {
        ( void )get_wetlands_atlas();
        ( void )detailed_cropland_class_at( point_abs_omt::zero );
    } );
    ( void )ccb::sim::submit_background_compute_task( []() {
        ( void )permafrost_coverage_at( point_abs_ms::zero );
        ( void )cropland_coverage_at( point_abs_ms::zero );
    } );
}

void place_native_soil( mapgendata &dat )
{
    if( dat.zlevel() > 0 || !active( ccb::sim::map_world( dat.m ) ) ) {
        return;
    }
    const point_abs_ms center = project_to<coords::ms>( dat.pos().xy() ) + point( SEEX, SEEY );
    if( dat.zlevel() < 0 ) {
        place_native_underground_soil( dat, center );
        return;
    }
    const ter_str_id soil = mapped_soil_at( center );
    if( soil == dirt ) {
        return;
    }
    std::array<std::pair<ter_id, ter_id>, soil_forms.size()> variants;
    for( size_t i = 0; i < soil_forms.size(); ++i ) {
        const auto &[suffix, base] = soil_forms[i];
        const ter_str_id local( soil.str() + std::string( suffix ) );
        variants[i] = { base.id(), local.is_valid() ? local.id() : base.id() };
    }
    for( int smx = 0; smx < 2; ++smx ) {
        for( int smy = 0; smy < 2; ++smy ) {
            submap *const sm = dat.m.get_submap_at_grid( tripoint_rel_sm( smx, smy, 0 ) );
            if( sm != nullptr && sm->is_uniform() ) {
                const ter_id terrain = sm->get_ter( point_sm_ms::zero );
                for( const auto &[base, local] : variants ) {
                    if( terrain == base && local != base ) {
                        sm->set_all_ter( local, true );
                        break;
                    }
                }
                continue;
            }
            for( int sx = 0; sx < SEEX; ++sx ) {
                for( int sy = 0; sy < SEEY; ++sy ) {
                    const point_bub_ms pos( smx * SEEX + sx, smy * SEEY + sy );
                    const ter_id terrain = ccb::domains::maps::ter( dat.m, pos );
                    for( const auto &[base, local] : variants ) {
                        if( terrain == base && local != base ) {
                            ccb::domains::maps::ter_set( dat.m, pos, local );
                            break;
                        }
                    }
                }
            }
        }
    }
}

crop_soil_properties crop_soil_at( ter_id terrain )
{
    const std::string_view id = terrain.id().str();
    const auto *form = soil_form( id );
    if( !form ) {
        return {};
    }

    // Relative to loam. Storage is plant-available water, not all water
    // retained in the soil. Drainage acts on the wetter half of the reserve.
    static constexpr std::array<std::pair<std::string_view, crop_soil_properties>, 11> profiles = {{
            { "loam", {} },
            { "sandy_loam", { 0.68, 1.0, 0.20, 0.98 } },
            { "silt_loam", { 1.22, 0.89, 0.03, 1.04 } },
            { "clay_loam", { 1.15, 0.82, 0.02, 0.97 } },
            { "heavy_clay", { 0.96, 0.62, 0.01, 0.88 } },
            { "organic", { 1.40, 0.91, 0.03, 0.94 } },
            { "gravelly", { 0.51, 1.0, 0.28, 0.90 } },
            { "calcareous", { 0.91, 0.88, 0.06, 0.94 } },
            { "prairie", { 1.33, 1.0, 0.02, 1.09 } },
            { "volcanic", { 1.20, 0.96, 0.06, 1.03 } },
            { "podzol", { 0.75, 0.94, 0.11, 0.89 } }
        }
    };
    const std::string_view texture = id.substr( soil_prefix.size(),
                                     id.size() - soil_prefix.size() - form->first.size() );
    for( const auto &[name, properties] : profiles ) {
        if( texture == name ) {
            return properties;
        }
    }
    return {};
}

ter_id canonical_soil( ter_id terrain )
{
    const std::string_view id = terrain.id().str();
    if( const auto *form = soil_form( id ) ) {
        return form->second.id();
    }
    return terrain;
}

ter_id preserve_soil( ter_id terrain, ter_id replacement )
{
    const std::string &id = terrain.id().str();
    if( const auto *form = soil_form( id ) ) {
        for( const auto &[suffix, base] : soil_forms ) {
            if( replacement == base ) {
                const ter_str_id local( id.substr( 0, id.size() - form->first.size() ) +
                                        std::string( suffix ) );
                return local.is_valid() ? local.id() : replacement;
            }
        }
    }
    return replacement;
}

ter_id tilled_soil( ter_id surface )
{
    return preserve_soil( surface, dirtmound.id() );
}

ter_id planted_soil( ter_id mound )
{
    const std::string &id = mound.id().str();
    if( const auto *form = soil_form( id ) ) {
        if( form->second != dirtmound ) {
            return mound;
        }
        return preserve_soil( mound, dirt.id() );
    }
    return dirt.id();
}

} // namespace north_america
