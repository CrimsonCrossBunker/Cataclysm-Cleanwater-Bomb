#include "domains/systems/options.h"

#include <array>
#include <cfloat>
#include <climits>
#include <clocale>
#include <cmath>
#include <deque>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <thread>
#include <type_traits>

#include "core/android_ui_mode.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "scripting/lua_platform/lua_platform_content.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/curses/cursesport.h" // IWYU pragma: keep
#include "domains/systems/debug.h"
#include "domains/systems/filesystem.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/legacy_prompt_ports.h"
#include "domains/systems/json.h"
#include "domains/systems/lang_stats.h"
#include "domains/map/line.h"
#include "domains/map/mapsharing.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/sdl/sdltiles.h" // IWYU pragma: keep
#include "legacy_frontends/audio/sdlsound.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "domains/systems/system_locale.h"
#include "domains/systems/translations.h"
#include "domains/systems/try_parse_integer.h"
#include "legacy_frontends/menus/ui_profile.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "domains/game/worldfactory.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/worldfactory_ui.h"

#if defined(TILES)
    #include "legacy_frontends/imgui/cata_imgui.h"
    #include "imgui/imgui.h"
#endif

#if defined(__ANDROID__)
    #include <jni.h>
    #include "legacy_frontends/menus/android_native_ui.h"
    #include "legacy_frontends/sdl/sdl_wrappers.h" // for GetAndroidJNIEnv(), GetAndroidActivity()
#endif

#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
#endif // TILES

#include <algorithm>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <string>

std::map<std::string, cata_path> TILESETS; // All found tilesets: <name, tileset_dir>
std::map<std::string, cata_path> SOUNDPACKS; // All found soundpacks: <name, soundpack_dir>

namespace
{

#if defined(__ANDROID__)
struct option_row_snapshot {
    int source_index = 0;
    bool group = false;
    bool expanded = false;
    bool enabled = true;
    std::string name;
    std::string value;
    std::string tooltip;
};

struct options_snapshot {
    std::string title;
    std::vector<std::string> tabs;
    std::vector<option_row_snapshot> rows;
    int selected_tab = 0;
    bool world_options_only = false;
    bool with_tabs = false;
    bool has_hud_editor = false;
};

enum class options_action_type : int {
    select_tab,
    activate_row,
    previous_value,
    next_value,
    previous_tab,
    next_tab,
    open_hud_editor,
    close,
};

struct options_action {
    options_action_type type;
    int index;
};

class options_imgui_page : public cataimgui::window
{
    public:
        options_imgui_page() : cataimgui::window(
                "Adaptive options",
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings ) {}

        void set_snapshot( options_snapshot next ) {
            snapshot = std::move( next );
        }

        std::optional<options_action> take_action() {
            if( actions.empty() ) {
                return std::nullopt;
            }
            options_action result = actions.front();
            actions.pop_front();
            return result;
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( profile.is_touch() ) {
                return { 0.0F, 0.0F, 1.0F, 1.0F };
            }
            return { -1.0F, -1.0F, profile.page_width, profile.page_height };
        }

        void draw_controls() override {
            const ImVec2 window_pos = ImGui::GetWindowPos();
            const ImVec2 window_size = ImGui::GetWindowSize();
            const cata::ui::profile profile = cata::ui::current_profile();
            const float edge_padding = std::max( profile.frame_padding_x,
                                                 profile.item_spacing_x * 1.5F );
            const float footer_height = profile.row_wide;

            ImGui::GetWindowDrawList()->AddRectFilled(
                window_pos, ImVec2( window_pos.x + window_size.x, window_pos.y + window_size.y ),
                IM_COL32( 6, 9, 12, 255 ) );

            const bool scaled_font = profile.text_scale != 1.0F;
            if( scaled_font ) {
                cataimgui::PushGuiFontScaled( profile.text_scale );
            }
            ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, profile.corner_radius );
            ImGui::PushStyleVar( ImGuiStyleVar_FramePadding,
                                 ImVec2( profile.frame_padding_x, profile.frame_padding_y ) );
            ImGui::PushStyleVar( ImGuiStyleVar_ItemSpacing,
                                 ImVec2( profile.item_spacing_x, profile.item_spacing_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_WindowPadding,
                ImVec2( edge_padding, profile.frame_padding_y * 1.5F ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ImVec4( 0.035F, 0.050F, 0.062F, 0.98F ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.22F, 0.36F, 0.40F, 0.78F ) );
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.065F, 0.085F, 0.105F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.10F, 0.28F, 0.31F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonActive, ImVec4( 0.13F, 0.39F, 0.42F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.90F, 0.94F, 0.95F, 1.0F ) );

            ImGui::TextUnformatted( snapshot.title.c_str() );
            ImGui::Separator();

            if( !snapshot.world_options_only ) {
                draw_tabs();
                ImGui::Separator();
            }

            const float content_width = ImGui::GetContentRegionAvail().x;
            const float detail_width_max = std::max(
                                               1.0F,
                                               std::min( profile.width_wide,
                                                   content_width -
                                                   profile.width_compact -
                                                   profile.item_spacing_x ) );
            const float detail_width_min = std::min( profile.width_normal,
                detail_width_max );
            const float detail_width = std::clamp(
                                           window_size.x * 0.31F,
                                           detail_width_min, detail_width_max );
            const float list_width = std::max(
                                         1.0F, content_width -
                                         detail_width - profile.item_spacing_x );
            std::string focused_tooltip;

            const std::string child_id = "##option_rows_" +
                                         std::to_string( snapshot.selected_tab );
            if( ImGui::BeginChild( child_id.c_str(), ImVec2( list_width, -footer_height ),
                                   ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                const bool suppress_click = handle_content_gesture();
                draw_rows( focused_tooltip, suppress_click );
            }
            ImGui::EndChild();

            ImGui::SameLine();
            if( ImGui::BeginChild( "##option_details", ImVec2( 0.0F, -footer_height ),
                                   ImGuiChildFlags_Borders ) ) {
                ImGui::TextUnformatted( _( "Description" ) );
                ImGui::Separator();
                if( focused_tooltip.empty() ) {
                    ImGui::TextWrapped( "%s",
                                        profile.is_touch() ?
                                        _( "Tap an option to change it.  Use the arrows to choose the previous or next value." ) :
                                        _( "Select an option to change it. Use the arrows or keyboard to choose a value." ) );
                } else {
                    ImGui::TextWrapped( "%s", focused_tooltip.c_str() );
                }
            }
            ImGui::EndChild();

            ImGui::Separator();
            draw_footer( window_size.x, edge_padding );

            ImGui::PopStyleColor( 6 );
            ImGui::PopStyleVar( 4 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        options_snapshot snapshot;
        std::deque<options_action> actions;
        bool content_dragging = false;
        ImVec2 content_drag_start;
        int content_drag_tab = 0;

        void draw_footer( const float window_width, const float edge_padding ) {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( snapshot.world_options_only && snapshot.with_tabs ) {
                const float gap = profile.item_spacing_x;
                const float width = std::max(
                                        1.0F,
                                        ( ImGui::GetContentRegionAvail().x -
                                          gap * 2.0F ) / 3.0F );
                const std::array<std::pair<options_action_type, const char *>, 3> buttons = {{
                        { options_action_type::close, _( "Cancel" ) },
                        { options_action_type::previous_tab, _( "Previous" ) },
                        { options_action_type::next_tab, _( "Next" ) },
                    }
                };
                for( size_t index = 0; index < buttons.size(); ++index ) {
                    if( index > 0 ) {
                        ImGui::SameLine( 0.0F, gap );
                    }
                    if( buttons[index].first == options_action_type::close ) {
                        ImGui::PushStyleColor( ImGuiCol_Button,
                                               ImVec4( 0.28F, 0.08F, 0.08F, 1.0F ) );
                    }
                    if( ImGui::Button( buttons[index].second,
                                       ImVec2( width, profile.row_normal ) ) ) {
                        actions.push_back( { buttons[index].first, 0 } );
                    }
                    if( buttons[index].first == options_action_type::close ) {
                        ImGui::PopStyleColor();
                    }
                }
                return;
            }
            const float close_width = std::clamp(
                                          window_width * 0.20F,
                                          profile.width_normal, profile.width_wide );
            ImGui::SetCursorPosX( std::max( edge_padding,
                                            window_width - edge_padding - close_width ) );
            if( ImGui::Button( _( "Back" ),
                               ImVec2( close_width, profile.row_normal ) ) ) {
                actions.push_back( { options_action_type::close, 0 } );
            }
        }

        void draw_tabs() {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( ImGui::BeginChild(
                    "##options_tabs",
                    ImVec2( 0.0F, profile.row_normal + profile.item_spacing_y ),
                    ImGuiChildFlags_None,
                    ImGuiWindowFlags_HorizontalScrollbar |
                    ImGuiWindowFlags_NoScrollWithMouse ) ) {
                for( size_t index = 0; index < snapshot.tabs.size(); ++index ) {
                    if( index > 0 ) {
                        ImGui::SameLine();
                    }
                    const bool selected = static_cast<int>( index ) == snapshot.selected_tab;
                    if( selected ) {
                        ImGui::PushStyleColor( ImGuiCol_Button,
                                               ImVec4( 0.08F, 0.30F, 0.34F, 1.0F ) );
                        ImGui::PushStyleColor( ImGuiCol_Border,
                                               ImVec4( 0.32F, 0.72F, 0.75F, 1.0F ) );
                        ImGui::PushStyleColor( ImGuiCol_Text,
                                               ImVec4( 0.90F, 1.0F, 1.0F, 1.0F ) );
                    }
                    const float width =
                        ImGui::CalcTextSize( snapshot.tabs[index].c_str() ).x +
                        profile.frame_padding_x * 2.0F;
                    const std::string label = snapshot.tabs[index] + "###options_tab_" +
                                              std::to_string( index );
                    if( ImGui::Button( label.c_str(),
                                       ImVec2( width, profile.row_compact ) ) && !selected ) {
                        actions.push_back( { options_action_type::select_tab,
                                             static_cast<int>( index ) } );
                    }
                    if( selected ) {
                        ImGui::PopStyleColor( 3 );
                    }
                }
                if( snapshot.has_hud_editor ) {
                    if( !snapshot.tabs.empty() ) {
                        ImGui::SameLine();
                    }
                    if( ImGui::Button( _( "HUD layout" ),
                                       ImVec2( profile.width_normal,
                                               profile.row_compact ) ) ) {
                        actions.push_back( { options_action_type::open_hud_editor, 0 } );
                    }
                }
                if( profile.allow_swipe &&
                    ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                    ImGui::IsMouseDragging( ImGuiMouseButton_Left ) ) {
                    ImGui::SetScrollX( ImGui::GetScrollX() - ImGui::GetIO().MouseDelta.x );
                }
            }
            ImGui::EndChild();
        }

        bool handle_content_gesture() {
            const cata::ui::profile profile = cata::ui::current_profile();
            if( !profile.allow_swipe ) {
                return false;
            }
            ImGuiIO &io = ImGui::GetIO();
            if( ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                content_dragging = true;
                content_drag_start = io.MousePos;
                content_drag_tab = snapshot.selected_tab;
            }
            if( !content_dragging ) {
                return false;
            }

            const ImVec2 distance( io.MousePos.x - content_drag_start.x,
                                   io.MousePos.y - content_drag_start.y );
            const bool moved = std::hypot( distance.x, distance.y ) >
                               profile.frame_padding_x;
            if( ImGui::IsMouseDown( ImGuiMouseButton_Left ) &&
                std::abs( distance.y ) > std::abs( distance.x ) ) {
                ImGui::SetScrollY( ImGui::GetScrollY() - io.MouseDelta.y );
            }
            if( ImGui::IsMouseReleased( ImGuiMouseButton_Left ) ) {
                if( std::abs( distance.x ) > profile.width_compact * 0.5F &&
                    std::abs( distance.x ) > std::abs( distance.y ) * 1.25F ) {
                    const int next_tab = content_drag_tab + ( distance.x < 0.0F ? 1 : -1 );
                    if( next_tab >= 0 && next_tab < static_cast<int>( snapshot.tabs.size() ) ) {
                        actions.push_back( { options_action_type::select_tab, next_tab } );
                    }
                }
                content_dragging = false;
            }
            return moved;
        }

        void draw_rows( std::string &focused_tooltip, const bool suppress_click ) {
            const cata::ui::profile profile = cata::ui::current_profile();
            const float row_height = std::max( profile.minimum_target,
                                               ImGui::GetTextLineHeight() +
                                               profile.frame_padding_y * 2.0F );
            for( const option_row_snapshot &row : snapshot.rows ) {
                ImGui::PushID( row.source_index );
                if( row.group ) {
                    const std::string label = std::string( row.expanded ? "− " : "+ " ) + row.name;
                    if( ImGui::Button( label.c_str(), ImVec2( -1.0F, row_height ) ) &&
                        !suppress_click ) {
                        actions.push_back( { options_action_type::activate_row,
                                             row.source_index } );
                    }
                    if( ImGui::IsItemHovered() ) {
                        focused_tooltip = row.tooltip;
                    }
                    ImGui::PopID();
                    continue;
                }

                if( !row.enabled ) {
                    ImGui::BeginDisabled();
                }
                const float available = ImGui::GetContentRegionAvail().x;
                const float arrow_width = row_height;
                const float value_width_max = std::max(
                                                  1.0F,
                                                  std::min(
                                                      profile.width_normal,
                                                      available -
                                                      arrow_width * 2.0F -
                                                      profile.item_spacing_x * 3.0F ) );
                const float value_width_min = std::min( profile.width_compact,
                                                        value_width_max );
                const float value_width = std::clamp(
                                              available * 0.28F,
                                              value_width_min, value_width_max );
                const float name_width = std::max(
                                             1.0F,
                                             available - value_width -
                                             arrow_width * 2.0F -
                                             profile.item_spacing_x * 3.0F );

                if( ImGui::Button( row.name.c_str(), ImVec2( name_width, row_height ) ) &&
                    !suppress_click ) {
                    actions.push_back( { options_action_type::activate_row,
                                         row.source_index } );
                }
                bool hovered = ImGui::IsItemHovered();
                ImGui::SameLine();
                if( ImGui::Button( "‹", ImVec2( arrow_width, row_height ) ) && !suppress_click ) {
                    actions.push_back( { options_action_type::previous_value,
                                         row.source_index } );
                }
                hovered |= ImGui::IsItemHovered();
                ImGui::SameLine();
                ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.06F, 0.17F, 0.17F, 1.0F ) );
                ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.76F, 0.96F, 0.88F, 1.0F ) );
                if( ImGui::Button( row.value.c_str(), ImVec2( value_width, row_height ) ) &&
                    !suppress_click ) {
                    actions.push_back( { options_action_type::activate_row,
                                         row.source_index } );
                }
                hovered |= ImGui::IsItemHovered();
                ImGui::PopStyleColor( 2 );
                ImGui::SameLine();
                if( ImGui::Button( "›", ImVec2( arrow_width, row_height ) ) && !suppress_click ) {
                    actions.push_back( { options_action_type::next_value,
                                         row.source_index } );
                }
                hovered |= ImGui::IsItemHovered();
                if( hovered ) {
                    focused_tooltip = row.tooltip;
                }
                if( !row.enabled ) {
                    ImGui::EndDisabled();
                }
                ImGui::PopID();
            }
        }
};
#endif

} // namespace

