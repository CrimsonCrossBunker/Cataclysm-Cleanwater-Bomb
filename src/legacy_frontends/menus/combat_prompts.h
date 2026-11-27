#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_COMBAT_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_COMBAT_PROMPTS_H

#include <string>
#include <utility>
#include <vector>

namespace ccb::legacy_frontends::menus
{

constexpr int COMBAT_PROMPT_CANCEL = -1027;

struct combat_menu_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = MENU_AUTOASSIGN, 0 = disabled, >0 = char
    bool is_header = false;
    bool highlight_green = false;
    int action_hotkey = -1; // if >= 0, resolves hotkey_for_action(action_id)

    combat_menu_option() = default;
    combat_menu_option( int retval_, std::string id_, std::string label_,
                        bool enabled_ = true, int hotkey_ = -1,
                        bool is_header_ = false, bool highlight_green_ = false,
                        int action_hotkey_ = -1 ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        is_header( is_header_ ),
        highlight_green( highlight_green_ ),
        action_hotkey( action_hotkey_ ) {}
};

struct combat_menu_config {
    std::string title;
    std::string text;
    bool allow_cancel = true;
    int initial_selected = 0;
};

bool confirm_combat_yn( const char *source, const std::string &msg );
void notify_combat_popup( const char *source, const std::string &msg );

int choose_combat_menu( const char *source, const combat_menu_config &config,
                        const std::vector<combat_menu_option> &options );
int choose_combat_label( const char *source, const std::string &title,
                         const std::vector<std::string> &labels,
                         bool allow_cancel = true );

std::string prompt_combat_filter_imgui( const char *source, int width,
                                        const std::string &default_val,
                                        const std::string &label,
                                        const std::string &identifier = {} );
std::string prompt_slow_weapon_warning( const char *source, const std::string &msg );

void open_debug_mode_menu();
void redraw_combat_ui();

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_COMBAT_PROMPTS_H
