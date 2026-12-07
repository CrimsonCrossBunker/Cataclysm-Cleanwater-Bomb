#include "overmap_ui.h"

#include <map_scale_constants.h>
#include <memory_fast.h>
#include <monster.h>
#include <regional_climate.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <ratio>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "all_enum_values.h"
#include "avatar.h"
#include "basecamp.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_imgui.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "cata_variant.h"
#include "catacharset.h"
#include "character.h"
#include "city.h"
#include "color.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "cuboid_rectangle.h"
#include "cursesdef.h"
#include "debug.h"
#include "debug_menu.h"
#include "display.h"
#include "enum_conversions.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "game_ui.h"
#include "generic_factory.h"
#include "horde_entity.h"
#include "horde_map.h"
#include "imgui/imgui.h"
#include "input_context.h"
#include "input_enums.h"
#include "json.h"
#include "line.h"
#include "localized_comparator.h"
#include "map.h"
#include "map_iterator.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "mapgen_parameter.h"
#include "mapgendata.h"
#include "mission.h"
#include "mongroup.h"
#include "mp_gamestate.h"
#include "mtype.h"
#include "north_america.h"
#include "north_america_elevation.h"
#include "north_america_transport.h"
#include "npc.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_debug.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "point.h"
#include "regional_settings.h"
#include "rng.h"
#include "sdltiles.h" // IWYU pragma: keep
#include "simple_pathfinding.h"
#include "sounds.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "text.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather_gen.h"
#include "weather_type.h"

#ifdef TILES
    #include "cached_options.h"
    #include "cata_tiles.h"
#endif // TILES

enum class cube_direction : int;

static const activity_id ACT_TRAVELLING( "ACT_TRAVELLING" );

static const flag_id json_flag_LEVITATION( "LEVITATION" );

static const mongroup_id GROUP_FOREST( "GROUP_FOREST" );
static const mongroup_id GROUP_NEMESIS( "GROUP_NEMESIS" );

static const oter_str_id oter_forest( "forest" );
static const oter_str_id oter_unexplored( "unexplored" );

static const oter_type_str_id oter_type_forest_trail( "forest_trail" );

static const trait_id trait_DEBUG_CLAIRVOYANCE( "DEBUG_CLAIRVOYANCE" );
static const trait_id trait_DEBUG_NIGHTVISION( "DEBUG_NIGHTVISION" );

#if defined(__ANDROID__)
    #include <SDL_keyboard.h>
#endif

static constexpr int UILIST_MAP_NOTE_DELETED = -2047;
static constexpr int UILIST_MAP_NOTE_EDITED = -2048;

static constexpr int max_note_length = 450;
static constexpr int max_note_display_length = 45;

/** Note preview map width without borders. Odd number. */
static const int npm_width = 3;
/** Note preview map height without borders. Odd number. */
static const int npm_height = 3;

//forwards to cataimgui::draw_colored_text with automatic wrapping
void overmap_sidebar::draw_sidebar_text( const std::string_view &original_text,
        const nc_color &color )
{
    cataimgui::TextColoredParagraph( color, original_text );
    ImGui::NewLine();
}

overmap_sidebar::overmap_sidebar( overmap_ui::overmap_draw_data_t &data,
                                  const input_context &ictxt ) :
    cataimgui::window( _( "OVERMAP_SIDEBAR" ),
                       ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoNav ),
    draw_data( data ), ictxt( ictxt )
{
    init();
}

void overmap_sidebar::init()
{
}

void overmap_sidebar::draw_controls()
{
    if( draw_search_controls ) {
        draw_search_controls();
        return;
    }
    // This info is always shown at the top of the sidebar
    draw_tile_info();
    ImGui::Separator();
    draw_settings_info();
    ImGui::Separator();
    draw_mission_info();
    ImGui::Separator();

    // This info can be scrolled through
    overmap_sidebar_uistate &om_sidebar_state = uistate.overmap_sidebar_state;
    ImGui::BeginChild( "Overmap Sidebar Scrolling Content", {0, 0}, 0, ImGuiWindowFlags_NoNav );
    bool &quickref = om_sidebar_state.quickref_header;
    ImGui::SetNextItemOpen( quickref );
    quickref = ImGui::CollapsingHeader( _( "Quick Reference" ) );
    if( quickref ) {
        draw_quick_reference();
    };
    bool &layers = om_sidebar_state.layers_header;
    ImGui::SetNextItemOpen( layers );
    layers = ImGui::CollapsingHeader( _( "Layers" ) );
    if( layers ) {
        draw_layer_info();
    }

    if( debug_mode || draw_data.debug_editor ) {
        bool &debug_info = om_sidebar_state.debug_header;
        ImGui::SetNextItemOpen( debug_info );
        debug_info = ImGui::CollapsingHeader( _( "Debug" ) );
        if( debug_info ) {
            draw_debug();
        }
    }
    ImGui::EndChild();
}

void overmap_sidebar::print_hint( const std::string &action, nc_color color )
{
    draw_sidebar_text( string_format( _( "%s - %s" ),
                                      ictxt.get_desc( action ), ictxt.get_action_name( action ) ), color );
}

void overmap_sidebar::draw_tile_info()
{
    const tripoint_abs_omt &cursor_pos = draw_data.cursor_pos;

    avatar &player_character = get_avatar();
    // Debug vision allows seeing everything
    const bool has_debug_vision = player_character.has_trait( trait_DEBUG_NIGHTVISION );
    om_vision_level center_vision = has_debug_vision ? om_vision_level::full :
                                    overmap_buffer.seen( cursor_pos );
    const bool viewing_weather = uistate.overmap_debug_weather || uistate.overmap_visible_weather;
    // If we're debugging hordes, find the monsters we've selected
    const int sight_points = !has_debug_vision ?
                             player_character.overmap_modified_sight_range( g->light_level( player_character.posz() ) ) :
                             100;

    // Draw text describing the overmap tile at the cursor position.
    if( center_vision != om_vision_level::unseen ) {
        const oter_t &ter = overmap_buffer.ter( cursor_pos ).obj();
        const auto sm_pos = project_to<coords::sm>( cursor_pos );

        if( ter.blends_adjacent( center_vision ) ) {
            oter_vision::blended_omt info = oter_vision::get_blended_omt_info( cursor_pos, center_vision );
            draw_sidebar_text( info.sym, info.color );
        } else {
            draw_sidebar_text( ter.get_symbol( center_vision ), ter.get_color( center_vision ) );
        }

        ImGui::SameLine();
        overmap_buffer.display_description_at( sm_pos, get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) );
        ImGui::NewLine();

        if( center_vision != om_vision_level::full ) {
            std::string vision_level_string;
            switch( center_vision ) {
                case om_vision_level::vague:
                    vision_level_string = _( "You can only make out vague details of what's here." );
                    break;
                case om_vision_level::outlines:
                    vision_level_string = _( "You can only make out outlines of what's here." );
                    break;
                case om_vision_level::details:
                    vision_level_string = _( "You can make out some details of what's here." );
                    break;
                default:
                    vision_level_string = _( "This is a bug!" );
                    break;
            }
            draw_sidebar_text( vision_level_string, c_light_gray );
        }
    } else {
        const oter_t &ter = oter_unexplored.obj();

        draw_sidebar_text( ter.get_symbol( om_vision_level::full ) + " ",
                           ter.get_color( om_vision_level::full ) );
        ImGui::SameLine();
        draw_sidebar_text( ter.get_name( om_vision_level::full ),
                           ter.get_color( om_vision_level::full ) );
    }

    // Describe the weather conditions on the following line, if weather is visible
    if( viewing_weather ) {
        const bool weather_is_visible = uistate.overmap_debug_weather ||
                                        player_character.overmap_los( cursor_pos, sight_points * 2 );
        if( weather_is_visible ) {
            draw_sidebar_text( _( "Weather: " ), c_white );
            ImGui::SameLine();
            draw_sidebar_text( overmap_ui::get_weather_at_point( cursor_pos )->name.translated(),
                               overmap_ui::get_weather_at_point( cursor_pos )->color );
        } else {
            draw_sidebar_text( _( "# Weather unknown" ), c_dark_gray );
        }
    } else {
        draw_sidebar_text( _( "Not viewing weather" ), c_dark_gray );
    }

    const std::string coords = display::overmap_position_text( cursor_pos );
    draw_sidebar_text( coords, c_red );
    if( north_america::elevation_active() ) {
        draw_sidebar_text( string_format( _( "Elevation: %.1f m" ),
                                          north_america::altitude_at( cursor_pos ) ), c_white );
    }
}

void overmap_sidebar::draw_settings_info()
{
    print_hint( "TOGGLE_FAST_SCROLL", uistate.overmap_fast_scroll ? c_pink : c_magenta );
    print_hint( "TOGGLE_OVERMAP_ONLY_TRAVEL", uistate.overmap_only_auto_travel ? c_pink : c_magenta );
}

void overmap_sidebar::draw_quick_reference()
{
    draw_sidebar_text( _( "Use movement keys to pan." ), c_magenta );
    draw_sidebar_text( string_format( _( "Press %s to preview efficient route." ),
                                      ictxt.get_desc( "CHOOSE_DESTINATION" ) ), c_magenta );
    draw_sidebar_text( string_format( _( "Press %s to preview direct route." ),
                                      ictxt.get_desc( "CHOOSE_DESTINATION_DIRECT" ) ), c_magenta );
    draw_sidebar_text( _( "Press route button again to confirm." ), c_magenta );
    print_hint( "LEVEL_UP" );
    print_hint( "LEVEL_DOWN" );
    print_hint( "look" );
    print_hint( "CENTER" );
    print_hint( "CENTER_ON_DESTINATION" );
    print_hint( "GO_TO_DESTINATION" );
    print_hint( "SEARCH" );
    print_hint( "CREATE_NOTE" );
    print_hint( "DELETE_NOTE" );
    print_hint( "MARK_DANGER" );
    print_hint( "LIST_NOTES" );
    print_hint( "CREATE_POINT_OF_INTEREST" );
    print_hint( "MISSIONS" );
    if( north_america::active() ) {
        print_hint( "NORTH_AMERICA_ATLAS" );
    }
}

void overmap_sidebar::draw_layer_info()
{

    const tripoint_abs_omt &cursor_pos = draw_data.cursor_pos;
    const bool show_overlays = uistate.overmap_show_overlays || uistate.overmap_blinking;
    const bool is_explored = overmap_buffer.is_explored( cursor_pos );

    print_hint( "TOGGLE_MAP_NOTES", uistate.overmap_show_map_notes ? c_pink : c_magenta );
    print_hint( "TOGGLE_BLINKING", uistate.overmap_blinking ? c_pink : c_magenta );
    print_hint( "TOGGLE_OVERLAYS", show_overlays ? c_pink : c_magenta );
    print_hint( "TOGGLE_CITY_LABELS", uistate.overmap_show_city_labels ? c_pink : c_magenta );
    print_hint( "TOGGLE_HORDES", uistate.overmap_show_hordes ? c_pink : c_magenta );
    print_hint( "TOGGLE_MAP_REVEALS", uistate.overmap_show_revealed_omts ? c_pink : c_magenta );
    print_hint( "TOGGLE_EXPLORED", is_explored ? c_pink : c_magenta );
    print_hint( "TOGGLE_FOREST_TRAILS", uistate.overmap_show_forest_trails ? c_pink : c_magenta );
    print_hint( "TOGGLE_OVERMAP_WEATHER",
                !get_map().is_outside( get_player_character().pos_bub() ) ? c_dark_gray :
                uistate.overmap_visible_weather ? c_pink : c_magenta );
}

void overmap_sidebar::draw_debug()
{
    const tripoint_abs_omt &cursor_pos = draw_data.cursor_pos;
    avatar &player_character = get_avatar();
    // Debug vision allows seeing everything
    const bool has_debug_vision = player_character.has_trait( trait_DEBUG_NIGHTVISION );
    om_vision_level center_vision = has_debug_vision ? om_vision_level::full :
                                    overmap_buffer.seen( cursor_pos );

    if( debug_mode ) {
        print_hint( "TOGGLE_LAND_USE_CODES", uistate.overmap_show_land_use_codes ? c_pink : c_magenta );
    }
    if( draw_data.debug_editor ) {
        print_hint( "REVEAL_MAP", c_light_blue );
        print_hint( "LONG_TELEPORT", c_light_blue );
        print_hint( "PLACE_SPECIAL", c_light_blue );
        print_hint( "PLACE_TERRAIN", c_light_blue );
        print_hint( "SET_SPECIAL_ARGS", c_light_blue );
        print_hint( "MODIFY_HORDE", c_light_blue );
        print_hint( "PRINT_NOISE_MAPS", c_light_blue );
    }

    if( ( draw_data.debug_editor && center_vision != om_vision_level::unseen ) ||
        draw_data.debug_info ) {
        draw_sidebar_text( string_format( "current dimension: %s",
                                          g->get_dimension_prefix().str() ), c_white );
        draw_sidebar_text( string_format( "abs_omt: %s", display::overmap_position_text( cursor_pos ) ),
                           c_white );
        const oter_t &oter = overmap_buffer.ter( cursor_pos ).obj();
        draw_sidebar_text( string_format( "oter: %s (rot %d)", oter.id.str(),
                                          oter.get_rotation() ), c_white );
        draw_sidebar_text( string_format( "oter_type: %s", oter.get_type_id().str() ), c_white );
        // tileset ids come with a prefix that must be stripped
        draw_sidebar_text( string_format( "tileset id: '%s'",
                                          oter.get_tileset_id( center_vision ).substr( 3 ) ), c_white );
        std::vector<oter_id> predecessors = overmap_buffer.predecessors( cursor_pos );
        if( !predecessors.empty() ) {
            draw_sidebar_text( "predecessors:", c_white );
            for( auto pred = predecessors.rbegin(); pred != predecessors.rend(); ++pred ) {
                draw_sidebar_text( string_format( "- %s", pred->id().str() ), c_white );
            }
        }

        auto print_arguments = [&]( std::unordered_map<std::string, cata_variant> &map ) {
            for( const std::pair<const std::string, cata_variant> &arg : map ) {
                draw_sidebar_text( string_format( "%s = %s", arg.first, arg.second.get_string() ),
                                   c_white );
            }
        };
        std::optional<mapgen_arguments> *args = overmap_buffer.mapgen_args( cursor_pos );
        if( args ) {
            if( *args ) {
                print_arguments( ( **args ).map );
            } else {
                draw_sidebar_text( "Special scoped parameter values not set yet", c_yellow );
            }
        }
        std::optional<mapgen_arguments> args_omt_stack =
            overmap_buffer.get_existing_omt_stack_arguments( cursor_pos.xy() );
        if( args_omt_stack ) {
            print_arguments( args_omt_stack->map );
        }

        for( cube_direction dir : all_enum_values<cube_direction>() ) {
            if( std::string *join = overmap_buffer.join_used_at( { cursor_pos, dir } ) ) {
                draw_sidebar_text( string_format( "join %s: %s", io::enum_to_string( dir ), *join ),
                                   c_white );
            }
        }

        std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> hordes =
            overmap_buffer.hordes_at( cursor_pos );

        if( !hordes.empty() ) {
            int horde_size = 0;
            for( std::unordered_map<tripoint_abs_ms, horde_entity> *horde : hordes ) {
                horde_size += horde->size();
                for( std::pair<const tripoint_abs_ms, horde_entity> &entity : *horde ) {
                    const mtype *horde_type = entity.second.get_type();
                    ImGui::Indent();
                    draw_sidebar_text( string_format( "Species: %s", horde_type->nname() ), c_blue );
                    draw_sidebar_text( string_format( "Interest: %d", entity.second.tracking_intensity ),
                                       c_blue );
                    draw_sidebar_text( string_format( "Target: %s",
                                                      entity.second.destination.to_string() ), c_blue );
                    ImGui::Unindent();
                    //mvwprintz(wbar, desc_pos + point(0, line_number++), c_red, "x"); ???
                }
            }
            draw_sidebar_text( string_format( "Horde, population: %d", horde_size ), c_white );
        }
    }
}

