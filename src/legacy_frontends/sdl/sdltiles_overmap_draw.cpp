#include "legacy_frontends/sdl/sdltiles_internal.h"

#if defined(TILES)

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <memory>
#include <optional>
#include <stack>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/char_movement_ops.h"
#include "domains/creatures/horde_entity.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/line.h"
#include "domains/map/map_extras.h"
#include "domains/map/map_world_ops.h"
#include "domains/missions/mission.h"
#include "domains/npc/npc.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/wcwidth.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "game.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/sdl/cata_tiles.h"
#include "legacy_frontends/sdl/smooth_camera.h"
#include "legacy_frontends/uistate.h"
#include "sim/world/world_runtime.h"

using namespace sdltiles_shared;

namespace
{

double om_slow_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }();
    return threshold;
}

class DrawOmProfiler
{
    public:
        DrawOmProfiler()
            : threshold_ms( om_slow_threshold_ms() ),
              started( threshold_ms > 0.0 ? std::chrono::steady_clock::now() :
                       std::chrono::steady_clock::time_point{} ) {}

        ~DrawOmProfiler() {
            if( threshold_ms <= 0.0 ) {
                return;
            }
            const double elapsed_ms =
                std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - started ).count();
            if( elapsed_ms >= threshold_ms ) {
                DebugLog( D_WARNING, D_MAIN )
                        << "slow draw_om: total_ms=" << elapsed_ms
                        << " tiles=" << tile_count;
            }
        }

        void count_tile() noexcept {
            ++tile_count;
        }

    private:
        double threshold_ms;
        std::chrono::steady_clock::time_point started;
        int tile_count = 0;
};

const oter_type_str_id oter_type_forest_trail( "forest_trail" );
const trait_id trait_DEBUG_CLAIRVOYANCE( "DEBUG_CLAIRVOYANCE" );
const trait_id trait_DEBUG_NIGHTVISION( "DEBUG_NIGHTVISION" );

tripoint_abs_omt global_omt_to_draw_position( const tripoint_abs_omt &omp )
{
    return tripoint_abs_omt( omp.xy(), 0 );
}

std::optional<std::pair<tripoint_abs_omt, std::string>> get_mission_arrow(
    const inclusive_cuboid<tripoint_abs_omt> &overmap_area,
    const tripoint_abs_omt &center )
{
    const tripoint_abs_omt mission_target =
        ccb::domains::character::get_active_mission_target( get_avatar() );

    if( mission_target == tripoint_abs_omt::invalid ) {
        return std::nullopt;
    }

    if( overmap_area.contains( mission_target ) ) {
        return std::make_pair( mission_target, std::string( "mission_cursor" ) );
    }

    inclusive_rectangle<point_abs_omt> area_flat( overmap_area.p_min.xy(), overmap_area.p_max.xy() );
    if( area_flat.contains( mission_target.xy() ) ) {
        const int area_z = center.z();
        const std::string variant = mission_target.z() > area_z ? "mission_arrow_up" : "mission_arrow_down";
        return std::make_pair( tripoint_abs_omt( mission_target.xy(), area_z ), variant );
    }

    const std::vector<tripoint_abs_omt> traj = line_to( center,
        tripoint_abs_omt( mission_target.xy(), center.z() ) );
    if( traj.empty() ) {
        debugmsg( "Failed to gen overmap mission trajectory %s %s",
                  center.to_string(), mission_target.to_string() );
        return std::nullopt;
    }

    tripoint_abs_omt arr_pos = traj[0];
    for( auto it = traj.rbegin(); it != traj.rend(); it++ ) {
        if( overmap_area.contains( *it ) ) {
            arr_pos = *it;
            break;
        }
    }

    const int north_border_y = ( overmap_area.p_max.y() - overmap_area.p_min.y() ) / 3;
    const int south_border_y = north_border_y * 2;
    const int west_border_x = ( overmap_area.p_max.x() - overmap_area.p_min.x() ) / 3;
    const int east_border_x = west_border_x * 2;

    tripoint_abs_omt north_pmax( overmap_area.p_max );
    north_pmax.y() = overmap_area.p_min.y() + north_border_y;
    tripoint_abs_omt south_pmin( overmap_area.p_min );
    south_pmin.y() += south_border_y;
    tripoint_abs_omt west_pmax( overmap_area.p_max );
    west_pmax.x() = overmap_area.p_min.x() + west_border_x;
    tripoint_abs_omt east_pmin( overmap_area.p_min );
    east_pmin.x() += east_border_x;

    const inclusive_cuboid<tripoint_abs_omt> north_sector( overmap_area.p_min, north_pmax );
    const inclusive_cuboid<tripoint_abs_omt> south_sector( south_pmin, overmap_area.p_max );
    const inclusive_cuboid<tripoint_abs_omt> west_sector( overmap_area.p_min, west_pmax );
    const inclusive_cuboid<tripoint_abs_omt> east_sector( east_pmin, overmap_area.p_max );

    std::string arrow = "mission_arrow_";
    if( north_sector.contains( arr_pos ) ) {
        arrow += 'n';
    } else if( south_sector.contains( arr_pos ) ) {
        arrow += 's';
    }
    if( west_sector.contains( arr_pos ) ) {
        arrow += 'w';
    } else if( east_sector.contains( arr_pos ) ) {
        arrow += 'e';
    }
    return std::make_pair( tripoint_abs_omt( arr_pos ), arrow );
}

