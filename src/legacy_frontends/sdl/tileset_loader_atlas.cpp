#if defined(TILES)
#include "legacy_frontends/sdl/tileset_loader.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/cuboid_rectangle.h"
#include "domains/map/rect_range.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/sdl/sdl_utils.h"
#include "legacy_frontends/sdl/sdl_version_wrappers.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"

namespace
{

template<typename PixelConverter>
SDL_Surface_Ptr apply_color_filter( const SDL_Surface_Ptr &original,
                                    PixelConverter pixel_converter )
{
    cata_assert( original );
    SDL_Surface_Ptr surf = create_surface_32( original->w, original->h );
    cata_assert( surf );
    throwErrorIf( BlitSurface( original, nullptr, surf, nullptr ) != 0,
                  "SDL_BlitSurface failed" );

    SDL_Color *pix = static_cast<SDL_Color *>( surf->pixels );

    for( int y = 0, ey = surf->h; y < ey; ++y ) {
        for( int x = 0, ex = surf->w; x < ex; ++x, ++pix ) {
            if( pix->a == 0x00 ) {
                // This check significantly improves the performance since
                // vast majority of pixels in the tilesets are completely transparent.
                continue;
            }
            *pix = pixel_converter( *pix );
        }
    }

    return surf;
}

// Compute opaque bounds and the 3D silhouette within a sprite rect. The
// surface must be 32-bit RGBA (e.g. from create_surface_32). All coordinates
// are relative to the sprite rect origin; empty rows/columns stay -1.
sprite_alpha_scan compute_alpha_scan( const SDL_Surface_Ptr &surf, const SDL_Rect &rect )
{
    int min_x = rect.w; // NOLINT(cata-combine-locals-into-point)
    int min_y = rect.h;
    int max_x = -1; // NOLINT(cata-combine-locals-into-point)
    int max_y = -1;
    auto profile = std::make_shared<sprite_alpha_profile>();
    profile->top.assign( rect.w, -1 );
    profile->bottom.assign( rect.w, -1 );
    profile->left.assign( rect.h, -1 );
    profile->right.assign( rect.h, -1 );
    const int pitch = surf->pitch / 4;
    const Uint32 *pixels = static_cast<const Uint32 *>( surf->pixels );
    for( int y = 0; y < rect.h; ++y ) {
        for( int x = 0; x < rect.w; ++x ) {
            const Uint32 pixel = pixels[( rect.y + y ) * pitch + ( rect.x + x )];
            Uint8 r;
            Uint8 g;
            Uint8 b;
            Uint8 a;
            GetRGBA( pixel, surf, r, g, b, a );
            if( a > 0 ) {
                min_x = std::min( min_x, x );
                min_y = std::min( min_y, y );
                max_x = std::max( max_x, x );
                max_y = std::max( max_y, y );
                if( profile->top[x] < 0 ) {
                    profile->top[x] = y;
                }
                profile->bottom[x] = y;
                if( profile->left[y] < 0 ) {
                    profile->left[y] = x;
                }
                profile->right[y] = x;
            }
        }
    }
    if( max_x < 0 ) {
        return {};
    }
    sprite_alpha_scan result;
    result.bounds = { min_x, min_y, max_x - min_x + 1, max_y - min_y + 1 };
    result.profile = std::move( profile );
    return result;
}

bool is_contained( const SDL_Rect &smaller, const SDL_Rect &larger )
{
    return smaller.x >= larger.x &&
           smaller.y >= larger.y &&
           smaller.x + smaller.w <= larger.x + larger.w &&
           smaller.y + smaller.h <= larger.y + larger.h;
}

void quarantine_atlas_candidates(
    atlas_replay_quarantine *const quarantine, gpu_handle_graveyard &candidate_graveyard,
    const uint64_t renderer_instance_generation, const std::vector<texture> &cand_normal,
    const std::vector<texture> &cand_shadow, const std::vector<texture> &cand_night,
    const std::vector<texture> &cand_overexposed, const std::vector<texture> &cand_memory,
    const std::vector<texture> &cand_silhouette )
{
    if( !quarantine ) {
        return;
    }
    for( const std::vector<texture> *v : {
             &cand_normal, &cand_shadow, &cand_night,
             &cand_overexposed, &cand_memory, &cand_silhouette
         } ) {
        for( const texture &t : *v ) {
            candidate_graveyard.adopt( t.get_texture_ptr() );
        }
    }
    atlas_replay_quarantine::batch b;
    b.handles = std::move( candidate_graveyard );
    b.renderer_instance_generation = renderer_instance_generation;
    quarantine->add( std::move( b ) );
}

void build_default_item_highlight(
    const tileset &ts, const SDL_Renderer_Ptr &renderer,
    const std::function<std::shared_ptr<SDL_Texture>( SDL_Texture_Ptr )> &gate_fn,
    const int idx, std::vector<texture> &cand_normal )
{
    const Uint8 highlight_alpha = 127;
    const SDL_Surface_Ptr surface = create_surface_32( ts.get_tile_width(), ts.get_tile_height() );
    cata_assert( surface );
    throwErrorIf( FillRect( surface, nullptr, MapRGBA( surface, 0, 0, 127,
                            highlight_alpha ) ) != 0, "SDL_FillRect failed" );
    cata_assert( idx >= 0 && idx < static_cast<int>( cand_normal.size() ) );
    cand_normal[idx] = texture(
                           gate_fn( CreateTextureFromSurface( renderer, surface ) ),
                           SDL_Rect{ 0, 0, ts.get_tile_width(), ts.get_tile_height() } );
}

SDL_Surface_Ptr copy_sprite_surface_rgba32( const SDL_Surface_Ptr &scan_surf, const SDL_Rect &rect )
{
    if( !scan_surf || rect.w <= 0 || rect.h <= 0 || rect.x < 0 || rect.y < 0 ||
        rect.x + rect.w > scan_surf->w || rect.y + rect.h > scan_surf->h ) {
        return nullptr;
    }
    SDL_Surface_Ptr out = create_surface_32( rect.w, rect.h );
    if( !out ) {
        return nullptr;
    }
    const size_t row_bytes = static_cast<size_t>( rect.w ) * 4;
    const auto *src_base = static_cast<const uint8_t *>( scan_surf->pixels );
    auto *dst_base = static_cast<uint8_t *>( out->pixels );
    for( int y = 0; y < rect.h; ++y ) {
        const uint8_t *src_row = src_base + static_cast<size_t>( rect.y + y ) *
                                 static_cast<size_t>( scan_surf->pitch ) +
                                 static_cast<size_t>( rect.x ) * 4;
        uint8_t *dst_row = dst_base + static_cast<size_t>( y ) * static_cast<size_t>( out->pitch );
        std::memcpy( dst_row, src_row, row_bytes );
    }
    return out;
}

std::string extract_vpart_semantic_group( std::string_view tile_id )
{
    if( tile_id.rfind( "vp_subtile_", 0 ) == 0 ) {
        tile_id.remove_prefix( 11 );
    } else if( tile_id.rfind( "vp_", 0 ) == 0 ) {
        tile_id.remove_prefix( 3 );
    }
    static constexpr std::array<std::string_view, 30> suffixes = {{
            "_broken", "_open",
            "_horizontal_2", "_vertical_2", "_horizontal", "_vertical",
            "_front_left", "_front_right", "_rear_left", "_rear_right",
            "_nw_edge", "_ne_edge", "_sw_edge", "_se_edge",
            "_t_connection", "_end_piece", "_unconnected",
            "_center", "_corner", "_edge", "_cover", "_cross",
            "_front", "_rear", "_left", "_right",
            "_nw", "_ne", "_sw", "_se"
        }
    };
    bool stripped = true;
    while( stripped ) {
        stripped = false;
        for( const std::string_view suf : suffixes ) {
            if( tile_id.size() > suf.size() &&
                tile_id.substr( tile_id.size() - suf.size() ) == suf ) {
                tile_id.remove_suffix( suf.size() );
                stripped = true;
                break;
            }
        }
    }
    return std::string( tile_id );
}

bool is_floor_or_frame_vpart_group( const std::string_view group )
{
    return group == "frame" || group == "hdframe" || group == "xlframe" ||
           group == "foldframe" || group == "wood_frame" || group == "frame_narrow" ||
           group == "aisle" || group == "trunk_floor" || group == "cargo_space" ||
           group.find( "frame" ) != std::string_view::npos ||
           group.find( "aisle" ) != std::string_view::npos ||
           group.find( "floor" ) != std::string_view::npos;
}

std::optional<RGBColor> sample_surface_backdrop_color( const SDL_Surface *surf )
{
    if( !surf || !surf->pixels || surf->w <= 0 || surf->h <= 0 ) {
        return std::nullopt;
    }
    const SDL_PixelFormatDetails *details = SDL_GetPixelFormatDetails( surf->format );
    if( !details ) {
        return std::nullopt;
    }
    const int pitch_u32 = surf->pitch / 4;
    const auto *pixels = static_cast<const Uint32 *>( surf->pixels );
    uint64_t r_sum = 0, g_sum = 0, b_sum = 0, count = 0;
    uint64_t nd_r = 0, nd_g = 0, nd_b = 0, nd_count = 0;
    for( int y = 0; y < surf->h; ++y ) {
        for( int x = 0; x < surf->w; ++x ) {
            Uint8 r = 0, g = 0, b = 0, a = 0;
            SDL_GetRGBA( pixels[y * pitch_u32 + x], details, nullptr, &r, &g, &b, &a );
            if( a < 128 ) {
                continue;
            }
            r_sum += r;
            g_sum += g;
            b_sum += b;
            ++count;
            if( static_cast<int>( r ) + static_cast<int>( g ) + static_cast<int>( b ) >= 24 ) {
                nd_r += r;
                nd_g += g;
                nd_b += b;
                ++nd_count;
            }
        }
    }
    if( count == 0 ) {
        return std::nullopt;
    }
    const bool use_nd = nd_count * 4 >= count;
    const double denom = static_cast<double>( use_nd ? nd_count : count );
    const auto clamp_u8 = []( const double v ) -> uint8_t {
        return static_cast<uint8_t>( std::clamp( std::lround( v * 0.88 ), 0L, 255L ) );
    };
    return RGBColor{
        clamp_u8( static_cast<double>( use_nd ? nd_r : r_sum ) / denom ),
        clamp_u8( static_cast<double>( use_nd ? nd_g : g_sum ) / denom ),
        clamp_u8( static_cast<double>( use_nd ? nd_b : b_sum ) / denom ),
        255
    };
}

std::unordered_set<size_t> collect_vehicle_sprite_indices(
    const std::unordered_map<std::string, tile_type> &tile_ids, const int total )
{
    std::unordered_set<size_t> indices;
    const auto record_list = [&]( const weighted_int_list<std::vector<int>> &wl ) {
        for( const auto &[sprites, weight] : wl ) {
            ( void )weight;
            for( const int spr : sprites ) {
                if( spr >= 0 && spr < total ) {
                    indices.insert( static_cast<size_t>( spr ) );
                }
            }
        }
    };
    for( const auto &[tile_id, td] : tile_ids ) {
        if( tile_id.rfind( "vp_", 0 ) != 0 ) {
            continue;
        }
        record_list( td.fg );
        record_list( td.bg );
        if( td.mask_fg && *td.mask_fg >= 0 && *td.mask_fg < total ) {
            indices.insert( static_cast<size_t>( *td.mask_fg ) );
        }
    }
    return indices;
}

bool tile_bg_all_parasitic( const weighted_int_list<std::vector<int>> &bg,
                            const std::unordered_set<int> &parasitic )
{
    bool any_bg = false;
    for( const auto &[sprites, weight] : bg ) {
        ( void )weight;
        for( const int spr : sprites ) {
            any_bg = true;
            if( parasitic.count( spr ) == 0 ) {
                return false;
            }
        }
    }
    return any_bg;
}

void detect_parasitic_vehicle_bg(
    tileset &ts, std::unordered_map<std::string, tile_type> &tile_ids )
{
    std::unordered_map<int, std::unordered_set<std::string>> bg_group_usage;
    for( auto &[tile_id, td] : tile_ids ) {
        td.suppress_parasitic_bg = false;
        if( td.spec_version >= 2 || tile_id.rfind( "vp_", 0 ) != 0 ||
            td.fg.empty() || td.bg.empty() ) {
            continue;
        }
        const std::string group = extract_vpart_semantic_group( tile_id );
        for( const auto &[sprites, weight] : td.bg ) {
            ( void )weight;
            for( const int spr : sprites ) {
                if( spr >= 0 ) {
                    bg_group_usage[spr].insert( group );
                }
            }
        }
    }
    std::unordered_set<int> parasitic;
    for( const auto &[spr, groups] : bg_group_usage ) {
        if( groups.size() < 5 ) {
            continue;
        }
        bool full_enough = true;
        if( const texture *tex = ts.get_tile( static_cast<size_t>( spr ) ) ) {
            const auto [tw, th] = tex->dimension();
            const SDL_Rect &opq = tex->get_opaque_rect();
            if( tw > 0 && th > 0 ) {
                full_enough = static_cast<int64_t>( opq.w ) * opq.h * 100 >=
                              static_cast<int64_t>( tw ) * th * 60;
            }
        }
        if( full_enough ) {
            parasitic.insert( spr );
        }
    }
    if( parasitic.empty() ) {
        return;
    }
    size_t suppressed_tiles = 0;
    for( auto &[tile_id, td] : tile_ids ) {
        if( td.spec_version >= 2 || tile_id.rfind( "vp_", 0 ) != 0 ||
            td.fg.empty() || td.bg.empty() ||
            is_floor_or_frame_vpart_group( extract_vpart_semantic_group( tile_id ) ) ) {
            continue;
        }
        if( tile_bg_all_parasitic( td.bg, parasitic ) ) {
            td.suppress_parasitic_bg = true;
            ++suppressed_tiles;
        }
    }
    DebugLog( D_INFO, DC_ALL ) << "legacy_v1_adapter: detected " << parasitic.size()
                               << " parasitic vehicle bg sprites across " << suppressed_tiles
                               << " tiles in tileset=" << ts.get_tileset_id();
}

void sample_vehicle_floor_backdrop( tileset &ts )
{
    static constexpr std::array<const char *, 11> floor_candidates = {{
            "vp_subtile_aisle", "vp_subtile_frame", "vp_aisle",
            "vp_aisle_vertical", "vp_aisle_horizontal", "vp_frame",
            "vp_frame_cover", "vp_frame_horizontal", "vp_frame_vertical",
            "vp_hdframe", "vp_xlframe"
        }
    };
    const auto try_list = [&]( const weighted_int_list<std::vector<int>> &wl ) -> bool {
        for( const auto &[sprites, weight] : wl )
        {
            ( void )weight;
            for( const int spr : sprites ) {
                const SDL_Surface *s =
                spr >= 0 ? ts.get_vehicle_source_surface( static_cast<size_t>( spr ) )
                : nullptr;
                if( const std::optional<RGBColor> col = sample_surface_backdrop_color( s ) ) {
                    ts.set_vehicle_floor_backdrop_color( *col );
                    return true;
                }
            }
        }
        return false;
    };
    for( const char *cand_id : floor_candidates ) {
        const tile_type *tt = ts.find_tile_type( cand_id );
        if( tt != nullptr && ( try_list( tt->fg ) || try_list( tt->bg ) ) ) {
            break;
        }
    }
}

} // namespace

