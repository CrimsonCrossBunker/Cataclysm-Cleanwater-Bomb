#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_DIALOGUE_UI_BRIDGE_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_DIALOGUE_UI_BRIDGE_H

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"

namespace cata::lua_platform
{

struct canvas_frame_input {
    std::uint64_t keys_down = 0;
    std::uint64_t keys_pressed = 0;
    float mouse_x = 0.0f;
    float mouse_y = 0.0f;
    bool mouse_inside = false;
    bool mouse_left_down = false;
    bool mouse_left_pressed = false;
    bool mouse_right_down = false;
    bool mouse_right_pressed = false;
};

struct canvas_frame_params {
    int width = 0;
    int height = 0;
    std::int64_t elapsed_ms = 0;
    std::int64_t delta_ms = 0;
    float origin_x = 0.0f;
    float origin_y = 0.0f;
    float scale = 1.0f;
    canvas_frame_input input;
};

struct presentation_choice_ui_entry {
    std::string id;
    std::string label;
    std::string description;
    bool enabled = true;
    std::optional<tripoint_bub_ms> position;
};

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
void canvas_draw_rect_ui( float screen_x, float screen_y, float screen_w, float screen_h,
                          float r, float g, float b, float a );
void canvas_draw_text_ui( float screen_x, float screen_y, const std::string &value,
                          float r, float g, float b, float a );
bool canvas_draw_sprite_ui( const std::string &id, float screen_x, float screen_y,
                            float screen_w, float screen_h );
bool canvas_draw_button_ui( const std::string &id, const std::string &label,
                            float screen_x, float screen_y, float screen_w, float screen_h,
                            bool request_focus );
bool canvas_ui_available();

using canvas_frame_callback = std::function <
                              void( const canvas_frame_params &, bool &, std::string & ) >;

bool run_platform_canvas_window_ui(
    const std::string &title, int width, int height, bool allow_quit,
    const std::string &music_asset, const canvas_frame_callback &on_frame,
    int fps = 60 );

bool is_presentation_headless();
void notify_dialogue_popup_ui( const char *source, const std::string &message );

void presentation_notice_ui( const std::string &message );
int presentation_notice_any_key_ui( const std::string &message );
int presentation_notice_top_ui( const std::string &message );
int presentation_notice_large_ui( const std::string &message );
bool presentation_confirm_ui( const std::string &question );
int presentation_choose_ui(
    const std::string &prompt, const std::vector<presentation_choice_ui_entry> &choices );
std::optional<std::string> presentation_input_text_ui(
    const std::string &prompt, const std::string &initial,
    const std::string &description, int width, int maximum, bool only_digits );
#endif

} // namespace cata::lua_platform

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_DIALOGUE_UI_BRIDGE_H