struct om_tile_draw_info {
    std::string id;
    TILE_CATEGORY category = TILE_CATEGORY::OVERMAP_TERRAIN;
    int rotation = 0;
    int subtile = -1;
    map_extra_id mx;
    int ground_z_offset = 0;
};

std::vector<std::pair<nc_color, std::string>> collect_om_center_notes(
    const tripoint_abs_omt &center_pos, const bool overmap_only_auto_travel,
    const bool viewing_weather, const bool has_debug_vision,
    const std::vector<shared_ptr_fast<npc>> &npcs_near_player )
{
    std::vector<std::pair<nc_color, std::string>> notes_window_text;
    if( overmap_only_auto_travel ) {
        notes_window_text.emplace_back( c_yellow, _( "AUTO TRAVELING" ) );
    }
    if( viewing_weather ) {
        notes_window_text.emplace_back( c_yellow, _( "WEATHER MODE" ) );
    }
    if( uistate.overmap_show_map_notes ) {
        const std::string &note_text = overmap_buffer.note( center_pos );
        if( !note_text.empty() ) {
            const std::tuple<char, nc_color, size_t> note_info = overmap_ui::get_note_display_info(
                    note_text );
            const size_t pos = std::get<2>( note_info );
            if( pos != std::string::npos ) {
                notes_window_text.emplace_back( std::get<1>( note_info ), note_text.substr( pos ) );
            }
            if( overmap_buffer.is_marked_dangerous( center_pos ) ) {
                notes_window_text.emplace_back( c_red, _( "DANGEROUS AREA!" ) );
            }
        }
    }
    if( has_debug_vision ||
        overmap_buffer.seen_more_than( center_pos, om_vision_level::details ) ) {
        for( const auto &npc : npcs_near_player ) {
            if( !npc->marked_for_death && npc->pos_abs_omt() == center_pos && !npc->guaranteed_hostile() ) {
                notes_window_text.emplace_back( npc->basic_symbol_color(), npc->get_name() );
            }
        }
    }
    for( om_vehicle &v : overmap_buffer.get_vehicle( center_pos ) ) {
        notes_window_text.emplace_back( c_white, v.name );
    }
    return notes_window_text;
}

void draw_om_notes_panel( cata_tiles &tiles, const tripoint_abs_omt &center_pos,
                          const std::vector<std::pair<nc_color, std::string>> &notes_window_text )
{
    if( notes_window_text.empty() ) {
        return;
    }
    constexpr int padding = 2;
    const auto draw_note_text = [&]( const point & draw_pos, const std::string & name,
                                     const nc_color & color ) {
        const char note_fg_color = color == c_yellow ? 11 :
                                   cata_cursesport::colorpairs[color.to_color_pair_index()].FG;
        return draw_string( *font, renderer, name, draw_pos, note_fg_color );
    };

    auto center_sm = project_to<coords::sm>( tripoint_abs_omt( center_pos.x() + 1,
        center_pos.y(), center_pos.z() ) );
    const point_abs_omt omt_pos = global_omt_to_draw_position( project_to<coords::omt>
        ( center_sm ) ).xy();
    point draw_point = tiles.player_to_screen( omt_pos ) + point( padding, padding );

    const std::string header_string = _( "-- Notes: --" );
    SDL_Rect header_bg = {
        draw_point.x - padding, draw_point.y - padding,
        fontwidth * utf8_width( header_string ) + padding * 2, fontheight + padding * 2
    };
    geometry->rect( renderer, header_bg, SDL_Color{ 0, 0, 0, 175 } );
    draw_note_text( draw_point, header_string, c_white );
    draw_point.y += fontheight + padding * 2;
    const int starting_x = draw_point.x;

    for( const auto &line : notes_window_text ) {
        const auto color_segments = split_by_color( line.second );
        std::stack<nc_color> color_stack;
        const nc_color default_color = line.first;
        color_stack.push( default_color );
        std::vector<std::tuple<nc_color, std::string>> colored_lines;
        draw_point.x = starting_x;
        int line_length = 0;
        for( std::string seg : color_segments ) {
            if( seg.empty() ) {
                continue;
            }
            if( seg[0] == '<' && update_color_stack( color_stack, seg, report_color_error::no ) !=
                color_tag_parse_result::non_color_tag ) {
                seg = rm_prefix( seg );
            }
            const nc_color color = color_stack.empty() ? default_color : color_stack.top();
            colored_lines.emplace_back( color, seg );
            line_length += utf8_width( seg );
        }
        SDL_Rect background_rect = {
            draw_point.x - padding, draw_point.y - padding,
            fontwidth *line_length + padding * 2, fontheight + padding * 2
        };
        geometry->rect( renderer, background_rect, SDL_Color{ 0, 0, 0, 175 } );
        for( const auto &colored_line : colored_lines ) {
            draw_point.x = draw_note_text( draw_point, std::get<1>( colored_line ),
                                           std::get<0>( colored_line ) ).x;
        }
        draw_point.y += fontheight + padding;
    }
}

