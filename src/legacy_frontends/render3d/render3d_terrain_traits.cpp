#include "legacy_frontends/render3d/render3d_terrain_traits.h"

#if defined(TILES)

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include <SDL3/SDL_properties.h>

#include "avatar.h"
#include "domains/character/player_session_state.h"
#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/options.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/render3d/render3d_math_geometry.h"
#include "domains/character/char_progression_social_ops.h"

namespace render3d::detail
{

// hash terrain id -> pleasant-ish pastel hue
void terrain_color( const int id, float &r, float &g, float &b )
{
    const uint32_t h = static_cast<uint32_t>( id ) * 2654435761u;
    const float hue = static_cast<float>( h % 360u ) / 60.0f;
    const float x = 1.0f - std::fabs( std::fmod( hue, 2.0f ) - 1.0f );
    float rr = 0.0f;
    float gg = 0.0f;
    float bb = 0.0f;
    const int sector = static_cast<int>( hue );
    switch( sector ) {
        case 0:
            rr = 1.0f;
            gg = x;
            break;
        case 1:
            rr = x;
            gg = 1.0f;
            break;
        case 2:
            gg = 1.0f;
            bb = x;
            break;
        case 3:
            gg = x;
            bb = 1.0f;
            break;
        case 4:
            rr = x;
            bb = 1.0f;
            break;
        default:
            rr = 1.0f;
            bb = x;
            break;
    }
    // desaturate toward gray so the scene does not look like candy
    const float gray = ( rr + gg + bb ) / 3.0f;
    r = gray + ( rr - gray ) * 0.55f;
    g = gray + ( gg - gray ) * 0.55f;
    b = gray + ( bb - gray ) * 0.55f;
}

void grade_fallback_color( const std::optional<color_grading_mask> &mask,
                           float &r, float &g, float &b )
{
    if( !mask || !mask->active() ) {
        return;
    }
    const RGBColor graded = mask->apply( RGBColor{
        static_cast<uint8_t>( std::lround( r * 255.0f ) ),
        static_cast<uint8_t>( std::lround( g * 255.0f ) ),
        static_cast<uint8_t>( std::lround( b * 255.0f ) ), 255
    } );
    r = graded.r / 255.0f;
    g = graded.g / 255.0f;
    b = graded.b / 255.0f;
}

// SDL_Texture -> its backing GPU texture (same pattern as cata_shader.cpp's
// gpu_texture_of; valid because our renderer is always the GPU-backed one)
SDL_GPUTexture *gpu_texture_of( SDL_Texture *texture )
{
    return static_cast<SDL_GPUTexture *>( SDL_GetPointerProperty( SDL_GetTextureProperties( texture ),
                                          SDL_PROP_TEXTURE_GPU_TEXTURE_POINTER, nullptr ) );
}


bool fill_sprite_info( const texture_draw_data &d, sprite_info &out )
{
    if( !d.texture || !gpu_texture_of( d.texture ) ) {
        return false;
    }
    out.atlas = d.texture;
    out.u0 = d.uv0.first;
    out.v0 = d.uv0.second;
    out.u1 = d.uv1.first;
    out.v1 = d.uv1.second;
    out.aspect = d.dimensions.h > 0
                 ? static_cast<float>( d.dimensions.w ) / static_cast<float>( d.dimensions.h )
                 : 1.0f;
    out.px_w = d.dimensions.w;
    out.px_h = d.dimensions.h;
    out.alpha_profile = d.alpha_profile;
    if( d.opaque_rect.w > 0 && d.dimensions.w > 0 && d.dimensions.h > 0 ) {
        const float dw = static_cast<float>( d.dimensions.w );
        const float dh = static_cast<float>( d.dimensions.h );
        out.gu0 = out.u0 + ( out.u1 - out.u0 ) *
                  ( static_cast<float>( d.opaque_rect.x ) / dw );
        out.gu1 = out.u0 + ( out.u1 - out.u0 ) *
                  ( static_cast<float>( d.opaque_rect.x + d.opaque_rect.w ) / dw );
        out.gv0 = out.v0 + ( out.v1 - out.v0 ) *
                  ( static_cast<float>( d.opaque_rect.y ) / dh );
        out.gv1 = out.v0 + ( out.v1 - out.v0 ) *
                  ( static_cast<float>( d.opaque_rect.y + d.opaque_rect.h ) / dh );
        out.base_drop = std::clamp( 1.0f - static_cast<float>( d.opaque_rect.y + d.opaque_rect.h ) /
                                    dh, 0.0f, 1.0f );
        // the opaque bbox of an L-shaped corner piece can still span the whole
        // sprite, so compare areas: anything meaningfully hollow counts
        out.has_transparency =
            static_cast<long long>( d.opaque_rect.w ) * d.opaque_rect.h * 20 <
            static_cast<long long>( d.dimensions.w ) * d.dimensions.h * 19;
    } else {
        out.gu0 = out.u0;
        out.gv0 = out.v0;
        out.gu1 = out.u1;
        out.gv1 = out.v1;
        out.base_drop = 0.0f;
    }
    return true;
}

// doors and windows, matching the classification both gather paths use: plain
// doors carry DOOR; closed doors/windows expose an "open" transform; the
// barricadable families cover locked and broken doors; locked doors that can
// only be opened with a keycard or tool (t_door_metal_locked and friends)
// carry neither DOOR nor a transform, just LOCKED. a bare "close" transform is
// NOT enough: WALL-flagged shutter terrains have one too and must stay walls.
// enum flags: this runs per tile per frame (bitflags are much cheaper than the
// string overload); the one flag without an enum keeps a static string.
bool door_or_window( const ter_t &t )
{
    if( t.has_flag( ter_furn_flag::TFLAG_DOOR ) ||
        t.has_flag( ter_furn_flag::TFLAG_WINDOW ) || !t.open.is_null() ||
        t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR ) ||
        t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_DAMAGED ) ||
        t.has_flag( ter_furn_flag::TFLAG_BARRICADABLE_DOOR_REINFORCED ) ||
        ( t.has_flag( ter_furn_flag::TFLAG_LOCKED ) &&
          !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ) ) {
        return true;
    }
    static const std::string broken_reinforced( "BARRICADABLE_DOOR_REINFORCED_DAMAGED" );
    return t.has_flag( broken_reinforced );
}

