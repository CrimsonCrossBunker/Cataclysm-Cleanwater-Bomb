#include "legacy_frontends/menus/options_helpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <string>
#include <utility>

#include "domains/game/worldfactory.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/system_locale.h"
#include "domains/systems/translations.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/curses/cursesport.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/ui_profile.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/sdl/sdltiles.h"

#if defined(TILES)
    #include "legacy_frontends/sdl/cata_tiles.h"
#endif

namespace
{
#if defined(TILES)
template<typename TilesPtr>
void reload_tileset_context( TilesPtr &ctx, const std::string &option_name,
                             const char *fail_msg, bool terrain )
{
    try {
        if( ctx->is_valid() ) {
            ctx->reinit();
        }
        ctx->load_tileset( get_option<std::string>( option_name ), false, false, true, terrain );
        g->reset_zoom();
        g->mark_main_ui_adaptor_resize();
        ctx->do_tile_loading_report();
    } catch( const std::exception &err ) {
        popup( fail_msg, err.what() );
        use_tiles = false;
        use_tiles_overmap = false;
    }
}

void refresh_tiles( bool used_tiles_changed, bool pixel_minimap_height_changed, bool ingame )
{
    if( used_tiles_changed ) {
        ui_adaptor dummy( ui_adaptor::disable_uis_below {} );
        reload_tileset_context( closetilecontext, "TILES",
                                _( "Loading the tileset failed: %s" ), false );
        if( use_far_tiles ) {
            reload_tileset_context( fartilecontext, "DISTANT_TILES",
                                    _( "Loading the far tileset failed: %s" ), false );
        }
        reload_tileset_context( overmap_tilecontext, "OVERMAP_TILES",
                                _( "Loading the overmap tileset failed: %s" ), true );
    } else if( ingame && pixel_minimap_option && pixel_minimap_height_changed ) {
        g->mark_main_ui_adaptor_resize();
    }
}
#else
void refresh_tiles( bool, bool, bool )
{
}
#endif

std::string append_projected_terminal_tooltip( const std::string &opt_name, std::string ret )
{
#if !defined(TUI)
    if( opt_name == "TERMINAL_X" ) {
        const int new_window_width = projected_window_width();
        ret += " -- ";
        ret += string_format(
                   n_gettext( "The window will be %d pixel wide with the selected value.",
                              "The window will be %d pixels wide with the selected value.",
                              new_window_width ), new_window_width );
    } else if( opt_name == "TERMINAL_Y" ) {
        const int new_window_height = projected_window_height();
        ret += " -- ";
        ret += string_format(
                   n_gettext( "The window will be %d pixel tall with the selected value.",
                              "The window will be %d pixels tall with the selected value.",
                              new_window_height ), new_window_height );
    }
#else
    ( void )opt_name;
#endif
    return ret;
}

struct option_diff_flags {
    bool options_changed = false;
    bool world_options_changed = false;
    bool lang_changed = false;
    bool used_tiles_changed = false;
    bool pixel_minimap_changed = false;
    bool terminal_size_changed = false;
#if defined(__ANDROID__)
    bool android_storage_location_changed = false;
#endif
};

option_diff_flags detect_option_changes( const
        ccb::legacy_frontends::options_split::options_show_state &state )
{
    option_diff_flags flags;
    for( const auto &iter : state.options_old ) {
        if( iter.second == state.options[iter.first] ) {
            continue;
        }
        flags.options_changed = true;
        if( iter.second.getPage() == "world_default" ) {
            flags.world_options_changed = true;
        }
        if( iter.first == "PIXEL_MINIMAP_HEIGHT" || iter.first == "PIXEL_MINIMAP_RATIO" ||
            iter.first == "PIXEL_MINIMAP_MODE" || iter.first == "PIXEL_MINIMAP_SCALE_TO_FIT" ) {
            flags.pixel_minimap_changed = true;
        } else if( iter.first == "TILES" || iter.first == "USE_TILES" ||
                   iter.first == "DISTANT_TILES" || iter.first == "USE_DISTANT_TILES" ||
                   iter.first == "OVERMAP_TILES" ) {
            flags.used_tiles_changed = true;
        } else if( iter.first == "USE_LANG" ) {
            flags.lang_changed = true;
        } else if( iter.first == "TERMINAL_X" || iter.first == "TERMINAL_Y" ||
                   iter.first == "ANDROID_TERMINAL_SIZE" ||
                   iter.first == "ANDROID_RENDER_SAFE_AREA" ||
                   iter.first == "ANDROID_SHORTCUT_OVERLAP" ||
                   iter.first == "ANDROID_SHORTCUT_HEIGHT" ) {
            flags.terminal_size_changed = true;
#if defined(__ANDROID__)
        } else if( iter.first == "ANDROID_STORAGE_LOCATION" ) {
            flags.android_storage_location_changed = true;
#endif
        }
    }
    for( const auto &iter : state.woptions_old ) {
        if( iter.second != state.active_world_options[iter.first] ) {
            flags.options_changed = true;
            flags.world_options_changed = true;
        }
    }
    return flags;
}

#if defined(__ANDROID__)
void notify_android_storage_location_change( const options_manager &mgr )
{
    const std::string storage_location =
        mgr.get_option<std::string>( "ANDROID_STORAGE_LOCATION" );
    if( storage_location == "documents" ) {
        popup( _( "User data storage will switch to Documents/cataclysm-ccb after restarting the game.  "
                  "Storage permission will be requested on next launch, and missing data will be copied from Android/data on first migration." ) );
    } else {
        popup( _( "User data storage will switch to app storage (Android/data) after restarting the game.  "
                  "Existing files in Documents/cataclysm-ccb will remain untouched." ) );
    }
}
#endif
} // namespace

