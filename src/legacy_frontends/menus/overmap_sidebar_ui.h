#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_OVERMAP_SIDEBAR_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_OVERMAP_SIDEBAR_UI_H

#include <functional>
#include <optional>
#include <string_view>
#include <vector>

#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/worldgen/overmap_ui.h"

class input_context;
class nc_color;
class uilist;
struct city;

namespace ui::omap
{

void setup_cities_menu( uilist &cities_menu, std::vector<city> &cities_container );

std::optional<city> select_city( uilist &cities_menu, std::vector<city> &cities_container,
                                 bool random = false );

} // namespace ui::omap

class overmap_sidebar : public cataimgui::window
{
        overmap_ui::overmap_draw_data_t &draw_data;
        const input_context &ictxt;
        //uses input context to print a keybind hint
        void draw_sidebar_text( const std::string_view &original_text, const nc_color &color );
        void print_hint( const std::string &action, nc_color color = c_magenta );
        void draw_tile_info();
        void draw_mission_info();
        void draw_settings_info();
        void draw_quick_reference();
        void draw_layer_info();
        void draw_debug();
    public:
        // A modal search shares the sidebar's ImGui surface so it remains
        // visible above the map on both desktop and Android.
        std::function<void()> draw_search_controls;
        int width = 0;
        int x_pos = 0;
        overmap_sidebar( overmap_ui::overmap_draw_data_t &data, const input_context &ictxt );

        void init();
        void draw_controls() override;
    protected:
        cataimgui::bounds get_bounds() override;
        void on_resized() override {
            init();
        };
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_OVERMAP_SIDEBAR_UI_H
