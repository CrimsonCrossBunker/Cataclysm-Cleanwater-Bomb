#pragma once
#ifndef CATA_SRC_SIM_PROMPTS_GAMEPLAY_BRIDGE_PORT_H
#define CATA_SRC_SIM_PROMPTS_GAMEPLAY_BRIDGE_PORT_H

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "protocol/handles.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/prompt_types.h"

class Creature;
class map;
class scent_map;

namespace ccb::sim::prompts
{

class ScopedMainUiBridge
{
    public:
        ScopedMainUiBridge();
        ~ScopedMainUiBridge();
        ScopedMainUiBridge( const ScopedMainUiBridge & ) = delete;
        ScopedMainUiBridge &operator=( const ScopedMainUiBridge & ) = delete;

    private:
        std::unique_ptr<IScopedUiGuardHandle> handle_;
};

class ScopedComputerTerminalUi
{
    public:
        ScopedComputerTerminalUi(
            ComputerTerminalSessionId session_id, std::function<void()> on_redraw );
        ~ScopedComputerTerminalUi();
        ScopedComputerTerminalUi( const ScopedComputerTerminalUi & ) = delete;
        ScopedComputerTerminalUi &operator=( const ScopedComputerTerminalUi & ) = delete;

    private:
        std::unique_ptr<IScopedUiGuardHandle> handle_;
};

class IGameplayBridgePort
{
    public:
        virtual ~IGameplayBridgePort() = default;

        virtual void show_gameplay_progress_popup( const std::string &wait_message ) = 0;
        virtual void reset_gameplay_wait_popup() = 0;
        virtual void show_gameplay_wait_overlay( const std::string &wait_message ) = 0;
        virtual bool is_imgui_clear_pending() = 0;
        virtual ScreenDims2D gameplay_terrain_window_dims() = 0;
        virtual bool has_gameplay_pixel_minimap() = 0;
        virtual void refresh_gameplay_pixel_minimap( bool clear_before_refresh ) = 0;

        virtual void init_curses_interface_bridge() = 0;
        virtual void shutdown_curses_interface_bridge() = 0;
        virtual void set_curses_cursor_visibility_bridge( int visibility ) = 0;
        virtual void refresh_frontend_invalidated_bridge() = 0;
        virtual void initialize_imgui_frontend_bridge() = 0;
        virtual bool has_curses_screen_bridge() = 0;
        virtual bool supports_256_colors_bridge() = 0;
        virtual void init_curses_color_pairs_bridge() = 0;
        virtual void set_imgui_alloced_pair_count_bridge( int count ) = 0;
        virtual void reset_imgui_client_bridge() = 0;
        virtual void prime_imgui_frame_bridge() = 0;

        virtual bool show_debug_error_prompt_ui(
            const std::string &formatted_report,
            const std::string &error_message,
            const std::string &instructions ) = 0;
        virtual int autodrive_overlay_color_code( AutodriveOverlayColor c ) = 0;
        virtual void show_blood_test_results(
            const std::vector<std::string> &effect_descriptions,
            const std::vector<ColorAttrView> &colors ) = 0;
        virtual void show_auto_pickup_rule_matches_ui(
            const std::string &rule_str,
            const std::vector<std::string> &matching_items ) = 0;

        virtual std::unique_ptr<IScopedUiGuardHandle> make_main_ui_bridge() = 0;
        virtual std::unique_ptr<IScopedUiGuardHandle> make_computer_terminal_ui(
            ComputerTerminalSessionId session_id, std::function<void()> on_redraw ) = 0;

        virtual void draw_scent_map_on_terrain(
            const scent_map &scent, int div,
            const ccb::protocol::world_coord &center ) = 0;
        virtual void draw_terrain_printz(
            const ScreenPos2D &p, const ColorAttrView &fg,
            const std::string &text ) = 0;
        virtual void draw_terrain_putch(
            const ScreenPos2D &p, const ColorAttrView &fg, int ch ) = 0;
        virtual void draw_terrain_putch(
            const ScreenPos2D &p, const ColorAttrView &fg,
            const std::string &ch ) = 0;
        virtual void draw_terrain_creature_2d(
            const Creature &critter, const ScreenPos2D &origin,
            bool inverted ) = 0;
        virtual void draw_terrain_creature_3d(
            const Creature &critter, const ccb::protocol::world_coord &origin,
            bool inverted ) = 0;
        virtual void draw_terrain_highlight_tile(
            const map &here, const ccb::protocol::world_coord &p,
            const std::optional<ccb::protocol::world_coord> &center ) = 0;
};

void show_gameplay_progress_popup( const std::string &wait_message );
void reset_gameplay_wait_popup();
void show_gameplay_wait_overlay( const std::string &wait_message );
bool is_imgui_clear_pending();
ScreenDims2D gameplay_terrain_window_dims();
bool has_gameplay_pixel_minimap();
void refresh_gameplay_pixel_minimap( bool clear_before_refresh );

void init_curses_interface_bridge();
void shutdown_curses_interface_bridge();
void set_curses_cursor_visibility_bridge( int visibility );
void refresh_frontend_invalidated_bridge();
void initialize_imgui_frontend_bridge();
bool has_curses_screen_bridge();
bool supports_256_colors_bridge();
void init_curses_color_pairs_bridge();
void set_imgui_alloced_pair_count_bridge( int count );
void reset_imgui_client_bridge();
void prime_imgui_frame_bridge();

bool show_debug_error_prompt_ui(
    const std::string &formatted_report,
    const std::string &error_message,
    const std::string &instructions );
int autodrive_overlay_color_code( AutodriveOverlayColor c );
void show_blood_test_results(
    const std::vector<std::string> &effect_descriptions,
    const std::vector<ColorAttrView> &colors );
void show_auto_pickup_rule_matches_ui(
    const std::string &rule_str,
    const std::vector<std::string> &matching_items );

void draw_scent_map_on_terrain(
    const scent_map &scent, int div,
    const ccb::protocol::world_coord &center );
void draw_terrain_printz(
    const ScreenPos2D &p, const ColorAttrView &fg,
    const std::string &text );
void draw_terrain_putch(
    const ScreenPos2D &p, const ColorAttrView &fg, int ch );
void draw_terrain_putch(
    const ScreenPos2D &p, const ColorAttrView &fg,
    const std::string &ch );
void draw_terrain_creature_2d(
    const Creature &critter, const ScreenPos2D &origin,
    bool inverted );
void draw_terrain_creature_3d(
    const Creature &critter, const ccb::protocol::world_coord &origin,
    bool inverted );
void draw_terrain_highlight_tile(
    const map &here, const ccb::protocol::world_coord &p,
    const std::optional<ccb::protocol::world_coord> &center = std::nullopt );

} // namespace ccb::sim::prompts

#endif // CATA_SRC_SIM_PROMPTS_GAMEPLAY_BRIDGE_PORT_H