void atlas_replay_quarantine::add( batch &&b )
{
    batches_.push_back( std::move( b ) );
}

void atlas_replay_quarantine::drain_live_renderer()
{
    for( batch &b : batches_ ) {
        b.handles.drain_live_renderer();
    }
    batches_.clear();
}

void atlas_replay_quarantine::abandon_pre_lost_renderer()
{
    for( batch &b : batches_ ) {
        b.handles.abandon();
    }
    batches_.clear();
}

std::shared_ptr<SDL_Texture> tileset_cache::loader::make_gated_atlas_texture(
    SDL_Texture_Ptr tex, atlas_replay_quarantine::gate abandon_gate )
{
    // Allocation can fail on the renderer even for a valid atlas.  Reject the
    // candidate before publishing null handles, including in release builds.
    throwErrorIf( !tex, "Failed to create tileset atlas texture" );
    return make_gated_texture( tex.release(), std::move( abandon_gate ) );
}

void tileset_cache::loader::copy_surface_to_texture( const SDL_Surface_Ptr &surf,
        const point &offset, std::vector<texture> &target,
        const std::vector<sprite_alpha_scan> &opaque_scans,
        const atlas_replay_quarantine::gate &abandon_gate )
{
    cata_assert( surf );
    const rect_range<SDL_Rect> input_range( sprite_width, sprite_height,
                                            point( surf->w / sprite_width,
                                                    surf->h / sprite_height ) );

    const std::shared_ptr<SDL_Texture> texture_ptr =
        make_gated_atlas_texture( CreateTextureFromSurface( renderer, surf ), abandon_gate );
    cata_assert( texture_ptr );
    ++texture_count;
    atlas_payload_bytes += static_cast<uint64_t>( surf->w ) * static_cast<uint64_t>( surf->h ) * 4;

    for( const SDL_Rect rect : input_range ) {
        cata_assert( offset.x % sprite_width == 0 );
        cata_assert( offset.y % sprite_height == 0 );
        const point pos( offset + point( rect.x, rect.y ) );
        cata_assert( pos.x % sprite_width == 0 );
        cata_assert( pos.y % sprite_height == 0 );
        const size_t index = this->offset + ( pos.x / sprite_width ) + ( pos.y / sprite_height ) *
                             ( tile_atlas_width / sprite_width );
        cata_assert( index < target.size() );
        cata_assert( target[index].dimension() == std::make_pair( 0, 0 ) );
        const size_t in_chunk = ( rect.x / sprite_width ) + ( rect.y / sprite_height ) *
                                ( surf->w / sprite_width );
        const sprite_alpha_scan fallback{ { 0, 0, rect.w, rect.h }, nullptr };
        const sprite_alpha_scan &scan = in_chunk < opaque_scans.size()
                                        ? opaque_scans[in_chunk] : fallback;
        target[index] = texture( texture_ptr, rect, scan.bounds, scan.profile );
    }
}

