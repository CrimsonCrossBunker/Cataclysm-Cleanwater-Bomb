#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CONSTRUCTION_UI_SPLIT_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CONSTRUCTION_UI_SPLIT_INTERNAL_H

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "avatar.h"
#include "domains/crafting/construction.h"
#include "domains/crafting/construction_category.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/type_id.h"
#include "game.h"
#include "legacy_frontends/curses/cursesdef.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/ui_manager.h"

namespace ccb::legacy_frontends::menus::construction_detail
{

struct construction_menu_state {
    construction_menu_state(
        bool blueprint_,
        int &filter_mode_,
        std::vector<construction_group_str_id> &available_,
        std::map<construction_category_id, std::vector<construction_group_str_id>> &cat_available_,
        avatar &player_character_,
        const temp_crafting_inventory &total_inv_,
        input_context &ctxt_,
        std::unique_ptr<scoped_provider_quality_cache> &quality_cache_,
        const std::vector<construction_category> &construct_cat_,
        int tabcount_,
        std::unique_ptr<on_out_of_scope> &restore_ui_,
        std::unique_ptr<restore_on_out_of_scope<tripoint_rel_ms>> &restore_view_,
        ui_adaptor &ui_,
        shared_ptr_fast<game::draw_callback_t> &draw_preview_ )
        : blueprint( blueprint_ ),
          filter_mode( filter_mode_ ),
          available( available_ ),
          cat_available( cat_available_ ),
          player_character( player_character_ ),
          total_inv( total_inv_ ),
          ctxt( ctxt_ ),
          quality_cache( quality_cache_ ),
          construct_cat( construct_cat_ ),
          tabcount( tabcount_ ),
          restore_ui( restore_ui_ ),
          restore_view( restore_view_ ),
          ui( ui_ ),
          draw_preview( draw_preview_ ) {}

    bool blueprint = false;
    int &filter_mode;
    std::vector<construction_group_str_id> &available;
    std::map<construction_category_id, std::vector<construction_group_str_id>> &cat_available;
    avatar &player_character;
    const temp_crafting_inventory &total_inv;
    input_context &ctxt;
    std::unique_ptr<scoped_provider_quality_cache> &quality_cache;
    const std::vector<construction_category> &construct_cat;
    int tabcount = 0;
    std::unique_ptr<on_out_of_scope> &restore_ui;
    std::unique_ptr<restore_on_out_of_scope<tripoint_rel_ms>> &restore_view;
    ui_adaptor &ui;
    shared_ptr_fast<game::draw_callback_t> &draw_preview;

    int w_height = 0;
    int w_width = 0;
    catacurses::window w_con;
    int w_list_width = 0;
    int w_list_height = 0;
    const int w_list_x0 = 1;
    catacurses::window w_list;
    std::vector<std::string> notes;
    int pos_x = 0;
    int available_window_width = 0;
    int available_buffer_height = 0;

    construction_id ret = construction_id( -1 );
    bool update_info = true;
    bool update_cat = true;
    bool isnew = true;
    int tabindex = 0;
    int select = 0;
    int offset = 0;
    bool exit = false;
    construction_category_id category_id;
    std::vector<construction_group_str_id> constructs;
    std::vector<std::string> full_construct_buffer;
    std::vector<int> construct_buffer_breakpoints;
    int total_project_breakpoints = 0;
    int current_construct_breakpoint = 0;
    std::string filter;
    const nc_color color_stage = c_white;

    construction_group_str_id con_preview_group = construction_group_str_id::NULL_ID();
    std::map<tripoint_bub_ms, const construction *> con_preview;
    std::optional<tripoint_bub_ms> mouse_pos;
    bool blink = true;
};

nc_color construction_color( const construction_group_str_id &group, bool highlight );
void draw_grid( const catacurses::window &w, int list_width );
void draw_single_construction_preview( const tripoint_bub_ms &loc, const construction &con,
                                       bool blink_preview );
void show_construction_quality_providers( const construction_group_str_id &group,
        const temp_crafting_inventory &inv, const Character &you );
void resize_construction_menu( ui_adaptor &ui, construction_menu_state &s );
void redraw_construction_menu( ui_adaptor &ui, construction_menu_state &s );
void run_construction_menu_loop( construction_menu_state &s );

} // namespace ccb::legacy_frontends::menus::construction_detail

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CONSTRUCTION_UI_SPLIT_INTERNAL_H