int option_slider::random_level() const
{
    return rng( 0, _levels.size() - 1 );
}

/** Fill a mapping with values.
 * Scans all directories in @p dirname directory for
 * a file named @p filename.
 * All found values added to resource_option as name, resource_dir.
 * Furthermore, it builds possible values list for cOpt class.
 */
static std::vector<options_manager::id_and_option> build_resource_list(
    std::map<std::string, std::string> &resource_option, const std::string &operation_name,
    const std::string &dirname, const std::string &filename )
{
    std::vector<options_manager::id_and_option> resource_names;

    resource_option.clear();
    const auto resource_dirs = get_directories_with( filename, dirname, true );
    const std::string slash_filename = "/" + filename;

    for( const std::string &resource_dir : resource_dirs ) {
        read_from_file( resource_dir + slash_filename, [&]( std::istream & fin ) {
            std::string resource_name;
            std::string view_name;
            // should only have 2 values inside it, otherwise is going to only load the last 2 values
            while( !fin.eof() ) {
                std::string sOption;
                fin >> sOption;

                if( sOption.empty() || sOption[0] == '#' ) {
                    getline( fin, sOption );    // Empty line or comment, chomp it
                } else {
                    if( sOption.find( "NAME" ) != std::string::npos ) {
                        resource_name.clear();
                        getline( fin, resource_name );
                        resource_name = trim( resource_name );
                    } else if( sOption.find( "VIEW" ) != std::string::npos ) {
                        view_name.clear();
                        getline( fin, view_name );
                        view_name = trim( view_name );
                        break;
                    }
                }
            }
            resource_names.emplace_back( resource_name,
                                         view_name.empty() ? no_translation( resource_name ) : to_translation( view_name ) );
            if( resource_option.count( resource_name ) != 0 ) {
                debugmsg( "Found \"%s\" duplicate with name \"%s\" (new definition will be ignored)",
                          operation_name, resource_name );
            } else {
                resource_option.insert( std::pair<std::string, std::string>( resource_name, resource_dir ) );
            }
        } );
    }

    return resource_names;
}

static std::vector<options_manager::id_and_option> build_resource_list(
    std::map<std::string, cata_path> &resource_option, const std::string &operation_name,
    const cata_path &dirname, const std::string &filename )
{
    std::vector<options_manager::id_and_option> resource_names;

    resource_option.clear();
    if( !dir_exist( dirname.get_unrelative_path() ) ) {
        return resource_names; // don't try to enumerate non-existing directories
    }
    const auto resource_dirs = get_directories_with( filename, dirname, true );

    for( const cata_path &resource_dir : resource_dirs ) {
        read_from_file( resource_dir / filename, [&]( std::istream & fin ) {
            std::string resource_name;
            std::string view_name;
            // should only have 2 values inside it, otherwise is going to only load the last 2 values
            while( !fin.eof() ) {
                std::string sOption;
                fin >> sOption;

                if( sOption.empty() || sOption[0] == '#' ) {
                    getline( fin, sOption );  // Empty line or comment, chomp it
                } else {
                    if( sOption.find( "NAME" ) != std::string::npos ) {
                        resource_name.clear();
                        getline( fin, resource_name );
                        resource_name = trim( resource_name );
                    } else if( sOption.find( "VIEW" ) != std::string::npos ) {
                        view_name.clear();
                        getline( fin, view_name );
                        view_name = trim( view_name );
                        break;
                    }
                }
            }
            resource_names.emplace_back( resource_name,
                                         view_name.empty() ? no_translation( resource_name ) : to_translation( view_name ) );
            if( resource_option.count( resource_name ) != 0 ) {
                debugmsg( "Found \"%s\" duplicate with name \"%s\" (new definition will be ignored)",
                          operation_name, resource_name );
            } else {
                resource_option.insert( std::pair<std::string, cata_path>( resource_name, resource_dir ) );
            }
        } );
    }

    return resource_names;
}

template<typename PathType>
static void search_resource_into(
    std::map<std::string, PathType> &storage,
    std::vector<options_manager::id_and_option> &option_list,
    const std::vector<PathType> &search_paths, const std::string &resource_name,
    const std::string &resource_filename )
{
    storage.clear();
    option_list.clear();
    for( const PathType &search_path : search_paths ) {
        std::map<std::string, PathType> resources;
        std::vector<options_manager::id_and_option> resource_names =
            build_resource_list( resources, resource_name, search_path, resource_filename );
        storage.insert( resources.begin(), resources.end() );
        for( const options_manager::id_and_option &name : resource_names ) {
            if( std::find( option_list.begin(), option_list.end(), name ) == option_list.end() ) {
                option_list.emplace_back( name );
            }
        }
    }
}

static std::vector<options_manager::id_and_option> legacy_build_soundpacks_list()
{
    std::vector<options_manager::id_and_option> result;
    search_resource_into( SOUNDPACKS, result,
                          std::vector<cata_path>{ PATH_INFO::user_sound(), PATH_INFO::data_sound() },
                          "soundpack", PATH_INFO::soundpack_conf() );
    if( result.empty() ) {
        result.emplace_back( "Menu_Sound_Test", to_translation( "Menu_Sound_Test" ) );
    }
    return result;
}

void options_manager::search_resource(
    std::map<std::string, std::string> &storage, std::vector<id_and_option> &option_list,
    const std::vector<std::string> &search_paths, const std::string &resource_name,
    const std::string &resource_filename )
{
    search_resource_into( storage, option_list, search_paths, resource_name, resource_filename );
}

void options_manager::search_resource(
    std::map<std::string, cata_path> &storage, std::vector<id_and_option> &option_list,
    const std::vector<cata_path> &search_paths, const std::string &resource_name,
    const std::string &resource_filename )
{
    search_resource_into( storage, option_list, search_paths, resource_name, resource_filename );
}

std::vector<options_manager::id_and_option> options_manager::build_tilesets_list()
{
    std::vector<id_and_option> result;

    search_resource( TILESETS, result, { PATH_INFO::user_gfx(), PATH_INFO::gfxdir() },
                     "tileset",
                     PATH_INFO::tileset_conf() );

    // Default values
    if( result.empty() ) {
        result.emplace_back( "hoder", to_translation( "Hoder's" ) );
        result.emplace_back( "deon", to_translation( "Deon's" ) );
    }
    return result;
}

std::vector<options_manager::id_and_option> options_manager::build_soundpacks_list()
{
    return legacy_build_soundpacks_list();
}

#if defined(__ANDROID__)
bool android_get_default_setting( const char *settings_name, bool default_value )
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jmethodID method_id = env->GetMethodID( clazz, "getDefaultSetting", "(Ljava/lang/String;Z)Z" );
    jstring settings_name_arg = env->NewStringUTF( settings_name );
    jboolean ans = env->CallBooleanMethod( activity, method_id, settings_name_arg, default_value );
    env->DeleteLocalRef( settings_name_arg );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
    return ans;
}

std::string android_get_default_string_setting( const char *settings_name,
        const char *default_value )
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jmethodID method_id = env->GetMethodID( clazz, "getDefaultStringSetting",
                                            "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;" );
    jstring settings_name_arg = env->NewStringUTF( settings_name );
    jstring default_value_arg = env->NewStringUTF( default_value );
    jstring result = static_cast<jstring>( env->CallObjectMethod(
            activity, method_id, settings_name_arg, default_value_arg ) );
    const char *result_chars = result != nullptr ? env->GetStringUTFChars( result, nullptr ) : nullptr;
    std::string ans = result_chars != nullptr ? result_chars : default_value;
    if( result_chars != nullptr ) {
        env->ReleaseStringUTFChars( result, result_chars );
    }
    if( result != nullptr ) {
        env->DeleteLocalRef( result );
    }
    env->DeleteLocalRef( default_value_arg );
    env->DeleteLocalRef( settings_name_arg );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
    return ans;
}

void android_apply_system_ui_mode()
{
    JNIEnv *env = ( JNIEnv * )GetAndroidJNIEnv();
    jobject activity = ( jobject )GetAndroidActivity();
    jclass clazz( env->GetObjectClass( activity ) );
    jmethodID method_id = env->GetMethodID( clazz, "setSystemUiMode",
                                            "(Ljava/lang/String;)V" );
    jstring mode_arg = env->NewStringUTF(
                           ::get_option<std::string>( "ANDROID_SYSTEM_UI_MODE" ).c_str() );
    env->CallVoidMethod( activity, method_id, mode_arg );
    env->DeleteLocalRef( mode_arg );
    env->DeleteLocalRef( activity );
    env->DeleteLocalRef( clazz );
}
#endif

void options_manager::Page::removeRepeatedEmptyLines()
{
    const auto empty = [&]( const PageItem & it ) -> bool {
        return it.type == ItemType::BlankLine ||
        ( it.type == ItemType::Option && get_options().get_option( it.data ).is_hidden() );
    };

    while( !items_.empty() && empty( items_.front() ) ) {
        items_.erase( items_.begin() );
    }
    while( !items_.empty() && empty( items_.back() ) ) {
        items_.erase( items_.end() - 1 );
    }
    if( items_.size() < 2 ) {
        return;
    }
    for( auto iter = std::next( items_.begin() ); iter != items_.end(); ) {
        if( empty( *std::prev( iter ) ) && empty( *iter ) ) {
            iter = items_.erase( iter );
        } else {
            ++iter;
        }
    }
}

