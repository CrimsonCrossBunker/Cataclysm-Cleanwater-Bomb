#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_subtile.h"
#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/character.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/map_memory.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/vehicles/vehicle_render_plan.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "legacy_frontends/sdl/sprite_geometry.h"
#include "legacy_frontends/sdl/tile_lookup.h"
#include "legacy_frontends/sdl/vehicle_compositor.h"

namespace
{

template<typename PredFn>
std::optional<std::string> find_vpart_variant_match(
    const std::string &prefix_id, const std::string &variant, PredFn pred )
{
    std::string chunk = variant;
    while( !chunk.empty() ) {
        std::string id = prefix_id + "_" + chunk;
        if( pred( id ) ) {
            return id;
        }
        const size_t underscore = chunk.rfind( '_' );
        if( underscore == std::string::npos ) {
            break;
        }
        chunk.erase( underscore );
    }
    return pred( prefix_id ) ? std::optional<std::string>( prefix_id ) : std::nullopt;
}

const tile_type *find_direct_vpart_tile( const tileset &ts, const std::string &prefix_id,
        const std::string &variant )
{
    const tile_type *found = nullptr;
    find_vpart_variant_match( prefix_id, variant, [&]( const std::string & id ) {
        found = ts.find_tile_type( id );
        return found != nullptr;
    } );
    return found;
}

bool has_direct_vpart_tile( const tileset &ts, const std::string &prefix_id,
                            const std::string &variant )
{
    return find_direct_vpart_tile( ts, prefix_id, variant ) != nullptr;
}

std::optional<std::string> find_direct_vpart_subtile( const tileset &ts,
        const std::string &prefix_id, const std::string &variant, const std::string &subtile_name )
{
    return find_vpart_variant_match( prefix_id, variant, [&]( const std::string & id ) {
        const tile_type *tt = ts.find_tile_type( id );
        return tt != nullptr &&
               std::find( tt->available_subtiles.begin(), tt->available_subtiles.end(),
                          subtile_name ) != tt->available_subtiles.end();
    } );
}

// 4-bit cardinal neighbor mask (front/right/rear/left) -> {subtile_idx, rot_turns}.
std::pair<int, int> map_roof_neighbor_mask_to_subtile( const std::uint8_t mask )
{
    static constexpr std::array<std::pair<int, int>, 16> table = {{
            { 5, 0 }, { 4, 2 }, { 4, 3 }, { 1, 3 },
            { 4, 0 }, { 2, 0 }, { 1, 0 }, { 3, 3 },
            { 4, 1 }, { 1, 2 }, { 2, 1 }, { 3, 2 },
            { 1, 1 }, { 3, 1 }, { 3, 0 }, { 0, 0 }
        }
    };
    return table[mask & 0x0Fu];
}

bool try_resolve_roof_autotile( const tileset &ts, const std::string &tile_id,
                                const std::string &variant, const vehicle_part_sprite &entry,
                                int &subtile_out, int &rot_offset_out )
{
    if( !entry.is_roof || entry.subtile != 0 ) {
        return false;
    }
    const tile_type *tt = find_direct_vpart_tile( ts, tile_id, variant );
    if( !tt || !tt->multitile ) {
        return false;
    }
    const auto [sub_idx, rot_turns] = map_roof_neighbor_mask_to_subtile( entry.roof_neighbor_mask );
    if( sub_idx < 0 || sub_idx >= static_cast<int>( tile_lookup_frame::subtile_keys.size() ) ) {
        return false;
    }
    const std::string &key = tile_lookup_frame::subtile_keys[sub_idx];
    if( std::find( tt->available_subtiles.begin(), tt->available_subtiles.end(), key ) ==
        tt->available_subtiles.end() ) {
        return false;
    }
    subtile_out = sub_idx;
    rot_offset_out = rot_turns;
    return true;
}

bool symmetric_vpart_less( const int z_a, const vehicle_part_sprite &a,
                           const int z_b, const vehicle_part_sprite &b )
{
    if( z_a != z_b ) {
        return z_a < z_b;
    }
    if( std::abs( a.sort_y - b.sort_y ) > 1e-4f ) {
        return a.sort_y < b.sort_y;
    }
    const int abs_ay = std::abs( a.local_mount_y );
    const int abs_by = std::abs( b.local_mount_y );
    if( abs_ay != abs_by ) {
        return abs_ay < abs_by;
    }
    return a.local_mount_x > b.local_mount_x;
}

struct deferred_subtile_item {
    const deferred_subtile_tile *src = nullptr;
    const vehicle_part_sprite *entry = nullptr;
    int z_order = 0;
};

void sort_deferred_subtile_items( std::vector<deferred_subtile_item> &items )
{
    std::stable_sort( items.begin(), items.end(),
    []( const deferred_subtile_item & a, const deferred_subtile_item & b ) {
        return symmetric_vpart_less( a.z_order, *a.entry, b.z_order, *b.entry );
    } );
}

void collect_subtile_z_entries(
    const std::vector<vehicle_part_sprite> &sprites, const bool roof,
    const std::function<int( const vehicle_part_sprite & )> &z_order_fn,
    std::vector<std::pair<int, const vehicle_part_sprite *>> &entries )
{
    for( const vehicle_part_sprite &entry : sprites ) {
        if( entry.is_roof == roof ) {
            entries.emplace_back( z_order_fn( entry ), &entry );
        }
    }
    std::stable_sort( entries.begin(), entries.end(), []( const auto & a, const auto & b ) {
        return symmetric_vpart_less( a.first, *a.second, b.first, *b.second );
    } );
}

SDL_FColor floor_backdrop_fcolor( const RGBColor &base, const lit_level ll )
{
    float scale = 1.0f;
    float alpha = 235.0f / 255.0f;
    if( ll == lit_level::MEMORIZED ) {
        scale = 0.35f;
        alpha = 180.0f / 255.0f;
    } else if( ll == lit_level::LOW || ll == lit_level::DARK || ll == lit_level::BRIGHT_ONLY ) {
        scale = 0.65f;
        alpha = 220.0f / 255.0f;
    }
    return SDL_FColor{
        ( base.r / 255.0f ) * scale, ( base.g / 255.0f ) * scale,
        ( base.b / 255.0f ) * scale, alpha
    };
}

point resolve_subtile_veh_smooth_offset(
    const render_world_snapshot *const snap, const tile_render_info::sprite &cap,
    const lit_level ll )
{
    if( ll == lit_level::MEMORIZED || !smooth_entities_enabled() ||
        cap.vpart_vehicle_id == 0 || snap == nullptr ) {
        return point::zero;
    }
    const render_vehicle_entry *const veh = snap->find_vehicle( cap.vpart_vehicle_id );
    if( veh == nullptr ) {
        return point::zero;
    }
    return smooth_vehicle_offset_px_exact(
               veh->stable_id, veh->prev_exact_x, veh->prev_exact_y,
               veh->exact_x, veh->exact_y, veh->abs_pos.z(), veh->is_player_vehicle );
}

void render_stage1_floor_backdrops(
    const SDL_Renderer_Ptr &renderer, const tileset &ts, const render_world_snapshot *const snap,
    const std::vector<deferred_subtile_item> &non_roof_items, const int tile_width,
    const int tile_height, const std::function<point( const point_bub_ms & )> &to_screen_fn,
    const std::function<void()> &flush_shader_fn )
{
    constexpr int floor_max_z =
        static_cast<int>( ccb::domains::vehicles::render_plan::render_layer::floor ) * 10 + 99;
    const auto is_floor = []( const deferred_subtile_item & it ) {
        return it.z_order <= floor_max_z &&
               it.entry->scale_x >= 0.25f && it.entry->scale_y >= 0.25f;
    };
    if( std::none_of( non_roof_items.begin(), non_roof_items.end(), is_floor ) ) {
        return;
    }
    flush_shader_fn();
    SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( renderer, saved_blend );
    on_out_of_scope restore_blend( [&renderer, saved_blend]() {
        SetRenderDrawBlendMode( renderer, saved_blend );
    } );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    const RGBColor backdrop = ts.get_vehicle_floor_backdrop_color();
    static constexpr std::array<int, 6> quad_indices = { 0, 1, 2, 0, 2, 3 };
    const int base_tw = std::max( 1, ts.get_tile_width() );

    for( const deferred_subtile_item &it : non_roof_items ) {
        if( !is_floor( it ) ) {
            continue;
        }
        const tripoint_bub_ms &pos = it.src->tile->view.pos;
        const auto &cap = std::get<tile_render_info::sprite>( it.src->tile->var );
        const point screen_tl = to_screen_fn( pos.xy() ) +
                                resolve_subtile_veh_smooth_offset( snap, cap, it.src->ll );
        const float cx = screen_tl.x + ( 0.5f + it.entry->offset_x ) * tile_width;
        const float cy = screen_tl.y + ( 0.5f + it.entry->offset_y ) * tile_height -
                         static_cast<float>( it.src->height_3d ) * tile_width / base_tw;
        const float hw = 0.5f * it.entry->scale_x * tile_width;
        const float hh = 0.5f * it.entry->scale_y * tile_height;
        const double rad = it.entry->exact_angle_deg * M_PI / 180.0;
        const float cs = static_cast<float>( std::cos( rad ) );
        const float sn = static_cast<float>( std::sin( rad ) );
        const SDL_FColor col = floor_backdrop_fcolor( backdrop, it.src->ll );
        const auto mk = [&]( const float lx, const float ly ) -> SDL_Vertex {
            return { { cx + lx * cs - ly * sn, cy + lx * sn + ly * cs }, col, { 0.0f, 0.0f } };
        };
        const std::array<SDL_Vertex, 4> verts = {
            mk( -hw, -hh ), mk( hw, -hh ), mk( hw, hh ), mk( -hw, hh )
        };
        RenderGeometry( renderer, nullptr, verts.data(), 4, quad_indices.data(), 6 );
    }
}

bool should_keep_dynamic_when_composited(
    const tileset *const ts, const vehicle_part_sprite &entry,
    const std::optional<std::pair<std::string, std::string>> &tile_pair )
{
    if( entry.subtile == open_ || ( entry.id.is_valid() && entry.id->has_flag( "TURRET" ) ) ) {
        return true;
    }
    if( ts != nullptr && tile_pair.has_value() ) {
        const tile_type *tt = find_direct_vpart_tile( *ts, tile_pair->first, tile_pair->second );
        return tt != nullptr && tt->animated;
    }
    return false;
}

struct subtile_flush_buckets {
    std::vector<deferred_subtile_item> non_roof;
    std::vector<deferred_subtile_item> roof;
    std::vector<std::pair<const deferred_subtile_tile *, const vehicle_part_sprite *>>
            composited_extras;
};

using subtile_tile_resolver_fn =
    std::function<std::optional<std::pair<std::string, std::string>>(
        const vehicle_part_sprite & )>;

subtile_flush_buckets collect_deferred_subtile_buckets(
    const std::vector<deferred_subtile_tile> &deferred_tiles,
    const render_world_snapshot *const snap, const vehicle_compositor *const compositor,
    const tileset *const ts, const bool has_composited_z,
    const subtile_tile_resolver_fn &resolve_tile_fn,
    const std::function<int( const vehicle_part_sprite & )> &z_order_fn )
{
    subtile_flush_buckets out;
    for( const deferred_subtile_tile &dt : deferred_tiles ) {
        const tile_render_info::sprite &cap = std::get<tile_render_info::sprite>( dt.tile->var );
        bool tile_composited = false;
        if( has_composited_z && dt.ll != lit_level::MEMORIZED && cap.vpart_vehicle_id != 0 ) {
            const render_vehicle_entry *const veh = snap->find_vehicle( cap.vpart_vehicle_id );
            tile_composited = veh != nullptr &&
                              compositor->has_cached_vehicle(
                                  cap.vpart_vehicle_id, dt.tile->view.pos.z() - veh->abs_pos.z() );
        }
        for( const vehicle_part_sprite &entry : cap.subtile_vparts ) {
            if( tile_composited &&
                !should_keep_dynamic_when_composited( ts, entry, resolve_tile_fn( entry ) ) ) {
                const bool show_cargo = entry.has_cargo && dt.ll != lit_level::MEMORIZED;
                if( show_cargo || !entry.carried_furn.empty() ) {
                    out.composited_extras.emplace_back( &dt, &entry );
                }
                continue;
            }
            ( entry.is_roof ? out.roof : out.non_roof ).push_back(
            { &dt, &entry, z_order_fn( entry ) } );
        }
    }
    sort_deferred_subtile_items( out.non_roof );
    sort_deferred_subtile_items( out.roof );
    return out;
}

void for_each_z_grouped_pass(
    const std::vector<deferred_subtile_item> &items,
    const std::function<void( const deferred_subtile_item &, subtile_vpart_pass )> &draw_fn )
{
    for( size_t first = 0; first < items.size(); ) {
        size_t last = first + 1;
        while( last < items.size() && items[last].z_order == items[first].z_order ) {
            ++last;
        }
        for( const subtile_vpart_pass pass : {
                 subtile_vpart_pass::background, subtile_vpart_pass::foreground
             } ) {
            for( size_t i = first; i < last; ++i ) {
                draw_fn( items[i], pass );
            }
        }
        first = last;
    }
}

} // namespace

