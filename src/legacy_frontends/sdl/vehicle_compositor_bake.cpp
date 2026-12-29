#if defined(TILES)

#include "legacy_frontends/sdl/vehicle_compositor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/enums.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/veh_type.h"
#include "legacy_frontends/sdl/cata_tiles_tileset.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdltiles.h"

namespace
{

namespace rp = ccb::domains::vehicles::render_plan;

int wrap_dir4( const int d ) noexcept
{
    const int r = d % 4;
    return r < 0 ? r + 4 : r;
}

// Straight-alpha source over premultiplied RGBA target.
SDL_BlendMode premul_bake_blend() noexcept
{
    return SDL_ComposeCustomBlendMode(
               SDL_BLENDFACTOR_SRC_ALPHA, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
               SDL_BLENDOPERATION_ADD,
               SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
               SDL_BLENDOPERATION_ADD );
}

// Saves/restores renderer draw state across offscreen target binds (must outlive target_scope).
class scoped_renderer_draw_state
{
    public:
        explicit scoped_renderer_draw_state( const SDL_Renderer_Ptr &renderer )
            : renderer_( renderer ) {
            if( renderer_ ) {
                GetRenderDrawBlendMode( renderer_, blend_ );
                SDL_GetRenderDrawColor(
                    renderer_.get(), &rgba_[0], &rgba_[1], &rgba_[2], &rgba_[3] );
                clip_enabled_ = SDL_RenderClipEnabled( renderer_.get() );
                if( clip_enabled_ ) {
                    RenderGetClipRect( renderer_, &clip_ );
                }
            }
        }
        ~scoped_renderer_draw_state() {
            if( renderer_ && !renderer_boundary_recovery_pending() &&
                !display_buffer_scope_recovery_pending() ) {
                SetRenderDrawBlendMode( renderer_, blend_ );
                SetRenderDrawColor( renderer_, rgba_[0], rgba_[1], rgba_[2], rgba_[3] );
                RenderSetClipRect( renderer_, clip_enabled_ ? &clip_ : nullptr );
            }
        }
    private:
        const SDL_Renderer_Ptr &renderer_;
        SDL_BlendMode blend_ = SDL_BLENDMODE_NONE;
        std::array<Uint8, 4> rgba_{};
        bool clip_enabled_ = false;
        SDL_Rect clip_{};
};

template<typename PredFn>
std::optional<std::string> find_vpart_prefixed_match(
    const std::string &id_str, const std::string &variant, PredFn pred )
{
    for( const char *prefix : { "vp_subtile_", "vp_" } ) {
        std::string chunk = variant;
        const std::string base = prefix + id_str;
        while( !chunk.empty() ) {
            std::string id = base + "_" + chunk;
            if( pred( id ) ) {
                return id;
            }
            const std::size_t underscore = chunk.rfind( '_' );
            if( underscore == std::string::npos ) {
                break;
            }
            chunk.erase( underscore );
        }
        if( pred( base ) ) {
            return base;
        }
    }
    return std::nullopt;
}

const tile_type *find_vpart_prefixed_tile(
    const tileset &ts, const std::string &id_str,
    const std::string &variant, std::string *out_id = nullptr )
{
    const tile_type *found = nullptr;
    const auto matched = find_vpart_prefixed_match(
    id_str, variant, [&]( const std::string & id ) {
        found = ts.find_tile_type( id );
        return found != nullptr;
    } );
    if( matched && out_id != nullptr ) {
        *out_id = *matched;
    }
    return found;
}

std::optional<std::string> find_vpart_prefixed_subtile(
    const tileset &ts, const std::string &id_str,
    const std::string &variant, const std::string &subtile_name )
{
    return find_vpart_prefixed_match( id_str, variant, [&]( const std::string & id ) {
        const tile_type *tt = ts.find_tile_type( id );
        return tt != nullptr &&
               std::find( tt->available_subtiles.begin(), tt->available_subtiles.end(),
                          subtile_name ) != tt->available_subtiles.end();
    } );
}
struct resolved_vpart_tile {
    const tile_type *tile = nullptr;
    double extra_rot_deg = 0.0;
};
struct roof_autotile_entry {
    const char *subtile;
    int rot4;
};
// Maps 4-bit cardinal neighbor mask (bit0=F, bit1=R, bit2=B, bit3=L) to subtile & rot4.
roof_autotile_entry decode_roof_autotile( const std::uint8_t mask )
{
    static constexpr std::array<roof_autotile_entry, 16> table = {{
            { "unconnected", 0 }, { "end_piece", 2 }, { "end_piece", 3 }, { "corner", 3 },
            { "end_piece", 0 }, { "edge", 0 }, { "corner", 0 }, { "t_connection", 3 },
            { "end_piece", 1 }, { "corner", 2 }, { "edge", 1 }, { "t_connection", 2 },
            { "corner", 1 }, { "t_connection", 1 }, { "t_connection", 0 }, { "center", 0 }
        }
    };
    return table[mask & 0x0Fu];
}
template<typename Fn>
void walk_vpart_looks_like( const vpart_id &start_id, Fn &&fn )
{
    std::set<vpart_id> seen;
    for( vpart_id id = start_id; id.is_valid(); id = vpart_id( id->looks_like ) ) {
        if( fn( id ) || !seen.insert( id ).second ) {
            break;
        }
    }
}
resolved_vpart_tile resolve_state_override_tile(
    const tileset &ts, const rp::render_part_item &item )
{
    const std::string state = item.subtile_state == open_ ? "open" : "broken";
    std::optional<std::string> parent;
    walk_vpart_looks_like( item.id, [&]( const vpart_id & id ) {
        parent = find_vpart_prefixed_subtile( ts, id.str(), item.variant, state );
        return parent.has_value();
    } );
    if( !parent ) {
        return {};
    }
    const tile_type *child = ts.find_tile_type( *parent + "_" + state );
    return { child != nullptr ? child : ts.find_tile_type( *parent ), 0.0 };
}
resolved_vpart_tile resolve_part_tile_type( const tileset &ts, const rp::render_part_item &item )
{
    if( !item.id.is_valid() || ( item.id.obj().has_flag( VPFLAG_SHELL ) &&
                                 find_vpart_prefixed_tile( ts, item.id.str(), item.variant ) ==
                                 nullptr ) ) {
        return {};
    }
    if( item.subtile_state == open_ || item.subtile_state == broken ) {
        const resolved_vpart_tile st = resolve_state_override_tile( ts, item );
        if( st.tile != nullptr || item.subtile_state == open_ ) {
            return st;
        }
    }
    const tile_type *base_tt = nullptr;
    std::string base_id;
    walk_vpart_looks_like( item.id, [&]( const vpart_id & id ) {
        base_tt = find_vpart_prefixed_tile( ts, id.str(), item.variant, &base_id );
        return base_tt != nullptr;
    } );
    if( base_tt == nullptr ) {
        return {};
    }
    if( item.layer == rp::render_layer::roof_deck && base_tt->multitile &&
        item.subtile_state == 0 && !base_id.empty() ) {
        const roof_autotile_entry ae = decode_roof_autotile( item.roof_neighbor_mask );
        const auto &avail = base_tt->available_subtiles;
        if( ae.subtile != nullptr &&
            std::find( avail.begin(), avail.end(), ae.subtile ) != avail.end() ) {
            if( const tile_type *child = ts.find_tile_type( base_id + "_" + ae.subtile ) ) {
                return { child, static_cast<double>( ae.rot4 ) * 90.0 };
            }
        }
    }
    return { base_tt, 0.0 };
}

bool tile_requires_v1_dir4( const tile_type &tt )
{
    if( tt.spec_version >= 2 ) {
        return false;
    }
    const std::vector<int> *fg_list = tt.fg.pick( 0 );
    return !tt.rotates || ( fg_list != nullptr && fg_list->size() >= 2 );
}
struct baked_draw_cmd {
    const texture *tex = nullptr;
    SDL_FRect src_rect{};
    SDL_FRect dst_rect{};
    double angle_deg = 0.0;
};
struct bake_canvas_layout {
    int grid_scale = 8;
    int origin_mount_x = 0;
    int origin_mount_y = 0;
    int canvas_w = 0;
    int canvas_h = 0;
    float px_per_subtile = 8.0f;
};

baked_draw_cmd compute_part_draw_cmd(
    const tileset &ts, const rp::render_part_item &item, const tile_type &tt,
    const texture &tex, const int sprite_count, const int dir4, const bool uses_v1_dir4,
    const double extra_rot_deg, const bake_canvas_layout &layout )
{
    baked_draw_cmd cmd;
    cmd.tex = &tex;
    const SDL_Rect &raw_src = tex.get_source_rect();
    const SDL_Rect &opq = tex.get_opaque_rect();
    SDL_Rect eff_src = raw_src;
    if( tt.spec_version < 2 && !item.is_point_accessory && ts.get_tile_width() > 16 &&
        opq.w > 0 && opq.h > 0 && ( opq.w < raw_src.w || opq.h < raw_src.h ) &&
        static_cast<float>( opq.w * opq.h ) / std::max( 1, raw_src.w * raw_src.h ) < 0.72f ) {
        eff_src = SDL_Rect{ raw_src.x + opq.x, raw_src.y + opq.y, opq.w, opq.h };
    }
    cmd.src_rect = SDL_FRect{
        static_cast<float>( eff_src.x ), static_cast<float>( eff_src.y ),
        static_cast<float>( eff_src.w ), static_cast<float>( eff_src.h )
    };

    const float pps = layout.px_per_subtile;
    const float cx = static_cast<float>( item.mount.x() - layout.origin_mount_x ) * pps;
    const float cy = static_cast<float>( item.mount.y() - layout.origin_mount_y ) * pps;
    float phys_len = static_cast<float>( std::max( 1, item.eff_sub_size.x ) ) * pps;
    float phys_wid = static_cast<float>( std::max( 1, item.eff_sub_size.y ) ) * pps;
    if( item.is_point_accessory ) {
        const float min_px = 0.375f * static_cast<float>( std::max( 1, layout.grid_scale ) ) * pps;
        const float min_dim = std::min( phys_len, phys_wid );
        if( min_dim > 0.0f && min_dim < min_px ) {
            const float factor = min_px / min_dim;
            phys_len *= factor;
            phys_wid *= factor;
        }
    }
    const bool use_upright_v1 = uses_v1_dir4 && dir4 >= 0 && tt.spec_version < 2 &&
                                ( !tt.rotates || sprite_count >= 2 );
    const double total_local_rot = item.local_rot_deg + extra_rot_deg;
    const bool v1_picked_rot = use_upright_v1 && tt.rotates && sprite_count >= 2;
    const double v1_rem_rot = v1_picked_rot
                              ? ( total_local_rot - std::round( total_local_rot / 90.0 ) * 90.0 )
                              : extra_rot_deg;
    const double base_v1_angle = -static_cast<double>( ( 270 + dir4 * 90 ) % 360 );
    const int v1_turn = dir4 + static_cast<int>( std::lround( v1_rem_rot / 90.0 ) );
    const bool swapped = use_upright_v1
                         ? ( ( v1_turn & 1 ) == 1 )
                         : std::abs( std::sin( total_local_rot * 0.017453292519943295 ) ) > 0.5;
    const float draw_w = swapped ? phys_len : phys_wid;
    const float draw_h = swapped ? phys_wid : phys_len;
    cmd.angle_deg = use_upright_v1 ? ( base_v1_angle + v1_rem_rot ) : ( 90.0 + total_local_rot );
    cmd.dst_rect = SDL_FRect{ cx - draw_w * 0.5f, cy - draw_h * 0.5f, draw_w, draw_h };
    return cmd;
}

int pick_sprite_index_for_part(
    const std::vector<int> &sprites, const int dir4,
    const double total_local_rot_deg, const bool rotates )
{
    if( sprites.empty() ) {
        return -1;
    }
    if( sprites.size() == 1 || !rotates ) {
        return sprites[0];
    }
    const int d = ( dir4 >= 0 ? dir4 : 0 ) +
                  static_cast<int>( std::lround( total_local_rot_deg / 90.0 ) );
    return sprites[static_cast<std::size_t>( wrap_dir4( d ) ) % sprites.size()];
}
void handle_target_scope_failure(
    const scoped_render_target &scope, SDL_Texture_Ptr &target,
    gpu_handle_graveyard &quarantine )
{
    if( !scope.boundary_intact() ) {
        quarantine.add( target.release() );
        display_buffer_scope_signal_recovery_required();
    } else {
        target.reset();
    }
}
bool render_command_list_to_target(
    const SDL_Renderer_Ptr &renderer, SDL_Texture_Ptr &target,
    gpu_handle_graveyard &quarantine, const int canvas_w, const int canvas_h,
    const std::vector<baked_draw_cmd> &cmds,
    const std::optional<RGBColor> &backdrop_color = std::nullopt,
    const std::vector<SDL_FRect> *backdrop_rects = nullptr )
{
    const bool has_bg = backdrop_color.has_value() && backdrop_rects != nullptr &&
                        !backdrop_rects->empty();
    if( cmds.empty() && !has_bg ) {
        return true;
    }
    target = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA8888,
                            SDL_TEXTUREACCESS_TARGET, canvas_w, canvas_h );
    if( !target ) {
        return false;
    }
    SetTextureBlendMode( target, SDL_BLENDMODE_BLEND_PREMULTIPLIED );