// does this terrain join the WALL connect line (the terrain's "connects_to")?
bool joins_wall_line( const ter_t &t )
{
    static const int wall_group = get_connect_group( "WALL" ).index;
    return t.connect_to_groups.test( wall_group );
}

// a passable doorway sitting in a wall line: an open door or gate (only a
// "close" transform; open/close never inherit through copy-from), or an empty
// door/window frame — a flat, roof-bearing, wall-connected tile. open windows
// keep WINDOW and stay panels.
bool wall_opening( const ter_t &t )
{
    if( t.has_flag( ter_furn_flag::TFLAG_WINDOW ) ||
        t.has_flag( ter_furn_flag::TFLAG_DOOR ) || t.movecost <= 0 ||
        t.has_flag( ter_furn_flag::TFLAG_WALL ) ||
        t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) ||
        !joins_wall_line( t ) ) {
        return false;
    }
    return !t.close.is_null() ||
           ( t.has_flag( ter_furn_flag::TFLAG_FLAT ) &&
             t.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF ) );
}

// a genuinely empty window/door frame: the opening is structural, with no
// terrain sprite standing in it. open doors and closeable windows keep their
// panels and their own fg/bg composition
bool empty_frame_terrain( const ter_t &t )
{
    return t.movecost > 0 && t.open.is_null() && t.close.is_null() &&
           ( t.has_flag( ter_furn_flag::TFLAG_WINDOW ) || wall_opening( t ) );
}

// a solid wall whose sprite can clamp a door/window panel (sill + lintel) or
// back a doorway's lintel: WALL-flagged, impassable, never a panel or a fence
bool wall_terrain( const ter_t &t )
{
    return t.movecost == 0 && t.has_flag( ter_furn_flag::TFLAG_WALL ) &&
           !door_or_window( t ) &&
           !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE );
}