void draw_om_city_and_camp_labels( cata_tiles &tiles, const tripoint_abs_omt &center_pos,
                                   const inclusive_cuboid<tripoint_abs_omt> &overmap_area,
                                   const point &s, const int tile_w, const int tile_h )
{
    const auto abs_sm_to_draw_label = [&]( const tripoint_abs_sm & city_pos, const int label_length ) {
        const point_abs_omt omt_pos = global_omt_to_draw_position( project_to<coords::omt>
            ( city_pos ) ).xy();
        const point draw_point = tiles.player_to_screen( omt_pos );
        return draw_point + point( ( tile_w - label_length * fontwidth ) / 2,
                                   ( tile_h - fontheight ) / 2 );
    };
    const auto label_bg = [&]( const tripoint_abs_sm & pos, const std::string & name ) {
        const int name_length = utf8_width( name );
        const point draw_pos = abs_sm_to_draw_label( pos, name_length );
        SDL_Rect clipRect = { draw_pos.x, draw_pos.y, name_length * fontwidth, fontheight };
        geometry->rect( renderer, clipRect, SDL_Color() );
        draw_string( *font, renderer, name, draw_pos, 11 );
    };

    const int span_x = std::max( s.x, overmap_area.p_max.x() - overmap_area.p_min.x() + 1 );
    const int span_y = std::max( s.y, overmap_area.p_max.y() - overmap_area.p_min.y() + 1 );
    const int radius = project_to<coords::sm>( tripoint_abs_omt( std::max( span_x, span_y ),
        0, 0 ) ).x() / 2;
    for( const city_reference &city : overmap_buffer.get_cities_near(
             project_to<coords::sm>( center_pos ), radius ) ) {
        const tripoint_abs_omt city_center = project_to<coords::omt>( city.abs_sm_pos );
        if( !ui::omap::label_visible_at_z( city_center.z(), center_pos.z() ) ) {
            continue;
        }
        const tripoint_abs_omt city_on_view( city_center.xy(), overmap_area.p_min.z() );
        if( overmap_buffer.seen_more_than( city_center, om_vision_level::outlines ) &&
            overmap_area.contains( city_on_view ) ) {
            label_bg( city.abs_sm_pos, city.city->name );
        }
    }
    for( const camp_reference &camp : overmap_buffer.get_camps_near(
             project_to<coords::sm>( center_pos ), radius ) ) {
        const tripoint_abs_omt camp_center = project_to<coords::omt>( camp.abs_sm_pos );
        if( !ui::omap::label_visible_at_z( camp_center.z(), center_pos.z() ) ) {
            continue;
        }
        const tripoint_abs_omt camp_on_view( camp_center.xy(), overmap_area.p_min.z() );
        if( overmap_buffer.seen_more_than( camp_center, om_vision_level::outlines ) &&
            overmap_area.contains( camp_on_view ) ) {
            label_bg( camp.abs_sm_pos, camp.camp->camp_name() );
        }
    }
}

} // namespace

