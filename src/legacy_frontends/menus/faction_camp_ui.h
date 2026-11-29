#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_FACTION_CAMP_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_FACTION_CAMP_UI_H

#include <vector>

namespace catacurses
{
class window;
} // namespace catacurses

namespace base_camps
{
enum tab_mode : int;
} // namespace base_camps

struct mission_entry;

class npc;
class recipe;

namespace talk_function
{

void draw_camp_tabs( const catacurses::window &win, base_camps::tab_mode cur_tab,
                     const std::vector<std::vector<mission_entry>> &entries );

} // namespace talk_function

namespace ccb::legacy_frontends::menus
{

int choose_camp_crafter_ui( const std::vector<const npc *> &assigned_npcs, const recipe &making );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_FACTION_CAMP_UI_H
