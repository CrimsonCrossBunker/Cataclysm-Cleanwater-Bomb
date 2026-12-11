#include "legacy_frontends/menus/worldfactory_split_internal.h"

#if defined(__ANDROID__)

#include <algorithm>
#include <array>
#include <cstddef>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/worldfactory.h"
#include "domains/map/point.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/translations.h"
#include "imgui/imgui.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/ui_profile.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/worldfactory_ui.h"

namespace ccb::legacy_frontends::menus::worldfactory_detail
{

namespace
{

struct adaptive_worldgen_slider {
    std::string name;
    std::string value;
    std::string description;
    bool adjustable = true;
};

struct adaptive_worldgen_snapshot {
    std::string world_name;
    std::vector<adaptive_worldgen_slider> sliders;
    bool custom_options = false;
};

enum class adaptive_worldgen_action_type : int {
    rename,
    random_name,
    previous_value,
    next_value,
    mods,
    advanced,
    reset,
    randomize,
    finish,
    close,
};

struct adaptive_worldgen_action {
    adaptive_worldgen_action_type type;
    int index = 0;
};

class adaptive_worldgen_imgui : public cataimgui::window
{
    public:
        adaptive_worldgen_imgui() : cataimgui::window(
                "Adaptive world generation",
                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                ImGuiWindowFlags_NoSavedSettings ) {}

        void set_snapshot( adaptive_worldgen_snapshot next ) {
            snapshot_ = std::move( next );
        }

        std::optional<adaptive_worldgen_action> take_action() {
            if( actions_.empty() ) {
                return std::nullopt;
            }
            adaptive_worldgen_action result = actions_.front();
            actions_.pop_front();
            return result;
        }

        void set_visible( const bool value ) {
            hide_ui = !value;
        }

    protected:
        cataimgui::bounds get_bounds() override {
            const cata::ui::profile profile = cata::ui::current_profile();
            return profile.is_touch() ? cataimgui::bounds{ 0.0F, 0.0F, 1.0F, 1.0F } :
                   cataimgui::bounds{ -1.0F, -1.0F, profile.page_width, profile.page_height };
        }

        void draw_controls() override {
            hide_if_hidden();
            if( hide_ui ) {
                return;
            }
            const ImVec2 window_pos = ImGui::GetWindowPos();
            const ImVec2 window_size = ImGui::GetWindowSize();
            const cata::ui::profile profile = cata::ui::current_profile();
            const float edge_padding = std::max( profile.frame_padding_x,
                                                 profile.item_spacing_x * 1.5F );
            const float footer_height = profile.row_normal * 2.0F +
                                        profile.item_spacing_y + profile.frame_padding_y;
            const bool scaled_font = profile.text_scale != 1.0F;
            const float panel_width = std::max( 1.0F,
                                                window_size.x - edge_padding * 2.0F );
            const float panel_height = std::max( 1.0F,
                                                 window_size.y - edge_padding * 2.0F );

            ImGui::GetWindowDrawList()->AddRectFilled(
                window_pos, ImVec2( window_pos.x + window_size.x, window_pos.y + window_size.y ),
                IM_COL32( 6, 9, 12, 255 ) );
            if( scaled_font ) {
                cataimgui::PushGuiFontScaled( profile.text_scale );
            }
            ImGui::PushStyleVar( ImGuiStyleVar_ChildRounding, profile.corner_radius );
            ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, profile.corner_radius );
            ImGui::PushStyleVar( ImGuiStyleVar_FrameBorderSize, 1.0F );
            ImGui::PushStyleVar(
                ImGuiStyleVar_FramePadding,
                ImVec2( profile.frame_padding_x, profile.frame_padding_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_ItemSpacing,
                ImVec2( profile.item_spacing_x, profile.item_spacing_y ) );
            ImGui::PushStyleVar(
                ImGuiStyleVar_WindowPadding,
                ImVec2( edge_padding, profile.frame_padding_y * 1.5F ) );
            ImGui::PushStyleColor( ImGuiCol_ChildBg, ImVec4( 0.035F, 0.050F, 0.062F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.22F, 0.36F, 0.40F, 0.78F ) );
            ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.065F, 0.085F, 0.105F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonHovered, ImVec4( 0.10F, 0.28F, 0.31F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_ButtonActive, ImVec4( 0.13F, 0.39F, 0.42F, 1.0F ) );
            ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.90F, 0.94F, 0.95F, 1.0F ) );

