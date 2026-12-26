#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_distant.h"
#include "legacy_frontends/sdl/cata_tiles_internal.h"
#include "legacy_frontends/sdl/render_world_snapshot.h"

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>

#include "domains/map/level_cache.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/game_constants.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sprite_command_frame.h"

namespace
{

void build_upper_wall_neighbor_invisible( const map &here, const visibility_variables &cache,
        const tripoint_bub_ms &pos, const point &min_visible,
        const point &max_visible, std::array<bool, 5> &invisible )
{
    for( int i = 0; i < 4; ++i ) {
        const tripoint_bub_ms np = pos + neighborhood[i];
        const bool out_of_view = np.y() < min_visible.y || np.y() > max_visible.y ||
                                 np.x() < min_visible.x || np.x() > max_visible.x;
        invisible[i + 1] = out_of_view ||
                           ccb::domains::maps::get_visibility(
                               here, here.apparent_light_on_wall_at( np, cache ),
                               cache ) != visibility_type::CLEAR;
    }
}

tile_render_info build_upper_wall_entry( const map &here, const visibility_variables &cache,
        const tripoint_bub_ms &pos, const lit_level ll,
        const point &min_visible, const point &max_visible )
{
    std::array<bool, 5> invisible{};
    build_upper_wall_neighbor_invisible( here, cache, pos, min_visible, max_visible, invisible );

    const ter_id &cap_t = here.ter( pos );
    int cap_subtile = 0;
    int cap_rotation = 0;
    const std::bitset<NUM_TERCONN> &connect_group = cap_t.obj().connect_to_groups;
    const std::bitset<NUM_TERCONN> &rotate_group = cap_t.obj().rotate_to_groups;
    if( connect_group.any() ) {
        const uint8_t connections = ccb::domains::maps::get_known_connections(
                                        here, pos, connect_group, {}, true );
        const uint8_t rotation_targets = ccb::domains::maps::get_known_rotates_to(
                                             here, pos, rotate_group, {} );
        ccb::domains::maps::get_rotation_and_subtile( connections, rotation_targets, cap_rotation,
                cap_subtile );
    } else {
        ccb::domains::maps::get_terrain_orientation( here, pos, cap_rotation, cap_subtile, {},
                invisible, rotate_group );
    }
    tile_render_info::sprite sprite_var{ ll, invisible };
    sprite_var.set_ter_content( cap_t, cap_subtile, cap_rotation );
    return tile_render_info{ tile_render_info::tile_view_data{ pos },
                             tile_render_info::tile_render_scratch{},
                             sprite_var };
}

bool should_capture_upper_wall( const map &here, const visibility_variables &cache,
                                const level_cache &wall_cache, const tripoint_bub_ms &pos,
                                const point &you_pos_xy, const point &min_visible,
                                const point &max_visible, lit_level &out_ll )
{
    if( !here.inbounds( pos ) || pos.y() < min_visible.y || pos.y() > max_visible.y ||
        pos.x() < min_visible.x || pos.x() > max_visible.x ) {
        return false;
    }
    const point delta = pos.xy().raw() - you_pos_xy;
    if( delta.x * delta.x + delta.y * delta.y > MAX_VIEW_DISTANCE * MAX_VIEW_DISTANCE ||
        wall_cache.floor_blocked_seen_cache[pos.x()][pos.y()] <= 0.0f ||
        !here.has_wall_surface( pos ) ) {
        return false;
    }
    out_ll = here.apparent_light_on_wall_at( pos, cache );
    return ccb::domains::maps::get_visibility( here, out_ll, cache ) == visibility_type::CLEAR;
}

} // namespace