void capture_subtile_vpart( const vehicle &veh, const tripoint_rel_ms &world_rel,
                            Character &you, const tile_render_info &tri,
                            tile_render_info::sprite *const var,
                            const std::optional<RGBColor> &tint )
{
    const vpart_display vd = veh.get_display_of_world_tile( world_rel );
    if( vd.id.is_null() ) {
        return;
    }
    const int subtile = vd.is_open ? open_ : vd.is_broken ? broken : 0;
    const int rot4 = angle_to_dir4( veh.face.dir() - 270_degrees );
    var->set_vpart_content( vd.id, subtile, rot4, vd.variant.id, vd.carried_furn,
                            vd.has_cargo, tint );
    var->subtile_vparts = veh.get_subtile_sprites(
                              world_rel, !veh.is_passenger( you ) );
    for( vehicle_part_sprite &entry : var->subtile_vparts ) {
        entry.sort_y = static_cast<float>( tri.view.pos.y() ) + entry.offset_y;
    }
}

void capture_subtile_vpart( const optional_vpart_position &ovp, Character &you,
                            const tile_render_info &tri,
                            tile_render_info::sprite *const var,
                            const std::optional<RGBColor> &tint )
{
    const vehicle &veh = ovp->vehicle();
    const tripoint_rel_ms &world_rel = veh.part( ovp->part_index() ).precalc[0];
    capture_subtile_vpart( veh, world_rel, you, tri, var, tint );
}

