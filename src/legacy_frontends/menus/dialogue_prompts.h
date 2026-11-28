#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_DIALOGUE_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_DIALOGUE_PROMPTS_H

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coordinates.h"
#include "item_location.h"

class Character;
class npc;

namespace ccb::legacy_frontends::menus
{

constexpr int DIALOGUE_PROMPT_CANCEL = -1027;

struct dialogue_menu_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = MENU_AUTOASSIGN, 0 = disabled, >0 = char
    std::string desc;
    std::string col2;

    dialogue_menu_option() = default;
    dialogue_menu_option( int retval_, std::string id_, std::string label_,
                          bool enabled_ = true, int hotkey_ = -1,
                          std::string desc_ = {}, std::string col2_ = {} ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        desc( std::move( desc_ ) ),
        col2( std::move( col2_ ) ) {}
};

struct dialogue_menu_config {
    std::string title;
    std::string text;
    std::string footer_text;
    bool allow_cancel = true;
    bool allow_anykey = false;
    bool desc_enabled = false;
    bool hilight_disabled = false;
    int initial_selected = 0;
    std::vector<tripoint_bub_ms> points;
};

bool is_dialogue_prompt_headless();

bool confirm_dialogue_yn( const char *source, const std::string &msg );
void notify_dialogue_popup( const char *source, const std::string &msg, int flags = 0 );

int choose_dialogue_menu( const char *source, const dialogue_menu_config &config,
                          const std::vector<dialogue_menu_option> &options,
                          int *out_selected = nullptr,
                          int *out_fselected = nullptr );

std::optional<std::string> prompt_dialogue_text_imgui(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {}, bool draw_border = true );

void show_dialogue_static_popup( const std::string &message, bool on_top = true );

std::optional<tripoint_bub_ms> prompt_dialogue_look_around(
    bool center_on_player, const tripoint_bub_ms &center, bool allow_z );

std::optional<tripoint_bub_ms> prompt_dialogue_target_los(
    const tripoint_abs_ms &origin_abs, int range );

std::optional<tripoint_abs_omt> prompt_dialogue_omt_point(
    const std::string &message, const tripoint_abs_omt &target_pos, int distance );

void show_dialogue_npc_om_path( npc &p );

item_location pick_dialogue_map_item(
    Character &guy,
    const std::string &title,
    const tripoint_bub_ms &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter );

drop_locations multipick_dialogue_map_items(
    Character &guy,
    const std::string &title,
    const tripoint_bub_ms &center,
    int min_radius,
    int max_radius,
    bool accessible,
    const std::function<bool( const item_location & )> &filter );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_DIALOGUE_PROMPTS_H