// The same-level cutaway is for building wall assemblies, not natural earth,
// floors or freestanding fences. Doors/windows include their sill and lintel.
bool building_wall_assembly( const ter_t &t )
{
    return !t.has_flag( ter_furn_flag::TFLAG_NATURAL_UNDERGROUND ) &&
           !t.has_flag( ter_furn_flag::TFLAG_THIN_OBSTACLE ) &&
           ( wall_terrain( t ) || door_or_window( t ) || wall_opening( t ) );
}

// ground-level utility runs are horizontal surfaces, not standing barriers.
// Match the terrain's own id, never looks_like: downspouts borrow the metal-post
// sprite, and real posts must remain vertical.
bool flat_utility_terrain( const ter_t &t, const int z )
{
    static constexpr std::array<std::string_view, 7> ground_ids = {{
            "t_sewage_pipe", "t_nl_sewage_pipe", "t_nl_sewage_pipe_border",
            "t_LIXA_tube", "t_LIXA_unfolded_tube", "t_LIXA_unfolded_tube_broken",
            "t_gutter"
        }
    };
    const std::string_view id( t.id.str() );
    if( std::find( ground_ids.begin(), ground_ids.end(), id ) != ground_ids.end() ) {
        return true;
    }
    if( z <= 0 ) {
        return false;
    }
    static constexpr std::array<std::string_view, 4> roof_ids = {{
            "t_gutter_drop", "t_gutter_downspout",
            "t_vitrified_gutter_drop", "t_vitrified_downspout"
        }
    };
    return std::find( roof_ids.begin(), roof_ids.end(), id ) != roof_ids.end();
}

// freestanding recreational equipment has a vertical face, not a floor decal
bool upright_equipment_terrain( const ter_t &t )
{
    static constexpr std::array<std::string_view, 2> ids = {{ "t_monkey_bars", "t_slide" }};
    return std::find( ids.begin(), ids.end(), std::string_view( t.id.str() ) ) != ids.end();
}

// Spriteless treetops and canvas roofs are open surfaces, not hash-colored
// floors. Callers still draw them when a tileset supplies a real fg/bg sprite.
bool skip_untextured_terrain_surface( const ter_t &t )
{
    static constexpr std::array<std::string_view, 5> ids = {{
            "t_canvas_roof", "t_treetop", "t_treetop_evergreen",
            "t_treetop_dead", "t_treetop_giant_fern"
        }
    };
    return std::find( ids.begin(), ids.end(), std::string_view( t.id.str() ) ) != ids.end();
}

terrain_class make_terrain_class( const ter_t &t )
{
    terrain_class tc;
    tc.id = t.id;
    tc.tree = t.has_flag( "TREE" );
    tc.shrub = t.has_flag( "SHRUB" );
    tc.thin_obstacle = t.has_flag( "THIN_OBSTACLE" );
    tc.str_window = t.has_flag( "WINDOW" );
    tc.str_door = t.has_flag( "DOOR" );
    tc.str_locked = t.has_flag( "LOCKED" );
    tc.tiny = t.has_flag( "TINY" );
    tc.door_or_window = door_or_window( t );
    tc.wall_opening = wall_opening( t );
    tc.empty_frame = empty_frame_terrain( t );
    tc.building_wall_assembly = building_wall_assembly( t );
    // ground ids match at any z, the roof ids only above ground
    tc.flat_utility_ground = flat_utility_terrain( t, 0 );
    tc.flat_utility_roof = flat_utility_terrain( t, 1 ) && !tc.flat_utility_ground;
    tc.upright_equipment = upright_equipment_terrain( t );
    tc.skip_untextured = skip_untextured_terrain_surface( t );
    tc.transparent = t.transparent;
    tc.enum_window = t.has_flag( ter_furn_flag::TFLAG_WINDOW );
    tc.enum_door = t.has_flag( ter_furn_flag::TFLAG_DOOR );
    tc.enum_translucent = t.has_flag( ter_furn_flag::TFLAG_TRANSLUCENT );
    tc.water_depth = terrain_water_depth( t );
    return tc;
}