            ImGui::SetCursorPos( ImVec2( ( window_size.x - panel_width ) * 0.5F,
                                         ( window_size.y - panel_height ) * 0.5F ) );
            if( ImGui::BeginChild( "##adaptive_worldgen_panel", ImVec2( panel_width, panel_height ),
                                   ImGuiChildFlags_Borders ) ) {
                ImGui::TextUnformatted( _( "Create World" ) );
                if( snapshot_.custom_options ) {
                    ImGui::SameLine();
                    ImGui::TextColored( ImVec4( 0.95F, 0.72F, 0.24F, 1.0F ), "%s",
                                        _( "Custom options" ) );
                }
                ImGui::Separator();
                draw_name_row( profile );
                ImGui::Separator();
                if( ImGui::BeginChild( "##adaptive_worldgen_sliders", ImVec2( 0.0F, -footer_height ),
                                       ImGuiChildFlags_Borders,
                                       ImGuiWindowFlags_AlwaysVerticalScrollbar ) ) {
                    const bool suppress_click = handle_vertical_drag( profile );
                    draw_sliders( suppress_click, profile );
                }
                ImGui::EndChild();
                ImGui::Separator();
                draw_toolbar( profile );
            }
            ImGui::EndChild();

            ImGui::PopStyleColor( 6 );
            ImGui::PopStyleVar( 6 );
            if( scaled_font ) {
                cataimgui::PopGuiFontScaled();
            }
        }

    private:
        adaptive_worldgen_snapshot snapshot_;
        std::deque<adaptive_worldgen_action> actions_;
        bool dragging_ = false;
        ImVec2 drag_start_;

        void draw_name_row( const cata::ui::profile &profile ) {
            const float label_width = profile.width_compact;
            const float random_width = profile.width_normal;
            const float gap = profile.item_spacing_x;
            const float content_width = ImGui::GetContentRegionAvail().x;
            const float name_width = std::max(
                                         1.0F,
                                         std::min( profile.width_wide,
                                                   content_width - label_width -
                                                   random_width - gap * 2.0F ) );
            const float row_width = label_width + name_width + random_width + gap * 2.0F;
            ImGui::SetCursorPosX( ImGui::GetCursorPosX() +
                                  std::max( 0.0F, ( content_width - row_width ) * 0.5F ) );
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted( _( "World name:" ) );
            ImGui::SameLine(
                0.0F, std::max( gap, label_width -
                                ImGui::CalcTextSize( _( "World name:" ) ).x ) );
            const std::string name_label = snapshot_.world_name + "###adaptive_worldgen_name";
            if( ImGui::Button( name_label.c_str(),
                               ImVec2( name_width, profile.row_normal ) ) ) {
                actions_.push_back( { adaptive_worldgen_action_type::rename, 0 } );
            }
            ImGui::SameLine();
            if( ImGui::Button( _( "Random name" ),
                               ImVec2( random_width, profile.row_normal ) ) ) {
                actions_.push_back( { adaptive_worldgen_action_type::random_name, 0 } );
            }
        }

        bool handle_vertical_drag( const cata::ui::profile &profile ) {
            if( !profile.allow_swipe ) {
                return false;
            }
            ImGuiIO &io = ImGui::GetIO();
            if( ImGui::IsWindowHovered( ImGuiHoveredFlags_AllowWhenBlockedByActiveItem ) &&
                ImGui::IsMouseClicked( ImGuiMouseButton_Left ) ) {
                dragging_ = true;
                drag_start_ = io.MousePos;
            }
            if( !dragging_ ) {
                return false;
            }
            const ImVec2 distance( io.MousePos.x - drag_start_.x,
                                   io.MousePos.y - drag_start_.y );
            const bool moved = std::hypot( distance.x, distance.y ) >
                               profile.frame_padding_x;
            if( ImGui::IsMouseDown( ImGuiMouseButton_Left ) &&
                std::abs( distance.y ) > std::abs( distance.x ) ) {
                ImGui::SetScrollY( ImGui::GetScrollY() - io.MouseDelta.y );
            }
            if( ImGui::IsMouseReleased( ImGuiMouseButton_Left ) ) {
                dragging_ = false;
            }
            return moved;
        }