    scoped_renderer_draw_state saved_draw_state( renderer );
    scoped_render_target target_scope( renderer, target.get(), get_shared_variant_pass() );
    if( !target_scope.is_valid() ) {
        handle_target_scope_failure( target_scope, target, quarantine );
        return false;
    }
    RenderSetClipRect( renderer, nullptr );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
    SetRenderDrawColor( renderer, 0, 0, 0, 0 );
    RenderClear( renderer );
    const SDL_BlendMode bake_blend = premul_bake_blend();
    if( has_bg ) {
        SetRenderDrawBlendMode( renderer, bake_blend );
        SetRenderDrawColor( renderer, backdrop_color->r, backdrop_color->g, backdrop_color->b,
                            backdrop_color->a );
        for( const SDL_FRect &r : *backdrop_rects ) {
            SDL_RenderFillRect( renderer.get(), &r );
        }
    }
    for( const baked_draw_cmd &cmd : cmds ) {
        SDL_Texture *raw_tex = cmd.tex != nullptr ? cmd.tex->get_texture_ptr().get() : nullptr;
        if( raw_tex == nullptr ) {
            continue;
        }
        SDL_BlendMode prev_blend = SDL_BLENDMODE_BLEND;
        SDL_GetTextureBlendMode( raw_tex, &prev_blend );
        SDL_SetTextureBlendMode( raw_tex, bake_blend );
        SDL_RenderTextureRotated( renderer.get(), raw_tex, &cmd.src_rect, &cmd.dst_rect,
                                  cmd.angle_deg, nullptr, SDL_FLIP_NONE );
        SDL_SetTextureBlendMode( raw_tex, prev_blend );
    }
    if( !target_scope.restore() ) {
        handle_target_scope_failure( target_scope, target, quarantine );
        return false;
    }
    return true;
}
struct resolved_item_entry {
    const rp::render_part_item *item = nullptr;
    const tile_type *tt = nullptr;
    double extra_rot_deg = 0.0;
};
struct deck_bake_inputs {
    std::vector<resolved_item_entry> static_items;
    std::vector<int> dynamic_indices;
    bool uses_v1_dir4 = false;
    bool have_bounds = false;
    int min_sx = std::numeric_limits<int>::max();
    int max_sx = std::numeric_limits<int>::min();
    int min_sy = std::numeric_limits<int>::max();
    int max_sy = std::numeric_limits<int>::min();
    void expand_bounds( const point_rel_ms &m, const point &sz ) {
        const int hx = std::max( 1, ( sz.x + 1 ) / 2 );
        const int hy = std::max( 1, ( sz.y + 1 ) / 2 );
        have_bounds = true;
        min_sx = std::min( min_sx, m.x() - hx );
        max_sx = std::max( max_sx, m.x() + hx );
        min_sy = std::min( min_sy, m.y() - hy );
        max_sy = std::max( max_sy, m.y() + hy );
    }
};

