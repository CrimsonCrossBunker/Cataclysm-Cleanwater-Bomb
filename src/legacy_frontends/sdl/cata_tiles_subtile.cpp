#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_subtile.h"
#include "legacy_frontends/sdl/cata_tiles_split_internal.h"

#include <algorithm>
#include <array>
#include <cmath>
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
#include "domains/map/map.h"
#include "domains/map/map_memory.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_part_sprite.h"
#include "domains/vehicles/vpart_position.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/sdl/sdl_geometry.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/sprite_geometry.h"
#include "legacy_frontends/sdl/tile_lookup.h"

namespace
{

const vpart_location_id vpart_location_center( "center" );

const tile_type *find_direct_vpart_tile( const tileset &ts, const std::string &prefix_id,
        const std::string &variant )
{
    if( !variant.empty() ) {
        std::string chunk = variant;
        while( !chunk.empty() ) {
            std::string id = prefix_id;
            id += '_';
            id += chunk;
            if( const tile_type *tt = ts.find_tile_type( id ) ) {
                return tt;
            }
            const size_t underscore = chunk.rfind( '_' );
            if( underscore == std::string::npos ) {
                break;
            }
            chunk.erase( underscore );
        }
    }
    return ts.find_tile_type( prefix_id );
}

bool has_direct_vpart_tile( const tileset &ts, const std::string &prefix_id,
                            const std::string &variant )
{
    return find_direct_vpart_tile( ts, prefix_id, variant ) != nullptr;
}

std::optional<std::string> find_direct_vpart_subtile( const tileset &ts,
        const std::string &prefix_id, const std::string &variant, const std::string &subtile_name )
{
    const auto matches = [&ts, &subtile_name]( const std::string & id ) {
        const tile_type *tt = ts.find_tile_type( id );
        return tt && std::find( tt->available_subtiles.begin(), tt->available_subtiles.end(),
                                subtile_name ) != tt->available_subtiles.end();
    };
    std::string chunk = variant;
    while( !chunk.empty() ) {
        std::string id = prefix_id;
        id += '_';
        id += chunk;
        if( matches( id ) ) {
            return id;
        }
        const size_t underscore = chunk.rfind( '_' );
        if( underscore == std::string::npos ) {
            break;
        }
        chunk.erase( underscore );
    }
    return matches( prefix_id ) ? std::optional<std::string>( prefix_id ) : std::nullopt;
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
        if( a.z_order != b.z_order ) {
            return a.z_order < b.z_order;
        }
        return a.entry->sort_y < b.entry->sort_y;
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
        return a.first < b.first || ( a.first == b.first && a.second->sort_y < b.second->sort_y );
    } );
}

void draw_subtile_preview_overlays(
    const SDL_Renderer_Ptr &renderer, const GeometryRenderer_Ptr &geometry,
    const vehicle &veh, const point_rel_ms &cursor_vp_mount, const int cpart,
    const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection,
    const point &center_px, const int tile_width, const int tile_height )
{
    if( selection ) {
        const point sel_cell( std::max( 1, tile_width / 4 ), std::max( 1, tile_height / 4 ) );
        const point sel_origin = center_px + point( tile_width / 2, tile_height / 2 ) - sel_cell / 2;
        const SDL_Rect area = cata_tiles::vehicle_preview_selection_rect(
                                  selection->first, selection->second, cursor_vp_mount,
                                  sel_origin, sel_cell );
        SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
        GetRenderDrawBlendMode( renderer, saved_blend );
        SDL_Color saved_color{ 0, 0, 0, 255 };
        SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                                &saved_color.a );
        on_out_of_scope restore_overlay( [&renderer, saved_blend, saved_color]() {
            SetRenderDrawBlendMode( renderer, saved_blend );
            SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b,
                                saved_color.a );
        } );
        SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
        geometry->rect( renderer, area, SDL_Color{ 64, 160, 255, 72 } );
        SetRenderDrawColor( renderer, 96, 192, 255, 255 );
        RenderDrawRect( renderer, &area );
    }

    const int cell_w = std::max( 4, tile_width / 4 );
    const int cell_h = std::max( 4, tile_height / 4 );
    const point ctr = center_px + point( tile_width / 2, tile_height / 2 );
    const SDL_Rect cell_rect{ ctr.x - cell_w / 2, ctr.y - cell_h / 2, cell_w, cell_h };
    SDL_BlendMode saved_blend = SDL_BLENDMODE_NONE;
    GetRenderDrawBlendMode( renderer, saved_blend );
    SDL_Color saved_color{ 0, 0, 0, 255 };
    SDL_GetRenderDrawColor( renderer.get(), &saved_color.r, &saved_color.g, &saved_color.b,
                            &saved_color.a );
    on_out_of_scope restore_cursor( [&renderer, saved_blend, saved_color]() {
        SetRenderDrawBlendMode( renderer, saved_blend );
        SetRenderDrawColor( renderer, saved_color.r, saved_color.g, saved_color.b, saved_color.a );
    } );
    SetRenderDrawBlendMode( renderer, SDL_BLENDMODE_BLEND );
    if( cpart >= 0 && cpart < veh.part_count() ) {
        const point esz = veh.effective_sub_size( veh.part( cpart ) );
        const int fp_w = std::max( cell_w, esz.y * cell_w );
        const int fp_h = std::max( cell_h, esz.x * cell_h );
        const SDL_Rect fp_rect{ ctr.x - fp_w / 2, ctr.y - fp_h / 2, fp_w, fp_h };
        SetRenderDrawColor( renderer, 80, 210, 255, 210 );
        RenderDrawRect( renderer, &fp_rect );
    }
    geometry->rect( renderer, cell_rect, SDL_Color{ 255, 225, 40, 72 } );
    SetRenderDrawColor( renderer, 255, 235, 60, 255 );
    RenderDrawRect( renderer, &cell_rect );
}

} // namespace