        void draw_sliders( const bool suppress_click, const cata::ui::profile &profile ) {
            if( ImGui::BeginTable( "##adaptive_worldgen_slider_table", 2,
                                   ImGuiTableFlags_SizingStretchProp |
                                   ImGuiTableFlags_BordersInnerV ) ) {
                ImGui::TableSetupColumn( "##worldgen_slider_info", ImGuiTableColumnFlags_WidthStretch,
                                         0.43F );
                ImGui::TableSetupColumn( "##worldgen_slider_control", ImGuiTableColumnFlags_WidthStretch,
                                         0.57F );
                for( size_t index = 0; index < snapshot_.sliders.size(); ++index ) {
                    const adaptive_worldgen_slider &slider = snapshot_.sliders[index];
                    ImGui::PushID( static_cast<int>( index ) );
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex( 0 );
                    ImGui::TextUnformatted( slider.name.c_str() );
                    if( !slider.description.empty() ) {
                        ImGui::TextWrapped( "%s", slider.description.c_str() );
                    }
                    ImGui::TableSetColumnIndex( 1 );
                    const float available = ImGui::GetContentRegionAvail().x;
                    const float arrow_width = profile.row_normal;
                    const float value_width = std::max(
                                                  1.0F,
                                                  available - arrow_width * 2.0F -
                                                  profile.item_spacing_x * 2.0F );
                    if( !slider.adjustable ) {
                        ImGui::BeginDisabled();
                    }
                    if( ImGui::Button(
                            "‹", ImVec2( arrow_width, profile.row_compact ) ) &&
                        !suppress_click ) {
                        actions_.push_back( { adaptive_worldgen_action_type::previous_value,
                                              static_cast<int>( index ) } );
                    }
                    ImGui::SameLine();
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.06F, 0.17F, 0.17F, 1.0F ) );
                    ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.76F, 0.96F, 0.88F, 1.0F ) );
                    ImGui::Button( slider.value.c_str(),
                                   ImVec2( value_width, profile.row_compact ) );
                    ImGui::PopStyleColor( 2 );
                    ImGui::SameLine();
                    if( ImGui::Button(
                            "›", ImVec2( arrow_width, profile.row_compact ) ) &&
                        !suppress_click ) {
                        actions_.push_back( { adaptive_worldgen_action_type::next_value,
                                              static_cast<int>( index ) } );
                    }
                    if( !slider.adjustable ) {
                        ImGui::EndDisabled();
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
        }

        void draw_toolbar( const cata::ui::profile &profile ) {
            const std::array<std::pair<adaptive_worldgen_action_type, const char *>, 6> buttons = {{
                    { adaptive_worldgen_action_type::mods, _( "Mods" ) },
                    { adaptive_worldgen_action_type::advanced, _( "Advanced" ) },
                    { adaptive_worldgen_action_type::reset, _( "Reset" ) },
                    { adaptive_worldgen_action_type::randomize, _( "Randomize" ) },
                    { adaptive_worldgen_action_type::finish, _( "Finish" ) },
                    { adaptive_worldgen_action_type::close, _( "Back" ) },
                }
            };
            const float gap = profile.item_spacing_x;
            const float available = ImGui::GetContentRegionAvail().x;
            const float width = std::max(
                                    1.0F,
                                    std::min( profile.width_normal,
                                              ( available - gap * 2.0F ) / 3.0F ) );
            const float row_width = width * 3.0F + gap * 2.0F;
            for( size_t index = 0; index < buttons.size(); ++index ) {
                if( index % 3 == 0 ) {
                    ImGui::SetCursorPosX( ImGui::GetCursorPosX() +
                                          std::max( 0.0F, ( available - row_width ) * 0.5F ) );
                }
                if( index % 3 != 0 ) {
                    ImGui::SameLine( 0.0F, gap );
                }
                if( buttons[index].first == adaptive_worldgen_action_type::close ) {
                    ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.28F, 0.08F, 0.08F, 1.0F ) );
                }
                if( ImGui::Button( buttons[index].second,
                                   ImVec2( width, profile.row_compact ) ) ) {
                    actions_.push_back( { buttons[index].first, 0 } );
                }
                if( buttons[index].first == adaptive_worldgen_action_type::close ) {
                    ImGui::PopStyleColor();
                }
            }
        }
};

const std::string map_generation_id = "WORLD_MAP_GENERATION";

void reset_preset_options( WORLD *world )
{
    const std::string map_mode = world->WORLD_OPTIONS.at( map_generation_id ).getValue();
    world->WORLD_OPTIONS = get_options().get_world_defaults();
    world->WORLD_OPTIONS.at( map_generation_id ).setValue( map_mode );
}

