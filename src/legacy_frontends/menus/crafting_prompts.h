#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CRAFTING_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CRAFTING_PROMPTS_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "type_id.h"

class Character;
class recipe;
class temp_crafting_inventory;

namespace ccb::legacy_frontends::menus
{

constexpr int CRAFTING_PROMPT_CANCEL = -1027;

enum class crafting_entry_color {
    none = 0,
    magenta,
};

struct crafting_menu_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = MENU_AUTOASSIGN, 0 = disabled, >0 = char
    std::string desc;
    std::string col2;
    crafting_entry_color color = crafting_entry_color::none;
    int action_hotkey = -1; // if >= 0, resolves hotkey_for_action(action_id, 1)
    bool use_empty_input_event = false;

    crafting_menu_option() = default;
    crafting_menu_option( int retval_, std::string id_, std::string label_,
                          bool enabled_ = true, int hotkey_ = -1,
                          std::string desc_ = {}, std::string col2_ = {},
                          crafting_entry_color color_ = crafting_entry_color::none,
                          int action_hotkey_ = -1,
                          bool use_empty_input_event_ = false ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        desc( std::move( desc_ ) ),
        col2( std::move( col2_ ) ),
        color( color_ ),
        action_hotkey( action_hotkey_ ),
        use_empty_input_event( use_empty_input_event_ ) {}
};

struct crafting_menu_config {
    std::string title;
    std::string text;
    bool allow_cancel = true;
    bool desc_enabled = false;
    int initial_selected = 0;
};

bool is_crafting_prompt_headless();

bool confirm_crafting_yn( const char *source, const std::string &msg );
void notify_crafting_popup( const char *source, const std::string &msg, bool pf_none = false );

int choose_crafting_menu( const char *source, const crafting_menu_config &config,
                          const std::vector<crafting_menu_option> &options );

std::optional<int> try_choose_headless_crafting_menu(
    const char *source, const std::string &prompt,
    const std::vector<crafting_menu_option> &options,
    bool allow_cancel = true );

std::optional<std::string> prompt_crafting_text_imgui(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {} );

const recipe *select_camp_crafting_recipe(
    int &batch_size_out,
    Character *crafter,
    temp_crafting_inventory *inventory_override );

std::pair<Character *, const recipe *> select_crafting_recipe(
    int &batch_size_out,
    const recipe_id &goto_recipe,
    Character *crafter,
    const std::string &filterstring = "" );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CRAFTING_PROMPTS_H