void options_manager::add_options_graphics()
{
    const auto add_empty_line = [&]() {
        this->add_empty_line( "graphics" );
    };

    add_option_group( "graphics", Group( "anim_opts", to_translation( "Animation options" ),
                                         to_translation( "Options regarding animations." ) ),
    [&]( const std::string & page_id ) {
        add( "ANIMATIONS", page_id, to_translation( "Animations" ),
             to_translation( "If true, will display enabled animations." ),
             true
           );

        add( "ANIMATION_RAIN", page_id, to_translation( "Rain animation" ),
             to_translation( "If true, will display weather animations." ),
             true
           );

        get_option( "ANIMATION_RAIN" ).setPrerequisite( "ANIMATIONS" );

        add( "ANIMATION_PROJECTILES", page_id, to_translation( "Projectile animation" ),
             to_translation( "If true, will display animations for projectiles like bullets, arrows, and thrown items." ),
             true
           );

        get_option( "ANIMATION_PROJECTILES" ).setPrerequisite( "ANIMATIONS" );

        add( "ANIMATION_PROJECTILES_ASYNC", page_id, to_translation( "Asynchronous projectiles" ),
             to_translation( "If true, projectile animations play in the background and the game continues immediately after a shot, so many units firing in one turn no longer stutter frame-by-frame.  The animation lags slightly behind the game state (damage is resolved before the bullet visually lands).  If false, each shot blocks until its animation finishes." ),
             true
           );

        get_option( "ANIMATION_PROJECTILES_ASYNC" ).setPrerequisite( "ANIMATION_PROJECTILES" );

        add( "BULLETS_AS_LASERS", page_id, to_translation( "Draw bullets as lines" ),
             to_translation( "If true, projectiles are drawn as a line of images along their whole flight path, and the animation lasts only one frame." ),
             true
           );

        get_option( "BULLETS_AS_LASERS" ).setPrerequisite( "ANIMATION_PROJECTILES" );

        add( "ANIMATION_SCT", page_id, to_translation( "SCT animation" ),
             to_translation( "If true, will display scrolling combat text animations." ),
             true
           );

        get_option( "ANIMATION_SCT" ).setPrerequisite( "ANIMATIONS" );

        add( "ANIMATION_SCT_USE_FONT", page_id, to_translation( "SCT with Unicode font" ),
             to_translation( "If true, will display scrolling combat text with Unicode font." ),
             true
           );

        get_option( "ANIMATION_SCT_USE_FONT" ).setPrerequisite( "ANIMATION_SCT" );

        add( "ANIMATION_DELAY", page_id, to_translation( "Animation delay" ),
             to_translation( "The amount of time to pause between animation frames in ms." ),
             0, 100, 10
           );

        get_option( "ANIMATION_DELAY" ).setPrerequisite( "ANIMATIONS" );

        add( "CREATURE_MOVE_ANIM", page_id, to_translation( "Creature movement animation" ),
             to_translation( "If true, creatures (including you) visually glide from tile to tile when they move, instead of snapping instantly." ),
             false, COPT_CURSES_HIDE
           );

        get_option( "CREATURE_MOVE_ANIM" ).setPrerequisite( "ANIMATIONS" );

        add( "PLAYER_MOVE_ANIM", page_id, to_translation( "Player movement animation" ),
             to_translation( "If true, your own movement glide plays.  Turn this off to keep other creatures' movement animation while leaving yourself unanimated." ),
             true, COPT_CURSES_HIDE
           );

        get_option( "PLAYER_MOVE_ANIM" ).setPrerequisite( "ANIMATIONS" );

        add( "PLAYER_ATTACK_ANIM", page_id, to_translation( "Player attack animation" ),
             to_translation( "If true, your own attack lunge plays.  Turn this off to keep other creatures' attack animation while leaving yourself unanimated." ),
             true, COPT_CURSES_HIDE
           );

        get_option( "PLAYER_ATTACK_ANIM" ).setPrerequisite( "ANIMATIONS" );

        add( "PLAYER_HIT_ANIM", page_id, to_translation( "Player hit animation" ),
             to_translation( "If true, your own got-hit reaction plays.  Turn this off to keep other creatures' hit animation while leaving yourself unanimated." ),
             true, COPT_CURSES_HIDE
           );

        get_option( "PLAYER_HIT_ANIM" ).setPrerequisite( "ANIMATIONS" );

        add( "CREATURE_MOVE_ANIM_TIME", page_id, to_translation( "Creature movement animation time" ),
             to_translation( "Time in milliseconds a creature takes to glide across one tile.  Lower is faster." ),
             50, 2000, 500, COPT_CURSES_HIDE
           );

        get_option( "CREATURE_MOVE_ANIM_TIME" ).setPrerequisite( "CREATURE_MOVE_ANIM" );

        add( "CREATURE_MOVE_ANIM_CURVE", page_id, to_translation( "Creature movement animation curve" ),
        to_translation( "Interpolation used for the glide.  Smooth eases in and out; parabola adds a symmetric vertical hop; leap hovers over the origin then drops quickly onto the destination." ), {
            { "smooth", to_translation( "Smooth" ) },
            { "parabola", to_translation( "Parabola" ) },
            { "leap", to_translation( "Leap" ) }
        }, "parabola", COPT_CURSES_HIDE
           );

        get_option( "CREATURE_MOVE_ANIM_CURVE" ).setPrerequisite( "CREATURE_MOVE_ANIM" );

        add( "CREATURE_MOVE_ANIM_FPS", page_id, to_translation( "Creature animation framerate" ),
             to_translation( "Target redraw rate (frames per second) while a creature is gliding, bouncing from a hit, or lunging in an attack.  Higher is smoother but uses more CPU/GPU.  Shared by all creature animations." ),
             15, 144, 60, COPT_CURSES_HIDE
           );

        add( "CREATURE_HIT_ANIM", page_id, to_translation( "Creature hit animation" ),
             to_translation( "If true, a creature (including you) pops up and falls back down when it takes a hit." ),
             false, COPT_CURSES_HIDE
           );

        get_option( "CREATURE_HIT_ANIM" ).setPrerequisite( "ANIMATIONS" );

        add( "CREATURE_HIT_ANIM_TIME", page_id, to_translation( "Creature hit animation time" ),
             to_translation( "Time in milliseconds of the pop-and-fall bounce when a creature is hit.  Lower is faster." ),
             50, 2000, 300, COPT_CURSES_HIDE
           );

        get_option( "CREATURE_HIT_ANIM_TIME" ).setPrerequisite( "CREATURE_HIT_ANIM" );

        add( "CREATURE_HIT_ANIM_CURVE", page_id, to_translation( "Creature hit animation style" ),
        to_translation( "Bounce pops the creature straight up and drops it back down.  Knockback shoves it away from the attacker and back.  Knockback falls back to bounce when the attacker's direction is unknown (traps, fire, etc.)." ), {
            { "bounce", to_translation( "Bounce" ) },
            { "knockback", to_translation( "Knockback" ) }
        }, "bounce", COPT_CURSES_HIDE
           );

        get_option( "CREATURE_HIT_ANIM_CURVE" ).setPrerequisite( "CREATURE_HIT_ANIM" );

        add( "CREATURE_ATTACK_ANIM", page_id, to_translation( "Creature attack animation" ),
             to_translation( "If true, a creature (including you) lunges toward its target and back when it makes a melee attack." ),
             false, COPT_CURSES_HIDE
           );

        get_option( "CREATURE_ATTACK_ANIM" ).setPrerequisite( "ANIMATIONS" );

        add( "CREATURE_ATTACK_ANIM_TIME", page_id, to_translation( "Creature attack animation time" ),
             to_translation( "Time in milliseconds of the lunge-and-return when a creature makes a melee attack.  Lower is faster." ),
             50, 2000, 250, COPT_CURSES_HIDE
           );

        get_option( "CREATURE_ATTACK_ANIM_TIME" ).setPrerequisite( "CREATURE_ATTACK_ANIM" );

        add( "SCREEN_SHAKE", page_id, to_translation( "Screen shake on loud sounds" ),
             to_translation( "If true, loud nearby sounds such as explosions shake the screen." ),
             true, COPT_CURSES_HIDE
           );

        get_option( "SCREEN_SHAKE" ).setPrerequisite( "ANIMATIONS" );

        add( "SCREEN_SHAKE_THRESHOLD", page_id, to_translation( "Screen shake threshold" ),
             to_translation( "Minimum loudness heard at your position (sound volume minus distance) before the screen shakes.  Higher means only louder or closer blasts shake the view." ),
             0, 200, 30, COPT_CURSES_HIDE
           );

        get_option( "SCREEN_SHAKE_THRESHOLD" ).setPrerequisite( "SCREEN_SHAKE" );

        add( "SCREEN_SHAKE_INTENSITY", page_id, to_translation( "Screen shake intensity" ),
             to_translation( "Scales how far the screen shakes, as a percentage.  0 disables the shake while leaving it enabled." ),
             0, 200, 100, COPT_CURSES_HIDE, "%i%%"
           );

        get_option( "SCREEN_SHAKE_INTENSITY" ).setPrerequisite( "SCREEN_SHAKE" );

        add( "BLINK_SPEED", page_id, to_translation( "Blinking effects speed" ),
             to_translation( "The speed of every blinking effects in ms." ),
             100, 5000, 300
           );

        add( "FORCE_REDRAW", page_id, to_translation( "Force redraw" ),
             to_translation( "If true, forces the game to redraw at least once per turn." ),
             true
           );
    } );

    add_empty_line();

    add_option_group( "graphics", Group( "ascii_opts", to_translation( "ASCII graphic options" ),
                                         to_translation( "Options regarding ASCII graphic." ) ),
    [&]( const std::string & page_id ) {
        add( "ENABLE_ASCII_ART", page_id,
             to_translation( "Enable ASCII art in item/monster descriptions" ),
             to_translation( "If true, item and monster description will show a picture of the object in ASCII art when available." ),
             true
           );

        add( "ENABLE_ASCII_TITLE", page_id,
             to_translation( "Enable ASCII art on the title screen" ),
             to_translation( "If true, shows an ASCII graphic on the title screen.  If false, shows a text-only title screen." ),
             true
           );

        add( "SEASONAL_TITLE", page_id, to_translation( "Use seasonal title screen" ),
             to_translation( "If true, the title screen will use the art appropriate for the season." ),
             true
           );

        get_option( "SEASONAL_TITLE" ).setPrerequisite( "ENABLE_ASCII_TITLE" );

        add( "ALT_TITLE", page_id, to_translation( "Alternative title screen frequency" ),
             to_translation( "Set the probability of the alternate title screen appearing." ), 0, 100, 10
           );

        get_option( "ALT_TITLE" ).setPrerequisite( "ENABLE_ASCII_TITLE" );
    } );

    add_empty_line();

    add_option_group( "graphics", Group( "term_opts", to_translation( "Terminal display options" ),
                                         to_translation( "Options regarding terminal display." ) ),
    [&]( const std::string & page_id ) {
#if defined(__ANDROID__)
        add( "ANDROID_TERMINAL_SIZE", page_id, to_translation( "Terminal size" ),
             to_translation( "Automatically match the terminal layout to the usable Android screen area.  Manual uses Terminal width and Terminal height instead." ),
        {
            { "auto", to_translation( "Automatic" ) },
            { "manual", to_translation( "Manual" ) }
        }, "auto"
           );
#endif
        add( "TERMINAL_X", page_id, to_translation( "Terminal width" ),
             to_translation( "Set the size of the terminal along the X axis." ),
             80, 960, 80, COPT_POSIX_CURSES_HIDE
           );

        add( "TERMINAL_Y", page_id, to_translation( "Terminal height" ),
             to_translation( "Set the size of the terminal along the Y axis." ),
             24, 270, 24, COPT_POSIX_CURSES_HIDE
           );
#if defined(__ANDROID__)
        get_option( "TERMINAL_X" ).setPrerequisite( "ANDROID_TERMINAL_SIZE", "manual" );
        get_option( "TERMINAL_Y" ).setPrerequisite( "ANDROID_TERMINAL_SIZE", "manual" );
#endif
    } );

    add_empty_line();

#if defined(TILES)
    add_option_group( "graphics", Group( "font_params", to_translation( "Font settings" ),
                                         to_translation( "Font display settings.  To change font type or source file, edit fonts.json in config directory." ) ),
    [&]( const std::string & page_id ) {
        add( "FONT_BLENDING", page_id, to_translation( "Font blending" ),
             to_translation( "If true, vector fonts may look better." ),
             false, COPT_CURSES_HIDE
           );

        add( "FONT_WIDTH", page_id, to_translation( "Font width" ),
             to_translation( "Set the font width.  Requires restart." ),
             6, 100, 8, COPT_CURSES_HIDE
           );

        add( "FONT_HEIGHT", page_id, to_translation( "Font height" ),
             to_translation( "Set the font height.  Requires restart." ),
             8, 100, 16, COPT_CURSES_HIDE
           );

        add( "FONT_SIZE", page_id, to_translation( "Font size" ),
             to_translation( "Set the font size.  Requires restart." ),
             8, 100, 16, COPT_CURSES_HIDE
           );

        add( "MAP_FONT_WIDTH", page_id, to_translation( "Map font width" ),
             to_translation( "Set the map font width.  Requires restart." ),
             6, 100, 16, COPT_CURSES_HIDE
           );

        add( "MAP_FONT_HEIGHT", page_id, to_translation( "Map font height" ),
             to_translation( "Set the map font height.  Requires restart." ),
             8, 100, 16, COPT_CURSES_HIDE
           );

        add( "MAP_FONT_SIZE", page_id, to_translation( "Map font size" ),
             to_translation( "Set the map font size.  Requires restart." ),
             8, 100, 16, COPT_CURSES_HIDE
           );

        add( "OVERMAP_FONT_WIDTH", page_id, to_translation( "Overmap font width" ),
             to_translation( "Set the overmap font width.  Requires restart." ),
             6, 100, 16, COPT_CURSES_HIDE
           );

        add( "OVERMAP_FONT_HEIGHT", page_id, to_translation( "Overmap font height" ),
             to_translation( "Set the overmap font height.  Requires restart." ),
             8, 100, 16, COPT_CURSES_HIDE
           );

        add( "OVERMAP_FONT_SIZE", page_id, to_translation( "Overmap font size" ),
             to_translation( "Set the overmap font size.  Requires restart." ),
             8, 100, 16, COPT_CURSES_HIDE
           );

        add( "USE_DRAW_ASCII_LINES_ROUTINE", page_id, to_translation( "SDL ASCII lines" ),
             to_translation( "If true, use SDL ASCII line drawing routine instead of Unicode Line Drawing characters.  Use this option when your selected font doesn't contain necessary glyphs." ),
             true, COPT_CURSES_HIDE
           );

        const std::string lang = SystemLocale::Language( this ).value_or( "" );
        add( "IMGUI_LOAD_CHINESE", page_id, to_translation( "Chinese glyph ranges in ImGui" ),
             to_translation( "If true, ImGui will add glyphs of full Chinese, include zh_CN, zh_TW, ja. Use this option when your need all Chinese glyphs.  Requires restart." ),
             ( lang == "zh_CN" || lang == "zh_TW" || lang == "ja" ), COPT_CURSES_HIDE
           );
    } );
#endif // TILES

    add_empty_line();

    add_option_group( "graphics", Group( "tileset_opts", to_translation( "Tileset options" ),
                                         to_translation( "Options regarding tileset." ) ),
    [&]( const std::string & page_id ) {
        add( "USE_TILES", page_id, to_translation( "Use tiles" ),
             to_translation( "If true, replaces some TTF rendered text with tiles." ),
             true, COPT_CURSES_HIDE
           );

        add( "TILES", page_id, to_translation( "Choose tileset" ),
             to_translation( "Choose the tileset you want to use." ),
             build_tilesets_list(), "UltimateCataclysm", COPT_CURSES_HIDE
           ); // populate the options dynamically

        add( "USE_DISTANT_TILES", page_id, to_translation( "Use separate tileset for far" ),
             to_translation( "If true, when very zoomed out you will use a separate tileset." ),
             false, COPT_CURSES_HIDE
           );

        add( "DISTANT_TILES", page_id, to_translation( "Choose distant tileset" ),
             to_translation( "Choose the tileset you want to use for far zoom." ),
             build_tilesets_list(), "UltimateCataclysm", COPT_CURSES_HIDE
           ); // populate the options dynamically

        add( "CREATURE_OVERLAY_ICONS", page_id, to_translation( "Show overlay icons over creatures" ),
             to_translation( "If true, show overlay icons over creatures such as effects, move mode and whether creatures can see the player." ),
             true, COPT_CURSES_HIDE
           );

        add( "VEHICLE_EDIT_TILES", page_id, to_translation( "Graphical vehicle display" ),
             to_translation( "If true, the vehicle interaction screen displays the vehicle layout using graphical tiles instead of ASCII symbols." ),
             true, COPT_CURSES_HIDE
           );

        add( "VEHICLE_PART_COLOR", page_id, to_translation( "Vehicle part colors" ),
             to_translation( "If true, vehicle parts are drawn tinted with their assigned or painted colors." ),
             true, COPT_CURSES_HIDE
           );

        add( "USE_CHARACTER_PREVIEW", page_id, to_translation( "Character creation preview" ),
             to_translation( "If true, the character creation screen shows a graphical preview of your character's appearance, including mutations." ),
             true, COPT_CURSES_HIDE
           );

        add( "RENDER3D_EXPERIMENTAL", page_id, to_translation( "Experimental 3D renderer" ),
             to_translation( "If true, renders the map with an experimental 3D backend instead of the 2D tileset.  Requires the GPU renderer and a restart; falls back to 2D tiles when unavailable." ),
             false, COPT_CURSES_HIDE
           );

        add( "SWAP_ZOOM", page_id, to_translation( "Zoom Threshold" ),
             to_translation( "Choose when you should swap tileset (lower is more zoomed out)." ),
             1, 4, 2, COPT_CURSES_HIDE
           ); // populate the options dynamically

        get_option( "TILES" ).setPrerequisite( "USE_TILES" );
        get_option( "USE_DISTANT_TILES" ).setPrerequisite( "USE_TILES" );
        get_option( "DISTANT_TILES" ).setPrerequisite( "USE_DISTANT_TILES" );
        get_option( "SWAP_ZOOM" ).setPrerequisite( "USE_DISTANT_TILES" );
        get_option( "CREATURE_OVERLAY_ICONS" ).setPrerequisite( "USE_TILES" );
        get_option( "VEHICLE_EDIT_TILES" ).setPrerequisite( "USE_TILES" );
        get_option( "VEHICLE_PART_COLOR" ).setPrerequisite( "USE_TILES" );
        get_option( "USE_CHARACTER_PREVIEW" ).setPrerequisite( "USE_TILES" );
        get_option( "RENDER3D_EXPERIMENTAL" ).setPrerequisite( "USE_TILES" );

        add( "USE_OVERMAP_TILES", page_id, to_translation( "Use tiles to display overmap" ),
             to_translation( "If true, replaces some TTF-rendered text with tiles for overmap display." ),
             true, COPT_CURSES_HIDE
           );

        get_option( "USE_OVERMAP_TILES" ).setPrerequisite( "USE_TILES" );

        std::vector<options_manager::id_and_option> om_tilesets = build_tilesets_list();
        // filter out iso tilesets from overmap tilesets
        om_tilesets.erase( std::remove_if( om_tilesets.begin(), om_tilesets.end(), []( const auto & it ) {
            static const std::string iso_suffix = "_iso";
            const std::string &id = it.first;
            return id.size() >= iso_suffix.size() &&
                   id.compare( id.size() - iso_suffix.size(), iso_suffix.size(), iso_suffix ) == 0;
        } ), om_tilesets.end() );

        add( "OVERMAP_TILES", page_id, to_translation( "Choose overmap tileset" ),
             to_translation( "Choose the overmap tileset you want to use." ),
             om_tilesets, "Larwick Overmap", COPT_CURSES_HIDE
           ); // populate the options dynamically

        get_option( "OVERMAP_TILES" ).setPrerequisite( "USE_OVERMAP_TILES" );
    } );

    add_empty_line();

    add_option_group( "graphics", Group( "color_ovl_opts", to_translation( "Color overlay options" ),
                                         to_translation( "Options regarding color overlay." ) ),
    [&]( const std::string & page_id ) {
        add( "NV_GREEN_TOGGLE", page_id, to_translation( "Night vision color overlay" ),
             to_translation( "If true, toggle the color overlay from night vision goggles and other similar tools." ),
             true, COPT_CURSES_HIDE
           );

        add( "COLORED_LIGHTING", page_id, to_translation( "Colored lighting" ),
             to_translation( "Tint map tiles with the color of light sources.  If disabled, lights still illuminate the same area, but do not recolor it.  Applies to Classic, Smooth and Smooth filtered lighting." ),
             true, COPT_CURSES_HIDE );

        add( "LIGHTING_MODE", page_id, to_translation( "Lighting" ),
        to_translation( "How the map shows light levels.  Classic: lit or shadowed tiles.  Smooth: more shades of light per tile.  Smooth filtered: shades blend across tiles.  The smooth modes need the GPU renderer.  Without it the map uses Classic." ), {
            { "classic", to_translation( "Classic" ) },
            { "smooth", to_translation( "Smooth" ) },
            { "smooth_filtered", to_translation( "Smooth filtered" ) },
        }, "smooth", COPT_CURSES_HIDE
           );

        add( "MEMORY_MAP_MODE", page_id, to_translation( "Memory map overlay preset" ),
        to_translation( "Specify the overlay in which the memory map is drawn.  For the custom overlay, define RGB values for dark and bright colors as well as gamma." ), {
            { "color_pixel_darken", to_translation( "Darkened" ) },
            { "color_pixel_sepia_light", to_translation( "Sepia" ) },
            { "color_pixel_sepia_dark", to_translation( "Sepia Dark" ) },
            { "color_pixel_blue_dark", to_translation( "Blue Dark" ) },
            { "color_pixel_custom", to_translation( "Custom" ) },
        }, "color_pixel_sepia_light", COPT_CURSES_HIDE
           );

        add( "LIGHTING_MEMORY_BLEND", page_id, to_translation( "Blend light into memory" ),
             to_translation( "If true, Smooth filtered lighting fades the edge of sight into the memory map overlay, and remembered tiles next to it blend back toward what you see.  If false, the edge of sight fades into darkness." ),
             true, COPT_CURSES_HIDE
           );

        get_option( "LIGHTING_MEMORY_BLEND" ).setPrerequisite( "LIGHTING_MODE", "smooth_filtered" );

        add( "MEMORY_RGB_DARK_RED", page_id, to_translation( "Custom dark color RGB overlay - RED" ),
             to_translation( "Specify RGB value for color RED for dark color overlay." ),
             0, 255, 39, COPT_CURSES_HIDE );

        get_option( "MEMORY_RGB_DARK_RED" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );

        add( "MEMORY_RGB_DARK_GREEN", page_id,
             to_translation( "Custom dark color RGB overlay - GREEN" ),
             to_translation( "Specify RGB value for color GREEN for dark color overlay." ),
             0, 255, 23, COPT_CURSES_HIDE );

        get_option( "MEMORY_RGB_DARK_GREEN" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );

        add( "MEMORY_RGB_DARK_BLUE", page_id, to_translation( "Custom dark color RGB overlay - BLUE" ),
             to_translation( "Specify RGB value for color BLUE for dark color overlay." ),
             0, 255, 19, COPT_CURSES_HIDE );

        get_option( "MEMORY_RGB_DARK_BLUE" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );

        add( "MEMORY_RGB_BRIGHT_RED", page_id,
             to_translation( "Custom bright color RGB overlay - RED" ),
             to_translation( "Specify RGB value for color RED for bright color overlay." ),
             0, 255, 241, COPT_CURSES_HIDE );

        get_option( "MEMORY_RGB_BRIGHT_RED" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );

        add( "MEMORY_RGB_BRIGHT_GREEN", page_id,
             to_translation( "Custom bright color RGB overlay - GREEN" ),
             to_translation( "Specify RGB value for color GREEN for bright color overlay." ),
             0, 255, 220, COPT_CURSES_HIDE );

        get_option( "MEMORY_RGB_BRIGHT_GREEN" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );

        add( "MEMORY_RGB_BRIGHT_BLUE", page_id,
             to_translation( "Custom bright color RGB overlay - BLUE" ),
             to_translation( "Specify RGB value for color BLUE for bright color overlay." ),
             0, 255, 163, COPT_CURSES_HIDE );

        get_option( "MEMORY_RGB_BRIGHT_BLUE" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );

        add( "MEMORY_GAMMA", page_id, to_translation( "Custom gamma for overlay" ),
             to_translation( "Specify gamma value for overlay." ),
             1.0f, 3.0f, 1.6f, 0.1f, COPT_CURSES_HIDE );

        get_option( "MEMORY_GAMMA" ).setPrerequisite( "MEMORY_MAP_MODE", "color_pixel_custom" );
    } );
    add_empty_line();

    add_option_group( "graphics", Group( "pix_minimap_opts", to_translation( "Pixel minimap options" ),
                                         to_translation( "Options regarding pixel minimap." ) ),
    [&]( const std::string & page_id ) {
        add( "PIXEL_MINIMAP", page_id, to_translation( "Pixel minimap" ),
             to_translation( "If true, shows the pixel-detail minimap in game after the save is loaded.  Use the 'Toggle Pixel Minimap' action key to change its visibility during gameplay." ),
             true, COPT_CURSES_HIDE
           );

        add( "PIXEL_MINIMAP_MODE", page_id, to_translation( "Pixel minimap drawing mode" ),
        to_translation( "Specified the mode in which the minimap drawn." ), {
            { "solid", to_translation( "Solid" ) },
            { "squares", to_translation( "Squares" ) },
            { "dots", to_translation( "Dots" ) }
        }, "dots", COPT_CURSES_HIDE
           );

        get_option( "PIXEL_MINIMAP_MODE" ).setPrerequisite( "PIXEL_MINIMAP" );

        add( "PIXEL_MINIMAP_BRIGHTNESS", page_id, to_translation( "Pixel minimap brightness" ),
             to_translation( "Overall brightness of pixel-detail minimap." ),
             10, 300, 100, COPT_CURSES_HIDE
           );

        get_option( "PIXEL_MINIMAP_BRIGHTNESS" ).setPrerequisite( "PIXEL_MINIMAP" );

        add( "PIXEL_MINIMAP_HEIGHT", page_id, to_translation( "Pixel minimap height" ),
             to_translation( "Height of pixel-detail minimap, measured in terminal rows.  Set to 0 for default spacing." ),
             0, 100, 0, COPT_CURSES_HIDE
           );

        get_option( "PIXEL_MINIMAP_HEIGHT" ).setPrerequisite( "PIXEL_MINIMAP" );

        add( "PIXEL_MINIMAP_SCALE_TO_FIT", page_id, to_translation( "Scale pixel minimap" ),
             to_translation( "If true, scale pixel minimap to fit its surroundings.  May produce crappy results, especially in modes other than \"Solid\"." ),
             false, COPT_CURSES_HIDE
           );

        get_option( "PIXEL_MINIMAP_SCALE_TO_FIT" ).setPrerequisite( "PIXEL_MINIMAP" );

        add( "PIXEL_MINIMAP_RATIO", page_id, to_translation( "Maintain pixel minimap aspect ratio" ),
             to_translation( "If true, preserves the square shape of tiles shown on the pixel minimap." ),
             true, COPT_CURSES_HIDE
           );

        get_option( "PIXEL_MINIMAP_RATIO" ).setPrerequisite( "PIXEL_MINIMAP" );

        add( "PIXEL_MINIMAP_BEACON_SIZE", page_id,
             to_translation( "Creature beacon size" ),
             to_translation( "Controls how big the creature beacons are.  Value is in minimap tiles." ),
             1, 4, 2, COPT_CURSES_HIDE
           );

        get_option( "PIXEL_MINIMAP_BEACON_SIZE" ).setPrerequisite( "PIXEL_MINIMAP" );

        add( "PIXEL_MINIMAP_BLINK", page_id, to_translation( "Hostile creature beacon blink speed" ),
             to_translation( "Controls how fast the hostile creature beacons blink on the pixel minimap.  Value is multiplied by 200ms.  0 = disabled." ),
             0, 50, 5, COPT_CURSES_HIDE
           );

        get_option( "PIXEL_MINIMAP_BLINK" ).setPrerequisite( "PIXEL_MINIMAP" );

        add( "PIXEL_MINIMAP_BG", page_id, to_translation( "Background color" ),
             to_translation( "What color the minimap background should be.  Either based on color theme or (0,0,0) black." ),
        {
            { "theme", to_translation( "Theme" ) },
            { "black", to_translation( "Black" ) }
        }, "black", COPT_CURSES_HIDE
           );

        get_option( "PIXEL_MINIMAP_BLINK" ).setPrerequisite( "PIXEL_MINIMAP" );
    } );

    add_empty_line();

    add_option_group( "graphics", Group( "graph_display_opts",
                                         to_translation( "Graphical display options" ),
                                         to_translation( "Options regarding graphical display." ) ),
    [&]( const std::string & page_id ) {
#if defined(TILES)
        std::vector<options_manager::id_and_option> display_list = cata_tiles::build_display_list();
        add( "DISPLAY", page_id, to_translation( "Display" ),
             to_translation( "Sets which video display will be used to show the game.  Requires restart." ),
             display_list,
             display_list.front().first, COPT_CURSES_HIDE );
#endif

#if !defined(__ANDROID__) || !defined(__EMSCRIPTEN__) // Android and Emscripten are always fullscreen
        add( "FULLSCREEN", page_id, to_translation( "Fullscreen" ),
             to_translation( "Starts Cataclysm in one of the fullscreen modes.  Requires restart." ),
        { { "no", to_translation( "No" ) }, { "maximized", to_translation( "Maximized" ) }, { "fullscreen", to_translation( "Fullscreen" ) }, { "windowedbl", to_translation( "Windowed borderless" ) } },
        // Borderless window is bad for debugging in Visual Studio
#if defined(_MSC_VER)
        "maximized", COPT_CURSES_HIDE
#else
        "windowedbl", COPT_CURSES_HIDE
#endif
           );
#endif

#if !defined(__ANDROID__)
#   if !defined(TILES)
        // No renderer selection in non-TILES mode
        add( "RENDERER", page_id, to_translation( "Renderer" ),
        to_translation( "Set which renderer to use.  Requires restart." ), { { "software", to_translation( "software" ) } },
        "software", COPT_CURSES_HIDE );
#   else
        std::vector<options_manager::id_and_option> renderer_list = cata_tiles::build_renderer_list();
        std::string default_renderer = renderer_list.front().first;
#   if defined(_WIN32)
        for( const id_and_option &renderer : renderer_list ) {
            if( renderer.first == "direct3d11" ) {
                default_renderer = renderer.first;
                break;
            }
        }
#   endif
        // SDL3 drives renderer selection through SDL_HINT_RENDER_DRIVER; the
        // saved RENDERER value is ignored at startup but the option ID is
        // retained so configs from existing worlds still parse.
        const options_manager::copt_hide_t renderer_hide = COPT_ALWAYS_HIDE;
        add( "RENDERER", page_id, to_translation( "Renderer" ),
             to_translation( "Set which renderer to use.  Requires restart." ), renderer_list,
             default_renderer, renderer_hide );
#   endif

#else
        add( "SOFTWARE_RENDERING", page_id, to_translation( "Software rendering" ),
             to_translation( "Use software renderer instead of graphics card acceleration.  Requires restart." ),
             // take default setting from pre-game settings screen - important as both software + hardware rendering have issues with specific devices
             android_get_default_setting( "Software rendering", false ),
             COPT_CURSES_HIDE
           );
#endif

#if defined(SDL_HINT_RENDER_BATCHING)
        add( "RENDER_BATCHING", page_id, to_translation( "Allow render batching" ),
             to_translation( "If true, use render batching for 2D render API to make it more efficient.  Requires restart." ),
             true, COPT_CURSES_HIDE
           );
#endif
        // FRAMEBUFFER_ACCEL only meaningful for the SDL2 software renderer
        // path; under SDL3 the renderer is hidden and software fallback is
        // automatic, so the option is hidden too.
        const options_manager::copt_hide_t framebuffer_accel_hide = COPT_ALWAYS_HIDE;
        add( "FRAMEBUFFER_ACCEL", page_id, to_translation( "Software framebuffer acceleration" ),
             to_translation( "If true, use hardware acceleration for the framebuffer when using software rendering.  Requires restart." ),
             false, framebuffer_accel_hide
           );

#if defined(__ANDROID__)
        get_option( "FRAMEBUFFER_ACCEL" ).setPrerequisite( "SOFTWARE_RENDERING" );
#endif

        // Color-modulated textures are an SDL2-era speed-up that replaces
        // RenderFillRect with a stretched 1x1 texture. Under SDL3 the renderer
        // batches fills efficiently and the texture path blends differently, so
        // the saved value is ignored at startup and the option is hidden; the ID
        // is retained so existing configs still parse.
        const options_manager::copt_hide_t color_modulated_hide = COPT_ALWAYS_HIDE;
        add( "USE_COLOR_MODULATED_TEXTURES", page_id, to_translation( "Use color modulated textures" ),
             to_translation( "If true, tries to use color modulated textures to speed-up ASCII drawing.  Requires restart." ),
             false, color_modulated_hide
           );

        add( "SCALING_MODE", page_id, to_translation( "Scaling mode" ),
             to_translation( "Sets the scaling mode, 'none' (default) displays at the game's native resolution, 'nearest' uses low-quality but fast scaling, and 'linear' provides high-quality scaling." ),
             //~ Do not scale the game image to the window size.
        {   { "none", to_translation( "No scaling" ) },
            //~ An algorithm for image scaling.
            { "nearest", to_translation( "Nearest neighbor" ) },
            //~ An algorithm for image scaling.
            { "linear", to_translation( "Linear filtering" ) }
        },
        "none", COPT_CURSES_HIDE );

#if !defined(__ANDROID__)
        add( "SCALING_FACTOR", page_id, to_translation( "Scaling factor" ),
        to_translation( "Factor by which to scale the display.  Requires restart." ), {
            { "1", to_translation( "1x" )},
            { "2", to_translation( "2x" )},
            { "4", to_translation( "4x" )}
        },
        "1", COPT_CURSES_HIDE );
#endif
    } );

}