struct cata_tiles_om_drawer {
    static void prepare_smooth_view( cata_tiles &tiles, const point &base_op,
                                     const int width, const int height,
                                     const tripoint_abs_omt &center_pos, point &s,
                                     half_open_rectangle<point> &any_tile_range ) {
        tiles.op = base_op;
        bool zoom_animating = false;
        if( tiles.tileset_ptr ) {
            const int base_tw = tiles.tileset_ptr->get_tile_width();
            const int base_th = tiles.tileset_ptr->get_tile_height();
            const int pixelscale = tiles.tileset_ptr->get_tile_pixelscale();
            const smooth_zoom_step zoom_step = advance_smooth_overmap_zoom(
                                                   base_tw, base_th, pixelscale );
            zoom_animating = zoom_step.animating;
            if( zoom_step.just_finished ) {
                tiles.set_draw_scale( zoom_step.target_scale );
            } else if( zoom_step.animating ) {
                tiles.set_draw_scale_exact( zoom_step.scale );
            }
            s = tiles.get_window_base_tile_counts( { width, height } );
            any_tile_range = tiles.get_window_any_tile_range( { width, height }, 0 );
            if( zoom_step.animating ) {
                const int final_tw = std::max( 1, base_tw * pixelscale * zoom_step.target_scale / 16 );
                const int final_th = std::max( 1, base_th * pixelscale * zoom_step.target_scale / 16 );
                const point final_s = cata_tiles::get_window_base_tile_counts(
                { width, height }, { final_tw, final_th }, false );
                const point cur_c( ( s.x / 2 ) * tiles.tile_width + tiles.tile_width / 2,
                                   ( s.y / 2 ) * tiles.tile_height + tiles.tile_height / 2 );
                const point final_c( ( final_s.x / 2 ) * final_tw + final_tw / 2,
                                     ( final_s.y / 2 ) * final_th + final_th / 2 );
                tiles.op += compute_smooth_overmap_zoom_center_offset( zoom_step, cur_c, final_c );
            }
            tiles.op += advance_smooth_overmap_pan( center_pos, tiles.tile_width, tiles.tile_height );
        } else {
            s = tiles.get_window_base_tile_counts( { width, height } );
            any_tile_range = tiles.get_window_any_tile_range( { width, height }, 0 );
        }
        point min_pad;
        point max_pad;
        compute_camera_overscan_pad( tiles.op - base_op, tiles.tile_width, tiles.tile_height,
                                     false, zoom_animating, 24, min_pad, max_pad );
        any_tile_range.p_min -= min_pad;
        any_tile_range.p_max += max_pad;
    }

    static om_tile_draw_info resolve_omt_draw_tile( cata_tiles &tiles, avatar &you,
            const tripoint_abs_omt &omp, const om_vision_level vision,
            const bool viewing_weather, const int sight_points ) {
        om_tile_draw_info out;
        if( viewing_weather ) {
            const tripoint_abs_omt omp_sky( omp.xy(), OVERMAP_HEIGHT );
            if( uistate.overmap_debug_weather ||
                ccb::domains::character::overmap_los( you, omp_sky, sight_points * 2 ) ) {
                out.id = overmap_ui::get_weather_at_point( omp_sky ).c_str();
                out.category = TILE_CATEGORY::OVERMAP_WEATHER;
            } else {
                out.id = "unexplored_terrain";
            }
            return out;
        }
        if( vision == om_vision_level::unseen ) {
            out.id = "unknown_terrain";
            return out;
        }
        bool is_omt = false;
        std::tie( out.id, is_omt ) = tiles.get_omt_id_rotation_and_subtile( omp, out.rotation,
            out.subtile );
        out.mx = overmap_buffer.extra( omp );
        if( !is_omt ) {
            out.category = TILE_CATEGORY::OVERMAP_VISION_LEVEL;
        }
        if( !overmap_buffer.ter_existing( omp )->can_see_down_through() ) {
            return out;
        }
        for( int z = std::min( omp.z() - 1, OVERMAP_HEIGHT ); z >= -OVERMAP_DEPTH; --z ) {
            const tripoint_abs_omt lower( omp.xy(), z );
            if( overmap_buffer.seen( lower ) == om_vision_level::unseen ) {
                break;
            }
            if( !overmap_buffer.ter_existing( lower )->can_see_down_through() ) {
                const std::pair<std::string, bool> lower_info =
                    tiles.get_omt_id_rotation_and_subtile( lower, out.rotation, out.subtile );
                out.id = lower_info.first;
                out.category = lower_info.second ? TILE_CATEGORY::OVERMAP_TERRAIN :
                               TILE_CATEGORY::OVERMAP_VISION_LEVEL;
                out.ground_z_offset = omp.z() - z;
                break;
            }
        }
        return out;
    }