using terrain_class_cache = std::unordered_map<const ter_t *, terrain_class>;

static terrain_class_cache &terrain_class_cache_store()
{
    static terrain_class_cache cache;
    return cache;
}

// The definition address identifies the terrain while the definitions are
// loaded; the stored id catches a reload that reuses an address for another
// terrain. clear_sprite_lookup_cache() drops the whole cache on a tileset or
// renderer change.
const terrain_class &terrain_class_of( const ter_t &t )
{
    terrain_class_cache &cache = terrain_class_cache_store();
    const auto it = cache.find( &t );
    if( it != cache.end() && it->second.id == t.id ) {
        return it->second;
    }
    constexpr size_t max_entries = 8192;
    if( cache.size() >= max_entries ) {
        cache.clear();
    }
    const terrain_class tc = make_terrain_class( t );
    return cache.insert_or_assign( &t, tc ).first->second;
}

// Furniture that is genuinely a ground covering or horizontal walking surface.
// Do not infer this from FLAT_SURF or looks_like: tables and beds have height,
// and cardboard roofs use the same FLAT flag as cardboard floors.
bool flat_furniture( const furn_t &f )
{
    static constexpr std::array<std::string_view, 13> ids = {{
            "f_tatami",
            "f_groundsheet", "f_large_groundsheet", "f_center_groundsheet", "f_fema_groundsheet",
            "f_skin_groundsheet", "f_large_skin_groundsheet", "f_skin_center_groundsheet",
            "f_fiber_mat", "f_leather_tarp", "f_plastic_groundsheet",
            "f_cardboard_floor", "f_scrap_bridge"
        }
    };
    return std::find( ids.begin(), ids.end(), std::string_view( f.id.str() ) ) != ids.end();
}

// 2D composites a tile's bg under its fg. for a few locked/alarmed objects the
// tileset splits the sprite into bg = the body and fg = a small indicator icon
// (UC: key 1778, alarm 8855), so 3D must draw both layers or only the icon
// shows. safes and electronic safes carry no LOCKED flag, only an examine
// action. deliberately NOT "any sprite with a bg": some furniture uses the
// ground texture as bg, which must not be stood up as a billboard
bool wants_layered_face( const map_data_common_t &d )
{
    return d.has_flag( ter_furn_flag::TFLAG_LOCKED ) ||
           d.has_flag( ter_furn_flag::TFLAG_ALARMED ) ||
           d.has_flag( ter_furn_flag::TFLAG_PICKABLE ) ||
           d.has_examine( iexamine::safe ) ||
           d.has_examine( iexamine::gunsafe_el );
}

// one end of the door/window run a panel or doorway sits in. consecutive doors
// and windows — open ones and empty frames included — are one unit, so the
// scan walks over the whole run and returns the first true wall at that end. a
// run that ends in open ground, a fence, the map edge or unknown memory
// the wall sprite's vertical slice between heights z0..z1, as if a full wall
// were cut at those heights — not the whole sprite squashed into a small box
sprite_info wall_slice( const sprite_info &s, const float z0, const float z1 )
{
    sprite_info r = s;
    r.v0 = s.v1 - ( z1 / WALL_HEIGHT ) * ( s.v1 - s.v0 );
    r.v1 = s.v1 - ( z0 / WALL_HEIGHT ) * ( s.v1 - s.v0 );
    return r;
}