void overmap_sidebar::draw_mission_info()
{
    const tripoint_abs_omt &cursor_pos = draw_data.cursor_pos;
    avatar &player_character = get_avatar();
    const tripoint_abs_omt target = player_character.get_active_mission_target();
    const bool has_target = !target.is_invalid();

    if( has_target ) {
        const int distance = rl_dist( cursor_pos, target );
        std::string mission_name;
        mission *current_mission = player_character.get_active_mission();

        if( current_mission != nullptr ) {
            mission_name = player_character.get_active_mission()->name();

            draw_sidebar_text( _( "Current objective:" ), c_white );
        } else {
            mission_name = player_character.get_active_point_of_interest().text;

            draw_sidebar_text( _( "Current Point of Interest:" ), c_white );
        }
        draw_sidebar_text( mission_name, c_light_blue );
        const int above_below = target.z() - cursor_pos.z();
        std::string msg;
        if( above_below > 0 ) {
            msg = _( "Above us" );
        } else if( above_below < 0 ) {
            msg = _( "Below us" );
        }
        // One OMT is 24 tiles across, at 1x1 meters each, so we can simply do number of OMTs * 24
        units::length actual_distance = distance * 24_meter;
        const std::string dir_arrow = direction_arrow( direction_from( cursor_pos.xy(), target.xy() ) );
        //~Parenthesis is a real-world value for distance. Example string: "223 tiles (5.35km) ⇗"
        const std::string distance_str = string_format( _( "%1$d tiles (%2$s) %3$s" ),
                                         distance, length_to_string_approx( actual_distance ), dir_arrow );
        draw_sidebar_text( string_format( _( "Distance: %s" ), distance_str ), c_white );
        if( !msg.empty() ) {
            draw_sidebar_text( msg, c_white );
        }
    } else {
        draw_sidebar_text( _( "No mission selected." ), c_white );
    }
}

cataimgui::bounds overmap_sidebar::get_bounds()
{
#ifdef TILES
    float character_cell_width = static_cast<float>( fontwidth );
#else
    float character_cell_width = 1.0;
#endif
    ImVec2 viewport = ImGui::GetMainViewport()->WorkSize;
    // OVERMAP_LEGEND_WIDTH is our width in character cells in the
    // old-school terminal emulation, even though the overmap tiles
    // are a different size entirely.
    float width = static_cast<float>( OVERMAP_LEGEND_WIDTH ) * character_cell_width;
    float window_x_position = viewport.x - width;
    return { window_x_position,
             0,
             viewport.x - window_x_position,
             viewport.y
           };
}

void overmap_sidebar_uistate::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "overmap_sidebar_quickref", quickref_header );
    json.member( "overmap_sidebar_layers", layers_header );
    json.member( "overmap_sidebar_debug", debug_header );
    json.end_object();
}

void overmap_sidebar_uistate::deserialize( const JsonObject &jo )
{
    mandatory( jo, false, "overmap_sidebar_quickref", quickref_header );
    mandatory( jo, false, "overmap_sidebar_layers", layers_header );
    mandatory( jo, false, "overmap_sidebar_debug", debug_header );
}