void capture_memorized_subtile_vparts( const memorized_tile &t, const tile_render_info &tri,
                                       tile_render_info::sprite *const var )
{
    var->subtile_vparts = t.get_vehicle_parts();
    for( vehicle_part_sprite &entry : var->subtile_vparts ) {
        entry.sort_y = static_cast<float>( tri.view.pos.y() ) + entry.offset_y;
    }
}

std::optional<std::pair<std::string, std::string>> cata_tiles::resolve_subtile_vpart_tile(
            const vehicle_part_sprite &entry ) const
{
    if( !tileset_ptr || !entry.id.is_valid() ) {
        return std::nullopt;
    }
    const vpart_info &info = entry.id.obj();
    if( info.has_flag( VPFLAG_SHELL ) &&
        !has_direct_vpart_tile( *tileset_ptr, "vp_subtile_" + entry.id.str(), entry.variant ) &&
        !has_direct_vpart_tile( *tileset_ptr, "vp_" + entry.id.str(), entry.variant ) ) {
        return std::nullopt;
    }
    std::string tile_id = "vp_" + entry.id.str();
    std::string variant = entry.variant;
    std::set<vpart_id> seen;
    for( vpart_id id = entry.id; id.is_valid(); id = vpart_id( id->looks_like ) ) {
        if( has_direct_vpart_tile( *tileset_ptr, "vp_subtile_" + id.str(), entry.variant ) ) {
            tile_id = "vp_subtile_" + id.str();
            break;
        }
        if( has_direct_vpart_tile( *tileset_ptr, "vp_" + id.str(), entry.variant ) ) {
            tile_id = "vp_" + id.str();
            break;
        }
        if( !seen.insert( id ).second ) {
            break;
        }
    }
    if( entry.subtile == open_ || entry.subtile == broken ) {
        const std::string state = entry.subtile == open_ ? "open" : "broken";
        std::optional<std::string> resolved;
        seen.clear();
        for( vpart_id id = entry.id; id.is_valid(); id = vpart_id( id->looks_like ) ) {
            resolved = find_direct_vpart_subtile( *tileset_ptr, "vp_subtile_" + id.str(),
                                                  entry.variant, state );
            if( !resolved ) {
                resolved = find_direct_vpart_subtile( *tileset_ptr, "vp_" + id.str(),
                                                      entry.variant, state );
            }
            if( resolved || !seen.insert( id ).second ) {
                break;
            }
        }
        if( resolved ) {
            tile_id = *resolved;
            variant.clear();
        } else if( entry.subtile == open_ ) {
            return std::nullopt;
        }
    }
    return std::make_pair( std::move( tile_id ), std::move( variant ) );
}

