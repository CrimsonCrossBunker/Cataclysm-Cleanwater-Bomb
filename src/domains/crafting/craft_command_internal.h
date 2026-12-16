#pragma once
#ifndef CATA_SRC_CRAFT_COMMAND_INTERNAL_H
#define CATA_SRC_CRAFT_COMMAND_INTERNAL_H

#include <functional> // IWYU pragma: export
#include <vector> // IWYU pragma: export
#include "domains/character/character.h" // IWYU pragma: export
#include "item.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export

class Character;
class recipe;
struct step_tool_alloc;
struct tool_comp;
template<typename CompType> struct comp_selection;

namespace ccb::internal::craft_command_split
{
std::vector<std::vector<step_tool_alloc>> allocate_step_tools(
            Character &crafter, const recipe &rec, int batch,
            const std::function<comp_selection<tool_comp>( const std::vector<tool_comp> & ) > &select_group,
            bool &cancelled, int reselect_step );
} // namespace ccb::internal::craft_command_split

#endif // CATA_SRC_CRAFT_COMMAND_INTERNAL_H
