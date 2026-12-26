#if defined(TILES)

// Ported from Cataclysm-BN PR #7929 by AzmodiusX (Jarreth Weiler).
// Commit range: 9fbc54523b6318cf485cee9123a7f319cae4801c..3fb764cee73080a1ddde054400d3eaa69856532c
// Adapted for CCB's SDL3 renderer and decoupled character_state_snapshot.
// License: CC-BY-SA-3.0

#include "legacy_frontends/sdl/cata_tiles_state_modifiers.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/creatures/creature_render_view.h"
#include "legacy_frontends/sdl/sdl_utils.h"

namespace
{

struct surface_lock_guard {
    const SDL_Surface_Ptr &surf;
    bool locked = false;

    explicit surface_lock_guard( const SDL_Surface_Ptr &s ) : surf( s ) {
        if( surf && SDL_MUSTLOCK( surf.get() ) ) {
            locked = ( LockSurface( surf ) == 0 );
        }
    }
    ~surface_lock_guard() {
        if( locked && surf ) {
            UnlockSurface( surf );
        }
    }
    surface_lock_guard( const surface_lock_guard & ) = delete;
    surface_lock_guard &operator=( const surface_lock_guard & ) = delete;
};

struct uv_pixel {
    Uint8 r = 0;
    Uint8 g = 0;
    Uint8 a = 0;
};

inline void hash_combine_size( size_t &seed, const size_t val ) noexcept
{
    seed ^= val + 0x9e3779b97f4a7c15ULL + ( seed << 6 ) + ( seed >> 2 );
}

bool matches_overlay_prefix_list( const std::string &overlay_id,
                                  const std::vector<std::string> &prefixes )
{
    for( const std::string &prefix : prefixes ) {
        if( overlay_id.compare( 0, prefix.size(), prefix ) == 0 ) {
            return true;
        }
    }
    return false;
}

std::pair<int, int> sample_uv_source_coords( const Uint8 uv_r, const Uint8 uv_g,
        const int uv_w, const int uv_h, const point &uv_offset,
        const bool offset_mode, const int sprite_local_x, const int sprite_local_y,
        const point &sprite_offset )
{
    if( offset_mode ) {
        return {
            sprite_local_x + ( static_cast<int>( uv_r ) - 127 ),
            sprite_local_y + ( static_cast<int>( uv_g ) - 127 )
        };
    }
    const int uv_target_x = uv_w > 1 ? ( uv_r * ( uv_w - 1 ) + 127 ) / 255 : 0;
    const int uv_target_y = uv_h > 1 ? ( ( 255 - uv_g ) * ( uv_h - 1 ) + 127 ) / 255 : 0;
    const int target_rel_x = uv_offset.x + uv_target_x;
    const int target_rel_y = uv_offset.y + uv_target_y;
    return { target_rel_x - sprite_offset.x, target_rel_y - sprite_offset.y };
}

uv_pixel combine_uv_pixel( const SDL_Surface *composite, const SDL_Surface *modifier,
                           const bool offset_mode, const int comp_x, const int comp_y,
                           const int mod_x, const int mod_y, const int dst_x, const int dst_y )
{
    Uint8 mod_r = 0;
    Uint8 mod_g = 0;
    Uint8 mod_b = 0;
    Uint8 mod_a = 0;
    get_pixel_rgba( modifier, mod_x, mod_y, mod_r, mod_g, mod_b, mod_a );
    if( mod_a == 0 ) {
        return uv_pixel{ 0, 0, 0 };
    }
    if( offset_mode ) {
        Uint8 comp_r = 0;
        Uint8 comp_g = 0;
        Uint8 comp_b = 0;
        Uint8 comp_a = 0;
        get_pixel_rgba( composite, comp_x, comp_y, comp_r, comp_g, comp_b, comp_a );
        const int new_r = static_cast<int>( comp_r ) + ( static_cast<int>( mod_r ) - 127 );
        const int new_g = static_cast<int>( comp_g ) + ( static_cast<int>( mod_g ) - 127 );
        return uv_pixel{
            static_cast<Uint8>( std::clamp( new_r, 0, 255 ) ),
            static_cast<Uint8>( std::clamp( new_g, 0, 255 ) ),
            255
        };
    }
    const int sx_in_mod = modifier->w > 1 ? ( mod_r * ( modifier->w - 1 ) + 127 ) / 255 : 0;
    const int sy_in_mod = modifier->h > 1 ? ( ( 255 - mod_g ) * ( modifier->h - 1 ) + 127 ) / 255 : 0;
    const int sample_x = std::clamp( dst_x + sx_in_mod, 0, composite->w - 1 );
    const int sample_y = std::clamp( dst_y + sy_in_mod, 0, composite->h - 1 );
    Uint8 sr = 0;
    Uint8 sg = 0;
    Uint8 sb = 0;
    Uint8 sa = 0;
    get_pixel_rgba( composite, sample_x, sample_y, sr, sg, sb, sa );
    return uv_pixel{ sr, sg, 255 };
}

const state_modifier_tile *find_active_tile_for_group(
    const state_modifier_group &group,
    const character_state_snapshot &snap,
    const std::unordered_map<int, SDL_Surface_Ptr> &modifier_surfaces,
    const SDL_Surface_Ptr **out_surface )
{
    const std::optional<std::string> state = get_character_state_for_group( snap, group.group_id );
    if( !state ) {
        return nullptr;
    }
    const auto it = group.tiles.find( *state );
    if( it == group.tiles.end() || !it->second.fg_sprite ) {
        return nullptr;
    }
    const auto surf_it = modifier_surfaces.find( *it->second.fg_sprite );
    if( surf_it == modifier_surfaces.end() || !surf_it->second ) {
        return nullptr;
    }
    if( out_surface != nullptr ) {
        *out_surface = &surf_it->second;
    }
    return &it->second;
}

bool any_group_enabled( const size_t count, const std::vector<bool> &filter )
{
    if( filter.empty() ) {
        return count > 0;
    }
    const size_t limit = std::min( count, filter.size() );
    for( size_t i = 0; i < limit; ++i ) {
        if( filter[i] ) {
            return true;
        }
    }
    return false;
}

void copy_unwarped_outside_pixels( const SDL_Surface_Ptr &dst, const SDL_Surface_Ptr &src,
                                   const active_uv_warp &warp, const point &sprite_offset,
                                   const point &output_offset )
{
    const SDL_Surface *uv_mod = warp.surface->get();
    for( int y = 0; y < src->h; ++y ) {
        const int uv_check_y = y + sprite_offset.y - warp.offset.y;
        const int dst_y = y - output_offset.y;
        if( dst_y < 0 || dst_y >= dst->h ) {
            continue;
        }
        for( int x = 0; x < src->w; ++x ) {
            const int uv_check_x = x + sprite_offset.x - warp.offset.x;
            const bool in_uv = uv_check_x >= 0 && uv_check_x < uv_mod->w &&
                               uv_check_y >= 0 && uv_check_y < uv_mod->h;
            const int dst_x = x - output_offset.x;
            if( in_uv || dst_x < 0 || dst_x >= dst->w ) {
                continue;
            }
            Uint8 sr = 0;
            Uint8 sg = 0;
            Uint8 sb = 0;
            Uint8 sa = 0;
            get_pixel_rgba( src.get(), x, y, sr, sg, sb, sa );
            set_pixel_rgba( dst.get(), dst_x, dst_y, sr, sg, sb, sa );
        }
    }
}

void compute_composite_bounds( const character_state_snapshot &snap,
                               const std::vector<state_modifier_group> &groups,
                               const std::unordered_map<int, SDL_Surface_Ptr> &modifier_surfaces,
                               const std::vector<bool> &group_filter,
                               int &min_x, int &min_y, int &max_x, int &max_y )
{
    const bool use_filter = !group_filter.empty();
    for( size_t i = 0; i < groups.size(); ++i ) {
        if( use_filter && ( i >= group_filter.size() || !group_filter[i] ) ) {
            continue;
        }
        const SDL_Surface_Ptr *mod_surf = nullptr;
        const state_modifier_tile *tile = find_active_tile_for_group(
                                              groups[i], snap, modifier_surfaces, &mod_surf );
        if( tile == nullptr || mod_surf == nullptr ) {
            continue;
        }
        min_x = std::min( min_x, tile->offset.x );
        min_y = std::min( min_y, tile->offset.y );
        max_x = std::max( max_x, tile->offset.x + ( *mod_surf )->w );
        max_y = std::max( max_y, tile->offset.y + ( *mod_surf )->h );
    }
}

} // namespace