deck_bake_inputs collect_deck_bake_inputs(
    const tileset &ts, const rp::vehicle_render_plan &plan, const int deck,
    const bool force_v1_dir4 )
{
    deck_bake_inputs out;
    out.uses_v1_dir4 = force_v1_dir4;
    out.static_items.reserve( plan.items.size() );
    for( const rp::render_part_item &item : plan.items ) {
        if( item.mount_level != deck ) {
            continue;
        }
        out.expand_bounds( item.mount, item.eff_sub_size );
        if( item.bucket == rp::composite_bucket::dynamic_overlay || item.is_open_door ) {
            out.dynamic_indices.push_back( item.part_index );
            continue;
        }
        const resolved_vpart_tile resolved = resolve_part_tile_type( ts, item );
        if( resolved.tile == nullptr ) {
            continue;
        }
        if( resolved.tile->animated ) {
            out.dynamic_indices.push_back( item.part_index );
            continue;
        }
        if( !out.uses_v1_dir4 && tile_requires_v1_dir4( *resolved.tile ) ) {
            out.uses_v1_dir4 = true;
        }
        out.static_items.push_back( { &item, resolved.tile, resolved.extra_rot_deg } );
    }
    const auto expand_boxes = [&]( const std::vector<rp::render_mount_box> &boxes ) {
        for( const rp::render_mount_box &box : boxes ) {
            if( box.mount_level == deck ) {
                out.expand_bounds( box.mount, box.eff_sub_size );
            }
        }
    };
    expand_boxes( plan.floor_boxes );
    expand_boxes( plan.cabin_cutaway_boxes );
    return out;
}

