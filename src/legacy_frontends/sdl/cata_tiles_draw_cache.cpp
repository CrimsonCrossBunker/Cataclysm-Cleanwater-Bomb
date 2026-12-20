#if defined(TILES)

#include "legacy_frontends/sdl/cata_tiles_internal.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_set>
#include <vector>

#include "avatar.h"
#include "domains/character/character.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/mtype.h"
#include "domains/creatures/scent_map.h"
#include "domains/game/action.h"
#include "domains/map/level_cache.h"
#include "domains/map/lightmap.h"
#include "domains/map/map.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/map/mapdata.h"
#include "domains/map/trap.h"
#include "domains/npc/npc.h"
#include "domains/npc/npc_attack.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/profiling.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_autopilot_planner.h"
#include "domains/worldgen/weather.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/sdl/cata_tiles_snow_water.h"
#include "legacy_frontends/sdl/draw_cache_rebuild_guard.h"
#include "legacy_frontends/sdl/frame_clock.h"
#include "legacy_frontends/sdl/frame_profiler.h"
#include "legacy_frontends/sdl/sdl_renderer_recovery.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "legacy_frontends/sdl/smooth_entities.h"
#include "legacy_frontends/sdl/sprite_command_frame.h"
#include "legacy_frontends/sdl/tile_lookup.h"

namespace
{

int autopilot_overlay_color_to_curses(
    const ccb::domains::vehicles::autopilot::autodrive_overlay_color c )
{
    using color_t = ccb::domains::vehicles::autopilot::autodrive_overlay_color;
    switch( c ) {
        case color_t::red:
            return catacurses::red;
        case color_t::green:
            return catacurses::green;
        case color_t::yellow:
            return catacurses::yellow;
        case color_t::bright_yellow:
            return 8 + catacurses::yellow;
        case color_t::cyan:
            return catacurses::cyan;
        case color_t::white:
            return catacurses::white;
    }
    return catacurses::white;
}

void capture_vehicle_ai_overlays( const cata_tiles &tiles, map &here,
                                  std::multimap<point, formatted_text> &overlay_strings )
{
    if( !g->display_overlay_state( ACTION_DISPLAY_VEHICLE_AI ) ) {
        return;
    }
    for( const wrapped_vehicle &elem : here.get_vehicles() ) {
        const vehicle &veh = *elem.v;
        const point_bub_ms veh_pos = veh.pos_bub( here ).xy();
        for( const auto &overlay_data : ccb::domains::vehicles::autopilot::get_debug_overlay_data( veh ) ) {
            const point_bub_ms pt = veh_pos + std::get<0>( overlay_data );
            const int color = autopilot_overlay_color_to_curses( std::get<1>( overlay_data ) );
            overlay_strings.emplace( tiles.player_to_screen( pt ),
                                     formatted_text( std::get<2>( overlay_data ), color,
                                             text_alignment::left ) );
        }
    }
}

void append_temperature_overlay( const cata_tiles &tiles, const tripoint_bub_ms &pos,
                                 std::multimap<point, formatted_text> &overlay_strings_cache )
{
    const units::temperature temp_value = get_weather().get_temperature( pos );
    const float celsius_temp = units::to_celsius( temp_value );
    const short bold = 8;
    short color = catacurses::blue + bold;
    if( celsius_temp > 40 ) {
        color = catacurses::red;
    } else if( celsius_temp > 25 ) {
        color = catacurses::yellow + bold;
    } else if( celsius_temp > 10 ) {
        color = catacurses::green + bold;
    } else if( celsius_temp > 0 ) {
        color = catacurses::white + bold;
    } else if( celsius_temp > -10 ) {
        color = catacurses::cyan + bold;
    }
    std::string temp_str;
    const std::string unit = get_option<std::string>( "USE_CELSIUS" );
    if( unit == "celsius" ) {
        temp_str = string_format( "%.0f", celsius_temp );
    } else if( unit == "kelvin" ) {
        temp_str = string_format( "%.0f", units::to_kelvin( temp_value ) );
    } else {
        temp_str = string_format( "%.0f", units::to_fahrenheit( temp_value ) );
    }
    overlay_strings_cache.emplace( tiles.player_to_screen( pos.xy() ),
                                   formatted_text( temp_str, color, text_alignment::left ) );
}

void append_snow_depth_overlay( const cata_tiles &tiles, const map &here,
                                const tripoint_bub_ms &pos,
                                std::multimap<point, formatted_text> &overlay_strings_cache )
{
    const double snow_mm = get_weather().get_snow_depth_mm(
                               project_to<coords::omt>( here.get_abs( pos ) ) );
    short color = catacurses::dark_gray;
    const short bold = 8;
    switch( classify_snow( snow_mm ) ) {
        case snow_cover::deep:
            color = catacurses::white + bold;
            break;
        case snow_cover::medium:
            color = catacurses::cyan + bold;
            break;
        case snow_cover::light:
            color = catacurses::green + bold;
            break;
        case snow_cover::none:
            break;
    }
    overlay_strings_cache.emplace( tiles.player_to_screen( pos.xy() ),
                                   formatted_text( string_format( "%.0f", snow_mm ), color,
                                           text_alignment::left ) );
}

void append_debug_color_block( const cata_tiles &tiles, const tripoint_bub_ms &pos,
                               const point &quarter_tile, const int color_hue,
                               const std::string &text,
                               color_block_overlay_container &color_blocks_cache,
                               std::multimap<point, formatted_text> &overlay_strings_cache )
{
    static std::vector<SDL_Color> lighting_colors;
    if( lighting_colors.empty() ) {
        const SDL_Color white = { 255, 255, 255, 255 };
        const SDL_Color blue = { 0, 0, 255, 255 };
        lighting_colors = color_linear_interpolate( white, blue, 9 );
    }
    const point tile_pos = tiles.player_to_screen( pos.xy() );
    SDL_Color color = lighting_colors[std::min( std::max( 0, color_hue ), 10 )];
    color.a = 100;
    color_blocks_cache.first = SDL_BLENDMODE_BLEND;
    color_blocks_cache.second.emplace( tile_pos, color );
    overlay_strings_cache.emplace( tile_pos + quarter_tile,
                                   formatted_text( text, catacurses::black, direction::NORTH ) );
}

bool resolve_rebuild_visibility( map &here, const avatar &you, const level_cache &ch2,
                                 const tripoint_bub_ms &pos, const bool outside_view,
                                 const bool has_override, lit_level &ll,
                                 std::array<bool, 5> &invisible )
{
    if( outside_view ) {
        if( you.has_memory_at( here.get_abs( pos ) ) ) {
            ll = lit_level::MEMORIZED;
            invisible[0] = true;
            return true;
        }
        if( has_override ) {
            ll = lit_level::DARK;
            invisible[0] = true;
            return true;
        }
        return false;
    }
    ll = ch2.visibility_cache[pos.x()][pos.y()];
    return true;
}

void collect_npc_attack_ratings( std::map<tripoint_bub_ms, int> &out_map, int &out_max )
{
    out_max = 0;
    if( !g->display_overlay_state( ACTION_DISPLAY_NPC_ATTACK_POTENTIAL ) ) {
        return;
    }
    out_map = display_npc_attack_potential();
    for( const std::pair<const tripoint_bub_ms, int> &pair : out_map ) {
        out_max = std::max( pair.second, out_max );
    }
}

void populate_creature_sets( std::unordered_set<tripoint_bub_ms> &positions,
                             std::unordered_set<point_bub_ms> &columns )
{
    positions.clear();
    columns.clear();
    for( Creature &cr : g->all_creatures() ) {
        const tripoint_bub_ms cpos = cr.pos_bub();
        positions.insert( cpos );
        columns.insert( cpos.xy() );
    }
}

} // namespace

