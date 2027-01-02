#include "legacy_frontends/render3d/render3d.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <bitset>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_properties.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <imgui/imgui.h>

#include "avatar.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/character/mutation.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_render_view.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/game/worldfactory.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/items/itype.h"
#include "domains/map/current_map.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/level_cache.h"
#include "domains/map/lightmap.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_memory.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/map/maptile_fwd.h"
#include "domains/map/point.h"
#include "domains/map/submap.h"
#include "domains/map/tileray.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/color.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/filesystem.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/vehicles/vehicle_render_plan.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render3d/render3d_context.h"
#include "legacy_frontends/render3d/render3d_distant_terrain.h"
#include "legacy_frontends/render3d/render3d_far_blocks.h"
#include "legacy_frontends/render3d/render3d_far_sidecar.h"
#include "legacy_frontends/render3d/render3d_instances.h"
#include "legacy_frontends/render3d/render3d_internal.h"
#include "legacy_frontends/render3d/render3d_math_geometry.h"
#include "legacy_frontends/render3d/render3d_pipelines.h"
#include "legacy_frontends/render3d/render3d_scene_uploads.h"
#include "legacy_frontends/render3d/render3d_subtile_picking.h"
#include "legacy_frontends/render3d/render3d_targets.h"
#include "legacy_frontends/render3d/render3d_terrain_height.h"
#include "legacy_frontends/render3d/render3d_terrain_traits.h"
#include "legacy_frontends/sdl/cata_shader.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/font_loader.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_lighting.h"
#include "legacy_frontends/sdl/tile_category.h"
#include "session/multiplayer/mp_gamestate.h"
#include "domains/creatures/monster_weather_dormancy.h"

static const ter_str_id ter_t_soil( "t_soil" );