namespace overmap_ui
{
// returns true if a note was created or edited, false otherwise
static bool create_note( const tripoint_abs_omt &curs,
                         std::optional<std::string> context = std::nullopt );

// returns true if a point of interest was created or deleted, false otherwise
static bool toggle_point_of_interest( const tripoint_abs_omt &curs );

// {note symbol, note color, offset to text}
std::tuple<char, nc_color, size_t> get_note_display_info( std::string_view note )
{
    std::tuple<char, nc_color, size_t> result {'N', c_yellow, 0};
    bool set_color  = false;
    bool set_symbol = false;

    size_t pos = 0;
    for( int i = 0; i < 2; ++i ) {
        // find the first non-whitespace non-delimiter
        pos = note.find_first_not_of( " :;", pos, 3 );
        if( pos == std::string::npos ) {
            return result;
        }

        // find the first following delimiter
        const size_t end = note.find_first_of( " :;", pos, 3 );
        if( end == std::string::npos ) {
            return result;
        }

        // set color or symbol
        if( !set_symbol && note[end] == ':' ) {
            std::get<0>( result ) = note[end - 1];
            std::get<2>( result ) = end + 1;
            set_symbol = true;
        } else if( !set_color && note[end] == ';' ) {
            std::get<1>( result ) = get_note_color( note.substr( pos, end - pos ) );
            std::get<2>( result ) = end + 1;
            set_color = true;
        }

        pos = end + 1;
    }

    return result;
}

static std::array<std::pair<nc_color, std::string>, npm_width *npm_height> get_overmap_neighbors(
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
        om_vision_level vision = has_debug_vision ? om_vision_level::full :
                                 overmap_buffer.seen( dest );
        if( vision != om_vision_level::unseen ) {
            // Only load terrain if we can actually see it
            oter_id cur_ter = overmap_buffer.ter( dest );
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

static void update_note_preview( std::string_view note,
                                 const std::array<std::pair<nc_color, std::string>, npm_width *npm_height> &map_around,
                                 const std::tuple<catacurses::window *, catacurses::window *, catacurses::window *>
                                 &preview_windows )
{
    auto om_symbol = get_note_display_info( note );
    const nc_color note_color = std::get<1>( om_symbol );
    const char symbol = std::get<0>( om_symbol );
    const std::string_view note_text = note.substr( std::get<2>( om_symbol ), std::string::npos );

    catacurses::window *w_preview = std::get<0>( preview_windows );
    catacurses::window *w_preview_title = std::get<1>( preview_windows );
    catacurses::window *w_preview_map   = std::get<2>( preview_windows );

    draw_border( *w_preview );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwprintz( *w_preview, point( 1, 1 ), c_white, _( "Note preview" ) );
    wnoutrefresh( *w_preview );

    werase( *w_preview_title );
    nc_color default_color = c_unset;
    print_colored_text( *w_preview_title, point::zero, default_color, note_color, note_text,
                        report_color_error::no );
    int note_text_width = utf8_width( note_text );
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

weather_type_id get_weather_at_point( const tripoint_abs_omt &pos )
{
    // Weather calculation is a bit expensive, so it's cached here.
    static std::map<tripoint_abs_omt, weather_type_id> weather_cache;
    static time_point last_weather_display = calendar::before_time_starts;
    if( last_weather_display != calendar::turn ) {
        last_weather_display = calendar::turn;
        weather_cache.clear();
    }
    auto iter = weather_cache.find( pos );
    if( iter == weather_cache.end() ) {
        const tripoint_abs_ms abs_ms_pos = project_to<coords::ms>( pos );
        const weather_generator_id &wgen = overmap_buffer.get_settings( pos ).weather;
        const weather_type_id weather = wgen->get_weather_conditions( abs_ms_pos, calendar::turn,
                                        g->get_seed() );
        iter = weather_cache.insert( std::make_pair( pos, weather ) ).first;
    }
    return iter->second;
}

static bool get_scent_glyph( const tripoint_abs_omt &pos, nc_color &ter_color,
                             std::string &ter_sym )
{
    scent_trace possible_scent = overmap_buffer.scent_at( pos );
    if( possible_scent.creation_time != calendar::before_time_starts ) {
        color_manager &color_list = get_all_colors();
        int i = 0;
        time_duration scent_age = calendar::turn - possible_scent.creation_time;
        while( i < num_colors && scent_age > 0_turns ) {
            i++;
            scent_age /= 10;
        }
        ter_color = color_list.get( static_cast<color_id>( i ) );
        int scent_strength = possible_scent.initial_strength;
        char c = '0';
        while( c <= '9' && scent_strength > 0 ) {
            c++;
            scent_strength /= 10;
        }
        ter_sym = std::string( 1, c );
        return true;
    }
    // but it makes no scents!
    return false;
}

static void draw_city_labels( const catacurses::window &w, const tripoint_abs_omt &center )
{
    const int win_x_max = getmaxx( w );
    const int win_y_max = getmaxy( w );
    const int sm_radius = std::max( win_x_max, win_y_max );

    const point screen_center_pos( win_x_max / 2, win_y_max / 2 );

    for( const city_reference &element : overmap_buffer.get_cities_near(
             project_to<coords::sm>( center ), sm_radius ) ) {
        const point_abs_omt city_pos =
            project_to<coords::omt>( element.abs_sm_pos.xy() );
        const point_rel_omt screen_pos( city_pos - center.xy() + screen_center_pos );

        const int text_width = utf8_width( element.city->name, true );
        const int text_x_min = screen_pos.x() - text_width / 2;
        const int text_x_max = text_x_min + text_width;
        const int text_y = screen_pos.y();

        if( text_x_min < 0 ||
            text_x_max > win_x_max ||
            text_y < 0 ||
            text_y > win_y_max ) {
            continue;   // outside of the window bounds.
        }

        if( screen_center_pos.x >= ( text_x_min - 1 ) &&
            screen_center_pos.x <= text_x_max &&
            screen_center_pos.y >= ( text_y - 1 ) &&
            screen_center_pos.y <= ( text_y + 1 ) ) {
            continue;   // right under the cursor.
        }

        if( !overmap_buffer.seen_more_than( tripoint_abs_omt( city_pos, 0 ),
                                            om_vision_level::outlines ) ) {
            continue;   // haven't seen it.
        }

        mvwprintz( w, point( text_x_min, text_y ), i_yellow, element.city->name );
    }
}

static void draw_camp_labels( const catacurses::window &w, const tripoint_abs_omt &center )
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
        const int text_width = utf8_width( element.camp->camp_name(), true );
        const int text_x_min = screen_pos.x - text_width / 2;
        const int text_x_max = text_x_min + text_width;
        const int text_y = screen_pos.y;
        const std::string camp_name = element.camp->camp_name();
        if( text_x_min < 0 ||
            text_x_max > win_x_max ||
            text_y < 0 ||
            text_y > win_y_max ) {
            continue;   // outside of the window bounds.
        }

        if( screen_center_pos.x >= ( text_x_min - 1 ) &&
            screen_center_pos.x <= text_x_max &&
            screen_center_pos.y >= ( text_y - 1 ) &&
            screen_center_pos.y <= ( text_y + 1 ) ) {
            continue;   // right under the cursor.
        }

        if( !overmap_buffer.seen_more_than( camp_pos,
                                            om_vision_level::outlines ) ) {
            continue;   // haven't seen it.
        }

        mvwprintz( w, point( text_x_min, text_y ), i_white, camp_name );
    }
}

namespace
{
class map_notes_callback : public uilist_callback
{
    private:
        overmapbuffer::t_notes_vector _notes;
        int _z;
        int _selected = 0;

        catacurses::window w_preview;
        catacurses::window w_preview_title;
        catacurses::window w_preview_map;
        std::tuple<catacurses::window *, catacurses::window *, catacurses::window *> preview_windows;
        ui_adaptor ui;

        point_abs_omt point_selected() {
            return _notes[_selected].first;
        }
        tripoint_abs_omt note_location() {
            return tripoint_abs_omt( point_selected(), _z );
        }
    public:
        map_notes_callback( const overmapbuffer::t_notes_vector &notes, int z )
            : _notes( notes ), _z( z ) {
            ui.on_screen_resize( [this]( ui_adaptor & ui ) {
                w_preview = catacurses::newwin( npm_height + 2, max_note_display_length - npm_width - 1,
                                                point( npm_width + 2, 2 ) );
                w_preview_title = catacurses::newwin( 2, max_note_display_length + 1, point::zero );
                w_preview_map = catacurses::newwin( npm_height + 2, npm_width + 2, point( 0, 2 ) );
                preview_windows = std::make_tuple( &w_preview, &w_preview_title, &w_preview_map );

                ui.position( point::zero, point( max_note_display_length + 1, npm_height + 4 ) );
            } );
            ui.mark_resize();

            ui.on_redraw( [this]( const ui_adaptor & ) {
                if( _selected >= 0 && static_cast<size_t>( _selected ) < _notes.size() ) {
                    const tripoint_abs_omt note_pos = note_location();
                    const auto map_around = get_overmap_neighbors( note_pos );
                    update_note_preview( overmap_buffer.note( note_pos ), map_around, preview_windows );
                } else {
                    update_note_preview( {}, {}, preview_windows );
                }
            } );
        }
        bool key( const input_context &ctxt, const input_event &event, int, uilist *menu ) override {
            _selected = menu->selected;
            if( _selected >= 0 && _selected < static_cast<int>( _notes.size() ) ) {
                const std::string &action = ctxt.input_to_action( event );
                if( action == "DELETE_NOTE" ) {
                    if( overmap_buffer.has_note( note_location() ) &&
                        query_yn( _( "Really delete note?" ) ) ) {
                        overmap_buffer.delete_note( note_location() );
                        cata_mp::mp_sync_note_delete( note_location() );
                    }
                    menu->ret = UILIST_MAP_NOTE_DELETED;
                    return true;
                }
                if( action == "EDIT_NOTE" ) {
                    if( create_note( note_location() ) ) {
                        menu->ret = UILIST_MAP_NOTE_EDITED;
                    }
                    return true;
                }
                if( action == "MARK_DANGER" ) {
                    const int danger_radius = overmap_buffer.note_danger_radius( note_location() );
                    if( danger_radius >= 0 &&
                        query_yn( _( "Remove dangerous mark?" ) ) ) {
                        overmap_buffer.mark_note_dangerous( note_location(), 0, false );
                        menu->ret = UILIST_MAP_NOTE_EDITED;
                        return true;
                    } else {
                        bool has_note = overmap_buffer.has_note( note_location() );
                        if( !has_note ) {
                            has_note = create_note( note_location(), _( "Create a danger note." ) );
                        }
                        if( !has_note ) {
                            return true;
                        }
                        const int max_amount = 20;
                        int amount = clamp( danger_radius, 0, max_amount );
                        // NOLINTNEXTLINE(cata-text-style): No need for two whitespaces
                        if( query_int( amount, true, _( "Danger radius in overmap squares? (0-%d)" ), max_amount )
                            && amount >= 0 && amount <= max_amount ) {
                            overmap_buffer.mark_note_dangerous( note_location(), amount, true );
                            menu->ret = UILIST_MAP_NOTE_EDITED;
                            return true;
                        }
                    }
                }
            }
            return false;
        }
        void select( uilist *menu ) override {
            _selected = menu->selected;
            ui.invalidate_ui();
        }
};
} // namespace

static point_abs_omt draw_notes( const tripoint_abs_omt &origin )
{
    point_abs_omt result = point_abs_omt::invalid;

    bool refresh = true;
    bool first = true;
    uilist nmenu;
    while( refresh ) {
        refresh = false;
        nmenu.color_error( false );
        int selected = nmenu.selected;
        nmenu.init();
        nmenu.selected = selected;
        nmenu.desc_enabled = true;
        nmenu.input_category = "OVERMAP_NOTES";
        nmenu.additional_actions.emplace_back( "DELETE_NOTE", translation() );
        nmenu.additional_actions.emplace_back( "EDIT_NOTE", translation() );
        nmenu.additional_actions.emplace_back( "MARK_DANGER", translation() );
        const input_context ctxt( nmenu.input_category, keyboard_mode::keycode );
        nmenu.text = string_format(
                         _( "<%s> - center on note, <%s> - edit note, <%s> - mark as dangerous, <%s> - delete note, <%s> - close window" ),
                         colorize( ctxt.get_desc( "CONFIRM", 1 ), c_yellow ),
                         colorize( ctxt.get_desc( "EDIT_NOTE", 1 ), c_yellow ),
                         colorize( ctxt.get_desc( "MARK_DANGER", 1 ), c_red ),
                         colorize( ctxt.get_desc( "DELETE_NOTE", 1 ), c_yellow ),
                         colorize( ctxt.get_desc( "QUIT", 1 ), c_yellow )
                     );
        int row = 0;
        overmapbuffer::t_notes_vector notes = overmap_buffer.get_all_notes( origin.z() );
        nmenu.title = string_format( _( "Map notes (%d)" ), notes.size() );
        for( const auto &point_with_note : notes ) {
            const point_abs_omt p = point_with_note.first;
            if( first && p == origin.xy() ) {
                nmenu.selected = row;
            }
            const std::string &note = point_with_note.second;
            auto om_symbol = get_note_display_info( note );
            const nc_color note_color = std::get<1>( om_symbol );
            const std::string note_symbol = std::string( 1, std::get<0>( om_symbol ) );
            const std::string note_text = note.substr( std::get<2>( om_symbol ), std::string::npos );
            point_abs_omt p_omt( p );
            const point_abs_omt p_player = get_player_character().pos_abs_omt().xy();
            const int distance_player = rl_dist( p_player, p_omt );
            const point_abs_sm sm_pos = project_to<coords::sm>( p_omt );
            const point_abs_om p_om = project_to<coords::om>( p_omt );
            const std::string location_desc =
                overmap_buffer.get_description_at( tripoint_abs_sm( sm_pos, origin.z() ),
                                                   get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) );
            const bool is_dangerous =
                overmap_buffer.is_marked_dangerous( tripoint_abs_omt( p, origin.z() ) );
            const int note_danger_radius = overmap_buffer.note_danger_radius( tripoint_abs_omt( p,
                                           origin.z() ) );
            nc_color bracket_color = note_danger_radius >= 0 ? c_red : c_light_gray;
            std::string danger_desc_text = note_danger_radius >= 0 ? string_format(
                                               _( "DANGEROUS AREA!  (R=%d)" ),
                                               note_danger_radius ) : is_dangerous ? _( "IN DANGEROUS AREA!" ) : "";
            nmenu.addentry_desc(
                string_format( colorize( _( "[%s] %s" ), bracket_color ), colorize( note_symbol, note_color ),
                               note_text ),
                string_format(
                    _( "<color_red>LEVEL %i, %d'%d, %d'%d</color>: %s "
                       "(Distance: <color_white>%d</color>) <color_red>%s</color>" ),
                    origin.z(), p_om.x(), p_omt.x(), p_om.y(), p_omt.y(), location_desc,
                    distance_player, danger_desc_text ) );
            nmenu.entries[row].ctxt =
                string_format( _( "<color_light_gray>Distance: </color><color_white>%d</color>" ),
                               distance_player );
            row++;
        }
        map_notes_callback cb( notes, origin.z() );
        nmenu.callback = &cb;
        nmenu.query();
        if( nmenu.ret == UILIST_MAP_NOTE_DELETED || nmenu.ret == UILIST_MAP_NOTE_EDITED ) {
            refresh = true;
        } else if( nmenu.ret >= 0 && nmenu.ret < static_cast<int>( notes.size() ) ) {
            result = notes[nmenu.ret].first;
            refresh = false;
        }
        first = false;
    }
    return result;
}

static bool get_and_assign_los( int &los, avatar &player_character, const tripoint_abs_omt &omp,
                                const int &sight_points )
{
    if( los == -1 ) {
        los = player_character.overmap_los( omp, sight_points );
    }

    return los;
}

static std::unordered_map<point_abs_omt, bool> generated_omts;

bool is_generated_omt( const point_abs_omt &omp )
{
    if( const auto it = generated_omts.find( omp ); it != generated_omts.end() ) {
        return it->second;
    }
    const bool generated = MAPBUFFER.submap_exists_approx( { project_to<coords::sm>( omp ), 0 } );
    generated_omts.insert( { omp, generated } );
    return generated;
}

static void draw_ascii( const catacurses::window &w, overmap_draw_data_t &data )
{
    const tripoint_abs_omt &orig = data.origin_pos;
    const tripoint_abs_omt &cursor_pos = data.cursor_pos;
    const std::vector<tripoint_abs_omt> &display_path = data.display_path;
    bool blink = uistate.overmap_show_overlays;

    const int om_map_width = OVERMAP_WINDOW_WIDTH;
    const int om_map_height = OVERMAP_WINDOW_HEIGHT;
    const int om_half_width = om_map_width / 2;
    const int om_half_height = om_map_height / 2;

    avatar &player_character = get_avatar();
    // Target of current objective
    const tripoint_abs_omt target = player_character.get_active_mission_target();
    const bool has_target = !target.is_invalid();
    oter_id ccur_ter = oter_str_id::NULL_ID();
    // Debug vision allows seeing everything
    const bool has_debug_vision = player_character.has_trait( trait_DEBUG_NIGHTVISION );
    // sight_points is hoisted for speed reasons.
    const int sight_points = !has_debug_vision ?
                             player_character.overmap_modified_sight_range( g->light_level( player_character.posz() ) ) :
                             100;

    oter_display_lru lru_cache;
    oter_display_options oter_opts( orig, sight_points );
    oter_opts.show_weather = ( uistate.overmap_debug_weather || uistate.overmap_visible_weather ) &&
                             cursor_pos.z() == OVERMAP_HEIGHT;
    oter_opts.show_pc = true;
    oter_opts.debug_scent = data.debug_scent;
    oter_opts.show_map_revealed = uistate.overmap_show_revealed_omts;
    oter_opts.showhordes = uistate.overmap_show_hordes;
    oter_opts.show_explored = data.show_explored;

    std::string &sZoneName = oter_opts.sZoneName;
    tripoint_abs_omt &tripointZone = oter_opts.tripointZone;

    oter_opts.mission_target = target;

    std::vector<std::pair<nc_color, std::string>> corner_text;

    if( data.overmap_only_auto_travel ) {
        tripoint_abs_omt &next_path = player_character.omt_path.back();
        data.cursor_pos = next_path;
        oter_opts.center = next_path;
        blink = true;
        corner_text.emplace_back( c_yellow, _( "AUTO TRAVELING" ) );
    }
    oter_opts.blink = blink;

    if( data.zone_position ) {
        sZoneName = data.zone_name;
        tripointZone = *data.zone_position;
    }

    const tripoint_abs_omt corner = cursor_pos - point( om_half_width, om_half_height );

    // For use with place_special: cache the color and symbol of each submap
    // and record the bounds to optimize lookups below
    std::unordered_map<point_rel_omt, std::pair<std::string, nc_color>> special_cache;

    point_rel_omt s_begin;
    point_rel_omt s_end;
    if( blink && uistate.place_special ) {
        for( const overmap_special_terrain &s_ter : uistate.place_special->preview_terrains() ) {
            // Preview should only yield the terrains on the zero z-level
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

    // Cache NPCs since time to draw them is linear (per seen tile) with their count
    std::unordered_set<tripoint_abs_omt> &npc_path_route = oter_opts.npc_path_route;
    std::unordered_map<point_abs_omt, int> &player_path_route = oter_opts.player_path_route;
    std::unordered_map<tripoint_abs_omt, oter_display_options::npc_coloring> &npc_color =
        oter_opts.npc_color;
    auto npcs_near_player = overmap_buffer.get_npcs_near_player( sight_points );
    if( blink ) {
        // get seen NPCs
        for( const auto &np : npcs_near_player ) {
            if( np->posz() != cursor_pos.z() ) {
                continue;
            }

            // Since most hostiles are "bandits", including *ambushes*, being able to see them in advance makes them largely impotent.
            // This can be revisited when/if we get NPC overmap behavior to act in a more directed hostile fashion.
            if( np->guaranteed_hostile() ) {
                continue;
            }

            const tripoint_abs_omt pos = np->pos_abs_omt();
            if( has_debug_vision || overmap_buffer.seen_more_than( pos, om_vision_level::details ) ) {
                auto iter = npc_color.find( pos );
                nc_color np_color = np->basic_symbol_color();
                if( iter == npc_color.end() ) {
                    npc_color[pos] = { np_color, 1 };
                } else {
                    iter->second.count++;
                    // Randomly change to new NPC's color
                    if( iter->second.color != np_color && one_in( iter->second.count ) ) {
                        iter->second.color = np_color;
                    }
                }
            }
        }
        std::vector<npc *> followers;
        overmap_buffer.populate_followers_vec( followers );
        if( !display_path.empty() ) {
            for( const tripoint_abs_omt &elem : display_path ) {
                npc_path_route.insert( elem );
            }
        }
        // get all traveling NPCs for the debug menu to show pathfinding routes.
        if( g->debug_pathfinding ) {
            for( auto &elem : overmap_buffer.get_npcs_near_player( 200 ) ) {
                if( !elem ) {
                    continue;
                }
                npc *npc_to_add = elem.get();
                if( npc_to_add->mission == NPC_MISSION_TRAVELLING && !npc_to_add->omt_path.empty() ) {
                    for( auto &elem : npc_to_add->omt_path ) {
                        npc_path_route.insert( elem );
                    }
                }
            }
        }
        for( auto &elem : player_character.omt_path ) {
            player_path_route[ elem.xy() ] = elem.z();
        }
        for( npc * const &np : followers ) {
            if( np->posz() != cursor_pos.z() ) {
                continue;
            }
            const tripoint_abs_omt pos = np->pos_abs_omt();
            auto iter = npc_color.find( pos );
            nc_color np_color = np->basic_symbol_color();
            if( iter == npc_color.end() ) {
                npc_color[pos] = { np_color, 1 };
            } else {
                iter->second.count++;
                // Randomly change to new NPC's color
                if( iter->second.color != np_color && one_in( iter->second.count ) ) {
                    iter->second.color = np_color;
                }
            }
        }
    }

    for( int i = 0; i < om_map_width; ++i ) {
        for( int j = 0; j < om_map_height; ++j ) {
            const tripoint_abs_omt omp = corner + point( i, j );
            oter_id cur_ter = oter_str_id::NULL_ID();
            nc_color ter_color = c_black;
            std::string ter_sym = " ";

            const om_vision_level vision = has_debug_vision ? om_vision_level::full :
                                           overmap_buffer.seen( omp );
            if( vision == om_vision_level::unseen ) {
                // Only load terrain if we can actually see it
                cur_ter = overmap_buffer.ter( omp );
            }

            oter_display_args oter_args( vision );
            std::tie( ter_sym, ter_color ) = oter_symbol_and_color( omp, oter_args, oter_opts, &lru_cache );

            // Are we debugging monster groups?
            if( blink && uistate.overmap_debug_mongroup ) {
                // TODO Check if this tile is a target of the currently highlighted horde.
                std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> hordes = overmap_buffer.hordes_at(
                            omp );
                if( !hordes.empty() ) {
                    ter_sym = "+";
                } else {
                    const auto &groups = overmap_buffer.monsters_at( omp );
                    for( const mongroup *mgp : groups ) {
                        if( mgp->type == GROUP_FOREST ) {
                            // Don't flood the map with forest creatures.
                            continue;
                        }
                        if( mgp->horde && mgp->type == GROUP_NEMESIS ) {
                            // nemesis horde shows as &
                            ter_sym = "&";
                            ter_color = c_red;
                            break;
                        }
                        // Regular groups show as -
                        ter_sym = "-";
                    }
                }
                // Set the color only if we encountered an eligible group.
                if( ter_sym == "+" || ter_sym == "-" ) {
                    if( get_and_assign_los( oter_args.los, player_character, omp, sight_points ) ) {
                        ter_color = c_light_blue;
                    } else {
                        ter_color = c_blue;
                    }
                }
            }

            // Preview for place_terrain or place_special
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
                // Highlight areas that already have been generated
                if( is_generated_omt( omp.xy() ) ) {
                    ter_color = red_background( ter_color );
                }
            }

            if( omp.xy() == cursor_pos.xy() && !uistate.place_special ) {
                ccur_ter = cur_ter;
                mvwputch_hi( w, point( i, j ), ter_color, ter_sym );
            } else {
                mvwputch( w, point( i, j ), ter_color, ter_sym );
            }
        }
    }

    if( uistate.overmap_show_city_labels ) {
        if( ui::omap::label_visible_at_z( 0, cursor_pos.z() ) ) {
            draw_city_labels( w, cursor_pos );
        }
        draw_camp_labels( w, cursor_pos );
    }

    half_open_rectangle<point_abs_omt> screen_bounds(
        corner.xy(), corner.xy() + point( om_map_width, om_map_height ) );

    if( has_target && blink && !screen_bounds.contains( target.xy() ) ) {
        point_rel_omt marker = clamp( target.xy(), screen_bounds ) - corner.xy();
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
                break; //Do nothing
        }
        mvwputch( w, marker.raw(), c_red, marker_sym );
    }

    if( !data.message.empty() ) {
        corner_text.emplace_back( c_white, data.message );
    }

    if( oter_opts.show_weather ) {
        corner_text.emplace_back( c_yellow, _( "WEATHER MODE" ) );
    }

    if( uistate.overmap_show_map_notes ) {
        const std::string &note_text = overmap_buffer.note( cursor_pos );
        if( !note_text.empty() ) {
            const std::tuple<char, nc_color, size_t> note_info = get_note_display_info(
                        note_text );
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
        for( const auto &npc : npcs_near_player ) {
            if( !npc->marked_for_death && npc->pos_abs_omt() == cursor_pos && !npc->guaranteed_hostile() ) {
                corner_text.emplace_back( npc->basic_symbol_color(), npc->get_name() );
            }
        }
    }

    for( om_vehicle &v : overmap_buffer.get_vehicle( cursor_pos ) ) {
        corner_text.emplace_back( c_white, v.name );
    }
    for( const overmap_tracked_pet &pet : overmap_buffer.get_tracked_pets( cursor_pos ) ) {
        corner_text.emplace_back( c_light_green, string_format( _( "%s (last known position)" ),
                                  pet.name ) );
    }

    if( !corner_text.empty() ) {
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
        mvwaddch( w, point::south_east, LINE_OXXO ); // .-
        mvwhline( w, point( 2, 1 ), LINE_OXOX, maxlen ); // -
        mvwaddch( w, point( 1, corner_text.size() + 2 ), LINE_XXOO ); // '-
        mvwvline( w, point( 1, 2 ), LINE_XOXO, corner_text.size() ); // |
        mvwvline( w, point( maxlen + 2, 2 ), LINE_XOXO, corner_text.size() ); // |
        mvwaddch( w, point( maxlen + 2, 1 ), LINE_OOXX ); // -.
        mvwhline( w, point( 2, corner_text.size() + 2 ), LINE_OXOX, maxlen + 1 ); // -
        mvwaddch( w, point( maxlen + 2, corner_text.size() + 2 ), LINE_XOOX ); // -'
        wattroff( w, c_white );
    }

    if( !sZoneName.empty() && tripointZone.xy() == cursor_pos.xy() ) {
        std::string sTemp = _( "Zone:" );
        sTemp += " " + sZoneName;

        const int length = utf8_width( sTemp );
        mvwprintz( w, point( 0, om_map_height - 1 ), c_yellow, sTemp );
        wattron( w, c_white );
        mvwhline( w, point( 0, om_map_height - 2 ), LINE_OXOX, length + 1 );
        mvwaddch( w, point( length, om_map_height - 2 ), LINE_OOXX );
        mvwaddch( w, point( length, om_map_height - 1 ), LINE_XOXO );
        wattroff( w, c_white );
    }

    // draw nice crosshair around the cursor
    if( blink && !uistate.place_terrain && !uistate.place_special ) {
        wattron( w, c_light_gray );
        mvwaddch( w, point( om_half_width - 1, om_half_height - 1 ), LINE_OXXO );
        mvwaddch( w, point( om_half_width + 1, om_half_height - 1 ), LINE_OOXX );
        mvwaddch( w, point( om_half_width - 1, om_half_height + 1 ), LINE_XXOO );
        mvwaddch( w, point( om_half_width + 1, om_half_height + 1 ), LINE_XOOX );
        wattroff( w, c_light_gray );
    }
    // Done with all drawing!
    wnoutrefresh( w );
}

#if defined(TILES)
    tiles_redraw_info redraw_info;
#endif

static void draw( overmap_draw_data_t &data )
{
    cata_assert( static_cast<bool>( data.ui ) );
#if defined( TILES )
    if( use_tiles && use_tiles_overmap ) {
        redraw_info = tiles_redraw_info { data.cursor_pos, uistate.overmap_show_overlays };
        werase( g->w_overmap );
        // trigger the actual redraw code in sdltiles.cpp
        wnoutrefresh( g->w_overmap );
        return;
    }
#endif // TILES
    draw_ascii( g->w_overmap, data );
}

static bool create_note( const tripoint_abs_omt &curs, std::optional<std::string> context )
{
    if( curs.z() < -OVERMAP_DEPTH || curs.z() > OVERMAP_HEIGHT ) {
        popup( _( "This overmap layer does not store map notes." ) );
        return false;
    }
    const std::string old_note = overmap_buffer.note( curs );
    if( !context ) {
        if( old_note.empty() ) {
            context = _( "Add a note to the map." );
        } else {
            context = _( "Edit an existing note." );
        }
    }
    std::string color_notes = string_format( "%s\n%s\n\n",
                              *context,
                              _( "For a custom GLYPH or COLOR follow the examples below.  "
                                 "Default GLYPH and COLOR looks like this: "
                                 "<color_yellow>N</color>" ) );

    color_notes += _( "Color codes: " );
    for( const std::pair<const std::string, note_color> &color_pair : get_note_color_names() ) {
        // The color index is not translatable, but the name is.
        //~ %1$s: note color abbreviation, %2$s: note color name
        color_notes += string_format( pgettext( "note color", "%1$s:%2$s, " ), color_pair.first,
                                      colorize( color_pair.second.name, color_pair.second.color ) );
    }

    std::string helper_text = string_format( ".\n\n%s\n%s\n%s\n\n",
                              _( "Type GLYPH<color_yellow>:</color>TEXT to set a custom glyph." ),
                              _( "Type COLOR<color_yellow>;</color>TEXT to set a custom color." ),
                              // NOLINTNEXTLINE(cata-text-style): literal exclamation mark
                              _( "Examples: B:Base | g;Loot | !:R;Minefield" ) );
    color_notes = color_notes.replace( color_notes.end() - 2, color_notes.end(),
                                       helper_text );
    std::string title = _( "Note:" );

    std::string new_note = old_note;
    auto map_around = get_overmap_neighbors( curs );

    catacurses::window w_preview;
    catacurses::window w_preview_title;
    catacurses::window w_preview_map;
    std::tuple<catacurses::window *, catacurses::window *, catacurses::window *> preview_windows;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        w_preview = catacurses::newwin( npm_height + 2,
                                        max_note_display_length - npm_width - 1,
                                        point( npm_width + 2, 2 ) );
        w_preview_title = catacurses::newwin( 2, max_note_display_length + 1,
                                              point::zero );
        w_preview_map = catacurses::newwin( npm_height + 2, npm_width + 2,
                                            point( 0, 2 ) );
        preview_windows = std::make_tuple( &w_preview, &w_preview_title, &w_preview_map );

        ui.position( point::zero, point( max_note_display_length + 1, npm_height + 4 ) );
    } );
    ui.mark_resize();