std::map<tripoint_bub_ms, int> display_npc_attack_potential()
{
    avatar &you = get_avatar();
    npc avatar_as_npc;
    std::ostringstream os;
    JsonOut jsout( os );
    jsout.write( you );
    JsonValue jsin = json_loader::from_string( os.str() );
    jsin.read( avatar_as_npc );
    avatar_as_npc.regen_ai_cache();
    avatar_as_npc.evaluate_best_attack( nullptr );
    std::map<tripoint_bub_ms, int> effectiveness_map;
    std::vector<npc_attack_rating> effectiveness =
        avatar_as_npc.get_current_attack()->all_evaluations( avatar_as_npc, nullptr );
    for( const npc_attack_rating &effectiveness_at_point : effectiveness ) {
        if( effectiveness_at_point.value() ) {
            effectiveness_map[effectiveness_at_point.target()] = *effectiveness_at_point.value();
        }
    }
    return effectiveness_map;
}

// NOLINTNEXTLINE(readability-function-size)
void cata_tiles::draw( const point &dest, const tripoint_bub_ms &center, int width, int height,
                       std::multimap<point, formatted_text> &overlay_strings,
                       color_block_overlay_container &color_blocks )
{
    display_buffer_draw_scope draw_scope;
    if( display_buffer_scope_is_invalid() || !g || tile_width == 0 || tile_height == 0 ) {
        return;
    }
    CATA_PROFILE_SCOPE_NAMED( "tiles.draw" );
    ccb::frame_clock::scoped_frame_tick frame_tick;
    tileset_ptr->trim_tinted_tiles();
    std::optional<int> invalid_silhouette_sprite;
    has_animated_tiles_ = false;
    restore_on_out_of_scope restore_tile_binding( m_cur_tile );
    restore_on_out_of_scope restore_bounds_binding( m_cur_bounds );
    restore_on_out_of_scope restore_tint_binding( m_cur_tint_sprites );
    m_cur_tile = nullptr;
    m_cur_bounds = nullptr;
    m_cur_tint_sprites = nullptr;
    advance_all_transient_effects();

    tile_lookup_frame lookup( tileset_ptr, season_of_year( calendar::turn ), true,
                              foliage_season_of_year( calendar::turn ) );
    restore_on_out_of_scope restore_lookup( lookup_frame_ );
    lookup_frame_ = &lookup;
    sprite_command_frame command_frame( tileset_ptr );
    restore_on_out_of_scope restore_commands( command_frame_ );
    command_frame_ = &command_frame;

    {
        SDL_Rect clipRect = { dest.x, dest.y, width, height };
        RenderSetClipRect( renderer, &clipRect );
        flush_sprite_shader_for_untextured_draw();
        geometry->rect( renderer, clipRect, SDL_Color{ 0, 0, 0, 255 } );
    }

    init_light();
    map &here = get_map();
    tile_layer_view layer_capture{ std::string{}, TILE_CATEGORY::NONE, std::string{}, center,
                                   0, 0, lit_level::LIT, false, here.get_abs( center ) };
    restore_on_out_of_scope restore_layer_capture( layer_capture_ );
    layer_capture_ = &layer_capture;
    const visibility_variables &cache = here.get_visibility_variables_cache();

    o = is_isometric() ? center.xy().raw() : center.xy().raw() - point( POSX, POSY );
    op = dest;
    apply_smooth_terrain_camera( here.get_abs( center ), width, height, dest );
    const point s = get_window_base_tile_counts( point( width, height ) );
    screentile_width = s.x;
    screentile_height = s.y;
    CATA_PROFILE_PLOT( "tiles.tile_width_px", static_cast<int64_t>( tile_width ) );
    CATA_PROFILE_PLOT( "tiles.viewport_slots",
                       static_cast<int64_t>( s.x ) * static_cast<int64_t>( s.y ) );

    avatar &you = get_avatar();
    const tripoint_bub_ms you_pos = ccb::domains::maps::observer_position( here, you );
    const point min_visible( you_pos.x() % SEEX, you_pos.y() % SEEY );
    const point max_visible( ( you_pos.x() % SEEX ) + ( MAPSIZE - 1 ) * SEEX,
                             ( you_pos.y() % SEEY ) + ( MAPSIZE - 1 ) * SEEY );
    const int draw_min_z = std::max( you_pos.z() - ccb::domains::maps::observer_z_range( here, you ),
                                     here.min_z() );
    const bool underwater_view = you.is_underwater();

    std::vector<half_open_rectangle<point>> z_any_tile_range;
    point screen_min = min_visible;
    point screen_max = max_visible;
    setup_draw_viewport_and_memory( center, width, height, z_any_tile_range, min_visible,
                                    max_visible, screen_min, screen_max, underwater_view,
                                    op - dest );

    auto vision_cache = ccb::domains::character::get_vision_modes( you );
    nv_goggles_activated = vision_cache[NV_GOGGLES];
    std::map<tripoint_bub_ms, int> npc_attack_rating_map;
    int max_npc_effectiveness = 0;
    collect_npc_attack_ratings( npc_attack_rating_map, max_npc_effectiveness );

    const half_open_rectangle<point> &top_any_tile_range = z_any_tile_range.front();
    const half_open_rectangle<point> &bottom_any_tile_range = z_any_tile_range.back();
    if( draw_cache_state_.dirty ) {
        const visibility_type offscreen_type = cache.u_is_boomered ?
                                               visibility_type::BOOMER_DARK : visibility_type::HIDDEN;
        rebuild_draw_cache_grid( here, you, cache, center, width, height, draw_min_z,
                                 min_visible, max_visible, top_any_tile_range, underwater_view,
                                 offscreen_type, npc_attack_rating_map, max_npc_effectiveness );
    }
    overlay_strings = overlay_strings_cache_;
    color_blocks = color_blocks_cache_;
    populate_creature_sets( m_creature_positions, m_creature_columns );

    const half_open_rectangle<point> light_fill_area = smooth_lighting::lightmap_fill_area(
            min_visible, max_visible, screen_min, screen_max );
    const bool lit_this_frame = begin_smooth_lighting( cache, light_fill_area, draw_min_z,
        center.z() );
    on_out_of_scope end_smooth_lighting( [this, lit_this_frame]() {
        smooth_lighting_active = false;
        lit_ground_dy = 0;
        lit_level_height_3d = 0;
        if( lit_this_frame ) {
            if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
                vp->end_lit();
            }
        }
    } );

    refresh_dynamic_draw_cache( center, draw_min_z, bottom_any_tile_range.p_min.y,
                                top_any_tile_range.p_max.y );
    bool draw_aborted = false;
    draw_z_levels_and_overlays( here, center, width, height, top_any_tile_range,
                                z_any_tile_range, command_frame, draw_aborted,
                                invalid_silhouette_sprite );
    ( void )draw_aborted;
    draw_post_layer_animations( you, center, top_any_tile_range, overlay_strings );

    RenderSetClipRect( renderer, nullptr );
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            draw_scope.abort_unbind();
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw: variant_pass flush failed at end of frame; renderer in undefined state" );
        }
    }
}

