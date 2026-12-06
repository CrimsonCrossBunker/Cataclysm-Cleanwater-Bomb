#pragma once
#ifndef CATA_SRC_EDITMAP_H
#define CATA_SRC_EDITMAP_H

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "domains/map/editmap_types.h"
#include "game.h"
#include "legacy_frontends/input/input_context.h"
#include "domains/systems/memory_fast.h"
#include "domains/map/point.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"

class Creature;
class field;
class input_context;
class map;
class smallmap;
class tinymap;
class ui_adaptor;
class uilist;
class vehicle;

class editmap_ui : public cataimgui::window
{
        input_context ictxt;
        class game_draw_callback_t_container
        {
            public:
                explicit game_draw_callback_t_container( editmap_ui *em ) : em( em ) {}
                shared_ptr_fast<game::draw_callback_t> create_or_get();
            private:
                editmap_ui *em;
                weak_ptr_fast<game::draw_callback_t> cbw;
        };

        std::unique_ptr<game_draw_callback_t_container> draw_cb_container_;
        game_draw_callback_t_container &draw_cb_container();

    public:
        editmap_ui();

        void draw_controls() override;
        void handle_action();
        input_context setup_input_context();
        bool get_direction( tripoint_rel_ms &p, const std::string &action,
                            const input_context &ctxt ) const;

        void do_ui_invalidation();
        void draw_main_ui_overlay();

        void draw_current_point_info();
        void draw_select_menu();
        // draw a colored symbol followed by a space and another string `info`
        void draw_symbol_and_info( nc_color symbol_color, int symbol,
                                   nc_color draw_color, const std::string_view &info );
        /*
         * Move point 'editmap.target' via keystroke.
         * if input or ch are not valid movement keys, do nothing and return false
         */
        bool move_target( const std::string &action, const input_context &ctxt, bool moveorigin ) const;

        /*
         * apply mapgen to a temporary map and overlay over terrain window, optionally regenerating, rotating, and applying to the real in-game map
         */
        void edit_mapgen() const;
        void edit_items();
        /*
         * Display mapgen results over selected target position, and optionally regenerate / apply / abort
         */
        void mapgen_preview( const real_coords &tc, oter_id previewed_omt ) const;

        /*
         * Move mapgen's target, which is different enough from the standard tile edit to warrant it's own function.
         */
        void mapgen_retarget();
        /*
         * Special voodoo sauce required to cleanse vehicles and caches to prevent debugmsg loops when re-applying mapgen.
         */
        void cleartmpmap( smallmap &tmpmap ) const;

        // use the brush to place features on the map
        void brush_apply();

    protected:
        cataimgui::bounds get_bounds() override;
};

#endif // CATA_SRC_EDITMAP_H
