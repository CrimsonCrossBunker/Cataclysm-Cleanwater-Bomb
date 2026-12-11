#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_VEH_APPLIANCE_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_VEH_APPLIANCE_UI_H

#include <functional>
#include <string>
#include <vector>

#include "domains/systems/coordinates.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/uilist.h"

class map;
class ui_adaptor;
class vehicle;

/**
 * Appliance interaction UI. Works similarly to veh_interact, but has
 * a much simpler design.
 */
class veh_app_interact
{
    public:
        /**
         * Starts and manages the appliance interaction UI.
         *
         * @param veh The vehicle representing the appliance
         */
        static void run( map &here, vehicle &veh, const point_rel_ms &p = point_rel_ms::zero );

    private:
        explicit veh_app_interact( vehicle &veh, const point_rel_ms &p );
        ~veh_app_interact() = default;

        point_rel_ms a_point = point_rel_ms::zero;
        vehicle *veh;
        input_context ctxt;
        weak_ptr_fast<ui_adaptor> ui;
        std::vector<std::function<void()>> app_actions;
        uilist imenu;

        void init_ui_windows( map &here );
        std::string draw_info_imgui_header( map &here );
        void populate_app_actions( map &here );
        shared_ptr_fast<ui_adaptor> create_or_get_ui_adaptor( map &here );
        bool can_refill();
        bool can_siphon();
        void refill();
        void siphon( map &here );
        void rename();
        void remove( map &here );
        bool can_disconnect();
        void disconnect( map &here );
        void plug( map &here );
        void hide();
        void app_loop( map &here );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_VEH_APPLIANCE_UI_H