// connection mask (S=1, E=2, W=4, N=8) encoded by a memorized multitile
// subtile/rotation pair. The table mirrors cata_tiles::get_rotation_and_subtile:
// a map-memory tile only carries these two numbers, not its neighbors, so a
// remembered fence's bend has to be reconstructed from them.
uint8_t memory_conn_mask( const int subtile, const int rotation )
{
    const int rot = ( ( rotation % 4 ) + 4 ) % 4;
    switch( subtile ) {
        case 0: // center
            return 15;
        case 1: { // corner: 0 = S+E, 1 = S+W, 2 = W+N, 3 = E+N
            static const uint8_t corners[4] = { 1 | 2, 1 | 4, 4 | 8, 2 | 8 };
            return corners[rot];
        }
        case 2: // edge: even = N+S, odd = E+W
            return ( rot % 2 ) ? ( 2 | 4 ) : ( 1 | 8 );
        case 3: { // t_connection: the rotation names the missing arm
            static const uint8_t tees[4] = { 15 & ~8, 15 & ~2, 15 & ~1, 15 & ~4 };
            return tees[rot];
        }
        case 4: { // end_piece: 0 = toward S, 1 = W, 2 = N, 3 = E
            static const uint8_t ends[4] = { 1, 4, 8, 2 };
            return ends[rot];
        }
        default: // unconnected / open / broken
            return 0;
    }
}

// Sprite resolution repeats heavily for floors, walls, roads and remembered
// terrain. Single-variant results are position-independent and can survive
// across frames; multi-variant results still resolve per tile below.

sprite_lookup_cache &sprite_cache()
{
    static sprite_lookup_cache cache;
    return cache;
}

std::shared_ptr<const tileset> &sprite_cache_tileset()
{
    static std::shared_ptr<const tileset> cached;
    return cached;
}

// Per (terrain, shape) sprite and classification data for the far structural
// LOD. Kept across frames: it only depends on the tileset and the season.

structure_traits_cache &structure_traits_cache_store()
{
    static structure_traits_cache cache;
    return cache;
}

void clear_sprite_lookup_cache()
{
    sprite_cache().clear();
    sprite_cache_tileset().reset();
    terrain_class_cache_store().clear();
    structure_traits_cache_store().clear();
}

void retain_frame_texture( const std::shared_ptr<SDL_Texture> &texture )
{
    if( !g_recording_slot || !texture ) {
        return;
    }
    SDL_Texture *const raw = texture.get();
    auto &owners = g_recording_slot->texture_owners;
    if( owners.find( raw ) == owners.end() ) {
        owners.emplace( raw, texture );
    }
}

