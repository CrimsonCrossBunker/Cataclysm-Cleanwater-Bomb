#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_WORLD_UI_SESSION_H
#define CATA_SRC_DOMAINS_CHARACTER_WORLD_UI_SESSION_H

#include <set>
#include <string>
#include <vector>

#include "domains/items/item_location.h"
#include "domains/systems/type_id.h"

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::domains::character
{

/**
 * Per-WorldRuntime UI workflow state previously stored in process-global
 * uistate fields, keeping simulation domains and multi-world runs isolated.
 */
struct WorldUiSessionState {
    std::set<recipe_id> read_recipes;
    std::set<recipe_id> expanded_recipes;
    std::set<recipe_id> favorite_recipes;
    std::set<recipe_id> hidden_recipes;
    std::vector<recipe_id> recent_recipes;

    bool reopen_gunmod_wait = false;
    item_location reopen_gunmod_loc;

    bool reopen_consume_menu = false;
    bool open_consume_menu_requested = false;
    std::vector<item_location> consume_selected_items;
    std::string consume_comestype;

    void clear_consume_menu() {
        reopen_consume_menu = false;
        open_consume_menu_requested = false;
        consume_selected_items.clear();
    }
};

WorldUiSessionState &world_ui_session( const ccb::sim::WorldRuntime &wr );
WorldUiSessionState *world_ui_session_opt( const ccb::sim::WorldRuntime *wr );

} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_WORLD_UI_SESSION_H