void cata_tiles::apply_smooth_terrain_camera(
    const tripoint_abs_ms &center_abs, const int width, const int height, const point &dest )
{
    ( void )dest;
    if( !tileset_ptr ) {
        return;
    }
    const int base_tw = tileset_ptr->get_tile_width();
    const int base_th = tileset_ptr->get_tile_height();
    const int pixelscale = tileset_ptr->get_tile_pixelscale();
    const smooth_zoom_step zoom_step = advance_smooth_terrain_zoom( base_tw, base_th, pixelscale );
    if( zoom_step.just_finished ) {
        set_draw_scale( zoom_step.target_scale );
        if( g ) {
            g->mark_main_ui_adaptor_resize();
            g->invalidate_main_ui_adaptor();
        }
    } else if( zoom_step.animating ) {
        set_draw_scale_exact( zoom_step.scale );
    }

    if( zoom_step.animating || zoom_step.just_finished ) {
        const bool iso = is_isometric();
        const int final_tw = std::max( 1, base_tw * pixelscale * zoom_step.target_scale / 16 );
        const int final_th = std::max( 1, base_th * pixelscale * zoom_step.target_scale / 16 );
        const point cur_s = get_window_base_tile_counts( point( width, height ) );
        const point final_s = get_window_base_tile_counts(
                                  point( width, height ), point( final_tw, final_th ), iso );
        const point cur_c = iso
                            ? point( divide_round_down( ( cur_s.x / 2 - 1 ) * tile_width, 2 ) + tile_width / 2,
                                     divide_round_down( ( cur_s.y / 2 + 1 ) * tile_width, 4 ) - tile_height / 2 )
                            : point( POSX * tile_width + tile_width / 2, POSY * tile_height + tile_height / 2 );
        const int final_posx = ( width / std::max( 1, final_tw ) ) / 2;
        const int final_posy = ( height / std::max( 1, final_th ) ) / 2;
        const point final_c = iso
                              ? point( divide_round_down( ( final_s.x / 2 - 1 ) * final_tw, 2 ) + final_tw / 2,
                                       divide_round_down( ( final_s.y / 2 + 1 ) * final_tw, 4 ) - final_th / 2 )
                              : point( final_posx * final_tw + final_tw / 2, final_posy * final_th + final_th / 2 );
        if( zoom_step.animating ) {
            op += compute_smooth_terrain_zoom_center_offset( zoom_step, cur_c, final_c );
        } else {
            op += final_c - cur_c;
        }
    }
    op += advance_smooth_terrain_pan( center_abs, tile_width, tile_height, is_isometric() );
    smooth_entities_begin_frame( smooth_terrain_last_frame_info(),
                                 tile_width, tile_height, is_isometric() );
}