bool compute_bake_canvas_layout(
    const SDL_Renderer_Ptr &renderer, const deck_bake_inputs &inputs,
    const int grid_scale, const int bake_px_per_tile, bake_canvas_layout &out )
{
    out.grid_scale = grid_scale;
    out.origin_mount_x = inputs.min_sx - grid_scale;
    out.origin_mount_y = inputs.min_sy - grid_scale;
    const int span_x = ( inputs.max_sx + grid_scale ) - out.origin_mount_x;
    const int span_y = ( inputs.max_sy + grid_scale ) - out.origin_mount_y;
    if( span_x <= 0 || span_y <= 0 ) {
        return false;
    }

    out.px_per_subtile = static_cast<float>( bake_px_per_tile ) / static_cast<float>( grid_scale );
    out.canvas_w = std::max( 1, static_cast<int>( std::ceil( span_x * out.px_per_subtile ) ) );
    out.canvas_h = std::max( 1, static_cast<int>( std::ceil( span_y * out.px_per_subtile ) ) );

    int max_w = 4096;
    int max_h = 4096;
    if( GetRendererMaxTextureSize( renderer, &max_w, &max_h ) ) {
        max_w = std::min( max_w, 4096 );
        max_h = std::min( max_h, 4096 );
    }
    if( out.canvas_w > max_w || out.canvas_h > max_h ) {
        const float shrink = std::min( static_cast<float>( max_w ) / out.canvas_w,
                                       static_cast<float>( max_h ) / out.canvas_h );
        out.px_per_subtile *= shrink;
        out.canvas_w = std::max( 1, static_cast<int>( std::floor( span_x * out.px_per_subtile ) ) );
        out.canvas_h = std::max( 1, static_cast<int>( std::floor( span_y * out.px_per_subtile ) ) );
        return out.px_per_subtile >= 1.0f && out.canvas_w <= max_w && out.canvas_h <= max_h;
    }
    return true;
}
struct baked_deck_commands {
    std::vector<baked_draw_cmd> floor;
    std::vector<baked_draw_cmd> hull;
    std::vector<baked_draw_cmd> canopy;
    std::vector<baked_draw_cmd> emissive;
};
void append_sprite_list_cmd(
    const SDL_Renderer_Ptr &renderer, const tileset &ts, const resolved_item_entry &re,
    const std::vector<int> &sprites, const std::optional<std::size_t> mask_idx,
    const int dir4, const bool uses_v1_dir4, const bake_canvas_layout &layout,
    const bool has_tint, const bool allow_emissive, baked_deck_commands &cmds )
{
    const rp::render_part_item &item = *re.item;
    const tile_type &tt = *re.tt;
    const int spr_idx = pick_sprite_index_for_part(
                            sprites, dir4, item.local_rot_deg + re.extra_rot_deg, tt.rotates );
    if( spr_idx < 0 ) {
        return;
    }
    const std::size_t spr_u = static_cast<std::size_t>( spr_idx );
    const auto emit_cmd = [&]( const texture * tex, const bool to_emissive ) {
        if( tex == nullptr ) {
            return;
        }
        const baked_draw_cmd cmd = compute_part_draw_cmd(
                                       ts, item, tt, *tex, static_cast<int>( sprites.size() ),
                                       dir4, uses_v1_dir4, re.extra_rot_deg, layout );
        if( to_emissive ) {
            cmds.emissive.push_back( cmd );
        } else if( item.bucket == rp::composite_bucket::floor_pass ) {
            cmds.floor.push_back( cmd );
        } else if( item.bucket == rp::composite_bucket::hull_interior ) {
            cmds.hull.push_back( cmd );
        } else if( item.bucket == rp::composite_bucket::canopy ) {
            cmds.canopy.push_back( cmd );
        }
    };

    const texture *tex = has_tint
                         ? ts.get_masked_tinted_tile(
                             renderer, spr_u, mask_idx, item.primary_tint,
                             item.secondary_tint, false )
                         : ts.get_tile( spr_u );
    emit_cmd( tex != nullptr ? tex : ts.get_tile( spr_u ), false );

    if( allow_emissive && item.is_emissive_active ) {
        const texture *emit_tex = mask_idx.has_value()
                                  ? ts.get_masked_tinted_tile(
                                      renderer, spr_u, mask_idx, std::nullopt,
                                      std::nullopt, true )
                                  : ts.get_tile( spr_u );
        emit_cmd( emit_tex, true );
    }
}

