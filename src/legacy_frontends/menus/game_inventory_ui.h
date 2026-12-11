#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_INVENTORY_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_INVENTORY_UI_H

#include <functional>

#include "legacy_frontends/menus/inventory_ui.h"

/**
 * A boiled-down shortcut for inventory_selector_preset.
 * @param filter - function solely determines what is shown in the item list.
 */
class inventory_filter_preset : public inventory_selector_preset
{
    public:
        explicit inventory_filter_preset( const std::function<bool( const item_location & )> &filter );

        bool is_shown( const item_location &location ) const override;

    private:
        std::function<bool( const item_location & )> filter;
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_INVENTORY_UI_H