bool android_confirm( const std::string &title, const std::string &message,
                      const std::string &label, const bool danger = false )
{
    return adaptive_imgui_dialog::confirm( title, message, label, _( "Cancel" ), danger );
}

adaptive_worldgen_snapshot build_worldgen_snapshot(
    const WORLD *world, const std::string &worldname, const bool custom_options,
    const std::vector<option_slider_id> &adaptive_sliders,
    const std::vector<int> &adaptive_levels )
{
    adaptive_worldgen_snapshot snapshot;
    snapshot.world_name = worldname;
    snapshot.custom_options = custom_options;
    snapshot.sliders.reserve( adaptive_sliders.size() + 1 );
    const options_manager::cOpt &map_mode = world->WORLD_OPTIONS.at( map_generation_id );
    snapshot.sliders.push_back( {
        map_mode.getMenuText(), map_mode.getValueName(), map_mode.getTooltip(), true
    } );
    for( size_t index = 0; index < adaptive_sliders.size(); ++index ) {
        const option_slider &slider = *adaptive_sliders[index];
        snapshot.sliders.push_back( {
            slider.name().translated(),
            custom_options ? _( "Custom" ) : slider.level_name( adaptive_levels[index] ).translated(),
            custom_options ?
            _( "Advanced settings are active. Reset them before changing this slider." ) :
            slider.level_desc( adaptive_levels[index] ).translated(),
            !custom_options
        } );
    }
    return snapshot;
}

void handle_android_slider_step(
    WORLD *world, const adaptive_worldgen_action &ui_action,
    const std::vector<option_slider_id> &adaptive_sliders,
    const std::vector<int> &default_levels,
    std::vector<int> &adaptive_levels, bool &custom_options )
{
    const bool previous = ui_action.type == adaptive_worldgen_action_type::previous_value;
    if( ui_action.index == 0 ) {
        options_manager::cOpt &map_mode = world->WORLD_OPTIONS.at( map_generation_id );
        previous ? map_mode.setPrev() : map_mode.setNext();
        return;
    }
    const int index = ui_action.index - 1;
    if( index < 0 || static_cast<size_t>( index ) >= adaptive_sliders.size() ) {
        return;
    }
    if( custom_options ) {
        if( android_confirm(
                _( "Reset advanced options" ),
                _( "Currently using customized advanced options. Reset world options to defaults?" ),
                _( "Reset" ), true ) ) {
            reset_preset_options( world );
            adaptive_levels = default_levels;
            custom_options = false;
        }
        return;
    }
    const option_slider &slider = *adaptive_sliders[index];
    const int delta = previous ? -1 : 1;
    adaptive_levels[index] = clamp( adaptive_levels[index] + delta, 0, slider.count() - 1 );
    slider.apply_opts( adaptive_levels[index], world->WORLD_OPTIONS );
}