bool lookup_sprite_layers_3d( cata_tiles *tiles, const std::string &id,
                              const TILE_CATEGORY cat, const tripoint_bub_ms &p,
                              const int subtile, const int rota, const bool force_rota,
                              sprite_lookup_3d &out, const std::string &variant,
                              const std::optional<color_grading_mask> &requested_mask,
                              bool frozen_fallback,
                              std::shared_ptr<SDL_Texture> *fg_owner,
                              std::shared_ptr<SDL_Texture> *bg_owner )
{
    out = sprite_lookup_3d{};
    if( !tiles ) {
        return false;
    }
    std::optional<color_grading_mask> mask = requested_mask;
    if( cat == TILE_CATEGORY::TERRAIN ) {
        const ter_str_id type( id );
        mask = type.is_valid() ? type->color_grading : std::nullopt;
    } else if( cat == TILE_CATEGORY::FURNITURE ) {
        const furn_str_id type( id );
        mask = type.is_valid() ? type->color_grading : std::nullopt;
    }

    const std::shared_ptr<const tileset> &current_tileset = tiles->get_tileset_3d();
    if( sprite_cache_tileset() != current_tileset ) {
        clear_sprite_lookup_cache();
        sprite_cache_tileset() = current_tileset;
    }
    sprite_lookup_key key{ id, variant, static_cast<int>( cat ), subtile, rota,
                           force_rota ? 1 : 0,
                           static_cast<int>( season_of_year( calendar::turn ) ) +
                           season_type::NUM_SEASONS *static_cast<int>( foliage_season_of_year( calendar::turn ) ) };
    sprite_lookup_cache &cache = sprite_cache();
    const bool graded = ( mask && mask->active() ) || frozen_fallback || variant == "frozen";
    if( const auto it = cache.find( key ); !graded && it != cache.end() ) {
        cached_sprite_lookup_3d &cached = *it->second;
        out = cached.value;
        if( fg_owner ) {
            *fg_owner = cached.fg_owner;
        }
        if( bg_owner ) {
            *bg_owner = cached.bg_owner;
        }
        if( g_recording_slot && cached.retained_serial != g_recording_slot->serial ) {
            retain_frame_texture( cached.fg_owner );
            retain_frame_texture( cached.bg_owner );
            cached.retained_serial = g_recording_slot->serial;
        }
        ++g_profile.sprite_cache_hits;
        return out.fg_tex;
    }

    sprite_layers_3d layers;
    tiles->resolve_sprite_layers_3d( id, cat, p, subtile, rota, force_rota, layers,
                                     variant, mask, frozen_fallback );
    retain_frame_texture( layers.fg_owner );
    retain_frame_texture( layers.bg_owner );
    if( fg_owner ) {
        *fg_owner = layers.fg_owner;
    }
    if( bg_owner ) {
        *bg_owner = layers.bg_owner;
    }
    out.multitile = layers.multitile;
    out.fg_count = layers.fg_count;
    out.fg_index = layers.fg_index;
    out.bg_count = layers.bg_count;
    out.bg_index = layers.bg_index;
    out.fg_rot4 = layers.rot4;
    out.fg_sprite = layers.fg_sprite;
    out.bg_sprite = layers.bg_sprite;
    out.subtile_scale = layers.subtile_scale;
    out.vehicle_z_order = layers.vehicle_z_order;
    out.offset = layers.offset;
    if( layers.resolved_id ) {
        out.resolved_id = *layers.resolved_id;
    }
    if( layers.fg ) {
        out.fg_tex = fill_sprite_info( *layers.fg, out.fg );
    }
    if( layers.bg ) {
        out.bg_tex = fill_sprite_info( *layers.bg, out.bg );
    }
    out.fg.translucent = out.bg.translucent = mask && mask->opacity < 1.0f;
    out.fg.frozen_fallback = out.bg.frozen_fallback = layers.frozen_fallback;
    if( !graded && ( layers.fg_found || layers.bg_found ) && layers.fg_variant_count <= 1 &&
        layers.bg_variant_count <= 1 ) {
        constexpr size_t max_entries = 65536;
        if( cache.size() >= max_entries ) {
            cache.clear();
        }
        auto cached = std::make_shared<cached_sprite_lookup_3d>();
        cached->id = id;
        cached->variant = variant;
        cached->value = out;
        cached->fg_owner = layers.fg_owner;
        cached->bg_owner = layers.bg_owner;
        cached->retained_serial = g_recording_slot ? g_recording_slot->serial : 0;
        const sprite_lookup_key stored_key{ cached->id, cached->variant, key.category,
                                            key.subtile, key.rota, key.force, key.season };
        cache.emplace( stored_key, std::move( cached ) );
    }
    return out.fg_tex;
}

// fg-only convenience: furniture, items, creatures, cursors, wall flanks
bool lookup_sprite( cata_tiles *tiles, const std::string &id, const TILE_CATEGORY cat,
                    const tripoint_bub_ms &p, sprite_info &out, const int rot,
                    int *rot4_out, const std::string &variant,
                    const std::optional<color_grading_mask> &mask,
                    bool frozen_fallback )
{
    sprite_lookup_3d l;
    lookup_sprite_layers_3d( tiles, id, cat, p, -1, rot, true, l, variant, mask, frozen_fallback );
    out = l.fg;
    out.offset = l.offset;
    if( rot4_out ) {
        *rot4_out = l.fg_rot4;
    }
    return l.fg_tex;
}


// the 3D visibility cache, so only the color transform is missing here.
bool nv_tint_active()
{
    return ccb::domains::character::get_vision_modes( get_avatar() )[NV_GOGGLES] &&
           get_option<bool>( "NV_GREEN_TOGGLE" );
}

