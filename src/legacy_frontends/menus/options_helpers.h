#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_OPTIONS_HELPERS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_OPTIONS_HELPERS_H

#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "domains/systems/options.h"

#if defined(__ANDROID__)
    #include "legacy_frontends/imgui/cata_imgui.h"
    #include "imgui/imgui.h"
#endif

namespace ccb::legacy_frontends::options_split
{

enum class ui_item_kind {
    blank_line,
    group_header,
    option,
};

struct ui_page_item {
    ui_item_kind kind = ui_item_kind::blank_line;
    std::string data;
    std::string group;
    std::string group_name;
    std::string group_tooltip;
};

struct ui_options_page {
    std::string id;
    std::string name;
    std::vector<ui_page_item> items;
};

struct options_show_state {
    options_manager &mgr;
    std::vector<ui_options_page> pages;
    options_manager::options_container &options;
    options_manager::options_container &active_world_options;
    options_manager::options_container options_old;
    options_manager::options_container woptions_old;
    std::unordered_map<std::string, bool> groups_state;
    std::function<bool( const std::string & )> show_option;
    bool ingame = false;
    bool world_options_only = false;
    bool with_tabs = true;
    int world_opt_page = 0;
};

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
        options_imgui_page();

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
        cataimgui::bounds get_bounds() override;
        void draw_controls() override;

    private:
        options_snapshot snapshot;
        std::deque<options_action> actions;
        bool content_dragging = false;
        ImVec2 content_drag_start;
        int content_drag_tab = 0;

        void draw_footer( float window_width, float edge_padding );
        void draw_tabs();
        bool handle_content_gesture();
        void draw_rows( std::string &focused_tooltip, bool suppress_click );
};
#endif

std::string format_ui_item_tooltip( const ui_page_item &item,
                                    const options_manager::options_container &cont );
void finalize_options_changes( options_show_state &state );

} // namespace ccb::legacy_frontends::options_split

#if defined(__ANDROID__)
std::string android_get_default_string_setting( const char *settings_name,
        const char *default_value );
void android_apply_system_ui_mode();
void android_apply_storage_location();
void android_sync_storage_location_from_prefs( options_manager &mgr );
#endif

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_OPTIONS_HELPERS_H