void options_manager::add_options_android()
{
#if defined(__ANDROID__)
    const auto add_empty_line = [&]() {
        this->add_empty_line( "android" );
    };

    add( "ANDROID_QUICKSAVE", "android", to_translation( "Quicksave on app lose focus" ),
         to_translation( "If true, quicksave whenever the app loses focus (screen locked, app moved into background etc.)  WARNING: Experimental.  This may result in corrupt save games." ),
         false
       );

    add_empty_line();

    add_option_group( "android", Group( "android_display_opts",
                                        to_translation( "Android display options" ),
                                        to_translation( "Options regarding Android system bars and display insets." ) ),
    [&]( const std::string & page_id ) {
        add( "ANDROID_SYSTEM_UI_MODE", page_id, to_translation( "Android system bars" ),
             to_translation( "Controls whether Android status and navigation bars are visible and whether the game may draw behind them.  This does not control Back button handling." ),
        {
            { "system_bars", to_translation( "Show system bars" ) },
            { "fullscreen", to_translation( "Fullscreen" ) },
            { "edge_to_edge", to_translation( "Edge-to-edge fullscreen" ) }
        },
        android_get_default_string_setting( "Android system UI mode", "system_bars" )
           );

        add( "ANDROID_RENDER_SAFE_AREA", page_id, to_translation( "Confine display to safe area" ),
             to_translation( "If true, keep the game within the screen's safe area so it does not draw under the camera cutout or other unsafe edges.  If false, the game fills the entire screen.  This does not show or hide Android system bars." ),
             true
           );
    } );

    add_empty_line();

    add_option_group( "android", Group( "android_keyboard_opts",
                                        to_translation( "Android keyboard options" ),
                                        to_translation( "Options regarding Android keyboard." ) ),
    [&]( const std::string & page_id ) {
        add( "ANDROID_TRAP_BACK_BUTTON", page_id, to_translation( "Trap Back button" ),
             to_translation( "If true, the back button will NOT back out of the app and will be passed to the application as SDL_SCANCODE_AC_BACK.  Requires restart." ),
             // take default setting from pre-game settings screen - important as there are issues with Back button on Android 9 with specific devices
             android_get_default_setting( "Trap Back button", true )
           );

        add( "ANDROID_NATIVE_UI", page_id, to_translation( "Use native Android UI menus" ),
             to_translation( "If true, native Android dialogs are used for some in-game menus, "
                             "such as popup messages and yes/no dialogs." ),
             android_get_default_setting( "Native Android UI", true )
           );

        add( "ANDROID_AUTO_KEYBOARD", page_id, to_translation( "Auto-manage virtual keyboard" ),
             to_translation( "If true, automatically show/hide the virtual keyboard when necessary based on context.  If false, virtual keyboard must be toggled manually." ),
             true
           );

        add( "ANDROID_KEYBOARD_SCREEN_SCALE", page_id,
             to_translation( "Virtual keyboard screen scale" ),
             to_translation( "If true, when the virtual keyboard is visible, scale the screen to prevent overlapping.  Useful for text entry so you can see what you're typing." ),
             true
           );
    } );

    add_empty_line();

    add( "ANDROID_VIBRATION", "android", to_translation( "Vibration duration" ),
         to_translation( "If non-zero, vibrate the device for this long on input, in milliseconds.  Ignored if hardware keyboard connected." ),
         0, 200, 10
       );

    add_empty_line();

    add_option_group( "android", Group( "joystick_android_opts",
                                        to_translation( "Android joystick options" ),
                                        to_translation( "Options regarding Android joystick." ) ),
    [&]( const std::string & page_id ) {
        add( "ANDROID_SHOW_VIRTUAL_JOYSTICK", page_id, to_translation( "Show virtual joystick" ),
             to_translation( "If true, show the virtual joystick when touching and holding the screen.  Gives a visual indicator of deadzone and stick deflection." ),
             true
           );

        add( "ANDROID_VIRTUAL_JOYSTICK_OPACITY", page_id, to_translation( "Virtual joystick opacity" ),
             to_translation( "The opacity of the on-screen virtual joystick, as a percentage." ),
             0, 100, 20
           );

        add( "ANDROID_DEADZONE_RANGE", page_id, to_translation( "Virtual joystick deadzone size" ),
             to_translation( "While using the virtual joystick, deflecting the stick beyond this distance will trigger directional input.  Specified as a percentage of longest screen edge." ),
             0.01f, 0.2f, 0.03f, 0.001f, COPT_NO_HIDE, "%.3f"
           );

        add( "ANDROID_REPEAT_DELAY_RANGE", page_id, to_translation( "Virtual joystick size" ),
             to_translation( "While using the virtual joystick, deflecting the stick by this much will repeat input at the deflected rate (see below).  Specified as a percentage of longest screen edge." ),
             0.05f, 0.5f, 0.10f, 0.001f, COPT_NO_HIDE, "%.3f"
           );

        add( "ANDROID_VIRTUAL_JOYSTICK_FOLLOW", page_id,
             to_translation( "Virtual joystick follows finger" ),
             to_translation( "If true, the virtual joystick will follow when sliding beyond its range." ),
             false
           );

        add( "ANDROID_REPEAT_DELAY_MAX", page_id,
             to_translation( "Virtual joystick repeat rate (centered)" ),
             to_translation( "When the virtual joystick is centered, how fast should input events repeat, in milliseconds." ),
             50, 1000, 500
           );

        add( "ANDROID_REPEAT_DELAY_MIN", page_id,
             to_translation( "Virtual joystick repeat rate (deflected)" ),
             to_translation( "When the virtual joystick is fully deflected, how fast should input events repeat, in milliseconds." ),
             50, 1000, 100
           );

        add( "ANDROID_SENSITIVITY_POWER", page_id,
             to_translation( "Virtual joystick repeat rate sensitivity" ),
             to_translation( "As the virtual joystick moves from centered to fully deflected, this value is an exponent that controls the blend between the two repeat rates defined above.  1.0 = linear." ),
             0.1f, 5.0f, 0.75f, 0.05f, COPT_NO_HIDE, "%.2f"
           );

        add( "ANDROID_INITIAL_DELAY", page_id, to_translation( "Input repeat delay" ),
             to_translation( "While touching the screen, wait this long before showing the virtual joystick and repeating input, in milliseconds.  Also used to determine tap/double-tap detection, flick detection and toggling quick shortcuts." ),
             150, 1000, 300
           );

        add( "ANDROID_HIDE_HOLDS", page_id, to_translation( "Virtual joystick hides shortcuts" ),
             to_translation( "If true, hides on-screen keyboard shortcuts while using the virtual joystick.  Helps keep the view uncluttered while traveling long distances and navigating menus." ),
             true
           );
    } );

    add_empty_line();

    add_option_group( "android", Group( "shortcut_android_opts",
                                        to_translation( "Android shortcut options" ),
                                        to_translation( "Options regarding Android shortcut." ) ),
    [&]( const std::string & page_id ) {
        add( "ANDROID_SHORTCUT_DEFAULTS", page_id, to_translation( "Default gameplay shortcuts" ),
             to_translation( "The default set of gameplay shortcuts to show.  Used on starting a new game and whenever all gameplay shortcuts are removed." ),
             "0mi", 30
           );

        add( "ANDROID_ACTIONMENU_AUTOADD", page_id,
             to_translation( "Add shortcuts for action menu selections" ),
             to_translation( "If true, automatically add a shortcut for actions selected via the in-game action menu." ),
             true
           );

        add( "ANDROID_INVENTORY_AUTOADD", page_id,
             to_translation( "Add shortcuts for inventory selections" ),
             to_translation( "If true, automatically add a shortcut for items selected via the inventory." ),
             true
           );
    } );

    add_empty_line();

    add_option_group( "android", Group( "gestures_android_opts",
                                        to_translation( "Android gestures options" ),
                                        to_translation( "Options regarding Android gestures." ) ),
    [&]( const std::string & page_id ) {
        if( android_ui_mode::is_new_ui_build() ) {
            add( "ANDROID_LONG_PRESS_CONTEXT", page_id,
                 to_translation( "Long press selects a map tile" ),
                 to_translation( "If true, holding one finger still during gameplay opens precise tile selection instead of repeatedly sending the tap key." ),
                 true
               );

            add( "ANDROID_CONTEXT_ZOOM", page_id, to_translation( "Tile selection zoom" ),
                 to_translation( "Temporarily enlarge map tiles to at least this scale while selecting a tile after a long press." ),
                 4, 64, 48
               );

            add( "ANDROID_CONTINUOUS_ZOOM", page_id,
                 to_translation( "Continuous pinch zoom" ),
                 to_translation( "If true, pinch gestures resize map tiles continuously instead of changing one large zoom step after release." ),
                 true
               );

            add( "ANDROID_ZOOM_MIN", page_id, to_translation( "Minimum map zoom" ),
                 to_translation( "The smallest map tile scale allowed during continuous Android pinch zoom." ),
                 4, 64, 4
               );

            add( "ANDROID_ZOOM_MAX", page_id, to_translation( "Maximum map zoom" ),
                 to_translation( "The largest map tile scale allowed during continuous Android pinch zoom." ),
                 4, 64, 64
               );
        }

        add( "ANDROID_TAP_KEY", page_id, to_translation( "Tap key (in-game)" ),
             to_translation( "The key to press when tapping during gameplay." ),
             ".", 1
           );

        add( "ANDROID_2_TAP_KEY", page_id, to_translation( "Two-finger tap key (in-game)" ),
             to_translation( "The key to press when tapping with two fingers during gameplay." ),
             "i", 1
           );

        add( "ANDROID_2_SWIPE_UP_KEY", page_id, to_translation( "Two-finger swipe up key (in-game)" ),
             to_translation( "The key to press when swiping up with two fingers during gameplay." ),
             "K", 1
           );

        add( "ANDROID_2_SWIPE_DOWN_KEY", page_id,
             to_translation( "Two-finger swipe down key (in-game)" ),
             to_translation( "The key to press when swiping down with two fingers during gameplay." ),
             "J", 1
           );

        add( "ANDROID_2_SWIPE_LEFT_KEY", page_id,
             to_translation( "Two-finger swipe left key (in-game)" ),
             to_translation( "The key to press when swiping left with two fingers during gameplay." ),
             "L", 1
           );

        add( "ANDROID_2_SWIPE_RIGHT_KEY", page_id,
             to_translation( "Two-finger swipe right key (in-game)" ),
             to_translation( "The key to press when swiping right with two fingers during gameplay." ),
             "H", 1
           );

        add( "ANDROID_PINCH_IN_KEY", page_id, to_translation( "Pinch in key (in-game)" ),
             to_translation( "The key to press when pinching in during gameplay." ),
             "Z", 1
           );

        add( "ANDROID_PINCH_OUT_KEY", page_id, to_translation( "Pinch out key (in-game)" ),
             to_translation( "The key to press when pinching out during gameplay." ),
             "z", 1
           );
    } );

    add_empty_line();

    add_option_group( "android", Group( "shortcut_android_in_game_opts",
                                        to_translation( "Android shortcut options" ),
                                        to_translation( "Options regarding in-game shortcut." ) ),
    [&]( const std::string & page_id ) {
        add( "ANDROID_SHORTCUT_AUTOADD", page_id,
             to_translation( "Auto-manage contextual gameplay shortcuts" ),
             to_translation( "If true, contextual in-game shortcuts are added and removed automatically as needed: examine, close, butcher, move up/down, control vehicle, pickup, toggle enemy + safe mode, sleep." ),
             true
           );

        add( "ANDROID_SHORTCUT_AUTOADD_FRONT", page_id,
             to_translation( "Move contextual gameplay shortcuts to front" ),
             to_translation( "If the option above is enabled, specifies whether contextual in-game shortcuts will be added to the front or back of the shortcuts list.  If true, makes them easier to reach.  If false, reduces shuffling of shortcut positions." ),
             false
           );

        add( "ANDROID_SHORTCUT_MOVE_FRONT", page_id, to_translation( "Move used shortcuts to front" ),
             to_translation( "If true, using an existing shortcut will always move it to the front of the shortcuts list.  If false, only shortcuts typed via keyboard will move to the front." ),
             false
           );

        add( "ANDROID_SHORTCUT_ZONE", page_id,
             to_translation( "Separate shortcuts for No Auto Pickup zones" ),
             to_translation( "If true, separate gameplay shortcuts will be used within No Auto Pickup zones.  Useful for keeping home base actions separate from exploring actions." ),
             true
           );

        add( "ANDROID_SHORTCUT_REMOVE_TURNS", page_id,
             to_translation( "Turns to remove unused gameplay shortcuts" ),
             to_translation( "If non-zero, unused gameplay shortcuts will be removed after this many turns (as in discrete player actions, not world calendar turns)." ),
             0, 1000, 0
           );

        add( "ANDROID_SHORTCUT_PERSISTENCE", page_id, to_translation( "Shortcuts persistence" ),
             to_translation( "If true, shortcuts are saved/restored with each save game.  If false, shortcuts reset between sessions." ),
             true
           );
    } );

    add_empty_line();

    add_option_group( "android", Group( "shortc_screen_opts",
                                        to_translation( "Shortcut screen options" ),
                                        to_translation( "Options regarding shortcut screen." ) ),
    [&]( const std::string & page_id ) {
        add( "ANDROID_SHORTCUT_POSITION", page_id, to_translation( "Shortcuts position" ),
             to_translation( "Switch between shortcuts on the left or on the right side of the screen." ),
        { { "left", to_translation( "Left" ) }, { "right", to_translation( "Right" ) } }, "left"
           );

        add( "ANDROID_SHORTCUT_SCREEN_PERCENTAGE", page_id,
             to_translation( "Shortcuts screen percentage" ),
             to_translation( "How much of the screen can shortcuts occupy, as a percentage of total screen width." ),
             10, 100, 100
           );

        add( "ANDROID_SHORTCUT_OVERLAP", page_id, to_translation( "Shortcuts overlap screen" ),
             to_translation( "If true, shortcuts will be drawn transparently overlapping the game screen.  If false, the game screen size will be reduced to fit the shortcuts below." ),
             true
           );

        add( "ANDROID_SHORTCUT_OPACITY_BG", page_id, to_translation( "Shortcut opacity (background)" ),
             to_translation( "The background opacity of on-screen keyboard shortcuts, as a percentage." ),
             0, 100, 75
           );

        add( "ANDROID_SHORTCUT_OPACITY_SHADOW", page_id, to_translation( "Shortcut opacity (shadow)" ),
             to_translation( "The shadow opacity of on-screen keyboard shortcuts, as a percentage." ),
             0, 100, 100
           );

        add( "ANDROID_SHORTCUT_OPACITY_FG", page_id, to_translation( "Shortcut opacity (text)" ),
             to_translation( "The foreground opacity of on-screen keyboard shortcuts, as a percentage." ),
             0, 100, 100
           );

        add( "ANDROID_SHORTCUT_COLOR", page_id, to_translation( "Shortcut color" ),
             to_translation( "The color of on-screen keyboard shortcuts." ),
             0, 15, 15
           );

        add( "ANDROID_SHORTCUT_BORDER", page_id, to_translation( "Shortcut border" ),
             to_translation( "The border of each on-screen keyboard shortcut in pixels." ),
             0, 16, 0
           );

        add( "ANDROID_SHORTCUT_WIDTH_MIN", page_id, to_translation( "Shortcut width (min)" ),
             to_translation( "The minimum width of each on-screen keyboard shortcut in pixels.  Only relevant when lots of shortcuts are visible at once." ),
             20, 1000, 50
           );

        add( "ANDROID_SHORTCUT_WIDTH_MAX", page_id, to_translation( "Shortcut width (max)" ),
             to_translation( "The maximum width of each on-screen keyboard shortcut in pixels." ),
             50, 1000, 160
           );

        add( "ANDROID_SHORTCUT_HEIGHT", page_id, to_translation( "Shortcut height" ),
             to_translation( "The height of each on-screen keyboard shortcut in pixels." ),
             50, 1000, 130
           );
    } );

#endif
}