region_cull_mask build_region_cull_mask( map &here, const avatar &you,
        const tripoint_bub_ms &center, const int zlev, const int lowest_vis_z,
        const visibility_variables &vis_vars, const view_frustum &frustum,
        const view_frustum *caster_frustum )
{
    region_cull_mask result;
    const int cz = center.z();
    const int dz = zlev - cz;
    const float wz = dz * LEVEL_HEIGHT;
    const int radius = dz >= 0 ? VIEW_RADIUS : REGION_RADIUS;
    const int min_x = std::max( 0, center.x() - radius );
    const int max_x = std::min( MAPSIZE_X - 1, center.x() + radius );
    const int min_y = std::max( 0, center.y() - radius );
    const int max_y = std::min( MAPSIZE_Y - 1, center.y() + radius );
    if( min_x > max_x || min_y > max_y ) {
        return result;
    }
    const level_cache &cache = here.get_cache_ref( zlev );
    const bool stale_lower = dz < 0 && zlev < lowest_vis_z;
    const auto clear_light = []( const lit_level ll ) {
        return ll == lit_level::LOW || ll == lit_level::LIT || ll == lit_level::BRIGHT;
    };

    for( int smy = min_y / SEEY; smy <= max_y / SEEY; ++smy ) {
        for( int smx = min_x / SEEX; smx <= max_x / SEEX; ++smx ) {
            result.any_submaps = true;
            const int x0 = std::max( min_x, smx * SEEX );
            const int x1 = std::min( max_x, smx * SEEX + SEEX - 1 );
            const int y0 = std::max( min_y, smy * SEEY );
            const int y1 = std::min( max_y, smy * SEEY + SEEY - 1 );
            uint8_t &state = result.state[smx + smy * MAPSIZE];
            if( !bounds_in_frusta( frustum, caster_frustum, static_cast<float>( x0 - center.x() ),
                                   static_cast<float>( y0 - center.y() ),
                                   static_cast<float>( x1 + 1 - center.x() ),
                                   static_cast<float>( y1 + 1 - center.y() ), wz ) ) {
                state = REGION_FRUSTUM_SKIP;
                ++result.skipped_submaps;
                continue;
            }
            // The view level draws fog for invisible tiles without memory, so
            // only camera culling is valid there. Other levels emit nothing for
            // an invisible tile without memory and can use the coarse rules.
            if( dz == 0 ) {
                state = REGION_ACTIVE;
                result.any_active = true;
                continue;
            }

            // Upper structures must remain shadow candidates even when the
            // player cannot see or remember them.  Their instances are marked
            // shadow-only later, so this does not reveal live map information.
            const bool needs_shadow_casters = dz > 0 && caster_frustum != nullptr;
            bool potentially_visible = needs_shadow_casters;
            if( !stale_lower && !potentially_visible ) {
                if( dz > 0 && ( vis_vars.u_clairvoyance > 0 || vis_vars.clairvoyance_field ) ) {
                    potentially_visible = true;
                } else {
                    for( int y = y0; y <= y1 && !potentially_visible; ++y ) {
                        for( int x = x0; x <= x1; ++x ) {
                            if( dz > 0 ) {
                                potentially_visible = cache.seen_cache[x][y] > 0.0f ||
                                                      cache.camera_cache[x][y] > 0.0f ||
                                                      cache.floor_blocked_seen_cache[x][y] > 0.0f;
                            } else {
                                potentially_visible = clear_light( cache.visibility_cache[x][y] );
                            }
                            if( potentially_visible ) {
                                break;
                            }
                        }
                    }
                }
            }

            bool uniform_open_air = false;
            if( potentially_visible ) {
                const tripoint_bub_ms first( x0, y0, zlev );
                const submap *sm = here.maptile_at( first ).wrapped_submap();
                if( sm && sm->is_uniform() ) {
                    const ter_id t = sm->get_ter( point_sm_ms::zero );
                    uniform_open_air = t && t->has_flag( ter_furn_flag::TFLAG_NO_FLOOR );
                }
            }

            bool vehicle_in_open_air = false;
            if( uniform_open_air && cache.get_veh_in_active_range() ) {
                for( int y = y0; y <= y1 && !vehicle_in_open_air; ++y ) {
                    for( int x = x0; x <= x1; ++x ) {
                        if( cache.get_veh_exists_at( tripoint_bub_ms( x, y, zlev ) ) ) {
                            vehicle_in_open_air = true;
                            break;
                        }
                    }
                }
            }

            if( !potentially_visible || ( uniform_open_air && !vehicle_in_open_air ) ) {
                const tripoint_bub_ms first( x0, y0, zlev );
                const tripoint_bub_ms last( x1, y1, zlev );
                if( !ccb::domains::character::has_map_memory_in_region( you,  here.get_abs( first ),
                        here.get_abs( last ) ) ) {
                    state = REGION_COARSE_SKIP;
                    ++result.skipped_submaps;
                    continue;
                }
            }
            state = REGION_ACTIVE;
            result.any_active = true;
        }
    }
    return result;
}