void tileset_cache::loader::create_textures_from_tile_atlas( const SDL_Surface_Ptr &tile_atlas,
        const point &offset, const tile_value_targets &targets,
        const atlas_replay_quarantine::gate &abandon_gate )
{
    cata_assert( tile_atlas );
    cata_assert( targets.normal && targets.shadow && targets.night && targets.overexposed
                 && targets.memory && targets.silhouette );

    SDL_Surface_Ptr scan_surf = create_surface_32( tile_atlas->w, tile_atlas->h );
    throwErrorIf( BlitSurface( tile_atlas, nullptr, scan_surf, nullptr ) != 0,
                  "SDL_BlitSurface failed" );

    const rect_range<SDL_Rect> scan_range( sprite_width, sprite_height,
                                           point( tile_atlas->w / sprite_width,
                                                   tile_atlas->h / sprite_height ) );
    const int chunk_cols = tile_atlas->w / sprite_width;
    std::vector<sprite_alpha_scan> opaque_scans( static_cast<size_t>( chunk_cols ) *
            ( tile_atlas->h / sprite_height ) );
    const int atlas_cols = tile_atlas_width / sprite_width;
    for( const SDL_Rect rect : scan_range ) {
        opaque_scans[( rect.x / sprite_width ) + ( rect.y / sprite_height ) * chunk_cols] =
            compute_alpha_scan( scan_surf, rect );
        if( vehicle_surface_indices_ != nullptr && vehicle_surface_sink_ != nullptr ) {
            const point pos( offset + point( rect.x, rect.y ) );
            const size_t index = this->offset + ( pos.x / sprite_width ) +
                                 ( pos.y / sprite_height ) * atlas_cols;
            if( vehicle_surface_indices_->count( index ) > 0 ) {
                if( SDL_Surface_Ptr copy = copy_sprite_surface_rgba32( scan_surf, rect ) ) {
                    ( *vehicle_surface_sink_ )[index] = std::move( copy );
                }
            }
        }
    }

    using tiles_pixel_color_entry = std::tuple<std::vector<texture>*, std::string, bool>;
    std::array<tiles_pixel_color_entry, 6> tile_values_data = {{
            { std::make_tuple( targets.normal, "color_pixel_none", bake_plan.normal ) },
            { std::make_tuple( targets.shadow, "color_pixel_grayscale", bake_plan.shadow ) },
            { std::make_tuple( targets.night, "color_pixel_nightvision", bake_plan.night ) },
            { std::make_tuple( targets.overexposed, "color_pixel_overexposed", bake_plan.overexposed ) },
            { std::make_tuple( targets.memory, memory_map_mode, bake_plan.memory ) },
            { std::make_tuple( targets.silhouette, "color_pixel_silhouette", bake_plan.silhouette ) }
        }
    };
    for( tiles_pixel_color_entry &entry : tile_values_data ) {
        if( !std::get<2>( entry ) ) {
            continue;
        }
        std::vector<texture> *tile_values = std::get<0>( entry );
        color_pixel_function_pointer color_pixel_function =
            get_color_pixel_function( std::get<1>( entry ) );
        if( !color_pixel_function ) {
            copy_surface_to_texture( scan_surf, offset, *tile_values, opaque_scans, abandon_gate );
        } else {
            copy_surface_to_texture( apply_color_filter( tile_atlas, color_pixel_function ), offset,
                                     *tile_values, opaque_scans, abandon_gate );
        }
    }
}

