#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_FACTION_CAMP_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_FACTION_CAMP_UI_H

#include <map>
#include <string>
#include <vector>

#include "domains/systems/type_id.h"

namespace catacurses
{
class window;
} // namespace catacurses

namespace base_camps
{
enum tab_mode : int;
} // namespace base_camps

struct mission_entry;

class basecamp;
class npc;
class recipe;
class translation;

namespace base_camps
{

recipe_id select_camp_option( const std::map<recipe_id, translation> &pos_options,
                              const std::string &option );

} // namespace base_camps

namespace talk_function
{

void draw_camp_tabs( const catacurses::window &win, base_camps::tab_mode cur_tab,
                     const std::vector<std::vector<mission_entry>> &entries );

} // namespace talk_function

namespace ccb::legacy_frontends::menus
{

int choose_camp_crafter_ui( const std::vector<const npc *> &assigned_npcs, const recipe &making );
bool negotiate_recruit_offer_ui( const basecamp &camp, const npc &recruit,
                                 int &appeal, int &food_desire );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_FACTION_CAMP_UI_H