namespace render3d
{

namespace detail
{

terrain_height_state g_terrain_height;
terrain_grid_gather g_terrain_grid;
uint64_t g_water_instances = 0;
std::vector<smooth_lighting::lightmap_texel> g_light_pixels;
std::array<uint64_t, OVERMAP_LAYERS> g_light_generations{};
bool g_light_tint = true;
float g_light_vision_threshold = -1.0f;
weather_mask_state g_weather_mask;
context g_ctx;
frame_slot *g_recording_slot = nullptr;
bool g_available = false;
SDL_Renderer *g_probed_renderer = nullptr;
float g_yaw = 0.78539816f;
float g_pitch = -0.96f;
float g_cam_dist = 14.0f;
bool g_mouse_captured = false;
bool g_same_level_only = false;
uint64_t g_creature_caster_hash = 0;
bool g_cursor_dither_enabled = true;
SDL_FRect g_dest = { 0.0f, 0.0f, 0.0f, 0.0f };
vec3 g_eye{ 0.0f, 0.0f, 0.0f };
vec3 g_basis_r{ 1.0f, 0.0f, 0.0f };
vec3 g_basis_u{ 0.0f, 1.0f, 0.0f };
vec3 g_basis_f{ 0.0f, 0.0f, 1.0f };
float g_fov_y = 40.0f * 3.14159265f / 180.0f;
float g_aspect = 1.0f;
tripoint_bub_ms g_center;
bool g_cam_valid = false;
point g_last_mouse = point::north_west;
std::vector<game_cursor_entry> g_game_cursors;
pointer_redraw_state g_pointer_redraw;
float g_emit_logical_z = std::numeric_limits<float>::quiet_NaN();
bool g_shadow_only_gather = false;
frame_profile g_profile;
sprite_info g_cliff_sprite;
std::array<float, 3> g_cliff_color = { 1.0f, 1.0f, 1.0f };
uint64_t g_structure_traits_generation = 0;
std::vector<subtile_skin_instance> g_subtile_skins;
uint64_t g_far_memory_epoch = 0;

} // namespace detail

using namespace detail;

namespace
{

// The scene is gathered in one pass to preserve tile and layer ordering.
// NOLINTNEXTLINE(readability-function-size)
int gather_instances( cata_tiles *tiles, const tripoint_bub_ms &center,
                      std::vector<instance_bucket> &buckets, size_t &bucket_count,
                      std::vector<decal_instance> &decals,
                      std::vector<decal_instance> &panels,
                      const view_frustum &frustum, const view_frustum *caster_frustum )
{
    map &here = get_map();
    g_shadow_only_gather = false;
    g_water_instances = 0;
    terrain_grid_begin_frame( here.get_abs( center ).xy() );
    // The far LOD's per-shape data only depends on the tileset and the season.
    {
        uint64_t traits_generation = reinterpret_cast<uintptr_t>( sprite_cache_tileset().get() );
        traits_generation = ( traits_generation ^
                              static_cast<uint64_t>( season_of_year( calendar::turn ) ) ) *
                            TERRAIN_GRID_HASH_PRIME;
        traits_generation = ( traits_generation ^
                              static_cast<uint64_t>( foliage_season_of_year( calendar::turn ) ) ) *
                            TERRAIN_GRID_HASH_PRIME;
        if( traits_generation != g_structure_traits_generation ) {
            structure_traits_cache_store().clear();
            g_structure_traits_generation = traits_generation;
        }
    }
    sprite_lookup_3d cliff_layers;
    lookup_sprite_layers_3d( tiles, "t_soil", TILE_CATEGORY::TERRAIN, center,
                             SUBTILE_EDGE, 1, true, cliff_layers );
    if( !cliff_layers.fg_tex ) {
        lookup_sprite_layers_3d( tiles, "t_dirt", TILE_CATEGORY::TERRAIN, center,
                                 SUBTILE_EDGE, 1, true, cliff_layers );
    }
    g_cliff_sprite = cliff_layers.fg;
    if( cliff_layers.fg_tex ) {
        g_cliff_color = { 1.0f, 1.0f, 1.0f };
    } else {
        g_cliff_sprite.atlas = nullptr;
        terrain_color( ter_t_soil.is_valid() ? ter_id( ter_t_soil ).to_i() : 0,
                       g_cliff_color[0], g_cliff_color[1], g_cliff_color[2] );
    }
    g_emit_logical_z = std::numeric_limits<float>::quiet_NaN();
    bucket_count = 0;
    decals.clear();
    panels.clear();
    g_subtile_skins.clear();
    static bucket_index_map bucket_index;
    bucket_index.clear();
    bucket_key last_bucket_key{ -1, nullptr };
    size_t last_bucket_index = 0;
    auto bucket_for = [&]( const int mode, SDL_Texture * atlas ) -> decltype( auto ) {
        const bucket_key key{ mode, atlas };
        if( last_bucket_index < bucket_count && last_bucket_key == key ) {
            // Parentheses preserve the reference return with decltype(auto).
            return ( buckets[last_bucket_index].data ); // NOLINT(cata-redundant-parentheses)
        }
        const auto it = bucket_index.find( key );
        if( it != bucket_index.end() ) {
            last_bucket_key = key;
            last_bucket_index = it->second;
            // Parentheses preserve the reference return with decltype(auto).
            return ( buckets[it->second].data ); // NOLINT(cata-redundant-parentheses)
        }
        const size_t index = bucket_count++;
        bucket_index[key] = index;
        if( index < buckets.size() ) {
            instance_bucket &bucket = buckets[index];
            bucket.mode = mode;
            bucket.atlas = atlas;
            bucket.data.clear();
        } else {
            buckets.push_back( instance_bucket{ mode, atlas, {} } );
        }
        last_bucket_key = key;
        last_bucket_index = index;
        // Parentheses preserve the reference return with decltype(auto).
        return ( buckets[index].data ); // NOLINT(cata-redundant-parentheses)
    };
    // total instances pushed (all kinds), capped at the buffer capacity
    int count = 0;
    // per-vehicle whole-shell hide verdict (TP-20): approaching ANY tile of a
    // vehicle hides the whole vehicle's shell; many tiles of the same vehicle
    // re-ask the same question every frame, so cache it per gather
    static std::unordered_map<const vehicle *, bool> veh_shell_hidden;
    veh_shell_hidden.clear();
    // camera forward on the ground plane, to stack the item highlight behind the item
    const float fwd_x = std::cos( g_yaw );
    const float fwd_y = std::sin( g_yaw );

    const int cz = center.z();
    avatar &you = get_avatar();
    const tripoint_bub_ms upos = you.pos_bub();
    const tripoint_bub_ms observer_pos = ccb::domains::maps::observer_position( here, you );
    const level_cache &center_cache = here.get_cache_ref( cz );
    // update_visibility_cache refreshes downward from center.z through the
    // observer's Z range. Lower caches are stale, matching map memory's range.
    const int lowest_vis_z = std::max( std::min( cz, observer_pos.z() -
                                       ccb::domains::maps::observer_z_range( here, you ) ), here.min_z() );
    // per-tile visibility, exactly when 2D draws the real tile: LOW/LIT/BRIGHT
    // are the lit levels map::get_visibility maps to CLEAR. everything else
    // draws memory or a vision-effect tile in 2D, so 3D must not show it
    const auto tile_visible = []( const level_cache & c, const tripoint_bub_ms & q ) {
        const lit_level ll = c.visibility_cache[q.x()][q.y()];
        return ll == lit_level::LOW || ll == lit_level::LIT || ll == lit_level::BRIGHT;
    };
    // Night vision keeps the classic per-tile light value expected by its
    // reference palette.  Ordinary 3D instances stay untone-mapped here: the
    // fragment shader samples continuous map light per pixel instead, avoiding
    // a second tile-quantized brightness multiply.
    struct tile_tone {
        float shade = 1.0f;   // brightness multiplier
        // 1 = full color, 0 = grayscale; in a night vision frame this slot
        // instead carries the tile light (0..1) the NV look dims by
        float sat = 1.0f;
    };
    const bool nv_tint = nv_tint_active();
    const auto tone_from_light = [nv_tint]( const float light ) {
        const float shade = smooth_lighting::shadow_shade +
                            ( 1.0f - smooth_lighting::shadow_shade ) * light;
        // Ordinary 3D lighting reads the continuous per-pixel light texture.
        // Keep the classic per-tile tone only for night vision, whose reference
        // palette explicitly consumes the tile light through instance alpha.
        return tile_tone{ nv_tint ? shade : 1.0f,
                          nv_tint ? std::clamp( light, 0.0f, 1.0f ) : 1.0f };
    };
    const visibility_variables &vis_vars = here.get_visibility_variables_cache();
    // upper levels are not refreshed by update_visibility_cache (it stops at
    // center.z), so their lit level is computed on the spot with
    // map::apparent_light_at, the same function the 2D visibility cache is
    // built from. a tile no avatar/camera cast reached and no clairvoyance can
    // light is certainly invisible; this also keeps upper levels, which the
    // cast hides behind their own floor/roof (shadowcasting floor_block),
    // nearly free.
    const auto upper_lit_at = [&]( const level_cache & c, const tripoint_bub_ms & q ) {
        if( c.seen_cache[q.x()][q.y()] <= 0.0f && c.camera_cache[q.x()][q.y()] <= 0.0f &&
            vis_vars.u_clairvoyance <= 0 && !vis_vars.clairvoyance_field ) {
            return lit_level::BLANK;
        }
        return ccb::domains::maps::apparent_light_at( here, q, vis_vars );
    };
    // tile light tone from its lit level, the same model 2D's smooth lighting
    // uses (smooth_lighting::classify_light_cell + data/shaders/lit.frag)
    const auto tone_for = [&]( const level_cache & c, const tripoint_bub_ms & q,
    const lit_level ll, const bool wall_surface = false ) {
        const float apparent = smooth_lighting::needs_apparent_light( ll )
                               ? ccb::domains::maps::apparent_light_helper( c, q, wall_surface ).apparent_light : 0.0f;
        return tone_from_light( smooth_lighting::classify_light_cell(
                                    ll, apparent, vis_vars.vision_threshold ).light );
    };
    const auto structure_traits_for = [&]( const ter_t & t, const tripoint_bub_ms & p,
    const std::array<ter_id, 4> &neighborhood ) -> const structure_traits & {
        const terrain_class &tc = terrain_class_of( t );
        const ter_id id( t.id );
        const bool no_floor = t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
        const bool draw_floor = !no_floor && !tc.skip_untextured;
        const bool is_tree = tc.tree;
        const bool is_shrub = tc.shrub;
        const bool is_panel = tc.door_or_window || tc.wall_opening;
        const bool is_fence = !is_panel && tc.thin_obstacle;
        const bool is_upright = tc.upright_equipment;
        const bool is_wall = !is_tree && !is_shrub && !is_panel && !is_fence &&
        !is_upright && t.movecost == 0;
        const bool plain_floor = draw_floor && !is_tree && !is_shrub && !is_panel && !is_fence &&
        !is_upright && !is_wall;
        int subtile = is_wall ? SUBTILE_EDGE : -1;
        int rota = is_wall ? 1 : 0;
        if( plain_floor )
        {
            char connections = 0;
            char rotation_targets = CHAR_MAX;
            if( t.rotate_to_groups.any() ) {
                rotation_targets = 0;
            }
            for( int i = 0; i < 4; ++i ) {
                const ter_id neighbor = neighborhood[i];
                if( !neighbor ) {
                    continue;
                }
                if( t.connect_to_groups.any() ) {
                    if( neighbor->in_connect_groups( t.connect_to_groups ) ) {
                        connections += 1 << i;
                    }
                } else if( neighbor == id ) {
                    connections += 1 << i;
                }
                if( t.rotate_to_groups.any() &&
                    neighbor->in_connect_groups( t.rotate_to_groups ) ) {
                    rotation_targets += 1 << i;
                }
            }
            ccb::domains::maps::get_rotation_and_subtile( connections, rotation_targets, rota, subtile );
        }
        // One cached variant per terrain shape. The low bytes cover the no-subtile
        // sentinel, all MULTITILE_TYPE values and map's extended unconnected rotations.
        const uint64_t cache_key = ( static_cast<uint64_t>( static_cast<uint32_t>( id.to_i() ) ) << 16 ) |
                                   ( static_cast<uint64_t>( subtile + 1 ) << 8 ) |
                                   static_cast<uint64_t>( rota & 0xFF );
        structure_traits_cache &cache = structure_traits_cache_store();
        if( const auto cached = cache.find( cache_key ); cached != cache.end() )
        {
            structure_traits &traits = cached->second;
            if( g_recording_slot && traits.retained_serial != g_recording_slot->serial ) {
                retain_frame_texture( traits.fg_owner );
                retain_frame_texture( traits.bg_owner );
                traits.retained_serial = g_recording_slot->serial;
            }
            return traits;
        }
        structure_traits traits;
        traits.no_floor = no_floor;
        traits.draw_floor = draw_floor;
        traits.is_tree = is_tree;
        traits.is_shrub = is_shrub;
        traits.water_depth = tc.water_depth;
        traits.is_water = traits.water_depth > 0.0f;
        traits.is_wall = is_wall;
        traits.sun_transparent = tc.sun_transparent( is_panel, traits.is_wall );
        traits.sun_portal = traits.sun_transparent && is_panel;
        sprite_lookup_3d layers;
        lookup_sprite_layers_3d( tiles, id.id().str(), TILE_CATEGORY::TERRAIN, p,
                                 subtile, rota, traits.is_wall, layers, "", std::nullopt, false,
                                 &traits.fg_owner, &traits.bg_owner );
        traits.ground_sprite = layers.bg_tex ? layers.bg : layers.fg;
        traits.ground_background = layers.bg_tex;
        traits.ground_rot4 = layers.bg_tex ? 0 : layers.fg_rot4;
        traits.ground_sprite.u0 = traits.ground_sprite.gu0;
        traits.ground_sprite.v0 = traits.ground_sprite.gv0;
        traits.ground_sprite.u1 = traits.ground_sprite.gu1;
        traits.ground_sprite.v1 = traits.ground_sprite.gv1;
        traits.object_sprite = layers.fg;
        const auto color_for = [&t]( const sprite_info & spr )
        {
            const float base = spr.atlas ? 1.0f : 0.45f;
            std::array<float, 3> color{ base * 0.78f, base * 0.88f, base };
            if( !spr.atlas ) {
                grade_fallback_color( t.color_grading, color[0], color[1], color[2] );
            }
            return color;
        };
        traits.ground_color = color_for( traits.ground_sprite );
        traits.object_color = color_for( traits.object_sprite );
        traits.floor_overlay = plain_floor && layers.bg_tex && layers.fg_tex;
        return cache.emplace( cache_key, std::move( traits ) ).first->second;
    };
    // Structural LOD uses the near renderer's bg/fg layering and connection
    // shapes, but keeps one sprite variant per terrain shape.
    const auto gather_structure_tile = [&]( const ter_t & t, const tripoint_bub_ms & p,
                                            const point d, float wz, const graded_surface * grade,
    const std::array<ter_id, 4> &neighborhood ) -> bool {
        g_emit_logical_z = wz;
        wz += terrain_height_offset( here.get_abs( p ), grade );
        const bool deform_floor = terrain_height_enabled() && p.z() == 0;
        const terrain_class &tc = terrain_class_of( t );
        const structure_traits &traits = structure_traits_for( t, p, neighborhood );
        if( traits.no_floor && !traits.is_tree && !traits.is_shrub )
        {
            return false;
        }
        bool drew = false;
        if( traits.draw_floor && count < MAX_DRAW_INSTANCES )
        {
            const auto &color = traits.ground_color;
            const bool separate_water_surface = deform_floor && traits.is_water && traits.floor_overlay;
            if( deform_floor && traits.is_water ) {
                sprite_info bed_sprite = traits.ground_background ? traits.ground_sprite :
                g_cliff_sprite;
                bed_sprite.u0 = bed_sprite.gu0;
                bed_sprite.v0 = bed_sprite.gv0;
                bed_sprite.u1 = bed_sprite.gu1;
                bed_sprite.v1 = bed_sprite.gv1;
                const auto &bed_color = traits.ground_background ? color : g_cliff_color;
                push_grid_ground( d.x, d.y, bed_sprite, bed_color[0], bed_color[1], bed_color[2],
                0, false, 1.0f, false, true, {}, false, grade, false, traits.water_depth );
            }
            if( separate_water_surface ) {
                // The foreground below is the sole surface. The old background
                // plane would occlude every wave trough just 0.005 units down.
            } else if( deform_floor && !traits.is_water ) {
                push_grid_ground( d.x, d.y, traits.ground_sprite, color[0], color[1], color[2],
                                  traits.ground_rot4, false, 1.0f, false, true, {}, false, grade,
                                  grade != nullptr && terrain_transport_surface( t ) );
            } else if( deform_floor ) {
                std::vector<float> &v = bucket_for( MODE_FLATQUAD, traits.ground_sprite.atlas );
                push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                                   wz - 0.001f, 1.0f, 1.0f, 1.0f, traits.ground_sprite,
                                   color[0], color[1], color[2], true, traits.ground_rot4 );
                if( traits.is_water ) {
                    mark_water_surface( v );
                }
                mark_terrain_height( v );
            } else {
                std::vector<float> &v = bucket_for( MODE_BOX, traits.ground_sprite.atlas );
                push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                                   wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK,
                                   traits.ground_sprite, color[0], color[1], color[2], true,
                                   traits.ground_rot4 );
            }
            if( !separate_water_surface ) {
                ++count;
            }
            drew = true;
        }
        if( traits.floor_overlay && count < MAX_DRAW_INSTANCES )
        {
            const auto &color = traits.object_color;
            std::vector<float> &v = bucket_for( MODE_FLATQUAD, traits.object_sprite.atlas );
            push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                               wz + 0.004f, 1.0f, 1.0f, 1.0f, traits.object_sprite,
                               color[0], color[1], color[2] );
            if( deform_floor ) {
                if( traits.is_water ) {
                    mark_water_surface( v );
                }
                mark_terrain_height( v );
            }
            ++count;
            drew = true;
        }
        if( traits.is_wall && count < MAX_DRAW_INSTANCES )
        {
            const auto &color = traits.object_color;
            std::vector<float> &v = bucket_for( MODE_BOX, traits.object_sprite.atlas );
            push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ), wz,
                               1.0f, 1.0f, WALL_HEIGHT, traits.object_sprite,
                               color[0], color[1], color[2], true );
            mark_sun_transparent( v, traits.sun_transparent, traits.sun_portal );
            mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
            ++count;
            drew = true;
        }
        if( ( traits.is_tree || traits.is_shrub ) && count < MAX_DRAW_INSTANCES )
        {
            const float height = traits.is_shrub ? SHRUB_HEIGHT : TREE_HEIGHT;
            const auto &color = traits.object_color;
            std::vector<float> &v = bucket_for( MODE_XQUAD, traits.object_sprite.atlas );
            push_lod_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                               wz - height * traits.object_sprite.base_drop, 1.0f, 1.0f, height,
                               traits.object_sprite, color[0], color[1], color[2],
                               traits.object_sprite.atlas == nullptr );
            ++count;
            drew = true;
        }
        return drew;
    };
    const uint64_t seen_generation = here.seen_generation();
    static const WORLD *los_world = nullptr;
    static std::string los_dimension;
    static std::optional<tripoint_abs_ms> los_origin;
    static uint64_t los_generation = 0;
    static std::unordered_map<tripoint_abs_ms, bool> los_cache;
    const WORLD *current_world = world_generator ? world_generator->current_world : nullptr;
    const std::string current_dimension = g ? g->get_dimension_prefix().str() : std::string();
    const tripoint_abs_ms current_origin = here.get_abs( observer_pos );
    if( los_world != current_world || los_dimension != current_dimension ||
        los_origin != current_origin || los_generation != seen_generation ) {
        los_world = current_world;
        los_dimension = current_dimension;
        los_origin = current_origin;
        los_generation = seen_generation;
        los_cache.clear();
    }
    const bool has_sight_range = you.sight_range( here.ambient_light_at( observer_pos ) ) >=
                                 MAX_VIEW_DISTANCE;
    const auto gray_los_visible = [&]( const tripoint_abs_ms & target ) {
        if( !has_sight_range ) {
            return false;
        }
        const auto cached = los_cache.find( target );
        if( cached != los_cache.end() ) {
            ++g_profile.far_los_hits;
            return cached->second;
        }
        ++g_profile.far_los_calls;
        const auto cache_result = [&]( const bool visible ) {
            los_cache.emplace( target, visible );
            return visible;
        };
        const tripoint_bub_ms target_bub = here.get_bub( target );
        const point d( target_bub.x() - observer_pos.x(), target_bub.y() - observer_pos.y() );
        const int steps = std::max( std::abs( d.x ), std::abs( d.y ) );
        if( steps == 0 ) {
            return cache_result( true );
        }
        const level_cache &sight_cache = here.get_cache_ref( observer_pos.z() );
        for( int i = 1; i <= steps; ++i ) {
            const point xy( observer_pos.x() + static_cast<int>( std::lround(
                                static_cast<double>( d.x ) * i / steps ) ),
                            observer_pos.y() + static_cast<int>( std::lround(
                                        static_cast<double>( d.y ) * i / steps ) ) );
            const point relative = xy - point( observer_pos.x(), observer_pos.y() );
            if( relative.x * relative.x + relative.y * relative.y > VIEW_RADIUS * VIEW_RADIUS ) {
                break;
            }
            const tripoint_bub_ms p( xy.x, xy.y, observer_pos.z() );
            if( !here.inbounds( p ) ||
                ( sight_cache.seen_cache[xy.x][xy.y] <= 0.0f &&
                  sight_cache.camera_cache[xy.x][xy.y] <= 0.0f ) ) {
                return cache_result( false );
            }
        }
        return cache_result( true );
    };
    // sprite-less tiles (fields) fall back to the tileset's ASCII symbol, drawn
    // from the shared TTF glyph atlas and tinted with the entity color (the
    // same curses-style fallback 2D uses)
    const auto glyph_sprite = [&]( const char32_t cp, sprite_info & out ) -> bool {
        if( !g_ctx.glyph_tex )
        {
            return false;
        }
        const uint32_t c = static_cast<uint32_t>( cp );
        const int gc = ( c > 32 && c <= 126 ) ? static_cast<int>( c ) - 32 : '?' - 32;
        out = sprite_info{};
        out.atlas = g_ctx.glyph_tex;
        out.u0 = ( gc % 16 ) * g_ctx.glyph_cell_w / static_cast<float>( g_ctx.glyph_atlas_w );
        const int glyph_row = gc / 16;
        out.v0 = glyph_row * g_ctx.glyph_cell_h / static_cast<float>( g_ctx.glyph_atlas_h );
        out.u1 = out.u0 + g_ctx.glyph_cell_w / static_cast<float>( g_ctx.glyph_atlas_w );
        out.v1 = out.v0 + g_ctx.glyph_cell_h / static_cast<float>( g_ctx.glyph_atlas_h );
        out.aspect = g_ctx.glyph_cell_h > 0
                     ? static_cast<float>( g_ctx.glyph_cell_w ) / g_ctx.glyph_cell_h : 1.0f;
        return true;
    };
    // render every z-level: per-level rules (seen-only below, roof mode above,
    // open air skipped) keep the cost proportional to what actually exists
    const int zmin = here.min_z();
    const int zmax = here.max_z();

    // dollhouse cutout: a column whose view-level tile is seen, indoors and
    // walkable gets a translucent roof, so interiors show from inside. limited
    // to a radius around the player — distant interiors keep their opaque roof
    constexpr int DOLLHOUSE_RADIUS = 12;
    std::array<bool, REGION_SIZE *REGION_SIZE> dollhouse{};
    {
        const point pd( upos.x() - center.x(), upos.y() - center.y() );
        for( int dy = -REGION_RADIUS; dy <= REGION_RADIUS; ++dy ) {
            for( int dx = -REGION_RADIUS; dx <= REGION_RADIUS; ++dx ) {
                const tripoint_bub_ms p = center + tripoint( dx, dy, 0 );
                if( !here.inbounds( p ) || !tile_in_frusta( frustum, caster_frustum, point( dx, dy ), 0.0f ) ) {
                    continue;
                }
                const point r = point( dx, dy ) - pd;
                if( r.x * r.x + r.y * r.y <= DOLLHOUSE_RADIUS * DOLLHOUSE_RADIUS &&
                    tile_visible( center_cache, p ) &&
                    !center_cache.outside_cache[p.x()][p.y()] &&
                    here.move_cost( p ) > 0 ) {
                    dollhouse[( dy + REGION_RADIUS ) * REGION_SIZE + ( dx + REGION_RADIUS )] = true;
                }
            }
        }
    }

    // ---- memory layer (2D's memory map) ------------------------------------
    // View-level tiles the avatar cannot see right now draw what it remembers
    // of them instead of the fog slab, exactly where 2D draws its memory
    // overlay. Only memorized data is read here: the live map may have changed
    // since the tile was last seen, and drawing that would leak it.
    // lookup_sprite_layers_3d supplies the cross-frame single-variant cache;
    // multi-variant remembered tiles still resolve with their position seed.
    const auto memory_lookup = [&]( const std::string & id, const TILE_CATEGORY cat,
                                    const tripoint_bub_ms & p, const int subtile,
    const int rota, const bool force ) -> sprite_lookup_3d {
        sprite_lookup_3d l;
        lookup_sprite_layers_3d( tiles, id, cat, p, subtile, rota, force, l );
        return l;
    };
    const auto push_fog_slab = [&]( const point d, const float wz ) {
        std::vector<float> &v = bucket_for( MODE_BOX, nullptr );
        push_instance( v, static_cast<float>( d.x ), static_cast<float>( d.y ),
                       wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK, sprite_info{},
                       0.02f, 0.02f, 0.028f, true, 0, false, -1.0f, false,
                       nv_tint ? 0.0f : 1.0f );
        ++count;
    };
    // draws one tile from the avatar's map memory; returns true when it drew
    // (or deliberately left open) the tile, false to fall back to the fog slab.
    // with_furniture is false above the view level: remembered floors and walls
    // read as structure there, while remembered furniture would only clutter
    // the cross-level view.
    const auto gather_memory_tile = [&]( const tripoint_bub_ms & p, const point d,
    float wz, const bool with_furniture, const graded_surface *grade = nullptr ) -> bool {
        g_emit_logical_z = wz;
        wz += grade ? terrain_height_offset( here.get_abs( p ), grade ) :
        terrain_height_offset( here, p );
        const graded_surface *active_grade = grade ? grade : terrain_grade_at( here, p );
        const bool deform_floor = terrain_height_enabled() && p.z() == 0;
        const int &dx = d.x;
        const int &dy = d.y;
        const memorized_tile &mt = ccb::domains::character::get_memorized_tile( get_avatar(),  here.get_abs( p ) );
        const std::string &mem_ter = mt.get_ter_id();
        const std::string &dec_id = mt.get_dec_id();
        if( mem_ter.empty() && dec_id.empty() )
        {
            return false;
        }
        // the one decoration slot holds furniture ("f_"), a trap ("tr_") or a
        // vehicle part ("vp_"); 3D renders furniture only, as it does live
        const bool has_furn = !dec_id.empty() && dec_id.rfind( "f_", 0 ) == 0;
        furn_str_id fid;
        if( has_furn )
        {
            fid = furn_str_id( dec_id );
        }
        const bool furn_ok = has_furn && fid.is_valid();
        const auto push_memory_furniture = [&]()
        {
            if( !furn_ok || !with_furniture || count >= MAX_DRAW_INSTANCES ) {
                return;
            }
            // 2D's memory draw feeds the stored subtile/rotation back in
            const sprite_lookup_3d fl = memory_lookup( dec_id, TILE_CATEGORY::FURNITURE, p,
                                        mt.get_dec_subtile(), mt.get_dec_rotation(), false );
            // locked/alarmed furniture whose tileset splits bg=body /
            // fg=indicator (key or alarm icon) draws both layers, as 2D does
            const bool layered = fl.bg_tex && wants_layered_face( furn_id( fid ).obj() );
            const sprite_info &fspr = layered ? fl.bg : fl.fg;
            const bool ftex = layered ? fl.bg_tex : fl.fg_tex;
            float fr = 1.0f;
            float fg = 1.0f;
            float fb = 1.0f;
            if( !ftex ) {
                terrain_color( furn_id( fid ).to_i() * 31 + 7, fr, fg, fb );
                grade_fallback_color( fid->color_grading, fr, fg, fb );
            }
            const float fw = FURN_QUAD_HEIGHT * std::clamp( fspr.aspect, 0.5f, 2.0f );
            const bool flat = flat_furniture( fid.obj() );
            if( flat ) {
                std::vector<float> &v = bucket_for( MODE_FLATQUAD_DECAL,
                                                    ftex ? fspr.atlas : nullptr );
                push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                               wz + 0.004f, 1.0f, 1.0f, 1.0f, fspr, fr, fg, fb,
                               false, fl.fg_rot4, false, -1.0f, false, 1.0f, true );
            } else {
                std::vector<float> &v = bucket_for( MODE_BILLBOARD_SNAP,
                                                    ftex ? fspr.atlas : nullptr );
                push_instance( v, dx + 0.5f, dy + 0.5f,
                               wz - FURN_QUAD_HEIGHT * fspr.base_drop,
                               fw, FURN_QUAD_HEIGHT, 1.0f, fspr, fr, fg, fb,
                               false, 0, false, -1.0f, false, 1.0f, true );
            }
            ++count;
            if( !flat && layered && fl.fg_tex && count < MAX_DRAW_INSTANCES ) {
                // the indicator rides the body's exact quad, a hair toward the
                // camera so the strict depth test never drops it
                std::vector<float> &vo = bucket_for( MODE_BILLBOARD_SNAP, fl.fg.atlas );
                push_instance( vo, dx + 0.5f - fwd_x * 0.02f, dy + 0.5f - fwd_y * 0.02f,
                               wz - FURN_QUAD_HEIGHT * fspr.base_drop,
                               fw, FURN_QUAD_HEIGHT, 1.0f, fl.fg,
                               1.0f, 1.0f, 1.0f,
                               false, 0, false, -1.0f, false, 1.0f, true );
                ++count;
            }
        };

        const ter_str_id tid( mem_ter );
        if( mem_ter.empty() || !tid.is_valid() )
        {
            // stale memory id (content removed): nothing faithful to draw
            if( furn_ok && with_furniture ) {
                push_fog_slab( point( dx, dy ), wz );
                push_memory_furniture();
                return true;
            }
            return !furn_ok;
        }
        const ter_t &t = *tid;
        const terrain_class &tc = terrain_class_of( t );
        const int ter_int = ter_id( tid ).to_i();
        if( t.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) )
        {
            // remembered open air stays open, as the live path draws it; a
            // remembered decoration still gets its dark backdrop
            if( !dec_id.empty() && with_furniture ) {
                push_fog_slab( point( dx, dy ), wz );
                push_memory_furniture();
            }
            return true;
        }

        const bool is_tree = tc.tree;
        const bool is_shrub = tc.shrub;
        // doorways (open doors, empty frames) render exactly like closed
        // panels: the fg sprite stands on a thin slab over the bg (or t_floor
        // fallback) ground, and the inherited lintel caps the wall line
        const bool is_opening = tc.wall_opening;
        const bool is_panel = tc.door_or_window || is_opening;
        const bool is_empty_frame = is_panel && tc.empty_frame;
        const bool is_fence = !is_panel && tc.thin_obstacle;
        const bool is_flat_utility = is_fence && tc.flat_utility( p.z() );
        const bool is_upright_equipment = tc.upright_equipment;
        const bool is_wall = !is_tree && !is_shrub && !is_panel && !is_fence &&
                             !is_upright_equipment && t.movecost == 0;
        const bool sun_transparent = tc.sun_transparent( is_panel, is_wall );
        const bool plain_floor = !is_tree && !is_shrub && !is_panel && !is_fence &&
                                 !is_wall && !is_upright_equipment;
        // an edge segment's stored rotation is 0 for a N-S wall line and 1 for
        // an E-W one (cata_tiles::get_rotation_and_subtile)
        const bool ew_line = ( ( mt.get_ter_rotation() % 2 ) + 2 ) % 2 == 1;

        int lookup_subtile = -1;
        int lookup_rota = 0;
        bool force_rota = false;
        if( plain_floor || is_tree || is_shrub || is_flat_utility || is_upright_equipment )
        {
            // 2D's memory draw uses the stored subtile and rotation as-is
            lookup_subtile = mt.get_ter_subtile();
            lookup_rota = mt.get_ter_rotation();
        } else
        {
            lookup_subtile = SUBTILE_EDGE;
            lookup_rota = ( is_wall || is_fence ) ? 1 : ( ew_line ? 1 : 0 );
            force_rota = true;
        }
        const sprite_lookup_3d tl = memory_lookup( mem_ter, TILE_CATEGORY::TERRAIN, p,
                                    lookup_subtile, lookup_rota, force_rota );
        // a subtile without its own bg falls back to the base tile's bg
        sprite_info bspr = tl.bg;
        bool btex = tl.bg_tex;
        if( !btex && lookup_subtile != -1 )
        {
            const sprite_lookup_3d base_l = memory_lookup( mem_ter, TILE_CATEGORY::TERRAIN, p,
                                            -1, lookup_rota, false );
            if( base_l.bg_tex ) {
                bspr = base_l.bg;
                btex = true;
            }
        }
        // locked/alarmed doors and windows whose tileset splits the face into
        // layers: bg is the board/glass and fg only an indicator (key / alarm
        // icon); both layers stand on the panel and the floor falls back to
        // t_floor
        const bool is_window_panel = tc.str_window && !tc.str_door;
        const bool layered_face = is_panel && !is_empty_frame && btex && !is_opening &&
                                  wants_layered_face( t );
        // diagnostic: remembered door-family classification trace, once per id
        if( is_panel || tc.str_locked )
        {
            static std::unordered_set<std::string> logged_mem_doors;
            if( logged_mem_doors.size() < 300 && logged_mem_doors.insert( mem_ter ).second ) {
                write_status( std::string( "memdoor: " ) + mem_ter +
                              " panel=" + std::to_string( is_panel ? 1 : 0 ) +
                              " opening=" + std::to_string( wall_opening( t ) ? 1 : 0 ) +
                              " layered=" + std::to_string( layered_face ? 1 : 0 ) +
                              " wall=" + std::to_string( is_wall ? 1 : 0 ) +
                              " strlock=" + std::to_string( tc.str_locked ? 1 : 0 ) +
                              " ftex=" + std::to_string( tl.fg_tex ? 1 : 0 ) +
                              " bg=" + std::to_string( btex ? 1 : 0 ) +
                              " ew=" + std::to_string( ew_line ? 1 : 0 ) );
            }
        }
        // doors and windows stand on a floor the tileset doesn't supply
        static const std::string t_floor_id = "t_floor";
        sprite_info dfspr;
        bool dtex = false;
        if( is_panel && ( !btex || layered_face ) )
        {
            const sprite_lookup_3d dl = memory_lookup( t_floor_id, TILE_CATEGORY::TERRAIN, p,
                                        -1, 0, false );
            if( dl.fg_tex ) {
                dfspr = dl.fg;
                dtex = true;
            }
        }
        const sprite_info &ground_spr = ( btex && !layered_face ) ? bspr
                                        : ( dtex ? dfspr : tl.fg );
        const bool ground_tex = ( btex && !layered_face ) || dtex ||
                                ( tl.fg_tex && plain_floor );
        const int ground_rot4 = ( !btex && !dtex ) ? tl.fg_rot4 : 0;
        float gr = 1.0f;
        float gg = 1.0f;
        float gb = 1.0f;
        if( !ground_tex )
        {
            terrain_color( ter_int, gr, gg, gb );
            grade_fallback_color( t.color_grading, gr, gg, gb );
        }
        if( plain_floor && !btex && !dtex && ground_spr.has_transparency )
        {
            std::vector<float> &v = bucket_for( MODE_FLATQUAD,
                                                ground_tex ? ground_spr.atlas : nullptr );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                           wz - 0.001f, 1.0f, 1.0f, 1.0f, ground_spr, gr, gg, gb,
                           false, ground_rot4, false, -1.0f, false, 1.0f, true );
            if( deform_floor ) {
                mark_terrain_height( v );
            }
            ++count;
        } else if( !is_empty_frame && ( !is_flat_utility || ground_tex ) &&
                   ( ground_tex || !tc.skip_untextured ) )
        {
            // Horizontal objects without a bg must not acquire an unrelated
            // hash-colored floor box beneath their textured top and silhouette.
            sprite_info gspr = ground_spr;
            gspr.u0 = ground_spr.gu0;
            gspr.v0 = ground_spr.gv0;
            gspr.u1 = ground_spr.gu1;
            gspr.v1 = ground_spr.gv1;
            if( !ground_tex ) {
                gspr.atlas = nullptr;
            }
            if( deform_floor ) {
                push_grid_ground( dx, dy, gspr, gr, gg, gb, ground_rot4, false, 1.0f, true,
                                  false, {}, false, active_grade,
                                  active_grade != nullptr && terrain_transport_surface( t ) );
            } else {
                std::vector<float> &v = bucket_for( MODE_BOX, ground_tex ? gspr.atlas : nullptr );
                push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                               wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK, gspr,
                               gr, gg, gb, true, ground_rot4, false, -1.0f, false, 1.0f, true );
            }
            ++count;
        }

        const sprite_info &fspr = tl.fg;
        const bool ftex = tl.fg_tex;
        float or_ = 1.0f;
        float og = 1.0f;
        float ob = 1.0f;
        if( !ftex )
        {
            terrain_color( ter_int, or_, og, ob );
            grade_fallback_color( t.color_grading, or_, og, ob );
        }
        // the wall sprite clamping a panel or backing a doorway's lintel:
        // consecutive doors/windows/openings are one run, scanned along the
        // wall line to the first wall at either end
        const auto mem_clamp_wall = [&]( sprite_info & out )
        {
            const auto mem_ter_at = [&]( const tripoint_bub_ms & q ) -> const ter_t * {
                const std::string &nid =
                ccb::domains::character::get_memorized_tile( get_avatar(),  here.get_abs( q ) ).get_ter_id();
                if( nid.empty() )
                {
                    return nullptr;
                }
                const ter_str_id ntid( nid );
                return ntid.is_valid() ? & *ntid : nullptr;
            };
            const point line_step = ew_line ? point::east : point::north;
            for( const int dir : {
                     1, -1
                 } ) {
                tripoint_bub_ms wall_pos;
                const ter_t *wt = panel_run_end( p, line_step * dir, mem_ter_at, wall_pos );
                if( wt == nullptr ) {
                    continue;
                }
                const sprite_lookup_3d nl = memory_lookup( wt->id.str(),
                                            TILE_CATEGORY::TERRAIN, wall_pos, SUBTILE_EDGE, 1, true );
                if( nl.fg_tex ) {
                    out = nl.fg;
                    return true;
                }
            }
            return false;
        };
        if( is_tree )
        {
            std::vector<float> &v = bucket_for( MODE_XQUAD, ftex ? fspr.atlas : nullptr );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                           wz - TREE_HEIGHT * fspr.base_drop,
                           1.0f, 1.0f, TREE_HEIGHT, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            ++count;
        } else if( is_shrub )
        {
            std::vector<float> &v = bucket_for( MODE_XQUAD, ftex ? fspr.atlas : nullptr );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                           wz - SHRUB_HEIGHT * fspr.base_drop,
                           0.9f, 0.9f, SHRUB_HEIGHT, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            ++count;
        } else if( is_panel )
        {
            const float px = ew_line ? static_cast<float>( dx )
                             : dx + 0.5f - PANEL_THICK * 0.5f;
            const float py = ew_line ? dy + 0.5f - PANEL_THICK * 0.5f
                             : static_cast<float>( dy );
            const float psx = ew_line ? 1.0f : PANEL_THICK;
            const float psy = ew_line ? PANEL_THICK : 1.0f;
            // a layered locked door stands both layers up: bg is the board,
            // fg (the key/lock indicator) rides on top of it
            const sprite_info &facespr = layered_face ? bspr : fspr;
            const bool factex = layered_face || ftex;
            const float pr = layered_face ? 1.0f : or_;
            const float pg = layered_face ? 1.0f : og;
            const float pb = layered_face ? 1.0f : ob;
            std::vector<float> &v = bucket_for( MODE_BOX, factex ? facespr.atlas : nullptr );
            // the clamping voxels take a remembered wall's sprite; without one
            // the sill/lintel are left out entirely (no gray placeholder)
            sprite_info wspr;
            const bool wok = mem_clamp_wall( wspr );
            if( is_window_panel ) {
                constexpr float SILL_H = 0.85f;
                if( !is_empty_frame ) {
                    push_instance( v, px, py, wz + SILL_H, psx, psy, SILL_H, facespr,
                                   pr, pg, pb, false, 0, false, -1.0f, false, 1.0f, true );
                    mark_sun_transparent( v, sun_transparent, is_panel );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( layered_face && ftex && count < MAX_DRAW_INSTANCES ) {
                    // the indicator layer rides a hair proud of the glass so
                    // it never z-fights the face it composites over; grow
                    // symmetrically about the centre and shift back half the
                    // growth so it reads from either side
                    std::vector<float> &vo = bucket_for( MODE_BOX, fspr.atlas );
                    const float grow = 0.01f; // 5 mm on each face
                    const float osx = ew_line ? psx : psx + grow;
                    const float osy = ew_line ? psy + grow : psy;
                    const float opx = ew_line ? px : px - grow * 0.5f;
                    const float opy = ew_line ? py - grow * 0.5f : py;
                    push_instance( vo, opx, opy, wz + SILL_H, osx, osy, SILL_H, fspr,
                                   1.0f, 1.0f, 1.0f,
                                   false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vo, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( wok && count + 2 <= MAX_DRAW_INSTANCES ) {
                    // memory instances bypass the light tone, so the inherited
                    // wall sprite is sampled at full color
                    std::vector<float> &vb = bucket_for( MODE_BOX, wspr.atlas );
                    const sprite_info sill = wall_slice( wspr, 0.0f, SILL_H );
                    const sprite_info lintel = wall_slice( wspr, SILL_H * 2.0f, WALL_HEIGHT );
                    push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz, 1.0f, 1.0f, SILL_H, sill,
                                   1.0f, 1.0f, 1.0f,
                                   false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vb, g_emit_logical_z == 0.0f, tc );
                    push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz + SILL_H * 2.0f, 1.0f, 1.0f, WALL_HEIGHT - SILL_H * 2.0f,
                                   lintel, 1.0f, 1.0f, 1.0f,
                                   false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vb, g_emit_logical_z == 0.0f, tc );
                    count += 2;
                }
            } else {
                if( !is_empty_frame ) {
                    push_instance( v, px, py, wz, psx, psy, PANEL_HEIGHT, facespr,
                                   pr, pg, pb, false, 0, false, -1.0f, false, 1.0f, true );
                    mark_sun_transparent( v, sun_transparent, is_panel );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( layered_face && ftex && count < MAX_DRAW_INSTANCES ) {
                    // the indicator layer rides a hair proud of the board so it
                    // never z-fights the face it composites over. the box grows
                    // symmetrically about its centre: push_instance anchors at
                    // the min corner, so shift back by half the growth to stay
                    // proud on BOTH faces (the key must read from either side)
                    std::vector<float> &vo = bucket_for( MODE_BOX, fspr.atlas );
                    const float grow = 0.01f; // 5 mm on each face
                    const float osx = ew_line ? psx : psx + grow;
                    const float osy = ew_line ? psy + grow : psy;
                    const float opx = ew_line ? px : px - grow * 0.5f;
                    const float opy = ew_line ? py - grow * 0.5f : py;
                    push_instance( vo, opx, opy, wz, osx, osy, PANEL_HEIGHT, fspr,
                                   1.0f, 1.0f, 1.0f, false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vo, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( wok && count + 1 <= MAX_DRAW_INSTANCES ) {
                    std::vector<float> &vb = bucket_for( MODE_BOX, wspr.atlas );
                    const sprite_info lintel = wall_slice( wspr, PANEL_HEIGHT, WALL_HEIGHT );
                    push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz + PANEL_HEIGHT, 1.0f, 1.0f, WALL_HEIGHT - PANEL_HEIGHT,
                                   lintel, 1.0f, 1.0f, 1.0f,
                                   false, 0, false, -1.0f, false, 1.0f, true );
                    mark_same_level_wall( vb, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
            }
        } else if( is_upright_equipment )
        {
            std::vector<float> &v = bucket_for( MODE_BILLBOARD_SNAP, ftex ? fspr.atlas : nullptr );
            push_instance( v, dx + 0.5f, dy + 0.5f, wz - FENCE_HEIGHT * fspr.base_drop,
                           1.0f, FENCE_HEIGHT, 1.0f, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            ++count;
        } else if( is_flat_utility )
        {
            std::vector<float> &top = bucket_for( MODE_FLATQUAD, ftex ? fspr.atlas : nullptr );
            std::vector<float> &sides = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
            count += push_utility_shell( top, sides, dx, dy, wz, fspr, or_, og, ob, tl.fg_rot4,
                                         false, 1.0f, true );
        } else if( is_fence )
        {
            const float fh = tc.tiny ? 0.35f : FENCE_HEIGHT;
            std::vector<float> &v = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
            // the stored subtile/rotation encode the fence run; a memory tile
            // has no neighbors to consult
            const uint8_t conn = memory_conn_mask( mt.get_ter_subtile(),
                                                   mt.get_ter_rotation() );
            const bool cn = ( conn & 8 ) != 0;
            const bool cs = ( conn & 1 ) != 0;
            const bool ce = ( conn & 2 ) != 0;
            const bool cw = ( conn & 4 ) != 0;
            const bool straight = ( cn && cs && !ce && !cw ) ||
                                  ( ce && cw && !cn && !cs );
            if( straight || ( !cn && !cs && !ce && !cw ) ) {
                const bool run_ns = ( cn && cs ) ? true : ( ce && cw ) ? false : !ew_line;
                push_instance( v, dx + 0.5f, dy + 0.5f, wz, 1.0f, fh, 1.0f,
                               fspr, or_, og, ob, false, 0, false, run_ns ? 1.0f : 0.0f,
                               false, 1.0f, true );
                mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                ++count;
            } else {
                sprite_info hspr = fspr;
                hspr.u1 = fspr.u0 + ( fspr.u1 - fspr.u0 ) * 0.5f;
                const float fcx = dx + 0.5f;
                const float fcy = dy + 0.5f;
                if( cn ) {
                    push_instance( v, fcx, fcy - 0.25f, wz, 0.5f, fh, 1.0f, hspr,
                                   or_, og, ob, false, 0, false, 1.0f, false, 1.0f, true );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( cs ) {
                    push_instance( v, fcx, fcy + 0.25f, wz, 0.5f, fh, 1.0f, hspr,
                                   or_, og, ob, false, 0, false, 1.0f, false, 1.0f, true );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( ce ) {
                    push_instance( v, fcx + 0.25f, fcy, wz, 0.5f, fh, 1.0f, hspr,
                                   or_, og, ob, false, 0, false, 0.0f, false, 1.0f, true );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
                if( cw ) {
                    push_instance( v, fcx - 0.25f, fcy, wz, 0.5f, fh, 1.0f, hspr,
                                   or_, og, ob, false, 0, false, 0.0f, false, 1.0f, true );
                    mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
                    ++count;
                }
            }
        } else if( is_wall )
        {
            std::vector<float> &v = bucket_for( MODE_BOX, ftex ? fspr.atlas : nullptr );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ), wz,
                           1.0f, 1.0f, WALL_HEIGHT, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            mark_sun_transparent( v, sun_transparent, is_panel );
            mark_same_level_wall( v, g_emit_logical_z == 0.0f, tc );
            ++count;
        }

        // plain floor with a bg and an fg composites them like live/2D
        if( plain_floor && ftex && btex && count < MAX_DRAW_INSTANCES )
        {
            std::vector<float> &v = bucket_for( MODE_FLATQUAD, fspr.atlas );
            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                           wz + 0.004f, 1.0f, 1.0f, 1.0f, fspr, or_, og, ob,
                           false, 0, false, -1.0f, false, 1.0f, true );
            if( deform_floor ) {
                mark_terrain_height( v );
            }
            ++count;
        }

        push_memory_furniture();
        return true;
    };

    for( int zlev = zmin; zlev <= zmax; ++zlev ) {
        g_shadow_only_gather = g_same_level_only && zlev > cz;
        const int dz = zlev - cz;
        float wz = dz * LEVEL_HEIGHT;
        const level_cache &cache = here.get_cache_ref( zlev );
        const region_cull_mask cull_mask = build_region_cull_mask( here, you, center, zlev,
                                           lowest_vis_z, vis_vars, frustum, caster_frustum );
        g_profile.skipped_submaps += cull_mask.skipped_submaps;
        if( cull_mask.any_submaps && !cull_mask.any_active ) {
            ++g_profile.skipped_levels;
            continue;
        }

        for( int dy = -VIEW_RADIUS; dy <= VIEW_RADIUS; ++dy ) {
            for( int dx = -VIEW_RADIUS; dx <= VIEW_RADIUS; ++dx ) {
                wz = dz * LEVEL_HEIGHT;
                if( count >= MAX_DRAW_INSTANCES ) {
                    return count;
                }
                // The detailed view level ends at a 60-tile circle. Outside
                // it, the far pass owns memory and generated structural LOD.
                if( dz == 0 && dx * dx + dy * dy > VIEW_RADIUS * VIEW_RADIUS ) {
                    continue;
                }
                // Other levels keep their original detailed region. Above the
                // view level, the 60-tile ring includes every structure that can
                // cast into the sun shadow map, not just player-visible walls.
                const bool outside_region = dz != 0 &&
                                            ( std::abs( dx ) > REGION_RADIUS || std::abs( dy ) > REGION_RADIUS );
                if( ( dz < 0 && outside_region ) ||
                    ( dz > 0 && outside_region && dx * dx + dy * dy > VIEW_RADIUS * VIEW_RADIUS ) ) {
                    continue;
                }
                const tripoint_bub_ms p = center + tripoint( dx, dy, dz );
                if( !here.inbounds( p ) ) {
                    continue;
                }
                const bool wall_extension = dz > 0 && outside_region;
                const bool wall_candidate = dz > 0 &&
                                            cache.floor_blocked_seen_cache[p.x()][p.y()] > 0.0f;
                if( wall_extension && !wall_candidate && caster_frustum == nullptr ) {
                    continue;
                }
                const uint8_t cull_state = cull_mask.state[p.x() / SEEX + p.y() / SEEY * MAPSIZE];
                if( cull_state == REGION_FRUSTUM_SKIP ) {
                    ++g_profile.frustum_tiles;
                    continue;
                }
                if( cull_state == REGION_COARSE_SKIP ) {
                    ++g_profile.coarse_tiles;
                    continue;
                }
                if( !tile_in_frusta( frustum, caster_frustum, point( dx, dy ), wz ) ) {
                    ++g_profile.frustum_tiles;
                    continue;
                }
                ++g_profile.main_tiles;
                g_emit_logical_z = wz;
                // per-tile lit level, the same one 2D draws from: fresh
                // visibility_cache for the view level and below within the
                // refreshed range; upper levels have no fresh cache
                // (update_visibility_cache stops at center.z), so it is
                // computed with map::apparent_light_at. levels below the
                // refreshed range have stale caches: they count as invisible
                // but still draw their map memory.
                const bool stale_lower = dz < 0 && zlev < lowest_vis_z;
                lit_level ll = lit_level::BLANK;
                if( !stale_lower ) {
                    ll = dz > 0 ? upper_lit_at( cache, p )
                         : cache.visibility_cache[p.x()][p.y()];
                }
                const bool visible = ll == lit_level::LOW || ll == lit_level::LIT ||
                                     ll == lit_level::BRIGHT;
                // direct line of sight to an upper tile only decides whether
                // its detail is drawn (roof mode) when a camera or clairvoyance
                // made it visible
                const bool seen = cache.seen_cache[p.x()][p.y()] > 0.0f;
                // An unseen upper tile still has a physical roof and walls.
                // Gather those from the live map for the sun pass only; neither
                // its colour nor camera depth may expose what the player cannot see.
                const bool unseen_shadow_caster = dz > 0 && caster_frustum != nullptr && !visible;
                const bool shadow_only_tile = dz > 0 &&
                                              ( g_same_level_only || unseen_shadow_caster );
                g_shadow_only_gather = shadow_only_tile;
                // do not reveal what the player cannot see (visual = mechanics):
                // an invisible tile draws the avatar's memory of it, on every
                // level, so previously explored floors stay readable across
                // z-levels. the view level keeps a featureless near-black
                // ground slab (fog of war) where nothing was ever seen; other
                // levels draw memory only, nothing where there is none.
                if( !visible && !wall_candidate && !unseen_shadow_caster ) {
                    if( dz == 0 ) {
                        if( !gather_memory_tile( p, point( dx, dy ), wz, true ) &&
                            std::max( std::abs( dx ), std::abs( dy ) ) <= REGION_RADIUS ) {
                            push_fog_slab( point( dx, dy ), wz + terrain_height_offset( here, p ) );
                        }
                    } else if( !( dz > 0 && !wall_extension &&
                                  dollhouse[( dy + REGION_RADIUS ) * REGION_SIZE + ( dx + REGION_RADIUS )] ) ) {
                        // the dollhouse cutout stays clear: remembered walls on
                        // the floors above an interior must not block it.
                        // upper floors keep their remembered structure only:
                        // remembered furniture there is deliberately not drawn
                        gather_memory_tile( p, point( dx, dy ), wz, dz < 0 );
                    }
                    continue;
                }
                // levels above an indoor column the player can see into are drawn
                // translucent (ghost) instead of being cut out entirely, so the
                // roof stays perceptible from inside
                bool ghost = !shadow_only_tile && dz > 0 && !wall_extension &&
                             dollhouse[( dy + REGION_RADIUS ) * REGION_SIZE + ( dx + REGION_RADIUS )];
                // roof mode: an upper tile made visible by a camera or
                // clairvoyance but not by direct line of sight draws only its
                // floor + walls (the building outline), no furniture/items
                const bool roof_unseen = dz > 0 && ( !seen || wall_extension );
                const maptile mt = here.maptile_at( p );
                const ter_id t = mt.get_ter();
                const furn_id f = mt.get_furn();
                if( t == t_null ) {
                    continue;
                }
                const terrain_class &tc = terrain_class_of( *t );
                wz += terrain_height_offset( here, p );
                const graded_surface *active_grade = terrain_grade_at( here, p );
                const bool deform_floor = terrain_height_enabled() && p.z() == 0;
                const std::array<float, 4> terrain_emission = emission_from_light(
                            t->light_emitted, t->light_color );
                const float water_depth = tc.water_depth;
                const bool is_water = water_depth > 0.0f;
                // A floor-blocked cell exposes only its wall face. The shared
                // classifier and wall-specific light query must both pass;
                // nothing else in this cell becomes visible through this path.
                bool wall_only = !shadow_only_tile && wall_candidate &&
                                 ( !visible || wall_extension ) && here.has_wall_surface( p );
                if( wall_only ) {
                    ll = here.apparent_light_on_wall_at( p, vis_vars );
                    wall_only = ll == lit_level::LOW || ll == lit_level::LIT ||
                                ll == lit_level::BRIGHT;
                    if( wall_only ) {
                        ghost = false;
                    }
                }
                if( wall_extension && !wall_only && !shadow_only_tile ) {
                    continue;
                }
                if( !visible && !wall_only && !unseen_shadow_caster ) {
                    if( !( dz > 0 && !wall_extension &&
                           dollhouse[( dy + REGION_RADIUS ) * REGION_SIZE + ( dx + REGION_RADIUS )] ) ) {
                        gather_memory_tile( p, point( dx, dy ), wz, dz < 0 );
                    }
                    continue;
                }
                // Open air / holes have no terrain surface (water is
                // NO_FLOOR_WATER, not NO_FLOOR, and still draws). Furniture can
                // bridge a gap, and a flying vehicle still needs its object pass.
                const optional_vpart_position ovp = here.veh_at( p );
                const bool open_air = t->has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) &&
                                      f == furn_str_id::NULL_ID();
                if( open_air && !ovp ) {
                    continue;
                }
                // Visibility still comes from the game's classification.  Only
                // night vision carries its classic tile tone into the instance;
                // ordinary lighting is sampled continuously in the fragment.
                const tile_tone tone = tone_for( cache, p, ll, wall_only );

                const snow_cover snow = get_weather_const().get_surface_snow_cover( here, p );
                if( !wall_only && snow != snow_cover::none && tiles->get_snow_texture() ) {
                    const SDL_Rect rect = cata_tiles::snow_sprite( snow, here.get_abs( p ).xy() );
                    sprite_info sprite;
                    sprite.atlas = tiles->get_snow_texture().get();
                    sprite.u0 = static_cast<float>( rect.x ) / cata_tiles::snow_sheet_width;
                    sprite.u1 = static_cast<float>( rect.x + rect.w ) / cata_tiles::snow_sheet_width;
                    sprite.v0 = static_cast<float>( rect.y ) / cata_tiles::snow_sheet_height;
                    sprite.v1 = static_cast<float>( rect.y + rect.h ) / cata_tiles::snow_sheet_height;
                    std::vector<float> &layer = bucket_for( MODE_FLATQUAD_DECAL, sprite.atlas );
                    push_instance( layer, dx, dy, wz + 0.006f, 1.0f, 1.0f, 1.0f, sprite,
                                   tone.shade, tone.shade, tone.shade, false, 0, false,
                                   -1.0f, ghost, tone.sat, false, true );
                    ++count;
                }

                const bool is_tree = tc.tree;
                const bool is_shrub = tc.shrub;
                // door/window classification: closed doors/windows (DOOR/WINDOW
                // flags or an "open" transform, plus the locked/broken families)
                // and passable doorways (open doors, empty frames) all draw as
                // standing slabs on the bg/t_floor ground
                const bool is_opening = tc.wall_opening;
                const bool is_panel = tc.door_or_window || is_opening;
                const bool is_empty_frame = is_panel && tc.empty_frame;
                const bool is_fence = !is_panel && tc.thin_obstacle;
                const bool is_flat_utility = is_fence && tc.flat_utility( p.z() );
                const bool is_upright_equipment = tc.upright_equipment;
                const bool is_wall = !is_tree && !is_shrub && !is_panel && !is_fence &&
                                     !is_upright_equipment && t->movecost == 0;
                const bool sun_transparent = tc.sun_transparent( is_panel, is_wall );
                // wall-line connections orient door/window panels and fence slabs
                // (bit order S=1, E=2, W=4, N=8)
                const uint8_t wall_conn = ( is_panel || ( is_fence && !is_flat_utility ) )
                                          ? terrain_connections_cached( here, you, p, t->connect_to_groups, dz > 0 ) : 0;
                const bool ew_line = ( wall_conn & 0x06 ) != 0; // true: the line runs E-W

                // terrain sprite: one faithful call mirrors 2D's selection for
                // this tile — looks_like/season resolution, multitile subtile
                // re-resolution on the RESOLVED id, the rotates gate, the
                // variant seed and the rotation/variant rule. Every plain
                // floor gets the true connection subtile (connect groups, else
                // same-id neighborhood, exactly as 2D's draw_terrain per tile);
                // walls, ordinary fences and panels keep the straight "edge" middle
                // segment since they are drawn as vertical faces; flat utility runs
                // instead use their true top-down connection shape
                const bool plain_floor = !open_air && !is_tree && !is_shrub && !is_panel && !is_fence &&
                                         !is_wall && !is_upright_equipment;
                const bool shaped = plain_floor || is_flat_utility || is_upright_equipment;
                int rota = 0;
                int subtile = 0;
                if( tiles && shaped ) {
                    terrain_rota_subtile_cached( tiles, here, you, p, rota, subtile );
                } else if( is_wall || ( is_fence && !is_flat_utility ) || is_panel ) {
                    subtile = SUBTILE_EDGE;
                }
                const bool force_rota = is_wall || ( is_fence && !is_flat_utility ) || is_panel;
                const int lookup_subtile = shaped ? subtile : ( force_rota ? SUBTILE_EDGE : -1 );
                const int lookup_rota = shaped ? rota
                                        : ( is_fence || is_wall ) ? 1
                                        : ( is_panel ? ( ew_line ? 1 : 0 ) : 0 );
                sprite_lookup_3d tspr;
                lookup_sprite_layers_3d( tiles, t->id.str(), TILE_CATEGORY::TERRAIN, p,
                                         lookup_subtile, lookup_rota, force_rota, tspr );
                const sprite_info fspr = tspr.fg;
                const bool ftex = tspr.fg_tex;
                const int frot4 = tspr.fg_rot4;
                // ground layer: the tileset's bg sprite when defined (trees, fences
                // sit on grass in 2D); the fg sprite only for plain floors, so
                // doors/windows/fences never leave a top-down sticker on the ground.
                // a subtile without its own bg falls back to the base tile's bg
                sprite_info bspr = tspr.bg;
                bool btex = tspr.bg_tex;
                if( !btex && lookup_subtile != -1 ) {
                    sprite_lookup_3d base_l;
                    lookup_sprite_layers_3d( tiles, t->id.str(), TILE_CATEGORY::TERRAIN, p,
                                             -1, lookup_rota, false, base_l );
                    if( base_l.bg_tex ) {
                        bspr = base_l.bg;
                        btex = true;
                    }
                }
                // locked/alarmed doors and windows whose tileset splits the
                // face into layers: bg is the board/glass and fg only an
                // indicator (key / alarm icon); both layers stand on the
                // panel, floor falls back to t_floor
                const bool is_window_panel = tc.str_window && !tc.str_door;
                const bool layered_face = is_panel && !is_empty_frame && btex && !is_opening &&
                                          wants_layered_face( *t );
                // diagnostic: door-family classification trace, once per
                // terrain id (strlock = raw flag string, doorenum = bitflag),
                // so a missing slab can be traced from render3d_status.txt
                if( tc.door_or_window || tc.wall_opening || tc.str_locked ) {
                    static std::unordered_set<std::string> logged_doors;
                    if( logged_doors.size() < 300 && logged_doors.insert( t->id.str() ).second ) {
                        write_status( std::string( "door: " ) + t->id.str() +
                                      " panel=" + std::to_string( is_panel ? 1 : 0 ) +
                                      " opening=" + std::to_string( tc.wall_opening ? 1 : 0 ) +
                                      " layered=" + std::to_string( layered_face ? 1 : 0 ) +
                                      " wall=" + std::to_string( is_wall ? 1 : 0 ) +
                                      " strlock=" + std::to_string( tc.str_locked ? 1 : 0 ) +
                                      " doorenum=" + std::to_string(
                                          t->has_flag( ter_furn_flag::TFLAG_DOOR ) ? 1 : 0 ) +
                                      " ftex=" + std::to_string( ftex ? 1 : 0 ) +
                                      " fg=" + std::to_string( tspr.fg_count ) +
                                      " bg=" + std::to_string( btex ? 1 : 0 ) +
                                      " ew=" + std::to_string( ew_line ? 1 : 0 ) +
                                      " sub=" + std::to_string( lookup_subtile ) +
                                      " rota=" + std::to_string( lookup_rota ) );
                    }
                }
                // diagnostic: record the resolver's pick for each distinct
                // (terrain, subtile, rota) so a wrong corner can be traced from
                // render3d_status.txt instead of guessed at
                if( shaped && tspr.multitile && subtile >= 0 &&
                    subtile < static_cast<int>( multitile_keys.size() ) ) {
                    static std::unordered_set<uint64_t> logged_shapes;
                    static int shape_log_count = 0;
                    const uint64_t shape_key =
                        ( static_cast<uint64_t>( static_cast<uint32_t>( t.to_i() ) ) << 16 ) |
                        ( static_cast<uint64_t>( subtile ) << 8 ) |
                        static_cast<uint64_t>( rota & 0xFF );
                    if( shape_log_count < 400 && logged_shapes.insert( shape_key ).second ) {
                        ++shape_log_count;
                        write_status( std::string( "shape: " ) + t->id.str() +
                                      " sub=" + multitile_keys[subtile] +
                                      " rota=" + std::to_string( rota ) +
                                      " -> " + tspr.resolved_id +
                                      " list=" + std::to_string( tspr.fg_count ) +
                                      " pick=" + std::to_string( tspr.fg_index ) +
                                      " rot4=" + std::to_string( tspr.fg_rot4 ) +
                                      " bg=" + ( tspr.bg_tex ? "yes" : "no" ) );
                    }
                }
                // doors and windows stand on a floor the tileset doesn't supply:
                // fall back to the generic wood floor so the doorway isn't a hole
                sprite_info dfspr;
                const bool dtex = is_panel && ( !btex || layered_face ) &&
                                  lookup_sprite( tiles, "t_floor", TILE_CATEGORY::TERRAIN, p, dfspr );
                const sprite_info &ground_spr = ( btex && !layered_face ) ? bspr
                                                : ( dtex ? dfspr : fspr );
                const bool ground_tex = ( btex && !layered_face ) || dtex ||
                                        ( ftex && plain_floor );

                // untextured fallback: hash color; textured: white, the atlas supplies the color
                float gr = tone.shade;
                float gg = tone.shade;
                float gb = tone.shade;
                if( !ground_tex ) {
                    terrain_color( t.to_i(), gr, gg, gb );
                    grade_fallback_color( t->color_grading, gr, gg, gb );
                    gr *= tone.shade;
                    gg *= tone.shade;
                    gb *= tone.shade;
                }
                float or_ = tone.shade;
                float og = tone.shade;
                float ob = tone.shade;
                if( !ftex ) {
                    terrain_color( t.to_i(), or_, og, ob );
                    grade_fallback_color( t->color_grading, or_, og, ob );
                    or_ *= tone.shade;
                    og *= tone.shade;
                    ob *= tone.shade;
                }

                // every tile gets a floor slab (slightly below the level base so
                // coplanar box bottoms never z-fight it); no alpha cutout on the
                // ground layer, and sample the sprite's opaque bounds so oversized
                // sprites with transparent padding still fill the tile.
                // exception: shaped sprites with real holes (connection corners and
                // edges, e.g. roof corner trim) sample the FULL sprite with alpha
                // cutout, so the transparent regions show what is below instead of
                // rendering black.
                // upper levels: no sprite means nothing real to stand on (tree
                // canopies are spriteless terrain) — skip instead of painting a
                // hash-colored floor in the sky. Horizontal utilities likewise
                // get no hash-colored base when their tile has no real bg.
                if( !wall_only && !open_air && !is_empty_frame &&
                    ( ( !is_flat_utility && ( dz <= 0 || shadow_only_tile ) ) || ground_tex ) &&
                    ( ground_tex || !tc.skip_untextured ) ) {
                    // the base-id / wood-floor fallbacks have no connection
                    // rotation: only a shaped fg sprite carries one
                    const int ground_rot4 = ( !btex && !dtex ) ? frot4 : 0;
                    const bool separate_water_surface = deform_floor && is_water && plain_floor &&
                                                        ftex && btex && !roof_unseen && !ghost;
                    if( deform_floor && is_water ) {
                        sprite_info bed_sprite = btex ? ground_spr : g_cliff_sprite;
                        bed_sprite.u0 = bed_sprite.gu0;
                        bed_sprite.v0 = bed_sprite.gv0;
                        bed_sprite.u1 = bed_sprite.gu1;
                        bed_sprite.v1 = bed_sprite.gv1;
                        const float br = btex ? gr : g_cliff_color[0];
                        const float bg = btex ? gg : g_cliff_color[1];
                        const float bb = btex ? gb : g_cliff_color[2];
                        push_grid_ground( dx, dy, bed_sprite, br, bg, bb, 0, ghost, tone.sat,
                                          false, false, {}, false, active_grade, false, water_depth );
                    }
                    if( separate_water_surface ) {
                        // The foreground below is the sole surface. Keeping the
                        // old opaque background here cuts every wave trough into stripes.
                    } else if( plain_floor && !btex && !dtex && ground_spr.has_transparency ) {
                        // transparent floor sprite with no bg (roof corner trim):
                        // a flat cutout quad — a box's side faces would sample the
                        // sprite's transparent rows and leave dark seams
                        std::vector<float> &v = bucket_for( MODE_FLATQUAD,
                                                            ground_tex ? ground_spr.atlas : nullptr );
                        push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                       wz - 0.001f, 1.0f, 1.0f, 1.0f, ground_spr,
                                       gr, gg, gb, false, ground_rot4, false, -1.0f, ghost,
                                       tone.sat, false, false, false, 0, terrain_emission,
                                       is_water );
                        if( deform_floor ) {
                            mark_terrain_height( v );
                        }
                        ++count;
                    } else {
                        sprite_info gspr = ground_spr;
                        gspr.u0 = ground_spr.gu0;
                        gspr.v0 = ground_spr.gv0;
                        gspr.u1 = ground_spr.gu1;
                        gspr.v1 = ground_spr.gv1;
                        if( !ground_tex ) {
                            gspr.atlas = nullptr;
                        }
                        if( deform_floor && !is_water ) {
                            push_grid_ground( dx, dy, gspr, gr, gg, gb, ground_rot4, ghost, tone.sat,
                                              false, false, terrain_emission, false, active_grade,
                                              active_grade != nullptr && terrain_transport_surface( *t ) );
                        } else if( deform_floor ) {
                            std::vector<float> &v = bucket_for( MODE_FLATQUAD,
                                                                ground_tex ? gspr.atlas : nullptr );
                            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz - 0.001f, 1.0f, 1.0f, 1.0f, gspr,
                                           gr, gg, gb, true, ground_rot4, false, -1.0f, ghost,
                                           tone.sat, false, false, false, 0, terrain_emission,
                                           is_water );
                            mark_terrain_height( v );
                        } else {
                            std::vector<float> &v = bucket_for( MODE_BOX, ground_tex ? gspr.atlas : nullptr );
                            push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz - FLOOR_THICK - 0.001f, 1.0f, 1.0f, FLOOR_THICK, gspr,
                                           gr, gg, gb, true, ground_rot4, false, -1.0f, ghost,
                                           tone.sat, false, false, false, 0, terrain_emission,
                                           is_water && !btex && !dtex );
                        }
                        ++count;
                    }
                }

                // levels above an indoor column near the player show ONLY their
                // (translucent) floor slab: drawing the walls/furniture up there
                // too would read as seeing the upper story from inside. Horizontal
                // utilities are part of that roof surface and must not be cut out.
                if( ghost && !wall_only ) {
                    if( is_flat_utility ) {
                        std::vector<float> &top = bucket_for( MODE_FLATQUAD, ftex ? fspr.atlas : nullptr );
                        std::vector<float> &sides = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
                        count += push_utility_shell( top, sides, dx, dy, wz, fspr, or_, og, ob, frot4,
                                                     ghost, tone.sat, false, terrain_emission );
                    }
                    continue;
                }

                // every plain floor with both a bg and an fg composites them like
                // 2D (grass under road edges, shores under water, turf under grass
                // tufts): the box above carries the bg; add the fg back as a flat
                // cutout quad so the transparent parts show the bg through. flat —
                // a box's side faces would sample transparent sprite rows and
                // leave dark seams along every tile edge
                if( plain_floor && ftex && btex && !roof_unseen &&
                    count < MAX_DRAW_INSTANCES ) {
                    std::vector<float> &v = bucket_for( MODE_FLATQUAD, fspr.atlas );
                    push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz + 0.004f, 1.0f, 1.0f, 1.0f, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission, is_water );
                    if( deform_floor ) {
                        mark_terrain_height( v );
                    }
                    ++count;
                }

                // the wall sprite clamping a door/window panel or backing a
                // doorway's lintel: consecutive doors/windows/openings are one
                // run, scanned along the wall line to the first wall at either end
                const auto live_clamp_wall = [&]( sprite_info & out ) {
                    const auto live_ter_at = [&]( const tripoint_bub_ms & q ) -> const ter_t * {
                        const ter_id nt = here.ter( q );
                        return nt ? & *nt : nullptr;
                    };
                    const point line_step = ew_line ? point::east : point::north;
                    for( const int dir : {
                             1, -1
                         } ) {
                        tripoint_bub_ms wall_pos;
                        const ter_t *wt = panel_run_end( p, line_step * dir, live_ter_at, wall_pos );
                        if( wt == nullptr ) {
                            continue;
                        }
                        sprite_lookup_3d nl;
                        lookup_sprite_layers_3d( tiles, wt->id.str(), TILE_CATEGORY::TERRAIN,
                                                 wall_pos, SUBTILE_EDGE, 1, true, nl );
                        if( nl.fg_tex ) {
                            out = nl.fg;
                            return true;
                        }
                    }
                    return false;
                };

                // object layer on top of the ground; roof mode draws only the
                // building outline (walls/panels/fences), no trees or shrubs
                if( is_tree && !roof_unseen ) {
                    // cutout crossed quads; the sprite's transparent margins read as foliage.
                    // drop by the sprite's transparent bottom band so the trunk touches ground
                    std::vector<float> &v = bucket_for( MODE_XQUAD, ftex ? fspr.atlas : nullptr );
                    push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz - TREE_HEIGHT * fspr.base_drop,
                                   1.0f, 1.0f, TREE_HEIGHT, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission );
                    ++count;
                } else if( is_shrub && !roof_unseen ) {
                    // same crossed quads, but shrub-sized
                    std::vector<float> &v = bucket_for( MODE_XQUAD, ftex ? fspr.atlas : nullptr );
                    push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                   wz - SHRUB_HEIGHT * fspr.base_drop,
                                   0.9f, 0.9f, SHRUB_HEIGHT, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission );
                    ++count;
                } else if( is_panel ) {
                    // doors and windows are planar: a thin cutout panel standing in
                    // the wall line, oriented along the wall (walls E/W of it mean
                    // the wall line runs E-W, so the panel spans x and is thin in y)
                    const float px = ew_line ? static_cast<float>( dx )
                                     : dx + 0.5f - PANEL_THICK * 0.5f;
                    const float py = ew_line ? dy + 0.5f - PANEL_THICK * 0.5f
                                     : static_cast<float>( dy );
                    const float psx = ew_line ? 1.0f : PANEL_THICK;
                    const float psy = ew_line ? PANEL_THICK : 1.0f;
                    // a layered locked door stands both layers up: bg is the
                    // board, fg (the key/lock indicator) rides on top of it
                    const sprite_info &facespr = layered_face ? bspr : fspr;
                    const float pr = layered_face ? tone.shade : or_;
                    const float pg = layered_face ? tone.shade : og;
                    const float pb = layered_face ? tone.shade : ob;
                    std::vector<float> &v = bucket_for( MODE_BOX,
                                                        layered_face || ftex ? facespr.atlas : nullptr );
                    // the solid voxels clamping the panel (window sill + lintel,
                    // door lintel) take a wall's middle-segment sprite; without
                    // one they are left out entirely (no gray placeholder)
                    sprite_info wspr;
                    const bool wok = live_clamp_wall( wspr );
                    if( is_window_panel ) {
                        // window = glass band at middle height, clamped by a sill
                        // voxel below and a lintel voxel above
                        constexpr float SILL_H = 0.85f;
                        if( !is_empty_frame ) {
                            push_instance( v, px, py, wz + SILL_H, psx, psy, SILL_H, facespr,
                                           pr, pg, pb, false, 0, false, -1.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_sun_transparent( v, sun_transparent, is_panel );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( layered_face && ftex && count < MAX_DRAW_INSTANCES ) {
                            // the indicator layer rides a hair proud of the
                            // glass so it never z-fights the face it
                            // composites over; grow symmetrically about the
                            // centre and shift back half the growth so it
                            // reads from either side
                            std::vector<float> &vo = bucket_for( MODE_BOX, fspr.atlas );
                            const float grow = 0.01f; // 5 mm on each face
                            const float osx = ew_line ? psx : psx + grow;
                            const float osy = ew_line ? psy + grow : psy;
                            const float opx = ew_line ? px : px - grow * 0.5f;
                            const float opy = ew_line ? py - grow * 0.5f : py;
                            push_instance( vo, opx, opy, wz + SILL_H, osx, osy, SILL_H, fspr,
                                           tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vo, dz == 0, tc );
                            ++count;
                        }
                        if( wok && count + 2 <= MAX_DRAW_INSTANCES ) {
                            std::vector<float> &vb = bucket_for( MODE_BOX, wspr.atlas );
                            const sprite_info sill = wall_slice( wspr, 0.0f, SILL_H );
                            const sprite_info lintel = wall_slice( wspr, SILL_H * 2.0f, WALL_HEIGHT );
                            push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz, 1.0f, 1.0f, SILL_H, sill,
                                           tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vb, dz == 0, tc );
                            push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz + SILL_H * 2.0f, 1.0f, 1.0f, WALL_HEIGHT - SILL_H * 2.0f,
                                           lintel, tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vb, dz == 0, tc );
                            count += 2;
                        }
                    } else {
                        // door = grounded panel + a lintel voxel up to the wall top
                        if( !is_empty_frame ) {
                            push_instance( v, px, py, wz, psx, psy, PANEL_HEIGHT, facespr,
                                           pr, pg, pb, false, 0, false, -1.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_sun_transparent( v, sun_transparent, is_panel );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( layered_face && ftex && count < MAX_DRAW_INSTANCES ) {
                            // the indicator layer rides a hair proud of the board
                            // so it never z-fights the face it composites over.
                            // push_instance anchors at the min corner, so grow
                            // symmetrically about the centre and shift back half
                            // the growth: the key must read from either face
                            std::vector<float> &vo = bucket_for( MODE_BOX, fspr.atlas );
                            const float grow = 0.01f; // 5 mm on each face
                            const float osx = ew_line ? psx : psx + grow;
                            const float osy = ew_line ? psy + grow : psy;
                            const float opx = ew_line ? px : px - grow * 0.5f;
                            const float opy = ew_line ? py - grow * 0.5f : py;
                            push_instance( vo, opx, opy, wz, osx, osy, PANEL_HEIGHT, fspr,
                                           tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vo, dz == 0, tc );
                            ++count;
                        }
                        if( wok && count + 1 <= MAX_DRAW_INSTANCES ) {
                            std::vector<float> &vb = bucket_for( MODE_BOX, wspr.atlas );
                            const sprite_info lintel = wall_slice( wspr, PANEL_HEIGHT, WALL_HEIGHT );
                            push_instance( vb, static_cast<float>( dx ), static_cast<float>( dy ),
                                           wz + PANEL_HEIGHT, 1.0f, 1.0f, WALL_HEIGHT - PANEL_HEIGHT,
                                           lintel, tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            mark_same_level_wall( vb, dz == 0, tc );
                            ++count;
                        }
                    }
                } else if( is_upright_equipment && !roof_unseen ) {
                    std::vector<float> &v = bucket_for( MODE_BILLBOARD_SNAP, ftex ? fspr.atlas : nullptr );
                    push_instance( v, dx + 0.5f, dy + 0.5f, wz - FENCE_HEIGHT * fspr.base_drop,
                                   1.0f, FENCE_HEIGHT, 1.0f, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission );
                    ++count;
                } else if( is_flat_utility ) {
                    std::vector<float> &top = bucket_for( MODE_FLATQUAD, ftex ? fspr.atlas : nullptr );
                    std::vector<float> &sides = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
                    count += push_utility_shell( top, sides, dx, dy, wz, fspr, or_, og, ob, frot4,
                                                 ghost, tone.sat, false, terrain_emission );
                } else if( is_fence ) {
                    // fences are flat vertical quads standing on the fence line — a
                    // box would smear the sprite's transparent margins over its end
                    // and top faces. pad encodes the run direction for the shader.
                    // Remaining TINY thin obstacles (dock rails) are low strips,
                    // not full-height fences
                    const float fh = tc.tiny ? 0.35f : FENCE_HEIGHT;
                    std::vector<float> &v = bucket_for( MODE_LINEQUAD, ftex ? fspr.atlas : nullptr );
                    // connection mask (S=1, E=2, W=4, N=8): straight runs stay one
                    // quad; corners, T-junctions, crossings and dead ends bend —
                    // one half-length quad from the tile center toward each
                    // connected edge
                    const bool cn = ( wall_conn & 8 ) != 0;
                    const bool cs = ( wall_conn & 1 ) != 0;
                    const bool ce = ( wall_conn & 2 ) != 0;
                    const bool cw = ( wall_conn & 4 ) != 0;
                    const bool straight = ( cn && cs && !ce && !cw ) ||
                                          ( ce && cw && !cn && !cs );
                    if( straight || ( !cn && !cs && !ce && !cw ) ) {
                        push_instance( v, dx + 0.5f, dy + 0.5f, wz, 1.0f, fh, 1.0f,
                                       fspr, or_, og, ob, false, 0, false, ew_line ? 0.0f : 1.0f,
                                       ghost, tone.sat, false, false, false, 0, terrain_emission );
                        mark_same_level_wall( v, dz == 0, tc );
                        ++count;
                    } else {
                        // half quads sample half the sprite width so the texel
                        // density matches the full-length segments
                        sprite_info hspr = fspr;
                        hspr.u1 = fspr.u0 + ( fspr.u1 - fspr.u0 ) * 0.5f;
                        const float fcx = dx + 0.5f;
                        const float fcy = dy + 0.5f;
                        if( cn ) {
                            push_instance( v, fcx, fcy - 0.25f, wz, 0.5f, fh, 1.0f, hspr,
                                           or_, og, ob, false, 0, false, 1.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( cs ) {
                            push_instance( v, fcx, fcy + 0.25f, wz, 0.5f, fh, 1.0f, hspr,
                                           or_, og, ob, false, 0, false, 1.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( ce ) {
                            push_instance( v, fcx + 0.25f, fcy, wz, 0.5f, fh, 1.0f, hspr,
                                           or_, og, ob, false, 0, false, 0.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                        if( cw ) {
                            push_instance( v, fcx - 0.25f, fcy, wz, 0.5f, fh, 1.0f, hspr,
                                           or_, og, ob, false, 0, false, 0.0f, ghost, tone.sat,
                                           false, false, false, 0, terrain_emission );
                            mark_same_level_wall( v, dz == 0, tc );
                            ++count;
                        }
                    }
                } else if( is_wall ) {
                    // solid walls: full-height box with the base sprite, no rotation
                    std::vector<float> &v = bucket_for( MODE_BOX, ftex ? fspr.atlas : nullptr );
                    push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ), wz,
                                   1.0f, 1.0f, WALL_HEIGHT, fspr, or_, og, ob,
                                   false, 0, false, -1.0f, ghost, tone.sat,
                                   false, false, false, 0, terrain_emission );
                    mark_sun_transparent( v, sun_transparent, is_panel );
                    mark_same_level_wall( v, dz == 0, tc );
                    ++count;
                }

                if( wall_only ) {
                    continue;
                }
                if( unseen_shadow_caster ) {
                    // The complete structural silhouette is enough. Fields,
                    // furniture and items cannot add useful building occlusion.
                    continue;
                }

                // fields (blood, bile, smoke, fire, web...): 2D draws every
                // displayable field entry of the tile in field-map order, below
                // items. Liquid/solid traces become thin decals on the floor;
                // gas/plasma effects (smoke, fire, gas) become camera-facing
                // billboards, matching what their sprites depict.
                {
                    const field &fld_here = mt.get_field();
                    if( fld_here.field_count() > 0 ) {
                        // the neighbour must carry the same field type AND be
                        // visible by the same rule as the tile itself (2D drops
                        // connection edges toward unseen neighbours)
                        const auto neighbor_same_field = [&]( const field_type_id & fid,
                        const tripoint_bub_ms & q ) -> int {
                            if( !here.inbounds( q ) )
                            {
                                return -1;
                            }
                            const tripoint qd( q.x() - center.x(), q.y() - center.y(), q.z() - cz );
                            if( std::abs( qd.x ) > VIEW_RADIUS || std::abs( qd.y ) > VIEW_RADIUS )
                            {
                                return -1;
                            }
                            if( qd.z != 0 && ( std::abs( qd.x ) > REGION_RADIUS ||
                                               std::abs( qd.y ) > REGION_RADIUS ) )
                            {
                                return -1;
                            }
                            const level_cache &qc = here.get_cache_ref( q.z() );
                            lit_level qll = lit_level::BLANK;
                            if( !( qd.z < 0 && q.z() < lowest_vis_z ) )
                            {
                                qll = qd.z > 0 ? upper_lit_at( qc, q )
                                : qc.visibility_cache[q.x()][q.y()];
                            }
                            if( qll != lit_level::LOW && qll != lit_level::LIT &&
                                qll != lit_level::BRIGHT )
                            {
                                return -1;
                            }
                            return here.field_at( q ).find_field( fid ) ?
                            static_cast<int>( fid ) : -1;
                        };
                        // render phase, following looks_like through valid
                        // field ids (fd_fog -> fd_smoke, ...); PNULL stays a
                        // ground decal
                        const auto field_render_phase = []( field_type_id id ) {
                            for( int hop = 0; hop < 4 && id.is_valid(); ++hop ) {
                                const field_type &st = id.obj();
                                if( st.phase != phase_id::PNULL ) {
                                    return st.phase;
                                }
                                const field_type_str_id ll( st.looks_like );
                                if( !ll.is_valid() ) {
                                    break;
                                }
                                id = ll.id();
                            }
                            return phase_id::PNULL;
                        };
                        int ordinal = 0;
                        for( const std::pair<const field_type_id, field_entry> &fd_pr :
                             fld_here ) {
                            const field_type_id &fid = fd_pr.first;
                            const field_type &ft = fid.obj();
                            if( !ft.display_field ) {
                                ++ordinal;
                                continue;
                            }
                            if( count >= MAX_DRAW_INSTANCES ) {
                                break;
                            }
                            const int intensity = fd_pr.second.get_field_intensity();
                            const field_intensity_level &light_level =
                                fd_pr.second.get_intensity_level();
                            const std::array<float, 4> field_emission = emission_from_light(
                                        light_level.light_emitted, light_level.light_color );
                            const std::array<int, 4> nb = {{
                                    neighbor_same_field( fid, p + point::south ),
                                    neighbor_same_field( fid, p + point::east ),
                                    neighbor_same_field( fid, p + point::west ),
                                    neighbor_same_field( fid, p + point::north )
                                }
                            };
                            int fsubtile = 0;
                            int frota = 0;
                            if( tiles ) {
                                tiles->get_field_rota_subtile_3d( static_cast<int>( fid ), nb,
                                                                  fsubtile, frota );
                            }
                            // intensity sprite first, then the base sprite, the
                            // same order draw_from_id_string_internal uses
                            const std::string fid_str = ft.id.str();
                            sprite_lookup_3d l;
                            bool found = false;
                            if( tiles && intensity > 0 ) {
                                found = lookup_sprite_layers_3d(
                                            tiles, fid_str + "_int" + std::to_string( intensity ),
                                            TILE_CATEGORY::FIELD, p, fsubtile, frota, false, l );
                            }
                            if( tiles && !found ) {
                                found = lookup_sprite_layers_3d( tiles, fid_str,
                                                                 TILE_CATEGORY::FIELD, p,
                                                                 fsubtile, frota, false, l );
                            }
                            const sprite_info *spr = nullptr;
                            if( found && l.fg_tex ) {
                                spr = &l.fg;
                            } else if( found && l.bg_tex ) {
                                spr = &l.bg;
                            }
                            sprite_info gspr;
                            bool gtex = false;
                            float fr = tone.shade;
                            float fgn = tone.shade;
                            float fb = tone.shade;
                            if( spr == nullptr ) {
                                // ASCII fallback: the level-0 symbol and colour,
                                // exactly the FIELD fallback draw_from_id_string
                                // uses when no sprite resolves
                                const field_intensity_level &il = ft.get_intensity_level();
                                if( glyph_sprite( static_cast<char32_t>( il.symbol ), gspr ) ) {
                                    const ImVec4 col = il.color;
                                    fr = col.x * tone.shade;
                                    fgn = col.y * tone.shade;
                                    fb = col.z * tone.shade;
                                    gtex = true;
                                }
                            }
                            const sprite_info &s = spr != nullptr ? *spr : gspr;
                            if( spr == nullptr && !gtex ) {
                                ++ordinal;
                                continue;
                            }
                            const phase_id ph = field_render_phase( fid );
                            const bool riser = ph == phase_id::GAS ||
                                               ph == phase_id::PLASMA;
                            if( riser ) {
                                // camera-facing billboard; co-tile risers step
                                // toward the camera so they never share a plane
                                const float w = FIELD_RISER_HEIGHT *
                                                std::clamp( s.aspect, 0.5f, 2.0f );
                                const float off = FIELD_RISER_OFFSET *
                                                  ( ordinal % 4 );
                                std::vector<float> &v = bucket_for( MODE_BILLBOARD, s.atlas );
                                push_instance( v, static_cast<float>( dx ) + 0.5f - fwd_x * off,
                                               static_cast<float>( dy ) + 0.5f - fwd_y * off,
                                               wz + 0.01f, w, FIELD_RISER_HEIGHT, 1.0f, s,
                                               fr, fgn, fb, false, 0, false, -1.0f, ghost,
                                               tone.sat, false, spr != nullptr, false, 0,
                                               field_emission );
                                ++count;
                            } else {
                                // thin ground decal; later fields (map order)
                                // sit a hair higher, reproducing 2D's overdraw
                                const float ox = spr != nullptr ? s.offset.x / 32.0f : 0.0f;
                                const float oy = spr != nullptr ? s.offset.y / 32.0f : 0.0f;
                                const float sx = spr != nullptr ? s.px_w / 32.0f : 1.0f;
                                const float sy = spr != nullptr ? s.px_h / 32.0f : 1.0f;
                                std::vector<float> &v = bucket_for( MODE_FLATQUAD, s.atlas );
                                push_instance( v, static_cast<float>( dx ) + ox,
                                               static_cast<float>( dy ) + oy,
                                               wz + FIELD_DECAL_Z +
                                               FIELD_DECAL_STAGGER * ( ordinal % 8 ),
                                               sx, sy, 1.0f, s, fr, fgn, fb,
                                               false, 0, false, -1.0f, ghost, tone.sat,
                                               false, spr != nullptr, false, 0, field_emission );
                                ++count;
                            }
                            ++ordinal;
                        }
                    }
                }

                if( !roof_unseen && f != furn_str_id::NULL_ID() && count < MAX_DRAW_INSTANCES ) {
                    const std::array<float, 4> furniture_emission = emission_from_light(
                                f->light_emitted, f->light_color );
                    sprite_lookup_3d fl;
                    lookup_sprite_layers_3d( tiles, f->id.str(), TILE_CATEGORY::FURNITURE, p,
                                             -1, 0, true, fl );
                    // locked/alarmed furniture whose tileset splits bg=body /
                    // fg=indicator (key or alarm icon) draws both layers, as
                    // 2D does; ordinary furniture keeps its fg-only billboard
                    const bool layered = fl.bg_tex && wants_layered_face( f.obj() );
                    const sprite_info &fspr = layered ? fl.bg : fl.fg;
                    const bool ftex = layered ? fl.bg_tex : fl.fg_tex;
                    float fr = tone.shade;
                    float fg = tone.shade;
                    float fb = tone.shade;
                    if( !ftex ) {
                        terrain_color( f.to_i() * 31 + 7, fr, fg, fb );
                        grade_fallback_color( f->color_grading, fr, fg, fb );
                        fr *= tone.shade;
                        fg *= tone.shade;
                        fb *= tone.shade;
                    }
                    // furniture is a billboard snapped to 90-degree steps: always
                    // roughly facing the camera without continuously rotating
                    const float fw = FURN_QUAD_HEIGHT * std::clamp( fspr.aspect, 0.5f, 2.0f );
                    const bool flat = flat_furniture( f.obj() );
                    if( flat ) {
                        std::vector<float> &v = bucket_for( MODE_FLATQUAD_DECAL,
                                                            ftex ? fspr.atlas : nullptr );
                        push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                       wz + 0.004f, 1.0f, 1.0f, 1.0f, fspr, fr, fg, fb,
                                       false, fl.fg_rot4, false, -1.0f, ghost, tone.sat,
                                       false, false, false, 0, furniture_emission );
                    } else {
                        std::vector<float> &v = bucket_for( MODE_BILLBOARD_SNAP,
                                                            ftex ? fspr.atlas : nullptr );
                        push_instance( v, dx + 0.5f, dy + 0.5f,
                                       wz - FURN_QUAD_HEIGHT * fspr.base_drop,
                                       fw, FURN_QUAD_HEIGHT, 1.0f, fspr, fr, fg, fb,
                                       false, 0, false, -1.0f, ghost, tone.sat,
                                       false, false, false, 0, furniture_emission );
                    }
                    ++count;
                    if( !flat && layered && fl.fg_tex && count < MAX_DRAW_INSTANCES ) {
                        // the indicator rides the body's exact quad, a hair
                        // toward the camera so the strict depth test never
                        // drops it
                        std::vector<float> &vo = bucket_for( MODE_BILLBOARD_SNAP, fl.fg.atlas );
                        push_instance( vo, dx + 0.5f - fwd_x * 0.02f,
                                       dy + 0.5f - fwd_y * 0.02f,
                                       wz - FURN_QUAD_HEIGHT * fspr.base_drop,
                                       fw, FURN_QUAD_HEIGHT, 1.0f, fl.fg,
                                       tone.shade, tone.shade, tone.shade,
                                       false, 0, false, -1.0f, ghost, tone.sat );
                        ++count;
                    }
                }

                if( !roof_unseen && count < MAX_DRAW_INSTANCES ) {
                    if( mt.get_item_count() > 0 ) {
                        const item &itm = mt.get_uppermost_item();
                        sprite_info ispr;
                        const std::string variant = ccb::domains::items::has_itype_variant( itm ) ?
                                                    ccb::domains::items::itype_variant( itm ).id : "";
                        const std::optional<color_grading_mask> mask = itm.get_color_grading_mask();
                        bool itex = lookup_sprite( tiles, itm.typeId().str(), TILE_CATEGORY::ITEM,
                                                   p, ispr, 0, nullptr, variant, mask );
                        float ir = tone.shade;
                        float ig = tone.shade;
                        float ib = tone.shade;
                        if( !itex ) {
                            ispr.opacity = mask ? mask->opacity : 1.0f;
                            ispr.translucent = ispr.opacity < 1.0f;
                            ispr.vertex_color_is_source = true;
                            ImVec4 ic( 1.0f, 1.0f, 1.0f, 1.0f );
                            if( g_ctx.glyph_tex ) {
                                const std::string &sym = itm.symbol();
                                const uint32_t cp = sym.empty() ? '?'
                                                    : static_cast<unsigned char>( sym[0] );
                                const int gc = ( cp > 32 && cp <= 126 ) ? static_cast<int>( cp ) - 32
                                               : '?' - 32;
                                ispr.atlas = g_ctx.glyph_tex;
                                ispr.u0 = ( gc % 16 ) * g_ctx.glyph_cell_w /
                                          static_cast<float>( g_ctx.glyph_atlas_w );
                                const int glyph_row = gc / 16;
                                ispr.v0 = glyph_row * g_ctx.glyph_cell_h /
                                          static_cast<float>( g_ctx.glyph_atlas_h );
                                ispr.u1 = ispr.u0 + g_ctx.glyph_cell_w /
                                          static_cast<float>( g_ctx.glyph_atlas_w );
                                ispr.v1 = ispr.v0 + g_ctx.glyph_cell_h /
                                          static_cast<float>( g_ctx.glyph_atlas_h );
                                ispr.aspect = g_ctx.glyph_cell_h > 0
                                              ? static_cast<float>( g_ctx.glyph_cell_w ) / g_ctx.glyph_cell_h
                                              : 1.0f;
                                ispr.base_drop = 0.0f;
                                itex = true;
                                ic = itm.color();
                            }
                            if( mask ) {
                                const RGBColor source{ static_cast<uint8_t>( std::lround( ic.x * 255.0f ) ),
                                                       static_cast<uint8_t>( std::lround( ic.y * 255.0f ) ),
                                                       static_cast<uint8_t>( std::lround( ic.z * 255.0f ) ), 255 };
                                const RGBColor graded = mask->apply( source );
                                ic.x = graded.r / 255.0f;
                                ic.y = graded.g / 255.0f;
                                ic.z = graded.b / 255.0f;
                            }
                            const float shade = nv_tint ? 1.0f : tone.shade;
                            ir = ic.x * shade;
                            ig = ic.y * shade;
                            ib = ic.z * shade;
                        }
                        const float iw = ITEM_HEIGHT * std::clamp( ispr.aspect, 0.5f, 2.0f );
                        // separate co-tile quads along the camera axis so items,
                        // their highlight and furniture billboards never z-fight:
                        // item 0.06 toward the camera, highlight 0.03, furniture 0
                        const float cx = dx + 0.5f - fwd_x * 0.06f;
                        const float cy = dy + 0.5f - fwd_y * 0.06f;
                        const float iz = wz + 0.02f - ITEM_HEIGHT * ispr.base_drop;
                        // tileset highlight sprite behind the item, slightly enlarged
                        sprite_info hspr;
                        if( itex &&
                            lookup_sprite( tiles, "highlight_item", TILE_CATEGORY::NONE, p, hspr ) ) {
                            std::vector<float> &v = bucket_for( MODE_BILLBOARD, hspr.atlas );
                            push_instance( v, cx + fwd_x * 0.03f, cy + fwd_y * 0.03f, iz,
                                           iw * 1.35f, ITEM_HEIGHT * 1.35f, 1.0f, hspr,
                                           tone.shade, tone.shade, tone.shade,
                                           false, 0, false, -1.0f, ghost, tone.sat );
                            ++count;
                        }
                        std::vector<float> &v = bucket_for( MODE_BILLBOARD, itex ? ispr.atlas : nullptr );
                        float item_luminance = 0.0f;
                        units::angle item_light_width = 0_degrees;
                        units::angle item_light_direction = 0_degrees;
                        const std::array<float, 4> item_emission =
                            ccb::domains::items::getlight( itm, item_luminance, item_light_width, item_light_direction )
                            ? emission_from_light( item_luminance ) : std::array<float, 4> {};
                        push_instance( v, cx, cy, iz, iw, ITEM_HEIGHT, 1.0f, ispr,
                                       ir, ig, ib, false, 0, false, -1.0f, ghost, tone.sat,
                                       false, false, false, 0, item_emission );
                        ++count;
                    }
                }

                // vehicles (TP-11 + TP-12 reduced): the display part is exactly
                // 2D's pick (get_display_of_tile: z_order stacking, hidden/fake
                // parts and the passenger roof rule all live inside it) and the
                // sprite resolves with 2D's rules (variant chop, open_/broken
                // subtile, rotation frames / single-sprite quarter turns). The
                // whole sprite — footprint and spill from its pixel size and
                // sheet offset, exactly like 2D draws it — lies flat on the
                // ground as a decal. The single 3D addition: sprites carrying
                // elevation art (a northward spill: UC's 32x48 doors/seats spill
                // half a tile, 32x64 a full one, 64x64 corners one tile north +
                // half west) also stand upright as a side panel on the vehicle's
                // LEFT exterior flank — the sprite IS the side elevation (wheel
                // arches, windows baked in). Everything goes into the decal
                // stream (no depth write, painter order = 2D's row order), so
                // coplanar overlaps resolve exactly like 2D and never z-fight.
                if( !roof_unseen && count < MAX_DRAW_INSTANCES ) {
                    if( ovp ) {
                        const vehicle &veh = ovp->vehicle();
                        if( veh.is_subtile() ) {
                            // Sub-tile vehicles carry many parts per tile with
                            // their own offsets, scales and continuous facings;
                            // the one-part-per-tile shell below cannot express
                            // them, so they draw their 2D sprite set instead.
                            const std::optional<sprite_info> skin = gather_subtile_vehicle_skin(
                                    tiles, veh, ovp, p, dx, dy, wz, ghost, tone.shade, tone.sat, count );
                            if( skin && count < MAX_DRAW_INSTANCES ) {
                                // Compact shadow proxy, the same stand-in the
                                // classic shell's near-field skin uses: keeps a
                                // directional vehicle shadow without adding
                                // visible geometry or camera-depth occluders.
                                std::vector<float> &v = bucket_for( MODE_BOX, skin->atlas );
                                push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                               wz + VEH_BODY_BASE, 1.0f, 1.0f,
                                               VEH_ROOF_Z - VEH_BODY_BASE, *skin,
                                               1.0f, 1.0f, 1.0f, true, 0, false, -1.0f,
                                               false, 1.0f, false, false, false, 0,
                                               {}, false, true );
                                ++count;
                            }
                        }
                        const point_rel_ms mount = ovp->mount_pos();
                        // the identical call 2D makes: part stacking, hidden
                        // parts, fake parts and the passenger roof rule all
                        // live inside it. A sub-tile vehicle gets a null
                        // display instead, skipping the whole classic shell.
                        const vpart_display vd = veh.is_subtile() ? vpart_display()
                                                 : ccb::domains::vehicles::interaction::get_display_of_tile( veh, mount );
                        if( !vd.id.is_null() ) {
                            std::array<float, 4> vehicle_emission{};
                            const bool odd_turn = calendar::once_every( 2_turns );
                            for( const int pi : veh.parts_at_relative( mount, true, false ) ) {
                                const vehicle_part &part = veh.part( pi );
                                if( !part.enabled || !part.is_available() || !part.is_light() ) {
                                    continue;
                                }
                                const vpart_info &info = part.info();
                                if( info.has_flag( VPFLAG_CIRCLE_LIGHT ) &&
                                    ( ( odd_turn && !info.has_flag( VPFLAG_ODDTURN ) &&
                                        info.has_flag( VPFLAG_EVENTURN ) ) ||
                                      ( !odd_turn && !info.has_flag( VPFLAG_EVENTURN ) &&
                                        info.has_flag( VPFLAG_ODDTURN ) ) ) ) {
                                    continue;
                                }
                                vehicle_emission = emission_from_light( info.bonus, info.light_color );
                                break;
                            }
                            const int vsub = vd.is_open ? open_ : vd.is_broken ? broken : 0;
                            const int vrota = angle_to_dir4( veh.face.dir() - 270_degrees );
                            sprite_lookup_3d vl;
                            lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                     TILE_CATEGORY::VEHICLE_PART, p, vsub, vrota,
                                                     false, vl, vd.variant.id );
                            // the decal's footprint/offset come from the sprite's
                            // pixel size and sheet offset (32 px = one tile), so
                            // oversized part sprites spill over their tile exactly
                            // like 2D draws them
                            const float ox = vl.offset.x / 32.0f;
                            const float oy = vl.offset.y / 32.0f;
                            // the sprite carries side-elevation art iff it
                            // spills north of its tile
                            const bool has_elevation = vl.offset.y < 0;
                            // body height signal (TP-18): the northward spill
                            // in tiles — 32x32 frame/bed 0, 32x48 door/hood 0.5,
                            // 32x64 tall body 1.0
                            const float spill = std::max( 0.0f,
                                                          -static_cast<float>( vl.offset.y ) ) / 32.0f;
                            // near the player the WHOLE vehicle's shell
                            // (panels, voxel body, roof gear) hides and only
                            // the flat 2D skin stays, so working on the car /
                            // seeing into cargo is unobstructed (TP-20: the
                            // verdict is per-vehicle — closest part tile to the
                            // player — not per-tile, so a long car never loses
                            // just its front half)
                            bool near_hide;
                            const auto hidden_it = veh_shell_hidden.find( &veh );
                            if( hidden_it != veh_shell_hidden.end() ) {
                                near_hide = hidden_it->second;
                            } else {
                                near_hide = false;
                                for( int pi = 0;
                                     pi < veh.part_count() && !near_hide; ++pi ) {
                                    if( veh.part( pi ).removed ) {
                                        continue;
                                    }
                                    const tripoint_bub_ms pp = veh.bub_part_pos( here, pi );
                                    if( pp.z() == upos.z() &&
                                        std::hypot( static_cast<float>( pp.x() - upos.x() ),
                                                    static_cast<float>( pp.y() - upos.y() ) )
                                        < VEH_PROX_HIDE_DIST ) {
                                        near_hide = true;
                                    }
                                }
                                veh_shell_hidden[&veh] = near_hide;
                            }
                            // row roof scan (TP-17 row coverage rule, hoisted so
                            // the panels can use it too): any ROOF part anywhere
                            // in the mount row covers every vehicle tile in the
                            // row; removed parts don't count
                            const auto row_has_roof = [&]( const point_rel_ms & m ) -> bool {
                                for( int row_dy = -10; row_dy <= 10; ++row_dy )
                                {
                                    for( const int rpi :
                                         veh.parts_at_relative( m + point_rel_ms( 0, row_dy ),
                                                                true, false ) ) {
                                        const vehicle_part &rp = veh.part( rpi );
                                        if( !rp.removed && rp.info().has_flag( VPFLAG_ROOF ) ) {
                                            return true;
                                        }
                                    }
                                }
                                return false;
                            };
                            const bool roof_covered = row_has_roof( mount );
                            // row width scan (TP-25): columns in this mount
                            // row holding any real part. The side-line
                            // tightening below only applies to rows at least
                            // 3 tiles wide — a 1-wide bike has no "inward"
                            // to tighten into, and a 2-wide row's two cells
                            // are both flank cells (tightening both would
                            // hollow the whole row)
                            const auto row_width = [&]( const point_rel_ms & m ) -> int {
                                int w = 0;
                                for( int row_dy = -10; row_dy <= 10; ++row_dy )
                                {
                                    if( !veh.parts_at_relative( m + point_rel_ms( 0, row_dy ),
                                                                true, false ).empty() ) {
                                        ++w;
                                    }
                                }
                                return w;
                            };
                            const bool wide_enough = row_width( mount ) >= 3;
                            // wing mirrors (TP-26): VISION+PROTRUSION is
                            // wing_mirror alone in the whole parts data.
                            // Protrusions mounted OUTSIDE the hull — no voxel
                            // box, the sprite lies flat facing up against the
                            // side panel instead
                            const bool is_mirror = vd.id.is_valid() &&
                                                   vd.id->has_flag( "VISION" ) &&
                                                   vd.id->has_flag( "PROTRUSION" );
                            // this tile's body box top (TP-18 height tiers)
                            const float box_top = roof_covered ? VEH_ROOF_Z
                                                  : VEH_BODY_BASE +
                                                  VEH_BODY_PER_SPILL * spill;
                            // mount-space delta -> map delta for the car's
                            // facing. vrota is 2D's frame index,
                            // angle_to_dir4(face.dir()-270°) — the dir4 labels
                            // name the ANGLE, not the facing; unrolled the frame
                            // index maps to facing N,E,S,W as 0,1,2,3 (a car
                            // facing east has vrota 1)
                            const auto rot_mount = []( const point & dm, const int k ) -> point {
                                switch( k & 3 )
                                {
                                    case 0:
                                        return point( dm.y, -dm.x );   // facing N
                                    case 1:
                                        return dm;                     // facing E
                                    case 2:
                                        return point( -dm.y, dm.x );   // facing S
                                    default:
                                        return point( -dm.x, -dm.y ); // facing W
                                }
                            };
                            const point front_dir = rot_mount( point::east, vrota );
                            const point rear_dir = rot_mount( point::west, vrota );
                            // a flank is exterior when no real part sits on that
                            // side (fake parts project out of turned wheels and
                            // must not punch holes in the hull)
                            const auto exterior = [&]( const point & dm ) -> bool {
                                return veh.parts_at_relative( mount + point_rel_ms( dm.x, dm.y ),
                                                              true, false ).empty();
                            };
                            const auto push_decal = [&]( SDL_Texture * datlas, const float ddx,
                                                         const float ddy, const float dz,
                                                         const float sx, const float sy,
                                                         const sprite_info & dspr, const float dr, const float dg,
                            const float db, const int drot4, const std::array<float, 4> &demission = {} ) {
                                decal_instance di;
                                di.atlas = datlas;
                                push_instance( di.f, ddx, ddy, dz, sx, sy, 1.0f, dspr, dr, dg, db,
                                               false, drot4, false, -1.0f, ghost, tone.sat,
                                               false, false, false, 0, demission );
                                decals.push_back( di );
                                ++count;
                            };
                            const auto push_skin = [&]( const sprite_info & vspr, const int rot4 ) {
                                push_decal( vspr.atlas, static_cast<float>( dx ) + ox,
                                            static_cast<float>( dy ) + oy, wz + VEH_DECAL_Z,
                                            vspr.px_w / 32.0f, vspr.px_h / 32.0f, vspr,
                                            tone.shade, tone.shade, tone.shade, rot4,
                                            vehicle_emission );
                            };
                            // upright panel on a tile's edge plane whose outward
                            // normal is the world delta d. swap_u mirrors the
                            // sprite left-right; anchor_front anchors the span
                            // at the car's front (side panels run along the
                            // front-rear axis and corner sprites spill toward
                            // the front), otherwise the span is centered on the
                            // tile (front face panels run along the left-right
                            // axis). proud scales the 5mm offset along d that
                            // keeps the panel off the voxel body box face
                            // sharing this plane (the box writes depth, the
                            // panel (decal) does not, so a coplanar panel would
                            // lose the strict-LESS tie and vanish); -1 stands
                            // the panel off the OPPOSITE side — used by glass
                            // laid back onto the cabin box face. Panels go into
                            // the panels sub-stream (camera-sorted at
                            // assembly): the nearer panel always overdraws the
                            // farther one, whose mirrored backface then reads
                            // as the interior view.
                            // these vehicle sprites are 32x48 with a fully
                            // TRANSPARENT north spill zone (the (0,-16) sheet
                            // offset rows): the art exactly fills the 32x32
                            // footprint. Squashing the whole sprite into a
                            // footprint-sized quad wastes 1/3 of it on
                            // discarded pixels (the hood read as a short
                            // strip, the glass as a sliver) — crop the spill
                            // rows off the v range so the art fills the quad
                            const auto crop_spill = []( const sprite_info & s,
                            const point & soff ) {
                                sprite_info c = s;
                                if( s.px_h > 0 && soff.y < 0 ) {
                                    c.v0 += ( s.v1 - s.v0 ) *
                                            ( static_cast<float>( -soff.y ) /
                                              static_cast<float>( s.px_h ) );
                                }
                                return c;
                            };
                            // windshield footprint split (TP-22): the upright
                            // panel takes only the glass band (top of the
                            // footprint) — the gray cowl below it is flat
                            // gray153, invisible against the box top, so the
                            // cover surface comes from the hood decal instead
                            // (TP-23)
                            const auto glass_band = [&crop_spill]( const sprite_info & s,
                            const point & soff ) {
                                sprite_info c = crop_spill( s, soff );
                                c.v1 = c.v0 + ( c.v1 - c.v0 ) * VEH_WSH_GLASS_FRAC;
                                return c;
                            };
                            const auto push_panel = [&]( const sprite_info & pspr, const point & d,
                                                         const bool swap_u, const float base_z,
                                                         const float ph, const bool anchor_front,
                            const float proud = 1.0f ) {
                                if( count >= MAX_DRAW_INSTANCES ) {
                                    return;
                                }
                                const float plen = pspr.px_w / 32.0f;
                                sprite_info uspr = pspr;
                                if( swap_u ) {
                                    std::swap( uspr.u0, uspr.u1 );
                                }
                                float pcx;
                                float pcy;
                                bool run_ns;
                                if( d.x != 0 ) {
                                    // plane x = edge, runs N-S
                                    run_ns = true;
                                    pcx = static_cast<float>( dx ) + ( d.x > 0 ? 1.0f : 0.0f );
                                    if( anchor_front ) {
                                        const float sgn = front_dir.y > 0 ? 1.0f : -1.0f;
                                        const float fedge = static_cast<float>( dy ) +
                                                            ( sgn > 0.0f ? 1.0f : 0.0f );
                                        pcy = fedge - sgn * ox - sgn * plen * 0.5f;
                                    } else {
                                        pcy = static_cast<float>( dy ) +
                                              ( swap_u ? 1.0f - ox - plen * 0.5f
                                                : ox + plen * 0.5f );
                                    }
                                } else {
                                    // plane y = edge, runs E-W
                                    run_ns = false;
                                    pcy = static_cast<float>( dy ) + ( d.y > 0 ? 1.0f : 0.0f );
                                    if( anchor_front ) {
                                        const float sgn = front_dir.x > 0 ? 1.0f : -1.0f;
                                        const float fedge = static_cast<float>( dx ) +
                                                            ( sgn > 0.0f ? 1.0f : 0.0f );
                                        pcx = fedge - sgn * ox - sgn * plen * 0.5f;
                                    } else {
                                        pcx = static_cast<float>( dx ) +
                                              ( swap_u ? 1.0f - ox - plen * 0.5f
                                                : ox + plen * 0.5f );
                                    }
                                }
                                // stand proud of the voxel body box face
                                // sharing this plane (see above)
                                pcx += d.x * 0.005f * proud;
                                pcy += d.y * 0.005f * proud;
                                decal_instance di;
                                di.mode = MODE_LINEQUAD_DECAL;
                                di.atlas = uspr.atlas;
                                push_instance( di.f, pcx, pcy, base_z, plen, ph, 1.0f, uspr,
                                               tone.shade, tone.shade, tone.shade,
                                               false, 0, false, run_ns ? 1.0f : 0.0f,
                                               ghost, tone.sat, false, false, false, 0,
                                               vehicle_emission );
                                di.sort_key = pcx * fwd_x + pcy * fwd_y;
                                panels.push_back( di );
                                ++count;
                            };

                            // skin: the flat 2D composite on the ground — bg
                            // first (the broken subtile carries the oriented
                            // base sprites there), fg second, 2D's order.
                            // TP-27: the skin is the car's NEAR-field
                            // appearance only — it draws exactly when the
                            // shell is hidden (near_hide, TP-20); past
                            // VEH_PROX_HIDE_DIST the 3D shell alone carries
                            // the car and the 2D floor sprites hide. vdrew
                            // (the gate every block below shares) only means
                            // "this tile has drawable art" and is decoupled
                            // from actually pushing the skin — otherwise the
                            // whole car would vanish at distance
                            bool vdrew = false; // 2D's ret: highlight/carried furniture gate
                            if( vl.bg_tex ) {
                                if( near_hide && count < MAX_DRAW_INSTANCES ) {
                                    push_skin( vl.bg, 0 );
                                }
                                vdrew = true;
                            }
                            if( vl.fg_tex ) {
                                if( near_hide && count < MAX_DRAW_INSTANCES ) {
                                    push_skin( vl.fg, vl.fg_rot4 );
                                }
                                vdrew = true;
                            }
                            // The near-field skin replaces the shell on screen,
                            // not in the light.  A compact voxel proxy preserves
                            // the vehicle's directional shadow without adding
                            // hidden shell pixels or camera-depth occluders.
                            if( near_hide && count < MAX_DRAW_INSTANCES ) {
                                const sprite_info &shadow_spr = vl.fg_tex ? vl.fg : vl.bg;
                                std::vector<float> &v = bucket_for( MODE_BOX,
                                                                    shadow_spr.atlas );
                                push_instance( v, static_cast<float>( dx ), static_cast<float>( dy ),
                                               wz + VEH_BODY_BASE, 1.0f, 1.0f,
                                               VEH_ROOF_Z - VEH_BODY_BASE, shadow_spr,
                                               1.0f, 1.0f, 1.0f, true, 0, false, -1.0f,
                                               false, 1.0f, false, false, false, 0,
                                               vehicle_emission, false, true );
                                ++count;
                            }
                            if( !vl.fg_tex && !vl.bg_tex ) {
                                // no sprite: the ASCII fallback
                                // draw_from_id_string_internal uses — the variant's
                                // direction-aware symbol in the part's color
                                const vpart_id &vpid = vd.id;
                                if( vpid.is_valid() &&
                                    vpid->variants.count( vd.variant.id ) ) {
                                    const vpart_variant &vv = vpid->variants.at( vd.variant.id );
                                    const char32_t vsym = vd.is_open ? U'\''
                                                          : vv.get_symbol_curses(
                                                              90_degrees * vrota, vd.is_broken );
                                    sprite_info vspr;
                                    if( glyph_sprite( vsym, vspr ) ) {
                                        if( near_hide && count < MAX_DRAW_INSTANCES ) {
                                            const ImVec4 vc = vpid->color;
                                            push_decal( vspr.atlas, static_cast<float>( dx ),
                                                        static_cast<float>( dy ), wz + VEH_DECAL_Z,
                                                        1.0f, 1.0f, vspr,
                                                        vc.x * tone.shade, vc.y * tone.shade,
                                                        vc.z * tone.shade, 0, vehicle_emission );
                                        }
                                        vdrew = true;
                                    }
                                }
                            }
                            // side panels on both exterior flanks (mount left
                            // (0,-1) and right (0,+1)), each resolved with its
                            // fixed frame (left: vrota 3, right: vrota 1 — the
                            // facings whose flank art is the full side
                            // elevation); the broken subtile's two layers
                            // become two panels in 2D order
                            bool got_side_panel = false;
                            if( vdrew && has_elevation && !near_hide ) {
                                for( const point dm : {
                                         point::north, point::south
                                     } ) {
                                    if( !exterior( dm ) ) {
                                        continue;
                                    }
                                    const bool is_left = dm.y < 0;
                                    const point d = rot_mount( dm, vrota );
                                    // TP-25: on rows at least 3 tiles wide the
                                    // side line tightens one tile inward — the
                                    // panel stands on the flank tile's INNER
                                    // edge against the cabin box's outer face
                                    // (passing -d moves the plane; proud -1
                                    // keeps the 5mm standoff pointing OUT of
                                    // that face) — closing the blank strip of
                                    // flank-tile box tops between the voxel
                                    // body and the panels. Narrow rows keep
                                    // the outer edge (nothing to tighten into)
                                    const point pd = wide_enough ? point( -d.x, -d.y ) : d;
                                    const float pproud = wide_enough ? -1.0f : 1.0f;
                                    const float sgn = d.x != 0
                                                      ? ( front_dir.y > 0 ? 1.0f : -1.0f )
                                                      : ( front_dir.x > 0 ? 1.0f : -1.0f );
                                    const bool swap_u = is_left == ( sgn > 0.0f );
                                    sprite_lookup_3d pl;
                                    lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                             TILE_CATEGORY::VEHICLE_PART, p, vsub,
                                                             is_left ? 3 : 1, false, pl,
                                                             vd.variant.id );
                                    if( pl.bg_tex ) {
                                        push_panel( pl.bg, pd, swap_u, wz + VEH_PANEL_BASE_Z,
                                                    pl.bg.px_h / 32.0f * VEH_PANEL_ZSCALE, true,
                                                    pproud );
                                    }
                                    if( pl.fg_tex ) {
                                        push_panel( pl.fg, pd, swap_u, wz + VEH_PANEL_BASE_Z,
                                                    pl.fg.px_h / 32.0f * VEH_PANEL_ZSCALE, true,
                                                    pproud );
                                    }
                                    got_side_panel = true;
                                }
                            }
                            // TP-25: a tightened flank tile (panel moved to
                            // its inner edge) gets NO voxel box — the box
                            // would bury the moved panel; the strip reads as
                            // the under-car gap instead (ground skin near,
                            // terrain past the proximity radius). Corner tiles
                            // tighten the same way; their hood/rear art is
                            // not drawn at all (TP-28 — stacking it on the
                            // middle column doubled that column's own art)
                            const bool flank_tightened = got_side_panel && wide_enough;
                            // the front face (TP-13, relaid flat in TP-19): the
                            // hood cover no longer stands at the front edge —
                            // it lies ON TOP of the hood row's body box,
                            // exactly covering the 1x1 top face; the box's gray
                            // front face is the fascia. The sprite still
                            // resolves with the fixed vrota=2 frame (the car
                            // faces the 2D camera there, so the art is the
                            // front view with the grille band at the image's
                            // bottom); flat-decal rot4 turns that bottom edge
                            // toward the real front (rot4 k puts the image
                            // bottom to S,W,N,E for k=0,1,2,3 — facings
                            // N,E,S,W = vrota 0,1,2,3 need k = (vrota+2)&3;
                            // fg additionally carries the lookup's own
                            // quarter-turn, like the skin does)
                            const point left_dir = rot_mount( point::north, vrota );
                            const point front_axis = front_dir.x != 0 ? point::south
                                                     : point::east;
                            const bool front_swap = front_axis != left_dir;
                            // TP-28: a tightened corner tile draws NO hood
                            // art — its decal shifted onto the middle column
                            // (TP-25) doubled that column's own cover even
                            // when cropped to the light strip, so the corner
                            // cover art is simply omitted (user decision);
                            // the cover's width is the middle columns' own
                            if( vdrew && has_elevation && !near_hide && !flank_tightened &&
                                exterior( point::east ) ) {
                                // hood cover: front-exterior tile, laid flat on
                                // the body box top
                                sprite_lookup_3d ql;
                                lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                         TILE_CATEGORY::VEHICLE_PART, p, vsub,
                                                         2, false, ql, vd.variant.id );
                                const int hood_rot4 = ( vrota + 2 ) & 3;
                                // TP-23: windshield#cover sprites are glass +
                                // front cover in one tile — in 2D the cover
                                // visually spans the hood row AND the
                                // windshield row behind it. The windshield
                                // sprite's cowl half is flat gray153 (=
                                // the box top color, invisible laid flat), so
                                // when an unroofed windshield row sits right
                                // behind, stretch this decal over BOTH rows'
                                // box tops (same 0.80 height: UC windshield
                                // sprites are 32x48 spill tiles like the
                                // hood's): the grille stays at the front edge
                                // and the diagonal streaks cross onto the
                                // windshield row — one continuous two-row
                                // cover, like 2D. Roofed windshield rows
                                // (fire truck: windshield+roof on one tile,
                                // box top 1.35) and non-windshield neighbors
                                // keep the 1x1 footprint.
                                const point_rel_ms behind_mount = mount +
                                                                  point_rel_ms( -1, 0 );
                                const vpart_display vd_behind =
                                    ccb::domains::vehicles::interaction::get_display_of_tile( veh, behind_mount );
                                const bool hood_two_rows =
                                    vd_behind.id.is_valid() &&
                                    vd_behind.id->has_flag( VPFLAG_WINDOW ) &&
                                    !vd_behind.id->has_flag( VPFLAG_OPENABLE ) &&
                                    !vd_behind.id->has_flag( "DOOR" ) &&
                                    !row_has_roof( behind_mount );
                                float hdx = dx;
                                float hdy = dy;
                                float hsx = 1.0f;
                                float hsy = 1.0f;
                                if( hood_two_rows ) {
                                    hdx += rear_dir.x < 0 ? -1.0f : 0.0f;
                                    hdy += rear_dir.y < 0 ? -1.0f : 0.0f;
                                    hsx += std::abs( rear_dir.x );
                                    hsy += std::abs( rear_dir.y );
                                }
                                if( ql.bg_tex ) {
                                    push_decal( ql.bg.atlas, hdx, hdy,
                                                wz + box_top + 0.005f,
                                                hsx, hsy, crop_spill( ql.bg, ql.offset ),
                                                tone.shade, tone.shade, tone.shade,
                                                hood_rot4 );
                                }
                                if( ql.fg_tex ) {
                                    push_decal( ql.fg.atlas, hdx, hdy,
                                                wz + box_top + 0.005f,
                                                hsx, hsy, crop_spill( ql.fg, ql.offset ),
                                                tone.shade, tone.shade, tone.shade,
                                                ( ql.fg_rot4 + hood_rot4 ) & 3 );
                                }
                            }
                            // windshield panel: glass parts that got no side panel
                            // (the A-pillar corner pieces live on the flanks and
                            // are covered by the side panels). TP-19: when the
                            // cabin row behind/ahead is roofed, the glass lies
                            // back onto the cabin body box's EXPOSED vertical
                            // face — the stretch between this tile's box top and
                            // the roof line — flush against it (proud -1 keeps
                            // it off the box face it covers); the old position
                            // (own tile's edge toward the nearer end, 0.55-1.35)
                            // dangled a tile away from the cabin and its lower
                            // band sank into the neighbor box. Roofless cars
                            // (no cabin wall to stick to) keep the old
                            // placement. Front/rear split: the glass nearer the
                            // rear (sedans' rear windshield) uses the
                            // rear-facing frame and sticks to the cabin box's
                            // rear face
                            const point right_dir = rot_mount( point::south, vrota );
                            const point rear_axis = rear_dir.x != 0 ? point::south
                                                    : point::east;
                            const bool rear_swap = rear_axis != right_dir;
                            const bool is_windshield = vd.id.is_valid() &&
                                                       vd.id->has_flag( VPFLAG_WINDOW ) &&
                                                       !vd.id->has_flag( VPFLAG_OPENABLE ) &&
                                                       !vd.id->has_flag( "DOOR" );
                            if( vdrew && is_windshield && !got_side_panel &&
                                !near_hide ) {
                                int dist_front = 0;
                                for( point_rel_ms m = mount + point_rel_ms( 1, 0 );
                                     dist_front < 40 &&
                                     !veh.parts_at_relative( m, true, false ).empty();
                                     m += point_rel_ms( 1, 0 ) ) {
                                    ++dist_front;
                                }
                                int dist_rear = 0;
                                for( point_rel_ms m = mount + point_rel_ms( -1, 0 );
                                     dist_rear < 40 &&
                                     !veh.parts_at_relative( m, true, false ).empty();
                                     m += point_rel_ms( -1, 0 ) ) {
                                    ++dist_rear;
                                }
                                const bool rear_glass = dist_rear < dist_front;
                                sprite_lookup_3d ql;
                                lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                         TILE_CATEGORY::VEHICLE_PART, p, vsub,
                                                         rear_glass ? 0 : 2, false, ql,
                                                         vd.variant.id );
                                // the cabin sits on the far side from the
                                // nearer end: behind the front glass, ahead of
                                // the rear glass
                                const bool cabin_roofed = row_has_roof( mount +
                                                                        ( rear_glass ? point_rel_ms( 1, 0 )
                                                                                : point_rel_ms( -1, 0 ) ) );
                                const bool flush_cabin = cabin_roofed && !roof_covered;
                                const point glass_dir = flush_cabin
                                                        ? ( rear_glass ? front_dir : rear_dir )
                                                        : ( rear_glass ? rear_dir : front_dir );
                                const bool glass_swap = rear_glass ? rear_swap : front_swap;
                                const float glass_z = flush_cabin ? wz + box_top
                                                      : wz + VEH_WSH_BASE_Z;
                                const float glass_h = flush_cabin
                                                      ? VEH_ROOF_Z - box_top
                                                      : VEH_WSH_H;
                                const float glass_proud = flush_cabin ? -1.0f : 1.0f;
                                // TP-21/22 sprite split: crop the empty spill
                                // rows everywhere; flush panels take only the
                                // black glass band (stretched over the exposed
                                // cabin face — TP-19's exact-fit intent);
                                // roofless panels keep the whole footprint.
                                // The gray cowl half is NOT laid flat here:
                                // it is gray153-on-gray153 against the box
                                // top (invisible) — the cover surface comes
                                // from the hood decal stretched over both
                                // rows (TP-23)
                                if( ql.bg_tex ) {
                                    push_panel( flush_cabin
                                                ? glass_band( ql.bg, ql.offset )
                                                : crop_spill( ql.bg, ql.offset ),
                                                glass_dir, glass_swap,
                                                glass_z, glass_h, false, glass_proud );
                                }
                                if( ql.fg_tex ) {
                                    push_panel( flush_cabin
                                                ? glass_band( ql.fg, ql.offset )
                                                : crop_spill( ql.fg, ql.offset ),
                                                glass_dir, glass_swap,
                                                glass_z, glass_h, false, glass_proud );
                                }
                            }
                            // rear fascia (TP-14): the mirror of the front face —
                            // rear-exterior tiles with elevation art stand their
                            // rear-facing frame (vrota=0, drawn for the car
                            // facing away from the 2D camera) on the rear edge
                            // plane, at full side-panel height (tailgates and
                            // rear boards reach the roof line). Rear corner tiles
                            // also carry a side panel — the two form the corner.
                            // TP-28: a TIGHTENED rear corner tile draws no
                            // fascia at all — shifted onto the middle column
                            // (TP-25) it doubled that column's own panel even
                            // when cropped to the light strip, so the corner
                            // art is simply omitted (user decision); the rear
                            // face's width is the middle columns' own
                            if( vdrew && has_elevation && !near_hide && !flank_tightened &&
                                exterior( point::west ) ) {
                                sprite_lookup_3d rl;
                                lookup_sprite_layers_3d( tiles, "vp_" + vd.id.str(),
                                                         TILE_CATEGORY::VEHICLE_PART, p, vsub,
                                                         0, false, rl, vd.variant.id );
                                if( rl.bg_tex ) {
                                    push_panel( rl.bg, rear_dir, rear_swap,
                                                wz + VEH_PANEL_BASE_Z + 0.30f,
                                                rl.bg.px_h / 32.0f * VEH_PANEL_ZSCALE,
                                                false );
                                }
                                if( rl.fg_tex ) {
                                    push_panel( rl.fg, rear_dir, rear_swap,
                                                wz + VEH_PANEL_BASE_Z + 0.30f,
                                                rl.fg.px_h / 32.0f * VEH_PANEL_ZSCALE,
                                                false );
                                }
                            }
                            // box-top art (TP-24): a body tile that is none of
                            // the four paneled roles (side panel / rear fascia /
                            // hood cover / windshield) and has no roof shows
                            // its 2D sprite on the voxel box top — pickup beds,
                            // roadster seats, bike frames... The sprite is the
                            // skin's own lookup (real facing frame, open/broken
                            // variants match 2D), cropped to the footprint and
                            // laid 1x1 on the box top, same rule as the hood
                            // decal. Role tests reuse the paneled blocks'
                            // conditions (a front/rear-exterior tile WITHOUT
                            // elevation art stands no panel — a bike head tube,
                            // a pickup bed's tail row — and falls through to
                            // here, which is exactly the intent).
                            const bool hood_tile = has_elevation &&
                                                   exterior( point::east );
                            const bool rear_tile = has_elevation &&
                                                   exterior( point::west );
                            if( vdrew && !near_hide && !roof_covered &&
                                !got_side_panel && !is_windshield &&
                                !hood_tile && !rear_tile && !is_mirror ) {
                                if( vl.bg_tex ) {
                                    push_decal( vl.bg.atlas, static_cast<float>( dx ),
                                                static_cast<float>( dy ),
                                                wz + box_top + 0.005f,
                                                1.0f, 1.0f, crop_spill( vl.bg, vl.offset ),
                                                tone.shade, tone.shade, tone.shade, 0,
                                                vehicle_emission );
                                }
                                if( vl.fg_tex ) {
                                    push_decal( vl.fg.atlas, static_cast<float>( dx ),
                                                static_cast<float>( dy ),
                                                wz + box_top + 0.005f,
                                                1.0f, 1.0f, crop_spill( vl.fg, vl.offset ),
                                                tone.shade, tone.shade, tone.shade,
                                                vl.fg_rot4, vehicle_emission );
                                }
                            }
                            // wing mirror (TP-26): a protrusion mounted
                            // OUTSIDE the hull. No voxel box (excluded
                            // below); the sprite lies flat FACING UP at
                            // beltline height on the body tile just inboard
                            // (the tile whose side panel the mirror is glued
                            // to): its inner edge touches the panel, the art
                            // reaches outboard like the real mirror on its
                            // stalk. Falls back to the mirror's own tile if
                            // no inboard body tile exists
                            if( is_mirror && vdrew && !near_hide ) {
                                point minv;
                                for( const point dm : {
                                         point::north, point::south,
                                         point::west, point::east
                                     } ) {
                                    if( !veh.parts_at_relative( mount + point_rel_ms( dm.x, dm.y ),
                                                                true, false ).empty() ) {
                                        minv = rot_mount( dm, vrota );
                                        break;
                                    }
                                }
                                const float mdx = static_cast<float>( dx + minv.x );
                                const float mdy = static_cast<float>( dy + minv.y );
                                if( vl.bg_tex && count < MAX_DRAW_INSTANCES ) {
                                    push_decal( vl.bg.atlas, mdx, mdy,
                                                wz + VEH_MIRROR_Z + 0.005f,
                                                1.0f, 1.0f, vl.bg,
                                                tone.shade, tone.shade, tone.shade, 0 );
                                }
                                if( vl.fg_tex && count < MAX_DRAW_INSTANCES ) {
                                    push_decal( vl.fg.atlas, mdx, mdy,
                                                wz + VEH_MIRROR_Z + 0.005f,
                                                1.0f, 1.0f, vl.fg,
                                                tone.shade, tone.shade, tone.shade,
                                                vl.fg_rot4 );
                                }
                            }
                            // voxel body (TP-17 + TP-18): every vehicle tile
                            // with a display part gets a solid box, so the
                            // whole car has a body — not just the roofed cabin.
                            // Height by part kind (roof_covered / box_top
                            // computed above): roofed rows reach the roof line;
                            // unroofed tiles rise with the sprite's northward
                            // spill (the part's height): 32x32 frame/bed a low
                            // chassis deck, 32x48 door/hood mid-height, 32x64
                            // tall body high. The box top faces form the
                            // roof/deck, the side faces are the body at the
                            // outline. Adjacent boxes' shared faces are exactly
                            // coplanar with identical corners, so the
                            // strict-LESS loser is stable — no shimmer; the
                            // panel stream stands 5mm proud of these faces. No
                            // roof art exists (vp_roof is a placeholder solid;
                            // part colors are ASCII colors), so the box is
                            // untextured flat gray x tile light — 0.6 = the
                            // gray153 the body part sprites themselves use
                            // (TP-21). BOX is in the
                            // camera->player soft mask list: the body carves
                            // open around a passenger like a building roof.
                            // Near the player the box hides with the rest of
                            // the shell (near_hide above). Two tiles never
                            // get a box: a tightened flank tile (TP-25 — the
                            // panel moved to its inner edge, a box here would
                            // bury it; the gap reads as the under-car space)
                            // and a wing mirror tile (TP-26 — a protrusion on
                            // a stalk, its flat art is drawn above instead).
                            if( !near_hide && !flank_tightened && !is_mirror &&
                                count < MAX_DRAW_INSTANCES ) {
                                sprite_info rspr; // untextured -> white fallback x color
                                std::vector<float> &v = bucket_for( MODE_BOX, nullptr );
                                push_instance( v, static_cast<float>( dx ),
                                               static_cast<float>( dy ), wz + VEH_PANEL_BASE_Z + 0.30f,
                                               1.0f, 1.0f, box_top - VEH_PANEL_BASE_Z - 0.30f, rspr,
                                               0.6f * tone.shade, 0.6f * tone.shade,
                                               0.6f * tone.shade,
                                               false, 0, false, -1.0f, ghost, tone.sat,
                                               false, false, false, 0, vehicle_emission );
                                ++count;
                            }
                            // roof-mounted equipment (TP-16): police lights,
                            // solar panels, floodlights, turrets... live at
                            // location on_roof and are the tile's display part
                            // (z_order 9; hidden from passengers inside, exactly
                            // like 2D). Draw their sprite ON the roof cover with
                            // the SAME footprint+sheet offset as the ground skin
                            // (TP-21: TP-17's centered 1x1 squash shrank the art
                            // into a floating fragment per tile — the police
                            // light bar's red/blue halves mount on adjacent
                            // tiles and must touch like 2D, slight spill offset
                            // included). Near the player the ground skin also
                            // stays (TP-27), so a torn-open roof still shows
                            // something on the floor there.
                            // TP-29: the sheet spill points world NORTH — for an
                            // E/W-facing car that's LATERAL, and the E/W frames
                            // draw the equipment standing up INTO the spill rows
                            // (the light bar's art reaches half a tile out).
                            // With the flank boxes gone (TP-25) that half tile
                            // hangs in the air off the tightened roof edge.
                            // Drop the spill for E/W-facing cars: the quad top
                            // starts at the tile's north edge and the art lands
                            // centered on the tile. N/S frames keep their art
                            // inside the tile already, so they keep the 2D
                            // footprint unchanged
                            namespace vrp = ccb::domains::vehicles::render_plan;
                            if( roof_covered && vdrew && !near_hide &&
                                vrp::is_roof_layer( vrp::classify_part_layer( *vd.id ) ) ) {
                                const float eq_oy = ( vrota & 1 ) ? 0.0f : oy;
                                if( vl.bg_tex && count < MAX_DRAW_INSTANCES ) {
                                    push_decal( vl.bg.atlas, static_cast<float>( dx ) + ox,
                                                static_cast<float>( dy ) + eq_oy,
                                                wz + VEH_ROOF_Z + 0.005f,
                                                vl.bg.px_w / 32.0f, vl.bg.px_h / 32.0f,
                                                vl.bg,
                                                tone.shade, tone.shade, tone.shade, 0,
                                                vehicle_emission );
                                }
                                if( vl.fg_tex && count < MAX_DRAW_INSTANCES ) {
                                    push_decal( vl.fg.atlas, static_cast<float>( dx ) + ox,
                                                static_cast<float>( dy ) + eq_oy,
                                                wz + VEH_ROOF_Z + 0.005f,
                                                vl.fg.px_w / 32.0f, vl.fg.px_h / 32.0f,
                                                vl.fg,
                                                tone.shade, tone.shade, tone.shade,
                                                vl.fg_rot4, vehicle_emission );
                                }
                            }
                            if( vdrew && vd.has_cargo && count < MAX_DRAW_INSTANCES ) {
                                // cargo contents marker, the same highlight_item
                                // tile 2D draws over cargo-carrying part tiles
                                sprite_info hspr;
                                if( lookup_sprite( tiles, "highlight_item", TILE_CATEGORY::NONE,
                                                   p, hspr ) ) {
                                    push_decal( hspr.atlas, static_cast<float>( dx ),
                                                static_cast<float>( dy ), wz + VEH_DECAL_Z,
                                                1.0f, 1.0f, hspr,
                                                tone.shade, tone.shade, tone.shade, 0 );
                                }
                            }
                            if( vdrew && !vd.carried_furn.empty() && count < MAX_DRAW_INSTANCES ) {
                                // furniture tied down on the part (bike racks...):
                                // 2D draws it after the vpart with subtile 0 / rota 0
                                sprite_lookup_3d fl;
                                lookup_sprite_layers_3d( tiles, vd.carried_furn,
                                                         TILE_CATEGORY::FURNITURE, p, 0, 0,
                                                         false, fl );
                                if( fl.fg_tex ) {
                                    const float fox = fl.offset.x / 32.0f;
                                    const float foy = fl.offset.y / 32.0f;
                                    const float fsx = fl.fg.px_w / 32.0f;
                                    const float fsy = fl.fg.px_h / 32.0f;
                                    push_decal( fl.fg.atlas, static_cast<float>( dx ) + fox,
                                                static_cast<float>( dy ) + foy, wz + VEH_DECAL_Z,
                                                fsx, fsy, fl.fg,
                                                tone.shade, tone.shade, tone.shade,
                                                fl.fg_rot4 );
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // paper doll: the base body billboard plus every overlay layer 2D's
    // draw_entity_with_overlays draws, with exactly its ids and order
    // (Character::get_overlay_ids / monster::get_overlay_ids resolved through
    // find_overlay_looks_like). Overlay canvases are placed with the same
    // tile-origin + sheet-offset rule 2D uses, scaled to the body's pixel size,
    // and nudged toward the camera per layer so the strict-LESS depth test
    // stacks them correctly even across tilesheet draw calls.
    auto push_entity = [&]( const Creature & critter, const tripoint_bub_ms & p,
                            const float dx, const float dy, const float wz,
    const tile_tone & tone ) {
        g_emit_logical_z = wz;
        std::string sprite_id;
        TILE_CATEGORY cat = TILE_CATEGORY::NONE;
        float size_scale = 1.0f;
        bool male = true;
        std::string variant;
        std::vector<std::optional<color_grading_mask>> overlay_masks;
        const std::optional<color_grading_mask> mask = critter.get_color_grading_mask();
        std::vector<std::pair<std::string, std::string>> overlays;
        if( const monster *m = critter.as_monster() ) {
            sprite_id = m->type->id.str();
            cat = TILE_CATEGORY::MONSTER;
            size_scale = creature_size_scale( m->get_size() );
            // Skitterbot's 108500 ml volume is only 500 ml over the medium
            // threshold. Keep this small-dog robot from becoming a 2.52m giant.
            if( m->type->id.str() == "mon_skitterbot" ) {
                size_scale = creature_size_scale( creature_size::small );
            }
            overlays = m->get_overlay_ids( &overlay_masks );
            if( ccb::domains::creatures::is_weather_frozen( *m ) ) {
                variant = "frozen";
            }
        } else if( const Character *ch = critter.as_character() ) {
            size_scale = CHARACTER_SIZE_SCALE;
            male = ch->get_gender();
            const std::vector<trait_id> look_muts = ccb::domains::character::get_functioning_mutations( *ch,
                                                    true, false,
            []( const mutation_branch & mut ) {
                return mut.override_look.has_value();
            } );
            if( look_muts.empty() ) {
                sprite_id = ch->is_npc() ? ( male ? "npc_male" : "npc_female" )
                            : ( male ? "player_male" : "player_female" );
                overlays = ccb::domains::character::get_overlay_ids( *ch,  &overlay_masks );
            } else {
                // 2D draws the mutation's override tile instead of a body and
                // keeps only effect/move-mode overlays
                const mutation_branch::OverrideLook &look =
                    look_muts.front().obj().override_look.value();
                sprite_id = look.id;
                const auto cat_it = to_TILE_CATEGORY.find( look.tile_category );
                cat = cat_it != to_TILE_CATEGORY.end() ? cat_it->second : TILE_CATEGORY::NONE;
                overlays = ccb::domains::character::get_overlay_ids_when_override_look( *ch );
            }
        } else {
            return;
        }
        sprite_info cspr;
        const bool ctex = lookup_sprite( tiles, sprite_id, cat, p, cspr, 0, nullptr, variant, mask );
        const float ch = CREATURE_BASE_HEIGHT * size_scale;
        const float cw = ch * std::clamp( cspr.aspect, 0.4f, 2.5f );
        // canvas bottom of the body sprite, as the single-billboard path placed it
        const float zbase = wz + terrain_height_offset( here, p ) - ch * cspr.base_drop;
        int creature_relation = CREATURE_NEUTRAL_FLAG;
        switch( critter.attitude_to( you ) ) {
            case Creature::Attitude::HOSTILE:
                creature_relation = CREATURE_HOSTILE_FLAG;
                break;
            case Creature::Attitude::FRIENDLY:
                creature_relation = CREATURE_FRIENDLY_FLAG;
                break;
            default:
                break;
        }
        {
            std::vector<float> &v = bucket_for( MODE_BILLBOARD, ctex ? cspr.atlas : nullptr );
            push_instance( v, dx + 0.5f, dy + 0.5f, zbase, cw, ch, 1.0f, cspr,
                           tone.shade, tone.shade, tone.shade,
                           false, 0, false, -1.0f, false, tone.sat,
                           false, false, false, creature_relation );
            ++count;
        }
        if( !ctex || cspr.px_h <= 0 || cspr.px_w <= 0 ) {
            return;
        }
        // meters per sprite pixel: the body canvas sets the scale every layer
        // shares, so an overlay canvas lands exactly where 2D draws it
        const float px_scale = ch / static_cast<float>( cspr.px_h );
        const float base_center_px = cspr.offset.x + cspr.px_w * 0.5f;
        const float rgt_x = std::sin( g_yaw );
        const float rgt_y = -std::cos( g_yaw );
        int layer = 0;
        int resolved = 0;
        std::string resolved_ids;
        for( size_t i = 0; i < overlays.size(); ++i ) {
            const std::pair<std::string, std::string> &overlay = overlays[i];
            if( count >= MAX_DRAW_INSTANCES ) {
                return;
            }
            std::string draw_id;
            if( !tiles->find_overlay_looks_like_3d( male, overlay.first, overlay.second, draw_id ) ) {
                continue;
            }
            sprite_info ospr;
            const bool icon = is_creature_overlay_icon( overlay.first );
            const std::optional<color_grading_mask> overlay_mask = icon ? std::nullopt :
                    i < overlay_masks.size() && overlay_masks[i] ? overlay_masks[i] : mask;
            if( !lookup_sprite( tiles, draw_id, TILE_CATEGORY::NONE, p, ospr,
                                0, nullptr, "", overlay_mask, !icon && cspr.frozen_fallback ) ||
                ospr.px_h <= 0 || ospr.px_w <= 0 ) {
                continue;
            }
            ++layer;
            ++resolved;
            if( resolved <= 8 ) {
                resolved_ids += resolved_ids.empty() ? "" : ",";
                resolved_ids += draw_id;
            }
            const float oh = ospr.px_h * px_scale;
            const float ow = oh * std::clamp( ospr.aspect, 0.4f, 2.5f );
            // 2D places each layer at tile origin + its sheet sprite offset, so
            // the canvas-bottom/center difference to the body canvas is the
            // layer's displacement (a hat must not drop its opaque bottom to
            // the ground, so per-sprite base_drop is NOT usable here)
            const float zbot = zbase - static_cast<float>(
                                   ( ospr.offset.y + ospr.px_h ) - ( cspr.offset.y + cspr.px_h ) ) *
                               px_scale;
            const float dpx = ( ospr.offset.x + ospr.px_w * 0.5f ) - base_center_px;
            // strict-LESS depth: each later layer sits a bit closer to the camera
            const float off = 0.004f * std::min( layer, 24 );
            const float ax = dx + 0.5f + rgt_x * dpx * px_scale - fwd_x * off;
            const float ay = dy + 0.5f + rgt_y * dpx * px_scale - fwd_y * off;
            std::vector<float> &v = bucket_for( MODE_BILLBOARD, ospr.atlas );
            push_instance( v, ax, ay, zbot, ow, oh, 1.0f, ospr,
                           tone.shade, tone.shade, tone.shade,
                           false, 0, false, -1.0f, false, tone.sat,
                           false, false, false, creature_relation );
            ++count;
        }
        // TEMP paper-doll bring-up diagnostic: one line per base sprite
        static std::unordered_set<std::string> doll_logged;
        if( doll_logged.size() < 120 && doll_logged.insert( sprite_id ).second ) {
            write_status( "doll: " + sprite_id + " overlays=" +
                          std::to_string( overlays.size() ) + " resolved=" +
                          std::to_string( resolved ) + " ids=" + resolved_ids );
        }
    };
    g_shadow_only_gather = false;

    // Creatures live in the tracker, not the map. Visit their actual occupied
    // positions instead of scanning every tile (and every active NPC per empty
    // tile). Sort back into the old z/y/x order, and still ask creature_at for
    // the displayed occupant so riding and hallucination rules stay unchanged.
    if( count >= MAX_DRAW_INSTANCES ) {
        return count;
    }
    creature_tracker &tracker = get_creature_tracker();
    static std::unordered_set<tripoint_bub_ms> occupied;
    occupied.clear();
    for( const Creature &candidate : g->all_creatures() ) {
        const tripoint_bub_ms p = candidate.pos_bub();
        const int dz = p.z() - cz;
        const point d( p.x() - center.x(), p.y() - center.y() );
        if( p.z() < zmin || p.z() > zmax || std::abs( d.x ) > VIEW_RADIUS ||
            std::abs( d.y ) > VIEW_RADIUS || !here.inbounds( p ) ) {
            continue;
        }
        if( dz != 0 && ( std::abs( d.x ) > REGION_RADIUS || std::abs( d.y ) > REGION_RADIUS ) ) {
            continue;
        }
        if( dz < 0 && p.z() < lowest_vis_z ) {
            continue;
        }
        if( dz > 0 && dollhouse[( d.y + REGION_RADIUS ) * REGION_SIZE + ( d.x + REGION_RADIUS )] ) {
            continue;
        }
        if( !tile_in_frusta( frustum, caster_frustum, d, dz * LEVEL_HEIGHT ) ) {
            continue;
        }
        occupied.insert( p );
    }
    static std::vector<tripoint_bub_ms> creature_positions;
    creature_positions.assign( occupied.begin(), occupied.end() );
    std::sort( creature_positions.begin(), creature_positions.end(),
    []( const tripoint_bub_ms & a, const tripoint_bub_ms & b ) {
        if( a.z() != b.z() ) {
            return a.z() < b.z();
        }
        if( a.y() != b.y() ) {
            return a.y() < b.y();
        }
        return a.x() < b.x();
    } );
    g_profile.creature_positions += creature_positions.size();
    uint64_t creature_hash = TERRAIN_GRID_HASH_BASIS;
    for( const tripoint_bub_ms &p : creature_positions ) {
        creature_hash = ( creature_hash ^ static_cast<uint64_t>( p.x() ) ) * TERRAIN_GRID_HASH_PRIME;
        creature_hash = ( creature_hash ^ static_cast<uint64_t>( p.y() ) ) * TERRAIN_GRID_HASH_PRIME;
        creature_hash = ( creature_hash ^ static_cast<uint64_t>( p.z() ) ) * TERRAIN_GRID_HASH_PRIME;
    }
    g_creature_caster_hash = creature_hash;
    for( const tripoint_bub_ms &p : creature_positions ) {
        g_shadow_only_gather = g_same_level_only && p.z() > cz;
        if( count >= MAX_DRAW_INSTANCES ) {
            return count;
        }
        const int dz = p.z() - cz;
        const float wz = dz * LEVEL_HEIGHT;
        const level_cache &cache = here.get_cache_ref( p.z() );
        const Creature *critter = tracker.creature_at( p );
        if( !critter ) {
            continue;
        }
        // the same test 2D's draw_critter_at uses: light, line of
        // sight, distance, invisibility and ALWAYS_VISIBLE are all
        // handled there; the avatar itself is always visible
        if( !you.sees( here, *critter ) ) {
            continue;
        }
        // the creature takes its tile's light tone, exactly like 2D's
        // critter sprites do through the lit shader. a creature 2D draws
        // on an otherwise invisible tile (ALWAYS_VISIBLE, special
        // vision) uses fixed lighting there, so keep it full color.
        const lit_level cll = dz > 0 ? upper_lit_at( cache, p )
                              : cache.visibility_cache[p.x()][p.y()];
        const bool cll_clear = cll == lit_level::LOW || cll == lit_level::LIT ||
                               cll == lit_level::BRIGHT;
        const tile_tone tone = cll_clear ? tone_for( cache, p, cll )
                               : tile_tone{ 1.0f, nv_tint ? 0.0f : 1.0f };
        push_entity( *critter, p, static_cast<float>( p.x() - center.x() ),
                     static_cast<float>( p.y() - center.y() ), wz, tone );
    }
    g_shadow_only_gather = false;


    if( distant_terrain_enabled() ) {
        using bucket_ref = std::vector<float> &;
        const far_gather_callbacks far_cb{
            [&]( const int mode, SDL_Texture * atlas ) -> bucket_ref {
                return bucket_for( mode, atlas );
            },
            gray_los_visible,
            gather_memory_tile,
            gather_structure_tile,
        };
        if( !gather_distant_terrain( here, you, center, upos, current_world, current_dimension,
                                     buckets, count, frustum, caster_frustum, far_cb ) ) {
            return count;
        }
    }


    // World-space north compass: a waist-height northern arc and a camera-facing
    // N at negative map y. Orbiting the camera never changes their orientation.
    g_shadow_only_gather = false;
    g_emit_logical_z = std::numeric_limits<float>::quiet_NaN();
    if( upos.z() == center.z() && g_ctx.compass_tex && count + 2 <= MAX_DRAW_INSTANCES ) {
        const float pcx = static_cast<float>( upos.x() - center.x() ) + 0.5f;
        const float pcy = static_cast<float>( upos.y() - center.y() ) + 0.5f;
        const float compass_z = ( upos.z() - cz ) * LEVEL_HEIGHT +
                                terrain_height_offset( here, upos ) + COMPASS_WAIST_Z;
        sprite_info arc;
        arc.atlas = g_ctx.compass_tex;
        arc.u1 = 1.0f;
        arc.v1 = 1.0f;
        std::vector<float> &av = bucket_for( MODE_FLATQUAD_DECAL, arc.atlas );
        push_instance( av, pcx - COMPASS_QUAD_SIZE * 0.5f, pcy - COMPASS_QUAD_SIZE * 0.5f,
                       compass_z, COMPASS_QUAD_SIZE, COMPASS_QUAD_SIZE, 1.0f, arc,
                       1.0f, 1.0f, 1.0f, false, 0, false, -1.0f, false, 1.0f, false, true );
        ++count;
        sprite_info north;
        if( glyph_sprite( U'N', north ) ) {
            const float height = 0.45f;
            const float width = height * std::clamp( north.aspect, 0.5f, 2.0f );
            const float radius = COMPASS_QUAD_SIZE * 0.5f * COMPASS_ARC_RADIUS_UV;
            std::vector<float> &nv = bucket_for( MODE_BILLBOARD, north.atlas );
            push_instance( nv, pcx, pcy - radius, compass_z, width, height, 1.0f, north,
                           1.0f, 1.0f, 1.0f, false, 0, false, -1.0f, false, 1.0f, false, true );
            ++count;
        }
    }

    // hover preselection box + game-driven cursors (targeting, construction...):
    // a thin slab carrying the tileset's highlight/cursor sprite
    auto push_cursor_slab = [&]( const tripoint_bub_ms & tp, const char *sprite,
    const std::optional<point> &subtile ) {
        if( count >= MAX_DRAW_INSTANCES || tp.z() != center.z() ) {
            return;
        }
        const tripoint_rel_ms rel = tp - center;
        g_emit_logical_z = ( tp.z() - cz ) * LEVEL_HEIGHT;
        const float cursor_z = g_emit_logical_z + terrain_height_offset( here, tp ) + 0.002f;
        sprite_info cspr;
        const bool ctex = lookup_sprite( tiles, sprite, TILE_CATEGORY::NONE, tp, cspr );
        std::vector<float> &v = bucket_for( MODE_BOX, ctex ? cspr.atlas : nullptr );
        const float ox = subtile ? static_cast<float>( rel.x() ) + subtile->x * 0.125f :
                         static_cast<float>( rel.x() );
        const float oy = subtile ? static_cast<float>( rel.y() ) + subtile->y * 0.125f :
                         static_cast<float>( rel.y() );
        const float sz = subtile ? 0.125f : 1.0f;
        push_instance( v, ox, oy, cursor_z, sz, sz, 0.05f, cspr, 1.0f, 1.0f, 1.0f );
        mark_cursor( v );
        if( terrain_height_enabled() && tp.z() == 0 ) {
            mark_terrain_height( v );
        }
        ++count;
    };
    // Match the native tiles vehicle indicator: the next facing, ten tiles
    // ahead, using the same game option, map-level anchor and cursor sprite.
    if( you.body_state().controlling_vehicle ) {
        const std::optional<tripoint_rel_ms> indicator_offset =
            g->get_veh_dir_indicator_location( true );
        if( indicator_offset ) {
            push_cursor_slab( tripoint_bub_ms( upos.xy(), center.z() ) + indicator_offset->xy(),
                              "cursor", std::nullopt );
        }
    }
    // forward movement marker: the tile the "up" key steps to, i.e. screen
    // forward. the tileset's line_target brackets (yellow in UC) mark it as a
    // destination, visibly distinct from the white mouse hover below; its
    // position next to the player shows whether the step is orthogonal or
    // diagonal. while controlling a vehicle the direction keys steer, so the
    // marker would lie.
    const auto has_game_cursor = [&]( const tripoint_bub_ms & tp ) {
        for( const auto &c : g_game_cursors ) {
            if( c.pos == tp ) {
                return true;
            }
        }
        return false;
    };
    std::optional<tripoint_bub_ms> move_marker;
    if( !get_avatar().body_state().controlling_vehicle && upos.z() == center.z() ) {
        const point_rel_ms w = compass8[camera_forward_octant()];
        const tripoint_bub_ms tp = upos + tripoint( w.x(), w.y(), 0 );
        if( here.inbounds( tp ) && !has_game_cursor( tp ) ) {
            push_cursor_slab( tp, "line_target", std::nullopt );
            move_marker = tp;
        }
    }
    // a game-driven cursor is the authoritative marker (look-around, targeting,
    // the V menu's selected tile); the raw mouse hover would duplicate it, and
    // while a menu pans the view to a distant focus the stale mouse pixel would
    // sweep across the map, so skip hover whenever one is present. the hover is
    // also skipped where the movement marker already sits: two slabs at the same
    // spot would z-fight, and the movement meaning wins there.
    if( !g_mouse_captured && g_game_cursors.empty() ) {
        if( const std::optional<std::pair<tripoint_bub_ms, point>> hov = subtile_at_pixel(
                    g_last_mouse ) ) {
            if( !move_marker || *move_marker != hov->first ) {
                std::optional<point> hov_sub;
                const optional_vpart_position vp = here.veh_at( hov->first );
                if( vp && vp->vehicle().is_subtile() ) {
                    hov_sub = hov->second;
                }
                push_cursor_slab( hov->first, "highlight", hov_sub );
            }
        }
    }
    for( const game_cursor_entry &gc : g_game_cursors ) {
        const char *sprite = gc.highlight ? "highlight" : "cursor";
        if( gc.subtile ) {
            push_cursor_slab( gc.pos, sprite, std::nullopt );
        }
        push_cursor_slab( gc.pos, sprite, gc.subtile );
    }
    return count;
}

} // namespace

void note_mouse_look( const float dx, const float dy )
{
    note_mouse_look_impl( dx, dy );
}

void note_mouse_wheel( const float ticks )
{
    note_mouse_wheel_impl( ticks );
}

void toggle_same_level_only()
{
    toggle_same_level_only_impl();
}

void toggle_cursor_dither()
{
    toggle_cursor_dither_impl();
}

void note_mouse_position( const point &logical_pixel )
{
    note_mouse_position_impl( logical_pixel );
}

bool mouse_captured()
{
    return mouse_captured_impl();
}

std::optional<tripoint_bub_ms> screen_to_tile( const point &logical_pixel )
{
    return screen_to_tile_impl( logical_pixel );
}

std::optional<std::pair<tripoint_bub_ms, point>> screen_to_subtile( const point &logical_pixel )
{
    return screen_to_subtile_impl( logical_pixel );
}

void push_cursor( const tripoint_bub_ms &p, const bool highlight,
                  const std::optional<point> subtile )
{
    push_cursor_impl( p, highlight, subtile );
}

bool camera_screen_to_map_delta( int &dx, int &dy )
{
    return camera_screen_to_map_delta_impl( dx, dy );
}

bool camera_map_to_screen_delta( int &dx, int &dy )
{
    return camera_map_to_screen_delta_impl( dx, dy );
}

void sync_mouse_capture( SDL_Renderer *renderer, const bool want )
{
    sync_mouse_capture_impl( renderer, want );
}

void on_renderer_created( SDL_Renderer *renderer )
{
    g_probed_renderer = renderer;
    g_pointer_redraw.valid = false;
    if( !get_option<bool>( "RENDER3D_EXPERIMENTAL" ) ) {
        g_ctx.teardown();
        g_available = false;
        return;
    }
    probe( renderer );
}

void on_renderer_destroyed()
{
    clear_sprite_lookup_cache();
    clear_orientation_cache();
    g_ctx.teardown();
    g_available = false;
    g_probed_renderer = nullptr;
    g_mouse_captured = false;
    g_pointer_redraw.valid = false;
}

bool available()
{
    return g_available;
}

bool ensure_available( SDL_Renderer *renderer )
{
    if( renderer != g_probed_renderer || !g_available ) {
        on_renderer_created( renderer );
    }
    return g_available;
}

// The fragment samplers that stay the same for every draw of one pass. Slot 0
// is the per-segment atlas and is left for the caller to bind.
static std::array<SDL_GPUTextureSamplerBinding, 8> frame_shared_samplers(
    const frame_slot &slot, const bool shadows_ready, const bool scene_light_ready,
    const bool weather_mask_ready, const bool ao_ready, const bool cloud_bake_ready )
{
    std::array<SDL_GPUTextureSamplerBinding, 8> samplers{};
    samplers[1].texture = shadows_ready ? slot.shadow_tex : g_ctx.fallback_tex;
    samplers[1].sampler = shadows_ready ? g_ctx.shadow_sampler : g_ctx.sampler;
    samplers[2].texture = scene_light_ready ? slot.light_tex : g_ctx.fallback_tex;
    samplers[2].sampler = g_ctx.sampler;
    samplers[3].texture = ao_ready ? slot.ao_tex : g_ctx.fallback_tex;
    samplers[3].sampler = ao_ready ? g_ctx.linear_sampler : g_ctx.sampler;
    samplers[4].texture = weather_mask_ready ? slot.weather_mask_tex : g_ctx.fallback_tex;
    samplers[4].sampler = g_ctx.sampler;
    samplers[5].texture = slot.terrain_grid_material_tex ? slot.terrain_grid_material_tex :
                          g_ctx.fallback_tex;
    samplers[5].sampler = g_ctx.sampler;
    samplers[6].texture = g_cliff_sprite.atlas ? gpu_texture_of( g_cliff_sprite.atlas ) :
                          g_ctx.fallback_tex;
    samplers[6].sampler = g_ctx.sampler;
    samplers[7].texture = cloud_bake_ready ? slot.cloud_tex : g_ctx.fallback_tex;
    samplers[7].sampler = g_ctx.linear_sampler;
    return samplers;
}

// NOLINTNEXTLINE(readability-function-size)
void draw_terrain_window( SDL_Renderer *renderer, const SDL_FRect &dest,
                          const tripoint_bub_ms &center, cata_tiles *tiles )
{
    static int call_count = 0;
    if( call_count < 3 ) {
        ++call_count;
        write_status( "draw_terrain_window called #" + std::to_string( call_count ) +
                      " available=" + ( g_available ? std::string( "yes" ) : std::string( "no" ) ) +
                      " renderer_match=" + ( renderer == g_probed_renderer ? std::string( "yes" ) :
                                             std::string( "no" ) ) );
    }
    if( !renderer ) {
        return;
    }
    if( renderer != g_probed_renderer ) {
        on_renderer_created( renderer );
    }
    if( !g_available ) {
        return;
    }
    const int w = std::max( 64, static_cast<int>( dest.w ) );
    const int h = std::max( 64, static_cast<int>( dest.h ) );
    if( !ensure_targets( renderer, w, h ) ) {
        g_available = false;
        return;
    }
    const bool profile = profiling_enabled();
    g_profile = frame_profile{};
    const Uint64 total_begin = profile_ticks( profile );
    const Uint64 memory_begin = profile_ticks( profile );

    // CCB writes map memory in map::update_map_memory during simulation. The
    // 3D renderer only prepares the all-z read window and invalidates its own
    // orientation cache when the current view inputs change.
    map &here = get_map();
    if( tiles ) {
        avatar &you = get_avatar();
        const tripoint_bub_ms upos = you.pos_bub();
        // Center each read window on the loaded Z origin to cover every rendered level.
        if( distant_terrain_enabled() ) {
            const tripoint_abs_ms center_abs = here.get_abs( center );
            const tripoint_abs_ms player_abs = here.get_abs( upos );
            const point min_xy( std::min( center_abs.x(), player_abs.x() ) - FAR_MEMORY_RADIUS,
                                std::min( center_abs.y(), player_abs.y() ) - FAR_MEMORY_RADIUS );
            const point max_xy( std::max( center_abs.x(), player_abs.x() ) + FAR_MEMORY_RADIUS,
                                std::max( center_abs.y(), player_abs.y() ) + FAR_MEMORY_RADIUS );
            ccb::domains::character::prepare_map_memory_region( you,  tripoint_abs_ms( min_xy.x, min_xy.y,
                    here.z_origin() ),
                    tripoint_abs_ms( max_xy.x, max_xy.y, here.z_origin() ) );
        } else {
            ccb::domains::character::prepare_map_memory_region( you,
                    here.get_abs( tripoint_bub_ms( 0, 0, here.z_origin() ) ),
                    here.get_abs( tripoint_bub_ms( MAPSIZE_X - 1, MAPSIZE_Y - 1, here.z_origin() ) ) );
        }
        const level_cache &mem_level = here.get_cache_ref( upos.z() );
        static tripoint_bub_ms last_sweep_pos = tripoint_bub_ms( -1, -1, -1 );
        static time_point last_sweep_turn = calendar::turn_zero;
        static uint64_t last_draw_cache_revision = 0;
        static uint64_t last_visibility_generation = 0;
        const uint64_t draw_cache_revision = here.draw_cache_revision();
        if( mem_level.map_memory_sweep_pending || upos != last_sweep_pos ||
            calendar::turn != last_sweep_turn ||
            draw_cache_revision == std::numeric_limits<uint64_t>::max() ||
            draw_cache_revision != last_draw_cache_revision ||
            mem_level.visibility_generation != last_visibility_generation ) {
            clear_orientation_cache();
            ++g_far_memory_epoch;
            last_sweep_pos = upos;
            last_sweep_turn = calendar::turn;
            last_draw_cache_revision = draw_cache_revision;
            last_visibility_generation = mem_level.visibility_generation;
        }
    }

    {
        const tripoint_abs_ms pointer_center = here.get_abs( center );
        const level_cache &pointer_level = here.get_cache_ref( center.z() );
        pointer_redraw_state &state = g_pointer_redraw;
        const bool same_scene = state.valid && state.center == pointer_center.xy() &&
                                state.center_z == center.z() && state.width == w && state.height == h &&
                                state.yaw == g_yaw && state.pitch == g_pitch &&
                                state.dist == g_cam_dist && state.turn == calendar::turn &&
                                state.map_revision == here.draw_cache_revision() &&
                                state.visibility == pointer_level.visibility_generation &&
                                state.height_serial == g_terrain_height.serial &&
                                state.memory_epoch == g_far_memory_epoch &&
                                state.captured == g_mouse_captured &&
                                state.same_level_only == g_same_level_only;
        const Uint64 pointer_now = SDL_GetTicks();
        if( same_scene && state.mouse != g_last_mouse && g_ctx.latest_ready >= 0 &&
            pointer_now - state.tick < POINTER_REDRAW_INTERVAL_MS ) {
            // Only the pointer moved, and the last real frame is recent: show
            // that frame again. It is not profiled, so the averages keep
            // describing real frames.
            g_game_cursors.clear();
            poll_frame_slots();
            composite_latest_frame( renderer, dest );
            return;
        }
        state.valid = true;
        state.center = pointer_center.xy();
        state.center_z = center.z();
        state.width = w;
        state.height = h;
        state.yaw = g_yaw;
        state.pitch = g_pitch;
        state.dist = g_cam_dist;
        state.turn = calendar::turn;
        state.map_revision = here.draw_cache_revision();
        state.visibility = pointer_level.visibility_generation;
        state.height_serial = g_terrain_height.serial;
        state.memory_epoch = g_far_memory_epoch;
        state.captured = g_mouse_captured;
        state.same_level_only = g_same_level_only;
        state.mouse = g_last_mouse;
    }

    if( profile ) {
        g_profile.memory_ms = profile_ms( memory_begin, profile_ticks( true ) );
    }
    prepare_terrain_height( here, center );

    // The camera is needed by the gather as well as the draw. Building it here
    // lets invisible/offscreen tiles avoid map and sprite work entirely.
    const vec3 target{ 0.5f, 0.5f, 1.0f };
    const vec3 dir{
        std::cos( g_pitch ) *std::cos( g_yaw ),
        std::cos( g_pitch ) *std::sin( g_yaw ),
        std::sin( g_pitch )
    };
    const vec3 eye{ target.x - dir.x * g_cam_dist,
                    target.y - dir.y * g_cam_dist,
                    target.z - dir.z * g_cam_dist };
    const mat4 view = mat4_lookat( eye, target, { 0.0f, 0.0f, 1.0f } );
    // The orbit camera stays at least 6 units away; near=0.5 preserves far-depth
    // precision for ground decals viewed from upper levels.
    constexpr float camera_near = 0.5f;
    const float height_relief = terrain_height_enabled() ?
                                std::max( std::abs( g_terrain_height.min_z ), std::abs( g_terrain_height.max_z ) ) : 0.0f;
    const float camera_far = std::max( 300.0f,
                                       static_cast<float>( FAR_SUBMAP_RADIUS + 64 ) + 2.0f * height_relief );
    const mat4 proj = mat4_perspective( 40.0f * 3.14159265f / 180.0f,
                                        static_cast<float>( w ) / static_cast<float>( h ),
                                        camera_near, camera_far );
    const mat4 mvp = mat4_mul( proj, view );
    const view_frustum frustum = make_view_frustum( mvp );

    // daylight + sun position from the game calendar. azimuth is measured FROM
    // the south, positive toward the west (calendar.cpp); scene coords are
    // x = east, y = south, z = up
    const level_cache &cache = here.get_cache_ref( center.z() );
    const float daylight = std::clamp( cache.natural_light_level_cache / LIGHT_AMBIENT_LIT,
                                       0.0f, 1.0f );
    const auto sun_aa = sun_azimuth_altitude( calendar::turn );
    const float sun_az = static_cast<float>( units::to_degrees( sun_aa.first ) ) *
                         3.14159265f / 180.0f;
    const float sun_alt = static_cast<float>( units::to_degrees( sun_aa.second ) ) *
                          3.14159265f / 180.0f;
    const bool sun_up = sun_alt > 0.0f && daylight > 0.05f;
    // One art-directed key rig feeds terrain, sky and water.  Preserve the
    // calendar's azimuth and day/night phase, but avoid flat noon top-light and
    // below-horizon normals at night.  This changes display only.
    const float visual_sun_alt = sun_up ? std::clamp( sun_alt, 0.38f, 0.82f ) : 0.48f;
    const float visual_sun_az = sun_up ? sun_az : sun_az + 3.14159265f;
    const vec3 sun_dir{ -std::sin( visual_sun_az ) *std::cos( visual_sun_alt ),
                        std::cos( visual_sun_az ) *std::cos( visual_sun_alt ),
                        std::sin( visual_sun_alt ) };
    const float shadow_extent = std::clamp( g_cam_dist * 2.2f, 32.0f, 72.0f );
    const float light_distance = 80.0f + 2.0f * height_relief;
    const float shadow_depth = 180.0f + 4.0f * height_relief;
    const vec3 light_eye{ target.x + sun_dir.x * light_distance,
                          target.y + sun_dir.y * light_distance,
                          target.z + sun_dir.z * light_distance };
    const vec3 light_up = std::abs( sun_dir.z ) > 0.95f ? vec3{ 0.0f, 1.0f, 0.0f } :
                          vec3{ 0.0f, 0.0f, 1.0f };
    const mat4 light_view = mat4_lookat( light_eye, target, light_up );
    const std::array<float, 4> light_center = mat4_transform( light_view, target );
    const float shadow_texel = 2.0f * shadow_extent / SHADOW_MAP_SIZE;
    const float light_cx = std::round( light_center[0] / shadow_texel ) * shadow_texel;
    const float light_cy = std::round( light_center[1] / shadow_texel ) * shadow_texel;
    const mat4 light_proj = mat4_ortho( light_cx - shadow_extent, light_cx + shadow_extent,
                                        light_cy - shadow_extent, light_cy + shadow_extent, 0.5f, shadow_depth );
    const mat4 light_vp = mat4_mul( light_proj, light_view );
    const view_frustum shadow_frustum = make_view_frustum( light_vp );
    const view_frustum *caster_frustum = visual_effect_enabled( "RENDER3D_SHADOWS" ) && sun_up &&
                                         g_ctx.shadow_pipeline && g_ctx.shadow_sampler
                                         ? &shadow_frustum : nullptr;

    // cache the camera for screen_to_tile + the hover preselection box
    {
        g_dest = dest;
        g_eye = eye;
        // physical screen-right in the left-handed map frame: up x forward
        const vec3 rgt = vec3_normalize( vec3_cross( { 0.0f, 0.0f, 1.0f }, dir ) );
        g_basis_r = rgt;
        g_basis_u = vec3_cross( dir, rgt );
        g_basis_f = dir;
        g_aspect = static_cast<float>( w ) / static_cast<float>( h );
        g_center = center;
        g_cam_valid = true;
    }

    // top-down: anchor the scene to the view center (ter_view_p follows the
    // player; look-around mode pans it for free)
    g_recording_slot = nullptr;
    poll_frame_slots();
    const int slot_index = begin_frame_slot();
    if( slot_index < 0 ) {
        // Both slots are still needed. Do not gather or queue unbounded work;
        // show the newest completed image and try again next frame.
        ++g_profile.skipped_submissions;
        g_game_cursors.clear();
        if( g_ctx.latest_ready < 0 || !g_mouse_captured ) {
            // On a final/non-captured presentation, wait for the NEWEST
            // in-flight submission, not merely the first slot in the array.
            int wait_index = -1;
            for( int i = 0; i < static_cast<int>( g_ctx.slots.size() ); ++i ) {
                if( g_ctx.slots[i].state == frame_slot_state::in_flight &&
                    ( wait_index < 0 || g_ctx.slots[i].serial > g_ctx.slots[wait_index].serial ) ) {
                    wait_index = i;
                }
            }
            if( wait_index >= 0 ) {
                const Uint64 wait_begin = profile_ticks( profile );
                wait_for_frame_slot( wait_index );
                if( profile ) {
                    g_profile.wait_ms += profile_ms( wait_begin, profile_ticks( true ) );
                }
            }
        }
        const Uint64 composite_begin = profile_ticks( profile );
        composite_latest_frame( renderer, dest );
        if( profile ) {
            const Uint64 frame_end = profile_ticks( true );
            g_profile.composite_ms = profile_ms( composite_begin, frame_end );
            g_profile.total_ms = profile_ms( total_begin, frame_end );
            g_profile.total_max_ms = g_profile.total_ms;
        }
        publish_profile( g_profile );
        return;
    }
    frame_slot &slot = g_ctx.slots[slot_index];
    slot.texture_owners.clear();
    if( tiles && tiles->get_tileset_3d() ) {
        tiles->get_tileset_3d()->trim_tinted_tiles();
    }
    g_recording_slot = &slot;
    g_pointer_redraw.tick = SDL_GetTicks();

    // Main-thread frame workspace: clear logical contents but retain capacity.
    static std::vector<instance_bucket> buckets;
    static std::vector<decal_instance> decals;
    static std::vector<decal_instance> panels;
    size_t bucket_count = 0;
    const Uint64 gather_begin = profile_ticks( profile );
    const int count = gather_instances( tiles, center, buckets, bucket_count, decals, panels,
                                        frustum, caster_frustum );
    if( profile ) {
        g_profile.gather_ms = profile_ms( gather_begin, profile_ticks( true ) );
    }
    g_game_cursors.clear();
    static bool gather_logged = false;
    if( !gather_logged ) {
        gather_logged = true;
        write_status( "first gather: instances=" + std::to_string( count ) +
                      " buckets=" + std::to_string( bucket_count ) );
    }
    g_profile.instances = count;

    // flatten the buckets into one contiguous instance upload; record segments
    const Uint64 assembly_begin = profile_ticks( profile );
    struct draw_segment {
        int mode;
        SDL_Texture *atlas;
        int first_instance;
        int num_instances;
        bool translucent = false;
    };
    static std::vector<draw_segment> segments;
    static std::vector<decal_instance> translucent;
    static std::vector<float> inst;
    segments.clear();
    translucent.clear();
    inst.clear();
    inst.reserve( count * INSTANCE_STRIDE / sizeof( float ) );
    for( size_t bucket_index = 0; bucket_index < bucket_count; ++bucket_index ) {
        const instance_bucket &b = buckets[bucket_index];
        if( b.data.empty() ) {
            continue;
        }
        const int first = static_cast<int>( inst.size() / ( INSTANCE_STRIDE / sizeof( float ) ) );
        constexpr size_t stride = INSTANCE_STRIDE / sizeof( float );
        for( size_t offset = 0; offset < b.data.size(); offset += stride ) {
            const float *const entry = b.data.data() + offset;
            if( ( static_cast<int>( entry[14] ) & INST_FLAG_TRANSLUCENT ) != 0 ) {
                decal_instance sprite;
                sprite.mode = b.mode;
                sprite.atlas = b.atlas;
                std::copy_n( entry, stride, sprite.f );
                sprite.sort_key = ( entry[0] - eye.x ) * g_basis_f.x +
                                  ( entry[1] - eye.y ) * g_basis_f.y;
                translucent.push_back( sprite );
            } else {
                inst.insert( inst.end(), entry, entry + stride );
            }
        }
        const int size = static_cast<int>( inst.size() / stride ) - first;
        if( size > 0 ) {
            segments.push_back( draw_segment{ b.mode, b.atlas, first, size } );
        }
    }
    // decals draw after every bucket segment, as one segment per run of
    // consecutive same-(mode, atlas) instances — the stream's push order is the
    // gather's row order, so cross-atlas overlaps resolve in exactly 2D's
    // painter order (rows north->south, west->east)
    // Sub-tile vehicle skins join the stream in 2D's deferred-pass order
    // (cata_tiles::draw): non-roof parts, then roof parts; z_order groups drawn
    // as a background pass then a foreground pass, sort_y inside a group. They
    // append after the row-ordered decals so co-tile parts overdraw the ground,
    // exactly like 2D's post-row flush. 2D interleaves critters between the
    // non-roof and roof layers; creatures are separate batches here, so that
    // one interleaving is not reproduced.
    std::stable_sort( g_subtile_skins.begin(), g_subtile_skins.end(),
    []( const subtile_skin_instance & a, const subtile_skin_instance & b ) {
        if( a.roof != b.roof ) {
            return !a.roof;
        }
        if( a.z_order != b.z_order ) {
            return a.z_order < b.z_order;
        }
        if( a.background != b.background ) {
            return a.background;
        }
        return a.sort_y < b.sort_y;
    } );
    decals.reserve( decals.size() + g_subtile_skins.size() );
    for( const subtile_skin_instance &skin : g_subtile_skins ) {
        decals.push_back( skin.decal );
    }
    constexpr size_t stride_floats = INSTANCE_STRIDE / sizeof( float );
    for( size_t i = 0; i < decals.size(); ) {
        size_t j = i + 1;
        while( j < decals.size() && decals[j].atlas == decals[i].atlas &&
               decals[j].mode == decals[i].mode ) {
            ++j;
        }
        segments.push_back( draw_segment{ decals[i].mode, decals[i].atlas,
                                          static_cast<int>( inst.size() / stride_floats ),
                                          static_cast<int>( j - i ) } );
        for( size_t k = i; k < j; ++k ) {
            inst.insert( inst.end(), decals[k].f, decals[k].f + stride_floats );
        }
        i = j;
    }
    // vehicle side panels come after the skins, sorted far->near along the
    // camera's ground forward (the stream's painter order is camera-relative
    // here, not row order): the nearer flank's panel always overdraws the
    // farther one's, whose mirrored backface then reads as the interior view
    std::stable_sort( panels.begin(), panels.end(),
    []( const decal_instance & a, const decal_instance & b ) {
        return a.sort_key > b.sort_key;
    } );
    for( size_t i = 0; i < panels.size(); ) {
        size_t j = i + 1;
        while( j < panels.size() && panels[j].atlas == panels[i].atlas &&
               panels[j].mode == panels[i].mode ) {
            ++j;
        }
        segments.push_back( draw_segment{ panels[i].mode, panels[i].atlas,
                                          static_cast<int>( inst.size() / stride_floats ),
                                          static_cast<int>( j - i ) } );
        for( size_t k = i; k < j; ++k ) {
            inst.insert( inst.end(), panels[k].f, panels[k].f + stride_floats );
        }
        i = j;
    }

    struct terrain_grid_segment {
        SDL_Texture *atlas;
        Uint32 first_index;
        Uint32 num_indices;
    };
    static std::vector<terrain_grid_segment> grid_segments;
    static std::vector<Uint32> grid_indices;
    grid_segments.clear();
    grid_indices.clear();
    build_terrain_cliffs();
    for( size_t i = 0; i < g_terrain_grid.bucket_count; ++i ) {
        const terrain_grid_bucket &bucket = g_terrain_grid.buckets[i];
        if( bucket.indices.empty() ) {
            continue;
        }
        grid_segments.push_back( { bucket.atlas, static_cast<Uint32>( grid_indices.size() ),
                                   static_cast<Uint32>( bucket.indices.size() ) } );
        grid_indices.insert( grid_indices.end(), bucket.indices.begin(), bucket.indices.end() );
    }
    if( !g_terrain_grid.cliff_indices.empty() ) {
        grid_segments.push_back( { g_cliff_sprite.atlas, static_cast<Uint32>( grid_indices.size() ),
                                   static_cast<Uint32>( g_terrain_grid.cliff_indices.size() ) } );
        grid_indices.insert( grid_indices.end(), g_terrain_grid.cliff_indices.begin(),
                             g_terrain_grid.cliff_indices.end() );
    }
    g_profile.grid_indices = grid_indices.size();

    // translucent sprites draw last, sorted far->near along the camera's ground
    // forward so nearer sprites blend over farther ones
    std::stable_sort( translucent.begin(), translucent.end(),
    []( const decal_instance & a, const decal_instance & b ) {
        return a.sort_key > b.sort_key;
    } );
    for( size_t i = 0; i < translucent.size(); ) {
        size_t j = i + 1;
        while( j < translucent.size() && translucent[j].atlas == translucent[i].atlas &&
               translucent[j].mode == translucent[i].mode ) {
            ++j;
        }
        segments.push_back( draw_segment{ translucent[i].mode, translucent[i].atlas,
                                          static_cast<int>( inst.size() / stride_floats ),
                                          static_cast<int>( j - i ), true } );
        for( size_t k = i; k < j; ++k ) {
            inst.insert( inst.end(), translucent[k].f, translucent[k].f + stride_floats );
        }
        i = j;
    }

    if( profile ) {
        g_profile.assembly_ms = profile_ms( assembly_begin, profile_ticks( true ) );
    }
    g_profile.segments = segments.size();
    g_profile.upload_bytes = inst.size() * sizeof( float );

    const weather_manager &weather = get_weather_const();
    const float solar_occlusion = std::clamp( 1.0f - weather.weather_id->sun_multiplier,
                                  0.0f, 1.0f );
    const float ambient_occlusion = std::clamp( 1.0f - weather.weather_id->light_multiplier,
                                    0.0f, 1.0f );
    const float precipitation = std::clamp(
                                    static_cast<float>( static_cast<int>( weather.weather_id->precip ) ) / 3.0f,
                                    0.0f, 1.0f );
    float precipitation_cover = 0.0f;
    switch( weather.weather_id->precip ) {
        case precip_class::very_light:
            precipitation_cover = 0.45f;
            break;
        case precip_class::light:
            precipitation_cover = 0.68f;
            break;
        case precip_class::heavy:
            precipitation_cover = 0.88f;
            break;
        default:
            break;
    }
    const float target_cover = std::clamp(
                                   std::max( { solar_occlusion, ambient_occlusion * 0.85f, precipitation_cover } ),
                                   0.0f, 1.0f );
    const float target_storm = std::clamp( ( target_cover - 0.5f ) * 0.9f +
                                           precipitation * 0.45f, 0.0f, 1.0f );
    const bool precipitation_animation = center.z() >= 0 && get_option<bool>( "ANIMATIONS" ) &&
                                         get_option<bool>( "ANIMATION_RAIN" );
    const float animated_precipitation = precipitation_animation ? precipitation : 0.0f;
    const float target_rain = weather.weather_id->rains ? animated_precipitation : 0.0f;
    const float target_snow = weather.weather_id->rains ? 0.0f : animated_precipitation;
    const float sight_penalty = weather.weather_id->sight_penalty;
    const float visibility_loss = sight_penalty > 1.0f
                                  ? std::clamp( 1.0f - 1.0f / sight_penalty, 0.0f, 1.0f )
                                  : 0.0f;
    const float target_fog = center.z() < 0 ? 0.0f
                             : std::clamp( 0.20f + 0.12f * target_cover + 0.10f * precipitation +
                                           0.62f * visibility_loss, 0.0f, 0.88f );
    struct weather_visual_state {
        float cover = 0.0f;
        float storm = 0.0f;
        float rain = 0.0f;
        float snow = 0.0f;
        float fog = 0.0f;
        Uint64 last_ticks = 0;
        bool initialized = false;
    };
    static weather_visual_state weather_state;
    const Uint64 now_ticks = SDL_GetTicks();
    const float now_seconds = static_cast<float>( now_ticks / 1000.0 );
    if( !weather_state.initialized ) {
        weather_state.cover = target_cover;
        weather_state.storm = target_storm;
        weather_state.rain = target_rain;
        weather_state.snow = target_snow;
        weather_state.fog = target_fog;
        weather_state.initialized = true;
    } else {
        const float dt = std::clamp( static_cast<float>( now_ticks - weather_state.last_ticks ) / 1000.0f,
                                     0.0f, 0.25f );
        const float blend = 1.0f - std::exp( -dt * 2.4f );
        weather_state.cover += ( target_cover - weather_state.cover ) * blend;
        weather_state.storm += ( target_storm - weather_state.storm ) * blend;
        weather_state.rain += ( target_rain - weather_state.rain ) * blend;
        weather_state.snow += ( target_snow - weather_state.snow ) * blend;
        weather_state.fog += ( target_fog - weather_state.fog ) * blend;
    }
    weather_state.last_ticks = now_ticks;
    const float cloudiness = visual_effect_enabled( "RENDER3D_CLOUDS" ) ? weather_state.cover : 0.0f;
    const float storminess = visual_effect_enabled( "RENDER3D_CLOUDS" ) ? weather_state.storm : 0.0f;
    const float fog_strength = visual_effect_enabled( "RENDER3D_FOG" ) ? weather_state.fog : 0.0f;
    // cloud drift in noise space, following the wind
    const rl_vec2d wind_dir = convert_wind_to_coord( weather.winddirection );
    const float drift_scale = weather.windspeed * 0.01f * now_seconds;
    constexpr float cloud_height = 160.0f;
    constexpr float cloud_scale = 0.035f;
    const float fog_severity = std::clamp( ( fog_strength - 0.20f ) / 0.68f, 0.0f, 1.0f );
    const float fog_start = 70.0f + ( 18.0f - 70.0f ) * fog_severity;
    const float fog_end = std::max( fog_start + 10.0f,
                                    ( camera_far * 0.9f ) * ( 1.0f - fog_severity ) + 55.0f * fog_severity );

    // vertex-shader uniforms: mvp + billboard basis + geometry mode + sun
    struct vert_uniforms {
        mat4 mvp;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> params; // x = draw_mode
        std::array<float, 4> sun_dir; // xyz = toward sun, w = sun is up
        std::array<float, 4> water_vertex; // xy = map origin, z = seconds, w = height amplitude
        std::array<float, 4> water_flow; // xy = world wind direction, z = normalized speed
        std::array<float, 4> height_mapping; // xy = scene origin, z = reserved, w = enabled
    };
    static_assert( sizeof( vert_uniforms ) == 11 * 16, "terrain3d vertex UBO must match std140" );
    vert_uniforms uniforms{};
    uniforms.mvp = mvp;
    // physical camera right on the ground plane: cross( up, forward ) with
    // up = +z (the map frame is left-handed, see mat4_lookat)
    uniforms.cam_right = { -std::sin( g_yaw ), std::cos( g_yaw ), 0.0f, 0.0f };
    uniforms.cam_up = { 0.0f, 0.0f, 1.0f, 0.0f };
    uniforms.sun_dir = { sun_dir.x, sun_dir.y, sun_dir.z, sun_up ? 1.0f : 0.0f };
    uniforms.water_vertex = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                              now_seconds, 0.0f
                            };
    uniforms.water_flow = { wind_dir.x, wind_dir.y,
                            std::clamp( weather.windspeed / 20.0f, 0.0f, 1.0f ), 0.0f
                          };
    uniforms.height_mapping = { static_cast<float>( TERRAIN_HEIGHT_ORIGIN ),
                                static_cast<float>( TERRAIN_HEIGHT_ORIGIN ), -center.z() *LEVEL_HEIGHT,
                                terrain_height_enabled() ? 1.0f : 0.0f
                              };
    vert_uniforms shadow_uniforms = uniforms;
    shadow_uniforms.mvp = light_vp;

    // sky pass uniforms: the camera basis reconstructs a world-space view ray
    // per pixel; the fragment shader paints gradient + sun + clouds
    struct sky_uniforms {
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> cam_forward;
        std::array<float, 4> sun_dir; // xyz = toward sun, w = daylight
        std::array<float, 4> params;  // x = tan(fov/2), y = aspect, z = cloudiness,
        // w = 1 in a night vision frame
        std::array<float, 4> wind;    // xy = cloud drift offset, z = storminess, w = fog strength
        std::array<float, 4> eye_pos;
        std::array<float, 4> cloud_mapping; // xy = map origin, z = height, w = XY scale
    };
    static_assert( sizeof( sky_uniforms ) == 8 * 16, "sky fragment UBO must match std140" );
    const bool nv_tint = nv_tint_active();
    sky_uniforms sky_ub{};
    sky_ub.cam_right = { g_basis_r.x, g_basis_r.y, g_basis_r.z, 0.0f };
    sky_ub.cam_up = { g_basis_u.x, g_basis_u.y, g_basis_u.z, 0.0f };
    sky_ub.cam_forward = { g_basis_f.x, g_basis_f.y, g_basis_f.z, 0.0f };
    sky_ub.sun_dir = { sun_dir.x, sun_dir.y, sun_dir.z, daylight };
    sky_ub.params = { std::tan( g_fov_y * 0.5f ), g_aspect, cloudiness,
                      nv_tint ? 1.0f : 0.0f
                    };
    sky_ub.wind = { wind_dir.x * drift_scale, wind_dir.y * drift_scale, storminess, fog_strength };
    sky_ub.eye_pos = { eye.x, eye.y, eye.z, 0.0f };
    sky_ub.cloud_mapping = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                             cloud_height, cloud_scale
                           };

    struct water_uniforms {
        mat4 view_proj;
        std::array<float, 4> eye_pos;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> cam_forward;
        std::array<float, 4> sun_dir;
        std::array<float, 4> ray_params;
        std::array<float, 4> wind;
        std::array<float, 4> cloud_mapping;
        std::array<float, 4> water_params;
        std::array<float, 4> weather_params;
        std::array<float, 4> flow;
        std::array<float, 4> sunlight_color;
        std::array<float, 4> height_mapping;
    };
    static_assert( sizeof( water_uniforms ) == 17 * 16, "water fragment UBO must match std140" );
    water_uniforms water_ub{};
    water_ub.view_proj = mvp;
    water_ub.eye_pos = sky_ub.eye_pos;
    water_ub.cam_right = sky_ub.cam_right;
    water_ub.cam_up = sky_ub.cam_up;
    water_ub.cam_forward = sky_ub.cam_forward;
    water_ub.sun_dir = sky_ub.sun_dir;
    water_ub.sun_dir[3] = center.z() < 0 ? -1.0f : daylight;
    water_ub.ray_params = { std::tan( g_fov_y * 0.5f ), g_aspect, camera_near, camera_far };
    water_ub.wind = { sky_ub.wind[0], sky_ub.wind[1], cloudiness, storminess };
    water_ub.cloud_mapping = sky_ub.cloud_mapping;
    water_ub.water_params = {
        now_seconds,
        std::clamp( 0.16f + weather.windspeed * 0.006f, 0.16f, 0.32f ),
        36.0f, 0.12f
    };
    water_ub.weather_params = { fog_strength, weather_state.rain, 0.0f, 0.0f };
    water_ub.flow = uniforms.water_flow;
    water_ub.height_mapping = uniforms.height_mapping;

    // fragment-shader uniforms: the camera->player occlusion mask. walls and
    // roofs on the eye-to-player segment fade out with a soft dithered edge so
    // they never block the player; only box instances (terrain geometry) mask
    struct frag_uniforms {
        std::array<float, 4> eye_pos;
        std::array<float, 4> player_pos;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> mask_params; // r_x, r_y, ground_z, enabled
        // memory-map look (2D's MEMORY_MAP_MODE): x = named preset 0..3,
        // y = 1 for the custom mixer; dark rgb + gamma, light rgb
        std::array<float, 4> memory_params;
        std::array<float, 4> memory_dark;
        std::array<float, 4> memory_light;
        // night vision look: x = 1 in an NV frame (v_color.a then carries the
        // tile light), y = night floor brightness, z = overexpose start
        std::array<float, 4> nv_params;
        std::array<float, 4> cursor_params;
        std::array<float, 4> effect_params;
        mat4 light_vp;
        std::array<float, 4> shadow_params;
        std::array<float, 4> shadow_pcss;
        std::array<float, 4> light_params;
        std::array<float, 4> light_origin;
        std::array<float, 4> atmosphere_sun;
        std::array<float, 4> atmosphere_wind;
        std::array<float, 4> atmosphere_params;
        std::array<float, 4> atmosphere_origin;
        std::array<float, 4> ao_params;
        std::array<float, 4> sunlight_color;
        std::array<float, 4> ambient_color;
        std::array<float, 4> ground_color;
        std::array<float, 4> lighting_params;
        std::array<float, 4> mask_mapping;
        std::array<float, 4> bounce_params;
        std::array<float, 4> grid_mapping;
        std::array<float, 4> cliff_uv;
        std::array<float, 4> cliff_tint;
        std::array<float, 4> cliff_params;
        std::array<float, 4> cloud_mapping; // xy = baked cloud region centre, zw = 1 / region size
    };
    static_assert( sizeof( frag_uniforms ) == 35 * 16, "terrain3d fragment UBO must match std140" );
    frag_uniforms frag_ub{};
    const tripoint_bub_ms upos = get_avatar().pos_bub();
    const float player_logical_z = ( upos.z() - center.z() ) * LEVEL_HEIGHT;
    const float player_gz = player_logical_z + terrain_height_offset( here, upos );
    frag_ub.eye_pos = { eye.x, eye.y, eye.z, 0.0f };
    frag_ub.player_pos = { ( upos.x() - center.x() ) + 0.5f,
                           ( upos.y() - center.y() ) + 0.5f,
                           player_gz + 1.0f, player_logical_z
                         };
    frag_ub.cam_right = { g_basis_r.x, g_basis_r.y, g_basis_r.z, 0.0f };
    frag_ub.cam_up = { g_basis_u.x, g_basis_u.y, g_basis_u.z, 0.0f };
    frag_ub.mask_params = { 3.2f, 2.2f, player_gz, 1.0f };
    // same memory look 2D's lit shader uses: a named preset, else the custom
    // MEMORY_RGB_* / MEMORY_GAMMA mixer
    const cata_shader::memory_look mem_look = cata_tiles::memory_look_from_options(
                cata_shader::memory_preset_from_option_value(
                    get_option<std::string>( "MEMORY_MAP_MODE" ) ) );
    frag_ub.memory_params = { mem_look.preset ? static_cast<float>( *mem_look.preset ) : 0.0f,
                              mem_look.preset ? 0.0f : 1.0f, 0.0f, 0.0f
                            };
    frag_ub.memory_dark = { mem_look.custom_dark[0], mem_look.custom_dark[1],
                            mem_look.custom_dark[2], mem_look.custom_gamma
                          };
    frag_ub.memory_light = { mem_look.custom_light[0], mem_look.custom_light[1],
                             mem_look.custom_light[2], 0.0f
                           };
    // 2D's reference_night_rgb constants travel to the shader so the two
    // implementations cannot drift apart (nv_tint was resolved with the sky)
    frag_ub.nv_params = { nv_tint ? 1.0f : 0.0f, smooth_lighting::night_floor,
                          smooth_lighting::overexpose_start, 0.0f
                        };
    const float cursor_x = g_dest.w > 0.0f ? ( g_last_mouse.x - g_dest.x ) / g_dest.w : -1.0f;
    const float cursor_y = g_dest.h > 0.0f ? ( g_last_mouse.y - g_dest.y ) / g_dest.h : -1.0f;
    const bool cursor_active = g_cursor_dither_enabled && g_cam_valid && !g_mouse_captured &&
                               cursor_x >= 0.0f && cursor_x <= 1.0f &&
                               cursor_y >= 0.0f && cursor_y <= 1.0f;
    frag_ub.cursor_params = { cursor_x, cursor_y, cursor_active ? 1.0f : 0.0f, 0.0f };
    frag_ub.effect_params = { 0.075f, 0.10f, 1.0f / WALL_HEIGHT, 0.0f };
    frag_ub.light_vp = light_vp;
    frag_ub.shadow_params = { 0.0f, 1.0f / SHADOW_MAP_SIZE, 0.00035f, 0.0f };
    frag_ub.shadow_pcss = { 2.0f * shadow_extent, shadow_depth - 0.5f, 0.0093f, 8.0f };
    frag_ub.light_params = { 0.0f, static_cast<float>( MAPSIZE_Y ),
                             static_cast<float>( here.layer_for_z( center.z() ) ), LEVEL_HEIGHT
                           };
    frag_ub.light_origin = { static_cast<float>( center.x() ), static_cast<float>( center.y() ), 0.0f, 0.0f };
    frag_ub.atmosphere_sun = { sun_dir.x, sun_dir.y, sun_dir.z, center.z() < 0 ? 0.0f : daylight };
    frag_ub.atmosphere_wind = { wind_dir.x * drift_scale, wind_dir.y * drift_scale,
                                cloudiness, fog_strength
                              };
    frag_ub.atmosphere_params = { cloud_height, cloud_scale, fog_start, fog_end };
    frag_ub.atmosphere_origin = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                                  storminess, 0.0f
                                };
    frag_ub.ao_params = { 0.0f, 0.58f, 60.0f, 140.0f };
    const bool above_ground = center.z() >= 0;
    const bool day_key = sun_up && above_ground;
    const float low_sun = day_key ? std::clamp( 1.0f - sun_alt / 0.65f, 0.0f, 1.0f ) : 0.0f;
    const float night_amount = day_key ? std::clamp( 1.0f - daylight * 2.0f, 0.0f, 1.0f ) : 1.0f;
    const float cloud_key_loss = 1.0f - 0.48f * cloudiness;
    frag_ub.sunlight_color = day_key
                             ? std::array<float, 4> { 1.0f, 0.92f - 0.27f * low_sun,
                                     0.78f - 0.40f * low_sun,
                                     ( 1.10f + 1.15f * daylight ) *cloud_key_loss
                                                    }
                             :
                             std::array<float, 4> { 0.42f, 0.54f, 0.86f, 0.22f };
    frag_ub.ambient_color = day_key
                            ? std::array<float, 4> { 0.48f, 0.62f, 0.88f,
                                    0.68f + 0.10f * cloudiness
                                                   }
                            :
                            std::array<float, 4> { 0.20f, 0.28f, 0.46f, 0.78f };
    frag_ub.ground_color = day_key
                           ? std::array<float, 4> { 0.28f, 0.24f, 0.18f, 0.0f }
                           :
                           std::array<float, 4> { 0.065f, 0.075f, 0.12f, 0.0f };
    frag_ub.lighting_params = { night_amount, 0.85f, 45.0f, 95.0f };
    frag_ub.mask_mapping = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                             LEVEL_HEIGHT, static_cast<float>( WEATHER_MASK_LAYERS )
                           };
    frag_ub.bounce_params = { 0.0f, 2.75f, 2.2f, 0.0f };
    frag_ub.grid_mapping = { static_cast<float>( TERRAIN_HEIGHT_ORIGIN ),
                             static_cast<float>( TERRAIN_HEIGHT_ORIGIN ),
                             static_cast<float>( TERRAIN_HEIGHT_SIZE ),
                             g_terrain_grid.empty() ? 0.0f : 1.0f
                           };
    frag_ub.cliff_uv = { g_cliff_sprite.u0, g_cliff_sprite.v0, g_cliff_sprite.u1, g_cliff_sprite.v1 };
    frag_ub.cliff_tint = { g_cliff_color[0], g_cliff_color[1], g_cliff_color[2], 1.0f };
    frag_ub.cliff_params = { g_cliff_sprite.atlas ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f };
    // Cloud coverage bake: the region is centred where the sun ray through the
    // view target meets the low cloud layer, so ground fragments at z = 0 land
    // in the middle of the texture. cloud_mapping stays zero (sampling off)
    // until the bake pass below confirms it can run.
    struct cloud_bake_uniforms {
        std::array<float, 4> region;
        std::array<float, 4> mapping;
        std::array<float, 4> wind;
    };
    static_assert( sizeof( cloud_bake_uniforms ) == 3 * 16, "cloud bake UBO must match std140" );
    const float cloud_region_inv = 1.0f / ( 2.0f * CLOUD_BAKE_REGION_HALF );
    const float cloud_ground_t = cloud_height / std::max( sun_dir.z, 0.05f );
    cloud_bake_uniforms cloud_bake_ub{};
    cloud_bake_ub.region = {
        0.5f + sun_dir.x * cloud_ground_t, 0.5f + sun_dir.y * cloud_ground_t,
        cloud_region_inv, cloud_region_inv
    };
    cloud_bake_ub.mapping = {
        static_cast<float>( center.x() ), static_cast<float>( center.y() ), cloud_scale, storminess
    };
    cloud_bake_ub.wind = { wind_dir.x * drift_scale, wind_dir.y * drift_scale, cloudiness, 0.0f };
    frag_ub.cloud_mapping = { 0.0f, 0.0f, 0.0f, 0.0f };
    water_ub.sunlight_color = frag_ub.sunlight_color;

    struct post_uniforms {
        std::array<float, 4> look;
        std::array<float, 4> shadow_color;
        std::array<float, 4> highlight_color;
        std::array<float, 4> presentation;
    };
    static_assert( sizeof( post_uniforms ) == 4 * 16, "post fragment UBO must match std140" );
    post_uniforms post_ub{};
    post_ub.look = { day_key ? 0.95f + 0.05f * cloudiness : 1.12f,
                     1.07f, 1.035f, nv_tint ? 1.0f : 0.0f
                   };
    post_ub.shadow_color = { 0.92f, 0.97f, 1.08f, 0.42f };
    post_ub.highlight_color = { 1.04f, 1.00f, 0.94f, 0.32f };
    post_ub.presentation = { 0.07f, 0.65f, 0.0f, 0.0f };
    if( !visual_effect_enabled( "RENDER3D_COLOR_GRADING" ) ) {
        post_ub.look[0] = 1.0f;
        post_ub.look[1] = 1.0f;
        post_ub.look[2] = 1.0f;
        post_ub.shadow_color[3] = 0.0f;
        post_ub.highlight_color[3] = 0.0f;
    }
    if( !visual_effect_enabled( "RENDER3D_VIGNETTE" ) ) {
        post_ub.presentation[0] = 0.0f;
    }

    struct gtao_uniforms {
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> cam_forward;
        std::array<float, 4> proj_params;
        std::array<float, 4> screen_params;
        std::array<float, 4> ao_params;
    };
    static_assert( sizeof( gtao_uniforms ) == 6 * 16, "GTAO fragment UBO must match std140" );
    gtao_uniforms gtao_ub{};
    gtao_ub.cam_right = sky_ub.cam_right;
    gtao_ub.cam_up = sky_ub.cam_up;
    gtao_ub.cam_forward = sky_ub.cam_forward;
    gtao_ub.proj_params = { std::tan( g_fov_y * 0.5f ), g_aspect, camera_near, camera_far };
    gtao_ub.screen_params = { static_cast<float>( w ), static_cast<float>( h ), 0.0f, 0.0f };
    gtao_ub.ao_params = { 1.65f, 2.5f, 1.12f, 0.0f };

    struct bounce_extract_uniforms {
        std::array<float, 4> eye_pos;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> cam_forward;
        mat4 light_vp;
        std::array<float, 4> ray_params;
        std::array<float, 4> sun_dir;
        std::array<float, 4> shadow_params;
        std::array<float, 4> bounce_params;
    };
    static_assert( sizeof( bounce_extract_uniforms ) == 12 * 16,
                   "sun-bounce extract UBO must match std140" );
    bounce_extract_uniforms bounce_extract_ub{};
    bounce_extract_ub.eye_pos = sky_ub.eye_pos;
    bounce_extract_ub.cam_right = sky_ub.cam_right;
    bounce_extract_ub.cam_up = sky_ub.cam_up;
    bounce_extract_ub.cam_forward = sky_ub.cam_forward;
    bounce_extract_ub.light_vp = light_vp;
    bounce_extract_ub.ray_params = water_ub.ray_params;
    bounce_extract_ub.sun_dir = sky_ub.sun_dir;
    bounce_extract_ub.shadow_params = frag_ub.shadow_params;
    bounce_extract_ub.bounce_params = { 0.0f, 45.0f, 95.0f, 0.0f };

    struct bounce_apply_uniforms {
        std::array<float, 4> ray_params;
        std::array<float, 4> bounce_params;
    };
    static_assert( sizeof( bounce_apply_uniforms ) == 2 * 16,
                   "sun-bounce apply UBO must match std140" );
    bounce_apply_uniforms bounce_apply_ub{};
    bounce_apply_ub.ray_params = water_ub.ray_params;
    bounce_apply_ub.bounce_params = { 0.55f, 45.0f, 95.0f, 0.0f };

    struct precipitation_uniforms {
        mat4 view_proj;
        std::array<float, 4> eye_pos;
        std::array<float, 4> volume_center;
        std::array<float, 4> volume_params;
        std::array<float, 4> wind;
        std::array<float, 4> precipitation;
        std::array<float, 4> mask_mapping;
        std::array<float, 4> cam_right;
        std::array<float, 4> cam_up;
        std::array<float, 4> height_mapping;
    };
    static_assert( sizeof( precipitation_uniforms ) == 13 * 16,
                   "precipitation UBO must match std140" );
    precipitation_uniforms precipitation_ub{};
    precipitation_ub.view_proj = mvp;
    precipitation_ub.eye_pos = { eye.x, eye.y, eye.z, 0.0f };
    precipitation_ub.volume_center = { 0.5f, 0.5f, player_gz, 18.0f };
    precipitation_ub.volume_params = { -2.0f, 4.4f, g_aspect, 0.0f };
    precipitation_ub.wind = { wind_dir.x, wind_dir.y,
                              std::clamp( weather.windspeed / 20.0f, 0.0f, 1.0f ), now_seconds
                            };
    precipitation_ub.precipitation = { weather_state.rain, weather_state.snow, 0.0f, daylight };
    precipitation_ub.mask_mapping = { static_cast<float>( center.x() ), static_cast<float>( center.y() ),
                                      LEVEL_HEIGHT, static_cast<float>( WEATHER_MASK_LAYERS )
                                    };
    precipitation_ub.cam_right = sky_ub.cam_right;
    precipitation_ub.cam_up = sky_ub.cam_up;
    precipitation_ub.height_mapping = uniforms.height_mapping;

    // fallback clear color when the sky pass is unavailable
    const SDL_FColor sky{ 0.02f + 0.35f * daylight, 0.02f + 0.45f * daylight,
                          0.05f + 0.65f * daylight, 1.0f };

    // Drain pending 2D batches before touching the device ourselves. This also
    // submits any earlier composite before a completed slot is reused.
    SDL_FlushRenderer( renderer );

    SDL_GPUDevice *device = g_ctx.device;
    const Uint64 record_begin = profile_ticks( profile );
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer( device );
    if( !cmd ) {
        static bool acquire_logged = false;
        if( !acquire_logged ) {
            acquire_logged = true;
            write_status( "acquire command buffer failed: " + std::string( SDL_GetError() ) );
        }
        DebugLog( D_ERROR, DC_ALL ) << "render3d: acquire command buffer failed: " << SDL_GetError();
        slot.state = frame_slot_state::empty;
        slot.texture_owners.clear();
        g_recording_slot = nullptr;
        composite_latest_frame( renderer, dest );
        if( profile ) {
            g_profile.total_ms = profile_ms( total_begin, profile_ticks( true ) );
            g_profile.total_max_ms = g_profile.total_ms;
        }
        publish_profile( g_profile );
        return;
    }

    const bool terrain_height_ready = upload_terrain_height( cmd, slot );
    if( !terrain_height_ready ) {
        uniforms.height_mapping[3] = 0.0f;
        shadow_uniforms.height_mapping[3] = 0.0f;
        static bool height_upload_logged = false;
        if( !height_upload_logged ) {
            height_upload_logged = true;
            write_status( "terrain-height upload failed; using tile-center heights" );
        }
    }
    const Uint64 grid_begin = profile_ticks( profile );
    const bool terrain_grid_ready = upload_terrain_grid( cmd, slot, grid_indices );
    if( profile ) {
        g_profile.grid_ms = profile_ms( grid_begin, profile_ticks( true ) );
    }
    if( !terrain_grid_ready ) {
        grid_segments.clear();
        static bool grid_upload_logged = false;
        if( !grid_upload_logged ) {
            grid_upload_logged = true;
            write_status( "terrain grid upload failed; grid ground skipped" );
        }
    }
    const bool sky_ready = visual_effect_enabled( "RENDER3D_SKY" ) && g_ctx.sky_pipeline;
    const bool scene_light_ready = visual_effect_enabled( "RENDER3D_LOCAL_LIGHTING" ) &&
                                   upload_scene_light( cmd, slot, here );
    frag_ub.light_params[0] = scene_light_ready ? 1.0f : 0.0f;
    const float precipitation_strength = weather_state.rain + weather_state.snow;
    const bool precipitation_requested = visual_effect_enabled( "RENDER3D_PRECIPITATION" ) &&
                                         !nv_tint && center.z() >= 0 &&
                                         precipitation_strength > 0.001f &&
                                         slot.depth_tex && g_ctx.precipitation_pipeline;
    const bool shadows_ready = caster_frustum && slot.shadow_tex && g_ctx.shadow_pipeline &&
                               g_ctx.shadow_sampler;
    frag_ub.shadow_params[0] = shadows_ready ? 1.0f : 0.0f;
    // The depth prepass runs whenever its pipeline exists: it costs one cheap
    // depth-only pass and saves the world pass from shading overdraw. GTAO
    // still needs its own targets and pipelines.
    const bool prepass_ready = slot.depth_tex && g_ctx.prepass_pipeline;
    const bool ao_ready = visual_effect_enabled( "RENDER3D_GTAO" ) && prepass_ready &&
                          slot.ao_raw_tex && slot.ao_tex && g_ctx.gtao_pipeline &&
                          g_ctx.ao_blur_pipeline && g_ctx.linear_sampler;
    frag_ub.ao_params[0] = ao_ready ? 1.0f : 0.0f;
    const bool mrt_ready = slot.emissive_tex && g_ctx.pipeline_mrt &&
                           g_ctx.pipeline_decal_mrt &&
                           ( !sky_ready || g_ctx.sky_mrt_pipeline );
    const bool bounce_resources_ready = visual_effect_enabled( "RENDER3D_BOUNCE" ) && day_key &&
                                        !nv_tint && mrt_ready && shadows_ready &&
                                        slot.depth_tex && slot.bounce_raw_tex && slot.bounce_blur_tex[0] &&
                                        slot.bounce_blur_tex[1] && g_ctx.bounce_extract_pipeline &&
                                        g_ctx.bounce_blur_pipeline && g_ctx.bounce_apply_pipeline &&
                                        g_ctx.linear_sampler;
    const bool weather_mask_requested = precipitation_requested || bounce_resources_ready;
    const bool weather_mask_ready = weather_mask_requested &&
                                    upload_weather_mask( cmd, slot, here, center.z(), now_ticks );
    const bool precipitation_ready = precipitation_requested && weather_mask_ready;
    const bool bounce_ready = bounce_resources_ready && weather_mask_ready;
    frag_ub.bounce_params[0] = bounce_ready ? 1.0f : 0.0f;
    bool bloom_targets_ready = true;
    for( const auto &level : slot.bloom_tex ) {
        bloom_targets_ready = bloom_targets_ready && level[0] && level[1];
    }
    const bool bloom_ready = visual_effect_enabled( "RENDER3D_BLOOM" ) && !nv_tint_active() &&
                             mrt_ready && bloom_targets_ready &&
                             g_ctx.bloom_extract_pipeline && g_ctx.bloom_blur_pipeline &&
                             g_ctx.post_bloom_pipeline && g_ctx.linear_sampler;
    const bool water_present = g_water_instances > 0;
    const bool water_resources_ready = visual_effect_enabled( "RENDER3D_WATER" ) &&
                                       !nv_tint_active() && mrt_ready && slot.water_tex &&
                                       slot.depth_tex && g_ctx.water_pipeline &&
                                       g_ctx.sampler && g_ctx.linear_sampler;
    const bool water_ready = water_present && water_resources_ready;
    const bool mrt_active = bloom_ready || water_ready || bounce_ready;
    // Same gate as cloud_sun_visibility() in terrain3d.frag: clouds on, above
    // ground and the daylight term above its floor.
    const bool cloud_bake_ready = cloudiness > 0.001f && above_ground && daylight > 0.05f &&
                                  slot.cloud_tex && g_ctx.cloud_bake_pipeline && g_ctx.linear_sampler;
    if( cloud_bake_ready ) {
        frag_ub.cloud_mapping = cloud_bake_ub.region;
    }
    uniforms.water_vertex[3] = water_present && visual_effect_enabled( "RENDER3D_WATER" )
                               ? std::clamp( 0.035f + weather.windspeed * 0.0015f, 0.035f, 0.065f )
                               : 0.0f;
    shadow_uniforms.water_vertex = uniforms.water_vertex;

    // upload instance data. A fully culled scene still renders the sky/clear,
    // but must not create a zero-sized transfer buffer or upload.
    const Uint64 upload_begin = profile_ticks( profile );
    SDL_GPUTransferBuffer *tb = nullptr;
    bool upload_ok = true;
    if( !inst.empty() ) {
        const size_t bytes = inst.size() * sizeof( float );
        if( bytes > slot.instance_vb_size ) {
            // begin_frame_slot only reuses a slot whose previous submission
            // completed, so growing its vertex buffer cannot race that draw.
            if( slot.instance_vb ) {
                SDL_ReleaseGPUBuffer( device, slot.instance_vb );
                slot.instance_vb = nullptr;
                slot.instance_vb_size = 0;
            }
            size_t new_size = 64 * 1024;
            while( new_size < bytes ) {
                new_size *= 2;
            }
            SDL_GPUBufferCreateInfo bi{};
            bi.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
            bi.size = static_cast<Uint32>( new_size );
            slot.instance_vb = SDL_CreateGPUBuffer( device, &bi );
            slot.instance_vb_size = slot.instance_vb ? new_size : 0;
        }
        if( !slot.instance_vb ) {
            upload_ok = false;
        }
        if( bytes > slot.instance_tb_size ) {
            // begin_frame_slot only reuses a slot whose previous submission
            // completed, so growing its upload buffer cannot race that upload.
            if( slot.instance_tb ) {
                SDL_ReleaseGPUTransferBuffer( device, slot.instance_tb );
                slot.instance_tb = nullptr;
                slot.instance_tb_size = 0;
            }
            size_t new_size = 64 * 1024;
            while( new_size < bytes ) {
                new_size *= 2;
            }
            SDL_GPUTransferBufferCreateInfo ti{};
            ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            ti.size = static_cast<Uint32>( new_size );
            slot.instance_tb = SDL_CreateGPUTransferBuffer( device, &ti );
            if( slot.instance_tb ) {
                slot.instance_tb_size = new_size;
            }
        }
        tb = slot.instance_tb;
        if( tb ) {
            void *mapped = SDL_MapGPUTransferBuffer( device, tb, false );
            if( mapped ) {
                std::memcpy( mapped, inst.data(), inst.size() * sizeof( float ) );
                if( upload_ok ) {
                    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass( cmd );
                    SDL_GPUTransferBufferLocation src{};
                    src.transfer_buffer = tb;
                    src.offset = 0;
                    SDL_GPUBufferRegion dst{};
                    dst.buffer = slot.instance_vb;
                    dst.offset = 0;
                    dst.size = inst.size() * sizeof( float );
                    SDL_UploadToGPUBuffer( copy, &src, &dst, false );
                    SDL_EndGPUCopyPass( copy );
                }
                SDL_UnmapGPUTransferBuffer( device, tb );
            } else {
                upload_ok = false;
            }
        } else {
            upload_ok = false;
        }
    }
    if( profile ) {
        g_profile.upload_ms = profile_ms( upload_begin, profile_ticks( true ) );
    }
    if( !upload_ok ) {
        // Never draw stale instance data from this slot's previous submission.
        segments.clear();
        static bool upload_failure_logged = false;
        if( !upload_failure_logged ) {
            upload_failure_logged = true;
            write_status( "instance upload failed; world geometry skipped for this frame" );
        }
    }

    if( cloud_bake_ready ) {
        SDL_GPUColorTargetInfo cloud_target{};
        cloud_target.texture = slot.cloud_tex;
        cloud_target.load_op = SDL_GPU_LOADOP_CLEAR;
        cloud_target.store_op = SDL_GPU_STOREOP_STORE;
        cloud_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
        SDL_GPURenderPass *cloud_pass = SDL_BeginGPURenderPass( cmd, &cloud_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( cloud_pass, g_ctx.cloud_bake_pipeline );
        SDL_PushGPUFragmentUniformData( cmd, 0, &cloud_bake_ub, sizeof( cloud_bake_ub ) );
        SDL_DrawGPUPrimitives( cloud_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( cloud_pass );
    }

    // The shadow map only depends on the light setup and the casters. Key both
    // so a slot can keep the map it rendered last time: while the camera turns
    // inside the sun's shadow extent the caster layout does not change.
    uint64_t shadow_key = 0;
    if( shadows_ready ) {
        shadow_key = TERRAIN_GRID_HASH_BASIS;
        const auto mix = [&shadow_key]( const uint64_t value ) {
            shadow_key = ( shadow_key ^ value ) * TERRAIN_GRID_HASH_PRIME;
        };
        const auto mix_float = [&mix]( const float value ) {
            uint32_t bits = 0;
            std::memcpy( &bits, &value, sizeof( bits ) );
            mix( bits );
        };
        const point_abs_ms center_abs = here.get_abs( center ).xy();
        mix( static_cast<uint64_t>( center_abs.x() ) );
        mix( static_cast<uint64_t>( center_abs.y() ) );
        mix( g_terrain_height.serial );
        mix( static_cast<uint64_t>( to_turn<int>( calendar::turn ) ) );
        mix( here.draw_cache_revision() );
        mix( g_creature_caster_hash );
        mix( g_same_level_only ? 1 : 0 );
        for( const float value : light_vp.c ) {
            mix_float( value );
        }
        mix_float( shadow_uniforms.water_vertex[3] );
        const bool grid_casters = terrain_grid_ready && !grid_segments.empty() &&
                                  g_ctx.terrain_grid_shadow_pipeline;
        mix( grid_casters ? 1 : 0 );
        if( grid_casters ) {
            for( const terrain_grid_segment &seg : grid_segments ) {
                mix( seg.first_index );
                mix( seg.num_indices );
                mix( reinterpret_cast<uintptr_t>( seg.atlas ) );
            }
        }
        for( const draw_segment &seg : segments ) {
            if( seg.mode == MODE_FLATQUAD_DECAL ) {
                continue;
            }
            mix( static_cast<uint64_t>( seg.mode ) );
            mix( static_cast<uint64_t>( seg.first_instance ) );
            mix( static_cast<uint64_t>( seg.num_instances ) );
            mix( reinterpret_cast<uintptr_t>( seg.atlas ) );
        }
    } else {
        slot.shadow_valid = false;
    }
    const bool shadow_cached = shadows_ready && slot.shadow_valid && slot.shadow_key == shadow_key;

    if( shadows_ready && !shadow_cached ) {
        SDL_GPUDepthStencilTargetInfo shadow_depth{};
        shadow_depth.texture = slot.shadow_tex;
        shadow_depth.load_op = SDL_GPU_LOADOP_CLEAR;
        shadow_depth.store_op = SDL_GPU_STOREOP_STORE;
        shadow_depth.clear_depth = 1.0f;
        SDL_GPURenderPass *shadow_pass = SDL_BeginGPURenderPass( cmd, nullptr, 0, &shadow_depth );
        if( terrain_grid_ready && !grid_segments.empty() && g_ctx.terrain_grid_shadow_pipeline ) {
            SDL_BindGPUGraphicsPipeline( shadow_pass, g_ctx.terrain_grid_shadow_pipeline );
            bind_terrain_height_vertex( shadow_pass, slot );
            SDL_GPUBufferBinding index_bind{};
            index_bind.buffer = slot.terrain_grid_ib;
            SDL_BindGPUIndexBuffer( shadow_pass, &index_bind, SDL_GPU_INDEXELEMENTSIZE_32BIT );
            shadow_uniforms.params = { 0.0f, LEVEL_HEIGHT, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData( cmd, 0, &shadow_uniforms, sizeof( shadow_uniforms ) );
            for( const terrain_grid_segment &seg : grid_segments ) {
                SDL_DrawGPUIndexedPrimitives( shadow_pass, seg.num_indices, 1, seg.first_index, 0, 0 );
            }
        }
        SDL_BindGPUGraphicsPipeline( shadow_pass, g_ctx.shadow_pipeline );
        bind_terrain_height_vertex( shadow_pass, slot );
        SDL_GPUBufferBinding shadow_inst_bind{};
        shadow_inst_bind.buffer = slot.instance_vb;
        for( const draw_segment &seg : segments ) {
            // Zero-height ground decals have no useful silhouette.  Vertical
            // vehicle panels remain casters and use their base linequad mode.
            if( seg.mode == MODE_FLATQUAD_DECAL ) {
                continue;
            }
            SDL_GPUBufferBinding geom_bind{};
            int verts_per_instance = 36;
            if( seg.mode == MODE_XQUAD ) {
                geom_bind.buffer = g_ctx.xquad_vb;
                verts_per_instance = 12;
            } else if( seg.mode == MODE_FLATQUAD ) {
                geom_bind.buffer = g_ctx.flatquad_vb;
                verts_per_instance = 6;
            } else if( seg.mode == MODE_BILLBOARD || seg.mode == MODE_BILLBOARD_SNAP ||
                       seg.mode == MODE_LINEQUAD || seg.mode == MODE_LINEQUAD_DECAL ) {
                geom_bind.buffer = g_ctx.quad_vb;
                verts_per_instance = 6;
            } else {
                geom_bind.buffer = g_ctx.cube_vb;
            }
            const SDL_GPUBufferBinding vbs[2] = { geom_bind, shadow_inst_bind };
            SDL_BindGPUVertexBuffers( shadow_pass, 0, vbs, 2 );
            SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
            SDL_GPUTextureSamplerBinding sampler_bind{};
            sampler_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
            sampler_bind.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( shadow_pass, 0, &sampler_bind, 1 );
            const int shadow_mode = seg.mode == MODE_FLATQUAD_DECAL ? MODE_FLATQUAD :
                                    seg.mode == MODE_LINEQUAD_DECAL ? MODE_LINEQUAD : seg.mode;
            shadow_uniforms.params = { static_cast<float>( shadow_mode ), 0.0f, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData( cmd, 0, &shadow_uniforms, sizeof( shadow_uniforms ) );
            SDL_DrawGPUPrimitives( shadow_pass, verts_per_instance, seg.num_instances, 0, seg.first_instance );
        }
        SDL_EndGPURenderPass( shadow_pass );
        slot.shadow_key = shadow_key;
        slot.shadow_valid = true;
    }

    if( prepass_ready ) {
        SDL_GPUDepthStencilTargetInfo prepass_depth{};
        prepass_depth.texture = slot.depth_tex;
        prepass_depth.load_op = SDL_GPU_LOADOP_CLEAR;
        prepass_depth.store_op = SDL_GPU_STOREOP_STORE;
        prepass_depth.clear_depth = 1.0f;
        SDL_GPURenderPass *prepass = SDL_BeginGPURenderPass( cmd, nullptr, 0, &prepass_depth );
        SDL_GPUBufferBinding inst_bind{};
        inst_bind.buffer = slot.instance_vb;
        frag_ub.effect_params[3] = 1.0f;
        // Samplers 1..7 and the frame UBO are the same for every segment of
        // this pass; only the atlas (slot 0) and the mask switch change per draw.
        const std::array<SDL_GPUTextureSamplerBinding, 8> shared_samplers =
            frame_shared_samplers( slot, shadows_ready, scene_light_ready, weather_mask_ready,
                                   false, cloud_bake_ready );
        SDL_BindGPUFragmentSamplers( prepass, 1, &shared_samplers[1], 7 );
        SDL_PushGPUFragmentUniformData( cmd, 0, &frag_ub, sizeof( frag_ub ) );
        std::array<float, 4> segment_params{ 1.0f, 0.0f, 0.0f, 0.0f };
        if( terrain_grid_ready && !grid_segments.empty() && g_ctx.terrain_grid_prepass_pipeline ) {
            SDL_BindGPUGraphicsPipeline( prepass, g_ctx.terrain_grid_prepass_pipeline );
            bind_terrain_height_vertex( prepass, slot );
            SDL_GPUBufferBinding index_bind{};
            index_bind.buffer = slot.terrain_grid_ib;
            SDL_BindGPUIndexBuffer( prepass, &index_bind, SDL_GPU_INDEXELEMENTSIZE_32BIT );
            for( const terrain_grid_segment &seg : grid_segments ) {
                SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
                SDL_GPUTextureSamplerBinding atlas_bind{};
                atlas_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
                atlas_bind.sampler = g_ctx.sampler;
                SDL_BindGPUFragmentSamplers( prepass, 0, &atlas_bind, 1 );
                uniforms.params = { 0.0f, LEVEL_HEIGHT, 0.0f, 0.0f };
                SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
                SDL_PushGPUFragmentUniformData( cmd, 1, segment_params.data(), sizeof( segment_params ) );
                SDL_DrawGPUIndexedPrimitives( prepass, seg.num_indices, 1, seg.first_index, 0, 0 );
            }
        }
        SDL_BindGPUGraphicsPipeline( prepass, g_ctx.prepass_pipeline );
        bind_terrain_height_vertex( prepass, slot );
        for( const draw_segment &seg : segments ) {
            // Translucent sprites must not write depth here: the world pass
            // would then skip everything behind them and they would have
            // nothing to blend with.
            if( seg.mode == MODE_FLATQUAD_DECAL || seg.mode == MODE_LINEQUAD_DECAL ||
                seg.translucent ) {
                continue;
            }
            SDL_GPUBufferBinding geom_bind{};
            int verts_per_instance = 36;
            if( seg.mode == MODE_XQUAD ) {
                geom_bind.buffer = g_ctx.xquad_vb;
                verts_per_instance = 12;
            } else if( seg.mode == MODE_FLATQUAD ) {
                geom_bind.buffer = g_ctx.flatquad_vb;
                verts_per_instance = 6;
            } else if( seg.mode == MODE_BILLBOARD || seg.mode == MODE_BILLBOARD_SNAP ||
                       seg.mode == MODE_LINEQUAD ) {
                geom_bind.buffer = g_ctx.quad_vb;
                verts_per_instance = 6;
            } else {
                geom_bind.buffer = g_ctx.cube_vb;
            }
            const SDL_GPUBufferBinding vbs[2] = { geom_bind, inst_bind };
            SDL_BindGPUVertexBuffers( prepass, 0, vbs, 2 );
            SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
            SDL_GPUTextureSamplerBinding atlas_bind{};
            atlas_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
            atlas_bind.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( prepass, 0, &atlas_bind, 1 );
            uniforms.params = { static_cast<float>( seg.mode ), 0.0f, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
            segment_params[0] = ( seg.mode == MODE_BOX || seg.mode == MODE_LINEQUAD ||
                                  seg.mode == MODE_FLATQUAD ) ? 1.0f : 0.0f;
            SDL_PushGPUFragmentUniformData( cmd, 1, segment_params.data(), sizeof( segment_params ) );
            SDL_DrawGPUPrimitives( prepass, verts_per_instance, seg.num_instances, 0, seg.first_instance );
        }
        SDL_EndGPURenderPass( prepass );
        frag_ub.effect_params[3] = 0.0f;

        if( ao_ready ) {
            SDL_GPUColorTargetInfo ao_raw_target{};
            ao_raw_target.texture = slot.ao_raw_tex;
            ao_raw_target.load_op = SDL_GPU_LOADOP_CLEAR;
            ao_raw_target.store_op = SDL_GPU_STOREOP_STORE;
            ao_raw_target.clear_color = { 1.0f, camera_far, 0.0f, 1.0f };
            SDL_GPURenderPass *gtao_pass = SDL_BeginGPURenderPass( cmd, &ao_raw_target, 1, nullptr );
            SDL_BindGPUGraphicsPipeline( gtao_pass, g_ctx.gtao_pipeline );
            SDL_GPUTextureSamplerBinding depth_sampler{};
            depth_sampler.texture = slot.depth_tex;
            depth_sampler.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( gtao_pass, 0, &depth_sampler, 1 );
            SDL_PushGPUFragmentUniformData( cmd, 0, &gtao_ub, sizeof( gtao_ub ) );
            SDL_DrawGPUPrimitives( gtao_pass, 3, 1, 0, 0 );
            SDL_EndGPURenderPass( gtao_pass );

            SDL_GPUColorTargetInfo ao_target{};
            ao_target.texture = slot.ao_tex;
            ao_target.load_op = SDL_GPU_LOADOP_CLEAR;
            ao_target.store_op = SDL_GPU_STOREOP_STORE;
            ao_target.clear_color = { 1.0f, 0.0f, 0.0f, 1.0f };
            SDL_GPURenderPass *ao_blur_pass = SDL_BeginGPURenderPass( cmd, &ao_target, 1, nullptr );
            SDL_BindGPUGraphicsPipeline( ao_blur_pass, g_ctx.ao_blur_pipeline );
            SDL_GPUTextureSamplerBinding ao_raw_sampler{};
            ao_raw_sampler.texture = slot.ao_raw_tex;
            ao_raw_sampler.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( ao_blur_pass, 0, &ao_raw_sampler, 1 );
            SDL_DrawGPUPrimitives( ao_blur_pass, 3, 1, 0, 0 );
            SDL_EndGPURenderPass( ao_blur_pass );
        }
    }

    // pass 1: the world clears color, loads the AO prepass depth when present,
    // and writes all scene geometry.
    SDL_GPUColorTargetInfo color_target{};
    color_target.texture = slot.hdr_tex;
    color_target.load_op = SDL_GPU_LOADOP_CLEAR;
    color_target.store_op = SDL_GPU_STOREOP_STORE;
    color_target.clear_color = sky;
    SDL_GPUColorTargetInfo emissive_target{};
    emissive_target.texture = slot.emissive_tex;
    emissive_target.load_op = SDL_GPU_LOADOP_CLEAR;
    emissive_target.store_op = SDL_GPU_STOREOP_STORE;
    emissive_target.clear_color = { 0.0f, 0.0f, 0.0f, 0.0f };
    const SDL_GPUColorTargetInfo world_targets[2] = { color_target, emissive_target };
    SDL_GPUDepthStencilTargetInfo depth_target{};
    depth_target.texture = slot.depth_tex;
    depth_target.load_op = prepass_ready ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_CLEAR;
    depth_target.store_op = sky_ready || water_ready || precipitation_ready || bounce_ready ||
                            !translucent.empty() ?
                            SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
    depth_target.clear_depth = 1.0f;

    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass( cmd, world_targets,
                              mrt_active ? 2 : 1, &depth_target );
    // Samplers 1..7 and the frame UBO are the same for every segment of this
    // pass; only the atlas (slot 0) and the mask switch change per draw.
    const std::array<SDL_GPUTextureSamplerBinding, 8> shared_samplers =
        frame_shared_samplers( slot, shadows_ready, scene_light_ready, weather_mask_ready,
                               ao_ready, cloud_bake_ready );
    SDL_BindGPUFragmentSamplers( pass, 1, &shared_samplers[1], 7 );
    SDL_PushGPUFragmentUniformData( cmd, 0, &frag_ub, sizeof( frag_ub ) );
    std::array<float, 4> segment_params{ 1.0f, 0.0f, 0.0f, 0.0f };
    if( terrain_grid_ready && !grid_segments.empty() &&
        ( mrt_active ? g_ctx.terrain_grid_pipeline_mrt : g_ctx.terrain_grid_pipeline ) ) {
        SDL_BindGPUGraphicsPipeline( pass, mrt_active ? g_ctx.terrain_grid_pipeline_mrt :
                                     g_ctx.terrain_grid_pipeline );
        bind_terrain_height_vertex( pass, slot );
        SDL_GPUBufferBinding index_bind{};
        index_bind.buffer = slot.terrain_grid_ib;
        SDL_BindGPUIndexBuffer( pass, &index_bind, SDL_GPU_INDEXELEMENTSIZE_32BIT );
        for( const terrain_grid_segment &seg : grid_segments ) {
            SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
            SDL_GPUTextureSamplerBinding atlas_bind{};
            atlas_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
            atlas_bind.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( pass, 0, &atlas_bind, 1 );
            uniforms.params = { 0.0f, LEVEL_HEIGHT, 0.0f, 0.0f };
            SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
            SDL_PushGPUFragmentUniformData( cmd, 1, segment_params.data(), sizeof( segment_params ) );
            SDL_DrawGPUIndexedPrimitives( pass, seg.num_indices, 1, seg.first_index, 0, 0 );
        }
    }
    SDL_BindGPUGraphicsPipeline( pass, mrt_active ? g_ctx.pipeline_mrt : g_ctx.pipeline );
    bind_terrain_height_vertex( pass, slot );
    SDL_GPUBufferBinding inst_bind{};
    inst_bind.buffer = slot.instance_vb;
    inst_bind.offset = 0;
    SDL_GPUGraphicsPipeline *bound_pipeline = mrt_active ? g_ctx.pipeline_mrt : g_ctx.pipeline;
    for( const draw_segment &seg : segments ) {
        if( seg.translucent ) {
            continue;
        }
        // decals draw with the depth-write-off pipeline: painter's order
        // (instance order = 2D's row order) resolves decal-vs-decal overlaps,
        // so coplanar vehicle part sprites can never z-fight
        const bool decal_seg = seg.mode == MODE_FLATQUAD_DECAL ||
                               seg.mode == MODE_LINEQUAD_DECAL;
        SDL_GPUGraphicsPipeline *want = decal_seg
                                        ? ( mrt_active ? g_ctx.pipeline_decal_mrt : g_ctx.pipeline_decal )
                                        : ( mrt_active ? g_ctx.pipeline_mrt : g_ctx.pipeline );
        if( want != bound_pipeline ) {
            SDL_BindGPUGraphicsPipeline( pass, want );
            bound_pipeline = want;
        }
        SDL_GPUBufferBinding geom_bind{};
        int verts_per_instance = 36;
        if( seg.mode == MODE_XQUAD ) {
            geom_bind.buffer = g_ctx.xquad_vb;
            verts_per_instance = 12;
        } else if( seg.mode == MODE_FLATQUAD || seg.mode == MODE_FLATQUAD_DECAL ) {
            geom_bind.buffer = g_ctx.flatquad_vb;
            verts_per_instance = 6;
        } else if( seg.mode == MODE_BILLBOARD || seg.mode == MODE_BILLBOARD_SNAP ||
                   seg.mode == MODE_LINEQUAD || seg.mode == MODE_LINEQUAD_DECAL ) {
            geom_bind.buffer = g_ctx.quad_vb;
            verts_per_instance = 6;
        } else {
            geom_bind.buffer = g_ctx.cube_vb;
        }
        const SDL_GPUBufferBinding vbs[2] = { geom_bind, inst_bind };
        SDL_BindGPUVertexBuffers( pass, 0, vbs, 2 );
        SDL_GPUTexture *atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : g_ctx.fallback_tex;
        SDL_GPUTextureSamplerBinding atlas_bind{};
        atlas_bind.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
        atlas_bind.sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( pass, 0, &atlas_bind, 1 );
        // decal modes share their geometry path with the plain modes
        // (6 -> flatquad 5, 7 -> fence linequad 4); the shader never sees them
        const int shader_mode = seg.mode == MODE_FLATQUAD_DECAL ? MODE_FLATQUAD :
                                seg.mode == MODE_LINEQUAD_DECAL ? MODE_LINEQUAD : seg.mode;
        uniforms.params = { static_cast<float>( shader_mode ), 0.0f, 0.0f, 0.0f };
        SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
        // the camera->player occlusion mask covers terrain geometry (boxes),
        // fence quads (incl. low thin obstacles like downspouts), vehicle side
        // panels (the mask cuts a soft hole so the rider stays visible) and the
        // flat floor quads (roof corner cutouts above the player)
        segment_params[0] = ( seg.mode == MODE_BOX || seg.mode == MODE_LINEQUAD ||
                              seg.mode == MODE_FLATQUAD ||
                              seg.mode == MODE_LINEQUAD_DECAL )
                            ? 1.0f : 0.0f;
        SDL_PushGPUFragmentUniformData( cmd, 1, segment_params.data(), sizeof( segment_params ) );
        SDL_DrawGPUPrimitives( pass, verts_per_instance, seg.num_instances, 0, seg.first_instance );
    }
    SDL_EndGPURenderPass( pass );

    // pass 2: sky only where the world left depth at 1. The color and depth
    // contents are loaded, and the far-depth sky shader never writes depth.
    if( sky_ready ) {
        SDL_GPUColorTargetInfo sky_target{};
        sky_target.texture = slot.hdr_tex;
        sky_target.load_op = SDL_GPU_LOADOP_LOAD;
        sky_target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUColorTargetInfo sky_emissive_target{};
        sky_emissive_target.texture = slot.emissive_tex;
        sky_emissive_target.load_op = SDL_GPU_LOADOP_LOAD;
        sky_emissive_target.store_op = SDL_GPU_STOREOP_STORE;
        const SDL_GPUColorTargetInfo sky_targets[2] = { sky_target, sky_emissive_target };
        SDL_GPUDepthStencilTargetInfo sky_depth{};
        sky_depth.texture = slot.depth_tex;
        sky_depth.load_op = SDL_GPU_LOADOP_LOAD;
        sky_depth.store_op = water_ready || precipitation_ready || bounce_ready ||
                             !translucent.empty() ?
                             SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass *sky_pass = SDL_BeginGPURenderPass( cmd, sky_targets,
                                      mrt_active ? 2 : 1, &sky_depth );
        SDL_BindGPUGraphicsPipeline( sky_pass,
                                     mrt_active ? g_ctx.sky_mrt_pipeline : g_ctx.sky_pipeline );
        SDL_PushGPUFragmentUniformData( cmd, 0, &sky_ub, sizeof( sky_ub ) );
        SDL_DrawGPUPrimitives( sky_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( sky_pass );
    }

    // Translucent sprites blend over the finished world and sky. They test the
    // opaque depth without writing it, so what is behind them stays visible.
    if( !translucent.empty() && upload_ok && g_ctx.pipeline_translucent ) {
        SDL_GPUColorTargetInfo translucent_target{};
        translucent_target.texture = slot.hdr_tex;
        translucent_target.load_op = SDL_GPU_LOADOP_LOAD;
        translucent_target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo translucent_depth{};
        translucent_depth.texture = slot.depth_tex;
        translucent_depth.load_op = SDL_GPU_LOADOP_LOAD;
        translucent_depth.store_op = SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass *translucent_pass = SDL_BeginGPURenderPass( cmd, &translucent_target, 1,
                                              &translucent_depth );
        SDL_BindGPUGraphicsPipeline( translucent_pass, g_ctx.pipeline_translucent );
        bind_terrain_height_vertex( translucent_pass, slot );
        const SDL_GPUBufferBinding vbs[2] = { { g_ctx.quad_vb, 0 }, inst_bind };
        SDL_BindGPUVertexBuffers( translucent_pass, 0, vbs, 2 );
        // Every translucent instance is a billboard, so the pad slot holds its
        // opacity rather than a strip coordinate or quad angle.
        uniforms.params = { static_cast<float>( MODE_BILLBOARD ), 0.0f, 0.0f, 0.0f };
        SDL_PushGPUVertexUniformData( cmd, 0, &uniforms, sizeof( uniforms ) );
        SDL_PushGPUFragmentUniformData( cmd, 0, &frag_ub, sizeof( frag_ub ) );
        SDL_BindGPUFragmentSamplers( translucent_pass, 1, &shared_samplers[1], 7 );
        const std::array<float, 4> translucent_segment_params{ 0.0f, 0.0f, 0.0f, 0.0f };
        for( const draw_segment &seg : segments ) {
            if( !seg.translucent ) {
                continue;
            }
            SDL_GPUTextureSamplerBinding binding{};
            SDL_GPUTexture *const atlas_gpu = seg.atlas ? gpu_texture_of( seg.atlas ) : nullptr;
            binding.texture = atlas_gpu ? atlas_gpu : g_ctx.fallback_tex;
            binding.sampler = g_ctx.sampler;
            SDL_BindGPUFragmentSamplers( translucent_pass, 0, &binding, 1 );
            SDL_PushGPUFragmentUniformData( cmd, 1, translucent_segment_params.data(),
                                            sizeof( translucent_segment_params ) );
            SDL_DrawGPUPrimitives( translucent_pass, 6, seg.num_instances, 0, seg.first_instance );
        }
        SDL_EndGPURenderPass( translucent_pass );
    }

    if( bounce_ready ) {
        SDL_GPUColorTargetInfo extract_target{};
        extract_target.texture = slot.bounce_raw_tex;
        extract_target.load_op = SDL_GPU_LOADOP_CLEAR;
        extract_target.store_op = SDL_GPU_STOREOP_STORE;
        extract_target.clear_color = { 0.0f, 0.0f, 0.0f, camera_far };
        SDL_GPURenderPass *extract_pass = SDL_BeginGPURenderPass( cmd, &extract_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( extract_pass, g_ctx.bounce_extract_pipeline );
        SDL_GPUTextureSamplerBinding extract_samplers[4] {};
        extract_samplers[0].texture = slot.hdr_tex;
        extract_samplers[0].sampler = g_ctx.linear_sampler;
        extract_samplers[1].texture = slot.depth_tex;
        extract_samplers[1].sampler = g_ctx.sampler;
        extract_samplers[2].texture = slot.shadow_tex;
        extract_samplers[2].sampler = g_ctx.shadow_sampler;
        extract_samplers[3].texture = slot.emissive_tex;
        extract_samplers[3].sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( extract_pass, 0, extract_samplers, 4 );
        SDL_PushGPUFragmentUniformData( cmd, 0, &bounce_extract_ub, sizeof( bounce_extract_ub ) );
        SDL_DrawGPUPrimitives( extract_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( extract_pass );

        const float source_w = std::ceil( static_cast<float>( w ) / 2.0f );
        const float source_h = std::ceil( static_cast<float>( h ) / 2.0f );
        for( int axis = 0; axis < 2; ++axis ) {
            SDL_GPUColorTargetInfo blur_target{};
            blur_target.texture = axis == 0 ? slot.bounce_blur_tex[1] : slot.bounce_blur_tex[0];
            blur_target.load_op = SDL_GPU_LOADOP_CLEAR;
            blur_target.store_op = SDL_GPU_STOREOP_STORE;
            blur_target.clear_color = { 0.0f, 0.0f, 0.0f, camera_far };
            SDL_GPURenderPass *blur_pass = SDL_BeginGPURenderPass( cmd, &blur_target, 1, nullptr );
            SDL_BindGPUGraphicsPipeline( blur_pass, g_ctx.bounce_blur_pipeline );
            SDL_GPUTextureSamplerBinding blur_sampler{};
            blur_sampler.texture = axis == 0 ? slot.bounce_raw_tex : slot.bounce_blur_tex[1];
            blur_sampler.sampler = g_ctx.linear_sampler;
            SDL_BindGPUFragmentSamplers( blur_pass, 0, &blur_sampler, 1 );
            const std::array<float, 4> direction = {
                axis == 0 ? 1.0f / source_w : 0.0f,
                axis == 1 ? 1.0f / source_h : 0.0f, 0.025f, 3.2f
            };
            const std::array<float, 4> projection = {
                static_cast<float>( h ), std::tan( g_fov_y * 0.5f ), 96.0f, 0.0f
            };
            // Two consecutive vec4 values form the std140 blur UBO.
            std::array<float, 8> blur_ub{};
            std::copy( direction.begin(), direction.end(), blur_ub.begin() );
            std::copy( projection.begin(), projection.end(), blur_ub.begin() + 4 );
            SDL_PushGPUFragmentUniformData( cmd, 0, blur_ub.data(), sizeof( blur_ub ) );
            SDL_DrawGPUPrimitives( blur_pass, 3, 1, 0, 0 );
            SDL_EndGPURenderPass( blur_pass );
        }

        SDL_GPUColorTargetInfo apply_target{};
        apply_target.texture = slot.hdr_tex;
        apply_target.load_op = SDL_GPU_LOADOP_LOAD;
        apply_target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass *apply_pass = SDL_BeginGPURenderPass( cmd, &apply_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( apply_pass, g_ctx.bounce_apply_pipeline );
        // The emissive target's alpha carries the world pass's receiver weight.
        SDL_GPUTextureSamplerBinding apply_samplers[4] {};
        apply_samplers[0].texture = slot.bounce_raw_tex;
        apply_samplers[0].sampler = g_ctx.linear_sampler;
        apply_samplers[1].texture = slot.bounce_blur_tex[0];
        apply_samplers[1].sampler = g_ctx.linear_sampler;
        apply_samplers[2].texture = slot.depth_tex;
        apply_samplers[2].sampler = g_ctx.sampler;
        apply_samplers[3].texture = slot.emissive_tex;
        apply_samplers[3].sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( apply_pass, 0, apply_samplers, 4 );
        SDL_PushGPUFragmentUniformData( cmd, 0, &bounce_apply_ub, sizeof( bounce_apply_ub ) );
        SDL_DrawGPUPrimitives( apply_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( apply_pass );
    }

    if( precipitation_ready ) {
        SDL_GPUColorTargetInfo precipitation_target{};
        precipitation_target.texture = slot.hdr_tex;
        precipitation_target.load_op = SDL_GPU_LOADOP_LOAD;
        precipitation_target.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPUDepthStencilTargetInfo precipitation_depth{};
        precipitation_depth.texture = slot.depth_tex;
        precipitation_depth.load_op = SDL_GPU_LOADOP_LOAD;
        precipitation_depth.store_op = water_ready ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
        SDL_GPURenderPass *precipitation_pass = SDL_BeginGPURenderPass( cmd, &precipitation_target, 1,
                                                &precipitation_depth );
        SDL_BindGPUGraphicsPipeline( precipitation_pass, g_ctx.precipitation_pipeline );
        SDL_GPUTextureSamplerBinding mask_samplers[3] {};
        mask_samplers[0].texture = slot.weather_mask_tex;
        mask_samplers[0].sampler = g_ctx.sampler;
        mask_samplers[1].texture = slot.terrain_height_tex ? slot.terrain_height_tex : g_ctx.fallback_tex;
        mask_samplers[1].sampler = g_ctx.sampler;
        mask_samplers[2].texture = slot.terrain_grid_material_tex ? slot.terrain_grid_material_tex :
                                   g_ctx.fallback_tex;
        mask_samplers[2].sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( precipitation_pass, 0, mask_samplers, 3 );
        for( int mode = 0; mode < 2; ++mode ) {
            const float strength = mode == 0 ? weather_state.rain : weather_state.snow;
            if( strength <= 0.001f ) {
                continue;
            }
            precipitation_ub.precipitation[2] = static_cast<float>( mode );
            const int maximum = mode == 0 ? RAIN_PARTICLE_COUNT : SNOW_PARTICLE_COUNT;
            const int particles = std::max( 1, static_cast<int>( std::ceil(
                                                maximum * std::clamp( strength, 0.0f, 1.0f ) ) ) );
            SDL_PushGPUVertexUniformData( cmd, 0, &precipitation_ub, sizeof( precipitation_ub ) );
            SDL_PushGPUFragmentUniformData( cmd, 0, &precipitation_ub, sizeof( precipitation_ub ) );
            SDL_DrawGPUPrimitives( precipitation_pass, 6, particles, 0, 0 );
        }
        SDL_EndGPURenderPass( precipitation_pass );
    }

    if( water_ready ) {
        SDL_GPUColorTargetInfo water_target{};
        water_target.texture = slot.water_tex;
        water_target.load_op = SDL_GPU_LOADOP_CLEAR;
        water_target.store_op = SDL_GPU_STOREOP_STORE;
        water_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
        SDL_GPURenderPass *water_pass = SDL_BeginGPURenderPass( cmd, &water_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( water_pass, g_ctx.water_pipeline );
        SDL_GPUTextureSamplerBinding water_samplers[5] {};
        water_samplers[0].texture = slot.hdr_tex;
        water_samplers[0].sampler = g_ctx.linear_sampler;
        water_samplers[1].texture = slot.depth_tex;
        water_samplers[1].sampler = g_ctx.sampler;
        water_samplers[2].texture = slot.emissive_tex;
        water_samplers[2].sampler = g_ctx.sampler;
        water_samplers[3].texture = slot.terrain_height_tex ? slot.terrain_height_tex :
                                    g_ctx.fallback_tex;
        water_samplers[3].sampler = g_ctx.sampler;
        water_samplers[4].texture = slot.terrain_grid_material_tex ? slot.terrain_grid_material_tex :
                                    g_ctx.fallback_tex;
        water_samplers[4].sampler = g_ctx.sampler;
        SDL_BindGPUFragmentSamplers( water_pass, 0, water_samplers, 5 );
        SDL_PushGPUFragmentUniformData( cmd, 0, &water_ub, sizeof( water_ub ) );
        SDL_DrawGPUPrimitives( water_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( water_pass );
    }

    if( bloom_ready ) {
        SDL_GPUColorTargetInfo extract_target{};
        extract_target.texture = slot.bloom_tex[0][0];
        extract_target.load_op = SDL_GPU_LOADOP_CLEAR;
        extract_target.store_op = SDL_GPU_STOREOP_STORE;
        extract_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
        SDL_GPURenderPass *extract_pass = SDL_BeginGPURenderPass( cmd, &extract_target, 1, nullptr );
        SDL_BindGPUGraphicsPipeline( extract_pass, g_ctx.bloom_extract_pipeline );
        std::array<SDL_GPUTextureSamplerBinding, 2> extract_samplers{};
        extract_samplers[0].texture = water_ready ? slot.water_tex : slot.hdr_tex;
        extract_samplers[0].sampler = g_ctx.linear_sampler;
        extract_samplers[1].texture = slot.emissive_tex;
        extract_samplers[1].sampler = g_ctx.linear_sampler;
        SDL_BindGPUFragmentSamplers( extract_pass, 0, extract_samplers.data(),
                                     extract_samplers.size() );
        SDL_DrawGPUPrimitives( extract_pass, 3, 1, 0, 0 );
        SDL_EndGPURenderPass( extract_pass );

        // Each level ends in slot [0].  The next level downsamples it with a
        // separable Gaussian through slot [1], producing a compact bright core
        // and a broad, faint halo without adding an upsample pipeline.
        for( int level = 0; level < BLOOM_LEVEL_COUNT; ++level ) {
            const int source_divisor = 1 << ( level + 1 );
            const float source_w = static_cast<float>( std::max( 1, ( w + source_divisor - 1 ) /
                                   source_divisor ) );
            const float source_h = static_cast<float>( std::max( 1, ( h + source_divisor - 1 ) /
                                   source_divisor ) );
            for( int axis = 0; axis < 2; ++axis ) {
                const int target_index = axis == 0 ? 1 : 0;
                SDL_GPUColorTargetInfo blur_target{};
                blur_target.texture = slot.bloom_tex[level][target_index];
                blur_target.load_op = SDL_GPU_LOADOP_CLEAR;
                blur_target.store_op = SDL_GPU_STOREOP_STORE;
                blur_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
                SDL_GPURenderPass *blur_pass = SDL_BeginGPURenderPass( cmd, &blur_target, 1, nullptr );
                SDL_BindGPUGraphicsPipeline( blur_pass, g_ctx.bloom_blur_pipeline );
                SDL_GPUTextureSamplerBinding blur_sampler{};
                blur_sampler.texture = axis == 0
                                       ? ( level == 0 ? slot.bloom_tex[0][0] : slot.bloom_tex[level - 1][0] )
                                       : slot.bloom_tex[level][1];
                blur_sampler.sampler = g_ctx.linear_sampler;
                SDL_BindGPUFragmentSamplers( blur_pass, 0, &blur_sampler, 1 );
                const std::array<float, 4> blur_params = {
                    axis == 0 ? 1.0f / source_w : 0.0f,
                    axis == 1 ? 1.0f / source_h : 0.0f,
                    1.0f, 0.0f
                };
                SDL_PushGPUFragmentUniformData( cmd, 0, blur_params.data(), sizeof( blur_params ) );
                SDL_DrawGPUPrimitives( blur_pass, 3, 1, 0, 0 );
                SDL_EndGPURenderPass( blur_pass );
            }
        }
    }

    SDL_GPUColorTargetInfo post_target{};
    post_target.texture = slot.color_tex;
    post_target.load_op = SDL_GPU_LOADOP_CLEAR;
    post_target.store_op = SDL_GPU_STOREOP_STORE;
    post_target.clear_color = { 0.0f, 0.0f, 0.0f, 1.0f };
    SDL_GPURenderPass *post_pass = SDL_BeginGPURenderPass( cmd, &post_target, 1, nullptr );
    SDL_BindGPUGraphicsPipeline( post_pass,
                                 bloom_ready ? g_ctx.post_bloom_pipeline : g_ctx.post_pipeline );
    std::array < SDL_GPUTextureSamplerBinding, 1 + BLOOM_LEVEL_COUNT > post_samplers{};
    post_samplers[0].texture = water_ready ? slot.water_tex : slot.hdr_tex;
    post_samplers[0].sampler = g_ctx.sampler;
    for( int level = 0; level < BLOOM_LEVEL_COUNT; ++level ) {
        post_samplers[level + 1].texture = slot.bloom_tex[level][0];
        post_samplers[level + 1].sampler = g_ctx.linear_sampler;
    }
    SDL_BindGPUFragmentSamplers( post_pass, 0, post_samplers.data(),
                                 bloom_ready ? 1 + BLOOM_LEVEL_COUNT : 1 );
    SDL_PushGPUFragmentUniformData( cmd, 0, &post_ub, sizeof( post_ub ) );
    SDL_DrawGPUPrimitives( post_pass, 3, 1, 0, 0 );
    SDL_EndGPURenderPass( post_pass );

    if( profile ) {
        g_profile.record_ms = profile_ms( record_begin, profile_ticks( true ) );
    }
    SDL_GPUFence *fence = SDL_SubmitGPUCommandBufferAndAcquireFence( cmd );
    if( !fence ) {
        static bool submit_logged = false;
        if( !submit_logged ) {
            submit_logged = true;
            write_status( "submit failed: " + std::string( SDL_GetError() ) );
        }
        DebugLog( D_ERROR, DC_ALL ) << "render3d: submit failed: " << SDL_GetError();
        slot.state = frame_slot_state::empty;
        slot.texture_owners.clear();
        g_recording_slot = nullptr;
        composite_latest_frame( renderer, dest );
        if( profile ) {
            g_profile.total_ms = profile_ms( total_begin, profile_ticks( true ) );
            g_profile.total_max_ms = g_profile.total_ms;
        }
        publish_profile( g_profile );
        return;
    }
    slot.fence = fence;
    slot.state = frame_slot_state::in_flight;
    g_recording_slot = nullptr;

    // Camera motion stays asynchronous. A non-captured frame (notably leaving
    // mouse look) is a final presentation: wait for its own submission so
    // the view cannot stop one completed frame behind the requested angle.
    poll_frame_slots();
    if( g_ctx.latest_ready < 0 || !g_mouse_captured ) {
        const Uint64 wait_begin = profile_ticks( profile );
        wait_for_frame_slot( slot_index );
        if( profile ) {
            g_profile.wait_ms += profile_ms( wait_begin, profile_ticks( true ) );
        }
    }

    const Uint64 composite_begin = profile_ticks( profile );
    const bool composited = composite_latest_frame( renderer, dest );
    if( profile ) {
        const Uint64 frame_end = profile_ticks( true );
        g_profile.composite_ms = profile_ms( composite_begin, frame_end );
        g_profile.total_ms = profile_ms( total_begin, frame_end );
    }
    publish_profile( g_profile );

    static bool first_draw_logged = false;
    if( !first_draw_logged && composited ) {
        first_draw_logged = true;
        write_status( "drawing: first frame composited, instances=" + std::to_string( count ) );
    }
}

} // namespace render3d

#endif // TILES