    static void draw_om_horde_badge( cata_tiles &tiles, const tripoint_abs_omt &omp,
                                     const int horde_size ) {
        if( horde_size < HORDE_VISIBILITY_SIZE ) {
            return;
        }
        static constexpr std::array<int, 9> thresholds = { 5, 13, 27, 47, 73, 106, 147, 195, 251 };
        int sprite_size = 1;
        for( const int threshold : thresholds ) {
            if( horde_size < threshold ) {
                break;
            }
            ++sprite_size;
        }
        // NOLINTNEXTLINE(cata-translate-string-literal)
        const std::string horde_id = string_format( "overmap_horde_%d", sprite_size );
        if( tiles.find_tile_with_season( horde_id ) ) {
            tiles.draw_from_id_string( horde_id, omp, 0, 0, lit_level::LIT, false );
            return;
        }
        static constexpr std::array<const char *, 10> fallbacks = {
            "mon_zombie", "mon_zombie_tough", "mon_zombie_brute", "mon_zombie_hulk",
            "mon_zombie_necro", "mon_zombie_master", "mon_zombie_master", "mon_zombie_master",
            "mon_zombie_master", "mon_zombie_master"
        };
        tiles.draw_from_id_string( fallbacks[sprite_size - 1], omp, 0, 0, lit_level::LIT, false );
    }

    static void draw_om_tile_overlays( cata_tiles &tiles, const tripoint_abs_omt &omp,
                                       const tripoint_abs_omt &ground_omp, const om_vision_level vision,
                                       const bool los, const bool showhordes, const bool show_map_revealed,
                                       const bool draw_overlays,
                                       const std::unordered_set<tripoint_abs_omt> &revealed_highlights ) {
        if( draw_overlays && show_map_revealed &&
            revealed_highlights.find( omp ) != revealed_highlights.end() ) {
            tiles.draw_from_id_string( "highlight", omp, 0, 0, lit_level::LIT, false );
        }
        if( vision != om_vision_level::unseen ) {
            const int horde_size = showhordes && los ?
                                   overmap_buffer.get_horde_size( ground_omp,
                                       horde_map_flavors::active | horde_map_flavors::idle ) : 0;
            if( draw_overlays && uistate.overmap_debug_mongroup && horde_size < HORDE_VISIBILITY_SIZE ) {
                std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> hordes =
                    overmap_buffer.hordes_at( ground_omp );
                if( !hordes.empty() ) {
                    tiles.draw_from_id_string( "mon_zombie", omp, 0, 0, lit_level::LIT, false );
                }
            }
            if( showhordes && los ) {
                draw_om_horde_badge( tiles, omp, horde_size );
            }
        }
        if( ( uistate.place_terrain || uistate.place_special ) &&
            overmap_ui::is_generated_omt( omp.xy() ) ) {
            tiles.draw_from_id_string( "highlight", omp, 0, 0, lit_level::LIT, false );
        }
        if( draw_overlays && overmap_buffer.has_vehicle( omp ) ) {
            const std::string tile_id = overmap_buffer.get_vehicle_tile_id( omp );
            if( tiles.find_tile_looks_like( tile_id, TILE_CATEGORY::OVERMAP_NOTE, "" ) ) {
                tiles.draw_from_id_string( tile_id, TILE_CATEGORY::OVERMAP_NOTE,
                                           "overmap_note", omp, 0, 0, lit_level::LIT, false );
            } else {
                const std::string ter_sym = overmap_buffer.get_vehicle_ter_sym( omp );
                tiles.draw_from_id_string( "note_" + ter_sym + "_cyan", TILE_CATEGORY::OVERMAP_NOTE,
                                           "overmap_note", omp, 0, 0, lit_level::LIT, false );
            }
        }
        if( draw_overlays && overmap_buffer.has_tracked_pet( omp ) ) {
            tiles.draw_from_id_string( "note_h_light_green", TILE_CATEGORY::OVERMAP_NOTE,
                                       "overmap_note", omp, 0, 0, lit_level::LIT, false );
        }
        if( draw_overlays && uistate.overmap_show_map_notes ) {
            if( overmap_buffer.has_note( omp ) ) {
                nc_color ter_color = c_black;
                std::string ter_sym = " ";
                std::tie( ter_sym, ter_color, std::ignore ) =
                    overmap_ui::get_note_display_info( overmap_buffer.note( omp ) );
                tiles.draw_from_id_string( "note_" + ter_sym + "_" + string_from_color( ter_color ),
                                           TILE_CATEGORY::OVERMAP_NOTE, "overmap_note",
                                           omp, 0, 0, lit_level::LIT, false );
            } else if( overmap_buffer.is_marked_dangerous( omp ) ) {
                tiles.draw_from_id_string( "note_X_red", TILE_CATEGORY::OVERMAP_NOTE, "overmap_note",
                                           omp, 0, 0, lit_level::LIT, false );
            }
        }
    }