size_t warped_tile_key_hash::operator()( const warped_tile_key &k ) const noexcept
{
    size_t seed = 0;
    hash_combine_size( seed, static_cast<size_t>( k.source ) );
    hash_combine_size( seed, k.warp_hash );
    hash_combine_size( seed, static_cast<size_t>( k.sprite_offset_x ) );
    hash_combine_size( seed, static_cast<size_t>( k.sprite_offset_y ) );
    return seed;
}

std::optional<std::string> get_character_state_for_group(
    const character_state_snapshot &snap,
    const std::string &group_id )
{
    if( group_id == "movement_mode" ) {
        return snap.movement_mode;
    }
    if( group_id == "downed" ) {
        return snap.downed ? "downed" : "normal";
    }
    if( group_id == "lying_down" ) {
        return snap.lying_down ? "lying" : "normal";
    }
    if( group_id == "activity" ) {
        return snap.activity;
    }
    if( group_id == "body_size" ) {
        return snap.body_size;
    }
    return std::nullopt;
}

std::vector<std::string> get_supported_modifier_groups()
{
    return { "movement_mode", "downed", "lying_down", "activity", "body_size" };
}

bool group_applies_to_overlay( const state_modifier_group &group,
                               const std::string &overlay_id,
                               const std::vector<std::string> &global_whitelist,
                               const std::vector<std::string> &global_blacklist )
{
    const bool group_has_filters = !group.whitelist.empty() || !group.blacklist.empty();
    const std::vector<std::string> &whitelist = group_has_filters ? group.whitelist : global_whitelist;
    const std::vector<std::string> &blacklist = group_has_filters ? group.blacklist : global_blacklist;

    if( matches_overlay_prefix_list( overlay_id, blacklist ) ) {
        return false;
    }
    if( !whitelist.empty() ) {
        return matches_overlay_prefix_list( overlay_id, whitelist );
    }
    return true;
}