void cata_tiles::setup_draw_viewport_and_memory( const tripoint_bub_ms &center,
        const int width, const int height, std::vector<half_open_rectangle<point>> &z_any_tile_range,
        const point &min_visible, const point &max_visible,
        point &screen_min, point &screen_max, const bool underwater_view, const point &op_shift )
{
    map &here = get_map();
    avatar &you = get_avatar();
    const int num_ranges = is_isometric() ? 1 + ccb::domains::maps::observer_z_range( here, you ) : 1;
    z_any_tile_range.resize( num_ranges );
    for( int z = 0; z < num_ranges; ++z ) {
        z_any_tile_range[z] = get_window_any_tile_range( { width, height }, -z );
    }
    const bool smooth_enabled = !test_mode && get_option<bool>( "ANIMATIONS" ) &&
                                ( get_option<bool>( "SMOOTH_CAMERA" ) || get_option<bool>( "SMOOTH_ZOOM" ) ||
                                  get_option<bool>( "SMOOTH_ENTITIES" ) );
    point min_pad;
    point max_pad;
    compute_camera_overscan_pad( op_shift, tile_width, tile_height, is_isometric(),
                                 smooth_enabled, 64, min_pad, max_pad );
    if( min_pad != point::zero || max_pad != point::zero ) {
        for( half_open_rectangle<point> &range : z_any_tile_range ) {
            range.p_min -= min_pad;
            range.p_max += max_pad;
        }
    }
    const half_open_rectangle<point> &top_any_tile_range = z_any_tile_range.front();
    const half_open_rectangle<point> &bottom_any_tile_range = z_any_tile_range.back();
    cata_assert( top_any_tile_range.p_min.x == bottom_any_tile_range.p_min.x );
    cata_assert( top_any_tile_range.p_max.x == bottom_any_tile_range.p_max.x );
    cata_assert( top_any_tile_range.p_min.y >= bottom_any_tile_range.p_min.y );
    cata_assert( top_any_tile_range.p_max.y >= bottom_any_tile_range.p_max.y );

    const int min_col = top_any_tile_range.p_min.x;
    const int max_col = top_any_tile_range.p_max.x;
    const int min_row = bottom_any_tile_range.p_min.y;
    const int max_row = top_any_tile_range.p_max.y;

    point min_mm_reg = min_visible;
    point max_mm_reg = max_visible;
    if( is_isometric() ) {
        auto pick_tile = [this]( int c1, int c2, int r ) {
            std::optional<point> p = tile_to_player( { c1, r } );
            return p.has_value() ? p : tile_to_player( { c2, r } );
        };
        const std::optional<point> northmost = pick_tile( min_col, min_col + 1, min_row );
        const std::optional<point> southmost = pick_tile( max_col, max_col - 1, max_row );
        const std::optional<point> westmost = pick_tile( min_col, min_col + 1, max_row );
        const std::optional<point> eastmost = pick_tile( max_col, max_col - 1, min_row );
        if( northmost && southmost && westmost && eastmost ) {
            min_mm_reg = point( std::min( min_mm_reg.x, westmost->x ),
                                std::min( min_mm_reg.y, northmost->y ) );
            max_mm_reg = point( std::max( max_mm_reg.x, eastmost->x ),
                                std::max( max_mm_reg.y, southmost->y ) );
            screen_min = point( westmost->x, northmost->y );
            screen_max = point( eastmost->x, southmost->y );
        }
    } else {
        const std::optional<point> northwest = tile_to_player( { min_col, min_row } );
        const std::optional<point> southeast = tile_to_player( { max_col, max_row } );
        if( northwest && southeast ) {
            screen_min = *northwest;
            screen_max = *southeast;
            min_mm_reg = point( std::min( min_mm_reg.x, northwest->x ),
                                std::min( min_mm_reg.y, northwest->y ) );
            max_mm_reg = point( std::max( max_mm_reg.x, southeast->x ),
                                std::max( max_mm_reg.y, southeast->y ) );
        }
    }

    draw_cache_state_.observe( here, you.getID() );
    const point_rel_ms top_left( min_col, min_row );
    const point_rel_ms bottom_right( max_col, max_row );
    if( top_left != prev_top_left_ || bottom_right != prev_bottom_right_ || o != prev_o_ ||
        underwater_view != prev_underwater_ ) {
        set_draw_cache_dirty();
    }
    prev_top_left_ = top_left;
    prev_bottom_right_ = bottom_right;
    prev_o_ = o;
    prev_underwater_ = underwater_view;

    {
        CATA_PROFILE_SCOPE_NAMED( "tiles.map_memory_prepare" );
        ccb::domains::character::prepare_map_memory_region(
            you,
            here.get_abs( tripoint_bub_ms( min_mm_reg.x, min_mm_reg.y, center.z() ) ),
            here.get_abs( tripoint_bub_ms( max_mm_reg.x, max_mm_reg.y, center.z() ) ) );
    }

    if( g->display_overlay_state( ACTION_DISPLAY_VISIBILITY ) &&
        g->displaying_visibility_creature ) {
        const Creature *creature = g->displaying_visibility_creature;
        if( g->get_creature_if( [creature]( const Creature & c ) {
            return creature == &c;
        } ) == nullptr ) {
            g->displaying_visibility_creature = nullptr;
        }
    }
}