    static void draw_om_preview_and_actors( cata_tiles &tiles, const avatar &you,
                                            const tripoint_abs_omt &center_pos,
                                            const tripoint_abs_omt &avatar_pos,
                                            const inclusive_cuboid<tripoint_abs_omt> &full_om_tile_area,
                                            const std::vector<shared_ptr_fast<npc>> &npcs_near_player,
                                            const bool has_debug_vision, const bool draw_overlays,
                                            const bool overmap_only_auto_travel, int height_3d ) {
        if( uistate.place_terrain ) {
            const oter_t &terrain = *uistate.place_terrain->id;
            int rotation = 0;
            int subtile = 0;
            terrain.get_rotation_and_subtile( rotation, subtile );
            tiles.draw_from_id_string( terrain.get_type_id().str(),
                                       global_omt_to_draw_position( center_pos ), subtile, rotation,
                                       lit_level::LOW, true );
        }
        if( uistate.place_special ) {
            for( const overmap_special_terrain &s_ter : uistate.place_special->preview_terrains() ) {
                if( s_ter.p.z() == 0 ) {
                    const point_rel_omt rp( om_direction::rotate( s_ter.p.xy(), uistate.omedit_rotation ) );
                    const oter_t &terrain = *s_ter.terrain->get_rotated( uistate.omedit_rotation );
                    int rotation = 0;
                    int subtile = 0;
                    terrain.get_rotation_and_subtile( rotation, subtile );
                    tiles.draw_from_id_string( terrain.get_type_id().str(),
                                               TILE_CATEGORY::OVERMAP_TERRAIN, "overmap_terrain",
                                               global_omt_to_draw_position( center_pos + rp ), 0,
                                               rotation, lit_level::LOW, true );
                }
            }
        }
        for( const shared_ptr_fast<npc> &guy : npcs_near_player ) {
            const tripoint_abs_omt &guy_loc = guy->pos_abs_omt();
            if( guy_loc.z() == center_pos.z() &&
                ( has_debug_vision || overmap_buffer.seen_more_than( guy_loc, om_vision_level::details ) ) &&
                !guy->guaranteed_hostile() ) {
                tiles.draw_entity_with_overlays( *guy, global_omt_to_draw_position( guy_loc ),
                                                 lit_level::LIT, height_3d );
            }
        }
        tiles.draw_entity_with_overlays( get_player_character(),
                                         global_omt_to_draw_position( avatar_pos ),
                                         lit_level::LIT, height_3d );
        if( !overmap_only_auto_travel ) {
            tiles.draw_from_id_string( "cursor", global_omt_to_draw_position( center_pos ), 0, 0,
                                       lit_level::LIT, false );
        }
        if( !draw_overlays ) {
            return;
        }
        for( const tripoint_abs_omt &pos : you.mind().omt_path ) {
            if( pos.z() == center_pos.z() ) {
                tiles.draw_from_id_string( "highlight", global_omt_to_draw_position( pos ), 0, 0,
                                           lit_level::LIT, false );
            }
        }
        if( g->follower_path_to_show ) {
            for( const tripoint_abs_omt &pos : g->follower_path_to_show->mind().omt_path ) {
                if( pos.z() == center_pos.z() ) {
                    tiles.draw_from_id_string( "highlight", global_omt_to_draw_position( pos ), 0, 0,
                                               lit_level::LIT, false );
                }
            }
        }
        if( const std::optional<std::pair<tripoint_abs_omt, std::string>> mission_arrow =
                get_mission_arrow( full_om_tile_area, center_pos ) ) {
            tiles.draw_from_id_string( mission_arrow->second,
                                       global_omt_to_draw_position( mission_arrow->first ), 0,
                                       0, lit_level::LIT, false );
        }
    }
};

namespace sdltiles_shared
{

point draw_string( Font &font, const SDL_Renderer_Ptr &renderer, const std::string &str,
                   point p, const unsigned char color )
{
    const char *cstr = str.c_str();
    int len = str.length();
    curses_text_batch.begin_pass( renderer, !text_atlas_enabled( renderer ) );
    while( len > 0 ) {
        const uint32_t ch32 = UTF8_getch( &cstr, &len );
        const std::string ch = utf32_to_utf8( ch32 );
        font.queue_char( curses_text_batch, renderer, ch, p, color );
        p.x += mk_wcwidth( ch32 ) * font.width;
    }
    curses_text_batch.flush( renderer );
    return p;
}

} // namespace sdltiles_shared

