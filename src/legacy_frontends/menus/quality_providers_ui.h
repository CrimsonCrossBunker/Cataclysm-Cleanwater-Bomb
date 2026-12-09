#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_QUALITY_PROVIDERS_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_QUALITY_PROVIDERS_UI_H

#include <vector>

class Character;
class temp_crafting_inventory;
struct quality_requirement;

/** Menu of list_quality_providers for any of the alternative quality requirements. */
void show_quality_providers( const std::vector<quality_requirement> &alternatives,
                             const temp_crafting_inventory &inv, const Character &crafter );

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_QUALITY_PROVIDERS_UI_H
