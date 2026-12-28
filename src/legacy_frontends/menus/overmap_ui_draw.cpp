#include "legacy_frontends/menus/overmap_ui_helpers.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/camp/basecamp.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/horde_entity.h"
#include "domains/creatures/mongroup.h"
#include "domains/map/cuboid_rectangle.h"
#include "domains/map/line.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/point.h"
#include "domains/npc/npc.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_display.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/overmap_ui.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/uistate.h"

namespace
{
const mongroup_id GROUP_FOREST( "GROUP_FOREST" );
const mongroup_id GROUP_NEMESIS( "GROUP_NEMESIS" );
const oter_str_id oter_unexplored( "unexplored" );
const trait_id trait_DEBUG_NIGHTVISION( "DEBUG_NIGHTVISION" );

std::unordered_map<point_abs_omt, bool> generated_omts;

void draw_city_labels( const catacurses::window &w, const tripoint_abs_omt &center )
{
    const int win_x_max = getmaxx( w );
    const int win_y_max = getmaxy( w );
    const int sm_radius = std::max( win_x_max, win_y_max );
    const point screen_center_pos( win_x_max / 2, win_y_max / 2 );

    for( const city_reference &element : overmap_buffer.get_cities_near(
             project_to<coords::sm>( center ), sm_radius ) ) {
        const point_abs_omt city_pos = project_to<coords::omt>( element.abs_sm_pos.xy() );
        const point_rel_omt screen_pos( city_pos - center.xy() + screen_center_pos );
        const int text_width = utf8_width( element.city->name, true );
        const int text_x_min = screen_pos.x() - text_width / 2;
        const int text_x_max = text_x_min + text_width;
        const int text_y = screen_pos.y();

        if( text_x_min < 0 || text_x_max > win_x_max || text_y < 0 || text_y > win_y_max ) {
            continue;
        }
        if( screen_center_pos.x >= ( text_x_min - 1 ) && screen_center_pos.x <= text_x_max &&
            screen_center_pos.y >= ( text_y - 1 ) && screen_center_pos.y <= ( text_y + 1 ) ) {
            continue;
        }
        if( !overmap_buffer.seen_more_than( tripoint_abs_omt( city_pos, 0 ),
                                            om_vision_level::outlines ) ) {
            continue;
        }
        mvwprintz( w, point( text_x_min, text_y ), i_yellow, element.city->name );
    }
}

void draw_camp_labels( const catacurses::window &w, const tripoint_abs_omt &center )
{
    const int win_x_max = getmaxx( w );
    const int win_y_max = getmaxy( w );
    const int sm_radius = std::max( win_x_max, win_y_max );
    const point screen_center_pos( win_x_max / 2, win_y_max / 2 );

    for( const camp_reference &element : overmap_buffer.get_camps_near(
             project_to<coords::sm>( center ), sm_radius ) ) {
        const tripoint_abs_omt camp_pos = element.camp->camp_omt_pos();
        if( !ui::omap::label_visible_at_z( camp_pos.z(), center.z() ) ) {
            continue;
        }
        const point screen_pos( ( camp_pos.xy() - center.xy() ).raw() + screen_center_pos );
        const std::string camp_name = element.camp->camp_name();
        const int text_width = utf8_width( camp_name, true );
        const int text_x_min = screen_pos.x - text_width / 2;
        const int text_x_max = text_x_min + text_width;
        const int text_y = screen_pos.y;

        if( text_x_min < 0 || text_x_max > win_x_max || text_y < 0 || text_y > win_y_max ) {
            continue;
        }
        if( screen_center_pos.x >= ( text_x_min - 1 ) && screen_center_pos.x <= text_x_max &&
            screen_center_pos.y >= ( text_y - 1 ) && screen_center_pos.y <= ( text_y + 1 ) ) {
            continue;
        }
        if( !overmap_buffer.seen_more_than( camp_pos, om_vision_level::outlines ) ) {
            continue;
        }
        mvwprintz( w, point( text_x_min, text_y ), i_white, camp_name );
    }
}

void populate_special_preview_cache(
    std::unordered_map<point_rel_omt, std::pair<std::string, nc_color>> &special_cache,
    point_rel_omt &s_begin, point_rel_omt &s_end )
{
    for( const overmap_special_terrain &s_ter : uistate.place_special->preview_terrains() ) {
        cata_assert( s_ter.p.z() == 0 );
        const point_rel_omt rp( om_direction::rotate( s_ter.p.xy(), uistate.omedit_rotation ) );
        const oter_id oter = s_ter.terrain->get_rotated( uistate.omedit_rotation );
        special_cache.insert( std::make_pair( rp, std::make_pair( oter->get_symbol( om_vision_level::full ),
                                              oter->get_color( om_vision_level::full ) ) ) );
        s_begin.x() = std::min( s_begin.x(), rp.x() );
        s_begin.y() = std::min( s_begin.y(), rp.y() );
        s_end.x() = std::max( s_end.x(), rp.x() );
        s_end.y() = std::max( s_end.y(), rp.y() );
    }
}

void add_npc_marker( std::unordered_map<tripoint_abs_omt, oter_display_options::npc_coloring>
                     &npc_color,
                     const tripoint_abs_omt &pos, nc_color color )
{
    auto iter = npc_color.find( pos );
    if( iter == npc_color.end() ) {
        npc_color[pos] = { color, 1 };
    } else {
        iter->second.count++;
        if( iter->second.color != color &&
            rng_visual( 0, iter->second.count - 1 ) == 0 ) {
            iter->second.color = color;
        }
    }
}

void collect_npc_and_path_markers(
    const overmap_ui::overmap_draw_data_t &data, const tripoint_abs_omt &cursor_pos,
    const avatar &player_character, bool has_debug_vision,
    const std::vector<shared_ptr_fast<npc>> &npcs_near_player, oter_display_options &oter_opts )
{
    for( const auto &np : npcs_near_player ) {
        if( np->posz() != cursor_pos.z() || np->guaranteed_hostile() ) {
            continue;
        }
        const tripoint_abs_omt pos = np->pos_abs_omt();
        if( has_debug_vision || overmap_buffer.seen_more_than( pos, om_vision_level::details ) ) {
            add_npc_marker( oter_opts.npc_color, pos, np->basic_symbol_color() );
        }
    }
    std::vector<npc *> followers;
    overmap_buffer.populate_followers_vec( followers );
    for( const tripoint_abs_omt &elem : data.display_path ) {
        oter_opts.npc_path_route.insert( elem );
    }
    if( g->debug_pathfinding ) {
        for( auto &elem : overmap_buffer.get_npcs_near_player( 200 ) ) {
            if( elem && elem->mission == NPC_MISSION_TRAVELLING &&
                !elem->mind().omt_path.empty() ) {
                for( const tripoint_abs_omt &step : elem->mind().omt_path ) {
                    oter_opts.npc_path_route.insert( step );
                }
            }
        }
    }
    for( const tripoint_abs_omt &elem : player_character.mind().omt_path ) {
        oter_opts.player_path_route[elem.xy()] = elem.z();
    }
    for( npc * const &np : followers ) {
        if( np->posz() == cursor_pos.z() ) {
            add_npc_marker( oter_opts.npc_color, np->pos_abs_omt(), np->basic_symbol_color() );
        }
    }
}

void apply_debug_mongroup_overlay( const tripoint_abs_omt &omp, oter_display_args &oter_args,
                                   Character &player_character, int sight_points,
                                   std::string &ter_sym, nc_color &ter_color )
{
    const std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> hordes =
        overmap_buffer.hordes_at( omp );
    if( !hordes.empty() ) {
        ter_sym = "+";
    } else {
        for( const mongroup *mgp : overmap_buffer.monsters_at( omp ) ) {
            if( mgp->type == GROUP_FOREST ) {
                continue;
            }
            if( mgp->horde && mgp->type == GROUP_NEMESIS ) {
                ter_sym = "&";
                ter_color = c_red;
                break;
            }
            ter_sym = "-";
        }
    }
    if( ter_sym == "+" || ter_sym == "-" ) {
        ter_color = overmap_ui::get_and_assign_los( oter_args.los, player_character, omp, sight_points )
                    ? c_light_blue : c_blue;
    }
}

void render_overmap_ascii_cell(
    const catacurses::window &w, int i, int j, const tripoint_abs_omt &omp,
    const tripoint_abs_omt &cursor_pos, bool blink, bool has_debug_vision, int sight_points,
    Character &player_character, const oter_display_options &oter_opts, oter_display_lru &lru_cache,
    const std::unordered_map<point_rel_omt, std::pair<std::string, nc_color>> &special_cache,
    const point_rel_omt &s_begin, const point_rel_omt &s_end )
{
    const om_vision_level vision = has_debug_vision ? om_vision_level::full : overmap_buffer.seen(
                                       omp );
    oter_display_args oter_args( vision );
    auto [ter_sym, ter_color] = ::oter_symbol_and_color(
                                    omp, oter_args, oter_opts, &lru_cache );

    if( blink && uistate.overmap_debug_mongroup ) {
        apply_debug_mongroup_overlay( omp, oter_args, player_character, sight_points,
                                      ter_sym, ter_color );
    }
    if( uistate.place_terrain || uistate.place_special ) {
        if( blink && uistate.place_terrain && omp.xy() == cursor_pos.xy() ) {
            ter_color = uistate.place_terrain->get_color( om_vision_level::full );
            ter_sym = uistate.place_terrain->get_symbol( om_vision_level::full );
        } else if( blink && uistate.place_special ) {
            const point_rel_omt from_center = omp.xy() - cursor_pos.xy();
            if( from_center.x() >= s_begin.x() && from_center.x() <= s_end.x() &&
                from_center.y() >= s_begin.y() && from_center.y() <= s_end.y() ) {
                const auto sm = special_cache.find( from_center );
                if( sm != special_cache.end() ) {
                    ter_color = sm->second.second;
                    ter_sym = sm->second.first;
                }
            }
        }
        if( overmap_ui::is_generated_omt( omp.xy() ) ) {
            ter_color = red_background( ter_color );
        }
    }
    if( omp.xy() == cursor_pos.xy() && !uistate.place_special ) {
        mvwputch_hi( w, point( i, j ), ter_color, ter_sym );
    } else {
        mvwputch( w, point( i, j ), ter_color, ter_sym );
    }
}

void draw_mission_target_offscreen_marker(
    const catacurses::window &w, const tripoint_abs_omt &corner,
    const tripoint_abs_omt &cursor_pos, const tripoint_abs_omt &target,
    int om_map_width, int om_map_height )
{
    const half_open_rectangle<point_abs_omt> screen_bounds(
        corner.xy(), corner.xy() + point( om_map_width, om_map_height ) );
    if( screen_bounds.contains( target.xy() ) ) {
        return;
    }
    const point_rel_omt marker = clamp( target.xy(), screen_bounds ) - corner.xy();
    std::string marker_sym = " ";
    switch( direction_from( cursor_pos.xy(), target.xy() ) ) {
        case direction::NORTH:
            marker_sym = "^";
            break;
        case direction::NORTHEAST:
            marker_sym = LINE_OOXX_S;
            break;
        case direction::EAST:
            marker_sym = ">";
            break;
        case direction::SOUTHEAST:
            marker_sym = LINE_XOOX_S;
            break;
        case direction::SOUTH:
            marker_sym = "v";
            break;
        case direction::SOUTHWEST:
            marker_sym = LINE_XXOO_S;
            break;
        case direction::WEST:
            marker_sym = "<";
            break;
        case direction::NORTHWEST:
            marker_sym = LINE_OXXO_S;
            break;
        default:
            break;
    }
    mvwputch( w, marker.raw(), c_red, marker_sym );
}

void draw_corner_overlay_box(
    const catacurses::window &w, const tripoint_abs_omt &cursor_pos, bool has_debug_vision,
    bool show_weather, const std::vector<shared_ptr_fast<npc>> &npcs_near_player,
    std::vector<std::pair<nc_color, std::string>> &corner_text )
{
    if( show_weather ) {
        corner_text.emplace_back( c_yellow, _( "WEATHER MODE" ) );
    }
    if( uistate.overmap_show_map_notes ) {
        const std::string &note_text = overmap_buffer.note( cursor_pos );
        if( !note_text.empty() ) {
            const auto note_info = overmap_ui::get_note_display_info( note_text );
            const size_t pos = std::get<2>( note_info );
            if( pos != std::string::npos ) {
                corner_text.emplace_back( std::get<1>( note_info ), note_text.substr( pos ) );
            }
            if( overmap_buffer.is_marked_dangerous( cursor_pos ) ) {
                corner_text.emplace_back( c_red, _( "DANGEROUS AREA!" ) );
            }
        }
    }
    if( has_debug_vision || overmap_buffer.seen_more_than( cursor_pos, om_vision_level::details ) ) {
        for( const auto &npc_ptr : npcs_near_player ) {
            if( !npc_ptr->marked_for_death && npc_ptr->pos_abs_omt() == cursor_pos &&
                !npc_ptr->guaranteed_hostile() ) {
                corner_text.emplace_back( npc_ptr->basic_symbol_color(), npc_ptr->get_name() );
            }
        }
    }
    for( const om_vehicle &v : overmap_buffer.get_vehicle( cursor_pos ) ) {
        corner_text.emplace_back( c_white, v.name );
    }
    for( const overmap_tracked_pet &pet : overmap_buffer.get_tracked_pets( cursor_pos ) ) {
        corner_text.emplace_back( c_light_green, string_format( _( "%s (last known position)" ),
                                  pet.name ) );
    }
    if( corner_text.empty() ) {
        return;
    }

    int maxlen = 0;
    for( const auto &line : corner_text ) {
        maxlen = std::max( maxlen, utf8_width( line.second, true ) );
    }
    mvwrectf( w, point( 2, 2 ), c_yellow, ' ', maxlen, corner_text.size() );
    for( size_t i = 0; i < corner_text.size(); i++ ) {
        const auto &pr = corner_text[i];
        nc_color default_color = c_unset;
        print_colored_text( w, point( 2, i + 2 ), default_color, pr.first, pr.second,
                            report_color_error::no );
    }
    wattron( w, c_white );
    mvwaddch( w, point::south_east, LINE_OXXO );
    mvwhline( w, point( 2, 1 ), LINE_OXOX, maxlen );
    mvwaddch( w, point( 1, corner_text.size() + 2 ), LINE_XXOO );
    mvwvline( w, point( 1, 2 ), LINE_XOXO, corner_text.size() );
    mvwvline( w, point( maxlen + 2, 2 ), LINE_XOXO, corner_text.size() );
    mvwaddch( w, point( maxlen + 2, 1 ), LINE_OOXX );
    mvwhline( w, point( 2, corner_text.size() + 2 ), LINE_OXOX, maxlen + 1 );
    mvwaddch( w, point( maxlen + 2, corner_text.size() + 2 ), LINE_XOOX );
    wattroff( w, c_white );
}

void draw_ascii( const catacurses::window &w, overmap_ui::overmap_draw_data_t &data )
{
    const tripoint_abs_omt &orig = data.origin_pos;
    const tripoint_abs_omt &cursor_pos = data.cursor_pos;
    bool blink = uistate.overmap_show_overlays;
    const int om_map_width = OVERMAP_WINDOW_WIDTH;
    const int om_map_height = OVERMAP_WINDOW_HEIGHT;
    const int om_half_width = om_map_width / 2;
    const int om_half_height = om_map_height / 2;

    avatar &player_character = get_avatar();
    const tripoint_abs_omt target =
        ccb::domains::character::get_active_mission_target( player_character );
    const bool has_debug_vision = player_character.has_trait( trait_DEBUG_NIGHTVISION );
    const int sight_points = !has_debug_vision
                             ? ccb::domains::character::overmap_modified_sight_range(
                                 player_character, g->light_level( player_character.posz() ) )
                             : 100;

    oter_display_lru lru_cache;
    oter_display_options oter_opts( orig, sight_points );
    oter_opts.show_weather = ( uistate.overmap_debug_weather || uistate.overmap_visible_weather ) &&
                             cursor_pos.z() == OVERMAP_HEIGHT;
    oter_opts.show_pc = true;
    oter_opts.debug_scent = data.debug_scent;
    oter_opts.show_map_revealed = uistate.overmap_show_revealed_omts;
    oter_opts.showhordes = uistate.overmap_show_hordes;
    oter_opts.show_explored = data.show_explored;
    oter_opts.mission_target = target;

    std::vector<std::pair<nc_color, std::string>> corner_text;
    if( data.overmap_only_auto_travel && !player_character.mind().omt_path.empty() ) {
        const tripoint_abs_omt &next_path = player_character.mind().omt_path.back();
        data.cursor_pos = next_path;
        oter_opts.center = next_path;
        blink = true;
        corner_text.emplace_back( c_yellow, _( "AUTO TRAVELING" ) );
    }
    oter_opts.blink = blink;
    if( data.zone_position ) {
        oter_opts.sZoneName = data.zone_name;
        oter_opts.tripointZone = *data.zone_position;
    }

    const tripoint_abs_omt corner = cursor_pos - point( om_half_width, om_half_height );
    std::unordered_map<point_rel_omt, std::pair<std::string, nc_color>> special_cache;
    point_rel_omt s_begin;
    point_rel_omt s_end;
    if( blink && uistate.place_special ) {
        populate_special_preview_cache( special_cache, s_begin, s_end );
    }

    const auto npcs_near_player = overmap_buffer.get_npcs_near_player( sight_points );
    if( blink ) {
        collect_npc_and_path_markers( data, cursor_pos, player_character, has_debug_vision,
                                      npcs_near_player, oter_opts );
    }

    for( int i = 0; i < om_map_width; ++i ) {
        for( int j = 0; j < om_map_height; ++j ) {
            render_overmap_ascii_cell( w, i, j, corner + point( i, j ), cursor_pos, blink,
                                       has_debug_vision, sight_points, player_character, oter_opts,
                                       lru_cache, special_cache, s_begin, s_end );
        }
    }

    if( uistate.overmap_show_city_labels ) {
        if( ui::omap::label_visible_at_z( 0, cursor_pos.z() ) ) {
            draw_city_labels( w, cursor_pos );
        }
        draw_camp_labels( w, cursor_pos );
    }
    if( !target.is_invalid() && blink ) {
        draw_mission_target_offscreen_marker( w, corner, cursor_pos, target,
                                              om_map_width, om_map_height );
    }
    if( !data.message.empty() ) {
        corner_text.emplace_back( c_white, data.message );
    }
    draw_corner_overlay_box( w, cursor_pos, has_debug_vision, oter_opts.show_weather,
                             npcs_near_player, corner_text );

    if( !oter_opts.sZoneName.empty() && oter_opts.tripointZone.xy() == cursor_pos.xy() ) {
        const std::string s_temp = std::string( _( "Zone:" ) ) + " " + oter_opts.sZoneName;
        const int length = utf8_width( s_temp );
        mvwprintz( w, point( 0, om_map_height - 1 ), c_yellow, s_temp );
        wattron( w, c_white );
        mvwhline( w, point( 0, om_map_height - 2 ), LINE_OXOX, length + 1 );
        mvwaddch( w, point( length, om_map_height - 2 ), LINE_OOXX );
        mvwaddch( w, point( length, om_map_height - 1 ), LINE_XOXO );
        wattroff( w, c_white );
    }
    if( blink && !uistate.place_terrain && !uistate.place_special ) {
        wattron( w, c_light_gray );
        mvwaddch( w, point( om_half_width - 1, om_half_height - 1 ), LINE_OXXO );
        mvwaddch( w, point( om_half_width + 1, om_half_height - 1 ), LINE_OOXX );
        mvwaddch( w, point( om_half_width - 1, om_half_height + 1 ), LINE_XXOO );
        mvwaddch( w, point( om_half_width + 1, om_half_height + 1 ), LINE_XOOX );
        wattroff( w, c_light_gray );
    }
    wnoutrefresh( w );
}
} // namespace

