#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_TILE_INFO_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_TILE_INFO_UI_H

#include <optional>
#include <string_view>

#include "domains/map/point.h"
#include "domains/systems/coordinates.h"

class Creature;
class game;
class map;
class vehicle;
enum class visibility_type : int;
struct visibility_variables;

namespace catacurses
{
class window;
} // namespace catacurses

struct game_tile_info_ui {
    static void pre_print_all_tile_info(
        game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_info,
        int &line, int last_line, const visibility_variables &cache,
        std::optional<point> subtile = std::nullopt );
    static void print_all_tile_info(
        game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_look,
        std::string_view area_name, int column, int &line, int last_line,
        const visibility_variables &cache, std::optional<point> subtile = std::nullopt );
    static void print_fields_info(
        const game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_look,
        int column, int &line );
    static void print_terrain_info(
        const game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_look,
        std::string_view area_name, int column, int &line, bool visible );
    static void print_furniture_info(
        const tripoint_bub_ms &lp, const catacurses::window &w_look, int column,
        int &line, bool visible );
    static void print_trap_info(
        const game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_look,
        int column, int &line );
    static void print_part_con_info(
        const tripoint_bub_ms &lp, const catacurses::window &w_look, int column,
        int &line );
    static void print_creature_info(
        const game &g_inst, const Creature *creature, const catacurses::window &w_look,
        int column, int &line, int last_line );
    static void print_vehicle_info(
        const vehicle *veh, int veh_part, const catacurses::window &w_look,
        int column, int &line, int last_line,
        std::optional<point> subtile_mount = std::nullopt,
        bool exact_subtile_slot = false );
    static void print_visibility_info(
        const catacurses::window &w_look, int column, int &line,
        visibility_type visibility );
    static void print_items_info(
        const game &g_inst, const tripoint_bub_ms &lp, const catacurses::window &w_look,
        int column, int &line, int last_line );
    static void print_graffiti_info(
        const tripoint_bub_ms &lp, const catacurses::window &w_look, int column,
        int &line, int last_line );
    static void print_debug_info(
        const tripoint_bub_ms &lp, const catacurses::window &w_look,
        int column, int &line );
    static void draw_pixel_minimap( game &g_inst, const catacurses::window &w );
    static bool handle_player_turn_action( game &g_inst );
};

namespace ccb::internal::game_split
{
void mark_tileset_draw_cache_dirty();
float calc_imgui_text_width( const char *text );
float calc_imgui_menu_padding_width();
float calc_imgui_viewport_width();
void apply_slope_glyph( const map &here, const tripoint_bub_ms &p, int &sym );
} // namespace ccb::internal::game_split

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_GAME_TILE_INFO_UI_H
