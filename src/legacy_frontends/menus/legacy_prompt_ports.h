#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_PORTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_PORTS_H

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "protocol/handles.h"

namespace ccb::sim::prompts
{
struct VehMenuPromptResult;
struct VehMenuPromptSpec;
} // namespace ccb::sim::prompts

namespace ccb::legacy_frontends::menus
{

void release_legacy_game_windows( const void *game_ptr );
void run_with_pickup_tile_highlight(
    const ccb::protocol::world_coord &target_bub,
    const std::function<void()> &fn );
void run_with_surroundings_trail_overlay(
    const std::optional<ccb::protocol::world_coord> &path_start_bub,
    const std::function<std::optional<ccb::protocol::world_coord>()> &get_path_end_bub,
    const std::function<void()> &fn );
void run_computer_terminal_session_ui(
    const std::function<void( int width, int height )> &run_body,
    const std::function<void()> &on_redraw );
void render_active_computer_terminal(
    int left, int top, const std::vector<std::pair<int, std::string>> &lines );
ccb::sim::prompts::VehMenuPromptResult run_veh_menu_uilist(
    const ccb::sim::prompts::VehMenuPromptSpec &spec );
bool camera_map_to_screen_delta( int &dx, int &dy );
bool camera_screen_to_map_delta( int &dx, int &dy );

void register_legacy_prompt_ports() noexcept;
void register_legacy_prompt_ports_ext() noexcept;
void register_legacy_gameplay_bridge_port() noexcept;
void register_legacy_prompt_ports_inv_veh() noexcept;
void register_legacy_prompt_ports_session() noexcept;
void register_legacy_viewport_presentation() noexcept;
void unregister_legacy_viewport_presentation() noexcept;
void register_legacy_runtime_bridge() noexcept;
void unregister_legacy_runtime_bridge() noexcept;
void unregister_legacy_prompt_ports() noexcept;

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_PORTS_H
