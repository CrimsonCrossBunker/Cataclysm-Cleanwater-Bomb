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

namespace talk_function
{

void draw_camp_tabs( const catacurses::window &win, base_camps::tab_mode cur_tab,
                     const std::vector<std::vector<mission_entry>> &entries );

} // namespace talk_function

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_FACTION_CAMP_UI_H