std::string options_manager::PageItem::fmt_tooltip( const std::string &group_id,
        const options_manager::options_container &cont ) const
{
    switch( type ) {
        case ItemType::BlankLine:
            return "";
        case ItemType::GroupHeader:
            return get_options().find_group( group_id ).tooltip_.translated();
        case ItemType::Option: {
            const cOpt &opt = cont.find( data )->second;
            return append_projected_terminal_tooltip(
                       data, string_format( "%s #%s", opt.getTooltip(), opt.getDefaultText() ) );
        }
        default:
            cata_fatal( "invalid ItemType" );
    }
}

namespace ccb::legacy_frontends::options_split
{

std::string format_ui_item_tooltip( const ui_page_item &item,
                                    const options_manager::options_container &cont )
{
    switch( item.kind ) {
        case ui_item_kind::blank_line:
            return "";
        case ui_item_kind::group_header:
            return item.group_tooltip;
        case ui_item_kind::option: {
            const options_manager::cOpt &opt = cont.find( item.data )->second;
            return append_projected_terminal_tooltip(
                       item.data, string_format( "%s #%s", opt.getTooltip(), opt.getDefaultText() ) );
        }
    }
    return "";
}

void finalize_options_changes( options_show_state &state )
{
    option_diff_flags flags = detect_option_changes( state );
#if defined(__ANDROID__)
    bool android_storage_location_saved = false;
#endif
    if( flags.options_changed ) {
        if( query_yn( _( "Save changes?" ) ) ) {
            static_popup popup;
            popup.message( "%s", _( "Please wait…\nApplying option changes…" ) );
            ui_manager::redraw();
            refresh_display();

            state.mgr.save();
            if( state.ingame && flags.world_options_changed ) {
                world_generator->current_world->WORLD_OPTIONS = state.active_world_options;
                world_generator->current_world->save();
            }
#if defined(__ANDROID__)
            android_apply_system_ui_mode();
            if( flags.android_storage_location_changed ) {
                android_apply_storage_location();
                android_storage_location_saved = true;
            }
#endif
            g->on_options_changed();
        } else {
            flags.lang_changed = false;
            flags.terminal_size_changed = false;
            flags.used_tiles_changed = false;
            flags.pixel_minimap_changed = false;
            state.options = state.options_old;
            if( state.ingame && flags.world_options_changed ) {
                state.active_world_options = state.woptions_old;
            }
        }
    }
#if defined(__ANDROID__)
    if( android_storage_location_saved ) {
        notify_android_storage_location_change( state.mgr );
    }
#endif

    if( flags.lang_changed ) {
        SystemLocale::apply_global_locale( state.mgr.get_option<std::string>( "USE_LANG" ) );
        set_language_from_options();
    }
    calendar::set_eternal_season( state.mgr.get_option<bool>( "ETERNAL_SEASON" ) );
    calendar::set_season_length( state.mgr.get_option<int>( "SEASON_LENGTH" ) );
    calendar::set_eternal_night( state.mgr.get_option<std::string>( "ETERNAL_TIME_OF_DAY" ) ==
                                 "night" );
    calendar::set_eternal_day( state.mgr.get_option<std::string>( "ETERNAL_TIME_OF_DAY" ) == "day" );

#if !defined(EMSCRIPTEN) && !defined(TUI)
    if( flags.terminal_size_changed ) {
#if defined(__ANDROID__)
        resize_term( state.mgr.get_option<int>( "TERMINAL_X" ),
                     state.mgr.get_option<int>( "TERMINAL_Y" ) );
#else
        const int scaling_factor = get_scaling_factor();
        point TERM( state.mgr.get_option<int>( "TERMINAL_X" ),
                    state.mgr.get_option<int>( "TERMINAL_Y" ) );
        TERM.x -= TERM.x % scaling_factor;
        TERM.y -= TERM.y % scaling_factor;
        const point set_term( std::max( EVEN_MINIMUM_TERM_WIDTH * scaling_factor, TERM.x ),
                              std::max( EVEN_MINIMUM_TERM_HEIGHT * scaling_factor, TERM.y ) );
        state.mgr.get_option( "TERMINAL_X" ).setValue( set_term.x );
        state.mgr.get_option( "TERMINAL_Y" ).setValue( set_term.y );
        state.mgr.save();
        resize_term( state.mgr.get_option<int>( "TERMINAL_X" ),
                     state.mgr.get_option<int>( "TERMINAL_Y" ) );
#endif
    }
#endif
    if( state.ingame ) {
        refresh_tiles( flags.used_tiles_changed, flags.pixel_minimap_changed, state.ingame );
    }
}

#if defined(__ANDROID__)
options_imgui_page::options_imgui_page()
    : cataimgui::window(
          "Adaptive options",
          ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
          ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
          ImGuiWindowFlags_NoSavedSettings )
{
}

cataimgui::bounds options_imgui_page::get_bounds()
{
    const cata::ui::profile profile = cata::ui::current_profile();
    if( profile.is_touch() ) {
        return { 0.0F, 0.0F, 1.0F, 1.0F };
    }
    return { -1.0F, -1.0F, profile.page_width, profile.page_height };
}

void options_imgui_page::draw_controls()
{
    const ImVec2 window_pos = ImGui::GetWindowPos();
    const ImVec2 window_size = ImGui::GetWindowSize();
    const cata::ui::profile profile = cata::ui::current_profile();
    const float edge_padding = std::max( profile.frame_padding_x, profile.item_spacing_x * 1.5F );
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
    ImGui::PushStyleVar( ImGuiStyleVar_WindowPadding,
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
                                               content_width - profile.width_compact - profile.item_spacing_x ) );
    const float detail_width_min = std::min( profile.width_normal, detail_width_max );
    const float detail_width = std::clamp( window_size.x * 0.31F, detail_width_min, detail_width_max );
    const float list_width = std::max( 1.0F, content_width - detail_width - profile.item_spacing_x );
    std::string focused_tooltip;