void capture_subtile_vpart( const optional_vpart_position &ovp, const tile_render_info &tri,
                          tile_render_info::sprite *const var,
                          const std::optional<RGBColor> &tint )
{
    const vehicle &veh = ovp->vehicle();
    const tripoint_rel_ms &world_rel = veh.part( ovp->part_index() ).precalc[0];
    const vpart_display vd = veh.get_display_of_world_tile( world_rel );
    if( vd.id.is_null() ) {
        return;
    }
    const int subtile = vd.is_open ? open_ : vd.is_broken ? broken : 0;
    const int rot4 = angle_to_dir4( veh.face.dir() - 270_degrees );
    var->set_vpart_content( vd.id, subtile, rot4, vd.variant.id, vd.carried_furn,
                            vd.has_cargo, tint );
    var->subtile_vparts = veh.get_subtile_sprites(
                              world_rel, !veh.is_passenger( get_player_character() ) );
    for( vehicle_part_sprite &entry : var->subtile_vparts ) {
        entry.sort_y = static_cast<float>( tri.view.pos.y() ) + entry.offset_y;
    }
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
    int z_order = entry.z_order * 10;
    if( !entry.id.is_valid() ) {
        return z_order;
    }
    const vpart_info &info = entry.id.obj();
    if( info.has_flag( VPFLAG_LIGHT ) ) {
        z_order = std::max( z_order, vpart_location_center->z_order * 10 ) + 4;
    } else if( info.has_flag( "ENGINE_HOOD" ) ) {
        ++z_order;
    } else if( info.has_flag( VPFLAG_OPENABLE ) && info.has_flag( VPFLAG_OBSTACLE ) ) {
        z_order += 2;
    } else if( info.has_flag( "HALF_BOARD" ) || info.has_flag( "FULL_BOARD" ) ||
               info.has_flag( VPFLAG_WINDOW ) ) {
        z_order += 3;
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
    if( entry.subtile >= 0 &&
        entry.subtile < static_cast<int>( tile_lookup_frame::subtile_keys.size() ) &&
        resolved->tile().multitile ) {
        const std::string &state = tile_lookup_frame::subtile_keys[entry.subtile];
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
    pending_part_exact_angle_deg_ = entry.exact_angle_deg;
    pending_part_offset_ = point( static_cast<int>( std::lround( entry.offset_x * tw ) ),
                                  static_cast<int>( std::lround( entry.offset_y * th ) ) );
    pending_part_scale_x_ = entry.scale_x;
    pending_part_scale_y_ = entry.scale_y;
    const bool ret = draw_from_id_string(
                         tile->first, TILE_CATEGORY::VEHICLE_PART, empty_string, p,
                         entry.subtile, entry.rotation, ll, nv_goggles_activated,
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

void cata_tiles::flush_subtile_pass_for_z()
{
    m_deferring_subtile_pass = false;
    if( m_deferred_subtile_tiles.empty() && m_deferred_subtile_critters.empty() ) {
        return;
    }
    const bool prev_collecting_glide = m_collecting_glide_critters;
    m_collecting_glide_critters = false;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;
    m_cur_tint = nullptr;
    std::vector<deferred_subtile_item> non_roof_items;
    std::vector<deferred_subtile_item> roof_items;
    for( const deferred_subtile_tile &dt : m_deferred_subtile_tiles ) {
        const tile_render_info::sprite &cap = std::get<tile_render_info::sprite>( dt.tile->var );
        for( const vehicle_part_sprite &entry : cap.subtile_vparts ) {
            ( entry.is_roof ? roof_items : non_roof_items ).push_back(
            { &dt, &entry, subtile_vpart_z_order( entry ) } );
        }
    }
    sort_deferred_subtile_items( non_roof_items );
    sort_deferred_subtile_items( roof_items );

    std::map<tripoint_bub_ms, int> subtile_heights;
    const auto draw_vpart_layers = [this, &subtile_heights](
    const std::vector<deferred_subtile_item> &items, const bool roof ) {
        for( size_t first = 0; first < items.size(); ) {
            size_t last = first + 1;
            while( last < items.size() && items[last].z_order == items[first].z_order ) {
                ++last;
            }
            for( const subtile_vpart_pass pass : {
                     subtile_vpart_pass::background, subtile_vpart_pass::foreground
                 } ) {
                for( size_t i = first; i < last; ++i ) {
                    const deferred_subtile_item &it = items[i];
                    m_cur_tile = it.src->tile;
                    const tripoint_bub_ms &pos = it.src->tile->view.pos;
                    int h3d = it.src->height_3d;
                    const auto hit = subtile_heights.find( pos );
                    if( roof && hit != subtile_heights.end() ) {
                        h3d = std::max( h3d, hit->second );
                    }
                    if( draw_subtile_vpart_entry( *it.entry, pos, it.src->ll, h3d, pass ) &&
                        !roof && pass == subtile_vpart_pass::foreground ) {
                        auto [iter, inserted] = subtile_heights.emplace( pos, h3d );
                        if( !inserted ) {
                            iter->second = std::max( iter->second, h3d );
                        }
                    }
                }
            }
            first = last;
        }
    };
    draw_vpart_layers( non_roof_items, false );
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
    draw_vpart_layers( roof_items, true );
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
    if( !is_isometric() && pending_part_exact_angle_deg_ ) {
        if( sprite_count <= 1 ) {
            geometry_input.exact_angle_deg = pending_part_exact_angle_deg_;
        } else if( rotate_sprite ) {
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
        if( sprite_count >= 2 && ( sprite_num % 2 ) == 1 ) {
            geometry_input.scale_x = pending_part_scale_y_;
            geometry_input.scale_y = pending_part_scale_x_;
        } else {
            geometry_input.scale_x = pending_part_scale_x_;
            geometry_input.scale_y = pending_part_scale_y_;
        }
    }
}

std::optional<point_rel_ms> cata_tiles::vehicle_preview_click_delta(
    const catacurses::window &w_disp, const vehicle &veh, const point &coord_px )
{
    if( is_isometric() ) {
        return std::nullopt;
    }
    const window_dimensions dim = get_window_dimensions( w_disp );
    const point win_px_beg = dim.window_pos_pixel;
    const point win_px_size = dim.window_size_pixel / get_scaling_factor();
    const half_open_rectangle<point> bounds( win_px_beg, win_px_beg + win_px_size );
    if( !bounds.contains( coord_px ) ) {
        return std::nullopt;
    }
    const int saved_zoom = g->get_zoom();
    on_out_of_scope restore_scale( [this, saved_zoom]() {
        set_draw_scale( saved_zoom );
    } );
    set_draw_scale( veh.is_subtile() ? 24 : 16 );
    const point step_px = veh.is_subtile()
                          ? point( std::max( 1, tile_width / 4 ), std::max( 1, tile_height / 4 ) )
                          : point( std::max( 1, tile_width ), std::max( 1, tile_height ) );
    const point win_center = win_px_beg + win_px_size / 2;
    const point diff = coord_px - win_center;
    return point_rel_ms(
               divide_round_down( diff.x + step_px.x / 2, step_px.x ),
               divide_round_down( diff.y + step_px.y / 2, step_px.y ) );
}

bool cata_tiles::draw_subtile_vehicle_preview(
    const catacurses::window &w_disp, const vehicle &veh,
    const point_rel_ms &cursor_vp_mount, int &cpart,
    const std::optional<std::pair<point_rel_ms, point_rel_ms>> &selection, const int deck,
    const point &win_px_beg, const point &win_px_size )
{
    ( void )w_disp;
    // Scale preview up slightly so 0.125m parts are clear in the workshop pane
    const int subtile_preview_scale = 24;
    set_draw_scale( subtile_preview_scale );
    const int tw = tileset_ptr->get_tile_width();
    const int th = tileset_ptr->get_tile_height();
    const point center_px = win_px_beg + ( win_px_size - point( tile_width, tile_height ) ) / 2;
    op = center_px;
    constexpr int subtile_step = 4; // 1 mount step = 1/8 tile = tw / 4 px at zoomed preview
    int center_part = -1;
    for( int part_idx = 0; part_idx < veh.part_count(); ++part_idx ) {
        const vehicle_part &vp = veh.part( part_idx );
        if( vp.removed || vp.is_fake || vp.hidden || vp.mount_level != deck ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        const point_rel_ms q_sub = ( vp.mount + cursor_vp_mount ).rotate( 3 );
        const point cell( divide_round_down( q_sub.x(), subtile_step ),
                          divide_round_down( q_sub.y(), subtile_step ) );
        const tripoint_bub_ms screen_tile( tripoint( cell, 0 ) );
        const point remainder = q_sub.raw() - cell * subtile_step;
        restore_on_out_of_scope restore_tint( pending_part_tint_ );
        restore_on_out_of_scope restore_off( pending_part_offset_ );
        restore_on_out_of_scope restore_sx( pending_part_scale_x_ );
        restore_on_out_of_scope restore_sy( pending_part_scale_y_ );
        pending_part_offset_ = point( remainder.x * tw / subtile_step,
                                      remainder.y * th / subtile_step );
        const point eff_sz = vpi.has_flag( "SELECTABLE_ORIENTATION" ) ? vpi.sub_size :
                             veh.effective_sub_size( vp );
        pending_part_scale_x_ = std::clamp( static_cast<float>( eff_sz.y ) / 4.0f, 0.25f, 2.5f );
        pending_part_scale_y_ = std::clamp( static_cast<float>( eff_sz.x ) / 4.0f, 0.25f, 2.5f );
        if( get_option<bool>( "VEHICLE_PART_COLOR" ) ) {
            pending_part_tint_ = vp.has_custom_color() ? vp.get_color( true ).fg
                                 : vpi.default_tint_color;
        }
        const int subtile = ( vp.open && vpi.has_flag( VPFLAG_OPENABLE ) ) ? open_
                            : ( vp.is_broken() ? broken : 0 );
        int height_3d = 0;
        draw_from_id_string( "vp_" + vpi.id.str(), TILE_CATEGORY::VEHICLE_PART, empty_string,
                             screen_tile, subtile, vpi.has_flag( "SELECTABLE_ORIENTATION" ) ?
                             angle_to_dir4( vp.direction ) : 0, lit_level::LIT, false, height_3d,
                             0, vp.variant );
        if( vpi.has_flag( VPFLAG_CARGO ) && !veh.get_items( vp ).empty() ) {
            draw_item_highlight( screen_tile, height_3d );
        }
        if( q_sub == point_rel_ms::zero ) {
            center_part = part_idx;
        }
    }
    cpart = center_part;
    flush_sprite_shader_for_untextured_draw();
    draw_subtile_preview_overlays( renderer, geometry, veh, cursor_vp_mount, cpart, selection,
                                   center_px, tile_width, tile_height );
    return true;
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
    const map &here, const tripoint_bub_ms &p, const lit_level ll, const int height_3d,
    const std::array<bool, 5> &invisible, point &off )
{
    if( !monster_override.empty() ) {
        return false;
    }
    bool near_subtile = false;
    bool inside_subtile = false;
    float subtile_sort_y = static_cast<float>( p.y() );
    if( const optional_vpart_position ovp = here.veh_at( p );
        ovp && ovp->vehicle().is_subtile() ) {
        near_subtile = true;
        const vehicle &veh = ovp->vehicle();
        const Creature *crit = get_creature_tracker().creature_at( p );
        const Character *ch = crit ? crit->as_character() : nullptr;
        const int p_idx = ch ? veh.find_passenger_part( *ch ) : -1;
        if( p_idx >= 0 ) {
            inside_subtile = true;
            const vehicle_part &pvp = veh.part( p_idx );
            const double dx = pvp.world_offset[0].x - pvp.precalc[0].x();
            const double dy = pvp.world_offset[0].y - pvp.precalc[0].y();
            subtile_sort_y = static_cast<float>( p.y() + dy );
            if( is_isometric() ) {
                off.x += static_cast<int>( std::lround( ( dx - dy ) * tile_width * 0.5 ) );
                off.y += static_cast<int>( std::lround( ( dx + dy ) * tile_width * 0.25 ) );
            } else {
                off.x += static_cast<int>( std::lround( dx * tile_width ) );
                off.y += static_cast<int>( std::lround( dy * tile_height ) );
            }
        }
    }
    if( m_deferring_subtile_pass && !near_subtile ) {
        for( const tripoint_bub_ms &nb : here.points_in_radius( p, 1 ) ) {
            if( nb == p ) {
                continue;
            }
            const optional_vpart_position nvp = here.veh_at( nb );
            if( nvp && nvp->vehicle().is_subtile() ) {
                near_subtile = true;
                break;
            }
        }
    }
    if( m_deferring_subtile_pass && near_subtile ) {
        m_deferred_subtile_critters.push_back( { p, ll, height_3d, invisible, subtile_sort_y, inside_subtile } );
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