#if defined(TILES)
// Helper method to isolate #ifdeffed tiles code.
static void refresh_tiles( bool used_tiles_changed, bool pixel_minimap_height_changed, bool ingame )
{
    if( used_tiles_changed ) {
        // Disable UIs below to avoid accessing the tile context during loading.
        ui_adaptor dummy( ui_adaptor::disable_uis_below {} );
        //try and keep SDL calls limited to source files that deal specifically with them
        try {
            closetilecontext->reinit();
            closetilecontext->load_tileset( get_option<std::string>( "TILES" ),
                                            /*precheck=*/false, /*force=*/false,
                                            /*pump_events=*/true, /*terrain=*/false );
            //game_ui::init_ui is called when zoom is changed
            g->reset_zoom();
            g->mark_main_ui_adaptor_resize();
            closetilecontext->do_tile_loading_report();
        } catch( const std::exception &err ) {
            popup( _( "Loading the tileset failed: %s" ), err.what() );
            use_tiles = false;
            use_tiles_overmap = false;
        }
        if( use_far_tiles ) {
            try {
                if( fartilecontext->is_valid() ) {
                    fartilecontext->reinit();
                }
                fartilecontext->load_tileset( get_option<std::string>( "DISTANT_TILES" ),
                                              /*precheck=*/false, /*force=*/false,
                                              /*pump_events=*/true, /*terrain=*/false );
                //game_ui::init_ui is called when zoom is changed
                g->reset_zoom();
                g->mark_main_ui_adaptor_resize();
                fartilecontext->do_tile_loading_report();
            } catch( const std::exception &err ) {
                popup( _( "Loading the far tileset failed: %s" ), err.what() );
                use_tiles = false;
                use_tiles_overmap = false;
            }
        }
        try {
            overmap_tilecontext->reinit();
            overmap_tilecontext->load_tileset( get_option<std::string>( "OVERMAP_TILES" ),
                                               /*precheck=*/false, /*force=*/false,
                                               /*pump_events=*/true, /*terrain=*/true );
            //game_ui::init_ui is called when zoom is changed
            g->reset_zoom();
            g->mark_main_ui_adaptor_resize();
            overmap_tilecontext->do_tile_loading_report();
        } catch( const std::exception &err ) {
            popup( _( "Loading the overmap tileset failed: %s" ), err.what() );
            use_tiles = false;
            use_tiles_overmap = false;
        }
    } else if( ingame && pixel_minimap_option && pixel_minimap_height_changed ) {
        g->mark_main_ui_adaptor_resize();
    }
}
#else
static void refresh_tiles( bool, bool, bool )
{
}
#endif // TILES