std::pair<std::string, bool> cata_tiles::get_omt_id_rotation_and_subtile(
    const tripoint_abs_omt &omp, int &rota, int &subtile )
{
    auto oter_at = []( const tripoint_abs_omt & p ) {
        oter_id cur_ter = overmap_buffer.ter_existing( p );
        om_vision_level vision = overmap_buffer.seen( p );
        if( vision != om_vision_level::unseen && cur_ter->blends_adjacent( vision ) ) {
            overmapbuffer &omb = ( g != nullptr && g->runtime().overmaps() != nullptr ) ?
                                 *g->runtime().overmaps() : overmap_buffer;
            oter_vision::blended_omt info = oter_vision::get_blended_omt_info( omb, p, vision );
            cur_ter = info.id;
        }
        if( !uistate.overmap_show_forest_trails &&
            ( cur_ter->get_type_id() == oter_type_forest_trail ) ) {
            return oter_id( "forest" );
        }
        return cur_ter;
    };

    oter_id ot_id = oter_at( omp );
    const oter_t &ot = *ot_id;
    const oter_type_t &ot_type = *ot.get_type_id();
    auto get_neighborhood = [&oter_at, &omp]() -> std::array<oter_type_id, 4> {
        return {
            oter_at( omp + point::south )->get_type_id(),
            oter_at( omp + point::east )->get_type_id(),
            oter_at( omp + point::west )->get_type_id(),
            oter_at( omp + point::north )->get_type_id()
        };
    };

    if( ot_type.has_connections() ) {
        const std::array<oter_type_id, 4> neighborhood = get_neighborhood();
        char val = 0;
        for( int i = 0; i < 4; ++i ) {
            if( ot_type.connects_to( neighborhood[i] ) ) {
                val += 1 << i;
            }
        }
        ccb::domains::maps::get_rotation_and_subtile( val, -1, rota, subtile );
    } else if( ot_type.has_flag( oter_flags::water ) &&
               !ot_type.has_flag( oter_flags::river_tile ) ) {
        const std::array<oter_type_id, 4> neighborhood = get_neighborhood();
        char val = 0;
        for( int i = 0; i < 4; ++i ) {
            if( neighborhood[i]->has_flag( oter_flags::water ) ) {
                val += 1 << i;
            }
        }
        ccb::domains::maps::get_rotation_and_subtile( val, -1, rota, subtile );
    } else {
        ot.get_rotation_and_subtile( rota, subtile );
    }

    const om_vision_level vision = overmap_buffer.seen( omp );
    const std::string id = ot_id->get_tileset_id( vision );
    const bool is_omt = id.substr( 0, 3 ) == "om#";
    return std::make_pair( id.substr( 3 ), is_omt );
}

