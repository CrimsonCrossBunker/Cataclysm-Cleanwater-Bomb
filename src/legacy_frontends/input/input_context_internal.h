#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_CONTEXT_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_CONTEXT_INTERNAL_H

#include <deque>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "imgui/imgui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/ui_profile.h"

enum class kb_menu_status {
    remove, reset, add, add_global, execute, show, filter
};

#if defined(__ANDROID__)
enum class keybindings_action_type : int {
    search,
    clear_search,
    remove,
    add_local,
    add_global,
    reset,
    close,
};

struct keybindings_action {
    keybindings_action_type type;
};
#endif

class keybindings_ui : public cataimgui::window
{
        const nc_color global_key = c_light_gray;
        const nc_color h_global_key = h_light_gray;
        const nc_color local_key = c_light_green;
        const nc_color h_local_key = h_light_green;
        const nc_color unbound_key = c_light_red;
        const nc_color h_unbound_key = h_light_red;
        input_context *ctxt;
    public:
        cataimgui::scroll keybinds_scroll = cataimgui::scroll::none;
        kb_menu_status status = kb_menu_status::show, last_status = kb_menu_status::execute;

        std::vector<std::string> legend;
        std::vector<std::pair<std::string, std::string>> buttons;
        int width = 0;
        std::vector<std::string> filtered_registered_actions;
        std::string hotkeys;
        int highlight_row_index = -1;
        int scroll_offset = 0;
#if defined(__ANDROID__)
        int imgui_selected_row = 0;
        bool imgui_dragging = false;
        ImVec2 imgui_drag_start;
        ImVec2 imgui_drag_last;
        std::deque<keybindings_action> imgui_actions;
#endif
        keybindings_ui( bool permit_execute_action, input_context *parent );
        void init();
#if defined(__ANDROID__)
        std::optional<keybindings_action> take_imgui_action();
#endif

    protected:
        cataimgui::bounds get_bounds() override;
        void draw_controls() override;
        void draw_table_row( const std::string &action_id, int row_index );
#if defined(__ANDROID__)
        void draw_controls_adaptive();
        void draw_adaptive_table( const cata::ui::profile &profile, bool suppress_click );
        bool handle_imgui_drag( const cata::ui::profile &profile );
#endif
        void on_resized() override {
            init();
        };
};

namespace ccb::legacy_frontends::input_detail
{

inline const std::string CATA_ERROR( "ERROR" );
inline const std::string default_context_id( "default" );
inline const std::string display_help_hotkeys =
    "abcdefghijkpqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:;'\",/<>?!@#$%^&*()_[]\\{}|`~";

enum class fallback_action {
    add_local,
    add_global,
    remove,
    reset,
    execute,
};

inline const std::map<fallback_action, int> fallback_keys = {
    { fallback_action::add_local, '+' },
    { fallback_action::add_global, '=' },
    { fallback_action::remove, '-' },
    { fallback_action::reset, '*' },
    { fallback_action::execute, '.' },
};

} // namespace ccb::legacy_frontends::input_detail

#endif // CATA_SRC_LEGACY_FRONTENDS_INPUT_INPUT_CONTEXT_INTERNAL_H