static void draw_borders_external(
    const catacurses::window &w, int horizontal_level, const std::set<int> &vert_lines,
    const bool world_options_only )
{
    if( !world_options_only ) {
        draw_border( w, BORDER_COLOR, _( "Options" ) );
    }
    // intersections
    wattron( w, BORDER_COLOR );
    mvwaddch( w, point( 0, horizontal_level ), LINE_XXXO ); // |-
    mvwaddch( w, point( getmaxx( w ) - 1, horizontal_level ), LINE_XOXX ); // -|
    for( const int &x : vert_lines ) {
        mvwaddch( w, point( x + 1, getmaxy( w ) - 1 ), LINE_XXOX ); // _|_
    }
    wattroff( w, BORDER_COLOR );
    wnoutrefresh( w );
}

static void draw_borders_internal( const catacurses::window &w, std::set<int> &vert_lines )
{
    wattron( w, BORDER_COLOR );
    mvwhline( w, point::zero, LINE_OXOX, getmaxx( w ) ); // -
    for( const int &x : vert_lines ) {
        mvwaddch( w, point( x, 0 ), LINE_OXXX ); // -.-
    }
    wattroff( w, BORDER_COLOR );
    wnoutrefresh( w );
}

std::string
options_manager::PageItem::fmt_tooltip( const std::string &group_id,
                                        const options_manager::options_container &cont ) const
{
    switch( type ) {
        case ItemType::BlankLine:
            return "";
        case ItemType::GroupHeader: {
            return get_options().find_group( group_id ).tooltip_.translated();
        }
        case ItemType::Option: {
            const std::string &opt_name = data;
            const cOpt &opt = cont.find( opt_name )->second;
            std::string ret = string_format( "%s #%s",
                                             opt.getTooltip(),
                                             opt.getDefaultText() );
#if !defined(TUI)
            if( opt_name == "TERMINAL_X" ) {
                int new_window_width = 0;
                new_window_width = projected_window_width();

                ret += " -- ";
                ret += string_format(
                           n_gettext( "The window will be %d pixel wide with the selected value.",
                                      "The window will be %d pixels wide with the selected value.",
                                      new_window_width ), new_window_width );
            } else if( opt_name == "TERMINAL_Y" ) {
                int new_window_height = 0;
                new_window_height = projected_window_height();

                ret += " -- ";
                ret += string_format(
                           n_gettext( "The window will be %d pixel tall with the selected value.",
                                      "The window will be %d pixels tall with the selected value.",
                                      new_window_height ), new_window_height );
            }
#endif
            return ret;
        }
        default:
            cata_fatal( "invalid ItemType" );
    }
}

namespace
{
/** String with color */
struct string_col {
    std::string s;
    nc_color col;

    string_col() : col( c_black ) { }
    string_col( const std::string &s, nc_color col ) : s( s ), col( col ) { }
};
} // namespace