int cata_tiles::subtile_vpart_z_order( const vehicle_part_sprite &entry ) const
{
    int z_order = entry.render_layer_z;
    if( z_order == 0 ) {
        if( entry.id.is_valid() ) {
            namespace rp = ccb::domains::vehicles::render_plan;
            const vpart_info &info = entry.id.obj();
            const rp::render_layer layer = rp::classify_part_layer( info );
            z_order = static_cast<int>( layer ) * 10 + rp::compute_part_sub_priority( info, layer );
        } else {
            z_order = entry.z_order * 10;
        }
    }
    if( !entry.id.is_valid() ) {
        return z_order;
    }
    const auto tile = resolve_subtile_vpart_tile( entry );
    if( !tile ) {
        return z_order;
    }
    std::optional<tile_lookup_res> resolved = find_tile_looks_like(
                tile->first, TILE_CATEGORY::VEHICLE_PART, tile->second );
    if( !resolved ) {
        return z_order;
    }
    int effective_subtile = entry.subtile;
    int unused_rot = 0;
    if( tileset_ptr ) {
        try_resolve_roof_autotile( *tileset_ptr, tile->first, tile->second, entry,
                                   effective_subtile, unused_rot );
    }
    if( effective_subtile >= 0 &&
        effective_subtile < static_cast<int>( tile_lookup_frame::subtile_keys.size() ) &&
        resolved->tile().multitile ) {
        const std::string &state = tile_lookup_frame::subtile_keys[effective_subtile];
        const std::vector<std::string> &states = resolved->tile().available_subtiles;
        if( std::find( states.begin(), states.end(), state ) != states.end() ) {
            const std::optional<tile_lookup_res> child = find_tile_looks_like(
                        resolved->id() + "_" + state, TILE_CATEGORY::VEHICLE_PART, "" );
            if( child ) {
                resolved = child;
            }
        }
    }
    return resolved->tile().vehicle_z_order.value_or( z_order );
}

