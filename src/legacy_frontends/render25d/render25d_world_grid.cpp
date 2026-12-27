#include "legacy_frontends/render25d/render25d_world_grid.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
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
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/weather.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"

namespace render25d
{
namespace
{

constexpr float PI_F = 3.14159265f;
constexpr int GRID_MARGIN_TILES = 10;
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

struct omt_elev_block {
    std::array<double, OMT_CORNERS_X *OMT_CORNERS_Y> metres{};
};

struct elev_cache_state {
    const WORLD *world = nullptr;
    std::string dimension;
    std::unordered_map<point_abs_omt, omt_elev_block> blocks;
};

elev_cache_state &get_elev_cache()
{
    static elev_cache_state cache;
    return cache;
}

double sample_cached_elevation( const ccb::sim::WorldRuntime *runtime,
                                const point_abs_ms &pos )
{
    elev_cache_state &cache = get_elev_cache();
    const point_abs_omt tile = project_to<coords::omt>( pos );
    auto it = cache.blocks.find( tile );
    if( it == cache.blocks.end() ) {
        if( cache.blocks.size() >= 2048 ) {
            cache.blocks.clear();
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
        it = cache.blocks.emplace( tile, block ).first;
    }
    const point_abs_ms start = project_to<coords::ms>( tile );
    const int lx = std::clamp( pos.x() - start.x(), 0, OMT_SPAN_X );
    const int ly = std::clamp( pos.y() - start.y(), 0, OMT_SPAN_Y );
    return it->second.metres[static_cast<std::size_t>( ly ) * OMT_CORNERS_X + lx];
}

struct light_candidate {
    int tx = 0;
    int ty = 0;
    float luminance = 0.0f;
    std::array<float, 3> color{ 1.0f, 0.92f, 0.78f };
    float flicker = 0.0f;
};

void compute_camera_origin( frame_25d &frame, const tripoint_bub_ms &view_p ) noexcept
{
    const float tw = static_cast<float>( std::max( frame.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( frame.tile_h, 1 ) );
    for( const sprite_25d &s : frame.sprites ) {
        if( s.z_delta == view_p.z() && s.material_flag < 0.1f ) {
            frame.grid_origin_px_x = s.dst_rect[0] - static_cast<float>( s.tile_x ) * tw;
            frame.grid_origin_px_y = s.dst_rect[1] - static_cast<float>( s.tile_y ) * th;
            return;
        }
    }
    frame.grid_origin_px_x = static_cast<float>( frame.viewport_w ) * 0.5f -
                             static_cast<float>( view_p.x() ) * tw - tw * 0.5f;
    frame.grid_origin_px_y = static_cast<float>( frame.viewport_h ) * 0.5f -
                             static_cast<float>( view_p.y() ) * th - th * 0.5f;
}

void compute_sun_and_ambient( frame_25d &frame, const level_cache &cache ) noexcept
{
    const float daylight = std::clamp( cache.natural_light_level_cache / LIGHT_AMBIENT_LIT,
                                       0.0f, 1.0f );
    const auto sun_aa = sun_azimuth_altitude( calendar::turn );
    const float az = static_cast<float>( units::to_degrees( sun_aa.first ) ) * PI_F / 180.0f;
    const float alt = static_cast<float>( units::to_degrees( sun_aa.second ) ) * PI_F / 180.0f;
    const bool sun_up = alt > 0.0f && daylight > 0.05f;
    const float visual_alt = sun_up ? std::clamp( alt, 0.35f, 0.90f ) : 0.45f;
    const float visual_az = sun_up ? az : az + PI_F;

    frame.sun_dir_x = -std::sin( visual_az ) * std::cos( visual_alt );
    frame.sun_dir_y = std::cos( visual_az ) * std::cos( visual_alt );
    frame.sun_elevation = std::sin( visual_alt );
    frame.daylight = daylight;

    // Warm golden sunlight vs cool sky-blue ambient for crisp Eastward-style separation.
    const float golden = sun_up ? std::clamp( 1.0f - ( alt / 0.65f ), 0.0f, 1.0f ) : 0.0f;
    if( sun_up ) {
        frame.sun_color = {
            1.02f + golden * 0.34f,
            0.96f + golden * 0.04f,
            0.86f - golden * 0.32f
        };
        frame.ambient_color = {
            0.28f - golden * 0.04f,
            0.34f - golden * 0.02f,
            0.48f - golden * 0.04f
        };
    } else {
        frame.sun_color = { 0.14f, 0.20f, 0.36f };
        frame.ambient_color = { 0.10f, 0.13f, 0.22f };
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
    if( ter.has_flag( ter_furn_flag::TFLAG_ROAD ) ||
        ter.has_flag( ter_furn_flag::TFLAG_RAIL ) ) {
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

void build_tile_grid_and_lights( frame_25d &frame, const map &here,
                                 const level_cache &cache, const int view_z )
{
    const float tw = static_cast<float>( std::max( frame.tile_w, 1 ) );
    const float th = static_cast<float>( std::max( frame.tile_h, 1 ) );
    const int vis_min_x = static_cast<int>( std::floor( -frame.grid_origin_px_x / tw ) );
    const int vis_min_y = static_cast<int>( std::floor( -frame.grid_origin_px_y / th ) );
    const int vis_max_x = static_cast<int>( std::ceil(
            ( static_cast<float>( frame.viewport_w ) - frame.grid_origin_px_x ) / tw ) );
    const int vis_max_y = static_cast<int>( std::ceil(
            ( static_cast<float>( frame.viewport_h ) - frame.grid_origin_px_y ) / th ) );

    const int min_x = std::clamp( vis_min_x - GRID_MARGIN_TILES, 0, MAPSIZE_X - 1 );
    const int min_y = std::clamp( vis_min_y - GRID_MARGIN_TILES, 0, MAPSIZE_Y - 1 );
    const int max_x = std::clamp( vis_max_x + GRID_MARGIN_TILES, min_x, MAPSIZE_X - 1 );
    const int max_y = std::clamp( vis_max_y + GRID_MARGIN_TILES, min_y, MAPSIZE_Y - 1 );
    const int gw = max_x - min_x + 1;
    const int gh = max_y - min_y + 1;

    frame.grid_w = gw;
    frame.grid_h = gh;
    frame.grid_min_x = min_x;
    frame.grid_min_y = min_y;
    frame.grid_origin_px_x += static_cast<float>( min_x ) * tw;
    frame.grid_origin_px_y += static_cast<float>( min_y ) * th;
    frame.grid_rgba.assign( static_cast<std::size_t>( gw * gh ) * 4, 0 );
    frame.cell_meta.assign( static_cast<std::size_t>( gw * gh ), cell_semantics_25d{} );

    const float local_thresh = std::max( cache.natural_light_level_cache + 1.8f, 4.8f );
    std::vector<light_candidate> candidates;

    for( int y = min_y; y <= max_y; ++y ) {
        for( int x = min_x; x <= max_x; ++x ) {
            const point_bub_ms pt( x, y );
            const tripoint_bub_ms tp( x, y, view_z );
            const bool opaque = cache.transparency_cache[pt] <= LIGHT_TRANSPARENCY_SOLID;
            const bool outdoors = cache.outside_cache[pt];
            const ter_t &ter = here.ter( tp ).obj();
            const bool is_tree = ter.has_flag( ter_furn_flag::TFLAG_TREE ) ||
                                 ter.id.str().find( "tree" ) != std::string::npos;
            const bool water = ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
                               ter.has_flag( ter_furn_flag::TFLAG_DEEP_WATER );
            const bool has_furn = here.has_furn( tp );
            const optional_vpart_position vp = here.veh_at( tp );
            const cell_semantics_25d sem = sample_cell_semantics(
                                               here, tp, ter, opaque, is_tree, water, has_furn, vp );

            uint8_t caster_h = 0;
            if( opaque && !is_tree ) {
                caster_h = 255;
            } else if( is_tree ) {
                caster_h = 190;
            } else if( has_furn || vp ) {
                caster_h = 115;
            }
            const bool seen = cache.seen_cache[pt] > 0.01f;

            const std::size_t cidx = static_cast<std::size_t>( ( y - min_y ) * gw + ( x - min_x ) );
            frame.cell_meta[cidx] = sem;
            const std::size_t idx = cidx * 4;
            frame.grid_rgba[idx + 0] = caster_h;
            frame.grid_rgba[idx + 1] = outdoors ? 255 : 0;
            frame.grid_rgba[idx + 2] = water ? 200 : 0;
            frame.grid_rgba[idx + 3] = seen ? 255 : 0;

            const float lum = cache.lm[pt].max();
            if( lum < local_thresh || !seen ) {
                continue;
            }
            light_candidate cand;
            cand.tx = x;
            cand.ty = y;
            cand.luminance = lum;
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

    const float origin_x0 = frame.grid_origin_px_x - static_cast<float>( min_x ) * tw;
    const float origin_y0 = frame.grid_origin_px_y - static_cast<float>( min_y ) * th;
    const tripoint_bub_ms player_pos = get_player_character().pos_bub();
    frame.player_px_x = origin_x0 + ( static_cast<float>( player_pos.x() ) + 0.5f ) * tw;
    frame.player_px_y = origin_y0 + ( static_cast<float>( player_pos.y() ) + 0.5f ) * th;
    for( const light_candidate &cand : candidates ) {
        if( frame.lights.size() >= MAX_POINT_LIGHTS ) {
            break;
        }
        bool merged = false;
        const float px = origin_x0 + ( static_cast<float>( cand.tx ) + 0.5f ) * tw;
        const float py = origin_y0 + ( static_cast<float>( cand.ty ) + 0.5f ) * th;
        for( const light_25d &existing : frame.lights ) {
            const float dx = existing.x - px;
            const float dy = existing.y - py;
            if( dx * dx + dy * dy < ( tw * 2.2f ) * ( tw * 2.2f ) ) {
                merged = true;
                break;
            }
        }
        if( merged ) {
            continue;
        }
        light_25d light;
        light.x = px;
        light.y = py;
        light.radius = std::clamp( cand.luminance * 0.65f, 3.0f, 12.0f ) * tw;
        light.intensity = std::clamp( ( cand.luminance - 2.0f ) / 10.0f, 0.35f, 1.35f );
        light.color = cand.color;
        light.flicker = cand.flicker;
        light.cast_shadows = true;
        frame.lights.push_back( light );
    }
}

void compute_weather_modulation( frame_25d &frame ) noexcept
{
    const weather_manager &weather = get_weather();
    if( !weather.weather_id.is_valid() ) {
        frame.rain_intensity = 0.0f;
        frame.snow_intensity = 0.0f;
        frame.sun_multiplier = 1.0f;
        return;
    }
    const weather_type &wt = weather.weather_id.obj();
    frame.sun_multiplier = std::clamp( wt.sun_multiplier, 0.15f, 1.0f );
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
            precip = 0.0f;
            break;
    }
    frame.rain_intensity = wt.rains ? precip : 0.0f;
    frame.snow_intensity = wt.rains ? 0.0f : precip;
    frame.sun_color[0] *= frame.sun_multiplier;
    frame.sun_color[1] *= frame.sun_multiplier;
    frame.sun_color[2] *= frame.sun_multiplier;
    frame.ambient_color[0] *= amb_mult;
    frame.ambient_color[1] *= amb_mult;
    frame.ambient_color[2] *= amb_mult;
}

void classify_terrain_cliffs( frame_25d &frame ) noexcept
{
    const int gw = frame.grid_w;
    const int gh = frame.grid_h;
    const int cw = gw + 1;
    std::vector<float> centers( static_cast<std::size_t>( gw * gh ), 0.0f );
    for( int gy = 0; gy < gh; ++gy ) {
        for( int gx = 0; gx < gw; ++gx ) {
            const std::size_t r0 = static_cast<std::size_t>( gy * cw + gx );
            const std::size_t r1 = r0 + static_cast<std::size_t>( cw );
            centers[static_cast<std::size_t>( gy * gw + gx )] =
                0.25f * ( frame.terrain_corners[r0] + frame.terrain_corners[r0 + 1] +
                          frame.terrain_corners[r1] + frame.terrain_corners[r1 + 1] );
        }
    }
    static constexpr std::array<point, 4> DIRS = { point::east, point::south, point::west, point::north };
    for( int gy = 0; gy < gh; ++gy ) {
        for( int gx = 0; gx < gw; ++gx ) {
            const std::size_t cidx = static_cast<std::size_t>( gy * gw + gx );
            if( frame.terrain_mode[cidx] != 0 ) {
                continue;
            }
            const float c_h = centers[cidx];
            for( const point &step : DIRS ) {
                const int nx = gx + step.x;
                const int ny = gy + step.y;
                if( nx < 0 || ny < 0 || nx >= gw || ny >= gh ) {
                    continue;
                }
                const float n_h = centers[static_cast<std::size_t>( ny * gw + nx )];
                if( std::abs( c_h - n_h ) >= CLIFF_HEIGHT_DIFF ) {
                    frame.terrain_mode[cidx] = 1;
                    frame.terrain_flat_y[cidx] = c_h;
                    break;
                }
            }
        }
    }
}

void populate_terrain_heightfield( frame_25d &frame, const map &here,
                                   const tripoint_bub_ms &view_p )
{
    const ccb::sim::WorldRuntime *const runtime =
        here.world() != nullptr ? here.world() : ( g ? &g->runtime() : nullptr );
    const WORLD *const world = world_generator ? world_generator->current_world : nullptr;
    const std::string dimension = g ? g->get_dimension_prefix().str() : std::string();
    elev_cache_state &cache = get_elev_cache();
    if( world != cache.world || dimension != cache.dimension ) {
        cache.blocks.clear();
        cache.world = world;
        cache.dimension = dimension;
    }

    const tripoint_abs_ms center_abs = here.get_abs( view_p );
    const tripoint_abs_ms origin_abs = here.get_abs(
                                           tripoint_bub_ms( frame.grid_min_x, frame.grid_min_y, 0 ) );
    frame.cam_abs_x = center_abs.x();
    frame.cam_abs_y = center_abs.y();
    frame.abs_origin_x = origin_abs.x();
    frame.abs_origin_y = origin_abs.y();

    const bool elev_on = north_america::elevation_active( runtime );
    const bool hd2d_on = get_option<bool>( "RENDER25D_HD2D" );
    frame.terrain_height_active = hd2d_on && get_option<bool>( "RENDER25D_TERRAIN_HEIGHT" ) &&
                                  elev_on && view_p.z() >= 0;
    frame.far_terrain_active = hd2d_on && get_option<bool>( "RENDER25D_FAR_TERRAIN" ) &&
                               view_p.z() >= 0;

    if( elev_on && view_p.z() >= 0 ) {
        if( const graded_surface *grade = here.get_surface_grade( tripoint_bub_ms( view_p.xy(), 0 ) ) ) {
            frame.terrain_ref_m = grade->centimetres / 100.0;
        } else {
            frame.terrain_ref_m = sample_cached_elevation( runtime, center_abs.xy() );
        }
    } else {
        frame.terrain_ref_m = 0.0;
    }

    if( !frame.terrain_height_active || frame.grid_w <= 0 || frame.grid_h <= 0 ) {
        return;
    }

    const int gw = frame.grid_w;
    const int gh = frame.grid_h;
    const int cw = gw + 1;
    const std::size_t cell_count = static_cast<std::size_t>( gw * gh );
    frame.terrain_corners.resize( static_cast<std::size_t>( cw * ( gh + 1 ) ) );
    frame.terrain_flat_y.assign( cell_count, std::numeric_limits<float>::quiet_NaN() );
    frame.terrain_mode.assign( cell_count, 0 );
    frame.water_depth.assign( cell_count, 0.0f );

    for( int cy = 0; cy <= gh; ++cy ) {
        for( int cx = 0; cx <= gw; ++cx ) {
            const point_abs_ms wp( origin_abs.x() + cx, origin_abs.y() + cy );
            const double metres = sample_cached_elevation( runtime, wp );
            frame.terrain_corners[static_cast<std::size_t>( cy * cw + cx )] =
                static_cast<float>( ( metres - frame.terrain_ref_m ) * TERRAIN_VERT_SCALE );
        }
    }

    for( int gy = 0; gy < gh; ++gy ) {
        for( int gx = 0; gx < gw; ++gx ) {
            const tripoint_bub_ms surf_p( frame.grid_min_x + gx, frame.grid_min_y + gy, 0 );
            const ter_t &surf_ter = here.ter( surf_p ).obj();
            const std::size_t cidx = static_cast<std::size_t>( gy * gw + gx );
            if( surf_ter.has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
                frame.water_depth[cidx] = DEEP_WATER_DEPTH;
            } else if( surf_ter.has_flag( ter_furn_flag::TFLAG_SHALLOW_WATER ) ||
                       surf_ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ||
                       surf_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER ) ) {
                frame.water_depth[cidx] = SHALLOW_WATER_DEPTH;
            }
            if( const graded_surface *grade = here.get_surface_grade( surf_p ) ) {
                frame.terrain_flat_y[cidx] = static_cast<float>(
                                                 ( grade->centimetres / 100.0 - frame.terrain_ref_m ) *
                                                 TERRAIN_VERT_SCALE );
                const bool is_transport = surf_ter.has_flag( ter_furn_flag::TFLAG_ROAD ) ||
                                          surf_ter.has_flag( ter_furn_flag::TFLAG_RAIL );
                frame.terrain_mode[cidx] = is_transport ? 2 : 1;
            }
        }
    }
    classify_terrain_cliffs( frame );
}

} // namespace

void populate_world_lighting_and_grid( frame_25d &frame, const tripoint_bub_ms &view_p )
{
    frame.view_z = view_p.z();
    compute_camera_origin( frame, view_p );
    const map &here = get_map();
    const level_cache &cache = here.get_cache_ref( view_p.z() );
    compute_sun_and_ambient( frame, cache );
    compute_weather_modulation( frame );
    build_tile_grid_and_lights( frame, here, cache, view_p.z() );
    populate_terrain_heightfield( frame, here, view_p );
}

} // namespace render25d

#endif // TILES