std::string options_manager::show( bool ingame, const bool world_options_only, bool with_tabs )
{
    const int iWorldOptPage = std::find_if( pages_.begin(), pages_.end(), [&]( const Page & p ) {
        return p.id_ == "world_default";
    } ) - pages_.begin();

    // temporary alias so the code below does not need to be changed
    options_container &OPTIONS = options;
    options_container &ACTIVE_WORLD_OPTIONS = world_options.has_value() ?
        *world_options.value() :
        OPTIONS;

    options_container OPTIONS_OLD = OPTIONS;
    options_container WOPTIONS_OLD = ACTIVE_WORLD_OPTIONS;
    if( world_generator->current_world == nullptr ) {
        ingame = false;
    }

    const auto show_option = [ingame]( const std::string & name ) {
        // The map mode is fixed once the world starts generating terrain.
        return !( ingame && name == "WORLD_MAP_GENERATION" ) &&
               !get_options().get_option( name ).is_hidden();
    };

    size_t sel_worldgen_tab = 1;
    std::map<size_t, inclusive_rectangle<point>> worldgen_tab_map;
    std::map<int, inclusive_rectangle<point>> opt_tab_map;
    std::map<int, inclusive_rectangle<point>> opt_line_map;
    std::set<int> vert_lines;
    vert_lines.insert( 4 );
    vert_lines.insert( 60 );

    int iCurrentPage = world_options_only ? iWorldOptPage : 0;
    int iCurrentLine = 0;
    int iStartPos = 0;

    std::unordered_map<std::string, bool> groups_state;
    groups_state.emplace( "", true ); // Non-existent group
    for( const Group &g : groups_ ) {
        // Start collapsed
        groups_state.emplace( g.id_, false );
    }

    input_context ctxt( "OPTIONS" );
    ctxt.register_cardinal();
    ctxt.register_action( "PAGE_UP", to_translation( "Fast scroll up" ) );
    ctxt.register_action( "PAGE_DOWN", to_translation( "Fast scroll down" ) );
    ctxt.register_action( "QUIT" );
    if( with_tabs || !world_options_only ) {
        ctxt.register_action( "NEXT_TAB" );
        ctxt.register_action( "PREV_TAB" );
    }
    ctxt.register_action( "CONFIRM" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    // for mouse selection
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "SCROLL_UP" );
    ctxt.register_action( "SCROLL_DOWN" );

    const int iWorldOffset = world_options_only ? 2 : 0;
    int iMinScreenWidth = 0;
    const int iTooltipHeight = 7;
    int iContentHeight = 0;
    bool recalc_startpos = false;

    catacurses::window w_options_border;
    catacurses::window w_options_tooltip;
    catacurses::window w_options_header;
    catacurses::window w_options;

    const auto init_windows = [&]( ui_adaptor & ui ) {
        recalc_startpos = true;
        if( OPTIONS.find( "TERMINAL_X" ) != OPTIONS.end() ) {
            if( OPTIONS_OLD.find( "TERMINAL_X" ) != OPTIONS_OLD.end() ) {
                OPTIONS_OLD["TERMINAL_X"] = OPTIONS["TERMINAL_X"];
            }
            if( WOPTIONS_OLD.find( "TERMINAL_X" ) != WOPTIONS_OLD.end() ) {
                WOPTIONS_OLD["TERMINAL_X"] = OPTIONS["TERMINAL_X"];
            }
        }
        if( OPTIONS.find( "TERMINAL_Y" ) != OPTIONS.end() ) {
            if( OPTIONS_OLD.find( "TERMINAL_Y" ) != OPTIONS_OLD.end() ) {
                OPTIONS_OLD["TERMINAL_Y"] = OPTIONS["TERMINAL_Y"];
            }
            if( WOPTIONS_OLD.find( "TERMINAL_Y" ) != WOPTIONS_OLD.end() ) {
                WOPTIONS_OLD["TERMINAL_Y"] = OPTIONS["TERMINAL_Y"];
            }
        }

        iMinScreenWidth = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
        const int iOffsetX = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - iMinScreenWidth ) / 2 : 0;
        iContentHeight = TERMY - 3 - iTooltipHeight - iWorldOffset;

        w_options_border  = catacurses::newwin( TERMY, iMinScreenWidth,
                                                point( iOffsetX, 0 ) );
        w_options_tooltip = catacurses::newwin( iTooltipHeight, iMinScreenWidth - 2,
                                                point( 1 + iOffsetX, 1 + iWorldOffset ) );
        w_options_header  = catacurses::newwin( 1, iMinScreenWidth - 2,
                                                point( 1 + iOffsetX, 1 + iTooltipHeight + iWorldOffset ) );
        w_options         = catacurses::newwin( iContentHeight, iMinScreenWidth - 2,
                                                point( 1 + iOffsetX, iTooltipHeight + 2 + iWorldOffset ) );

        ui.position_from_window( w_options_border );
    };

    ui_adaptor ui;
    ui.on_screen_resize( init_windows );
    init_windows( ui );
    ui.on_redraw( [&]( const ui_adaptor & ) {
        werase( w_options_header );
        werase( w_options_border );
        werase( w_options_tooltip );
        werase( w_options );

        opt_line_map.clear();
        opt_tab_map.clear();
        if( world_options_only ) {
            if( with_tabs ) {
                worldgen_tab_map = worldfactory_ui::draw_worldgen_tabs( w_options_border, sel_worldgen_tab );
            } else {
                werase( w_options_border );
                draw_border( w_options_border );
            }
        }

        draw_borders_external( w_options_border, iTooltipHeight + 1 + iWorldOffset, vert_lines,
                               world_options_only );
        draw_borders_internal( w_options_header, vert_lines );

        options_manager::options_container &cOPTIONS = ( ingame || world_options_only ) &&
            iCurrentPage == iWorldOptPage ?
            ACTIVE_WORLD_OPTIONS : OPTIONS;

        const Page &page = pages_[iCurrentPage];
        const std::vector<PageItem> &page_items = page.items_;

        // Cache visible entries
        std::vector<int> visible_items;
        visible_items.reserve( page_items.size() );
        int curr_line_visible = 0;
        const auto is_visible = [&]( int i ) -> bool {
            const PageItem &it = page_items[i];
            switch( it.type )
            {
                case ItemType::GroupHeader:
                    return true;
                case ItemType::BlankLine:
                    return groups_state[it.group];
                case ItemType::Option:
                    return groups_state[it.group]
                    && show_option( it.data );
                default:
                    cata_fatal( "invalid ItemType" );
            }
        };
        for( int i = 0; i < static_cast<int>( page_items.size() ); i++ ) {
            if( is_visible( i ) ) {
                if( i == iCurrentLine ) {
                    curr_line_visible = static_cast<int>( visible_items.size() );
                }
                visible_items.push_back( i );
            }
        }

        // Format name & value strings for given entry
        const auto fmt_name_value = [&]( const PageItem & it, bool is_selected )
        -> std::pair<string_col, string_col> {
            const char *IN_GROUP_PREFIX = ": ";
            switch( it.type )
            {
                case ItemType::BlankLine: {
                    std::string name = it.group.empty() ? "" : IN_GROUP_PREFIX;
                    return { string_col( name, c_white ), string_col() };
                }
                case ItemType::GroupHeader: {
                    bool expanded = groups_state[it.group];
                    std::string name = expanded ? "- " : "+ ";
                    name += find_group( it.group ).name_.translated();
                    return std::make_pair( string_col( name, c_white ), string_col() );
                }
                case options_manager::ItemType::Option: {
                    const cOpt &opt = cOPTIONS.find( it.data )->second;
                    const bool hasPrerequisite = opt.hasPrerequisite();
                    const bool hasPrerequisiteFulfilled = opt.checkPrerequisite();

                    std::string name_prefix = it.group.empty() ? "" : IN_GROUP_PREFIX;
                    string_col name( name_prefix + opt.getMenuText(), !hasPrerequisite ||
                                     hasPrerequisiteFulfilled ? c_white : c_light_gray );

                    nc_color cLineColor;
                    if( hasPrerequisite && !hasPrerequisiteFulfilled ) {
                        cLineColor = c_light_gray;
                    } else if( opt.getValue() == "false" || opt.getValue() == "disabled" || opt.getValue() == "off" ) {
                        cLineColor = c_light_red;
                    } else {
                        cLineColor = c_light_green;
                    }

                    string_col value( opt.getValueName(), is_selected ? hilite( cLineColor ) : cLineColor );

                    return std::make_pair( name, value );
                }
                default:
                    cata_fatal( "invalid ItemType" );
            }
        };

        // Draw separation lines
        wattron( w_options, BORDER_COLOR );
        for( const int &x : vert_lines ) {
            mvwvline( w_options, point( x, 0 ), LINE_XOXO, iContentHeight );
        }
        wattroff( w_options, BORDER_COLOR );

        if( recalc_startpos ) {
            // Update scroll position
            calcStartPos( iStartPos, curr_line_visible, iContentHeight,
                          static_cast<int>( visible_items.size() ) );
        }

        // where the column with the names starts
        const size_t name_col = 5;
        // where the column with the values starts
        const size_t value_col = 62;
        // 2 for the space between name and value column, 3 for the ">> "
        const size_t name_width = value_col - name_col - 2 - 3;
        const size_t value_width = getmaxx( w_options ) - value_col;
        //Draw options
        for( int i = iStartPos;
             i < iStartPos + ( iContentHeight > static_cast<int>( visible_items.size() ) ?
                               static_cast<int>( visible_items.size() ) : iContentHeight ); i++ ) {

            int line_pos = i - iStartPos; // Current line position in window.

            mvwprintz( w_options, point( 1, line_pos ), c_white, "%d", visible_items[i] + 1 );

            bool is_selected = visible_items[i] == iCurrentLine;
            if( is_selected ) {
                mvwprintz( w_options, point( name_col, line_pos ), c_yellow, ">>" );
            }

            const PageItem &curr_item = page_items[visible_items[i]];
            auto name_value = fmt_name_value( curr_item, is_selected );

            const std::string name = utf8_truncate( name_value.first.s, name_width );
            mvwprintz( w_options, point( name_col + 3, line_pos ), name_value.first.col, name );

            trim_and_print( w_options, point( value_col, line_pos ), value_width,
                            name_value.second.col, name_value.second.s );

            opt_line_map.emplace( visible_items[i], inclusive_rectangle<point>( point( name_col, line_pos ),
                    point( value_col + value_width - 1, line_pos ) ) );
        }

        scrollbar()
        .offset_x( 0 )
        .offset_y( iTooltipHeight + 2 + iWorldOffset )
        .content_size( static_cast<int>( visible_items.size() ) )
        .viewport_pos( iStartPos )
        .viewport_size( iContentHeight )
        .apply( w_options_border );

        wnoutrefresh( w_options_border );

        //Draw Tabs
        int tab_x = 0;
        if( !world_options_only ) {
            mvwprintz( w_options_header, point( 7, 0 ), c_white, "" );
            for( int i = 0; i < static_cast<int>( pages_.size() ); i++ ) {
                wprintz( w_options_header, c_white, "[" );
                if( ingame && i == iWorldOptPage ) {
                    wprintz( w_options_header, iCurrentPage == i ? hilite( c_light_green ) : c_light_green,
                             _( "Current world" ) );
                } else {
                    wprintz( w_options_header, iCurrentPage == i ? hilite( c_light_green ) : c_light_green,
                             "%s", pages_[i].name_ );
                }
                wprintz( w_options_header, c_white, "]" );
                wputch( w_options_header, BORDER_COLOR, LINE_OXOX );
                tab_x++;
                int tab_w = utf8_width( pages_[i].name_.translated(), true );
                opt_tab_map.emplace( i, inclusive_rectangle<point>( point( 7 + tab_x, 0 ),
                        point( 6 + tab_x + tab_w, 0 ) ) );
                tab_x += tab_w + 2;
            }
        }

        wnoutrefresh( w_options_header );

        const PageItem &curr_item = page_items[iCurrentLine];
        std::string tooltip = curr_item.fmt_tooltip( curr_item.group, cOPTIONS );
        fold_and_print( w_options_tooltip, point::zero, iMinScreenWidth - 2, c_white, tooltip );

        if( ingame && iCurrentPage == iWorldOptPage ) {
            mvwprintz( w_options_tooltip, point( 3, 5 ), c_light_red, "%s", _( "Note: " ) );
            wprintz( w_options_tooltip, c_white, "%s",
                     _( "Some of these options may produce unexpected results if changed." ) );
        }
        wnoutrefresh( w_options_tooltip );

        wnoutrefresh( w_options );
    } );

#if defined(__ANDROID__)
    std::unique_ptr<options_imgui_page> options_ui;
    if( android_ui_mode::is_new_ui_build() ) {
        options_ui = std::make_unique<options_imgui_page>();
    }
    const auto make_options_snapshot = [&]() {
        options_snapshot snapshot;
        snapshot.title = world_options_only ? _( "World options" ) : _( "Options" );
        snapshot.world_options_only = world_options_only;
        snapshot.with_tabs = with_tabs;
        snapshot.selected_tab = iCurrentPage;
#if defined(__ANDROID__)
        snapshot.has_hud_editor = !world_options_only;
#endif
        if( !world_options_only ) {
            snapshot.tabs.reserve( pages_.size() );
            for( size_t index = 0; index < pages_.size(); ++index ) {
                if( ingame && static_cast<int>( index ) == iWorldOptPage ) {
                    snapshot.tabs.emplace_back( _( "Current world" ) );
                } else {
                    snapshot.tabs.push_back( pages_[index].name_.translated() );
                }
            }
        }

        options_container &current_options = ( ingame || world_options_only ) &&
                                             iCurrentPage == iWorldOptPage ? ACTIVE_WORLD_OPTIONS : OPTIONS;
        const std::vector<PageItem> &items = pages_[iCurrentPage].items_;
        snapshot.rows.reserve( items.size() );
        for( size_t index = 0; index < items.size(); ++index ) {
            const PageItem &item = items[index];
            if( item.type == ItemType::BlankLine ) {
                continue;
            }
            option_row_snapshot row;
            row.source_index = static_cast<int>( index );
            row.tooltip = item.fmt_tooltip( item.group, current_options );
            if( item.type == ItemType::GroupHeader ) {
                row.group = true;
                row.expanded = groups_state[item.data];
                row.name = find_group( item.group ).name_.translated();
                snapshot.rows.push_back( std::move( row ) );
                continue;
            }
            if( !groups_state[item.group] ) {
                continue;
            }
            if( !show_option( item.data ) ) {
                continue;
            }
            const cOpt &option = current_options.find( item.data )->second;
            row.name = option.getMenuText();
            row.value = option.getValueName();
            row.enabled = !option.hasPrerequisite() || option.checkPrerequisite();
            snapshot.rows.push_back( std::move( row ) );
        }
        return snapshot;
    };