void cata_tiles::rebuild_draw_cache_grid( map &here, avatar &you, const visibility_variables &cache,
        const tripoint_bub_ms &center, const int width, const int height, const int draw_min_z,
        const point &min_visible, const point &max_visible,
        const half_open_rectangle<point> &top_any_tile_range, const bool underwater_view,
        const visibility_type offscreen_type,
        const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
        const int max_npc_effectiveness )
{
    CATA_PROFILE_SCOPE_NAMED( "tiles.draw_cache_rebuild" );
    ccb::frame_profiler::scoped_phase prof_cache(
        ccb::frame_profiler::frame_phase::draw_cache_rebuild );
    ccb::frame_profiler::profiler().note_draw_cache_rebuild();
    draw_cache_rebuild_guard cache_rebuild( draw_cache_state_.dirty );
    const int min_col = top_any_tile_range.p_min.x;
    const int max_col = top_any_tile_range.p_max.x;
    const int min_row = top_any_tile_range.p_min.y;
    const int max_row = top_any_tile_range.p_max.y;

    draw_points_cache_.tiles.set_first_z( here.min_z() );
    // Reuse stable view buffers, but release obsolete rows/levels and
    // oversized capacities when the visible footprint shrinks.
    draw_points_cache_.tiles.prepare( draw_min_z, center.z(), min_row,
                                      std::max( 0, max_row - min_row ),
                                      std::max( 0, max_col - min_col ) );
    overlay_strings_cache_.clear();
    color_blocks_cache_ = {};

    draw_points_cache_.origin = here.get_abs(
                                    tripoint_bub_ms( min_visible.x, min_visible.y, draw_min_z ) );
    draw_points_cache_.observer_z = center.z();
    draw_points_cache_.size = point( max_col - min_col, max_row - min_row );
    draw_points_cache_.observer = you.getID();
    draw_points_cache_.generation++;

    capture_vehicle_ai_overlays( *this, here, overlay_strings_cache_ );

    creature_tracker &creatures = get_creature_tracker();
    std::vector<const level_cache *> draw_levels;
    for( int zlevel = center.z(); zlevel >= draw_min_z; --zlevel ) {
        draw_levels.push_back( &here.access_cache( zlevel ) );
    }
    for( int row = min_row; row < max_row; ++row ) {
        for( int col = min_col; col < max_col; ++col ) {
            const std::optional<point> temp = tile_to_player( { col, row } );
            if( !temp.has_value() ) {
                continue;
            }
            rebuild_draw_cache_column( here, you, cache, draw_levels, center, draw_min_z,
                                       min_visible, max_visible, underwater_view, offscreen_type,
                                       npc_attack_rating_map, max_npc_effectiveness, creatures,
                                       *temp, row );
        }
    }

    const tripoint_bub_ms you_pos = ccb::domains::maps::observer_position( here, you );
    capture_upper_wall_points( here, cache, center, width, height, you_pos.xy().raw(),
                               min_visible, max_visible, top_any_tile_range );
    cache_rebuild.complete();
}

