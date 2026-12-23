#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CONTAINER_TIDY_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CONTAINER_TIDY_UI_H

class Character;
class map;

namespace ccb::legacy_frontends::menus
{

void tidy_containers_interactive( Character &who, map &here );
void tidy_container_rules_interactive( Character &who, map &here );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CONTAINER_TIDY_UI_H