void cata_tiles::draw_om( const point &dest, const tripoint_abs_omt &center_abs_omt, bool blink )
{
    display_buffer_draw_scope draw_scope;
    DrawOmProfiler draw_prof;
    if( display_buffer_scope_is_invalid() || !g ) {
        return;
    }
    has_animated_tiles_ = false;
#if defined(__ANDROID__)
    if( tile_width == 0 || tile_height == 0 ) {
        return;
    }
#endif
    const int width = OVERMAP_WINDOW_TERM_WIDTH * font->width;
    const int height = OVERMAP_WINDOW_TERM_HEIGHT * font->height;
    {
        SDL_Rect clipRect = { dest.x, dest.y, width, height };
        RenderSetClipRect( renderer, &clipRect );
        geometry->rect( renderer, clipRect, SDL_Color() );
    }

    avatar &you = get_avatar();
    const tripoint_abs_omt avatar_pos = you.pos_abs_omt();
    const bool overmap_only_auto_travel = g->overmap_data.overmap_only_auto_travel;
    const tripoint_abs_omt center_pos = overmap_only_auto_travel ? avatar_pos : center_abs_omt;
    const point base_op( dest.x * fontwidth, dest.y * fontheight );
    point s;
    half_open_rectangle<point> any_tile_range;
    cata_tiles_om_drawer::prepare_smooth_view( *this, base_op, width, height, center_pos,
            s, any_tile_range );
    const half_open_rectangle<point> full_base_range = get_window_full_base_tile_range( { width, height } );
    screentile_width = s.x;
    screentile_height = s.y;
    int height_3d = 0;
    const tripoint_abs_omt origin = center_pos - point( s.x / 2, s.y / 2 );
    const inclusive_cuboid<tripoint_abs_omt> overmap_area(
        origin + any_tile_range.p_min, origin + any_tile_range.p_max + point::north_west );
    const inclusive_cuboid<tripoint_abs_omt> full_om_tile_area(
        origin + full_base_range.p_min, origin + full_base_range.p_max + point::north_west );
    const bool has_debug_vision = you.has_trait( trait_DEBUG_NIGHTVISION );
    const int sight_points = has_debug_vision ? 100 :
                             ccb::domains::character::overmap_modified_sight_range( you, g->light_level( you.posz() ) );
    const bool showhordes = uistate.overmap_show_hordes;
    const bool show_map_revealed = uistate.overmap_show_revealed_omts;
    std::unordered_set<tripoint_abs_omt> &revealed_highlights =
        get_avatar().progression().map_revealed_omts;
    const bool viewing_weather = uistate.overmap_debug_weather || uistate.overmap_visible_weather;
    const bool draw_overlays = blink || overmap_only_auto_travel;
    o = origin.xy().raw();

    for( int row = any_tile_range.p_min.y; row < any_tile_range.p_max.y; row++ ) {
        if( renderer_should_abort_frame() ) {
            break;
        }
        for( int col = any_tile_range.p_min.x; col < any_tile_range.p_max.x; col++ ) {
            draw_prof.count_tile();
            const tripoint_abs_omt omp = origin + point( col, row );
            const om_vision_level vision = overmap_buffer.seen( omp );
            const tripoint_abs_omt ground_omp( omp.xy(), std::min( omp.z(), 0 ) );
            const bool los = overmap_buffer.seen_more_than( ground_omp, om_vision_level::details ) &&
                             ( ccb::domains::character::overmap_los( you, ground_omp, sight_points ) ||
                               uistate.overmap_debug_mongroup ||
                               you.has_trait( trait_DEBUG_CLAIRVOYANCE ) );
            const om_tile_draw_info tile = cata_tiles_om_drawer::resolve_omt_draw_tile(
                                               *this, you, omp, vision, viewing_weather, sight_points );
            const lit_level ll = overmap_buffer.is_explored( omp ) ? lit_level::LOW : lit_level::LIT;
            if( tile.ground_z_offset > 0 ) {
                const Uint8 blend_alpha = static_cast<Uint8>( std::min( 192, 20 * ( tile.ground_z_offset + 1 ) ) );
                pending_gray_overlay_ = SDL_Color{ 255, 255, 255, blend_alpha };
            }
            draw_from_id_string( tile.id, tile.category,
                                 tile.category == TILE_CATEGORY::OVERMAP_TERRAIN ? "overmap_terrain" : "",
                                 omp, tile.subtile, tile.rotation, ll, false, height_3d );
            pending_gray_overlay_ = std::nullopt;
            if( !tile.mx.is_empty() && tile.mx->visibility != map_extra_visibility::none ) {
                draw_from_id_string( tile.mx.str(), TILE_CATEGORY::MAP_EXTRA, "map_extra", omp, 0, 0, ll, false );
            }
            cata_tiles_om_drawer::draw_om_tile_overlays(
                *this, omp, ground_omp, vision, los, showhordes,
                show_map_revealed, draw_overlays, revealed_highlights );
        }
    }

    auto npcs_near_player = overmap_buffer.get_npcs_near_player( sight_points );
    cata_tiles_om_drawer::draw_om_preview_and_actors(
        *this, you, center_pos, avatar_pos, full_om_tile_area,
        npcs_near_player, has_debug_vision, draw_overlays,
        overmap_only_auto_travel, height_3d );
    if( !viewing_weather && uistate.overmap_show_city_labels ) {
        draw_om_city_and_camp_labels( *this, center_pos, overmap_area, s, tile_width, tile_height );
    }
    const std::vector<std::pair<nc_color, std::string>> notes_window_text =
        collect_om_center_notes( center_pos, overmap_only_auto_travel, viewing_weather,
                                 has_debug_vision, npcs_near_player );
    if( !g->overmap_data.message.empty() ) {
        constexpr int padding = 2;
        SDL_Rect msg_bg = { 0, 0, fontwidth * utf8_width( g->overmap_data.message ) + padding * 2,
                            fontheight + padding * 2
                          };
        geometry->rect( renderer, msg_bg, SDL_Color{ 0, 0, 0, 175 } );
        draw_string( *font, renderer, g->overmap_data.message, point( padding, padding ),
                     cata_cursesport::colorpairs[c_white.to_color_pair_index()].FG );
    }
    draw_om_notes_panel( *this, center_pos, notes_window_text );

    RenderSetClipRect( renderer, nullptr );
    if( cata_shader::variant_pass *vp = get_shared_variant_pass() ) {
        if( !vp->flush() ) {
            draw_scope.abort_unbind();
            display_buffer_scope_signal_recovery_required();
            throw std::runtime_error(
                "cata_tiles::draw_om: variant_pass flush failed at end of frame; renderer in undefined state" );
        }
    }
}

#endif // TILES