std::string build_modifier_state_cache_key(
    const character_state_snapshot &snap,
    const std::vector<state_modifier_group> &groups,
    const std::vector<bool> &signature )
{
    std::string key;
    for( size_t i = 0; i < groups.size() && i < signature.size(); ++i ) {
        if( !signature[i] ) {
            continue;
        }
        const std::optional<std::string> state = get_character_state_for_group( snap, groups[i].group_id );
        key += std::to_string( i );
        key.push_back( '=' );
        key += state ? *state : "";
        key.push_back( ';' );
    }
    return key;
}

SDL_Surface_Ptr create_identity_uv_surface( const int width, const int height,
        const bool offset_mode )
{
    if( width <= 0 || height <= 0 ) {
        return nullptr;
    }
    SDL_Surface_Ptr surf = create_surface_32( width, height );
    if( !surf ) {
        return nullptr;
    }
    surface_lock_guard lock( surf );
    for( int y = 0; y < height; ++y ) {
        for( int x = 0; x < width; ++x ) {
            const Uint8 r = offset_mode ? 127
                            : static_cast<Uint8>( width > 1 ? ( x * 255 ) / ( width - 1 ) : 0 );
            const Uint8 g = offset_mode ? 127
                            : static_cast<Uint8>( height > 1 ? 255 - ( y * 255 ) / ( height - 1 ) : 0 );
            set_pixel_rgba( surf.get(), x, y, r, g, 0, 255 );
        }
    }
    return surf;
}

void chain_uv_modifier_at( const SDL_Surface_Ptr &composite, const SDL_Surface_Ptr &modifier,
                           const bool offset_mode, const int dst_x, const int dst_y )
{
    if( !composite || !modifier ) {
        return;
    }
    const int start_x = std::max( 0, dst_x );
    const int start_y = std::max( 0, dst_y );
    const int end_x = std::min( composite->w, dst_x + modifier->w );
    const int end_y = std::min( composite->h, dst_y + modifier->h );
    if( start_x >= end_x || start_y >= end_y ) {
        return;
    }
    const int overlap_w = end_x - start_x;
    const int overlap_h = end_y - start_y;
    std::vector<uv_pixel> temp_pixels( static_cast<size_t>( overlap_w ) * overlap_h );

    surface_lock_guard comp_lock( composite );
    surface_lock_guard mod_lock( modifier );
    for( int y = 0; y < overlap_h; ++y ) {
        const int comp_y = start_y + y;
        for( int x = 0; x < overlap_w; ++x ) {
            const int comp_x = start_x + x;
            temp_pixels[static_cast<size_t>( y ) * overlap_w + x] = combine_uv_pixel(
                        composite.get(), modifier.get(), offset_mode,
                        comp_x, comp_y, comp_x - dst_x, comp_y - dst_y, dst_x, dst_y );
        }
    }
    for( int y = 0; y < overlap_h; ++y ) {
        for( int x = 0; x < overlap_w; ++x ) {
            const uv_pixel &p = temp_pixels[static_cast<size_t>( y ) * overlap_w + x];
            set_pixel_rgba( composite.get(), start_x + x, start_y + y, p.r, p.g, 0, p.a );
        }
    }
}