bool cata_tiles::draw_subtile_vpart_entry(
    const vehicle_part_sprite &entry, const tripoint_bub_ms &p, const lit_level ll,
    int &height_3d, const subtile_vpart_pass pass )
{
    const auto tile = resolve_subtile_vpart_tile( entry );
    if( !tile ) {
        return false;
    }
    int effective_subtile = entry.subtile;
    int roof_rot_offset = 0;
    if( tileset_ptr ) {
        try_resolve_roof_autotile( *tileset_ptr, tile->first, tile->second, entry,
                                   effective_subtile, roof_rot_offset );
    }
    if( pass == subtile_vpart_pass::background && tileset_ptr ) {
        const tile_type *direct_tt =
            find_direct_vpart_tile( *tileset_ptr, tile->first, tile->second );
        if( direct_tt && direct_tt->suppress_parasitic_bg ) {
            return false;
        }
    }
    const int tw = tileset_ptr->get_tile_width();
    const int th = tileset_ptr->get_tile_height();
    int local_height = height_3d;
    restore_on_out_of_scope restore_tint( pending_part_tint_ );
    restore_on_out_of_scope restore_angle( pending_part_exact_angle_deg_ );
    restore_on_out_of_scope restore_off( pending_part_offset_ );
    restore_on_out_of_scope restore_sx( pending_part_scale_x_ );
    restore_on_out_of_scope restore_sy( pending_part_scale_y_ );
    restore_on_out_of_scope restore_pass( pending_subtile_vpart_pass_ );
    pending_subtile_vpart_pass_ = pass;
    pending_part_tint_ = entry.tint;
    pending_part_exact_angle_deg_ =
        entry.exact_angle_deg + static_cast<double>( roof_rot_offset ) * 90.0;
    pending_part_offset_ = point( static_cast<int>( std::lround( entry.offset_x * tw ) ),
                                  static_cast<int>( std::lround( entry.offset_y * th ) ) );
    pending_part_scale_x_ = entry.scale_x;
    pending_part_scale_y_ = entry.scale_y;
    const int effective_rotation = ( ( entry.rotation + roof_rot_offset ) % 4 + 4 ) % 4;
    const bool ret = draw_from_id_string(
                         tile->first, TILE_CATEGORY::VEHICLE_PART, empty_string, p,
                         effective_subtile, effective_rotation, ll, nv_goggles_activated,
                         local_height, 0, tile->second );
    if( ret && pass != subtile_vpart_pass::background ) {
        pending_subtile_vpart_pass_ = subtile_vpart_pass::all;
        pending_part_exact_angle_deg_.reset();
        pending_part_scale_x_ = 1.0f;
        pending_part_scale_y_ = 1.0f;
        if( entry.has_cargo && ll != lit_level::MEMORIZED ) {
            draw_item_highlight( p, local_height );
        }
        if( !entry.carried_furn.empty() ) {
            draw_from_id_string( entry.carried_furn, TILE_CATEGORY::FURNITURE, empty_string, p, 0,
                                 angle_to_dir4( 0_degrees ), ll, nv_goggles_activated,
                                 local_height );
        }
        height_3d = std::max( height_3d, local_height );
    }
    return ret;
}

bool cata_tiles::draw_subtile_vparts_in_tile(
    const tile_render_info::sprite &cap, const tripoint_bub_ms &p, const lit_level ll,
    int &height_3d, const std::array<bool, 5> &invisible, const bool roof )
{
    if( m_deferring_subtile_pass ) {
        if( !roof ) {
            m_deferred_subtile_tiles.push_back( { m_cur_tile, ll, height_3d, invisible } );
        }
        return false;
    }
    int max_height = height_3d;
    bool drew_any = false;
    std::vector<std::pair<int, const vehicle_part_sprite *>> entries;
    collect_subtile_z_entries( cap.subtile_vparts, roof, [this]( const vehicle_part_sprite & e ) {
        return subtile_vpart_z_order( e );
    }, entries );
    for( size_t first = 0; first < entries.size(); ) {
        size_t last = first + 1;
        while( last < entries.size() && entries[last].first == entries[first].first ) {
            ++last;
        }
        for( const subtile_vpart_pass pass : {
                 subtile_vpart_pass::background, subtile_vpart_pass::foreground
             } ) {
            for( size_t i = first; i < last; ++i ) {
                int local_height = height_3d;
                if( draw_subtile_vpart_entry( *entries[i].second, p, ll, local_height, pass ) ) {
                    drew_any = true;
                    max_height = std::max( max_height, local_height );
                }
            }
        }
        first = last;
    }
    if( !roof ) {
        height_3d = max_height;
    }
    return drew_any;
}