baked_deck_commands collect_deck_draw_commands(
    const SDL_Renderer_Ptr &renderer, const tileset &ts, const deck_bake_inputs &inputs,
    const int dir4, const bake_canvas_layout &layout )
{
    baked_deck_commands cmds;
    for( const resolved_item_entry &re : inputs.static_items ) {
        const rp::render_part_item &item = *re.item;
        const tile_type &tt = *re.tt;
        const bool has_tint = item.primary_tint.has_value() || item.secondary_tint.has_value();
        const std::optional<std::size_t> mask_idx =
            ( tt.mask_fg.has_value() && *tt.mask_fg >= 0 )
            ? std::optional<std::size_t>( static_cast<std::size_t>( *tt.mask_fg ) )
            : std::nullopt;
        if( !tt.suppress_parasitic_bg ) {
            if( const std::vector<int> *bg_list = tt.bg.pick( 0 ) ) {
                append_sprite_list_cmd(
                    renderer, ts, re, *bg_list, std::nullopt,
                    dir4, inputs.uses_v1_dir4, layout, has_tint, false, cmds );
            }
        }
        if( const std::vector<int> *fg_list = tt.fg.pick( 0 ) ) {
            append_sprite_list_cmd(
                renderer, ts, re, *fg_list, mask_idx,
                dir4, inputs.uses_v1_dir4, layout, has_tint, true, cmds );
        }
    }
    return cmds;
}