// Terrain orientation is mostly camera-independent, but known connections also
// consult visibility, transparency and map memory. Validate all of those inputs
// and clear the cache whenever the 3D memory sweep writes new remembered tiles.

orientation_cache_map &orientation_cache()
{
    static orientation_cache_map cache;
    return cache;
}

void clear_orientation_cache()
{
    orientation_cache().clear();
}

template<typename Compute>
const orientation_cache_entry &cached_orientation( map &here, const avatar &you,
        const tripoint_bub_ms &p, const int query, Compute &&compute )
{
    const orientation_cache_key key{ here.get_abs( p ), query };
    const uint64_t draw_cache_revision = here.draw_cache_revision();
    const level_cache &level = here.get_cache_ref( p.z() );
    const bool memory_visible = ccb::domains::character::should_show_map_memory( you );
    orientation_cache_map &cache = orientation_cache();
    auto it = cache.find( key );
    // Map revisions cover geometry and decoration changes; the per-level
    // generation separately catches visibility rebuilds between invalidations.
    if( it != cache.end() &&
        draw_cache_revision != std::numeric_limits<uint64_t>::max() &&
        it->second.draw_cache_revision == draw_cache_revision &&
        it->second.visibility_generation == level.visibility_generation &&
        it->second.memory_visible == memory_visible ) {
        ++g_profile.orientation_cache_hits;
        return it->second;
    }
    if( it == cache.end() ) {
        constexpr size_t max_entries = 65536;
        if( cache.size() >= max_entries ) {
            cache.clear();
        }
        it = cache.emplace( key, orientation_cache_entry{} ).first;
    }
    it->second = orientation_cache_entry{};
    it->second.draw_cache_revision = draw_cache_revision;
    it->second.visibility_generation = level.visibility_generation;
    it->second.memory_visible = memory_visible;
    compute( it->second );
    return it->second;
}

void terrain_rota_subtile_cached( cata_tiles *tiles, map &here, const avatar &you,
                                  const tripoint_bub_ms &p, int &rota, int &subtile )
{
    const orientation_cache_entry &entry = cached_orientation( here, you, p, 0,
    [&]( orientation_cache_entry & out ) {
        tiles->get_terrain_rota_subtile( p, out.rota, out.subtile );
    } );
    rota = entry.rota;
    subtile = entry.subtile;
}

uint8_t terrain_connections_cached( map &here, const avatar &you,
                                    const tripoint_bub_ms &p,
                                    const std::bitset<NUM_TERCONN> &connect_groups,
                                    const bool include_wall_surfaces )
{
    return cached_orientation( here, you, p, include_wall_surfaces ? 2 : 1,
    [&]( orientation_cache_entry & out ) {
        out.connections = ccb::domains::maps::get_known_connections( here,  p, connect_groups, {},
                          include_wall_surfaces );
    } ).connections;
}

// Sub-tile (0.125 m) vehicles: 2D draws a whole SET of parts per tile through
// vehicle::get_subtile_sprites, each with its own sub-tile offset, scale and

bool map_inbounds( const tripoint_bub_ms &p )
{
    return get_map().inbounds( p );
}

} // namespace render3d::detail

#endif // TILES