void cata_tiles::flush_subtile_pass_for_z( const int cur_zlevel, const int center_z )
{
    m_deferring_subtile_pass = false;
    const bool has_composited_z =
        active_snapshot_ != nullptr && m_vehicle_compositor != nullptr &&
        m_vehicle_compositor->has_any_cached_for_z( *active_snapshot_, cur_zlevel );
    if( m_deferred_subtile_tiles.empty() && m_deferred_subtile_critters.empty() &&
        !has_composited_z ) {
        return;
    }
    const bool prev_collecting_glide = m_collecting_glide_critters;
    m_collecting_glide_critters = false;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;
    m_cur_tint = nullptr;

    const subtile_flush_buckets buckets = collect_deferred_subtile_buckets(
            m_deferred_subtile_tiles, active_snapshot_, m_vehicle_compositor.get(),
            tileset_ptr.get(), has_composited_z,
    [this]( const vehicle_part_sprite & e ) {
        return resolve_subtile_vpart_tile( e );
    },
    [this]( const vehicle_part_sprite & e ) {
        return subtile_vpart_z_order( e );
    } );

    std::map<tripoint_bub_ms, int> subtile_heights;
    const auto draw_vpart_layers = [this, &subtile_heights](
    const std::vector<deferred_subtile_item> &items, const bool roof ) {
        for_each_z_grouped_pass( items, [&]( const deferred_subtile_item & it,
        const subtile_vpart_pass pass ) {
            m_cur_tile = it.src->tile;
            const tripoint_bub_ms &pos = it.src->tile->view.pos;
            const auto &cap = std::get<tile_render_info::sprite>( it.src->tile->var );
            const auto hit = subtile_heights.find( pos );
            int h3d = ( roof && hit != subtile_heights.end() )
                      ? std::max( it.src->height_3d, hit->second ) : it.src->height_3d;
            restore_on_out_of_scope restore_entity_offset( m_entity_draw_offset );
            m_entity_draw_offset +=
                resolve_subtile_veh_smooth_offset( active_snapshot_, cap, it.src->ll );
            if( draw_subtile_vpart_entry( *it.entry, pos, it.src->ll, h3d, pass ) &&
                !roof && pass == subtile_vpart_pass::foreground ) {
                auto [iter, inserted] = subtile_heights.emplace( pos, h3d );
                if( !inserted ) {
                    iter->second = std::max( iter->second, h3d );
                }
            }
        } );
    };

    if( !is_isometric() && tileset_ptr && !buckets.non_roof.empty() ) {
        render_stage1_floor_backdrops( renderer, *tileset_ptr, active_snapshot_, buckets.non_roof,
                                       tile_width, tile_height,
        [this]( const point_bub_ms & xy ) {
            return player_to_screen( xy );
        },
        [this]() {
            flush_sprite_shader_for_untextured_draw();
        } );
    }
    namespace rp = ccb::domains::vehicles::render_plan;
    if( has_composited_z ) {
        draw_composited_vehicles_bucket_for_z(
            *active_snapshot_, cur_zlevel, center_z, rp::composite_bucket::hull_interior, false );
    }
    draw_vpart_layers( buckets.non_roof, false );
    for( const auto &[dt, entry] : buckets.composited_extras ) {
        m_cur_tile = dt->tile;
        const tripoint_bub_ms &pos = dt->tile->view.pos;
        const tile_render_info::sprite &cap = std::get<tile_render_info::sprite>( dt->tile->var );
        int h3d = dt->height_3d;
        restore_on_out_of_scope restore_entity_offset( m_entity_draw_offset );
        m_entity_draw_offset += resolve_subtile_veh_smooth_offset( active_snapshot_, cap, dt->ll );
        if( entry->has_cargo && dt->ll != lit_level::MEMORIZED ) {
            draw_item_highlight( pos, h3d );
        }
        if( !entry->carried_furn.empty() ) {
            draw_from_id_string( entry->carried_furn, TILE_CATEGORY::FURNITURE, empty_string, pos,
                                 0, angle_to_dir4( 0_degrees ), dt->ll, nv_goggles_activated, h3d );
        }
    }
    std::stable_sort( m_deferred_subtile_critters.begin(), m_deferred_subtile_critters.end(),
    []( const deferred_subtile_critter & a, const deferred_subtile_critter & b ) {
        return a.sort_y < b.sort_y;
    } );
    m_cur_tile = nullptr;
    for( deferred_subtile_critter &c : m_deferred_subtile_critters ) {
        if( c.inside_subtile ) {
            const auto hit = subtile_heights.find( c.pos );
            int h3d = hit != subtile_heights.end() ? std::max( c.height_3d, hit->second ) : c.height_3d;
            draw_critter_at( c.pos, c.ll, h3d, c.invisible );
        }
    }
    if( has_composited_z ) {
        draw_composited_vehicles_bucket_for_z(
            *active_snapshot_, cur_zlevel, center_z, rp::composite_bucket::canopy, false );
    }
    draw_vpart_layers( buckets.roof, true );
    if( has_composited_z ) {
        draw_composited_vehicles_bucket_for_z(
            *active_snapshot_, cur_zlevel, center_z, rp::composite_bucket::hull_interior, true );
    }
    m_cur_tile = nullptr;
    for( deferred_subtile_critter &c : m_deferred_subtile_critters ) {
        if( !c.inside_subtile ) {
            draw_critter_at( c.pos, c.ll, c.height_3d, c.invisible );
        }
    }
    m_deferred_subtile_tiles.clear();
    m_deferred_subtile_critters.clear();
    m_collecting_glide_critters = prev_collecting_glide;
}

