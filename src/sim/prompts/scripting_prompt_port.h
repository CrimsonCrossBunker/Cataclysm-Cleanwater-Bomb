#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_SCRIPTING_PROMPT_PORT_H
#define CATA_SRC_SIM_PROMPTS_SCRIPTING_PROMPT_PORT_H

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/character_fwd.h"
#include "protocol/handles.h"
#include "sim/prompts/prompt_types.h"

class item_location;
class recipe;
class recipe_subset;

namespace ccb::sim::prompts
{

struct ScriptingPresentationChoice {
    std::string id;
    std::string label;
    std::string description;
    bool enabled = true;
    std::optional<ccb::protocol::world_coord> position;
};

struct ScriptingCanvasInputState {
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

struct ScriptingCanvasFrameParams {
    int width = 0;
    int height = 0;
    std::int64_t elapsed_ms = 0;
    std::int64_t delta_ms = 0;
    float origin_x = 0.0f;
    float origin_y = 0.0f;
    float scale = 1.0f;
    ScriptingCanvasInputState input;
};

using ScriptingCanvasFrameCallback = std::function<void(
        const ScriptingCanvasFrameParams &, bool &, std::string & )>;

class IScriptingPromptPort
{
    public:
        virtual ~IScriptingPromptPort() = default;

        virtual std::optional<ccb::protocol::world_coord> choose_scripting_map_square(
            const ccb::protocol::world_coord &center,
            const std::string &message,
            bool allow_vertical ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_scripting_visible_map_square(
            const std::string &message,
            int range ) = 0;
        virtual std::optional<std::pair<ccb::protocol::world_coord, ccb::protocol::world_coord>>
                choose_scripting_area(
                    const ccb::protocol::world_coord &center,
                    const std::string &message,
                    bool allow_vertical ) = 0;
        virtual std::optional<ccb::protocol::world_coord> choose_scripting_overmap_point(
            const std::string &message,
            const ccb::protocol::world_coord &center,
            const std::optional<int> &distance ) = 0;

        virtual bool confirm_scripting_interaction(
            const char *source, const std::string &message ) = 0;
        virtual std::optional<std::string> prompt_scripting_text_input(
            const char *source, const PromptTextInputConfig &spec ) = 0;
        virtual std::optional<int> prompt_scripting_number_input(
            const char *source, const std::string &description, int default_value ) = 0;
        virtual int choose_scripting_menu(
            const char *source,
            const PromptMenuConfig &config,
            const std::vector<PromptMenuOption> &options ) = 0;
        virtual int choose_scripting_simple_menu(
            const char *source,
            const std::string &title,
            const std::vector<std::string> &labels,
            bool allow_cancel ) = 0;
        virtual void notify_scripting_popup(
            const char *source, const std::string &message ) = 0;

        virtual void choose_scripting_inventory_item_into(
            Character &who,
            const std::string &title,
            const std::function<bool( const item_location & )> &filter,
            item_location &out_selected ) = 0;
        virtual void choose_scripting_inventory_items_into(
            Character &who,
            const std::string &title,
            const std::function<bool( const item_location & )> &filter,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;
        virtual void choose_scripting_map_inventory_items_into(
            Character &who,
            const std::string &title,
            const std::vector<ccb::protocol::world_coord> &positions,
            bool accessible,
            bool multiple,
            const std::function<bool( const item_location & )> &filter,
            const std::function<void( const item_location &, int )> &emit_selected ) = 0;

        virtual void canvas_draw_rect_ui(
            float x, float y, float w, float h,
            float r, float g, float b, float a ) = 0;
        virtual void canvas_draw_text_ui(
            float x, float y, const std::string &value,
            float r, float g, float b, float a ) = 0;
        virtual bool canvas_draw_sprite_ui(
            const std::string &id, float x, float y, float w, float h ) = 0;
        virtual bool canvas_draw_button_ui(
            const std::string &id, const std::string &label,
            float x, float y, float w, float h, bool request_focus ) = 0;
        virtual bool canvas_ui_available() = 0;
        virtual bool run_platform_canvas_window_ui(
            const std::string &title,
            int width,
            int height,
            bool allow_quit,
            const std::string &music_asset,
            const ScriptingCanvasFrameCallback &on_frame,
            int fps ) = 0;

        virtual void presentation_notice_ui(
            const char *source, const std::string &message ) = 0;
        virtual int presentation_notice_any_key_ui(
            const char *source, const std::string &message ) = 0;
        virtual int presentation_notice_top_ui(
            const char *source, const std::string &message ) = 0;
        virtual int presentation_notice_large_ui(
            const char *source, const std::string &message ) = 0;
        virtual bool presentation_confirm_ui(
            const char *source, const std::string &question ) = 0;
        virtual int presentation_choose_ui(
            const char *source,
            const std::string &prompt,
            const std::vector<ScriptingPresentationChoice> &choices ) = 0;
        virtual std::optional<std::string> presentation_input_text_ui(
            const char *source,
            const std::string &prompt,
            const std::string &initial,
            const std::string &description,
            int width,
            int maximum,
            bool only_digits ) = 0;
};

std::optional<ccb::protocol::world_coord> choose_scripting_map_square(
    const ccb::protocol::world_coord &center,
    const std::string &message,
    bool allow_vertical );
std::optional<ccb::protocol::world_coord> choose_scripting_visible_map_square(
    const std::string &message,
    int range );
std::optional<std::pair<ccb::protocol::world_coord, ccb::protocol::world_coord>>
        choose_scripting_area(
            const ccb::protocol::world_coord &center,
            const std::string &message,
            bool allow_vertical );
std::optional<ccb::protocol::world_coord> choose_scripting_overmap_point(
    const std::string &message,
    const ccb::protocol::world_coord &center,
    const std::optional<int> &distance );

bool confirm_scripting_interaction( const char *source, const std::string &message );
std::optional<std::string> prompt_scripting_text_input(
    const char *source, const PromptTextInputConfig &spec );
std::optional<int> prompt_scripting_number_input(
    const char *source, const std::string &description, int default_value );
int choose_scripting_menu(
    const char *source,
    const PromptMenuConfig &config,
    const std::vector<PromptMenuOption> &options );
int choose_scripting_simple_menu(
    const char *source,
    const std::string &title,
    const std::vector<std::string> &labels,
    bool allow_cancel = true );
void notify_scripting_popup( const char *source, const std::string &message );

void choose_scripting_inventory_item_into(
    Character &who,
    const std::string &title,
    const std::function<bool( const item_location & )> &filter,
    item_location &out_selected );
void choose_scripting_inventory_items_into(
    Character &who,
    const std::string &title,
    const std::function<bool( const item_location & )> &filter,
    const std::function<void( const item_location &, int )> &emit_selected );
void choose_scripting_map_inventory_items_into(
    Character &who,
    const std::string &title,
    const std::vector<ccb::protocol::world_coord> &positions,
    bool accessible,
    bool multiple,
    const std::function<bool( const item_location & )> &filter,
    const std::function<void( const item_location &, int )> &emit_selected );

void canvas_draw_rect_ui(
    float x, float y, float w, float h,
    float r, float g, float b, float a );
void canvas_draw_text_ui(
    float x, float y, const std::string &value,
    float r, float g, float b, float a );
bool canvas_draw_sprite_ui(
    const std::string &id, float x, float y, float w, float h );
bool canvas_draw_button_ui(
    const std::string &id, const std::string &label,
    float x, float y, float w, float h, bool request_focus );
bool canvas_ui_available();
bool run_platform_canvas_window_ui(
    const std::string &title,
    int width,
    int height,
    bool allow_quit,
    const std::string &music_asset,
    const ScriptingCanvasFrameCallback &on_frame,
    int fps = 60 );

void presentation_notice_ui( const char *source, const std::string &message );
int presentation_notice_any_key_ui( const char *source, const std::string &message );
int presentation_notice_top_ui( const char *source, const std::string &message );
int presentation_notice_large_ui( const char *source, const std::string &message );
bool presentation_confirm_ui( const char *source, const std::string &question );
int presentation_choose_ui(
    const char *source,
    const std::string &prompt,
    const std::vector<ScriptingPresentationChoice> &choices );
std::optional<std::string> presentation_input_text_ui(
    const char *source,
    const std::string &prompt,
    const std::string &initial,
    const std::string &description,
    int width,
    int maximum,
    bool only_digits );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_SCRIPTING_PROMPT_PORT_H
