#include "legacy_frontends/render25d/render25d_world_grid.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "domains/character/character.h"
#include "domains/game/worldfactory.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/level_cache.h"
#include "domains/map/lightmap.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/map/submap.h"
#include "domains/systems/calendar.h"
#include "domains/systems/calendar_queries.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace render25d
{
namespace
{

constexpr float PI_F = 3.14159265f;
constexpr int SNAP_HALF_EXTENT = 54;
constexpr std::size_t MAX_POINT_LIGHTS = 32;
constexpr float TERRAIN_LEVEL_HEIGHT = 1.38f;
constexpr double TERRAIN_VERT_SCALE = TERRAIN_LEVEL_HEIGHT / north_america::floor_height_m;
constexpr float SHALLOW_WATER_DEPTH = 0.24f;
constexpr float DEEP_WATER_DEPTH = 0.62f;
constexpr float CLIFF_HEIGHT_DIFF = 0.52f;
constexpr int OMT_SPAN_X = SEEX * 2;
constexpr int OMT_SPAN_Y = SEEY * 2;
constexpr int OMT_CORNERS_X = OMT_SPAN_X + 1;
constexpr int OMT_CORNERS_Y = OMT_SPAN_Y + 1;
constexpr int LOD_OMT_RADIUS = 24;
constexpr int LOD_FAR_RADIUS_M = 6144;
constexpr int LOD_ELEV_STEP = 96;
constexpr int LOD_FAR_WATER_STRIDE = 8;
constexpr int LOD_FAR_WATER_HALF = 32;

struct published_light {
    int tx = 0;
    int ty = 0;
    float radius_tiles = 1.0f;
    float intensity = 0.0f;
    std::array<float, 3> color{ 1.0f, 0.92f, 0.78f };
    float flicker = 0.0f;
};

struct light_candidate {
    int tx = 0;
    int ty = 0;
    float luminance = 0.0f;
    std::array<float, 3> color{ 1.0f, 0.92f, 0.78f };
    float flicker = 0.0f;
};

struct published_world_25d {
    int view_z = 0;
    int player_bub_x = 0;
    int player_bub_y = 0;
    int grid_w = 0;
    int grid_h = 0;
    int grid_min_x = 0;
    int grid_min_y = 0;
    int abs_origin_x = 0;
    int abs_origin_y = 0;
    int cam_abs_x = 0;
    int cam_abs_y = 0;
    float sun_dir_x = 0.45f;
    float sun_dir_y = -0.65f;
    float sun_elevation = 0.65f;
    float daylight = 1.0f;
    float rain_intensity = 0.0f;
    float snow_intensity = 0.0f;
    float sun_multiplier = 1.0f;
    std::array<float, 3> sun_color{ 1.0f, 0.96f, 0.86f };
    std::array<float, 3> ambient_color{ 0.28f, 0.34f, 0.48f };
    std::vector<std::uint8_t> grid_rgba;
    std::vector<cell_semantics_25d> cell_meta;
    std::vector<published_light> lights;
    bool terrain_height_active = false;
    bool far_terrain_active = false;
    double terrain_ref_m = 0.0;
    std::vector<float> terrain_corners;
    std::vector<float> terrain_flat_y;
    std::vector<std::uint8_t> terrain_mode;
    std::vector<float> water_depth;
    std::shared_ptr<const lod_world_atlas> lod_atlas;
};

struct snapshot_slot {
    std::mutex mu;
    std::shared_ptr<const published_world_25d> current;
};

snapshot_slot &get_snapshot_slot()
{
    static snapshot_slot slot;
    return slot;
}

struct omt_elev_block {
    std::array<double, OMT_CORNERS_X *OMT_CORNERS_Y> metres{};
};

struct sim_caches {
    const WORLD *world = nullptr;
    std::string dimension;
    std::unordered_map<point_abs_omt, omt_elev_block> elev_blocks;
    std::shared_ptr<const lod_world_atlas> lod_atlas;
    point_abs_omt lod_center_omt;
    bool lod_valid = false;
    bool lod_elev_on = false;
    std::uint64_t next_atlas_serial = 1;
};

sim_caches &get_sim_caches()
{
    static sim_caches c;
    return c;
}

double sample_cached_elevation( const ccb::sim::WorldRuntime *runtime,
                                const point_abs_ms &pos )
{
    sim_caches &cache = get_sim_caches();
    const point_abs_omt tile = project_to<coords::omt>( pos );
    auto it = cache.elev_blocks.find( tile );
    if( it == cache.elev_blocks.end() ) {
        if( cache.elev_blocks.size() >= 2048 ) {
            cache.elev_blocks.clear();
        }
        const point_abs_ms start = project_to<coords::ms>( tile );
        const double h00 = north_america::surface_elevation( runtime, start );
        const double h10 = north_america::surface_elevation( runtime,
                           start + point( OMT_SPAN_X, 0 ) );
        const double h01 = north_america::surface_elevation( runtime,
                           start + point( 0, OMT_SPAN_Y ) );
        const double h11 = north_america::surface_elevation( runtime,
                           start + point( OMT_SPAN_X, OMT_SPAN_Y ) );
        omt_elev_block block;
        for( int y = 0; y <= OMT_SPAN_Y; ++y ) {
            const double fy = static_cast<double>( y ) / OMT_SPAN_Y;
            for( int x = 0; x <= OMT_SPAN_X; ++x ) {
                const double fx = static_cast<double>( x ) / OMT_SPAN_X;
                const double top = h00 + ( h10 - h00 ) * fx;
                const double bot = h01 + ( h11 - h01 ) * fx;
                block.metres[static_cast<std::size_t>( y ) * OMT_CORNERS_X + x] =
                    top + ( bot - top ) * fy;
            }
        }
        it = cache.elev_blocks.emplace( tile, block ).first;
    }
    const point_abs_ms start = project_to<coords::ms>( tile );
    const int lx = std::clamp( pos.x() - start.x(), 0, OMT_SPAN_X );
    const int ly = std::clamp( pos.y() - start.y(), 0, OMT_SPAN_Y );
    return it->second.metres[static_cast<std::size_t>( ly ) * OMT_CORNERS_X + lx];
}

bool contains_sv( const std::string_view text, const std::string_view needle ) noexcept
{
    return text.find( needle ) != std::string_view::npos;
}

std::uint8_t classify_omt_biome( const north_america::terrain wk, const std::string_view id ) noexcept
{
    if( wk == north_america::terrain::ocean ) {
        return 1;
    }
    if( wk == north_america::terrain::lake ) {
        return 2;
    }
    if( wk == north_america::terrain::river ) {
        return 3;
    }
    if( contains_sv( id, "ocean" ) || contains_sv( id, "sea" ) ||
        contains_sv( id, "lake" ) || contains_sv( id, "river" ) ||
        contains_sv( id, "pond" ) ) {
        return 2;
    }
    if( contains_sv( id, "forest" ) || contains_sv( id, "woods" ) ||
        contains_sv( id, "orchard" ) || contains_sv( id, "grove" ) ) {
        return 4;
    }
    if( contains_sv( id, "swamp" ) || contains_sv( id, "marsh" ) ||
        contains_sv( id, "bog" ) || contains_sv( id, "wetland" ) ) {
        return 5;
    }
    if( contains_sv( id, "road" ) || contains_sv( id, "highway" ) ||
        contains_sv( id, "bridge" ) || contains_sv( id, "street" ) ) {
        return 6;
    }
    if( contains_sv( id, "apt" ) || contains_sv( id, "apartment" ) ||
        contains_sv( id, "office" ) || contains_sv( id, "hospital" ) ||
        contains_sv( id, "hotel" ) || contains_sv( id, "tower" ) ||
        contains_sv( id, "bank" ) || contains_sv( id, "police" ) ||
        contains_sv( id, "lab" ) || contains_sv( id, "prison" ) ||
        contains_sv( id, "courthouse" ) || contains_sv( id, "college" ) ||
        contains_sv( id, "univ" ) || contains_sv( id, "condo" ) ||
        contains_sv( id, "highrise" ) || contains_sv( id, "skyscraper" ) ) {
        return 10;
    }
    if( contains_sv( id, "store" ) || contains_sv( id, "shop" ) ||
        contains_sv( id, "mall" ) || contains_sv( id, "school" ) ||
        contains_sv( id, "factory" ) || contains_sv( id, "warehouse" ) ||
        contains_sv( id, "church" ) || contains_sv( id, "restaurant" ) ||
        contains_sv( id, "gas" ) || contains_sv( id, "bar" ) ||
        contains_sv( id, "cafe" ) || contains_sv( id, "library" ) ||
        contains_sv( id, "fire_station" ) || contains_sv( id, "gym" ) ||
        contains_sv( id, "clinic" ) || contains_sv( id, "pharmacy" ) ||
        contains_sv( id, "hardware" ) || contains_sv( id, "grocery" ) ||
        contains_sv( id, "supermarket" ) || contains_sv( id, "s_" ) ) {
        return 9;
    }
    if( contains_sv( id, "house" ) || contains_sv( id, "cabin" ) ||
        contains_sv( id, "garage" ) || contains_sv( id, "trailer" ) ||
        contains_sv( id, "farm" ) || contains_sv( id, "barn" ) ||
        contains_sv( id, "shelter" ) || contains_sv( id, "evac" ) ||
        contains_sv( id, "motel" ) ) {
        return 7;
    }
    if( contains_sv( id, "parking" ) || contains_sv( id, "urban" ) ||
        contains_sv( id, "concrete" ) || contains_sv( id, "plaza" ) ) {
        return 8;
    }
    return 0;
}

std::uint8_t sample_far_water_ocean( const lod_world_atlas &atlas, const point_abs_omt &omt ) noexcept
{
    if( atlas.far_water.empty() || atlas.far_water_w <= 0 || atlas.far_water_h <= 0 ) {
        return 0;
    }
    const int fx = static_cast<int>( std::lround( static_cast<double>( omt.x() - atlas.far_water_origin_x ) /
                                                  static_cast<double>( atlas.far_water_stride ) ) );
    const int fy = static_cast<int>( std::lround( static_cast<double>( omt.y() - atlas.far_water_origin_y ) /
                                                  static_cast<double>( atlas.far_water_stride ) ) );
    const int cx = std::clamp( fx, 0, atlas.far_water_w - 1 );
    const int cy = std::clamp( fy, 0, atlas.far_water_h - 1 );
    return atlas.far_water[static_cast<std::size_t>( cy * atlas.far_water_w + cx )];
}

void fill_lod_atlas_far_layers( lod_world_atlas &atlas, const point_abs_omt &center_omt,
                                const bool elev_on, const bool na_active )
{
    if( na_active ) {
        atlas.far_water_stride = LOD_FAR_WATER_STRIDE;
        atlas.far_water_origin_x = center_omt.x() - LOD_FAR_WATER_HALF * LOD_FAR_WATER_STRIDE;
        atlas.far_water_origin_y = center_omt.y() - LOD_FAR_WATER_HALF * LOD_FAR_WATER_STRIDE;
        atlas.far_water_w = LOD_FAR_WATER_HALF * 2 + 1;
        atlas.far_water_h = LOD_FAR_WATER_HALF * 2 + 1;
        const std::vector<north_america::terrain> far_w = north_america::raster(
                    point_abs_omt( atlas.far_water_origin_x, atlas.far_water_origin_y ),
                    atlas.far_water_w, atlas.far_water_h, LOD_FAR_WATER_STRIDE, /*chart=*/true );
        atlas.far_water.resize( far_w.size(), 0 );
        for( std::size_t i = 0; i < far_w.size(); ++i ) {
            atlas.far_water[i] = far_w[i] == north_america::terrain::ocean ? 1
                                 : ( far_w[i] == north_america::terrain::lake ? 2
                                     : ( far_w[i] == north_america::terrain::river ? 3 : 0 ) );
        }
    }

    const point_abs_ms center_ms = project_to<coords::ms>( center_omt ) +
                                   point( OMT_SPAN_X / 2, OMT_SPAN_Y / 2 );
    atlas.elev_origin_x = center_ms.x() - LOD_FAR_RADIUS_M;
    atlas.elev_origin_y = center_ms.y() - LOD_FAR_RADIUS_M;
    atlas.elev_w = ( LOD_FAR_RADIUS_M * 2 ) / LOD_ELEV_STEP + 1;
    atlas.elev_h = ( LOD_FAR_RADIUS_M * 2 ) / LOD_ELEV_STEP + 1;
    atlas.elev_m.assign( static_cast<std::size_t>( atlas.elev_w * atlas.elev_h ), 0.0f );
    if( !elev_on ) {
        return;
    }
    for( int ey = 0; ey < atlas.elev_h; ++ey ) {
        for( int ex = 0; ex < atlas.elev_w; ++ex ) {
            const point_abs_ms abs_p( atlas.elev_origin_x + ex * LOD_ELEV_STEP,
                                      atlas.elev_origin_y + ey * LOD_ELEV_STEP );
            const point_abs_omt omt = project_to<coords::omt>( abs_p );
            const bool is_ocean = sample_far_water_ocean( atlas, omt ) == 1;
            const float h = is_ocean ? 0.0f
                            : static_cast<float>( north_america::dem_elevation( abs_p ).value_or( 0.0 ) );
            atlas.elev_m[static_cast<std::size_t>( ey * atlas.elev_w + ex )] = h;
        }
    }
}

std::shared_ptr<const lod_world_atlas> ensure_sim_lod_atlas(
    const ccb::sim::WorldRuntime *runtime,
    const point_abs_omt &center_omt,
    const bool elev_on,
    const bool na_active )
{
    sim_caches &sc = get_sim_caches();
    if( sc.lod_valid && sc.lod_atlas && sc.lod_elev_on == elev_on &&
        std::abs( center_omt.x() - sc.lod_center_omt.x() ) < 8 &&
        std::abs( center_omt.y() - sc.lod_center_omt.y() ) < 8 ) {
        return sc.lod_atlas;
    }
    auto atlas = std::make_shared<lod_world_atlas>();
    atlas->serial = sc.next_atlas_serial++;
    atlas->omt_origin_x = center_omt.x() - LOD_OMT_RADIUS;
    atlas->omt_origin_y = center_omt.y() - LOD_OMT_RADIUS;
    atlas->omt_w = LOD_OMT_RADIUS * 2 + 1;
    atlas->omt_h = LOD_OMT_RADIUS * 2 + 1;
    atlas->elev_active = elev_on;
    atlas->elev_step = LOD_ELEV_STEP;
    const point_abs_omt omt_min( atlas->omt_origin_x, atlas->omt_origin_y );

    std::vector<north_america::terrain> water;
    if( na_active ) {
        water = north_america::cached_terrain_rect( runtime, omt_min, atlas->omt_w, atlas->omt_h );
    }
    const std::size_t omt_cells = static_cast<std::size_t>( atlas->omt_w * atlas->omt_h );
    atlas->biome.resize( omt_cells, 0 );
    for( int dy = 0; dy < atlas->omt_h; ++dy ) {
        for( int dx = 0; dx < atlas->omt_w; ++dx ) {
            const std::size_t i = static_cast<std::size_t>( dy * atlas->omt_w + dx );
            const north_america::terrain wk = water.empty() ? north_america::terrain::land : water[i];
            const oter_id &om_ter = overmap_buffer.ter_existing(
                                        tripoint_abs_omt( omt_min + point( dx, dy ), 0 ) );
            atlas->biome[i] = classify_omt_biome( wk, om_ter.id().str() );
        }
    }

    fill_lod_atlas_far_layers( *atlas, center_omt, elev_on, na_active );
    sc.lod_atlas = atlas;
    sc.lod_center_omt = center_omt;
    sc.lod_elev_on = elev_on;
    sc.lod_valid = true;
    return atlas;
}

void fill_sun_and_weather( published_world_25d &out, const level_cache &cache ) noexcept
{
    const float daylight = std::clamp( cache.natural_light_level_cache / LIGHT_AMBIENT_LIT,
                                       0.0f, 1.0f );
    const auto sun_aa = sun_azimuth_altitude( calendar::turn );
    const float az = static_cast<float>( units::to_degrees( sun_aa.first ) ) * PI_F / 180.0f;
    const float alt = static_cast<float>( units::to_degrees( sun_aa.second ) ) * PI_F / 180.0f;
    const bool sun_up = alt > 0.0f && daylight > 0.05f;
    const float visual_alt = sun_up ? std::clamp( alt, 0.35f, 0.90f ) : 0.45f;
    const float visual_az = sun_up ? az : az + PI_F;

    out.sun_dir_x = -std::sin( visual_az ) * std::cos( visual_alt );
    out.sun_dir_y = std::cos( visual_az ) * std::cos( visual_alt );
    out.sun_elevation = std::sin( visual_alt );
    out.daylight = daylight;

    const float golden = sun_up ? std::clamp( 1.0f - ( alt / 0.65f ), 0.0f, 1.0f ) : 0.0f;
    if( sun_up ) {
        out.sun_color = { 1.02f + golden * 0.34f, 0.96f + golden * 0.04f, 0.86f - golden * 0.32f };
        out.ambient_color = { 0.28f - golden * 0.04f, 0.34f - golden * 0.02f, 0.48f - golden * 0.04f };
    } else {
        out.sun_color = { 0.14f, 0.20f, 0.36f };
        out.ambient_color = { 0.10f, 0.13f, 0.22f };
    }

    const weather_manager &weather = get_weather();
    if( !weather.weather_id.is_valid() ) {
        return;
    }
    const weather_type &wt = weather.weather_id.obj();
    out.sun_multiplier = std::clamp( wt.sun_multiplier, 0.15f, 1.0f );
    const float amb_mult = std::clamp( wt.light_multiplier, 0.45f, 1.0f );
    float precip = 0.0f;
    switch( wt.precip ) {
        case precip_class::very_light:
            precip = 0.30f;
            break;
        case precip_class::light:
            precip = 0.60f;
            break;
        case precip_class::heavy:
            precip = 1.00f;
            break;
        default:
            break;
    }
    out.rain_intensity = wt.rains ? precip : 0.0f;
    out.snow_intensity = wt.rains ? 0.0f : precip;
    for( int i = 0; i < 3; ++i ) {
        out.sun_color[i] *= out.sun_multiplier;
        out.ambient_color[i] *= amb_mult;
    }
}

cell_semantics_25d sample_cell_semantics( const map &here, const tripoint_bub_ms &tp,
        const ter_t &ter, const bool opaque, const bool is_tree, const bool water,
        const bool has_furn, const optional_vpart_position &vp ) noexcept
{
    cell_semantics_25d sem{};
    if( ter.has_flag( ter_furn_flag::TFLAG_WALL ) ||
        ter.has_flag( ter_furn_flag::TFLAG_CONNECT_WITH_WALL ) ) {
        sem.ter_flags |= ter_sem::WALL;
    }
    if( ter.has_flag( ter_furn_flag::TFLAG_WINDOW ) ) {
        sem.ter_flags |= ter_sem::WINDOW;
    }
    if( ter.has_flag( ter_furn_flag::TFLAG_DOOR ) ) {
        sem.ter_flags |= ter_sem::DOOR;
    }
    if( is_tree ) {
        sem.ter_flags |= ter_sem::TREE;
    }
    if( water ) {
        sem.ter_flags |= ter_sem::WATER;
    }
    if( ter.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
        sem.ter_flags |= ter_sem::DEEP_WATER;
    }
    if( ter.has_flag( ter_furn_flag::TFLAG_ROAD ) || ter.has_flag( ter_furn_flag::TFLAG_RAIL ) ) {
        sem.ter_flags |= ter_sem::ROAD;
    }
    if( opaque ) {
        sem.ter_flags |= ter_sem::OPAQUE;
    }
    if( has_furn ) {
        const furn_t &furn = here.furn( tp ).obj();
        sem.furn_flags |= furn_sem::HAS_FURN;
        if( furn.has_flag( ter_furn_flag::TFLAG_FLAT_SURF ) ) {
            sem.furn_flags |= furn_sem::FLAT_SURF;
        }
        if( furn.has_flag( ter_furn_flag::TFLAG_MOUNTABLE ) ) {
            sem.furn_flags |= furn_sem::MOUNTABLE;
        }
        if( furn.has_flag( ter_furn_flag::TFLAG_CONTAINER ) ) {
            sem.furn_flags |= furn_sem::CONTAINER;
        }
        if( !furn.has_flag( ter_furn_flag::TFLAG_TRANSPARENT ) ) {
            sem.furn_flags |= furn_sem::OPAQUE;
        }
    }
    if( vp ) {
        sem.veh_flags |= veh_sem::HAS_VEH;
        if( vp.part_with_feature( VPFLAG_ROOF, true ).has_value() ) {
            sem.veh_flags |= veh_sem::ROOF;
        }
        if( vp.part_with_feature( VPFLAG_OPAQUE, true ).has_value() ) {
            sem.veh_flags |= veh_sem::OPAQUE;
        }
        if( vp.part_with_feature( VPFLAG_WINDOW, true ).has_value() ) {
            sem.veh_flags |= veh_sem::WINDOW;
        }
        if( vp.part_with_feature( VPFLAG_BOARDABLE, true ).has_value() ) {
            sem.veh_flags |= veh_sem::BOARDABLE;
        }
        if( vp.part_with_feature( VPFLAG_WHEEL, true ).has_value() ) {
            sem.veh_flags |= veh_sem::WHEEL;
        }
    }
    return sem;
}

void classify_terrain_cliffs( published_world_25d &out ) noexcept
{
    const int gw = out.grid_w;
    const int gh = out.grid_h;
    const int cw = gw + 1;
    std::vector<float> centers( static_cast<std::size_t>( gw * gh ), 0.0f );
    for( int gy = 0; gy < gh; ++gy ) {
        for( int gx = 0; gx < gw; ++gx ) {
            const std::size_t r0 = static_cast<std::size_t>( gy * cw + gx );
            const std::size_t r1 = r0 + static_cast<std::size_t>( cw );
            centers[static_cast<std::size_t>( gy * gw + gx )] =
                0.25f * ( out.terrain_corners[r0] + out.terrain_corners[r0 + 1] +
                          out.terrain_corners[r1] + out.terrain_corners[r1 + 1] );
        }
    }
    static constexpr std::array<point, 4> DIRS = { point::east, point::south, point::west, point::north };
    for( int gy = 0; gy < gh; ++gy ) {
        for( int gx = 0; gx < gw; ++gx ) {
            const std::size_t cidx = static_cast<std::size_t>( gy * gw + gx );
            if( out.terrain_mode[cidx] != 0 ) {
                continue;
            }
            const float c_h = centers[cidx];
            for( const point &step : DIRS ) {
                const int nx = gx + step.x;
                const int ny = gy + step.y;
                if( nx < 0 || ny < 0 || nx >= gw || ny >= gh ) {
                    continue;
                }
                if( std::abs( c_h - centers[static_cast<std::size_t>( ny * gw + nx )] ) >= CLIFF_HEIGHT_DIFF ) {
                    out.terrain_mode[cidx] = 1;
                    out.terrain_flat_y[cidx] = c_h;
                    break;
                }
            }
        }
    }
}

void fill_published_grid_and_lights( published_world_25d &out, const map &here,
                                     const level_cache &cache, const tripoint_bub_ms &view_p )
{
    const int min_x = std::clamp( view_p.x() - SNAP_HALF_EXTENT, 0, MAPSIZE_X - 1 );
    const int min_y = std::clamp( view_p.y() - SNAP_HALF_EXTENT, 0, MAPSIZE_Y - 1 );
    const int max_x = std::clamp( view_p.x() + SNAP_HALF_EXTENT, min_x, MAPSIZE_X - 1 );
    const int max_y = std::clamp( view_p.y() + SNAP_HALF_EXTENT, min_y, MAPSIZE_Y - 1 );
    const int gw = max_x - min_x + 1;
    const int gh = max_y - min_y + 1;

    out.grid_w = gw;
    out.grid_h = gh;
    out.grid_min_x = min_x;
    out.grid_min_y = min_y;
    out.grid_rgba.assign( static_cast<std::size_t>( gw * gh ) * 4, 0 );
    out.cell_meta.assign( static_cast<std::size_t>( gw * gh ), cell_semantics_25d{} );

    const float local_thresh = std::max( cache.natural_light_level_cache + 1.8f, 4.8f );
    std::vector<light_candidate> candidates;

    for( int y = min_y; y <= max_y; ++y ) {
        for( int x = min_x; x <= max_x; ++x ) {
            const point_bub_ms pt( x, y );
            const tripoint_bub_ms tp( x, y, view_p.z() );
            const bool opaque = cache.transparency_cache[pt] <= LIGHT_TRANSPARENCY_SOLID;
            const bool outdoors = cache.outside_cache[pt];
            const ter_t &ter = here.ter( tp ).obj();
            const bool is_tree = ter.has_flag( ter_furn_flag::TFLAG_TREE ) ||
                                 ter.id.str().find( "tree" ) != std::string::npos;
            const bool water = ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
                               ter.has_flag( ter_furn_flag::TFLAG_DEEP_WATER );
            const bool has_furn = here.has_furn( tp );
            const optional_vpart_position vp = here.veh_at( tp );
            const std::size_t cidx = static_cast<std::size_t>( ( y - min_y ) * gw + ( x - min_x ) );
            out.cell_meta[cidx] = sample_cell_semantics(
                                      here, tp, ter, opaque, is_tree, water, has_furn, vp );

            const uint8_t caster_h = ( opaque && !is_tree ) ? 255 : ( is_tree ? 190 : ( ( has_furn || vp ) ? 115 : 0 ) );
            const bool seen = cache.seen_cache[pt] > 0.01f;
            const std::size_t idx = cidx * 4;
            out.grid_rgba[idx + 0] = caster_h;
            out.grid_rgba[idx + 1] = outdoors ? 255 : 0;
            out.grid_rgba[idx + 2] = water ? 200 : 0;
            out.grid_rgba[idx + 3] = seen ? 255 : 0;

            const float lum = cache.lm[pt].max();
            if( lum < local_thresh || !seen ) {
                continue;
            }
            light_candidate cand{ x, y, lum, { 1.0f, 0.92f, 0.78f }, 0.0f };
            const light_color_rgb &col = cache.light_color_cache[pt];
            if( col.is_colored() ) {
                const float peak = std::max( { col.r, col.g, col.b, 0.001f } );
                cand.color = { col.r / peak, col.g / peak, col.b / peak };
            }
            if( here.get_field_intensity( tp, fd_fire ) > 0 ) {
                cand.flicker = 1.0f;
                if( !col.is_colored() ) {
                    cand.color = { 1.0f, 0.62f, 0.24f };
                }
            }
            candidates.push_back( cand );
        }
    }

    std::sort( candidates.begin(), candidates.end(),
    []( const light_candidate & a, const light_candidate & b ) {
        return a.luminance > b.luminance;
    } );
    for( const light_candidate &cand : candidates ) {
        if( out.lights.size() >= MAX_POINT_LIGHTS ) {
            break;
        }
        bool merged = false;
        for( const published_light &ex : out.lights ) {
            const float dx = static_cast<float>( ex.tx - cand.tx );
            const float dy = static_cast<float>( ex.ty - cand.ty );
            if( dx * dx + dy * dy < 2.2f * 2.2f ) {
                merged = true;
                break;
            }
        }
        if( !merged ) {
            out.lights.push_back( {
                cand.tx, cand.ty,
                std::clamp( cand.luminance * 0.65f, 3.0f, 12.0f ),
                std::clamp( ( cand.luminance - 2.0f ) / 10.0f, 0.35f, 1.35f ),
                cand.color, cand.flicker
            } );
        }
    }
}

void fill_published_heightfield( published_world_25d &out, const map &here,
                                 const tripoint_bub_ms &view_p )
{
    const ccb::sim::WorldRuntime *const runtime =
        here.world() != nullptr ? here.world() : ( g ? &g->runtime() : nullptr );
    const WORLD *const world = world_generator ? world_generator->current_world : nullptr;
    const std::string dimension = g ? g->get_dimension_prefix().str() : std::string();
    sim_caches &sc = get_sim_caches();
    if( world != sc.world || dimension != sc.dimension ) {
        sc.elev_blocks.clear();
        sc.lod_atlas.reset();
        sc.lod_valid = false;
        sc.world = world;
        sc.dimension = dimension;
    }

    const tripoint_abs_ms center_abs = here.get_abs( view_p );
    const tripoint_abs_ms origin_abs = here.get_abs(
                                           tripoint_bub_ms( out.grid_min_x, out.grid_min_y, 0 ) );
    out.cam_abs_x = center_abs.x();
    out.cam_abs_y = center_abs.y();
    out.abs_origin_x = origin_abs.x();
    out.abs_origin_y = origin_abs.y();

    const bool na_active = north_america::active( runtime );
    const bool elev_on = north_america::elevation_active( runtime );
    const bool hd2d_on = get_option<bool>( "RENDER25D_HD2D" );
    out.terrain_height_active = hd2d_on && get_option<bool>( "RENDER25D_TERRAIN_HEIGHT" ) &&
                                elev_on && view_p.z() >= 0;
    out.far_terrain_active = hd2d_on && get_option<bool>( "RENDER25D_FAR_TERRAIN" ) &&
                             view_p.z() >= 0;

    if( elev_on && view_p.z() >= 0 ) {
        if( const graded_surface *grade = here.get_surface_grade( tripoint_bub_ms( view_p.xy(), 0 ) ) ) {
            out.terrain_ref_m = grade->centimetres / 100.0;
        } else {
            out.terrain_ref_m = sample_cached_elevation( runtime, center_abs.xy() );
        }
    }
    if( out.far_terrain_active ) {
        out.lod_atlas = ensure_sim_lod_atlas(
                            runtime, project_to<coords::omt>( center_abs.xy() ), elev_on, na_active );
    }
    if( !out.terrain_height_active || out.grid_w <= 0 || out.grid_h <= 0 ) {
        return;
    }

    const int gw = out.grid_w;
    const int gh = out.grid_h;
    const int cw = gw + 1;
    const std::size_t cell_count = static_cast<std::size_t>( gw * gh );
    out.terrain_corners.resize( static_cast<std::size_t>( cw * ( gh + 1 ) ) );
    out.terrain_flat_y.assign( cell_count, std::numeric_limits<float>::quiet_NaN() );
    out.terrain_mode.assign( cell_count, 0 );
    out.water_depth.assign( cell_count, 0.0f );

    for( int cy = 0; cy <= gh; ++cy ) {
        for( int cx = 0; cx <= gw; ++cx ) {
            const double m = sample_cached_elevation(
                                 runtime, point_abs_ms( origin_abs.x() + cx, origin_abs.y() + cy ) );
            out.terrain_corners[static_cast<std::size_t>( cy * cw + cx )] =
                static_cast<float>( ( m - out.terrain_ref_m ) * TERRAIN_VERT_SCALE );
        }
    }
    for( int gy = 0; gy < gh; ++gy ) {
        for( int gx = 0; gx < gw; ++gx ) {
            const tripoint_bub_ms surf_p( out.grid_min_x + gx, out.grid_min_y + gy, 0 );
            const ter_t &surf_ter = here.ter( surf_p ).obj();
            const std::size_t cidx = static_cast<std::size_t>( gy * gw + gx );
            if( surf_ter.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
                out.water_depth[cidx] = DEEP_WATER_DEPTH;
            } else if( surf_ter.has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER ) ||
                       surf_ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
                       surf_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER ) ) {
                out.water_depth[cidx] = SHALLOW_WATER_DEPTH;
            }
            if( const graded_surface *grade = here.get_surface_grade( surf_p ) ) {
                out.terrain_flat_y[cidx] = static_cast<float>(
                                               ( grade->centimetres / 100.0 - out.terrain_ref_m ) *
                                               TERRAIN_VERT_SCALE );
                const bool is_transport = surf_ter.has_flag( ter_furn_flag::TFLAG_ROAD ) ||
                                          surf_ter.has_flag( ter_furn_flag::TFLAG_RAIL );
                out.terrain_mode[cidx] = is_transport ? 2 : 1;
            }
        }
    }
    classify_terrain_cliffs( out );
}

