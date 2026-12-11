#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_ZONE_MANAGER_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_ZONE_MANAGER_UI_H

#include <memory>
#include <optional>

#include "domains/systems/coordinates.h"
#include "domains/game/game_types.h"
#include "domains/systems/memory_fast.h"

class zone_edit_session;

class zone_manager_ui
{
    public:
        static void display_zone_actions( const std::shared_ptr<zone_edit_session> &server_draft =
                                              nullptr );
        static void display_zone_manager( const std::shared_ptr<zone_edit_session> &server_draft =
                                              nullptr );
        static shared_ptr_fast<game_draw_callback_t> create_zone_callback(
            const std::optional<tripoint_bub_ms> &zone_start,
            const std::optional<tripoint_bub_ms> &zone_end,
            const bool &zone_blink, const bool &zone_cursor, const bool &is_moving_zone = false );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_ZONE_MANAGER_UI_H