    ui.on_redraw( [&]( const ui_adaptor & ) {
        update_note_preview( new_note, map_around, preview_windows );
    } );

    bool esc_pressed = false;
    string_input_popup input_popup;
    input_popup
    .title( title )
    .width( max_note_length )
    .text( new_note )
    .description( color_notes )
    .title_color( c_white )
    .desc_color( c_light_gray )
    .string_color( c_yellow )
    .identifier( "map_note" );

    do {
        new_note = input_popup.query_string( false );
        if( input_popup.canceled() ) {
            new_note = old_note;
            esc_pressed = true;
            break;
        } else if( input_popup.confirmed() ) {
            break;
        }
        ui.invalidate_ui();
    } while( true );

    if( !esc_pressed && new_note.empty() && !old_note.empty() ) {
        if( query_yn( _( "Really delete note?" ) ) ) {
            overmap_buffer.delete_note( curs );
            return true;
        }
    } else if( !esc_pressed && old_note != new_note ) {
        overmap_buffer.add_note( curs, new_note );
        cata_mp::mp_sync_note_add( curs, new_note );
        return true;
    }
    return false;
}

static bool toggle_point_of_interest( const tripoint_abs_omt &curs )
{
    avatar &player_character = get_avatar();
    for( const point_of_interest &point : player_character.get_points_of_interest() ) {
        if( point.pos == curs ) {
            if( query_yn( _( "Really delete point of interest \"%s\"?" ), point.text ) ) {
                player_character.delete_point_of_interest( curs );
                return true;
            }
            return false;
        }
    }

    std::string context = _( "Add a Point of Interest entry to the Mission UI" );
    std::string title = _( "Description:" );
    std::string new_note;

    catacurses::window w_preview;
    catacurses::window w_preview_title;
    catacurses::window w_preview_map;
    std::tuple<catacurses::window *, catacurses::window *, catacurses::window *> preview_windows;

    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & ui ) {
        w_preview = catacurses::newwin( npm_height + 2,
                                        max_note_display_length - npm_width - 1,
                                        point( npm_width + 2, 2 ) );
        w_preview_title = catacurses::newwin( 2, max_note_display_length + 1,
                                              point::zero );
        w_preview_map = catacurses::newwin( npm_height + 2, npm_width + 2,
                                            point( 0, 2 ) );
        preview_windows = std::make_tuple( &w_preview, &w_preview_title, &w_preview_map );

        ui.position( point::zero, point( max_note_display_length + 1, npm_height + 4 ) );
    } );
    ui.mark_resize();

    bool esc_pressed = false;
    string_input_popup input_popup;
    input_popup
    .title( title )
    .width( max_note_length )
    .text( new_note )
    .description( context )
    .title_color( c_white )
    .desc_color( c_light_gray )
    .string_color( c_yellow )
    .identifier( "map_note" );

    do {
        new_note = input_popup.query_string( false );
        if( input_popup.canceled() ) {
            new_note = "";
            esc_pressed = true;
            break;
        } else if( input_popup.confirmed() ) {
            break;
        }
        ui.invalidate_ui();
    } while( true );

    if( !esc_pressed && !new_note.empty() ) {
        player_character.add_point_of_interest( {curs, new_note} );
        return true;
    }
    return false;
}

// if false, search yielded no results
static bool search( const ui_adaptor &om_ui, overmap_sidebar &sidebar, tripoint_abs_omt &curs,
                    const tripoint_abs_omt &orig )
{
    input_context ctxt( "STRING_INPUT" );
    std::vector<std::string> act_descs;
    const auto add_action_desc = [&]( const std::string & act, const std::string & txt ) {
        act_descs.emplace_back( ctxt.get_desc( act, txt, input_context::allow_all_keys ) );
    };
    add_action_desc( "HISTORY_UP", pgettext( "string input", "History" ) );
    add_action_desc( "TEXT.CLEAR", pgettext( "string input", "Clear text" ) );
    add_action_desc( "TEXT.QUIT", pgettext( "string input", "Abort" ) );
    add_action_desc( "TEXT.CONFIRM", pgettext( "string input", "Save" ) );
    std::string term = string_input_popup()
                       .title( _( "Search term:" ) )
                       .description( string_format( "%s\n%s",
                                     _( "Multiple entries separated with comma (,). Excludes starting with hyphen (-)." ),
                                     colorize( enumerate_as_string( act_descs, enumeration_conjunction::none ), c_green ) ) )
                       .desc_color( c_white )
                       .identifier( "overmap_search" )
                       .query_string();
    if( term.empty() ) {
        return false;
    }

    std::vector<point_abs_omt> locations;
    std::vector<point_abs_om> overmap_checked;

    const int radius = OMAPX * 5; // arbitrary
    for( const tripoint_abs_omt &p : points_in_radius( curs, radius ) ) {
        overmap_with_local_coords om_loc = overmap_buffer.get_existing_om_global( p );

        if( om_loc ) {
            tripoint_om_omt om_relative = om_loc.local;
            point_abs_om om_cache = project_to<coords::om>( p.xy() );

            if( std::find( overmap_checked.begin(), overmap_checked.end(),
                           om_cache ) == overmap_checked.end() ) {
                overmap_checked.push_back( om_cache );
                std::vector<point_abs_omt> notes = om_loc.om->find_notes( curs.z(), term );
                locations.insert( locations.end(), notes.begin(), notes.end() );
            }

            om_vision_level vision = om_loc.om->seen( om_relative );
            if( vision != om_vision_level::unseen &&
                match_include_exclude( om_loc.om->ter( om_relative )->get_name( vision ), term ) ) {
                locations.push_back( project_combine( om_loc.om->pos(), om_relative.xy() ) );
            }
        }
    }

    if( locations.empty() ) {
        sfx::play_variant_sound( "menu_error", "default", 100 );
        popup( _( "No results found within %d tiles." ), radius );
        return false;
    }

    std::sort( locations.begin(), locations.end(),
    [&]( const point_abs_omt & lhs, const point_abs_omt & rhs ) {
        return trig_dist( curs, tripoint_abs_omt( lhs, curs.z() ) ) <
               trig_dist( curs, tripoint_abs_omt( rhs, curs.z() ) );
    } );

    int i = 0;
    //Navigate through results
    const tripoint_abs_omt prev_curs = curs;

    ctxt.register_action( "NEXT_TAB", to_translation( "Next result" ) );
    ctxt.register_action( "PREV_TAB", to_translation( "Previous result" ) );
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "ANY_INPUT" );

    restore_on_out_of_scope restore_sidebar( sidebar.draw_search_controls );
    std::string button_action;
    sidebar.draw_search_controls = [&]() {
        cataimgui::TextColoredParagraph( c_light_blue, string_format( "%s %s", _( "Search:" ), term ) );
        cataimgui::TextColoredParagraph( c_light_red, string_format( "%s %d/%d",
                                         locations.size() == 1 ? _( "Result:" ) : _( "Results:" ),
                                         i + 1, locations.size() ) );
        const tripoint_abs_omt result( locations[i], orig.z() );
        cataimgui::TextColoredParagraph( c_white, string_format( "%s %d %s", _( "Direction:" ),
                                         static_cast<int>( trig_dist( orig, result ) ),
                                         direction_name_short( direction_from( orig, result ) ) ) );
        ImGui::Separator();
        const auto action_button = [&]( const std::string & action, const std::string & label ) {
            const std::string text = string_format( "%s [%s]", label, ctxt.get_desc( action ) );
            if( ImGui::Button( text.c_str() ) ) {
                button_action = action;
            }
        };
        if( locations.size() > 1 ) {
            action_button( "NEXT_TAB", _( "Next result" ) );
            action_button( "PREV_TAB", _( "Previous result" ) );
        }
        action_button( "CONFIRM", _( "Confirm" ) );
        action_button( "QUIT", _( "Quit" ) );
    };

    std::string action;
    do {
        curs.x() = locations[i].x();
        curs.y() = locations[i].y();
        om_ui.invalidate_ui();
        ui_manager::redraw();
        action = ctxt.handle_input( get_option<int>( "BLINK_SPEED" ) );
        if( !button_action.empty() ) {
            action = std::exchange( button_action, {} );
        }
        if( uistate.overmap_blinking ) {
            uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
        }
        if( action == "NEXT_TAB" ) {
            i = ( i + 1 ) % locations.size();
        } else if( action == "PREV_TAB" ) {
            i = ( i + locations.size() - 1 ) % locations.size();
        } else if( action == "QUIT" ) {
            curs = prev_curs;
            om_ui.invalidate_ui();
        }
    } while( action != "CONFIRM" && action != "QUIT" );
    return true;
}

static void place_ter_or_special( const ui_adaptor &om_ui, tripoint_abs_omt &curs,
                                  const std::string &om_action )
{
    uilist pmenu;
    // This simplifies overmap_special selection using uilist
    std::vector<const overmap_special *> oslist;
    const bool terrain = om_action == "PLACE_TERRAIN";

    if( terrain ) {
        pmenu.title = _( "Select terrain to place:" );
        for( const oter_t &oter : overmap_terrains::get_all() ) {
            const std::string entry_text =
                string_format(
                    _( "sym: [ %s %s ], color: [ %s %s], name: [ %s ], id: [ %s ]" ),
                    colorize( oter.get_symbol( om_vision_level::full ),
                              oter.get_color( om_vision_level::full ) ),
                    colorize( oter.get_symbol( om_vision_level::full, true ),
                              oter.get_color( om_vision_level::full, true ) ),
                    colorize( string_from_color( oter.get_color( om_vision_level::full ) ),
                              oter.get_color( om_vision_level::full ) ),
                    colorize( string_from_color( oter.get_color( om_vision_level::full, true ) ),
                              oter.get_color( om_vision_level::full, true ) ),
                    colorize( oter.get_name( om_vision_level::full ),
                              oter.get_color( om_vision_level::full ) ),
                    colorize( oter.id.str(), c_white ) );
            pmenu.addentry( oter.id.id().to_i(), true, 0, entry_text );
        }
    } else {
        pmenu.title = _( "Select special to place:" );
        for( const overmap_special &elem : overmap_specials::get_all() ) {
            oslist.push_back( &elem );
            const std::string entry_text = elem.id.str();
            pmenu.addentry( oslist.size() - 1, true, 0, entry_text );
        }
    }
    pmenu.query();

    if( pmenu.ret >= 0 ) {
        catacurses::window w_editor;

        ui_adaptor ui;
        ui.on_screen_resize( [&]( ui_adaptor & ui ) {
            w_editor = catacurses::newwin( 15, OVERMAP_LEGEND_WIDTH - 1,
                                           point( TERMX - OVERMAP_LEGEND_WIDTH + 1, 10 ) );

            ui.position_from_window( w_editor );
        } );
        ui.mark_resize();

        input_context ctxt( "OVERMAP_EDITOR" );
        ctxt.register_directions();
        ctxt.register_action( "SELECT" );
        ctxt.register_action( "LEVEL_UP" );
        ctxt.register_action( "LEVEL_DOWN" );
        ctxt.register_action( "zoom_in" );
        ctxt.register_action( "zoom_out" );
        ctxt.register_action( "CONFIRM" );
        ctxt.register_action( "CONFIRM_MULTIPLE" );
        ctxt.register_action( "ROTATE" );
        ctxt.register_action( "QUIT" );
        ctxt.register_action( "HELP_KEYBINDINGS" );
        ctxt.register_action( "ANY_INPUT" );

        if( terrain ) {
            uistate.place_terrain = &oter_id( pmenu.ret ).obj();
        } else {
            uistate.place_special = oslist[pmenu.ret];
        }
        // TODO: Unify these things.
        const bool can_rotate = terrain ? uistate.place_terrain->is_rotatable() :
                                uistate.place_special->is_rotatable();

        uistate.omedit_rotation = om_direction::type::none;
        // If user chose an already rotated submap, figure out its direction
        if( terrain && can_rotate ) {
            for( om_direction::type r : om_direction::all ) {
                if( uistate.place_terrain->id.id() == uistate.place_terrain->get_rotated( r ) ) {
                    uistate.omedit_rotation = r;
                    break;
                }
            }
        }

        ui.on_redraw( [&]( const ui_adaptor & ) {
            draw_border( w_editor );
            if( terrain ) {
                // NOLINTNEXTLINE(cata-use-named-point-constants)
                mvwprintz( w_editor, point( 1, 1 ), c_white, _( "Place overmap terrain:" ) );
                mvwprintz( w_editor, point( 1, 2 ), c_light_blue, "                         " );
                mvwprintz( w_editor, point( 1, 2 ), c_light_blue, uistate.place_terrain->id.c_str() );
            } else {
                mvwprintz( w_editor, point::south_east, c_white, _( "Place overmap special:" ) );
                mvwprintz( w_editor, point( 1, 2 ), c_light_blue, "                         " );
                mvwprintz( w_editor, point( 1, 2 ), c_light_blue, uistate.place_special->id.c_str() );
            }
            const std::string &rotation = om_direction::name( uistate.omedit_rotation );

            mvwprintz( w_editor, point( 1, 3 ), c_light_gray, "                         " );
            mvwprintz( w_editor, point( 1, 3 ), c_light_gray, _( "Rotation: %s %s" ), rotation,
                       can_rotate ? "" : _( "(fixed)" ) );
            fold_and_print( w_editor, point( 1, 5 ), getmaxx( w_editor ) - 2, c_red,
                            _( "Highlighted regions already have map content generated.  Their overmap id will change, but not their contents." ) );
            if( ( terrain && uistate.place_terrain->is_rotatable() ) ||
                ( !terrain && uistate.place_special->is_rotatable() ) ) {
                mvwprintz( w_editor, point( 1, 10 ), c_white, _( "[%s] Rotate" ),
                           ctxt.get_desc( "ROTATE" ) );
            }
            mvwprintz( w_editor, point( 1, 11 ), c_white, _( "[%s] Place" ),
                       ctxt.get_desc( "CONFIRM_MULTIPLE" ) );
            mvwprintz( w_editor, point( 1, 12 ), c_white, _( "[%s] Place and close" ),
                       ctxt.get_desc( "CONFIRM" ) );
            mvwprintz( w_editor, point( 1, 13 ), c_white, _( "[ESCAPE/Q] Cancel" ) );
            wnoutrefresh( w_editor );
        } );

        std::string action;
        do {
            om_ui.invalidate_ui();
            ui_manager::redraw();

            action = ctxt.handle_input( get_option<int>( "BLINK_SPEED" ) );

            if( const std::optional<tripoint_rel_omt> vec = ctxt.get_direction_rel_omt( action ) ) {
                curs += *vec;
            } else if( action == "LEVEL_DOWN" && curs.z() > -OVERMAP_DEPTH ) {
                curs.z()--;
            } else if( action == "LEVEL_UP" && curs.z() < OVERMAP_HEIGHT ) {
                curs.z()++;
            } else if( action == "SELECT" ) {
                if( std::optional<tripoint_rel_omt> mouse_pos = ctxt.get_coordinates_rel_omt( g->w_overmap,
                        point::zero, true ); mouse_pos ) {
                    curs = curs + mouse_pos->xy();
                }
            } else if( action == "zoom_out" ) {
                g->zoom_out_overmap();
                om_ui.mark_resize();
            } else if( action == "zoom_in" ) {
                g->zoom_in_overmap();
                om_ui.mark_resize();
            } else if( action == "CONFIRM" || action == "CONFIRM_MULTIPLE" ) { // Actually modify the overmap
                if( terrain ) {
                    overmap_buffer.ter_set( curs, uistate.place_terrain->id.id() );
                    overmap_buffer.set_seen( curs, om_vision_level::full );
                } else {
                    if( std::optional<std::vector<tripoint_abs_omt>> used_points =
                            overmap_buffer.place_special( *uistate.place_special, curs,
                                                          uistate.omedit_rotation, false, true ) ) {
                        for( const tripoint_abs_omt &pos : *used_points ) {
                            overmap_buffer.set_seen( pos, om_vision_level::full );
                        }
                    }
                }
            } else if( action == "ROTATE" && can_rotate ) {
                uistate.omedit_rotation = om_direction::turn_right( uistate.omedit_rotation );
                if( terrain ) {
                    uistate.place_terrain = &uistate.place_terrain->get_rotated( uistate.omedit_rotation ).obj();
                }
            }
            if( uistate.overmap_blinking ) {
                uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
            }
        } while( action != "CONFIRM" && action != "QUIT" );

        uistate.place_terrain = nullptr;
        uistate.place_special = nullptr;
    }
}

