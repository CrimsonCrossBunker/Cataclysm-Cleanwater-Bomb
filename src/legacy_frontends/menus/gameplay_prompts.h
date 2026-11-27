#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_GAMEPLAY_PROMPTS_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_GAMEPLAY_PROMPTS_H

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "coordinates.h"
#include "item_location.h"
#include "units.h"

class basecamp;
class Character;
class static_popup;
class tinymap;

namespace ccb::legacy_frontends::menus
{

constexpr int GAMEPLAY_PROMPT_CANCEL = -1027;

struct gameplay_menu_option {
    int retval = 0;
    std::string id;
    std::string label;
    bool enabled = true;
    int hotkey = -1; // -1 = MENU_AUTOASSIGN, 0 = disabled, >0 = char
    std::string desc;
    std::string col2;
    bool use_empty_input_event = false;
    bool header_yellow = false;
    std::string binding;

    gameplay_menu_option() = default;
    gameplay_menu_option( int retval_, std::string id_, std::string label_,
                          bool enabled_ = true, int hotkey_ = -1,
                          std::string desc_ = {}, std::string col2_ = {},
                          bool use_empty_input_event_ = false,
                          bool header_yellow_ = false,
                          std::string binding_ = {} ) :
        retval( retval_ ),
        id( std::move( id_ ) ),
        label( std::move( label_ ) ),
        enabled( enabled_ ),
        hotkey( hotkey_ ),
        desc( std::move( desc_ ) ),
        col2( std::move( col2_ ) ),
        use_empty_input_event( use_empty_input_event_ ),
        header_yellow( header_yellow_ ),
        binding( std::move( binding_ ) ) {}
};

struct gameplay_menu_config {
    std::string title;
    std::string text;
    std::string input_category;
    bool allow_cancel = true;
    bool allow_anykey = false;
    bool desc_enabled = false;
    bool hilight_disabled = false;
    int initial_selected = 0;
};

bool is_gameplay_prompt_headless();

bool confirm_gameplay_yn( const char *source, const std::string &msg );
int confirm_gameplay_ynq( const char *source, const std::string &msg );
bool notify_gameplay_popup( const char *source, const std::string &msg, int flags = 0 );
bool notify_gameplay_popup_getkey( const char *source, const std::string &msg );
bool notify_gameplay_popup_ontop( const char *source, const std::string &msg );

int choose_gameplay_menu( const char *source, const gameplay_menu_config &config,
                          const std::vector<gameplay_menu_option> &options,
                          int *out_selected = nullptr,
                          std::string *out_ret_act = nullptr );

int choose_gameplay_label( const char *source, const std::string &title,
                           const std::vector<std::string> &labels,
                           const std::vector<std::string> &ids = {},
                           bool allow_cancel = true );

std::optional<int> prompt_gameplay_int(
    const char *source, const std::string &title, int default_val,
    int width = 34, const std::string &desc = {} );

std::optional<int> prompt_gameplay_int_labeled(
    const char *source, int width, int default_val,
    const std::string &label, const std::string &desc = {} );

std::optional<std::string> prompt_gameplay_text_imgui(
    const char *source, int width, const std::string &default_val,
    const std::string &label, const std::string &desc = {},
    const std::string &identifier = {}, int max_length = 0,
    bool only_digits = false, bool desc_monofont = false );

std::optional<std::string> prompt_gameplay_text(
    const char *source, const std::string &title,
    const std::string &default_val = {}, int width = 55,
    const std::string &desc = {}, int max_length = 0,
    bool only_digits = false );

int prompt_gameplay_getkey( const char *source, const std::string &msg );

int prompt_terminal_ynq(
    const char *source, const std::string &formatted_text,
    const std::function<void( const std::string & )> &print_prompt,
    const std::function<void()> &redraw_terminal );

bool wait_terminal_any_key( const char *source, const std::string &msg,
                            const std::function<void()> &redraw_terminal );

std::optional<tripoint_abs_omt> prompt_gameplay_omt_point(
    const std::string &message, int z_level = 0 );

std::optional<int> prompt_gameplay_query_int(
    const char *source, const std::string &msg, bool show_default = false,
    int default_val = 0 );

void wait_gameplay_any_key();
bool navigate_gameplay_list( const std::string &action, int &val, int page_delta, int size,
                             bool wrap );

int choose_gameplay_point_menu(
    const char *source, const std::string &title,
    const std::vector<std::string> &labels,
    const std::vector<tripoint_bub_ms> &locations );

int choose_gameplay_point_menu(
    const char *source, const gameplay_menu_config &config,
    const std::vector<gameplay_menu_option> &options,
    const std::vector<tripoint_bub_ms> &locations );

std::string prompt_cancel_activity_or_ignore(
    const std::string &text, const std::string &stop_phrase );

void prompt_portal_storm_ack( const std::string &text );

void with_gameplay_static_popup(
    const std::string &msg, const std::function<void()> &fn,
    bool on_top = false, bool wait_msg = false );

void show_gameplay_wait_spinner( const std::string &msg );

void show_gameplay_progress_popup(
    std::unique_ptr<static_popup> &wait_popup, const std::string &wait_message );

void reset_gameplay_wait_popup( std::unique_ptr<static_popup> &wait_popup );

void redraw_gameplay_ui();
void redraw_invalidated_gameplay_ui();

class scoped_gameplay_world_gen_wait
{
    public:
        explicit scoped_gameplay_world_gen_wait( const std::string &msg );
        ~scoped_gameplay_world_gen_wait();
        scoped_gameplay_world_gen_wait( const scoped_gameplay_world_gen_wait & ) = delete;
        scoped_gameplay_world_gen_wait &operator=( const scoped_gameplay_world_gen_wait & ) = delete;

    private:
        struct impl;
        std::unique_ptr<impl> pimpl_;
};

void show_gameplay_scrollable_text( const std::string &title, const std::string &text );

drop_locations select_basecamp_equipment(
    const basecamp &camp,
    const std::function<bool( const item_location & )> &filter,
    const std::string &title,
    const std::string &column_title,
    const std::string &msg_empty );

drop_locations select_give_basecamp_equipment(
    basecamp &camp,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    units::volume &total_volume,
    units::mass &total_mass );

drop_locations select_get_basecamp_equipment(
    basecamp &camp,
    tinymap *target_bay,
    const tripoint_omt_ms &target,
    Character *pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &msg,
    const std::string &title,
    units::volume &total_volume,
    units::mass &total_mass );

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_GAMEPLAY_PROMPTS_H
