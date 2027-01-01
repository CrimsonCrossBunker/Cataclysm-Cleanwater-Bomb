#include "legacy_frontends/menus/overmap_sidebar_ui.h"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/creatures/horde_entity.h"
#include "domains/creatures/horde_map.h"
#include "domains/creatures/mtype.h"
#include "domains/game/sim_world.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/missions/mission.h"
#include "domains/systems/all_enum_values.h"
#include "domains/systems/cata_variant.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/display.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/input_enums.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/worldgen/overmap_travel_path.h"
#include "domains/systems/units_utility.h"
#include "domains/worldgen/mapgen_parameter.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/overmap_ui.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/weather_type.h"
#include "game.h"
#include "imgui/imgui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/sdl/sdltiles.h"
#include "legacy_frontends/uistate.h"
#include "sim/world/world_runtime.h"
#include "domains/character/char_progression_social_ops.h"

namespace
{
const oter_str_id oter_unexplored( "unexplored" );
const trait_id trait_DEBUG_NIGHTVISION( "DEBUG_NIGHTVISION" );
} // namespace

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
    draw_tile_info();
    ImGui::Separator();
    draw_settings_info();
    ImGui::Separator();
    draw_mission_info();
    ImGui::Separator();

    overmap_sidebar_uistate &om_sidebar_state = uistate.overmap_sidebar_state;
    ImGui::BeginChild( "Overmap Sidebar Scrolling Content", { 0, 0 }, 0, ImGuiWindowFlags_NoNav );
    bool &quickref = om_sidebar_state.quickref_header;
    ImGui::SetNextItemOpen( quickref );
    quickref = ImGui::CollapsingHeader( _( "Quick Reference" ) );
    if( quickref ) {
        draw_quick_reference();
    }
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
    const bool has_debug_vision = player_character.has_trait( trait_DEBUG_NIGHTVISION );
    const om_vision_level center_vision = has_debug_vision ? om_vision_level::full :
                                          overmap_buffer.seen( cursor_pos );
    const bool viewing_weather = uistate.overmap_debug_weather || uistate.overmap_visible_weather;
    const int sight_points = !has_debug_vision
                             ? ccb::domains::character::overmap_modified_sight_range(
                                 player_character, g->light_level( player_character.posz() ) )
                             : 100;

    if( center_vision != om_vision_level::unseen ) {
        const oter_t &ter = overmap_buffer.ter( cursor_pos ).obj();
        const auto sm_pos = project_to<coords::sm>( cursor_pos );
        if( ter.blends_adjacent( center_vision ) ) {
            overmapbuffer &omb = ( g != nullptr && g->runtime().overmaps() != nullptr )
                                 ? *g->runtime().overmaps() : overmap_buffer;
            oter_vision::blended_omt info = oter_vision::get_blended_omt_info(
                                                omb, cursor_pos, center_vision );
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

    if( viewing_weather ) {
        const bool weather_is_visible = uistate.overmap_debug_weather ||
                                        ccb::domains::character::overmap_los(
                                            player_character, cursor_pos, sight_points * 2 );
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

    draw_sidebar_text( display::overmap_position_text( &g->runtime(), cursor_pos ), c_red );
    if( north_america::elevation_active( &g->runtime() ) ) {
        draw_sidebar_text( string_format( _( "Elevation: %.1f m" ),
                                          north_america::altitude_at( &g->runtime(), cursor_pos ) ), c_white );
    }
}

void overmap_sidebar::draw_settings_info()
{
    print_hint( "TOGGLE_FAST_SCROLL", uistate.overmap_fast_scroll ? c_pink : c_magenta );
    print_hint( "TOGGLE_OVERMAP_ONLY_TRAVEL", uistate.overmap_only_auto_travel ? c_pink : c_magenta );
    print_hint( "TOGGLE_AVOID_CITIES",
                ccb::domains::worldgen::is_overmap_travel_avoid_cities( get_avatar() ) ? c_pink : c_magenta );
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
    const bool has_debug_vision = player_character.has_trait( trait_DEBUG_NIGHTVISION );
    const om_vision_level center_vision = has_debug_vision ? om_vision_level::full :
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

    if( !( ( draw_data.debug_editor && center_vision != om_vision_level::unseen ) ||
           draw_data.debug_info ) ) {
        return;
    }
    draw_sidebar_text( string_format( "current dimension: %s",
                                      g->get_dimension_prefix().str() ), c_white );
    draw_sidebar_text( string_format( "abs_omt: %s",
                                      display::overmap_position_text( &g->runtime(), cursor_pos ) ), c_white );
    const oter_t &oter = overmap_buffer.ter( cursor_pos ).obj();
    draw_sidebar_text( string_format( "oter: %s (rot %d)", oter.id.str(),
                                      oter.get_rotation() ), c_white );
    draw_sidebar_text( string_format( "oter_type: %s", oter.get_type_id().str() ), c_white );
    draw_sidebar_text( string_format( "tileset id: '%s'",
                                      oter.get_tileset_id( center_vision ).substr( 3 ) ), c_white );
    const std::vector<oter_id> predecessors = overmap_buffer.predecessors( cursor_pos );
    if( !predecessors.empty() ) {
        draw_sidebar_text( "predecessors:", c_white );
        for( auto pred = predecessors.rbegin(); pred != predecessors.rend(); ++pred ) {
            draw_sidebar_text( string_format( "- %s", pred->id().str() ), c_white );
        }
    }

    auto print_arguments = [&]( const std::unordered_map<std::string, cata_variant> &arg_map ) {
        for( const std::pair<const std::string, cata_variant> &arg : arg_map ) {
            draw_sidebar_text( string_format( "%s = %s", arg.first, arg.second.get_string() ), c_white );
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
    if( const std::optional<mapgen_arguments> args_omt_stack =
            overmap_buffer.get_existing_omt_stack_arguments( cursor_pos.xy() ) ) {
        print_arguments( args_omt_stack->map );
    }

    for( cube_direction dir : all_enum_values<cube_direction>() ) {
        if( std::string *join = overmap_buffer.join_used_at( { cursor_pos, dir } ) ) {
            draw_sidebar_text( string_format( "join %s: %s", io::enum_to_string( dir ), *join ), c_white );
        }
    }

    std::vector<std::unordered_map<tripoint_abs_ms, horde_entity>*> hordes =
        overmap_buffer.hordes_at( cursor_pos );
    if( !hordes.empty() ) {
        int horde_size = 0;
        for( std::unordered_map<tripoint_abs_ms, horde_entity> *horde : hordes ) {
            horde_size += horde->size();
            for( const std::pair<const tripoint_abs_ms, horde_entity> &entity : *horde ) {
                const mtype *horde_type = entity.second.get_type();
                ImGui::Indent();
                draw_sidebar_text( string_format( "Species: %s", horde_type->nname() ), c_blue );
                draw_sidebar_text( string_format( "Interest: %d", entity.second.tracking_intensity ), c_blue );
                draw_sidebar_text( string_format( "Target: %s", entity.second.destination.to_string() ), c_blue );
                ImGui::Unindent();
            }
        }
        draw_sidebar_text( string_format( "Horde, population: %d", horde_size ), c_white );
    }
}

void overmap_sidebar::draw_mission_info()
{
    const tripoint_abs_omt &cursor_pos = draw_data.cursor_pos;
    avatar &player_character = get_avatar();
    const tripoint_abs_omt target =
        ccb::domains::character::get_active_mission_target( player_character );

    if( target.is_invalid() ) {
        draw_sidebar_text( _( "No mission selected." ), c_white );
        return;
    }

    const int distance = rl_dist( cursor_pos, target );
    std::string mission_name;
    if( ccb::domains::character::get_active_mission( player_character ) != nullptr ) {
        mission_name = ccb::domains::character::get_active_mission( player_character )->name();
        draw_sidebar_text( _( "Current objective:" ), c_white );
    } else {
        mission_name = ccb::domains::character::get_active_point_of_interest( player_character ).text;
        draw_sidebar_text( _( "Current Point of Interest:" ), c_white );
    }
    draw_sidebar_text( mission_name, c_light_blue );

    const int above_below = target.z() - cursor_pos.z();
    const std::string msg = above_below > 0 ? _( "Above us" )
                            : above_below < 0 ? _( "Below us" ) : "";
    const units::length actual_distance = distance * 24_meter;
    const std::string dir_arrow = direction_arrow( direction_from( cursor_pos.xy(), target.xy() ) );
    const std::string distance_str = string_format( _( "%1$d tiles (%2$s) %3$s" ),
                                     distance, length_to_string_approx( actual_distance ), dir_arrow );
    draw_sidebar_text( string_format( _( "Distance: %s" ), distance_str ), c_white );
    if( !msg.empty() ) {
        draw_sidebar_text( msg, c_white );
    }
}

cataimgui::bounds overmap_sidebar::get_bounds()
{
#ifdef TILES
    const float character_cell_width = static_cast<float>( fontwidth );
#else
    const float character_cell_width = 1.0f;
#endif
    const ImVec2 viewport = ImGui::GetMainViewport()->WorkSize;
    const float sidebar_w = static_cast<float>( OVERMAP_LEGEND_WIDTH ) * character_cell_width;
    const float window_x_position = viewport.x - sidebar_w;
    return { window_x_position, 0, viewport.x - window_x_position, viewport.y };
}