std::optional<int> handle_android_worldgen_action(
    WORLD *world, const adaptive_worldgen_action &ui_action,
    std::string &worldname, bool &custom_options,
    const std::vector<option_slider_id> &adaptive_sliders,
    const std::vector<int> &default_levels, std::vector<int> &adaptive_levels,
    adaptive_worldgen_imgui &viewer,
    const std::function<std::string()> &pick_random_name,
    const std::function<bool( const std::string & )> &valid_worldname,
    const std::function<void()> &open_mods )
{
    switch( ui_action.type ) {
        case adaptive_worldgen_action_type::rename:
            if( const std::optional<std::string> res = prompt_world_name( _( "World name:" ), worldname );
                res && !res->empty() ) {
                world->world_name = worldname = *res;
            }
            break;
        case adaptive_worldgen_action_type::random_name:
            world->world_name = worldname = pick_random_name();
            break;
        case adaptive_worldgen_action_type::previous_value:
        case adaptive_worldgen_action_type::next_value:
            handle_android_slider_step( world, ui_action, adaptive_sliders, default_levels,
                                        adaptive_levels, custom_options );
            break;
        case adaptive_worldgen_action_type::mods:
            viewer.set_visible( false );
            open_mods();
            viewer.set_visible( true );
            break;
        case adaptive_worldgen_action_type::advanced: {
            const options_manager::options_container previous_options = world->WORLD_OPTIONS;
            viewer.set_visible( false );
            const int width = std::max( FULL_SCREEN_WIDTH, TERMX / 2 );
            const int offset_x = TERMX > FULL_SCREEN_WIDTH ? ( TERMX - width ) / 2 : 0;
            const catacurses::window bridge = catacurses::newwin( TERMY, width, point( offset_x, 0 ) );
            worldfactory_ui::show_worldgen_tab_options( bridge, world, false );
            viewer.set_visible( true );
            for( const auto &option : previous_options ) {
                if( option.second != world->WORLD_OPTIONS[option.first] ) {
                    custom_options = true;
                    break;
                }
            }
            break;
        }
        case adaptive_worldgen_action_type::reset:
            if( android_confirm( _( "Reset world" ), _( "Are you sure you want to reset this world?" ),
                                 _( "Reset" ), true ) ) {
                world->WORLD_OPTIONS = get_options().get_world_defaults();
                world->world_saves.clear();
                world->active_mod_order = world_generator->get_mod_manager().get_default_mods();
                adaptive_levels = default_levels;
                custom_options = false;
            }
            break;
        case adaptive_worldgen_action_type::randomize:
            if( custom_options && !android_confirm(
                    _( "Reset advanced options" ),
                    _( "Randomizing will replace customized advanced options." ),
                    _( "Randomize" ), true ) ) {
                break;
            }
            reset_preset_options( world );
            custom_options = false;
            for( size_t index = 0; index < adaptive_sliders.size(); ++index ) {
                adaptive_levels[index] = adaptive_sliders[index]->random_level();
                adaptive_sliders[index]->apply_opts( adaptive_levels[index], world->WORLD_OPTIONS );
            }
            break;
        case adaptive_worldgen_action_type::finish:
            if( worldname.empty() ) {
                if( !android_confirm( _( "Finish world" ),
                                      _( "World name is empty. A random name will be generated." ),
                                      _( "Finish" ) ) ) {
                    break;
                }
                world->world_name = worldname = pick_random_name();
            } else if( !android_confirm( _( "Finish world" ), _( "Are you SURE you're finished?" ),
                                         _( "Finish" ) ) ) {
                break;
            }
            if( valid_worldname( worldname ) ) {
                world->world_name = worldname;
                return 1;
            }
            break;
        case adaptive_worldgen_action_type::close:
            if( android_confirm( _( "Abort world generation" ),
                                 _( "Do you want to abort World Generation?" ),
                                 _( "Abort" ), true ) ) {
                world->world_name = worldname;
                return -999;
            }
            break;
    }
    return std::nullopt;
}

} // namespace

int run_android_worldgen_basic(
    WORLD *world,
    const std::function<std::string()> &pick_random_name,
    const std::function<bool( const std::string & )> &valid_worldname,
    const std::function<void()> &open_mods )
{
    std::vector<option_slider_id> adaptive_sliders;
    std::vector<int> adaptive_levels;
    for( const option_slider &slider : option_slider::get_all() ) {
        if( slider.context() == "WORLDGEN" ) {
            adaptive_sliders.emplace_back( slider.id );
            adaptive_levels.emplace_back( slider.default_level() );
        }
    }
    const std::vector<int> default_levels = adaptive_levels;
    std::string worldname = world->world_name;
    bool custom_options = false;
    adaptive_worldgen_imgui viewer;
    input_context imgui_ctxt( "WORLDGEN_CONFIRM_DIALOG" );
    imgui_ctxt.register_action( "QUIT" );
    imgui_ctxt.register_action( "WORLDGEN_CONFIRM.QUIT" );
    imgui_ctxt.register_action( "SELECT" );
    imgui_ctxt.register_action( "MOUSE_MOVE" );

    while( true ) {
        viewer.set_snapshot( build_worldgen_snapshot(
                                 world, worldname, custom_options, adaptive_sliders, adaptive_levels ) );
        ui_manager::redraw();
        std::optional<adaptive_worldgen_action> ui_action = viewer.take_action();
        if( !ui_action ) {
            const std::string action = imgui_ctxt.handle_input();
            if( action == "QUIT" || action == "WORLDGEN_CONFIRM.QUIT" ) {
                ui_action = adaptive_worldgen_action { adaptive_worldgen_action_type::close, 0 };
            } else {
                continue;
            }
        }
        if( const std::optional<int> result = handle_android_worldgen_action(
                world, *ui_action, worldname, custom_options, adaptive_sliders, default_levels,
                adaptive_levels, viewer, pick_random_name, valid_worldname, open_mods ) ) {
            return *result;
        }
    }
}

} // namespace ccb::legacy_frontends::menus::worldfactory_detail

#endif // defined(__ANDROID__)