void cata_tiles::capture_upper_wall_zlevel( map &here, const sim_viewport_proj &proj,
        const visibility_variables &cache,
        const int zlevel, const half_open_rectangle<point> &range,
        const point &you_pos_xy, const point &min_visible,
        const point &max_visible )
{
    const level_cache &wall_cache = here.access_cache( zlevel );
    for( int row = range.p_min.y; row < range.p_max.y; ++row ) {
        for( int col = range.p_min.x; col < range.p_max.x; ++col ) {
            const std::optional<point> temp = proj.tile_to_player( { col, row } );
            if( !temp.has_value() ) {
                continue;
            }
            const tripoint_bub_ms pos( point_bub_ms( *temp ), zlevel );
            lit_level ll = lit_level::BLANK;
            if( !should_capture_upper_wall( here, cache, wall_cache, pos, you_pos_xy,
                                            min_visible, max_visible, ll ) ) {
                continue;
            }
            upper_wall_points_[zlevel][row].emplace_back(
                build_upper_wall_entry( here, cache, pos, ll, min_visible, max_visible ) );
        }
    }
}

void cata_tiles::capture_upper_wall_points( map &here, const sim_viewport_proj &proj,
        const visibility_variables &cache,
        const tripoint_bub_ms &center, const int width, const int height,
        const point &you_pos_xy, const point &min_visible,
        const point &max_visible, const half_open_rectangle<point> &top_any_tile_range )
{
    upper_wall_points_.set_first_z( here.min_z() );
    upper_wall_points_.soft_clear();
    if( !proj.iso ) {
        upper_wall_points_shared_.reset();
        return;
    }
    const half_open_rectangle<point> base_top = proj.any_tile_range( { width, height }, 0 );
    const point pad_min = base_top.p_min - top_any_tile_range.p_min;
    const point pad_max = top_any_tile_range.p_max - base_top.p_max;
    for( int zlevel = center.z() + 1; zlevel <= here.max_z(); ++zlevel ) {
        const int dz = zlevel - center.z();
        half_open_rectangle<point> range = proj.any_tile_range( { width, height }, dz );
        range.p_min -= pad_min;
        range.p_max += pad_max;
        capture_upper_wall_zlevel( here, proj, cache, zlevel, range, you_pos_xy, min_visible, max_visible );
    }
    auto shared = std::make_shared<draw_points_cache_t>();
    shared->copy_from( upper_wall_points_ );
    upper_wall_points_shared_ = std::move( shared );
}

void cata_tiles::draw_upper_wall_points_pass( const render_world_snapshot &snap, int &cur_zlevel,
        const tripoint_bub_ms &center, const int width, const int height,
        const half_open_rectangle<point> &top_any_tile_range,
        sprite_command_frame &command_frame, bool &draw_aborted )
{
    m_zlev_tint_bound = false;
    if( !is_isometric() || !snap.upper_wall_points ) {
        return;
    }
    const half_open_rectangle<point> base_top = get_window_any_tile_range( { width, height }, 0 );
    const point pad_min = base_top.p_min - top_any_tile_range.p_min;
    const point pad_max = top_any_tile_range.p_max - base_top.p_max;
    for( ; cur_zlevel <= snap.header.max_z && !draw_aborted; ++cur_zlevel ) {
        const int dz = cur_zlevel - center.z();
        half_open_rectangle<point> range = get_window_any_tile_range( { width, height }, dz );
        range.p_min -= pad_min;
        range.p_max += pad_max;
        lit_ground_dy = divide_round_down( -dz * zlevel_height * tile_width,
                                           tileset_ptr->get_tile_width() );
        lit_level_height_3d = dz * zlevel_height;
        for( int row = range.p_min.y; row < range.p_max.y; ++row ) {
            if( renderer_should_abort_frame() || command_frame.order().cancelled() ) {
                draw_aborted = true;
                break;
            }
            const draw_points_cache_t::row_vec *points =
                ( *snap.upper_wall_points )[cur_zlevel].find( row );
            if( !points ) {
                continue;
            }
            for( const std::size_t index : points->sprite_indices() ) {
                const tile_render_info &p = ( *points )[index];
                const tile_render_info::sprite &var = std::get<tile_render_info::sprite>( p.var );
                int h3d = dz * zlevel_height;
                m_cur_tile = &p;
                m_cur_bounds = nullptr;
                m_cur_tint_sprites = nullptr;
                m_cur_tint = nullptr;
                draw_terrain( p.view.pos, var.ll, h3d, var.invisible );
            }
        }
    }
    m_cur_tile = nullptr;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;
    m_cur_tint = nullptr;
}

#endif // TILES