std::vector<SDL_FRect> build_mount_box_rects(
    const std::vector<rp::render_mount_box> &boxes, const int deck,
    const int origin_x, const int origin_y, const float pps, const float inset )
{
    std::vector<SDL_FRect> rects;
    rects.reserve( boxes.size() );
    for( const rp::render_mount_box &box : boxes ) {
        if( box.mount_level != deck ) {
            continue;
        }
        const float cx = static_cast<float>( box.mount.x() - origin_x ) * pps;
        const float cy = static_cast<float>( box.mount.y() - origin_y ) * pps;
        const float w = std::max(
                            1.0f, static_cast<float>( std::max( 1, box.eff_sub_size.x ) ) * pps -
                            inset * 2.0f );
        const float h = std::max(
                            1.0f, static_cast<float>( std::max( 1, box.eff_sub_size.y ) ) * pps -
                            inset * 2.0f );
        rects.push_back( SDL_FRect{ cx - w * 0.5f, cy - h * 0.5f, w, h } );
    }
    return rects;
}

void draw_cutaway_cabin_outline(
    const SDL_Renderer_Ptr &renderer, const std::vector<SDL_FRect> &cabin_rects,
    const int canvas_w, const int canvas_h )
{
    float min_rx = static_cast<float>( canvas_w );
    float min_ry = static_cast<float>( canvas_h );
    float max_rx = 0.0f;
    float max_ry = 0.0f;
    for( const SDL_FRect &r : cabin_rects ) {
        min_rx = std::min( min_rx, r.x );
        min_ry = std::min( min_ry, r.y );
        max_rx = std::max( max_rx, r.x + r.w );
        max_ry = std::max( max_ry, r.y + r.h );
    }
    if( max_rx > min_rx + 4.0f && max_ry > min_ry + 4.0f ) {
        SetRenderDrawBlendMode( renderer, premul_bake_blend() );
        SetRenderDrawColor( renderer, 210, 228, 245, 130 );
        const SDL_FRect outer{ min_rx, min_ry, max_rx - min_rx, max_ry - min_ry };
        const SDL_FRect inner{ min_rx + 1.0f, min_ry + 1.0f,
                               max_rx - min_rx - 2.0f, max_ry - min_ry - 2.0f };
        SDL_RenderRect( renderer.get(), &outer );
        SDL_RenderRect( renderer.get(), &inner );
    }
}

