#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_MAIN_MENU_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_MAIN_MENU_INTERNAL_H

#include <string>

#include "legacy_frontends/menus/main_menu.h"

struct input_event;

enum class main_menu_opts : int {
    NEWCHAR = 0,
    COOP,
    LOADCHAR,
    WORLD,
    SETTINGS,
    OTHER,
    QUIT,
    NUM_MENU_OPTS,
};

inline int getopt( main_menu_opts o )
{
    return static_cast<int>( o );
}

struct main_menu_detail {
    static nc_color submenu_option_color( nc_color base, bool selected );
    static void init_primary_and_newgame_strings( main_menu &m );
    static void init_submenu_strings( main_menu &m );
    static bool build_submenu_entries( main_menu &m, int sel, std::vector<std::string> &sub_opts,
                                       int &xlen );
    static void handle_queued_world_load( main_menu &m, bool &start, bool &load_game );
    static void register_opening_context( main_menu &m );
    static void select_initial_opening_world( main_menu &m );
    static bool dispatch_opening_action( main_menu &m, const std::string &action,
                                         int &sel_line, bool &start, bool &load_game );
    static bool apply_opening_shortcuts( main_menu &m, const input_event &sInput,
                                         int &sel_line, std::string &action );
    static bool handle_opening_mouse( main_menu &m, int &sel_line, std::string &action );
    static bool handle_opening_vertical_move_or_tab( main_menu &m, const std::string &action,
            int &sel_line );
    static bool handle_opening_confirm( main_menu &m, bool &start, bool &load_game );
    static bool new_template_character_tab( main_menu &m );
    static bool new_standard_character_tab( main_menu &m );
    static std::string &queued_new_char_world();
    static void clear_world_saves( main_menu &m, const std::string &worldname, bool do_delete );
    static void handle_world_tab_action( main_menu &m, const std::string &worldname, int opt_val );
};

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_MAIN_MENU_INTERNAL_H