#endif

    while( true ) {
#if defined(__ANDROID__)
        if( options_ui ) {
            options_ui->set_snapshot( make_options_snapshot() );
        }
#endif
        ui_manager::redraw();

        recalc_startpos = false;
        std::string action;
        std::optional<int> imgui_row_target;
#if defined(__ANDROID__)
        if( options_ui ) {
            const std::optional<options_action> ui_action = options_ui->take_action();
            if( ui_action ) {
                switch( ui_action->type ) {
                    case options_action_type::select_tab:
                        iCurrentPage = clamp( ui_action->index, 0,
                                              static_cast<int>( pages_.size() ) - 1 );
                        iCurrentLine = 0;
                        iStartPos = 0;
                        recalc_startpos = true;
                        sfx::play_variant_sound( "menu_move", "default", 100 );
                        continue;
                    case options_action_type::activate_row:
                        imgui_row_target = ui_action->index;
                        action = "CONFIRM";
                        break;
                    case options_action_type::previous_value:
                        imgui_row_target = ui_action->index;
                        action = "LEFT";
                        break;
                    case options_action_type::next_value:
                        imgui_row_target = ui_action->index;
                        action = "RIGHT";
                        break;
                    case options_action_type::previous_tab:
                        action = "PREV_TAB";
                        break;
                    case options_action_type::next_tab:
                        action = "NEXT_TAB";
                        break;
                    case options_action_type::open_hud_editor:
#if defined(__ANDROID__)
                        android_native_ui::show_android_hud_manager();
#endif
                        continue;
                    case options_action_type::close:
                        action = "QUIT";
                        break;
                }
            } else {
                action = ctxt.handle_input();
            }
        } else {
            action = ctxt.handle_input();
        }
#else
        action = ctxt.handle_input();
#endif

        Page &page = pages_[iCurrentPage];
        auto &page_items = page.items_;
        if( imgui_row_target ) {
            iCurrentLine = clamp( *imgui_row_target, 0,
                                  static_cast<int>( page_items.size() ) - 1 );
        }

        options_manager::options_container &cOPTIONS = ( ingame || world_options_only ) &&
            iCurrentPage == iWorldOptPage ?
            ACTIVE_WORLD_OPTIONS : OPTIONS;

        if( world_options_only && ( action == "NEXT_TAB" || action == "PREV_TAB" || action == "QUIT" ) ) {
            return action;
        }

        const PageItem &curr_item = page_items[iCurrentLine];

        const auto on_select_option = [&]() {
            cOpt &current_opt = cOPTIONS[curr_item.data];

#if defined(LOCALIZE)
            if( current_opt.getName() == "USE_LANG" ) {
                current_opt.setValue( select_language( get_options() ) );
                return;
            }
#endif

            bool hasPrerequisite = current_opt.hasPrerequisite();
            bool hasPrerequisiteFulfilled = current_opt.checkPrerequisite();

            if( hasPrerequisite && !hasPrerequisiteFulfilled ) {
                popup( _( "Prerequisite for this option not met!\n(%s)" ),
                       get_options().get_option( current_opt.getPrerequisite() ).getMenuText() );
                return;
            }

#if defined(__ANDROID__)
            if( options_ui && current_opt.getType() == "string_input" ) {
                const std::optional<std::string> value = android_native_ui::text_input(
                        current_opt.getMenuText(), current_opt.getValue(),
                        current_opt.getMaxLength() );
                if( value ) {
                    current_opt.setValue( *value );
                }
                return;
            }
#endif

            if( action == "LEFT" ) {
                current_opt.setPrev();
            } else if( action == "RIGHT" ) {
                current_opt.setNext();
            } else if( action == "CONFIRM" ) {
                if( current_opt.getType() == "bool" || current_opt.getType() == "string_select" ||
                    current_opt.getType() == "string_input" || current_opt.getType() == "int_map" ) {
                    current_opt.setNext();
                } else {
                    const bool is_int = current_opt.getType() == "int";
                    if( is_int ) {
                        number_input_popup<int> popup( 0, current_opt.value_as<int>() );
                        popup.set_label( current_opt.getMenuText() );
                        int num = popup.query();
                        current_opt.setValue( num );
                    } else {
                        number_input_popup<float> popup( 0, current_opt.value_as<float>() );
                        popup.set_label( current_opt.getMenuText() );
                        float num = popup.query();
                        current_opt.setValue( num );
                    }
                }
            }
        };

        const auto is_selectable = [&]( int i ) -> bool {
            const PageItem &curr_item = page_items[i];
            switch( curr_item.type )
            {
                case ItemType::BlankLine:
                    return false;
                case ItemType::GroupHeader:
                    return true;
                case ItemType::Option:
                    return groups_state[curr_item.group]
                    && show_option( curr_item.data );
                default:
                    cata_fatal( "invalid ItemType" );
            }
        };

        if( action == "MOUSE_MOVE" || action == "SELECT" ) {
            bool found_opt = false;
            sel_worldgen_tab = 1;
            std::optional<point> coord = ctxt.get_coordinates_text( w_options_border );
            if( world_options_only && with_tabs && coord.has_value() ) {
                // worldgen tabs
                found_opt = run_for_point_in<size_t, point>( worldgen_tab_map, *coord,
                [&sel_worldgen_tab]( const std::pair<size_t, inclusive_rectangle<point>> &p ) {
                    sel_worldgen_tab = p.first;
                } ) > 0;
                if( found_opt && action == "SELECT" && sel_worldgen_tab != 1 ) {
                    return sel_worldgen_tab == 0 ? "PREV_TAB" : "NEXT_TAB";
                }
            }
            coord = ctxt.get_coordinates_text( w_options_header );
            if( !found_opt && coord.has_value() ) {
                // option category tabs
                bool new_val = false;
                const int psize = pages_.size();
                found_opt = run_for_point_in<int, point>( opt_tab_map, *coord,
                [&iCurrentPage, &new_val, &psize]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                    if( p.first != iCurrentPage ) {
                        new_val = true;
                        iCurrentPage = clamp<int>( p.first, 0, psize - 1 );
                    }
                } ) > 0;
                if( new_val ) {
                    iCurrentLine = 0;
                    iStartPos = 0;
                    recalc_startpos = true;
                    sfx::play_variant_sound( "menu_move", "default", 100 );
                }
            }
            coord = ctxt.get_coordinates_text( w_options );
            if( !found_opt && coord.has_value() ) {
                // option lines
                const int psize = page_items.size();
                found_opt = run_for_point_in<int, point>( opt_line_map, *coord,
                [&iCurrentLine, &psize]( const std::pair<int, inclusive_rectangle<point>> &p ) {
                    iCurrentLine = clamp<int>( p.first, 0, psize - 1 );
                } ) > 0;
                if( found_opt && action == "SELECT" ) {
                    action = "CONFIRM";
                }
            }
        }

        const int recmax = static_cast<int>( page_items.size() );
        const int scroll_rate = recmax > 20 ? 10 : 3;

        if( action == "DOWN" || action == "SCROLL_DOWN" ) {
            do {
                iCurrentLine++;
                if( iCurrentLine >= recmax ) {
                    iCurrentLine = 0;
                }
            } while( !is_selectable( iCurrentLine ) );
            recalc_startpos = true;
        } else if( action == "UP" || action == "SCROLL_UP" ) {
            do {
                iCurrentLine--;
                if( iCurrentLine < 0 ) {
                    iCurrentLine = page_items.size() - 1;
                }
            } while( !is_selectable( iCurrentLine ) );
            recalc_startpos = true;
        } else if( action == "PAGE_DOWN" ) {
            if( iCurrentLine == recmax - 1 ) {
                iCurrentLine = 0;
            } else if( iCurrentLine + scroll_rate >= recmax ) {
                iCurrentLine = recmax - 1;
            } else {
                iCurrentLine += +scroll_rate;
                while( iCurrentLine < recmax && !is_selectable( iCurrentLine ) ) {
                    iCurrentLine++;
                }
            }
            recalc_startpos = true;
        } else if( action == "PAGE_UP" ) {
            if( iCurrentLine == 0 ) {
                iCurrentLine = recmax - 1;
            } else if( iCurrentLine <= scroll_rate ) {
                iCurrentLine = 0;
            } else {
                iCurrentLine += -scroll_rate;
                while( iCurrentLine > 0 && !is_selectable( iCurrentLine ) ) {
                    iCurrentLine--;
                }
            }
            recalc_startpos = true;
        } else if( action == "NEXT_TAB" ) {
            iCurrentLine = 0;
            iStartPos = 0;
            recalc_startpos = true;
            iCurrentPage++;
            if( iCurrentPage >= static_cast<int>( pages_.size() ) ) {
                iCurrentPage = 0;
            }
            sfx::play_variant_sound( "menu_move", "default", 100 );
        } else if( action == "PREV_TAB" ) {
            iCurrentLine = 0;
            iStartPos = 0;
            recalc_startpos = true;
            iCurrentPage--;
            if( iCurrentPage < 0 ) {
                iCurrentPage = pages_.size() - 1;
            }
            sfx::play_variant_sound( "menu_move", "default", 100 );
        } else if( action == "RIGHT" || action == "LEFT" || action == "CONFIRM" ) {
            switch( curr_item.type ) {
                case ItemType::Option: {
                    if( is_selectable( iCurrentLine ) ) {
                        on_select_option();
                    }
                    break;
                }
                case ItemType::GroupHeader: {
                    bool &state = groups_state[curr_item.data];
                    state = !state;
                    recalc_startpos = true;
                    break;
                }
                case ItemType::BlankLine: {
                    // Should never happen
                    break;
                }
                default:
                    cata_fatal( "invalid ItemType" );
            }
        } else if( action == "QUIT" ) {
            break;
        }
    }

    //Look for changes
    bool options_changed = false;
    bool world_options_changed = false;
    bool lang_changed = false;
    bool used_tiles_changed = false;
    bool pixel_minimap_changed = false;
    bool terminal_size_changed = false;

    for( auto &iter : OPTIONS_OLD ) {
        if( iter.second != OPTIONS[iter.first] ) {
            options_changed = true;

            if( iter.second.getPage() == "world_default" ) {
                world_options_changed = true;
            }

            if( iter.first == "PIXEL_MINIMAP_HEIGHT"
                || iter.first == "PIXEL_MINIMAP_RATIO"
                || iter.first == "PIXEL_MINIMAP_MODE"
                || iter.first == "PIXEL_MINIMAP_SCALE_TO_FIT" ) {
                pixel_minimap_changed = true;

            } else if( iter.first == "TILES" || iter.first == "USE_TILES" || iter.first == "DISTANT_TILES" ||
                       iter.first == "USE_DISTANT_TILES" || iter.first == "OVERMAP_TILES" ) {
                used_tiles_changed = true;

            } else if( iter.first == "USE_LANG" ) {
                lang_changed = true;

            } else if( iter.first == "TERMINAL_X" || iter.first == "TERMINAL_Y" ||
                       iter.first == "ANDROID_TERMINAL_SIZE" ||
                       iter.first == "ANDROID_RENDER_SAFE_AREA" ||
                       iter.first == "ANDROID_SHORTCUT_OVERLAP" ||
                       iter.first == "ANDROID_SHORTCUT_HEIGHT" ) {
                terminal_size_changed = true;
            }
        }
    }
    for( auto &iter : WOPTIONS_OLD ) {
        if( iter.second != ACTIVE_WORLD_OPTIONS[iter.first] ) {
            options_changed = true;
            world_options_changed = true;
        }
    }

    if( options_changed ) {
        if( query_yn( _( "Save changes?" ) ) ) {
            static_popup popup;
            popup.message( "%s", _( "Please wait…\nApplying option changes…" ) );
            ui_manager::redraw();
            refresh_display();

            save();
            if( ingame && world_options_changed ) {
                world_generator->current_world->WORLD_OPTIONS = ACTIVE_WORLD_OPTIONS;
                world_generator->current_world->save();
            }
#if defined(__ANDROID__)
            android_apply_system_ui_mode();
#endif
            g->on_options_changed();
        } else {
            lang_changed = false;
            terminal_size_changed = false;
            used_tiles_changed = false;
            pixel_minimap_changed = false;
            OPTIONS = OPTIONS_OLD;
            if( ingame && world_options_changed ) {
                ACTIVE_WORLD_OPTIONS = WOPTIONS_OLD;
            }
        }
    }

    if( lang_changed ) {
        update_global_locale();
        set_language_from_options();
    }
    calendar::set_eternal_season( ::get_option<bool>( "ETERNAL_SEASON" ) );
    calendar::set_season_length( ::get_option<int>( "SEASON_LENGTH" ) );

    calendar::set_eternal_night( ::get_option<std::string>( "ETERNAL_TIME_OF_DAY" ) == "night" );
    calendar::set_eternal_day( ::get_option<std::string>( "ETERNAL_TIME_OF_DAY" ) == "day" );

#if !defined(EMSCRIPTEN) && !defined(TUI)
    if( terminal_size_changed ) {
#if defined(__ANDROID__)
        resize_term( ::get_option<int>( "TERMINAL_X" ), ::get_option<int>( "TERMINAL_Y" ) );
#else
        int scaling_factor = get_scaling_factor();
        point TERM( ::get_option<int>( "TERMINAL_X" ), ::get_option<int>( "TERMINAL_Y" ) );
        TERM.x -= TERM.x % scaling_factor;
        TERM.y -= TERM.y % scaling_factor;
        const point set_term( std::max( EVEN_MINIMUM_TERM_WIDTH * scaling_factor, TERM.x ),
                              std::max( EVEN_MINIMUM_TERM_HEIGHT * scaling_factor, TERM.y ) );
        get_option( "TERMINAL_X" ).setValue( set_term.x );
        get_option( "TERMINAL_Y" ).setValue( set_term.y );
        save();

        resize_term( ::get_option<int>( "TERMINAL_X" ), ::get_option<int>( "TERMINAL_Y" ) );
#endif
    }
#else
    ( void ) terminal_size_changed;
#endif
    if( ingame ) {
        refresh_tiles( used_tiles_changed, pixel_minimap_changed, ingame );
    }
    return "";
}

namespace
{
void register_legacy_frontend_option_pages( options_manager &mgr )
{
#if defined(TILES) && defined(USE_SDL3) && defined(__linux__) && !defined(__ANDROID__)
    if( std::thread::hardware_concurrency() >= 4 ) {
        mgr.set_int_option_default( "VISION_PREPARATION_WORKERS", 4 );
    }
#endif
    mgr.add_options_graphics();
    mgr.add_options_android();
}

void post_load_legacy_options( options_manager &mgr )
{
#if defined(SDL_SOUND)
    sounds::sound_enabled = mgr.get_option<bool>( "SOUND_ENABLED" );
#else
    ( void )mgr;
#endif
#if defined(__ANDROID__)
    android_apply_system_ui_mode();
#endif
}

struct legacy_runtime_bridge_auto_registrar {
    legacy_runtime_bridge_auto_registrar() noexcept {
        ccb::legacy_frontends::menus::register_legacy_runtime_bridge();
    }
};
legacy_runtime_bridge_auto_registrar legacy_runtime_bridge_auto_registrar_instance;
} // namespace

void register_legacy_options_hooks( options_manager &mgr ) noexcept
{
    mgr.set_frontend_hooks( &legacy_build_soundpacks_list,
                            &register_legacy_frontend_option_pages,
                            &post_load_legacy_options );
}