static void set_special_args( tripoint_abs_omt &curs )
{
    std::optional<mapgen_arguments> *maybe_args = overmap_buffer.mapgen_args( curs );
    if( !maybe_args ) {
        popup( _( "No overmap special args at this location." ) );
        return;
    }
    if( *maybe_args ) {
        popup( _( "Overmap special args at this location have already been set." ) );
        return;
    }
    std::optional<overmap_special_id> s = overmap_buffer.overmap_special_at( curs );
    if( !s ) {
        popup( _( "No overmap special at this location from which to fetch parameters." ) );
        return;
    }
    const overmap_special &special = **s;
    const mapgen_parameters &params = special.get_params();
    mapgen_arguments args;
    for( const std::pair<const std::string, mapgen_parameter> &p : params.map ) {
        const std::string param_name = p.first;
        const mapgen_parameter &param = p.second;
        std::vector<std::string> possible_values = param.all_possible_values( params );
        uilist arg_menu;
        arg_menu.title = string_format( _( "Select value for mapgen argument %s: " ), param_name );
        for( size_t i = 0; i != possible_values.size(); ++i ) {
            const std::string &v = possible_values[i];
            arg_menu.addentry( i, true, 0, v );
        }
        arg_menu.query();

        if( arg_menu.ret < 0 ) {
            return;
        }
        args.map[param_name] =
            cata_variant::from_string( param.type(), std::move( possible_values[arg_menu.ret] ) );
    }
    *maybe_args = args;
}

static void modify_horde_func( tripoint_abs_omt &curs )
{
    overmap &map_at_cursor = overmap_buffer.get( project_to<coords::om>( curs ).xy() );
    std::vector<std::reference_wrapper<mongroup>> hordes =
                map_at_cursor.debug_unsafe_get_groups_at( curs );
    if( hordes.empty() ) {
        if( !query_yn( _( "No hordes there.  Would you like to make a new horde?" ) ) ) {
            return;
        } else {
            debug_menu::wishmonstergroup( curs );
            return;
        }
    }
    uilist horde_list;
    int entry_num = 0;
    for( auto &horde_wrapper : hordes ) {
        mongroup &mg = horde_wrapper.get();
        // We do some special handling here to provide the information in as simple a way as possible
        // emulates horde behavior
        int displayed_monster_num = mg.monsters.empty() ? mg.population : mg.monsters.size();
        std::string horde_description = string_format( _( "group(type: %s) with %d monsters" ),
                                        mg.type.c_str(), displayed_monster_num );
        horde_list.addentry( entry_num, true, -1, horde_description );
    }
    horde_list.query();
    int &selected_group = horde_list.ret;
    if( selected_group < 0 || static_cast<size_t>( selected_group ) > hordes.size() ) {
        return;
    }
    mongroup &chosen_group = hordes[selected_group];

    uilist smenu;
    smenu.addentry( 0, true, 'I', _( "Set horde's interest (in %%)" ) );
    smenu.addentry( 1, true, 'D', _( "Set horde's destination" ) );
    smenu.addentry( 2, true, 'P', _( "Modify horde's population" ) );
    smenu.addentry( 3, true, 'M', _( "Add a new monster to the horde" ) );
    smenu.addentry( 4, true, 'B', _( "Set horde behavior" ) );
    smenu.addentry( 5, true, 'T', _( "Set horde's boolean values" ) );
    smenu.addentry( 6, true, 'A', _( "Add another horde to this location" ) );
    smenu.query();
    int new_value = 0;
    tripoint_abs_omt horde_destination = tripoint_abs_omt::zero;
    switch( smenu.ret ) {
        case 0:
            new_value = chosen_group.interest;
            if( query_int( new_value, true, _( "Set interest to what value?" ) ) ) {
                chosen_group.set_interest( new_value );
            }
            break;
        case 1:
            horde_destination = ui::omap::choose_point( _( "Select a target destination for the horde." ),
                                true );
            if( horde_destination.is_invalid() || horde_destination == tripoint_abs_omt::zero ) {
                break;
            }
            chosen_group.target = project_to<coords::sm>( horde_destination ).xy();
            break;
        case 2:
            new_value = chosen_group.population;
            if( query_int( new_value, true, _( "Set population to what value?" ) ) ) {
                chosen_group.population = new_value;
            }
            break;
        case 3:
            debug_menu::wishmonstergroup_mon_selection( chosen_group );
            break;
        case 4:
            new_value = static_cast<int>( chosen_group.behaviour );
            // Screw it we hardcode a popup, if you really want to use this you're welcome to improve it
            query_int( new_value, true,
                       _( "Set behavior to which enum value?\nAccepted values:\n0 = none,\n1 = city,\n2=roam,\n3=nemesis" ) );
            chosen_group.behaviour = static_cast<mongroup::horde_behaviour>( new_value );
            break;
        case 5:
            // One day we'll be able to simply convert booleans to strings...
            chosen_group.horde = query_yn(
                                     _( "Set group's \"horde\" value to true?  (Select no to set to false)  \nCurrently %s" ),
                                     chosen_group.horde ? _( "true" ) : _( "false" ) );
            chosen_group.dying = query_yn(
                                     _( "Set group's \"dying\" value to true?  (Select no to set to false)  \nCurrently %s" ),
                                     chosen_group.dying ? _( "true" ) : _( "false" ) );
            break;
        case 6:
            debug_menu::wishmonstergroup( curs );
            break;
        default:
            break;
    }
}

static std::vector<tripoint_abs_omt> get_overmap_path_to( const tripoint_abs_omt &dest,
        bool driving, bool direct_travel = false )
{
    if( overmap_buffer.seen( dest ) == om_vision_level::unseen ) {
        return {};
    }
    const Character &player_character = get_player_character();
    map &here = get_map();
    const tripoint_abs_omt player_omt_pos = player_character.pos_abs_omt();
    overmap_path_params params;
    vehicle *player_veh = nullptr;
    if( driving ) {
        const optional_vpart_position vp = here.veh_at( player_character.pos_bub() );
        if( !vp.has_value() ) {
            debugmsg( "Failed to find driven vehicle" );
            return {};
        }
        player_veh = &vp->vehicle();
        // for now we can only handle flyers if already in the air
        const bool can_fly = player_veh->is_aircraft( here ) && player_veh->is_flying_in_air();
        const bool can_float = player_veh->can_float( here );
        const bool can_drive = player_veh->valid_wheel_config( here );
        // TODO: check engines/fuel
        if( can_fly ) {
            params = overmap_path_params::for_aircraft();
        } else if( can_float && !can_drive ) {
            params = overmap_path_params::for_watercraft();
        } else if( can_drive ) {
            const float offroad_coeff = player_veh->k_traction( here, player_veh->wheel_area() *
                                        player_veh->average_offroad_rating() );
            const bool tiny = player_veh->get_points().size() <= 3;
            params = overmap_path_params::for_land_vehicle( offroad_coeff, tiny, can_float );
        } else {
            return {};
        }
    } else {
        params = overmap_path_params::for_player();
        const oter_id dest_ter = overmap_buffer.ter_existing( dest );
        // already in water or going to a water tile
        if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, player_character.pos_bub() ) ||
            is_water_body( dest_ter ) ) {
            params.set_cost( oter_travel_cost_type::water, 100 );
        }
        if( player_character.has_flag( json_flag_LEVITATION ) ) {
            params.set_cost( oter_travel_cost_type::air, 8 );
        }
    }

    if( direct_travel ) {
        params = overmap_path_params::flatten_pathfinding_costs( params );
    }
    // literal "edge" case: the vehicle may be in a different OMT than the player
    const tripoint_abs_omt start_omt_pos = driving ? player_veh->pos_abs_omt() : player_omt_pos;
    if( dest == player_omt_pos || dest == start_omt_pos ) {
        return {};
    } else {
        return overmap_buffer.get_travel_path( start_omt_pos, dest, params ).points;
    }
}

namespace
{
struct atlas_projected_point {
    double east;
    double north;
};

class atlas_utm
{
    public:
        explicit atlas_utm( int zone ) : meridian( 6.0 * zone - 183.0 ) {}

        std::optional<atlas_projected_point> project( regional_climate::coordinates geo ) const {
            const double delta = std::remainder( geo.longitude - meridian, 360.0 );
            if( geo.latitude < 0 || geo.latitude > 84 || std::abs( delta ) > 95 ) {
                return std::nullopt;
            }
            const double phi = geo.latitude * radians;
            const double lambda = delta * radians;
            const double tau = std::sinh( std::asinh( std::tan( phi ) ) -
                                          eccentricity * std::atanh( eccentricity * std::sin( phi ) ) );
            const double xi = std::atan2( tau, std::cos( lambda ) );
            const double eta = std::asinh( std::sin( lambda ) / std::hypot( tau, std::cos( lambda ) ) );
            if( std::abs( eta ) > 1.65 ) {
                return std::nullopt;
            }
            const atlas_projected_point correction = series( alpha, xi, eta );
            return atlas_projected_point{ false_easting + scale * correction.east, scale * correction.north };
        }

        std::optional<regional_climate::coordinates> unproject( atlas_projected_point p ) const {
            const double xi = p.north / scale;
            const double eta = ( p.east - false_easting ) / scale;
            if( xi < 0 || xi > 1.65 || std::abs( eta ) > 1.65 ) {
                return std::nullopt;
            }
            const atlas_projected_point sphere = series( beta, xi, eta );
            const double cos_xi = std::cos( sphere.north );
            const double sinh_eta = std::sinh( sphere.east );
            const double lambda = std::atan2( sinh_eta, cos_xi ) / radians;
            const double psi = std::asinh( std::sin( sphere.north ) / std::hypot( sinh_eta, cos_xi ) );
            double phi = std::atan( std::sinh( psi ) );
            for( int i = 0; i < 5; ++i ) {
                phi = std::atan( std::sinh( psi + eccentricity *
                                            std::atanh( eccentricity * std::sin( phi ) ) ) );
            }
            const double lat = phi / radians;
            if( lat < 0 || lat > 84 || std::abs( lambda ) > 95 ) {
                return std::nullopt;
            }
            return regional_climate::coordinates{ lat, std::remainder( meridian + lambda, 360.0 ) };
        }

        static int zone_at( regional_climate::coordinates geo ) {
            return std::clamp( 1 + static_cast<int>( std::floor( ( geo.longitude + 180 ) / 6 ) ), 1, 60 );
        }

    private:
        // Fourth-order Kruger series on WGS84. Use one central meridian for the entire viewport.
        static constexpr double radians = 0.017453292519943295;
        static constexpr double flattening = 1.0 / 298.257223563;
        static constexpr double eccentricity = 0.0818191908426215;
        static constexpr double n = flattening / ( 2 - flattening );
        static constexpr double n2 = n * n;
        static constexpr double n3 = n2 * n;
        static constexpr double n4 = n2 * n2;
        static constexpr double false_easting = 500000;
        static constexpr double scale = 0.9996 * 6378137 / ( 1 + n ) * ( 1 + n2 / 4 + n4 / 64 );
        static constexpr std::array<double, 4> alpha = {
            n / 2 - 2 * n2 / 3 + 5 * n3 / 16 + 41 * n4 / 180,
            13 * n2 / 48 - 3 * n3 / 5 + 557 * n4 / 1440,
            61 * n3 / 240 - 103 * n4 / 140, 49561 * n4 / 161280
        };
        static constexpr std::array<double, 4> beta = {
            -( n / 2 - 2 * n2 / 3 + 37 * n3 / 96 - n4 / 360 ),
                -( n2 / 48 + n3 / 15 - 437 * n4 / 1440 ),
                -( 17 * n3 / 480 - 37 * n4 / 840 ), -4397 * n4 / 161280
            };
        double meridian;

        static atlas_projected_point series( const std::array<double, 4> &coeffs, double xi,
                                             double eta ) {
            atlas_projected_point result{ eta, xi };
            for( std::size_t i = 0; i < coeffs.size(); ++i ) {
                const double harmonic = 2.0 * ( i + 1 );
                result.north += coeffs[i] * std::sin( harmonic * xi ) * std::cosh( harmonic * eta );
                result.east += coeffs[i] * std::cos( harmonic * xi ) * std::sinh( harmonic * eta );
            }
            return result;
        }
};

struct atlas_chart_cell {
    std::optional<point_abs_ms> position;
    regional_climate::coordinates geo{};
    bool known = false;
    north_america::terrain surface = north_america::terrain::ocean;
    unsigned lanes = 0;
    std::optional<double> metres;
    char glyph = ' ';
    nc_color color = c_dark_gray;
};

double atlas_cell_aspect()
{
#if defined(TILES)
    return static_cast<double>( std::max( 1, fontheight ) ) / std::max( 1, fontwidth );
#else
    return 2.0;
#endif
}

void color_atlas_cell( atlas_chart_cell &cell, bool elevation )
{
    using north_america::terrain;
    if( cell.surface != terrain::ocean ) {
        cell.glyph = '.';
    }
    if( !cell.known ) {
        return;
    }
    cell.color = c_green;
    if( cell.surface == terrain::lake || cell.surface == terrain::river ) {
        cell.glyph = '~';
        cell.color = c_light_blue;
    }
    if( elevation && cell.metres ) {
        const double metres = *cell.metres;
        if( metres < 0 ) {
            cell.glyph = ':';
            cell.color = c_cyan;
        } else if( metres < 250 ) {
            cell.glyph = '.';
            cell.color = c_light_green;
        } else if( metres < 1000 ) {
            cell.glyph = ';';
            cell.color = c_yellow;
        } else if( metres < 2500 ) {
            cell.glyph = '^';
            cell.color = c_brown;
        } else {
            cell.glyph = 'A';
            cell.color = c_white;
        }
    } else if( cell.lanes > 0 ) {
        cell.glyph = cell.lanes >= 4 ? '=' : '-';
        cell.color = cell.lanes >= 4 ? c_yellow : c_light_gray;
    }
}

struct chart_scale_bar {
    int columns;
    std::string label;
    std::string per_column;
};

chart_scale_bar build_chart_scale_bar( double cell_width, int max_width )
{
    constexpr double metre_per_foot = 0.3048;
    constexpr double metre_per_mile = 1609.344;
    const bool metric = get_option<std::string>( "DISTANCE_UNITS" ) == "metric";
    const std::string per_column = metric ?
                                   ( cell_width >= 1000.0 ? string_format( _( "%.1f km/col" ), cell_width / 1000.0 ) :
                                     string_format( _( "%.0f m/col" ), cell_width ) ) :
                                   ( cell_width >= metre_per_mile * 0.5 ?
                                     string_format( _( "%.2f mi/col" ), cell_width / metre_per_mile ) :
                                     string_format( _( "%.0f ft/col" ), cell_width / metre_per_foot ) );

    struct stop_spec {
        double metres;
        std::string label;
    };
    std::vector<stop_spec> stops;
    if( metric ) {
        for( const int m : {
                 100, 200, 500
             } ) {
            stops.push_back( { static_cast<double>( m ), string_format( _( "%d m" ), m ) } );
        }
        for( const int km : {
                 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000
             } ) {
            stops.push_back( { km * 1000.0, string_format( _( "%d km" ), km ) } );
        }
    } else {
        for( const int ft : {
                 500, 1000, 2000
             } ) {
            stops.push_back( { ft * metre_per_foot, string_format( _( "%d ft" ), ft ) } );
        }
        stops.push_back( { 0.5 * metre_per_mile, _( "0.5 mi" ) } );
        for( const int mi : {
                 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000
             } ) {
            stops.push_back( { mi * metre_per_mile, string_format( _( "%d mi" ), mi ) } );
        }
    }

    const int max_cols = std::clamp( max_width / 4, 8, 22 );
    const int min_cols = std::min( 6, max_cols );
    const int target_cols = std::clamp( max_width / 6, min_cols, max_cols );
    int best_cols = min_cols;
    std::string best_label = stops.front().label;
    double best_score = 1e9;
    for( const stop_spec &stop : stops ) {
        const int cols = static_cast<int>( std::lround( stop.metres / std::max( 1.0, cell_width ) ) );
        if( cols < min_cols || cols > max_cols ) {
            continue;
        }
        const double err = std::abs( cols * cell_width - stop.metres ) / stop.metres;
        const double score = err + 0.015 * std::abs( cols - target_cols );
        if( score < best_score ) {
            best_score = score;
            best_cols = cols;
            best_label = stop.label;
        }
    }
    return { best_cols, best_label, per_column };
}
} // namespace

