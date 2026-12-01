#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_PORTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_PORTS_H

#include <cstdint>
#include <memory>

class dialogue_window;
struct computer_terminal_window;

namespace ccb::sim::prompts
{
struct VehMenuPromptResult;
struct VehMenuPromptSpec;
} // namespace ccb::sim::prompts

namespace ccb::legacy_frontends::menus
{

std::uint64_t register_legacy_dialogue_window( std::shared_ptr<dialogue_window> win );
std::shared_ptr<dialogue_window> &lookup_legacy_dialogue_window( std::uint64_t session_id );
void release_legacy_dialogue_window( std::uint64_t session_id );
computer_terminal_window *lookup_legacy_terminal_window( std::uint64_t session_id );
ccb::sim::prompts::VehMenuPromptResult run_veh_menu_uilist(
    const ccb::sim::prompts::VehMenuPromptSpec &spec );
bool camera_map_to_screen_delta( int &dx, int &dy );
bool camera_screen_to_map_delta( int &dx, int &dy );

void register_legacy_prompt_ports() noexcept;
void register_legacy_prompt_ports_ext() noexcept;
void register_legacy_prompt_ports_inv_veh() noexcept;
void register_legacy_prompt_ports_session() noexcept;
void register_legacy_viewport_presentation() noexcept;
void unregister_legacy_viewport_presentation() noexcept;
void register_legacy_runtime_bridge() noexcept;
void unregister_legacy_runtime_bridge() noexcept;
void unregister_legacy_prompt_ports() noexcept;

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_PORTS_H
