#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_OVERMAP_UI_SPLIT_HELPERS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_OVERMAP_UI_SPLIT_HELPERS_H

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/worldgen/overmap_ui.h"
#include "legacy_frontends/curses/cursesdef.h"

class Character;
using avatar = Character;
class overmap_sidebar;
class ui_adaptor;

namespace overmap_ui
{
inline constexpr int UILIST_MAP_NOTE_DELETED = -2047;
inline constexpr int UILIST_MAP_NOTE_EDITED = -2048;
inline constexpr int max_note_length = 450;
inline constexpr int max_note_display_length = 45;
inline constexpr int npm_width = 3;
inline constexpr int npm_height = 3;

void sync_sim_overmap_nav();
void clear_generated_omts();

std::array<std::pair<nc_color, std::string>, npm_width *npm_height> get_overmap_neighbors(
    const tripoint_abs_omt &current );
void update_note_preview(
    std::string_view note,
    const std::array<std::pair<nc_color, std::string>, npm_width *npm_height> &map_around,
    const std::tuple<catacurses::window *, catacurses::window *, catacurses::window *>
    &preview_windows );
void draw( overmap_draw_data_t &data );

bool create_note( const tripoint_abs_omt &curs,
                  std::optional<std::string> context = std::nullopt );
bool toggle_point_of_interest( const tripoint_abs_omt &curs );
point_abs_omt draw_notes( const tripoint_abs_omt &origin );
bool search( const ui_adaptor &om_ui, overmap_sidebar &sidebar, tripoint_abs_omt &curs,
             const tripoint_abs_omt &orig );
void place_ter_or_special( const ui_adaptor &om_ui, tripoint_abs_omt &curs,
                           const std::string &om_action );

void set_special_args( tripoint_abs_omt &curs );
void modify_horde_func( tripoint_abs_omt &curs );
std::vector<tripoint_abs_omt> get_overmap_path_to( const tripoint_abs_omt &dest,
        bool driving, bool direct_travel = false );
void show_north_america_chart( point_abs_omt center, bool reveal_all );
bool try_travel_to_destination( avatar &player_character, const tripoint_abs_omt &curs,
                                const tripoint_abs_omt &dest, bool driving );
bool overmap_tiles_animated();

tripoint_abs_omt display();
} // namespace overmap_ui

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_OVERMAP_UI_SPLIT_HELPERS_H