static void show_north_america_chart( point_abs_omt initial_center, bool reveal_all )
{
    input_context controls( "OVERMAP" );
    controls.register_directions();
    controls.register_action( "zoom_in" );
    controls.register_action( "zoom_out" );
    controls.register_action( "CENTER" );
    controls.register_action( "NORTH_AMERICA_ATLAS" );
    controls.register_action( "QUIT" );
    controls.register_action( "HELP_KEYBINDINGS" );

    constexpr int omt_metres = coords::map_squares_per( coords::scale::overmap_terrain );
    const regional_climate::coordinates start = north_america::location( project_to<coords::ms>
            ( initial_center ) );
    regional_climate::coordinates center = start;
    int stride = 512;
    bool elevation = false;
    bool refresh = true;
    double cell_width = 0;
    double cell_height = 0;
    int zone = atlas_utm::zone_at( center );
    catacurses::window chart;
    ui_adaptor ui;
    ui.on_screen_resize( [&]( ui_adaptor & adaptor ) {
        chart = catacurses::newwin( TERMY, TERMX, point::zero );
        adaptor.position_from_window( chart );
        refresh = true;
    } );
    ui.mark_resize();

    std::vector<atlas_chart_cell> cells;
    std::string location;
    std::unordered_map<std::string_view, bool> discovered;
    const auto known = [&]( std::string_view jurisdiction ) {
        if( reveal_all || jurisdiction.empty() ) {
            return reveal_all;
        }
        auto [entry, inserted] = discovered.try_emplace( jurisdiction );
        if( inserted ) {
            entry->second = static_cast<bool>( get_avatar().maybe_get_value(
                                                   north_america::chart_discovery_key( jurisdiction ) ) );
        }
        return entry->second;
    };

    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( chart );
        const int width = getmaxx( chart );
        const int height = getmaxy( chart ) - 3;
        if( width < 1 || height < 1 ) {
            wnoutrefresh( chart );
            return;
        }
        const point cursor( width / 2, height / 2 );
        if( refresh ) {
            refresh = false;
            cells.assign( width * height, atlas_chart_cell{} );
            cell_width = static_cast<double>( stride ) * omt_metres;
            cell_height = cell_width * atlas_cell_aspect();
            zone = stride >= 1024 && atlas_utm( 14 ).project( center ) ? 14 : atlas_utm::zone_at( center );
            const atlas_utm projection( zone );
            const auto midpoint = projection.project( center );
            const point_abs_ms center_pos = north_america::position_at( center );
            const std::string_view code = north_america::jurisdiction_at( center_pos );
            const bool center_known = known( code );
            location = center_known ? std::string( code ) : _( "Read a regional road map to reveal details." );
            if( midpoint ) {
                point min_omt = project_to<coords::omt>( center_pos ).raw();
                point max_omt = min_omt;
                for( int y = 0; y < height; ++y ) {
                    for( int x = 0; x < width; ++x ) {
                        const auto geo = projection.unproject( {
                            midpoint->east + ( x - cursor.x ) * cell_width,
                            midpoint->north - ( y - cursor.y ) * cell_height
                        } );
                        if( !geo ) {
                            continue;
                        }
                        const point_abs_ms pos = north_america::position_at( *geo );
                        const point omt = project_to<coords::omt>( pos ).raw();
                        atlas_chart_cell &cell = cells[y * width + x];
                        cell.position = pos;
                        cell.geo = *geo;
                        cell.known = known( north_america::jurisdiction_at( pos ) );
                        min_omt.x = std::min( min_omt.x, omt.x );
                        min_omt.y = std::min( min_omt.y, omt.y );
                        max_omt.x = std::max( max_omt.x, omt.x );
                        max_omt.y = std::max( max_omt.y, omt.y );
                    }
                }
                const point extent = max_omt - min_omt;
                const int source_stride = std::max( { 1, stride / 2, std::max( extent.x, extent.y ) / 512 + 1 } );
                const point_abs_omt origin( min_omt );
                const point rounding( source_stride / 2, source_stride / 2 );
                const int source_width = extent.x / source_stride + 3;
                const int source_height = extent.y / source_stride + 3;
                const auto water = north_america::raster( origin, source_width, source_height, source_stride,
                                   true );
                const auto roads = elevation ? std::vector<unsigned>() :
                                   north_america::chart_roads( origin, source_width, source_height, source_stride );
                const auto screen_at = [&]( regional_climate::coordinates geo ) -> std::optional<point> {
                    const auto p = projection.project( geo );
                    if( !p )
                    {
                        return std::nullopt;
                    }
                    const point screen = cursor + point(
                        static_cast<int>( std::lround( ( p->east - midpoint->east ) / cell_width ) ),
                        -static_cast<int>( std::lround( ( p->north - midpoint->north ) / cell_height ) ) );
                    return screen.x >= 0 && screen.x < width && screen.y >= 0 && screen.y < height ?
                    std::optional<point>( screen ) : std::nullopt;
                };
                for( atlas_chart_cell &cell : cells ) {
                    if( !cell.position ) {
                        continue;
                    }
                    const point source = ( ( project_to<coords::omt>( *cell.position ) - origin ).raw() +
                                           rounding ) / source_stride;
                    const int index = source.y * source_width + source.x;
                    cell.surface = water[index];
                    if( elevation && cell.known && cell.surface == north_america::terrain::land ) {
                        cell.metres = north_america::land_elevation( cell.geo );
                    }
                }
                // Project thin lines forward as well, so pixel resampling does not break them up.
                if( !elevation ) {
                    for( int y = 0; y < source_height; ++y ) {
                        for( int x = 0; x < source_width; ++x ) {
                            const int index = y * source_width + x;
                            if( !roads[index] && water[index] != north_america::terrain::river ) {
                                continue;
                            }
                            const point_abs_omt pos = origin + point( x, y ) * source_stride;
                            const point_abs_ms sample = project_to<coords::ms>( pos ) +
                                                        point( omt_metres / 2, omt_metres / 2 );
                            const auto target = screen_at( north_america::location( sample ) );
                            if( target ) {
                                atlas_chart_cell &cell = cells[target->y * width + target->x];
                                if( !cell.known ) {
                                    continue;
                                }
                                cell.lanes = std::max( cell.lanes, roads[index] );
                                if( water[index] == north_america::terrain::river ) {
                                    cell.surface = north_america::terrain::river;
                                }
                            }
                        }
                    }
                }
                for( atlas_chart_cell &cell : cells ) {
                    color_atlas_cell( cell, elevation );
                }
                if( !elevation ) {
                    int center_population = -1;
                    for( const north_america::place &city : north_america::cities() ) {
                        if( stride >= 512 && city.population < 500000 ) {
                            continue;
                        }
                        const point_abs_ms pos = project_to<coords::ms>( city.position );
                        const auto p = screen_at( north_america::location( pos ) );
                        if( p && known( north_america::jurisdiction_at( pos ) ) ) {
                            atlas_chart_cell &cell = cells[p->y * width + p->x];
                            if( !cell.known ) {
                                continue;
                            }
                            cell.glyph = 'o';
                            cell.color = c_white;
                            if( *p == cursor && center_known && city.population > center_population ) {
                                location = city.name;
                                center_population = city.population;
                            }
                        }
                    }
                } else if( const auto metres = cells[cursor.y * width + cursor.x].metres ) {
                    location = string_format( _( "%s  %.0f m" ), location, *metres );
                }
            }
        }

        const bool overview = stride >= 1024 && zone == 14;
        const std::string title = elevation ? _( "North America elevation" ) :
                                  _( "North America transport" );
        mvwprintz( chart, point::zero, c_white,
                   overview ? _( "%s / Extended UTM %dN" ) : _( "%s / UTM %dN" ),
                   title, zone );
        for( int y = 0; y < height; ++y ) {
            for( int x = 0; x < width; ++x ) {
                const atlas_chart_cell &cell = cells[y * width + x];
                mvwputch( chart, point( x, y + 1 ), cell.color, cell.glyph );
            }
        }
        mvwputch( chart, cursor + point::south, c_white, '+' );
        const chart_scale_bar scale = build_chart_scale_bar( cell_width, width );
        int draw_x = 0;
        if( scale.columns >= 4 && width >= scale.columns + utf8_width( scale.label ) + 4 ) {
            const int mid = scale.columns / 2;
            mvwputch( chart, point( draw_x, height + 1 ), c_white, '|' );
            for( int col = 1; col < scale.columns; ++col ) {
                const char glyph = col == mid ? '+' : ( col < mid ? '=' : '-' );
                const nc_color col_color = col == mid ? c_white : ( col < mid ? c_yellow : c_light_gray );
                mvwputch( chart, point( draw_x + col, height + 1 ), col_color, glyph );
            }
            mvwputch( chart, point( draw_x + scale.columns, height + 1 ), c_white, '|' );
            draw_x += scale.columns + 2;
            mvwprintz( chart, point( draw_x, height + 1 ), c_white, "%s", scale.label );
            draw_x += utf8_width( scale.label ) + 2;
        }
        if( draw_x < width ) {
            const std::string footer = string_format( _( "(%s)  %s" ), scale.per_column, location );
            mvwprintz( chart, point( draw_x, height + 1 ), c_light_gray, "%s",
                       trim_by_length( footer, std::max( 0, width - draw_x ) ) );
        }
        mvwprintz( chart, point( 0, height + 2 ), c_light_gray,
                   elevation ? _( ": <0  . 0+  ; 250+  ^ 1000+  A 2500+ m  [%s] Overmap" ) :
                   _( "= Highway  - Road  ~ Water  o City  [%s] Elevation" ),
                   controls.get_desc( "NORTH_AMERICA_ATLAS" ) );
        wnoutrefresh( chart );
    } );

    while( true ) {
        ui.invalidate_ui();
        ui_manager::redraw();
        const std::string action = controls.handle_input();
        if( action == "QUIT" || ( action == "NORTH_AMERICA_ATLAS" && elevation ) ) {
            return;
        }
        if( action == "NORTH_AMERICA_ATLAS" ) {
            elevation = true;
        } else if( const auto direction = controls.get_direction_rel_omt( action ) ) {
            const atlas_utm projection( zone );
            if( const auto pos = projection.project( center ) ) {
                const auto next = projection.unproject( { pos->east + direction->x() * cell_width * 3,
                                                        pos->north - direction->y() * cell_height * 3 } );
                if( next ) {
                    const point omt = project_to<coords::omt>( north_america::position_at( *next ) ).raw();
                    if( std::abs( omt.x ) <= 450000 && std::abs( omt.y ) <= 450000 ) {
                        center = *next;
                    }
                }
            }
        } else if( action == "zoom_in" ) {
            stride = std::max( 8, stride / 2 );
        } else if( action == "zoom_out" ) {
            stride = std::min( 8192, stride * 2 );
        } else if( action == "CENTER" ) {
            center = start;
        } else {
            continue;
        }
        refresh = true;
    }
}

static bool try_travel_to_destination( avatar &player_character, const tripoint_abs_omt curs,
                                       const tripoint_abs_omt dest, const bool driving )
{
    std::vector<tripoint_abs_omt> path = player_character.omt_path;
    // No existing path or path does not contain our destination, get a new one!
    if( path.empty() || std::find( path.begin(), path.end(), dest ) == path.end() ) {
        path = get_overmap_path_to( dest, driving );
    }

    // Still empty, we just don't know how to get there.
    if( path.empty() ) {
        std::string popupmsg;
        if( dest.z() == player_character.posz() ) {
            popupmsg = _( "Unable to find a path from the current location:" );
        } else {
            popupmsg = _( "Auto travel requires source and destination on same Z level:" );
        }
        string_input_popup pop;
        const std::string ok = _( "OK" );
        pop
        .title( popupmsg )
        .width( ok.length() )
        .text( ok )
        .only_digits( false )
        .query();
        return false;
    }

    bool dest_is_curs = curs == dest;
    bool path_changed = false;
    if( path.front() == player_character.omt_path.front() && path != player_character.omt_path ) {
        // the player is trying to go to their existing destination but the path has changed
        path_changed = true;
        player_character.omt_path.swap( path );
        ui_manager::redraw();
    }
    std::string confirm_msg;
    if( !driving && player_character.weight_carried() > player_character.weight_capacity() ) {
        confirm_msg = _( "You are overburdened, are you sure you want to travel (it may be painful)?" );
    } else if( !driving && player_character.in_vehicle ) {
        confirm_msg = _( "You are in a vehicle but not driving.  Are you sure you want to walk?" );
    } else if( driving ) {
        if( dest_is_curs ) {
            confirm_msg = _( "Drive to this point?" );
        } else {
            confirm_msg = _( "Drive to your destination?" );
        }
    } else {
        if( dest_is_curs ) {
            confirm_msg = _( "Travel to this point?" );
        } else {
            confirm_msg = _( "Travel to your destination?" );
        }
    }
    if( query_yn( confirm_msg ) ) {
        if( !path_changed ) {
            player_character.omt_path.swap( path );
        }
        if( driving ) {
            player_character.assign_activity( autodrive_activity_actor() );
        } else {
            player_character.reset_move_mode();
            player_character.assign_activity( ACT_TRAVELLING );
        }
        return true;
    }
    if( path_changed ) {
        player_character.omt_path.swap( path );
    }
    return false;
}

bool map_redraw_needed( const std::string &action, const map_view_state &drawn,
                        const map_view_state &now, const bool animated_tiles )
{
    return action != "TIMEOUT" || animated_tiles || drawn.cursor != now.cursor ||
           drawn.show_overlays != now.show_overlays;
}

// animated overmap tiles cycle frames by wall clock, so every pass draws
static bool overmap_tiles_animated()
{
#if defined(TILES)
    return use_tiles && use_tiles_overmap && overmap_tilecontext &&
           overmap_tilecontext->has_animated_tiles();
#else
    return false;
#endif
}