    const std::string child_id = "##option_rows_" + std::to_string( snapshot.selected_tab );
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

void options_imgui_page::draw_footer( const float window_width, const float edge_padding )
{
    const cata::ui::profile profile = cata::ui::current_profile();
    if( snapshot.world_options_only && snapshot.with_tabs ) {
        const float gap = profile.item_spacing_x;
        const float width = std::max( 1.0F, ( ImGui::GetContentRegionAvail().x - gap * 2.0F ) / 3.0F );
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
                ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.28F, 0.08F, 0.08F, 1.0F ) );
            }
            if( ImGui::Button( buttons[index].second, ImVec2( width, profile.row_normal ) ) ) {
                actions.push_back( { buttons[index].first, 0 } );
            }
            if( buttons[index].first == options_action_type::close ) {
                ImGui::PopStyleColor();
            }
        }
        return;
    }
    const float close_width = std::clamp( window_width * 0.20F, profile.width_normal,
                                          profile.width_wide );
    ImGui::SetCursorPosX( std::max( edge_padding, window_width - edge_padding - close_width ) );
    if( ImGui::Button( _( "Back" ), ImVec2( close_width, profile.row_normal ) ) ) {
        actions.push_back( { options_action_type::close, 0 } );
    }
}

void options_imgui_page::draw_tabs()
{
    const cata::ui::profile profile = cata::ui::current_profile();
    if( ImGui::BeginChild(
            "##options_tabs",
            ImVec2( 0.0F, profile.row_normal + profile.item_spacing_y ),
            ImGuiChildFlags_None,
            ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) ) {
        for( size_t index = 0; index < snapshot.tabs.size(); ++index ) {
            if( index > 0 ) {
                ImGui::SameLine();
            }
            const bool selected = static_cast<int>( index ) == snapshot.selected_tab;
            if( selected ) {
                ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.08F, 0.30F, 0.34F, 1.0F ) );
                ImGui::PushStyleColor( ImGuiCol_Border, ImVec4( 0.32F, 0.72F, 0.75F, 1.0F ) );
                ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.90F, 1.0F, 1.0F, 1.0F ) );
            }
            const float width = ImGui::CalcTextSize( snapshot.tabs[index].c_str() ).x +
                                profile.frame_padding_x * 2.0F;
            const std::string label = snapshot.tabs[index] + "###options_tab_" + std::to_string( index );
            if( ImGui::Button( label.c_str(), ImVec2( width, profile.row_compact ) ) && !selected ) {
                actions.push_back( { options_action_type::select_tab, static_cast<int>( index ) } );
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
                               ImVec2( profile.width_normal, profile.row_compact ) ) ) {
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

bool options_imgui_page::handle_content_gesture()
{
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

    const ImVec2 distance( io.MousePos.x - content_drag_start.x, io.MousePos.y - content_drag_start.y );
    const bool moved = std::hypot( distance.x, distance.y ) > profile.frame_padding_x;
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

void options_imgui_page::draw_rows( std::string &focused_tooltip, const bool suppress_click )
{
    const cata::ui::profile profile = cata::ui::current_profile();
    const float row_height = std::max( profile.minimum_target,
                                       ImGui::GetTextLineHeight() + profile.frame_padding_y * 2.0F );
    for( const option_row_snapshot &row : snapshot.rows ) {
        ImGui::PushID( row.source_index );
        if( row.group ) {
            const std::string label = std::string( row.expanded ? "− " : "+ " ) + row.name;
            if( ImGui::Button( label.c_str(), ImVec2( -1.0F, row_height ) ) && !suppress_click ) {
                actions.push_back( { options_action_type::activate_row, row.source_index } );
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
                                          std::min( profile.width_normal,
                                                  available - arrow_width * 2.0F - profile.item_spacing_x * 3.0F ) );
        const float value_width_min = std::min( profile.width_compact, value_width_max );
        const float value_width = std::clamp( available * 0.28F, value_width_min, value_width_max );
        const float name_width = std::max(
                                     1.0F,
                                     available - value_width - arrow_width * 2.0F - profile.item_spacing_x * 3.0F );

        if( ImGui::Button( row.name.c_str(), ImVec2( name_width, row_height ) ) && !suppress_click ) {
            actions.push_back( { options_action_type::activate_row, row.source_index } );
        }
        bool hovered = ImGui::IsItemHovered();
        ImGui::SameLine();
        if( ImGui::Button( "‹", ImVec2( arrow_width, row_height ) ) && !suppress_click ) {
            actions.push_back( { options_action_type::previous_value, row.source_index } );
        }
        hovered |= ImGui::IsItemHovered();
        ImGui::SameLine();
        ImGui::PushStyleColor( ImGuiCol_Button, ImVec4( 0.06F, 0.17F, 0.17F, 1.0F ) );
        ImGui::PushStyleColor( ImGuiCol_Text, ImVec4( 0.76F, 0.96F, 0.88F, 1.0F ) );
        if( ImGui::Button( row.value.c_str(), ImVec2( value_width, row_height ) ) && !suppress_click ) {
            actions.push_back( { options_action_type::activate_row, row.source_index } );
        }
        hovered |= ImGui::IsItemHovered();
        ImGui::PopStyleColor( 2 );
        ImGui::SameLine();
        if( ImGui::Button( "›", ImVec2( arrow_width, row_height ) ) && !suppress_click ) {
            actions.push_back( { options_action_type::next_value, row.source_index } );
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
#endif

} // namespace ccb::legacy_frontends::options_split