void tileset_cache::loader::read_image_dimensions( const cata_path &img_path,
        const int kr, const int kg, const int kb )
{
    cata_assert( sprite_width > 0 );
    cata_assert( sprite_height > 0 );
    const SDL_Surface_Ptr tile_atlas = load_image( img_path.get_unrelative_path().u8string().c_str() );
    cata_assert( tile_atlas );
    tile_atlas_width = tile_atlas->w;

    const int expected_tilecount = ( tile_atlas->w / sprite_width ) *
                                   ( tile_atlas->h / sprite_height );

    atlas_replay_descriptor desc;
    desc.image_path_u8 = img_path.get_unrelative_path().u8string();
    desc.color_key_r = kr;
    desc.color_key_g = kg;
    desc.color_key_b = kb;
    desc.sprite_width = sprite_width;
    desc.sprite_height = sprite_height;
    desc.atlas_offset = offset;
    desc.expected_tilecount = expected_tilecount;
    ts.append_atlas_descriptor( std::move( desc ) );

    size = expected_tilecount;
}

atlas_upload_interrupt tileset_cache::loader::upload_atlases( tileset &ts,
        const SDL_Renderer_Ptr &renderer,
        const std::string &memory_map_mode,
        const uint64_t filter_fingerprint,
        const atlas_bake_plan &plan,
        const std::vector<atlas_replay_descriptor> &descriptors,
        const uint64_t renderer_instance_generation,
        const uint64_t gpu_textures_generation,
        const bool pump_events,
        const atlas_upload_poll &poll,
        atlas_replay_quarantine *const quarantine )
{
    const std::chrono::steady_clock::time_point upload_started = std::chrono::steady_clock::now();
    int total = 0;
    for( const atlas_replay_descriptor &d : descriptors ) {
        total += d.expected_tilecount;
    }
    const std::optional<int> highlight_idx = ts.get_default_item_highlight_index();
    const int highlight_extra = highlight_idx ? 1 : 0;

    std::vector<texture> cand_normal( total + highlight_extra );
    std::vector<texture> cand_shadow( plan.shadow ? total : 0 );
    std::vector<texture> cand_night( plan.night ? total : 0 );
    std::vector<texture> cand_overexposed( plan.overexposed ? total : 0 );
    std::vector<texture> cand_memory( plan.memory ? total : 0 );
    std::vector<texture> cand_silhouette( plan.silhouette ? total : 0 );

    const std::unordered_set<size_t> vehicle_sprite_indices =
        collect_vehicle_sprite_indices( ts.tile_ids, total );
    std::unordered_map<size_t, SDL_Surface_Ptr> cand_vehicle_surfaces;
    cand_vehicle_surfaces.reserve( vehicle_sprite_indices.size() );

    gpu_handle_graveyard candidate_graveyard;
    const atlas_replay_quarantine::gate abandon_gate = candidate_graveyard.current_gate();
    bool committed = false;
    on_out_of_scope capture_guard( [&]() {
        if( !committed ) {
            quarantine_atlas_candidates( quarantine, candidate_graveyard,
                                         renderer_instance_generation, cand_normal, cand_shadow,
                                         cand_night, cand_overexposed, cand_memory,
                                         cand_silhouette );
        }
    } );

    loader uploader( ts, renderer, memory_map_mode, filter_fingerprint );
    uploader.bake_plan = plan;
    uploader.vehicle_surface_indices_ = &vehicle_sprite_indices;
    uploader.vehicle_surface_sink_ = &cand_vehicle_surfaces;
    tile_value_targets targets;
    targets.normal = &cand_normal;
    targets.shadow = &cand_shadow;
    targets.night = &cand_night;
    targets.overexposed = &cand_overexposed;
    targets.memory = &cand_memory;
    targets.silhouette = &cand_silhouette;

    for( const atlas_replay_descriptor &desc : descriptors ) {
        if( poll ) {
            const atlas_upload_interrupt interrupt = poll();
            if( interrupt != atlas_upload_interrupt::none ) {
                return interrupt;
            }
        }
        const atlas_upload_interrupt interrupt =
            uploader.upload_one_atlas( desc, targets, pump_events, abandon_gate, poll );
        if( interrupt != atlas_upload_interrupt::none ) {
            return interrupt;
        }
    }

    if( poll ) {
        const atlas_upload_interrupt interrupt = poll();
        if( interrupt != atlas_upload_interrupt::none ) {
            return interrupt;
        }
    }
    if( highlight_idx ) {
        build_default_item_highlight( ts, renderer, [&abandon_gate]( SDL_Texture_Ptr tex ) {
            return make_gated_atlas_texture( std::move( tex ), abandon_gate );
        }, *highlight_idx, cand_normal );
    }
    if( poll ) {
        const atlas_upload_interrupt interrupt = poll();
        if( interrupt != atlas_upload_interrupt::none ) {
            return interrupt;
        }
    }

    ts.tile_values = std::move( cand_normal );
    ts.shadow_tile_values = std::move( cand_shadow );
    ts.night_tile_values = std::move( cand_night );
    ts.overexposed_tile_values = std::move( cand_overexposed );
    ts.memory_tile_values = std::move( cand_memory );
    ts.silhouette_tile_values = std::move( cand_silhouette );
    ts.clear_tinted_tiles();
    ts.clear_vehicle_caches();
    for( auto &[idx, surf] : cand_vehicle_surfaces ) {
        ts.cache_vehicle_source_surface( idx, std::move( surf ) );
    }
    detect_parasitic_vehicle_bg( ts, ts.tile_ids );
    sample_vehicle_floor_backdrop( ts );

    ts.set_upload_generations( renderer_instance_generation, gpu_textures_generation );
    ts.set_memory_map_mode_at_upload( memory_map_mode );
    ts.set_bake_plan_at_upload( plan );
    ts.set_filter_fingerprint_at_upload( filter_fingerprint );
    const int64_t elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - upload_started ).count();
    const SDLVersionInfo sdl_version = GetLinkedSDLVersion();
    DebugLog( D_INFO, DC_ALL ) << "atlas upload: tileset=" << ts.get_tileset_id()
                               << " renderer=" << GetRendererName( renderer )
                               << " gpu_backend=" << GetGPUBackendName( renderer )
                               << " sdl=" << sdl_version.major << "." << sdl_version.minor
                               << "." << sdl_version.patch
                               << " textures=" << uploader.texture_count
                               << " atlas_payload_bytes=" << uploader.atlas_payload_bytes
                               << " baked=" << bake_plan_summary( plan )
                               << " mode=" << memory_map_mode
                               << " gen=" << renderer_instance_generation << "/"
                               << gpu_textures_generation
                               << " ms=" << elapsed_ms;
    committed = true;
    return atlas_upload_interrupt::none;
}