vehicle_composite_slot init_slot(
    const vehicle_composite_key &key, const bake_canvas_layout &layout,
    const std::uint64_t frame_counter, const bool uses_v1_dir4,
    std::vector<int> &&dynamic_indices )
{
    vehicle_composite_slot slot;
    slot.key = key;
    slot.last_used_frame = frame_counter;
    slot.grid_scale = layout.grid_scale;
    slot.origin_mount_x = layout.origin_mount_x;
    slot.origin_mount_y = layout.origin_mount_y;
    slot.canvas_w = layout.canvas_w;
    slot.canvas_h = layout.canvas_h;
    slot.px_per_subtile = layout.px_per_subtile;
    slot.uses_v1_dir4 = uses_v1_dir4;
    slot.dynamic_item_indices = std::move( dynamic_indices );
    slot.dynamic_part_set.insert(
        slot.dynamic_item_indices.begin(), slot.dynamic_item_indices.end() );
    return slot;
}

} // namespace

bool vehicle_compositor::build_canopy_cutaway_texture(
    const SDL_Renderer_Ptr &renderer,
    const rp::vehicle_render_plan &plan,
    vehicle_composite_slot &slot )
{
    if( !slot.tex_canopy || slot.tex_canopy_cutaway ) {
        return true;
    }
    const std::vector<SDL_FRect> cabin_rects = build_mount_box_rects(
                plan.cabin_cutaway_boxes, slot.key.deck, slot.origin_mount_x,
                slot.origin_mount_y, slot.px_per_subtile, 0.0f );
    if( cabin_rects.empty() ) {
        return true;
    }
    SDL_Texture_Ptr cut = CreateTexture( renderer, SDL_PIXELFORMAT_RGBA8888,
                                         SDL_TEXTUREACCESS_TARGET, slot.canvas_w, slot.canvas_h );
    if( !cut ) {
        return false;
    }
    SetTextureBlendMode( cut, SDL_BLENDMODE_BLEND_PREMULTIPLIED );
    scoped_renderer_draw_state saved_draw_state( renderer );
    scoped_render_target target_scope( renderer, cut.get(), get_shared_variant_pass() );
    if( !target_scope.is_valid() ) {
        handle_target_scope_failure( target_scope, cut, quarantine_ );
        return false;
    }
    RenderSetClipRect( renderer, nullptr );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_NONE );
    SetRenderDrawColor( renderer, 0, 0, 0, 0 );
    RenderClear( renderer );
    // Copy intact premultiplied canopy, then scale cabin boxes uniformly to ~15% opacity.
    SetTextureBlendMode( slot.tex_canopy, SDL_BLENDMODE_NONE );
    SetTextureColorMod( slot.tex_canopy, 255, 255, 255 );
    SetTextureAlphaMod( slot.tex_canopy, 255 );
    SDL_RenderTexture( renderer.get(), slot.tex_canopy.get(), nullptr, nullptr );
    SetTextureColorMod( slot.tex_canopy, 38, 38, 38 );
    SetTextureAlphaMod( slot.tex_canopy, 38 );
    for( const SDL_FRect &r : cabin_rects ) {
        SDL_RenderTexture( renderer.get(), slot.tex_canopy.get(), &r, &r );
    }
    SetTextureColorMod( slot.tex_canopy, 255, 255, 255 );
    SetTextureAlphaMod( slot.tex_canopy, 255 );
    SetTextureBlendMode( slot.tex_canopy, SDL_BLENDMODE_BLEND_PREMULTIPLIED );
    draw_cutaway_cabin_outline( renderer, cabin_rects, slot.canvas_w, slot.canvas_h );
    if( !target_scope.restore() ) {
        handle_target_scope_failure( target_scope, cut, quarantine_ );
        return false;
    }
    slot.tex_canopy_cutaway = std::move( cut );
    return true;
}

