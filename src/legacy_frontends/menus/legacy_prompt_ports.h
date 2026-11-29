#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_PORTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_LEGACY_PROMPT_PORTS_H

namespace ccb::legacy_frontends::menus
{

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