static tripoint_abs_omt display()
{
    for( const shared_ptr_fast<monster> &pet : get_creature_tracker().get_monsters_list() ) {
        if( pet->has_flag( mon_flag_PET_MOUNTABLE ) &&
            ( get_avatar().sees( get_map(), *pet ) || pet->mounted_player == &get_avatar() ) ) {
            overmap_buffer.update_tracked_pet( *pet, get_avatar() );
        }
    }
    // HACK: Remove saved land use code uistate for people who might have accidentally turned it on previously, before it was debug-only
    // Remove after 0.J.
    if( uistate.overmap_show_land_use_codes && !debug_mode ) {
        uistate.overmap_show_land_use_codes = !uistate.overmap_show_land_use_codes;
    }

    map &here = get_map();

    overmap_draw_data_t &data = g->overmap_data;
    tripoint_abs_omt &orig = data.origin_pos;
    std::vector<tripoint_abs_omt> &display_path = data.display_path;
    tripoint_abs_omt &select = data.select;
    input_context ictxt( "OVERMAP" );
#if defined(__ANDROID__)
    ictxt.set_hud_scene( "map.overmap", _( "Overmap" ) );
#endif

    background_pane bg_pane;

    data.ui = std::make_shared<ui_adaptor>();
    std::shared_ptr<ui_adaptor> ui = data.ui;

    overmap_sidebar om_sidebar( data, ictxt );

    ui->on_screen_resize( []( ui_adaptor & ui ) {
        /**
         * Handle possibly different overmap font size
         */
        OVERMAP_LEGEND_WIDTH = clamp( TERMX / 5, 28, 55 );
        OVERMAP_WINDOW_HEIGHT = TERMY;
        OVERMAP_WINDOW_WIDTH = TERMX - OVERMAP_LEGEND_WIDTH;
        OVERMAP_WINDOW_TERM_WIDTH = OVERMAP_WINDOW_WIDTH;
        OVERMAP_WINDOW_TERM_HEIGHT = OVERMAP_WINDOW_HEIGHT;

        to_overmap_font_dimension( OVERMAP_WINDOW_WIDTH, OVERMAP_WINDOW_HEIGHT );

        g->w_overmap = catacurses::newwin( OVERMAP_WINDOW_HEIGHT, OVERMAP_WINDOW_WIDTH, point::zero );

        ui.position_from_window( catacurses::stdscr );
    } );
    ui->mark_resize();

    tripoint_abs_omt ret = tripoint_abs_omt::invalid;
    data.cursor_pos = data.origin_pos;
    tripoint_abs_omt &curs = data.cursor_pos;

    if( select != tripoint_abs_omt( -1, -1, -1 ) ) {
        curs = select;
    }
    // Configure input context for navigating the map.
    ictxt.register_action( "ANY_INPUT" );
    ictxt.register_directions();
    ictxt.register_action( "CONFIRM" );
    ictxt.register_action( "LEVEL_UP" );
    ictxt.register_action( "LEVEL_DOWN" );
    ictxt.register_action( "zoom_in" );
    ictxt.register_action( "zoom_out" );
    ictxt.register_action( "HELP_KEYBINDINGS" );
    ictxt.register_action( "MOUSE_MOVE" );
    ictxt.register_action( "SELECT" );
    ictxt.register_action( "CHOOSE_DESTINATION" );
    ictxt.register_action( "CHOOSE_DESTINATION_DIRECT" );
    ictxt.register_action( "CENTER_ON_DESTINATION" );
    ictxt.register_action( "GO_TO_DESTINATION" );

    // Actions whose keys we want to display.
    ictxt.register_action( "look" );
    ictxt.register_action( "CENTER" );
    ictxt.register_action( "CREATE_NOTE" );
    ictxt.register_action( "DELETE_NOTE" );
    ictxt.register_action( "MARK_DANGER" );
    ictxt.register_action( "SEARCH" );
    ictxt.register_action( "LIST_NOTES" );
    ictxt.register_action( "CREATE_POINT_OF_INTEREST" );
    ictxt.register_action( "TOGGLE_MAP_NOTES" );
    ictxt.register_action( "TOGGLE_BLINKING" );
    ictxt.register_action( "TOGGLE_OVERLAYS" );
    ictxt.register_action( "TOGGLE_HORDES" );
    ictxt.register_action( "TOGGLE_LAND_USE_CODES" );
    ictxt.register_action( "TOGGLE_CITY_LABELS" );
    ictxt.register_action( "TOGGLE_MAP_REVEALS" );
    ictxt.register_action( "TOGGLE_EXPLORED" );
    ictxt.register_action( "TOGGLE_FAST_SCROLL" );
    ictxt.register_action( "TOGGLE_OVERMAP_WEATHER" );
    ictxt.register_action( "TOGGLE_FOREST_TRAILS" );
    ictxt.register_action( "TOGGLE_FAST_TRAVEL" );
    ictxt.register_action( "COLLAPSE_OVERMAP_SIDEBAR_HEADERS" );
    ictxt.register_action( "EXPAND_OVERMAP_SIDEBAR_HEADERS" );
    ictxt.register_action( "TOGGLE_FAST_TRAVEL" );
    ictxt.register_action( "MISSIONS" );
    if( north_america::active() ) {
        ictxt.register_action( "NORTH_AMERICA_ATLAS" );
    }

    if( data.debug_editor ) {
        ictxt.register_action( "PLACE_TERRAIN" );
        ictxt.register_action( "PLACE_SPECIAL" );
        ictxt.register_action( "PRINT_NOISE_MAPS" );
        ictxt.register_action( "SET_SPECIAL_ARGS" );
        ictxt.register_action( "LONG_TELEPORT" );
        ictxt.register_action( "MODIFY_HORDE" );
        ictxt.register_action( "REVEAL_MAP" );
    }
    ictxt.register_action( "QUIT" );
    std::string action;
    data.show_explored = true;
    int fast_scroll_offset = get_option<int>( "FAST_SCROLL_OFFSET" );
    std::optional<tripoint_rel_omt> mouse_pos;
    std::chrono::time_point<std::chrono::steady_clock> last_blink = std::chrono::steady_clock::now();
    std::chrono::time_point<std::chrono::steady_clock> last_advance = std::chrono::steady_clock::now();
    auto display_path_iter = display_path.rbegin();
    std::chrono::milliseconds cursor_advance_time = std::chrono::milliseconds( 0 );
    bool keep_overmap_ui = false;

    ui->on_redraw( [&]( ui_adaptor & ui ) {
        ( void )ui;
        draw( g->overmap_data );
    } );

    bool map_dirty = true;
    do {
        if( map_dirty ) {
            ui->invalidate_ui();
        }
        ui_manager::redraw();
        const map_view_state drawn{ curs, uistate.overmap_show_overlays };
        // a pass that leaves through `continue` redraws the map next time
        map_dirty = true;
#if (defined TILES || defined _WIN32 || defined WINDOWS )
        int scroll_timeout = get_option<int>( "EDGE_SCROLL" );
        // If EDGE_SCROLL is disabled, it will have a value of -1.
        // blinking won't work if handle_input() is passed a negative integer.
        if( scroll_timeout < 0 ) {
            scroll_timeout = 33;
        }
        action = ictxt.handle_input( scroll_timeout );
#else
        action = ictxt.handle_input( get_option<int>( "BLINK_SPEED" ) );
#endif
        if( !display_path.empty() ) {
            std::chrono::time_point<std::chrono::steady_clock> now = std::chrono::steady_clock::now();
            // We go faster per-tile the more we have to go
            cursor_advance_time = std::chrono::milliseconds( 1000 ) / display_path.size();
            cursor_advance_time = std::max( cursor_advance_time, std::chrono::milliseconds( 1 ) );
            if( now > last_advance + cursor_advance_time ) {
                if( display_path_iter != display_path.rend() ) {
                    curs = *display_path_iter;
                    last_advance = now;
                    display_path_iter++;
                } else if( now > last_advance + cursor_advance_time * 10 ) {
                    action = "QUIT";
                    break;
                }
            }
        }
        if( const std::optional<tripoint_rel_omt> vec = ictxt.get_direction_rel_omt( action ) ) {
            int scroll_d = uistate.overmap_fast_scroll ? fast_scroll_offset : 1;

            curs += vec->xy().raw() *
                    scroll_d; // TODO: Make += etc. available with corresponding relative coordinates.
        } else if( action == "MOUSE_MOVE" || action == "TIMEOUT" ) {
            tripoint_rel_omt edge_scroll = g->mouse_edge_scrolling_overmap( ictxt );
            if( edge_scroll != tripoint_rel_omt::zero ) {
                if( action == "MOUSE_MOVE" ) {
                    edge_scroll.raw() *= 2; // TODO: Make *= etc. available to relative coordinates
                }
                curs += edge_scroll;
            }
        } else if( action == "SELECT" &&
                   ( mouse_pos = ictxt.get_coordinates_rel_omt( g->w_overmap, point::zero, true ) ) ) {
            curs += mouse_pos->xy().raw();
        } else if( action == "look" ) {
            tripoint_abs_ms pos = project_combine( curs, g->overmap_data.origin_remainder );
            tripoint_bub_ms pos_rel = here.get_bub( pos );
            if( !here.inbounds_z( pos_rel.z() ) &&
                std::abs( pos_rel.z() - here.get_abs_sub().z() ) > here.z_range() ) {
                continue;
            }
            uistate.open_menu = [pos_rel]() {
                tripoint_bub_ms pos_cpy = pos_rel;
                g->look_around( true, pos_cpy, pos_rel, false, false, false, false, pos_rel );
            };
            action = "QUIT";
        } else if( action == "NORTH_AMERICA_ATLAS" ) {
            show_north_america_chart( curs.xy(), debug_mode || data.debug_editor );
        } else if( action == "CENTER" ) {
            curs = orig;
        } else if( action == "LEVEL_DOWN" || action == "LEVEL_UP" ) {
            const bool atlas = north_america::elevation_active();
            const int bottom = atlas ? north_america::minimum_overmap_z( curs.xy() ) : -OVERMAP_DEPTH;
            const int top = atlas ? north_america::maximum_overmap_z( curs.xy() ) : OVERMAP_HEIGHT;
            curs.z() = std::clamp( curs.z() + ( action == "LEVEL_UP" ? 1 : -1 ), bottom, top );
        } else if( action == "zoom_out" ) {
            g->zoom_out_overmap();
            ui->mark_resize();
        } else if( action == "zoom_in" ) {
            g->zoom_in_overmap();
            ui->mark_resize();
        } else if( action == "CONFIRM" ) {
            ret = curs;
        } else if( action == "QUIT" ) {
            ret = tripoint_abs_omt::invalid;
        } else if( action == "CREATE_NOTE" ) {
            create_note( curs );
        } else if( action == "DELETE_NOTE" ) {
            if( overmap_buffer.has_note( curs ) && query_yn( _( "Really delete note?" ) ) ) {
                overmap_buffer.delete_note( curs );
                cata_mp::mp_sync_note_delete( curs );
            }
        } else if( action == "MARK_DANGER" ) {
            const int danger_radius = overmap_buffer.note_danger_radius( curs );
            if( danger_radius >= 0 &&
                query_yn( _( "Remove dangerous mark?" ) ) ) {
                overmap_buffer.mark_note_dangerous( curs, 0, false );
                cata_mp::mp_sync_note_danger( curs, 0, false );
            } else {
                bool has_note = overmap_buffer.has_note( curs );
                if( !has_note ) {
                    has_note = create_note( curs, _( "Create a danger note." ) );
                }
                if( has_note ) {
                    const int max_amount = 20;
                    int amount = clamp( danger_radius, 0, max_amount );
                    // NOLINTNEXTLINE(cata-text-style): No need for two whitespaces
                    if( query_int( amount, true, _( "Danger radius in overmap squares? (0-%d)" ),
                                   max_amount ) && amount >= 0 && amount <= max_amount ) {
                        overmap_buffer.mark_note_dangerous( curs, amount, true );
                        cata_mp::mp_sync_note_danger( curs, amount, true );
                    }
                }
            }
        } else if( action == "LIST_NOTES" ) {
            const point_abs_omt p = draw_notes( curs );
            if( !p.is_invalid() ) {
                curs.x() = p.x();
                curs.y() = p.y();
            }
        } else if( action == "CREATE_POINT_OF_INTEREST" ) {
            toggle_point_of_interest( curs );
        } else if( action == "GO_TO_DESTINATION" ) {
            avatar &player_character = get_avatar();
            if( !player_character.omt_path.empty() ) {
                const bool driving = player_character.in_vehicle && player_character.controlling_vehicle;
                if( try_travel_to_destination( player_character, curs, player_character.omt_path.front(),
                                               driving ) ) {
                    action = "QUIT";
                    if( uistate.overmap_only_auto_travel ) {
                        keep_overmap_ui = true;
                    }
                }
            }
        } else if( action == "CENTER_ON_DESTINATION" ) {
            avatar &player_character = get_avatar();
            if( !player_character.omt_path.empty() ) {
                tripoint_abs_omt p = player_character.omt_path[0];
                curs.x() = p.x();
                curs.y() = p.y();
            }
        } else if( action == "CHOOSE_DESTINATION" || action == "CHOOSE_DESTINATION_DIRECT" ) {
            avatar &player_character = get_avatar();
            const bool driving = player_character.in_vehicle && player_character.controlling_vehicle;
            bool direct = action == "CHOOSE_DESTINATION_DIRECT";
            std::vector<tripoint_abs_omt> path = get_overmap_path_to( curs, driving, direct );
            bool same_path_selected = false;
            if( path == player_character.omt_path ) {
                same_path_selected = true;
            } else {
                player_character.omt_path.swap( path );
            }
            if( same_path_selected && !player_character.omt_path.empty() ) {
                if( try_travel_to_destination( player_character, curs, curs, driving ) ) {
                    action = "QUIT";
                    if( uistate.overmap_only_auto_travel ) {
                        keep_overmap_ui = true;
                    }
                }
            }
        } else if( action == "TOGGLE_BLINKING" ) {
            uistate.overmap_blinking = !uistate.overmap_blinking;
            // if we turn off overmap blinking, show overlays and explored status
            if( !uistate.overmap_blinking ) {
                uistate.overmap_show_overlays = true;
            } else {
                data.show_explored = true;
            }
        } else if( action == "TOGGLE_OVERLAYS" ) {
            // if we are currently blinking, turn blinking off.
            if( uistate.overmap_blinking ) {
                uistate.overmap_blinking = false;
                uistate.overmap_show_overlays = false;
                data.show_explored = false;
            } else {
                uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
                data.show_explored = !data.show_explored;
            }
        } else if( action == "TOGGLE_LAND_USE_CODES" && debug_mode ) {
            uistate.overmap_show_land_use_codes = !uistate.overmap_show_land_use_codes;
        } else if( action == "TOGGLE_MAP_NOTES" ) {
            uistate.overmap_show_map_notes = !uistate.overmap_show_map_notes;
        } else if( action == "TOGGLE_HORDES" ) {
            uistate.overmap_show_hordes = !uistate.overmap_show_hordes;
        } else if( action == "TOGGLE_CITY_LABELS" ) {
            uistate.overmap_show_city_labels = !uistate.overmap_show_city_labels;
        } else if( action == "TOGGLE_MAP_REVEALS" ) {
            uistate.overmap_show_revealed_omts = !uistate.overmap_show_revealed_omts;
        } else if( action == "TOGGLE_EXPLORED" ) {
            overmap_buffer.toggle_explored( curs );
        } else if( action == "TOGGLE_OVERMAP_WEATHER" ) {
            if( here.is_outside( get_player_character().pos_bub() ) ) {
                uistate.overmap_visible_weather = !uistate.overmap_visible_weather;
            }
        } else if( action == "TOGGLE_FAST_SCROLL" ) {
            uistate.overmap_fast_scroll = !uistate.overmap_fast_scroll;
        } else if( action == "TOGGLE_FOREST_TRAILS" ) {
            uistate.overmap_show_forest_trails = !uistate.overmap_show_forest_trails;
        } else if( action == "TOGGLE_FAST_TRAVEL" ) {
            uistate.overmap_only_auto_travel = !uistate.overmap_only_auto_travel;
        } else if( action == "SEARCH" ) {
            if( !search( *ui, om_sidebar, curs, orig ) ) {
                continue;
            }
        } else if( action == "PLACE_TERRAIN" || action == "PLACE_SPECIAL" ) {
            place_ter_or_special( *ui, curs, action );
        } else if( action == "SET_SPECIAL_ARGS" ) {
            set_special_args( curs );
        } else if( action == "LONG_TELEPORT" && !curs.is_invalid() ) {
            if( debug_menu::teleport_to_overmap( curs ) ) {
                action = "QUIT";
            }
        } else if( action == "MODIFY_HORDE" ) {
            modify_horde_func( curs );
        } else if( action == "PRINT_NOISE_MAPS" ) {
            om_debug::print_noise_maps( curs );
        } else if( action == "REVEAL_MAP" ) {
            debug_menu::prompt_map_reveal( curs );
        } else if( action == "MISSIONS" ) {
            g->list_missions();
        } else if( action == "COLLAPSE_OVERMAP_SIDEBAR_HEADERS" ) {
            uistate.overmap_sidebar_state.set_all( false );
        } else if( action == "EXPAND_OVERMAP_SIDEBAR_HEADERS" ) {
            uistate.overmap_sidebar_state.set_all( true );
        }

        std::chrono::time_point<std::chrono::steady_clock> now = std::chrono::steady_clock::now();
        if( now > last_blink + std::chrono::milliseconds( get_option<int>( "BLINK_SPEED" ) ) ) {
            if( uistate.overmap_blinking ) {
                uistate.overmap_show_overlays = !uistate.overmap_show_overlays;
            }
            last_blink = now;
        }
        map_dirty = map_redraw_needed( action, drawn,
                                       map_view_state{ curs, uistate.overmap_show_overlays },
                                       overmap_tiles_animated() );
    } while( action != "QUIT" && action != "CONFIRM" );
    if( !keep_overmap_ui ) {
        ui::omap::force_quit();
    } else {
        data.overmap_only_auto_travel = true;
    }
    if( overmap_buffer.distance_limit( g->overmap_data.distance, g->overmap_data.origin_pos, ret ) ) {
        return ret;
    } else {
        return tripoint_abs_omt::invalid;
    }
}

} // namespace overmap_ui

namespace
{
struct blended_omt {
    oter_id id;
    std::string sym;
    nc_color color;
    std::string name;
};
} // namespace

oter_vision::blended_omt oter_vision::get_blended_omt_info( const tripoint_abs_omt &omp,
        om_vision_level vision )
{
    std::vector<std::pair<oter_id, om_vision_level>> neighbors;
    const auto add_to_neighbors = [&vision, &neighbors, &omp]( const tripoint_abs_omt & next ) {
        if( next == omp ) {
            return;
        }
        om_vision_level local_vision = overmap_buffer.seen( next );
        if( local_vision == om_vision_level::unseen ) {
            return;
        }
        oter_id ter = overmap_buffer.ter( next );
        // If the target tile is next to a tile that blends adjacent at the vision level the target tile is at,
        // but not at the vision level it is at, the SDL overmap will be fed the id for the vision level of the
        // tile at the vision level of the target tile, resulting in it drawing the placeholder symbol and color
        // for the adjacent-blending tile.
        if( ter->blends_adjacent( vision ) ) {
            return;
        }
        neighbors.emplace_back( ter, vision );
    };
    for( const tripoint_abs_omt &next : tripoint_range<tripoint_abs_omt>( omp + point::north_west,
            omp + point::south_east ) ) {
        add_to_neighbors( next );
    }
    // if nothing's immediately adjacent, reach out further
    if( neighbors.empty() ) {
        for( const tripoint_abs_omt &next : tripoint_range<tripoint_abs_omt>( omp + point( -2, -2 ),
                omp + point( 2, 2 ) ) ) {
            add_to_neighbors( next );
        }
    }
    // Okay, it didn't work, we can't see this tile
    if( neighbors.empty() ) {
        oter_vision::blended_omt ret;
        ret.id = oter_unexplored;
        ret.sym = oter_unexplored->get_symbol( om_vision_level::full );
        ret.color = oter_unexplored->get_color( om_vision_level::full );
        ret.name = oter_unexplored->get_name( om_vision_level::full );
        return ret;
    }
    std::vector<std::pair<size_t, int>> counts;
    for( size_t i = 0; i < neighbors.size(); ++i ) {
        const auto refers_to_same = [i, &neighbors]( const std::pair<size_t, int> &entry ) {
            return neighbors[entry.first] == neighbors[i];
        };
        auto it = std::find_if( counts.begin(), counts.end(), refers_to_same );
        if( it == counts.end() ) {
            counts.emplace_back( i, 1 );
            continue;
        }
        it->second += 1;
    }
    const auto sort_counts = [&neighbors]( const std::pair<size_t, int> &l,
    const std::pair<size_t, int> &r ) {
        // Put in descending order
        if( l.second != r.second ) {
            return l.second > r.second;
        }
        // And do something stable so it doesn't shift if they're all equal
        const std::pair<oter_id, om_vision_level> left = neighbors[l.first];
        const std::pair<oter_id, om_vision_level> right = neighbors[r.first];
        return localized_compare( left.first->get_name( left.second ),
                                  right.first->get_name( right.second ) );
    };
    std::sort( counts.begin(), counts.end(), sort_counts );
    oter_vision::blended_omt ret;
    size_t idx = counts[0].first;
    ret.id = neighbors[idx].first;
    ret.sym = ret.id->get_symbol( neighbors[idx].second );
    ret.color = ret.id->get_color( neighbors[idx].second );
    ret.name = ret.id->get_name( neighbors[idx].second );
    return ret;
}