void cata_tiles::apply_subtile_sprite_geometry(
    const tile_type &tile, const int sprite_count, const int sprite_num,
    const bool rotate_sprite, sprite_geometry_input &geometry_input ) const
{
    geometry_input.anchor_to_tile_center = !is_isometric() &&
                                           pending_part_exact_angle_deg_.has_value();
    if( !is_isometric() && pending_part_exact_angle_deg_ && rotate_sprite ) {
        if( sprite_count <= 1 ) {
            geometry_input.exact_angle_deg = pending_part_exact_angle_deg_;
        } else {
            const double snapped = sprite_count == 2
                                   ? ( ( sprite_num % 2 ) == 1 ? 90.0 : 0.0 )
                                   : static_cast<double>( sprite_num ) * 90.0;
            double residual = std::fmod( *pending_part_exact_angle_deg_ - snapped + 540.0, 360.0 ) -
                              180.0;
            if( sprite_count == 2 && std::abs( residual ) > 90.0 ) {
                residual = residual > 0.0 ? residual - 180.0 : residual + 180.0;
            }
            geometry_input.exact_angle_deg = residual;
        }
    }
    if( tile.subtile_scale &&
        ( pending_part_scale_x_ != 1.0f || pending_part_scale_y_ != 1.0f ) && !is_isometric() ) {
        float sx = pending_part_scale_x_;
        float sy = pending_part_scale_y_;
        if( sprite_count >= 2 && ( sprite_num % 2 ) == 1 ) {
            std::swap( sx, sy );
        }
        if( tile.spec_version < 2 && tileset_ptr ) {
            const int base_tw = tileset_ptr->get_tile_width();
            if( base_tw <= 16 ) {
                const float min_scale = std::min( 1.0f, 6.0f / std::max( 1, base_tw ) );
                sx = std::max( sx, min_scale );
                sy = std::max( sy, min_scale );
            } else if( geometry_input.sprite_size.x > 0 && geometry_input.sprite_size.y > 0 &&
                       geometry_input.source_opaque_bounds.size.x > 0 &&
                       geometry_input.source_opaque_bounds.size.y > 0 ) {
                const point &opq_sz = geometry_input.source_opaque_bounds.size;
                const float fill_x = static_cast<float>( opq_sz.x ) /
                                     static_cast<float>( geometry_input.sprite_size.x );
                const float fill_y = static_cast<float>( opq_sz.y ) /
                                     static_cast<float>( geometry_input.sprite_size.y );
                if( fill_x >= 0.40f && fill_x < 0.96f ) {
                    sx *= std::min( 1.35f, 1.0f / fill_x );
                }
                if( fill_y >= 0.40f && fill_y < 0.96f ) {
                    sy *= std::min( 1.35f, 1.0f / fill_y );
                }
            }
        }
        geometry_input.scale_x = sx;
        geometry_input.scale_y = sy;
    }
}