void compute_camera_origin( const frame_25d &frame, const tripoint_bub_ms &view_p,
                            float &origin_x0, float &origin_y0 ) noexcept
{
    const float tw = static_cast<float>( std::max( frame.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( frame.tile_h, 1 ) );
    for( const sprite_25d &s : frame.sprites ) {
        if( s.z_delta == view_p.z() && s.material_flag < 0.1f ) {
            origin_x0 = s.dst_rect[0] - static_cast<float>( s.tile_x ) * tw;
            origin_y0 = s.dst_rect[1] - static_cast<float>( s.tile_y ) * th;
            return;
        }
    }
    origin_x0 = static_cast<float>( frame.viewport_w ) * 0.5f -
                static_cast<float>( view_p.x() ) * tw - tw * 0.5f;
    origin_y0 = static_cast<float>( frame.viewport_h ) * 0.5f -
                static_cast<float>( view_p.y() ) * th - th * 0.5f;
}

} // namespace

void publish_world_snapshot( const map &here, const Character &player,
                             const tripoint_bub_ms &view_p )
{
    auto snap = std::make_shared<published_world_25d>();
    snap->view_z = view_p.z();
    const tripoint_bub_ms ppos = player.pos_bub();
    snap->player_bub_x = ppos.x();
    snap->player_bub_y = ppos.y();
    const level_cache &cache = here.get_cache_ref( view_p.z() );
    fill_sun_and_weather( *snap, cache );
    fill_published_grid_and_lights( *snap, here, cache, view_p );
    fill_published_heightfield( *snap, here, view_p );

    snapshot_slot &slot = get_snapshot_slot();
    std::lock_guard<std::mutex> lock( slot.mu );
    slot.current = std::move( snap );
}