std::pair<std::string, nc_color> oter_display_lru::get_symbol_and_color( const oter_id &cur_ter,
        om_vision_level vision )
{
    std::pair<std::string, nc_color> ret = {"?", c_red};
    // First see if we have the oter_t cached
    oter_t const *info = nullptr;
    for( const auto &c : cache ) {
        if( c.first == cur_ter ) {
            info = c.second;
            break;
        }
    }
    // Nope, look in the hash map next
    if( !info ) {
        info = &cur_ter.obj();
        cache[cache_next] = std::make_pair( cur_ter, info );
        cache_next = ( cache_next + 1 ) % cache_size;
    }
    // Ok, we found something
    if( info ) {
        ret.second = info->get_color( vision, uistate.overmap_show_land_use_codes );
        ret.first = info->get_symbol( vision, uistate.overmap_show_land_use_codes );
    }
    return ret;
}

std::pair<std::string, nc_color> oter_symbol_and_color( const tripoint_abs_omt &omp,
        oter_display_args &args, const oter_display_options &opts, oter_display_lru *lru )
{
    std::pair<std::string, nc_color> ret;

    oter_id cur_ter = oter_str_id::NULL_ID();
    avatar &player_character = get_avatar();
    std::vector<point_abs_omt> plist;
    const bool blink = opts.blink || g->overmap_data.overmap_only_auto_travel;

    if( blink && !opts.mission_inbounds && opts.mission_target ) {
        plist = line_to( opts.center.xy(), opts.mission_target->xy() );
    }

    // Only load terrain if we can see it
    if( args.vision != om_vision_level::unseen ) {
        cur_ter = overmap_buffer.ter( omp );
    }

    // TODO unify and encapsulate to a single check
    const bool debug_horde = uistate.overmap_debug_mongroup ||
                             player_character.has_trait( trait_DEBUG_CLAIRVOYANCE );
    const bool can_see_horde = overmap_ui::get_and_assign_los( args.los, player_character, omp,
                               opts.sight_points ) || debug_horde ;
    const bool show_hordes = blink && opts.showhordes && can_see_horde;
    const int horde_size = show_hordes ? overmap_buffer.get_horde_size( omp,
                           horde_map_flavors::active | horde_map_flavors::idle ) : 0;

    if( blink && opts.show_pc && !opts.hilite_pc && omp == get_avatar().pos_abs_omt() ) {
        // Display player pos, should always be visible
        ret.second = player_character.symbol_color();
        ret.first = "@";
    } else if( opts.show_weather && ( uistate.overmap_debug_weather ||
                                      overmap_ui::get_and_assign_los( args.los_sky, player_character, omp, opts.sight_points * 2 ) ) ) {
        const weather_type_id type = overmap_ui::get_weather_at_point( omp );
        ret.second = type->map_color;
        ret.first = type->get_symbol();
    } else if( opts.debug_scent && overmap_ui::get_scent_glyph( omp, ret.second, ret.first ) ) {
        // get_scent_glyph has changed ret.second and ret.first if omp has a scent
    } else if( blink &&
               overmap_buffer.distance_limit_line( g->overmap_data.distance, g->overmap_data.origin_pos, omp ) ) {
        ret.second = c_light_red;
        ret.first = "X";
    } else if( blink && overmap_buffer.is_marked_dangerous( omp ) ) {
        ret.second = c_red;
        ret.first = "X";
    } else if( ( blink || opts.hilite_mission ) && opts.mission_inbounds && opts.mission_target &&
               ( !opts.hilite_mission || omp.z() != opts.mission_target->z() ) &&
               omp.xy() == opts.mission_target->xy() ) {
        // Mission target, display always, player should know where it is anyway.
        ret.second = c_red;
        ret.first = "*";
        if( opts.mission_target->z() > opts.center.z() ) {
            ret.first = "^";
        } else if( opts.mission_target->z() < opts.center.z() ) {
            ret.first = "v";
        }
    } else if( !opts.mission_inbounds && !opts.drawn_mission && args.edge_tile &&
               std::find( plist.begin(), plist.end(), omp.xy() ) != plist.end() ) {
        ret.first = "*";
        ret.second = c_red;
        opts.drawn_mission = true;
    } else if( blink && uistate.overmap_show_map_notes && overmap_buffer.has_note( omp ) ) {
        // Display notes in all situations, even when not seen
        std::tie( ret.first, ret.second,
                  std::ignore ) = overmap_ui::get_note_display_info( overmap_buffer.note( omp ) );
    } else if( args.vision == om_vision_level::unseen ) {
        // All cases above ignore the seen-status,
        ret.second = oter_unexplored.obj().get_color( om_vision_level::full );
        ret.first = oter_unexplored.obj().get_symbol( om_vision_level::full );
        // All cases below assume that see is true.
    } else if( blink && opts.npc_color.count( omp ) != 0 ) {
        // Visible NPCs are cached already
        ret.second = opts.npc_color.at( omp ).color;
        ret.first = "@";
    } else if( blink && opts.player_path_route.find( omp.xy() ) != opts.player_path_route.end() ) {
        // player path
        ret.second = c_blue;
        const int player_path_z = opts.player_path_route.at( omp.xy() );
        if( player_path_z == omp.z() ) {
            ret.first = "!";
        } else if( player_path_z > omp.z() ) {
            ret.first = "^";
        } else {
            ret.first = "v";
        }
    } else if( blink && opts.npc_path_route.find( omp ) != opts.npc_path_route.end() ) {
        // npc path
        ret.second = c_red;
        ret.first = "!";
    } else if( blink && opts.show_map_revealed &&
               player_character.map_revealed_omts.find( omp ) != player_character.map_revealed_omts.end() ) {
        // Revealed map tiles
        ret.second = c_magenta;
        ret.first = "&";
    } else if( horde_size >= HORDE_VISIBILITY_SIZE ) {
        // Display Hordes only when within player line-of-sight
        if( horde_size < 5 ) {
            ret.second = c_light_green;
            ret.first = "z";
        } else if( horde_size < 13 ) {
            ret.second = c_light_green;
            ret.first = "Z";
        } else if( horde_size < 27 ) {
            ret.second = c_green;
            ret.first = "z";
        } else if( horde_size < 47 ) {
            ret.second = c_green;
            ret.first = "Z";
        } else if( horde_size < 73 ) {
            ret.second = c_yellow;
            ret.first = "z";
        } else if( horde_size < 106 ) {
            ret.second = c_yellow;
            ret.first = "Z";
        } else if( horde_size < 147 ) {
            ret.second = c_light_red;
            ret.first = "z";
        } else if( horde_size < 195 ) {
            ret.second = c_light_red;
            ret.first = "Z";
        } else if( horde_size < 251 ) {
            ret.second = c_red;
            ret.first = "z";
        } else {
            ret.second = c_red;
            ret.first = "Z";
        }
    } else if( blink && overmap_buffer.has_tracked_pet( omp ) ) {
        ret.second = c_light_green;
        ret.first = "h";
    } else if( blink && overmap_buffer.has_vehicle( omp ) ) {
        ret.second = c_cyan;
        ret.first = overmap_buffer.get_vehicle_ter_sym( omp );
    } else if( !opts.sZoneName.empty() && opts.tripointZone.xy() == omp.xy() ) {
        ret.second = c_yellow;
        ret.first = "Z";
    } else if( cur_ter->blends_adjacent( args.vision ) ) {
        oter_vision::blended_omt here = oter_vision::get_blended_omt_info( omp, args.vision );
        ret.first = here.sym;
        ret.second = here.color;
    } else if( !uistate.overmap_show_forest_trails && cur_ter &&
               ( cur_ter->get_type_id() == oter_type_forest_trail ) ) {
        // If forest trails shouldn't be displayed, and this is a forest trail, then
        // instead render it like a forest.
        ret = lru ? lru->get_symbol_and_color( oter_forest.id(),
        args.vision ) : std::pair<std::string, nc_color> {
            oter_forest->get_symbol( args.vision, uistate.overmap_show_land_use_codes ),
            oter_forest->get_color( args.vision, uistate.overmap_show_land_use_codes )
        };
        if( opts.show_explored && overmap_buffer.is_explored( omp ) ) {
            ret.second = c_dark_gray;
        }
    } else {
        // Nothing special, but is visible to the player.
        ret = lru ? lru->get_symbol_and_color( cur_ter, args.vision ) : std::pair<std::string, nc_color> {
            cur_ter->get_symbol( args.vision, uistate.overmap_show_land_use_codes ),
            cur_ter->get_color( args.vision, uistate.overmap_show_land_use_codes )
        };
        if( opts.show_explored && overmap_buffer.is_explored( omp ) ) {
            ret.second = c_dark_gray;
        }
    }

    if( opts.hilite_mission && opts.mission_target && *opts.mission_target == omp ) {
        ret.second = red_background( ret.second );
    }
    if( opts.hilite_pc && opts.show_pc && opts.center.xy() == omp.xy() ) {
        ret.second = hilite( ret.second );
    }

    return ret;
}

void ui::omap::display()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t(); //reset data
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_editor = debug_mode; // always display debug editor if game is in debug mode
    overmap_ui::display();
}

void ui::omap::look_around_map( tripoint_abs_ms starting_pos )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t(); //reset data
    std::tie( g->overmap_data.origin_pos,
              g->overmap_data.origin_remainder ) = project_remain<coords::omt>( starting_pos );
    overmap_ui::display();
}

void ui::omap::display_npc_path( tripoint_abs_omt starting_pos,
                                 const std::vector<tripoint_abs_omt> &display_path )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = starting_pos;
    g->overmap_data.display_path = display_path;
    overmap_ui::display();
}

void ui::omap::display_hordes()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    uistate.overmap_debug_mongroup = true;
    overmap_ui::display();
    uistate.overmap_debug_mongroup = false;
}

void ui::omap::display_weather()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = OVERMAP_HEIGHT;
    g->overmap_data.origin_pos = pos;
    uistate.overmap_debug_weather = true;
    overmap_ui::display();
    uistate.overmap_debug_weather = false;
}

void ui::omap::display_visible_weather()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = OVERMAP_HEIGHT;
    g->overmap_data.origin_pos = pos;
    uistate.overmap_visible_weather = true;
    overmap_ui::display();
    uistate.overmap_visible_weather = false;
}

void ui::omap::display_scents()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_scent = true;
    overmap_ui::display();
}

void ui::omap::display_editor()
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = get_player_character().pos_abs_omt();
    g->overmap_data.debug_editor = true;
    overmap_ui::display();
}

void ui::omap::display_zones( const tripoint_abs_omt &center, const tripoint_abs_omt &select,
                              const std::string &zone_name )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.origin_pos = center;
    g->overmap_data.select = select;
    g->overmap_data.zone_position = select;
    g->overmap_data.zone_name = zone_name;
    overmap_ui::display();
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, bool show_debug_info,
        const int distance )
{
    return choose_point( message, get_player_character().pos_abs_omt(), show_debug_info,
                         distance );
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, const tripoint_abs_omt &origin,
        bool show_debug_info, const int distance )
{
    g->overmap_data = overmap_ui::overmap_draw_data_t();
    g->overmap_data.message = message;
    g->overmap_data.origin_pos = origin;
    g->overmap_data.debug_info = show_debug_info;
    g->overmap_data.distance = distance;
    return overmap_ui::display();
}

tripoint_abs_omt ui::omap::choose_point( const std::string &message, int z, bool show_debug_info,
        const int distance )
{
    tripoint_abs_omt pos = get_player_character().pos_abs_omt();
    pos.z() = z;
    return choose_point( message, pos, show_debug_info, distance );
}

void ui::omap::setup_cities_menu( uilist &cities_menu, std::vector<city> &cities_container )
{
    if( get_option<bool>( "SELECT_STARTING_CITY" ) ) {
        uilist_entry entry_random_city( RANDOM_CITY_ENTRY, true, '*',
                                        _( "<color_red>* Random city *</color>" ),
                                        _( "Location: <color_white>(?,?)</color>:<color_white>(?,?)</color>" ),
                                        //~ "pop" refers to population count
                                        _( "(pop <color_white>?</color>)" )
                                      );
        cities_menu.entries.emplace_back( entry_random_city );
        cities_menu.desc_enabled = true;
        cities_menu.title = _( "Select a starting city" );
        for( const city &c : cities_container ) {
            uilist_entry entry( c.database_id, true, -1, string_format( _( "%s (size: %d)" ), c.name, c.size ),
                                string_format(
                                    _( "Location: <color_white>%s</color>:<color_white>%s</color>" ),
                                    c.pos_om.to_string(), c.pos.to_string() ),
                                //~ "pop" refers to population count
                                string_format( _( "(pop <color_white>%d</color>)" ), c.population ) );
            cities_menu.entries.emplace_back( entry );
        }
    }
}

std::optional<city> ui::omap::select_city( uilist &cities_menu,
        std::vector<city> &cities_container, bool random )
{
    std::optional<city> ret_val = std::nullopt;
    if( random ) {
        ret_val = random_entry( cities_container );
    } else {
        cities_menu.query();
        if( cities_menu.ret == RANDOM_CITY_ENTRY ) {
            ret_val = random_entry( cities_container );
        } else if( cities_menu.ret == UILIST_CANCEL ) {
            ret_val = std::nullopt;
        } else {
            if( cities_menu.entries.size() > 1 ) {
                ret_val = cities_container[cities_menu.selected - 1];
            }
        }
    }
    return ret_val;
}

void ui::omap::range_mark( const tripoint_abs_omt &origin, int range, bool add_notes,
                           const std::string &message )
{
    std::vector<tripoint_abs_omt> note_pts;

    if( trigdist ) {
        note_pts.reserve( range * 7 ); // actual multiplier varies from 5.33 to 8, mostly 6 to 7
        for( const tripoint_abs_omt &pos : points_on_radius_circ( origin, range ) ) {
            note_pts.emplace_back( pos );
        }
    } else {
        note_pts.reserve( range * 8 );
        //North Limit
        for( int x = origin.x() - range; x < origin.x() + range + 1; x++ ) {
            note_pts.emplace_back( x, origin.y() - range, origin.z() );
        }
        //South
        for( int x = origin.x() - range; x < origin.x() + range + 1; x++ ) {
            note_pts.emplace_back( x, origin.y() + range, origin.z() );
        }
        //West
        for( int y = origin.y() - range; y < origin.y() + range + 1; y++ ) {
            note_pts.emplace_back( origin.x() - range, y, origin.z() );
        }
        //East
        for( int y = origin.y() - range; y < origin.y() + range + 1; y++ ) {
            note_pts.emplace_back( origin.x() + range, y, origin.z() );
        }
    }

    for( tripoint_abs_omt &pt : note_pts ) {
        if( add_notes ) {
            if( !overmap_buffer.has_note( pt ) ) {
                overmap_buffer.add_note( pt, message );
            }
        } else {
            if( overmap_buffer.has_note( pt ) && overmap_buffer.note( pt ) == message ) {
                overmap_buffer.delete_note( pt );
            }
        }
    }
}

void ui::omap::line_mark( const tripoint_abs_omt &origin, const tripoint_abs_omt &dest,
                          bool add_notes,
                          const std::string &message )
{
    std::vector<tripoint_abs_omt> note_pts = line_to( origin, dest );

    for( const tripoint_abs_omt &pt : note_pts ) {
        if( add_notes ) {
            if( !overmap_buffer.has_note( pt ) ) {
                overmap_buffer.add_note( pt, message );
            }
        } else {
            if( overmap_buffer.has_note( pt ) && overmap_buffer.note( pt ) == message ) {
                overmap_buffer.delete_note( pt );
            }
        }
    }
}

void ui::omap::path_mark(
    const std::vector<tripoint_abs_omt> &note_pts, bool add_notes,
    const std::string &message )
{
    for( const tripoint_abs_omt &pt : note_pts ) {
        if( add_notes ) {
            if( !overmap_buffer.has_note( pt ) ) {
                overmap_buffer.add_note( pt, message );
            }
        } else {
            if( overmap_buffer.has_note( pt ) && overmap_buffer.note( pt ) == message ) {
                overmap_buffer.delete_note( pt );
            }
        }
    }
}

void ui::omap::force_quit()
{
    overmap_ui::generated_omts.clear();
    g->overmap_data.ui = nullptr;
    g->overmap_data.overmap_only_auto_travel = false;
}