void cata_tiles::rebuild_draw_cache_column( map &here, avatar &you,
        const visibility_variables &cache, const std::vector<const level_cache *> &draw_levels,
        const tripoint_bub_ms &center, const int draw_min_z, const point &min_visible,
        const point &max_visible, const bool underwater_view, const visibility_type offscreen_type,
        const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
        const int max_npc_effectiveness, creature_tracker &creatures,
        const point &tile_pt, const int row )
{
    const bool outside_view = tile_pt.y < min_visible.y || tile_pt.y > max_visible.y ||
                              tile_pt.x < min_visible.x || tile_pt.x > max_visible.x;
    const bool any_override = has_any_draw_override();
    for( int zlevel = center.z(); zlevel >= draw_min_z; --zlevel ) {
        const tripoint_bub_ms pos( point_bub_ms( tile_pt ), zlevel );
        const level_cache &ch2 = *draw_levels[center.z() - zlevel];
        lit_level ll = lit_level::DARK;
        std::array<bool, 5> invisible{};
        const bool pos_has_override = any_override && has_draw_override( pos );
        if( !resolve_rebuild_visibility( here, you, ch2, pos, outside_view, pos_has_override, ll, invisible ) ) {
            if( would_apply_vision_effects( offscreen_type ) ) {
                draw_points_cache_.tiles[zlevel][row].emplace_back(
                    tile_render_info::tile_view_data{ pos },
                    tile_render_info::tile_render_scratch{},
                    tile_render_info::vision_effect{ offscreen_type } );
            }
            break;
        }
        if( zlevel == center.z() ) {
            capture_debug_tile_overlays( here, pos, center.z(), invisible,
                                         npc_attack_rating_map, max_npc_effectiveness );
        }
        if( !invisible[0] ) {
            const visibility_type vis_type = ccb::domains::maps::get_visibility( here, ll, cache );
            if( would_apply_vision_effects( vis_type ) ) {
                const Creature *critter = creatures.creature_at( pos, true );
                const bool has_special_vis = critter &&
                                             ( critter->has_flag( mon_flag_ALWAYS_VISIBLE ) ||
                                               ccb::domains::character::sees_with_specials( you, *critter ) );
                if( pos_has_override || you.has_memory_at( here.get_abs( pos ) ) ||
                    has_special_vis ) {
                    invisible[0] = true;
                } else {
                    draw_points_cache_.tiles[zlevel][row].emplace_back(
                        tile_render_info::tile_view_data{ pos },
                        tile_render_info::tile_render_scratch{},
                        tile_render_info::vision_effect{ vis_type } );
                    break;
                }
            }
        }
        for( int i = 0; i < 4; ++i ) {
            const tripoint_bub_ms np = pos + neighborhood[i];
            const bool out = np.y() < min_visible.y || np.y() > max_visible.y ||
                             np.x() < min_visible.x || np.x() > max_visible.x;
            invisible[1 + i] = out ||
                               would_apply_vision_effects( ccb::domains::maps::get_visibility(
                                       here, ch2.visibility_cache[np.x()][np.y()], cache ) );
        }

        tile_render_info entry{ tile_render_info::tile_view_data{ pos },
                                tile_render_info::tile_render_scratch{},
                                tile_render_info::sprite{ ll, invisible } };
        if( !invisible[0] ) {
            capture_tile_static_layers( here, you, pos, invisible, entry );
        }
        draw_points_cache_.tiles[zlevel][row].emplace_back( std::move( entry ) );
        if( is_opaque_deep_water( here, pos, underwater_view ) ||
            ccb::domains::maps::dont_draw_lower_floor( here, pos ) ) {
            break;
        }
    }
}