void clear_world_snapshot()
{
    snapshot_slot &slot = get_snapshot_slot();
    std::lock_guard<std::mutex> lock( slot.mu );
    slot.current.reset();
}

void populate_world_lighting_and_grid( frame_25d &frame, const tripoint_bub_ms &view_p )
{
    std::shared_ptr<const published_world_25d> snap;
    {
        snapshot_slot &slot = get_snapshot_slot();
        std::lock_guard<std::mutex> lock( slot.mu );
        snap = slot.current;
    }
    frame.view_z = view_p.z();
    const float tw = static_cast<float>( std::max( frame.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( frame.tile_h, 1 ) );
    float origin_x0 = 0.0f;
    float origin_y0 = 0.0f;
    compute_camera_origin( frame, view_p, origin_x0, origin_y0 );
    if( !snap ) {
        frame.grid_origin_px_x = origin_x0;
        frame.grid_origin_px_y = origin_y0;
        frame.player_px_x = origin_x0 + ( static_cast<float>( view_p.x() ) + 0.5f ) * tw;
        frame.player_px_y = origin_y0 + ( static_cast<float>( view_p.y() ) + 0.5f ) * th;
        return;
    }

    frame.grid_w = snap->grid_w;
    frame.grid_h = snap->grid_h;
    frame.grid_min_x = snap->grid_min_x;
    frame.grid_min_y = snap->grid_min_y;
    frame.grid_origin_px_x = origin_x0 + static_cast<float>( snap->grid_min_x ) * tw;
    frame.grid_origin_px_y = origin_y0 + static_cast<float>( snap->grid_min_y ) * th;
    frame.player_px_x = origin_x0 + ( static_cast<float>( snap->player_bub_x ) + 0.5f ) * tw;
    frame.player_px_y = origin_y0 + ( static_cast<float>( snap->player_bub_y ) + 0.5f ) * th;
    frame.abs_origin_x = snap->abs_origin_x;
    frame.abs_origin_y = snap->abs_origin_y;
    frame.cam_abs_x = snap->cam_abs_x;
    frame.cam_abs_y = snap->cam_abs_y;

    frame.sun_dir_x = snap->sun_dir_x;
    frame.sun_dir_y = snap->sun_dir_y;
    frame.sun_elevation = snap->sun_elevation;
    frame.daylight = snap->daylight;
    frame.sun_color = snap->sun_color;
    frame.ambient_color = snap->ambient_color;
    frame.rain_intensity = snap->rain_intensity;
    frame.snow_intensity = snap->snow_intensity;
    frame.sun_multiplier = snap->sun_multiplier;

    frame.grid_rgba = snap->grid_rgba;
    frame.cell_meta = snap->cell_meta;
    frame.terrain_height_active = snap->terrain_height_active;
    frame.far_terrain_active = snap->far_terrain_active;
    frame.terrain_ref_m = snap->terrain_ref_m;
    frame.terrain_corners = snap->terrain_corners;
    frame.terrain_flat_y = snap->terrain_flat_y;
    frame.terrain_mode = snap->terrain_mode;
    frame.water_depth = snap->water_depth;
    frame.lod_atlas = snap->lod_atlas;

    frame.lights.clear();
    frame.lights.reserve( snap->lights.size() );
    for( const published_light &pl : snap->lights ) {
        light_25d l;
        l.x = origin_x0 + ( static_cast<float>( pl.tx ) + 0.5f ) * tw;
        l.y = origin_y0 + ( static_cast<float>( pl.ty ) + 0.5f ) * th;
        l.radius = pl.radius_tiles * tw;
        l.intensity = pl.intensity;
        l.color = pl.color;
        l.flicker = pl.flicker;
        l.cast_shadows = true;
        frame.lights.push_back( l );
    }
}

} // namespace render25d

#endif // TILES