std::pair<point_bub_ms, point> cata_tiles::screen_to_player_subtile(
    const point &scr_pos, const point &tile_size, const point &win_size,
    const point_bub_ms &center, const bool iso )
{
    if( tile_size.x == 0 || tile_size.y == 0 ) {
        debugmsg( "tile_size is 0 in screen_to_player" );
        return { center, point( 3, 3 ) };
    }
    const point base_tile = get_window_base_tile_counts( win_size, tile_size, iso );
    if( !iso ) {
        const point colrow( divide_round_down( scr_pos.x, tile_size.x ),
                            divide_round_down( scr_pos.y, tile_size.y ) );
        const point_bub_ms tile = tile_to_player( colrow,
                                  center - point_rel_ms( win_size.x / tile_size.x / 2,
                                          win_size.y / tile_size.y / 2 ),
                                  base_tile, iso ).value();
        const point remainder( scr_pos.x - colrow.x * tile_size.x,
                               scr_pos.y - colrow.y * tile_size.y );
        const point subtile( std::clamp( remainder.x * 8 / tile_size.x, 0, 7 ),
                             std::clamp( remainder.y * 8 / tile_size.y, 0, 7 ) );
        return { tile, subtile };
    }
    const point colrow( divide_round_down( scr_pos.x * 2, tile_size.x ) + 1,
                        divide_round_down( scr_pos.y * 4, tile_size.x ) + 1 );
    const std::optional<point_bub_ms> player_1 = tile_to_player( colrow, center, base_tile, iso );
    //NOLINTNEXTLINE(cata-use-named-point-constants): screen 'NSWE' are not map NSWE
    const std::optional<point_bub_ms> player_2 = tile_to_player( colrow + point( 1, 0 ), center,
            base_tile, iso );
    if( player_1.has_value() ) {
        const point pos_in_cell = scr_pos - point(
                                      divide_round_down( colrow.x * tile_size.x, 2 ),
                                      divide_round_down( ( colrow.y - 1 ) * tile_size.x, 4 ) );
        return { pos_in_cell.y * 2 <= -pos_in_cell.x
                 ? player_1.value() + point_rel_ms( 0, -1 ) : player_1.value(), point( 3, 3 ) };
    }
    const point pos_in_cell = scr_pos - point(
                                  divide_round_down( ( colrow.x - 1 ) * tile_size.x, 2 ),
                                  divide_round_down( ( colrow.y - 1 ) * tile_size.x, 4 ) );
    return { pos_in_cell.y * 2 <= pos_in_cell.x
             ? player_2.value() + point_rel_ms( 0, -1 )
             : player_2.value() + point_rel_ms( -1, -1 ), point( 3, 3 ) };
}

bool cata_tiles::defer_or_offset_subtile_critter(
    const render_world_snapshot &snap, const tripoint_bub_ms &p, const lit_level ll,
    const int height_3d, const std::array<bool, 5> &invisible, point &off )
{
    ( void )off;
    if( snap.monster_override && !snap.monster_override->empty() ) {
        return false;
    }
    const render_creature_entry *const crit = snap.find_creature( p );
    if( crit == nullptr || !crit->near_subtile_vehicle ) {
        return false;
    }
    if( m_deferring_subtile_pass ) {
        m_deferred_subtile_critters.push_back( {
            p, ll, height_3d, invisible, crit->subtile_sort_y, crit->inside_subtile_vehicle
        } );
        return true;
    }
    return false;
}

void cata_tiles::draw_subtile_cursor_marker( const tripoint_bub_ms &p )
{
    const auto sub_it = cursor_subtiles.find( p );
    if( sub_it == cursor_subtiles.end() || is_isometric() ) {
        return;
    }
    flush_sprite_shader_for_untextured_draw();
    const point tl = player_to_screen( p.xy() );
    const int sw = std::max( 6, tile_width / 8 );
    const int sh = std::max( 6, tile_height / 8 );
    const point center_px( tl.x + sub_it->second.x * tile_width / 8 + tile_width / 16,
                           tl.y + sub_it->second.y * tile_height / 8 + tile_height / 16 );
    const SDL_Rect sub_rect{ center_px.x - sw / 2, center_px.y - sh / 2, sw, sh };
    SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( renderer, saved_blend );
    SDL_Color saved_color{ 0, 0, 0, 255 };
    SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                            &saved_color.a );
    on_out_of_scope restore_state( [this, saved_blend, saved_color]() {
        SetRenderDrawBlendMode( renderer, saved_blend );
        SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b,
                            saved_color.a );
    } );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    const SDL_Rect outer{ sub_rect.x - 1, sub_rect.y - 1, sub_rect.w + 2, sub_rect.h + 2 };
    SetRenderDrawColor( renderer, 0, 0, 0, 200 );
    RenderDrawRect( renderer, &outer );
    geometry->rect( renderer, sub_rect, SDL_Color{ 64, 255, 110, 96 } );
    SetRenderDrawColor( renderer, 64, 255, 110, 255 );
    RenderDrawRect( renderer, &sub_rect );
    const int arm = std::max( 3, tile_width / 10 );
    const SDL_Color tick_col{ 64, 255, 110, 220 };
    geometry->rect( renderer, SDL_Rect{ sub_rect.x - arm, center_px.y, arm, 1 }, tick_col );
    geometry->rect( renderer, SDL_Rect{ sub_rect.x + sub_rect.w, center_px.y, arm, 1 }, tick_col );
    geometry->rect( renderer, SDL_Rect{ center_px.x, sub_rect.y - arm, 1, arm }, tick_col );
    geometry->rect( renderer, SDL_Rect{ center_px.x, sub_rect.y + sub_rect.h, 1, arm }, tick_col );
}

#endif // TILES