void cata_tiles::capture_debug_tile_overlays( map &here, const tripoint_bub_ms &pos,
        const int center_z, const std::array<bool, 5> &invisible,
        const std::map<tripoint_bub_ms, int> &npc_attack_rating_map,
        const int max_npc_effectiveness )
{
    const point half_tile( tile_width / 2, 0 );
    const point quarter_tile( tile_width / 4, tile_height / 4 );
    if( g->display_overlay_state( ACTION_DISPLAY_SCENT ) && !invisible[0] ) {
        const int scent_value = get_scent().get( pos );
        if( scent_value > 0 ) {
            overlay_strings_cache_.emplace( player_to_screen( pos.xy() ) + half_tile,
                                            formatted_text( std::to_string( scent_value ),
                                                    8 + catacurses::yellow, direction::NORTH ) );
        }
    }
    if( g->display_overlay_state( ACTION_DISPLAY_SCENT_TYPE ) && !invisible[0] ) {
        const scenttype_id scent_type = get_scent().get_type( pos );
        if( !scent_type.is_empty() ) {
            overlay_strings_cache_.emplace( player_to_screen( pos.xy() ) + half_tile,
                                            formatted_text( scent_type.c_str(),
                                                    8 + catacurses::yellow, direction::NORTH ) );
        }
    }
    if( g->display_overlay_state( ACTION_DISPLAY_RADIATION ) ) {
        const auto rad_override = radiation_override.find( pos );
        const bool rad_overridden = rad_override != radiation_override.end();
        if( rad_overridden || !invisible[0] ) {
            const int rad_value = rad_overridden ? rad_override->second :
                                  ccb::domains::maps::get_radiation( here, pos );
            const catacurses::base_color col = rad_value > 0 ? catacurses::green : catacurses::cyan;
            overlay_strings_cache_.emplace( player_to_screen( pos.xy() ) + half_tile,
                                            formatted_text( std::to_string( rad_value ),
                                                    8 + col, direction::NORTH ) );
        }
    }
    if( g->display_overlay_state( ACTION_DISPLAY_NPC_ATTACK_POTENTIAL ) &&
        npc_attack_rating_map.count( pos ) ) {
        const int val = npc_attack_rating_map.at( pos );
        const short color = val <= 0 ? catacurses::red :
                            val == max_npc_effectiveness ? catacurses::cyan : catacurses::white;
        overlay_strings_cache_.emplace( player_to_screen( pos.xy() ) + half_tile,
                                        formatted_text( std::to_string( val ), color, direction::NORTH ) );
    }
    if( g->display_overlay_state( ACTION_DISPLAY_TEMPERATURE ) && !invisible[0] ) {
        append_temperature_overlay( *this, pos, overlay_strings_cache_ );
    }
    if( g->display_overlay_state( ACTION_DISPLAY_SNOW_DEPTH ) && !invisible[0] ) {
        append_snow_depth_overlay( *this, here, pos, overlay_strings_cache_ );
    }
    if( g->display_overlay_state( ACTION_DISPLAY_VISIBILITY ) &&
        g->displaying_visibility_creature && !invisible[0] ) {
        const bool visibility = g->displaying_visibility_creature->sees( here, pos );
        SDL_Color block_color = visibility ? windowsPalette[catacurses::green] :
                                SDL_Color{ 192, 192, 192, 255 };
        block_color.a = 100;
        color_blocks_cache_.first = SDL_BLENDMODE_BLEND;
        color_blocks_cache_.second.emplace( player_to_screen( pos.xy() ), block_color );
        overlay_strings_cache_.emplace( player_to_screen( pos.xy() ) + quarter_tile,
                                        formatted_text( visibility ? "+" : "-",
                                                catacurses::black, direction::NORTH ) );
    }
    if( g->display_overlay_state( ACTION_DISPLAY_LIGHTING ) &&
        g->displaying_lighting_condition == 0 ) {
        const float light = here.ambient_light_at( tripoint_bub_ms( pos.xy(), center_z ) );
        const int intensity = static_cast<int>( std::max( 1.0, LIGHT_AMBIENT_LIT - light + 1.0 ) ) - 1;
        append_debug_color_block( *this, pos, quarter_tile, intensity,
                                  string_format( "%.1f", light ), color_blocks_cache_,
                                  overlay_strings_cache_ );
    }
    if( g->display_overlay_state( ACTION_DISPLAY_TRANSPARENCY ) ) {
        const float tr = ccb::domains::maps::light_transparency(
                             here, tripoint_bub_ms( pos.xy(), center_z ) );
        const int intensity = tr <= LIGHT_TRANSPARENCY_SOLID ? 10 :
                              static_cast<int>( ( tr - LIGHT_TRANSPARENCY_OPEN_AIR ) * 8 );
        append_debug_color_block( *this, pos, quarter_tile, intensity,
                                  string_format( "%.2f", tr ), color_blocks_cache_,
                                  overlay_strings_cache_ );
    }
}