atlas_upload_interrupt tileset_cache::loader::upload_one_atlas( const atlas_replay_descriptor &desc,
        const tile_value_targets &targets, const bool pump_events,
        const atlas_replay_quarantine::gate &abandon_gate, const atlas_upload_poll &poll )
{
    cata_assert( desc.sprite_width > 0 );
    cata_assert( desc.sprite_height > 0 );

    SDL_Surface_Ptr tile_atlas = load_image( desc.image_path_u8.c_str() );
    cata_assert( tile_atlas );

    if( desc.color_key_r >= 0 && desc.color_key_r <= 255
        && desc.color_key_g >= 0 && desc.color_key_g <= 255
        && desc.color_key_b >= 0 && desc.color_key_b <= 255 ) {
        const Uint32 key = MapRGB( tile_atlas, 0, 0, 0 );
        throwErrorIf( SetColorKey( tile_atlas, 1, key ) != 0,
                      "SDL_SetColorKey failed" );
        throwErrorIf( SetSurfaceRLE( tile_atlas, 1 ), "SDL_SetSurfaceRLE failed" );
    }

    int max_tex_w = 0;
    int max_tex_h = 0;
    throwErrorIf( !GetRendererMaxTextureSize( renderer, &max_tex_w, &max_tex_h ),
                  "GetRendererMaxTextureSize failed" );
    if( IsRendererSoftware( renderer ) ) {
        max_tex_w = desc.sprite_width;
        max_tex_h = desc.sprite_height;
    }

    const int min_tile_xcount = 128;
    const int min_tile_ycount = min_tile_xcount * 2;
    if( max_tex_w == 0 ) {
        max_tex_w = desc.sprite_width * min_tile_xcount;
        DebugLog( D_INFO, DC_ALL ) << "Renderer max_texture_width was 0. Changed to " << max_tex_w;
    } else {
        throwErrorIf( max_tex_w < desc.sprite_width,
                      "Maximal texture width is smaller than tile width" );
    }
    if( max_tex_h == 0 ) {
        max_tex_h = desc.sprite_height * min_tile_ycount;
        DebugLog( D_INFO, DC_ALL ) << "Renderer max_texture_height was 0. Changed to " << max_tex_h;
    } else {
        throwErrorIf( max_tex_h < desc.sprite_height,
                      "Maximal texture height is smaller than tile height" );
    }

    const int max_tile_xcount = max_tex_w / desc.sprite_width;
    const int max_tile_ycount = max_tex_h / desc.sprite_height;
    const rect_range<SDL_Rect> output_range(
        max_tile_xcount * desc.sprite_width,
        max_tile_ycount * desc.sprite_height,
        point( divide_round_up( tile_atlas->w, max_tex_w ),
               divide_round_up( tile_atlas->h, max_tex_h ) ) );

    sprite_width = desc.sprite_width;
    sprite_height = desc.sprite_height;
    offset = desc.atlas_offset;
    tile_atlas_width = tile_atlas->w;

    for( const SDL_Rect sub_rect : output_range ) {
        if( poll ) {
            const atlas_upload_interrupt interrupt = poll();
            if( interrupt != atlas_upload_interrupt::none ) {
                return interrupt;
            }
        }
        cata_assert( sub_rect.x % desc.sprite_width == 0 );
        cata_assert( sub_rect.y % desc.sprite_height == 0 );
        cata_assert( sub_rect.w % desc.sprite_width == 0 );
        cata_assert( sub_rect.h % desc.sprite_height == 0 );
        SDL_Surface_Ptr smaller_surf;

        if( !is_contained( SDL_Rect{ 0, 0, tile_atlas->w, tile_atlas->h }, sub_rect ) ) {
            const int w = std::min( tile_atlas->w - sub_rect.x, sub_rect.w );
            const int h = std::min( tile_atlas->h - sub_rect.y, sub_rect.h );
            smaller_surf = ::create_surface_32( w, h );
            cata_assert( smaller_surf );
            const SDL_Rect inp{ sub_rect.x, sub_rect.y, w, h };
            throwErrorIf( BlitSurface( tile_atlas, &inp, smaller_surf,
                                       nullptr ) != 0, "SDL_BlitSurface failed" );
        }
        const SDL_Surface_Ptr &surf_to_use = smaller_surf ? smaller_surf : tile_atlas;
        cata_assert( surf_to_use );

        create_textures_from_tile_atlas( surf_to_use, point( sub_rect.x, sub_rect.y ), targets,
                                         abandon_gate );
        if( pump_events ) {
            inp_mngr.pump_events();
        }
    }
    return atlas_upload_interrupt::none;
}

#endif // defined(TILES)
