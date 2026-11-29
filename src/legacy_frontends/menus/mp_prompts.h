#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_MP_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_MP_PROMPTS_H

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class dialogue_window;

namespace cata_mp
{
struct dialogue_view_prompt;
} // namespace cata_mp

namespace ccb::legacy_frontends::menus
{

constexpr int MP_PROMPT_CANCEL = -1027;

struct mp_menu_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = MENU_AUTOASSIGN, 0 = disabled, >0 = char
    std::string desc;

    mp_menu_option() = default;
    mp_menu_option( int retval_, std::string id_, std::string label_,
                    bool enabled_ = true, int hotkey_ = -1,
                    std::string desc_ = {} ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        desc( std::move( desc_ ) ) {}
};

struct mp_menu_config {
    std::string title;
    std::string text;
    bool allow_cancel = true;
    bool desc_enabled = false;
    int initial_selected = 0;
};

struct mp_text_input_config {
    std::string title;
    std::string description;
    std::string text;
    int width = 30;
    int max_length = 0;
    bool only_digits = false;
};

bool is_mp_prompt_headless();

bool confirm_mp_yn( const char *source, const std::string &msg );
void notify_mp_popup( const char *source, const std::string &msg );

int choose_mp_menu( const char *source, const mp_menu_config &config,
                    const std::vector<mp_menu_option> &options,
                    int *out_selected = nullptr );

std::optional<std::string> prompt_mp_text(
    const char *source, const mp_text_input_config &config );

std::optional<std::string> prompt_mp_text_imgui(
    const char *source, int width, const std::string &title,
    const std::string &default_val = {}, const std::string &desc = {} );

struct mp_dialogue_prompt_option {
    std::string text;
    std::string color;
    bool selectable = true;
    bool quit_candidate = false;
};

struct mp_dialogue_prompt_result {
    bool cancelled = false;
    std::size_t selected_index = 0;
    std::string special_action;
};

std::shared_ptr<dialogue_window> create_owned_dialogue_window(
    bool is_computer, bool is_not_conversation, const std::string &remote_name );

void update_client_dialogue_window(
    std::shared_ptr<dialogue_window> &ui, bool reset,
    const cata_mp::dialogue_view_prompt &prompt );

mp_dialogue_prompt_result run_mp_dialogue_prompt_ui(
    dialogue_window &d_win,
    const std::string &speaker_name,
    const std::vector<mp_dialogue_prompt_option> &options,
    const std::function<bool()> &is_avatar_dead,
    const std::function<bool( std::size_t )> &confirm_option_risk );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_MP_PROMPTS_H