void compute_uv_output_bounds( const int spr_w, const int spr_h, const active_uv_warp &warp,
                               const point &sprite_offset, int &out_w, int &out_h,
                               point &warp_output_offset )
{
    out_w = spr_w;
    out_h = spr_h;
    warp_output_offset = point::zero;
    if( warp.surface == nullptr || !*warp.surface ) {
        return;
    }
    const SDL_Surface *uv_surf = warp.surface->get();
    int min_x = 0;
    int min_y = 0;
    int max_x = spr_w;
    int max_y = spr_h;

    surface_lock_guard lock( *warp.surface );
    for( int uv_y = 0; uv_y < uv_surf->h; ++uv_y ) {
        const int sprite_local_y = warp.offset.y + uv_y - sprite_offset.y;
        for( int uv_x = 0; uv_x < uv_surf->w; ++uv_x ) {
            Uint8 uv_r = 0;
            Uint8 uv_g = 0;
            Uint8 uv_b = 0;
            Uint8 uv_a = 0;
            get_pixel_rgba( uv_surf, uv_x, uv_y, uv_r, uv_g, uv_b, uv_a );
            if( uv_a == 0 ) {
                continue;
            }
            const int sprite_local_x = warp.offset.x + uv_x - sprite_offset.x;
            const auto [src_x, src_y] = sample_uv_source_coords(
                                            uv_r, uv_g, uv_surf->w, uv_surf->h, warp.offset,
                                            warp.offset_mode, sprite_local_x, sprite_local_y,
                                            sprite_offset );
            if( src_x >= 0 && src_x < spr_w && src_y >= 0 && src_y < spr_h ) {
                min_x = std::min( min_x, sprite_local_x );
                min_y = std::min( min_y, sprite_local_y );
                max_x = std::max( max_x, sprite_local_x + 1 );
                max_y = std::max( max_y, sprite_local_y + 1 );
            }
        }
    }
    out_w = max_x - min_x;
    out_h = max_y - min_y;
    warp_output_offset = point( min_x, min_y );
}

void apply_uv_remap( const SDL_Surface_Ptr &dst, const SDL_Surface_Ptr &src,
                     const active_uv_warp &warp, const point &sprite_offset,
                     const point &output_offset )
{
    if( !dst || !src || warp.surface == nullptr || !*warp.surface ) {
        return;
    }
    const SDL_Surface *uv_mod = warp.surface->get();
    surface_lock_guard dst_lock( dst );
    surface_lock_guard src_lock( src );
    surface_lock_guard uv_lock( *warp.surface );

    for( int y = 0; y < dst->h; ++y ) {
        for( int x = 0; x < dst->w; ++x ) {
            set_pixel_rgba( dst.get(), x, y, 0, 0, 0, 0 );
        }
    }
    for( int uv_y = 0; uv_y < uv_mod->h; ++uv_y ) {
        const int sprite_local_y = warp.offset.y + uv_y - sprite_offset.y;
        const int dst_y = sprite_local_y - output_offset.y;
        if( dst_y < 0 || dst_y >= dst->h ) {
            continue;
        }
        for( int uv_x = 0; uv_x < uv_mod->w; ++uv_x ) {
            const int sprite_local_x = warp.offset.x + uv_x - sprite_offset.x;
            const int dst_x = sprite_local_x - output_offset.x;
            if( dst_x < 0 || dst_x >= dst->w ) {
                continue;
            }
            Uint8 uv_r = 0;
            Uint8 uv_g = 0;
            Uint8 uv_b = 0;
            Uint8 uv_a = 0;
            get_pixel_rgba( uv_mod, uv_x, uv_y, uv_r, uv_g, uv_b, uv_a );
            if( uv_a == 0 ) {
                continue;
            }
            const auto [src_x, src_y] = sample_uv_source_coords(
                                            uv_r, uv_g, uv_mod->w, uv_mod->h, warp.offset,
                                            warp.offset_mode, sprite_local_x, sprite_local_y,
                                            sprite_offset );
            if( src_x < 0 || src_x >= src->w || src_y < 0 || src_y >= src->h ) {
                continue;
            }
            Uint8 sr = 0;
            Uint8 sg = 0;
            Uint8 sb = 0;
            Uint8 sa = 0;
            get_pixel_rgba( src.get(), src_x, src_y, sr, sg, sb, sa );
            set_pixel_rgba( dst.get(), dst_x, dst_y, sr, sg, sb, sa );
        }
    }
    copy_unwarped_outside_pixels( dst, src, warp, sprite_offset, output_offset );
}