bool vehicle_compositor::bake_vehicle_deck(
    const SDL_Renderer_Ptr &renderer, const tileset &ts,
    const ccb::session::RenderVehicleEntry &veh_entry,
    const rp::vehicle_render_plan &plan, const int deck,
    const int bake_px_per_tile, const bool force_v1_dir4 )
{
    const int grid_scale = std::max( 1, plan.grid_scale );
    deck_bake_inputs inputs = collect_deck_bake_inputs( ts, plan, deck, force_v1_dir4 );
    if( !inputs.have_bounds || inputs.static_items.empty() ) {
        return false;
    }
    const int dir4 = inputs.uses_v1_dir4
                     ? wrap_dir4( angle_to_dir4(
                                      units::from_degrees( veh_entry.face_deg ) - 270_degrees ) )
                     : -1;
    const vehicle_composite_key key{
        veh_entry.stable_id, deck, veh_entry.render_revision, dir4, bake_px_per_tile
    };
    const auto existing = slots_.find( key );
    if( existing != slots_.end() ) {
        existing->second.last_used_frame = frame_counter_;
        if( veh_entry.player_inside && existing->second.tex_canopy &&
            !existing->second.tex_canopy_cutaway &&
            !build_canopy_cutaway_texture( renderer, plan, existing->second ) ) {
            return false;
        }
        active_keys_[veh_deck_id{ veh_entry.stable_id, deck }] = key;
        return true;
    }
    bake_canvas_layout layout;
    if( !compute_bake_canvas_layout( renderer, inputs, grid_scale, bake_px_per_tile, layout ) ) {
        return false;
    }
    const baked_deck_commands cmds =
        collect_deck_draw_commands( renderer, ts, inputs, dir4, layout );
    if( renderer_boundary_recovery_pending() ) {
        return false;
    }
    const float inset = std::min( 1.0f, layout.px_per_subtile * 0.15f );
    const std::vector<SDL_FRect> floor_rects = build_mount_box_rects(
                plan.floor_boxes, deck, layout.origin_mount_x, layout.origin_mount_y,
                layout.px_per_subtile, inset );
    vehicle_composite_slot slot = init_slot(
                                      key, layout, frame_counter_, inputs.uses_v1_dir4,
                                      std::move( inputs.dynamic_indices ) );
    const std::optional<RGBColor> floor_backdrop =
        !floor_rects.empty() ? std::optional<RGBColor>( ts.get_vehicle_floor_backdrop_color() )
        : std::nullopt;
    const auto bake_layer = [&]( SDL_Texture_Ptr & dst, const std::vector<baked_draw_cmd> &list,
                                 const std::optional<RGBColor> &bg = std::nullopt,
                                 const std::vector<SDL_FRect> *rects = nullptr ) {
        return render_command_list_to_target(
                   renderer, dst, quarantine_, layout.canvas_w, layout.canvas_h, list, bg, rects );
    };
    const bool ok =
        bake_layer( slot.tex_floor, cmds.floor, floor_backdrop, &floor_rects ) &&
        bake_layer( slot.tex_hull_interior, cmds.hull ) &&
        bake_layer( slot.tex_canopy, cmds.canopy ) &&
        bake_layer( slot.tex_emissive, cmds.emissive ) &&
        ( !veh_entry.player_inside || !slot.tex_canopy ||
          build_canopy_cutaway_texture( renderer, plan, slot ) );
    if( !ok ) {
        if( renderer_boundary_recovery_pending() || display_buffer_scope_recovery_pending() ) {
            quarantine_slot( slot );
        }
        return false;
    }
    erase_stale_deck_slots( veh_entry.stable_id, deck, veh_entry.render_revision );
    evict_lru_if_needed();
    slots_.emplace( key, std::move( slot ) );
    active_keys_[veh_deck_id{ veh_entry.stable_id, deck }] = key;
    return true;
}

#endif // TILES