void cata_tiles::capture_tile_static_layers( map &here, const avatar &you,
        const tripoint_bub_ms &pos, const std::array<bool, 5> &invisible,
        tile_render_info &target_entry ) const
{
    tile_render_info::sprite &sprite_var = std::get<tile_render_info::sprite>( target_entry.var );
    const ter_id &cap_t = here.ter( pos );
    if( cap_t ) {
        int cap_subtile = 0;
        int cap_rotation = 0;
        const std::bitset<NUM_TERCONN> &connect_group = cap_t.obj().connect_to_groups;
        const std::bitset<NUM_TERCONN> &rotate_group = cap_t.obj().rotate_to_groups;
        if( connect_group.any() ) {
            ccb::domains::maps::get_connect_values( pos, cap_subtile, cap_rotation, connect_group,
                                                    rotate_group, {} );
        } else {
            ccb::domains::maps::get_terrain_orientation( pos, cap_rotation, cap_subtile, {},
                    invisible, rotate_group );
        }
        sprite_var.set_ter_content( cap_t, cap_subtile, cap_rotation );
    }
    const furn_id &cap_f = here.furn( pos );
    if( cap_f ) {
        const std::array<int, 4> fn = {
            static_cast<int>( here.furn( pos + point::south ) ),
            static_cast<int>( here.furn( pos + point::east ) ),
            static_cast<int>( here.furn( pos + point::west ) ),
            static_cast<int>( here.furn( pos + point::north ) )
        };
        int cap_subtile = 0;
        int cap_rotation = 0;
        const std::bitset<NUM_TERCONN> &connect_group = cap_f.obj().connect_to_groups;
        const std::bitset<NUM_TERCONN> &rotate_group = cap_f.obj().rotate_to_groups;
        if( connect_group.any() ) {
            ccb::domains::maps::get_furn_connect_values( pos, cap_subtile, cap_rotation,
                    connect_group, rotate_group, {} );
        } else {
            ccb::domains::maps::get_tile_values_with_ter( pos, cap_f.to_i(), fn, cap_subtile,
                    cap_rotation, rotate_group );
        }
        sprite_var.set_furn_content( cap_f, cap_subtile, cap_rotation );
    }
    const trap &cap_tr = here.tr_at( pos );
    if( !cap_tr.is_null() && cap_tr.can_see( pos, you ) ) {
        const std::array<int, 4> tn = {
            static_cast<int>( here.tr_at( pos + point::south ).loadid ),
            static_cast<int>( here.tr_at( pos + point::east ).loadid ),
            static_cast<int>( here.tr_at( pos + point::west ).loadid ),
            static_cast<int>( here.tr_at( pos + point::north ).loadid )
        };
        int cap_subtile = 0;
        int cap_rotation = 0;
        ccb::domains::maps::get_tile_values( cap_tr.loadid.to_i(), tn, cap_subtile, cap_rotation, 0 );
        sprite_var.set_trap_content( cap_tr.loadid, cap_subtile, cap_rotation );
    }
    sprite_var.part_con_content = ccb::domains::maps::partial_con_at( here, pos ) != nullptr;
    if( ccb::domains::maps::has_graffiti_at( here, pos ) ) {
        sprite_var.set_graffiti_content( ccb::domains::maps::graffiti_at( here, pos ),
                                         here.passable( pos ) ? 1 : 0 );
    } else {
        sprite_var.set_graffiti_content( std::string{}, 0 );
    }
}

#endif // TILES