namespace overmap_ui
{
#if defined(TILES)
    tiles_redraw_info redraw_info;
#endif

void clear_generated_omts()
{
    generated_omts.clear();
}

std::array<std::pair<nc_color, std::string>, npm_width *npm_height> get_overmap_neighbors(
    const tripoint_abs_omt &current )
{
    const bool has_debug_vision = get_player_character().has_trait( trait_DEBUG_NIGHTVISION );
    std::array<std::pair<nc_color, std::string>, npm_width *npm_height> map_around;
    int index = 0;
    const point shift( npm_width / 2, npm_height / 2 );
    for( const tripoint_abs_omt &dest :
         tripoint_range<tripoint_abs_omt>( current - shift, current + shift ) ) {
        nc_color ter_color = c_black;
        std::string ter_sym = " ";
        const om_vision_level vision = has_debug_vision ? om_vision_level::full :
                                       overmap_buffer.seen( dest );
        if( vision != om_vision_level::unseen ) {
            const oter_id cur_ter = overmap_buffer.ter_existing( dest );
            ter_color = cur_ter->get_color( vision );
            ter_sym = cur_ter->get_symbol( vision );
        } else {
            ter_color = oter_unexplored.obj().get_color( om_vision_level::full );
            ter_sym = oter_unexplored.obj().get_symbol( om_vision_level::full );
        }
        map_around[index++] = std::make_pair( ter_color, ter_sym );
    }
    return map_around;
}

void update_note_preview(
    std::string_view note,
    const std::array<std::pair<nc_color, std::string>, npm_width *npm_height> &map_around,
    const std::tuple<catacurses::window *, catacurses::window *, catacurses::window *>
    &preview_windows )
{
    const auto om_symbol = get_note_display_info( note );
    const nc_color note_color = std::get<1>( om_symbol );
    const char symbol = std::get<0>( om_symbol );
    const std::string_view note_text = note.substr( std::get<2>( om_symbol ), std::string::npos );

    catacurses::window *w_preview = std::get<0>( preview_windows );
    catacurses::window *w_preview_title = std::get<1>( preview_windows );
    catacurses::window *w_preview_map = std::get<2>( preview_windows );

    draw_border( *w_preview );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwprintz( *w_preview, point( 1, 1 ), c_white, _( "Note preview" ) );
    wnoutrefresh( *w_preview );

    werase( *w_preview_title );
    nc_color default_color = c_unset;
    print_colored_text( *w_preview_title, point::zero, default_color, note_color, note_text,
                        report_color_error::no );
    const int note_text_width = utf8_width( note_text );
    wattron( *w_preview_title, c_white );
    mvwaddch( *w_preview_title, point( note_text_width, 0 ), LINE_XOXO );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwhline( *w_preview_title, point( 0, 1 ), LINE_OXOX, note_text_width );
    mvwaddch( *w_preview_title, point( note_text_width, 1 ), LINE_XOOX );
    wattroff( *w_preview_title, c_white );
    wnoutrefresh( *w_preview_title );

    const point npm_offset( point::south_east );
    werase( *w_preview_map );
    draw_border( *w_preview_map, c_yellow );
    for( int i = 0; i < npm_height; i++ ) {
        for( int j = 0; j < npm_width; j++ ) {
            const auto &ter = map_around[i * npm_width + j];
            mvwputch( *w_preview_map, npm_offset + point( j, i ), ter.first, ter.second );
        }
    }
    mvwputch( *w_preview_map, npm_offset + point( npm_width / 2, npm_height / 2 ),
              note_color, symbol );
    wnoutrefresh( *w_preview_map );
}

bool is_generated_omt( const point_abs_omt &omp )
{
    if( const auto it = generated_omts.find( omp ); it != generated_omts.end() ) {
        return it->second;
    }
    const bool generated = MAPBUFFER.submap_exists_approx( { project_to<coords::sm>( omp ), 0 } );
    generated_omts.insert( { omp, generated } );
    return generated;
}

void draw( overmap_draw_data_t &data )
{
    cata_assert( static_cast<bool>( data.ui ) );
    if( g != nullptr ) {
        sync_overmap_ui_to_world_runtime( g->runtime() );
    }
#if defined(TILES)
    if( use_tiles && use_tiles_overmap ) {
        redraw_info = tiles_redraw_info { data.cursor_pos, uistate.overmap_show_overlays };
        werase( game_windows( *g ).w_overmap );
        wnoutrefresh( game_windows( *g ).w_overmap );
        return;
    }
#endif
    draw_ascii( game_windows( *g ).w_overmap, data );
}
} // namespace overmap_ui