size_t compute_warp_surface_hash( const SDL_Surface_Ptr &surface,
                                  const point &offset, const bool offset_mode )
{
    if( !surface ) {
        return TILESET_NO_WARP;
    }
    size_t seed = 1469598103934665603ULL;
    hash_combine_size( seed, static_cast<size_t>( surface->w ) );
    hash_combine_size( seed, static_cast<size_t>( surface->h ) );
    hash_combine_size( seed, static_cast<size_t>( offset.x ) );
    hash_combine_size( seed, static_cast<size_t>( offset.y ) );
    hash_combine_size( seed, offset_mode ? 1U : 0U );

    surface_lock_guard lock( surface );
    const Uint8 *pixels = static_cast<const Uint8 *>( surface->pixels );
    const size_t row_bytes = static_cast<size_t>( surface->w ) * 4;
    for( int y = 0; y < surface->h; ++y ) {
        const Uint8 *row = pixels + static_cast<size_t>( y ) * surface->pitch;
        for( size_t i = 0; i < row_bytes; ++i ) {
            seed ^= static_cast<size_t>( row[i] );
            seed *= 1099511628211ULL;
        }
    }
    return seed == TILESET_NO_WARP ? 1 : seed;
}

warp_surface_entry build_composite_uv_modifier(
    const character_state_snapshot &snap,
    const std::vector<state_modifier_group> &groups,
    const std::unordered_map<int, SDL_Surface_Ptr> &modifier_surfaces,
    const int width, const int height,
    const std::vector<bool> &group_filter )
{
    warp_surface_entry result;
    if( groups.empty() || !any_group_enabled( groups.size(), group_filter ) ) {
        return result;
    }
    int min_x = 0;
    int min_y = 0;
    int max_x = width;
    int max_y = height;
    compute_composite_bounds( snap, groups, modifier_surfaces, group_filter,
                              min_x, min_y, max_x, max_y );

    const int comp_w = max_x - min_x;
    const int comp_h = max_y - min_y;
    const point comp_offset( min_x, min_y );
    const bool use_filter = !group_filter.empty();

    for( size_t i = 0; i < groups.size(); ++i ) {
        if( use_filter && ( i >= group_filter.size() || !group_filter[i] ) ) {
            continue;
        }
        const state_modifier_group &group = groups[i];
        const SDL_Surface_Ptr *mod_surf = nullptr;
        const state_modifier_tile *tile = find_active_tile_for_group(
                                              group, snap, modifier_surfaces, &mod_surf );
        if( tile == nullptr || mod_surf == nullptr ) {
            continue;
        }
        if( !result.surface ) {
            result.offset_mode = group.use_offset_mode;
            result.surface = create_identity_uv_surface( comp_w, comp_h, result.offset_mode );
            if( !result.surface ) {
                return warp_surface_entry{};
            }
        }
        chain_uv_modifier_at( result.surface, *mod_surf, result.offset_mode,
                              tile->offset.x - comp_offset.x, tile->offset.y - comp_offset.y );
        if( group.override_lower ) {
            break;
        }
    }
    if( result.surface ) {
        result.offset = comp_offset;
        result.hash = compute_warp_surface_hash( result.surface, result.offset,
                      result.offset_mode );
    }
    return result;
}

SDL_Surface_Ptr extract_modifier_sprite_surface(
    const SDL_Surface_Ptr &sheet, const int sprite_index,
    const int sprite_width, const int sprite_height )
{
    if( !sheet || sprite_width <= 0 || sprite_height <= 0 || sprite_index < 0 ) {
        return nullptr;
    }
    const int cols = sheet->w / sprite_width;
    if( cols <= 0 ) {
        return nullptr;
    }
    const int src_x = ( sprite_index % cols ) * sprite_width;
    const int src_y = ( sprite_index / cols ) * sprite_height;
    if( src_x + sprite_width > sheet->w || src_y + sprite_height > sheet->h ) {
        return nullptr;
    }
    SDL_Surface_Ptr extracted = create_surface_32( sprite_width, sprite_height );
    if( !extracted ) {
        return nullptr;
    }
    SetSurfaceBlendMode( sheet, SDL_BLENDMODE_NONE );
    SetSurfaceBlendMode( extracted, SDL_BLENDMODE_NONE );
    const SDL_Rect src_rect{ src_x, src_y, sprite_width, sprite_height };
    SDL_Rect dst_rect{ 0, 0, sprite_width, sprite_height };
    if( BlitSurface( sheet, &src_rect, extracted, &dst_rect ) != 0 ) {
        return nullptr;
    }
    return extracted;
}

#endif // TILES
